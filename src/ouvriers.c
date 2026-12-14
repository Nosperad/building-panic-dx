/* =====================================================================
 *  Ennemis « ouvriers » (code commun) - réécriture
 * =====================================================================
 *  Les ennemis de base (ouvriers rouges, marron...) sont 5 classes qui partagent ce code ;
 *  seule leur action particulière (état 2) et quelques réglages changent.
 *
 *  États (octet 0x6C) : 0 repos/réflexion, 1 marche, 2 action propre au type,
 *                       3 chute/saut, 4 touché, 5 vaincu
 *  Champs (décalages en octets) :
 *    0x14 x, 0x18 y, 0x1C ordre d'affichage, 0x30 sprite retourné, 0x38 animation finie
 *    0x3C en_mouvement   0x5C contacts (rempli par les collisions)   0x60 dernier objet touché
 *    0x68 reflexion      compteur avant la prochaine décision (60 images)
 *    0x6E type           type d'ouvrier (indice des tables)
 *    0x70 vie            points de vie          0x72 etage (0 = haut)
 *    0x74 minuteur       0x78 en_l_air          0x7C sol_vise (hauteur)
 *    0x80 portee         0x84 / 0x88 limites gauche / droite de la ronde
 *    0x8C nb_objets      0xA4 objets à lâcher (bonus)
 *    0x90 / 0x94 joueurs 0x98 physique   0x9C collisions   0xA0 effet   0xA8 sons
 *  Méthodes (table) : 6 désactiver, 11 subir des dégâts, 12..17 états 0..5,
 *                     18 gravité, 19 après mise à jour
 */
#include "jeu.h"

#define PH(e) F(uint8_t *, e, 0x98)

typedef void (THISCALL *Son2)(void *, uint32_t, int);
typedef void (THISCALL *Effet)(void *, int, int, int);
typedef void (THISCALL *Deplacer)(void *, double);
typedef int  (THISCALL *Collision)(void *, void *);
typedef void (THISCALL *Lacher)(void *, int, int, uint32_t, uint32_t, uint32_t);

#define anim_lancer(e, n) jeu_anim_lancer(e, n)

/* tables du jeu */
#define SOL_TYPE(t, etage) (((const int *)0x00457348)[(etage) + (t) * 4])   /* sol de chaque étage */
#define BASE_AFFICHAGE     ((const int *)0x00457398)                         /* [type] */
#define IMPULSION          ((const double *)0x004573B0)                      /* [étage] saut depuis le bas */
#define VIE_TYPE           ((const uint16_t *)0x004573D0)                    /* [type] */
#define OBJETS_LACHES      ((const uint8_t *)0x004573E0)                     /* [type x 16 + hasard] */
#define GRAVITE 0.8

static int etage_joueur(uint8_t *j) {                         /* pendant un saut d'étage, compte l'étage du dessus */
    return F(int16_t, F(uint8_t *, j, 0x4C), 8) == 2 ? J_ETAGE(j) - 1 : J_ETAGE(j);
}
static void placer_y(uint8_t *ph, double y) { F(double, ph, 0x18) = y; F(int, F(void *, ph, 8), 0x18) = (int)y; }
static void retourner(uint8_t *e) { F(int, e, 0x30) = (int8_t)PH(e)[0x38] == -1 ? 0 : 1; }
static int sol_vise(uint8_t *e) { return SOL_TYPE((int8_t)O_TYPE(e), O_ETAGE(e)); }

/* 0x40FD10 / 0x40FD50 : point de contact (pour l'effet visuel) */
static int __fastcall contact_x(uint8_t *e) {
    uint16_t c = O_CONTACTS(e); const int *r = F(const int *, e, 0x58);
    if (c & 0x10) return r[0] + F(int, e, 0x14);
    if (c & 0x20) return r[2] + F(int, e, 0x14);
    return F(int, e, 0x14) - ((F(int, e, 0x14) - F(int, O_DERNIER_TOUCHE(e), 0x14)) >> 1);
}
static int __fastcall contact_y(uint8_t *e) {
    uint16_t c = O_CONTACTS(e); const int *r = F(const int *, e, 0x58);
    if (!(c & 0x30)) {
        if (c & 1) return r[1] + F(int, e, 0x18);
        if (c & 2) return r[3] + F(int, e, 0x18);
    }
    return F(int, e, 0x18) - ((F(int, e, 0x18) - F(int, O_DERNIER_TOUCHE(e), 0x18)) >> 1);
}
/* 0x40FCE0 : effet visuel en x, y (s'il n'est pas déjà affiché) */
static void THISCALL effet(uint8_t *e, int x, int y) {
    void *o = O_EFFET(e);
    if (!F(int, o, 0x2C)) ((Effet)VT(o)[5])(o, x, y, 0);
}
static void effet_contact(uint8_t *e) { int y = contact_y(e); effet(e, contact_x(e), y); }

/* 0x40F890 : temps de réflexion : 1 tant qu'on attend, 0 au bout de 60 images */
static int __fastcall reflechit(uint8_t *e) {
    if (++F(uint32_t, e, 0x68) < 61) return 1;
    F(uint32_t, e, 0x68) = 0;
    return 0;
}

/* 0x40F580 : gravité (méthode 18). Renvoie 1 au sommet, 2 au sol, 0 sinon */
static int16_t __fastcall gravite(uint8_t *e) {
    if (!O_EN_L_AIR(e)) return 2;                             /* déjà au sol */
    uint8_t *ph = PH(e);
    ((M0)VT(ph)[1])(ph);                                         /* déplacement */
    ph = PH(e);
    if ((int8_t)ph[0x39] == -1) {                                /* monte */
        if (F(double, ph, 0x30) <= 0.0) { ph[0x39] = 1; return 1; }
        F(double, ph, 0x30) -= GRAVITE;
        if (F(double, ph, 0x30) < 0.0) F(double, ph, 0x30) = 0.0;
        return 0;
    }
    if (F(int, e, 0x18) < O_SOL_VISE(e)) { F(double, ph, 0x30) += GRAVITE; return 0; }
    placer_y(ph, O_SOL_VISE(e));                               /* posé */
    F(double, PH(e), 0x28) = 0.0;
    F(double, PH(e), 0x30) = 0.0;
    O_EN_L_AIR(e) = 0;
    F(int, e, 0x1C) = BASE_AFFICHAGE[(int8_t)O_TYPE(e)] + O_ETAGE(e) * 100;
    return 2;
}

/* 0x40F670 : après la mise à jour (méthode 19) : l'écran boucle, et au sol on colle au plancher */
static void __fastcall apres(uint8_t *e) {
    uint8_t *ph = PH(e); if (!ph) return;
    if (F(int, e, 0x14) < 0) { F(double, ph, 0x10) = 640.0; F(int, F(void *, ph, 8), 0x14) = 640; }
    else if (F(int, e, 0x14) > 640) { F(double, ph, 0x10) = 0.0; F(int, F(void *, ph, 8), 0x14) = 0; }
    if (!O_EN_L_AIR(e)) placer_y(ph, sol_vise(e));
}

/* 0x40F1E0 : tombe du haut de l'écran */
static void THISCALL tomber(uint8_t *e, int dir) {
    F(double, PH(e), 0x28) = 2.0;
    F(double, PH(e), 0x30) = 0.0;
    PH(e)[0x38] = (uint8_t)dir;
    PH(e)[0x39] = 1;
    O_ETAT(e) = 3;
    O_EN_L_AIR(e) = 1;
    O_SOL_VISE(e) = sol_vise(e);
    O_EN_MOUVEMENT(e) = 1;
    anim_lancer(e, 5);
}
/* 0x40F250 : jaillit du bas de l'écran */
static void THISCALL jaillir(uint8_t *e, int dir) {
    F(double, PH(e), 0x28) = 2.0;
    F(double, PH(e), 0x30) = IMPULSION[O_ETAGE(e)];
    PH(e)[0x38] = (uint8_t)dir;
    PH(e)[0x39] = 0xFF;
    O_ETAT(e) = 3;
    O_SOL_VISE(e) = sol_vise(e);
    O_EN_L_AIR(e) = 1;
    O_EN_MOUVEMENT(e) = 1;
    anim_lancer(e, 4);
}

/* 0x40F0F0 : apparition (méthode 7) : arrive par le haut, par le bas, ou directement sur son étage */
static void __fastcall apparaitre(uint8_t *e) {
    jeu_double_prendre(e);
    O_REFLEXION(e) = 0;
    O_VIE(e) = VIE_TYPE[(int8_t)O_TYPE(e)];
    O_ETAGE(e) = e[0x5E] & 0xF;
    O_EN_MOUVEMENT(e) = 0;
    F(int, e, 0x1C) = BASE_AFFICHAGE[(int8_t)O_TYPE(e)] + 400;
    int gauche = F(int, e, 0x14) <= 320;
    if (F(int, e, 0x18) < 0) tomber(e, gauche ? 1 : -1);
    else if (F(int, e, 0x18) <= 480) {
        PH(e)[0x38] = gauche ? 1 : 0xFF;
        F(int, e, 0x1C) = BASE_AFFICHAGE[(int8_t)O_TYPE(e)] + O_ETAGE(e) * 100;
        anim_lancer(e, 0);
        O_ETAT(e) = 0;
    } else jaillir(e, gauche ? 1 : -1);
    retourner(e);
}

/* 0x40F3B0 : état 0 : réfléchit, puis repart faire sa ronde dans l'autre sens */
static void __fastcall etat_repos(uint8_t *e) {
    if (reflechit(e)) return;
    int x = F(int, e, 0x14), p = O_PORTEE(e);
    O_LIMITE_G(e) = x - p > 0 ? x - p : 0;
    O_LIMITE_D(e) = x + p > 639 ? 640 : x + p;
    F(double, PH(e), 0x28) = 0.5;
    PH(e)[0x38] = (uint8_t)-(int8_t)PH(e)[0x38];
    retourner(e);
    int r = hasard();
    O_ETAT(e) = 1;
    O_MINUTEUR(e) = r % 240 + 120;                            /* marche 2 à 6 secondes */
    anim_lancer(e, 2);
}

/* 0x40F460 : état 1 : fait sa ronde entre ses deux limites, puis passe à son action */
static void __fastcall etat_marche(uint8_t *e) {
    if (--O_MINUTEUR(e) == 0) { anim_lancer(e, 1); O_ETAT(e) = 2; O_PHASE(e) = 0; return; }
    if (F(int16_t, e, 0x5C)) { anim_lancer(e, 0); O_ETAT(e) = 0; return; }   /* heurte quelque chose */
    ((Deplacer)0x004243D0)(PH(e), F(double, PH(e), 0x28));
    int8_t d = (int8_t)PH(e)[0x38];
    if ((d == -1 && F(int, e, 0x14) <= O_LIMITE_G(e)) || (d == 1 && F(int, e, 0x14) >= O_LIMITE_D(e)))
        PH(e)[0x38] = (uint8_t)-d;
    retourner(e);
}

/* 0x40F360 : état 3 : chute ou saut */
static void __fastcall etat_chute(uint8_t *e) {
    int16_t r = ((int16_t (THISCALL *)(void *))VT(e)[18])(e);
    if (r == 1) anim_lancer(e, 5);
    else if (r == 2) {
        anim_lancer(e, 6);
        if (F(int, e, 0x38)) { anim_lancer(e, 0); O_EN_MOUVEMENT(e) = 0; O_ETAT(e) = 0; }
    }
}

/* 0x40F500 : état 4 : touché : projeté, puis reprend (tourné du côté de son sprite) */
static void __fastcall etat_touche(uint8_t *e) {
    if (((int16_t (THISCALL *)(void *))VT(e)[18])(e) != 2) return;
    if ((int)--F(uint32_t, e, 0x74) >= 0) return;
    PH(e)[0x38] = F(int, e, 0x30) == 1 ? 1 : 0xFF;
    anim_lancer(e, 0);
    O_ETAT(e) = 0;
}

/* 0x40F6E0 : vaincu : lâche un objet au hasard (s'il en reste un de libre) */
static void __fastcall lacher_objet(uint8_t *e) {
    void **objets = F(void **, e, 0xA4);
    if (!objets) return;
    for (int i = 0; i < O_NB_OBJETS(e); i++) {
        if (F(int, objets[i], 0x2C)) continue;
        int r = hasard();
        r += (int)bp_temps();
        uint8_t sorte = OBJETS_LACHES[(int8_t)O_TYPE(e) * 16 + (r & 0xF)];
        ((Lacher)0x004136A0)(objets[i], F(int, e, 0x14), F(int, e, 0x18), O_ETAGE(e), sorte, 0);
        return;
    }
}
/* 0x40F560 : état 5 : vaincu : une fois retombé, lâche un objet et disparaît */
static void __fastcall etat_vaincu(uint8_t *e) {
    if (((int16_t (THISCALL *)(void *))VT(e)[18])(e) != 2) return;
    lacher_objet(e);
    ((M0)VT(e)[6])(e);
}

/* 0x40F760 : subit des dégâts (méthode 11). Renvoie 0 si impossible (déjà touché ou vaincu) */
static int THISCALL subir(uint8_t *e, uint32_t degats) {
    if ((int8_t)O_ETAT(e) > 3) return 0;
    uint16_t d = (uint16_t)degats, vie = O_VIE(e);
    vie = vie < d ? 0 : vie - d;
    O_VIE(e) = vie;
    if (vie == 0) O_ETAT(e) = 5;
    else { O_MINUTEUR(e) = 90; O_ETAT(e) = 4; }
    O_REFLEXION(e) = 0;
    F(double, PH(e), 0x30) = 6.0;
    PH(e)[0x39] = 0xFF;
    uint16_t c = O_CONTACTS(e);
    if ((c & 3) == 0) {                                          /* en l'air : projeté */
        F(double, PH(e), 0x28) = 2.0;
        int8_t *dir = (int8_t *)(PH(e) + 0x38);
        if (((c & 0x10) && *dir == -1) || ((c & 0x20) && *dir == 1)) *dir = (int8_t)-*dir;
    } else {                                                     /* au sol : à l'opposé de ce qui l'a touché */
        int dx = F(int, e, 0x14) - F(int, O_DERNIER_TOUCHE(e), 0x14);
        if (dx > -8 && dx < 8) F(double, PH(e), 0x28) = 0.0;
        else { F(double, PH(e), 0x28) = 2.0; PH(e)[0x38] = dx < 0 ? 0xFF : 1; }
    }
    O_SOL_VISE(e) = sol_vise(e);
    anim_lancer(e, 7);
    void *son = O_SONS(e);
    ((Son2)VT(son)[1])(son, 4, F(int, e, 0x14));
    O_EN_L_AIR(e) = 1;
    return 1;
}

/* 0x40FA70 : contacts avec les joueurs et leurs projectiles (un seul contact traité par image) */
static void __fastcall interactions(uint8_t *e) {
    void *coll = O_COLLISIONS(e);
    for (int p = 0; p < 2; p++) {
        uint8_t *j = F(uint8_t *, e, 0x90 + 4 * p);
        if (!j) continue;
        for (int i = 0; i < 3; i++) {                            /* projectiles du joueur */
            uint8_t *pr = F(uint8_t *, j, 0xAC + 4 * i);
            if (!F(int, pr, 0x2C) || !((Collision)0x00423F30)(coll, pr)) continue;
            if (((M1i)VT(e)[11])(e, pr[0x71] ? 3 : 1)) {        /* projectile renforcé : 3 points */
                effet_contact(e);
                PH(e)[0x38] = F(uint8_t *, pr, 0x68)[0x38];     /* projeté dans le sens du tir */
            }
            jeu_projectile_toucher(pr);                                /* le projectile disparaît */
            return;
        }
        if (!F(int, j, 0x2C) || J_ETAT(j) == 9) continue;          /* joueur absent ou déjà touché */
        /* CHANGEMENT de gameplay (édition DX) : un ouvrier touché (état 4, il clignote et ne
           peut plus rien faire) ou vaincu (5) ne blesse plus le joueur qu'il croise ou sur qui il
           retombe après avoir été projeté. (Les tirs le touchent toujours, voir plus haut.) */
        if ((int8_t)O_ETAT(e) >= 4) continue;
        int ej = etage_joueur(j);
        if (ej == O_ETAGE(e)) {                        /* même étage : contact direct */
            if (!((Collision)0x00423F30)(coll, j)) continue;
            if (J_BONUS(j) == 4) {                                  /* joueur invincible : l'ennemi prend le coup */
                if (((M1i)VT(e)[11])(e, 1)) effet_contact(e);
            } else if (e[0x5C] & 1) {                            /* touché par le dessus : le joueur rebondit */
                jeu_joueur_rebond(j);
                ((M1i)VT(e)[11])(e, 1);
            } else jeu_joueur_degats(j, 0);                      /* sinon le joueur perd un cœur */
        } else if ((F(uint8_t *, j, 0x4C)[9] & 0x20) && ej == O_ETAGE(e) + 1) {
            /* attaque au plafond depuis l'étage du dessous */
            if (((Collision)0x00423F30)(coll, j) && (e[0x5C] & 2)) ((M1i)VT(e)[11])(e, 1);
        }
    }
}

/* 0x40F2D0 : une image de l'ouvrier (méthode 2) */
static void __fastcall ouvrier_image(uint8_t *e) {
    if (!F(int, e, 0x2C)) return;
    interactions(e);
    if (O_ETAT(e) <= 5) ((M0)VT(e)[12 + O_ETAT(e)])(e);
    ((M0)VT(e)[19])(e);
    jeu_anim_avancer(e);                                         /* animation */
    O_CONTACTS(e) = 0;
}

/* ---------------------------------------------------------------------
 *  Construction et destruction (classe de base 0x42F690)
 * --------------------------------------------------------------------- */
static void supprimer(void **p) {
    if (*p) { ((void (THISCALL *)(void *, int))VT(*p)[0])(*p, 1); *p = NULL; }
}
#define ERREUR(n) jeu_erreur(0x1FAB, n, (const void *)0x004533F8)
/* 0x40EE40 : constructeur (scène, image, palette, description, joueurs, ressources du niveau, sons) */
static uint8_t *THISCALL ouvrier_construire(uint8_t *e, void *s, void *img, void *pal, const void *desc,
                                            void **joueurs, uint8_t *res, void *sons) {
    ((void *(THISCALL *)(void *, void *, void *, const void *, void *))0x004017B0)(e, s, img, desc, pal);
    O_SONS(e) = sons;
    O_REFLEXION(e) = 0;
    O_ETAT(e) = O_PHASE(e) = O_TYPE(e) = 0;
    O_VIE(e) = O_ETAGE(e) = 0;
    for (int o = 0x74; o <= 0x8C; o += 4) F(int, e, o) = 0;
    for (int o = 0x98; o <= 0xA4; o += 4) F(int, e, o) = 0;
    VT(e) = (void **)0x0042F690;
    for (int i = 0; i < 2; i++) F(void *, e, 0x90 + 4 * i) = joueurs[i];
    void *p = nouveau(0x40);
    p = p ? ((void *(THISCALL *)(void *, void *))0x00424370)(p, e) : NULL;
    PH(e) = p;
    if (!p) ERREUR(1); else F(void *, e, 0x28) = p;
    p = nouveau(0xC);
    p = p ? ((void *(THISCALL *)(void *, void *, void *))0x00423DC0)(p, e, PH(e)) : NULL;
    O_COLLISIONS(e) = p;
    if (!p) ERREUR(2);
    p = nouveau(0x6C);                                  /* effet visuel des coups */
    p = p ? ((void *(THISCALL *)(void *, void *, void *, const void *, int))0x00403E20)
            (p, s, F(void *, res, 0x54), (const void *)0x004378E8, 1) : NULL;
    O_EFFET(e) = p;
    if (!p) ERREUR(3);
    else {
        ((M1)VT(p)[1])(p, 3);
        F(int, p, 0x1C) = 10;
        F(int, p, 0x10) = 0;
    }
    return e;
}
/* 0x40F060 : destructeur */
static void __fastcall ouvrier_detruire(uint8_t *e) {
    VT(e) = (void **)0x0042F690;
    F(void *, e, 0x28) = NULL;
    supprimer((void **)(e + 0x9C));
    supprimer((void **)&PH(e));
    supprimer((void **)(e + 0xA0));
    jeu_double_detruire(e);
}
static uint8_t *THISCALL ouvrier_supprimer(uint8_t *e, uint32_t f) {   /* 0x40F040 */
    ouvrier_detruire(e);
    if (f & 1) liberer(e);
    return e;
}

/* Les 5 types d'ouvriers : (scène, ressources du niveau, joueurs, sons).
 * Chacun prend son image (0x24 + 4 × type) et sa palette (0x224 + 4 × type) dans les ressources. */
#define IMG(res, t) F(void *, res, 0x24 + 4 * (t))
#define PAL(res, t) F(void *, res, 0x224 + 4 * (t))
typedef void *(THISCALL *Creer4)(void *, void *, void *, void *, void *);
static void *nouvel_objet(uint32_t taille, uint32_t ctor, void *s, void *img, void *a, void *b) {
    void *p = nouveau(taille);
    return p ? ((Creer4)ctor)(p, s, img, a, b) : NULL;
}
static uint8_t *THISCALL ouvrier_fin(uint8_t *e, uint32_t f, void (__fastcall *detruire)(uint8_t *)) {
    detruire(e);
    if (f & 1) liberer(e);
    return e;
}
/* 0x40FD90 : type 0 (portée 64) */
static uint8_t *THISCALL type0_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    ouvrier_construire(e, s, IMG(res, 0), PAL(res, 0), (const void *)0x0043A098, joueurs, res, sons);
    VT(e) = (void **)0x0042F6F8;
    O_TYPE(e) = 0;
    O_PORTEE(e) = 0x40;
    return e;
}
static void __fastcall type0_detruire(uint8_t *e) { VT(e) = (void **)0x0042F6F8; ouvrier_detruire(e); }   /* 0x40FE00 */
static uint8_t *THISCALL type0_supprimer(uint8_t *e, uint32_t f) { return ouvrier_fin(e, f, type0_detruire); }   /* 0x40FDE0 */

/* 0x40FEF0 : type 1, avec 3 objets à lancer (0xB8..0xC0) */
static uint8_t *THISCALL type1_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    ouvrier_construire(e, s, IMG(res, 1), PAL(res, 1), (const void *)0x0043A178, joueurs, res, sons);
    VT(e) = (void **)0x0042F748;
    F(int, e, 0xC4) = 0;
    for (int i = 0; i < 3; i++) {
        F(void *, e, 0xB8 + 4 * i) = NULL;
        void *p = nouvel_objet(0x7C, 0x00423760, s, F(void *, res, 0xF4), joueurs, sons);
        F(void *, e, 0xB8 + 4 * i) = p;
        if (!p) jeu_erreur(0x1FAD, 1, (const void *)0x004533F8);
    }
    O_TYPE(e) = 1;
    O_PORTEE(e) = 0x60;
    return e;
}
static void __fastcall type1_detruire(uint8_t *e) {                   /* 0x410010 */
    VT(e) = (void **)0x0042F748;
    for (int i = 0; i < 3; i++) supprimer((void **)(e + 0xB8 + 4 * i));
    ouvrier_detruire(e);
}
static uint8_t *THISCALL type1_supprimer(uint8_t *e, uint32_t f) { return ouvrier_fin(e, f, type1_detruire); }   /* 0x40FFF0 */

/* 0x410200 : type 2, avec 5 objets à lancer (0xB8..0xC8) */
static uint8_t *THISCALL type2_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    ouvrier_construire(e, s, IMG(res, 2), PAL(res, 2), (const void *)0x0043A260, joueurs, res, sons);
    VT(e) = (void **)0x0042F798;
    F(int, e, 0xCC) = F(int, e, 0xD0) = 0;
    /* CORRECTION : l'original s'arrêtait au premier échec en laissant les cases suivantes
     * non initialisées (le destructeur les aurait libérées) ; on les met toutes à zéro d'abord. */
    for (int i = 0; i < 5; i++) F(void *, e, 0xB8 + 4 * i) = NULL;
    for (int i = 0; i < 5; i++) {
        void *p = nouvel_objet(0x7C, 0x00423760, s, F(void *, res, 0xF4), joueurs, sons);
        F(void *, e, 0xB8 + 4 * i) = p;
        if (!p) { jeu_erreur(0x1FAE, 1, (const void *)0x004533F8); break; }
    }
    O_TYPE(e) = 2;
    O_PORTEE(e) = 0x60;
    return e;
}
static void __fastcall type2_detruire(uint8_t *e) {                   /* 0x410320 */
    VT(e) = (void **)0x0042F798;
    for (int i = 0; i < 5; i++) supprimer((void **)(e + 0xB8 + 4 * i));
    ouvrier_detruire(e);
}
static uint8_t *THISCALL type2_supprimer(uint8_t *e, uint32_t f) { return ouvrier_fin(e, f, type2_detruire); }   /* 0x410300 */

/* 0x4108E0 : type 3, avec une table de 4 × 8 valeurs fournie par le niveau (0xC4) */
static uint8_t *THISCALL type3_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons,
                                          const uint32_t *table) {
    ouvrier_construire(e, s, IMG(res, 3), PAL(res, 3), (const void *)0x0043A358, joueurs, res, sons);
    VT(e) = (void **)0x0042F7E8;
    F(int, e, 0xB8) = F(int, e, 0xBC) = F(int, e, 0xC0) = 0;
    for (int i = 0; i < 32; i++) F(uint32_t, e, 0xC4 + 4 * i) = table[i];
    O_TYPE(e) = 3;
    O_PORTEE(e) = 0x60;
    return e;
}
static void __fastcall type3_detruire(uint8_t *e) { VT(e) = (void **)0x0042F7E8; ouvrier_detruire(e); }   /* 0x410990 */
static uint8_t *THISCALL type3_supprimer(uint8_t *e, uint32_t f) { return ouvrier_fin(e, f, type3_detruire); }   /* 0x410970 */

/* 0x4111B0 : type 4, avec sa cargaison (0xB8) et 4 fumées (0xBC..0xC8) */
static uint8_t *THISCALL type4_construire(uint8_t *e, void *s, uint8_t *res, void **joueurs, void *sons) {
    ouvrier_construire(e, s, IMG(res, 4), PAL(res, 4), (const void *)0x0043A498, joueurs, res, sons);
    F(void *, e, 0xB8) = NULL;
    F(int, e, 0xCC) = 0;
    VT(e) = (void **)0x0042F838;
    O_TYPE(e) = 4;
    void *p = nouveau(0x90);
    p = p ? ((void *(THISCALL *)(void *, void *, void *, void *))0x00408FA0)(p, s, res, joueurs) : NULL;
    F(void *, e, 0xB8) = p;
    if (!p) jeu_erreur(0x1FB0, 1, (const void *)0x004533F8);
    for (int i = 0; i < 4; i++) {
        p = nouveau(0x68);
        p = p ? ((void *(THISCALL *)(void *, void *, void *))0x00418B70)(p, s, F(void *, res, 0xE4)) : NULL;
        F(void *, e, 0xBC + 4 * i) = p;
        if (!p) jeu_erreur(0x1FB0, 2, (const void *)0x004533F8);
    }
    return e;
}
static void __fastcall type4_detruire(uint8_t *e) {                   /* 0x411320 */
    VT(e) = (void **)0x0042F838;
    for (int i = 0; i < 4; i++) supprimer((void **)(e + 0xBC + 4 * i));
    supprimer((void **)(e + 0xB8));
    ouvrier_detruire(e);
}
static uint8_t *THISCALL type4_supprimer(uint8_t *e, uint32_t f) { return ouvrier_fin(e, f, type4_detruire); }   /* 0x411300 */

void ouvriers_install(void (*hook)(uint32_t, void *)) {
    hook(0x0040EE40, (void *)ouvrier_construire);
    hook(0x0040F060, (void *)ouvrier_detruire);
    hook(0x0040F040, (void *)ouvrier_supprimer);
    hook(0x0040FD90, (void *)type0_construire);
    hook(0x0040FE00, (void *)type0_detruire);
    hook(0x0040FDE0, (void *)type0_supprimer);
    hook(0x0040FEF0, (void *)type1_construire);
    hook(0x00410010, (void *)type1_detruire);
    hook(0x0040FFF0, (void *)type1_supprimer);
    hook(0x00410200, (void *)type2_construire);
    hook(0x00410320, (void *)type2_detruire);
    hook(0x00410300, (void *)type2_supprimer);
    hook(0x004108E0, (void *)type3_construire);
    hook(0x00410990, (void *)type3_detruire);
    hook(0x00410970, (void *)type3_supprimer);
    hook(0x004111B0, (void *)type4_construire);
    hook(0x00411320, (void *)type4_detruire);
    hook(0x00411300, (void *)type4_supprimer);
    hook(0x0040F2D0, (void *)ouvrier_image);
    hook(0x0040FA70, (void *)interactions);
    hook(0x0040F760, (void *)subir);
    hook(0x0040F560, (void *)etat_vaincu);
    hook(0x0040F6E0, (void *)lacher_objet);
    hook(0x0040F500, (void *)etat_touche);
    hook(0x0040F360, (void *)etat_chute);
    hook(0x0040F460, (void *)etat_marche);
    hook(0x0040F3B0, (void *)etat_repos);
    hook(0x0040F0F0, (void *)apparaitre);
    hook(0x0040F1E0, (void *)tomber);
    hook(0x0040F250, (void *)jaillir);
    hook(0x0040F670, (void *)apres);
    hook(0x0040F580, (void *)gravite);
    hook(0x0040F890, (void *)reflechit);
    hook(0x0040FCE0, (void *)effet);
    hook(0x0040FD10, (void *)contact_x);
    hook(0x0040FD50, (void *)contact_y);
    bp_log("Ouvriers : 36 fonctions remplacées");
}
