/* =====================================================================
 *  Entrées du jeu (0x412D20 - 0x4133F0) - réécriture
 * =====================================================================
 *  Toutes ces classes dérivent de la classe « entrées » de base (0x401BF0, noyau.c) :
 *    0x04 touches enfoncées (un bit par action)   0x08 état précédent
 *    0x0C viennent d'être enfoncées               0x10 viennent d'être relâchées
 *  La méthode n° 1 de chaque classe remplit le champ 0x04 ; la méthode 0x401C40
 *  (scene.c) en déduit ensuite les champs 0x08, 0x0C et 0x10.
 *
 *  Quatre classes :
 *    0x42F9B8 « partie »   : touches choisies par les joueurs (pendant les niveaux) ;
 *    0x42F9C0 « menus »    : Entrée, Retour arrière, flèches, et les lettres A..Z + « . »
 *                            pour la saisie du nom (premier appui en 0x14) ;
 *    0x42F9C8 « logo »     : les lettres P, A, N, I, C (code secret du logo) ;
 *    0x42F9D0 « options »  : Entrée, haut, bas, et la touche pressée en 0x14
 *                            (pour choisir une touche dans la configuration).
 *
 *  Manettes : le jeu d'origine lit lui-même ses manettes par 0x406BC0 / 0x406C30.
 *  Ces deux fonctions sont neutralisées dans game_engine.c (la manette répond
 *  « rien d'appuyé ») : le module pads.c traduit les manettes en touches du clavier.
 *  Les appels sont gardés ici à l'identique pour rester fidèle à l'original.
 */
#include "jeu.h"


#define lire_clavier()     ((void (*)(void))0x00406B50)()
#define touche(dik)        ((uint8_t (*)(uint32_t))0x00406BA0)(dik)              /* touche enfoncée ? */
#define lire_manette(n)    ((void (*)(uint32_t))0x00406BC0)(n)
#define manette(quoi, n)   ((uint8_t (*)(uint32_t, uint32_t))0x00406C30)(quoi, n)  /* bouton/direction de la manette n */
#define entrees_base(o)    ((uint8_t *(__fastcall *)(void *))0x00401BF0)(o)
#define entrees_fin(o)     ((void (__fastcall *)(void *))0x00401C30)(o)
#define liberer(p)         liberer(p)

/* directions de manette (premier argument de 0x406C30) ; 0, 1, 2 = boutons */
#define M_GAUCHE 0x1000
#define M_DROITE 0x2000
#define M_HAUT   0x3000
#define M_BAS    0x4000

/* codes DirectInput */
#define DIK_ENTREE  0x1C
#define DIK_RETOUR  0x0E
#define DIK_F2      0x3C
#define DIK_HAUT    0xC8
#define DIK_BAS     0xD0
#define DIK_GAUCHE  0xCB
#define DIK_DROITE  0xCD

#define ETAT(o)      F(uint32_t, o, 4)
#define TABLE_DIK    ((const uint16_t *)0x004578F8)   /* index de touche (0..49) -> code DirectInput */
#define NB_TOUCHES   50

/* =====================================================================
 *  Classe « partie » 0x42F9B8 : touches des deux joueurs
 *  0x14 + 4 × action + 2 × joueur : code DirectInput de la touche choisie
 *  actions : 0 saut, 1 lancer, 2 attaque plafond, 3 coloriage, 4 haut, 5 bas, 6 gauche, 7 droite
 * ===================================================================== */
#define TOUCHE_J(o, action, j) F(uint16_t, o, 0x14 + 4 * (action) + 2 * (j))
/* bits de chaque joueur (0x457970 + 0x20 × joueur) :
   [0] saut, [1] haut, [2] bas, [3] coloriage, [4] lancer, [5] attaque plafond */
#define BITS_J(j) ((const uint32_t *)(0x00457970 + 0x20 * (j)))

/* 0x412D20 : constructeur ; « sauvegarde » contient en 0x21C les touches choisies (index 0..49) */
static uint8_t *THISCALL partie_construire(uint8_t *o, const uint8_t *sauvegarde) {
    entrees_base(o);
    VT(o) = (void **)0x0042F9B8;
    for (int j = 0; j < 2; j++)
        for (int a = 0; a < 8; a++)
            TOUCHE_J(o, a, j) = TABLE_DIK[F(uint16_t, sauvegarde, 0x21C + 0x10 * j + 2 * a)];
    return o;
}

/* boutons de manette d'un joueur : bouton + haut / bas / rien */
static void partie_bouton(uint8_t *o, uint32_t bouton, uint32_t n, uint32_t haut, uint32_t bas, uint32_t seul) {
    if (!manette(bouton, n)) return;
    if (manette(M_HAUT, n)) ETAT(o) |= haut;
    else if (manette(M_BAS, n)) ETAT(o) |= bas;
    else ETAT(o) |= seul;
}

/* 0x412DF0 : lecture */
static void __fastcall partie_lire(uint8_t *o) {
    lire_clavier();
    lire_manette(0);
    lire_manette(1);
    if (touche(DIK_F2) || manette(2, 0) || manette(2, 1)) ETAT(o) |= 0x2;     /* pause */

    partie_bouton(o, 0, 0, 0x40, 0x80, 0x1000);                                /* J1 */
    partie_bouton(o, 1, 0, 0x400, 0x100, 0x200);
    if (touche(TOUCHE_J(o, 6, 0)) || manette(M_GAUCHE, 0)) ETAT(o) |= 0x10;
    if (touche(TOUCHE_J(o, 7, 0)) || manette(M_DROITE, 0)) ETAT(o) |= 0x20;

    partie_bouton(o, 0, 1, 0x400000, 0x800000, 0x10000000);                    /* J2 */
    partie_bouton(o, 1, 1, 0x4000000, 0x1000000, 0x2000000);
    if (touche(TOUCHE_J(o, 6, 1)) || manette(M_GAUCHE, 1)) ETAT(o) |= 0x100000;
    if (touche(TOUCHE_J(o, 7, 1)) || manette(M_DROITE, 1)) ETAT(o) |= 0x200000;

    /* clavier : une seule de ces actions par joueur, dans cet ordre de priorité */
    for (int j = 0; j < 2; j++) {
        const uint32_t *b = BITS_J(j);
        if      (touche(TOUCHE_J(o, 4, j))) ETAT(o) |= b[1];   /* haut */
        else if (touche(TOUCHE_J(o, 5, j))) ETAT(o) |= b[2];   /* bas */
        else if (touche(TOUCHE_J(o, 0, j))) ETAT(o) |= b[0];   /* saut */
        else if (touche(TOUCHE_J(o, 1, j))) ETAT(o) |= b[4];   /* lancer */
        else if (touche(TOUCHE_J(o, 2, j))) ETAT(o) |= b[5];   /* attaque plafond */
        else if (touche(TOUCHE_J(o, 3, j))) ETAT(o) |= b[3];   /* coloriage */
    }
}

/* 0x4133E0 (un simple saut vers 0x401C30) et 0x4133C0 : destructeur commun aux 4 classes */
static void __fastcall entrees_detruire(uint8_t *o) { entrees_fin(o); }
static uint8_t *THISCALL entrees_supprimer(uint8_t *o, uint32_t f) {
    entrees_detruire(o);
    if (f & 1) liberer(o);
    return o;
}

/* =====================================================================
 *  Classe « menus » 0x42F9C0
 *  0x14 n° de la lettre qui vient d'être enfoncée (-1 = aucune)
 *  0x18 lettres qui viennent d'être enfoncées   0x1C lettres enfoncées   0x20 précédentes
 * ===================================================================== */
#define LETTRES_DIK  ((const uint16_t *)0x004579F0)   /* A..Z puis « . » (27 touches) */
#define LETTRES_BIT  ((const uint32_t *)0x00457A28)   /* bit de chaque lettre */
#define NB_LETTRES   27

/* 0x4130F0 : constructeur */
static uint8_t *__fastcall menus_construire(uint8_t *o) {
    entrees_base(o);
    F(uint16_t, o, 0x14) = 0xFFFF;
    F(uint32_t, o, 0x18) = F(uint32_t, o, 0x1C) = F(uint32_t, o, 0x20) = 0;
    VT(o) = (void **)0x0042F9C0;
    return o;
}

/* touche du clavier ou commande de la manette n -> bit */
static void menus_commande(uint8_t *o, uint32_t dik, uint32_t quoi, uint32_t n, uint32_t bit) {
    if (touche(dik) || manette(quoi, n)) ETAT(o) |= bit;
}

/* 0x413120 : lecture ; Entrée, Retour arrière et flèches comptent pour les deux joueurs */
static void __fastcall menus_lire(uint8_t *o) {
    lire_clavier();
    lire_manette(0);
    lire_manette(1);
    for (uint32_t n = 0; n < 2; n++) {
        uint32_t d = n ? 16 : 0;                                  /* J2 : mêmes bits décalés de 16 */
        menus_commande(o, DIK_ENTREE, 0,        n, 0x01 << d);
        menus_commande(o, DIK_RETOUR, 1,        n, 0x02 << d);
        menus_commande(o, DIK_GAUCHE, M_GAUCHE, n, 0x10 << d);
        menus_commande(o, DIK_DROITE, M_DROITE, n, 0x20 << d);
        menus_commande(o, DIK_HAUT,   M_HAUT,   n, 0x40 << d);
        menus_commande(o, DIK_BAS,    M_BAS,    n, 0x80 << d);
    }
    /* lettres (saisie du nom) */
    F(uint32_t, o, 0x20) = F(uint32_t, o, 0x1C);
    F(uint32_t, o, 0x1C) = 0;
    for (int i = 0; i < NB_LETTRES; i++)
        if (touche(LETTRES_DIK[i])) F(uint32_t, o, 0x1C) |= LETTRES_BIT[i];
    uint32_t nouvelles = (F(uint32_t, o, 0x1C) ^ F(uint32_t, o, 0x20)) & F(uint32_t, o, 0x1C);
    F(uint32_t, o, 0x18) = nouvelles;
    for (int i = 0; i < NB_LETTRES; i++)
        if (nouvelles & LETTRES_BIT[i]) { F(uint16_t, o, 0x14) = (uint16_t)i; return; }
    F(uint16_t, o, 0x14) = 0xFFFF;
}

/* =====================================================================
 *  Classe « logo » 0x42F9C8 : lettres du code secret
 * ===================================================================== */
/* 0x4133A0 : constructeur */
static uint8_t *__fastcall logo_construire(uint8_t *o) {
    entrees_base(o);
    VT(o) = (void **)0x0042F9C8;
    return o;
}
/* 0x4133F0 : lecture (clavier seulement) */
static void __fastcall logo_lire(uint8_t *o) {
    static const uint8_t LETTRES[5] = { 0x19, 0x1E, 0x31, 0x17, 0x2E };   /* P A N I C */
    lire_clavier();
    for (int i = 0; i < 5; i++) if (touche(LETTRES[i])) ETAT(o) |= 1u << i;
}

/* =====================================================================
 *  Classe « options » 0x42F9D0 : 0x14 = index (0..49) de la touche enfoncée, -1 = aucune
 * ===================================================================== */
/* 0x413470 : constructeur */
static uint8_t *__fastcall options_construire(uint8_t *o) {
    entrees_base(o);
    F(uint16_t, o, 0x14) = 0xFFFF;
    VT(o) = (void **)0x0042F9D0;
    return o;
}
/* 0x413490 : lecture */
static void __fastcall options_lire(uint8_t *o) {
    lire_clavier();
    lire_manette(0);
    lire_manette(1);
    for (uint32_t n = 0; n < 2; n++) {
        uint32_t d = n ? 16 : 0;
        menus_commande(o, DIK_ENTREE, 0,      n, 0x01 << d);
        menus_commande(o, DIK_HAUT,   M_HAUT, n, 0x40 << d);
        menus_commande(o, DIK_BAS,    M_BAS,  n, 0x80 << d);
    }
    for (int i = 0; i < NB_TOUCHES; i++)
        if (touche(TABLE_DIK[i])) { F(uint16_t, o, 0x14) = (uint16_t)i; return; }
    F(uint16_t, o, 0x14) = 0xFFFF;
}

void entrees_install(void (*hook)(uint32_t, void *)) {
    hook(0x00412D20, (void *)partie_construire);
    hook(0x00412DF0, (void *)partie_lire);
    hook(0x004130F0, (void *)menus_construire);
    hook(0x00413120, (void *)menus_lire);
    hook(0x004133A0, (void *)logo_construire);
    hook(0x004133C0, (void *)entrees_supprimer);
    hook(0x004133E0, (void *)entrees_detruire);
    hook(0x004133F0, (void *)logo_lire);
    hook(0x00413470, (void *)options_construire);
    hook(0x00413490, (void *)options_lire);
    bp_log("Entrées : 10 fonctions remplacées");
}
