#include "vfs.h"
#include "mem.h"

static vnode_t *g_root;
static bool     g_ready;

static vnode_t *node_new(const char *name, bool is_dir, vnode_t *parent) {
    vnode_t *n = (vnode_t *)kmalloc(sizeof(vnode_t));
    kmemset(n, 0, sizeof(*n));
    int i = 0;
    for (; name[i] && i < VFS_NAME_MAX - 1; i++) n->name[i] = name[i];
    n->name[i] = 0;
    n->is_dir = is_dir;
    n->parent = parent;
    if (parent && parent->child_count < VFS_MAX_CHILDREN)
        parent->children[parent->child_count++] = n;
    return n;
}

void vfs_set_content(vnode_t *file, const char *text) {
    if (!file || file->is_dir) return;
    kfree(file->content);
    file->content = kstrdup(text ? text : "");
    file->size = (int)kstrlen(file->content);
}

vnode_t *vfs_mkdir(vnode_t *parent, const char *name) {
    if (!parent || !parent->is_dir) return NULL;
    vnode_t *e = vfs_find(parent, name);
    if (e) return e;
    return node_new(name, true, parent);
}

vnode_t *vfs_create(vnode_t *parent, const char *name) {
    if (!parent || !parent->is_dir) return NULL;
    vnode_t *e = vfs_find(parent, name);
    if (e && !e->is_dir) return e;
    if (e) return NULL;
    vnode_t *f = node_new(name, false, parent);
    f->content = kstrdup("");
    f->size = 0;
    return f;
}

vnode_t *vfs_find(vnode_t *parent, const char *name) {
    if (!parent) return NULL;
    for (int i = 0; i < parent->child_count; i++)
        if (kstrcmp(parent->children[i]->name, name) == 0) return parent->children[i];
    return NULL;
}

void vfs_remove(vnode_t *node) {
    if (!node || !node->parent) return;
    vnode_t *p = node->parent;
    int i = 0;
    while (i < p->child_count && p->children[i] != node) i++;
    if (i == p->child_count) return;
    for (int j = i; j < p->child_count - 1; j++) p->children[j] = p->children[j + 1];
    p->child_count--;
    /* leak children of a removed dir for simplicity; prototype scope */
    kfree(node->content);
    kfree(node);
}

bool vfs_move(vnode_t *node, vnode_t *newdir) {
    if (!node || !node->parent || !newdir || !newdir->is_dir) return false;
    if (node == newdir || node->parent == newdir) return false;
    if (newdir->child_count >= VFS_MAX_CHILDREN) return false;
    for (vnode_t *a = newdir; a; a = a->parent) if (a == node) return false;   /* no cycles */
    for (int i = 0; i < newdir->child_count; i++)
        if (kstrcmp(newdir->children[i]->name, node->name) == 0) return false; /* name clash */
    vnode_t *p = node->parent;
    int i = 0;
    while (i < p->child_count && p->children[i] != node) i++;
    if (i == p->child_count) return false;
    for (int j = i; j < p->child_count - 1; j++) p->children[j] = p->children[j + 1];
    p->child_count--;
    node->parent = newdir;
    newdir->children[newdir->child_count++] = node;
    return true;
}

bool vfs_rename(vnode_t *node, const char *name) {
    if (!node || !node->parent || !name[0]) return false;
    vnode_t *p = node->parent;
    for (int i = 0; i < p->child_count; i++)
        if (p->children[i] != node && kstrcmp(p->children[i]->name, name) == 0) return false; /* clash */
    int i = 0; for (; name[i] && i < VFS_NAME_MAX - 1; i++) node->name[i] = name[i];
    node->name[i] = 0;
    return true;
}

static void mkfile(vnode_t *dir, const char *name, const char *content) {
    vnode_t *f = vfs_create(dir, name);
    vfs_set_content(f, content);
}

void vfs_init(void) {
    if (g_ready) return;
    g_ready = true;

    g_root = node_new("", true, NULL);

    vnode_t *home = vfs_mkdir(g_root, "home");
    vnode_t *user = vfs_mkdir(home, "user");
    mkfile(user, "readme.txt",
       "Welcome to Osmium OS!\n\n"
       "A small but real operating system:\n"
       " - boots via Limine into 64-bit long mode\n"
       " - software desktop + window manager\n"
       " - PS/2 keyboard and mouse\n"
       " - a terminal with a spinning ASCII donut\n"
       " - Notes, a Python interpreter, and a Calculator\n\n"
       "Open the Python app and press Ctrl+R to run code.\n");
    mkfile(user, "notes.txt",
       "TODO\n----\n[x] graphics\n[x] the donut\n[x] mini-python\n[ ] real disk fs\n");
    vfs_mkdir(user, "notes");

    vnode_t *scripts = vfs_mkdir(user, "scripts");
    mkfile(scripts, "hello.py",
       "# a tiny Python program\n"
       "def fib(n):\n"
       "    if n < 2:\n"
       "        return n\n"
       "    return fib(n - 1) + fib(n - 2)\n"
       "\n"
       "for i in range(10):\n"
       "    print(i, fib(i))\n"
       "\n"
       "print(\"sum 1..100 =\", sum(range(101)))\n");
    mkfile(scripts, "squares.py",
       "squares = [i * i for i in range(8)]\n"
       "print(squares)\n");

    vnode_t *etc = vfs_mkdir(g_root, "etc");
    mkfile(etc, "motd", "Osmium OS - have fun hacking on the kernel.\n");
    mkfile(etc, "hostname", "osmium\n");

    mkfile(g_root, "about.txt", "Osmium OS " OS_VERSION "\nA hobby OS prototype.\n");
}

vnode_t *vfs_root(void) { return g_root; }

int vfs_file_size(const vnode_t *n) {
    if (!n || n->is_dir || !n->content) return 0;
    return n->size;
}
