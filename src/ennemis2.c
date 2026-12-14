/* =====================================================================
 *  Ennemis de la 2e famille (classe de base 0x42F320) - réécriture
 * =====================================================================
 *  Ces ennemis ont plus de points de vie que les ouvriers, clignotent quand ils sont
 *  touchés (animation de palette) et ont chacun une variante de couleur (0x6A).
 *  Ce fichier contient :
 *    - le code commun de la famille (classe 0x42F320) ;
 *    - la sous-classe 0x42F380 (le conducteur) et son véhicule (classe 0x42F298) ;
 *    - la sous-classe 0x42F3C8 (le costaud qui fonce, saute sur le joueur et frappe le sol).
 *
 *  États (0x68) : 0 attente, 1 action propre (phase 0x69), 2 touché, 3 vaincu
 *  Champs :
 *    0x6A variante (couleur, tables)   0x6C vie        0x6E etage (0 = haut)
 *    0x74 minuteur    0x78 clignotement après un coup (-1 = vaincu)
 *    0x7C en_l_air    0x80 sol_vise    0x84 / 0x88 joueurs
 *    0x8C physique    0x90 collisions  0x94 effet     0x98 sons
 *    0x9C joueur visé 0xA0 son étage   0xA2 sens vers lui   0xA4 distance
 *  Méthodes : 6 désactiver, 7 apparaître, 8 disparaître, 11 subir des dégâts,
 *             12..15 états 0..3, 16 contacts, 17 après mise à jour
 */
#include "jeu.h"


typedef void (THISCALL *Son2)(void *, uint32_t, int);
typedef void (THISCALL *Lancer3)(void *, int, int, uint32_t);
typedef int  (THISCALL *Collision)(void *, void *);

#define anim_lancer(o, n) jeu_anim_lancer(o, n)
#define collision(c, o)   ((Collision)0x00423F30)(c, o)
#define detruire_projectile(p) jeu_projectile_toucher(p)
#define rebond_joueur(j)  jeu_joueur_rebond(j)
#define blesser_joueur(j) jeu_joueur_degats(j, 0)
static uint32_t tirage(void) { uint32_t r = (uint32_t)hasard(); return r + bp_temps(); }

/* tables du jeu */
#define SOL(var, etage)     (((const int *)0x00456D58)[(etage) + (var) * 4])   /* sol de chaque étage */
#define PALETTE_COUP        ((void *const *)0x00455AD0)                        /* [variante] clignotement */
#define ECRAN_MIN           (*(const int *)0x00453418)
#define ECRAN_MAX           (*(const int *)0x0045341C)

/* champs */
#define X(e)        F(int, e, 0x14)
#define Y(e)        F(int, e, 0x18)
#define FINI(e)     F(int, e, 0x38)
#define ETAPE(e)    F(uint16_t, F(uint8_t *, e, 0x4C), 8)     /* marqueur de l'étape d'animation */
#define CONTACTS(e) F(uint16_t, e, 0x5C)
#define SCENE(e)    F(uint8_t *, e, 0x20)
#define ETAT(e)     ((e)[0x68])
#define PHASE(e)    ((e)[0x69])
#define VAR(e)      ((int8_t)(e)[0x6A])
#define VIE(e)      F(uint16_t, e, 0x6C)
#define ETAGE(e)    F(uint16_t, e, 0x6E)
#define MINUTEUR(e) F(int, e, 0x74)
#define CLIGNO(e)   F(uint32_t, e, 0x78)
#define EN_L_AIR(e) F(int, e, 0x7C)
#define SOL_VISE(e) F(int, e, 0x80)
#define JOUEUR(e, n) F(uint8_t *, e, 0x84 + 4 * (n))
#define PH(e)       F(uint8_t *, e, 0x8C)
#define SONS(e)     F(void *, e, 0x98)
#define VX(p)       F(double, p, 0x28)
#define VY(p)       F(double, p, 0x30)
#define DIR(p)      F(int8_t, p, 0x38)
#define DIRV(p)     F(int8_t, p, 0x39)

static void son(void *o, int n, int x) { void *s = o; ((Son2)VT(s)[1])(s, n, x); }
static void placer_x(uint8_t *ph, double x) { F(double, ph, 0x10) = x; F(int, F(void *, ph, 8), 0x14) = (int)x; }
static void placer_y(uint8_t *ph, double y) { F(double, ph, 0x18) = y; F(int, F(void *, ph, 8), 0x18) = (int)y; }
static void ordre(uint8_t *e) { F(int, e, 0x1C) = ETAGE(e) * 100 + 10; }
static void retourner(uint8_t *e) { F(int, e, 0x30) = DIR(PH(e)) == -1 ? 0 : 1; }
static void bouger(uint8_t *ph) { ((M0)VT(ph)[1])(ph); }
static void tremblement(uint8_t *e, int duree) { ((M2)0x00402920)(SCENE(e), duree, 2); }
static int etage_joueur(uint8_t *j) {
    return F(int16_t, F(uint8_t *, j, 0x4C), 8) == 2 ? J_ETAGE(j) - 1 : J_ETAGE(j);
}
static void clignoter(uint8_t *e)  { jeu_pal_anim_ajouter(SCENE(e), (uint32_t)PALETTE_COUP[VAR(e)]); }
static void fin_clignote(uint8_t *e) { jeu_pal_anim_retirer(SCENE(e), (uint32_t)PALETTE_COUP[VAR(e)], 1); }

/* =====================================================================
 *  Code commun (classe 0x42F320)
 * ===================================================================== */

/* 0x409F10 / 0x409F50 : point de contact (pour l'effet visuel) */
static int __fastcall contact_x(uint8_t *e) {
    uint16_t c = CONTACTS(e); const int *r = F(const int *, e, 0x58);
    if (c & 0x10) return X(e) + r[0];
    if (c & 0x20) return X(e) + r[2];
    return X(e) - ((X(e) - X(F(void *, e, 0x60))) >> 1);
}
static int __fastcall contact_y(uint8_t *e) {
    uint16_t c = CONTACTS(e); const int *r = F(const int *, e, 0x58);
    if (c & 1) return Y(e) + r[1];
    if (c & 2) return Y(e) + r[3];
    return Y(e) - ((Y(e) - Y(F(void *, e, 0x60))) >> 1);
}
/* 0x409EE0 : effet visuel en x, y (s'il n'est pas déjà affiché) */
static void THISCALL effet(uint8_t *e, int x, int y) {
    void *o = F(void *, e, 0x94);
    if (!F(int, o, 0x2C)) ((void (THISCALL *)(void *, int, int, int))VT(o)[5])(o, x, y, 0);
}
static void effet_contact(uint8_t *e) { int y = contact_y(e); effet(e, contact_x(e), y); }

/* 0x409C00 : retient le joueur n (étage, sens, distance) */
static void THISCALL viser(uint8_t *e, int n) {
    uint8_t *j = JOUEUR(e, n);
    F(int, e, 0x9C) = n;
    F(uint16_t, e, 0xA0) = (uint16_t)etage_joueur(j);
    int dx = X(j) - X(e);
    F(int, e, 0xA4) = dx < 0 ? -dx : dx;
    F(int8_t, e, 0xA2) = dx < 0 ? -1 : 1;
}
/* 0x409AB0 : choisit le joueur à viser (ignore un joueur absent ou touché).
 * Priorité à l'étage le plus proche ; à égalité, le plus éloigné horizontalement (comme l'original). */
static int __fastcall choisir_joueur(uint8_t *e) {
    if (!JOUEUR(e, 1)) {
        if (!F(int, JOUEUR(e, 0), 0x2C)) return 0;
        viser(e, 0);
        return 1;
    }
    uint16_t et[2]; int dist[2];
    for (int n = 0; n < 2; n++) {
        uint8_t *j = JOUEUR(e, n);
        if (!F(int, j, 0x2C) || J_ETAT(j) == 9) { et[n] = 0xFFFF; dist[n] = 0; continue; }
        et[n] = (uint16_t)etage_joueur(j);
        int dx = X(j) - X(e);
        dist[n] = dx < 0 ? -dx : dx;
    }
    if ((et[0] & et[1]) & 0x1000) return 0;
    int d0 = et[0] - ETAGE(e), d1 = et[1] - ETAGE(e);
    if (d0 < 0) d0 = -d0;
    if (d1 < 0) d1 = -d1;
    if (d0 == d1) viser(e, dist[0] <= dist[1]);
    else          viser(e, d0 >= d1);
    return 1;
}

/* 0x4099C0 : gravité. Renvoie 1 au sommet du saut, 2 au sol, 0 sinon */
static int16_t __fastcall gravite(uint8_t *e) {
    if (!EN_L_AIR(e)) return 2;
    bouger(PH(e));
    uint8_t *ph = PH(e);
    if (DIRV(ph) == -1) {                                       /* monte */
        if (VY(ph) <= 0.0) { DIRV(ph) = 1; return 1; }
        VY(ph) -= 0.8;
        if (VY(ph) < 0.0) VY(ph) = 0.0;
        return 0;
    }
    if (Y(e) < SOL_VISE(e)) { VY(ph) -= -0.8; return 0; }       /* tombe */
    placer_y(ph, SOL_VISE(e));                                  /* posé */
    VX(PH(e)) = 0.0;
    VY(PH(e)) = 0.0;
    EN_L_AIR(e) = 0;
    ordre(e);
    return 2;
}

/* 0x409780 : subit des dégâts (méthode 11). 0 = impossible (encore en train de clignoter) */
static int THISCALL subir(uint8_t *e, uint32_t degats) {
    if (CLIGNO(e)) return 0;
    clignoter(e);
    uint8_t *ph = PH(e);
    VY(ph) = 6.0;
    DIRV(ph) = -1;
    if (CONTACTS(e) & 3) {                                      /* au sol : recule à l'opposé du coup */
        int dx = X(e) - X(F(void *, e, 0x60));
        if ((dx < 0 ? -dx : dx) < 8) VX(PH(e)) = 0.0;
        else { VX(PH(e)) = 2.0; DIR(PH(e)) = dx < 0 ? -1 : 1; }
    } else {                                                    /* en l'air */
        VX(PH(e)) = 2.0;
        uint16_t c = CONTACTS(e);
        if (((c & 0x10) && DIR(PH(e)) == -1) || ((c & 0x20) && DIR(PH(e)) == 1)) DIR(PH(e)) = -DIR(PH(e));
    }
    uint16_t d = (uint16_t)degats;
    VIE(e) = VIE(e) < d ? 0 : VIE(e) - d;
    if (VIE(e)) {
        CLIGNO(e) = 120;
        SOL_VISE(e) = SOL(VAR(e), ETAGE(e));
        ETAT(e) = 2;
    } else {                                                    /* vaincu : tombe hors de l'écran */
        SOL_VISE(e) = 0x200;
        CLIGNO(e) = 0xFFFFFFFF;
        ETAT(e) = 3;
    }
    anim_lancer(e, 1);
    son(SONS(e), 4, X(e));
    EN_L_AIR(e) = 1;
    return 1;
}

/* 0x4098E0 : état 0 : attend la fin du minuteur, puis passe à son action */
static void __fastcall etat_attente(uint8_t *e) {
    int t = --MINUTEUR(e);
    if (t != 0 && t >= 0) return;
    anim_lancer(e, 0);
    ETAT(e) = 1;
    PHASE(e) = 0;
    retourner(e);
}
/* 0x409930 : état 2 : touché ; une fois posé et presque fini de clignoter, reprend */
static void __fastcall etat_touche(uint8_t *e) {
    if (gravite(e) != 2 || CLIGNO(e) > 60) return;
    DIR(PH(e)) = F(int, e, 0x30) == 1 ? 1 : -1;
    anim_lancer(e, 0);
    ETAT(e) = 1;
    PHASE(e) = 0;
}
/* 0x409990 : état 3 : vaincu ; disparaît une fois tombé */
static void __fastcall etat_vaincu(uint8_t *e) {
    if (gravite(e) != 2) return;
    fin_clignote(e);
    ((M0)VT(e)[6])(e);
}

/* 0x409C70 : contacts avec les joueurs et leurs projectiles */
static void __fastcall contacts(uint8_t *e) {
    if (ETAT(e) == 3) return;
    void *coll = F(void *, e, 0x90);
    for (int p = 0; p < 2; p++) {
        uint8_t *j = JOUEUR(e, p);
        if (!j) continue;
        for (int i = 0; i < 3; i++) {                           /* projectiles du joueur */
            uint8_t *pr = F(uint8_t *, j, 0xAC + 4 * i);
            if (!F(int, pr, 0x2C) || !collision(coll, pr)) continue;
            if (((M1i)VT(e)[11])(e, pr[0x71] ? 3 : 1)) {        /* projectile renforcé : 3 points */
                effet_contact(e);
                DIR(PH(e)) = DIR(F(uint8_t *, pr, 0x68));
            }
            detruire_projectile(pr);
            CONTACTS(e) = 0;
            return;
        }
        if (!F(int, j, 0x2C) || J_ETAT(j) == 9) continue;
        uint16_t ej = (uint16_t)etage_joueur(j);
        if (ej == ETAGE(e)) {                                   /* même étage */
            if (!collision(coll, j)) continue;
            if (J_BONUS(j) == 4) {                                 /* joueur invincible */
                if (((M1i)VT(e)[11])(e, 1)) effet_contact(e);
            } else if (J_PHASE(j) && (CONTACTS(e) & 1)) {          /* le joueur lui saute dessus */
                rebond_joueur(j);
                ((M1i)VT(e)[11])(e, 1);
            } else blesser_joueur(j);
        } else if ((F(uint8_t *, j, 0x4C)[9] & 0x20) && ej == ETAGE(e) + 1) {
            if (collision(coll, j) && (CONTACTS(e) & 2)) ((M1i)VT(e)[11])(e, 1);   /* attaque au plafond */
        }
    }
}

/* 0x409E60 : après la mise à jour (méthode 17) : l'écran boucle, et au sol on colle au plancher */
static void __fastcall apres(uint8_t *e) {
    uint8_t *ph = PH(e);
    if (!ph) return;
    if (X(e) < ECRAN_MIN) placer_x(ph, ECRAN_MAX);
    else if (X(e) > ECRAN_MAX) placer_x(ph, ECRAN_MIN);
    if (!EN_L_AIR(e)) placer_y(PH(e), SOL(VAR(e), ETAGE(e)));
}

/* 0x4096F0 : une image (méthode 2) */
static void __fastcall ennemi_image(uint8_t *e) {
    if (!F(int, e, 0x2C)) return;
    if (CLIGNO(e) && --CLIGNO(e) == 0) fin_clignote(e);
    void **vt = VT(e);
    ((M0)vt[16])(e);
    if (ETAT(e) <= 3) ((M0)vt[12 + ETAT(e)])(e);
    ((M0)vt[17])(e);
    jeu_anim_avancer(e);                                        /* animation */
    CONTACTS(e) = 0;
}

/* 0x4095A0 : apparition (méthode 7) : crée sa physique et sa zone de collision */
static void __fastcall apparaitre(uint8_t *e) {
    jeu_double_prendre(e);
    void *m = nouveau(0x40);
    void *ph = m ? (jeu_vitesse_construire(m, (uint32_t)e), m) : NULL;
    F(void *, e, 0x8C) = ph;
    F(void *, e, 0x28) = ph;
    m = nouveau(0xC);
    F(void *, e, 0x90) = m ? (jeu_zone_construire(m, (uint32_t)e, (uint32_t)ph), m) : NULL;
    ETAGE(e) = F(uint16_t, e, 0x5E) & 0xF;
    ordre(e);
    anim_lancer(e, 0);
    ETAT(e) = 0;
    PHASE(e) = 0;
    MINUTEUR(e) = 90;
    CLIGNO(e) = 0;
    F(int, e, 0x30) = DIR(PH(e)) == -1 ? 0 : 1;
}
/* 0x4096B0 : disparition (méthode 8) : libère la physique et la zone de collision */
static void __fastcall disparaitre(uint8_t *e) {
    F(void *, e, 0x28) = NULL;
    void *o = F(void *, e, 0x90);
    if (o) { ((M1)VT(o)[0])(o, 1); F(void *, e, 0x90) = NULL; }
    o = F(void *, e, 0x8C);
    if (o) { ((M1)VT(o)[0])(o, 1); F(void *, e, 0x8C) = NULL; }
}

/* =====================================================================
 *  Le véhicule (classe 0x42F298) : roule sur son étage, fait le tour de l'écran,
 *  dépose sa cargaison au centre, change d'étage. Son conducteur (0x70) est un
 *  ennemi de la classe 0x42F380.
 *  Champs : 0x68 physique, 0x6C collisions, 0x70 conducteur, 0x74.. 4 fumées,
 *           0x84 cargaison, 0x88 sons, 0x90 cargaison déposée, 0x94 minuteur,
 *           0x98 compteur d'images, 0x9C hauteur visée, 0xA0 tours d'écran,
 *           0xA4 étage, 0xA6 état, 0xA7 phase, 0xA8 vulnérable (conducteur à bord),
 *           0xA9 sens des changements d'étage (1 = monter)
 * ===================================================================== */
#define VEH_VULNERABLE(o)    F(uint8_t, o, 0xA8)   /* vulnérable (conducteur à bord) */
#define VEH_SENS_ETAGE(o)    F(uint8_t, o, 0xA9)   /* sens des changements d'étage (1 = monter) */
#define V_PH(v)    F(uint8_t *, v, 0x68)
#define V_COND(v)  F(uint8_t *, v, 0x70)
#define V_CARGO(v) F(uint8_t *, v, 0x84)
#define V_ETAGE(v) F(uint16_t, v, 0xA4)
#define V_ETAT(v)  ((v)[0xA6])
#define V_PHASE(v) ((v)[0xA7])
#define V_HAUT(v)  F(int, v, 0x9C)
#define DECALAGE_FUMEE ((const int *)0x00456D18)                /* [étape*2] dx, dy */

static void v_ordre(uint8_t *v) { F(int, v, 0x1C) = V_ETAGE(v) * 100 + 9; }
static void v_retourner_tout(uint8_t *v) {                      /* le conducteur suit le sens du véhicule */
    F(int, v, 0x30) = DIR(V_PH(v)) == -1 ? 0 : 1;
    uint8_t *c = V_COND(v);
    DIR(PH(c)) = DIR(V_PH(v));
    F(int, c, 0x30) = DIR(PH(c)) == -1 ? 0 : 1;
}

/* 0x408410 : apparition (méthode 7) */
static void __fastcall v_apparaitre(uint8_t *v) {
    jeu_double_prendre(v);
    VX(V_PH(v)) = 0.0;
    VY(V_PH(v)) = 0.0;
    DIR(V_PH(v)) = -1;
    v_retourner_tout(v);
    v_ordre(v);
    anim_lancer(v, 9);
    V_ETAT(v) = 6;                                              /* immobile, attend son conducteur */
}
/* 0x4084A0 : (re)démarre : roule à vitesse 6 */
static void __fastcall v_rouler(uint8_t *v) {
    VX(V_PH(v)) = 6.0;
    anim_lancer(v, 0);
    V_ETAT(v) = 0;
}
/* 0x4084D0 : s'arrête au centre et dépose sa cargaison */
static void __fastcall v_deposer(uint8_t *v) {
    anim_lancer(v, 4);
    son(F(void *, v, 0x88), 0xE, X(v));
    V_ETAT(v) = 2;
    V_PHASE(v) = 0;
    uint8_t *c = V_CARGO(v);
    int gauche = DIR(V_PH(v)) == -1;
    ((Lancer3)VT(c)[5])(c, gauche ? X(v) : X(v) + 0x18, Y(v) + 0x10, 0);
    c = V_CARGO(v);
    F(uint16_t, c, 0x66) = gauche ? 0 : 1;
    anim_lancer(c, gauche ? 0 : 1);
    F(int, V_CARGO(v), 0x1C) = F(int, v, 0x1C) + 1;
}
/* 0x408570 / 0x4085A0 : saute vers l'étage du dessus / du dessous */
static void v_sauter(uint8_t *v, int etat) {
    anim_lancer(v, 6);
    son(F(void *, v, 0x88), 0xF, X(v));
    V_ETAT(v) = (uint8_t)etat;
    V_PHASE(v) = 0;
}
static void __fastcall v_monter(uint8_t *v)    { v_sauter(v, 3); }
static void __fastcall v_descendre(uint8_t *v) { v_sauter(v, 4); }
/* 0x4085D0 : détruit (le conducteur est vaincu) */
static void __fastcall v_detruit(uint8_t *v) {
    ((M0)VT(V_CARGO(v))[6])(V_CARGO(v));
    anim_lancer(v, 6);
    son(F(void *, v, 0x88), 0xF, X(v));
    V_ETAT(v) = 5;
    V_PHASE(v) = 0;
}

/* 0x4086A0 : état 0 : roule ; au centre de l'écran, dépose (tous les 3 tours) ou change d'étage */
static void __fastcall v_etat_rouler(uint8_t *v) {
    if (!VEH_VULNERABLE(v) || X(v) <= 0x128 || X(v) >= 0x158) return;
    if (F(int, v, 0xA0) >= 3) { v_deposer(v); F(int, v, 0xA0) = 0; return; }
    if (!F(int, v, 0x90)) return;
    F(int, v, 0x90) = 0;
    if (VEH_SENS_ETAGE(v)) v_monter(v); else v_descendre(v);
}
/* 0x408710 : état 1 : pause (3 secondes) */
static void __fastcall v_etat_pause(uint8_t *v) {
    switch (V_PHASE(v)) {
    case 0: if (FINI(v)) { F(int, v, 0x94) = 180; anim_lancer(v, 2); V_PHASE(v) = 1; } break;
    case 1: if (--F(int, v, 0x94) == 0) { anim_lancer(v, 3); V_PHASE(v) = 2; } break;
    case 2: if (FINI(v)) v_rouler(v); break;
    }
}
/* 0x408780 : état 2 : freine, pousse la cargaison, fait demi-tour et repart */
static void __fastcall v_etat_deposer(uint8_t *v) {
    switch (V_PHASE(v)) {
    case 0: {
        uint8_t *ph = V_PH(v);
        VX(ph) -= 0.07;
        if (VX(ph) < 0.0) VX(ph) = 0.0;
        uint8_t *c = V_CARGO(v);                                /* la cargaison reste devant */
        int x = DIR(V_PH(v)) == -1 ? X(v) : X(v) + 0x18;
        uint8_t *cph = F(uint8_t *, c, 0x28);
        if (cph) placer_x(cph, x); else X(c) = x;
        if (VX(V_PH(v)) == 0.0) {                               /* arrêté : demi-tour */
            DIR(V_PH(v)) = -DIR(V_PH(v));
            v_retourner_tout(v);
            anim_lancer(v, 5);
            V_PHASE(v) = 1;
            ((M0)VT(V_CARGO(v))[6])(V_CARGO(v));
        }
        break;
    }
    case 1:
        VX(V_PH(v)) -= -0.07;
        if (FINI(v)) { anim_lancer(v, 2); V_PHASE(v) = 2; }
        break;
    case 2:
        if (FINI(v)) { v_rouler(v); F(int, v, 0x90) = 1; }
        break;
    }
}
/* montée du saut (phase 1) : au sommet, renvoie 1 */
static int v_monte(uint8_t *v) {
    uint8_t *ph = V_PH(v);
    if (VY(ph) <= 0.0) { DIRV(ph) = 1; return 1; }
    VY(ph) -= 0.8;
    if (VY(ph) < 0.0) VY(ph) = 0.0;
    return 0;
}
/* chute (phase 2) : renvoie 1 une fois posé à la hauteur visée */
static int v_tombe(uint8_t *v) {
    if (Y(v) < V_HAUT(v)) { VY(V_PH(v)) -= -0.8; return 0; }
    placer_y(V_PH(v), V_HAUT(v));
    VY(V_PH(v)) = 0.0;
    return 1;
}
/* 0x4088F0 : état 3 : saute à l'étage du dessus (avec son conducteur) */
static void __fastcall v_etat_monter(uint8_t *v) {
    uint8_t *c = V_COND(v);
    switch (V_PHASE(v)) {
    case 0:
        if (!FINI(v)) return;
        VY(V_PH(v)) = 14.0;
        DIRV(V_PH(v)) = -1;
        V_HAUT(v) = SOL(VAR(c), V_ETAGE(v) - 1);
        anim_lancer(v, 7);
        V_PHASE(v) = 1;
        return;
    case 1:
        if (!v_monte(v)) return;
        V_ETAGE(v)--;
        ETAGE(c) = V_ETAGE(v);
        F(int, c, 0x1C) = V_ETAGE(v) * 100 + 10;
        V_PHASE(v) = 2;
        v_ordre(v);
        return;
    case 2:
        if (!v_tombe(v)) return;
        F(int, c, 0x1C) = V_ETAGE(v) * 100 + 10;
        v_ordre(v);
        anim_lancer(v, 8);
        V_PHASE(v) = 3;
        return;
    case 3:
        if (!FINI(v)) return;
        if (V_ETAGE(v) == 0) VEH_SENS_ETAGE(v) = 0;                       /* tout en haut : redescendra */
        v_rouler(v);
        return;
    }
}
/* 0x408AC0 : état 4 : descend à l'étage du dessous */
static void __fastcall v_etat_descendre(uint8_t *v) {
    uint8_t *c = V_COND(v);
    switch (V_PHASE(v)) {
    case 0:
        if (!FINI(v)) return;
        VY(V_PH(v)) = 3.0;
        DIRV(V_PH(v)) = -1;
        V_ETAGE(v)++;
        V_HAUT(v) = SOL(VAR(c), V_ETAGE(v));
        v_ordre(v);
        ETAGE(c) = V_ETAGE(v);
        F(int, c, 0x1C) = V_ETAGE(v) * 100 + 10;
        anim_lancer(v, 7);
        V_PHASE(v) = 1;
        return;
    case 1:
        if (v_monte(v)) V_PHASE(v) = 2;
        return;
    case 2:
        if (!v_tombe(v)) return;
        anim_lancer(v, 8);
        V_PHASE(v) = 3;
        return;
    case 3:
        if (!FINI(v)) return;
        if (V_ETAGE(v) == 3) VEH_SENS_ETAGE(v) = 1;                       /* tout en bas : remontera */
        v_rouler(v);
        return;
    }
}
/* 0x408C50 : état 5 : détruit : petit bond puis tombe hors de l'écran */
static void __fastcall v_etat_detruit(uint8_t *v) {
    switch (V_PHASE(v)) {
    case 0:
        if (!FINI(v)) return;
        VY(V_PH(v)) = 3.0;
        DIRV(V_PH(v)) = -1;
        V_HAUT(v) = 0x200;
        F(int, v, 0x1C) = 0x199;
        anim_lancer(v, 7);
        V_PHASE(v) = 1;
        return;
    case 1:
        if (v_monte(v)) V_PHASE(v) = 2;
        return;
    case 2:
        if (Y(v) >= V_HAUT(v)) ((M0)VT(v)[6])(v);
        else VY(V_PH(v)) -= -0.8;
        return;
    }
}

/* 0x408D10 : contacts avec les joueurs : les projectiles s'y écrasent (et blessent le
 * conducteur s'il est à bord) ; le véhicule blesse le joueur, sauf s'il lui saute dessus */
static void __fastcall v_contacts(uint8_t *v) {
    if (V_ETAT(v) == 5) return;
    void *coll = F(void *, v, 0x6C);
    for (int p = 0; p < 2; p++) {
        uint8_t *c = V_COND(v);
        if (!JOUEUR(c, p)) continue;
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, JOUEUR(V_COND(v), p), 0xAC + 4 * i);
            if (!F(int, pr, 0x2C) || !collision(coll, pr)) continue;
            detruire_projectile(F(uint8_t *, JOUEUR(V_COND(v), p), 0xAC + 4 * i));
            if (VEH_VULNERABLE(v)) ((M1i)VT(V_COND(v))[11])(V_COND(v), 1);
        }
        uint8_t *j = JOUEUR(V_COND(v), p);
        if (!F(int, j, 0x2C) || J_ETAT(j) == 9) continue;
        if (J_BONUS(j) != 4 && (uint16_t)etage_joueur(j) == V_ETAGE(v) && collision(coll, j)) {
            if (CONTACTS(v) & 1) rebond_joueur(JOUEUR(V_COND(v), p));
            else blesser_joueur(JOUEUR(V_COND(v), p));
            continue;
        }
        j = JOUEUR(V_COND(v), p);
        if ((F(uint8_t *, j, 0x4C)[9] & 0x20) && (uint16_t)etage_joueur(j) == V_ETAGE(v) + 1
            && collision(coll, j) && (CONTACTS(v) & 2))
            ((M1i)VT(V_COND(v))[11])(V_COND(v), 1);
    }
}
/* 0x408E80 : l'écran boucle ; compte les tours */
static void __fastcall v_bords(uint8_t *v) {
    uint8_t *ph = V_PH(v);
    if (!ph) return;
    if (X(v) < ECRAN_MIN) { placer_x(ph, ECRAN_MAX); F(int, v, 0xA0)++; }
    else if (X(v) > ECRAN_MAX) { placer_x(ph, ECRAN_MIN); F(int, v, 0xA0)++; }
}
/* 0x408EF0 : fumée d'échappement toutes les 4 images (selon l'étape d'animation) */
static void __fastcall v_fumee(uint8_t *v) {
    uint8_t *etape = F(uint8_t *, v, 0x4C);
    if (etape[9] & 0x10) return;
    if (++F(int, v, 0x98) & 3) return;
    for (int i = 0; i < 4; i++) {
        uint8_t *f = F(uint8_t *, v, 0x74 + 4 * i);
        if (F(int, f, 0x2C)) continue;
        const int *d = DECALAGE_FUMEE + etape[9] * 2;
        int x = DIR(V_PH(v)) == -1 ? X(v) + d[0] : X(v) - d[0];
        ((Lancer3)VT(f)[5])(f, x, Y(v) + d[1], 1);
        return;
    }
}
/* 0x408610 : une image du véhicule */
static void __fastcall v_image(uint8_t *v) {
    if (!F(int, v, 0x2C)) return;
    bouger(V_PH(v));
    v_contacts(v);
    switch (V_ETAT(v)) {
    case 0: v_etat_rouler(v); break;
    case 1: v_etat_pause(v); break;
    case 2: v_etat_deposer(v); break;
    case 3: v_etat_monter(v); break;
    case 4: v_etat_descendre(v); break;
    case 5: v_etat_detruit(v); break;
    }
    v_bords(v);
    jeu_anim_avancer(v);
    v_fumee(v);
}

/* =====================================================================
 *  Le conducteur (classe 0x42F380) : 0xA8 = son véhicule
 * ===================================================================== */
#define VEHICULE(e) F(uint8_t *, e, 0xA8)
#define ANIM_CONDUITE  ((const uint16_t *)0x00456DE0)           /* [étape du véhicule] */
#define POSE_CONDUITE  ((const int *)0x00456DF8)                /* [étape*2] dx, dy */

/* 0x40A2F0 : suit le véhicule (position et animation selon l'étape du véhicule) */
static void __fastcall c_suivre(uint8_t *e) {
    uint8_t *v = VEHICULE(e);
    unsigned k = F(uint8_t *, v, 0x4C)[8];
    anim_lancer(e, ANIM_CONDUITE[k]);
    int x = F(int, e, 0x30) == 1 ? X(VEHICULE(e)) - POSE_CONDUITE[k * 2] : X(VEHICULE(e)) + POSE_CONDUITE[k * 2];
    placer_x(PH(e), x);
    placer_y(PH(e), Y(VEHICULE(e)) + POSE_CONDUITE[k * 2 + 1]);
}
/* 0x40A160 : phase 2 : remonte dans son véhicule d'un bond */
static void __fastcall c_remonter(uint8_t *e) {
    uint16_t et = ETAPE(e);
    if (et == 0) {
        if (!FINI(e)) return;
        EN_L_AIR(e) = 1;
        VX(PH(e)) = 0.0;
        VY(PH(e)) = ((const double *)0x00456E58)[ETAGE(e)];
        DIRV(PH(e)) = -1;
        son(SONS(e), 6, X(e));
        anim_lancer(e, 12);
        return;
    }
    if (et & 2) placer_x(PH(e), X(VEHICULE(e)));                /* se place au-dessus du véhicule */
    int16_t r = gravite(e);
    if (r == 1) {
        ETAGE(e) = V_ETAGE(VEHICULE(e));
        SOL_VISE(e) = SOL(VAR(e), ETAGE(e)) - 0x10;
        ordre(e);
        son(SONS(e), 7, X(e));
        anim_lancer(e, 13);
    } else if (r == 2) {
        VEHICULE(e)[0xA8] = 1;                                  /* de nouveau à bord */
        anim_lancer(e, 2);
        PHASE(e) = 1;
    }
}
static void __fastcall c_conduire(uint8_t *e) { c_suivre(e); }   /* 0x40A150 */
/* 0x40A110 : état 1 : démarre le véhicule, conduit, ou y remonte */
static void __fastcall c_action(uint8_t *e) {
    bouger(PH(e));
    switch (PHASE(e)) {
    case 0: v_rouler(VEHICULE(e)); PHASE(e) = 1; break;
    case 1: c_conduire(e); break;
    case 2: c_remonter(e); break;
    }
}
/* 0x40A280 : état 2 : touché (éjecté du véhicule, qui devient invulnérable) */
static void __fastcall c_touche(uint8_t *e) {
    VEHICULE(e)[0xA8] = 0;
    if (gravite(e) != 2 || CLIGNO(e) > 60) return;
    DIR(PH(e)) = F(int, e, 0x30) == 1 ? 1 : -1;
    anim_lancer(e, 11);
    ETAT(e) = 1;
    PHASE(e) = 2;
}
/* 0x40A0E0 : apparition : fait aussi apparaître son véhicule */
static void __fastcall c_apparaitre(uint8_t *e) {
    apparaitre(e);
    uint8_t *v = VEHICULE(e);
    ((Lancer3)VT(v)[5])(v, X(e), Y(e), 0);
    c_suivre(e);
}
/* 0x40A3B0 : dégâts : s'il est vaincu, le véhicule est détruit */
static int THISCALL c_subir(uint8_t *e, uint32_t degats) {
    int r = subir(e, degats);
    if (ETAT(e) == 3) v_detruit(VEHICULE(e));
    return r;
}

/* =====================================================================
 *  Le costaud (classe 0x42F3C8)
 *  0xA8 saut en préparation, 0xAC alternance des décisions,
 *  0xAD sens des changements d'étage (1 = monter), 0xB0.. 4 débris
 * ===================================================================== */
#define COST_ALTERNANCE(o)   F(uint8_t, o, 0xAC)   /* alternance des décisions */
#define COST_SENS_ETAGE(o)   F(uint8_t, o, 0xAD)   /* sens des changements d'étage (1 = monter) */
#define DEBRIS_DX ((const int *)0x00456EA0)                     /* [étape] décalage des débris */

/* 0x40ACD0 : lance un débris libre en x, y */
static void THISCALL k_debris(uint8_t *e, int x, int y, uint32_t sorte) {
    for (int i = 0; i < 4; i++) {
        uint8_t *d = F(uint8_t *, e, 0xB0 + 4 * i);
        if (F(int, d, 0x2C)) continue;
        ((Lancer3)VT(d)[5])(d, x, y, sorte);
        return;
    }
}
/* 0x40A5C0 : se prépare à foncer vers le joueur */
static void __fastcall k_preparer_charge(uint8_t *e) {
    DIR(PH(e)) = F(int8_t, e, 0xA2);
    retourner(e);
    PHASE(e) = 3;
    MINUTEUR(e) = 0;
    anim_lancer(e, 6);
}
/* 0x40A610 : grand saut vers le joueur situé plus haut */
static void __fastcall k_grand_saut(uint8_t *e) {
    VX(PH(e)) = 0.0;
    VY(PH(e)) = ((const double *)0x00456E80)[ETAGE(e)];
    DIRV(PH(e)) = -1;
    EN_L_AIR(e) = 1;
    F(int, e, 0xA8) = 1;
    PHASE(e) = 4;
    anim_lancer(e, 9);
    son(SONS(e), 0x11, X(e));
}
/* 0x40A670 : frappe le sol (le joueur est plus bas) */
static void __fastcall k_frapper(uint8_t *e) { anim_lancer(e, 8); PHASE(e) = 5; }
/* 0x40A680 : saute à l'étage du dessus */
static void __fastcall k_monter(uint8_t *e) {
    VY(PH(e)) = 14.0;
    DIRV(PH(e)) = -1;
    SOL_VISE(e) = SOL(VAR(e), ETAGE(e) - 1);
    EN_L_AIR(e) = 1;
    F(int, e, 0xA8) = 1;
    PHASE(e) = 1;
    anim_lancer(e, 2);
}
/* 0x40A6E0 : descend à l'étage du dessous */
static void __fastcall k_descendre(uint8_t *e) {
    VY(PH(e)) = 3.0;
    DIRV(PH(e)) = -1;
    ETAGE(e)++;
    SOL_VISE(e) = SOL(VAR(e), ETAGE(e));
    EN_L_AIR(e) = 1;
    F(int, e, 0xA8) = 1;
    ordre(e);
    anim_lancer(e, 2);
    PHASE(e) = 2;
}
/* 0x40A750 : change d'étage, en faisant des allers-retours entre le haut et le bas */
static void __fastcall k_changer_etage(uint8_t *e) {
    if (COST_SENS_ETAGE(e)) {
        if (ETAGE(e) == 0) { COST_SENS_ETAGE(e) = 0; k_descendre(e); }
        else k_monter(e);
    } else {
        if (ETAGE(e) == 3) { COST_SENS_ETAGE(e) = 1; k_monter(e); }
        else k_descendre(e);
    }
}
/* 0x40A790 : phase 0 : choisit quoi faire selon la position du joueur */
static void __fastcall k_decider(uint8_t *e) {
    anim_lancer(e, 0);
    if (!FINI(e) || !choisir_joueur(e)) return;
    uint8_t etat_j = JOUEUR(e, F(int, e, 0x9C))[0x6A];
    uint16_t ej = F(uint16_t, e, 0xA0);
    if (COST_ALTERNANCE(e)) {                                              /* une fois sur deux */
        if (etat_j != 9 && ej == ETAGE(e)) k_preparer_charge(e);
        else k_changer_etage(e);
        COST_ALTERNANCE(e) = 0;
        return;
    }
    if (etat_j != 9) {
        if (ej == ETAGE(e)) k_preparer_charge(e);
        else if (ej < ETAGE(e)) k_grand_saut(e);                /* joueur plus haut */
        else k_frapper(e);                                      /* joueur plus bas */
    }
    COST_ALTERNANCE(e) = 1;
}
/* 0x40A850 : phase 3 : charge (sème des débris), jusqu'à un choc ou la fin du temps */
static void __fastcall k_charge(uint8_t *e) {
    if (MINUTEUR(e) == 0) {
        if (!FINI(e)) return;
        VX(PH(e)) = 6.0;
        MINUTEUR(e) = 120;
        anim_lancer(e, 7);
        return;
    }
    jeu_vitesse_dx(PH(e), VX(PH(e)));
    if ((MINUTEUR(e) & 3) == 0) {
        if (DIR(PH(e)) == -1) k_debris(e, X(e) + 0x20, Y(e) + 0x20, 1);
        else                  k_debris(e, X(e) - 0x20, Y(e) + 0x20, 1);
    }
    if (CONTACTS(e) == 0 && --MINUTEUR(e) != 0) return;
    VX(PH(e)) = 0.0;
    anim_lancer(e, 0);
    ETAT(e) = 0;
    MINUTEUR(e) = 90;
}
/* 0x40A910 : phase 4 : grand saut : au sommet, se place au-dessus du joueur et retombe sur lui */
static void __fastcall k_saut_ecrasant(uint8_t *e) {
    if (F(int, e, 0xA8)) {
        if (FINI(e)) {
            son(SONS(e), 6, X(e));
            F(int, e, 0xA8) = 0;
            anim_lancer(e, 10);
            return;
        }
        uint16_t et = ETAPE(e);
        if (!et) return;
        if (DIR(PH(e)) == -1) k_debris(e, X(e) + DEBRIS_DX[et], Y(e) - 0x1C, 1);
        else                  k_debris(e, X(e) - DEBRIS_DX[et], Y(e) - 0x1C, 1);
        return;
    }
    int16_t r = gravite(e);
    if (r == 1) {                                               /* sommet : au-dessus du joueur */
        uint8_t *j = JOUEUR(e, F(int, e, 0x9C));
        ETAGE(e) = (uint16_t)etage_joueur(j);
        SOL_VISE(e) = SOL(VAR(e), ETAGE(e));
        placer_x(PH(e), X(JOUEUR(e, F(int, e, 0x9C))));
        ordre(e);
        son(SONS(e), 7, X(e));
        anim_lancer(e, 4);
    } else if (r == 2) {
        if (F(uint16_t, SCENE(e), 0x84C) == 0) {                /* atterrissage : l'écran tremble */
            son(SONS(e), 4, X(e));
            tremblement(e, 0x1E);
            k_debris(e, X(e) - 0x18, Y(e) + 0x20, 1);
            k_debris(e, X(e) + 0x18, Y(e) + 0x20, 1);
        }
        anim_lancer(e, 5);
        if (FINI(e)) { anim_lancer(e, 0); ETAT(e) = 0; MINUTEUR(e) = 90; }
    }
}
/* 0x40AAF0 : phase 5 : frappe le sol (débris, secousses) */
static void __fastcall k_frappe(uint8_t *e) {
    if (FINI(e)) { anim_lancer(e, 0); ETAT(e) = 0; MINUTEUR(e) = 90; return; }
    uint16_t et = ETAPE(e);
    if (!et) return;
    if (DIR(PH(e)) == -1) k_debris(e, X(e) + DEBRIS_DX[et & 0xF], Y(e) + 0x20, 1);
    else                  k_debris(e, X(e) - DEBRIS_DX[et & 0xF], Y(e) + 0x20, 1);
    son(SONS(e), 4, X(e));
    tremblement(e, 0x3C);
}
/* 0x40AB80 / 0x40AC20 : phases 1 et 2 : saut vers l'étage du dessus / du dessous */
static void k_saut_etage(uint8_t *e, int monte) {
    if (F(int, e, 0xA8)) {
        if (!FINI(e)) return;
        son(SONS(e), 0xD, X(e));
        F(int, e, 0xA8) = 0;
        anim_lancer(e, 3);
        return;
    }
    int16_t r = gravite(e);
    if (r == 1) {
        if (monte) { ETAGE(e)--; ordre(e); }
        anim_lancer(e, 4);
    } else if (r == 2) {
        if (!monte && F(uint16_t, SCENE(e), 0x84C) == 0) { son(SONS(e), 4, X(e)); tremblement(e, 0x1E); }
        anim_lancer(e, 5);
        if (FINI(e)) { anim_lancer(e, 0); PHASE(e) = 0; }
    }
}
static void __fastcall k_saut_monte(uint8_t *e) { k_saut_etage(e, 1); }
static void __fastcall k_saut_desc(uint8_t *e)  { k_saut_etage(e, 0); }

/* 0x40A570 : état 1 du costaud */
static void __fastcall k_action(uint8_t *e) {
    switch (PHASE(e)) {
    case 0: k_decider(e); break;
    case 1: k_saut_monte(e); break;
    case 2: k_saut_desc(e); break;
    case 3: k_charge(e); break;
    case 4: k_saut_ecrasant(e); break;
    case 5: k_frappe(e); break;
    }
}

/* =====================================================================
 *  Le sauteur (classe 0x42F410) : rebondit plusieurs fois, change d'étage,
 *  tire horizontalement ou verticalement.
 *  0xA8 alternance des décisions, 0xA9 sous-phase, 0xAC rebonds restants,
 *  0xB0 salves restantes, 0xB4.. 2 projectiles, 0xBC.. 4 débris
 * ===================================================================== */
#define SAUT_ALTERNANCE(o)   F(uint8_t, o, 0xA8)   /* alternance des décisions */
#define SOUS(e) ((e)[0xA9])

/* 0x40B8F0 / 0x40B940 : lance le premier projectile (2) / débris (4) libre */
static void lancer_libre(uint8_t *e, int premier, int nb, int x, int y, uint32_t sorte) {
    for (int i = 0; i < nb; i++) {
        uint8_t *o = F(uint8_t *, e, premier + 4 * i);
        if (F(int, o, 0x2C)) continue;
        ((Lancer3)VT(o)[5])(o, x, y, sorte);
        return;
    }
}
static void THISCALL s_projectile(uint8_t *e, int x, int y, uint32_t s) { lancer_libre(e, 0xB4, 2, x, y, s); }
static void THISCALL s_debris(uint8_t *e, int x, int y, uint32_t s)     { lancer_libre(e, 0xBC, 4, x, y, s); }
static void s_poussiere(uint8_t *e) {                           /* son et débris à chaque rebond */
    son(SONS(e), 0x15, X(e));
    s_debris(e, X(e) + 0x10, Y(e) + 0x1A, 1);
    s_debris(e, X(e) - 0x10, Y(e) + 0x1A, 1);
}
static void s_rebondir(uint8_t *e, double vy) {
    VY(PH(e)) = vy;
    VX(PH(e)) = 2.0;
    DIRV(PH(e)) = -1;
    EN_L_AIR(e) = 1;
}
static void tourner_vers_joueur(uint8_t *e) { DIR(PH(e)) = F(int8_t, e, 0xA2); retourner(e); }

/* 0x40AF80 : se prépare à tirer horizontalement (1 à 5 salves) */
static void __fastcall s_preparer_tir(uint8_t *e) {
    tourner_vers_joueur(e);
    F(int, e, 0xB0) = tirage() % 5;
    PHASE(e) = 2;
    anim_lancer(e, 8);
}
/* 0x40AFE0 : tire vers le haut (joueur plus haut) ou vers le bas */
static void __fastcall s_preparer_tir_vertical(uint8_t *e) {
    anim_lancer(e, F(uint16_t, e, 0xA0) < ETAGE(e) ? 9 : 10);
    PHASE(e) = 3;
}
/* 0x40B010 : part en rebondissant vers le joueur */
static void __fastcall s_partir(uint8_t *e) {
    tourner_vers_joueur(e);
    PHASE(e) = 1;
    SOL_VISE(e) = SOL(VAR(e), ETAGE(e));
    SOUS(e) = 0;
    anim_lancer(e, 2);
}
/* 0x40B070 : état 0 : petit saut sur place avant de réfléchir */
static void __fastcall s_attente(uint8_t *e) {
    SOL_VISE(e) = SOL(VAR(e), ETAGE(e));
    MINUTEUR(e) = 0;
    ETAT(e) = 1;
    PHASE(e) = 4;
    SOUS(e) = 0;
    anim_lancer(e, 2);
}
/* 0x40B0B0 : phase 0 : décision */
static void __fastcall s_decider(uint8_t *e) {
    anim_lancer(e, 0);
    if (!FINI(e) || !choisir_joueur(e)) return;
    if (SAUT_ALTERNANCE(e)) { s_partir(e); SAUT_ALTERNANCE(e) = 0; return; }
    if (F(uint16_t, e, 0xA0) == ETAGE(e)) { s_preparer_tir(e); SAUT_ALTERNANCE(e) = 1; return; }
    int dx = X(JOUEUR(e, F(int, e, 0x9C))) - X(e);
    if ((dx < 0 ? -dx : dx) < 0x28) s_preparer_tir_vertical(e);    /* juste au-dessus / en dessous */
    SAUT_ALTERNANCE(e) = 1;
}
/* 0x40B140 : faut-il descendre (1) ou monter (0) ? Vers le joueur, au hasard s'il est au même étage */
static uint8_t __fastcall s_descendre_choix(uint8_t *e) {
    uint16_t f = ETAGE(e), cible = F(uint16_t, e, 0xA0);
    if (f == 0 || cible > f) return 1;
    if (f == 3 || cible < f) return 0;
    return (uint8_t)(~tirage() & 1);
}
/* 0x40B1E0 : sous-phase 0 : premier bond (3 à 5 rebonds) */
static void __fastcall s_premier_bond(uint8_t *e) {
    if (!FINI(e)) return;
    F(int, e, 0xAC) = tirage() % 3 + 3;
    s_rebondir(e, 10.0);
    SOUS(e) = 1;
    anim_lancer(e, 3);
}
/* 0x40B260 : sous-phase 1 : rebondit ; au dernier rebond, saute vers un autre étage */
static void __fastcall s_rebonds(uint8_t *e) {
    if (gravite(e) != 2) return;
    anim_lancer(e, 5);
    if (!FINI(e)) {
        if (ETAPE(e)) s_poussiere(e);
        return;
    }
    if (--F(int, e, 0xAC) == 0) {
        if (!s_descendre_choix(e)) {
            SOUS(e) = 2;
            SOL_VISE(e) = SOL(VAR(e), ETAGE(e) - 1);
            VY(PH(e)) = 14.0;
        } else {
            SOUS(e) = 3;
            SOL_VISE(e) = SOL(VAR(e), ETAGE(e) + 1);
            VY(PH(e)) = 8.0;
        }
    } else VY(PH(e)) = 10.0;
    VX(PH(e)) = 2.0;
    DIRV(PH(e)) = -1;
    EN_L_AIR(e) = 1;
    anim_lancer(e, 4);
}
/* 0x40B3A0 / 0x40B4E0 : sous-phases 2 et 3 : saut vers l'étage du dessus / du dessous,
 * puis repart en rebondissant vers le joueur */
static void s_saut_etage(uint8_t *e, int sens) {
    int16_t r = gravite(e);
    if (r == 1) { ETAGE(e) += sens; ordre(e); return; }
    if (r != 2) return;
    anim_lancer(e, 5);
    if (!FINI(e)) {
        if (ETAPE(e)) s_poussiere(e);
        return;
    }
    if (choisir_joueur(e)) tourner_vers_joueur(e);
    F(int, e, 0xAC) = tirage() % 3 + 3;
    s_rebondir(e, 10.0);
    SOUS(e) = 4;
    anim_lancer(e, 4);
}
static void __fastcall s_saut_monte(uint8_t *e) { s_saut_etage(e, -1); }
static void __fastcall s_saut_desc(uint8_t *e)  { s_saut_etage(e, +1); }
/* 0x40B620 : sous-phase 4 : derniers rebonds, puis se pose */
static void __fastcall s_derniers_rebonds(uint8_t *e) {
    int16_t r = gravite(e);
    if (r == 1) { if (--F(int, e, 0xAC) == 0) anim_lancer(e, 6); return; }
    if (r != 2) return;
    if (F(int, e, 0xAC) == 0) {
        anim_lancer(e, 7);
        if (FINI(e)) { anim_lancer(e, 0); ETAT(e) = 0; MINUTEUR(e) = 90; }
        return;
    }
    s_poussiere(e);
    s_rebondir(e, 10.0);
    anim_lancer(e, 4);
}
/* 0x40B190 : phase 1 : déplacement en rebondissant */
static void __fastcall s_deplacement(uint8_t *e) {
    switch (SOUS(e)) {
    case 0: s_premier_bond(e); break;
    case 1: s_rebonds(e); break;
    case 2: s_saut_monte(e); break;
    case 3: s_saut_desc(e); break;
    case 4: s_derniers_rebonds(e); break;
    }
}
/* 0x40B710 : phase 2 : tir horizontal */
static void __fastcall s_tir(uint8_t *e) {
    if (FINI(e)) {
        if (F(int, e, 0xB0) == 0) { anim_lancer(e, 0); ETAT(e) = 0; MINUTEUR(e) = 90; return; }
        jeu_anim_arreter(e);
        anim_lancer(e, 8);
        F(int, e, 0xB0)--;
        return;
    }
    if (!ETAPE(e)) return;
    son(SONS(e), 0x16, X(e));
    if (DIR(PH(e)) == -1) s_projectile(e, X(e) - 0x36, Y(e) + 8, 0);
    else                  s_projectile(e, X(e) + 0x36, Y(e) + 8, 1);
}
/* 0x40B7B0 : phase 3 : tir vertical */
static void __fastcall s_tir_vertical(uint8_t *e) {
    if (FINI(e)) { anim_lancer(e, 0); ETAT(e) = 0; MINUTEUR(e) = 90; return; }
    uint16_t et = ETAPE(e);
    if (!et) return;
    son(SONS(e), 0x16, X(e));
    s_projectile(e, X(e), Y(e) + ((const int *)0x00456EB8)[et], ((const uint16_t *)0x00456EC8)[et]);
}
/* 0x40B840 / 0x40B8A0 : phase 4 : petit saut sur place */
static void __fastcall s_petit_saut(uint8_t *e) {
    if (!FINI(e)) return;
    VY(PH(e)) = 13.0;
    VX(PH(e)) = 0.0;
    DIRV(PH(e)) = -1;
    EN_L_AIR(e) = 1;
    SOUS(e) = 1;
    son(SONS(e), 2, X(e));
    anim_lancer(e, 3);
}
static void __fastcall s_petit_saut_air(uint8_t *e) {
    int16_t r = gravite(e);
    if (r == 1) anim_lancer(e, 6);
    else if (r == 2) {
        anim_lancer(e, 7);
        if (FINI(e)) { anim_lancer(e, 0); ETAT(e) = 1; PHASE(e) = 0; }
    }
}
static void __fastcall s_phase4(uint8_t *e) {                  /* 0x40B820 */
    switch (SOUS(e)) {
    case 0: s_petit_saut(e); break;
    case 1: s_petit_saut_air(e); break;
    }
}
/* 0x40AF40 : état 1 du sauteur */
static void __fastcall s_action(uint8_t *e) {
    switch (PHASE(e)) {
    case 0: s_decider(e); break;
    case 1: s_deplacement(e); break;
    case 2: s_tir(e); break;
    case 3: s_tir_vertical(e); break;
    case 4: s_phase4(e); break;
    }
}

/* =====================================================================
 *  Le grimpeur (classe 0x42F4A0) : court jusqu'au bord de l'écran, grimpe le long
 *  du mur jusqu'à un étage tiré au sort, et lance des objets.
 *  0xA8 objet lâché en courant, 0xAC objet lancé, 0xB0.. 3 objets lâchés,
 *  0xBC traversées restantes, 0xC0 saut en préparation, 0xC4 alternance,
 *  0xC5 sous-phase, 0xC6 étage visé, 0xC8 étage visé par son jumeau
 *  Les jumeaux (classe 0x42F458) sont deux grimpeurs qui partagent leurs points de vie.
 * ===================================================================== */
#define GRIMP_ALTERNANCE(o)  F(uint8_t, o, 0xC4)   /* alternance des décisions */
#define G_SOUS(e)  ((e)[0xC5])
#define G_VISE(e)  F(uint16_t, e, 0xC6)
#define HAUTEUR_ETAGE ((const int *)0x00456D88)                 /* [étage] hauteur d'arrivée */
#define avancer(e) jeu_vitesse_dx(PH(e), VX(PH(e)))
#define monter_y(e) ((void (THISCALL *)(void *, double))0x00424400)(PH(e), VY(PH(e)))
static void lancer(void *o, int x, int y, uint32_t s) { ((Lancer3)VT(o)[5])(o, x, y, s); }

/* 0x40BEF0 : se tourne vers le joueur pour lancer un objet */
static void __fastcall g_preparer_lancer(uint8_t *e) { tourner_vers_joueur(e); PHASE(e) = 2; anim_lancer(e, 8); }
/* 0x40BF40 : se prépare à lâcher des objets */
static void __fastcall g_preparer_lacher(uint8_t *e) { anim_lancer(e, 9); PHASE(e) = 3; }
/* 0x40BF50 : part en courant (3 traversées) */
static void __fastcall g_partir(uint8_t *e) {
    F(int, e, 0xBC) = 3;
    PHASE(e) = 1;
    G_SOUS(e) = 0;
    F(int, e, 0xC0) = 1;
    anim_lancer(e, 2);
}
/* 0x40BF80 : phase 0 : décision */
static void __fastcall g_decider(uint8_t *e) {
    anim_lancer(e, 0);
    if (!FINI(e) || !choisir_joueur(e)) return;
    if (GRIMP_ALTERNANCE(e)) { g_partir(e); GRIMP_ALTERNANCE(e) = 0; return; }
    if (F(uint16_t, e, 0xA0) == ETAGE(e) && JOUEUR(e, F(int, e, 0x9C))[0x6A] != 9) g_preparer_lancer(e);
    else g_preparer_lacher(e);
    GRIMP_ALTERNANCE(e) = 1;
}
/* 0x40C000 : phase 2 : lance un objet vers le joueur */
static void __fastcall g_lancer(uint8_t *e) {
    if (FINI(e)) {
        anim_lancer(e, 0);
        ETAT(e) = 0;
        MINUTEUR(e) = 90;
        ((M0)0x00408100)(F(void *, e, 0xAC));
        return;
    }
    if (!ETAPE(e)) return;
    lancer(F(void *, e, 0xAC), X(e), Y(e) - 4, 0);
    son(SONS(e), 0x19, X(e));
}
/* 0x40C060 : phase 3 : lâche un objet sous lui */
static void __fastcall g_lacher(uint8_t *e) {
    if (FINI(e)) {
        anim_lancer(e, 0);
        ETAT(e) = 0;
        MINUTEUR(e) = 90;
        ((M0)0x00408100)(F(void *, e, 0xAC));
        return;
    }
    if (!ETAPE(e)) return;
    for (int i = 0; i < 3; i++) {
        void *o = F(void *, e, 0xB0 + 4 * i);
        if (F(int, o, 0x2C)) continue;
        lancer(F(void *, e, 0xA8), X(e), Y(e) + 0x18, 0);
        lancer(F(void *, e, 0xB0 + 4 * i), X(e), Y(e) + 0x18, 0);
        son(SONS(e), 0x1A, X(e));
        return;
    }
}
/* 0x40C150 : sous-phase 0 : bond, puis part en courant */
static void __fastcall g_bond(uint8_t *e) {
    if (F(int, e, 0xC0)) {
        if (!FINI(e)) return;
        F(int, e, 0xC0) = 0;
        VY(PH(e)) = 10.0;
        DIRV(PH(e)) = -1;
        SOL_VISE(e) = SOL(VAR(e), ETAGE(e));
        EN_L_AIR(e) = 1;
        anim_lancer(e, 3);
        return;
    }
    int16_t r = gravite(e);
    if (r == 1) anim_lancer(e, 4);
    else if (r == 2) {
        VX(PH(e)) = 6.0;
        VY(PH(e)) = 0.0;
        G_SOUS(e) = 1;
        anim_lancer(e, 5);
        lancer(F(void *, e, 0xA8), X(e), Y(e), 1);
        son(SONS(e), 0x1B, X(e));
    }
}
/* 0x40C230 : sous-phase 1 : court ; au bord de l'écran, s'accroche au mur et choisit un étage */
static void __fastcall g_courir(uint8_t *e) {
    int8_t d = DIR(PH(e));
    if ((d == -1 && X(e) <= 0x10) || (d == 1 && X(e) >= 0x270)) {
        VX(PH(e)) = 0.0;
        VY(PH(e)) = 6.0;
        DIR(PH(e)) = -DIR(PH(e));
        retourner(e);
        G_SOUS(e) = 2;
        anim_lancer(e, 6);
        uint32_t r = (uint32_t)hasard();
        r = (uint8_t)(r + bp_temps());                       /* l'original additionne seulement l'octet bas */
        G_VISE(e) = (uint16_t)(r & 3);
        if (G_VISE(e) > ETAGE(e)) DIRV(PH(e)) = 1;
        else if (G_VISE(e) < ETAGE(e)) DIRV(PH(e)) = -1;
        EN_L_AIR(e) = 1;
    }
    avancer(e);
}
/* 0x40C310 : sous-phase 2 : grimpe (ou descend) le long du mur jusqu'à l'étage visé */
static void __fastcall g_grimper(uint8_t *e) {
    uint8_t *ph = PH(e);
    int8_t dv = DIRV(ph);
    int h = HAUTEUR_ETAGE[G_VISE(e)];
    if ((dv == -1 && Y(e) <= h) || (dv == 1 && Y(e) >= h)) {
        VX(ph) = 6.0;
        VY(PH(e)) = 0.0;
        placer_y(PH(e), HAUTEUR_ETAGE[G_VISE(e)]);
        ETAGE(e) = G_VISE(e);
        EN_L_AIR(e) = 0;
        ordre(e);
        anim_lancer(e, 5);
        if (F(int, e, 0xBC)) { F(int, e, 0xBC)--; G_SOUS(e) = 1; }
        else if (ETAGE(e) == F(uint16_t, e, 0xC8)) G_SOUS(e) = 1;   /* pas sur l'étage de son jumeau */
        else G_SOUS(e) = 3;
    }
    monter_y(e);
}
/* 0x40C410 : sous-phase 3 : court jusqu'au centre, s'arrête et pose son objet */
static void __fastcall g_vers_centre(uint8_t *e) {
    if (X(e) < 0x180 && X(e) > 0x100) {
        VX(PH(e)) = 0.0;
        G_SOUS(e) = 4;
        anim_lancer(e, 7);
        ((M0)VT(F(void *, e, 0xA8))[6])(F(void *, e, 0xA8));
    }
    avancer(e);
}
/* 0x40C470 : sous-phase 4 : fin de la course */
static void __fastcall g_fin_course(uint8_t *e) {
    if (FINI(e)) { anim_lancer(e, 0); ETAT(e) = 0; MINUTEUR(e) = 90; }
}
/* 0x40C100 : phase 1 : la course */
static void __fastcall g_course(uint8_t *e) {
    switch (G_SOUS(e)) {
    case 0: g_bond(e); break;
    case 1: g_courir(e); break;
    case 2: g_grimper(e); break;
    case 3: g_vers_centre(e); break;
    case 4: g_fin_course(e); break;
    }
}
/* 0x40BEB0 : état 1 du grimpeur */
static void __fastcall g_action(uint8_t *e) {
    switch (PHASE(e)) {
    case 0: g_decider(e); break;
    case 1: g_course(e); break;
    case 2: g_lancer(e); break;
    case 3: g_lacher(e); break;
    }
}
/* 0x40C490 : vaincu d'un coup (quand son jumeau n'a plus de vie) */
static void __fastcall g_vaincre(uint8_t *e) {
    if (ETAT(e) == 3) return;
    VY(PH(e)) = 6.0;
    DIRV(PH(e)) = -1;
    VX(PH(e)) = 2.0;
    DIR(PH(e)) = -DIR(PH(e));
    SOL_VISE(e) = 0x200;
    CLIGNO(e) = 0xFFFFFFFF;
    ETAT(e) = 3;
    VIE(e) = 0;
    EN_L_AIR(e) = 1;
    anim_lancer(e, 1);
}
/* 0x40BAF0 : apparition des jumeaux (côte à côte, à 128 pixels d'écart) */
static void __fastcall jumeaux_apparaitre(uint8_t *e) {
    apparaitre(e);
    placer_x(PH(e), X(e) - 0x40);
    DIR(PH(e)) = -1;
    F(int, e, 0x30) = 0;
    uint8_t *b = F(uint8_t *, e, 0xCC);
    lancer(b, X(e) + 0x40, Y(e), ETAGE(e));
    F(uint16_t, e, 0xD0) = VIE(F(uint8_t *, e, 0xCC));
}
/* 0x40BB60 : une image des jumeaux : les dégâts reçus par l'un sont retirés à l'autre */
static void __fastcall jumeaux_image(uint8_t *e) {
    ennemi_image(e);
    uint8_t *b = F(uint8_t *, e, 0xCC);
    if (VIE(e) == 0) { g_vaincre(b); return; }
    uint16_t avant = F(uint16_t, e, 0xD0);
    if (avant != VIE(b)) {
        uint16_t perte = (uint16_t)(avant - VIE(b));
        VIE(e) = VIE(e) < perte ? 0 : VIE(e) - perte;
        if (VIE(e) == 0) g_vaincre(e);
    }
    VIE(F(uint8_t *, e, 0xCC)) = VIE(e);
    F(uint16_t, e, 0xD0) = VIE(e);
    b = F(uint8_t *, e, 0xCC);
    uint16_t mien = G_VISE(e);
    F(uint16_t, e, 0xC8) = G_VISE(b);
    F(uint16_t, b, 0xC8) = mien;
}

/* =====================================================================
 *  Le boss volant (classe 0x42F4E8) : suit un parcours fixe de 14 segments ;
 *  au début et au milieu du parcours, il attaque (au hasard : chute d'objets sur
 *  les joueurs, chute d'objets en ligne, ou changement de couleurs).
 *  0x70 jeu de couleurs (0/1), 0x74 minuteur, 0xA8 durée du segment,
 *  0xAC segment suivant, 0xB0 ombre, 0xB4/0xB8 mains, 0xBC/0xC0 objets lâchés
 * ===================================================================== */
typedef struct { int duree, inutilise; double vx, vy; int8_t dir, dirv; uint8_t bourrage[6]; } Segment;
#define PARCOURS        ((const Segment *)0x00456ED0)          /* 14 segments */
#define ATTAQUE_BOSS    ((const int8_t *)0x00457250)           /* [hasard & 3] */
#define X_CHUTE         ((const int *)0x00457258)              /* [hasard & 7] */
#define DECALAGE_MAIN   ((const int *)0x00457278)              /* [main] */
#define PALETTE_A       ((void *const *)0x00457280)            /* [jeu de couleurs] */
#define PALETTE_B       ((void *const *)0x00457288)
#define CHUTE_LIGNE     ((const uint16_t *)0x00457290)         /* [hasard & 7 + i] */
#define B_SONS(e)       F(void **, e, 0x98)
static void son_boucle(uint8_t *e, int n, int x) { void *s = SONS(e); ((M2)VT(s)[2])(s, n, x); }
static void son_arret(uint8_t *e, int n)         { void *s = SONS(e); ((M1)VT(s)[3])(s, n); }

/* 0x40C7A0 : apparition : avec son ombre et ses deux mains */
static void __fastcall b_apparaitre(uint8_t *e) {
    apparaitre(e);
    MINUTEUR(e) = 180;
    F(int, e, 0x1C) += 100;
    uint8_t *o = F(uint8_t *, e, 0xB0);
    lancer(o, X(e), Y(e), 0);
    F(int, F(void *, e, 0xB0), 0x1C) = F(int, e, 0x1C) + 1;
    anim_lancer(F(void *, e, 0xB0), 6);
    for (int i = 0; i < 2; i++) {
        uint8_t *m = F(uint8_t *, e, 0xB4 + 4 * i);
        lancer(m, X(e), Y(e), 0);
        F(int, m, 0x6C) = DECALAGE_MAIN[i];
        F(int, m, 0x1C) = F(int, e, 0x1C) - 1;
    }
    DIR(PH(e)) = -1;
    F(int, e, 0x30) = 0;
}
/* 0x40C840 : disparition : l'ombre aussi */
static void __fastcall b_disparaitre(uint8_t *e) {
    disparaitre(e);
    ((M0)VT(F(void *, e, 0xB0))[6])(F(void *, e, 0xB0));
}
/* 0x40C860 : dégâts : clignote ; vaincu, il tombe lentement */
static int THISCALL b_subir(uint8_t *e, uint32_t degats) {
    if (CLIGNO(e)) return 0;
    clignoter(e);
    son_arret(e, 0x1E);
    uint16_t d = (uint16_t)degats;
    VIE(e) = VIE(e) < d ? 0 : VIE(e) - d;
    if (VIE(e)) { CLIGNO(e) = 120; ETAT(e) = 2; }
    else {
        DIRV(PH(e)) = 1;
        VY(PH(e)) = 1.0;
        CLIGNO(e) = 0xFFFFFFFF;
        MINUTEUR(e) = 60;
        ETAT(e) = 3;
    }
    anim_lancer(e, 1);
    son(SONS(e), 4, X(e));
    return 1;
}
/* 0x40C920 : attaque 0 : un objet tombe sur chaque joueur (ou au hasard s'il est absent ou touché) */
static void __fastcall b_chute_sur_joueurs(uint8_t *e) {
    for (int p = 0; p < 2; p++) {
        uint8_t *j = JOUEUR(e, p);
        uint8_t *o = F(uint8_t *, e, 0xBC + 4 * p);
        if (j && F(int, j, 0x2C) && J_ETAT(j) != 8 && J_ETAT(j) != 9)
            lancer(o, X(j), -0x20, (uint32_t)etage_joueur(j));
        else
            lancer(o, X_CHUTE[tirage() & 7], -0x20, 3);
    }
}
/* 0x40C9C0 : attaque 1 : deux objets tombent sur une ligne tirée au sort */
static void __fastcall b_chute_ligne(uint8_t *e) {
    uint32_t r = tirage() & 7;
    for (int i = 0; i < 2; i++) {
        uint8_t *o = F(uint8_t *, e, 0xBC + 4 * i);
        lancer(o, 0, -0x20, (uint32_t)(CHUTE_LIGNE[r + i] | 0x10));
    }
}
/* 0x40CA10 : attaque 2 : change de jeu de couleurs */
static void __fastcall b_couleurs(uint8_t *e) {
    uint16_t *jeu = &F(uint16_t, e, 0x70);
    jeu_pal_anim_retirer(SCENE(e), (uint32_t)PALETTE_A[*jeu], 0);
    jeu_pal_anim_retirer(SCENE(e), (uint32_t)PALETTE_B[*jeu], 0);
    *jeu = *jeu == 0;
    jeu_pal_anim_ajouter(SCENE(e), (uint32_t)PALETTE_A[*jeu]);
    jeu_pal_anim_ajouter(SCENE(e), (uint32_t)PALETTE_B[*jeu]);
}
/* 0x40CA80 : état 0 : attente */
static void __fastcall b_attente(uint8_t *e) {
    int t = --MINUTEUR(e);
    if (t != 0 && t >= 0) return;
    anim_lancer(e, 0);
    ETAT(e) = 1;
    PHASE(e) = 0;
}
/* 0x40CAB0 : état 2 : touché */
static void __fastcall b_touche(uint8_t *e) {
    if (CLIGNO(e) > 60) return;
    anim_lancer(e, 0);
    ETAT(e) = 1;
    if (PHASE(e) == 1) son_boucle(e, 0x1E, 0x140);              /* reprend le bruit de vol */
}
/* 0x40CAE0 : état 3 : vaincu : tombe hors de l'écran, qui tremble */
static void __fastcall b_vaincu(uint8_t *e) {
    int t = MINUTEUR(e);
    if (t == 0) {
        VY(PH(e)) -= -1.0;
        monter_y(e);
        if (Y(e) <= 0x800) return;
        fin_clignote(e);
        tremblement(e, 0x3C);
        son(SONS(e), 0xA, X(e));
        ((M0)VT(e)[6])(e);
        for (int i = 0; i < 2; i++) ((M0)0x0040D0B0)(F(void *, e, 0xB4 + 4 * i));
        return;
    }
    if (t == 1) { son(SONS(e), 7, X(e)); MINUTEUR(e) = 0; return; }
    MINUTEUR(e) = t - 1;
}
/* 0x40CBD0 : phase 0 : à la fin de l'animation, (attaque puis) part sur le segment suivant */
static void __fastcall b_preparer(uint8_t *e) {
    if (!FINI(e)) {
        if (ETAPE(e)) son(SONS(e), 0x1D, X(e));
        return;
    }
    int k = F(int, e, 0xAC);
    if (k == 0 || k == 7) {
        switch (ATTAQUE_BOSS[tirage() & 3]) {
        case 0: b_chute_sur_joueurs(e); break;
        case 1: b_chute_ligne(e); break;
        case 2: b_couleurs(e); break;
        }
    }
    const Segment *s = &PARCOURS[F(int, e, 0xAC)];
    PHASE(e) = 1;
    F(int, e, 0xA8) = s->duree;
    VX(PH(e)) = s->vx;
    VY(PH(e)) = s->vy;
    DIR(PH(e)) = s->dir;
    DIRV(PH(e)) = s->dirv;
    if (++F(int, e, 0xAC) >= 14) F(int, e, 0xAC) = 0;
    anim_lancer(e, 0);
    son_boucle(e, 0x1E, 0x140);
}
/* 0x40CD00 : phase 1 : vole le long du segment (en ondulant), les mains suivent */
static void __fastcall b_voler(uint8_t *e) {
    bouger(PH(e));
    int t = F(int, e, 0xA8);
    if (t & 1) Y(e)++;
    F(int, e, 0xA8) = --t;
    if (t == 0) {
        PHASE(e) = 0;
        son_arret(e, 0x1E);
        int k = F(int, e, 0xAC);
        anim_lancer(e, (k == 0 || k == 7) ? 3 : 2);
        son(SONS(e), 0x1F, 0x140);
    }
    for (int i = 0; i < 2; i++) {
        uint8_t *m = F(uint8_t *, e, 0xB4 + 4 * i);
        uint8_t *ph = F(uint8_t *, m, 0x28);
        int x = (int)((double)DECALAGE_MAIN[i] + (double)X(e));
        if (ph) placer_x(ph, x); else X(m) = x;
        m = F(uint8_t *, e, 0xB4 + 4 * i);
        ph = F(uint8_t *, m, 0x28);
        if (ph) placer_y(ph, Y(e)); else Y(m) = Y(e);
    }
}
/* 0x40CBA0 : état 1 du boss */
static void __fastcall b_action(uint8_t *e) {
    switch (PHASE(e)) {
    case 0: b_preparer(e); break;
    case 1: b_voler(e); break;
    }
    F(int, e, 0x30) = 0;
}
/* 0x40CDF0 : contacts : comme les autres, mais sans condition d'étage ; une attaque au
 * plafond ne lui fait rien (et interrompt la vérification des contacts) */
static void __fastcall b_contacts(uint8_t *e) {
    void *coll = F(void *, e, 0x90);
    for (int p = 0; p < 2; p++) {
        uint8_t *j = JOUEUR(e, p);
        if (!j) continue;
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, j, 0xAC + 4 * i);
            if (!F(int, pr, 0x2C) || !collision(coll, pr)) continue;
            if (((M1i)VT(e)[11])(e, pr[0x71] ? 3 : 1)) effet_contact(e);
            detruire_projectile(F(uint8_t *, JOUEUR(e, p), 0xAC + 4 * i));
            CONTACTS(e) = 0;
            return;
        }
        if (!F(int, j, 0x2C) || !collision(coll, j)) continue;
        j = JOUEUR(e, p);
        if ((F(uint8_t *, j, 0x4C)[9] & 0x20) && (CONTACTS(e) & 2)) return;
        if (J_BONUS(j) == 4) {
            if (((M1i)VT(e)[11])(e, 1)) effet_contact(e);
        } else if (J_PHASE(j) && (CONTACTS(e) & 1)) {
            rebond_joueur(j);
            ((M1i)VT(e)[11])(e, 1);
        } else blesser_joueur(j);
    }
}

/* =====================================================================
 *  Objets liés à ces ennemis
 * ===================================================================== */

/* --- Mains du boss volant (classe 0x42F538) : 0x64 physique, 0x6C décalage, 0x70 envolée --- */
/* 0x40D000 : apparition */
#define MAIN_ENVOLEE(o)      F(uint8_t, o, 0x70)   /* envolée */
static void __fastcall main_apparaitre(uint8_t *m) {
    void *mem = nouveau(0x40);
    void *ph = mem ? (jeu_vitesse_construire(mem, (uint32_t)m), mem) : NULL;
    F(void *, m, 0x64) = ph;
    F(void *, m, 0x28) = ph;
    MAIN_ENVOLEE(m) = 0;
    anim_lancer(m, 7);
}
/* 0x40D070 : une image : une fois le boss vaincu, la main s'envole hors de l'écran */
static void __fastcall main_image(uint8_t *m) {
    if (!F(int, m, 0x2C)) return;
    if (MAIN_ENVOLEE(m)) {
        uint8_t *ph = F(uint8_t *, m, 0x64);
        ((void (THISCALL *)(void *, double))0x00424400)(ph, VY(ph));
        if (Y(m) < 0) { ((M0)VT(m)[6])(m); return; }
    }
    jeu_anim_avancer(m);
}
/* 0x40D0B0 : s'envole */
static void __fastcall main_envoler(uint8_t *m) {
    uint8_t *ph = F(uint8_t *, m, 0x64);
    VY(ph) = 2.0;
    DIRV(ph) = -1;
    MAIN_ENVOLEE(m) = 1;
}

/* --- L'oiseau (classe 0x42F568) : traverse l'écran à un étage au hasard, lâche des
 *     fientes, et emporte le joueur qu'il touche.
 *     0x68 état, 0x69 jamais de demi-tour si non nul, 0x6A étage, 0x6C images depuis l'apparition,
 *     0x70 compteur de fientes, 0x74 clignotement, 0x78 demi-tour encore possible,
 *     0x7C nombre d'objets, 0x80/0x84 joueurs, 0x88 physique, 0x8C collisions,
 *     0x90 effet, 0x94.. 4 fientes, 0xA4 objets à lâcher, 0xA8 sons --- */
#define OIS_ETAT(o)          F(uint8_t, o, 0x68)   /* état */
#define OIS_SANS_DEMITOUR(o) F(uint8_t, o, 0x69)   /* jamais de demi-tour si non nul */
#define OIS_PH(o)    F(uint8_t *, o, 0x88)
#define OIS_ETAGE(o) F(uint16_t, o, 0x6A)
#define OIS_SONS(o)  F(void *, o, 0xA8)
#define PALETTE_OISEAU ((void *)0x00455B78)
static void o_fin_clignote(uint8_t *o) { jeu_pal_anim_retirer(SCENE(o), (uint32_t)PALETTE_OISEAU, 1); }

/* 0x40D950 : effet visuel en x, y */
static void THISCALL o_effet(uint8_t *o, int x, int y) {
    void *ef = F(void *, o, 0x90);
    if (!F(int, ef, 0x2C)) ((void (THISCALL *)(void *, int, int, int))VT(ef)[5])(ef, x, y, 0);
}
/* 0x40D450 : nouvelle traversée : étage et côté au hasard */
static void __fastcall o_traversee(uint8_t *o) {
    uint32_t f = tirage() & 3;
    F(int, o, 0x78) = OIS_SANS_DEMITOUR(o) == 0;
    OIS_ETAGE(o) = (uint16_t)f;
    int y = ((const int *)0x004572B0)[f];
    uint8_t *ph = F(uint8_t *, o, 0x28);
    if (ph) placer_y(ph, y); else Y(o) = y;
    F(int, o, 0x1C) = OIS_ETAGE(o) * 100 + 1;
    uint32_t r = tirage();
    ph = F(uint8_t *, o, 0x28);
    if (r & 1) {                                                /* part de la gauche */
        DIR(OIS_PH(o)) = 1;
        if (ph) placer_x(ph, -32); else X(o) = -32;
    } else {                                                    /* part de la droite */
        DIR(OIS_PH(o)) = -1;
        ph = F(uint8_t *, o, 0x28);
        if (ph) placer_x(ph, 0x2A0); else X(o) = 0x2A0;
    }
    anim_lancer(o, 1);
    OIS_ETAT(o) = 1;
    VX(OIS_PH(o)) = 4.0;
    VY(OIS_PH(o)) = 0.0;
    F(int, o, 0x30) = DIR(OIS_PH(o)) == -1 ? 0 : 1;
}
/* 0x40D400 : apparition */
static void __fastcall o_apparaitre(uint8_t *o) {
    jeu_double_prendre(o);
    F(int, o, 0x6C) = 0;
    o_traversee(o);
    F(int, o, 0x3C) = 0;
}
/* 0x40D420 : disparition */
static void __fastcall o_disparaitre(uint8_t *o) {
    if (F(int, o, 0x74)) { F(int, o, 0x74) = 0; o_fin_clignote(o); }
    ((M0)0x00401820)(o);
}
/* 0x40D6D0 : touché : lâche un objet au hasard (s'il en reste un de libre) */
static void __fastcall o_lacher_objet(uint8_t *o) {
    void **objets = F(void **, o, 0xA4);
    if (!objets) return;
    for (int i = 0; i < F(int, o, 0x7C); i++) {
        if (F(int, objets[i], 0x2C)) continue;
        uint32_t r = tirage(), sorte = ((const uint8_t *)0x004572C0)[r & 7];
        /* NOUVEAU (édition DX, mode duel seulement) : chance inverse de l'avantage
           donné (force estimée : bottes 1, marteau 1, étoile 3, gant 4) : bottes (0) 38 %,
           marteau (2) 38 %, étoile (3, invincible) 14 %, gant (1, carreau en un coup) 10 %.
           L'original : bottes 25 %, gant 25 %, marteau 37,5 %, étoile 12,5 %. */
        if (F(uint16_t, F(uint8_t *, SCENE(o), 0x914), 8) & 0x200) {
            uint32_t c = r % 100;
            sorte = c < 38 ? 0 : c < 76 ? 2 : c < 90 ? 3 : 1;
        }
        ((void (THISCALL *)(void *, int, int, uint32_t, uint32_t, uint32_t))0x004136A0)
            (objets[i], X(o), Y(o) - 0x1C, OIS_ETAGE(o), sorte, 0);
        return;
    }
}
/* 0x40D740 : lâche une fiente toutes les 6 images */
static void __fastcall o_fiente(uint8_t *o) {
    if (++F(uint32_t, o, 0x70) % 6) return;
    for (int i = 0; i < 4; i++) {
        uint8_t *f = F(uint8_t *, o, 0x94 + 4 * i);
        if (F(int, f, 0x2C)) continue;
        lancer(f, X(o), Y(o) + 0x1C, 1);
        son(OIS_SONS(o), 0x20, X(o));
        return;
    }
}
/* 0x40D7B0 : touché (une seule fois par clignotement) : lâche un objet et ne fait plus demi-tour */
static void THISCALL o_toucher(uint8_t *o, int avec_effet) {
    if (F(int, o, 0x74)) return;
    o_lacher_objet(o);
    jeu_pal_anim_ajouter(SCENE(o), (uint32_t)PALETTE_OISEAU);
    F(int, o, 0x78) = 0;
    /* NOUVEAU (édition DX) : en duel (option 0x200), elle clignote 3 s au lieu de 1 s
       avant de pouvoir lâcher un autre objet : moins d'objets au sol pendant un passage */
    F(int, o, 0x74) = (F(uint16_t, F(uint8_t *, SCENE(o), 0x914), 8) & 0x200) ? 180 : 60;
    if (!avec_effet) return;
    int y = ((int (__fastcall *)(void *))0x0040FD50)(o);
    o_effet(o, ((int (__fastcall *)(void *))0x0040FD10)(o), y);
    son(OIS_SONS(o), 4, X(o));
}
/* 0x40D810 : contacts avec les joueurs : il les emporte, sauf s'ils lui sautent dessus */
static void __fastcall o_contacts(uint8_t *o) {
    void *coll = F(void *, o, 0x8C);
    for (int p = 0; p < 2; p++) {
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, F(uint8_t *, o, 0x80 + 4 * p), 0xAC + 4 * i);
            if (!F(int, pr, 0x2C) || !collision(coll, pr)) continue;
            detruire_projectile(F(uint8_t *, F(uint8_t *, o, 0x80 + 4 * p), 0xAC + 4 * i));
            o_toucher(o, 1);
        }
        uint8_t *j = F(uint8_t *, o, 0x80 + 4 * p);
        uint16_t ej = (uint16_t)etage_joueur(j);
        if (ej == OIS_ETAGE(o) && collision(coll, j)) {
            j = F(uint8_t *, o, 0x80 + 4 * p);
            if (J_BONUS(j) == 4) o_toucher(o, 1);
            else if ((CONTACTS(o) & 1) && J_ETAT(j) != 8) { rebond_joueur(j); o_toucher(o, 1); }
            else if (jeu_joueur_capture(j, 1, 0)) {   /* emporte le joueur */
                son(OIS_SONS(o), 4, X(o));
                F(int, o, 0x78) = 0;
            }
            continue;
        }
        j = F(uint8_t *, o, 0x80 + 4 * p);
        if ((F(uint8_t *, j, 0x4C)[9] & 0x20) && (uint16_t)etage_joueur(j) == OIS_ETAGE(o) + 1
            && collision(coll, j) && (CONTACTS(o) & 2))
            o_toucher(o, 0);
    }
}
/* 0x40D680 : sorti de l'écran : nouvelle traversée, ou départ définitif après 10 secondes */
static void __fastcall o_bords(uint8_t *o) {
    if (X(o) >= -0x20 && X(o) <= 0x2A0) return;
    if (F(uint32_t, o, 0x6C) > 600) { ((M0)VT(o)[6])(o); return; }
    o_traversee(o);
    /* NOUVEAU (versus) : le clignotement (3 s sans lâcher d'objet) continue à l'étage suivant */
    if (F(uint16_t, F(uint8_t *, SCENE(o), 0x914), 8) & 0x200) return;
    if (F(int, o, 0x74)) { F(int, o, 0x74) = 0; o_fin_clignote(o); }
}
/* 0x40D580 : une image de l'oiseau */
static void __fastcall o_image(uint8_t *o) {
    if (!F(int, o, 0x2C)) return;
    o_contacts(o);
    bouger(OIS_PH(o));
    if (OIS_ETAT(o) == 0) {                                         /* fait demi-tour */
        if (FINI(o)) {
            F(int, o, 0x78) = 0;
            anim_lancer(o, 1);
            OIS_ETAT(o) = 1;
            VX(OIS_PH(o)) = 4.0;
            DIR(OIS_PH(o)) = -DIR(OIS_PH(o));
            F(int, o, 0x30) = DIR(OIS_PH(o)) == -1 ? 0 : 1;
        }
    } else if (OIS_ETAT(o) == 1) {                                  /* vole */
        o_fiente(o);
        if (F(int, o, 0x78)) {
            int8_t d = DIR(OIS_PH(o));
            if ((d == 1 && X(o) > 0x220) || (d == -1 && X(o) < 0x60)) {
                VX(OIS_PH(o)) = 0.0;
                anim_lancer(o, 0);
                OIS_ETAT(o) = 0;
            }
        }
    }
    o_bords(o);
    jeu_anim_avancer(o);
    CONTACTS(o) = 0;
    if (F(int, o, 0x74) && --F(int, o, 0x74) == 0) o_fin_clignote(o);
    F(int, o, 0x6C)++;
}

/* --- La boule (classe 0x42F598) : tombe d'étage en étage en rebondissant ;
 *     0x68 physique, 0x6C collisions, 0x70/0x74 joueurs, 0x78 sons,
 *     0x7C prochain étage, 0x7E délai avant de partir --- */
#define BOULE_PH(b) F(uint8_t *, b, 0x68)
static void boule_son(uint8_t *b) { son(F(void *, b, 0x78), 0x13, X(b)); }
/* 0x40DDD0 : rebondit */
static void __fastcall boule_rebond(uint8_t *b) { VY(BOULE_PH(b)) = 6.0; DIRV(BOULE_PH(b)) = -1; }
/* 0x40DDF0 : renvoyée par un choc (côté du choc) */
static void __fastcall boule_renvoyer(uint8_t *b) {
    if (!F(int, b, 0x2C)) return;
    DIR(BOULE_PH(b)) = (CONTACTS(b) & 0x10) ? 1 : -1;
    F(int, b, 0x30) = DIR(BOULE_PH(b)) == -1 ? 0 : 1;
    if (CONTACTS(b) & 2) boule_rebond(b);
}
/* 0x40DB60 : apparition */
static void __fastcall boule_apparaitre(uint8_t *b) {
    jeu_double_prendre(b);
    F(uint16_t, b, 0x7C) = 0;
    VX(BOULE_PH(b)) = 2.0;
    VY(BOULE_PH(b)) = 0.5;
    DIR(BOULE_PH(b)) = (int8_t)F(uint16_t, b, 0x5E);
    DIRV(BOULE_PH(b)) = 1;
    F(int, b, 0x30) = DIR(BOULE_PH(b)) == -1 ? 0 : 1;
}
/* 0x40DC20 : gravité : rebondit sur chaque étage en descendant */
static void __fastcall boule_gravite(uint8_t *b) {
    uint8_t *ph = BOULE_PH(b);
    if (DIRV(ph) == -1) {
        if (VY(ph) <= 0.0) { DIRV(ph) = 1; return; }
        VY(ph) -= 0.3;
        if (VY(ph) < 0.0) VY(ph) = 0.0;
        return;
    }
    int sol = ((const int *)0x004572C8)[F(uint16_t, b, 0x7C)];
    if (Y(b) < sol) { VY(ph) -= -0.3; return; }
    placer_y(ph, sol);
    F(uint16_t, b, 0x7C)++;
    F(int, b, 0x1C) = F(uint16_t, b, 0x7C) * 100 + 0x28;
    boule_son(b);
    boule_rebond(b);
}
/* 0x40DCE0 : contacts avec les joueurs */
static void __fastcall boule_contacts(uint8_t *b) {
    void *coll = F(void *, b, 0x6C);
    for (int p = 0; p < 2; p++) {
        if (!F(void *, b, 0x70 + 4 * p)) continue;
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, F(uint8_t *, b, 0x70 + 4 * p), 0xAC + 4 * i);
            if (!F(int, pr, 0x2C) || !collision(coll, pr)) continue;
            boule_renvoyer(b);
            /* l'original détruit ici le projectile n° p (et non i) du joueur : conservé tel quel */
            detruire_projectile(F(uint8_t *, F(uint8_t *, b, 0x70 + 4 * p), 0xAC + 4 * p));
            boule_son(b);
        }
        uint8_t *j = F(uint8_t *, b, 0x70 + 4 * p);
        if (!F(int, j, 0x2C) || !collision(coll, j)) continue;
        if (CONTACTS(b) & 1) {                                  /* le joueur saute dessus */
            rebond_joueur(F(uint8_t *, b, 0x70 + 4 * p));
            if (DIRV(BOULE_PH(b)) == -1) DIRV(BOULE_PH(b)) = 1;
        } else jeu_joueur_capture(F(uint8_t *, b, 0x70 + 4 * p), 0, 0);
        if (DIRV(BOULE_PH(b)) == 1) boule_son(b);
        boule_renvoyer(b);
    }
}
/* 0x40DBC0 : une image de la boule */
static void __fastcall boule_image(uint8_t *b) {
    if (!F(int, b, 0x2C)) return;
    if (F(uint16_t, b, 0x7E)) { F(uint16_t, b, 0x7E)--; return; }
    boule_gravite(b);
    boule_contacts(b);
    bouger(BOULE_PH(b));
    jeu_anim_avancer(b);
    if (X(b) < -0x30 || X(b) > 0x2B0 || Y(b) > 0x200) ((M0)VT(b)[6])(b);
}

/* --- Objet tenu / poussière (classe 0x42F5E0) : 0x64 propriétaire (un grimpeur),
 *     0x68 physique, 0x6C 1 = tenu par le propriétaire, 0 = petit nuage --- */
static void placer_xy_propre(uint8_t *o, int x) {
    uint8_t *ph = F(uint8_t *, o, 0x28);
    if (ph) placer_x(ph, x); else X(o) = x;
}
static int8_t dir_proprio(uint8_t *p) { uint8_t *ph = F(uint8_t *, p, 0x8C); return ph ? DIR(ph) : 0; }
/* 0x40DF10 : apparition */
static void __fastcall tenu_apparaitre(uint8_t *o) {
    void *mem = nouveau(0x40);
    void *ph = mem ? (jeu_vitesse_construire(mem, (uint32_t)o), mem) : NULL;
    F(void *, o, 0x68) = ph;
    F(void *, o, 0x28) = ph;
    jeu_anim_arreter(o);
    F(uint16_t, o, 0x6C) = F(uint16_t, o, 0x5E);
    uint8_t *p = F(uint8_t *, o, 0x64);
    if (F(uint16_t, o, 0x6C)) { anim_lancer(o, F(uint16_t, F(uint8_t *, p, 0x4C), 8)); return; }
    if (dir_proprio(p) == -1) { placer_xy_propre(o, X(o) - 4); anim_lancer(o, 3); }
    else                      { placer_xy_propre(o, X(o) + 4); anim_lancer(o, 4); }
}
/* 0x40E010 : une image : suit son propriétaire (ou disparaît à la fin du nuage) */
static void __fastcall tenu_image(uint8_t *o) {
    if (!F(int, o, 0x2C)) return;
    if (!F(uint16_t, o, 0x6C)) {
        if (FINI(o)) ((M0)VT(o)[6])(o); else jeu_anim_avancer(o);
        return;
    }
    uint8_t *p = F(uint8_t *, o, 0x64);
    if (p[0x68] == 2 || p[0x68] == 3) { ((M0)VT(o)[6])(o); return; }   /* propriétaire touché */
    uint16_t et = F(uint16_t, F(uint8_t *, p, 0x4C), 8);
    int gauche = dir_proprio(p) == -1;
    anim_lancer(o, gauche ? ((const uint16_t *)0x004572DC)[et] : ((const uint16_t *)0x004572E0)[et]);
    p = F(uint8_t *, o, 0x64);
    uint8_t *ph = F(uint8_t *, o, 0x68);
    placer_x(ph, gauche ? X(p) + 0x20 : X(p) - 0x20);
    placer_y(ph, Y(p) + 0xC);
    jeu_anim_avancer(o);
}

/* --- La cargaison du motard (classe 0x42F2F0) : file droit devant elle en fumant ;
 *     0x68 physique, 0x6C collisions, 0x70/0x74 joueurs, 0x78.. 4 fumées,
 *     0x88 compteur d'images, 0x8C étage --- */
/* 0x4091B0 : apparition */
static void __fastcall cargo_apparaitre(uint8_t *c) {
    jeu_double_prendre(c);
    F(uint16_t, c, 0x8C) = F(uint16_t, c, 0x5E);
    F(int, c, 0x88) = 0;
    F(int, c, 0x1C) = F(uint16_t, c, 0x8C) * 100 + 9;
    F(int, c, 0x30) = DIR(F(uint8_t *, c, 0x68)) == -1 ? 0 : 1;
}
/* 0x409250 : contacts : un projectile s'y écrase ; elle blesse le joueur qui ne lui saute pas dessus */
static void __fastcall cargo_contacts(uint8_t *c) {
    void *coll = F(void *, c, 0x6C);
    for (int p = 0; p < 2; p++) {
        uint8_t *j = F(uint8_t *, c, 0x70 + 4 * p);
        if (!j) continue;
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, j, 0xAC + 4 * i);
            if (!F(int, pr, 0x2C) || !collision(coll, pr)) continue;
            /* l'original détruit le projectile n° p (et non i) du joueur : conservé tel quel */
            detruire_projectile(F(uint8_t *, F(uint8_t *, c, 0x70 + 4 * p), 0xAC + 4 * p));
            return;
        }
        j = F(uint8_t *, c, 0x70 + 4 * p);
        if (!F(int, j, 0x2C) || J_ETAT(j) == 9 || J_BONUS(j) == 4) continue;
        if ((uint16_t)etage_joueur(j) != F(uint16_t, c, 0x8C) || !collision(coll, j)) continue;
        if (CONTACTS(c) & 1) rebond_joueur(F(uint8_t *, c, 0x70 + 4 * p));
        else blesser_joueur(F(uint8_t *, c, 0x70 + 4 * p));
    }
}
/* 0x409320 : fumée toutes les 4 images, derrière elle */
static void __fastcall cargo_fumee(uint8_t *c) {
    if (++F(int, c, 0x88) & 3) return;
    for (int i = 0; i < 4; i++) {
        uint8_t *f = F(uint8_t *, c, 0x78 + 4 * i);
        if (F(int, f, 0x2C)) continue;
        int x = DIR(F(uint8_t *, c, 0x68)) == -1 ? X(c) + 0x2C : X(c) - 0x2C;
        lancer(f, x, Y(c) + 0xC, 1);
        return;
    }
}
/* 0x409200 : une image : avance ; disparaît hors de l'écran */
static void __fastcall cargo_image(uint8_t *c) {
    if (!F(int, c, 0x2C)) return;
    uint8_t *ph = F(uint8_t *, c, 0x68);
    jeu_vitesse_dx(ph, VX(ph));
    if (X(c) < -0x30 || X(c) > 0x2A0) { ((M0)VT(c)[6])(c); return; }
    cargo_contacts(c);
    jeu_anim_avancer(c);
    cargo_fumee(c);
}

/* --- L'étincelle (classe 0x42F610, et 0x42F640 quand elle est lancée par un grimpeur) :
 *     court sur un étage, monte ou descend le long des murs, et électrocute (emporte) le joueur.
 *     0x64 physique, 0x68 collisions, 0x6C/0x70 joueurs, 0x74 sons, 0x78 durée de vie,
 *     0x7C étage, 0x7E étage visé, 0x80 0 = court, 1 = longe le mur, 0x84 lanceur --- */
#define ETINC_MODE(o)        F(uint8_t, o, 0x80)   /* 0 = court, 1 = longe le mur */
#define ET_PH(o) F(uint8_t *, o, 0x64)
/* 0x40E250 : apparition */
static void __fastcall etinc_apparaitre(uint8_t *o) {
    void *mem = nouveau(0x40);
    void *ph = mem ? (jeu_vitesse_construire(mem, (uint32_t)o), mem) : NULL;
    F(void *, o, 0x64) = ph;
    F(void *, o, 0x28) = ph;
    mem = nouveau(0xC);
    F(void *, o, 0x68) = mem ? (jeu_zone_construire(mem, (uint32_t)o, (uint32_t)F(void *, o, 0x64)), mem) : NULL;
    DIRV(ET_PH(o)) = 1;
    VY(ET_PH(o)) = 4.0;
    ETINC_MODE(o) = 1;
    F(uint16_t, o, 0x7E) = 0;
    F(uint16_t, o, 0x7C) = 0;
    F(int, o, 0x1C) = 30;
    F(int, o, 0x78) = 900;
    jeu_anim_arreter(o);
    anim_lancer(o, 0);
}
/* 0x40E3A0 : court ; au bord de l'écran, choisit un étage au hasard et longe le mur */
static void __fastcall etinc_courir(uint8_t *o) {
    int8_t d = DIR(ET_PH(o));
    if (!((d == -1 && X(o) <= 0x10) || (d == 1 && X(o) >= 0x270))) return;
    VX(ET_PH(o)) = 0.0;
    VY(ET_PH(o)) = 4.0;
    ETINC_MODE(o) = 1;
    uint32_t r = (uint32_t)hasard();
    r = (uint8_t)(r + bp_temps());                           /* l'original additionne seulement l'octet bas */
    uint16_t vise = (uint16_t)(r & 3), ici = F(uint16_t, o, 0x7C);
    F(uint16_t, o, 0x7E) = vise;
    if (vise > ici) { DIRV(ET_PH(o)) = 1; return; }
    if (vise < ici) { DIRV(ET_PH(o)) = -1; return; }
    VX(ET_PH(o)) = 4.0;                                         /* même étage : repart en courant */
    VY(ET_PH(o)) = 0.0;
    ETINC_MODE(o) = 0;
}
/* 0x40E440 : longe le mur jusqu'à l'étage visé, puis repart dans l'autre sens */
static void __fastcall etinc_mur(uint8_t *o) {
    uint8_t *ph = ET_PH(o);
    int8_t dv = DIRV(ph);
    int h = HAUTEUR_ETAGE[F(uint16_t, o, 0x7E)];
    if (!((dv == -1 && Y(o) <= h) || (dv == 1 && Y(o) >= h))) return;
    DIR(ph) = -DIR(ph);
    VX(ET_PH(o)) = 4.0;
    VY(ET_PH(o)) = 0.0;
    placer_y(ET_PH(o), ((const int *)0x004572E8)[F(uint16_t, o, 0x7E)]);
    F(uint16_t, o, 0x7C) = F(uint16_t, o, 0x7E);
    ETINC_MODE(o) = 0;
    F(int, o, 0x1C) = F(uint16_t, o, 0x7C) * 100 + 30;
}
/* 0x40E4E0 : électrocute le joueur qu'elle touche sur son étage */
static void __fastcall etinc_contacts(uint8_t *o) {
    for (int p = 0; p < 2; p++) {
        uint8_t *j = F(uint8_t *, o, 0x6C + 4 * p);
        if (!j || !F(int, j, 0x2C)) continue;
        if ((uint16_t)etage_joueur(j) != F(uint16_t, o, 0x7C) || J_ETAT(j) == 8) continue;
        if (F(int, j, 0x78) || J_BONUS(j) == 4) continue;           /* clignotant ou invincible */
        if (!collision(F(void *, o, 0x68), j)) continue;
        jeu_joueur_capture(F(uint8_t *, o, 0x6C + 4 * p), 0, 1);
        son(F(void *, o, 0x74), 0x18, X(o));
    }
}
/* 0x40E330 : une image (durée de vie limitée ; clignote pendant les 3 dernières secondes) */
static void __fastcall etinc_image(uint8_t *o) {
    if (!F(int, o, 0x2C)) return;
    int t = --F(int, o, 0x78);
    if (t == 0) { ((M0)VT(o)[6])(o); return; }
    if (t == 180) anim_lancer(o, 1);
    if (ETINC_MODE(o) == 0) etinc_courir(o);
    else if (ETINC_MODE(o) == 1) etinc_mur(o);
    etinc_contacts(o);
    bouger(ET_PH(o));
    jeu_anim_avancer(o);
}
/* 0x40E5E0 : apparition d'une étincelle lancée par un grimpeur (part de son étage, dans son sens) */
static void __fastcall etinc2_apparaitre(uint8_t *o) {
    etinc_apparaitre(o);
    uint8_t *l = F(uint8_t *, o, 0x84);
    uint8_t *lph = F(uint8_t *, l, 0x8C);
    DIR(ET_PH(o)) = lph ? DIR(lph) : 0;
    VX(ET_PH(o)) = 4.0;
    VY(ET_PH(o)) = 0.0;
    ETINC_MODE(o) = 0;
    F(int, o, 0x78) = 600;
    uint16_t f = F(uint16_t, F(uint8_t *, o, 0x84), 0x6E);
    F(uint16_t, o, 0x7E) = f;
    F(uint16_t, o, 0x7C) = f;
    F(int, o, 0x1C) = f * 100 + 30;
}
/* 0x40E660 : une image : disparaît avec son lanceur */
static void __fastcall etinc2_image(uint8_t *o) {
    etinc_image(o);
    if (F(int, o, 0x2C) && !F(int, F(void *, o, 0x84), 0x2C)) ((M0)VT(o)[6])(o);
}

/* =====================================================================
 *  Objet lancé par le grimpeur (classe 0x42F268)
 * =====================================================================
 *  Champs : 0x64 lanceur, 0x68 physique, 0x6C collisions, 0x70/0x74 les deux joueurs,
 *  0x78 phase (0 lancer, 1 en vol, 2 file hors de l'écran).
 *  Animations : 0/1/2/3 selon le sens (0x38 de la physique = -1 vers la gauche).
 */
#define LANCE_PH(o)   F(uint8_t *, o, 0x68)
#define LANCE_COLL(o) F(void *, o, 0x6C)
#define LANCE_PHASE(o) ((o)[0x78])
static void supprimer_objet(void **p) {
    if (*p) { ((void (THISCALL *)(void *, int))VT(*p)[0])(*p, 1); *p = NULL; }
}
/* 0x407D60 : constructeur (scène, image, lanceur, les deux joueurs) */
static uint8_t *THISCALL lance_construire(uint8_t *o, void *s, void *img, void *lanceur, void **joueurs) {
    jeu_sprite_construire(o, s, img, (const void *)0x0043D720);
    F(void *, o, 0x64) = lanceur;
    LANCE_PH(o) = NULL;
    LANCE_COLL(o) = NULL;
    LANCE_PHASE(o) = 0;
    VT(o) = (void **)0x0042F268;
    for (int i = 0; i < 2; i++) F(void *, o, 0x70 + 4 * i) = joueurs[i];
    if (!F(int, o, 0x2C)) F(uint16_t, o, 0xC) = 3;
    F(int, o, 0x10) = 0;
    return o;
}
/* 0x407DF0 : destructeur */
static void __fastcall lance_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F268;
    supprimer_objet((void **)&LANCE_COLL(o));
    supprimer_objet((void **)&LANCE_PH(o));
    jeu_sprite_detruire(o);
}
static uint8_t *THISCALL lance_supprimer(uint8_t *o, uint32_t f) {    /* 0x407DD0 */
    lance_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x407E70 : apparition : crée sa physique (sens repris du lanceur) et ses collisions */
static void __fastcall lance_apparaitre(uint8_t *o) {
    void *ph = nouveau(0x40);
    ph = ph ? ((void *(THISCALL *)(void *, void *))0x00424370)(ph, o) : NULL;
    LANCE_PH(o) = ph;
    F(void *, o, 0x28) = ph;
    void *c = nouveau(0xC);
    LANCE_COLL(o) = c ? ((void *(THISCALL *)(void *, void *, void *))0x00423DC0)(c, o, LANCE_PH(o)) : NULL;
    uint8_t *ph_lanceur = F(uint8_t *, F(uint8_t *, o, 0x64), 0x8C);
    DIR(LANCE_PH(o)) = ph_lanceur ? DIR(ph_lanceur) : 0;
    VX(LANCE_PH(o)) = 0.0;
    LANCE_PHASE(o) = 0;
    jeu_anim_arreter(o);
    anim_lancer(o, DIR(LANCE_PH(o)) == -1 ? 0 : 2);
}
/* 0x407F50 : disparition */
static void __fastcall lance_disparaitre(uint8_t *o) {
    F(void *, o, 0x28) = NULL;
    supprimer_objet((void **)&LANCE_COLL(o));
    supprimer_objet((void **)&LANCE_PH(o));
}
/* 0x408100 : le lanceur est touché : l'objet file tout droit (vitesse 64) jusqu'à sortir de l'écran */
static void __fastcall lance_tomber(uint8_t *o) {
    if (!F(int, o, 0x2C) || LANCE_PHASE(o) == 2) return;
    LANCE_PHASE(o) = 2;
    VX(LANCE_PH(o)) = 64.0;
}
/* 0x408020 : contacts : détruit les projectiles des joueurs, blesse un joueur de son étage */
static void __fastcall lance_contacts(uint8_t *o) {
    uint8_t *lanceur = F(uint8_t *, o, 0x64);
    for (int i = 0; i < 2; i++) {
        uint8_t *j = F(uint8_t *, o, 0x70 + 4 * i);
        if (!j) continue;
        for (int k = 0xAC; k < 0xB8; k += 4) {       /* les 3 projectiles du joueur (vus par le lanceur) */
            uint8_t *pr = F(uint8_t *, JOUEUR(lanceur, i), k);
            if (F(int, pr, 0x2C) && collision(LANCE_COLL(o), pr))
                detruire_projectile(F(uint8_t *, JOUEUR(lanceur, i), k));
        }
        j = F(uint8_t *, o, 0x70 + 4 * i);
        if (!F(int, j, 0x2C)) continue;
        uint16_t etage = ETAGE(j);
        if (F(uint16_t, F(uint8_t *, j, 0x4C), 8) == 2) etage--;   /* à mi-échelle : étage du dessus */
        if (etage == ETAGE(lanceur) && J_ETAT(j) != 9 && collision(LANCE_COLL(o), j))
            blesser_joueur(F(uint8_t *, o, 0x70 + 4 * i));
    }
}
/* 0x407F90 : une image */
static void __fastcall lance_image(uint8_t *o) {
    if (!F(int, o, 0x2C)) return;
    uint8_t etat_lanceur = F(uint8_t *, o, 0x64)[0x68];
    if (etat_lanceur == 2 || etat_lanceur == 3) lance_tomber(o);   /* lanceur touché ou vaincu */
    if (LANCE_PHASE(o) == 0) {
        if (FINI(o)) {                                  /* objet lâché par le lanceur */
            LANCE_PHASE(o) = 1;
            anim_lancer(o, DIR(LANCE_PH(o)) == -1 ? 1 : 3);
        }
    } else if (LANCE_PHASE(o) == 2 && (X(o) < 0 || X(o) > 640)) {
        ((M0)VT(o)[6])(o);                              /* sorti de l'écran : désactivé */
        return;
    }
    lance_contacts(o);
    jeu_vitesse_dx(LANCE_PH(o), VX(LANCE_PH(o)));
    jeu_anim_avancer(o);
}

/* =====================================================================
 *  Véhicule du conducteur (classe 0x42F298) : construction et destruction
 * ===================================================================== */
#define ERREUR_ALLOC(n) jeu_erreur(0x1FB5, n, (const void *)0x004533F8)
/* 0x408130 : constructeur (scène, ressources du niveau, sons, conducteur) */
static uint8_t *THISCALL v_construire(uint8_t *v, void *s, uint8_t *res, void *sons, void *conducteur) {
    ((void *(THISCALL *)(void *, void *, void *, const void *, void *))0x004017B0)
        (v, s, F(void *, res, 0x10), (const void *)0x0043AF78, F(void *, res, 0x210));
    V_PH(v) = NULL;
    F(void *, v, 0x6C) = NULL;
    V_COND(v) = conducteur;
    V_CARGO(v) = NULL;
    F(void *, v, 0x88) = sons;
    F(int, v, 0x8C) = F(int, v, 0x90) = F(int, v, 0x94) = F(int, v, 0x98) = F(int, v, 0xA0) = 0;
    V_ETAGE(v) = 0;
    V_ETAT(v) = V_PHASE(v) = 0;
    v[0xA8] = 1;
    v[0xA9] = 0;
    VT(v) = (void **)0x0042F298;
    void *p = nouveau(0x40);
    p = p ? ((void *(THISCALL *)(void *, void *))0x00424370)(p, v) : NULL;
    V_PH(v) = p;
    if (!p) ERREUR_ALLOC(1); else F(void *, v, 0x28) = p;
    p = nouveau(0xC);
    p = p ? ((void *(THISCALL *)(void *, void *, void *))0x00423DC0)(p, v, V_PH(v)) : NULL;
    F(void *, v, 0x6C) = p;
    if (!p) ERREUR_ALLOC(2);
    for (int i = 0; i < 4; i++) {                       /* 4 nuages de fumée */
        p = nouveau(0x68);
        p = p ? ((void *(THISCALL *)(void *, void *, void *))0x00418B70)(p, s, F(void *, res, 0xE4)) : NULL;
        F(void *, v, 0x74 + 4 * i) = p;
        if (!p) ERREUR_ALLOC(3);
    }
    p = nouveau(0x6C);                                  /* la cargaison */
    p = p ? ((void *(THISCALL *)(void *, void *, void *, const void *, int))0x00403E20)
            (p, s, F(void *, res, 0x128), (const void *)0x0043B0A8, 0) : NULL;
    V_CARGO(v) = p;
    if (!p) ERREUR_ALLOC(4);
    return v;
}
/* 0x408370 : destructeur */
static void __fastcall v_detruire(uint8_t *v) {
    VT(v) = (void **)0x0042F298;
    supprimer_objet((void **)&V_CARGO(v));
    for (int i = 0; i < 4; i++) supprimer_objet((void **)(v + 0x74 + 4 * i));
    supprimer_objet((void **)(v + 0x6C));
    supprimer_objet((void **)&V_PH(v));
    jeu_double_detruire(v);
}
static uint8_t *THISCALL v_supprimer(uint8_t *v, uint32_t f) {        /* 0x408350 */
    v_detruire(v);
    if (f & 1) liberer(v);
    return v;
}

/* =====================================================================
 *  Constructeurs et destructeurs (cargaison 0x42F2F0, base de la famille 0x42F320)
 * ===================================================================== */
#define sprite2_construire(o, s, img, desc, pal) \
    ((void *(THISCALL *)(void *, void *, void *, const void *, void *))0x004017B0)(o, s, img, (const void *)(desc), pal)
#define sprite2_detruire(o) jeu_double_detruire(o)
static void *nouvelle_physique(void *o) {
    void *p = nouveau(0x40);
    return p ? ((void *(THISCALL *)(void *, void *))0x00424370)(p, o) : NULL;
}
static void *nouvelles_collisions(void *o, void *ph) {
    void *c = nouveau(0xC);
    return c ? ((void *(THISCALL *)(void *, void *, void *))0x00423DC0)(c, o, ph) : NULL;
}
static void *nouvelle_fumee(void *s, void *img) {
    void *f = nouveau(0x68);
    return f ? ((void *(THISCALL *)(void *, void *, void *))0x00418B70)(f, s, img) : NULL;
}
/* 0x408FA0 : cargaison (scène, ressources du niveau, joueurs) */
static uint8_t *THISCALL cargo_construire(uint8_t *c, void *s, uint8_t *res, void **joueurs) {
    sprite2_construire(c, s, F(void *, res, 0x34), 0x0043A498, F(void *, res, 0x234));
    F(void *, c, 0x68) = F(void *, c, 0x6C) = NULL;
    F(int, c, 0x88) = 0;
    F(uint16_t, c, 0x8C) = 0;
    VT(c) = (void **)0x0042F2F0;
    for (int i = 0; i < 2; i++) F(void *, c, 0x70 + 4 * i) = joueurs[i];
    for (int i = 0; i < 4; i++) {
        void *f = nouvelle_fumee(s, F(void *, res, 0xE4));
        F(void *, c, 0x78 + 4 * i) = f;
        if (!f) jeu_erreur(0x1FB6, 1, (const void *)0x004533F8);
    }
    F(void *, c, 0x68) = nouvelle_physique(c);
    F(void *, c, 0x28) = F(void *, c, 0x68);
    F(void *, c, 0x6C) = nouvelles_collisions(c, F(void *, c, 0x68));
    anim_lancer(c, 1);
    return c;
}
/* 0x409120 : destructeur */
static void __fastcall cargo_detruire(uint8_t *c) {
    VT(c) = (void **)0x0042F2F0;
    for (int i = 0; i < 4; i++) supprimer_objet((void **)(c + 0x78 + 4 * i));
    F(void *, c, 0x28) = NULL;
    supprimer_objet((void **)(c + 0x6C));
    supprimer_objet((void **)(c + 0x68));
    sprite2_detruire(c);
}
static uint8_t *THISCALL cargo_supprimer(uint8_t *c, uint32_t f) {     /* 0x409100 */
    cargo_detruire(c);
    if (f & 1) liberer(c);
    return c;
}
/* 0x4093A0 : ennemi de la famille (scène, joueurs, ressources du niveau, sons, variante).
 * La variante choisit l'image (table 0x456DA8), la description (0x456DC8) et la vie (0x456DB8) ;
 * la variante 5 prend ensuite les couleurs de la variante 3. */
static uint8_t *THISCALL famille_construire(uint8_t *e, void *s, void **joueurs, uint8_t *res,
                                             void *sons, int32_t variante) {
    int v = (int8_t)variante;
    uint16_t img = ((const uint16_t *)0x00456DA8)[v];
    sprite2_construire(e, s, F(void *, res, 4 + img * 4), ((const uint32_t *)0x00456DC8)[v],
                       F(void *, res, 0x204 + img * 4));
    e[0x6A] = (uint8_t)v;
    ETAT(e) = PHASE(e) = 0;
    SONS(e) = sons;
    VIE(e) = ((const uint16_t *)0x00456DB8)[v];
    ETAGE(e) = 0;
    F(uint16_t, e, 0x70) = 0;
    MINUTEUR(e) = 0;
    CLIGNO(e) = 0;
    EN_L_AIR(e) = SOL_VISE(e) = 0;
    PH(e) = NULL;
    F(void *, e, 0x90) = F(void *, e, 0x94) = NULL;
    VT(e) = (void **)0x0042F320;
    for (int i = 0; i < 2; i++) JOUEUR(e, i) = joueurs[i];
    void *fx = nouveau(0x6C);                           /* effet visuel des coups */
    fx = fx ? ((void *(THISCALL *)(void *, void *, void *, const void *, int))0x00403E20)
             (fx, s, F(void *, res, 0x54), (const void *)0x004378E8, 1) : NULL;
    F(void *, e, 0x94) = fx;
    ((M1)VT(fx)[1])(fx, 3);
    F(int, fx, 0x1C) = 10;
    F(int, fx, 0x10) = 0;
    if ((int8_t)variante == 5) e[0x6A] = 3;
    return e;
}
/* 0x409510 : destructeur */
static void __fastcall famille_detruire(uint8_t *e) {
    VT(e) = (void **)0x0042F320;
    supprimer_objet((void **)(e + 0x90));
    supprimer_objet((void **)&PH(e));
    supprimer_objet((void **)(e + 0x94));
    sprite2_detruire(e);
}
static uint8_t *THISCALL famille_supprimer(uint8_t *e, uint32_t f) {   /* 0x4094F0 */
    famille_detruire(e);
    if (f & 1) liberer(e);
    return e;
}

/* 0x409F90 : le conducteur (scène, ressources, joueurs, sons) crée aussi son véhicule */
static uint8_t *THISCALL c_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    famille_construire(e, s, joueurs, res, sons, 0);
    VEHICULE(e) = NULL;
    VT(e) = (void **)0x0042F380;
    void *v = nouveau(0xAC);
    VEHICULE(e) = v ? v_construire(v, s, res, sons, e) : NULL;
    if (!VEHICULE(e)) jeu_erreur(0x1FA6, 1, (const void *)0x004533F8);
    return e;
}
static void __fastcall c_detruire(uint8_t *e) {                       /* 0x40A070 */
    VT(e) = (void **)0x0042F380;
    supprimer_objet((void **)&VEHICULE(e));
    famille_detruire(e);
}
static uint8_t *THISCALL c_supprimer(uint8_t *e, uint32_t f) {         /* 0x40A050 */
    c_detruire(e);
    if (f & 1) liberer(e);
    return e;
}

#define ERREUR_CREATION(code, n) jeu_erreur(code, n, (const void *)0x004533F8)
/* 0x40A3E0 : le costaud (scène, ressources, joueurs, sons) et ses 4 débris */
static uint8_t *THISCALL k_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    famille_construire(e, s, joueurs, res, sons, 1);
    e[0xAC] = 1;
    F(int, e, 0xA8) = 0;
    e[0xAD] = 0;
    VT(e) = (void **)0x0042F3C8;
    for (int i = 0; i < 4; i++) {
        void *f = nouvelle_fumee(s, F(void *, res, 0xE4));
        F(void *, e, 0xB0 + 4 * i) = f;
        if (!f) ERREUR_CREATION(0x1FA7, 1);
    }
    return e;
}
static void __fastcall k_detruire(uint8_t *e) {                       /* 0x40A4F0 */
    VT(e) = (void **)0x0042F3C8;
    for (int i = 0; i < 4; i++) supprimer_objet((void **)(e + 0xB0 + 4 * i));
    famille_detruire(e);
}
static uint8_t *THISCALL k_supprimer(uint8_t *e, uint32_t f) {         /* 0x40A4D0 */
    k_detruire(e);
    if (f & 1) liberer(e);
    return e;
}
/* 0x40AD20 : le sauteur (scène, ressources, joueurs, sons), ses 2 projectiles et 4 débris */
static uint8_t *THISCALL s_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    famille_construire(e, s, joueurs, res, sons, 2);
    e[0xA8] = 1;
    e[0xA9] = 0;
    F(int, e, 0xAC) = F(int, e, 0xB0) = 0;
    VT(e) = (void **)0x0042F410;
    for (int i = 0; i < 2; i++) {
        void *p = nouveau(0x74);
        p = p ? ((void *(THISCALL *)(void *, void *, void *, void *))0x00411960)(p, s, F(void *, res, 0xE8), e) : NULL;
        F(void *, e, 0xB4 + 4 * i) = p;
        if (!p) ERREUR_CREATION(0x1FA8, 1);
    }
    for (int i = 0; i < 4; i++) {
        void *f = nouvelle_fumee(s, F(void *, res, 0xE4));
        F(void *, e, 0xBC + 4 * i) = f;
        if (!f) ERREUR_CREATION(0x1FA8, 2);
    }
    return e;
}
static void __fastcall s_detruire(uint8_t *e) {                       /* 0x40AE90 */
    VT(e) = (void **)0x0042F410;
    for (int i = 0; i < 4; i++) supprimer_objet((void **)(e + 0xBC + 4 * i));
    for (int i = 0; i < 2; i++) supprimer_objet((void **)(e + 0xB4 + 4 * i));
    famille_detruire(e);
}
static uint8_t *THISCALL s_supprimer(uint8_t *e, uint32_t f) {         /* 0x40AE70 */
    s_detruire(e);
    if (f & 1) liberer(e);
    return e;
}

/* 0x40BC00 : le grimpeur (scène, ressources, joueurs, sons, variante) avec son appui (0xA8),
 * l'objet qu'il lance (0xAC) et 3 objets qu'il lâche (0xB0..0xB8) */
static uint8_t *THISCALL g_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons, int variante) {
    famille_construire(e, s, joueurs, res, sons, variante);
    F(void *, e, 0xA8) = F(void *, e, 0xAC) = NULL;
    F(int, e, 0xBC) = F(int, e, 0xC0) = 0;
    e[0xC4] = 1;
    e[0xC5] = 0;
    F(uint16_t, e, 0xC6) = 0;
    F(uint16_t, e, 0xC8) = 0xFFFF;
    VT(e) = (void **)0x0042F4A0;
    for (int i = 0; i < 3; i++) F(void *, e, 0xB0 + 4 * i) = NULL;
    void *p = nouveau(0x70);
    p = p ? ((void *(THISCALL *)(void *, void *, void *, void *))0x0040DE40)(p, s, F(void *, res, 0x108), e) : NULL;
    F(void *, e, 0xA8) = p;
    if (!p) ERREUR_CREATION(0x1FA9, 1);
    p = nouveau(0x7C);
    p = p ? lance_construire(p, s, F(void *, res, 0xFC), e, joueurs) : NULL;
    F(void *, e, 0xAC) = p;
    if (!p) ERREUR_CREATION(0x1FA9, 2);
    for (int i = 0; i < 3; i++) {
        p = nouveau(0x88);
        p = p ? ((void *(THISCALL *)(void *, void *, void *, void *, void *, void *))0x0040E570)
                (p, s, F(void *, res, 0x100), sons, e, joueurs) : NULL;
        F(void *, e, 0xB0 + 4 * i) = p;
        if (!p) ERREUR_CREATION(0x1FA9, 3);
    }
    return e;
}
static void __fastcall g_detruire(uint8_t *e) {                       /* 0x40BE00 */
    VT(e) = (void **)0x0042F4A0;
    for (int i = 0; i < 3; i++) supprimer_objet((void **)(e + 0xB0 + 4 * i));
    supprimer_objet((void **)(e + 0xAC));
    supprimer_objet((void **)(e + 0xA8));
    famille_detruire(e);
}
static uint8_t *THISCALL g_supprimer(uint8_t *e, uint32_t f) {         /* 0x40BDE0 */
    g_detruire(e);
    if (f & 1) liberer(e);
    return e;
}
/* 0x40B990 : les jumeaux : un grimpeur (variante 3) qui crée son frère (variante 5) en 0xCC */
static uint8_t *THISCALL jumeaux_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    g_construire(e, s, res, joueurs, sons, 3);
    F(void *, e, 0xCC) = NULL;
    F(uint16_t, e, 0xD0) = 0;
    VT(e) = (void **)0x0042F458;
    void *p = nouveau(0xCC);
    p = p ? g_construire(p, s, res, joueurs, sons, 5) : NULL;
    F(void *, e, 0xCC) = p;
    if (!p) ERREUR_CREATION(0x1FA9, 1);
    return e;
}
static void __fastcall jumeaux_detruire(uint8_t *e) {                 /* 0x40BA80 */
    VT(e) = (void **)0x0042F458;
    supprimer_objet((void **)(e + 0xCC));
    g_detruire(e);
}
static uint8_t *THISCALL jumeaux_supprimer(uint8_t *e, uint32_t f) {   /* 0x40BA60 */
    jumeaux_detruire(e);
    if (f & 1) liberer(e);
    return e;
}
/* 0x40C500 : ennemi volant (scène, ressources, joueurs, sons) et ses objets */
static uint8_t *THISCALL b_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    famille_construire(e, s, joueurs, res, sons, 4);
    VT(e) = (void **)0x0042F4E8;
    F(int, e, 0xA8) = F(int, e, 0xAC) = 0;
    F(int, e, 0x10) = 0;
    void *img = F(void *, res, 0x11C);
    void *p = nouveau(0x74);
    p = p ? ((void *(THISCALL *)(void *, void *, void *, void *, void *))0x00411D30)(p, s, img, SONS(e), e) : NULL;
    F(void *, e, 0xB0) = p;
    if (!p) ERREUR_CREATION(0x1FAA, 1);
    for (int i = 0; i < 2; i++) {
        p = nouveau(0x74);
        p = p ? ((void *(THISCALL *)(void *, void *, void *, void *))0x0040CF40)(p, s, img, e) : NULL;
        F(void *, e, 0xB4 + 4 * i) = p;
        if (!p) ERREUR_CREATION(0x1FAA, 2);
        p = nouveau(0x8C);
        p = p ? ((void *(THISCALL *)(void *, void *, void *, void *, void *))0x00412270)(p, s, img, SONS(e), e + 0x84) : NULL;
        F(void *, e, 0xBC + 4 * i) = p;
        if (!p) ERREUR_CREATION(0x1FAA, 3);
    }
    return e;
}
static void __fastcall b_detruire(uint8_t *e) {                       /* 0x40C6D0 */
    VT(e) = (void **)0x0042F4E8;
    jeu_pal_anim_retirer(SCENE(e), (uint32_t)PALETTE_A[F(uint16_t, e, 0x70)], 0);   /* couleurs normales */
    jeu_pal_anim_retirer(SCENE(e), (uint32_t)PALETTE_B[F(uint16_t, e, 0x70)], 0);
    supprimer_objet((void **)(e + 0xB0));
    for (int i = 0; i < 2; i++) {
        supprimer_objet((void **)(e + 0xB4 + 4 * i));
        supprimer_objet((void **)(e + 0xBC + 4 * i));
    }
    famille_detruire(e);
}
static uint8_t *THISCALL b_supprimer(uint8_t *e, uint32_t f) {         /* 0x40C6B0 */
    b_detruire(e);
    if (f & 1) liberer(e);
    return e;
}

/* 0x40CF40 : une main de l'ennemi volant (scène, image, propriétaire) */
static uint8_t *THISCALL main_construire(uint8_t *m, void *s, void *img, void *proprio) {
    jeu_sprite_construire(m, s, img, (const void *)0x0043C8F8);
    F(void *, m, 0x64) = NULL;
    F(int, m, 0x6C) = 0;
    m[0x70] = 0;
    F(int, m, 0x10) = 0;
    F(void *, m, 0x68) = proprio;
    VT(m) = (void **)0x0042F538;
    return m;
}
static void __fastcall main_detruire(uint8_t *m) {                    /* 0x40CFA0 */
    VT(m) = (void **)0x0042F538;
    supprimer_objet((void **)(m + 0x64));
    jeu_sprite_detruire(m);
}
static uint8_t *THISCALL main_supprimer(uint8_t *m, uint32_t f) {      /* 0x40CF80 */
    main_detruire(m);
    if (f & 1) liberer(m);
    return m;
}
/* 0x40D0D0 : l'oiseau (scène, joueurs, ressources du niveau, sons) */
static uint8_t *THISCALL o_construire(uint8_t *o, void *s, void **joueurs, uint8_t *res, void *sons) {
    sprite2_construire(o, s, F(void *, res, 0x38), 0x0043DF50, F(void *, res, 0x238));
    OIS_SONS(o) = sons;
    o[0x68] = o[0x69] = 0;
    OIS_ETAGE(o) = 0;
    F(int, o, 0x6C) = F(int, o, 0x70) = F(int, o, 0x74) = F(int, o, 0x7C) = 0;
    OIS_PH(o) = NULL;
    F(void *, o, 0x8C) = F(void *, o, 0x90) = NULL;
    F(int, o, 0xA4) = 0;
    VT(o) = (void **)0x0042F568;
    for (int i = 0; i < 2; i++) F(void *, o, 0x80 + 4 * i) = joueurs[i];
    OIS_PH(o) = nouvelle_physique(o);
    if (!OIS_PH(o)) ERREUR_CREATION(0x1FBB, 1); else F(void *, o, 0x28) = OIS_PH(o);
    F(void *, o, 0x8C) = nouvelles_collisions(o, OIS_PH(o));
    if (!F(void *, o, 0x8C)) ERREUR_CREATION(0x1FBB, 2);
    for (int i = 0; i < 4; i++) {
        void *f = nouvelle_fumee(s, F(void *, res, 0xE4));
        F(void *, o, 0x94 + 4 * i) = f;
        if (!f) ERREUR_CREATION(0x1FBB, 3);
    }
    void *fx = nouveau(0x6C);                           /* effet visuel des coups */
    fx = fx ? ((void *(THISCALL *)(void *, void *, void *, const void *, int))0x00403E20)
             (fx, s, F(void *, res, 0x54), (const void *)0x004378E8, 1) : NULL;
    F(void *, o, 0x90) = fx;
    if (!fx) ERREUR_CREATION(0x1FBB, 4);
    else {
        ((M1)VT(fx)[1])(fx, 3);
        F(int, fx, 0x1C) = 10;
        F(int, fx, 0x10) = 0;
    }
    return o;
}
static void __fastcall o_detruire(uint8_t *o) {                       /* 0x40D340 */
    VT(o) = (void **)0x0042F568;
    for (int i = 0; i < 4; i++) supprimer_objet((void **)(o + 0x94 + 4 * i));
    F(void *, o, 0x28) = NULL;
    supprimer_objet((void **)(o + 0x90));
    supprimer_objet((void **)(o + 0x8C));
    supprimer_objet((void **)&OIS_PH(o));
    sprite2_detruire(o);
}
static uint8_t *THISCALL o_supprimer(uint8_t *o, uint32_t f) {         /* 0x40D320 */
    o_detruire(o);
    if (f & 1) liberer(o);
    return o;
}

/* 0x40D980 : la boule (scène, ressources du niveau, sons, joueurs) */
static uint8_t *THISCALL boule_construire(uint8_t *b, void *s, uint8_t *res, void *sons, void **joueurs) {
    sprite2_construire(b, s, F(void *, res, 0x44), 0x0043D978, F(void *, res, 0x244));
    F(void *, b, 0x78) = sons;
    BOULE_PH(b) = NULL;
    F(void *, b, 0x6C) = NULL;
    F(uint16_t, b, 0x7C) = F(uint16_t, b, 0x7E) = 0;
    VT(b) = (void **)0x0042F598;
    for (int i = 0; i < 2; i++) F(void *, b, 0x70 + 4 * i) = joueurs[i];
    BOULE_PH(b) = nouvelle_physique(b);
    if (!BOULE_PH(b)) ERREUR_CREATION(0x1FB7, 1); else F(void *, b, 0x28) = BOULE_PH(b);
    F(void *, b, 0x6C) = nouvelles_collisions(b, BOULE_PH(b));
    if (!F(void *, b, 0x6C)) ERREUR_CREATION(0x1FB7, 2);
    F(int, b, 0x10) = 0;
    F(int, b, 0x1C) = F(uint16_t, b, 0x7C) * 100 + 40;          /* profondeur d'affichage */
    anim_lancer(b, 0);
    return b;
}
static void __fastcall boule_detruire(uint8_t *b) {                   /* 0x40DAF0 */
    VT(b) = (void **)0x0042F598;
    F(void *, b, 0x28) = NULL;
    supprimer_objet((void **)(b + 0x6C));
    supprimer_objet((void **)&BOULE_PH(b));
    sprite2_detruire(b);
}
static uint8_t *THISCALL boule_supprimer(uint8_t *b, uint32_t f) {     /* 0x40DAD0 */
    boule_detruire(b);
    if (f & 1) liberer(b);
    return b;
}
/* 0x40DE40 : objet tenu (scène, image, propriétaire) */
static uint8_t *THISCALL tenu_construire(uint8_t *o, void *s, void *img, void *proprio) {
    jeu_sprite_construire(o, s, img, (const void *)0x0043C528);
    F(void *, o, 0x64) = proprio;
    F(void *, o, 0x68) = NULL;
    F(uint16_t, o, 0x6C) = 0;
    VT(o) = (void **)0x0042F5E0;
    if (!F(int, o, 0x2C)) F(uint16_t, o, 0xC) = 3;
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall tenu_detruire(uint8_t *o) {                    /* 0x40DEB0 */
    VT(o) = (void **)0x0042F5E0;
    supprimer_objet((void **)(o + 0x68));
    jeu_sprite_detruire(o);
}
static uint8_t *THISCALL tenu_supprimer(uint8_t *o, uint32_t f) {      /* 0x40DE90 */
    tenu_detruire(o);
    if (f & 1) liberer(o);
    return o;
}

/* 0x40E150 : l'étincelle (scène, image, sons, joueurs) */
static uint8_t *THISCALL etinc_construire(uint8_t *o, void *s, void *img, void *sons, void **joueurs) {
    jeu_sprite_construire(o, s, img, (const void *)0x0043D830);
    ET_PH(o) = NULL;
    F(void *, o, 0x68) = NULL;
    F(void *, o, 0x74) = sons;
    F(int, o, 0x78) = 0;
    F(uint16_t, o, 0x7C) = F(uint16_t, o, 0x7E) = 0;
    o[0x80] = 0;
    VT(o) = (void **)0x0042F610;
    for (int i = 0; i < 2; i++) F(void *, o, 0x6C + 4 * i) = joueurs[i];
    return o;
}
static void __fastcall etinc_detruire(uint8_t *o) {                   /* 0x40E1D0 */
    VT(o) = (void **)0x0042F610;
    supprimer_objet((void **)(o + 0x68));
    supprimer_objet((void **)&ET_PH(o));
    jeu_sprite_detruire(o);
}
static uint8_t *THISCALL etinc_supprimer(uint8_t *o, uint32_t f) {     /* 0x40E1B0 */
    etinc_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x40E570 : l'étincelle lancée par un grimpeur (scène, image, sons, lanceur, joueurs) */
static uint8_t *THISCALL etinc2_construire(uint8_t *o, void *s, void *img, void *sons, void *lanceur, void **joueurs) {
    etinc_construire(o, s, img, sons, joueurs);
    VT(o) = (void **)0x0042F640;
    F(void *, o, 0x84) = lanceur;
    return o;
}
static uint8_t *THISCALL etinc2_supprimer(uint8_t *o, uint32_t f) {    /* 0x40E5B0 */
    etinc_detruire(o);                                  /* 0x40E5D0 n'est qu'un saut vers 0x40E1D0 */
    if (f & 1) liberer(o);
    return o;
}

void ennemis2_install(void (*hook)(uint32_t, void *)) {
    /* code commun */
    hook(0x00409F10, (void *)contact_x);
    hook(0x00409F50, (void *)contact_y);
    hook(0x00409EE0, (void *)effet);
    hook(0x00409C00, (void *)viser);
    hook(0x00409AB0, (void *)choisir_joueur);
    hook(0x004099C0, (void *)gravite);
    hook(0x00409780, (void *)subir);
    hook(0x004098E0, (void *)etat_attente);
    hook(0x00409930, (void *)etat_touche);
    hook(0x00409990, (void *)etat_vaincu);
    hook(0x00409C70, (void *)contacts);
    hook(0x00409E60, (void *)apres);
    hook(0x004096F0, (void *)ennemi_image);
    hook(0x004095A0, (void *)apparaitre);
    hook(0x004096B0, (void *)disparaitre);
    /* véhicule */
    hook(0x00408410, (void *)v_apparaitre);
    hook(0x004084A0, (void *)v_rouler);
    hook(0x004084D0, (void *)v_deposer);
    hook(0x00408570, (void *)v_monter);
    hook(0x004085A0, (void *)v_descendre);
    hook(0x004085D0, (void *)v_detruit);
    hook(0x004086A0, (void *)v_etat_rouler);
    hook(0x00408710, (void *)v_etat_pause);
    hook(0x00408780, (void *)v_etat_deposer);
    hook(0x004088F0, (void *)v_etat_monter);
    hook(0x00408AC0, (void *)v_etat_descendre);
    hook(0x00408C50, (void *)v_etat_detruit);
    hook(0x00408D10, (void *)v_contacts);
    hook(0x00408E80, (void *)v_bords);
    hook(0x00408EF0, (void *)v_fumee);
    hook(0x00408610, (void *)v_image);
    /* objet lancé par le grimpeur */
    hook(0x00407D60, (void *)lance_construire);
    hook(0x00407DF0, (void *)lance_detruire);
    hook(0x00407DD0, (void *)lance_supprimer);
    hook(0x00407E70, (void *)lance_apparaitre);
    hook(0x00407F50, (void *)lance_disparaitre);
    hook(0x00408100, (void *)lance_tomber);
    hook(0x00408020, (void *)lance_contacts);
    hook(0x00407F90, (void *)lance_image);
    /* constructeurs */
    hook(0x00408FA0, (void *)cargo_construire);
    hook(0x00409120, (void *)cargo_detruire);
    hook(0x00409100, (void *)cargo_supprimer);
    hook(0x004093A0, (void *)famille_construire);
    hook(0x00409510, (void *)famille_detruire);
    hook(0x004094F0, (void *)famille_supprimer);
    hook(0x00409F90, (void *)c_construire);
    hook(0x0040A070, (void *)c_detruire);
    hook(0x0040A050, (void *)c_supprimer);
    hook(0x0040A3E0, (void *)k_construire);
    hook(0x0040A4F0, (void *)k_detruire);
    hook(0x0040A4D0, (void *)k_supprimer);
    hook(0x0040AD20, (void *)s_construire);
    hook(0x0040AE90, (void *)s_detruire);
    hook(0x0040AE70, (void *)s_supprimer);
    hook(0x0040BC00, (void *)g_construire);
    hook(0x0040BE00, (void *)g_detruire);
    hook(0x0040BDE0, (void *)g_supprimer);
    hook(0x0040B990, (void *)jumeaux_construire);
    hook(0x0040BA80, (void *)jumeaux_detruire);
    hook(0x0040BA60, (void *)jumeaux_supprimer);
    hook(0x0040C500, (void *)b_construire);
    hook(0x0040C6D0, (void *)b_detruire);
    hook(0x0040C6B0, (void *)b_supprimer);
    hook(0x0040CF40, (void *)main_construire);
    hook(0x0040CFA0, (void *)main_detruire);
    hook(0x0040CF80, (void *)main_supprimer);
    hook(0x0040D0D0, (void *)o_construire);
    hook(0x0040D340, (void *)o_detruire);
    hook(0x0040D320, (void *)o_supprimer);
    hook(0x0040D980, (void *)boule_construire);
    hook(0x0040DAF0, (void *)boule_detruire);
    hook(0x0040DAD0, (void *)boule_supprimer);
    hook(0x0040DE40, (void *)tenu_construire);
    hook(0x0040DEB0, (void *)tenu_detruire);
    hook(0x0040DE90, (void *)tenu_supprimer);
    hook(0x0040E150, (void *)etinc_construire);
    hook(0x0040E1D0, (void *)etinc_detruire);
    hook(0x0040E1B0, (void *)etinc_supprimer);
    hook(0x0040E570, (void *)etinc2_construire);
    hook(0x0040E5B0, (void *)etinc2_supprimer);
    /* véhicule : construction */
    hook(0x00408130, (void *)v_construire);
    hook(0x00408370, (void *)v_detruire);
    hook(0x00408350, (void *)v_supprimer);
    /* conducteur */
    hook(0x0040A2F0, (void *)c_suivre);
    hook(0x0040A160, (void *)c_remonter);
    hook(0x0040A110, (void *)c_action);
    hook(0x0040A280, (void *)c_touche);
    hook(0x0040A0E0, (void *)c_apparaitre);
    hook(0x0040A3B0, (void *)c_subir);
    /* costaud */
    hook(0x0040ACD0, (void *)k_debris);
    hook(0x0040A5C0, (void *)k_preparer_charge);
    hook(0x0040A610, (void *)k_grand_saut);
    hook(0x0040A670, (void *)k_frapper);
    hook(0x0040A680, (void *)k_monter);
    hook(0x0040A6E0, (void *)k_descendre);
    hook(0x0040A750, (void *)k_changer_etage);
    hook(0x0040A790, (void *)k_decider);
    hook(0x0040A850, (void *)k_charge);
    hook(0x0040A910, (void *)k_saut_ecrasant);
    hook(0x0040AAF0, (void *)k_frappe);
    hook(0x0040AB80, (void *)k_saut_monte);
    hook(0x0040AC20, (void *)k_saut_desc);
    hook(0x0040A570, (void *)k_action);
    /* sauteur */
    hook(0x0040B8F0, (void *)s_projectile);
    hook(0x0040B940, (void *)s_debris);
    hook(0x0040AF80, (void *)s_preparer_tir);
    hook(0x0040AFE0, (void *)s_preparer_tir_vertical);
    hook(0x0040B010, (void *)s_partir);
    hook(0x0040B070, (void *)s_attente);
    hook(0x0040B0B0, (void *)s_decider);
    hook(0x0040B140, (void *)s_descendre_choix);
    hook(0x0040B1E0, (void *)s_premier_bond);
    hook(0x0040B260, (void *)s_rebonds);
    hook(0x0040B3A0, (void *)s_saut_monte);
    hook(0x0040B4E0, (void *)s_saut_desc);
    hook(0x0040B620, (void *)s_derniers_rebonds);
    hook(0x0040B190, (void *)s_deplacement);
    hook(0x0040B710, (void *)s_tir);
    hook(0x0040B7B0, (void *)s_tir_vertical);
    hook(0x0040B840, (void *)s_petit_saut);
    hook(0x0040B8A0, (void *)s_petit_saut_air);
    hook(0x0040B820, (void *)s_phase4);
    hook(0x0040AF40, (void *)s_action);
    /* grimpeur et jumeaux */
    hook(0x0040BEF0, (void *)g_preparer_lancer);
    hook(0x0040BF40, (void *)g_preparer_lacher);
    hook(0x0040BF50, (void *)g_partir);
    hook(0x0040BF80, (void *)g_decider);
    hook(0x0040C000, (void *)g_lancer);
    hook(0x0040C060, (void *)g_lacher);
    hook(0x0040C150, (void *)g_bond);
    hook(0x0040C230, (void *)g_courir);
    hook(0x0040C310, (void *)g_grimper);
    hook(0x0040C410, (void *)g_vers_centre);
    hook(0x0040C470, (void *)g_fin_course);
    hook(0x0040C100, (void *)g_course);
    hook(0x0040BEB0, (void *)g_action);
    hook(0x0040C490, (void *)g_vaincre);
    hook(0x0040BAF0, (void *)jumeaux_apparaitre);
    hook(0x0040BB60, (void *)jumeaux_image);
    /* boss volant */
    hook(0x0040C7A0, (void *)b_apparaitre);
    hook(0x0040C840, (void *)b_disparaitre);
    hook(0x0040C860, (void *)b_subir);
    hook(0x0040C920, (void *)b_chute_sur_joueurs);
    hook(0x0040C9C0, (void *)b_chute_ligne);
    hook(0x0040CA10, (void *)b_couleurs);
    hook(0x0040CA80, (void *)b_attente);
    hook(0x0040CAB0, (void *)b_touche);
    hook(0x0040CAE0, (void *)b_vaincu);
    hook(0x0040CBD0, (void *)b_preparer);
    hook(0x0040CD00, (void *)b_voler);
    hook(0x0040CBA0, (void *)b_action);
    hook(0x0040CDF0, (void *)b_contacts);
    /* objets liés */
    hook(0x0040D000, (void *)main_apparaitre);
    hook(0x0040D070, (void *)main_image);
    hook(0x0040D0B0, (void *)main_envoler);
    hook(0x0040D950, (void *)o_effet);
    hook(0x0040D450, (void *)o_traversee);
    hook(0x0040D400, (void *)o_apparaitre);
    hook(0x0040D420, (void *)o_disparaitre);
    hook(0x0040D6D0, (void *)o_lacher_objet);
    hook(0x0040D740, (void *)o_fiente);
    hook(0x0040D7B0, (void *)o_toucher);
    hook(0x0040D810, (void *)o_contacts);
    hook(0x0040D680, (void *)o_bords);
    hook(0x0040D580, (void *)o_image);
    hook(0x0040DDD0, (void *)boule_rebond);
    hook(0x0040DDF0, (void *)boule_renvoyer);
    hook(0x0040DB60, (void *)boule_apparaitre);
    hook(0x0040DC20, (void *)boule_gravite);
    hook(0x0040DCE0, (void *)boule_contacts);
    hook(0x0040DBC0, (void *)boule_image);
    hook(0x0040DF10, (void *)tenu_apparaitre);
    hook(0x0040E010, (void *)tenu_image);
    hook(0x004091B0, (void *)cargo_apparaitre);
    hook(0x00409250, (void *)cargo_contacts);
    hook(0x00409320, (void *)cargo_fumee);
    hook(0x00409200, (void *)cargo_image);
    hook(0x0040E250, (void *)etinc_apparaitre);
    hook(0x0040E3A0, (void *)etinc_courir);
    hook(0x0040E440, (void *)etinc_mur);
    hook(0x0040E4E0, (void *)etinc_contacts);
    hook(0x0040E330, (void *)etinc_image);
    hook(0x0040E5E0, (void *)etinc2_apparaitre);
    hook(0x0040E660, (void *)etinc2_image);
    bp_log("Ennemis (2e famille) : 132 fonctions remplacées");
}
