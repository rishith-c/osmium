#include "theme.h"

int g_theme_index = 0;

const theme_t theme_table[THEME_COUNT] = {
    /* name        title_focus      title_blur      win_border      title_text */
    { "Dark Blue", RGB(38, 92, 168), RGB(86, 86, 96), RGB(18, 18, 24), RGB(240, 240, 245),
      /* taskbar_bg     taskbar_top     btn_bg          btn_hover       btn_text */
      RGB(24, 26, 34), RGB(60, 64, 80), RGB(44, 48, 62), RGB(64, 70, 92), RGB(230, 232, 240),
      /* menu_bg        menu_hover */
      RGB(34, 38, 50), RGB(58, 96, 168) },

    { "Light",     RGB(210, 216, 230), RGB(196, 200, 210), RGB(140, 146, 158), RGB(28, 32, 42),
      RGB(222, 225, 233), RGB(150, 156, 172), RGB(202, 206, 216), RGB(176, 188, 214), RGB(28, 32, 42),
      RGB(236, 238, 244), RGB(150, 180, 235) },

    { "Midnight",  RGB(78, 42, 122), RGB(48, 48, 70), RGB(10, 10, 16), RGB(234, 228, 246),
      RGB(14, 12, 22), RGB(60, 42, 92), RGB(34, 28, 50), RGB(66, 48, 96), RGB(224, 218, 236),
      RGB(22, 16, 34), RGB(104, 60, 156) },

    { "Forest",    RGB(40, 112, 70), RGB(66, 80, 68), RGB(14, 24, 16), RGB(232, 244, 232),
      RGB(16, 28, 18), RGB(50, 82, 56), RGB(34, 52, 38), RGB(56, 94, 64), RGB(224, 236, 224),
      RGB(22, 36, 24), RGB(58, 132, 80) },
};
