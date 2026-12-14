/* =====================================================================
 *  Scène de partie (le jeu proprement dit) - réécriture
 * =====================================================================
 *  La scène de partie est créée à chaque niveau. Elle possède tous les objets
 *  communs : joueurs, portraits, scores, cœurs, les 32 panneaux (fenêtres) de
 *  l'immeuble, les repères d'étage, les objets bonus, les « +points »,
 *  le record, le message central et l'objet « pause ».
 *  Elle délègue le déroulement propre au type de niveau (normal, bonus, boss,
 *  démonstration, mode spécial) à un objet « niveau » rangé en 0xA9C.
 *
 *  Classes : 0x42FD08 (base), 0x42FD40 (partie avec objet niveau). Les scènes
 *  de chaque monde (décor animé) dérivent de 0x42FD40.
 *
 *  Scène de partie :
 *    0x010 fin de la scène   0x014 pause   0x018 minuteur   0x8D0 état (0 départ,
 *    1 jeu, 2 sortie, 0x10 niveau fini, 0x11 tous à terre)   0x8D4 lecture des touches
 *    0x8D8.. portraits [2]   0x8E0.. « +points » [10]   0x914 état de la partie
 *    0x918.. joueurs [2]   0x920.. panneaux [étage*8 + colonne]   0x9A0.. objets bonus [8]
 *    0x9C0 décor du monde   0x9C4.. repères de colonnes [4 x 9]   0xA54.. repères d'étage [8]
 *    0xA74.. scores [2]   0xA7C.. cœurs [2]   0xA84 titre du record   0xA88 record
 *    0xA8C pause   0xA90 message   0xA94 images   0xA98 sons   0xA9C objet niveau
 *  État de la partie : 0x04 monde, 0x06 niveau, 0x08 options, 0x0A résultat,
 *    0x10+4j palier de la prochaine vie, 0x18+12j joueur j (personnage, 0x1C score,
 *    0x20 cœurs), 0x48 / 0x138 records (1 / 2 joueurs)
 */
#include "objet_base.h"
static void lancer(void *o, int x, int y) { ((M3)VT(o)[5])(o, (uint32_t)x, (uint32_t)y, 0); }
#include <string.h>
#include <ddraw.h>



static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;
static void (*const musique)(const char *, int) = (void (*)(const char *, int))0x00406D00;

#define SCORE(s, j)   F(uint8_t *, s, 0xA74 + (j) * 4)
#define COEURS(s, j)  F(uint8_t *, s, 0xA7C + (j) * 4)
#define PANNEAU(s, etage, col) F(uint8_t *, s, 0x920 + ((etage) * 8 + (col)) * 4)
#define NIVEAU_OBJ(s) F(uint8_t *, s, 0xA9C)

/* tables du jeu */
#define MUSIQUE_MONDE ((const uint16_t *)0x0045B118)     /* [monde] n° de musique / jeu d'images */
#define X_COLONNE     ((const int *)0x00453420)          /* [colonne] centre des panneaux */
#define Y_ETAGE       ((const int *)0x00453440)          /* [étage] */
#define X_DEPART      ((const int *)0x00453448)          /* [j + joueurs*2] entrée des joueurs */
#define X_SCORE       ((const int *)0x00453460)          /* [j] */
#define X_PORTRAIT    ((const int *)0x00453468)          /* [j] */
#define POINTS_ETAPE  ((const int *)0x0045B948)          /* [étape du panneau] */

/* niveau dans le monde (en mode spécial, toujours la table n° 6) */
static unsigned niveau_table(uint8_t *p) { return (p[9] & 2) ? 6 : F(uint16_t, p, 6); }

static void positionner(void *o, int x, int y) { jeu_objet_afficher(o, (uint32_t)x, (uint32_t)y); }
static void son(uint8_t *s, int n, int x) { void *o = F(void *, s, 0xA98); ((M2)VT(o)[1])(o, (uint32_t)n, (uint32_t)x); }

/* constructeurs d'objets du jeu */
static void *sprite_anime(uint8_t *s, void *img, uint32_t table) {      /* 0x403E20 */
    void *o = nouveau(0x6C);
    if (o) jeu_anime_construire(o, s, img, table, 0);
    return o;
}
static void *nombre(uint8_t *s, void *img) {                            /* 0x404630 */
    void *o = nouveau(0x68);
    if (o) ((void (THISCALL *)(void *, void *, void *, int))0x00404630)(o, s, img, 0);
    return o;
}
static void *objet2(size_t taille, uint32_t ctor, uint8_t *s, void *img) {
    void *o = nouveau(taille);
    if (o) ((void (THISCALL *)(void *, void *, void *))ctor)(o, s, img);
    return o;
}
static int echec(int n) { erreur(0x1F4D, n, (const char *)0x004533F8); return 0; }

/* ---------------------------------------------------------------------
 *  Création et destruction
 * --------------------------------------------------------------------- */

/* 0x41E1A0 : crée tous les objets de la scène */
static int __fastcall creer_objets(uint8_t *s) {
    uint8_t *p = PARTIE(s);
    for (int j = 0; j < NB_JOUEURS(p); j++) {
        uint8_t *jo = nouveau(0xC0);
        if (jo) {
            /* le personnage est passé dans l'octet bas d'un registre qui contenait l'objet sons */
            uint32_t perso = ((uint32_t)F(void *, s, 0xA98) & 0xFFFFFF00u) | p[0x18 + j * 12];
            ((void (THISCALL *)(void *, void *, void *, uint32_t, void *, int))0x00414A50)
                (jo, s, IMAGES(s), perso, F(void *, s, 0xA98), j);
        }
        JOUEUR(s, j) = jo;
        if (!jo) return echec(1);
        p = PARTIE(s);
        if (niveau_table(p) == 2)                                     /* niveau bonus */
            F(int, jo, 0x48) = ((const int *)0x0043D348)[(int8_t)p[0x18 + j * 12]];
        uint8_t *portrait = sprite_anime(s, IMG(s, 0x88), 0x004361B0);
        F(uint8_t *, s, 0x8D8 + j * 4) = portrait;
        if (!portrait) return echec(2);
        if (!(SCORE(s, j) = nombre(s, IMG(s, 0x58)))) return echec(3);
        if (!(COEURS(s, j) = objet2(0x6C, 0x00411FF0, s, IMG(s, 0x7C)))) return echec(4);
        ((M1)VT(portrait)[1])(portrait, 4);
        F(int, portrait, 0x10) = 0;
        int16_t a = (int8_t)PARTIE(s)[0x18 + j * 12];
        F(int16_t, portrait, 0x66) = a;
        anim(portrait, (uint16_t)a);
        p = PARTIE(s);
    }
    for (int etage = 0; etage < 4; etage++)                           /* les panneaux */
        for (int col = 0; col < 8; col++) {
            void *o = nouveau(0x78);
            if (o) ((void (THISCALL *)(void *, void *, void *, int, int))0x00422D00)
                       (o, s, IMG(s, 0x68), X_COLONNE[col], Y_ETAGE[etage]);
            PANNEAU(s, etage, col) = o;
            if (!o) return echec(5);
        }
    for (int i = 0; i < 4 * 9; i++)                                   /* repères de colonnes */
        if (!(F(void *, s, 0x9C4 + i * 4) = sprite_anime(s, IMG(s, 0xF0), 0x0043D190))) return echec(6);
    for (int i = 0; i < 8; i++)                                       /* repères d'étage */
        if (!(F(void *, s, 0xA54 + i * 4) = sprite_anime(s, IMG(s, 0x70), 0x0043D330))) return echec(7);
    for (int i = 0; i < 8; i++)                                       /* objets bonus */
        if (!(F(void *, s, 0x9A0 + i * 4) = objet2(0x70, 0x004135E0, s, IMG(s, 0x60)))) return echec(8);
    for (int i = 0; i < 10; i++)                                      /* « +points » */
        if (!(F(void *, s, 0x8E0 + i * 4) = objet2(0x6C, 0x00413DB0, s, IMG(s, 0x64)))) return echec(9);
    uint8_t *o = sprite_anime(s, IMG(s, 0x84), 0x004377C8);           /* titre du record */
    if (!(F(void *, s, 0xA84) = o)) return echec(10);
    ((M1)VT(o)[1])(o, 4);
    F(int, o, 0x10) = 0;
    o = sprite_anime(s, IMG(s, 0x90), 0x004394D0);                    /* message central */
    if (!(F(void *, s, 0xA90) = o)) return echec(11);
    ((M1)VT(o)[1])(o, 3);
    F(int, o, 0x1C) = 100;
    F(int, o, 0x10) = 0;
    if (!(F(void *, s, 0xA88) = nombre(s, IMG(s, 0x58)))) return echec(12);   /* record */
    o = sprite_anime(s, IMG(s, 0x10C), 0x0043DCB0);                   /* pause */
    if (!(F(void *, s, 0xA8C) = o)) return echec(13);
    ((M1)VT(o)[1])(o, 4);
    F(int, o, 0x10) = 0;
    return 1;
}

/* 0x41DD60 : constructeur de la scène de partie (base) */
static uint8_t *THISCALL partie_base_construire(uint8_t *s, void *a, uint8_t *p) {
    ((void (THISCALL *)(void *, void *))0x00401D60)(s, a);
    PARTIE(s) = p;
    F(int, s, 0x90C) = 0;
    F(int, s, 0x910) = 0;
    F(void *, s, 0xA98) = NULL;
    VT(s) = (void **)0x0042FD08;
    for (int j = 0; j < 2; j++) {
        JOUEUR(s, j) = NULL;
        F(void *, s, 0x8D8 + j * 4) = NULL;
        SCORE(s, j) = NULL;
        COEURS(s, j) = NULL;
    }
    memset(s + 0x920, 0, 32 * 4);
    memset(s + 0x8E0, 0, 10 * 4);
    memset(s + 0x9A0, 0, 8 * 4);
    F(void *, s, 0xA84) = F(void *, s, 0xA88) = F(void *, s, 0xA90) = F(void *, s, 0x9C0) = NULL;
    memset(s + 0x9C4, 0, 36 * 4);
    memset(s + 0xA54, 0, 8 * 4);
    F(void *, s, 0xA8C) = NULL;
    F(int, s, 0x908) = 0;
    /* le n° du jeu d'images est passé dans le mot bas d'un registre qui contenait l'état de partie */
    uint32_t num = ((uint32_t)p & 0xFFFF0000u) | MUSIQUE_MONDE[F(uint16_t, p, 4)];
    void *res = nouveau(0x408);
    if (res) ((void (THISCALL *)(void *, uint32_t, void *, int))0x00418A70)
                 (res, num, F(void *, s, 8), (OPTIONS(p) & 0x200) ? 0xC : 0);
    F(void *, s, 0xA94) = res;
    p = PARTIE(s);
    void *sons = nouveau(0x504);
    if (sons) ((void (THISCALL *)(void *, uint32_t))0x00417C50)
                  (sons, ((uint32_t)p & 0xFFFF0000u) | MUSIQUE_MONDE[F(uint16_t, p, 4)]);
    F(void *, s, 0xA98) = sons;
    creer_objets(s);
    void *e = nouveau(0x34);
    if (e) ((void (THISCALL *)(void *, void *))0x00412D20)(e, PARTIE(s));
    ENTREES(s) = e;
    return s;
}

/* 0x41DF60 : destructeur (base) */
static void __fastcall partie_base_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FD08;
#define DETRUIRE(off) do { void *o_ = F(void *, s, off); if (o_) { detruire(o_); F(void *, s, off) = NULL; } } while (0)
    for (int i = 0; i < 10; i++) DETRUIRE(0x8E0 + i * 4);
    for (int i = 0; i < 32; i++) DETRUIRE(0x920 + i * 4);
    for (int j = 0; j < 2; j++) {
        DETRUIRE(0x918 + j * 4);
        DETRUIRE(0x8D8 + j * 4);
        DETRUIRE(0xA74 + j * 4);
        DETRUIRE(0xA7C + j * 4);
    }
    for (int i = 0; i < 8; i++) DETRUIRE(0x9A0 + i * 4);
    DETRUIRE(0xA84);
    DETRUIRE(0xA88);
    DETRUIRE(0xA8C);
    DETRUIRE(0xA90);
    for (int i = 0; i < 36; i++) DETRUIRE(0x9C4 + i * 4);
    for (int i = 0; i < 8; i++) DETRUIRE(0xA54 + i * 4);
    DETRUIRE(0x9C0);
    DETRUIRE(0x8D4);
    DETRUIRE(0xA98);
    DETRUIRE(0xA94);
    jeu_scene_detruire(s);                                          /* destructeur de scène */
}

/* 0x41DF40 : destruction (méthode 0, base) */
static uint8_t *THISCALL partie_base_supprimer(uint8_t *s, uint32_t f) {
    partie_base_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x41F610 : constructeur de la scène de partie : crée l'objet niveau qui convient */
static uint8_t *THISCALL partie_construire(uint8_t *s, void *a, uint8_t *p) {
    partie_base_construire(s, a, p);
    NIVEAU_OBJ(s) = NULL;
    VT(s) = (void **)0x0042FD40;
    p = PARTIE(s);
    uint16_t opt = OPTIONS(p);
    size_t taille;
    uint32_t ctor;
    if (opt & 0x1000)        { taille = 0x100; ctor = 0x0041B8D0; }   /* démonstration */
    else if (opt & 0x200)    { taille = 0x104; ctor = 0x0041A410; }   /* mode spécial */
    else if (niveau_table(p) == 2) { taille = 0x140; ctor = 0x00418F20; }   /* bonus */
    else if (niveau_table(p) == 5) { taille = 0xFC;  ctor = 0x00419DF0; }   /* boss */
    else                     { taille = 0xEC;  ctor = 0x0041BFB0; }   /* normal */
    void *n = nouveau(taille);
    if (n) ((void (THISCALL *)(void *, void *))ctor)(n, s);
    NIVEAU_OBJ(s) = n;
    return s;
}

/* 0x41F7A0 : destructeur */
static void __fastcall partie_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FD40;
    jeu_musique_fermer();                               /* arrête la musique */
    if (NIVEAU_OBJ(s)) { detruire(NIVEAU_OBJ(s)); NIVEAU_OBJ(s) = NULL; }
    partie_base_detruire(s);
}

/* 0x41F780 : destruction (méthode 0) */
static uint8_t *THISCALL partie_supprimer(uint8_t *s, uint32_t f) {
    partie_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* ---------------------------------------------------------------------
 *  Méthodes de la scène
 * --------------------------------------------------------------------- */

/* 0x41E970 : mise en place au début du niveau (méthode 5) */
static void __fastcall partie_preparer(uint8_t *s) {
    uint8_t *p = PARTIE(s);
    for (int j = 0; j < NB_JOUEURS(p); j++) {
        /* CHANGEMENT d'aspect (édition DX) : score, cœurs et visage remontés dans la barre
           du haut (ils débordaient sur le niveau) ; le visage est centré entre score et cœurs.
           D'origine : visage y 0x18, score 0x10, cœurs 0x28, HI-SCORE 8 et 0x10. */
        lancer(F(void *, s, 0x8D8 + j * 4), X_PORTRAIT[j], 17);
        if (PARTIE(s)[9] & 1) {                                   /* affichage des scores */
            positionner(SCORE(s, j), X_SCORE[j], 1);
            F(int, SCORE(s, j), 0x4C) = F(int, PARTIE(s), 0x1C + j * 12);
            lancer(COEURS(s, j), X_SCORE[j], 25);
            uint16_t c = F(uint16_t, PARTIE(s), 0x20 + j * 12);
            F(uint16_t, COEURS(s, j), 0x64) = c;
            anim(COEURS(s, j), c);
        }
        p = PARTIE(s);
    }
    p = PARTIE(s);
    if (p[9] & 1) {                                                /* record */
        lancer(F(void *, s, 0xA84), 0x140, 6);
        positionner(F(void *, s, 0xA88), 0x100, 11);
        p = PARTIE(s);
        F(int, F(uint8_t *, s, 0xA88), 0x4C) = (p[8] & 2) ? F(int, p, 0x138) : F(int, p, 0x48);
    }
    for (int etage = 0; etage < 4; etage++)                       /* repères de colonnes */
        for (int k = 0; k < 9; k++) {
            uint8_t *o = F(uint8_t *, s, 0x9C4 + (etage * 9 + k) * 4);
            lancer(o, ((const int *)0x0045B1E8)[k], Y_ETAGE[etage]);
            uint16_t a = ((const uint16_t *)0x0045B210)[k];
            F(uint16_t, o, 0x66) = a;
            anim(o, a);
            ((M1)VT(o)[1])(o, 1);
        }
    F(uint16_t, PARTIE(s), 0xA) = 0;
    F(int, s, 0x18) = 0x78;
    ((M2)0x004024B0)(s, 1, 0x20);                                 /* ouverture en fondu */
}

/* 0x41EB10 : une image de la scène (méthode 4) : selon l'état */
static void __fastcall partie_tourner(uint8_t *s) {
    int m;
    switch (F(uint16_t, s, 0x8D0)) {
    case 0:    m = 6;  break;     /* départ */
    case 1:    m = 7;  break;     /* jeu */
    case 2:    m = 10; break;     /* sortie */
    case 0x10: m = 8;  break;     /* niveau fini */
    case 0x11: m = 9;  break;     /* tous à terre */
    default: return;
    }
    ((M0)VT(s)[m])(s);
}

/* commandes d'un joueur d'après les masques de touches (gauche, droite, 3 actions, 3 actions) */
static void commandes(uint8_t *s, uint8_t *(*joueur)(uint8_t *, int), int j, const uint32_t *m) {
    if ((int8_t)joueur(s, j)[0x6A] >= 8) return;
    uint8_t *e = ENTREES(s);
    if (F(uint32_t, e, 4) & m[0]) jeu_joueur_direction(joueur(s, j), (uint32_t)-1);
    if (F(uint32_t, ENTREES(s), 4) & m[1]) jeu_joueur_direction(joueur(s, j), 1);
    uint32_t n = F(uint32_t, ENTREES(s), 0xC);
    if (n & m[2])      ((M0)0x00415210)(joueur(s, j));            /* saut */
    else if (n & m[3]) ((M0)0x00415260)(joueur(s, j));            /* attaque */
    else if (n & m[4]) ((M0)0x004152B0)(joueur(s, j));
    n = F(uint32_t, ENTREES(s), 0xC);
    if (n & m[5])      ((M0)0x00415300)(joueur(s, j));
    else if (n & m[6]) ((M0)0x00415320)(joueur(s, j));
    else if (n & m[7]) ((M0)0x00415360)(joueur(s, j));            /* attaque au plafond */
}
static uint8_t *le_joueur(uint8_t *s, int j) { return JOUEUR(s, j); }

/* 0x41EB80 : commandes à 1 joueur (méthode 11) */
static void __fastcall commandes_1j(uint8_t *s) {
    static const uint32_t m[8] = { 0x100010, 0x200020, 0x10001000, 0x400040, 0x800080,
                                   0x1000100, 0x2000200, 0x4000400 };
    commandes(s, le_joueur, 0, m);
}

/* 0x41EC50 : commandes à 2 joueurs (méthode 12), masques propres à chaque joueur */
static void __fastcall commandes_2j(uint8_t *s) {
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++)
        commandes(s, le_joueur, j, (const uint32_t *)(0x00457968 + j * 0x20));
}

/* 0x41ED50 : le record suit le meilleur score */
static void __fastcall maj_record(uint8_t *s) {
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) {
        uint8_t *r = F(uint8_t *, s, 0xA88);
        uint32_t v = F(uint32_t, SCORE(s, j), 0x4C);
        if (F(uint32_t, r, 0x4C) < v) F(uint32_t, r, 0x4C) = v;
    }
}

/* 0x41EDB0 : un cœur de plus tous les 10 000 points */
static void THISCALL vies_bonus(uint8_t *s, int avec_son) {
    uint8_t *p = PARTIE(s);
    for (int j = 0; j < NB_JOUEURS(p); j++) {
        if (F(uint32_t, p, 0x10 + j * 4) <= F(uint32_t, SCORE(s, j), 0x4C)) {
            F(uint32_t, p, 0x10 + j * 4) += 10000;
            if (((M0i)0x004120D0)(COEURS(s, j)) && avec_son) son(s, 0xB, 0x140);
        }
        p = PARTIE(s);
    }
}

/* 0x41EE50 : nombre de panneaux terminés d'une couleur */
static int THISCALL panneaux_de(uint8_t *s, uint32_t couleur) {
    int n = 0;
    for (int i = 0; i < 32; i++) {
        uint8_t *pan = F(uint8_t *, s, 0x920 + i * 4);
        if (ACTIF(pan) && (int8_t)P_ETAPE(pan) >= 2 && P_COULEUR(pan) == (uint8_t)couleur) n++;
    }
    return n;
}

/* 0x41EEA0 : nombre de repères d'étage d'une couleur */
static int THISCALL reperes_de(uint8_t *s, uint32_t couleur) {
    int n = 0;
    for (int i = 0; i < 8; i++)
        if (F(int16_t, F(uint8_t *, s, 0xA54 + i * 4), 0x66) == (int16_t)(int8_t)couleur) n++;
    return n;
}

/* 0x41EED0 : prise en tenaille (comme à l'Othello) : les panneaux d'une autre couleur
 * pris entre le panneau qu'on vient de finir et un autre panneau fini de sa couleur
 * changent de couleur, dans les 8 directions */
static void THISCALL retourner(uint8_t *s, int etage, int col, uint32_t couleur) {
    for (int d = 0; d < 8; d++) {
        const int *t = (const int *)(0x0045B128 + d * 16);        /* pas x, pas y, bord x, bord y */
        int x = col + t[0], y = etage + t[1], n = 0;
        uint8_t *pris[7];
        while (x != t[2] && y != t[3]) {
            uint8_t *pan = PANNEAU(s, y, x);
            if (!ACTIF(pan) || P_CHANGE(pan)) break;
            if (P_COULEUR(pan) != (uint8_t)couleur) {
                pris[n++] = pan;
                x += t[0];
                y += t[1];
                if (n >= 7) break;
                continue;
            }
            if (n && ACTIF(pan) && (int8_t)P_ETAPE(pan) >= 2)
                for (int i = 0; i < n; i++) ((M1)0x004231A0)(pris[i], couleur);
            break;
        }
    }
}

/* 0x41F220 : affiche des « +points » et fait le bruit des points */
static void THISCALL afficher_points(uint8_t *s, int x, int y, int points, uint32_t couleur) {
    son(s, 0xC, x);
    for (int i = 0; i < 10; i++) {
        uint8_t *o = F(uint8_t *, s, 0x8E0 + i * 4);
        if (ACTIF(o)) continue;
        lancer(o, x, y);
        ((M2)0x00413F30)(F(void *, s, 0x8E0 + i * 4), couleur, (uint32_t)points);
        return;
    }
}

/* étage d'un personnage : en saut (état 2) on compte l'étage du dessous */
static unsigned etage_de(uint8_t *jo) {
    unsigned e = J_ETAGE(jo);
    if (F(uint16_t, F(uint8_t *, jo, 0x4C), 8) == 2) e--;
    return e & 0xFFFF;
}

/* 0x41EFC0 : un joueur travaille sur le panneau devant lui */
static void THISCALL joueur_panneau(uint8_t *s, uint8_t *jo) {
    int x = F(int, jo, 0x14), col = x / 80;
    uint8_t *pan = PANNEAU(s, etage_de(jo), col);
    int ecart = x - X_COLONNE[col];
    if (ecart < 0) ecart = X_COLONNE[col] - x;
    if (ecart > 0x24) return;                                     /* pas en face du panneau */
    uint8_t couleur = J_PERSO(jo);
    uint8_t *sc = SCORE(s, J_NUMERO(jo));
    if (J_BONUS(jo) == 2) {                                          /* finit le panneau d'un coup */
        if (!((M1i)0x00423040)(pan, couleur)) return;
        F(int, sc, 0x4C) += P_POINTS(pan);
        afficher_points(s, F(int, pan, 0x14), F(int, pan, 0x18) - 0x10, P_POINTS(pan), J_PERSO(jo));
        int fini = ACTIF(pan) && (int8_t)P_ETAPE(pan) >= 2;
        if (fini & P_PRIME(pan)) {                           /* panneau à prime */
            F(int, SCORE(s, J_NUMERO(jo)), 0x4C) += 100;
            afficher_points(s, F(int, pan, 0x14), F(int, pan, 0x18), 100, J_PERSO(jo));
        }
    } else {
        if (!((M1i)0x00422F90)(pan, couleur)) return;
        int v = POINTS_ETAPE[(int8_t)P_ETAPE(pan)];
        F(int, sc, 0x4C) += v;
        afficher_points(s, F(int, pan, 0x14), F(int, pan, 0x18) - 0x10, POINTS_ETAPE[(int8_t)P_ETAPE(pan)], J_PERSO(jo));
        if (!ACTIF(pan) || (int8_t)P_ETAPE(pan) < 2) return;
        if (pan[0x68] & 1) {
            F(int, SCORE(s, J_NUMERO(jo)), 0x4C) += 100;
            afficher_points(s, F(int, pan, 0x14), F(int, pan, 0x18), 100, J_PERSO(jo));
        }
    }
    retourner(s, (int)etage_de(jo), col, J_PERSO(jo));
}

/* 0x41F1B0 : un ouvrier « panneaux » ennemi travaille sur le panneau devant lui */
static void THISCALL ouvrier_panneau(uint8_t *s, uint8_t *e) {
    int col = F(int, e, 0x14) / 80;
    uint8_t *pan = PANNEAU(s, F(uint16_t, e, 0x72), col);
    if (((M1i)0x00422F90)(pan, 2) && ACTIF(pan) && (int8_t)P_ETAPE(pan) >= 2)
        retourner(s, F(uint16_t, e, 0x72), col, 2);
}

/* 0x41F290 : pose un objet bonus (s'il reste une place) */
static int THISCALL poser_objet(uint8_t *s, int x, int y, uint32_t etage, uint32_t sorte, int pose) {
    for (int i = 0; i < 8; i++) {
        uint8_t *o = F(uint8_t *, s, 0x9A0 + i * 4);
        if (ACTIF(o)) continue;
        return ((int (THISCALL *)(void *, int, int, uint32_t, uint32_t, int))0x004136A0)(o, x, y, etage, sorte, pose);
    }
    return 8;
}

/* 0x41F2E0 : place les repères d'étage (neutres) */
static void __fastcall reperes_placer(uint8_t *s) {
    const int *t = (const int *)0x0045B1A8;                       /* x, y */
    for (int i = 0; i < 8; i++) {
        uint8_t *o = F(uint8_t *, s, 0xA54 + i * 4);
        lancer(o, t[i * 2], t[i * 2 + 1]);
        ((M1)VT(o)[1])(o, 1);
        F(int, o, 0x1C) = 3;
        F(uint16_t, o, 0x66) = 2;
        anim(o, 2);
    }
}

/* 0x41F340 : couleur d'un repère d'étage */
static void THISCALL repere(uint8_t *s, uint32_t couleur, int i) {
    uint8_t *o = F(uint8_t *, s, 0xA54 + i * 4);
    F(uint16_t, o, 0x66) = (uint16_t)couleur;
    anim(o, (uint16_t)couleur);
}

/* 0x41F360 : musique de la scène (méthode 1) */
static int __fastcall partie_musique(uint8_t *s) {
    uint8_t *p = PARTIE(s);
    uint16_t opt = OPTIONS(p);
    if ((opt & 0x1000) || !(opt & 0x100)) return (opt & 0x200) ? 1 : 4;
    uint16_t r = F(uint16_t, p, 0xA);
    if (r == 0 || (r == 1 && niveau_table(p) < 5)) return MUSIQUE_MONDE[F(uint16_t, p, 4)];
    return 5;
}

/* 0x41F3C0 : remise à jour des images (méthode 2, base) */
static void __fastcall partie_base_redessiner(uint8_t *s) {
    ((M0)0x00404EC0)(IMAGES(s));
    jeu_score_rafraichir(F(void *, s, 0xA88));
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) jeu_score_rafraichir(SCORE(s, j));
}

/* 0x41F430 : le joueur ramasse-t-il un objet bonus ? */
static int THISCALL ramasser(uint8_t *s, uint8_t *jo) {
    for (int i = 0; i < 8; i++) {
        uint8_t *o = F(uint8_t *, s, 0x9A0 + i * 4);
        if (!ACTIF(o)) continue;
        uint16_t etat = F(uint16_t, F(uint8_t *, jo, 0x4C), 8);
        if (etat & 0x2000) continue;
        uint16_t etage = J_ETAGE(jo);
        if (etat == 2) etage--;
        if (etage != F(uint16_t, o, 0x6A)) continue;
        if (!((M1i)0x00423E10)(F(void *, jo, 0x98), (uint32_t)o)) continue;   /* contact */
        int8_t sorte = (int8_t)F(uint8_t *, s, 0x9A0 + i * 4)[0x68];
        if ((unsigned)sorte > 8) continue;
        if (sorte <= 3) {                                         /* outil : seulement si mains libres */
            if (J_BONUS(jo)) continue;
            ((M1)0x00415100)(jo, (uint8_t)(F(uint8_t *, s, 0x9A0 + i * 4)[0x68] + 1));
        } else if (sorte == 4) {                                  /* cœur : seulement s'il en manque */
            if (F(uint16_t, COEURS(s, J_NUMERO(jo)), 0x64) >= 8) continue;
            ((M0i)0x004120D0)(COEURS(s, J_NUMERO(jo)));
        } else {                                                  /* trésor : des points */
            uint8_t *ob = F(uint8_t *, s, 0x9A0 + i * 4);
            int j = J_NUMERO(jo);
            F(int, SCORE(s, j), 0x4C) += ((M0i)0x00413900)(ob);
            ob = F(uint8_t *, s, 0x9A0 + i * 4);
            int x = F(int, ob, 0x14), y = F(int, ob, 0x18);
            afficher_points(s, x, y, ((M0i)0x00413900)(ob), J_PERSO(jo));
            desactiver(F(void *, s, 0x9A0 + i * 4));
            return 1;
        }
        son(s, 0xB, F(int, F(uint8_t *, s, 0x9A0 + i * 4), 0x14));
        desactiver(F(void *, s, 0x9A0 + i * 4));
        return 1;
    }
    return 0;
}

/* 0x41F590 : désactive joueurs, panneaux, objets bonus et message (méthode 13) */
static void __fastcall partie_tout_arreter(uint8_t *s) {
    for (int j = 0; j < 2; j++) if (JOUEUR(s, j)) desactiver(JOUEUR(s, j));
    for (int i = 0; i < 32; i++) if (F(void *, s, 0x920 + i * 4)) desactiver(F(void *, s, 0x920 + i * 4));
    for (int i = 0; i < 8; i++) if (F(void *, s, 0x9A0 + i * 4)) desactiver(F(void *, s, 0x9A0 + i * 4));
    if (F(void *, s, 0xA90)) desactiver(F(void *, s, 0xA90));
}

/* 0x41F810 : départ du niveau (méthode 6, état 0) : musique, entrée des joueurs */
static void __fastcall partie_depart(uint8_t *s) {
    if (!ACTIF(JOUEUR(s, 0)) && !s[0x849] && !s[0x848]) {         /* fondu terminé, pas encore lancé */
        uint8_t *p = PARTIE(s);
        if (!(p[9] & 0x10)) {
            jeu_musique_fermer();
            p = PARTIE(s);
            const char *m = (const char *)0x0045B224;              /* musique de niveau */
            if (!(OPTIONS(p) & 0x200)) {
                if (F(uint16_t, p, 6) == 2) m = (const char *)0x0045B23C;          /* bonus */
                else if (niveau_table(p) == 5) m = (const char *)0x0045B230;       /* boss */
            } else if (versus_etat()->jouees & 1)                                  /* NOUVEAU (versus) : une manche */
                m = (const char *)0x0045B23C;                                     /* sur deux, musique des bonus */
            musique(m, 1);
        }
        int nj = NB_JOUEURS(PARTIE(s));
        for (int j = 0; j < nj; j++) {
            lancer(JOUEUR(s, j), X_DEPART[j + nj * 2], 0x200);
            F(int, JOUEUR(s, j), 0x3C) = 0;
            nj = NB_JOUEURS(PARTIE(s));
        }
    }
    uint8_t *n = NIVEAU_OBJ(s);
    ((M0)VT(n)[2])(n);
}

/* 0x41F920 : jeu (méthode 7, état 1) : gestion de la pause */
static void __fastcall partie_jeu(uint8_t *s) {
    if (F(int, s, 0x14)) {                                        /* en pause */
        if (ENTREES(s)[0xC] & 2) {
            ((void (*)(void))0x00406E80)();                       /* reprend la musique */
            ((M0)0x00404C60)(F(void *, s, 0xA98));
            desactiver(F(void *, s, 0xA8C));
            F(int, s, 0x14) = 0;
        } else {
            uint8_t *o = F(uint8_t *, s, 0xA8C);
            ((M0)VT(o)[2])(o);
        }
        return;
    }
    if (!(PARTIE(s)[9] & 0x10) && (ENTREES(s)[0xC] & 2) && F(uint16_t, s, 0x8D0) == 1) {
        ((void (*)(void))0x00406EE0)();                           /* met la musique en pause */
        ((M0)0x00404C30)(F(void *, s, 0xA98));
        lancer(F(void *, s, 0xA8C), 0x140, 0xF0);
        F(int, s, 0x14) = 1;
    }
    uint8_t *n = NIVEAU_OBJ(s);
    ((M0)VT(n)[3])(n);
}

/* 0x41F9D0 / 0x41FA30 : niveau fini / tous à terre (méthodes 8 et 9) : joueurs figés */
static void figer_joueurs(uint8_t *s) {
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) F(int, JOUEUR(s, j), 0x3C) = 1;
}
static void __fastcall partie_niveau_fini(uint8_t *s) {
    figer_joueurs(s);
    uint8_t *n = NIVEAU_OBJ(s);
    ((M0)VT(n)[4])(n);
}
static void __fastcall partie_a_terre(uint8_t *s) {
    figer_joueurs(s);
    uint8_t *n = NIVEAU_OBJ(s);
    ((M0)VT(n)[5])(n);
}

/* 0x41FA90 : remise à jour des images (méthode 2) */
static void __fastcall partie_redessiner(uint8_t *s) {
    partie_base_redessiner(s);
    uint8_t *n = NIVEAU_OBJ(s);
    ((M0)VT(n)[1])(n);
}

/* 0x413D80 : sortie (méthode 10, état 2) : la scène se termine une fois le fondu fini */
static void __fastcall partie_sortie(uint8_t *s) {
    if (!s[0x849] && !s[0x848]) F(int, s, 0x10) = 1;
}

/* 0x41DD20 : remise à jour des images de l'objet niveau (normal et démonstration) */
static void __fastcall niveau_redessiner(uint8_t *n) {
    for (int i = 0; i < 2; i++) jeu_score_rafraichir(F(void *, n, 0xC4 + i * 4));
    for (int i = 0; i < 4; i++) ((M0)0x00404160)(F(void *, n, 0xCC + i * 4));
}

void partie_install(void (*hook)(uint32_t, void *)) {
    hook(0x0041E1A0, (void *)creer_objets);
    hook(0x0041DD60, (void *)partie_base_construire);
    hook(0x0041DF60, (void *)partie_base_detruire);
    hook(0x0041DF40, (void *)partie_base_supprimer);
    hook(0x0041F610, (void *)partie_construire);
    hook(0x0041F7A0, (void *)partie_detruire);
    hook(0x0041F780, (void *)partie_supprimer);
    hook(0x0041E970, (void *)partie_preparer);
    hook(0x0041EB10, (void *)partie_tourner);
    hook(0x0041EB80, (void *)commandes_1j);
    hook(0x0041EC50, (void *)commandes_2j);
    hook(0x0041ED50, (void *)maj_record);
    hook(0x0041EDB0, (void *)vies_bonus);
    hook(0x0041EE50, (void *)panneaux_de);
    hook(0x0041EEA0, (void *)reperes_de);
    hook(0x0041EED0, (void *)retourner);
    hook(0x0041F220, (void *)afficher_points);
    hook(0x0041EFC0, (void *)joueur_panneau);
    hook(0x0041F1B0, (void *)ouvrier_panneau);
    hook(0x0041F290, (void *)poser_objet);
    hook(0x0041F2E0, (void *)reperes_placer);
    hook(0x0041F340, (void *)repere);
    hook(0x0041F360, (void *)partie_musique);
    hook(0x0041F3C0, (void *)partie_base_redessiner);
    hook(0x0041F430, (void *)ramasser);
    hook(0x0041F590, (void *)partie_tout_arreter);
    hook(0x0041F810, (void *)partie_depart);
    hook(0x0041F920, (void *)partie_jeu);
    hook(0x0041F9D0, (void *)partie_niveau_fini);
    hook(0x0041FA30, (void *)partie_a_terre);
    hook(0x0041FA90, (void *)partie_redessiner);
    hook(0x00413D80, (void *)partie_sortie);
    hook(0x0041DD20, (void *)niveau_redessiner);
}

/* =====================================================================
 *  NOUVEAU (édition DX) : contour léger autour des scores des joueurs et du HI-SCORE,
 *  pour bien les lire sur la barre du haut. Avant les couches des scores, on garde une copie des
 *  zones concernées ; après, les points qui ont changé sont ceux des scores. Autour d'eux (1 et 2
 *  points), on note un assombrissement, appliqué sur l'image en couleurs finale (render.c) :
 *  il ne dépend donc pas des effets de palette (clignotements du bonus d'invincibilité, etc.).
 * ===================================================================== */
#define g_ecran (*(IDirectDrawSurface7 **)0x0045EC10)
typedef struct { int l, t, r, b; } ZoneHud;
static uint8_t s_avant[3][40 * 160];                   /* copie des zones avant les couches des scores */
static int s_nzones, s_couche_debut = -1, s_couche_fin = -1;
static ZoneHud s_zones[3];
static uint16_t s_ombre_pos[3 * 40 * 160]; static uint8_t s_ombre_force[3 * 40 * 160];
static int s_nombre;                                   /* points à assombrir pour l'image en cours */
/* couches des objets qui reçoivent le contour (scores, HI-SCORE) : de la plus basse à la plus haute */
static int couches_hud(uint8_t *s, int *haut) {
    if (!s || s != partie_scene()) return -1;
    uint8_t *p = PARTIE(s);
    if (!p || !(p[9] & 1)) return -1;
    void *hud[5] = { SCORE(s, 0), NB_JOUEURS(p) == 2 ? SCORE(s, 1) : NULL, F(void *, s, 0xA84), F(void *, s, 0xA88), NULL };
    int bas = 99; *haut = -1;
    for (int i = 0; i < 4; i++) {
        if (!hud[i]) continue;
        int c = F(uint16_t, hud[i], 0x0C);
        if (c < bas) bas = c;
        if (c > *haut) *haut = c;
    }
    return bas == 99 ? -1 : bas;
}
static uint8_t *verrouiller(int *pas) {
    IDirectDrawSurface7 *e = g_ecran; if (!e) return NULL;
    DDSURFACEDESC2 d; memset(&d, 0, sizeof d); d.dwSize = sizeof d;
    if (e->lpVtbl->Lock(e, NULL, &d, DDLOCK_WAIT, NULL) != DD_OK) return NULL;
    *pas = d.lPitch;
    return (uint8_t *)d.lpSurface;
}
/* CHANGEMENT (choix de l'édition DX, après essai des variantes) : plus de contour autour des scores ;
   le relevé n'est plus fait (s_nombre reste à 0 : hud_contour_couleurs ne change rien) */
static const int s_style = 1;
void hud_avant_couche(void *scene, int couche) {
    uint8_t *s = scene; int haut;
    if (s_style == 1) { s_nombre = 0; s_couche_debut = -1; return; }
    if (couche == 0) { s_nombre = 0; s_couche_debut = s_couche_fin = -1; }   /* nouvelle image */
    if (couches_hud(s, &haut) != couche) return;
    uint8_t *p = PARTIE(s);
    s_nzones = 0;
    s_zones[s_nzones++] = (ZoneHud){ X_SCORE[0] - 3, 0, X_SCORE[0] + 147, 17 };   /* score du joueur 1 */
    if (NB_JOUEURS(p) == 2) s_zones[s_nzones++] = (ZoneHud){ X_SCORE[1] - 3, 0, X_SCORE[1] + 147, 17 };
    s_zones[s_nzones++] = (ZoneHud){ 0x100 - 3, 0, 0x100 + 147, 30 };            /* HI-SCORE : titre et chiffres */
    int pas; uint8_t *px = verrouiller(&pas); if (!px) return;
    for (int k = 0; k < s_nzones; k++) {
        ZoneHud *z = &s_zones[k]; int w = z->r - z->l;
        for (int y = z->t; y < z->b; y++) memcpy(s_avant[k] + (y - z->t) * w, px + y * pas + z->l, w);
    }
    g_ecran->lpVtbl->Unlock(g_ecran, NULL);
    s_couche_debut = couche; s_couche_fin = haut;
}
void hud_apres_couche(void *scene, int couche) {
    (void)scene;
    if (s_couche_debut < 0 || couche != s_couche_fin) return;
    s_couche_debut = -1;
    int pas; uint8_t *px = verrouiller(&pas); if (!px) return;
    static uint8_t masque[40 * 160];
    for (int k = 0; k < s_nzones; k++) {
        ZoneHud *z = &s_zones[k]; int w = z->r - z->l, H = z->b - z->t;
        for (int y = 0; y < H; y++) for (int x = 0; x < w; x++)  /* points dessinés par les scores */
            masque[y * w + x] = px[(z->t + y) * pas + z->l + x] != s_avant[k][y * w + x];
        for (int y = 0; y < H; y++) for (int x = 0; x < w; x++) {
            if (masque[y * w + x] || s_style == 1) continue;
            if (s_style == 3) {                                    /* ombre portée : un point en bas à droite */
                if (y > 0 && x > 0 && masque[(y - 1) * w + x - 1] && s_nombre < (int)sizeof s_ombre_pos / 2) {
                    s_ombre_pos[s_nombre] = (uint16_t)((z->t + y) * 640 + z->l + x);
                    s_ombre_force[s_nombre++] = (uint8_t)(k == s_nzones - 1 ? 70 : 55);
                }
                continue;
            }
            int d = 3;                                             /* distance au point dessiné le plus proche */
            for (int dy = -2; dy <= 2 && d > 1; dy++) for (int dx = -2; dx <= 2; dx++) {
                int yy = y + dy, xx = x + dx;
                if (yy < 0 || yy >= H || xx < 0 || xx >= w || !masque[yy * w + xx]) continue;
                int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, dd = ax > ay ? ax : ay;
                if (dd < d) d = dd;
            }
            if (d <= 2 && s_nombre < (int)sizeof s_ombre_pos / 2) {
                s_ombre_pos[s_nombre] = (uint16_t)((z->t + y) * 640 + z->l + x < 65536 ? (z->t + y) * 640 + z->l + x : 0);
                /* lumière gardée (%) : contour discret ; HI-SCORE (dernière zone) encore plus léger,
                   d'un seul point, pour qu'il n'attire pas le regard */
                int hi = k == s_nzones - 1;
                if ((hi || s_style == 2) && d == 2) continue;
                s_ombre_force[s_nombre] = (uint8_t)(s_style == 2 ? (hi ? 80 : 66) : hi ? 72 : d == 1 ? 50 : 78);
                s_nombre++;
            }
        }
    }
    g_ecran->lpVtbl->Unlock(g_ecran, NULL);
}
/* appelée par render.c sur l'image en couleurs : applique le contour noté pour cette image */
void hud_contour_couleurs(uint32_t *rgb) {
    for (int i = 0; i < s_nombre; i++) {
        uint32_t *q = &rgb[s_ombre_pos[i]], c = *q; int f = s_ombre_force[i];
        *q = 0xFF000000u | (((c >> 16) & 255) * f / 100) << 16 | (((c >> 8) & 255) * f / 100) << 8 | ((c & 255) * f / 100);
    }
    s_nombre = 0;
}
