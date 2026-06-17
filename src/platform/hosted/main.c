/*
 * Hosted platform backend: runs the exact same Osmium GUI/terminal/app code on
 * macOS or Linux inside an SDL2 window. This is the instantly-runnable demo and
 * the way the shared core is verified; the bare-metal target is the real OS.
 */
#include <SDL2/SDL.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "desktop.h"
#include "input.h"
#include "surface.h"
#include "clock.h"

/* --- libc shim implementing the mem.h contract the core relies on --- */
void *kmalloc(size_t n) { return malloc(n); }
void  kfree(void *p) { free(p); }
void *kmemset(void *d, int v, size_t n) { return memset(d, v, n); }
void *kmemcpy(void *d, const void *s, size_t n) { return memcpy(d, s, n); }
size_t kstrlen(const char *s) { return strlen(s); }
int    kstrcmp(const char *a, const char *b) { return strcmp(a, b); }
char  *kstrcpy(char *d, const char *s) { return strcpy(d, s); }

int clock_now(clock_time_t *t) {
    time_t now = time(NULL);
    struct tm lt;
    localtime_r(&now, &lt);
    t->year = lt.tm_year + 1900; t->month = lt.tm_mon + 1; t->day = lt.tm_mday;
    t->hour = lt.tm_hour; t->min = lt.tm_min; t->sec = lt.tm_sec;
    return 1;
}

#define SCREEN_W 1024
#define SCREEN_H 660

static int map_key(SDL_Keycode k) {
    switch (k) {
    case SDLK_RETURN: case SDLK_KP_ENTER: return KEY_ENTER;
    case SDLK_BACKSPACE: return KEY_BACKSPACE;
    case SDLK_TAB: return KEY_TAB;
    case SDLK_LALT: case SDLK_RALT: return KEY_ALT;
    case SDLK_ESCAPE: return KEY_ESC;
    case SDLK_LEFT: return KEY_LEFT;
    case SDLK_RIGHT: return KEY_RIGHT;
    case SDLK_UP: return KEY_UP;
    case SDLK_DOWN: return KEY_DOWN;
    case SDLK_DELETE: return KEY_DELETE;
    case SDLK_HOME: return KEY_HOME;
    case SDLK_END: return KEY_END;
    case SDLK_F1: return KEY_F1;
    case SDLK_F2: return KEY_F2;
    case SDLK_F3: return KEY_F3;
    case SDLK_F4: return KEY_F4;
    case SDLK_F5: return KEY_F5;
    case SDLK_F6: return KEY_F6;
    case SDLK_F7: return KEY_F7;
    default: return 0;
    }
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow(
        "Osmium OS (hosted)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        SCREEN_W, SCREEN_H, SDL_WINDOW_SHOWN);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_STREAMING, SCREEN_W, SCREEN_H);
    SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
    SDL_StartTextInput();

    uint32_t *fb = (uint32_t *)malloc((size_t)SCREEN_W * SCREEN_H * 4);
    surface_t screen = { fb, SCREEN_W, SCREEN_H, SCREEN_W };

    desktop_init(SCREEN_W, SCREEN_H);

    int running = 1;
    Uint64 prev = SDL_GetPerformanceCounter();
    double freq = (double)SDL_GetPerformanceFrequency();

    /* headless screenshot mode: OSMIUM_SHOT=path env runs N frames then dumps */
    const char *shot = getenv("OSMIUM_SHOT");
    int shot_frames = shot ? 90 : -1;

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            input_event_t ev;
            memset(&ev, 0, sizeof(ev));
            switch (e.type) {
            case SDL_QUIT: running = 0; break;
            case SDL_MOUSEMOTION:
                ev.type = EV_MOUSE_MOVE; ev.mx = e.motion.x; ev.my = e.motion.y;
                desktop_handle_event(&ev); break;
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                ev.type = EV_MOUSE_BUTTON;
                ev.mx = e.button.x; ev.my = e.button.y;
                ev.pressed = (e.type == SDL_MOUSEBUTTONDOWN);
                ev.button = (e.button.button == SDL_BUTTON_RIGHT) ? MOUSE_RIGHT
                          : (e.button.button == SDL_BUTTON_MIDDLE) ? MOUSE_MIDDLE
                          : MOUSE_LEFT;
                desktop_handle_event(&ev); break;
            case SDL_KEYDOWN: {
                SDL_Keycode sym = e.key.keysym.sym;
                int k = map_key(sym);
                if (k) { ev.type = EV_KEY_DOWN; ev.key = k; desktop_handle_event(&ev); }
                else if ((e.key.keysym.mod & KMOD_CTRL) && sym >= 'a' && sym <= 'z') {
                    ev.type = EV_KEY_DOWN;
                    ev.ch = (char)(sym - 'a' + 1);   /* Ctrl+A..Z -> 1..26 */
                    ev.key = ev.ch;
                    desktop_handle_event(&ev);
                }
                break;
            }
            case SDL_KEYUP: {                 /* needed so Alt releases (Alt+Tab) */
                int k = map_key(e.key.keysym.sym);
                if (k == KEY_ALT) { ev.type = EV_KEY_UP; ev.key = KEY_ALT; desktop_handle_event(&ev); }
                break;
            }
            case SDL_TEXTINPUT:
                ev.type = EV_KEY_DOWN; ev.ch = e.text.text[0]; ev.key = e.text.text[0];
                desktop_handle_event(&ev); break;
            }
        }

        Uint64 now = SDL_GetPerformanceCounter();
        double dt = (now - prev) / freq;
        prev = now;
        if (dt > 0.1) dt = 0.1;

        desktop_update(dt);
        desktop_render(&screen);

        SDL_UpdateTexture(tex, NULL, fb, SCREEN_W * 4);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);

        if (shot_frames >= 0 && --shot_frames == 0) {
            SDL_Surface *s = SDL_CreateRGBSurfaceWithFormatFrom(
                fb, SCREEN_W, SCREEN_H, 32, SCREEN_W * 4, SDL_PIXELFORMAT_ARGB8888);
            SDL_SaveBMP(s, shot);
            SDL_FreeSurface(s);
            running = 0;
        }
    }

    free(fb);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
