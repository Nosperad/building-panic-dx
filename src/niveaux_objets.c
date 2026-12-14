/* =====================================================================
 *  Objets « niveau » : création et destruction - réécriture
 * =====================================================================
 *  L'objet niveau (rangé par la scène de partie en 0xA9C) crée les ennemis,
 *  les affichages du bilan, et à sa destruction reporte cœurs et scores dans
 *  l'état de la partie (et passe au niveau suivant si le niveau est gagné).
 *    base   0x42FE90 : 0x04 scène, 0x08..0x87 réserves (ennemis ou blocs)
 *    normal 0x42FCE0 : 0x08.. ennemis [4 sortes x 8], 0x88 curseur, 0x8C.. textes [14],
 *                      0xC4.. scores [2], 0xCC.. compteurs [4], 0xE2 étape de fin...
 *    boss   0x42FC70 (dérive du normal) : 0xEC boss, 0xF0 jauge de vie, 0xF4 / 0xF8 titres
 *    bonus  0x42FC50 : 0x88 / 0x8C chronos, 0x90.. scores [2], 0x98.. blocs [4 x 8],
 *                      0x118 titre, 0x11C.. textes [6]
 */
#include "objet_base.h"
#include <string.h>



static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;

#define SCENE(n)      F(uint8_t *, n, 0x04)

static int echec(int code, int n) { erreur(code, n, (const char *)0x004533F8); return 0; }
#define DETRUIRE(off) do { void *o_ = F(void *, n, off); if (o_) { detruire(o_); F(void *, n, off) = NULL; } } while (0)

static void *sprite_anime(uint8_t *s, void *img, uint32_t table) {      /* 0x403E20 */
    void *o = nouveau(0x6C);
    if (o) jeu_anime_construire(o, s, img, table, 0);
    return o;
}
static void *nombre(uint8_t *s, void *img, uint32_t taille, uint32_t ctor, int a) {   /* 0x404630 / 0x403F80 */
    void *o = nouveau(taille);
    if (o) ((void (THISCALL *)(void *, void *, void *, int))ctor)(o, s, img, a);
    return o;
}
/* ennemi : constructeur (scène, images, joueurs, sons) */
static void *ennemi(uint8_t *s, size_t taille, uint32_t ctor) {
    void *o = nouveau(taille);
    if (o) ((void (THISCALL *)(void *, void *, void *, void *, void *))ctor)(o, s, IMAGES(s), s + 0x918, F(void *, s, 0xA98));
    return o;
}
static void cache(void *o) { ((M1)VT(o)[1])(o, 4); F(int, o, 0x10) = 0; }    /* invisible pour l'instant */

/* reprend cœurs et score de la partie au début du niveau */
static void reprendre_joueurs(uint8_t *n) {
    uint8_t *s = SCENE(n);
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) {
        s = SCENE(n);
        F(void *, F(uint8_t *, s, 0x918 + j * 4), 0x9C) = F(void *, s, 0xA7C + j * 4);   /* le joueur connaît ses cœurs */
        uint8_t *c = F(uint8_t *, SCENE(n), 0xA7C + j * 4);
        uint16_t v = F(uint16_t, PARTIE(SCENE(n)), 0x20 + j * 12);
        F(uint16_t, c, 0x64) = v;
        jeu_anim_lancer(c, v);
        s = SCENE(n);
        F(int, F(uint8_t *, s, 0xA74 + j * 4), 0x4C) = F(int, PARTIE(s), 0x1C + j * 12);
        s = SCENE(n);
    }
}
/* reporte cœurs et score dans la partie à la fin du niveau */
static void sauver_joueurs(uint8_t *n) {
    uint8_t *s = SCENE(n);
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) {
        F(uint16_t, PARTIE(s), 0x20 + j * 12) = F(uint16_t, F(uint8_t *, s, 0xA7C + j * 4), 0x64);
        s = SCENE(n);
        F(int, PARTIE(s), 0x1C + j * 12) = F(int, F(uint8_t *, s, 0xA74 + j * 4), 0x4C);
        s = SCENE(n);
    }
}

/* ---------------------------------------------------------------------
 *  Base
 * --------------------------------------------------------------------- */

/* 0x421A20 : constructeur */
static uint8_t *THISCALL base_construire(uint8_t *n, uint8_t *s) {
    SCENE(n) = s;
    VT(n) = (void **)0x0042FE90;
    memset(n + 8, 0, 0x20 * 4);
    return n;
}
/* 0x421A70 : destructeur */
static void __fastcall base_detruire(uint8_t *n) {
    niveau_oublier(n);                         /* CORRECTION : voir niveau.c, niveau_oublier */
    VT(n) = (void **)0x0042FE90;
}
/* 0x421A50 */
static uint8_t *THISCALL base_supprimer(uint8_t *n, uint32_t f) {
    base_detruire(n);
    if (f & 1) liberer(n);
    return n;
}

/* ---------------------------------------------------------------------
 *  Niveau normal
 * --------------------------------------------------------------------- */

/* 0x41C2C0 : ennemis (8 de chaque sorte) et affichages du bilan */
static int __fastcall normal_creer(uint8_t *n) {
    static const struct { size_t taille; uint32_t ctor; } sortes[3] = {
        { 0xB8, 0x0040FD90 }, { 0xC8, 0x0040FEF0 }, { 0xD4, 0x00410200 } };
    for (int i = 0; i < 8; i++) {
        for (int k = 0; k < 3; k++)
            if (!(F(void *, n, 0x08 + k * 0x20 + i * 4) = ennemi(SCENE(n), sortes[k].taille, sortes[k].ctor)))
                return echec(0x1F4E, k + 1);
        uint8_t *s = SCENE(n);                                 /* ouvrier « panneaux » : connaît les panneaux */
        void *o = nouveau(0x144);
        if (o) ((void (THISCALL *)(void *, void *, void *, void *, void *, void *))0x004108E0)
                   (o, s, IMAGES(s), s + 0x918, F(void *, s, 0xA98), s + 0x920);
        if (!(F(void *, n, 0x68 + i * 4) = o)) return echec(0x1F4E, 4);
        for (int k = 0; k < 4; k++) {                          /* ils peuvent lâcher des objets */
            uint8_t *e = F(uint8_t *, n, 0x08 + k * 0x20 + i * 4);
            F(uint8_t *, e, 0xA4) = SCENE(n) + 0x9A0;
            F(int, e, 0x8C) = 8;
        }
    }
    for (int i = 0; i < 2; i++)
        if (!(F(void *, n, 0xC4 + i * 4) = nombre(SCENE(n), IMG(SCENE(n), 0x58), 0x68, 0x00404630, 0))) return echec(0x1F4E, 5);
    for (int i = 0; i < 4; i++)
        if (!(F(void *, n, 0xCC + i * 4) = nombre(SCENE(n), IMG(SCENE(n), 0x58), 0x64, 0x00403F80, 1))) return echec(0x1F4E, 6);
    void *o = sprite_anime(SCENE(n), IMG(SCENE(n), 0x98), 0x00437FF0);
    if (!(F(void *, n, 0x88) = o)) return echec(0x1F4E, 7);
    cache(o);
    for (int i = 0; i < 14; i++) {
        o = sprite_anime(SCENE(n), IMG(SCENE(n), 0x94), 0x00439B60);
        if (!(F(void *, n, 0x8C + i * 4) = o)) return echec(0x1F4E, 8);
        cache(o);
    }
    return 1;
}

/* 0x41BFB0 : constructeur */
static uint8_t *THISCALL normal_construire(uint8_t *n, uint8_t *s) {
    base_construire(n, s);
    n[0xE2] = 0;
    F(int, n, 0xE4) = F(int, n, 0xE8) = 0;
    VT(n) = (void **)0x0042FCE0;
    memset(n + 0xC4, 0, 6 * 4);                                   /* 0xC4..0xDB */
    F(int, n, 0xDC) = 0;
    F(uint16_t, n, 0xE0) = 0;
    F(void *, n, 0x88) = NULL;
    memset(n + 0x8C, 0, 14 * 4);
    if (normal_creer(n)) {
        reprendre_joueurs(n);
        ((M0)0x0041C7A0)(n);                                      /* ennemis de départ */
        ((M0)0x0041C860)(n);                                      /* panneaux déjà finis */
    }
    return n;
}

/* 0x41C130 : destructeur : niveau gagné = niveau suivant */
static void __fastcall normal_detruire(uint8_t *n) {
    VT(n) = (void **)0x0042FCE0;
    uint8_t *p = PARTIE(SCENE(n));
    if (F(uint16_t, p, 0xA) == 1) F(uint16_t, p, 6)++;
    if (F(uint16_t, PARTIE(SCENE(n)), 0xA) != 2) ((M0)0x0041D950)(n);   /* rend des cœurs aux joueurs à terre */
    /* CHANGEMENT de gameplay (édition DX) : niveau perdu, on le recommence
       (résultat 0 : perdu aux points, égalité, ou « Continuer ? OUI ») : un joueur encore en vie
       retrouve au moins les cœurs qu'il avait en commençant ce niveau (gardés dans la partie
       en 0x20 + 12 × joueur jusqu'à sauver_joueurs). D'origine il repartait avec ce qui lui
       restait (ex. 2 cœurs) et mourait vite. Perdre exprès ne rapporte rien : jamais plus qu'au
       début du niveau. Les joueurs à terre gardent la règle d'origine (8 cœurs, juste au-dessus). */
    if (F(uint16_t, PARTIE(SCENE(n)), 0xA) == 0)
        for (int j = 0; j < NB_JOUEURS(PARTIE(SCENE(n))); j++) {
            uint8_t *c = F(uint8_t *, SCENE(n), 0xA7C + j * 4);
            uint16_t debut = F(uint16_t, PARTIE(SCENE(n)), 0x20 + j * 12);
            if (c && F(uint16_t, c, 0x64) && F(uint16_t, c, 0x64) < debut) {
                F(uint16_t, c, 0x64) = debut;
                jeu_anim_lancer(c, debut);
            }
        }
    for (int i = 0; i < 2; i++) DETRUIRE(0xC4 + i * 4);
    for (int i = 0; i < 4; i++) DETRUIRE(0xCC + i * 4);
    DETRUIRE(0x88);
    for (int i = 0; i < 14; i++) DETRUIRE(0x8C + i * 4);
    for (int i = 0; i < 32; i++) DETRUIRE(0x08 + i * 4);
    sauver_joueurs(n);
    base_detruire(n);
}
/* 0x41C110 */
static uint8_t *THISCALL normal_supprimer(uint8_t *n, uint32_t f) {
    normal_detruire(n);
    if (f & 1) liberer(n);
    return n;
}

/* ---------------------------------------------------------------------
 *  Niveau de boss (un niveau normal plus le boss du monde)
 * --------------------------------------------------------------------- */

/* 0x419DF0 : constructeur */
static uint8_t *THISCALL boss_construire(uint8_t *n, uint8_t *s) {
    static const struct { size_t taille; uint32_t ctor; } boss[5] = {
        { 0xAC, 0x00409F90 }, { 0xC0, 0x0040A3E0 }, { 0xCC, 0x0040AD20 }, { 0xD4, 0x0040B990 }, { 0xC4, 0x0040C500 } };
    normal_construire(n, s);
    F(void *, n, 0xF0) = F(void *, n, 0xF4) = F(void *, n, 0xF8) = NULL;
    VT(n) = (void **)0x0042FC70;
    unsigned monde = F(uint16_t, PARTIE(SCENE(n)), 4);
    if (monde <= 4) {
        if (!(F(void *, n, 0xEC) = ennemi(SCENE(n), boss[monde].taille, boss[monde].ctor)))
            echec(0x1F4F, (int)monde + 1);
    }
    uint8_t *sc = SCENE(n);
    void *o = nouveau(0x54);                                       /* jauge de vie du boss */
    if (o) ((void (THISCALL *)(void *, void *, void *, uint32_t))0x00412140)
               (o, sc, IMG(sc, 0x74), F(uint16_t, F(uint8_t *, n, 0xEC), 0x6C));
    if (!(F(void *, n, 0xF0) = o)) echec(0x1F4F, 6);
    if (!(F(void *, n, 0xF4) = sprite_anime(SCENE(n), IMG(SCENE(n), 0x78), 0x004362E0))) echec(0x1F4F, 7);
    if (!(F(void *, n, 0xF8) = sprite_anime(SCENE(n), IMG(SCENE(n), 0x78), 0x004362E0))) echec(0x1F4F, 8);
    uint8_t *t = F(uint8_t *, n, 0xF4);                            /* nom du boss (selon le monde) */
    cache(t);
    uint16_t m = F(uint16_t, PARTIE(SCENE(n)), 4);
    F(uint16_t, t, 0x66) = m;
    jeu_anim_lancer(t, m);
    t = F(uint8_t *, n, 0xF8);
    cache(t);
    F(uint16_t, t, 0x66) = 5;
    jeu_anim_lancer(t, 5);
    return n;
}

/* 0x41A210 : destructeur */
static void __fastcall boss_detruire(uint8_t *n) {
    VT(n) = (void **)0x0042FC70;
    DETRUIRE(0xF8);
    DETRUIRE(0xF4);
    DETRUIRE(0xF0);
    DETRUIRE(0xEC);
    normal_detruire(n);
}
/* 0x41A1F0 */
static uint8_t *THISCALL boss_supprimer(uint8_t *n, uint32_t f) {
    boss_detruire(n);
    if (f & 1) liberer(n);
    return n;
}

/* ---------------------------------------------------------------------
 *  Niveau bonus (blocs à casser en temps limité)
 * --------------------------------------------------------------------- */

/* 0x419220 : blocs et affichages */
static int __fastcall bonus_creer(uint8_t *n) {
    for (int i = 0; i < 32; i++) {
        void *o = nouveau(0x7C);
        if (o) ((void (THISCALL *)(void *, void *, void *))0x004231F0)(o, SCENE(n), IMG(SCENE(n), 0x6C));
        if (!(F(void *, n, 0x98 + i * 4) = o)) return echec(0x1F50, 1);
    }
    /* NOUVEAU (édition DX) : « TIME » en grandes lettres (« TEMPS » en français) */
    uint8_t *t = sprite_anime(SCENE(n), IMG(SCENE(n), 0x94), 0x00439B60);
    if (!(F(void *, n, 0x118) = t)) return echec(0x1F50, 2);
    ((M1)VT(t)[1])(t, 4);
    F(uint16_t, F(uint8_t *, n, 0x118), 0x66) = 22;
    jeu_anim_lancer(F(void *, n, 0x118), 22);
    F(int, F(uint8_t *, n, 0x118), 0x10) = 0;
    for (int i = 0; i < 2; i++) {                                  /* chronos */
        void *o = nouveau(0x78);
        if (o) ((void (THISCALL *)(void *, void *, void *))0x00405AB0)(o, SCENE(n), IMG(SCENE(n), 0x58));
        if (!(F(void *, n, 0x88 + i * 4) = o)) return echec(0x1F50, 3 + i);
    }
    for (int i = 0; i < 2; i++)
        if (!(F(void *, n, 0x90 + i * 4) = nombre(SCENE(n), IMG(SCENE(n), 0x58), 0x68, 0x00404630, 0))) return echec(0x1F50, 5);
    for (int i = 0; i < 6; i++) {
        void *o = sprite_anime(SCENE(n), IMG(SCENE(n), 0x94), 0x00439B60);
        if (!(F(void *, n, 0x11C + i * 4) = o)) return echec(0x1F50, 6);
        cache(o);
    }
    return 1;
}

/* 0x418F20 : constructeur */
static uint8_t *THISCALL bonus_construire(uint8_t *n, uint8_t *s) {
    base_construire(n, s);
    F(int, n, 0x134) = F(int, n, 0x138) = 0;
    n[0x13C] = 0;
    VT(n) = (void **)0x0042FC50;
    F(void *, n, 0x88) = F(void *, n, 0x8C) = F(void *, n, 0x118) = NULL;
    memset(n + 0x98, 0, 32 * 4);
    memset(n + 0x11C, 0, 6 * 4);
    if (bonus_creer(n)) {
        ((M0)0x004195A0)(n);                                      /* place les blocs */
        reprendre_joueurs(n);
    }
    return n;
}

/* 0x419090 : destructeur : on passe toujours au niveau suivant */
static void __fastcall bonus_detruire(uint8_t *n) {
    VT(n) = (void **)0x0042FC50;
    F(uint16_t, PARTIE(SCENE(n)), 6)++;
    for (int i = 0; i < 32; i++) DETRUIRE(0x98 + i * 4);
    DETRUIRE(0x118);
    DETRUIRE(0x8C);
    DETRUIRE(0x88);
    for (int i = 0; i < 2; i++) DETRUIRE(0x90 + i * 4);
    for (int i = 0; i < 6; i++) DETRUIRE(0x11C + i * 4);
    sauver_joueurs(n);
    base_detruire(n);
}
/* 0x419070 */
static uint8_t *THISCALL bonus_supprimer(uint8_t *n, uint32_t f) {
    bonus_detruire(n);
    if (f & 1) liberer(n);
    return n;
}

void niveaux_objets_install(void (*hook)(uint32_t, void *)) {
    hook(0x00421A20, (void *)base_construire);
    hook(0x00421A70, (void *)base_detruire);
    hook(0x00421A50, (void *)base_supprimer);
    hook(0x0041C2C0, (void *)normal_creer);
    hook(0x0041BFB0, (void *)normal_construire);
    hook(0x0041C130, (void *)normal_detruire);
    hook(0x0041C110, (void *)normal_supprimer);
    hook(0x00419DF0, (void *)boss_construire);
    hook(0x0041A210, (void *)boss_detruire);
    hook(0x0041A1F0, (void *)boss_supprimer);
    hook(0x00419220, (void *)bonus_creer);
    hook(0x00418F20, (void *)bonus_construire);
    hook(0x00419090, (void *)bonus_detruire);
    hook(0x00419070, (void *)bonus_supprimer);
}
