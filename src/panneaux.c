/* =====================================================================
 *  Panneaux, blocs du niveau bonus, projectiles des joueurs - réécriture
 * =====================================================================
 *  Panneau (fenêtre de l'immeuble, classe 0x42FEC8) :
 *    0x64 couleur (0 joueur 1, 1 joueur 2, 2 ennemis)   0x65 étape (0 vide .. 2 fini)
 *    0x66 animation de changement en cours   0x68 prime (panneau fini d'un coup)
 *    0x6C points du panneau   0x70 corps   0x74 étincelle de travail
 *  Bloc du niveau bonus (classe 0x42FEF8) : 0x64 coups reçus, 0x68 corps, 0x6C.. débris [4]
 *  Projectile d'un joueur (classe 0x42FF28) : 0x68 corps, 0x6C zone de contact,
 *    0x70 écrasé, 0x71 renforcé, 0x72 personnage
 *  Objet roulant (classe 0x42FF58) : 0x64 corps, 0x68 zone, 0x6C.. joueurs [2],
 *    0x74 sons, 0x78 étage, 0x7A renversé
 */
#include "objet_base.h"
static void lancer(void *o, int x, int y) { ((M3)VT(o)[5])(o, (uint32_t)x, (uint32_t)y, 0); }



static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;

#define OBJ74(p)  F(uint8_t *, p, 0x74)
static int activer(void *o, int x, int y) { return ((M3i)0x004012E0)(o, (uint32_t)x, (uint32_t)y, 0); }
static void bouger(void *corps) { ((M0)VT(corps)[1])(corps); }
static void anim_pas(void *o) { jeu_anim_avancer(o); }
static void *corps_simple(void *o) {                                /* 0x4241D0 */
    void *c = nouveau(0x28);
    if (c) ((M1)0x004241D0)(c, (uint32_t)o);
    return c;
}
static void *corps_complet(void *o) {                               /* 0x424370 (avec gravité) */
    void *c = nouveau(0x40);
    if (c) jeu_vitesse_construire(c, (uint32_t)o);
    return c;
}
static void *zone(void *o, void *corps) {                           /* 0x423DC0 */
    void *z = nouveau(0xC);
    if (z) jeu_zone_construire(z, (uint32_t)o, (uint32_t)corps);
    return z;
}

/* tables */
#define ANIM_PANNEAU   ((const uint16_t *)0x0045B990)   /* [couleur*3 + étape] */
#define ANIM_FINI      ((const uint16_t *)0x0045B9A8)   /* [couleur] */
#define ANIM_RETOURNE  ((const uint16_t *)0x0045B958)   /* [(étape*3 + couleur)*3 + nouvelle couleur] */
#define POINTS_ETAPE   ((const int *)0x0045B948)        /* [étape] */
#define HAUT_ETINCELLE ((const int *)0x0045B9B0)        /* [étape] */

/* =====================================================================
 *  Panneau
 * ===================================================================== */

/* 0x422D00 : constructeur */
static uint8_t *THISCALL panneau_construire(uint8_t *p, void *s, void *img, int x, int y) {
    ((void (THISCALL *)(void *, void *, void *, uint32_t))0x00401210)(p, s, img, 0x004360F0);
    P_COULEUR(p) = P_ETAPE(p) = P_CHANGE(p) = 0;
    P_PRIME(p) = P_POINTS(p) = 0;
    P_CORPS(p) = P_ETINCELLE(p) = NULL;
    VT(p) = (void **)0x0042FEC8;
    if (!ACTIF(p)) F(uint16_t, p, 0xC) = 1;
    Y(p) = y;
    X(p) = x;
    anim(p, 0);
    uint8_t *e = nouveau(0x6C);
    if (e) jeu_anime_construire(e, s, img, 0x004360F0, 1);
    F(uint8_t *, p, 0x74) = e;
    if (!e) { erreur(0x1FB3, 1, (const char *)0x004533F8); return p; }
    F(int, e, 0x10) = 0;
    F(uint16_t, OBJ74(p), 0x66) = 0x1E;
    anim(OBJ74(p), 0x1E);
    F(int, OBJ74(p), 0x1C) = 1;
    ((M1)VT(OBJ74(p))[1])(OBJ74(p), 1);
    return p;
}

/* 0x422E30 : destructeur */
static void __fastcall panneau_detruire(uint8_t *p) {
    VT(p) = (void **)0x0042FEC8;
    if (P_CORPS(p)) { detruire(P_CORPS(p)); P_CORPS(p) = NULL; }
    if (P_ETINCELLE(p)) { detruire(P_ETINCELLE(p)); P_ETINCELLE(p) = NULL; }
    jeu_sprite_detruire(p);
}
static uint8_t *THISCALL panneau_supprimer(uint8_t *p, uint32_t f) {   /* 0x422E10 */
    panneau_detruire(p);
    if (f & 1) liberer(p);
    return p;
}

/* 0x422EB0 : à l'activation : panneau vide */
static void __fastcall panneau_activer(uint8_t *p) {
    P_ETAPE(p) = 0;
    P_PRIME(p) = 1;
    void *c = corps_simple(p);
    P_CORPS(p) = c;
    F(void *, p, 0x28) = c;
    anim(p, ANIM_PANNEAU[(int8_t)P_COULEUR(p) * 3 + (int8_t)P_ETAPE(p)]);
    P_CHANGE(p) = 1;
}
/* 0x422F40 : à la désactivation */
static void __fastcall panneau_desactiver(uint8_t *p) {
    F(void *, p, 0x28) = NULL;
    if (P_CORPS(p)) { detruire(P_CORPS(p)); P_CORPS(p) = NULL; }
}
/* 0x422F60 : une image */
static void __fastcall panneau_image(uint8_t *p) {
    if (!ACTIF(p)) return;
    if (P_CHANGE(p) && F(int, p, 0x38)) P_CHANGE(p) = 0;                 /* animation de changement finie */
    bouger(P_CORPS(p));
    anim_pas(p);
}

/* 0x423160 : une étape de plus */
static int __fastcall panneau_avancer(uint8_t *p) {
    if (P_CHANGE(p) || (int8_t)P_ETAPE(p) >= 2) return 0;
    int8_t e = (int8_t)(P_ETAPE(p) + 1);
    P_ETAPE(p) = (uint8_t)e;
    anim(p, ANIM_PANNEAU[(int8_t)P_COULEUR(p) * 3 + e]);
    P_CHANGE(p) = 1;
    return 1;
}

/* 0x422F90 : on travaille sur le panneau (une étape) ; 1 si quelque chose a changé */
static int THISCALL panneau_travailler(uint8_t *p, uint32_t couleur) {
    uint8_t c = (uint8_t)couleur;
    if (!ACTIF(p)) {                                              /* panneau absent : on le pose */
        P_COULEUR(p) = c;
        lancer(p, X(p), Y(p));
        lancer(P_ETINCELLE(p), X(p), Y(p) - HAUT_ETINCELLE[(int8_t)P_ETAPE(p)]);
        return 1;
    }
    if (P_CHANGE(p) || (int8_t)P_ETAPE(p) >= 2) return 0;
    if (P_COULEUR(p) != c) { P_COULEUR(p) = c; P_PRIME(p) = 0; }       /* un autre l'avait commencé : plus de prime */
    lancer(P_ETINCELLE(p), X(p), Y(p) - HAUT_ETINCELLE[1 + (int8_t)P_ETAPE(p)]);
    return panneau_avancer(p);
}

/* 0x423040 : on finit le panneau d'un coup (outil spécial) */
static int THISCALL panneau_finir(uint8_t *p, uint32_t couleur) {
    uint8_t c = (uint8_t)couleur;
    if (!ACTIF(p)) {
        P_COULEUR(p) = c;
        lancer(p, X(p), Y(p));
        P_POINTS(p) = 0x5A;
    } else {
        if (P_CHANGE(p) || (int8_t)P_ETAPE(p) >= 2) return 0;
        if (P_COULEUR(p) != c) { P_COULEUR(p) = c; P_PRIME(p) = 0; }
        int e = (int8_t)P_ETAPE(p) + 1;
        P_POINTS(p) = 0;
        for (; e <= 2; e++) P_POINTS(p) += POINTS_ETAPE[e];   /* les étapes restantes */
    }
    P_ETAPE(p) = 2;
    anim(p, ANIM_PANNEAU[(int8_t)P_COULEUR(p) * 3 + 2]);
    P_CHANGE(p) = 1;
    lancer(P_ETINCELLE(p), X(p), Y(p) - HAUT_ETINCELLE[2]);
    return 1;
}

/* 0x423110 : panneau terminé d'office (début de niveau) */
static void THISCALL panneau_termine(uint8_t *p, uint32_t couleur) {
    if (!ACTIF(p)) lancer(p, X(p), Y(p));
    P_PRIME(p) = 0;
    P_COULEUR(p) = (uint8_t)couleur;
    P_ETAPE(p) = 2;
    P_POINTS(p) = 0;
    anim(p, ANIM_FINI[(int8_t)(uint8_t)couleur]);
}

/* 0x4231A0 : pris en tenaille : il change de couleur */
static void THISCALL panneau_retourner(uint8_t *p, uint32_t couleur) {
    if (P_CHANGE(p)) return;
    int8_t n = (int8_t)couleur;
    anim(p, ANIM_RETOURNE[((int8_t)P_ETAPE(p) * 3 + (int8_t)P_COULEUR(p)) * 3 + n]);
    P_COULEUR(p) = (uint8_t)n;
    P_CHANGE(p) = 1;
    P_PRIME(p) = 0;
}

/* =====================================================================
 *  Bloc du niveau bonus
 * ===================================================================== */

/* 0x4231F0 : constructeur */
static uint8_t *THISCALL bloc_construire(uint8_t *b, void *s, void *img) {
    ((void (THISCALL *)(void *, void *, void *, uint32_t))0x00401210)(b, s, img, 0x0043CA98);
    VT(b) = (void **)0x0042FEF8;
    F(uint16_t, b, 0x64) = 0;
    F(void *, b, 0x68) = NULL;
    for (int i = 0; i < 4; i++) {                                 /* débris */
        void *d = nouveau(0x6C);
        if (d) ((M3)0x00418D30)(d, (uint32_t)s, (uint32_t)img, (uint32_t)i);
        F(void *, b, 0x6C + i * 4) = d;
    }
    if (!ACTIF(b)) F(uint16_t, b, 0xC) = 1;
    return b;
}
/* 0x4232C0 : destructeur */
static void __fastcall bloc_detruire(uint8_t *b) {
    VT(b) = (void **)0x0042FEF8;
    for (int i = 0; i < 4; i++)
        if (F(void *, b, 0x6C + i * 4)) { detruire(F(void *, b, 0x6C + i * 4)); F(void *, b, 0x6C + i * 4) = NULL; }
    if (F(void *, b, 0x68)) { detruire(F(void *, b, 0x68)); F(void *, b, 0x68) = NULL; }
    jeu_sprite_detruire(b);
}
static uint8_t *THISCALL bloc_supprimer(uint8_t *b, uint32_t f) {     /* 0x4232A0 */
    bloc_detruire(b);
    if (f & 1) liberer(b);
    return b;
}
/* 0x423350 : une image */
static void __fastcall bloc_image(uint8_t *b) {
    if (!ACTIF(b)) return;
    bouger(F(void *, b, 0x68));
    anim_pas(b);
}
/* 0x423370 : à l'activation */
static void __fastcall bloc_activer(uint8_t *b) {
    void *c = corps_simple(b);
    F(void *, b, 0x68) = c;
    F(void *, b, 0x28) = c;
    F(uint16_t, b, 0x64) = 0;
    anim(b, 0);
}
/* 0x4233E0 : à la désactivation */
static void __fastcall bloc_desactiver(uint8_t *b) {
    F(void *, b, 0x28) = NULL;
    if (F(void *, b, 0x68)) { detruire(F(void *, b, 0x68)); F(void *, b, 0x68) = NULL; }
}
/* 0x423400 : reçoit n coups ; 1 s'il est cassé (au 3e) */
static int THISCALL bloc_frapper(uint8_t *b, uint32_t n) {
    if (!ACTIF(b)) return 0;
    for (int i = 0; i < 4; i++) lancer(F(void *, b, 0x6C + i * 4), X(b), Y(b));
    F(uint16_t, b, 0x64) += (uint16_t)n;
    uint16_t k = F(uint16_t, b, 0x64);
    if (k < 3) { anim(b, k); return 0; }
    desactiver(b);
    return 1;
}

/* =====================================================================
 *  Projectile lancé par un joueur
 * ===================================================================== */

/* 0x423470 : constructeur */
static uint8_t *THISCALL projectile_construire(uint8_t *p, void *s, uint8_t *img, uint32_t perso) {
    ((void (THISCALL *)(void *, void *, void *, uint32_t, void *))0x004017B0)
        (p, s, F(void *, img, 0x3C), 0x00434CD0, F(void *, img, 0x23C));
    F(void *, p, 0x68) = F(void *, p, 0x6C) = NULL;
    p[0x70] = p[0x71] = 0;
    p[0x72] = (uint8_t)perso;
    VT(p) = (void **)0x0042FF28;
    void *c = corps_complet(p);
    F(void *, p, 0x68) = c;
    if (!c) erreur(0x1FB1, 1, (const char *)0x004533F8);
    else F(void *, p, 0x28) = c;
    void *z = zone(p, F(void *, p, 0x68));
    F(void *, p, 0x6C) = z;
    if (!z) erreur(0x1FB1, 2, (const char *)0x004533F8);
    if (!ACTIF(p)) F(uint16_t, p, 0xC) = 3;
    F(int, p, 0x10) = 0;
    return p;
}
/* 0x4235B0 : destructeur */
static void __fastcall projectile_detruire(uint8_t *p) {
    VT(p) = (void **)0x0042FF28;
    F(void *, p, 0x28) = NULL;
    if (F(void *, p, 0x6C)) { detruire(F(void *, p, 0x6C)); F(void *, p, 0x6C) = NULL; }
    if (F(void *, p, 0x68)) { detruire(F(void *, p, 0x68)); F(void *, p, 0x68) = NULL; }
    jeu_double_detruire(p);
}
static uint8_t *THISCALL projectile_supprimer(uint8_t *p, uint32_t f) {   /* 0x423590 */
    projectile_detruire(p);
    if (f & 1) liberer(p);
    return p;
}
/* 0x423630 : lancé à (x, y) dans le sens donné (renforcé ou non) */
static int THISCALL projectile_lancer(uint8_t *p, int x, int y, uint32_t sens, uint32_t renforce) {
    if (!activer(p, x, y)) return 0;
    int8_t r = (int8_t)renforce, d = (int8_t)sens;
    uint8_t *c = F(uint8_t *, p, 0x68);
    F(double, c, 0x28) = ((const double *)0x0045B9C8)[r];       /* vitesse : 8 ou 10 */
    F(double, F(uint8_t *, p, 0x68), 0x30) = 0.0;
    F(uint8_t *, p, 0x68)[0x38] = (uint8_t)d;
    p[0x70] = 0;
    p[0x71] = (uint8_t)r;
    anim(p, r ? 2 : ((const uint16_t *)0x0045B9C0)[(int8_t)p[0x72]]);
    F(int, p, 0x30) = d != -1;                                    /* retourné vers la droite */
    return 1;
}
/* 0x4236D0 : il touche quelque chose : il s'écrase (sauf s'il est renforcé) */
static void __fastcall projectile_toucher(uint8_t *p) {
    if (!ACTIF(p)) return;
    if (!p[0x71]) {
        anim(p, ((const uint16_t *)0x0045B9C4)[(int8_t)p[0x72]]);
        uint8_t *c = F(uint8_t *, p, 0x68);
        F(double, c, 0x28) = 0.0;
        F(double, F(uint8_t *, p, 0x68), 0x30) = 0.0;
        p[0x70] = 1;
    }
    F(uint16_t, p, 0x5C) = 0;
}
/* 0x423720 : une image */
static void __fastcall projectile_image(uint8_t *p) {
    if (!ACTIF(p)) return;
    if (p[0x70] && F(int, p, 0x38)) { desactiver(p); return; }   /* écrasement fini */
    bouger(F(void *, p, 0x68));
    anim_pas(p);
    if (X(p) < -0x20 || X(p) > 0x2A0) desactiver(p);
}

/* =====================================================================
 *  Objet qui roule sur un étage (renversé par les joueurs)
 * ===================================================================== */

/* 0x423760 : constructeur */
static uint8_t *THISCALL roulant_construire(uint8_t *o, void *s, void *img, void **joueurs, void *sons) {
    ((void (THISCALL *)(void *, void *, void *, uint32_t))0x00401210)(o, s, img, 0x0043A730);
    F(void *, o, 0x74) = sons;
    F(void *, o, 0x64) = F(void *, o, 0x68) = NULL;
    F(uint16_t, o, 0x78) = 0;
    o[0x7A] = 0;
    VT(o) = (void **)0x0042FF58;
    for (int j = 0; j < 2; j++) F(void *, o, 0x6C + j * 4) = joueurs[j];
    void *c = corps_complet(o);
    F(void *, o, 0x64) = c;
    F(void *, o, 0x28) = c;
    F(void *, o, 0x68) = zone(o, F(void *, o, 0x64));
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 3;
    F(int, o, 0x10) = 0;
    return o;
}
/* 0x423870 : destructeur */
static void __fastcall roulant_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042FF58;
    F(void *, o, 0x28) = NULL;
    if (F(void *, o, 0x68)) { detruire(F(void *, o, 0x68)); F(void *, o, 0x68) = NULL; }
    if (F(void *, o, 0x64)) { detruire(F(void *, o, 0x64)); F(void *, o, 0x64) = NULL; }
    jeu_sprite_detruire(o);
}
static uint8_t *THISCALL roulant_supprimer(uint8_t *o, uint32_t f) {   /* 0x423850 */
    roulant_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x4238E0 : lancé à (x, y) sur un étage, dans un sens */
static int THISCALL roulant_lancer(uint8_t *o, int x, int y, uint32_t etage, uint32_t sens) {
    if (!activer(o, x, y)) return 0;
    uint8_t *c = F(uint8_t *, o, 0x64);
    F(double, c, 0x28) = 8.0;
    F(double, F(uint8_t *, o, 0x64), 0x30) = 0.0;
    F(uint8_t *, o, 0x64)[0x38] = (uint8_t)sens;
    F(uint16_t, o, 0x78) = (uint16_t)etage;
    o[0x7A] = 0;
    anim(o, (int8_t)sens == -1 ? 0 : 1);
    return 1;
}
/* 0x423960 : renversé : il saute et tombe de l'immeuble */
static void __fastcall roulant_renverser(uint8_t *o) {
    if (!ACTIF(o)) return;
    if (o[0x5C] & 0x10) { F(uint8_t *, o, 0x64)[0x38] = 1; anim(o, 2); }
    else { F(uint8_t *, o, 0x64)[0x38] = 0xFF; anim(o, 3); }
    uint8_t *c = F(uint8_t *, o, 0x64);
    F(double, c, 0x28) = 2.0;
    F(double, F(uint8_t *, o, 0x64), 0x30) = 10.0;
    F(uint8_t *, o, 0x64)[0x39] = 0xFF;
    o[0x7A] = 1;
    F(uint16_t, o, 0x5C) = 0;
}
/* 0x423A10 : vitesse verticale pendant la chute (monte, ralentit, puis retombe) */
static void __fastcall roulant_chute(uint8_t *o) {
    uint8_t *c = F(uint8_t *, o, 0x64);
    if ((int8_t)c[0x39] == -1) {
        if (F(double, c, 0x30) <= 0.0) { c[0x39] = 1; return; }
        double v = F(double, c, 0x30) - 0.5;
        F(double, c, 0x30) = v < 0.0 ? 0.0 : v;
    } else F(double, c, 0x30) += 0.5;
}
/* 0x423A60 : contacts avec les joueurs et leurs projectiles */
static void __fastcall roulant_contacts(uint8_t *o) {
    for (int j = 0; j < 2; j++) {
        uint8_t *jo = F(uint8_t *, o, 0x6C + j * 4);
        if (!jo) continue;
        for (int k = 0; k < 3; k++) {
            uint8_t *pr = F(uint8_t *, F(uint8_t *, o, 0x6C + j * 4), 0xAC + k * 4);
            if (!ACTIF(pr) || !jeu_zone_contact(F(void *, o, 0x68), (uint32_t)pr)) continue;
            roulant_renverser(o);
            void *sons = F(void *, o, 0x74);
            ((M2)VT(sons)[1])(sons, 4, (uint32_t)X(o));
            /* CORRECTION : l'original écrasait le projectile n° j (celui de même numéro que le
             * joueur) au lieu de celui qui a touché ; c'est bien ce dernier qui s'écrase. */
            jeu_projectile_toucher(F(void *, F(uint8_t *, o, 0x6C + j * 4), 0xAC + k * 4));
            return;
        }
        jo = F(uint8_t *, o, 0x6C + j * 4);
        if (!ACTIF(jo)) continue;
        uint16_t e = J_ETAGE(jo);
        if (F(uint16_t, F(uint8_t *, jo, 0x4C), 8) == 2) e--;
        if (e != F(uint16_t, o, 0x78)) continue;
        if (!jeu_zone_contact(F(void *, o, 0x68), (uint32_t)jo)) continue;
        roulant_renverser(o);
        jo = F(uint8_t *, o, 0x6C + j * 4);
        if (J_BONUS(jo) == 4) {                                        /* outil n° 4 : il n'a rien */
            void *sons = F(void *, o, 0x74);
            ((M2)VT(sons)[1])(sons, 5, (uint32_t)X(o));
        } else ((M1)0x00415760)(jo, 1);                             /* le joueur est touché */
        return;
    }
}
/* 0x4239C0 : une image */
static void __fastcall roulant_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    if (o[0x7A] == 1) roulant_chute(o); else roulant_contacts(o);
    bouger(F(void *, o, 0x64));
    anim_pas(o);
    if (X(o) < -0x20 || X(o) > 0x2A0 || Y(o) > 0x200) desactiver(o);
}

void panneaux_install(void (*hook)(uint32_t, void *)) {
    hook(0x00422D00, (void *)panneau_construire);
    hook(0x00422E30, (void *)panneau_detruire);
    hook(0x00422E10, (void *)panneau_supprimer);
    hook(0x00422EB0, (void *)panneau_activer);
    hook(0x00422F40, (void *)panneau_desactiver);
    hook(0x00422F60, (void *)panneau_image);
    hook(0x00423160, (void *)panneau_avancer);
    hook(0x00422F90, (void *)panneau_travailler);
    hook(0x00423040, (void *)panneau_finir);
    hook(0x00423110, (void *)panneau_termine);
    hook(0x004231A0, (void *)panneau_retourner);
    hook(0x004231F0, (void *)bloc_construire);
    hook(0x004232C0, (void *)bloc_detruire);
    hook(0x004232A0, (void *)bloc_supprimer);
    hook(0x00423350, (void *)bloc_image);
    hook(0x00423370, (void *)bloc_activer);
    hook(0x004233E0, (void *)bloc_desactiver);
    hook(0x00423400, (void *)bloc_frapper);
    hook(0x00423470, (void *)projectile_construire);
    hook(0x004235B0, (void *)projectile_detruire);
    hook(0x00423590, (void *)projectile_supprimer);
    hook(0x00423630, (void *)projectile_lancer);
    hook(0x004236D0, (void *)projectile_toucher);
    hook(0x00423720, (void *)projectile_image);
    hook(0x00423760, (void *)roulant_construire);
    hook(0x00423870, (void *)roulant_detruire);
    hook(0x00423850, (void *)roulant_supprimer);
    hook(0x004238E0, (void *)roulant_lancer);
    hook(0x00423960, (void *)roulant_renverser);
    hook(0x00423A10, (void *)roulant_chute);
    hook(0x00423A60, (void *)roulant_contacts);
    hook(0x004239C0, (void *)roulant_image);
}
