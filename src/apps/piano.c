#include "piano.h"
#include "gfx.h"
#include "mem.h"
#include "sound.h"

#define PIANO_W 560
#define PIANO_H 220

#define KB_TOP    40            /* keyboard starts below the label strip */
#define WHITE_N   15            /* ~2 octaves of white keys (C4..C6)     */
#define NOTE_MS   0.25          /* note sustain in seconds (~250 ms)     */

#define C_BG      rgb(28, 30, 40)
#define C_LABEL   rgb(232, 234, 242)
#define C_NOTE    rgb(150, 200, 250)
#define C_WHITE   rgb(244, 244, 240)
#define C_WHITE_L rgb(150, 200, 250)   /* lit white key            */
#define C_BLACK   rgb(24, 24, 30)
#define C_BLACK_L rgb(70, 110, 170)    /* lit black key            */
#define C_EDGE    rgb(60, 62, 74)

/*
 * Twelve semitones repeat from C. is_black[] marks the black keys; for the
 * naturals, white_index advances. We lay out two octaves plus a final C.
 */
static const int IS_BLACK[12] = { 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0 };
/*            C  C# D  D# E  F  F# G  G# A  A# B */

static const char *const NOTE_NAMES[12] = {
    "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

/* Frequencies (Hz) for C4..B5, then C6, in semitone order. 26 keys total. */
static const int NOTE_HZ[26] = {
    262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494,  /* octave 4 */
    523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988,  /* octave 5 */
    1047, 0                                                       /* C6       */
};

typedef struct {
    double note_off;     /* seconds remaining before sound_off()        */
    int    lit;          /* semitone index currently lit, or -1         */
    char   name[8];      /* current note name, e.g. "C#5"               */
} piano_state_t;

/* Number of semitones we expose (until we run past the last white key). */
static int semitone_count(void) {
    /* 15 white keys span 15 naturals; the matching count of semitones is the
     * index just past the 15th natural. Walk and count. */
    int whites = 0, i = 0;
    while (whites < WHITE_N) {
        if (!IS_BLACK[i % 12]) whites++;
        if (whites >= WHITE_N) break;
        i++;
    }
    return i + 1;
}

/* Octave number for a semitone index (C4 == index 0). */
static int octave_of(int semi) {
    return 4 + semi / 12;
}

/* White-key geometry derived from the content surface. */
static int white_w(const surface_t *s) {
    int w = s->width / WHITE_N;
    return w < 1 ? 1 : w;
}

/* x of the n-th white key (0-based). */
static int white_x(const surface_t *s, int n) {
    return n * white_w(s);
}

/* The white-key ordinal for a given semitone index. */
static int white_ordinal(int semi) {
    int n = 0;
    for (int i = 0; i < semi; i++)
        if (!IS_BLACK[i % 12]) n++;
    return n;
}

static void set_name(piano_state_t *st, int semi) {
    const char *nm = NOTE_NAMES[semi % 12];
    int o = 0;
    while (nm[o]) { st->name[o] = nm[o]; o++; }
    st->name[o++] = (char)('0' + octave_of(semi));
    st->name[o] = 0;
}

static void play(piano_state_t *st, int semi) {
    int hz = NOTE_HZ[semi];
    if (hz <= 0) return;
    sound_tone(hz);
    st->note_off = NOTE_MS;
    st->lit = semi;
    set_name(st, semi);
}

/* Hit-test a content-relative point. Black keys overlap on top, so test them
 * first. Returns a semitone index or -1. */
static int key_at(const surface_t *s, int px, int py) {
    if (py < KB_TOP || py >= s->height) return -1;
    int n = semitone_count();
    int ww = white_w(s);
    int bw = (ww * 3) / 5;             /* black key narrower than white  */
    int bh = (s->height - KB_TOP) * 3 / 5;

    /* Black keys first (drawn on top). */
    if (py < KB_TOP + bh) {
        for (int i = 0; i < n; i++) {
            if (!IS_BLACK[i % 12]) continue;
            int wo = white_ordinal(i);          /* sits after this white */
            int bx = white_x(s, wo) - bw / 2;    /* centered on the gap   */
            if (px >= bx && px < bx + bw) return i;
        }
    }

    /* White keys. */
    for (int i = 0; i < n; i++) {
        if (IS_BLACK[i % 12]) continue;
        int wo = white_ordinal(i);
        int x = white_x(s, wo);
        if (px >= x && px < x + ww) return i;
    }
    return -1;
}

/* Map a typed character to a semitone, or -1. Two rows like a tracker:
 * white naturals on the home row, black accidentals on the row above. */
static int key_for_char(char c) {
    switch (c) {
        /* White: C  D  E  F  G  A  B  C  D  E */
        case 'a': return 0;   /* C4  */
        case 's': return 2;   /* D4  */
        case 'd': return 4;   /* E4  */
        case 'f': return 5;   /* F4  */
        case 'g': return 7;   /* G4  */
        case 'h': return 9;   /* A4  */
        case 'j': return 11;  /* B4  */
        case 'k': return 12;  /* C5  */
        case 'l': return 14;  /* D5  */
        case ';': return 16;  /* E5  */
        /* Black: C# D# -  F# G# A# -  C# D# */
        case 'w': return 1;   /* C#4 */
        case 'e': return 3;   /* D#4 */
        case 't': return 6;   /* F#4 */
        case 'y': return 8;   /* G#4 */
        case 'u': return 10;  /* A#4 */
        case 'o': return 13;  /* C#5 */
        case 'p': return 15;  /* D#5 */
        default:  return -1;
    }
}

static void piano_update(window_t *w, double dt) {
    piano_state_t *st = (piano_state_t *)w->user;
    if (st->note_off > 0.0) {
        st->note_off -= dt;
        if (st->note_off <= 0.0) {
            st->note_off = 0.0;
            st->lit = -1;
            sound_off();
        }
    }
}

static void piano_event(window_t *w, const input_event_t *ev) {
    piano_state_t *st = (piano_state_t *)w->user;
    if (ev->type == EV_MOUSE_BUTTON && ev->button == MOUSE_LEFT && ev->pressed) {
        int semi = key_at(&w->content, ev->mx, ev->my);
        if (semi >= 0) play(st, semi);
    } else if (ev->type == EV_KEY_DOWN && ev->ch) {
        int semi = key_for_char(ev->ch);
        if (semi >= 0 && semi < (int)ARRAY_LEN(NOTE_HZ)) play(st, semi);
    }
}

static void piano_draw(window_t *w) {
    piano_state_t *st = (piano_state_t *)w->user;
    surface_t *s = &w->content;
    gfx_clear(s, C_BG);

    /* Label strip. */
    gfx_text(s, 10, 8, "Piano", C_LABEL);
    if (st->lit >= 0) {
        gfx_text(s, 90, 8, "Note:", C_LABEL);
        gfx_text(s, 90 + 6 * FONT_W, 8, st->name, C_NOTE);
    } else {
        gfx_text(s, 90, 8, "a s d f g h j k l  /  w e t y u o p", C_EDGE);
    }

    int n = semitone_count();
    int ww = white_w(s);
    int kb_h = s->height - KB_TOP;
    int bw = (ww * 3) / 5;
    int bh = kb_h * 3 / 5;

    /* White keys first. */
    for (int i = 0; i < n; i++) {
        if (IS_BLACK[i % 12]) continue;
        int wo = white_ordinal(i);
        int x = white_x(s, wo);
        uint32_t col = (st->lit == i) ? C_WHITE_L : C_WHITE;
        gfx_fill_rect(s, x, KB_TOP, ww - 1, kb_h, col);
        gfx_rect(s, x, KB_TOP, ww - 1, kb_h, C_EDGE);
    }

    /* Black keys on top. */
    for (int i = 0; i < n; i++) {
        if (!IS_BLACK[i % 12]) continue;
        int wo = white_ordinal(i);
        int bx = white_x(s, wo) - bw / 2;
        uint32_t col = (st->lit == i) ? C_BLACK_L : C_BLACK;
        gfx_fill_rect(s, bx, KB_TOP, bw, bh, col);
        gfx_rect(s, bx, KB_TOP, bw, bh, C_EDGE);
    }
}

static void piano_close(window_t *w) {
    if (w->user) {
        kfree(w->user);
        w->user = NULL;
    }
}

window_t *piano_window_create(int x, int y) {
    window_t *w = window_create("Piano", PIANO_W, PIANO_H, x, y);
    if (!w) return NULL;

    piano_state_t *st = (piano_state_t *)kmalloc(sizeof(piano_state_t));
    if (!st) {
        window_destroy(w);
        return NULL;
    }
    kmemset(st, 0, sizeof(*st));
    st->lit = -1;

    w->user = st;
    w->on_event = piano_event;
    w->on_update = piano_update;
    w->on_draw = piano_draw;
    w->on_close = piano_close;
    return w;
}
