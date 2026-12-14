/* =====================================================================
 *  Images et sons chargés depuis les ressources de l'exe - réécriture
 * =====================================================================
 *  Image (classe 0x42F218, 0x80 octets) : une planche de sprites.
 *    0x04 surface DirectDraw   0x08 palette   0x0C compteur d'utilisateurs   0x10 nom de la ressource
 *    0x14 image DIB (compteurs.c)   0x18 effets de copie (miroir gauche/droite : personnage tourné vers la gauche)   0x7C numéro (messages d'erreur)
 *  Copie partagée (0x42F208, 0x10 octets) : une surface créée à la demande pour une image.
 *    0x04 surface   0x08 image   0x0C compteur d'utilisateurs
 *  Banque d'images (0x42F204) : 128 images (0x004) et leurs copies partagées (0x204), palette en 0x404.
 *  Son (0x42F214, 0x18 octets) : un tampon DirectSound.
 *    0x04 tampon   0x08 utilisable   0x0C ressource   0x10 / 0x14 jouait / bouclait (pendant une pause)
 *  Banque de sons (0x42F1F0) : 64 sons de 3 voix chacun (pour qu'un même bruit puisse se superposer),
 *    0x304 prochaine voix à jouer, 0x384 prochaine voix à couper.
 */
#include "jeu.h"
#include <windows.h>
#include <ddraw.h>
#include <dsound.h>
#include <string.h>


/* message d'erreur grave (boîte de dialogue puis fermeture du jeu) ; renvoie 0 */
static int (*const erreur4)(int, int, const char *, int) = (int (*)(int, int, const char *, int))0x00406980;
static int erreur(int code, int hr, uint32_t texte) { return erreur4(code, hr, (const char *)texte, 0); }

#define ECRAN      (*(IDirectDrawSurface7 **)0x0045EC10)    /* surface de travail (écran caché) */
#define DSOUND     (*(IDirectSound **)0x0045EC1C)
#define SURF(o)    F(IDirectDrawSurface7 *, o, 4)
#define ERR_PERDUE ((HRESULT)0x887601C2)                    /* DDERR_SURFACELOST */
#define ERR_OCCUPE ((HRESULT)0x8876021C)                    /* DDERR_WASSTILLDRAWING */
static void detruire(void *o) { if (o) ((void (THISCALL *)(void *, uint32_t))VT(o)[0])(o, 1); }
static IDirectDrawSurface7 *creer_surface(int l, int h) {
    return ((IDirectDrawSurface7 *(*)(int, int))0x00406900)(l, h);
}
static void *dib_nouveau(void) { void *d = nouveau(0x20); return d ? ((void *(__fastcall *)(void *))0x00404230)(d) : NULL; }
static int dib_charger(void *d, const char *n) { return ((int (THISCALL *)(void *, const char *))0x00404300)(d, n); }
static int dib_hauteur(void *d) { return ((int (__fastcall *)(void *))0x004042E0)(d); }
static int dib_largeur(void *d) { return ((int (__fastcall *)(void *))0x004042F0)(d); }
static void rendre(IDirectDrawSurface7 **s) { if (*s) { (*s)->lpVtbl->Release(*s); *s = NULL; } }
static HRESULT transparent(IDirectDrawSurface7 *s) { DDCOLORKEY ck = { 0, 0 }; return s->lpVtbl->SetColorKey(s, DDCKEY_SRCBLT, &ck); }

/* =====================================================================
 *  Image
 * ===================================================================== */
static int THISCALL image_restaurer(uint8_t *o);
static int __fastcall image_creer(uint8_t *o);

/* 0x405A50 : dessine l'image DIB dans la surface (par GDI) */
static int __fastcall image_remplir(uint8_t *o) {
    HDC dc;
    HRESULT hr = SURF(o)->lpVtbl->GetDC(SURF(o), &dc);
    if (hr != DD_OK) return erreur4(0xD0, hr, (const char *)0x00456830, F(int, o, 0x7C));
    ((int (THISCALL *)(void *, HDC, int, int))0x004042A0)(F(void *, o, 0x14), dc, 0, 0);
    SURF(o)->lpVtbl->ReleaseDC(SURF(o), dc);
    return 1;
}
/* 0x405980 : crée la surface de l'image */
static int __fastcall image_creer(uint8_t *o) {
    void *d = F(void *, o, 0x14);
    IDirectDrawSurface7 *s = creer_surface(dib_largeur(d), dib_hauteur(d));
    SURF(o) = s;
    if (!s) return erreur4(0xCD, 0, (const char *)0x00456808, F(int, o, 0x7C));
    HRESULT hr = s->lpVtbl->SetPalette(s, F(IDirectDrawPalette *, o, 8));
    if (hr != DD_OK) return erreur4(0xCE, hr, (const char *)0x00456808, F(int, o, 0x7C));
    if (!image_remplir(o)) return 0;
    hr = transparent(SURF(o));
    if (hr != DD_OK) return erreur4(0xCF, hr, (const char *)0x00456808, F(int, o, 0x7C));
    return 1;
}
/* 0x4057D0 : un utilisateur de plus (la surface est créée au premier) */
static void __fastcall image_prendre(uint8_t *o) {
    if (!F(int, o, 0xC)) image_creer(o);
    F(int, o, 0xC)++;
}
/* 0x4057F0 : surface perdue (changement d'appli...) : restauration, sinon recréation */
static int THISCALL image_restaurer(uint8_t *o) {
    if (!F(int, o, 0xC) || !SURF(o)) return 0;
    if (SURF(o)->lpVtbl->Restore(SURF(o)) == DD_OK) return image_remplir(o);
    rendre(&SURF(o));
    return image_creer(o);
}

/* 0x405690 : constructeur (ressource, palette, numéro, créer la surface tout de suite) */
static uint8_t *THISCALL image_construire(uint8_t *o, const char *nom, void *pal, int n, int tout_de_suite) {
    SURF(o) = NULL;
    F(void *, o, 8) = pal;
    F(int, o, 0xC) = 0;
    F(const char *, o, 0x10) = nom;
    F(void *, o, 0x14) = NULL;
    F(int, o, 0x7C) = n;
    VT(o) = (void **)0x0042F218;
    void *d = dib_nouveau();
    F(void *, o, 0x14) = d;
    if (!d || !dib_charger(d, nom)) erreur4(0xC9, 0, (const char *)0x00456830, n);
    if (tout_de_suite) image_prendre(o);
    F(uint32_t, o, 0x18) = sizeof(DDBLTFX);
    F(uint32_t, o, 0x1C) = DDBLTFX_MIRRORLEFTRIGHT;
    return o;
}
/* 0x405790 : destructeur */
static void __fastcall image_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F218;
    rendre(&SURF(o));
    void *d = F(void *, o, 0x14);
    if (d) {
        ((void (__fastcall *)(void *))0x00404250)(d);
        liberer(d);
        F(void *, o, 0x14) = NULL;
    }
}
static uint8_t *THISCALL image_supprimer(uint8_t *o, uint32_t f) {     /* 0x405770 */
    image_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x405840 / 0x4058A0 / 0x405910 : copie d'une partie de l'image (src) à l'écran (dst)
 * (avec transparence ; « effets » = retournée gauche/droite) */
static int copier_image(uint8_t *o, RECT *src, RECT *dst, int effets, int code) {
    HRESULT hr = ECRAN->lpVtbl->Blt(ECRAN, dst, SURF(o), src,
                                    effets ? DDBLT_WAIT | DDBLT_KEYSRC | DDBLT_DDFX : DDBLT_WAIT | DDBLT_KEYSRC,
                                    effets ? (DDBLTFX *)(o + 0x18) : NULL);
    if (hr == DD_OK) return 1;
    if (hr == ERR_PERDUE) return image_restaurer(o);
    return erreur4(code, hr, (const char *)0x00456880, F(int, o, 0x7C));
}
static int THISCALL image_copier(uint8_t *o, RECT *src, RECT *dst) { return copier_image(o, src, dst, 0, 0xCA); }
static int THISCALL image_copier_fx(uint8_t *o, RECT *src, RECT *dst, int fx) { return copier_image(o, src, dst, fx, 0xCB); }
static int THISCALL image_copier_fx2(uint8_t *o, RECT *src, RECT *dst, int fx) { return copier_image(o, src, dst, fx, 0xCC); }

/* =====================================================================
 *  Copie partagée d'une image
 * ===================================================================== */
static int __fastcall copie_restaurer(uint8_t *o);

/* 0x405190 : recopie l'image retournée gauche/droite dans la surface */
static int __fastcall copie_remplir(uint8_t *o) {
    uint8_t *img = F(uint8_t *, o, 8);
    RECT r = { 0, 0, dib_largeur(F(void *, img, 0x14)), dib_hauteur(F(void *, img, 0x14)) };
    DDBLTFX fx;
    memset(&fx, 0, sizeof fx);
    fx.dwSize = 0x64;
    fx.dwDDFX = DDBLTFX_MIRRORLEFTRIGHT;
    for (;;) {
        HRESULT hr = SURF(o)->lpVtbl->Blt(SURF(o), &r, SURF(img), &r, DDBLT_WAIT | DDBLT_DDFX, &fx);
        if (hr == DD_OK) return 1;
        if (hr == ERR_PERDUE) return copie_restaurer(o);
        /* CORRECTION : l'original recommençait indéfiniment sur n'importe quelle erreur
         * (le jeu se figeait) ; on ne recommence que si la carte graphique est occupée. */
        if (hr != ERR_OCCUPE) return 0;
    }
}
/* 0x4050D0 : crée la surface */
static int __fastcall copie_creer(uint8_t *o) {
    void *d = F(void *, F(uint8_t *, o, 8), 0x14);
    int h = dib_hauteur(d);
    IDirectDrawSurface7 *s = creer_surface(dib_largeur(d), h);
    SURF(o) = s;
    if (!s) { erreur(0x4B2, 0, 0x00456798); return 0; }   /* CORRECTION : l'original continuait avec une surface nulle */
    if (s->lpVtbl->SetPalette(s, F(IDirectDrawPalette *, F(uint8_t *, o, 8), 8)) != DD_OK)
        erreur(0x4B3, 0, 0x00456798);
    if (!copie_remplir(o)) return 0;
    HRESULT hr = transparent(SURF(o));
    if (hr == DD_OK) return 1;
    return erreur(0x4B4, hr, 0x00456798);
}
/* 0x404F10 : constructeur */
static uint8_t *THISCALL copie_construire(uint8_t *o, void *img) {
    SURF(o) = NULL;
    F(void *, o, 8) = img;
    F(int, o, 0xC) = 0;
    VT(o) = (void **)0x0042F208;
    if (!img) erreur(0x4B1, 0, 0x00456798);
    return o;
}
/* 0x404F70 : destructeur */
static void __fastcall copie_detruire(uint8_t *o) { VT(o) = (void **)0x0042F208; rendre(&SURF(o)); }
static uint8_t *THISCALL copie_supprimer(uint8_t *o, uint32_t f) {     /* 0x404F50 */
    copie_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x404F90 / 0x405000 : un utilisateur de plus / de moins */
static void __fastcall copie_prendre(uint8_t *o) {
    if (!F(int, o, 0xC)) copie_creer(o);
    F(int, o, 0xC)++;
}
static void __fastcall copie_lacher(uint8_t *o) {
    if (--F(int, o, 0xC) == 0) rendre(&SURF(o));
}
/* 0x404FB0 : restauration */
static int __fastcall copie_restaurer(uint8_t *o) {
    if (!F(int, o, 0xC) || !SURF(o)) return 0;
    image_restaurer(F(uint8_t *, o, 8));
    if (SURF(o)->lpVtbl->Restore(SURF(o)) == DD_OK) return copie_remplir(o);
    rendre(&SURF(o));
    return copie_creer(o);
}
/* 0x405030 / 0x405080 : copie à l'écran avec transparence */
static int copier_copie(uint8_t *o, RECT *src, RECT *dst, DWORD attente) {
    for (;;) {
        HRESULT hr = ECRAN->lpVtbl->Blt(ECRAN, dst, SURF(o), src, attente | DDBLT_KEYSRC, NULL);
        if (hr == DD_OK) return 1;
        if (hr == ERR_PERDUE) return copie_restaurer(o);
        if (hr != ERR_OCCUPE) return 0;                   /* CORRECTION : voir copie_remplir */
    }
}
static int THISCALL copie_copier(uint8_t *o, RECT *src, RECT *dst) { return copier_copie(o, src, dst, DDBLT_WAIT); }
static int THISCALL copie_copier2(uint8_t *o, RECT *src, RECT *dst) { return copier_copie(o, src, dst, DDBLT_DONOTWAIT); }

/* =====================================================================
 *  Banque d'images
 * ===================================================================== */
#define IMG(o, n)   F(uint8_t *, o, 4 + 4 * (n))
#define COPIE(o, n) F(uint8_t *, o, 0x204 + 4 * (n))

/* 0x404C90 : constructeur (palette) */
static uint8_t *THISCALL banque_img_construire(uint8_t *o, void *pal) {
    VT(o) = (void **)0x0042F204;
    F(void *, o, 0x404) = pal;
    for (int n = 0; n < 128; n++) IMG(o, n) = COPIE(o, n) = NULL;
    return o;
}
/* 0x404CF0 : destructeur */
static void __fastcall banque_img_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F204;
    for (int n = 0; n < 128; n++) {
        detruire(COPIE(o, n)); COPIE(o, n) = NULL;
        detruire(IMG(o, n));   IMG(o, n) = NULL;
    }
}
static uint8_t *THISCALL banque_img_supprimer(uint8_t *o, uint32_t f) {     /* 0x404CD0 */
    banque_img_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x404D40 : charge l'image n° n (avec sa copie partagée si demandé) */
static int THISCALL banque_img_charger(uint8_t *o, uint32_t n, const char *nom, int partagee) {
    n &= 0xFFFF;
    if (n >= 128) return 0;
    detruire(IMG(o, n)); IMG(o, n) = NULL;
    uint8_t *i = nouveau(0x80);
    IMG(o, n) = i ? image_construire(i, nom, F(void *, o, 0x404), n, 0) : NULL;
    if (!IMG(o, n)) return erreur(0x899, 0, 0x00456778);
    if (partagee) {
        detruire(COPIE(o, n)); COPIE(o, n) = NULL;
        uint8_t *c = nouveau(0x10);
        COPIE(o, n) = c ? copie_construire(c, IMG(o, n)) : NULL;
        if (!COPIE(o, n)) return erreur(0x89A, 0, 0x00456778);
    }
    return 1;
}
/* 0x404EC0 : restaure tout */
static int __fastcall banque_img_restaurer(uint8_t *o) {
    for (int n = 0; n < 128; n++) {
        if (IMG(o, n) && !image_restaurer(IMG(o, n))) return 0;
        if (COPIE(o, n) && !copie_restaurer(COPIE(o, n))) return 0;
    }
    return 1;
}

/* =====================================================================
 *  Son
 * ===================================================================== */
#define TAMPON(o) F(IDirectSoundBuffer *, o, 4)
#define PRET(o)   F(int, o, 8)

static int son_creer(void *o, IDirectSoundBuffer **b, const char *nom) {   /* 0x405300, dans resources.c */
    (void)o;
    return ((int (WINAPI *)(IDirectSoundBuffer **, const char *))0x00405300)(b, nom);
}
/* 0x405220 : constructeur (ressource) */
static uint8_t *THISCALL son_construire(uint8_t *o, const char *nom) {
    TAMPON(o) = NULL;
    F(const char *, o, 0xC) = nom;
    F(int, o, 0x10) = F(int, o, 0x14) = 0;
    VT(o) = (void **)0x0042F214;
    PRET(o) = son_creer(o, &TAMPON(o), nom);
    return o;
}
/* 0x405270 : constructeur : une voix de plus qui partage les données d'un autre son */
static uint8_t *THISCALL son_dupliquer(uint8_t *o, uint8_t *src) {
    TAMPON(o) = NULL;
    PRET(o) = 0;
    F(void *, o, 0xC) = NULL;
    F(int, o, 0x10) = F(int, o, 0x14) = 0;
    VT(o) = (void **)0x0042F214;
    if (DSOUND && src && TAMPON(src) &&
        DSOUND->lpVtbl->DuplicateSoundBuffer(DSOUND, TAMPON(src), &TAMPON(o)) == DS_OK)
        PRET(o) = 1;
    return o;
}
/* 0x4052E0 : destructeur */
static void __fastcall son_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F214;
    if (TAMPON(o)) { TAMPON(o)->lpVtbl->Release(TAMPON(o)); TAMPON(o) = NULL; }
}
static uint8_t *THISCALL son_supprimer(uint8_t *o, uint32_t f) {       /* 0x405250 */
    son_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x405500 / 0x405550 : joue depuis le début, une fois / en boucle.
   « x » est la position horizontale à l'écran de ce qui fait le bruit (0..640) :
   le son est placé à gauche ou à droite en conséquence (balance -9920..+9920, 0 = centre).
   Attention : la méthode n° 0x40 du tampon est SetPan (et non SetVolume, n° 0x3C). */
/* NOUVEAU : volume (menu OPTIONS, 0 à 10) en centièmes de décibel, commun à la musique (midi.c)
   et aux bruitages, pour qu'un même cran sonne pareil des deux côtés.
   CHANGEMENT (édition DX : « tous les sons beaucoup trop forts ») : toute
   l'échelle baisse de 6 dB (10 = -6 dB au lieu de 0 dB) ; écarts un peu plus réguliers. */
long bp_volume_db(int v) {
    static const long DB[11] = { -10000, -3000, -2500, -2100, -1750, -1450, -1200, -1000, -850, -720, -600 };
    return DB[v < 0 ? 0 : v > 10 ? 10 : v];
}
static int s_volume_force = -1;      /* son d'essai du réglage MUSIC (menu OPTIONS) */
void ressources_volume_force(int v) { s_volume_force = v; }
static void jouer(uint8_t *o, int x, DWORD boucle) {
    if (!PRET(o)) return;
    IDirectSoundBuffer *b = TAMPON(o);
    b->lpVtbl->Stop(b);
    b->lpVtbl->SetPan(b, (x - 320) * 31);
    {   /* NOUVEAU : volume des bruitages (menu OPTIONS, 0 à 10 ; voir bp_volume_db) */
        int v = s_volume_force >= 0 ? s_volume_force : g_cfg.effects;
        b->lpVtbl->SetVolume(b, bp_volume_db(v));
    }
    b->lpVtbl->SetCurrentPosition(b, 0);
    b->lpVtbl->Play(b, 0, 0, boucle);
}
static void THISCALL son_jouer(uint8_t *o, int v)  { jouer(o, v, 0); }
static void THISCALL son_boucler(uint8_t *o, int v) { jouer(o, v, DSBPLAY_LOOPING); }
/* 0x4055A0 : coupe */
static void __fastcall son_couper(uint8_t *o) { if (PRET(o)) TAMPON(o)->lpVtbl->Stop(TAMPON(o)); }
/* 0x4055C0 / 0x4055F0 : en train de jouer / de boucler */
static int etat(uint8_t *o) { DWORD e = 0; TAMPON(o)->lpVtbl->GetStatus(TAMPON(o), &e); return (int)e; }
static int __fastcall son_joue(uint8_t *o)   { return PRET(o) ? etat(o) & DSBSTATUS_PLAYING : 0; }
static int __fastcall son_boucle(uint8_t *o) { return PRET(o) ? (etat(o) & DSBSTATUS_LOOPING) >> 2 : 0; }
/* 0x405620 / 0x405650 : pause (on note ce qui jouait) / reprise */
static void __fastcall son_pause(uint8_t *o) {
    if (!PRET(o)) return;
    F(int, o, 0x10) = son_joue(o);
    F(int, o, 0x14) = son_boucle(o);
    TAMPON(o)->lpVtbl->Stop(TAMPON(o));
}
static void __fastcall son_reprise(uint8_t *o) {
    if (!PRET(o)) return;
    if (F(int, o, 0x14)) TAMPON(o)->lpVtbl->Play(TAMPON(o), 0, 0, DSBPLAY_LOOPING);
    else if (F(int, o, 0x10)) TAMPON(o)->lpVtbl->Play(TAMPON(o), 0, 0, 0);
}

/* =====================================================================
 *  Banque de sons
 * ===================================================================== */
#define VOIX(o, n, v)  F(uint8_t *, o, 4 + 12 * (n) + 4 * (v))
#define A_JOUER(o, n)  F(uint16_t, o, 0x304 + 2 * (n))
#define A_COUPER(o, n) F(uint16_t, o, 0x384 + 2 * (n))

/* 0x4048C0 : constructeur */
static uint8_t *__fastcall banque_son_construire(uint8_t *o) {
    VT(o) = (void **)0x0042F1F0;
    for (int n = 0; n < 64; n++) {
        VOIX(o, n, 0) = VOIX(o, n, 1) = VOIX(o, n, 2) = NULL;
        A_JOUER(o, n) = A_COUPER(o, n) = 0;
        F(int, o, 0x404 + 4 * n) = 0;
    }
    return o;
}
/* 0x404940 : destructeur */
static void __fastcall banque_son_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F1F0;
    for (int n = 0; n < 64; n++)
        for (int v = 2; v >= 0; v--) { detruire(VOIX(o, n, v)); VOIX(o, n, v) = NULL; }
}
static uint8_t *THISCALL banque_son_supprimer(uint8_t *o, uint32_t f) {   /* 0x404920 */
    banque_son_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x404980 : charge le son n° n et ses deux voix supplémentaires */
static int THISCALL banque_son_charger(uint8_t *o, uint32_t n, const char *nom) {
    n &= 0xFFFF;
    if (n >= 64) return 0;
    uint8_t *s = nouveau(0x18);
    VOIX(o, n, 0) = s ? son_construire(s, nom) : NULL;
    for (int v = 1; v < 3; v++) {
        uint8_t *d = nouveau(0x18);
        VOIX(o, n, v) = d ? son_dupliquer(d, VOIX(o, n, 0)) : NULL;
    }
    return 1;
}
/* 0x404A60 / 0x404AD0 : joue le son n sur la voix suivante (une fois / en boucle) ; renvoie la voix */
static uint32_t lancer(uint8_t *o, uint32_t n, int volume, int boucle) {
    n &= 0xFFFF;
    uint16_t v = A_JOUER(o, n);
    uint8_t *s = VOIX(o, n, v);
    if (!s) return 0;
    if (boucle) son_boucler(s, volume); else son_jouer(s, volume);
    if (++A_JOUER(o, n) >= 3) A_JOUER(o, n) = 0;
    return v;
}
static uint32_t THISCALL banque_son_jouer(uint8_t *o, uint32_t n, int v)   { return lancer(o, n, v, 0); }
static uint32_t THISCALL banque_son_boucler(uint8_t *o, uint32_t n, int v) { return lancer(o, n, v, 1); }
/* 0x404B40 : coupe la voix v du son n */
static void THISCALL banque_son_couper_voix(uint8_t *o, uint32_t n, uint32_t v) {
    n &= 0xFFFF; v &= 0xFFFF;
    if (VOIX(o, n, v)) son_couper(VOIX(o, n, v));
    if (A_COUPER(o, n) == v) { if (++A_COUPER(o, n) >= 3) A_COUPER(o, n) = 0; }
    else A_COUPER(o, n) = A_JOUER(o, n);
}
/* 0x404BB0 : coupe la plus ancienne voix du son n (si elle joue encore) */
static void THISCALL banque_son_couper(uint8_t *o, uint32_t n) {
    n &= 0xFFFF;
    uint8_t *s = VOIX(o, n, A_COUPER(o, n));
    if (s) {
        if (!son_boucle(s) && !son_joue(s)) return;
        son_couper(s);
    }
    if (++A_COUPER(o, n) >= 3) A_COUPER(o, n) = 0;
}
/* 0x404C30 / 0x404C60 : pause / reprise de tous les sons */
static void __fastcall banque_son_pause(uint8_t *o) {
    for (int n = 0; n < 64; n++) for (int v = 0; v < 3; v++) if (VOIX(o, n, v)) son_pause(VOIX(o, n, v));
}
static void __fastcall banque_son_reprise(uint8_t *o) {
    for (int n = 0; n < 64; n++) for (int v = 0; v < 3; v++) if (VOIX(o, n, v)) son_reprise(VOIX(o, n, v));
}

/* =====================================================================
 *  Banques propres à une scène : la liste des fichiers vient des tables de l'exe
 * ===================================================================== */
#define LISTES_SONS   ((const uint16_t *const *)0x00457FC8)   /* [scène] : n° de sons, fin = 0xFFFF */
#define NOMS_SONS     ((const char *const *)0x00458000)       /* [n° de son] : nom du fichier */
#define LISTES_IMAGES ((const uint16_t *const *)0x00458450)   /* [liste] : n° d'images, fin = 0xFFFF */
#define NOMS_IMAGES   ((const char *const *)0x00458488)       /* [n° d'image] : nom du fichier */

/* 0x417C50 : banque de bruitages de la scène n (classe 0x42FBA8) */
static uint8_t *THISCALL sons_scene_construire(uint8_t *o, uint32_t n) {
    banque_son_construire(o);
    VT(o) = (void **)0x0042FBA8;
    const uint16_t *l = LISTES_SONS[n & 0xFFFF];
    if (l)
        for (int i = 0; i < 64 && l[i] != 0xFFFF; i++) banque_son_charger(o, l[i], NOMS_SONS[l[i]]);
    return o;
}
/* 0x417D00 (simple saut vers 0x404940) et 0x417CE0 */
static void __fastcall sons_scene_detruire(uint8_t *o) { banque_son_detruire(o); }
static uint8_t *THISCALL sons_scene_supprimer(uint8_t *o, uint32_t f) {
    sons_scene_detruire(o);
    if (f & 1) liberer(o);
    return o;
}

/* 0x418B10 : charge une liste d'images ; les images n° 0 à 16 ont aussi leur copie partagée */
static void THISCALL images_scene_charger(uint8_t *o, uint32_t liste) {
    const uint16_t *l = LISTES_IMAGES[liste & 0xFFFF];
    for (int i = 0; i < 128 && l[i] != 0xFFFF; i++)
        banque_img_charger(o, l[i], NOMS_IMAGES[l[i]], l[i] < 0x11);
}
/* 0x418A70 : banque d'images d'une scène (classe 0x42FBD4) : liste commune puis, si non nulle, une seconde */
/* attention à l'ordre réel des arguments : (liste1, palette, liste2) */
static uint8_t *THISCALL images_scene_construire(uint8_t *o, uint32_t liste1, void *pal, uint32_t liste2) {
    banque_img_construire(o, pal);
    VT(o) = (void **)0x0042FBD4;
    images_scene_charger(o, liste1);
    if ((uint16_t)liste2) images_scene_charger(o, liste2);
    return o;
}
/* 0x418B00 (simple saut vers 0x404CF0) et 0x418AE0 */
static void __fastcall images_scene_detruire(uint8_t *o) { banque_img_detruire(o); }
static uint8_t *THISCALL images_scene_supprimer(uint8_t *o, uint32_t f) {
    images_scene_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x418A60 : méthode d'une scène : restaure les images de sa banque (champ 0x8E4) */
static int __fastcall scene_restaurer_images(uint8_t *s) { return banque_img_restaurer(F(uint8_t *, s, 0x8E4)); }
/* 0x407780 et 0x422CF0 : même chose pour d'autres scènes (banque en 0xAF8 ou 0x90C) */
static int __fastcall scene_restaurer_images_af8(uint8_t *s) { return banque_img_restaurer(F(uint8_t *, s, 0xAF8)); }
static int __fastcall scene_restaurer_images_90c(uint8_t *s) { return banque_img_restaurer(F(uint8_t *, s, 0x90C)); }

void ressources_install(void (*hook)(uint32_t, void *)) {
    hook(0x00405A50, (void *)image_remplir);
    hook(0x00405980, (void *)image_creer);
    hook(0x004057D0, (void *)image_prendre);
    hook(0x004057F0, (void *)image_restaurer);
    hook(0x00405690, (void *)image_construire);
    hook(0x00405790, (void *)image_detruire);
    hook(0x00405770, (void *)image_supprimer);
    hook(0x00405840, (void *)image_copier);
    hook(0x004058A0, (void *)image_copier_fx);
    hook(0x00405910, (void *)image_copier_fx2);
    hook(0x00405190, (void *)copie_remplir);
    hook(0x004050D0, (void *)copie_creer);
    hook(0x00404F10, (void *)copie_construire);
    hook(0x00404F70, (void *)copie_detruire);
    hook(0x00404F50, (void *)copie_supprimer);
    hook(0x00404F90, (void *)copie_prendre);
    hook(0x00405000, (void *)copie_lacher);
    hook(0x00404FB0, (void *)copie_restaurer);
    hook(0x00405030, (void *)copie_copier);
    hook(0x00405080, (void *)copie_copier2);
    hook(0x00404C90, (void *)banque_img_construire);
    hook(0x00404CF0, (void *)banque_img_detruire);
    hook(0x00404CD0, (void *)banque_img_supprimer);
    hook(0x00404D40, (void *)banque_img_charger);
    hook(0x00404EC0, (void *)banque_img_restaurer);
    hook(0x00405220, (void *)son_construire);
    hook(0x00405270, (void *)son_dupliquer);
    hook(0x004052E0, (void *)son_detruire);
    hook(0x00405250, (void *)son_supprimer);
    hook(0x00405500, (void *)son_jouer);
    hook(0x00405550, (void *)son_boucler);
    hook(0x004055A0, (void *)son_couper);
    hook(0x004055C0, (void *)son_joue);
    hook(0x004055F0, (void *)son_boucle);
    hook(0x00405620, (void *)son_pause);
    hook(0x00405650, (void *)son_reprise);
    hook(0x004048C0, (void *)banque_son_construire);
    hook(0x00404940, (void *)banque_son_detruire);
    hook(0x00404920, (void *)banque_son_supprimer);
    hook(0x00404980, (void *)banque_son_charger);
    hook(0x00404A60, (void *)banque_son_jouer);
    hook(0x00404AD0, (void *)banque_son_boucler);
    hook(0x00404B40, (void *)banque_son_couper_voix);
    hook(0x00404BB0, (void *)banque_son_couper);
    hook(0x00404C30, (void *)banque_son_pause);
    hook(0x00404C60, (void *)banque_son_reprise);
    hook(0x00417C50, (void *)sons_scene_construire);
    hook(0x00417CE0, (void *)sons_scene_supprimer);
    hook(0x00417D00, (void *)sons_scene_detruire);
    hook(0x00418A60, (void *)scene_restaurer_images);
    hook(0x00407780, (void *)scene_restaurer_images_af8);
    hook(0x00422CF0, (void *)scene_restaurer_images_90c);
    hook(0x00418A70, (void *)images_scene_construire);
    hook(0x00418AE0, (void *)images_scene_supprimer);
    hook(0x00418B00, (void *)images_scene_detruire);
    hook(0x00418B10, (void *)images_scene_charger);
}
