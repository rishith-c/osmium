#include "pylite.h"
#include "mem.h"

/* ============================ arena + state ============================ */

#define ARENA_SIZE (4 * 1024 * 1024)

typedef struct { char *base; size_t cap, off; } arena;

typedef enum {
    T_NONE, T_INT, T_FLOAT, T_BOOL, T_STR, T_LIST, T_FUNC
} vtype;

typedef struct value value;
typedef struct node node;

typedef struct { value *items; int len, cap; } list_obj;
typedef struct { char **params; int nparams; node *body; } func_obj;

struct value {
    vtype t;
    union {
        long long i;
        double    f;
        int       b;
        struct { char *s; int len; } str;
        list_obj *list;
        func_obj *fn;
    };
};

typedef struct envent { char *name; value val; } envent;
typedef struct env { envent *ents; int n, cap; struct env *parent; } env;

struct pylite {
    pylite_out_fn out;
    void         *ctx;
    arena         a;
    env          *global;
    int           error;
    char          errmsg[160];
    /* lexer/parser scratch */
    void         *toks;
    int           ntoks, pos;
    /* control flow */
    value         retval;
};

static void *aalloc(pylite *p, size_t n) {
    n = (n + 7) & ~(size_t)7;
    if (p->a.off + n > p->a.cap) {
        if (!p->error) {
            p->error = 1;
            kstrcpy(p->errmsg, "MemoryError: interpreter arena exhausted");
        }
        return p->a.base; /* safe dummy; callers tolerate after error */
    }
    void *r = p->a.base + p->a.off;
    p->a.off += n;
    return r;
}

static void set_error(pylite *p, const char *msg) {
    if (p->error) return;
    p->error = 1;
    int i = 0;
    for (; msg[i] && i < (int)sizeof(p->errmsg) - 1; i++) p->errmsg[i] = msg[i];
    p->errmsg[i] = 0;
}

static void emit(pylite *p, const char *s) { if (p->out) p->out(p->ctx, s); }

/* ============================ char helpers ============================ */

static int is_digit(char c) { return c >= '0' && c <= '9'; }
static int is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int is_alnum(char c) { return is_alpha(c) || is_digit(c); }

/* ============================ value ctors ============================ */

static value V_none(void) { value v; v.t = T_NONE; return v; }
static value V_int(long long i) { value v; v.t = T_INT; v.i = i; return v; }
static value V_float(double f) { value v; v.t = T_FLOAT; v.f = f; return v; }
static value V_bool(int b) { value v; v.t = T_BOOL; v.b = b ? 1 : 0; return v; }

static value V_str(pylite *p, const char *s, int len) {
    value v; v.t = T_STR;
    char *buf = (char *)aalloc(p, (size_t)len + 1);
    for (int i = 0; i < len; i++) buf[i] = s[i];
    buf[len] = 0;
    v.str.s = buf; v.str.len = len;
    return v;
}

static value V_list(pylite *p) {
    value v; v.t = T_LIST;
    v.list = (list_obj *)aalloc(p, sizeof(list_obj));
    v.list->len = 0; v.list->cap = 0; v.list->items = NULL;
    return v;
}

static void list_push(pylite *p, list_obj *l, value item) {
    if (l->len >= l->cap) {
        int nc = l->cap ? l->cap * 2 : 8;
        value *ni = (value *)aalloc(p, sizeof(value) * nc);
        for (int i = 0; i < l->len; i++) ni[i] = l->items[i];
        l->items = ni; l->cap = nc;
    }
    l->items[l->len++] = item;
}

static int truthy(value v) {
    switch (v.t) {
    case T_NONE: return 0;
    case T_INT: return v.i != 0;
    case T_FLOAT: return v.f != 0.0;
    case T_BOOL: return v.b;
    case T_STR: return v.str.len != 0;
    case T_LIST: return v.list->len != 0;
    case T_FUNC: return 1;
    }
    return 0;
}

static double as_num(value v, int *ok) {
    *ok = 1;
    if (v.t == T_INT) return (double)v.i;
    if (v.t == T_FLOAT) return v.f;
    if (v.t == T_BOOL) return v.b;
    *ok = 0; return 0;
}

/* ============================ string builder ============================ */

typedef struct { char *buf; int len, cap; } sb_t;
static void sb_init(sb_t *s) { s->cap = 64; s->len = 0; s->buf = (char *)kmalloc(s->cap); s->buf[0] = 0; }
static void sb_grow(sb_t *s, int need) {
    if (s->len + need + 1 <= s->cap) return;
    int nc = s->cap * 2;
    while (nc < s->len + need + 1) nc *= 2;
    char *nb = (char *)kmalloc(nc);
    for (int i = 0; i < s->len; i++) nb[i] = s->buf[i];
    kfree(s->buf); s->buf = nb; s->cap = nc;
}
static void sb_putc(sb_t *s, char c) { sb_grow(s, 1); s->buf[s->len++] = c; s->buf[s->len] = 0; }
static void sb_puts(sb_t *s, const char *t) { while (*t) sb_putc(s, *t++); }
static void sb_free(sb_t *s) { kfree(s->buf); s->buf = NULL; }

static void sb_put_ll(sb_t *s, long long v) {
    if (v < 0) { sb_putc(s, '-'); v = -v; }
    char tmp[24]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    while (n > 0) sb_putc(s, tmp[--n]);
}

static void sb_put_double(sb_t *s, double d) {
    if (d < 0) { sb_putc(s, '-'); d = -d; }
    long long ip = (long long)d;
    double frac = d - (double)ip;
    sb_put_ll(s, ip);
    sb_putc(s, '.');
    int digits[6], nd = 0;
    for (int i = 0; i < 6; i++) { frac *= 10.0; int dd = (int)frac; digits[nd++] = dd; frac -= dd; }
    int last = nd - 1;
    while (last > 0 && digits[last] == 0) last--;
    for (int i = 0; i <= last; i++) sb_putc(s, (char)('0' + digits[i]));
}

static void value_repr(sb_t *s, value v, int repr) {
    switch (v.t) {
    case T_NONE:  sb_puts(s, "None"); break;
    case T_BOOL:  sb_puts(s, v.b ? "True" : "False"); break;
    case T_INT:   sb_put_ll(s, v.i); break;
    case T_FLOAT: sb_put_double(s, v.f); break;
    case T_STR:
        if (repr) sb_putc(s, '\'');
        sb_puts(s, v.str.s);
        if (repr) sb_putc(s, '\'');
        break;
    case T_LIST:
        sb_putc(s, '[');
        for (int i = 0; i < v.list->len; i++) {
            if (i) sb_puts(s, ", ");
            value_repr(s, v.list->items[i], 1);
        }
        sb_putc(s, ']');
        break;
    case T_FUNC:  sb_puts(s, "<function>"); break;
    }
}

/* ============================ lexer ============================ */

enum { TK_EOF, TK_NEWLINE, TK_INDENT, TK_DEDENT, TK_INT, TK_FLOAT, TK_STR, TK_NAME, TK_OP };

typedef struct { int type; long long i; double f; char *s; } token;

static token *toks(pylite *p) { return (token *)p->toks; }

static void push_tok(pylite *p, token t) {
    ((token *)p->toks)[p->ntoks++] = t;
}
static token tk(int type) { token t; t.type = type; t.i = 0; t.f = 0; t.s = NULL; return t; }

static void lex(pylite *p, const char *src) {
    int len = (int)kstrlen(src), lines = 1;
    for (int i = 0; i < len; i++) if (src[i] == '\n') lines++;
    int bound = len + 2 * lines + 64;
    p->toks = aalloc(p, sizeof(token) * bound);
    p->ntoks = 0;

    int indent[64]; int isp = 0; indent[0] = 0;
    const char *s = src;
    int line_start = 1;

    while (*s && !p->error) {
        if (line_start) {
            int col = 0; const char *t = s;
            while (*t == ' ' || *t == '\t') { col += (*t == '\t') ? 4 : 1; t++; }
            if (*t == '\n' || *t == '#' || *t == 0) {     /* blank / comment line */
                while (*t && *t != '\n') t++;
                if (*t == '\n') t++;
                s = t; continue;
            }
            if (col > indent[isp]) { indent[++isp] = col; push_tok(p, tk(TK_INDENT)); }
            else while (col < indent[isp]) { isp--; push_tok(p, tk(TK_DEDENT)); }
            s = t; line_start = 0;
            continue;
        }
        char c = *s;
        if (c == '\n') { push_tok(p, tk(TK_NEWLINE)); s++; line_start = 1; continue; }
        if (c == ' ' || c == '\t') { s++; continue; }
        if (c == '#') { while (*s && *s != '\n') s++; continue; }

        if (is_digit(c) || (c == '.' && is_digit(s[1]))) {
            const char *start = s; int isf = 0;
            while (is_digit(*s)) s++;
            if (*s == '.') { isf = 1; s++; while (is_digit(*s)) s++; }
            int n = (int)(s - start);
            char buf[64]; if (n > 63) n = 63;
            for (int i = 0; i < n; i++) buf[i] = start[i];
            buf[n] = 0;
            token t;
            if (isf) {
                double v = 0, frac = 0, scale = 1; int i = 0, seen = 0;
                while (buf[i] && buf[i] != '.') { v = v * 10 + (buf[i] - '0'); i++; }
                if (buf[i] == '.') { i++; while (buf[i]) { frac = frac * 10 + (buf[i] - '0'); scale *= 10; i++; seen++; } }
                (void)seen;
                t = tk(TK_FLOAT); t.f = v + frac / scale;
            } else {
                long long v = 0; for (int i = 0; buf[i]; i++) v = v * 10 + (buf[i] - '0');
                t = tk(TK_INT); t.i = v;
            }
            push_tok(p, t);
            continue;
        }
        if (c == '"' || c == '\'') {
            char q = c; s++;
            char tmp[1024]; int n = 0;
            while (*s && *s != q && n < 1023) {
                char ch = *s++;
                if (ch == '\\' && *s) {
                    char e = *s++;
                    ch = (e == 'n') ? '\n' : (e == 't') ? '\t' : (e == '0') ? '\0' : e;
                }
                tmp[n++] = ch;
            }
            if (*s == q) s++;
            token t = tk(TK_STR);
            char *buf = (char *)aalloc(p, (size_t)n + 1);
            for (int i = 0; i < n; i++) buf[i] = tmp[i];
            buf[n] = 0; t.s = buf; t.i = n;
            push_tok(p, t);
            continue;
        }
        if (is_alpha(c)) {
            const char *start = s;
            while (is_alnum(*s)) s++;
            int n = (int)(s - start);
            char *buf = (char *)aalloc(p, (size_t)n + 1);
            for (int i = 0; i < n; i++) buf[i] = start[i];
            buf[n] = 0;
            token t = tk(TK_NAME); t.s = buf;
            push_tok(p, t);
            continue;
        }
        /* operators: two-char first */
        char two[3] = { c, s[1], 0 };
        const char *ops2[] = { "**", "==", "!=", "<=", ">=", 0 };
        int matched = 0;
        for (int i = 0; ops2[i]; i++)
            if (two[0] == ops2[i][0] && two[1] == ops2[i][1]) {
                token t = tk(TK_OP); char *b = (char *)aalloc(p, 3);
                b[0] = two[0]; b[1] = two[1]; b[2] = 0; t.s = b;
                push_tok(p, t); s += 2; matched = 1; break;
            }
        if (matched) continue;
        if (c=='+'||c=='-'||c=='*'||c=='/'||c=='%'||c=='<'||c=='>'||c=='='||
            c=='('||c==')'||c=='['||c==']'||c==','||c==':') {
            token t = tk(TK_OP); char *b = (char *)aalloc(p, 2);
            b[0] = c; b[1] = 0; t.s = b;
            push_tok(p, t); s++;
            continue;
        }
        set_error(p, "SyntaxError: unexpected character");
        return;
    }

    if (p->ntoks == 0 || toks(p)[p->ntoks - 1].type != TK_NEWLINE)
        push_tok(p, tk(TK_NEWLINE));
    while (isp > 0) { isp--; push_tok(p, tk(TK_DEDENT)); }
    push_tok(p, tk(TK_EOF));
}

/* ============================ AST ============================ */

enum {
    N_INT, N_FLOAT, N_STR, N_BOOL, N_NONE, N_NAME, N_LIST, N_LISTCOMP,
    N_BINOP, N_UNARY, N_AND, N_OR, N_NOT, N_CALL, N_INDEX,
    N_EXPRSTMT, N_ASSIGN, N_ASSIGN_INDEX, N_IF, N_WHILE, N_FOR,
    N_DEF, N_RETURN, N_PASS, N_BREAK, N_CONTINUE, N_BLOCK
};
enum { OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_POW, OP_EQ, OP_NE, OP_LT, OP_LE, OP_GT, OP_GE, OP_NEG };

struct node {
    int kind, op;
    long long ival; double fval; char *sval; int bval;
    char *name;
    node *a, *b, *c;
    node **list; int nlist;
};

static node *new_node(pylite *p, int kind) {
    node *n = (node *)aalloc(p, sizeof(node));
    n->kind = kind; n->op = 0; n->ival = 0; n->fval = 0; n->sval = NULL;
    n->bval = 0; n->name = NULL; n->a = n->b = n->c = NULL; n->list = NULL; n->nlist = 0;
    return n;
}

/* ============================ parser ============================ */

static token *cur(pylite *p) { return &toks(p)[p->pos]; }
static int is_op(pylite *p, const char *o) {
    token *t = cur(p);
    return t->type == TK_OP && kstrcmp(t->s, o) == 0;
}
static int is_kw(pylite *p, const char *k) {
    token *t = cur(p);
    return t->type == TK_NAME && kstrcmp(t->s, k) == 0;
}
static void advance(pylite *p) { if (toks(p)[p->pos].type != TK_EOF) p->pos++; }
static void expect_op(pylite *p, const char *o) {
    if (is_op(p, o)) { advance(p); return; }
    set_error(p, "SyntaxError: expected operator");
}

static node *parse_expr(pylite *p);
static node *parse_block(pylite *p);

static node *parse_atom(pylite *p) {
    if (p->error) return NULL;
    token *t = cur(p);
    if (t->type == TK_INT) { node *n = new_node(p, N_INT); n->ival = t->i; advance(p); return n; }
    if (t->type == TK_FLOAT) { node *n = new_node(p, N_FLOAT); n->fval = t->f; advance(p); return n; }
    if (t->type == TK_STR) { node *n = new_node(p, N_STR); n->sval = t->s; n->ival = t->i; advance(p); return n; }
    if (t->type == TK_NAME) {
        if (kstrcmp(t->s, "True") == 0) { advance(p); node *n = new_node(p, N_BOOL); n->bval = 1; return n; }
        if (kstrcmp(t->s, "False") == 0) { advance(p); node *n = new_node(p, N_BOOL); n->bval = 0; return n; }
        if (kstrcmp(t->s, "None") == 0) { advance(p); return new_node(p, N_NONE); }
        if (kstrcmp(t->s, "not") == 0) { advance(p); node *n = new_node(p, N_NOT); n->a = parse_atom(p); return n; }
        node *n = new_node(p, N_NAME); n->name = t->s; advance(p); return n;
    }
    if (is_op(p, "(")) { advance(p); node *e = parse_expr(p); expect_op(p, ")"); return e; }
    if (is_op(p, "[")) {
        advance(p);
        node *n = new_node(p, N_LIST);
        if (is_op(p, "]")) { advance(p); return n; }
        node *first = parse_expr(p);
        if (is_kw(p, "for")) {                /* list comprehension */
            advance(p);
            node *lc = new_node(p, N_LISTCOMP);
            lc->a = first;
            if (cur(p)->type == TK_NAME) { lc->name = cur(p)->s; advance(p); }
            else { set_error(p, "SyntaxError: expected name in comprehension"); }
            if (is_kw(p, "in")) advance(p); else set_error(p, "SyntaxError: expected 'in'");
            lc->b = parse_expr(p);
            expect_op(p, "]");
            return lc;
        }
        node **items = (node **)aalloc(p, sizeof(node *) * 64);
        int ni = 0; items[ni++] = first;
        while (is_op(p, ",")) { advance(p); if (is_op(p, "]")) break; if (ni < 64) items[ni++] = parse_expr(p); }
        expect_op(p, "]");
        n->list = items; n->nlist = ni;
        return n;
    }
    set_error(p, "SyntaxError: unexpected token in expression");
    advance(p);
    return new_node(p, N_NONE);
}

static node *parse_postfix(pylite *p) {
    node *n = parse_atom(p);
    while (!p->error) {
        if (is_op(p, "(")) {
            advance(p);
            node *call = new_node(p, N_CALL);
            call->a = n;
            node **args = (node **)aalloc(p, sizeof(node *) * 32);
            int na = 0;
            if (!is_op(p, ")")) {
                args[na++] = parse_expr(p);
                while (is_op(p, ",")) { advance(p); if (na < 32) args[na++] = parse_expr(p); }
            }
            expect_op(p, ")");
            call->list = args; call->nlist = na;
            n = call;
        } else if (is_op(p, "[")) {
            advance(p);
            node *idx = new_node(p, N_INDEX);
            idx->a = n; idx->b = parse_expr(p);
            expect_op(p, "]");
            n = idx;
        } else break;
    }
    return n;
}

static node *parse_unary(pylite *p) {
    if (is_op(p, "-")) { advance(p); node *n = new_node(p, N_UNARY); n->op = OP_NEG; n->a = parse_unary(p); return n; }
    if (is_op(p, "+")) { advance(p); return parse_unary(p); }
    return parse_postfix(p);
}

static node *parse_power(pylite *p) {
    node *base = parse_unary(p);
    if (is_op(p, "**")) {
        advance(p);
        node *n = new_node(p, N_BINOP); n->op = OP_POW; n->a = base; n->b = parse_power(p);
        return n;
    }
    return base;
}

static node *parse_term(pylite *p) {
    node *n = parse_power(p);
    while (is_op(p, "*") || is_op(p, "/") || is_op(p, "%")) {
        int op = is_op(p, "*") ? OP_MUL : is_op(p, "/") ? OP_DIV : OP_MOD;
        advance(p);
        node *b = new_node(p, N_BINOP); b->op = op; b->a = n; b->b = parse_power(p); n = b;
    }
    return n;
}

static node *parse_arith(pylite *p) {
    node *n = parse_term(p);
    while (is_op(p, "+") || is_op(p, "-")) {
        int op = is_op(p, "+") ? OP_ADD : OP_SUB;
        advance(p);
        node *b = new_node(p, N_BINOP); b->op = op; b->a = n; b->b = parse_term(p); n = b;
    }
    return n;
}

static node *parse_compare(pylite *p) {
    node *n = parse_arith(p);
    while (is_op(p, "==") || is_op(p, "!=") || is_op(p, "<") || is_op(p, "<=") ||
           is_op(p, ">") || is_op(p, ">=")) {
        int op = is_op(p, "==") ? OP_EQ : is_op(p, "!=") ? OP_NE :
                 is_op(p, "<") ? OP_LT : is_op(p, "<=") ? OP_LE :
                 is_op(p, ">") ? OP_GT : OP_GE;
        advance(p);
        node *b = new_node(p, N_BINOP); b->op = op; b->a = n; b->b = parse_arith(p); n = b;
    }
    return n;
}

static node *parse_and(pylite *p) {
    node *n = parse_compare(p);
    while (is_kw(p, "and")) { advance(p); node *b = new_node(p, N_AND); b->a = n; b->b = parse_compare(p); n = b; }
    return n;
}

static node *parse_or(pylite *p) {
    node *n = parse_and(p);
    while (is_kw(p, "or")) { advance(p); node *b = new_node(p, N_OR); b->a = n; b->b = parse_and(p); n = b; }
    return n;
}

static node *parse_expr(pylite *p) {
    if (is_kw(p, "not")) { advance(p); node *n = new_node(p, N_NOT); n->a = parse_expr(p); return n; }
    return parse_or(p);
}

static void expect_newline(pylite *p) {
    if (cur(p)->type == TK_NEWLINE) { advance(p); return; }
    if (cur(p)->type == TK_EOF) return;
    set_error(p, "SyntaxError: expected end of line");
}

/* suite: ':' NEWLINE INDENT stmts DEDENT */
static node *parse_suite(pylite *p) {
    expect_op(p, ":");
    if (cur(p)->type != TK_NEWLINE) { set_error(p, "SyntaxError: expected newline after ':'"); return NULL; }
    advance(p);
    if (cur(p)->type != TK_INDENT) { set_error(p, "IndentationError: expected an indented block"); return NULL; }
    advance(p);
    node *blk = parse_block(p);
    if (cur(p)->type == TK_DEDENT) advance(p);
    return blk;
}

static node *parse_if(pylite *p) {
    advance(p); /* if / elif */
    node *n = new_node(p, N_IF);
    n->a = parse_expr(p);
    n->b = parse_suite(p);
    if (is_kw(p, "elif")) { n->c = parse_if(p); }
    else if (is_kw(p, "else")) { advance(p); n->c = parse_suite(p); }
    return n;
}

static node *parse_statement(pylite *p) {
    if (p->error) return NULL;
    if (is_kw(p, "if")) return parse_if(p);
    if (is_kw(p, "while")) {
        advance(p); node *n = new_node(p, N_WHILE); n->a = parse_expr(p); n->b = parse_suite(p); return n;
    }
    if (is_kw(p, "for")) {
        advance(p); node *n = new_node(p, N_FOR);
        if (cur(p)->type == TK_NAME) { n->name = cur(p)->s; advance(p); } else set_error(p, "SyntaxError: expected name after 'for'");
        if (is_kw(p, "in")) advance(p); else set_error(p, "SyntaxError: expected 'in'");
        n->a = parse_expr(p);
        n->b = parse_suite(p);
        return n;
    }
    if (is_kw(p, "def")) {
        advance(p); node *n = new_node(p, N_DEF);
        if (cur(p)->type == TK_NAME) { n->name = cur(p)->s; advance(p); } else set_error(p, "SyntaxError: expected function name");
        expect_op(p, "(");
        node **ps = (node **)aalloc(p, sizeof(node *) * 16); int np = 0;
        if (!is_op(p, ")")) {
            do {
                if (cur(p)->type == TK_NAME) { node *pn = new_node(p, N_NAME); pn->name = cur(p)->s; advance(p); if (np < 16) ps[np++] = pn; }
                else { set_error(p, "SyntaxError: bad parameter"); break; }
            } while (is_op(p, ",") && (advance(p), 1));
        }
        expect_op(p, ")");
        n->list = ps; n->nlist = np;
        n->b = parse_suite(p);
        return n;
    }
    if (is_kw(p, "return")) {
        advance(p); node *n = new_node(p, N_RETURN);
        if (cur(p)->type != TK_NEWLINE && cur(p)->type != TK_EOF) n->a = parse_expr(p);
        expect_newline(p);
        return n;
    }
    if (is_kw(p, "pass")) { advance(p); expect_newline(p); return new_node(p, N_PASS); }
    if (is_kw(p, "break")) { advance(p); expect_newline(p); return new_node(p, N_BREAK); }
    if (is_kw(p, "continue")) { advance(p); expect_newline(p); return new_node(p, N_CONTINUE); }

    /* expression or assignment */
    node *lhs = parse_expr(p);
    if (is_op(p, "=")) {
        advance(p);
        node *rhs = parse_expr(p);
        expect_newline(p);
        if (lhs->kind == N_NAME) { node *n = new_node(p, N_ASSIGN); n->name = lhs->name; n->a = rhs; return n; }
        if (lhs->kind == N_INDEX) { node *n = new_node(p, N_ASSIGN_INDEX); n->a = lhs->a; n->b = lhs->b; n->c = rhs; return n; }
        set_error(p, "SyntaxError: cannot assign to this target");
        return new_node(p, N_PASS);
    }
    node *n = new_node(p, N_EXPRSTMT); n->a = lhs;
    expect_newline(p);
    return n;
}

static node *parse_block(pylite *p) {
    node *blk = new_node(p, N_BLOCK);
    node **stmts = (node **)aalloc(p, sizeof(node *) * 256);
    int ns = 0;
    while (!p->error && cur(p)->type != TK_DEDENT && cur(p)->type != TK_EOF) {
        if (cur(p)->type == TK_NEWLINE) { advance(p); continue; }
        node *st = parse_statement(p);
        if (ns < 256) stmts[ns++] = st;
    }
    blk->list = stmts; blk->nlist = ns;
    return blk;
}

/* ============================ environment ============================ */

static env *env_new(pylite *p, env *parent) {
    env *e = (env *)aalloc(p, sizeof(env));
    e->n = 0; e->cap = 0; e->ents = NULL; e->parent = parent;
    return e;
}
static void env_set(pylite *p, env *e, const char *name, value v) {
    for (int i = 0; i < e->n; i++) if (kstrcmp(e->ents[i].name, name) == 0) { e->ents[i].val = v; return; }
    if (e->n >= e->cap) {
        int nc = e->cap ? e->cap * 2 : 8;
        envent *ne = (envent *)aalloc(p, sizeof(envent) * nc);
        for (int i = 0; i < e->n; i++) ne[i] = e->ents[i];
        e->ents = ne; e->cap = nc;
    }
    e->ents[e->n].name = (char *)name;
    e->ents[e->n].val = v;
    e->n++;
}
static int env_get(env *e, const char *name, value *out) {
    for (env *c = e; c; c = c->parent)
        for (int i = 0; i < c->n; i++)
            if (kstrcmp(c->ents[i].name, name) == 0) { *out = c->ents[i].val; return 1; }
    return 0;
}

/* ============================ evaluator ============================ */

enum { FLOW_NORMAL, FLOW_RETURN, FLOW_BREAK, FLOW_CONTINUE };

static value eval(pylite *p, env *e, node *n);
static int exec_block(pylite *p, env *e, node *blk);

static long long ipow(long long b, long long x) {
    long long r = 1;
    while (x > 0) { r *= b; x--; }
    return r;
}

static value binop(pylite *p, int op, value l, value r) {
    if (op == OP_ADD) {
        if (l.t == T_STR && r.t == T_STR) {
            sb_t s; sb_init(&s); sb_puts(&s, l.str.s); sb_puts(&s, r.str.s);
            value v = V_str(p, s.buf, s.len); sb_free(&s); return v;
        }
        if (l.t == T_LIST && r.t == T_LIST) {
            value v = V_list(p);
            for (int i = 0; i < l.list->len; i++) list_push(p, v.list, l.list->items[i]);
            for (int i = 0; i < r.list->len; i++) list_push(p, v.list, r.list->items[i]);
            return v;
        }
    }
    if (op == OP_EQ || op == OP_NE) {
        int eq = 0;
        if (l.t == T_STR && r.t == T_STR) eq = (kstrcmp(l.str.s, r.str.s) == 0);
        else if ((l.t == T_INT || l.t == T_FLOAT || l.t == T_BOOL) &&
                 (r.t == T_INT || r.t == T_FLOAT || r.t == T_BOOL)) {
            int ok; double a = as_num(l, &ok), b = as_num(r, &ok); eq = (a == b);
        } else if (l.t == T_NONE && r.t == T_NONE) eq = 1;
        return V_bool(op == OP_EQ ? eq : !eq);
    }
    if (op == OP_LT || op == OP_LE || op == OP_GT || op == OP_GE) {
        if (l.t == T_STR && r.t == T_STR) {
            int c = kstrcmp(l.str.s, r.str.s);
            int res = (op == OP_LT) ? c < 0 : (op == OP_LE) ? c <= 0 : (op == OP_GT) ? c > 0 : c >= 0;
            return V_bool(res);
        }
    }
    int ok1, ok2;
    double a = as_num(l, &ok1), b = as_num(r, &ok2);
    if (!ok1 || !ok2) { set_error(p, "TypeError: unsupported operand types"); return V_none(); }
    int both_int = (l.t == T_INT || l.t == T_BOOL) && (r.t == T_INT || r.t == T_BOOL);
    switch (op) {
    case OP_ADD: return both_int ? V_int((long long)a + (long long)b) : V_float(a + b);
    case OP_SUB: return both_int ? V_int((long long)a - (long long)b) : V_float(a - b);
    case OP_MUL: return both_int ? V_int((long long)a * (long long)b) : V_float(a * b);
    case OP_DIV:
        if (b == 0) { set_error(p, "ZeroDivisionError: division by zero"); return V_none(); }
        return V_float(a / b);
    case OP_MOD:
        if (b == 0) { set_error(p, "ZeroDivisionError: modulo by zero"); return V_none(); }
        return both_int ? V_int((long long)a % (long long)b) : V_float(a - b * (double)(long long)(a / b));
    case OP_POW:
        if (both_int && b >= 0) return V_int(ipow((long long)a, (long long)b));
        { double r2 = 1; for (int i = 0; i < (int)b; i++) r2 *= a; return V_float(r2); }
    case OP_LT: return V_bool(a < b);
    case OP_LE: return V_bool(a <= b);
    case OP_GT: return V_bool(a > b);
    case OP_GE: return V_bool(a >= b);
    }
    return V_none();
}

static value make_range(pylite *p, value *args, int n) {
    long long start = 0, stop = 0, step = 1;
    if (n == 1) { int ok; stop = (long long)as_num(args[0], &ok); }
    else if (n == 2) { int ok; start = (long long)as_num(args[0], &ok); stop = (long long)as_num(args[1], &ok); }
    else if (n >= 3) { int ok; start = (long long)as_num(args[0], &ok); stop = (long long)as_num(args[1], &ok); step = (long long)as_num(args[2], &ok); }
    if (step == 0) { set_error(p, "ValueError: range() step cannot be zero"); return V_none(); }
    value v = V_list(p);
    long long count = 0;
    if (step > 0) for (long long i = start; i < stop && count < 200000; i += step) { list_push(p, v.list, V_int(i)); count++; }
    else for (long long i = start; i > stop && count < 200000; i += step) { list_push(p, v.list, V_int(i)); count++; }
    return v;
}

static value call_builtin(pylite *p, const char *name, value *args, int n) {
    if (kstrcmp(name, "print") == 0) {
        sb_t s; sb_init(&s);
        for (int i = 0; i < n; i++) { if (i) sb_putc(&s, ' '); value_repr(&s, args[i], 0); }
        sb_putc(&s, '\n');
        emit(p, s.buf); sb_free(&s);
        return V_none();
    }
    if (kstrcmp(name, "range") == 0) return make_range(p, args, n);
    if (kstrcmp(name, "len") == 0) {
        if (n != 1) { set_error(p, "TypeError: len() takes one argument"); return V_none(); }
        if (args[0].t == T_STR) return V_int(args[0].str.len);
        if (args[0].t == T_LIST) return V_int(args[0].list->len);
        set_error(p, "TypeError: object has no len()"); return V_none();
    }
    if (kstrcmp(name, "str") == 0) {
        sb_t s; sb_init(&s); if (n) value_repr(&s, args[0], 0);
        value v = V_str(p, s.buf, s.len); sb_free(&s); return v;
    }
    if (kstrcmp(name, "int") == 0) {
        if (!n) return V_int(0);
        if (args[0].t == T_STR) { long long v = 0; int sign = 1; const char *c = args[0].str.s; if (*c=='-'){sign=-1;c++;} while (*c>='0'&&*c<='9'){v=v*10+(*c-'0');c++;} return V_int(v*sign); }
        int ok; return V_int((long long)as_num(args[0], &ok));
    }
    if (kstrcmp(name, "float") == 0) { int ok; return V_float(n ? as_num(args[0], &ok) : 0); }
    if (kstrcmp(name, "abs") == 0) {
        if (!n) { set_error(p, "TypeError: abs() needs an argument"); return V_none(); }
        if (args[0].t == T_INT) return V_int(args[0].i < 0 ? -args[0].i : args[0].i);
        int ok; double d = as_num(args[0], &ok); return V_float(d < 0 ? -d : d);
    }
    if (kstrcmp(name, "bool") == 0) return V_bool(n ? truthy(args[0]) : 0);
    if (kstrcmp(name, "sum") == 0) {
        if (!n || args[0].t != T_LIST) { set_error(p, "TypeError: sum() needs a list"); return V_none(); }
        int isf = 0; double f = 0; long long si = 0;
        for (int i = 0; i < args[0].list->len; i++) {
            value it = args[0].list->items[i];
            if (it.t == T_FLOAT) { isf = 1; f += it.f; } else { int ok; long long x = (long long)as_num(it, &ok); si += x; f += x; }
        }
        return isf ? V_float(f) : V_int(si);
    }
    if (kstrcmp(name, "min") == 0 || kstrcmp(name, "max") == 0) {
        int wantmax = (name[1] == 'a');
        value *vals = args; int cnt = n;
        if (n == 1 && args[0].t == T_LIST) { vals = args[0].list->items; cnt = args[0].list->len; }
        if (cnt == 0) { set_error(p, "ValueError: min/max of empty"); return V_none(); }
        value best = vals[0]; int ok; double bn = as_num(best, &ok);
        for (int i = 1; i < cnt; i++) { double x = as_num(vals[i], &ok); if ((wantmax && x > bn) || (!wantmax && x < bn)) { bn = x; best = vals[i]; } }
        return best;
    }
    set_error(p, "NameError: name is not defined");
    return V_none();
}

static value call_function(pylite *p, value fnv, value *args, int n) {
    func_obj *fn = fnv.fn;
    if (n != fn->nparams) { set_error(p, "TypeError: wrong number of arguments"); return V_none(); }
    env *local = env_new(p, p->global);
    for (int i = 0; i < fn->nparams; i++) env_set(p, local, fn->params[i], args[i]);
    int flow = exec_block(p, local, fn->body);
    if (flow == FLOW_RETURN) { value r = p->retval; p->retval = V_none(); return r; }
    return V_none();
}

static value eval(pylite *p, env *e, node *n) {
    if (p->error || !n) return V_none();
    switch (n->kind) {
    case N_INT: return V_int(n->ival);
    case N_FLOAT: return V_float(n->fval);
    case N_BOOL: return V_bool(n->bval);
    case N_NONE: return V_none();
    case N_STR: return V_str(p, n->sval, (int)n->ival);
    case N_NAME: {
        value v;
        if (env_get(e, n->name, &v)) return v;
        set_error(p, "NameError: name is not defined");
        return V_none();
    }
    case N_LIST: {
        value v = V_list(p);
        for (int i = 0; i < n->nlist; i++) list_push(p, v.list, eval(p, e, n->list[i]));
        return v;
    }
    case N_LISTCOMP: {
        value iter = eval(p, e, n->b);
        value out = V_list(p);
        env *le = env_new(p, e);
        if (iter.t == T_LIST) {
            for (int i = 0; i < iter.list->len && !p->error; i++) {
                env_set(p, le, n->name, iter.list->items[i]);
                list_push(p, out.list, eval(p, le, n->a));
            }
        } else if (iter.t == T_STR) {
            for (int i = 0; i < iter.str.len && !p->error; i++) {
                env_set(p, le, n->name, V_str(p, &iter.str.s[i], 1));
                list_push(p, out.list, eval(p, le, n->a));
            }
        } else set_error(p, "TypeError: not iterable");
        return out;
    }
    case N_UNARY: {
        value a = eval(p, e, n->a);
        if (n->op == OP_NEG) {
            if (a.t == T_INT) return V_int(-a.i);
            int ok; double d = as_num(a, &ok);
            if (!ok) { set_error(p, "TypeError: bad operand for unary -"); return V_none(); }
            return V_float(-d);
        }
        return a;
    }
    case N_NOT: return V_bool(!truthy(eval(p, e, n->a)));
    case N_AND: { value l = eval(p, e, n->a); return truthy(l) ? eval(p, e, n->b) : l; }
    case N_OR:  { value l = eval(p, e, n->a); return truthy(l) ? l : eval(p, e, n->b); }
    case N_BINOP: { value l = eval(p, e, n->a); value r = eval(p, e, n->b); return binop(p, n->op, l, r); }
    case N_INDEX: {
        value base = eval(p, e, n->a);
        value idx = eval(p, e, n->b);
        if (idx.t != T_INT) { set_error(p, "TypeError: index must be int"); return V_none(); }
        long long i = idx.i;
        if (base.t == T_LIST) {
            if (i < 0) i += base.list->len;
            if (i < 0 || i >= base.list->len) { set_error(p, "IndexError: list index out of range"); return V_none(); }
            return base.list->items[i];
        }
        if (base.t == T_STR) {
            if (i < 0) i += base.str.len;
            if (i < 0 || i >= base.str.len) { set_error(p, "IndexError: string index out of range"); return V_none(); }
            return V_str(p, &base.str.s[i], 1);
        }
        set_error(p, "TypeError: object is not subscriptable");
        return V_none();
    }
    case N_CALL: {
        value args[32]; int na = n->nlist > 32 ? 32 : n->nlist;
        for (int i = 0; i < na; i++) args[i] = eval(p, e, n->list[i]);
        if (p->error) return V_none();
        if (n->a->kind == N_NAME) {
            value fnv;
            if (env_get(e, n->a->name, &fnv) && fnv.t == T_FUNC) return call_function(p, fnv, args, na);
            return call_builtin(p, n->a->name, args, na);
        }
        value fnv = eval(p, e, n->a);
        if (fnv.t == T_FUNC) return call_function(p, fnv, args, na);
        set_error(p, "TypeError: object is not callable");
        return V_none();
    }
    }
    return V_none();
}

static int exec_stmt(pylite *p, env *e, node *n) {
    if (p->error || !n) return FLOW_NORMAL;
    switch (n->kind) {
    case N_EXPRSTMT: eval(p, e, n->a); return FLOW_NORMAL;
    case N_PASS: return FLOW_NORMAL;
    case N_BREAK: return FLOW_BREAK;
    case N_CONTINUE: return FLOW_CONTINUE;
    case N_ASSIGN: { value v = eval(p, e, n->a); env_set(p, e, n->name, v); return FLOW_NORMAL; }
    case N_ASSIGN_INDEX: {
        value base = eval(p, e, n->a);
        value idx = eval(p, e, n->b);
        value val = eval(p, e, n->c);
        if (base.t == T_LIST && idx.t == T_INT) {
            long long i = idx.i; if (i < 0) i += base.list->len;
            if (i < 0 || i >= base.list->len) { set_error(p, "IndexError: assignment out of range"); return FLOW_NORMAL; }
            base.list->items[i] = val;
        } else set_error(p, "TypeError: bad item assignment");
        return FLOW_NORMAL;
    }
    case N_RETURN: p->retval = n->a ? eval(p, e, n->a) : V_none(); return FLOW_RETURN;
    case N_IF: {
        if (truthy(eval(p, e, n->a))) return exec_block(p, e, n->b);
        if (n->c) { if (n->c->kind == N_IF) return exec_stmt(p, e, n->c); return exec_block(p, e, n->c); }
        return FLOW_NORMAL;
    }
    case N_WHILE: {
        int guard = 0;
        while (truthy(eval(p, e, n->a)) && !p->error) {
            int flow = exec_block(p, e, n->b);
            if (flow == FLOW_BREAK) break;
            if (flow == FLOW_RETURN) return FLOW_RETURN;
            if (++guard > 10000000) { set_error(p, "RuntimeError: loop iteration limit"); break; }
        }
        return FLOW_NORMAL;
    }
    case N_FOR: {
        value it = eval(p, e, n->a);
        if (it.t == T_LIST) {
            for (int i = 0; i < it.list->len && !p->error; i++) {
                env_set(p, e, n->name, it.list->items[i]);
                int flow = exec_block(p, e, n->b);
                if (flow == FLOW_BREAK) break;
                if (flow == FLOW_RETURN) return FLOW_RETURN;
            }
        } else if (it.t == T_STR) {
            for (int i = 0; i < it.str.len && !p->error; i++) {
                env_set(p, e, n->name, V_str(p, &it.str.s[i], 1));
                int flow = exec_block(p, e, n->b);
                if (flow == FLOW_BREAK) break;
                if (flow == FLOW_RETURN) return FLOW_RETURN;
            }
        } else set_error(p, "TypeError: object is not iterable");
        return FLOW_NORMAL;
    }
    case N_DEF: {
        value v; v.t = T_FUNC;
        v.fn = (func_obj *)aalloc(p, sizeof(func_obj));
        v.fn->nparams = n->nlist;
        v.fn->params = (char **)aalloc(p, sizeof(char *) * (n->nlist ? n->nlist : 1));
        for (int i = 0; i < n->nlist; i++) v.fn->params[i] = n->list[i]->name;
        v.fn->body = n->b;
        env_set(p, e, n->name, v);
        return FLOW_NORMAL;
    }
    default: eval(p, e, n); return FLOW_NORMAL;
    }
}

static int exec_block(pylite *p, env *e, node *blk) {
    if (!blk) return FLOW_NORMAL;
    for (int i = 0; i < blk->nlist && !p->error; i++) {
        int flow = exec_stmt(p, e, blk->list[i]);
        if (flow != FLOW_NORMAL) return flow;
    }
    return FLOW_NORMAL;
}

/* ============================ public API ============================ */

pylite *pylite_new(pylite_out_fn out, void *ctx) {
    pylite *p = (pylite *)kmalloc(sizeof(pylite));
    kmemset(p, 0, sizeof(*p));
    p->out = out; p->ctx = ctx;
    p->a.base = (char *)kmalloc(ARENA_SIZE);
    p->a.cap = p->a.base ? ARENA_SIZE : 0;
    p->a.off = 0;
    p->global = env_new(p, NULL);
    p->retval = V_none();
    return p;
}

void pylite_free(pylite *p) {
    if (!p) return;
    kfree(p->a.base);
    kfree(p);
}

void pylite_exec(pylite *p, const char *source) {
    if (!p || !p->a.base) { if (p) emit(p, "MemoryError\n"); return; }
    p->error = 0; p->errmsg[0] = 0; p->pos = 0;
    lex(p, source);
    if (p->error) { emit(p, p->errmsg); emit(p, "\n"); return; }
    node *prog = parse_block(p);
    if (p->error) { emit(p, p->errmsg); emit(p, "\n"); return; }
    exec_block(p, p->global, prog);
    if (p->error) { emit(p, p->errmsg); emit(p, "\n"); }
}
