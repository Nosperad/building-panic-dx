/* =====================================================================
 *  Joueurs : lancement des actions - réécriture
 * =====================================================================
 *  Champs de l'objet joueur utilisés ici (décalages en octets) :
 *    0x4C etape        étape d'animation en cours (octet 8 : bit 0x10 = ne peut pas être interrompue)
 *    0x68 numero       numéro du personnage
 *    0x69 bonus        bonus en cours (0 = aucun, 1 = bottes, 4 = invincibilité...) ; 0x70 = images restantes
 *    0x9C coeurs       objet d'affichage des cœurs du joueur (nombre en 0x64)
 *    0x6B direction    direction demandée cette image (-1, +1, 0 = aucune)
 *    0x1C hauteur      position verticale (étage x 100 + 20 une fois posé)
 *    0x6A etat         0 repos, 1 petit saut (JUMP), 2 monter d'un étage, 3 descendre d'un étage,
 *                      4 CREATE (coloriage), 5 ATTACK (lancer), 6 attaque au plafond,
 *                      7 arrivée en début de niveau, 9 touché, 10 dernier cœur perdu
 *    0x6C phase        phase du saut : 1 élan (accroupi), 2 en l'air, 0 réception
 *    0x6D vitesse_niv  niveau de vitesse (bonus bottes) ; 0x80 vitesse horizontale (double)
 *    0x6E etage        étage du joueur : 0 = tout en haut ... 3 = tout en bas
 *    0x88 impulsion    vitesse verticale au moment de sauter (double)
 *    0x90 sol_vise     hauteur du sol où le saut doit se poser (voir tables SOL_*)
 *  Les vitesses viennent des tables du jeu d'origine (0x457DBC...).
 */
#include "jeu.h"

typedef void (THISCALL *AnimSet)(void *, uint32_t);
#define anim_lancer(j, n) ((AnimSet)0x00401650)(j, n)
/* tables du jeu, indexées par l'étage 0x6E (0 = haut) : hauteur du sol (86, 198, 310, 422) */
#define SOL         ((const int *)0x00457DC0)
#define SOL_DESSUS  ((const int *)0x00457DBC)   /* sol de l'étage du dessus */
#define SOL_DESSOUS ((const int *)0x00457DC4)   /* sol de l'étage du dessous */
#define PLAFOND     ((const int *)0x00457DD0)   /* plafond de l'étage (62, 174, 286, 398) */
#define IMPULSION_PETIT_SAUT (*(const double *)0x00457DE0)
#define ACCELERATION ((const double *)0x00457E18)   /* [niveau de vitesse x 5 + bonus] */
#define VITESSE_MAX  ((const double *)0x00457DF0)   /* [bonus] : 3, 5 avec les bottes */

static int occupe(uint8_t *j) { return (F(uint8_t *, j, 0x4C)[8] & 0x10) != 0; }

/* 0x415210 : petit saut (état 1) ; sert aussi de préparation commune aux états 2 et 3 */
static int FASTCALL joueur_saut(uint8_t *j) {
    if (occupe(j)) return 0;
    J_ETAT(j) = 1; J_PHASE(j) = 1;
    J_SOL_VISE(j) = SOL[J_ETAGE(j)];
    J_IMPULSION(j) = IMPULSION_PETIT_SAUT;
    anim_lancer(j, 2);
    return 1;
}
/* 0x415260 : sauter à l'étage du dessus (impossible depuis l'étage du haut) */
static void FASTCALL joueur_saut2(uint8_t *j) {
    if (!joueur_saut(j) || J_ETAGE(j) == 0) return;
    J_ETAT(j) = 2;
    J_SOL_VISE(j) = SOL_DESSUS[J_ETAGE(j)];
    J_IMPULSION(j) = 14.0;
}
/* 0x4152B0 : descendre à l'étage du dessous (impossible depuis l'étage du bas) */
static void FASTCALL joueur_saut3(uint8_t *j) {
    if (!joueur_saut(j) || J_ETAGE(j) >= 3) return;
    J_ETAT(j) = 3;
    J_SOL_VISE(j) = SOL_DESSOUS[J_ETAGE(j)];
    J_IMPULSION(j) = 2.0;
}
/* 0x415300 : CREATE (coloriage du carreau) */
static int FASTCALL joueur_creer(uint8_t *j) {
    if (occupe(j)) return 0;
    J_ETAT(j) = 4; anim_lancer(j, 6);
    return 1;
}
/* 0x415320 : ATTACK (lancer) ; autre animation avec le bonus 3 */
static int FASTCALL joueur_attaquer(uint8_t *j) {
    if (occupe(j)) return 0;
    J_ETAT(j) = 5; anim_lancer(j, J_BONUS(j) == 3 ? 8 : 7);
    return 1;
}

/* =====================================================================
 *  Dégâts
 *    0x060 ennemi       objet qui a touché le joueur
 *    0x05C contacts     bits 0x10 / 0x20 : collé à un mur à gauche / à droite
 *    0x074 tient        1 = tient un objet
 *    0x078 invincible   images d'invincibilité restantes (90 après un coup)
 *    0x094 physique     0x28 vitesse horizontale (double), 0x30 vitesse verticale (double),
 *                       0x38 direction (-1 / +1), 0x39 rebond
 *    0x0A0 / 0x0A4      objets tenus ; 0x0B8 sons
 * ===================================================================== */
typedef void (THISCALL *Methode)(void *);
typedef void (THISCALL *Son)(void *, uint32_t);
#define PHYS(j) F(uint8_t *, j, 0x94)

/* demi-tour si le joueur est collé au mur du côté où il serait projeté */
static void projection_contre_mur(uint8_t *j) {
    uint16_t c = F(uint16_t, j, 0x5C); int8_t *dir = (int8_t *)(PHYS(j) + 0x38);
    if (((c & 0x10) && *dir == -1) || ((c & 0x20) && *dir == 1)) *dir = (int8_t)-*dir;
}

/* 0x4160B0 : lâche ce que le joueur tient */
static void FASTCALL joueur_lacher(uint8_t *j) {
    void *o = F(void *, j, 0xA0), *son = J_SONS(j);
    if (F(int, o, 0x2C)) { ((Methode)(*(void ***)o)[6])(o); ((Son)(*(void ***)son)[3])(son, 8); }
    o = F(void *, j, 0xA4);
    if (o && F(int, o, 0x2C)) { ((Methode)(*(void ***)o)[6])(o); ((Son)(*(void ***)son)[3])(son, 0x17); }
    F(int, j, 0x74) = 0;
}

/* 0x415530 : le joueur est touché (il lui reste des cœurs) */
static void FASTCALL joueur_touche(uint8_t *j) {
    F(int, j, 0x78) = 90;                                    /* 1,5 s d'invincibilité */
    J_ETAT(j) = 9;
    J_SOL_VISE(j) = SOL[J_ETAGE(j)];
    F(double, PHYS(j), 0x30) = 6.0;
    PHYS(j)[0x39] = 0xFF;
    joueur_lacher(j);
    if ((F(uint16_t, j, 0x5C) & 3) == 0) {                   /* en l'air : projeté */
        F(double, PHYS(j), 0x28) = 2.0;
        projection_contre_mur(j);
    } else {                                                  /* au sol : repoussé à l'opposé de l'ennemi */
        int dx = F(int, j, 0x14) - F(int, F(void *, j, 0x60), 0x14);
        if (dx > -8 && dx < 8) F(double, PHYS(j), 0x28) = 0.0;
        else { F(double, PHYS(j), 0x28) = 2.0; PHYS(j)[0x38] = dx < 0 ? 0xFF : 1; }
    }
    anim_lancer(j, 0xB);
}

/* 0x415640 : le joueur perd son dernier cœur */
static void FASTCALL joueur_dernier_coeur(uint8_t *j) {
    J_ETAT(j) = 10;
    J_SOL_VISE(j) = 0x200;
    J_ETAGE(j) = 3;
    J_HAUTEUR(j) = 0x1A4;
    F(double, PHYS(j), 0x28) = 2.0;
    F(double, PHYS(j), 0x30) = 6.0;
    projection_contre_mur(j);
    PHYS(j)[0x39] = 0xFF;
    joueur_lacher(j);
    anim_lancer(j, 0xB);
}

/* 0x412100 : affichage des cœurs : en retire un (champ 0x64 = nombre de cœurs), renvoie ce qui reste */
static uint16_t FASTCALL coeurs_retirer(uint8_t *c) {
    int16_t n = F(int16_t, c, 0x64) - 1;
    if (n <= 0) n = 0;
    F(int16_t, c, 0x64) = n;
    F(int, c, 0x68) = 90;                                    /* clignotement */
    anim_lancer(c, n + 9);
    return (uint16_t)n;
}

/* =====================================================================
 *  Mise à jour à chaque image
 * ===================================================================== */
typedef void (FASTCALL *Etat)(void *);
#define ORIG(a) ((Etat)(a))

/* =====================================================================
 *  Outils communs des joueurs
 *  Objet physique (0x94) : 0x08 sprite lié (positions entières en 0x14 / 0x18),
 *  0x10 x, 0x18 y, 0x28 vitesse horizontale, 0x30 vitesse verticale (doubles),
 *  0x38 direction (-1 / +1), 0x39 sens vertical (-1 monte, +1 descend).
 * ===================================================================== */
#define GRAVITE   (*(const double *)0x00457DE8)          /* 0,8 par image */
#define ECRAN_MIN (*(const int *)0x00453418)             /* 0 */
#define ECRAN_MAX (*(const int *)0x0045341C)             /* 640 */
#define ANIMS_BONUS ((void *const *)0x004557C8)          /* animation de couleur [personnage x 5 + bonus] */
typedef void (THISCALL *Son2)(void *, uint32_t, int);
typedef void (THISCALL *Scene1)(void *, void *);
typedef void (THISCALL *Scene2)(void *, uint32_t, uint32_t);
typedef void (THISCALL *Effet)(void *, int, int, int);
typedef int  (THISCALL *Tirer)(void *, int, int, uint32_t, uint32_t);

static void son_pos(uint8_t *j, uint32_t n) {             /* bruitage placé selon la position du joueur */
    void *son = J_SONS(j);
    ((Son2)(*(void ***)son)[1])(son, n, F(int, j, 0x14));
}
static void placer_x(uint8_t *phys, double x) { F(double, phys, 0x10) = x; F(int, F(void *, phys, 8), 0x14) = (int)x; }
static void placer_y(uint8_t *phys, double y) { F(double, phys, 0x18) = y; F(int, F(void *, phys, 8), 0x18) = (int)y; }

/* 0x415DA0 : gravité. Renvoie 1 au sommet du saut, 2 en se posant sur le sol visé, 0 sinon */
static int FASTCALL gravite(uint8_t *j) {
    uint8_t *ph = PHYS(j);
    if ((int8_t)ph[0x39] == -1) {                           /* monte */
        if (F(double, ph, 0x30) <= 0.0) { ph[0x39] = 1; return 1; }
        F(double, ph, 0x30) -= GRAVITE;
        if (F(double, ph, 0x30) < 0.0) F(double, ph, 0x30) = 0.0;
        return 0;
    }
    if (F(int, j, 0x18) >= J_SOL_VISE(j)) {               /* atteint le sol visé */
        placer_y(ph, J_SOL_VISE(j));
        F(double, PHYS(j), 0x30) = 0.0;
        J_PHASE(j) = 0;
        J_HAUTEUR(j) = J_ETAGE(j) * 100 + 20;
        return 2;
    }
    F(double, ph, 0x30) += GRAVITE;                         /* tombe de plus en plus vite */
    return 0;
}

/* 0x415E60 : fin de l'élan : le joueur décolle */
static void FASTCALL elan_fini(uint8_t *j) {
    if (!F(int, j, 0x38)) return;
    J_PHASE(j) = 2;
    F(double, PHYS(j), 0x30) = J_IMPULSION(j);
    PHYS(j)[0x39] = 0xFF;
    anim_lancer(j, 3);
    son_pos(j, 2);
}
/* 0x415EB0 : fin de la réception : retour au repos */
static void FASTCALL reception_finie(uint8_t *j) { if (F(int, j, 0x38)) J_ETAT(j) = 0; }

/* 0x416010 : ralentit jusqu'à l'arrêt */
static void FASTCALL ralentir(uint8_t *j) {
    double v = J_VX(j) - ACCELERATION[(int8_t)J_BONUS(j) + (int8_t)J_VITESSE_NIV(j) * 5];
    if (v <= 0.0) { J_VX(j) = 0.0; F(double, PHYS(j), 0x28) = 0.0; return; }
    J_VX(j) = v;
    F(double, PHYS(j), 0x28) = v;
}
/* 0x416070 : arrêt net, retour au repos (tourné du côté du sprite) */
static void FASTCALL arret(uint8_t *j) {
    PHYS(j)[0x38] = F(int, j, 0x30) == 1 ? 1 : 0xFF;
    J_VX(j) = 0.0;
    F(double, PHYS(j), 0x28) = 0.0;
    J_ETAT(j) = 0;
}

/* 0x415EC0 : au repos, collé au sol de son étage ; l'écran boucle de gauche à droite */
static void FASTCALL contraintes(uint8_t *j) {
    if (J_ETAT(j) == 0) placer_y(PHYS(j), SOL[J_ETAGE(j)]);
    if (F(int, j, 0x14) < ECRAN_MIN) placer_x(PHYS(j), ECRAN_MAX);
    else if (F(int, j, 0x14) > ECRAN_MAX) placer_x(PHYS(j), ECRAN_MIN);
}

/* 0x415F40 / 0x415F90 : point de contact horizontal / vertical (mur touché, ou milieu avec l'ennemi) */
static int FASTCALL contact_x(uint8_t *j) {
    uint16_t c = F(uint16_t, j, 0x5C); const int *r = F(const int *, j, 0x58);
    if (c & 0x10) return r[0] + F(int, j, 0x14);
    if (c & 0x20) return r[2] + F(int, j, 0x14);
    void *e = F(void *, j, 0x60); if (!e) return 0;
    return F(int, j, 0x14) - ((F(int, j, 0x14) - F(int, e, 0x14)) >> 1);
}
static int FASTCALL contact_y(uint8_t *j) {
    uint16_t c = F(uint16_t, j, 0x5C); const int *r = F(const int *, j, 0x58);
    if (c & 1) return r[1] + F(int, j, 0x18);
    if (c & 2) return r[3] + F(int, j, 0x18);
    void *e = F(void *, j, 0x60); if (!e) return 0;
    return F(int, j, 0x18) - ((F(int, j, 0x18) - F(int, e, 0x18)) >> 1);
}

/* 0x415FE0 : petit effet visuel (poussière) en x, y, s'il n'est pas déjà affiché */
static void THISCALL effet(uint8_t *j, int x, int y) {
    void *e = F(void *, j, 0xA8);
    if (!F(int, e, 0x2C)) ((Effet)(*(void ***)e)[5])(e, x, y, 0);
}

/* 0x415100 / 0x415140 : début / fin d'un bonus avec son animation de couleur
   CHANGEMENT de gameplay (édition DX) : un bonus dure 20 s au lieu de 30 s
   (d'origine 1800 images, les 4 bonus pareil), pour pouvoir ramasser plus vite un meilleur
   bonus tombé au sol (voir aussi objets.c, objet_lacher). */
#define DUREE_BONUS 1200
static void THISCALL bonus_debut(uint8_t *j, int type) {
    J_BONUS(j) = (uint8_t)type;
    ((Scene1)0x00402B70)(F(void *, j, 0x20), ANIMS_BONUS[(int8_t)J_PERSO(j) * 5 + (int8_t)type]);
    J_BONUS_RESTE(j) = DUREE_BONUS;
}
static void FASTCALL bonus_fin(uint8_t *j) {
    ((Scene2)0x00402BF0)(F(void *, j, 0x20), (uint32_t)ANIMS_BONUS[(int8_t)J_PERSO(j) * 5 + (int8_t)J_BONUS(j)], 1);
    J_BONUS(j) = 0; J_BONUS_RESTE(j) = 0;
    if (J_VX(j) >= VITESSE_MAX[0]) { J_VX(j) = VITESSE_MAX[0]; F(double, PHYS(j), 0x28) = VITESSE_MAX[0]; }
}

/* =====================================================================
 *  États : marche et sauts
 * ===================================================================== */

/* 0x4157D0 : accélère dans la direction choisie, jusqu'à la vitesse maximale */
static void FASTCALL joueur_accelerer(uint8_t *j) {
    int bonus = (int8_t)J_BONUS(j);
    double v = J_VX(j) + ACCELERATION[bonus + (int8_t)J_VITESSE_NIV(j) * 5];
    if (v >= VITESSE_MAX[bonus]) v = VITESSE_MAX[bonus];
    J_VX(j) = v;
    F(double, PHYS(j), 0x28) = v;
}

/* 0x415830 / 0x4158B0 / 0x415970 : pendant un saut (etage = 0 petit saut, -1 monte, +1 descend) */
static void joueur_en_saut(uint8_t *j, int etage) {
    switch (J_PHASE(j)) {
    case 0: reception_finie(j); ralentir(j); return;               /* réception */
    case 1: elan_fini(j); ralentir(j); return;                     /* élan (accroupi) */
    case 2: break;                                                 /* en l'air : on peut se diriger */
    default: return;
    }
    if (!J_DIRECTION(j)) ralentir(j); else joueur_accelerer(j);
    int r = gravite(j);
    if (r == 1) {                                                  /* sommet du saut : début de la chute */
        if (etage) {
            const int *cible = etage < 0 ? SOL_DESSUS : SOL_DESSOUS;
            if (J_SOL_VISE(j) == cible[J_ETAGE(j)]) J_ETAGE(j) += etage;   /* nouvel étage atteint */
            J_HAUTEUR(j) = J_ETAGE(j) * 100 + 20;
        }
        anim_lancer(j, 4);
    } else if (r == 2) {                                           /* posé au sol */
        son_pos(j, 3);
        anim_lancer(j, 5);
    }
}
static void FASTCALL joueur_petit_saut_image(uint8_t *j) { joueur_en_saut(j, 0); }
static void FASTCALL joueur_monter_image(uint8_t *j)     { joueur_en_saut(j, -1); }
static void FASTCALL joueur_descendre_image(uint8_t *j)  { joueur_en_saut(j, +1); }

/* 0x415A30 : pendant CREATE : on attend la fin de l'animation, puis retour au repos */
static void FASTCALL joueur_en_creation(uint8_t *j) {
    ralentir(j);
    if (F(int, j, 0x38)) J_ETAT(j) = 0;
}

/* =====================================================================
 *  États : lancer, attaque au plafond, arrivée, porter, touché, mort
 * ===================================================================== */
/* 0x415A50 : pendant ATTACK : à la bonne image de l'animation, un projectile part
   (3 projectiles possibles en même temps : on prend le premier libre) */
static void FASTCALL joueur_en_lancer(uint8_t *j) {
    ralentir(j);
    if (F(int, j, 0x38)) { J_ETAT(j) = 0; return; }
    if (!(F(uint8_t *, j, 0x4C)[8] & 1)) return;
    int x = F(int, j, 0x14) + ((int8_t)PHYS(j)[0x38] == -1 ? -32 : 32);
    void **proj = (void **)(j + 0xAC);
    for (int i = 0; i < 3; i++)
        if (((Tirer)0x00423630)(proj[i], x, F(int, j, 0x18), PHYS(j)[0x38], J_BONUS(j) == 3)) { son_pos(j, 9); return; }
}

/* 0x415AF0 : pendant l'attaque au plafond */
static void FASTCALL joueur_en_attaque_plafond(uint8_t *j) {
    ralentir(j);
    switch (J_PHASE(j)) {
    case 0: reception_finie(j); return;
    case 1: elan_fini(j); return;
    case 2: break;
    default: return;
    }
    if (gravite(j) == 2) { son_pos(j, 3); anim_lancer(j, 5); return; }
    if (F(int, j, 0x18) > PLAFOND[J_ETAGE(j)]) return;
    /* la tête frappe le plafond : l'écran tremble et le joueur retombe */
    ((Scene2)0x00402920)(F(void *, j, 0x20), 8, 2);
    placer_y(PHYS(j), PLAFOND[J_ETAGE(j)]);
    F(double, PHYS(j), 0x30) = 1.0;
    PHYS(j)[0x39] = 1;
    anim_lancer(j, 9);
    effet(j, F(int, j, 0x14), F(int, j, 0x18) - 28);
    son_pos(j, 10);
}

/* 0x415BF0 : arrivée en début de niveau (le joueur tombe du haut de l'écran) */
static void FASTCALL joueur_en_arrivee(uint8_t *j) {
    if (J_PHASE(j) == 0) { reception_finie(j); return; }
    if (J_PHASE(j) != 2) return;
    int r = gravite(j);
    if (r == 1) anim_lancer(j, 4);
    else if (r == 2) {
        J_VX(j) = 0.0; F(double, PHYS(j), 0x28) = 0.0;
        son_pos(j, 3); anim_lancer(j, 5);
    }
}

/* place un objet porté (avec ou sans objet physique) */
static void placer_objet(uint8_t *o, int x, int y) {
    uint8_t *ph = F(uint8_t *, o, 0x28);
    if (ph) { placer_x(ph, x); placer_y(ph, y); }
    else { F(int, o, 0x14) = x; F(int, o, 0x18) = y; }
}
/* 0x415C60 : porte un objet au-dessus de la tête pendant un temps limité (0x74) */
static void FASTCALL joueur_en_portant(uint8_t *j) {
    if (--F(int, j, 0x74) == 0) {                           /* temps écoulé : on le lâche */
        F(int, j, 0x78) = 60;
        arret(j);
        joueur_lacher(j);
        return;
    }
    if (gravite(j) == 2) ralentir(j);
    if (F(int, j, 0xBC)) placer_objet(F(uint8_t *, j, 0xA4), F(int, j, 0x14), F(int, j, 0x18));
    else                 placer_objet(F(uint8_t *, j, 0xA0), F(int, j, 0x14), F(int, j, 0x18) - 32);
}

/* 0x415D50 : touché : projeté, puis repart quand l'invincibilité arrive à 60 */
static void FASTCALL joueur_en_touche(uint8_t *j) {
    if (F(int, j, 0x78) == 60) { arret(j); return; }
    if (gravite(j) == 2) ralentir(j);
}
/* 0x415D80 : dernier cœur perdu : éjecté ; une fois retombé, il disparaît (méthode 6) */
static void FASTCALL joueur_en_mort(uint8_t *j) {
    if (gravite(j) == 2) ((Methode)(*(void ***)j)[6])(j);
}

/* =====================================================================
 *  Dessin, dégâts, capture, rebond
 * ===================================================================== */
typedef void (THISCALL *Deplacer)(void *, double);

/* 0x4150E0 : dessin du joueur ; pendant l'invincibilité, une image sur deux n'est pas dessinée (clignotement) */
static void FASTCALL joueur_dessiner(uint8_t *j) {
    if (F(uint8_t, j, 0x78) & 1) return;
    ((Methode)0x00401830)(j);
}

/* 0x415760 : un ennemi touche le joueur. Renvoie 0 si le coup ne compte pas.
   effet = 1 : petit effet visuel au point de contact */
static int THISCALL joueur_degats(uint8_t *j, int avec_effet) {
    if (F(int, j, 0x78) || J_BONUS(j) == 4) return 0;          /* invincible (après un coup, ou bonus) */
    son_pos(j, 4);
    if (coeurs_retirer(F(uint8_t *, j, 0x9C)) == 0) joueur_dernier_coeur(j);
    else joueur_touche(j);
    if (avec_effet) { int y = contact_y(j); effet(j, contact_x(j), y); }
    return 1;
}

/* 0x415380 : le joueur est attrapé (état 8) pendant 5 s ; un objet le suit (variante 0 : au-dessus
   de la tête, variante 1 : sur lui). Renvoie 0 si impossible. */
static int THISCALL joueur_capture(uint8_t *j, uint32_t contacts, int variante) {
    if (F(int, j, 0x78) || F(int, j, 0x74) || J_BONUS(j) == 4 || J_ETAT(j) == 10) return 0;
    F(uint16_t, j, 0x5C) |= (uint16_t)contacts;
    F(int, j, 0x74) = 300;
    J_ETAT(j) = 8;
    J_SOL_VISE(j) = SOL[J_ETAGE(j)];
    F(double, PHYS(j), 0x30) = 6.0;
    PHYS(j)[0x39] = 0xFF;
    if ((F(uint16_t, j, 0x5C) & 3) == 0) {                   /* en l'air : projeté */
        F(double, PHYS(j), 0x28) = 2.0;
        projection_contre_mur(j);
    } else {                                                  /* au sol : à l'opposé de l'ennemi */
        int dx = F(int, j, 0x14) - F(int, F(void *, j, 0x60), 0x14);
        if (dx > -8 && dx < 8) F(double, PHYS(j), 0x28) = 0.0;
        else { F(double, PHYS(j), 0x28) = 2.0; PHYS(j)[0x38] = dx < 0 ? 0xFF : 1; }
    }
    anim_lancer(j, 10);
    { int y = contact_y(j); effet(j, contact_x(j), y); }
    F(int, j, 0xBC) = variante;
    void *son = J_SONS(j);
    uint8_t *o = F(uint8_t *, j, variante ? 0xA4 : 0xA0);
    ((Effet)(*(void ***)o)[5])(o, F(int, j, 0x14), F(int, j, 0x18) - (variante ? 0 : 32), 0);
    F(int, o, 0x1C) = J_HAUTEUR(j) + (variante ? 1 : 0);   /* ordre d'affichage */
    ((Son2)(*(void ***)son)[2])(son, variante ? 0x17 : 8, F(int, j, 0x14));
    return 1;
}

/* 0x4156D0 : rebond (par exemple sur la tête d'un ennemi) */
static void FASTCALL joueur_rebond(uint8_t *j) {
    { int y = contact_y(j); effet(j, contact_x(j), y); }
    uint8_t *ph = PHYS(j);
    if (ph[0x39] == 1) {                                      /* il tombait : il repart vers le haut */
        ph[0x39] = 0xFF;
        ((Deplacer)0x00424400)(ph, F(double, ph, 0x30));
        J_VX(j) = 2.0;
        F(double, PHYS(j), 0x28) = 2.0;
        F(double, PHYS(j), 0x30) = 7.0;
    }
    if ((int8_t)J_ETAT(j) < 8) { son_pos(j, 2); anim_lancer(j, 3); }
}

/* 0x414EF0 : apparition en début de niveau (méthode 7) : le joueur jaillit du bas de l'écran,
   invincible 2 s ; J1 part vers la droite, J2 vers la gauche (champ 0x7C) */
static void FASTCALL joueur_apparaitre(uint8_t *j) {
    ((Methode)0x00401810)(j);                                /* active le sprite */
    J_BONUS(j) = 0; J_BONUS_RESTE(j) = 0; J_DIRECTION(j) = 0;
    J_ETAGE(j) = 3;                                /* étage du bas */
    F(int, j, 0x74) = 0;
    F(int, j, 0x78) = 120;
    J_SOL_VISE(j) = SOL[3];
    J_ETAT(j) = 7; J_PHASE(j) = 2;
    J_VX(j) = 2.0;
    F(double, PHYS(j), 0x28) = 2.0;
    F(double, PHYS(j), 0x30) = 16.0;
    int8_t dir = J_NUMERO(j) ? -1 : 1;
    PHYS(j)[0x38] = (uint8_t)dir;
    F(int, j, 0x30) = dir == -1 ? 0 : 1;
    PHYS(j)[0x39] = 0xFF;
    anim_lancer(j, 3);
}
/* 0x414FA0 : disparition (méthode 8) : fin du bonus, lâche ce qu'il tient, désactive le sprite */
static void FASTCALL joueur_disparaitre(uint8_t *j) {
    if (J_BONUS(j)) bonus_fin(j);
    joueur_lacher(j);
    ((Methode)0x00401820)(j);
}

/* 0x4151B0 : le joueur se tourne vers la gauche (-1) ou la droite (+1) et avance */
static void THISCALL joueur_direction(uint8_t *j, int dir) {
    int8_t d = (int8_t)dir;
    if (F(uint8_t *, j, 0x4C)[8] & 0x20) return;           /* animation qui bloque les déplacements */
    if ((int8_t)PHYS(j)[0x38] != d) J_VX(j) *= -1.0;   /* demi-tour : la vitesse change de signe */
    J_DIRECTION(j) = (uint8_t)d;
    PHYS(j)[0x38] = (uint8_t)d;
    F(int, j, 0x30) = d == -1 ? 0 : 1;                      /* sprite retourné ou non */
    if (J_ETAT(j) == 0) anim_lancer(j, 1);                    /* au repos : animation de marche */
}

/* 0x414FC0 : une image du joueur (méthode 2 de la classe joueur) */
static void FASTCALL joueur_image(uint8_t *j) {
    if (!F(int, j, 0x2C)) return;                           /* inactif */
    void *phys = PHYS(j);
    ((Methode)(*(void ***)phys)[1])(phys);                  /* physique : gravité, collisions */
    if (J_BONUS(j) && --J_BONUS_RESTE(j) == 0) bonus_fin(j);        /* fin du bonus */
    /* NOUVEAU (édition DX, affichage seulement) : le joueur clignote 2 fois moins vite
       pendant son bonus, puis à la vitesse d'origine les 5 dernières secondes (bientôt fini) */
    if (J_BONUS(j) && J_BONUS_RESTE(j) > 300 && (J_BONUS_RESTE(j) & 1))
        scene_pal_anim_retarder(F(void *, j, 0x20), ANIMS_BONUS[(int8_t)J_PERSO(j) * 5 + (int8_t)J_BONUS(j)]);
    switch (J_ETAT(j)) {
    case 0:                                                  /* repos (ou marche si une direction est demandée) */
        F(double, PHYS(j), 0x30) = 0.0;
        if (!J_DIRECTION(j)) { ralentir(j); anim_lancer(j, 0); }
        else joueur_accelerer(j);
        break;
    case 1:  joueur_en_saut(j, 0); break;                    /* petit saut */
    case 2:  joueur_en_saut(j, -1); break;                   /* monte d'un étage */
    case 3:  joueur_en_saut(j, +1); break;                   /* descend d'un étage */
    case 4:  joueur_en_creation(j); break;                   /* CREATE (coloriage) */
    case 5:  joueur_en_lancer(j); break;                     /* ATTACK (lancer) */
    case 6:  joueur_en_attaque_plafond(j); break;            /* attaque au plafond */
    case 7:  joueur_en_arrivee(j); break;                    /* arrivée en début de niveau */
    case 8:  joueur_en_portant(j); break;                    /* porte un objet au-dessus de la tête */
    case 9:  joueur_en_touche(j); break;                     /* touché */
    case 10: joueur_en_mort(j); break;                       /* dernier cœur perdu */
    }
    if (F(int, j, 0x78)) F(int, j, 0x78)--;                 /* invincibilité */
    contraintes(j);
    ((Methode)0x004016F0)(j);                                /* animation : image suivante */
    J_DIRECTION(j) = 0;
    F(uint16_t, j, 0x5C) = 0;
}

/* =====================================================================
 *  Objet joueur (classe 0x42FB08) : construction et destruction
 *    0x7C n° du joueur (0 = J1, 1 = J2)   0xB8 banque de sons
 *    0x94 physique   0x98 zone de contact   0xA0 / 0xA4 / 0xA8 sprites animés liés
 *    0xAC..0xB4 trois objets 0x74 (classe 0x423470)
 * ===================================================================== */
#define VTJ(o) (*(void ***)(o))
#define erreur_joueur(n) jeu_erreur(0x1FA5, n, (const void *)0x004533F8)
typedef void *(THISCALL *Anime)(void *, void *, void *, const void *, uint32_t);
#define TABLES_PERSO ((const void *const *)0x0043D340)     /* animations [personnage] */

/* sprite animé (0x403E20) : NULL si la mémoire manque */
static uint8_t *joueur_anime(void *s, void *img, uint32_t table, uint32_t fugace) {
    uint8_t *m = nouveau(0x6C);
    if (m) ((Anime)0x00403E20)(m, s, img, (const void *)table, fugace);
    return m;
}
/* détruit l'objet d'un champ s'il existe (méthode n° 0 avec 1 = libérer) */
static void joueur_liberer_champ(uint8_t *j, int off) {
    void *o = F(void *, j, off);
    if (o) { ((AnimSet)VTJ(o)[0])(o, 1); F(void *, j, off) = NULL; }
}

/* 0x414A50 : constructeur */
static uint8_t *THISCALL joueur_construire(uint8_t *j, void *s, uint8_t *banque, int8_t perso, void *sons, int numero) {
    ((void *(THISCALL *)(void *, void *, void *, const void *, void *))0x004017B0)
        (j, s, F(void *, banque, 4 + 4 * perso), TABLES_PERSO[perso], F(void *, banque, 0x204 + 4 * perso));
    F(uint32_t, j, 0x80) = 0;
    F(uint32_t, j, 0x88) = 0;
    J_PERSO(j) = (uint8_t)perso;
    J_BONUS(j) = J_ETAT(j) = J_DIRECTION(j) = J_PHASE(j) = J_VITESSE_NIV(j) = 0;
    J_ETAGE(j) = 3;                                   /* étage du bas */
    F(uint32_t, j, 0x70) = F(uint32_t, j, 0x74) = F(uint32_t, j, 0x78) = 0;
    J_NUMERO(j) = numero;
    F(uint32_t, j, 0x84) = 0;
    for (int off = 0x8C; off <= 0xA8; off += 4) F(uint32_t, j, off) = 0;
    J_SONS(j) = sons;
    F(uint32_t, j, 0xBC) = 0;
    VTJ(j) = (void **)0x0042FB08;

    uint8_t *m = joueur_anime(s, F(void *, banque, 0x4C), 0x00437658, 0);
    F(void *, j, 0xA0) = m;
    if (!m) erreur_joueur(1); else F(uint32_t, m, 0x10) = 0;

    m = joueur_anime(s, F(void *, banque, 0x54), 0x004378E8, 1);
    F(void *, j, 0xA8) = m;
    if (!m) erreur_joueur(2);
    else {
        ((AnimSet)VTJ(m)[1])(m, 3);
        F(int, F(uint8_t *, j, 0xA8), 0x1C) = 10;
        F(uint32_t, F(uint8_t *, j, 0xA8), 0x10) = 0;
    }

    for (int i = 0; i < 3; i++) {
        m = nouveau(0x74);
        if (m) ((void *(THISCALL *)(void *, void *, void *, int))0x00423470)(m, s, banque, perso);
        F(void *, j, 0xAC + 4 * i) = m;
        if (!m) erreur_joueur(3);
    }

    m = nouveau(0x40);                                              /* physique */
    if (m) ((void (THISCALL *)(void *, void *))0x00424370)(m, j);
    F(void *, j, 0x94) = m;
    if (!m) erreur_joueur(4); else F(void *, j, 0x28) = m;

    m = nouveau(0xC);                                               /* zone de contact */
    if (m) ((void (THISCALL *)(void *, void *, void *))0x00423DC0)(m, j, F(void *, j, 0x94));
    F(void *, j, 0x98) = m;
    if (!m) erreur_joueur(5);

    J_HAUTEUR(j) = J_ETAGE(j) * 100 + 20;
    anim_lancer(j, 0);
    return j;
}

/* 0x414D60 : destructeur */
static void FASTCALL joueur_detruire(uint8_t *j) {
    VTJ(j) = (void **)0x0042FB08;
    for (int i = 0; i < 3; i++) joueur_liberer_champ(j, 0xAC + 4 * i);
    joueur_liberer_champ(j, 0xA8);
    joueur_liberer_champ(j, 0xA0);
    joueur_liberer_champ(j, 0xA4);
    F(void *, j, 0x28) = NULL;
    joueur_liberer_champ(j, 0x98);
    joueur_liberer_champ(j, 0x94);
    ((Methode)0x00401800)(j);
}
/* 0x414D40 */
static uint8_t *THISCALL joueur_supprimer(uint8_t *j, uint32_t f) {
    joueur_detruire(j);
    if (f & 1) liberer(j);
    return j;
}
/* 0x414E40 : crée le sprite animé 0xA4 (banque d'images de la scène en argument) */
static void THISCALL joueur_creer_sprite(uint8_t *j, uint8_t *banque) {
    uint8_t *m = joueur_anime(F(void *, j, 0x20), F(void *, banque, 0x50), 0x004376F8, 0);
    F(void *, j, 0xA4) = m;
    if (!m) erreur_joueur(6); else F(uint32_t, m, 0x10) = 0;
}

void joueurs_actions_install(void (*hook)(uint32_t, void *)) {
    hook(0x00414A50, (void *)joueur_construire);
    hook(0x00414D40, (void *)joueur_supprimer);
    hook(0x00414D60, (void *)joueur_detruire);
    hook(0x00414E40, (void *)joueur_creer_sprite);
    hook(0x00415210, (void *)joueur_saut);
    hook(0x00415260, (void *)joueur_saut2);
    hook(0x004152B0, (void *)joueur_saut3);
    hook(0x00415300, (void *)joueur_creer);
    hook(0x00415320, (void *)joueur_attaquer);
    hook(0x004160B0, (void *)joueur_lacher);
    hook(0x00415530, (void *)joueur_touche);
    hook(0x00415640, (void *)joueur_dernier_coeur);
    hook(0x00412100, (void *)coeurs_retirer);
    hook(0x004151B0, (void *)joueur_direction);
    hook(0x00414FC0, (void *)joueur_image);
    hook(0x004157D0, (void *)joueur_accelerer);
    hook(0x00415830, (void *)joueur_petit_saut_image);
    hook(0x004158B0, (void *)joueur_monter_image);
    hook(0x00415970, (void *)joueur_descendre_image);
    hook(0x00415A30, (void *)joueur_en_creation);
    hook(0x00415DA0, (void *)gravite);
    hook(0x00415E60, (void *)elan_fini);
    hook(0x00415EB0, (void *)reception_finie);
    hook(0x00416010, (void *)ralentir);
    hook(0x00416070, (void *)arret);
    hook(0x00415EC0, (void *)contraintes);
    hook(0x00415F40, (void *)contact_x);
    hook(0x00415F90, (void *)contact_y);
    hook(0x00415FE0, (void *)effet);
    hook(0x00415100, (void *)bonus_debut);
    hook(0x00415140, (void *)bonus_fin);
    hook(0x00415A50, (void *)joueur_en_lancer);
    hook(0x00415AF0, (void *)joueur_en_attaque_plafond);
    hook(0x00415BF0, (void *)joueur_en_arrivee);
    hook(0x00415C60, (void *)joueur_en_portant);
    hook(0x00415D50, (void *)joueur_en_touche);
    hook(0x00415D80, (void *)joueur_en_mort);
    hook(0x004150E0, (void *)joueur_dessiner);
    hook(0x00415760, (void *)joueur_degats);
    hook(0x00415380, (void *)joueur_capture);
    hook(0x004156D0, (void *)joueur_rebond);
    hook(0x00414EF0, (void *)joueur_apparaitre);
    hook(0x00414FA0, (void *)joueur_disparaitre);
    bp_log("Joueurs : 43 fonctions remplacées");
}
