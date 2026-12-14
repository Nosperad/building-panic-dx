/* =====================================================================
 *  Noyau des objets affichables et des scènes - réécriture
 * =====================================================================
 *  Tout ce qui s'affiche est un « nœud » rangé dans l'une des 5 couches d'une scène
 *  (listes chaînées triées par profondeur).
 *    nœud        0x42F090 : 0x04 suivant, 0x08 précédent, 0x0C couche, 0x10 visible,
 *                           0x14 x, 0x18 y, 0x1C z (profondeur)
 *    objet       0x42F000 : 0x20 scène, 0x24 image, 0x28 corps, 0x2C actif
 *    sprite      0x42F020 : + 0x30 miroir horizontal, 0x34 miroir vertical, 0x38 animation finie,
 *                           0x3C fantôme, 0x48 table d'animations, 0x4C étape d'animation,
 *                           0x50 rectangle source, 0x54 rectangle à l'écran, 0x58 boîte de contact,
 *                           0x5C côtés touchés, 0x5E paramètre de lancement, 0x60 dernier contact
 *    sprite double 0x42F050 : + 0x64 image déjà retournée (pour le miroir)
 *  Scène (0x42F0B0) : 0x04 / 0x08 palettes, 0x0C prête, 0x10 finie, 0x18 minuteur,
 *    0x1C.. têtes des couches [5], 0x30.. nombre d'objets par couche [5], 0x3C description,
 *    0x840.. fondus et palettes, 0x8D0 état, 0x8D4 entrées
 */
#include "objet_base.h"
#include <string.h>


typedef int  (THISCALL *M2p)(void *, void *, void *);   /* méthode à deux pointeurs */

static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;

#define SCENE(o)  F(void *, o, 0x20)
#define IMAGE(o)  F(void *, o, 0x24)
#define CORPS(o)  F(uint8_t *, o, 0x28)
static void ajouter(void *o) { ((M1)0x00401F60)(SCENE(o), (uint32_t)o); }   /* dans sa couche */
static void retirer(void *o) { ((M1)0x00401FB0)(SCENE(o), (uint32_t)o); }
static void image_prendre(void *img) { ((M0)0x004057D0)(img); }
static void image_rendre(void *img) { ((M0)0x00405000)(img); }

/* place un objet (via son corps s'il en a un) */
static void placer(uint8_t *o, int x, int y) {
    double dx = (double)x, dy = (double)y;
    if (CORPS(o)) { F(double, CORPS(o), 0x10) = dx; X(F(uint8_t *, CORPS(o), 8)) = (int)dx; } else X(o) = (int)dx;
    if (CORPS(o)) { F(double, CORPS(o), 0x18) = dy; Y(F(uint8_t *, CORPS(o), 8)) = (int)dy; } else Y(o) = (int)dy;
}

/* ---------------------------------------------------------------------
 *  Nœud
 * --------------------------------------------------------------------- */
/* 0x401CD0 */
static uint8_t *__fastcall noeud_construire(uint8_t *n) {
    F(void *, n, 4) = F(void *, n, 8) = NULL;
    F(uint16_t, n, 0xC) = 2;
    F(int, n, 0x10) = 1;
    X(n) = Y(n) = F(int, n, 0x1C) = 0;
    VT(n) = (void **)0x0042F090;
    return n;
}
static void __fastcall noeud_detruire(uint8_t *n) { VT(n) = (void **)0x0042F090; }      /* 0x401D20 */
static uint8_t *THISCALL noeud_supprimer(uint8_t *n, uint32_t f) {                       /* 0x401D00 */
    noeud_detruire(n);
    if (f & 1) liberer(n);
    return n;
}
/* 0x401D30 : couche (0..4, sinon 1) */
static void THISCALL noeud_couche(uint8_t *n, uint32_t c) { F(uint16_t, n, 0xC) = (uint16_t)c < 5 ? (uint16_t)c : 1; }

/* tête de couche (0x42F0A0) */
static void __fastcall tete_detruire(uint8_t *n) { VT(n) = (void **)0x0042F0A0; noeud_detruire(n); }   /* 0x4024A0 */
static uint8_t *THISCALL tete_supprimer(uint8_t *n, uint32_t f) {                        /* 0x402480 */
    tete_detruire(n);
    if (f & 1) liberer(n);
    return n;
}

/* ---------------------------------------------------------------------
 *  Objet
 * --------------------------------------------------------------------- */
/* 0x401000 */
static uint8_t *THISCALL objet_construire(uint8_t *o, void *s, void *img) {
    noeud_construire(o);
    SCENE(o) = s;
    CORPS(o) = NULL;
    ACTIF(o) = 0;
    IMAGE(o) = img;
    VT(o) = (void **)0x0042F000;
    return o;
}
static void __fastcall objet_detruire(uint8_t *o) { VT(o) = (void **)0x0042F000; noeud_detruire(o); }   /* 0x401050 */
static uint8_t *THISCALL objet_supprimer(uint8_t *o, uint32_t f) {                       /* 0x401030 */
    objet_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x401060 : active l'objet à (x, y) */
static int THISCALL objet_afficher(uint8_t *o, int x, int y) {
    if (ACTIF(o)) return 0;
    placer(o, x, y);
    image_prendre(IMAGE(o));
    ((M0)VT(o)[4])(o);
    ajouter(o);
    ACTIF(o) = 1;
    return 1;
}
/* 0x4010E0 : active l'objet sur place */
static int __fastcall objet_activer(uint8_t *o) {
    if (ACTIF(o)) return 0;
    image_prendre(IMAGE(o));
    ((M0)VT(o)[4])(o);
    ajouter(o);
    ACTIF(o) = 1;
    return 1;
}
/* 0x401110 : désactive */
static void __fastcall objet_desactiver(uint8_t *o) {
    if (!ACTIF(o)) return;
    ((M0)VT(o)[5])(o);
    retirer(o);
    image_rendre(IMAGE(o));
    ACTIF(o) = 0;
}
/* 0x4011D0 : couche (seulement inactif) */
static void THISCALL objet_couche(uint8_t *o, uint32_t c) {
    if (ACTIF(o)) return;
    F(uint16_t, o, 0xC) = (uint16_t)c < 5 ? (uint16_t)c : 1;
}
/* 0x401200 : recharge son image */
static void __fastcall objet_recharger(uint8_t *o) { ((M0)0x004057F0)(IMAGE(o)); }

/* ---------------------------------------------------------------------
 *  Sprite
 * --------------------------------------------------------------------- */
/* 0x401210 */
static uint8_t *THISCALL sprite_construire(uint8_t *o, void *s, void *img, void *table) {
    noeud_construire(o);
    SCENE(o) = s;
    IMAGE(o) = img;
    memset(o + 0x28, 0, 6 * 4);                                      /* 0x28..0x3C */
    F(void *, o, 0x48) = table;
    F(uint16_t, o, 0x5C) = F(uint16_t, o, 0x5E) = 0;
    F(void *, o, 0x60) = NULL;
    VT(o) = (void **)0x0042F020;
    if (!img) erreur(0x258, 1, (const char *)0x00433080);
    jeu_anim_arreter(o);                                             /* animation 0 */
    return o;
}
static void __fastcall sprite_detruire(uint8_t *o) { VT(o) = (void **)0x0042F020; noeud_detruire(o); }   /* 0x4012D0 */
static uint8_t *THISCALL sprite_supprimer(uint8_t *o, uint32_t f) {                      /* 0x4012B0 */
    sprite_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x4012E0 : lance le sprite à (x, y) avec un paramètre */
static int THISCALL sprite_lancer(uint8_t *o, int x, int y, uint32_t p) {
    if (ACTIF(o)) return 0;
    placer(o, x, y);
    F(uint16_t, o, 0x5E) = (uint16_t)p;
    image_prendre(IMAGE(o));
    ((M0)VT(o)[7])(o);
    ajouter(o);
    ACTIF(o) = 1;
    return 1;
}
/* 0x401370 : idem avec la profondeur */
static int THISCALL sprite_lancer_z(uint8_t *o, int x, int y, int z, uint32_t p) {
    if (ACTIF(o)) return 0;
    placer(o, x, y);
    double dz = (double)z;
    if (CORPS(o)) { F(double, CORPS(o), 0x20) = dz; F(int, F(uint8_t *, CORPS(o), 8), 0x1C) = (int)dz; }
    else F(int, o, 0x1C) = (int)dz;
    F(uint16_t, o, 0x5E) = (uint16_t)p;
    image_prendre(IMAGE(o));
    ((M0)VT(o)[7])(o);
    ajouter(o);
    ACTIF(o) = 1;
    return 1;
}
/* 0x401420 : désactive */
static void __fastcall sprite_desactiver(uint8_t *o) {
    if (!ACTIF(o)) return;
    ((M0)VT(o)[8])(o);
    retirer(o);
    image_rendre(IMAGE(o));
    ACTIF(o) = 0;
}
/* 0x401450 : dessin (méthode 3) */
static int __fastcall sprite_dessiner(uint8_t *o) {
    if (!ACTIF(o)) return 1;
    int src[4], dst[4];
    ((void (THISCALL *)(void *, void *, void *))VT(o)[10])(o, src, dst);   /* rectangles */
    if (!((M2p)VT(o)[9])(o, src, dst)) return 1;                         /* découpage à l'écran */
    void *img = IMAGE(o);
    if (F(int, o, 0x30))
        return ((int (THISCALL *)(void *, void *, void *, int))VT(img)[2])(img, src, dst, 1);   /* en miroir */
    return ((M2p)VT(img)[1])(img, src, dst);
}

/* ---------------------------------------------------------------------
 *  Sprite double (avec image retournée toute prête)
 * --------------------------------------------------------------------- */
/* 0x4017B0 */
static uint8_t *THISCALL double_construire(uint8_t *o, void *s, void *img, void *table, void *img2) {
    sprite_construire(o, s, img, table);
    VT(o) = (void **)0x0042F050;
    F(void *, o, 0x64) = img2;
    return o;
}
static void __fastcall double_detruire(uint8_t *o) { VT(o) = (void **)0x0042F050; sprite_detruire(o); }   /* 0x401800 */
static uint8_t *THISCALL double_supprimer(uint8_t *o, uint32_t f) {                       /* 0x4017E0 */
    double_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x401810 / 0x401820 : prend / rend l'image retournée */
static void __fastcall double_prendre(uint8_t *o) { if (F(void *, o, 0x64)) ((M0)0x00404F90)(F(void *, o, 0x64)); }
static void __fastcall double_rendre(uint8_t *o) { if (F(void *, o, 0x64)) image_rendre(F(void *, o, 0x64)); }
/* 0x401830 : dessin */
static int __fastcall double_dessiner(uint8_t *o) {
    if (!ACTIF(o)) return 1;
    if (!F(void *, o, 0x64)) return sprite_dessiner(o);
    int src[4], dst[4];
    ((void (THISCALL *)(void *, void *, void *))VT(o)[10])(o, src, dst);
    if (!((M2p)VT(o)[9])(o, src, dst)) return 1;
    void *img = F(int, o, 0x30) ? F(void *, o, 0x64) : IMAGE(o);
    return ((M2p)VT(img)[1])(img, src, dst);
}
/* 0x4018B0 : rectangles source et écran (le miroir prend la partie symétrique de l'image retournée) */
static void THISCALL double_rectangles(uint8_t *o, int *src, int *dst) {
    if (!F(void *, o, 0x64)) { ((void (THISCALL *)(void *, void *, void *))0x004014D0)(o, src, dst); return; }
    const int *r = F(const int *, o, 0x50), *e = F(const int *, o, 0x54);
    src[1] = r[1];
    src[3] = r[3];
    if (F(int, o, 0x30)) {
        void *img2 = F(void *, F(uint8_t *, F(uint8_t *, o, 0x64), 8), 0x14);
        src[0] = ((M0i)0x004042F0)(img2) - F(const int *, o, 0x50)[2];
        src[2] = ((M0i)0x004042F0)(F(void *, F(uint8_t *, F(uint8_t *, o, 0x64), 8), 0x14)) - F(const int *, o, 0x50)[0];
        dst[0] = X(o) - F(const int *, o, 0x54)[2];
        dst[2] = X(o) - F(const int *, o, 0x54)[0];
    } else {
        src[0] = r[0];
        src[2] = r[2];
        dst[0] = e[0] + X(o);
        dst[2] = e[2] + X(o);
    }
    dst[1] = F(const int *, o, 0x54)[1] + Y(o);
    dst[3] = F(const int *, o, 0x54)[3] + Y(o);
}
/* 0x401990 : découpage à l'écran (640 x 480) */
static int THISCALL double_decouper(uint8_t *o, int *src, int *dst) {
    if (!F(void *, o, 0x64)) return ((M2p)0x00401560)(o, src, dst);
    if (dst[3] < 1 || dst[1] > 0x1DF || dst[2] < 1 || dst[0] > 0x27F) return 0;
    if (dst[0] < 0) { src[0] -= dst[0]; dst[0] = 0; }
    if (dst[1] < 0) { src[1] -= dst[1]; dst[1] = 0; }
    if (dst[2] > 0x280) { src[2] += 0x280 - dst[2]; dst[2] = 0x280; }
    if (dst[3] > 0x1E0) { src[3] += 0x1E0 - dst[3]; dst[3] = 0x1E0; }
    return src[0] < src[2] && src[1] < src[3];
}

/* petites classes de base */
static uint8_t *__fastcall base7c_construire(uint8_t *o) { VT(o) = (void **)0x0042F07C; return o; }   /* 0x401A70 */
static void __fastcall base7c_detruire(uint8_t *o) { VT(o) = (void **)0x0042F07C; }                   /* 0x401AA0 */
static uint8_t *THISCALL base7c_supprimer(uint8_t *o, uint32_t f) { base7c_detruire(o); if (f & 1) liberer(o); return o; }
static uint8_t *__fastcall entrees_construire(uint8_t *o) {                                         /* 0x401BF0 */
    F(int, o, 4) = F(int, o, 8) = F(int, o, 0xC) = F(int, o, 0x10) = 0;
    VT(o) = (void **)0x0042F080;
    return o;
}
static void __fastcall entrees_detruire(uint8_t *o) { VT(o) = (void **)0x0042F080; }                  /* 0x401C30 */
static uint8_t *THISCALL entrees_supprimer(uint8_t *o, uint32_t f) { entrees_detruire(o); if (f & 1) liberer(o); return o; }

/* ---------------------------------------------------------------------
 *  Scène
 * --------------------------------------------------------------------- */
#define MODE_256 (*(const int *)0x00456998)     /* affichage en 256 couleurs : toute la palette */

/* 0x401D60 : constructeur */
static uint8_t *THISCALL scene_construire(uint8_t *s, void *desc) {
    memset(s + 4, 0, 6 * 4);                                         /* 0x04..0x18 */
    F(void *, s, 0x3C) = desc;
    F(uint16_t, s, 0x844) = F(uint16_t, s, 0x846) = 0;
    s[0x848] = s[0x849] = s[0x84A] = 0;
    F(uint16_t, s, 0x84C) = F(uint16_t, s, 0x84E) = 0;
    F(uint16_t, s, 0x8D0) = 0;
    F(void *, s, 0x8D4) = NULL;
    VT(s) = (void **)0x0042F0B0;
    for (int c = 0; c < 5; c++) {                                    /* têtes des 5 couches */
        F(void *, s, 0x1C + c * 4) = NULL;
        uint8_t *t = nouveau(0x20);
        if (t) { noeud_construire(t); VT(t) = (void **)0x0042F0A0; }
        F(uint8_t *, s, 0x1C + c * 4) = t;
        F(void *, t, 8) = NULL;
        F(void *, F(uint8_t *, s, 0x1C + c * 4), 4) = NULL;
        F(uint16_t, s, 0x30 + c * 2) = 0;
    }
    memset(s + 0x850, 0, 8 * 4);
    if (MODE_256) { F(uint16_t, s, 0x840) = 0; F(uint16_t, s, 0x842) = 0x100; }
    else { F(uint16_t, s, 0x840) = 0xA; F(uint16_t, s, 0x842) = 0xEC; }     /* hors couleurs réservées */
    int (*palette)(void *, void *) = (int (*)(void *, void *))0x00406880;
    if (palette(s + 4, desc) && palette(s + 8, desc) && ((int (*)(void *))0x004068D0)(s + 4))
        F(int, s, 0xC) = 1;
    return s;
}
/* 0x401F00 : destructeur */
static void __fastcall scene_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042F0B0;
    for (int k = 8; k >= 4; k -= 4) {                                /* palettes (objets COM) */
        IUnknown *p = F(IUnknown *, s, k);
        if (p) { p->lpVtbl->Release(p); F(void *, s, k) = NULL; }
    }
    for (int c = 0; c < 5; c++) {
        void *t = F(void *, s, 0x1C + c * 4);
        if (t) { ((M1)VT(t)[0])(t, 1); F(void *, s, 0x1C + c * 4) = NULL; }
    }
}
static uint8_t *THISCALL scene_supprimer(uint8_t *s, uint32_t f) {                       /* 0x401EE0 */
    scene_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x402220 / 0x4024B0 : fondu de sortie / d'entrée sur la plage de couleurs du jeu */
static void THISCALL fondu_sortie(void *s, uint32_t a, uint32_t b) {
    ((void (THISCALL *)(void *, uint32_t, uint32_t, uint32_t, uint32_t))0x00402150)(s, a, b, MODE_256 ? 0 : 0xA, MODE_256 ? 0x100 : 0xEC);
}
static void THISCALL fondu_entree(void *s, uint32_t a, uint32_t b) {
    ((void (THISCALL *)(void *, uint32_t, uint32_t, uint32_t, uint32_t))0x00402260)(s, a, b, MODE_256 ? 0 : 0xA, MODE_256 ? 0x100 : 0xEC);
}

/* 0x402A10 : échange deux nœuds voisins (a juste avant b) */
static void THISCALL noeuds_echanger(void *s, uint8_t *a, uint8_t *b) {
    (void)s;
    uint8_t *p = F(uint8_t *, a, 8);
    F(uint8_t *, b, 8) = p;
    if (p) F(uint8_t *, p, 4) = b;
    uint8_t *n = F(uint8_t *, b, 4);
    F(uint8_t *, a, 4) = n;
    if (n) F(uint8_t *, n, 8) = a;
    F(uint8_t *, a, 8) = b;
    F(uint8_t *, b, 4) = a;
}
/* 0x402A40 : tri d'une couche par profondeur (une passe : un échange au plus par nœud) */
static void THISCALL couche_trier(void *s, uint8_t *tete, uint32_t inutilise) {
    (void)inutilise;
    uint8_t *n = F(uint8_t *, tete, 4);
    if (!n || !(n = F(uint8_t *, n, 4))) return;
    while (n) {
        uint8_t *suivant = F(uint8_t *, n, 4);
        uint8_t *p = F(uint8_t *, n, 8);
        if (p != tete && F(int, p, 0x1C) > F(int, n, 0x1C)) noeuds_echanger(s, p, n);
        n = suivant;
    }
}

void noyau_install(void (*hook)(uint32_t, void *)) {
    hook(0x00401CD0, (void *)noeud_construire);
    hook(0x00401D20, (void *)noeud_detruire);
    hook(0x00401D00, (void *)noeud_supprimer);
    hook(0x00401D30, (void *)noeud_couche);
    hook(0x004024A0, (void *)tete_detruire);
    hook(0x00402480, (void *)tete_supprimer);
    hook(0x00401000, (void *)objet_construire);
    hook(0x00401050, (void *)objet_detruire);
    hook(0x00401030, (void *)objet_supprimer);
    hook(0x00401060, (void *)objet_afficher);
    hook(0x004010E0, (void *)objet_activer);
    hook(0x00401110, (void *)objet_desactiver);
    hook(0x004011D0, (void *)objet_couche);
    hook(0x00401200, (void *)objet_recharger);
    hook(0x00401210, (void *)sprite_construire);
    hook(0x004012D0, (void *)sprite_detruire);
    hook(0x004012B0, (void *)sprite_supprimer);
    hook(0x004012E0, (void *)sprite_lancer);
    hook(0x00401370, (void *)sprite_lancer_z);
    hook(0x00401420, (void *)sprite_desactiver);
    hook(0x00401450, (void *)sprite_dessiner);
    hook(0x004017B0, (void *)double_construire);
    hook(0x00401800, (void *)double_detruire);
    hook(0x004017E0, (void *)double_supprimer);
    hook(0x00401810, (void *)double_prendre);
    hook(0x00401820, (void *)double_rendre);
    hook(0x00401830, (void *)double_dessiner);
    hook(0x004018B0, (void *)double_rectangles);
    hook(0x00401990, (void *)double_decouper);
    hook(0x00401A70, (void *)base7c_construire);
    hook(0x00401AA0, (void *)base7c_detruire);
    hook(0x00401A80, (void *)base7c_supprimer);
    hook(0x00401BF0, (void *)entrees_construire);
    hook(0x00401C30, (void *)entrees_detruire);
    hook(0x00401C10, (void *)entrees_supprimer);
    hook(0x00401D60, (void *)scene_construire);
    hook(0x00401F00, (void *)scene_detruire);
    hook(0x00401EE0, (void *)scene_supprimer);
    hook(0x00402220, (void *)fondu_sortie);
    hook(0x004024B0, (void *)fondu_entree);
    hook(0x00402A10, (void *)noeuds_echanger);
    hook(0x00402A40, (void *)couche_trier);
}
