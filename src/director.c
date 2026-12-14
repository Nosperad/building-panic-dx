/* =====================================================================
 *  Directeur du jeu - réécriture
 * =====================================================================
 *  Le jeu passe d'une scène à l'autre : intro, titre, sélection, partie, Game Over,
 *  classement, options... Le directeur crée la scène voulue, la fait tourner image par
 *  image, puis la détruit quand elle a fini et choisit la suivante.
 *
 *  Champs du directeur (objet global, adresse dans 0x45E5D0) :
 *    0x08 scene     scène en cours
 *    0x0C sauvegarde (scores, touches...)
 *    0x10 etat      0 = créer la scène, 1 = la faire tourner, 2 = la détruire
 *    0x12 numero    scène à créer (0 intro, 1 titre, 3..6 jeu et écrans associés...)
 *    0x16 sous_etat utilisé par la scène 2 (enchaînement de deux écrans)
 *
 *  Nouveauté : retour à l'écran titre à tout moment (bouton Create/Share/Back maintenu).
 */
#include "jeu.h"
#include <string.h>

#define DIR_SCENE(d)     F(void *, d, 0x08)
#define DIR_ETAT(d)      F(uint16_t, d, 0x10)
#define DIR_NUMERO(d)    F(uint16_t, d, 0x12)
#define DIR_SOUS_ETAT(d) F(uint16_t, d, 0x16)
#define g_directeur      (*(void **)0x0045E5D0)

#define SCENE_TITRE 1
#define SUITE ((const uint16_t *)0x00456D00)    /* code de sortie d'une scène -> scène suivante */

typedef int  (__attribute__((thiscall)) *Meth)(void *);
typedef void (__attribute__((thiscall)) *Detruire)(void *, int);

static int (*const effacer_ecran)(void) = (int (*)(void))0x00406A90;   /* remplit l'image de noir */
static int (*const fin_image)(void)     = (int (*)(void))0x00406AD0;   /* attend l'image suivante et affiche */
static const Meth lire_entrees = (Meth)0x00401C40;
static const Meth scene_image  = (Meth)0x00402020;

static volatile LONG s_demande_menu;
static int s_vers_menu;

static int s_relance;                                      /* NOUVEAU : monde + 1 à relancer (versus) */
void director_relancer_partie(int monde) { s_relance = monde + 1; }
void director_request_menu(void) {
    if (bp_en_ligne_actif()) { bp_en_ligne_demande_titre(); return; }   /* en ligne : envoyé à l'autre PC */
    if (!bp_rejeu_mode()) InterlockedExchange(&s_demande_menu, 1);     /* pas en rejeu */
}
int director_scene_numero(void) { return g_directeur ? DIR_NUMERO(g_directeur) : -1; }
void director_demande_titre_synchro(void) { InterlockedExchange(&s_demande_menu, 1); }

/* 0x407CD0 : fait tourner la scène pendant une image */
static int __attribute__((fastcall)) directeur_tourner(void *d) {
    void *s = DIR_SCENE(d);
    if (F(void *, s, 0x8D4)) lire_entrees(F(void *, s, 0x8D4));
    scene_image(s);
    if (F(int, s, 0x10)) DIR_ETAT(d) = 2;                    /* la scène a fini */
    if (s_relance && partie_scene()) {                      /* NOUVEAU (versus) : manche suivante sur un autre monde */
        uint8_t *etat = F(uint8_t *, d, 0x0C);
        int monde = s_relance - 1; s_relance = 0;
        F(uint16_t, etat, 4) = (uint16_t)monde; F(uint16_t, etat, 6) = 0;
        DIR_NUMERO(d) = (uint16_t)(0x10 + monde);               /* chaque monde a sa scène de partie */
        bp_log("VERSUS : manche suivante, monde %d", monde + 1);
        ((Detruire)VT(s)[0])(s, 1);
        DIR_SCENE(d) = NULL;
        DIR_ETAT(d) = 0;
        return fin_image();
    }
    if (InterlockedExchange(&s_demande_menu, 0) && DIR_NUMERO(d) != SCENE_TITRE) {
        bp_log("Retour à l'écran titre demandé");
        s_vers_menu = 1; DIR_ETAT(d) = 2;
    }
    return fin_image();
}

/* 0x407D10 : détruit la scène et choisit la suivante */
static int __attribute__((fastcall)) directeur_detruire(void *d) {
    void *s = DIR_SCENE(d);
    uint16_t code = (uint16_t)((Meth)VT(s)[1])(s);           /* code de sortie de la scène */
    DIR_ETAT(d) = 0;
    DIR_NUMERO(d) = SUITE[code];
    if (s_vers_menu) {
        s_vers_menu = 0; DIR_NUMERO(d) = SCENE_TITRE; DIR_SOUS_ETAT(d) = 0;
        interface_titre_direct(1);                            /* NOUVEAU : directement le menu (les deux PC en ligne) */
    }
    if (DIR_SCENE(d)) { ((Detruire)VT(s)[0])(s, 1); DIR_SCENE(d) = NULL; }
    effacer_ecran();
    return fin_image();
}

/* ---------------------------------------------------------------------
 *  Construction, destruction et fabrique de scènes
 * --------------------------------------------------------------------- */
typedef void *(__attribute__((thiscall)) *Construire)(void *, void *);
#define SAUVEGARDE(d) F(uint8_t *, d, 0x0C)
static void supprimer(void **p) {
    if (*p) { ((Detruire)VT(*p)[0])(*p, 1); *p = NULL; }
}
/* 0x407790 : constructeur (lit la sauvegarde bpfdat.dat, écran noir) */
static void *__attribute__((fastcall)) directeur_construire(uint8_t *d) {
    DIR_SCENE(d) = NULL;
    SAUVEGARDE(d) = NULL;
    DIR_ETAT(d) = DIR_NUMERO(d) = 0;
    F(uint16_t, d, 0x14) = DIR_SOUS_ETAT(d) = 0;
    VT(d) = (void **)0x0042F264;
    void *s = nouveau(0x23C);
    SAUVEGARDE(d) = s ? ((void *(__attribute__((fastcall)) *)(void *))0x004128A0)(s) : NULL;
    effacer_ecran();
    F(int, d, 4) = fin_image();
    return d;
}
/* 0x407840 : destructeur */
static void __attribute__((fastcall)) directeur_detruire_tout(uint8_t *d) {
    VT(d) = (void **)0x0042F264;
    supprimer((void **)&DIR_SCENE(d));
    supprimer((void **)&SAUVEGARDE(d));
}
static void *__attribute__((thiscall)) directeur_supprimer(uint8_t *d, uint32_t f) {   /* 0x407820 */
    directeur_detruire_tout(d);
    if (f & 1) liberer(d);
    return d;
}
/* 0x4078C0 : retour au premier plan : écran noir, puis la scène redessine tout */
static void __attribute__((fastcall)) directeur_reprendre(uint8_t *d) {
    effacer_ecran();
    fin_image();
    if (DIR_SCENE(d)) ((Meth)VT(DIR_SCENE(d))[2])(DIR_SCENE(d));
}

/* scènes : taille de l'objet et constructeur (scène, sauvegarde) */
static const struct { uint16_t numero; uint16_t taille; uint32_t construire; } SCENES[] = {
    { 0x00, 0x8EC, 0x00413960 },   /* logo */
    { 0x01, 0x95C, 0x00421A80 },   /* titre */
    { 0x03, 0x910, 0x00417D10 },   /* sélection */
    { 0x04, 0xA90, 0x00416260 },   /* classement */
    { 0x05, 0xB00, 0x00406F00 },   /* fin de monde ou de partie */
    { 0x06, 0x914, 0x0040E690 },   /* fin du jeu */
    { 0x10, 0xAA0, 0x0041FAB0 },   /* monde 1 */
    { 0x11, 0xAB4, 0x0041FC10 },   /* monde 2 */
    { 0x12, 0xAC8, 0x00420130 },   /* monde 3 */
    { 0x13, 0xAC8, 0x00420A40 },   /* monde 4 */
    { 0x14, 0xBB0, 0x00421300 },   /* monde 5 */
};
static void *nouvelle_scene(uint16_t numero, void *sauvegarde) {
    for (unsigned i = 0; i < sizeof SCENES / sizeof SCENES[0]; i++) {
        if (SCENES[i].numero != numero) continue;
        void *s = nouveau(SCENES[i].taille);
        return s ? ((Construire)SCENES[i].construire)(s, sauvegarde) : NULL;
    }
    return NULL;
}
/* 0x4078E0 : crée la scène DIR_NUMERO.
 * La scène 2 (démonstration) prépare une fausse partie dans la sauvegarde : d'abord le
 * monde 1 à un joueur, puis (à la démo suivante) le monde 2 à deux joueurs. */
static int __attribute__((fastcall)) directeur_creer_scene(uint8_t *d) {
    uint16_t n = DIR_NUMERO(d);
    int creer = 1;
    if (n == 2) {
        uint8_t *sv = SAUVEGARDE(d);
        ((void (__attribute__((fastcall)) *)(void *))0x00412C30)(sv);   /* remet la partie à zéro */
        F(uint16_t, sv, 4) = DIR_SOUS_ETAT(d);                          /* monde */
        F(uint16_t, sv, 6) = 0;                                         /* niveau */
        if (DIR_SOUS_ETAT(d) == 0) {
            F(uint16_t, sv, 8) = 0x1101;              /* démo, scores, 1 joueur */
            sv[0x18] = 0;                             /* personnage du joueur 1 */
            n = DIR_NUMERO(d) = 0x10;
            DIR_SOUS_ETAT(d) = 1;
        } else if (DIR_SOUS_ETAT(d) == 1) {
            F(uint16_t, sv, 8) = 0x1102;              /* démo, scores, 2 joueurs */
            for (int i = 0; i < ((F(uint16_t, SAUVEGARDE(d), 8) & 0x202) != 0) + 1; i++)
                SAUVEGARDE(d)[0x18 + 0xC * i] = (uint8_t)i;
            n = DIR_NUMERO(d) = 0x11;
            DIR_SOUS_ETAT(d) = 0;
        } else creer = 0;
    } else if (!((n <= 6) || (n >= 0x10 && n <= 0x14))) creer = 0;
    if (creer) DIR_SCENE(d) = nouvelle_scene(n, SAUVEGARDE(d));
    bp_log("Scène %02X créée (sous-état suivant %d)", n, DIR_SOUS_ETAT(d));   /* OUTIL DE TEST */
    if (!DIR_SCENE(d) || !F(int, DIR_SCENE(d), 0x0C))
        return jeu_erreur(0x1F53, 1, (const void *)0x004533F8);
    DIR_ETAT(d) = 1;
    return fin_image();
}

/* 0x407880 : une image du jeu (appelée par la boucle principale ; 0 = quitter) */
static int __attribute__((fastcall)) directeur_image(void *d) {
    effacer_ecran();
    switch (DIR_ETAT(d)) {
    case 0: return directeur_creer_scene(d);
    case 1: return directeur_tourner(d);
    case 2: return directeur_detruire(d);
    }
    return 0;
}

void director_install(void (*hook)(uint32_t, void *)) {
    hook(0x00407880, (void *)directeur_image);
    hook(0x00407CD0, (void *)directeur_tourner);
    hook(0x00407D10, (void *)directeur_detruire);
    hook(0x00407790, (void *)directeur_construire);
    hook(0x00407840, (void *)directeur_detruire_tout);
    hook(0x00407820, (void *)directeur_supprimer);
    hook(0x004078C0, (void *)directeur_reprendre);
    hook(0x004078E0, (void *)directeur_creer_scene);
    bp_log("Directeur : 8 fonctions remplacées");
}

/* scène de partie en cours (une des 5 variantes : 1 joueur, 2 joueurs...), sinon NULL */
static const uint32_t SCENES_PARTIE[] = { 0x42FD78, 0x42FDB0, 0x42FDE8, 0x42FE20, 0x42FE58 };
void *partie_scene(void) {
    void *d = g_directeur; if (!d) return NULL;
    void *s = DIR_SCENE(d); if (!s) return NULL;
    uint32_t vt = *(uint32_t *)s;
    for (int i = 0; i < 5; i++) if (vt == SCENES_PARTIE[i]) return s;
    return NULL;
}

/* état de chaque joueur (octet 0x6A de l'objet joueur) ; -1 = pas en partie / pas de joueur */
void joueurs_etats(int etat[2]) {
    void *s = partie_scene();
    void *partie = s ? F(void *, s, 0x914) : NULL;                      /* état de la partie */
    int n = partie ? ((F(uint16_t, partie, 8) & 0x202) != 0) + 1 : 0;   /* 1 ou 2 joueurs */
    for (int j = 0; j < 2; j++) {
        uint8_t *p = j < n ? F(uint8_t *, s, 0x918 + 4 * j) : NULL;
        etat[j] = p ? p[0x6A] : -1;
    }
}

/* ---------------------------------------------------------------------
 *  0x415360 : un joueur lance une attaque au plafond.
 *  0x415210 prépare l'action (renvoie 0 si impossible), puis l'état passe à 6.
 *  Réécrite pour faire vibrer la manette à chaque attaque, même enchaînée
 *  (l'état reste alors à 6 et la surveillance d'état ne voit rien).
 * --------------------------------------------------------------------- */
typedef int (__attribute__((fastcall)) *Action)(void *);
static void __attribute__((fastcall)) joueur_attaque_plafond(uint8_t *joueur) {
    if (!((Action)0x00415210)(joueur)) return;
    J_ETAT(joueur) = 6;
    void *s = partie_scene();
    for (int j = 0; s && j < 2; j++)
        if (F(uint8_t *, s, 0x918 + 4 * j) == joueur) pads_vibration(j + 1, VIB_PLAFOND);
}
void joueurs_actions_install(void (*hook)(uint32_t, void *));
void joueurs_install(void (*hook)(uint32_t, void *)) {
    hook(0x00415360, (void *)joueur_attaque_plafond);
    joueurs_actions_install(hook);
    bp_log("Joueurs : 1 fonction remplacée");
}
