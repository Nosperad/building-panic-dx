/* DirectDraw 7 réimplémenté en logiciel (8 bits palettisé), juste ce dont Building Panic a besoin.
 * Le jeu dessine dans des surfaces en mémoire ; à chaque Flip, l'image est envoyée à render_frame(). */
#include "bp.h"
#include <stdlib.h>
#include <string.h>

#define S_OK_ 0
typedef struct Pal Pal;
typedef struct Surf Surf;

struct Pal { void **vt; LONG ref; PALETTEENTRY e[256]; };
struct Surf {
    void **vt; LONG ref;
    int w, h, pitch;
    uint8_t *px;
    HBITMAP dib; HDC dc;
    Pal *pal;
    int has_key; uint8_t key;
    int primary; Surf *back;
};
typedef struct { void **vt; LONG ref; HWND hwnd; } DD;

static Pal *g_pal_primary;
#define MAXSURF 512
static Surf *g_surfs[MAXSURF];

static void log_once(const char *iface, int slot) {
    static uint8_t seen[3][64];
    int i = iface[0] == 'D' ? 0 : iface[0] == 'S' ? 1 : 2;
    if (slot < 64 && !seen[i][slot]) { seen[i][slot] = 1; bp_log("DirectDraw : %s méthode %d non gérée (ignorée)", iface, slot); }
}

/* ===================== palette ===================== */
static HRESULT WINAPI P_QI(Pal *p, REFIID r, void **o) { *o = p; p->ref++; return 0; }
static ULONG WINAPI P_AddRef(Pal *p) { return ++p->ref; }
static ULONG WINAPI P_Release(Pal *p) { LONG r = --p->ref; if (r <= 0 && p != g_pal_primary) { free(p); return 0; } return r < 0 ? 0 : r; }
static HRESULT WINAPI P_GetCaps(Pal *p, DWORD *c) { *c = DDPCAPS_8BIT | DDPCAPS_ALLOW256; return 0; }
static HRESULT WINAPI P_GetEntries(Pal *p, DWORD f, DWORD start, DWORD n, PALETTEENTRY *e) {
    if (start + n > 256) n = 256 - start; memcpy(e, p->e + start, n * 4); return 0; }
static HRESULT WINAPI P_Initialize(Pal *p, void *a, DWORD b, void *c) { return 0; }
static HRESULT WINAPI P_SetEntries(Pal *p, DWORD f, DWORD start, DWORD n, PALETTEENTRY *e) {
    if (start + n > 256) n = 256 - start; memcpy(p->e + start, e, n * 4); return 0; }
static void *PAL_VT[] = { P_QI, P_AddRef, P_Release, P_GetCaps, P_GetEntries, P_Initialize, P_SetEntries };

/* ===================== surfaces ===================== */
static void surf_alloc(Surf *s, int w, int h) {
    s->w = w; s->h = h; s->pitch = (w + 3) & ~3;
    struct { BITMAPINFOHEADER h; RGBQUAD c[256]; } bi;
    memset(&bi, 0, sizeof bi);
    bi.h.biSize = sizeof bi.h; bi.h.biWidth = w; bi.h.biHeight = -h; bi.h.biPlanes = 1; bi.h.biBitCount = 8; bi.h.biClrUsed = 256;
    void *bits = NULL;
    s->dib = CreateDIBSection(NULL, (BITMAPINFO*)&bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (s->dib) s->px = bits; else s->px = calloc(1, s->pitch * h);
    if (s->px) memset(s->px, 0, s->pitch * h);
    for (int i = 0; i < MAXSURF; i++) if (!g_surfs[i]) { g_surfs[i] = s; break; }
}
static void surf_free(Surf *s) {
    for (int i = 0; i < MAXSURF; i++) if (g_surfs[i] == s) g_surfs[i] = NULL;
    if (s->dc) DeleteDC(s->dc);
    if (s->dib) DeleteObject(s->dib); else free(s->px);
    if (s->pal) P_Release(s->pal);
    free(s);
}
int ddraw_is_surface_dc(HDC dc, uint8_t **bits, int *w, int *h, int *pitch, const PALETTEENTRY **pal) {
    if (!dc) return 0;
    for (int i = 0; i < MAXSURF; i++) { Surf *s = g_surfs[i];
        if (s && s->dc == dc) { *bits = s->px; *w = s->w; *h = s->h; *pitch = s->pitch;
            Pal *p = s->pal ? s->pal : g_pal_primary; *pal = p ? p->e : NULL; return 1; } }
    return 0;
}

static HRESULT WINAPI S_QI(Surf *s, REFIID r, void **o) { *o = s; s->ref++; return 0; }
static ULONG WINAPI S_AddRef(Surf *s) { return ++s->ref; }
static ULONG WINAPI S_Release(Surf *s) {
    LONG r = --s->ref;
    if (r <= 0) { if (s->back) S_Release(s->back); surf_free(s); return 0; }
    return r;
}

typedef struct { int l, t, r, b; } R;
static R rect_or_full(const RECT *rc, const Surf *s) {
    R r; if (rc) { r.l = rc->left; r.t = rc->top; r.r = rc->right; r.b = rc->bottom; } else { r.l = 0; r.t = 0; r.r = s->w; r.b = s->h; } return r; }

/* copie (avec étirement éventuel, clé de couleur, miroir) */
static void blit(Surf *d, R dr, Surf *s, R sr, int use_key, uint8_t key, int mirror_lr, int mirror_ud) {
    int dw = dr.r - dr.l, dh = dr.b - dr.t, sw = sr.r - sr.l, sh = sr.b - sr.t;
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;
    for (int y = 0; y < dh; y++) {
        int dy = dr.t + y; if (dy < 0 || dy >= d->h) continue;
        int sy = sr.t + (mirror_ud ? (dh - 1 - y) : y) * sh / dh; if (sy < 0 || sy >= s->h) continue;
        uint8_t *drow = d->px + dy * d->pitch; const uint8_t *srow = s->px + sy * s->pitch;
        if (dw == sw && !mirror_lr && !use_key) {   /* cas courant rapide */
            int x0 = dr.l, sx0 = sr.l, n = dw;
            if (x0 < 0) { sx0 -= x0; n += x0; x0 = 0; }
            if (sx0 < 0) { x0 -= sx0; n += sx0; sx0 = 0; }
            if (x0 + n > d->w) n = d->w - x0;
            if (sx0 + n > s->w) n = s->w - sx0;
            if (n > 0) memcpy(drow + x0, srow + sx0, n);
            continue;
        }
        for (int x = 0; x < dw; x++) {
            int dx = dr.l + x; if (dx < 0 || dx >= d->w) continue;
            int sx = sr.l + (mirror_lr ? (dw - 1 - x) : x) * sw / dw; if (sx < 0 || sx >= s->w) continue;
            uint8_t c = srow[sx];
            if (use_key && c == key) continue;
            drow[dx] = c;
        }
    }
}
static void fill(Surf *d, R dr, uint8_t c) {
    if (dr.l < 0) dr.l = 0; if (dr.t < 0) dr.t = 0; if (dr.r > d->w) dr.r = d->w; if (dr.b > d->h) dr.b = d->h;
    for (int y = dr.t; y < dr.b; y++) memset(d->px + y * d->pitch + dr.l, c, dr.r - dr.l > 0 ? dr.r - dr.l : 0);
}

static HRESULT WINAPI S_AddAttachedSurface(Surf *s, void *a) { log_once("Surface", 3); return 0; }
static HRESULT WINAPI S_AddOverlayDirtyRect(Surf *s, void *a) { return 0; }
static HRESULT WINAPI S_Blt(Surf *d, RECT *drc, Surf *s, RECT *src, DWORD flags, DDBLTFX *fx) {
    if (d->primary && d->back) d = d->back;
    R dr = rect_or_full(drc, d);
    if (flags & DDBLT_COLORFILL) { fill(d, dr, fx ? (uint8_t)fx->dwFillColor : 0); return 0; }
    if (!s) return 0;
    if (s->primary && s->back) s = s->back;
    R sr = rect_or_full(src, s);
    int key = 0; uint8_t kv = 0;
    if ((flags & DDBLT_KEYSRC) && s->has_key) { key = 1; kv = s->key; }
    if ((flags & DDBLT_KEYSRCOVERRIDE) && fx) { key = 1; kv = (uint8_t)fx->ddckSrcColorkey.dwColorSpaceLowValue; }
    int mlr = 0, mud = 0;
    if ((flags & DDBLT_DDFX) && fx) { mlr = (fx->dwDDFX & DDBLTFX_MIRRORLEFTRIGHT) != 0; mud = (fx->dwDDFX & DDBLTFX_MIRRORUPDOWN) != 0; }
    blit(d, dr, s, sr, key, kv, mlr, mud);
    return 0;
}
static HRESULT WINAPI S_BltBatch(Surf *s, void *a, DWORD b, DWORD c) { log_once("Surface", 6); return 0; }
static HRESULT WINAPI S_BltFast(Surf *d, DWORD x, DWORD y, Surf *s, RECT *src, DWORD trans) {
    if (d->primary && d->back) d = d->back;
    if (!s) return 0;
    R sr = rect_or_full(src, s);
    R dr = { (int)x, (int)y, (int)x + (sr.r - sr.l), (int)y + (sr.b - sr.t) };
    blit(d, dr, s, sr, (trans & DDBLTFAST_SRCCOLORKEY) && s->has_key, s->key, 0, 0);
    return 0;
}
static HRESULT WINAPI S_DeleteAttachedSurface(Surf *s, DWORD f, void *a) { return 0; }
static HRESULT WINAPI S_EnumAttachedSurfaces(Surf *s, void *ctx, void *cb) { log_once("Surface", 9); return 0; }
static HRESULT WINAPI S_EnumOverlayZOrders(Surf *s, DWORD f, void *c, void *cb) { return 0; }
static HRESULT WINAPI S_Flip(Surf *s, Surf *ovr, DWORD flags) {
    Surf *b = s->back ? s->back : s;
    Pal *p = s->pal ? s->pal : g_pal_primary;
    render_frame(b->px, b->pitch, p ? p->e : NULL);
    return 0;
}
static HRESULT WINAPI S_GetAttachedSurface(Surf *s, DDSCAPS2 *caps, Surf **out) {
    if (s->back) { *out = s->back; s->back->ref++; return 0; }
    *out = NULL; return DDERR_NOTFOUND;
}
static HRESULT WINAPI S_GetBltStatus(Surf *s, DWORD f) { return 0; }
static HRESULT WINAPI S_GetCaps(Surf *s, DDSCAPS2 *c) { memset(c, 0, sizeof *c); c->dwCaps = s->primary ? DDSCAPS_PRIMARYSURFACE : DDSCAPS_OFFSCREENPLAIN; return 0; }
static HRESULT WINAPI S_GetClipper(Surf *s, void **c) { *c = NULL; return DDERR_NOCLIPPERATTACHED; }
static HRESULT WINAPI S_GetColorKey(Surf *s, DWORD f, DDCOLORKEY *k) { if (!s->has_key) return DDERR_NOCOLORKEY; k->dwColorSpaceLowValue = k->dwColorSpaceHighValue = s->key; return 0; }
static HRESULT WINAPI S_GetDC(Surf *s, HDC *out) {
    if (s->primary && s->back) s = s->back;
    if (!s->dib) { *out = NULL; return DDERR_GENERIC; }
    if (!s->dc) { s->dc = CreateCompatibleDC(NULL); SelectObject(s->dc, s->dib); }
    Pal *p = s->pal ? s->pal : g_pal_primary;
    if (p) { RGBQUAD q[256]; for (int i = 0; i < 256; i++) { q[i].rgbRed = p->e[i].peRed; q[i].rgbGreen = p->e[i].peGreen; q[i].rgbBlue = p->e[i].peBlue; q[i].rgbReserved = 0; }
             SetDIBColorTable(s->dc, 0, 256, q); }
    GdiFlush();
    *out = s->dc; return 0;
}
static HRESULT WINAPI S_GetFlipStatus(Surf *s, DWORD f) { return 0; }
static HRESULT WINAPI S_GetOverlayPosition(Surf *s, LONG *x, LONG *y) { return DDERR_NOTAOVERLAYSURFACE; }
static HRESULT WINAPI S_GetPalette(Surf *s, Pal **p) { *p = s->pal ? s->pal : g_pal_primary; if (*p) { (*p)->ref++; return 0; } return DDERR_NOPALETTEATTACHED; }
static HRESULT WINAPI S_GetPixelFormat(Surf *s, DDPIXELFORMAT *pf) {
    memset(pf, 0, sizeof *pf); pf->dwSize = sizeof *pf; pf->dwFlags = DDPF_RGB | DDPF_PALETTEINDEXED8; pf->dwRGBBitCount = 8; return 0; }
static HRESULT WINAPI S_GetSurfaceDesc(Surf *s, DDSURFACEDESC2 *d) {
    Surf *t = (s->primary && s->back) ? s->back : s;
    DWORD sz = d->dwSize ? d->dwSize : sizeof *d; memset(d, 0, sz); d->dwSize = sz;
    d->dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH | DDSD_PITCH | DDSD_PIXELFORMAT;
    d->dwWidth = t->w; d->dwHeight = t->h; d->lPitch = t->pitch;
    S_GetPixelFormat(t, &d->ddpfPixelFormat); S_GetCaps(s, &d->ddsCaps);
    return 0;
}
static HRESULT WINAPI S_Initialize(Surf *s, void *a, void *b) { return DDERR_ALREADYINITIALIZED; }
static HRESULT WINAPI S_IsLost(Surf *s) { return 0; }
static HRESULT WINAPI S_Lock(Surf *s, RECT *rc, DDSURFACEDESC2 *d, DWORD f, HANDLE ev) {
    Surf *t = (s->primary && s->back) ? s->back : s;
    S_GetSurfaceDesc(s, d);
    d->dwFlags |= DDSD_LPSURFACE;
    d->lpSurface = t->px + (rc ? rc->top * t->pitch + rc->left : 0);
    return 0;
}
static HRESULT WINAPI S_ReleaseDC(Surf *s, HDC dc) { GdiFlush(); return 0; }
static HRESULT WINAPI S_Restore(Surf *s) { return 0; }
static HRESULT WINAPI S_SetClipper(Surf *s, void *c) { return 0; }
static HRESULT WINAPI S_SetColorKey(Surf *s, DWORD f, DDCOLORKEY *k) {
    if (!k) { s->has_key = 0; return 0; }
    if (!(f & DDCKEY_SRCBLT)) { static int n; if (n++ < 20) bp_log("SetColorKey type %08X ignoré", (unsigned)f); return 0; }
    s->has_key = 1; s->key = (uint8_t)k->dwColorSpaceLowValue; return 0; }
static HRESULT WINAPI S_SetOverlayPosition(Surf *s, LONG x, LONG y) { return 0; }
static HRESULT WINAPI S_SetPalette(Surf *s, Pal *p) {
    if (p) p->ref++;
    if (s->pal) P_Release(s->pal);
    s->pal = p;
    if (s->primary && p) g_pal_primary = p;
    return 0;
}
static HRESULT WINAPI S_Unlock(Surf *s, RECT *r) { return 0; }
static HRESULT WINAPI S_UpdateOverlay(Surf *s, void *a, void *b, void *c, DWORD d, void *e) { return 0; }
static HRESULT WINAPI S_UpdateOverlayDisplay(Surf *s, DWORD f) { return 0; }
static HRESULT WINAPI S_UpdateOverlayZOrder(Surf *s, DWORD f, void *r) { return 0; }
static HRESULT WINAPI S_GetDDInterface(Surf *s, void **o) { log_once("Surface", 36); *o = NULL; return DDERR_GENERIC; }
static HRESULT WINAPI S_PageLock(Surf *s, DWORD f) { return 0; }
static HRESULT WINAPI S_PageUnlock(Surf *s, DWORD f) { return 0; }
static HRESULT WINAPI S_SetSurfaceDesc(Surf *s, void *d, DWORD f) { log_once("Surface", 39); return 0; }
static HRESULT WINAPI S_SetPrivateData(Surf *s, REFGUID g, void *d, DWORD n, DWORD f) { return 0; }
static HRESULT WINAPI S_GetPrivateData(Surf *s, REFGUID g, void *d, DWORD *n) { return DDERR_NOTFOUND; }
static HRESULT WINAPI S_FreePrivateData(Surf *s, REFGUID g) { return 0; }
static HRESULT WINAPI S_GetUniquenessValue(Surf *s, DWORD *v) { *v = 1; return 0; }
static HRESULT WINAPI S_ChangeUniquenessValue(Surf *s) { return 0; }
static HRESULT WINAPI S_SetPriority(Surf *s, DWORD p) { return 0; }
static HRESULT WINAPI S_GetPriority(Surf *s, DWORD *p) { *p = 0; return 0; }
static HRESULT WINAPI S_SetLOD(Surf *s, DWORD p) { return 0; }
static HRESULT WINAPI S_GetLOD(Surf *s, DWORD *p) { *p = 0; return 0; }
static void *SURF_VT[] = { S_QI, S_AddRef, S_Release, S_AddAttachedSurface, S_AddOverlayDirtyRect, S_Blt, S_BltBatch, S_BltFast,
    S_DeleteAttachedSurface, S_EnumAttachedSurfaces, S_EnumOverlayZOrders, S_Flip, S_GetAttachedSurface, S_GetBltStatus,
    S_GetCaps, S_GetClipper, S_GetColorKey, S_GetDC, S_GetFlipStatus, S_GetOverlayPosition, S_GetPalette, S_GetPixelFormat,
    S_GetSurfaceDesc, S_Initialize, S_IsLost, S_Lock, S_ReleaseDC, S_Restore, S_SetClipper, S_SetColorKey, S_SetOverlayPosition,
    S_SetPalette, S_Unlock, S_UpdateOverlay, S_UpdateOverlayDisplay, S_UpdateOverlayZOrder, S_GetDDInterface, S_PageLock,
    S_PageUnlock, S_SetSurfaceDesc, S_SetPrivateData, S_GetPrivateData, S_FreePrivateData, S_GetUniquenessValue,
    S_ChangeUniquenessValue, S_SetPriority, S_GetPriority, S_SetLOD, S_GetLOD };

static Surf *surf_new(int w, int h) {
    Surf *s = calloc(1, sizeof *s); s->vt = SURF_VT; s->ref = 1; surf_alloc(s, w, h); return s; }

/* ===================== IDirectDraw7 ===================== */
static int g_dd_w = 640, g_dd_h = 480;
static HRESULT WINAPI D_QI(DD *d, REFIID r, void **o) { *o = d; d->ref++; return 0; }
static ULONG WINAPI D_AddRef(DD *d) { return ++d->ref; }
static ULONG WINAPI D_Release(DD *d) { return --d->ref > 0 ? d->ref : 0; }
static HRESULT WINAPI D_Compact(DD *d) { return 0; }
static HRESULT WINAPI D_CreateClipper(DD *d, DWORD f, void **c, void *u) { log_once("DD", 4); *c = NULL; return DDERR_UNSUPPORTED; }
static HRESULT WINAPI D_CreatePalette(DD *d, DWORD f, PALETTEENTRY *e, Pal **out, void *u) {
    Pal *p = calloc(1, sizeof *p); p->vt = PAL_VT; p->ref = 1;
    if (e) memcpy(p->e, e, 256 * 4);
    *out = p; return 0;
}
static HRESULT WINAPI D_CreateSurface(DD *d, DDSURFACEDESC2 *desc, Surf **out, void *u) {
    DWORD caps = (desc->dwFlags & DDSD_CAPS) ? desc->ddsCaps.dwCaps : 0;
    if (caps & DDSCAPS_PRIMARYSURFACE) {
        Surf *p = surf_new(g_dd_w, g_dd_h); p->primary = 1;
        p->back = surf_new(g_dd_w, g_dd_h);
        *out = p;
        bp_log("Surface principale %dx%d créée (tampon arrière unique)", g_dd_w, g_dd_h);
        return 0;
    }
    int w = (desc->dwFlags & DDSD_WIDTH) ? (int)desc->dwWidth : g_dd_w;
    int h = (desc->dwFlags & DDSD_HEIGHT) ? (int)desc->dwHeight : g_dd_h;
    *out = surf_new(w, h);
    if (desc->dwFlags & DDSD_CKSRCBLT) { (*out)->has_key = 1; (*out)->key = (uint8_t)desc->ddckCKSrcBlt.dwColorSpaceLowValue; }
    return 0;
}
static HRESULT WINAPI D_DuplicateSurface(DD *d, void *a, void **b) { log_once("DD", 7); return DDERR_UNSUPPORTED; }
static HRESULT WINAPI D_EnumDisplayModes(DD *d, DWORD f, void *a, void *c, void *cb) { log_once("DD", 8); return 0; }
static HRESULT WINAPI D_EnumSurfaces(DD *d, DWORD f, void *a, void *c, void *cb) { return 0; }
static HRESULT WINAPI D_FlipToGDISurface(DD *d) { return 0; }
static HRESULT WINAPI D_GetCaps(DD *d, DDCAPS *a, DDCAPS *b) {
    if (a) { DWORD s = a->dwSize; memset(a, 0, s); a->dwSize = s; } if (b) { DWORD s = b->dwSize; memset(b, 0, s); b->dwSize = s; } return 0; }
static HRESULT WINAPI D_GetDisplayMode(DD *d, DDSURFACEDESC2 *s) {
    DWORD sz = s->dwSize ? s->dwSize : sizeof *s; memset(s, 0, sz); s->dwSize = sz;
    s->dwFlags = DDSD_WIDTH | DDSD_HEIGHT | DDSD_PIXELFORMAT | DDSD_PITCH; s->dwWidth = g_dd_w; s->dwHeight = g_dd_h; s->lPitch = g_dd_w;
    s->ddpfPixelFormat.dwSize = sizeof s->ddpfPixelFormat; s->ddpfPixelFormat.dwFlags = DDPF_RGB | DDPF_PALETTEINDEXED8; s->ddpfPixelFormat.dwRGBBitCount = 8;
    return 0; }
static HRESULT WINAPI D_GetFourCCCodes(DD *d, DWORD *n, DWORD *c) { *n = 0; return 0; }
static HRESULT WINAPI D_GetGDISurface(DD *d, void **s) { log_once("DD", 14); *s = NULL; return DDERR_NOTFOUND; }
static HRESULT WINAPI D_GetMonitorFrequency(DD *d, DWORD *f) { *f = 60; return 0; }
static HRESULT WINAPI D_GetScanLine(DD *d, DWORD *l) { *l = 0; return 0; }
static HRESULT WINAPI D_GetVerticalBlankStatus(DD *d, BOOL *b) { *b = TRUE; return 0; }
static HRESULT WINAPI D_Initialize(DD *d, GUID *g) { return DDERR_ALREADYINITIALIZED; }
static HRESULT WINAPI D_RestoreDisplayMode(DD *d) { return 0; }
static HRESULT WINAPI D_SetCooperativeLevel(DD *d, HWND h, DWORD f) {
    bp_log("SetCooperativeLevel fenêtre=%p options=0x%x", h, (unsigned)f);
    if (h) { d->hwnd = h; window_setup(h); }
    return 0; }
static HRESULT WINAPI D_SetDisplayMode(DD *d, DWORD w, DWORD h, DWORD bpp, DWORD rate, DWORD f) {
    bp_log("SetDisplayMode %ux%ux%u (ignoré : rendu mis à l'échelle)", (unsigned)w, (unsigned)h, (unsigned)bpp);
    g_dd_w = w; g_dd_h = h; return 0; }
static HRESULT WINAPI D_WaitForVerticalBlank(DD *d, DWORD f, HANDLE h) { return 0; }
static HRESULT WINAPI D_GetAvailableVidMem(DD *d, DDSCAPS2 *c, DWORD *t, DWORD *f) { if (t) *t = 64 << 20; if (f) *f = 64 << 20; return 0; }
static HRESULT WINAPI D_GetSurfaceFromDC(DD *d, HDC dc, void **s) { return DDERR_NOTFOUND; }
static HRESULT WINAPI D_RestoreAllSurfaces(DD *d) { return 0; }
static HRESULT WINAPI D_TestCooperativeLevel(DD *d) { return 0; }
static HRESULT WINAPI D_GetDeviceIdentifier(DD *d, void *i, DWORD f) { return DDERR_UNSUPPORTED; }
static HRESULT WINAPI D_StartModeTest(DD *d, void *s, DWORD n, DWORD f) { return DDERR_UNSUPPORTED; }
static HRESULT WINAPI D_EvaluateMode(DD *d, DWORD f, DWORD *t) { return DDERR_UNSUPPORTED; }
static void *DD_VT[] = { D_QI, D_AddRef, D_Release, D_Compact, D_CreateClipper, D_CreatePalette, D_CreateSurface,
    D_DuplicateSurface, D_EnumDisplayModes, D_EnumSurfaces, D_FlipToGDISurface, D_GetCaps, D_GetDisplayMode,
    D_GetFourCCCodes, D_GetGDISurface, D_GetMonitorFrequency, D_GetScanLine, D_GetVerticalBlankStatus, D_Initialize,
    D_RestoreDisplayMode, D_SetCooperativeLevel, D_SetDisplayMode, D_WaitForVerticalBlank, D_GetAvailableVidMem,
    D_GetSurfaceFromDC, D_RestoreAllSurfaces, D_TestCooperativeLevel, D_GetDeviceIdentifier, D_StartModeTest, D_EvaluateMode };

static DD g_dd = { DD_VT, 1, NULL };
HRESULT WINAPI my_DirectDrawCreateEx(GUID *g, void **dd, REFIID iid, IUnknown *outer) {
    bp_log("DirectDraw logiciel activé");
    g_dd.ref++; *dd = &g_dd; return 0;
}
