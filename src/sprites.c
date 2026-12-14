/* =====================================================================
 *  Moteur des sprites (personnages, objets, effets) - réécriture
 * =====================================================================
 *  Dans le jeu d'origine (écrit en C++), chaque sprite est un objet. Les fonctions
 *  ci-dessous sont des « méthodes » : elles reçoivent l'objet dans le registre ECX
 *  (convention « thiscall » de Visual C++), d'où l'attribut THISCALL.
 *
 *  Champs de l'objet sprite utilisés ici (décalages en octets) :
 *    0x14 x, 0x18 y          position à l'écran
 *    0x30 miroir             1 = dessiné retourné gauche/droite
 *    0x38 anim_signal        1 = l'animation vient de finir ou de reboucler
 *    0x40 anim               numéro de l'animation en cours (0xFFFF = aucune)
 *    0x42 etape              étape dans l'animation
 *    0x44 attente            images restantes avant l'étape suivante
 *    0x48 jeu                tables d'animation du personnage (voir AnimSet)
 *    0x4C etape_courante     pointeur vers l'étape en cours (voir AnimStep)
 *    0x50 src                rectangle de l'image dans la planche de sprites
 *    0x54 decal              rectangle d'affichage relatif à la position
 *    0x58 extra              3e rectangle (zone de collision)
 */
#include "jeu.h"

#define SCREEN_W 640
#define SCREEN_H 480

typedef struct { int l, t, r, b; } Rect;
typedef struct {            /* une étape d'animation (12 octets) */
    uint16_t duree;         /* en images */
    uint16_t src, decal, extra;   /* index dans les tables de rectangles */
    uint16_t inutilise;
    uint16_t suite;         /* 0 = s'arrête, 2 = étape suivante, autre = reprend au début */
} AnimStep;
typedef struct {
    AnimStep **anims;       /* anims[n] = liste des étapes de l'animation n */
    Rect *src, *decal, *extra;
} AnimSet;

#define SP_X(s)        F(int, s, 0x14)
#define SP_Y(s)        F(int, s, 0x18)
#define SP_MIROIR(s)   F(int, s, 0x30)
#define SP_SIGNAL(s)   F(int, s, 0x38)
#define SP_ANIM(s)     F(uint16_t, s, 0x40)
#define SP_ETAPE(s)    F(uint16_t, s, 0x42)
#define SP_ATTENTE(s)  F(uint16_t, s, 0x44)
#define SP_JEU(s)      F(AnimSet *, s, 0x48)
#define SP_COURANTE(s) F(AnimStep *, s, 0x4C)
#define SP_SRC(s)      F(Rect *, s, 0x50)
#define SP_DECAL(s)    F(Rect *, s, 0x54)
#define SP_EXTRA(s)    F(Rect *, s, 0x58)

#define g_backbuffer   (*(IDirectDrawSurface7 **)0x0045EC10)

static void prendre_etape(void *s, AnimStep *e) {
    AnimSet *j = SP_JEU(s);
    SP_COURANTE(s) = e;
    SP_SRC(s) = &j->src[e->src];
    SP_DECAL(s) = &j->decal[e->decal];
    SP_EXTRA(s) = &j->extra[e->extra];
}

/* 0x401140 : copie l'image du sprite sur l'image en cours de dessin (avec transparence) */
static int THISCALL sprite_blit(void *s, RECT *src, RECT *dst, IDirectDrawSurface7 *planche) {
    g_backbuffer->lpVtbl->Blt(g_backbuffer, dst, planche, src, DDBLT_WAIT | DDBLT_KEYSRC, NULL);
    return 1;
}

/* 0x4014D0 : calcule le rectangle source (planche) et destination (écran) */
static void THISCALL sprite_rects(void *s, Rect *src, Rect *dst) {
    const Rect *d = SP_DECAL(s);
    *src = *SP_SRC(s);
    if (!SP_MIROIR(s)) { dst->l = SP_X(s) + d->l; dst->r = SP_X(s) + d->r; }
    else               { dst->l = SP_X(s) - d->r; dst->r = SP_X(s) - d->l; }   /* retourné */
    dst->t = SP_Y(s) + d->t;
    dst->b = SP_Y(s) + d->b;
}

/* 0x401560 : découpe le sprite aux bords de l'écran. Renvoie 0 s'il est entièrement dehors. */
static int THISCALL sprite_clip(void *s, Rect *src, Rect *dst) {
    if (dst->b <= 0 || dst->t >= SCREEN_H || dst->r <= 0 || dst->l >= SCREEN_W) return 0;
    int miroir = SP_MIROIR(s);
    if (dst->l < 0) {                 /* dépasse à gauche */
        if (!miroir) src->l -= dst->l; else src->r += dst->l;
        dst->l = 0;
    }
    if (dst->t < 0) { src->t -= dst->t; dst->t = 0; }
    if (dst->r > SCREEN_W) {          /* dépasse à droite */
        if (!miroir) src->r += SCREEN_W - dst->r; else src->l += dst->r - SCREEN_W;
        dst->r = SCREEN_W;
    }
    if (dst->b > SCREEN_H) { src->b += SCREEN_H - dst->b; dst->b = SCREEN_H; }
    return src->l < src->r && src->t < src->b;
}

/* 0x401650 : lance l'animation n (sans effet si elle est déjà en cours) */
static void THISCALL anim_set(void *s, uint32_t n) {
    n &= 0xFFFF;
    if (SP_ANIM(s) == n) return;
    SP_ETAPE(s) = 0;
    SP_ANIM(s) = (uint16_t)n;
    AnimStep *e = SP_JEU(s)->anims[n];
    SP_ATTENTE(s) = e->duree;
    prendre_etape(s, e);
    SP_SIGNAL(s) = 0;
}

/* 0x4016D0 : aucune animation */
static void THISCALL anim_reset(void *s) {
    SP_ANIM(s) = 0xFFFF; SP_ETAPE(s) = 0; SP_ATTENTE(s) = 0xFFFF; SP_SIGNAL(s) = 0;
}

/* 0x4016F0 : avance l'animation d'une image. Renvoie 1 si l'animation vient de finir ou de reboucler. */
static int THISCALL anim_step(void *s) {
    if (SP_ATTENTE(s) != 0) { SP_SIGNAL(s) = 0; SP_ATTENTE(s)--; return 0; }
    uint16_t suite = SP_COURANTE(s)->suite;
    if (suite == 0) { SP_SIGNAL(s) = 1; return 1; }        /* animation terminée : reste sur la dernière étape */
    if (suite == 2) SP_ETAPE(s)++; else SP_ETAPE(s) = 0;    /* étape suivante, ou retour au début */
    AnimStep *e = SP_JEU(s)->anims[SP_ANIM(s)] + SP_ETAPE(s);
    SP_ATTENTE(s) = e->duree - 1;
    prendre_etape(s, e);
    SP_SIGNAL(s) = suite != 2;                              /* signale le rebouclage */
    return SP_SIGNAL(s);
}

void sprites_install(void (*hook)(uint32_t, void *)) {
    hook(0x00401140, (void *)sprite_blit);
    hook(0x004014D0, (void *)sprite_rects);
    hook(0x00401560, (void *)sprite_clip);
    hook(0x00401650, (void *)anim_set);
    hook(0x004016D0, (void *)anim_reset);
    hook(0x004016F0, (void *)anim_step);
    bp_log("Sprites : 6 fonctions remplacées");
}
