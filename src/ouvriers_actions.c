/* =====================================================================
 *  Ennemis « ouvriers » : actions propres à chaque type (état 2) - réécriture
 * =====================================================================
 *  Quand un ouvrier a fini sa ronde (état 1), il passe à l'état 2 : son action.
 *  Chaque classe a la sienne, découpée en phases (octet 0x6D) :
 *
 *    classe 0x42F6F8 : fonce sur le joueur le plus proche (charge)
 *    classe 0x42F748 : lance des projectiles vers le joueur (1 à 3 salves)
 *    classe 0x42F798 : au hasard, charge, lance (1 à 5 salves) ou change d'étage
 *    classe 0x42F7E8 : va travailler sur un panneau de son étage ; saute par-dessus
 *                      les projectiles des joueurs ; change parfois d'étage
 *    classe 0x42F838 : traverse l'écran en courant et sème des objets derrière lui
 *
 *  Le hasard utilise toujours rand() du jeu + bp_temps(), dans le même ordre que
 *  l'original, pour que le comportement reste identique.
 *
 *  Champs communs : voir ouvriers.c. Champs utilisés ici :
 *    0x6D phase          0x74 minuteur de charge
 *    0xAC joueur visé (0/1)   0xB0 étage du joueur visé   0xB2 sens vers lui   0xB4 distance
 *  Classes 0x42F748 / 0x42F798 : 0xB8.. projectiles, 0xC4 / 0xCC salves restantes,
 *                                 0xD0 saut en préparation (son au décollage)
 *  Classe 0x42F7E8 : 0xB8 colonne visée (0..7), 0xBC pauses restantes, 0xC0 saut en
 *                    préparation, 0xC4.. panneaux de l'étage [étage][colonne]
 *  Classe 0x42F838 : 0xB8 objet associé, 0xBC.. 4 objets semés, 0xCC compteur d'images
 */
#include "jeu.h"

#define PH(e) F(uint8_t *, e, 0x98)

typedef void (THISCALL *Son2)(void *, uint32_t, int);
typedef void (THISCALL *Deplacer)(void *, double);
typedef int  (THISCALL *Tirer)(void *, int, int, uint32_t, uint32_t);
typedef void (THISCALL *Lancer3)(void *, int, int, uint32_t);

#define anim_lancer(e, n) jeu_anim_lancer(e, n)
#define anim_arret(e)     jeu_anim_arreter(e)
#define deplacer(e)       ((Deplacer)0x004243D0)(PH(e), F(double, PH(e), 0x28))
#define ETAT(e)  ((e)[0x6C])
#define PHASE(e) ((e)[0x6D])
#define X(e)     F(int, e, 0x14)
#define ETAGE(e) O_ETAGE(e)
#define FINI(e)  F(int, e, 0x38)                 /* animation terminée */

static uint32_t tirage(void) { uint32_t r = (uint32_t)hasard(); return r + bp_temps(); }

/* tables du jeu */
#define SOL_TYPE(t, etage) (((const int *)0x00457348)[(etage) + (t) * 4])
#define BASE_AFFICHAGE     ((const int *)0x00457398)
#define CHOIX_798          ((const uint16_t *)0x00457430)   /* 0 rien, 1 charge, 2 tir, 3 étage */
#define CHOIX_7E8          ((const uint16_t *)0x00457440)   /* 1..4 : façon de choisir une colonne */
#define COLONNES_BORD      ((const int *)0x00457450)        /* {0, 7} */
#define X_COLONNE          ((const int *)0x00453420)        /* centre des 8 colonnes */
#define ENNEMIS_ETAGE      ((const int *)0x0045E5A8)        /* nombre d'ennemis actifs par étage */
#define BESOIN_PANNEAU     ((const int *)0x0045EC40)        /* [étage*8+colonne] 0 = rien à faire */

static int etage_joueur(uint8_t *j) {             /* pendant un saut d'étage, compte l'étage du dessus */
    return F(int16_t, F(uint8_t *, j, 0x4C), 8) == 2 ? J_ETAGE(j) - 1 : J_ETAGE(j);
}
static void retourner(uint8_t *e) { F(int, e, 0x30) = (int8_t)PH(e)[0x38] == -1 ? 0 : 1; }
static void son(uint8_t *e, int n) { void *s = O_SONS(e); ((Son2)VT(s)[1])(s, n, X(e)); }
static void repos(uint8_t *e, int anim) { anim_lancer(e, anim); ETAT(e) = 0; }
static int16_t gravite(uint8_t *e) { return ((int16_t (THISCALL *)(void *))VT(e)[18])(e); }
static void ordre_affichage(uint8_t *e) { F(int, e, 0x1C) = BASE_AFFICHAGE[(int8_t)O_TYPE(e)] + ETAGE(e) * 100; }

/* ---------------------------------------------------------------------
 *  Choix du joueur visé
 * --------------------------------------------------------------------- */

/* 0x40FA00 : retient le joueur n : son étage, le sens et la distance pour l'atteindre */
static void THISCALL viser(uint8_t *e, int n) {
    uint8_t *j = F(uint8_t *, e, 0x90 + 4 * n);
    F(int, e, 0xAC) = n;
    F(uint16_t, e, 0xB0) = (uint16_t)etage_joueur(j);
    int dx = X(j) - X(e);
    F(int, e, 0xB4) = dx < 0 ? -dx : dx;
    F(int8_t, e, 0xB2) = dx < 0 ? -1 : 1;
}

/* 0x40F8B0 : choisit le joueur à viser (0 = aucun joueur présent).
 * Priorité à l'étage le plus proche ; à égalité d'étage, l'original prend le joueur le
 * PLUS ÉLOIGNÉ horizontalement (comportement d'origine, conservé tel quel). */
static int __fastcall choisir_joueur(uint8_t *e) {
    if (!F(void *, e, 0x94)) {                                  /* partie à 1 joueur */
        if (!F(int, F(void *, e, 0x90), 0x2C)) return 0;
        viser(e, 0);
        return 1;
    }
    uint16_t etage[2]; int dist[2];
    for (int n = 0; n < 2; n++) {
        uint8_t *j = F(uint8_t *, e, 0x90 + 4 * n);
        if (!F(int, j, 0x2C)) { etage[n] = 0xFFFF; dist[n] = 0; continue; }
        etage[n] = (uint16_t)etage_joueur(j);
        int dx = X(j) - X(e);
        dist[n] = dx < 0 ? -dx : dx;
    }
    if ((etage[0] & etage[1]) & 0x1000) return 0;               /* aucun des deux n'est là */
    int moi = ETAGE(e);
    int d0 = etage[0] - moi, d1 = etage[1] - moi;
    if (d0 < 0) d0 = -d0;
    if (d1 < 0) d1 = -d1;
    if (d0 == d1) viser(e, dist[0] <= dist[1]);
    else          viser(e, d0 >= d1);
    return 1;
}

/* 0x40FC40 : un projectile de joueur (non renforcé) arrive à moins de 96 pixels sur mon étage ? */
static int __fastcall projectile_proche(uint8_t *e) {
    for (int n = 0; n < 2; n++) {
        uint8_t *j = F(uint8_t *, e, 0x90 + 4 * n);
        if (!j || (uint16_t)etage_joueur(j) != ETAGE(e)) continue;
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, j, 0xAC + 4 * i);
            if (!F(int, pr, 0x2C) || pr[0x71]) continue;
            int dx = X(pr) - X(e);
            if ((dx < 0 ? -dx : dx) < 0x60) return 1;
        }
    }
    return 0;
}

/* le joueur visé est-il sur mon étage, et pas dans l'état « interdit » donné ? */
static int joueur_a_portee(uint8_t *e, int etat_exclu) {
    if (F(uint16_t, e, 0xB0) != ETAGE(e)) return 0;
    uint8_t *j = F(uint8_t *, e, 0x90 + 4 * F(int, e, 0xAC));
    return J_ETAT(j) != etat_exclu;
}
static void tourner_vers_joueur(uint8_t *e) { PH(e)[0x38] = F(uint8_t, e, 0xB2); retourner(e); }

/* ---------------------------------------------------------------------
 *  Charge (classes 0x42F6F8 et 0x42F798)
 * --------------------------------------------------------------------- */
static void charger(uint8_t *e, double vitesse, int duree) {
    tourner_vers_joueur(e);
    F(double, PH(e), 0x28) = vitesse;
    O_MINUTEUR(e) = duree;
    PHASE(e) = 1;
    anim_lancer(e, 8);
}

/* 0x40FE30 : classe 0x42F6F8, phase 0 : charge si le joueur est sur l'étage, à moins de 192 px */
static void __fastcall charge_decider(uint8_t *e) {
    if (choisir_joueur(e) && joueur_a_portee(e, 9) && F(int, e, 0xB4) < 0xC0) {
        charger(e, 3.5, 120);
        return;
    }
    repos(e, 1);
}

/* 0x410450 : phase 1 de la charge : fonce jusqu'à heurter quelque chose ou la fin du temps */
static void __fastcall charge_course(uint8_t *e) {
    deplacer(e);
    if (F(int16_t, e, 0x5C) == 0 && --O_MINUTEUR(e) != 0) return;
    F(double, PH(e), 0x28) = 0.0;
    repos(e, 0);
}

/* 0x40FE10 : état 2 de la classe 0x42F6F8 */
static void __fastcall action_6f8(uint8_t *e) {
    switch (PHASE(e)) {
    case 0: charge_decider(e); break;
    case 1: charge_course(e); break;
    }
}

/* ---------------------------------------------------------------------
 *  Tir (classes 0x42F748 et 0x42F798)
 * --------------------------------------------------------------------- */

/* tire avec le premier projectile libre sur l'étape « tir » de l'animation ;
 * à la fin de l'animation, recommence tant qu'il reste des salves */
static void tirer(uint8_t *e, int nb_projectiles, int champ_salves, int anim) {
    if (F(int16_t, F(uint8_t *, e, 0x4C), 8) != 0) {
        for (int i = 0; i < nb_projectiles; i++) {
            void *pr = F(void *, e, 0xB8 + 4 * i);
            if (((Tirer)0x004238E0)(pr, X(e), F(int, e, 0x18), ETAGE(e), PH(e)[0x38])) {
                son(e, 9);
                return;
            }
        }
        return;
    }
    if (!FINI(e)) return;
    if (F(int, e, champ_salves) == 0) { repos(e, 0); return; }
    anim_arret(e);                                              /* relance l'animation depuis le début */
    anim_lancer(e, anim);
    F(int, e, champ_salves)--;
}

/* 0x4100B0 : classe 0x42F748, phase 0 : tire si le joueur est sur l'étage, à plus de 128 px */
static void __fastcall tir_decider(uint8_t *e) {
    if (choisir_joueur(e) && joueur_a_portee(e, 8) && F(int, e, 0xB4) > 0x80) {
        tourner_vers_joueur(e);
        F(int, e, 0xC4) = tirage() % 3;                         /* 0 à 2 salves supplémentaires */
        PHASE(e) = 1;
        anim_lancer(e, 8);
        return;
    }
    repos(e, 1);
}
/* 0x410160 : phase 1 : tir (3 projectiles) */
static void __fastcall tir_748(uint8_t *e) { tirer(e, 3, 0xC4, 8); }

/* 0x410090 : état 2 de la classe 0x42F748 */
static void __fastcall action_748(uint8_t *e) {
    switch (PHASE(e)) {
    case 0: tir_decider(e); break;
    case 1: tir_748(e); break;
    }
}

/* ---------------------------------------------------------------------
 *  Changement d'étage (classes 0x42F798 et 0x42F7E8)
 * --------------------------------------------------------------------- */

/* saut vers l'étage du dessus : impulsion 14, cible = sol de l'étage du dessus */
static void sauter_monter(uint8_t *e, int champ_prepa, int phase) {
    F(double, PH(e), 0x30) = 14.0;
    PH(e)[0x39] = 0xFF;
    O_SOL_VISE(e) = SOL_TYPE((int8_t)O_TYPE(e), ETAGE(e) - 1);
    O_EN_L_AIR(e) = 1;
    F(int, e, champ_prepa) = 1;
    anim_lancer(e, 3);
    PHASE(e) = (uint8_t)phase;
}
/* petit saut puis chute vers l'étage du dessous */
static void sauter_descendre(uint8_t *e, int champ_prepa, int phase) {
    F(double, PH(e), 0x30) = 3.0;
    PH(e)[0x39] = 0xFF;
    ETAGE(e)++;
    O_SOL_VISE(e) = SOL_TYPE((int8_t)O_TYPE(e), ETAGE(e));
    O_EN_L_AIR(e) = 1;
    F(int, e, champ_prepa) = 1;
    ordre_affichage(e);
    anim_lancer(e, 3);
    PHASE(e) = (uint8_t)phase;
}

/* 0x410650 / 0x410F70 : va vers l'étage voisin le moins peuplé en ennemis (sinon se repose) */
static void changer_etage(uint8_t *e, int champ_prepa, int phase_monte, int phase_descend) {
    int f = ETAGE(e);
    const int *n = ENNEMIS_ETAGE;
    if (f == 0) {
        if (n[0] >= n[1]) { sauter_descendre(e, champ_prepa, phase_descend); return; }
    } else if (f == 3) {
        if (n[3] >= n[2]) { sauter_monter(e, champ_prepa, phase_monte); return; }
    } else {
        if (n[f] > n[f - 1]) { sauter_monter(e, champ_prepa, phase_monte); return; }
        if (n[f] >= n[f + 1]) { sauter_descendre(e, champ_prepa, phase_descend); return; }
    }
    repos(e, 0);
}

/* phases du saut : d'abord l'élan (animation 3, puis son du décollage), puis la gravité.
 * monte = 1 : au sommet, l'ennemi passe à l'étage du dessus.
 * fin : 0 = retour au repos (état 0), 1 = nouvelle décision (phase 0, anim 1) */
static void en_saut(uint8_t *e, int champ_prepa, int monte, int fin) {
    if (F(int, e, champ_prepa)) {
        if (!FINI(e)) return;
        F(int, e, champ_prepa) = 0;
        son(e, 0xD);
        anim_lancer(e, 4);
        return;
    }
    int16_t r = gravite(e);
    if (r == 1) {                                               /* sommet */
        if (monte) { ETAGE(e)--; ordre_affichage(e); }
        anim_lancer(e, 5);
    } else if (r == 2) {                                        /* posé */
        anim_lancer(e, 6);
        if (!FINI(e)) return;
        if (fin) { anim_lancer(e, 1); PHASE(e) = 0; }
        else repos(e, 0);
    }
}

/* ---------------------------------------------------------------------
 *  Classe 0x42F798 : charge, tir ou changement d'étage
 * --------------------------------------------------------------------- */

/* 0x4106E0 : charge (plus rapide : 3.8, 140 images) si le joueur est sur l'étage */
static int __fastcall charge_798(uint8_t *e) {
    if (!choisir_joueur(e) || !joueur_a_portee(e, 9)) return 0;
    charger(e, 3.8, 140);
    return 1;
}
/* 0x410770 : tir (0 à 4 salves supplémentaires) si le joueur est sur l'étage */
static int __fastcall tir_798_decider(uint8_t *e) {
    if (!choisir_joueur(e) || !joueur_a_portee(e, 8)) return 0;
    tourner_vers_joueur(e);
    F(int, e, 0xCC) = tirage() % 5;
    PHASE(e) = 2;
    anim_lancer(e, 9);
    return 1;
}
static void __fastcall changer_etage_798(uint8_t *e) { changer_etage(e, 0xD0, 3, 4); }   /* 0x410650 */
static void __fastcall monter_798(uint8_t *e)        { sauter_monter(e, 0xD0, 3); }      /* 0x410800 */
static void __fastcall descendre_798(uint8_t *e)     { sauter_descendre(e, 0xD0, 4); }   /* 0x410860 */

/* 0x4103E0 : phase 0 : tirage au sort de l'action ; si elle est impossible, change d'étage */
static void __fastcall decider_798(uint8_t *e) {
    int impossible = 1;
    switch (CHOIX_798[tirage() & 7]) {
    case 0: impossible = 0; repos(e, 1); break;
    case 1: impossible = !charge_798(e); break;
    case 2: impossible = !tir_798_decider(e); break;
    }
    if (impossible) changer_etage_798(e);
}
static void __fastcall tir_798(uint8_t *e)        { tirer(e, 5, 0xCC, 9); }     /* 0x410490 */
static void __fastcall saut_monte_798(uint8_t *e) { en_saut(e, 0xD0, 1, 0); }   /* 0x410530 */
static void __fastcall saut_desc_798(uint8_t *e)  { en_saut(e, 0xD0, 0, 0); }   /* 0x4105D0 */

/* 0x4103A0 : état 2 de la classe 0x42F798 */
static void __fastcall action_798(uint8_t *e) {
    switch (PHASE(e)) {
    case 0: decider_798(e); break;
    case 1: charge_course(e); break;
    case 2: tir_798(e); break;
    case 3: saut_monte_798(e); break;
    case 4: saut_desc_798(e); break;
    }
}

/* ---------------------------------------------------------------------
 *  Classe 0x42F7E8 : travaille sur les panneaux de son étage
 * --------------------------------------------------------------------- */
#define COLONNE(e)      F(int, e, 0xB8)
#define PANNEAU(e, col) F(uint8_t *, e, 0xC4 + ((col) + ETAGE(e) * 8) * 4)
static int panneau_termine(uint8_t *p) { return F(int, p, 0x2C) && (int8_t)p[0x65] >= 2; }

/* 0x410D40 : colonne où il y a le plus à faire (bonus aux bords et près de soi) ;
 * à égalité, tirage au sort. 0 = rien à faire sur l'étage */
static int __fastcall colonne_preferee(uint8_t *e) {
    int ici = X(e) / 80;
    int score[8], cand[8], nb = 0, meilleur = 0;
    const int *besoin = BESOIN_PANNEAU + ETAGE(e) * 8;
    for (int i = 0; i < 8; i++) {
        int v = besoin[i];
        if (v) {
            if (i == 0 || i == 7) v += 2;
            if (i == ici) v += 2;
            else if (i == ici - 1 || i == ici + 1) v += 1;
        }
        score[i] = v;
    }
    for (int i = 0; i < 8; i++) {
        if (!score[i]) continue;
        if (meilleur < score[i]) { nb = 0; cand[0] = i; meilleur = score[i]; }
        else if (meilleur == score[i]) cand[++nb] = i;
    }
    if (!meilleur) return 0;
    COLONNE(e) = cand[tirage() % (uint32_t)(nb + 1)];
    return 1;
}

/* 0x410EE0 : la colonne non terminée la plus proche de col (en s'écartant de 1, 2, ... 7) */
static int THISCALL colonne_proche(uint8_t *e, int col) {
    for (int d = 1; d < 8; d++) {
        int c[2] = { col + d, col - d };
        for (int k = 0; k < 2; k++) {
            if (c[k] & 0xFFF8) continue;                        /* hors des colonnes 0..7 */
            if (!panneau_termine(PANNEAU(e, c[k]))) { COLONNE(e) = c[k]; return 1; }
        }
    }
    return 0;
}

/* 0x410E30 : une colonne au hasard ; si elle est terminée, la colonne préférée */
static int __fastcall colonne_hasard(uint8_t *e) {
    COLONNE(e) = tirage() & 7;
    if (panneau_termine(PANNEAU(e, COLONNE(e)))) return colonne_preferee(e);
    return 1;
}
/* 0x410E80 : un des deux bords au hasard ; s'il est terminé, la colonne libre la plus proche */
static int __fastcall colonne_bord(uint8_t *e) {
    int col = COLONNES_BORD[tirage() & 1];
    COLONNE(e) = col;
    if (panneau_termine(PANNEAU(e, col))) return colonne_proche(e, col);
    return 1;
}

/* 0x411000 : se met en route vers la colonne choisie (ou commence s'il y est déjà) */
static void __fastcall aller_colonne(uint8_t *e) {
    int cx = X_COLONNE[COLONNE(e)];
    if (cx == X(e)) { PHASE(e) = 4; anim_lancer(e, 9); return; }
    PH(e)[0x38] = cx < X(e) ? 0xFF : 1;
    retourner(e);
    F(double, PH(e), 0x28) = 3.0;
    PHASE(e) = 1;
    anim_lancer(e, 8);
}

static void __fastcall changer_etage_7e8(uint8_t *e) { changer_etage(e, 0xC0, 2, 3); }   /* 0x410F70 */
static void __fastcall monter_7e8(uint8_t *e)        { sauter_monter(e, 0xC0, 2); }      /* 0x411070 */
static void __fastcall descendre_7e8(uint8_t *e)     { sauter_descendre(e, 0xC0, 3); }   /* 0x4110D0 */

/* 0x410CA0 : phase 0 : choisit une colonne ; s'il n'y a rien à faire, change d'étage */
static void __fastcall decider_7e8(uint8_t *e) {
    int impossible = 0;
    switch (CHOIX_7E8[tirage() & 7]) {
    case 1: impossible = !colonne_proche(e, X(e) / 80); break;
    case 2: impossible = !colonne_hasard(e); break;
    case 3: impossible = !colonne_bord(e); break;
    case 4: impossible = !colonne_preferee(e); break;
    }
    if (impossible) changer_etage_7e8(e);
    else aller_colonne(e);
}

/* 0x410B30 : phase 1 : marche jusqu'à la colonne, puis travaille (ou attend si c'est fini) */
static void __fastcall marche_colonne(uint8_t *e) {
    deplacer(e);
    int8_t d = (int8_t)PH(e)[0x38];
    int cx = X_COLONNE[COLONNE(e)];
    if (!((d == -1 && cx >= X(e)) || (d == 1 && cx <= X(e)))) return;
    anim_lancer(e, panneau_termine(PANNEAU(e, COLONNE(e))) ? 0 : 9);
    PHASE(e) = 4;
}

/* 0x410BC0 : phase 4 : à la fin de l'animation, recommence (0 à 2 fois) puis se repose */
static void __fastcall travail_fini(uint8_t *e) {
    if (!FINI(e)) return;
    if (F(int, e, 0xBC)) {
        PHASE(e) = 0;
        F(int, e, 0xBC)--;
        anim_lancer(e, 1);
        return;
    }
    ETAT(e) = 0;
    F(int, e, 0xBC) = tirage() % 3;
    anim_lancer(e, 1);
}

/* 0x411150 : saute sur place pour éviter un projectile */
static void __fastcall esquiver(uint8_t *e) {
    F(double, PH(e), 0x30) = 13.0;
    PH(e)[0x39] = 0xFF;
    O_SOL_VISE(e) = SOL_TYPE((int8_t)O_TYPE(e), ETAGE(e));
    O_EN_L_AIR(e) = 1;
    F(int, e, 0xC0) = 1;
    anim_lancer(e, 3);
    O_MINUTEUR(e) = 0;
    ETAT(e) = 2;
    PHASE(e) = 5;
}
/* 0x4109A0 : état 1 (ronde) : comme les autres, mais esquive les projectiles proches */
static void __fastcall marche_7e8(uint8_t *e) {
    ((M0)0x0040F460)(e);
    if (projectile_proche(e)) esquiver(e);
}

static void __fastcall saut_monte_7e8(uint8_t *e) { en_saut(e, 0xC0, 1, 0); }   /* 0x410A10 */
static void __fastcall saut_desc_7e8(uint8_t *e)  { en_saut(e, 0xC0, 0, 0); }   /* 0x410AB0 */
static void __fastcall saut_esquive(uint8_t *e)   { en_saut(e, 0xC0, 0, 1); }   /* 0x410C20 */

/* 0x4109C0 : état 2 de la classe 0x42F7E8 */
static void __fastcall action_7e8(uint8_t *e) {
    switch (PHASE(e)) {
    case 0: decider_7e8(e); break;
    case 1: marche_colonne(e); break;
    case 2: saut_monte_7e8(e); break;
    case 3: saut_desc_7e8(e); break;
    case 4: travail_fini(e); break;
    case 5: saut_esquive(e); break;
    }
}

/* ---------------------------------------------------------------------
 *  Classe 0x42F838 : traverse l'écran en semant des objets
 * --------------------------------------------------------------------- */

/* 0x4114E0 : toutes les 4 images, sème un objet libre derrière lui */
static void __fastcall semer(uint8_t *e) {
    if (++F(int, e, 0xCC) & 3) return;
    for (int i = 0; i < 4; i++) {
        void *o = F(void *, e, 0xBC + 4 * i);
        if (F(int, o, 0x2C)) continue;
        int x = (int8_t)PH(e)[0x38] == -1 ? X(e) + 0x2C : X(e) - 0x2C;
        ((Lancer3)VT(o)[5])(o, x, F(int, e, 0x18) + 0xC, 1);
        return;
    }
}

/* 0x4113B0 : apparition (méthode 7) : comme les autres, puis part en courant (vitesse 6) */
static void __fastcall apparaitre_838(uint8_t *e) {
    ((M0)0x0040F0F0)(e);
    F(double, PH(e), 0x28) = 6.0;
    uint8_t *ph2 = F(uint8_t *, F(void *, e, 0xB8), 0x68);     /* physique de l'objet associé */
    if (ph2) F(double, ph2, 0x28) = 6.0;
    ph2 = F(uint8_t *, F(void *, e, 0xB8), 0x68);
    if (ph2) ph2[0x38] = PH(e)[0x38];
    F(int, e, 0xCC) = 0;
    ETAT(e) = 2;
}

/* 0x411410 : état 2 : court ; disparaît une fois sorti de l'écran */
static void __fastcall course_838(uint8_t *e) {
    deplacer(e);
    int8_t d = (int8_t)PH(e)[0x38];
    if ((d == -1 && X(e) < -0x30) || (d == 1 && X(e) > 0x2A0)) { ((M0)VT(e)[6])(e); return; }
    semer(e);
}

/* 0x411460 : après la mise à jour (méthode 19) : au sol, colle au plancher (l'écran ne boucle pas) */
static void __fastcall apres_838(uint8_t *e) {
    uint8_t *ph = PH(e);
    if (!ph || O_EN_L_AIR(e)) return;
    double y = SOL_TYPE((int8_t)O_TYPE(e), ETAGE(e));
    F(double, ph, 0x18) = y;
    F(int, F(void *, ph, 8), 0x18) = (int)y;
}

/* 0x4114A0 : subit des dégâts (méthode 11) : l'objet associé est lâché sur place */
static int THISCALL subir_838(uint8_t *e, uint32_t degats) {
    if (!((M1i)0x0040F760)(e, degats)) return 0;
    void *o = F(void *, e, 0xB8);
    ((Lancer3)VT(o)[5])(o, X(e), F(int, e, 0x18), ETAGE(e));
    return 1;
}

void ouvriers_actions_install(void (*hook)(uint32_t, void *)) {
    hook(0x0040FA00, (void *)viser);
    hook(0x0040F8B0, (void *)choisir_joueur);
    hook(0x0040FC40, (void *)projectile_proche);
    hook(0x0040FE10, (void *)action_6f8);
    hook(0x0040FE30, (void *)charge_decider);
    hook(0x00410450, (void *)charge_course);
    hook(0x00410090, (void *)action_748);
    hook(0x004100B0, (void *)tir_decider);
    hook(0x00410160, (void *)tir_748);
    hook(0x004103A0, (void *)action_798);
    hook(0x004103E0, (void *)decider_798);
    hook(0x00410490, (void *)tir_798);
    hook(0x00410530, (void *)saut_monte_798);
    hook(0x004105D0, (void *)saut_desc_798);
    hook(0x00410650, (void *)changer_etage_798);
    hook(0x004106E0, (void *)charge_798);
    hook(0x00410770, (void *)tir_798_decider);
    hook(0x00410800, (void *)monter_798);
    hook(0x00410860, (void *)descendre_798);
    hook(0x004109A0, (void *)marche_7e8);
    hook(0x004109C0, (void *)action_7e8);
    hook(0x00410A10, (void *)saut_monte_7e8);
    hook(0x00410AB0, (void *)saut_desc_7e8);
    hook(0x00410B30, (void *)marche_colonne);
    hook(0x00410BC0, (void *)travail_fini);
    hook(0x00410C20, (void *)saut_esquive);
    hook(0x00410CA0, (void *)decider_7e8);
    hook(0x00410D40, (void *)colonne_preferee);
    hook(0x00410E30, (void *)colonne_hasard);
    hook(0x00410E80, (void *)colonne_bord);
    hook(0x00410EE0, (void *)colonne_proche);
    hook(0x00410F70, (void *)changer_etage_7e8);
    hook(0x00411000, (void *)aller_colonne);
    hook(0x00411070, (void *)monter_7e8);
    hook(0x004110D0, (void *)descendre_7e8);
    hook(0x00411150, (void *)esquiver);
    hook(0x004113B0, (void *)apparaitre_838);
    hook(0x00411410, (void *)course_838);
    hook(0x00411460, (void *)apres_838);
    hook(0x004114A0, (void *)subir_838);
    hook(0x004114E0, (void *)semer);
    bp_log("Ouvriers (actions) : 41 fonctions remplacées");
}
