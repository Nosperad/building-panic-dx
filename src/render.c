/* Affichage : l'image 640x480 du jeu est convertie en couleurs et affichée avec SDL2,
 * en plein écran 4/3 (bandes noires), synchronisée sur l'écran. */
#include "bp.h"
#include <SDL.h>
#include <string.h>
#include <stdlib.h>
#include <SDL_syswm.h>

HWND g_hwnd;
static SDL_Window *g_win;
static SDL_Renderer *g_ren;
static SDL_Texture *g_tex;
static uint32_t g_rgb[640 * 480];
static int g_failed;
static void presenter(void);

static int SDLCALL drop_events(void *u, SDL_Event *e) { return 0; }   /* le jeu gère ses messages lui-même */

void window_setup(HWND hwnd) {
    g_hwnd = hwnd;
    SetWindowTextA(hwnd, BP_NOM " " BP_VERSION);
    if (g_cfg.windowed) {
        RECT r = { 0, 0, 1280, 960 };
        SetWindowLongA(hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        SetWindowPos(hwnd, HWND_NOTOPMOST, 100, 60, r.right - r.left, r.bottom - r.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    } else {
        MONITORINFO mi = { sizeof mi };
        GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi);
        SetWindowLongA(hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowLongA(hwnd, GWL_EXSTYLE, GetWindowLongA(hwnd, GWL_EXSTYLE) & ~WS_EX_TOPMOST);
        SetWindowPos(hwnd, HWND_NOTOPMOST, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
}

static int init_sdl(void) {
    if (g_failed) return 0;
    if (g_ren) return 1;
    if (!g_hwnd) return 0;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, g_cfg.smooth ? "linear" : "nearest");
    SDL_SetHint(SDL_HINT_WINDOWS_DISABLE_THREAD_NAMING, "1");
    /* Direct3D 11 plutôt que l'ancien Direct3D 9 : plus fiable sur les Windows et pilotes récents
     * (Direct3D 9 en plein écran peut bloquer certains pilotes). Repli automatique si indisponible. */
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "direct3d11");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) { bp_log("SDL vidéo : %s", SDL_GetError()); g_failed = 1; return 0; }
    SDL_SetEventFilter(drop_events, NULL);
    g_win = SDL_CreateWindowFrom(g_hwnd);
    if (!g_win) { bp_log("SDL fenêtre : %s", SDL_GetError()); g_failed = 1; return 0; }
    bp_log("Création du rendu...");
    Uint32 fl = SDL_RENDERER_ACCELERATED | (g_cfg.vsync ? SDL_RENDERER_PRESENTVSYNC : 0);
    g_ren = SDL_CreateRenderer(g_win, -1, fl);
    if (!g_ren) { bp_log("SDL rendu accéléré indisponible (%s), rendu logiciel", SDL_GetError());
                  g_ren = SDL_CreateRenderer(g_win, -1, SDL_RENDERER_SOFTWARE); }
    if (!g_ren) { bp_log("SDL rendu : %s", SDL_GetError()); g_failed = 1; return 0; }
    g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 640, 480);
    SDL_RendererInfo ri; SDL_GetRendererInfo(g_ren, &ri);
    int w, h; SDL_GetRendererOutputSize(g_ren, &w, &h);
    bp_log("Rendu : %s, %dx%d, vsync=%d", ri.name, w, h, g_cfg.vsync);
    SDL_ShowCursor(SDL_DISABLE);
    return 1;
}

/* outil de diagnostic : les 2 dernières secondes d'image sont gardées en mémoire ;
   Ctrl+F12 les enregistre dans %TEMP%\bp_frames (à presser juste APRÈS avoir vu le problème) */
#define RING 120
static uint8_t *g_ring; static PALETTEENTRY g_ringpal[RING][256]; static int g_ringpos;
static void ring_store(const uint8_t *pix, int pitch, const PALETTEENTRY *pal) {
    if (!g_ring) { g_ring = (uint8_t *)malloc((size_t)RING * 640 * 480); if (!g_ring) return; }
    uint8_t *d = g_ring + (size_t)(g_ringpos % RING) * 640 * 480;
    for (int y = 0; y < 480; y++) memcpy(d + y * 640, pix + y * pitch, 640);
    if (pal) memcpy(g_ringpal[g_ringpos % RING], pal, sizeof g_ringpal[0]);
    g_ringpos++;
}
static DWORD WINAPI ring_dump_thread(void *arg) {
    uint8_t *copy = (uint8_t *)arg; PALETTEENTRY (*pals)[256] = (void *)(copy + (size_t)RING * 640 * 480);
    char dir[MAX_PATH]; GetTempPathA(MAX_PATH, dir); strcat(dir, "bp_frames"); CreateDirectoryA(dir, NULL);
    for (int i = 0; i < RING; i++) {
        char p[MAX_PATH]; wsprintfA(p, "%s\\g%03d.bmp", dir, i);
        HANDLE f = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (f == INVALID_HANDLE_VALUE) continue;
        BITMAPFILEHEADER fh = { 0x4D42, 54 + 1024 + 640 * 480, 0, 0, 54 + 1024 };
        BITMAPINFOHEADER ih = { 40, 640, -480, 1, 8, BI_RGB, 640 * 480, 0, 0, 256, 0 };
        RGBQUAD q[256]; for (int c = 0; c < 256; c++) { q[c].rgbRed = pals[i][c].peRed; q[c].rgbGreen = pals[i][c].peGreen; q[c].rgbBlue = pals[i][c].peBlue; q[c].rgbReserved = 0; }
        DWORD w; WriteFile(f, &fh, 14, &w, NULL); WriteFile(f, &ih, 40, &w, NULL); WriteFile(f, q, 1024, &w, NULL);
        WriteFile(f, copy + (size_t)i * 640 * 480, 640 * 480, &w, NULL); CloseHandle(f);
    }
    free(copy); bp_log("2 secondes d'images enregistrées (g000 = la plus ancienne)");
    MessageBeep(MB_ICONASTERISK);
    return 0;
}
static void debug_dump_frames(void) {
    static int prev = 0;
    int k = (GetAsyncKeyState(VK_F12) & 0x8000) && (GetAsyncKeyState(VK_CONTROL) & 0x8000);
    if (k && !prev && g_ring && g_ringpos >= RING) {
        uint8_t *copy = (uint8_t *)malloc((size_t)RING * 640 * 480 + sizeof g_ringpal);
        if (copy) {   /* remise dans l'ordre chronologique */
            PALETTEENTRY (*pals)[256] = (void *)(copy + (size_t)RING * 640 * 480);
            for (int i = 0; i < RING; i++) { int src = (g_ringpos + i) % RING;
                memcpy(copy + (size_t)i * 640 * 480, g_ring + (size_t)src * 640 * 480, 640 * 480); memcpy(pals[i], g_ringpal[src], sizeof g_ringpal[0]); }
            CloseHandle(CreateThread(NULL, 0, ring_dump_thread, copy, 0, NULL));
        }
    }
    prev = k;
}

static uint32_t *g_rgb_propre, s_lut[256];
const uint32_t *render_lut(void) { return s_lut; }   /* couleurs de la dernière image du jeu */
void render_frame(const uint8_t *pix, int pitch, const PALETTEENTRY *pal) {
    uint32_t lut[256];
    for (int i = 0; i < 256; i++) lut[i] = pal ? (0xFF000000u | (pal[i].peRed << 16) | (pal[i].peGreen << 8) | pal[i].peBlue) : 0xFF000000u | (i * 0x010101);
    for (int y = 0; y < 480; y++) { const uint8_t *s = pix + y * pitch; uint32_t *d = g_rgb + y * 640;
        for (int x = 0; x < 640; x++) d[x] = lut[s[x]]; }
    hud_contour_couleurs(g_rgb);                     /* NOUVEAU : contour léger des scores (partie.c) */
    pads_frame(g_rgb);
    {   /* copie de l'image du jeu sans les textes ajoutés (messages posés dessus en ligne) */
        static uint32_t *propre;                   /* utile seulement en ligne (messages d'attente) */
        if (bp_en_ligne_actif() && !propre) propre = malloc(640 * 480 * 4);
        if (propre && bp_en_ligne_actif()) { memcpy(propre, g_rgb, 640 * 480 * 4); g_rgb_propre = propre; }
        else g_rgb_propre = NULL;
    }
    memcpy(s_lut, lut, sizeof s_lut);
    interface_dessiner(g_rgb, lut);   /* textes ajoutés (menu titre en police du jeu) */
#ifndef BP_FINAL
    ring_store(pix, pitch, pal);   /* OUTIL DE TEST : Ctrl+F12 (absent de la version finale) */
    bp_rejeu_image(pix, pitch, pal);   /* OUTIL DE TEST : rejeu (rejeu.c) */
    debug_dump_frames();
#endif
    bp_en_ligne_image(pix, pitch, pal);   /* mode en ligne : empreinte, image suivante */
    if (!init_sdl()) return;
    SDL_UpdateTexture(g_tex, NULL, g_rgb, 640 * 4);
    presenter();
}

const uint32_t *render_image(void) { return g_rgb_propre ? g_rgb_propre : g_rgb; }
/* image 640x480 déjà en couleurs (écrans de connexion, interface.c) */
void render_rgb(const uint32_t *rgb) {
    if (!init_sdl()) return;
    SDL_UpdateTexture(g_tex, NULL, rgb, 640 * 4);
    presenter();
}

static void presenter(void) {
    /* NOUVEAU : en ligne, fenêtre du jeu en arrière-plan (Alt+Tab, touche Windows) : on n'affiche
       pas. L'affichage d'une fenêtre cachée peut bloquer le jeu, qui n'envoyait plus ses touches à
       l'autre PC : celui-ci attendait (clignotements) et voyait tard « JOUEUR ABSENT ». */
    if (bp_en_ligne_actif() && !g_cfg.windowed && !*(volatile int *)0x0045E5D4) return;
    int w, h; SDL_GetRendererOutputSize(g_ren, &w, &h);
    SDL_Rect dst; int dw, dh;
    if (g_cfg.integer_scale && w >= 640 && h >= 480) { int k = w / 640 < h / 480 ? w / 640 : h / 480; dw = 640 * k; dh = 480 * k; }
    else if (w * 3 >= h * 4) { dh = h; dw = h * 4 / 3; } else { dw = w; dh = w * 3 / 4; }
    dst.x = (w - dw) / 2; dst.y = (h - dh) / 2; dst.w = dw; dst.h = dh;
    SDL_SetRenderDrawColor(g_ren, 0, 0, 0, 255);
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, &dst);
    SDL_RenderPresent(g_ren);
}
