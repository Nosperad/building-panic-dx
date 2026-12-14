/* =====================================================================
 *  Décors en mosaïque et sprites animés simples - réécriture
 * =====================================================================
 *  Décor (classe 0x42F0C8) : une grande image composée de tuiles, préparée une fois
 *  dans sa propre surface DirectDraw puis recopiée à l'écran.
 *    0x30 surface   0x34 description (largeur, hauteur, taille des tuiles, x, y,
 *    décalage source x/y en 0x14/0x18, carte des tuiles en 0x1C, rectangles des tuiles en 0x20)
 *    0x38 / 0x3C colonnes / lignes   0x40 / 0x44 largeur / hauteur affichées   0x48 corps
 *  Décor défilant (0x42F0F0, dérivé) : 0x4C vitesse choisie, 0x50 corps orienté ;
 *    il boucle sur lui-même (dessiné en 2 ou 4 morceaux).
 *  Sprite animé (0x42F148) : 0x64 disparaît à la fin de l'animation, 0x66 animation, 0x68 corps.
 *  Sprite animé double (0x42F118) : idem avec image retournée (0x68 disparaît, 0x6A animation, 0x6C corps).
 */
#include "objet_base.h"
#include <ddraw.h>
#include <string.h>



static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;

#define DESC(o)   F(int *, o, 0x34)
#define SURF(o)   F(IDirectDrawSurface7 *, o, 0x30)
#define LARGE(o)  F(int, o, 0x40)
#define HAUTE(o)  F(int, o, 0x44)
#define ECRAN_L   (*(const int *)0x00456990)
#define ECRAN_H   (*(const int *)0x00456994)
static void *corps_simple(void *o) { void *c = nouveau(0x28); if (c) ((M1)0x004241D0)(c, (uint32_t)o); return c; }
static int copier(void *o, int *src, int *dst, void *surf) {        /* 0x401140 */
    return ((int (THISCALL *)(void *, int *, int *, void *))0x00401140)(o, src, dst, surf);
}

/* =====================================================================
 *  Décor
 * ===================================================================== */

/* 0x403220 : constructeur */
static uint8_t *THISCALL decor_construire(uint8_t *o, void *s, void *img, int *d) {
    ((void *(THISCALL *)(void *, void *, void *))0x00401000)(o, s, img);
    SURF(o) = NULL;
    DESC(o) = d;
    F(int, o, 0x38) = F(int, o, 0x3C) = LARGE(o) = HAUTE(o) = 0;
    F(void *, o, 0x48) = NULL;
    VT(o) = (void **)0x0042F0C8;
    X(o) = d[3];
    Y(o) = d[4];
    F(int, o, 0x38) = d[0] / d[2];
    F(int, o, 0x3C) = d[1] / d[2];
    LARGE(o) = d[0] > ECRAN_L ? ECRAN_L : d[0];
    HAUTE(o) = d[1] > ECRAN_H ? ECRAN_H : d[1];
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 0;
    return o;
}
/* 0x4032D0 : destructeur */
static void __fastcall decor_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F0C8;
    if (SURF(o)) { SURF(o)->lpVtbl->Release(SURF(o)); SURF(o) = NULL; }
    if (F(void *, o, 0x48)) { detruire(F(void *, o, 0x48)); F(void *, o, 0x48) = NULL; }
    ((M0)0x00401050)(o);
}
static uint8_t *THISCALL decor_supprimer(uint8_t *o, uint32_t f) {     /* 0x4032B0 */
    decor_detruire(o);
    if (f & 1) liberer(o);
    return o;
}

/* 0x403740 : copie une tuile dans la surface du décor (en réessayant si besoin) */
static int THISCALL decor_tuile(uint8_t *o, uint32_t n, RECT *dst) {
    for (;;) {
        IDirectDrawSurface7 *src = F(IDirectDrawSurface7 *, F(uint8_t *, o, 0x24), 4);
        RECT *r = (RECT *)((uint8_t *)DESC(o)[8] + (n & 0xFFFF) * 16);
        HRESULT hr = SURF(o)->lpVtbl->Blt(SURF(o), dst, src, r, DDBLT_WAIT, NULL);
        if (hr == DD_OK) return 1;
        if (hr == DDERR_SURFACELOST) {
            if (((M0i)VT(o)[6])(o)) continue;                      /* surface restaurée : on recommence */
            erreur(0x516, DDERR_SURFACELOST, (const char *)0x004560F0);
            return 0;
        }
        if (hr == DDERR_WASSTILLDRAWING) continue;
        erreur(0x517, hr, (const char *)0x00456118);
        return 0;
    }
}

/* 0x403470 : compose le décor à partir de sa carte de tuiles */
static int __fastcall decor_composer(uint8_t *o) {
    if (!DESC(o)[7]) return 1;
    for (int l = 0; l < F(int, o, 0x3C); l++)
        for (int c = 0; c < F(int, o, 0x38); c++) {
            int *d = DESC(o), t = d[2];
            uint16_t n = ((const uint16_t *)d[7])[l * F(int, o, 0x38) + c];
            RECT r = { c * t, l * t, c * t + t, l * t + t };
            if (!decor_tuile(o, n, &r)) return 0;
        }
    return 1;
}

/* 0x403400 : crée la surface du décor (noir transparent) */
static int __fastcall decor_surface(uint8_t *o) {
    IDirectDrawSurface7 *s = ((IDirectDrawSurface7 *(*)(int, int))0x00406900)(DESC(o)[0], DESC(o)[1]);
    SURF(o) = s;
    if (!s) return 0;
    DDCOLORKEY ck = { 0, 0 };
    HRESULT hr = s->lpVtbl->SetColorKey(s, DDCKEY_SRCBLT, &ck);
    if (hr == DD_OK) return 1;
    erreur(0x515, hr, (const char *)0x004560C8);
    return 0;
}

/* 0x403350 : à l'activation */
static void __fastcall decor_activer(uint8_t *o) {
    ((M0)VT(o)[7])(o);                                             /* surface */
    ((M0)VT(o)[8])(o);                                             /* composition */
    void *c = corps_simple(o);
    F(void *, o, 0x48) = c;
    F(void *, o, 0x28) = c;
}
/* 0x4033C0 : à la désactivation */
static void __fastcall decor_desactiver(uint8_t *o) {
    if (SURF(o)) { SURF(o)->lpVtbl->Release(SURF(o)); SURF(o) = NULL; }
    F(void *, o, 0x28) = NULL;
    if (F(void *, o, 0x48)) { detruire(F(void *, o, 0x48)); F(void *, o, 0x48) = NULL; }
}
/* 0x403510 : une image */
static void __fastcall decor_bouger(uint8_t *o) { void *c = F(void *, o, 0x48); if (c) ((M0)VT(c)[1])(c); }

/* 0x403580 : rectangles source (dans le décor) et à l'écran */
static void THISCALL decor_rectangles(uint8_t *o, int *src, int *dst) {
    src[0] = DESC(o)[5];
    src[1] = DESC(o)[6];
    src[2] = src[0] + LARGE(o);
    src[3] = src[1] + HAUTE(o);
    dst[0] = X(o);
    dst[1] = Y(o);
    dst[2] = X(o) + LARGE(o);
    dst[3] = Y(o) + HAUTE(o);
}
/* 0x4035E0 : découpage à l'écran */
static int THISCALL decor_decouper(uint8_t *o, int *src, int *dst) {
    if (dst[3] < 1 || dst[1] > 0x1DF || dst[2] < 1 || dst[0] > 0x27F) return 0;
    if (dst[0] < 0) {
        src[0] -= dst[0];
        if (src[0] >= DESC(o)[0]) return 1;
        src[2] = src[0] + LARGE(o);
        if (src[2] > DESC(o)[0]) src[2] = DESC(o)[0];
        dst[0] = 0;
    }
    if (dst[1] < 0) {
        src[1] -= dst[1];
        if (src[1] >= DESC(o)[1]) return 1;
        src[3] = src[1] + HAUTE(o);
        if (src[3] > DESC(o)[1]) src[3] = DESC(o)[1];
        dst[1] = 0;
    }
    if (dst[2] > ECRAN_L) {
        src[2] += ECRAN_L - dst[2];
        src[0] = src[2] - LARGE(o);
        if (src[0] < 0) src[0] = 0;
        dst[2] = ECRAN_L;
    }
    if (dst[3] > ECRAN_H) {
        src[3] += ECRAN_H - dst[3];
        src[1] = src[3] - HAUTE(o);
        if (src[1] < 0) src[1] = 0;
        dst[3] = ECRAN_H;
    }
    return src[0] < src[2] && src[1] < src[3];
}
/* 0x403520 : dessin */
static int __fastcall decor_dessiner(uint8_t *o) {
    if (!ACTIF(o)) return 1;
    int src[4], dst[4];
    decor_rectangles(o, src, dst);
    if (!decor_decouper(o, src, dst)) return 1;
    return copier(o, src, dst, SURF(o));
}
/* 0x403710 : surface perdue : on la restaure et on recompose */
static int __fastcall decor_restaurer(uint8_t *o) {
    if (!((M0i)0x004057F0)(F(void *, o, 0x24)) || !SURF(o)) return 0;
    if (SURF(o)->lpVtbl->Restore(SURF(o)) != DD_OK) return 0;
    return ((M0i)VT(o)[8])(o);
}

/* =====================================================================
 *  Décor défilant
 * ===================================================================== */

/* 0x4037E0 : constructeur */
static uint8_t *THISCALL defilant_construire(uint8_t *o, void *s, void *img, int *d) {
    decor_construire(o, s, img, d);
    VT(o) = (void **)0x0042F0F0;
    o[0x4C] = 0;
    F(void *, o, 0x50) = NULL;
    return o;
}
/* 0x403830 : destructeur */
static void __fastcall defilant_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F0F0;
    if (F(void *, o, 0x50)) { detruire(F(void *, o, 0x50)); F(void *, o, 0x50) = NULL; }
    decor_detruire(o);
}
static uint8_t *THISCALL defilant_supprimer(uint8_t *o, uint32_t f) {   /* 0x403810 */
    defilant_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x403890 : à l'activation */
static void __fastcall defilant_activer(uint8_t *o) {
    decor_activer(o);
    void *c = nouveau(0x38);
    if (c) ((M1)0x00424250)(c, (uint32_t)o);
    F(void *, o, 0x50) = c;
    F(void *, o, 0x28) = c;
}
/* 0x4038F0 : à la désactivation */
static void __fastcall defilant_desactiver(uint8_t *o) {
    F(void *, o, 0x28) = NULL;
    if (F(void *, o, 0x50)) { detruire(F(void *, o, 0x50)); F(void *, o, 0x50) = NULL; }
    decor_desactiver(o);
}
/* 0x403920 : une image */
static void __fastcall defilant_bouger(uint8_t *o) { void *c = F(void *, o, 0x50); if (c) ((M0)VT(c)[1])(c); }

/* 0x403C20 : vitesse de défilement (n° de direction, vitesse) */
static void THISCALL defilant_vitesse(uint8_t *o, uint32_t n, double v) {
    int8_t k = (int8_t)n;
    o[0x4C] = (uint8_t)k;
    if (k > 10 || k < 0) return;
    uint8_t *c = F(uint8_t *, o, 0x50);
    if (((const uint16_t *)0x00456140)[k] == 0xFFFF) { F(double, c, 0x28) = 0.0; return; }
    F(double, c, 0x28) = v;
    F(uint16_t, F(uint8_t *, o, 0x50), 0x30) = ((const uint16_t *)0x00456140)[(int8_t)o[0x4C]];
}

/* ramène une coordonnée dans l'écran (le décor boucle) */
static void boucler(uint8_t *o, int axe, int taille) {
    int v = axe ? Y(o) : X(o);
    if (v < 0) v += taille;
    else if (v >= taille) v -= taille;
    else return;
    uint8_t *c = F(uint8_t *, o, 0x50);
    if (axe) { Y(o) = v; F(double, c, 0x18) = (double)v; Y(F(uint8_t *, c, 8)) = v; }
    else     { X(o) = v; F(double, c, 0x10) = (double)v; X(F(uint8_t *, c, 8)) = v; }
}

/* 0x403930 : dessin en boucle (le morceau qui dépasse revient de l'autre côté) */
static int __fastcall defilant_dessiner(uint8_t *o) {
    if (!ACTIF(o)) return 1;
    boucler(o, 0, ECRAN_L);
    boucler(o, 1, ECRAN_H);
    int s1[4], d1[4];
    decor_rectangles(o, s1, d1);
    decor_decouper(o, s1, d1);
    int x = X(o), y = Y(o), L = LARGE(o), H = HAUTE(o);
    void *surf = SURF(o);
    if (x) {
        int s2[4] = { s1[2], s1[1], L, s1[3] }, d2[4] = { 0, y, L - s1[2], y + s1[3] - s1[1] };
        if (y) {
            int s3[4] = { s1[0], s1[3], s1[2], H }, d3[4] = { x, 0, x + s1[2] - s1[0], H - s1[3] };
            int s4[4] = { s1[2], s1[3], L, H }, d4[4] = { 0, 0, L - s1[2], H - s1[3] };
            int r = copier(o, s1, d1, surf);
            r |= copier(o, s2, d2, SURF(o));
            r |= copier(o, s3, d3, SURF(o));
            return copier(o, s4, d4, SURF(o)) | r;
        }
        int r = copier(o, s1, d1, surf);
        return copier(o, s2, d2, SURF(o)) | r;
    }
    if (y) {
        int s3[4] = { s1[0], s1[3], s1[2], H }, d3[4] = { 0, 0, s1[2] - s1[0], H - s1[3] };
        int r = copier(o, s1, d1, surf);
        return copier(o, s3, d3, SURF(o)) | r;
    }
    return copier(o, s1, d1, surf);
}

/* =====================================================================
 *  Sprites animés simples
 * ===================================================================== */

/* 0x403E20 : constructeur */
static uint8_t *THISCALL anime_construire(uint8_t *o, void *s, void *img, void *table, uint32_t fugace) {
    ((void *(THISCALL *)(void *, void *, void *, void *))0x00401210)(o, s, img, table);
    VT(o) = (void **)0x0042F148;
    o[0x64] = (uint8_t)fugace;
    F(uint16_t, o, 0x66) = 0;
    F(void *, o, 0x68) = NULL;
    return o;
}
/* 0x403E80 : destructeur */
static void __fastcall anime_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F148;
    if (F(void *, o, 0x68)) { detruire(F(void *, o, 0x68)); F(void *, o, 0x68) = NULL; }
    jeu_sprite_detruire(o);
}
static uint8_t *THISCALL anime_supprimer(uint8_t *o, uint32_t f) {     /* 0x403E60 */
    anime_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x403EE0 : à l'activation : repart de son animation */
static void __fastcall anime_activer(uint8_t *o) {
    void *c = corps_simple(o);
    F(void *, o, 0x68) = c;
    F(void *, o, 0x28) = c;
    jeu_anim_arreter(o);
    jeu_anim_lancer(o, F(uint16_t, o, 0x66));
}
/* 0x403F50 : une image (disparaît à la fin de l'animation si fugace) */
static void __fastcall anime_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    void *c = F(void *, o, 0x68);
    ((M0)VT(c)[1])(c);
    if (jeu_anim_avancer_fin(o) && o[0x64]) ((M0)VT(o)[6])(o);
}

/* 0x403C80 : sprite animé double : constructeur */
static uint8_t *THISCALL anime2_construire(uint8_t *o, void *s, void *img, void *table, void *img2, uint32_t fugace) {
    ((void *(THISCALL *)(void *, void *, void *, void *, void *))0x004017B0)(o, s, img, table, img2);
    F(uint16_t, o, 0x6A) = 0;
    F(void *, o, 0x6C) = NULL;
    o[0x68] = (uint8_t)fugace;
    VT(o) = (void **)0x0042F118;
    return o;
}
/* 0x403CE0 : destructeur */
static void __fastcall anime2_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F118;
    if (F(void *, o, 0x6C)) { detruire(F(void *, o, 0x6C)); F(void *, o, 0x6C) = NULL; }
    jeu_double_detruire(o);
}
static uint8_t *THISCALL anime2_supprimer(uint8_t *o, uint32_t f) {    /* 0x403CC0 */
    anime2_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x403D40 : à l'activation */
static void __fastcall anime2_activer(uint8_t *o) {
    jeu_double_prendre(o);
    void *c = corps_simple(o);
    F(void *, o, 0x6C) = c;
    F(void *, o, 0x28) = c;
    jeu_anim_arreter(o);
    jeu_anim_lancer(o, F(uint16_t, o, 0x6A));
}
/* 0x403DC0 : à la désactivation */
static void __fastcall anime2_desactiver(uint8_t *o) {
    F(void *, o, 0x28) = NULL;
    if (F(void *, o, 0x6C)) { detruire(F(void *, o, 0x6C)); F(void *, o, 0x6C) = NULL; }
    ((M0)0x00401820)(o);
}
/* 0x403DF0 : une image */
static void __fastcall anime2_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    void *c = F(void *, o, 0x6C);
    ((M0)VT(c)[1])(c);
    if (jeu_anim_avancer_fin(o) && o[0x68]) ((M0)VT(o)[6])(o);
}

void decors_install(void (*hook)(uint32_t, void *)) {
    hook(0x00403220, (void *)decor_construire);
    hook(0x004032D0, (void *)decor_detruire);
    hook(0x004032B0, (void *)decor_supprimer);
    hook(0x00403740, (void *)decor_tuile);
    hook(0x00403470, (void *)decor_composer);
    hook(0x00403400, (void *)decor_surface);
    hook(0x00403350, (void *)decor_activer);
    hook(0x004033C0, (void *)decor_desactiver);
    hook(0x00403510, (void *)decor_bouger);
    hook(0x00403580, (void *)decor_rectangles);
    hook(0x004035E0, (void *)decor_decouper);
    hook(0x00403520, (void *)decor_dessiner);
    hook(0x00403710, (void *)decor_restaurer);
    hook(0x004037E0, (void *)defilant_construire);
    hook(0x00403830, (void *)defilant_detruire);
    hook(0x00403810, (void *)defilant_supprimer);
    hook(0x00403890, (void *)defilant_activer);
    hook(0x004038F0, (void *)defilant_desactiver);
    hook(0x00403920, (void *)defilant_bouger);
    hook(0x00403C20, (void *)defilant_vitesse);
    hook(0x00403930, (void *)defilant_dessiner);
    hook(0x00403E20, (void *)anime_construire);
    hook(0x00403E80, (void *)anime_detruire);
    hook(0x00403E60, (void *)anime_supprimer);
    hook(0x00403EE0, (void *)anime_activer);
    hook(0x00403F50, (void *)anime_image);
    hook(0x00403C80, (void *)anime2_construire);
    hook(0x00403CE0, (void *)anime2_detruire);
    hook(0x00403CC0, (void *)anime2_supprimer);
    hook(0x00403D40, (void *)anime2_activer);
    hook(0x00403DC0, (void *)anime2_desactiver);
    hook(0x00403DF0, (void *)anime2_image);
}
