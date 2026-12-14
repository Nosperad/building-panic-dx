/* =====================================================================
 *  Corps physiques, zones de contact, collisions - réécriture
 * =====================================================================
 *  Un objet animé peut avoir un « corps » (0x28) qui tient sa position en virgule
 *  flottante (0x10 x, 0x18 y, 0x20 z) et la recopie en entiers dans l'objet (0x14, 0x18).
 *    base         0x42F088 : 0x08 objet
 *    simple       0x42FFD0 : la position est seulement recopiée
 *    orienté      0x430588 : 0x28 vitesse, 0x30 direction (angle sur 8 bits + signes), 0x32/0x33 signes
 *    à vitesse    0x430590 : 0x28 vitesse x, 0x30 vitesse y, 0x38/0x39 sens x/y
 *  Zone de contact (0x42FFCC) : 0x04 objet, 0x08 corps.
 *  Boîte de contact d'un objet : 0x58 -> {gauche, haut, droite, bas}, retournée selon
 *  0x30 (miroir horizontal) et 0x34 (miroir vertical).
 *  Le calcul en virgule flottante suit exactement l'ordre de l'original (double précision).
 */
#include "objet_base.h"
static void lancer(void *o, int x, int y) { ((M3)VT(o)[5])(o, (uint32_t)x, (uint32_t)y, 0); }



static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;

#define OBJET(c)  F(uint8_t *, c, 0x08)
#define PX(c)     F(double, c, 0x10)
#define PY(c)     F(double, c, 0x18)

/* ---------------------------------------------------------------------
 *  Corps
 * --------------------------------------------------------------------- */

/* 0x401C70 : corps de base : reprend la position de l'objet */
static uint8_t *THISCALL corps_construire(uint8_t *c, uint8_t *o) {
    OBJET(c) = o;
    PX(c) = (double)X(o);
    PY(c) = (double)Y(o);
    F(double, c, 0x20) = (double)F(int, o, 0x1C);
    VT(c) = (void **)0x0042F088;
    return c;
}
static void __fastcall corps_detruire(uint8_t *c) { VT(c) = (void **)0x0042F088; }   /* 0x401CC0 */
static uint8_t *THISCALL corps_supprimer(uint8_t *c, uint32_t f) {                 /* 0x401CA0 */
    corps_detruire(c);
    if (f & 1) liberer(c);
    return c;
}

/* 0x4241D0 : corps simple */
static uint8_t *THISCALL simple_construire(uint8_t *c, uint8_t *o) {
    corps_construire(c, o);
    VT(c) = (void **)0x0042FFD0;
    return c;
}
static void __fastcall simple_detruire(uint8_t *c) { VT(c) = (void **)0x0042FFD0; corps_detruire(c); }   /* 0x424210 */
static uint8_t *THISCALL simple_supprimer(uint8_t *c, uint32_t f) {                 /* 0x4241F0 */
    simple_detruire(c);
    if (f & 1) liberer(c);
    return c;
}
/* 0x424220 : recopie la position dans l'objet */
static void __fastcall simple_bouger(uint8_t *c) {
    X(OBJET(c)) = (int)PX(c);
    Y(OBJET(c)) = (int)PY(c);
}

/* 0x424250 : corps orienté */
static uint8_t *THISCALL oriente_construire(uint8_t *c, uint8_t *o) {
    corps_construire(c, o);
    F(uint16_t, c, 0x30) = 0x105A;
    F(double, c, 0x28) = 0.0;
    c[0x32] = 1;
    c[0x33] = 0xFF;
    VT(c) = (void **)0x00430588;
    return c;
}
static void __fastcall oriente_detruire(uint8_t *c) { VT(c) = (void **)0x00430588; corps_detruire(c); }   /* 0x4242A0 */
static uint8_t *THISCALL oriente_supprimer(uint8_t *c, uint32_t f) {               /* 0x424280 */
    oriente_detruire(c);
    if (f & 1) liberer(c);
    return c;
}
/* 0x4242B0 : avance de « vitesse » dans la direction donnée
 * (octet bas = angle dans les tables cos/sin, 0x1000 = vers la droite, 0x100 = vers le bas) */
static void THISCALL oriente_avancer(uint8_t *c, double vitesse, uint32_t dir) {
    int8_t sx = (dir & 0x1000) ? 1 : -1, sy = (dir & 0x100) ? 1 : -1;
    unsigned a = dir & 0xFF;
    c[0x32] = (uint8_t)sx;
    c[0x33] = (uint8_t)sy;
    double dx = ((const double *)0x004302B0)[a] * vitesse * (double)sx;
    PX(c) = dx + PX(c);
    X(OBJET(c)) = (int)PX(c);
    double dy = ((const double *)0x0042FFD8)[a] * vitesse * (double)(int8_t)c[0x33];
    PY(c) = dy + PY(c);
    Y(OBJET(c)) = (int)PY(c);
}
/* 0x424350 : une image */
static void __fastcall oriente_bouger(uint8_t *c) { oriente_avancer(c, F(double, c, 0x28), F(uint16_t, c, 0x30)); }

/* 0x424370 : corps à vitesse */
static uint8_t *THISCALL vitesse_construire(uint8_t *c, uint8_t *o) {
    corps_construire(c, o);
    VT(c) = (void **)0x00430590;
    F(double, c, 0x28) = 0.0;
    F(double, c, 0x30) = 0.0;
    c[0x38] = c[0x39] = 1;
    return c;
}
static void __fastcall vitesse_detruire(uint8_t *c) { VT(c) = (void **)0x00430590; corps_detruire(c); }   /* 0x4243C0 */
static uint8_t *THISCALL vitesse_supprimer(uint8_t *c, uint32_t f) {               /* 0x4243A0 */
    vitesse_detruire(c);
    if (f & 1) liberer(c);
    return c;
}
/* 0x4243D0 / 0x424400 / 0x424430 : déplacements (dans le sens 0x38 / 0x39) */
static void THISCALL vitesse_dx(uint8_t *c, double dx) {
    PX(c) = (double)(int8_t)c[0x38] * dx + PX(c);
    X(OBJET(c)) = (int)PX(c);
}
static void THISCALL vitesse_dy(uint8_t *c, double dy) {
    PY(c) = (double)(int8_t)c[0x39] * dy + PY(c);
    Y(OBJET(c)) = (int)PY(c);
}
static void THISCALL vitesse_dxdy(uint8_t *c, double dx, double dy) {
    vitesse_dx(c, dx);
    vitesse_dy(c, dy);
}
/* 0x424480 : une image */
static void __fastcall vitesse_bouger(uint8_t *c) { vitesse_dxdy(c, F(double, c, 0x28), F(double, c, 0x30)); }

/* ---------------------------------------------------------------------
 *  Zones de contact
 * --------------------------------------------------------------------- */

/* 0x423DC0 */
static uint8_t *THISCALL zone_construire(uint8_t *z, void *o, void *corps) {
    F(void *, z, 4) = o;
    F(void *, z, 8) = corps;
    VT(z) = (void **)0x0042FFCC;
    return z;
}
static void __fastcall zone_detruire(uint8_t *z) { VT(z) = (void **)0x0042FFCC; }   /* 0x423E00 */
static uint8_t *THISCALL zone_supprimer(uint8_t *z, uint32_t f) {                   /* 0x423DE0 */
    zone_detruire(z);
    if (f & 1) liberer(z);
    return z;
}

/* bords de la boîte de contact d'un objet, relatifs à sa position (selon ses miroirs) */
static int gauche(uint8_t *o) { const int *b = F(const int *, o, 0x58); return F(int, o, 0x30) ? -b[2] : b[0]; }
static int droite(uint8_t *o) { const int *b = F(const int *, o, 0x58); return F(int, o, 0x30) ? -b[0] : b[2]; }
static int haut(uint8_t *o)   { const int *b = F(const int *, o, 0x58); return F(int, o, 0x34) ? -b[3] : b[1]; }
static int bas(uint8_t *o)    { const int *b = F(const int *, o, 0x58); return F(int, o, 0x34) ? -b[1] : b[3]; }

/* 0x423E10 : les boîtes de contact de l'objet de la zone et de b se chevauchent-elles ?
 * (objets sans contact ou « fantômes » exclus) */
static int THISCALL zone_chevauche(uint8_t *z, uint8_t *b) {
    uint8_t *a = F(uint8_t *, z, 4);
    if (!F(uint16_t, F(uint8_t *, a, 0x4C), 6) || F(int, a, 0x3C)) return 0;
    if (!F(uint16_t, F(uint8_t *, b, 0x4C), 6) || F(int, b, 0x3C)) return 0;
    if (haut(a) + Y(a) >= bas(b) + Y(b)) return 0;
    if (bas(a) + Y(a) <= haut(b) + Y(b)) return 0;
    if (gauche(a) + X(a) >= droite(b) + X(b)) return 0;
    if (droite(a) + X(a) <= gauche(b) + X(b)) return 0;
    return 1;
}

static int abs_i(int v) { return v < 0 ? -v : v; }

/* 0x423F30 : contact avec b : chacun note l'autre (0x60) et de quel côté il est touché (0x5C :
 * 1 dessus, 2 dessous, 0x10 gauche, 0x20 droite ; 0x8000 = contact) */
static int THISCALL zone_contact(uint8_t *z, uint8_t *b) {
    if (!zone_chevauche(z, b)) return 0;
    uint8_t *a = F(uint8_t *, z, 4);
    F(void *, a, 0x60) = b;
    F(void *, b, 0x60) = F(void *, z, 4);
    a = F(uint8_t *, z, 4);
    int dx1 = X(a) - X(b) + gauche(a) - droite(b);
    int dy1 = Y(a) - Y(b) + haut(a) - bas(b);
    int dx2 = X(a) - X(b) + droite(a) - gauche(b);
    int dy2 = Y(a) - Y(b) + bas(a) - haut(b);
    int cote_x = 0, cote_y = 0;
    int demi_l = (droite(a) - gauche(a)) >> 1, demi_h = (bas(a) - haut(a)) >> 1;
    if (abs_i(dx1) < abs_i(dx2)) { if (abs_i(dx1) < demi_l) cote_x = 0x10; }
    else if (abs_i(dx2) < demi_l) cote_x = 0x20;
    if (abs_i(dy1) < abs_i(dy2)) { if (abs_i(dy1) < demi_h) cote_y = 1; }
    else if (abs_i(dy2) < demi_h) cote_y = 2;
    uint16_t m = (uint16_t)(cote_y | cote_x | 0x8000);
    F(uint16_t, a, 0x5C) = m;
    uint16_t inv = cote_x == 0 ? 3 : (cote_y == 0 ? 0x30 : 0x33);  /* côté opposé pour b */
    F(uint16_t, b, 0x5C) = (uint16_t)((F(uint16_t, F(uint8_t *, z, 4), 0x5C) ^ inv) | 0x8000);
    return 1;
}

/* ---------------------------------------------------------------------
 *  Compteur de manches du duel (classe 0x42FFA0) : 0x64 valeur, 0x68 dizaines
 * --------------------------------------------------------------------- */

/* 0x423B40 : constructeur */
static uint8_t *THISCALL manches_construire(uint8_t *o, void *s, uint8_t *img) {
    ((void (THISCALL *)(void *, void *, void *, uint32_t))0x00401210)(o, s, F(void *, img, 0x140), 0x0043E458);
    F(uint16_t, o, 0x64) = 0;
    F(void *, o, 0x68) = NULL;
    VT(o) = (void **)0x0042FFA0;
    if (!F(int, o, 0x2C)) F(uint16_t, o, 0xC) = 4;
    F(int, o, 0x10) = 0;
    uint8_t *d = nouveau(0x6C);
    if (d) jeu_anime_construire(d, s, F(void *, img, 0x140), 0x0043E458, 0);
    F(uint8_t *, o, 0x68) = d;
    if (!d) { erreur(0x1FBC, 1, (const char *)0x004533F8); return o; }
    ((M1)VT(d)[1])(d, 4);
    F(int, F(uint8_t *, o, 0x68), 0x10) = 0;
    return o;
}
/* 0x423C40 : destructeur */
static void __fastcall manches_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042FFA0;
    if (F(void *, o, 0x68)) { ((M1)VT(F(void *, o, 0x68))[0])(F(void *, o, 0x68), 1); F(void *, o, 0x68) = NULL; }
    jeu_sprite_detruire(o);
}
static uint8_t *THISCALL manches_supprimer(uint8_t *o, uint32_t f) {               /* 0x423C20 */
    manches_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x423CA0 : à l'activation */
static void __fastcall manches_activer(uint8_t *o) {
    F(uint16_t, o, 0x64) = 0;
    jeu_anim_arreter(o);
    anim(o, 0);
    lancer(F(void *, o, 0x68), X(o), Y(o) + 0x14);
    F(uint16_t, F(uint8_t *, o, 0x68), 0x66) = 0xA;
    anim(F(void *, o, 0x68), 0xA);
}
/* 0x423CE0 : à la désactivation */
static void __fastcall manches_desactiver(uint8_t *o) { void *d = F(void *, o, 0x68); ((M0)VT(d)[6])(d); }
/* 0x423CF0 : une image */
static void __fastcall manches_image(uint8_t *o) { if (F(int, o, 0x2C)) jeu_anim_avancer(o); }
/* 0x423D00 : une manche de plus (jusqu'à 69), affichée en clignotant */
static void __fastcall manches_ajouter(uint8_t *o) {
    uint16_t v = ++F(uint16_t, o, 0x64);
    if (v > 0x45) { F(uint16_t, o, 0x64) = 0x45; return; }
    int u = v % 10;
    if (u == 0) {
        anim(o, 0);
        uint16_t d = (uint16_t)(F(uint16_t, o, 0x64) / 10 + 0x1B);
        F(uint16_t, F(uint8_t *, o, 0x68), 0x66) = d;
        anim(F(void *, o, 0x68), d);
    } else anim(o, (uint16_t)(u + 0x11));
}
/* 0x423D70 : affichage fixe */
static void __fastcall manches_afficher(uint8_t *o) {
    anim(o, (uint16_t)(F(uint16_t, o, 0x64) % 10));
    uint16_t d = (uint16_t)(F(uint16_t, o, 0x64) / 10 + 0xA);
    F(uint16_t, F(uint8_t *, o, 0x68), 0x66) = d;
    anim(F(void *, o, 0x68), d);
}

void physique_install(void (*hook)(uint32_t, void *)) {
    hook(0x00401C70, (void *)corps_construire);
    hook(0x00401CC0, (void *)corps_detruire);
    hook(0x00401CA0, (void *)corps_supprimer);
    hook(0x004241D0, (void *)simple_construire);
    hook(0x00424210, (void *)simple_detruire);
    hook(0x004241F0, (void *)simple_supprimer);
    hook(0x00424220, (void *)simple_bouger);
    hook(0x00424250, (void *)oriente_construire);
    hook(0x004242A0, (void *)oriente_detruire);
    hook(0x00424280, (void *)oriente_supprimer);
    hook(0x004242B0, (void *)oriente_avancer);
    hook(0x00424350, (void *)oriente_bouger);
    hook(0x00424370, (void *)vitesse_construire);
    hook(0x004243C0, (void *)vitesse_detruire);
    hook(0x004243A0, (void *)vitesse_supprimer);
    hook(0x004243D0, (void *)vitesse_dx);
    hook(0x00424400, (void *)vitesse_dy);
    hook(0x00424430, (void *)vitesse_dxdy);
    hook(0x00424480, (void *)vitesse_bouger);
    hook(0x00423DC0, (void *)zone_construire);
    hook(0x00423E00, (void *)zone_detruire);
    hook(0x00423DE0, (void *)zone_supprimer);
    hook(0x00423E10, (void *)zone_chevauche);
    hook(0x00423F30, (void *)zone_contact);
    hook(0x00423B40, (void *)manches_construire);
    hook(0x00423C40, (void *)manches_detruire);
    hook(0x00423C20, (void *)manches_supprimer);
    hook(0x00423CA0, (void *)manches_activer);
    hook(0x00423CE0, (void *)manches_desactiver);
    hook(0x00423CF0, (void *)manches_image);
    hook(0x00423D00, (void *)manches_ajouter);
    hook(0x00423D70, (void *)manches_afficher);
}
