/* =====================================================================
 *  Niveaux particuliers : duel à 2 joueurs et démonstration - réécriture
 * =====================================================================
 *  Duel (option 0x200, classe 0x42FC98) : les deux joueurs s'affrontent sur
 *  l'immeuble pendant 3 minutes ou jusqu'à ce que tous les panneaux soient finis ;
 *  on compte les panneaux de chacun, le gagnant marque une manche, et on rejoue.
 *    0x88 chrono   0x8C titre   0x90.. portraits [2]   0x98.. objets des joueurs [2]
 *    0xA0.. compteurs [6] (panneaux J1, J2, manches J1, J2, nuls...)   0xB8 curseur
 *    0xBC.. textes [12]   0xEC main géante   0xF0 choix (0 oui, 1 non)
 *    0xF4 étape de la main   0xF8 / 0xFA panneaux à compter   0xFC / 0xFE / 0x100 manches
 *    0x102 étape du bilan
 *  Démonstration (option 0x1000, classe 0x42FCB8, dérive du niveau normal) :
 *  l'ordinateur fait jouer les personnages pendant 20 secondes (ou jusqu'à une touche).
 *    0xEC titre « démo »   0xF0 durée   0xF4 action en cours   0xF6 étage visé
 *    0xF8 / 0xFA étape de chaque joueur   0xFC / 0xFE colonne visée
 */
#include "objet_base.h"
static void lancer(void *o, int x, int y) { ((M3)VT(o)[5])(o, (uint32_t)x, (uint32_t)y, 0); }
#include <string.h>



static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;

#define SCENE(n)      F(uint8_t *, n, 0x04)
#define NOUVELLES(s)  F(uint32_t, ENTREES(s), 0xC)
#define VALIDER       0x10001
#define OBJ(n, off)   F(uint8_t *, n, off)

static int echec(int code, int n) { erreur(code, n, (const char *)0x004533F8); return 0; }
static void afficher(void *o, int x, int y) { jeu_objet_afficher(o, (uint32_t)x, (uint32_t)y); }   /* active à (x, y) */
static void son(uint8_t *s, int n, int x) { void *o = F(void *, s, 0xA98); ((M2)VT(o)[1])(o, (uint32_t)n, (uint32_t)x); }
static void cache(void *o) { ((M1)VT(o)[1])(o, 4); F(int, o, 0x10) = 0; }
static int minuteur_fini(uint8_t *s) { int t = F(int, s, 0x18); return t == 0 || t < 0; }
static void fondu_sortie(uint8_t *s) { jeu_fondu_sortie(s, 1, 0x20); }
#define DETRUIRE(off) do { void *o_ = F(void *, n, off); if (o_) { detruire(o_); F(void *, n, off) = NULL; } } while (0)

static void *sprite_anime(uint8_t *s, void *img, uint32_t table) {
    void *o = nouveau(0x6C);
    if (o) jeu_anime_construire(o, s, img, table, 0);
    return o;
}
/* place un objet (et son corps physique s'il en a un) sans l'activer */
static void placer_x(uint8_t *o, int x) {
    uint8_t *corps = F(uint8_t *, o, 0x28);
    if (corps) { F(double, corps, 0x10) = (double)x; F(int, F(uint8_t *, corps, 8), 0x14) = x; }
    else F(int, o, 0x14) = x;
}
/* affiche une liste d'images (animation, x, y ; terminée par 0xFFFF) avec les textes 0xBC.. */
static void afficher_liste(uint8_t *n, const uint8_t *l) {
    for (int i = 0; *(const uint16_t *)l != 0xFFFF; i++, l += 12) {
        uint8_t *o = OBJ(n, 0xBC + i * 4);
        lancer(o, *(const int *)(l + 4), *(const int *)(l + 8));
        uint16_t a = *(const uint16_t *)l;
        F(uint16_t, OBJ(n, 0xBC + i * 4), 0x66) = a;
        anim(OBJ(n, 0xBC + i * 4), a);
    }
}
static void nouvelle_entree(uint8_t *s) {
    if (ENTREES(s)) { detruire(ENTREES(s)); ENTREES(s) = NULL; }
    void *e = nouveau(0x24);
    if (e) jeu_menus_construire(e);
    ENTREES(s) = e;
}
/* étage d'un joueur (en saut on compte l'étage du dessous) */
static uint16_t etage(uint8_t *jo) {
    uint16_t e = J_ETAGE(jo);
    if (F(uint16_t, F(uint8_t *, jo, 0x4C), 8) == 2) e--;
    return e;
}
static int pousser(uint8_t *jo) { return jeu_joueur_capture(jo, 0, 0); }   /* fait tomber le joueur ; 1 si touché */
static int contact(void *zone, void *o) { return jeu_zone_contact(zone, (uint32_t)o); }

/* =====================================================================
 *  Duel
 * ===================================================================== */

/* NOUVEAU (édition DX) : mode VERSUS. Le premier à 3 coupes gagne la partie ; chaque
   manche se joue sur la carte suivante (monde 1, 2, 3, 4, puis 5 à 2 coupes partout) ; une
   égalité rejoue la même carte. Avant chaque manche : « MANCHE X » 2 s, puis 3, 2, 1 (1 s
   chacun). À 3 coupes : écran de victoire. Ces valeurs vivent entre les scènes : à chaque
   manche, la scène de partie est recréée sur la carte voulue (director_relancer_partie).
   Tout se compte en images : les deux PC en ligne font exactement la même chose. */
static BPVersus s_vs;
static int s_vs_suite;              /* la scène est recréée pour la manche suivante (sinon : nouvelle partie) */
static int s_vs_phase;              /* annonce : 0 scène neuve, 1 entrée en cours, 2 « MANCHE X » puis 3, 2, 1 */
const BPVersus *versus_etat(void) { return &s_vs; }

/* CHANGEMENT (versus) : les petites coupes du jeu (objets 0x98, 0x9C) ne sont plus affichées :
   interface.c dessine les 3 emplacements de coupes de chacun, vides ou remplis, plus grands.
   Le visage du joueur 2 va dans le coin en haut à droite (l'original le mettait en 0x1C0). */
static void coupes_placer(uint8_t *n) {
    for (int j = 0; j < 2; j++) desactiver(OBJ(n, 0x98 + j * 4));
    placer_x(F(uint8_t *, SCENE(n), 0x8DC), 640 - 32);                /* à 32 du bord, comme celui du J1 */
}

/* 0x41A620 : objets */
static int __fastcall duel_creer(uint8_t *n) {
    /* NOUVEAU (édition DX) : « TIME » en grandes lettres (« TEMPS » en français) :
       mot des fenêtres (0x439B60, animation 22) au lieu du petit mot du tableau de bord */
    uint8_t *o = sprite_anime(SCENE(n), IMG(SCENE(n), 0x94), 0x00439B60);
    if (!(F(void *, n, 0x8C) = o)) return echec(0x1F51, 1);
    ((M1)VT(o)[1])(o, 4);
    F(uint16_t, OBJ(n, 0x8C), 0x66) = 22;
    anim(OBJ(n, 0x8C), 22);
    F(int, OBJ(n, 0x8C), 0x10) = 0;
    o = nouveau(0x78);                                                /* chrono */
    if (o) ((void (THISCALL *)(void *, void *, void *))0x00405AB0)(o, SCENE(n), IMG(SCENE(n), 0x58));
    if (!(F(void *, n, 0x88) = o)) return echec(0x1F51, 2);
    for (int j = 0; j < 2; j++) {
        o = sprite_anime(SCENE(n), IMG(SCENE(n), 0x88), 0x004361B0);  /* portrait */
        if (!(F(void *, n, 0x90 + j * 4) = o)) return echec(0x1F51, 3);
        ((M1)VT(o)[1])(o, 4);
        int16_t a = (int8_t)PARTIE(SCENE(n))[0x18 + j * 12];
        F(int16_t, OBJ(n, 0x90 + j * 4), 0x66) = a;
        anim(OBJ(n, 0x90 + j * 4), (uint16_t)a);
        F(int, OBJ(n, 0x90 + j * 4), 0x10) = 0;
        o = nouveau(0x6C);
        if (o) ((void (THISCALL *)(void *, void *, void *))0x00423B40)(o, SCENE(n), IMAGES(SCENE(n)));
        if (!(F(void *, n, 0x98 + j * 4) = o)) return echec(0x1F51, 4);
    }
    for (int i = 0; i < 6; i++) {
        o = nouveau(0x64);
        if (o) ((void (THISCALL *)(void *, void *, void *, int))0x00403F80)(o, SCENE(n), IMG(SCENE(n), 0x58), 1);
        if (!(F(void *, n, 0xA0 + i * 4) = o)) return echec(0x1F51, 5);
    }
    o = sprite_anime(SCENE(n), IMG(SCENE(n), 0x98), 0x00437FF0);
    if (!(F(void *, n, 0xB8) = o)) return echec(0x1F51, 6);
    cache(o);
    for (int i = 0; i < 12; i++) {
        o = sprite_anime(SCENE(n), IMG(SCENE(n), 0x94), 0x00439B60);
        if (!(F(void *, n, 0xBC + i * 4) = o)) return echec(0x1F51, 7);
        cache(o);
    }
    uint8_t *s = SCENE(n);                                            /* la main géante */
    o = nouveau(0xAC);
    if (o) ((void (THISCALL *)(void *, void *, void *, void *, void *))0x0040D0D0)(o, s, s + 0x918, IMAGES(s), F(void *, s, 0xA98));
    if (!(F(void *, n, 0xEC) = o)) return echec(0x1F51, 8);
    F(int, o, 0x7C) = 8;
    F(uint8_t *, o, 0xA4) = SCENE(n) + 0x9A0;
    if (F(uint16_t, PARTIE(SCENE(n)), 4) == 4) OBJ(n, 0xEC)[0x69] = 1;
    return 1;
}

/* 0x41AAF0 : début d'une manche */
static void __fastcall duel_manche(uint8_t *n) {
    F(int, n, 0xF4) = 0;
    /* NOUVEAU : « TEMPS » en grand, à 12 points des chiffres, centré en hauteur dans la barre du
       bas (comme le ping en ligne) ; en versus, l'ensemble (154 points) est au milieu de l'écran
       (le « 1-1 » de gauche est effacé par interface.c) : mot en 275, chiffres en 317 */
    lancer(OBJ(n, 0x8C), 275, 467);
    afficher(OBJ(n, 0x88), 317, 459);
    F(int, OBJ(n, 0x88), 0x70) = 0;
    F(int, OBJ(n, 0x88), 0x74) = 1;                                    /* NOUVEAU (versus) : ne clignote pas à 0:00 */
    ((M1)0x00405C20)(OBJ(n, 0x88), 0x2A30);                            /* 3 minutes */
    coupes_placer(n);                                                 /* CHANGEMENT : coupes du versus */
    s_vs_phase = 0;
}

/* 0x41A410 : constructeur */
static uint8_t *THISCALL duel_construire(uint8_t *n, uint8_t *s) {
    ((void *(THISCALL *)(void *, void *))0x00421A20)(n, s);
    VT(n) = (void **)0x0042FC98;
    F(int, n, 0xEC) = F(int, n, 0xF0) = F(int, n, 0xF4) = 0;
    F(uint16_t, n, 0xFC) = F(uint16_t, n, 0xFE) = F(uint16_t, n, 0x100) = 0;
    n[0x102] = 0;
    F(void *, n, 0x88) = F(void *, n, 0x8C) = NULL;
    for (int j = 0; j < 2; j++) { F(void *, n, 0x90 + j * 4) = NULL; F(void *, n, 0x98 + j * 4) = NULL; }
    memset(n + 0xA0, 0, 6 * 4);
    F(void *, n, 0xB8) = NULL;
    memset(n + 0xBC, 0, 12 * 4);
    if (!s_vs_suite) { s_vs.coupes[0] = s_vs.coupes[1] = 0; s_vs.jouees = 0; }   /* NOUVEAU : nouvelle partie de versus */
    else s_vs.jouees++;
    s_vs_suite = 0;
    s_vs.actif = 1; s_vs.manche = s_vs.coupes[0] + s_vs.coupes[1] + 1;
    s_vs.chiffre = -1; s_vs.egalite = 0; s_vs.gagnant = 0; s_vs.t = 0; s_vs.noir = 0; s_vs.attente = 0;
    if (duel_creer(n)) duel_manche(n);
    return n;
}

/* 0x41A500 : destructeur */
static void __fastcall duel_detruire(uint8_t *n) {
    VT(n) = (void **)0x0042FC98;
    s_vs.actif = 0;
    DETRUIRE(0xEC);
    DETRUIRE(0x88);
    DETRUIRE(0x8C);
    for (int j = 0; j < 2; j++) { DETRUIRE(0x98 + j * 4); DETRUIRE(0x90 + j * 4); }
    for (int i = 0; i < 6; i++) DETRUIRE(0xA0 + i * 4);
    DETRUIRE(0xB8);
    for (int i = 0; i < 12; i++) DETRUIRE(0xBC + i * 4);
    ((M0)0x00421A70)(n);
}
static uint8_t *THISCALL duel_supprimer(uint8_t *n, uint32_t f) {   /* 0x41A4E0 */
    duel_detruire(n);
    if (f & 1) liberer(n);
    return n;
}

/* 0x41AB80 : début (méthode 2). CHANGEMENT (versus) : une fois l'entrée finie, « MANCHE X » reste
   2 s, puis 3, 2, 1 restent chacun 1 s (60 images) ; alors le chrono démarre et les joueurs
   peuvent bouger. Le bandeau et les textes sont dessinés par interface.c. */
static void __fastcall duel_debut(uint8_t *n) {
    coupes_placer(n);                                                 /* visage du J2 (l'original : x 0x1C0) */
    if (s_vs_phase == 0) s_vs_phase = 1;
    if (!minuteur_fini(SCENE(n))) return;
    if (s_vs_phase == 1) { s_vs_phase = 2; s_vs.chiffre = 0; s_vs.t = 0; }
    int t = ++s_vs.t;
    if (t == 120 || t == 180 || t == 240) {                           /* 3, 2, 1 */
        s_vs.chiffre = 3 - (t - 120) / 60;
        son(SCENE(n), 1, 0x140);
    }
    if (t < 300) return;
    s_vs.chiffre = -1; s_vs_phase = 0;
    son(SCENE(n), 0, 0x140);
    ((M3)0x00402C70)(SCENE(n), 0x30, 0x10, 0x00455AE8);               /* couleurs du duel */
    F(int, OBJ(n, 0x88), 0x68) = 0;                                    /* le chrono démarre */
    F(int, OBJ(n, 0x88), 0x64) = 0;
    F(uint16_t, SCENE(n), 0x8D0) = 1;
}

/* 0x41B460 : manche finie ? (temps écoulé ou tous les panneaux finis) */
static int __fastcall duel_fini(uint8_t *n) {
    if (F(int, OBJ(n, 0x88), 0x60)) return 1;
    for (int i = 0; i < 32; i++) {
        uint8_t *pan = F(uint8_t *, SCENE(n), 0x920 + i * 4);
        if (!ACTIF(pan) || (int8_t)P_ETAPE(pan) < 2) return 0;
    }
    return 1;
}

/* NOUVEAU (versus, édition DX) : coups entre joueurs plus justes. Le mode d'origine,
   jamais fini ni proposé, comptait des coups impossibles à esquiver ; on ne garde que :
   - le saut sur la tête : le sauteur redescend et ses pieds sont au-dessus de ceux de l'autre
     (l'original comptait aussi la montée d'un saut ou d'une attaque au plafond depuis le même
     endroit, d'où des coups « en double ») ;
   - l'attaque au plafond : seulement contre le joueur placé au-dessus (en retombant après le
     plafond, état 6, on ne compte pas un saut sur la tête de celui resté au même étage).
   Un joueur étourdi puis clignotant reste protégé par le jeu lui-même (0x74, puis 0x78). */
/* sens du mouvement vertical : octet 0x39 de la physique (-1 monte, 1 descend), la vitesse
   en 0x30 n'étant que sa valeur */
static int redescend(uint8_t *jo) { return (int8_t)F(uint8_t *, jo, 0x94)[0x39] == 1; }

/* 0x41B6C0 : a (qui frappe vers le bas/haut) contre b, à des étages différents */
static void THISCALL duel_coup_etage(uint8_t *n, uint8_t *a, uint8_t *b) {
    if (!(a[0x5C] & 1)) return;
    if (Y(b) >= Y(a)) return;                                          /* NOUVEAU : b doit être au-dessus de a */
    if (b[0x6C]) {
        jeu_joueur_rebond(b);
        if (pousser(a)) son(SCENE(n), 4, F(int, a, 0x14));
    } else if (pousser(b)) son(SCENE(n), 4, F(int, b, 0x14));
}

/* 0x41B530 : les deux joueurs se touchent */
static void __fastcall duel_choc(uint8_t *n) {
    uint8_t *j1 = JOUEUR(SCENE(n), 0), *j2 = JOUEUR(SCENE(n), 1);
    if (etage(j1) == etage(j2)) {
        if (j1[0x69] == 4) {                                          /* outil n° 4 en main : invulnérable */
            if (j2[0x69] != 4 && pousser(j2)) son(SCENE(n), 4, F(int, JOUEUR(SCENE(n), 1), 0x14));
        } else if (j2[0x69] == 4) {
            if (pousser(j1)) son(SCENE(n), 4, F(int, JOUEUR(SCENE(n), 0), 0x14));
        } else if (j1[0x6C] && (j1[0x5C] & 2) && redescend(j1) && J_ETAT(j1) != 6 && Y(j1) < Y(j2) - 16) {   /* NOUVEAU : vraiment sur la tête */
            if (pousser(j2)) { jeu_joueur_rebond(j1); son(SCENE(n), 4, F(int, JOUEUR(SCENE(n), 1), 0x14)); }
        } else if (j2[0x6C] && (j2[0x5C] & 2) && redescend(j2) && J_ETAT(j2) != 6 && Y(j2) < Y(j1) - 16) {
            if (pousser(j1)) { jeu_joueur_rebond(j2); son(SCENE(n), 4, F(int, JOUEUR(SCENE(n), 0), 0x14)); }
        }
    } else if (F(uint16_t, F(uint8_t *, j1, 0x4C), 8) & 0x2000) duel_coup_etage(n, j1, j2);
    else if (F(uint16_t, F(uint8_t *, j2, 0x4C), 8) & 0x2000) duel_coup_etage(n, j2, j1);
}

/* 0x41B740 : les projectiles de b touchent-ils a ? */
static void THISCALL duel_projectiles(uint8_t *n, uint8_t *a, uint8_t *b) {
    for (int k = 0; k < 3; k++) {
        uint8_t *p = F(uint8_t *, b, 0xAC + k * 4);
        if (!ACTIF(p) || !contact(F(void *, a, 0x98), p)) continue;
        if (pousser(a)) son(SCENE(n), 4, F(int, a, 0x14));
        else if (a[0x69] == 4 && !F(uint8_t *, b, 0xAC + k * 4)[0x71]) son(SCENE(n), 5, F(int, a, 0x14));
        jeu_projectile_toucher(F(void *, b, 0xAC + k * 4));
    }
}

/* 0x41B7E0 : projectiles contre projectiles */
static void __fastcall duel_projectiles_croises(uint8_t *n) {
    for (int i = 0; i < 3; i++) {
        if (!ACTIF(F(uint8_t *, JOUEUR(SCENE(n), 0), 0xAC + i * 4))) continue;
        for (int k = 0; k < 3; k++) {
            uint8_t *s = SCENE(n);
            uint8_t *p2 = F(uint8_t *, JOUEUR(s, 1), 0xAC + k * 4);
            if (!ACTIF(p2)) continue;
            if (!contact(F(void *, F(uint8_t *, JOUEUR(s, 0), 0xAC + i * 4), 0x6C), p2)) continue;
            jeu_projectile_toucher(F(void *, JOUEUR(SCENE(n), 0), 0xAC + i * 4));
            jeu_projectile_toucher(F(void *, JOUEUR(SCENE(n), 1), 0xAC + k * 4));
            s = SCENE(n);
            son(s, 4, F(int, F(uint8_t *, JOUEUR(s, 0), 0xAC + i * 4), 0x14));
        }
    }
}

/* 0x41B4C0 : contacts entre les joueurs */
static void __fastcall duel_contacts(uint8_t *n) {
    uint8_t *s = SCENE(n);
    if (contact(F(void *, JOUEUR(s, 0), 0x98), JOUEUR(s, 1))) duel_choc(n);
    duel_projectiles(n, JOUEUR(SCENE(n), 0), JOUEUR(SCENE(n), 1));
    duel_projectiles(n, JOUEUR(SCENE(n), 1), JOUEUR(SCENE(n), 0));
    duel_projectiles_croises(n);
}

/* 0x41ABF0 : une image (méthode 3) */
static void __fastcall duel_image(uint8_t *n) {
    if (duel_fini(n)) {
        F(int, OBJ(n, 0x88), 0x68) = 1;                                /* le chrono s'arrête */
        F(int, OBJ(n, 0x88), 0x64) = 1;
        F(uint16_t, OBJ(n, 0x88), 0x6C) = 0;
        void *msg = F(void *, SCENE(n), 0xA90);
        lancer(msg, 0x140, 0xF0);
        F(uint16_t, SCENE(n), 0x8D0) = 0x11;
        n[0x102] = 0;
        return;
    }
    coupes_placer(n);
    uint8_t *s = SCENE(n);
    ((M0)VT(s)[12])(s);                                               /* commandes des 2 joueurs */
    duel_contacts(n);
    for (int j = 0; j < 2; j++) {
        ((M1)0x0041F430)(SCENE(n), (uint32_t)JOUEUR(SCENE(n), j));    /* objets bonus */
        uint8_t *jo = JOUEUR(SCENE(n), j);
        if (F(uint16_t, F(uint8_t *, jo, 0x4C), 8) & 0x1000) ((M1)0x0041EFC0)(SCENE(n), (uint32_t)jo);
    }
    if (F(int, OBJ(n, 0x88), 0x4C) == ((const int *)0x00458DE8)[F(int, n, 0xF4)]) {   /* la main intervient */
        lancer(OBJ(n, 0xEC), 0, 0);
        F(int, n, 0xF4)++;
    }
}

/* 0x41AD10 : bilan, étape 0 : on compte les panneaux de chacun */
static void __fastcall duel_bilan_preparer(uint8_t *n) {
    if (!F(int, F(uint8_t *, SCENE(n), 0xA90), 0x38)) return;          /* message pas encore fini */
    nouvelle_entree(SCENE(n));
    for (int j = 0; j < 2; j++) {
        /* CHANGEMENT (versus) : visages et panneaux 14 points plus bas (0xF8 -> 262, 0xF0 -> 254),
           pour que le bloc soit centré entre « JOUEUR 1 / 2 » et « TOUCHE ENTREE » */
        lancer(OBJ(n, 0x90 + j * 4), ((const int *)0x00458C88)[j], 262);
        afficher(OBJ(n, 0xA0 + j * 4), ((const int *)0x00458C90)[j], 254);
        uint8_t perso = PARTIE(SCENE(n))[0x18 + j * 12];
        F(uint16_t, n, 0xF8 + j * 2) = (uint16_t)((M1i)0x0041EE50)(SCENE(n), perso);
    }
    if (*(const uint16_t *)0x00458CD4 != 0xFFFF) afficher_liste(n, (const uint8_t *)0x00458CD4);
    F(int, SCENE(n), 0x18) = 0x3C;
    n[0x102] = 1;
}

/* 0x41AE70 : étape 1 : décompte un à un, puis désigne le gagnant de la manche */
static void __fastcall duel_bilan_decompte(uint8_t *n) {
    if (!minuteur_fini(SCENE(n))) return;
    if (F(uint16_t, n, 0xFA) | F(uint16_t, n, 0xF8)) son(SCENE(n), 1, 0x140);
    for (int j = 0; j < 2; j++)
        if (F(uint16_t, n, 0xF8 + j * 2)) {
            F(uint16_t, n, 0xF8 + j * 2)--;
            F(uint16_t, OBJ(n, 0xA0 + j * 4), 0x4C)++;
        }
    for (int j = 0; j < 2; j++)
        if (F(uint16_t, n, 0xF8 + j * 2)) { F(int, SCENE(n), 0x18) = 6; return; }
    uint8_t *c1 = OBJ(n, 0xA0), *c2 = OBJ(n, 0xA4);
    uint16_t v1 = F(uint16_t, c1, 0x4C), v2 = F(uint16_t, c2, 0x4C);
    if (v1 == v2) s_vs.egalite = 1;                                    /* CHANGEMENT : « EGALITE » (interface.c) */
    else {
        int g = v1 > v2 ? 0 : 1;
        /* CHANGEMENT (versus) : le compteur du gagnant ne clignote plus, seul « GAGNE » clignote */
        s_vs.coupes[g]++;                                              /* CHANGEMENT : une coupe de plus */
        const uint8_t *t = (const uint8_t *)0x00458DA0 + (g + 1) * 24;   /* « gagné » / « perdu » */
        for (int b = 0; b < 2; b++, t += 12) {
            uint8_t *o = OBJ(n, 0xE8 - b * 4);
            lancer(o, *(const int *)(t + 4), 230);                     /* CHANGEMENT : y 216 -> 230 (centré) */
            uint16_t a = *(const uint16_t *)t;
            F(uint16_t, OBJ(n, 0xE8 - b * 4), 0x66) = a;
            anim(OBJ(n, 0xE8 - b * 4), a);
        }
    }
    /* (l'original posait l'image « TOUCHE ENTREE » sur le texte 0xBC, déjà pris par « JOUEUR 1 » :
       les deux se superposaient ; défaut corrigé, puis l'image remplacée) */
    /* CHANGEMENT (édition DX) : plus d'image « TOUCHE ENTREE » : interface.c écrit
       « [bouton valider]: CONTINUER » en bas du cadre (320, 312) */
    s_vs.attente = 1;
    n[0x102]++;
}

/* NOUVEAU (versus), étape 2 : Entrée. À 3 coupes : écran de victoire ; sinon fondu puis manche
   suivante (même carte après une égalité). CHANGEMENT : plus de tableau des manches
   (gagnées / perdues / nulles) ni de question « NOUVEAU DUEL ? ». */
static void vs_suite(uint8_t *n) {
    if (!(NOUVELLES(SCENE(n)) & VALIDER)) return;
    son(SCENE(n), 0, 0x140);
    s_vs.attente = 0;
    int g = s_vs.coupes[0] >= 3 ? 0 : s_vs.coupes[1] >= 3 ? 1 : -1;
    if (g < 0) { fondu_sortie(SCENE(n)); s_vs.noir = 1; n[0x102] = 4; return; }
    for (int i = 0; i < 12; i++) desactiver(OBJ(n, 0xBC + i * 4));
    for (int i = 0; i < 6; i++) ((M0)0x00401110)(OBJ(n, 0xA0 + i * 4));
    for (int j = 0; j < 2; j++) desactiver(OBJ(n, 0x90 + j * 4));
    desactiver(F(void *, SCENE(n), 0xA90));
    s_vs.gagnant = g + 1; s_vs.choix = 0;
    s_vs.perso = PARTIE(SCENE(n))[0x18 + g * 12];
    s_vs.t = 0;
    jeu_musique_fermer();
    ((void (*)(const char *))0x00406E30)((const char *)0x00456CF4);   /* musique de fin de monde */
    n[0x102] = 3;
}
/* étape 3 : écran de victoire ; Entrée (après 2 s) : retour au menu */
/* NOUVEAU (édition DX) : au bout de 2 s, REVANCHE (à gauche) ou QUITTER (à droite),
   choisis avec gauche / droite puis Entrée (touches des deux joueurs, donc pareil sur les deux
   PC en ligne). REVANCHE : nouvelle partie de versus sur la carte 1 ; QUITTER : retour au menu
   (le menu en ligne si on joue en ligne). */
static void vs_victoire(uint8_t *n) {
    uint32_t t = NOUVELLES(SCENE(n));
    /* les choix apparaissent au bout de 5 s, ou tout de suite avec Entrée / Croix-A (cet appui
       ne fait que les montrer) */
    if (s_vs.t < 300) { s_vs.t = (t & VALIDER) ? 300 : s_vs.t + 1; return; }
    s_vs.t++;
    if (t & VALIDER) {
        son(SCENE(n), 0, 0x140);
        fondu_sortie(SCENE(n));
        if (s_vs.choix == 0) { s_vs.coupes[0] = s_vs.coupes[1] = 0; s_vs.jouees = -1; s_vs.noir = 1; n[0x102] = 4; }   /* revanche */
        else F(uint16_t, SCENE(n), 0x8D0) = 2;                         /* fin : la partie se termine */
    } else if ((t & 0x100010) && s_vs.choix) { s_vs.choix = 0; son(SCENE(n), 1, 0x140); }
    else if ((t & 0x200020) && !s_vs.choix) { s_vs.choix = 1; son(SCENE(n), 1, 0x140); }
}
/* étape 4 : fondu fini : la scène est recréée sur la carte de la manche suivante */
static void vs_manche_suivante(uint8_t *n) {
    uint8_t *s = SCENE(n);
    s_vs.noir++;
    if (s[0x849] || s[0x848]) return;
    s_vs_suite = 1;
    director_relancer_partie(s_vs.coupes[0] + s_vs.coupes[1]);        /* carte = manches décidées */
    n[0x102] = 5;
}

/* 0x41ACC0 : fin de manche, étape par étape (méthode 5) */
static void __fastcall duel_bilan(uint8_t *n) {
    switch ((int8_t)n[0x102]) {
    case 0: duel_bilan_preparer(n); break;
    case 1: duel_bilan_decompte(n); break;
    case 2: vs_suite(n); break;
    case 3: vs_victoire(n); break;
    case 4: vs_manche_suivante(n); break;
    case 5: s_vs.noir++; break;                                       /* (attente : la scène va être recréée) */
    }
}

/* 0x41B890 : remise à jour des images (méthode 1) */
static void __fastcall duel_redessiner(uint8_t *n) {
    ((M3)0x00402C70)(SCENE(n), 0x30, 0x10, 0x00455AE8);
    ((M0)0x00405D90)(OBJ(n, 0x88));
    for (int i = 0; i < 6; i++) ((M0)0x00404160)(OBJ(n, 0xA0 + i * 4));
}

/* =====================================================================
 *  Démonstration : l'ordinateur joue
 * ===================================================================== */

/* 0x41B8D0 : constructeur */
static uint8_t *THISCALL demo_construire(uint8_t *n, uint8_t *s) {
    ((void *(THISCALL *)(void *, void *))0x0041BFB0)(n, s);           /* niveau normal */
    F(int, n, 0xF0) = 0x4B0;                                           /* 20 secondes */
    F(void *, n, 0xEC) = NULL;
    F(uint16_t, n, 0xF4) = F(uint16_t, n, 0xF6) = 0;
    VT(n) = (void **)0x0042FCB8;
    for (int j = 0; j < 2; j++) { F(uint16_t, n, 0xF8 + j * 2) = 0; F(uint16_t, n, 0xFC + j * 2) = 0; }
    uint8_t *o = sprite_anime(s, IMG(SCENE(n), 0xE0), 0x00439250);
    F(void *, n, 0xEC) = o;
    if (!o) echec(0x1F52, 1);
    else {
        ((M1)VT(o)[1])(o, 4);
        F(int, OBJ(n, 0xEC), 0x10) = 0;
        lancer(OBJ(n, 0xEC), 0x140, 0xF0);
    }
    nouvelle_entree(SCENE(n));
    if (!ENTREES(SCENE(n))) echec(0x1F52, 2);
    return n;
}

/* 0x41BA70 : destructeur */
static void __fastcall demo_detruire(uint8_t *n) {
    VT(n) = (void **)0x0042FCB8;
    DETRUIRE(0xEC);
    ((M0)0x0041C130)(n);
}
static uint8_t *THISCALL demo_supprimer(uint8_t *n, uint32_t f) {   /* 0x41BA50 */
    demo_detruire(n);
    if (f & 1) liberer(n);
    return n;
}

/* 0x41BAE0 : début (méthode 2) : une touche arrête la démonstration */
static void __fastcall demo_debut(uint8_t *n) {
    ((M0)0x0041C8F0)(n);
    if ((NOUVELLES(SCENE(n)) & VALIDER) || bp_touche_passer()) {   /* NOUVEAU : aussi Échap, Espace */
        fondu_sortie(SCENE(n));
        F(uint16_t, SCENE(n), 0x8D0) = 2;
    }
}

/* panneau devant le joueur j fini (et joueur au repos) ? */
static int demo_panneau_fini(uint8_t *n, int j) {
    uint8_t *s = SCENE(n), *jo = JOUEUR(s, j);
    if (J_ETAT(jo)) return 0;
    uint8_t *pan = F(uint8_t *, s, 0x920 + (etage(jo) * 8 + F(uint16_t, n, 0xFC + j * 2)) * 4);
    return ACTIF(pan) && (int8_t)P_ETAPE(pan) >= 2;
}

/* 0x41BD70 / 0x41BE20 : va vers la colonne visée (vers la gauche / la droite) et la construit */
static int demo_aller(uint8_t *n, int j, int sens) {
    uint8_t *jo = JOUEUR(SCENE(n), j);
    int cible = ((const int *)0x00453420)[F(uint16_t, n, 0xFC + j * 2)];
    if (sens < 0 ? F(int, jo, 0x14) > cible : F(int, jo, 0x14) < cible) {
        jeu_joueur_direction(jo, (uint32_t)sens);
        return 0;
    }
    if (n[0xF0] & 1) ((M0)0x00415300)(jo);                            /* une image sur deux : construit */
    return demo_panneau_fini(n, j);
}
static int THISCALL demo_aller_gauche(uint8_t *n, int j) { return demo_aller(n, j, -1); }
static int THISCALL demo_aller_droite(uint8_t *n, int j) { return demo_aller(n, j, 1); }

/* 0x41BED0 : saute jusqu'à l'étage visé */
static int THISCALL demo_sauter(uint8_t *n, int j) {
    uint8_t *jo = JOUEUR(SCENE(n), j);
    if (!F(uint16_t, n, 0xF4)) {
        ((M0)0x00415260)(jo);
        F(uint16_t, n, 0xF4) = 1;
        return 0;
    }
    if (etage(jo) == F(uint16_t, n, 0xF6) && !J_PHASE(jo)) { F(uint16_t, n, 0xF4) = 0; return 1; }
    return 0;
}

/* 0x41BF50 : descend d'un étage */
static int THISCALL demo_descendre(uint8_t *n, int j) {
    uint8_t *jo = JOUEUR(SCENE(n), j);
    if (!F(uint16_t, n, 0xF4)) {
        if (((M0i)0x00415320)(jo)) F(uint16_t, n, 0xF4) = 1;
        return 0;
    }
    if (!J_ETAT(jo)) { F(uint16_t, n, 0xF4) = 0; return 1; }
    return 0;
}

/* 0x41BBA0 : le joueur 1 construit de droite à gauche les panneaux de son étage */
static void __fastcall demo_joueur1(uint8_t *n) {
    switch (F(uint16_t, n, 0xF8)) {
    case 0:
        F(uint16_t, n, 0xFC) = 7;
        F(uint16_t, n, 0xF8) = 1;
        break;
    case 1:
        if (demo_aller_droite(n, 0)) { F(uint16_t, n, 0xF8)++; F(uint16_t, n, 0xFC)--; }
        break;
    case 2:
        if (demo_aller_gauche(n, 0) && (int16_t)--F(uint16_t, n, 0xFC) < 0) F(uint16_t, n, 0xFC) = 0;
        break;
    }
}

/* 0x41BC20 : le joueur 2 monte d'un étage puis fait des allers-retours */
static void __fastcall demo_joueur2(uint8_t *n) {
    uint16_t e = F(uint16_t, n, 0xFA);
    switch (e) {
    case 0:
        F(uint16_t, n, 0xF6) = (uint16_t)(etage(JOUEUR(SCENE(n), 1)) - 1);
        F(uint16_t, n, 0xFA) = e + 1;
        break;
    case 1:
        if (demo_sauter(n, 1)) {
            jeu_joueur_direction(JOUEUR(SCENE(n), 1), (uint32_t)-1);
            F(uint16_t, n, 0xFA)++;
            F(uint16_t, n, 0xFE) = 3;
        }
        break;
    case 2:
        if (demo_descendre(n, 1)) {
            jeu_joueur_direction(JOUEUR(SCENE(n), 1), 1);
            F(uint16_t, n, 0xFA)++;
        }
        break;
    case 3:
        if (demo_descendre(n, 1)) {
            if ((int16_t)--F(uint16_t, n, 0xFE) < 0) { F(uint16_t, n, 0xFE) = 7; F(uint16_t, n, 0xFA) += 2; }
            else F(uint16_t, n, 0xFA)++;
        }
        break;
    case 4:
        if (demo_aller_gauche(n, 1)) {
            jeu_joueur_direction(JOUEUR(SCENE(n), 1), (uint32_t)-1);
            F(uint16_t, n, 0xFA) = 2;
        }
        break;
    case 5:
        if (demo_aller_droite(n, 1)) F(uint16_t, n, 0xFA) = 0;
        break;
    }
}

/* 0x41BB20 : une image (méthode 3) */
static void __fastcall demo_image(uint8_t *n) {
    ((M0)0x0041C960)(n);                                              /* comme un niveau normal */
    switch (F(uint16_t, PARTIE(SCENE(n)), 4)) {
    case 0: demo_joueur1(n); break;
    case 1: demo_joueur1(n); demo_joueur2(n); break;
    }
    if ((NOUVELLES(SCENE(n)) & VALIDER) || bp_touche_passer() || --F(int, n, 0xF0) <= 0) {   /* NOUVEAU : aussi Échap, Espace */
        fondu_sortie(SCENE(n));
        F(uint16_t, SCENE(n), 0x8D0) = 2;
    }
}

void niveaux_speciaux_install(void (*hook)(uint32_t, void *)) {
    hook(0x0041A620, (void *)duel_creer);
    hook(0x0041AAF0, (void *)duel_manche);
    hook(0x0041A410, (void *)duel_construire);
    hook(0x0041A500, (void *)duel_detruire);
    hook(0x0041A4E0, (void *)duel_supprimer);
    hook(0x0041AB80, (void *)duel_debut);
    hook(0x0041B460, (void *)duel_fini);
    hook(0x0041B6C0, (void *)duel_coup_etage);
    hook(0x0041B530, (void *)duel_choc);
    hook(0x0041B740, (void *)duel_projectiles);
    hook(0x0041B7E0, (void *)duel_projectiles_croises);
    hook(0x0041B4C0, (void *)duel_contacts);
    hook(0x0041ABF0, (void *)duel_image);
    hook(0x0041AD10, (void *)duel_bilan_preparer);
    hook(0x0041AE70, (void *)duel_bilan_decompte);
    hook(0x0041ACC0, (void *)duel_bilan);
    hook(0x0041B890, (void *)duel_redessiner);
    hook(0x0041B8D0, (void *)demo_construire);
    hook(0x0041BA70, (void *)demo_detruire);
    hook(0x0041BA50, (void *)demo_supprimer);
    hook(0x0041BAE0, (void *)demo_debut);
    hook(0x0041BD70, (void *)demo_aller_gauche);
    hook(0x0041BE20, (void *)demo_aller_droite);
    hook(0x0041BED0, (void *)demo_sauter);
    hook(0x0041BF50, (void *)demo_descendre);
    hook(0x0041BBA0, (void *)demo_joueur1);
    hook(0x0041BC20, (void *)demo_joueur2);
    hook(0x0041BB20, (void *)demo_image);
}
