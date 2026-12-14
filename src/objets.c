/* =====================================================================
 *  Objets du jeu (projectiles des boss, caisse, cœurs...) - réécriture
 * =====================================================================
 *  Petits objets animés créés par les boss ou les joueurs. Comme les ennemis, ce
 *  sont des sprites (voir sprites.c) avec souvent une physique (0x28 / 0x64) et
 *  une zone de collision.
 */
#include "objet_base.h"


typedef void (THISCALL *Son2)(void *, uint32_t, int);
typedef void (THISCALL *Lancer3)(void *, int, int, uint32_t);
typedef int  (THISCALL *Collision)(void *, void *);

#define anim_lancer(o, n) jeu_anim_lancer(o, n)
#define anim_avancer(o)   jeu_anim_avancer(o)
#define anim_arret(o)     jeu_anim_arreter(o)
#define collision(c, o)   ((Collision)0x00423F30)(c, o)
#define detruire_projectile(p) jeu_projectile_toucher(p)
#define blesser_joueur(j) jeu_joueur_degats(j, 0)
#define emporter_joueur(j, a, b) jeu_joueur_capture(j, a, b)
#define desactiver(o)     ((M0)VT(o)[6])(o)

#define FINI(o)     F(int, o, 0x38)
#define CONTACTS(o) F(uint16_t, o, 0x5C)
#define VX(p)       F(double, p, 0x28)
#define VY(p)       F(double, p, 0x30)
#define DIR(p)      F(int8_t, p, 0x38)
#define DIRV(p)     F(int8_t, p, 0x39)

static void son(void *s, int n, int x) { ((Son2)VT(s)[1])(s, n, x); }
static void placer_x(uint8_t *ph, double x) { F(double, ph, 0x10) = x; F(int, F(void *, ph, 8), 0x14) = (int)x; }
static void placer_y(uint8_t *ph, double y) { F(double, ph, 0x18) = y; F(int, F(void *, ph, 8), 0x18) = (int)y; }
static void bouger(uint8_t *ph) { ((M0)VT(ph)[1])(ph); }
static void lancer(void *o, int x, int y, uint32_t s) { ((Lancer3)VT(o)[5])(o, x, y, s); }
static int etage_joueur(uint8_t *j) {
    return F(int16_t, F(uint8_t *, j, 0x4C), 8) == 2 ? J_ETAGE(j) - 1 : J_ETAGE(j);
}
/* place un objet : par sa physique s'il en a une, sinon directement */
static void poser_x(uint8_t *o, int x) { uint8_t *ph = F(uint8_t *, o, 0x28); if (ph) placer_x(ph, x); else X(o) = x; }
static void poser_y(uint8_t *o, int y) { uint8_t *ph = F(uint8_t *, o, 0x28); if (ph) placer_y(ph, y); else Y(o) = y; }
/* crée une physique (0x40 octets) et, si demandé, une zone de collision */
static void *creer_physique(uint8_t *o) {
    void *m = nouveau(0x40);
    return m ? (jeu_vitesse_construire(m, (uint32_t)o), m) : NULL;
}
static void *creer_collision(uint8_t *o, void *ph) {
    void *m = nouveau(0xC);
    return m ? (jeu_zone_construire(m, (uint32_t)o, (uint32_t)ph), m) : NULL;
}

/* =====================================================================
 *  La caisse (classe 0x42F888) : tombe ; renvoyée par un tir ou un joueur.
 *  0x64 sorte (animation de base), 0x65 0 = tombe, 1 = renvoyée,
 *  0x68 physique, 0x6C collisions, 0x70/0x74 joueurs, 0x78 sons
 * ===================================================================== */
#define CAISSE_SORTE(o)      F(uint8_t, o, 0x64)   /* animation de base */
#define CAISSE_RENVOYEE(o)   F(uint8_t, o, 0x65)   /* 0 tombe, 1 renvoyée */
#define CA_PH(o) F(uint8_t *, o, 0x68)

/* 0x411720 : lance la caisse en x, y (sorte = animation) */
static int THISCALL caisse_lancer(uint8_t *o, int x, int y, uint32_t sorte) {
    if (!((int (THISCALL *)(void *, int, int, uint32_t))0x004012E0)(o, x, y, 0)) return 0;
    CAISSE_SORTE(o) = (uint8_t)sorte;
    VX(CA_PH(o)) = 0.0;
    VY(CA_PH(o)) = 0.0;
    DIRV(CA_PH(o)) = 1;
    CAISSE_RENVOYEE(o) = 0;
    anim_lancer(o, (uint16_t)(int16_t)(int8_t)CAISSE_SORTE(o));
    return 1;
}
/* 0x411780 : renvoyée (vers la droite si le choc vient de la gauche) */
static void __fastcall caisse_renvoyer(uint8_t *o) {
    if (!ACTIF(o)) return;
    if (CONTACTS(o) & 0x10) { DIR(CA_PH(o)) = 1;  anim_lancer(o, (uint16_t)((int16_t)(int8_t)CAISSE_SORTE(o) + 9)); }
    else                    { DIR(CA_PH(o)) = -1; anim_lancer(o, (uint16_t)((int16_t)(int8_t)CAISSE_SORTE(o) + 6)); }
    VX(CA_PH(o)) = 2.0;
    VY(CA_PH(o)) = 10.0;
    DIRV(CA_PH(o)) = -1;
    CAISSE_RENVOYEE(o) = 1;
    CONTACTS(o) = 0;
}
/* 0x411860 : gravité pendant le renvoi (monte puis retombe) */
static void __fastcall caisse_gravite(uint8_t *o) {
    uint8_t *ph = CA_PH(o);
    if (DIRV(ph) == -1) {
        if (VY(ph) <= 0.0) { DIRV(ph) = 1; return; }
        VY(ph) -= 0.5;
        if (VY(ph) < 0.0) VY(ph) = 0.0;
        return;
    }
    VY(ph) -= -0.5;
}
/* 0x4118B0 : contacts : un tir ou un joueur la renvoie ; le joueur touché est emporté */
static void __fastcall caisse_contacts(uint8_t *o) {
    void *coll = F(void *, o, 0x6C);
    for (int p = 0; p < 2; p++) {
        uint8_t *j = F(uint8_t *, o, 0x70 + 4 * p);
        if (!j) continue;
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, F(uint8_t *, o, 0x70 + 4 * p), 0xAC + 4 * i);
            if (!ACTIF(pr) || !collision(coll, pr)) continue;
            caisse_renvoyer(o);
            /* l'original détruit le projectile n° p (et non i) du joueur : conservé tel quel */
            detruire_projectile(F(uint8_t *, F(uint8_t *, o, 0x70 + 4 * p), 0xAC + 4 * p));
            return;
        }
        j = F(uint8_t *, o, 0x70 + 4 * p);
        if (!ACTIF(j) || !collision(coll, j)) continue;
        caisse_renvoyer(o);
        son(F(void *, o, 0x78), 0x10, X(o));
        emporter_joueur(F(uint8_t *, o, 0x70 + 4 * p), 0, 0);
        return;
    }
}
/* 0x4117F0 : une image */
static void __fastcall caisse_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    if (CAISSE_RENVOYEE(o) == 0) { VY(CA_PH(o)) -= -0.5; caisse_contacts(o); }
    else if (CAISSE_RENVOYEE(o) == 1) caisse_gravite(o);
    bouger(CA_PH(o));
    anim_avancer(o);
    if (X(o) < -0x20 || X(o) > 0x2A0 || Y(o) > 0x200) desactiver(o);
}

/* =====================================================================
 *  Projectile du sauteur (classe 0x42F8D0) : 0x64 physique, 0x68 collisions,
 *  0x6C lanceur, 0x70 étage (4 = tir vertical), 0x72 sorte (0 gauche, 1 droite,
 *  2 haut, 3 bas), 0x73 état (0 départ, 1 vol, 2 détruit)
 * ===================================================================== */
#define TIR_SORTE(o)         F(uint8_t, o, 0x72)   /* 0 gauche, 1 droite, 2 haut, 3 bas */
#define TIR_ETAT(o)          F(uint8_t, o, 0x73)   /* 0 départ, 1 vol, 2 détruit */
#define TIR_ETAGE(o)         F(uint16_t, o, 0x70)   /* 4 = tir vertical */
#define PJ_PH(o) F(uint8_t *, o, 0x64)
#define ANIM_TIR ((const uint16_t *)0x00457458)                 /* [sorte*2] départ, [sorte*2+1] vol */

/* 0x411AC0 : apparition */
static void __fastcall pj_apparaitre(uint8_t *o) {
    VX(PJ_PH(o)) = 0.0;
    VY(PJ_PH(o)) = 0.0;
    TIR_SORTE(o) = (uint8_t)F(uint16_t, o, 0x5E);
    TIR_ETAT(o) = 0;
    anim_lancer(o, ANIM_TIR[(int8_t)TIR_SORTE(o) * 2]);
    TIR_ETAGE(o) = (TIR_SORTE(o) & 2) ? 4 : F(uint16_t, F(uint8_t *, o, 0x6C), 0x6E);
    F(int, o, 0x1C) = TIR_ETAGE(o) * 100 + 30;
}
/* 0x411C50 : contacts : détruit par un tir ; blesse le joueur touché (sur son étage, sauf tir vertical) */
static void __fastcall pj_contacts(uint8_t *o) {
    for (int p = 0; p < 2; p++) {
        uint8_t *j = F(uint8_t *, F(uint8_t *, o, 0x6C), 0x84 + 4 * p);
        if (!j || !ACTIF(j)) continue;
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, F(uint8_t *, F(uint8_t *, o, 0x6C), 0x84 + 4 * p), 0xAC + 4 * i);
            if (!ACTIF(pr) || !collision(F(void *, o, 0x68), pr)) continue;
            detruire_projectile(pr);
            TIR_ETAT(o) = 2;
        }
        j = F(uint8_t *, F(uint8_t *, o, 0x6C), 0x84 + 4 * p);
        if (!(TIR_SORTE(o) & 2) && TIR_ETAGE(o) != (uint16_t)etage_joueur(j)) continue;
        j = F(uint8_t *, F(uint8_t *, o, 0x6C), 0x84 + 4 * p);
        if (!ACTIF(j) || !collision(F(void *, o, 0x68), j)) continue;
        blesser_joueur(F(uint8_t *, F(uint8_t *, o, 0x6C), 0x84 + 4 * p));
        TIR_ETAT(o) = 2;
    }
}
/* 0x411B30 : une image */
static void __fastcall pj_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    anim_avancer(o);
    bouger(PJ_PH(o));
    pj_contacts(o);
    switch (TIR_ETAT(o)) {
    case 0:                                                     /* départ : à la fin de l'animation, s'envole */
        if (!FINI(o)) return;
        switch (TIR_SORTE(o)) {
        case 0: VX(PJ_PH(o)) = 8.0; DIR(PJ_PH(o)) = -1; break;
        case 1: VX(PJ_PH(o)) = 8.0; DIR(PJ_PH(o)) = 1; break;
        case 2: VY(PJ_PH(o)) = 8.0; DIRV(PJ_PH(o)) = -1; break;
        case 3: VY(PJ_PH(o)) = 8.0; DIRV(PJ_PH(o)) = 1; break;
        }
        TIR_ETAT(o) = 1;
        anim_lancer(o, ANIM_TIR[(int8_t)TIR_SORTE(o) * 2 + 1]);
        return;
    case 1:                                                     /* vol : disparaît hors de l'écran */
        if (TIR_SORTE(o) & 2) { if (Y(o) < -0x28 || Y(o) > 0x208) desactiver(o); }
        else if (X(o) < -0x28 || X(o) > 0x2A8) desactiver(o);
        return;
    case 2:
        desactiver(o);
        return;
    }
}

/* =====================================================================
 *  Le cœur du boss volant (classe 0x42F900) : zone dangereuse qui suit le boss.
 *  0x64 physique, 0x68 collisions, 0x6C sons, 0x70 boss
 * ===================================================================== */
/* 0x411E10 : apparition */
static void __fastcall coeur_apparaitre(uint8_t *o) {
    void *m = nouveau(0x28);
    void *ph = m ? (((M1)0x004241D0)(m, (uint32_t)o), m) : NULL;
    F(void *, o, 0x64) = ph;
    F(void *, o, 0x28) = ph;
    F(void *, o, 0x68) = creer_collision(o, F(void *, o, 0x64));
}
/* 0x411EB0 : disparition */
static void __fastcall coeur_disparaitre(uint8_t *o) {
    F(void *, o, 0x28) = NULL;
    void *c = F(void *, o, 0x68);
    if (c) { ((M1)VT(c)[0])(c, 1); F(void *, o, 0x68) = NULL; }
    c = F(void *, o, 0x64);
    if (c) { ((M1)VT(c)[0])(c, 1); F(void *, o, 0x64) = NULL; }
}
/* 0x411F30 : contacts : blesse le joueur ; les tirs (non renforcés) s'y écrasent */
static void __fastcall coeur_contacts(uint8_t *o) {
    for (int p = 0; p < 2; p++) {
        uint8_t *j = F(uint8_t *, F(uint8_t *, o, 0x70), 0x84 + 4 * p);
        if (!j) continue;
        if (ACTIF(j) && !F(int, j, 0x78) && J_BONUS(j) != 4 && collision(F(void *, o, 0x68), j))
            blesser_joueur(F(uint8_t *, F(uint8_t *, o, 0x70), 0x84 + 4 * p));
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, F(uint8_t *, F(uint8_t *, o, 0x70), 0x84 + 4 * p), 0xAC + 4 * i);
            if (!ACTIF(pr) || pr[0x71] || !collision(F(void *, o, 0x68), pr)) continue;
            detruire_projectile(F(uint8_t *, F(uint8_t *, F(uint8_t *, o, 0x70), 0x84 + 4 * p), 0xAC + 4 * i));
            son(F(void *, o, 0x6C), 5, X(o));
        }
    }
}
/* 0x411EF0 : une image : suit le boss, disparaît avec lui */
static void __fastcall coeur_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    uint8_t *b = F(uint8_t *, o, 0x70);
    if (!ACTIF(b)) { desactiver(o); return; }
    coeur_contacts(o);
    b = F(uint8_t *, o, 0x70);
    X(o) = X(b);
    Y(o) = Y(b);
    anim_avancer(o);
}

/* =====================================================================
 *  Affichage des cœurs d'un joueur (classe 0x42F930) : 0x64 nombre (8 au plus),
 *  0x68 durée de l'animation de gain / perte
 * ===================================================================== */
/* 0x412060 : apparition */
static void __fastcall coeurs_apparaitre(uint8_t *o) {
    F(uint16_t, o, 0x64) = 8;
    F(int, o, 0x68) = 0;
    anim_arret(o);
    anim_lancer(o, F(uint16_t, o, 0x64));
}
/* 0x412090 : une image */
static void __fastcall coeurs_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    if (F(int, o, 0x68)) { F(int, o, 0x68)--; anim_avancer(o); return; }
    anim_lancer(o, F(uint16_t, o, 0x64));
    anim_avancer(o);
}
/* 0x4120D0 : gagne un cœur (0 si déjà au maximum) */
static int __fastcall coeurs_ajouter(uint8_t *o) {
    uint16_t n = ++F(uint16_t, o, 0x64);
    if (n > 8) { F(uint16_t, o, 0x64) = 8; return 0; }
    F(int, o, 0x68) = 90;
    anim_lancer(o, (uint16_t)(n + 8));
    return 1;
}

/* =====================================================================
 *  Visage du boss (classe 0x42F960, carte de 2 x 8 tuiles) : 0x4C expression,
 *  0x50 expression affichée (redessine quand elle change)
 * ===================================================================== */
#define TUILES_VISAGE ((const uint16_t *)0x00457488)            /* [(expression*2 + ligne)*8 + colonne] */
/* 0x4121D0 : une image */
static void __fastcall visage_image(uint8_t *o) {
    ((M0)0x00403510)(o);
    if (F(int, o, 0x4C) == F(int, o, 0x50)) return;
    for (int l = 0; l < 2; l++)
        for (int c = 0; c < 8; c++) {
            int t = F(int, F(uint8_t *, o, 0x34), 8);          /* taille d'une tuile */
            RECT r = { c * t, l * t, c * t + t, l * t + t };
            ((void (THISCALL *)(void *, uint32_t, RECT *))0x00403740)(o, TUILES_VISAGE[(l + F(int, o, 0x4C) * 2) * 8 + c], &r);
        }
    F(int, o, 0x50) = F(int, o, 0x4C);
}
/* 0x412250 : force le redessin */
static void __fastcall visage_redessiner(uint8_t *o) {
    if (!ACTIF(o)) return;
    void **vt = VT(o);
    ((M0)vt[3])(o);
    F(int, o, 0x50) = 0x10;
    ((M0)vt[2])(o);
}

/* =====================================================================
 *  Bloc tombant du boss volant (classe 0x42F988) : tombe sur un étage, puis
 *  repart vers le haut (mode « visé »), ou rebondit 5 fois en avançant (mode « ligne »).
 *  0x5E : bits 0..3 étage, bit 4 mode ligne ; 0x5F : bits 0..3 côté, bit 4 rebond vers le haut
 *  0x64 physique, 0x68 collisions, 0x6C sa main, 0x70/0x74 joueurs, 0x78 sons,
 *  0x7C minuteur, 0x80 hauteur d'arrivée, 0x84 rebonds restants, 0x88 état
 * ===================================================================== */
#define BLOC_ETAT(o)         F(uint8_t, o, 0x88)   /* état */
#define BLOC_ETAGE_MODE(o)   F(uint8_t, o, 0x5E)   /* bits 0..3 étage, bit 4 mode ligne */
#define BLOC_COTE(o)         F(uint8_t, o, 0x5F)   /* bits 0..3 côté, bit 4 rebond vers le haut */
#define BLOC_MINUTEUR(o)     F(int, o, 0x7C)   /* minuteur */
#define BLOC_ARRIVEE(o)      F(int, o, 0x80)   /* hauteur d'arrivée */
#define BLOC_REBONDS(o)      F(int, o, 0x84)   /* rebonds restants */
#define BL_PH(o) F(uint8_t *, o, 0x64)
#define HAUTEUR_BLOC ((const int *)0x004576D0)                  /* [étage] */
#define X_BLOC       ((const int *)0x004576E0)                  /* [côté] */

/* 0x4124F0 : mode visé : tombe sur l'étage choisi */
static void __fastcall bloc_vise(uint8_t *o) {
    DIRV(BL_PH(o)) = 1;
    VY(BL_PH(o)) = 8.0;
    BLOC_ETAT(o) = 0;
    BLOC_ARRIVEE(o) = HAUTEUR_BLOC[BLOC_ETAGE_MODE(o) & 0xF];
}
/* 0x412520 : mode ligne : part d'un bord de l'écran */
static void __fastcall bloc_ligne(uint8_t *o) {
    DIR(BL_PH(o)) = (BLOC_COTE(o) & 0xF) ? -1 : 1;
    DIRV(BL_PH(o)) = 1;
    VY(BL_PH(o)) = 8.0;
    poser_x(o, X_BLOC[(F(uint16_t, o, 0x5E) >> 8) & 0xF]);
    BLOC_ETAT(o) = 0;
    BLOC_ARRIVEE(o) = HAUTEUR_BLOC[BLOC_ETAGE_MODE(o) & 0xF];
}
/* 0x412400 : apparition (avec sa main) */
static void __fastcall bloc_apparaitre(uint8_t *o) {
    F(void *, o, 0x64) = creer_physique(o);
    F(void *, o, 0x28) = F(void *, o, 0x64);
    F(void *, o, 0x68) = creer_collision(o, F(void *, o, 0x64));
    F(int, o, 0x1C) = 0x198;
    BLOC_ETAT(o) = 0;
    BLOC_MINUTEUR(o) = 0;
    anim_lancer(o, 5);
    if (BLOC_ETAGE_MODE(o) & 0xF0) bloc_ligne(o); else bloc_vise(o);
    lancer(F(void *, o, 0x6C), X(o), Y(o), 0);
    F(int, F(uint8_t *, o, 0x6C), 0x1C) = F(int, o, 0x1C) - 1;
}
/* 0x412630 : mode visé : posé une seconde, puis remonte et disparaît */
static void __fastcall bloc_etat_vise(uint8_t *o) {
    switch (BLOC_ETAT(o)) {
    case 0:
        if (Y(o) < BLOC_ARRIVEE(o)) return;
        placer_y(BL_PH(o), BLOC_ARRIVEE(o));
        VY(BL_PH(o)) = 0.0;
        BLOC_MINUTEUR(o) = 60;
        BLOC_ETAT(o) = 1;
        return;
    case 1:
        if (--BLOC_MINUTEUR(o)) return;
        DIRV(BL_PH(o)) = -1;
        VY(BL_PH(o)) = 4.0;
        BLOC_ETAT(o) = 2;
        return;
    case 2:
        if (Y(o) < -0x20) desactiver(o);
        return;
    }
}
/* 0x4126D0 : mode ligne : rebondit 5 fois en avançant, puis remonte */
static void __fastcall bloc_etat_ligne(uint8_t *o) {
    switch (BLOC_ETAT(o)) {
    case 0:
        if (Y(o) < BLOC_ARRIVEE(o)) return;
        placer_y(BL_PH(o), BLOC_ARRIVEE(o));
        if (BLOC_COTE(o) & 0xF0) DIRV(BL_PH(o)) = -1;
        VX(BL_PH(o)) = 2.0;
        VY(BL_PH(o)) = 2.0;
        BLOC_REBONDS(o) = 5;
        BLOC_MINUTEUR(o) = 0x38;
        BLOC_ETAT(o) = 1;
        return;
    case 1:
        if (--BLOC_MINUTEUR(o)) return;
        DIRV(BL_PH(o)) = -DIRV(BL_PH(o));
        BLOC_MINUTEUR(o) = 0x38;
        if (--BLOC_REBONDS(o)) return;
        DIRV(BL_PH(o)) = -1;
        VX(BL_PH(o)) = 0.0;
        VY(BL_PH(o)) = 4.0;
        BLOC_ETAT(o) = 2;
        return;
    case 2:
        if (Y(o) < -0x20) desactiver(o);
        return;
    }
}
/* 0x4127D0 : contacts : les tirs (non renforcés) s'y écrasent ; il emporte le joueur touché */
static void __fastcall bloc_contacts(uint8_t *o) {
    for (int p = 0; p < 2; p++) {
        if (!F(void *, o, 0x70 + 4 * p)) continue;
        for (int i = 0; i < 3; i++) {
            uint8_t *pr = F(uint8_t *, F(uint8_t *, o, 0x70 + 4 * p), 0xAC + 4 * i);
            if (!ACTIF(pr) || pr[0x71] || !collision(F(void *, o, 0x68), pr)) continue;
            detruire_projectile(F(uint8_t *, F(uint8_t *, o, 0x70 + 4 * p), 0xAC + 4 * i));
            son(F(void *, o, 0x78), 5, X(o));
        }
        uint8_t *j = F(uint8_t *, o, 0x70 + 4 * p);
        if (!ACTIF(j) || J_ETAT(j) == 8 || F(int, j, 0x78) || J_BONUS(j) == 4) continue;
        if (!collision(F(void *, o, 0x68), j)) continue;
        emporter_joueur(F(uint8_t *, o, 0x70 + 4 * p), 0, 0);
        son(F(void *, o, 0x78), 0x1C, X(o));
    }
}
/* 0x4125A0 : une image (la main suit le bloc) */
static void __fastcall bloc_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    anim_avancer(o);
    bouger(BL_PH(o));
    bloc_contacts(o);
    poser_x(F(uint8_t *, o, 0x6C), X(o));
    poser_y(F(uint8_t *, o, 0x6C), Y(o));
    if (BLOC_ETAGE_MODE(o) & 0xF0) bloc_etat_ligne(o); else bloc_etat_vise(o);
}

/* =====================================================================
 *  Objets à ramasser (classe 0x42FA00 : bonus, points...) : 0x10 posé,
 *  0x64 physique, 0x68 sorte, 0x6A étage, 0x6C durée de vie (-1 = illimitée)
 * ===================================================================== */
#define OB_PH(o) F(uint8_t *, o, 0x64)
#define SOL_OBJET ((const int *)0x00457AA0)                     /* [étage] */

static void *liberer_si(void *o, uint32_t f);

/* =====================================================================
 *  Fumée (classe 0x42FBD8, 0x68 octets) : monte puis disparaît à la fin de son animation
 *  0x5E sorte (0, 1, 2 : vitesse de montée 1, 2 ou 4)   0x64 physique
 * ===================================================================== */
#define anim_avancer_fin(o) jeu_anim_avancer_fin(o)   /* 1 = animation terminée */

/* 0x418B70 : constructeur */
static uint8_t *THISCALL fumee_construire(uint8_t *o, void *s, void *img) {
    jeu_sprite_construire(o, s, img, (const void *)0x0043CCD8);
    F(void *, o, 0x64) = NULL;
    VT(o) = (void **)0x0042FBD8;
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 3;
    F(uint32_t, o, 0x10) = 0;
    return o;
}
/* 0x418BD0 : destructeur */
static void __fastcall fumee_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042FBD8;
    void *ph = F(void *, o, 0x64);
    if (ph) { ((M1)VT(ph)[0])(ph, 1); F(void *, o, 0x64) = NULL; }
    jeu_sprite_detruire(o);
}
static void *THISCALL fumee_supprimer(uint8_t *o, uint32_t f) { fumee_detruire(o); return liberer_si(o, f); }  /* 0x418BB0 */
/* 0x418C30 : apparition */
static void __fastcall fumee_apparaitre(uint8_t *o) {
    static const double MONTEE[3] = { 1.0, 2.0, 4.0 };
    uint8_t *ph = creer_physique(o);
    F(void *, o, 0x64) = ph;
    F(void *, o, 0x28) = ph;
    anim_arret(o);
    anim_lancer(o, F(uint16_t, o, 0x5E));
    ph = F(uint8_t *, o, 0x64);
    DIRV(ph) = -1;
    uint16_t sorte = F(uint16_t, o, 0x5E);
    if (sorte < 3) VY(ph) = MONTEE[sorte];
}
/* 0x418D00 : une image */
static void __fastcall fumee_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    if (anim_avancer_fin(o)) { desactiver(o); return; }
    bouger(F(uint8_t *, o, 0x64));
}

/* =====================================================================
 *  Débris projeté (classe 0x42FC08) : petit bond, puis chute jusqu'à sortir de l'écran
 *  0x64 sorte (0..3 : vitesse et direction de départ)   0x68 physique
 * ===================================================================== */
#define DEBRIS_SORTE(o)      F(uint8_t, o, 0x64)   /* 0..3 : vitesse et direction de départ */
#define DEBRIS_VX  ((const double *)0x00458A48)    /* 2, 2, 4, 4 */
#define DEBRIS_VY  ((const double *)0x00458A68)    /* 8, 8, 4, 4 */
#define DEBRIS_DIR ((const int8_t *)0x00458A88)    /* -1, +1, -1, +1 */
#define GRAVITE_DEBRIS (*(const double *)0x0042FC38) /* 0,8 */

/* 0x418D30 : constructeur */
static uint8_t *THISCALL debris_construire(uint8_t *o, void *s, void *img, int8_t sorte) {
    jeu_sprite_construire(o, s, img, (const void *)0x0043CB00);
    F(void *, o, 0x68) = NULL;
    F(uint32_t, o, 0x10) = 0;
    DEBRIS_SORTE(o) = (uint8_t)sorte;
    VT(o) = (void **)0x0042FC08;
    F(int, o, 0x1C) = 200;
    return o;
}
/* 0x418D90 : destructeur */
static void __fastcall debris_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042FC08;
    void *ph = F(void *, o, 0x68);
    if (ph) { ((M1)VT(ph)[0])(ph, 1); F(void *, o, 0x68) = NULL; }
    jeu_sprite_detruire(o);
}
static void *THISCALL debris_supprimer(uint8_t *o, uint32_t f) { debris_detruire(o); return liberer_si(o, f); }  /* 0x418D70 */
/* 0x418DF0 : apparition */
static void __fastcall debris_apparaitre(uint8_t *o) {
    uint8_t *ph = creer_physique(o);
    int8_t sorte = (int8_t)DEBRIS_SORTE(o);
    F(void *, o, 0x68) = ph;
    F(void *, o, 0x28) = ph;
    VX(ph) = DEBRIS_VX[sorte];
    VY(F(uint8_t *, o, 0x68)) = DEBRIS_VY[sorte];
    DIR(F(uint8_t *, o, 0x68)) = DEBRIS_DIR[sorte];
    DIRV(F(uint8_t *, o, 0x68)) = -1;
    anim_lancer(o, (uint16_t)(int16_t)sorte);
}
/* 0x418E90 : une image : monte en ralentissant, puis retombe ; disparaît sous l'écran */
static void __fastcall debris_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    uint8_t *ph = F(uint8_t *, o, 0x68);
    if (DIRV(ph) == -1) {                                       /* montée */
        double v = VY(ph) - GRAVITE_DEBRIS;
        VY(ph) = v < 0.0 ? 0.0 : v;
        if (VY(ph) <= 0.0) DIRV(ph) = 1;                        /* sommet atteint : on retombe */
    } else {                                                    /* chute : de plus en plus vite */
        VY(ph) += GRAVITE_DEBRIS;
        if (Y(o) > 0x1E0) { desactiver(o); return; }
    }
    bouger(ph);
    anim_avancer(o);
}

/* 0x4135E0 : constructeur (« s » scène, « img » banque d'images) */
static uint8_t *THISCALL objet_construire(uint8_t *o, void *s, void *img) {
    jeu_sprite_construire(o, s, img, (const void *)0x00436D80);
    VT(o) = (void **)0x0042F9D8;
    F(void *, o, 0x64) = NULL;
    o[0x68] = 0;
    F(uint16_t, o, 0x6A) = 0;
    F(uint32_t, o, 0x6C) = 0;
    F(int, o, 0x1C) = 20;
    return o;
}
/* 0x413640 : destructeur (libère la physique) */
static void __fastcall objet_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F9D8;
    void *ph = F(void *, o, 0x64);
    if (ph) { ((M1)VT(ph)[0])(ph, 1); F(void *, o, 0x64) = NULL; }
    jeu_sprite_detruire(o);
}
/* 0x413620 */
static void *THISCALL objet_supprimer(uint8_t *o, uint32_t f) { objet_detruire(o); return liberer_si(o, f); }
/* 0x4136A0 : lâche l'objet (posé = déjà au sol et permanent ; sinon petit bond, 20 secondes)
   CHANGEMENT de gameplay (édition DX) : un objet tombé reste 20 s au lieu de
   15 s (900 images d'origine), autant qu'un bonus (joueurs.c, DUREE_BONUS) */
#define DUREE_OBJET_TOMBE 1200
static int THISCALL objet_lacher(uint8_t *o, int x, int y, uint32_t etage, uint32_t sorte, int pose) {
    if (!((int (THISCALL *)(void *, int, int, uint32_t))0x004012E0)(o, x, y, 0)) return 0;
    F(uint16_t, o, 0x6A) = (uint16_t)etage;
    o[0x68] = (uint8_t)sorte;
    F(int, o, 0x1C) = F(uint16_t, o, 0x6A) * 100 + 20;
    if (pose) {
        F(int, o, 0x10) = 1;
        VY(OB_PH(o)) = 0.0;
        F(uint32_t, o, 0x6C) = 0xFFFFFFFF;
        anim_lancer(o, (uint16_t)(int16_t)(int8_t)o[0x68]);
    } else {
        F(int, o, 0x10) = 0;
        VY(OB_PH(o)) = 4.0;
        DIRV(OB_PH(o)) = -1;
        F(int, o, 0x6C) = DUREE_OBJET_TOMBE;
        anim_lancer(o, (uint16_t)((int16_t)(int8_t)o[0x68] + 9));
    }
    return 1;
}
/* 0x413760 : apparition */
static void __fastcall objet_apparaitre(uint8_t *o) {
    F(void *, o, 0x64) = creer_physique(o);
    F(void *, o, 0x28) = F(void *, o, 0x64);
    anim_arret(o);
}
/* 0x4137D0 : disparition */
static void __fastcall objet_disparaitre(uint8_t *o) {
    F(void *, o, 0x28) = NULL;
    void *ph = F(void *, o, 0x64);
    if (ph) { ((M1)VT(ph)[0])(ph, 1); F(void *, o, 0x64) = NULL; }
}
/* 0x413830 : dessin : clignote pendant les 5 dernières secondes
   CHANGEMENT (édition DX, affichage seulement) : clignotement 6 fois plus lent (caché
   6 images sur 12, au lieu d'une image sur deux) */
static int __fastcall objet_dessiner(uint8_t *o) {
    uint32_t t = F(uint32_t, o, 0x6C);
    if (t < 300 && (t / 6) % 2) return 1;
    return ((int (__fastcall *)(void *))0x00401450)(o);
}
/* 0x413850 : gravité : petit bond puis se pose sur son étage */
static void __fastcall objet_gravite(uint8_t *o) {
    uint8_t *ph = OB_PH(o);
    if (DIRV(ph) == -1) {
        if (VY(ph) <= 0.0) { DIRV(ph) = 1; return; }
        VY(ph) -= 0.5;
        if (VY(ph) < 0.0) VY(ph) = 0.0;
        return;
    }
    int sol = SOL_OBJET[F(uint16_t, o, 0x6A)];
    if (Y(o) < sol) { VY(ph) -= -0.5; return; }
    placer_y(ph, sol);
    VY(OB_PH(o)) = 0.0;
    anim_lancer(o, (uint16_t)(int16_t)(int8_t)o[0x68]);
    F(int, o, 0x10) = 1;
}
/* 0x413900 : valeur de l'objet (table selon sa sorte) */
static int __fastcall objet_valeur(uint8_t *o) { return ((const int *)0x00457AB0)[(int8_t)o[0x68]]; }
/* 0x413910 : l'écran boucle */
static void __fastcall objet_bords(uint8_t *o) {
    const int *b = (const int *)0x00457A98;                     /* {minimum, maximum} */
    if (X(o) < b[0]) placer_x(OB_PH(o), b[1]);
    else if (X(o) > b[1]) placer_x(OB_PH(o), b[0]);
}
/* 0x4137F0 : une image */
static void __fastcall objet_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    if (--F(int, o, 0x6C) == 0) { desactiver(o); return; }
    bouger(OB_PH(o));
    if (!F(int, o, 0x10)) objet_gravite(o);
    objet_bords(o);
    anim_avancer(o);
}

/* =====================================================================
 *  Points affichés (classe 0x42FA38) : petit nombre qui apparaît quand on marque
 *  0x64 physique, 0x68 âge (pour l'effet d'apparition)
 * ===================================================================== */
#define ANIM_POINTS ((const uint16_t *)0x00457AF0)              /* [sorte*8 + valeur] */
#define ECRASEMENT  ((const int *)0x00457B10)                   /* [âge & 15] */

/* 0x413F10 : apparition */
static void __fastcall points_apparaitre(uint8_t *o) {
    F(int, o, 0x68) = 0;
    anim_arret(o);
    anim_lancer(o, 0);
}
/* 0x413F30 : choisit l'image selon la valeur (10, 20, 30, 50, 80, 90, 100 ou 200 points) */
static void THISCALL points_valeur(uint8_t *o, uint32_t sorte, int valeur) {
    int k;
    switch (valeur) {
    case 10: k = 0; break;   case 20: k = 1; break;   case 30: k = 2; break;   case 50: k = 3; break;
    case 80: k = 4; break;   case 90: k = 5; break;   case 100: k = 6; break;  case 200: k = 7; break;
    default: anim_lancer(o, 0); return;
    }
    anim_lancer(o, ANIM_POINTS[(int8_t)sorte * 8 + k]);
}
/* 0x414100 : une image : disparaît à la fin de l'animation */
static void __fastcall points_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    bouger(F(uint8_t *, o, 0x64));
    F(int, o, 0x68)++;
    if (jeu_anim_avancer_fin(o)) desactiver(o);
}
/* 0x414130 : dessin (s'écrase puis se déplie verticalement en apparaissant) */
static int __fastcall points_dessiner(uint8_t *o) {
    if (!ACTIF(o)) return 1;
    void **vt = VT(o);
    RECT src, dst;
    ((void (THISCALL *)(void *, RECT *, RECT *))vt[10])(o, &src, &dst);
    int e = ECRASEMENT[F(int, o, 0x68) & 0xF];
    dst.top += e;
    dst.bottom -= e;
    if (!((int (THISCALL *)(void *, RECT *, RECT *))vt[9])(o, &src, &dst)) return 1;
    void *img = F(void *, o, 0x24);
    return ((int (THISCALL *)(void *, RECT *, RECT *, int))VT(img)[3])(img, &src, &dst, 0);
}

/* =====================================================================
 *  Goutte (classe 0x42FA68) : tombe de 64 pixels, puis repart de son point de départ.
 *  0x64 physique, 0x68 sons, 0x6C hauteur de départ, 0x70 hauteur d'arrivée,
 *  0x74 étage, 0x76 animation, 0x78 état (0 accrochée, 1 tombe)
 * ===================================================================== */
#define GOUTTE_ETAT(o)       F(uint8_t, o, 0x78)   /* 0 accrochée, 1 tombe */
#define GOUTTE_DEPART(o)     F(int, o, 0x6C)   /* hauteur de départ */
#define GOUTTE_ARRIVEE(o)    F(int, o, 0x70)   /* hauteur d'arrivée */
#define GOUTTE_ETAGE(o)      F(uint16_t, o, 0x74)   /* étage */
#define GOUTTE_ANIM(o)       F(uint16_t, o, 0x76)   /* animation */
#define GO_PH(o) F(uint8_t *, o, 0x64)
/* 0x414320 : apparition */
static void __fastcall goutte_apparaitre(uint8_t *o) {
    uint16_t v = F(uint16_t, o, 0x5E);
    GOUTTE_DEPART(o) = Y(o);
    GOUTTE_ARRIVEE(o) = Y(o) + 0x40;
    GOUTTE_ETAGE(o) = v & 3;
    GOUTTE_ANIM(o) = (v >> 8) & 3;
    DIRV(GO_PH(o)) = 1;
    F(int, o, 0x1C) = GOUTTE_ETAGE(o) * 100;
    anim_arret(o);
    anim_lancer(o, GOUTTE_ANIM(o));
}
/* 0x414390 : une image */
static void __fastcall goutte_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    if (GOUTTE_ETAT(o) == 0) {                                         /* se détache à l'étape marquée de l'animation */
        if (F(uint16_t, F(uint8_t *, o, 0x4C), 8)) {
            GOUTTE_ETAT(o) = 1;
            VY(GO_PH(o)) = 1.0;
            F(int, o, 0x1C) = GOUTTE_ETAGE(o) * 100 + 30;
        }
    } else if (GOUTTE_ETAT(o) == 1) {
        if (Y(o) >= GOUTTE_ARRIVEE(o)) {                          /* arrivée : plic, et recommence */
            son(F(void *, o, 0x68), 0x12, X(o));
            VY(GO_PH(o)) = 0.0;
            poser_y(o, GOUTTE_DEPART(o));
            anim_arret(o);
            anim_lancer(o, GOUTTE_ANIM(o));
            GOUTTE_ETAT(o) = 0;
            F(int, o, 0x1C) = GOUTTE_ETAGE(o) * 100;
        } else VY(GO_PH(o)) -= -0.5;
    }
    bouger(GO_PH(o));
    anim_avancer(o);
}

/* =====================================================================
 *  Confettis (classe 0x42FAD0) : 0x64 physique (vitesse et angle)
 * ===================================================================== */
/* 0x4149B0 : apparition : vitesse, direction et couleur au hasard */
static void __fastcall confetti_apparaitre(uint8_t *o) {
    int r = hasard() & 3;
    VX(F(uint8_t *, o, 0x64)) = (double)r - -2.0;
    r = hasard() % 45;
    F(uint16_t, F(uint8_t *, o, 0x64), 0x30) = ((const uint16_t *)0x00457D60)[r];   /* angle */
    anim_lancer(o, (uint32_t)(hasard() % 20));
}
/* 0x414A10 : une image : disparaît en sortant de l'écran */
static void __fastcall confetti_image(uint8_t *o) {
    if (!ACTIF(o)) return;
    bouger(F(uint8_t *, o, 0x64));
    if (Y(o) > 0x1E8 || X(o) < 0) desactiver(o);
    anim_avancer(o);
}

/* =====================================================================
 *  Constructeurs et destructeurs
 * ===================================================================== */
#define sprite_construire(o, s, img, desc) \
    jeu_sprite_construire(o, s, img, (const void *)(desc))
#define sprite_detruire(o) jeu_sprite_detruire(o)
#define ERREUR(code, n) jeu_erreur(code, n, (const void *)0x004533F8)
static void supprimer(void **p) {
    if (*p) { ((void (THISCALL *)(void *, int))VT(*p)[0])(*p, 1); *p = NULL; }
}
static void *physique(void *o) {
    void *p = nouveau(0x40);
    return p ? ((void *(THISCALL *)(void *, void *))0x00424370)(p, o) : NULL;
}
static void *collisions(void *o, void *ph) {
    void *c = nouveau(0xC);
    return c ? ((void *(THISCALL *)(void *, void *, void *))0x00423DC0)(c, o, ph) : NULL;
}
static void *liberer_si(void *o, uint32_t f) {
    if (f & 1) liberer(o);
    return o;
}
/* 0x411560 : la caisse (scène, image, joueurs, sons) */
static uint8_t *THISCALL caisse_construire(uint8_t *o, void *s, void *img, void **joueurs, void *sons) {
    sprite_construire(o, s, img, 0x004375B8);
    F(void *, o, 0x78) = sons;
    o[0x64] = o[0x65] = 0;
    CA_PH(o) = NULL;
    F(void *, o, 0x6C) = NULL;
    VT(o) = (void **)0x0042F888;
    for (int i = 0; i < 2; i++) F(void *, o, 0x70 + 4 * i) = joueurs[i];
    CA_PH(o) = physique(o);
    if (!CA_PH(o)) ERREUR(0x1FB4, 1); else F(void *, o, 0x28) = CA_PH(o);
    F(void *, o, 0x6C) = collisions(o, CA_PH(o));
    if (!F(void *, o, 0x6C)) ERREUR(0x1FB4, 2);
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 3;
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall caisse_detruire(uint8_t *o) {                  /* 0x4116B0 */
    VT(o) = (void **)0x0042F888;
    F(void *, o, 0x28) = NULL;
    supprimer((void **)(o + 0x6C));
    supprimer((void **)&CA_PH(o));
    sprite_detruire(o);
}
static void *THISCALL caisse_supprimer(uint8_t *o, uint32_t f) { caisse_detruire(o); return liberer_si(o, f); }   /* 0x411690 */

/* 0x411960 : projectile du sauteur (scène, image, sauteur) */
static uint8_t *THISCALL proj_construire(uint8_t *o, void *s, void *img, void *sauteur) {
    sprite_construire(o, s, img, 0x0043D0C0);
    F(void *, o, 0x64) = F(void *, o, 0x68) = NULL;
    F(void *, o, 0x6C) = sauteur;
    F(uint16_t, o, 0x70) = 0;
    o[0x72] = o[0x73] = 0;
    VT(o) = (void **)0x0042F8D0;
    F(void *, o, 0x64) = physique(o);
    F(void *, o, 0x28) = F(void *, o, 0x64);
    F(void *, o, 0x68) = collisions(o, F(void *, o, 0x64));
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall proj_detruire(uint8_t *o) {                    /* 0x411A50 */
    VT(o) = (void **)0x0042F8D0;
    F(void *, o, 0x28) = NULL;
    supprimer((void **)(o + 0x68));
    supprimer((void **)(o + 0x64));
    sprite_detruire(o);
}
static void *THISCALL proj_supprimer(uint8_t *o, uint32_t f) { proj_detruire(o); return liberer_si(o, f); }   /* 0x411A30 */

/* 0x411D30 : zone dangereuse qui suit un ennemi volant (scène, image, sons, propriétaire) */
static uint8_t *THISCALL zone_construire(uint8_t *o, void *s, void *img, void *sons, void *proprio) {
    sprite_construire(o, s, img, 0x0043C8F8);
    F(void *, o, 0x6C) = sons;
    F(void *, o, 0x64) = F(void *, o, 0x68) = NULL;
    F(int, o, 0x10) = 0;
    F(void *, o, 0x70) = proprio;
    VT(o) = (void **)0x0042F900;
    return o;
}
static void __fastcall zone_detruire(uint8_t *o) {                    /* 0x411D90 */
    VT(o) = (void **)0x0042F900;
    supprimer((void **)(o + 0x68));
    supprimer((void **)(o + 0x64));
    sprite_detruire(o);
}
static void *THISCALL zone_supprimer(uint8_t *o, uint32_t f) { zone_detruire(o); return liberer_si(o, f); }   /* 0x411D70 */

/* 0x411FF0 : affichage des cœurs d'un joueur (scène, image) */
static uint8_t *THISCALL coeurs_construire(uint8_t *o, void *s, void *img) {
    sprite_construire(o, s, img, 0x00437BB0);
    F(uint16_t, o, 0x64) = 0;
    F(int, o, 0x68) = 0;
    VT(o) = (void **)0x0042F930;
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 4;
    F(int, o, 0x10) = 0;
    return o;
}
static void *THISCALL coeurs_supprimer(uint8_t *o, uint32_t f) { sprite_detruire(o); return liberer_si(o, f); }   /* 0x412030 */

/* 0x412140 : visage en tuiles (scène, image, expression) */
static uint8_t *THISCALL visage_construire(uint8_t *o, void *s, void *img, uint32_t expression) {
    ((void *(THISCALL *)(void *, void *, void *, const void *))0x00403220)(o, s, img, (const void *)0x004576A8);
    F(uint32_t, o, 0x4C) = expression;
    F(int, o, 0x50) = 0x10;
    VT(o) = (void **)0x0042F960;
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 4;
    F(int, o, 0x10) = 0;
    return o;
}
static void *THISCALL visage_supprimer(uint8_t *o, uint32_t f) { ((M0)0x004032D0)(o); return liberer_si(o, f); }   /* 0x412190 */

/* 0x412270 : bloc tombant (scène, image, sons, joueurs) avec sa main (0x6C) */
static uint8_t *THISCALL bloc_construire(uint8_t *o, void *s, void *img, void *sons, void **joueurs) {
    sprite_construire(o, s, img, 0x0043C8F8);
    F(void *, o, 0x78) = sons;
    F(void *, o, 0x64) = F(void *, o, 0x68) = F(void *, o, 0x6C) = NULL;
    F(int, o, 0x7C) = F(int, o, 0x80) = F(int, o, 0x84) = 0;
    o[0x88] = 0;
    VT(o) = (void **)0x0042F988;
    for (int i = 0; i < 2; i++) F(void *, o, 0x70 + 4 * i) = joueurs[i];
    void *m = nouveau(0x74);
    m = m ? ((void *(THISCALL *)(void *, void *, void *, void *))0x0040CF40)(m, s, img, o) : NULL;
    F(void *, o, 0x6C) = m;
    if (!m) ERREUR(0x1FB9, 1);
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall bloc_detruire(uint8_t *o) {                    /* 0x412380 */
    VT(o) = (void **)0x0042F988;
    supprimer((void **)(o + 0x68));
    supprimer((void **)(o + 0x64));
    supprimer((void **)(o + 0x6C));
    sprite_detruire(o);
}
static void *THISCALL bloc_supprimer(uint8_t *o, uint32_t f) { bloc_detruire(o); return liberer_si(o, f); }   /* 0x412360 */

/* 0x413DB0 : points affichés (scène, image) : montent à la vitesse 1 */
static uint8_t *THISCALL points_construire(uint8_t *o, void *s, void *img) {
    sprite_construire(o, s, img, 0x00436578);
    F(void *, o, 0x64) = NULL;
    F(int, o, 0x68) = 0;
    VT(o) = (void **)0x0042FA38;
    uint8_t *p = physique(o);
    F(void *, o, 0x64) = p;
    if (!p) ERREUR(0x1FB2, 1);
    else {
        F(void *, o, 0x28) = p;
        VY(p) = 1.0;
        DIRV(p) = -1;                                   /* vers le haut */
    }
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 3;
    F(int, o, 0x1C) = 0x14;
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall points_detruire(uint8_t *o) {                  /* 0x413EA0 */
    VT(o) = (void **)0x0042FA38;
    F(void *, o, 0x28) = NULL;
    supprimer((void **)(o + 0x64));
    sprite_detruire(o);
}
static void *THISCALL points_supprimer(uint8_t *o, uint32_t f) { points_detruire(o); return liberer_si(o, f); }   /* 0x413E80 */

/* 0x4141B0 : goutte (scène, ressources du niveau, propriétaire) */
static uint8_t *THISCALL goutte_construire(uint8_t *o, void *s, uint8_t *res, void *proprio) {
    sprite_construire(o, s, F(void *, res, 0x104), 0x0043DC40);
    F(void *, o, 0x64) = NULL;
    F(void *, o, 0x68) = proprio;
    F(int, o, 0x6C) = F(int, o, 0x70) = 0;
    F(uint16_t, o, 0x74) = F(uint16_t, o, 0x76) = 0;
    o[0x78] = 0;
    VT(o) = (void **)0x0042FA68;
    void *p = physique(o);
    F(void *, o, 0x64) = p;
    if (!p) { ERREUR(0x1FB8, 1); return o; }
    F(void *, o, 0x28) = p;
    return o;
}
static void __fastcall goutte_detruire(uint8_t *o) {                  /* 0x4142B0 */
    VT(o) = (void **)0x0042FA68;
    F(void *, o, 0x28) = NULL;
    supprimer((void **)(o + 0x64));
    sprite_detruire(o);
}
static void *THISCALL goutte_supprimer(uint8_t *o, uint32_t f) { goutte_detruire(o); return liberer_si(o, f); }   /* 0x414290 */

/* 0x414880 : confettis (scène, image), avec leur physique propre (0x424250) */
static uint8_t *THISCALL confettis_construire(uint8_t *o, void *s, void *img) {
    sprite_construire(o, s, img, 0x004391E0);
    F(void *, o, 0x64) = NULL;
    VT(o) = (void **)0x0042FAD0;
    void *p = nouveau(0x38);
    p = p ? ((void *(THISCALL *)(void *, void *))0x00424250)(p, o) : NULL;
    F(void *, o, 0x64) = p;
    F(void *, o, 0x28) = p;
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 3;
    F(int, o, 0x1C) = 2;
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall confettis_detruire(uint8_t *o) {               /* 0x414940 */
    VT(o) = (void **)0x0042FAD0;
    F(void *, o, 0x28) = NULL;
    supprimer((void **)(o + 0x64));
    sprite_detruire(o);
}
static void *THISCALL confettis_supprimer(uint8_t *o, uint32_t f) { confettis_detruire(o); return liberer_si(o, f); }   /* 0x414920 */

void objets_install(void (*hook)(uint32_t, void *)) {
    hook(0x00411560, (void *)caisse_construire);
    hook(0x004116B0, (void *)caisse_detruire);
    hook(0x00411690, (void *)caisse_supprimer);
    hook(0x00411960, (void *)proj_construire);
    hook(0x00411A50, (void *)proj_detruire);
    hook(0x00411A30, (void *)proj_supprimer);
    hook(0x00411D30, (void *)zone_construire);
    hook(0x00411D90, (void *)zone_detruire);
    hook(0x00411D70, (void *)zone_supprimer);
    hook(0x00411FF0, (void *)coeurs_construire);
    hook(0x00412030, (void *)coeurs_supprimer);
    hook(0x00412140, (void *)visage_construire);
    hook(0x00412190, (void *)visage_supprimer);
    hook(0x00412270, (void *)bloc_construire);
    hook(0x00412380, (void *)bloc_detruire);
    hook(0x00412360, (void *)bloc_supprimer);
    hook(0x00413DB0, (void *)points_construire);
    hook(0x00413EA0, (void *)points_detruire);
    hook(0x00413E80, (void *)points_supprimer);
    hook(0x004141B0, (void *)goutte_construire);
    hook(0x004142B0, (void *)goutte_detruire);
    hook(0x00414290, (void *)goutte_supprimer);
    hook(0x00414880, (void *)confettis_construire);
    hook(0x00414940, (void *)confettis_detruire);
    hook(0x00414920, (void *)confettis_supprimer);
    hook(0x00411720, (void *)caisse_lancer);
    hook(0x00411780, (void *)caisse_renvoyer);
    hook(0x00411860, (void *)caisse_gravite);
    hook(0x004118B0, (void *)caisse_contacts);
    hook(0x004117F0, (void *)caisse_image);
    hook(0x00411AC0, (void *)pj_apparaitre);
    hook(0x00411C50, (void *)pj_contacts);
    hook(0x00411B30, (void *)pj_image);
    hook(0x00411E10, (void *)coeur_apparaitre);
    hook(0x00411EB0, (void *)coeur_disparaitre);
    hook(0x00411F30, (void *)coeur_contacts);
    hook(0x00411EF0, (void *)coeur_image);
    hook(0x00412060, (void *)coeurs_apparaitre);
    hook(0x00412090, (void *)coeurs_image);
    hook(0x004120D0, (void *)coeurs_ajouter);
    hook(0x004121D0, (void *)visage_image);
    hook(0x00412250, (void *)visage_redessiner);
    hook(0x004124F0, (void *)bloc_vise);
    hook(0x00412520, (void *)bloc_ligne);
    hook(0x00412400, (void *)bloc_apparaitre);
    hook(0x00412630, (void *)bloc_etat_vise);
    hook(0x004126D0, (void *)bloc_etat_ligne);
    hook(0x004127D0, (void *)bloc_contacts);
    hook(0x004125A0, (void *)bloc_image);
    hook(0x00418B70, (void *)fumee_construire);
    hook(0x00418BB0, (void *)fumee_supprimer);
    hook(0x00418BD0, (void *)fumee_detruire);
    hook(0x00418C30, (void *)fumee_apparaitre);
    hook(0x00418D00, (void *)fumee_image);
    hook(0x00418D30, (void *)debris_construire);
    hook(0x00418D70, (void *)debris_supprimer);
    hook(0x00418D90, (void *)debris_detruire);
    hook(0x00418DF0, (void *)debris_apparaitre);
    hook(0x00418E90, (void *)debris_image);
    hook(0x004135E0, (void *)objet_construire);
    hook(0x00413620, (void *)objet_supprimer);
    hook(0x00413640, (void *)objet_detruire);
    hook(0x004136A0, (void *)objet_lacher);
    hook(0x00413760, (void *)objet_apparaitre);
    hook(0x004137D0, (void *)objet_disparaitre);
    hook(0x00413830, (void *)objet_dessiner);
    hook(0x00413850, (void *)objet_gravite);
    hook(0x00413900, (void *)objet_valeur);
    hook(0x00413910, (void *)objet_bords);
    hook(0x004137F0, (void *)objet_image);
    hook(0x00413F10, (void *)points_apparaitre);
    hook(0x00413F30, (void *)points_valeur);
    hook(0x00414100, (void *)points_image);
    hook(0x00414130, (void *)points_dessiner);
    hook(0x00414320, (void *)goutte_apparaitre);
    hook(0x00414390, (void *)goutte_image);
    hook(0x004149B0, (void *)confetti_apparaitre);
    hook(0x00414A10, (void *)confetti_image);
    bp_log("Objets : 65 fonctions remplacées");
}
