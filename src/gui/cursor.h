#ifndef OSMIUM_CURSOR_H
#define OSMIUM_CURSOR_H

#define CURSOR_W 12
#define CURSOR_H 19

/* 'X' = outline (black), '.' = fill (white), ' ' = transparent. */
static const char *const cursor_bitmap[CURSOR_H] = {
    "X           ",
    "XX          ",
    "X.X         ",
    "X..X        ",
    "X...X       ",
    "X....X      ",
    "X.....X     ",
    "X......X    ",
    "X.......X   ",
    "X........X  ",
    "X.....XXXXX ",
    "X..X..X     ",
    "X.X X..X    ",
    "XX   X..X   ",
    "X    X..X   ",
    "      X..X  ",
    "      X..X  ",
    "       XX   ",
    "            ",
};

#endif /* OSMIUM_CURSOR_H */
