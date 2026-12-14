/* =====================================================================
 *  Déroulement d'un niveau normal - réécriture
 * =====================================================================
 *  Pendant une partie, la scène de jeu contient un objet « niveau » qui gère :
 *    - les ennemis de départ et les apparitions régulières de nouveaux ennemis ;
 *    - les panneaux (fenêtres) des étages : un niveau est gagné quand tous sont terminés ;
 *    - la fin du niveau (gagné ou tous les joueurs à terre).
 *
 *  Objet niveau (classe 0x42FCE0) :
 *    0x04 scène de jeu
 *    0x08 réserves d'ennemis : 4 sortes x 8 ennemis (0x08 + sorte*0x20 + n*4)
 *    0xE2 étape de la fin de niveau     0xE8 compte à rebours avant la prochaine apparition
 *  Scène de jeu :
 *    0x018 minuteur   0x8D0 état de la scène   0x914 état de la partie
 *    0x918 / 0x91C joueurs   0x920.. panneaux [étage*8 + colonne]
 *    0xA54.. repères de couleur des étages (2 par étage)   0xA74.. scores   0xA7C.. cœurs
 *  État de la partie (0x914) :
 *    0x04 monde   0x06 niveau dans le monde   0x08 options (0x202 = 2 joueurs, 0x200 = mode spécial)
 *    0x0A résultat du niveau   0x218 crédits
 */
#include "objet_base.h"


typedef void (THISCALL *Lancer3)(void *, int, int, uint32_t);
typedef void (THISCALL *Son2)(void *, uint32_t, int);


#define SCENE(n)     F(uint8_t *, n, 0x04)
#define MONDE(p)     F(uint16_t, p, 4)
#define RESERVE(n, sorte, i) F(uint8_t *, n, 0x08 + (sorte) * 0x20 + (i) * 4)

/* niveau dans le monde (en mode spécial, toujours la table n° 6) */
static unsigned niveau_table(uint8_t *p) { return (p[9] & 2) ? 6 : F(uint16_t, p, 6); }

/* compteurs d'ennemis tenus à jour à chaque image (lus aussi par les ennemis) */
#define ENNEMIS_TOTAL    (*(int *)0x0045E5A0)
#define ENNEMIS_SORTE3   (*(int *)0x0045E5A4)                  /* ouvriers « panneaux » */
#define ENNEMIS_ETAGE    ((int *)0x0045E5A8)                   /* [étage] */
#define ETAGE_BLOQUE     ((const int *)0x0045E5B8)             /* [étage] pas d'apparition */
#define BESOIN_PANNEAU   ((int *)0x0045EC40)                   /* [étage*8+colonne] */

/* tables du jeu */
#define ENNEMIS_MAX      ((const int *)0x0045ABE4)             /* [monde + joueurs*5] */
#define PERIODE_APPARITION ((const int *)0x0045ABB0)           /* [niveau + joueurs*6] */
#define SORTES_ENNEMIS   ((const uint8_t *const *)0x0045AB50)  /* [monde*6 + niveau][hasard & 7] */
#define X_APPARITION     ((const int *)0x00458E08)             /* [hasard & 7] */
#define DEPART_NIVEAU    ((const uint8_t *const *)0x0045A9E0)  /* liste de départ */
#define PANNEAUX_DEPART  ((const uint8_t *const *)0x0045B0A0)  /* [monde*6 + niveau] 4 x 8 */

/* 0x41DCB0 : fait apparaître un ennemi de la sorte donnée (s'il en reste un de libre) */
static int THISCALL apparition(uint8_t *n, int x, int y, uint32_t etage, int8_t sorte) {
    if (sorte >= 4 || !RESERVE(n, sorte, 0)) return 0;
    for (int i = 0; i < 8; i++) {
        uint8_t *e = RESERVE(n, sorte, i);
        if (F(int, e, 0x2C)) continue;
        ((Lancer3)VT(e)[5])(e, x, y, etage);
        return 1;
    }
    return 0;
}

/* 0x41D8C0 : recompte les ennemis présents (au total, par étage, et les ouvriers « panneaux ») */
static void __fastcall compter_ennemis(uint8_t *n) {
    ENNEMIS_ETAGE[0] = ENNEMIS_ETAGE[1] = ENNEMIS_ETAGE[2] = ENNEMIS_ETAGE[3] = 0;
    ENNEMIS_TOTAL = 0;
    ENNEMIS_SORTE3 = 0;
    for (int sorte = 0; sorte < 4; sorte++)
        for (int i = 0; i < 8; i++) {
            uint8_t *e = RESERVE(n, sorte, i);
            if (!F(int, e, 0x2C)) continue;
            ENNEMIS_TOTAL++;
            ENNEMIS_ETAGE[F(uint16_t, RESERVE(n, sorte, i), 0x72)]++;
            if (sorte == 3) ENNEMIS_SORTE3++;
        }
}

/* 0x41DA00 : apparition régulière d'ennemis (un par joueur), sur l'étage le moins peuplé */
static void __fastcall apparitions(uint8_t *n) {
    if (--F(int, n, 0xE8) != 0) return;
    uint8_t *p = PARTIE(SCENE(n));
    int nj = NB_JOUEURS(p);
    if (ENNEMIS_TOTAL < ENNEMIS_MAX[MONDE(p) + nj * 5]) {
        for (int k = 0; k < nj; k++) {
            int moins = ENNEMIS_ETAGE[0];
            unsigned etage = 0;
            for (int i = 1; i < 4; i++)
                if (ENNEMIS_ETAGE[i] < moins && !ETAGE_BLOQUE[i]) { moins = ENNEMIS_ETAGE[i]; etage = (unsigned)i; }
            int y = etage < 2 ? 0x200 : -0x20;                     /* surgit d'en bas ou tombe d'en haut */
            int sorte;
            if (ENNEMIS_SORTE3 == 0) sorte = 3;                    /* toujours un ouvrier « panneaux » */
            else {
                p = PARTIE(SCENE(n));
                unsigned monde = MONDE(p), niv = niveau_table(p);
                uint32_t r = (uint32_t)hasard(); r += bp_temps();
                sorte = (int8_t)SORTES_ENNEMIS[niv + monde * 6][r & 7];
            }
            uint32_t r = (uint32_t)hasard(); r += bp_temps();
            if (apparition(n, X_APPARITION[r & 7], y, etage, (int8_t)sorte)) {
                void *sons = F(void *, SCENE(n), 0xA98);
                ((Son2)VT(sons)[1])(sons, 6, 0x140);
            }
            ENNEMIS_ETAGE[etage & 0xFFFF]++;
            p = PARTIE(SCENE(n));
        }
    }
    p = PARTIE(SCENE(n));
    F(int, n, 0xE8) = PERIODE_APPARITION[niveau_table(p) + NB_JOUEURS(p) * 6];
}

/* 0x41F340 (scène) : couleur du repère d'étage */
static void repere(uint8_t *s, int couleur, int i) {
    uint8_t *r = F(uint8_t *, s, 0xA54 + i * 4);
    F(uint16_t, r, 0x66) = (uint16_t)couleur;
    jeu_anim_lancer(r, (uint16_t)couleur);
}

/* 0x41D670 : niveau terminé ? (tous les panneaux finis). Met aussi à jour, pour chaque étage,
 * ce qu'il reste à faire sur chaque panneau, et la couleur des repères d'étage selon
 * qui a fini le plus de panneaux (0 = joueur 1, 1 = joueur 2, 2 = autre). */
static int __fastcall niveau_fini(uint8_t *n) {
    int fini = 1;
    for (int etage = 0; etage < 4; etage++) {
        int c[3] = { 0, 0, 0 };
        for (int col = 0; col < 8; col++) {
            uint8_t *pan = F(uint8_t *, SCENE(n), 0x920 + (etage * 8 + col) * 4);
            int *besoin = &BESOIN_PANNEAU[etage * 8 + col];
            if (!F(int, pan, 0x2C)) { fini = 0; *besoin = 1; continue; }
            if ((int8_t)P_ETAPE(pan) < 2) { fini = 0; *besoin = (int8_t)P_ETAPE(pan) + 1; continue; }
            *besoin = 0;
            switch ((int8_t)F(uint8_t *, SCENE(n), 0x920 + (etage * 8 + col) * 4)[0x64]) {
            case 0: c[0]++; break;
            case 1: c[1]++; break;
            case 2: c[2]++; break;
            }
        }
        uint8_t *s = SCENE(n);
        int i = etage * 2;
        if (c[0] > c[2] || c[1] > c[2]) {
            if (c[0] > c[1])      { repere(s, 0, i); repere(SCENE(n), 0, i + 1); }
            else if (c[0] < c[1]) { repere(s, 1, i); repere(SCENE(n), 1, i + 1); }
            else                  { repere(s, 0, i); repere(SCENE(n), 1, i + 1); }
        } else if (c[0] + c[1] + c[2] != 0) {
            if (c[0] == c[1] && c[0] == c[2]) {                 /* égalité parfaite : couleur des joueurs */
                for (int j = 0; j < 2; j++)
                    repere(SCENE(n), (int16_t)(int8_t)F(uint8_t *, SCENE(n), 0x918 + j * 4)[0x68], i + j);
            } else if (c[0] != c[1] && c[0] == c[2]) {
                repere(s, 0, i); repere(SCENE(n), 2, i + 1);
            } else if (c[1] == c[2]) {
                repere(s, 1, i); repere(SCENE(n), 2, i + 1);
            } else {
                repere(s, 2, i); repere(SCENE(n), 2, i + 1);
            }
        }
    }
    return fini;
}

/* 0x41D870 : tous les joueurs ont-ils perdu tous leurs cœurs ? */
static int __fastcall tous_a_terre(uint8_t *n) {
    uint8_t *s = SCENE(n);
    int nj = NB_JOUEURS(PARTIE(s));
    for (int j = 0; j < nj; j++)
        if (F(uint16_t, F(uint8_t *, s, 0xA7C + j * 4), 0x64)) return 0;
    return 1;
}

/* 0x41D950 : on continue après avoir tout perdu : 8 cœurs, mais 3000 points de moins */
static void __fastcall continuer(uint8_t *n) {
    for (int j = 0; j < NB_JOUEURS(PARTIE(SCENE(n))); j++) {
        uint8_t *c = F(uint8_t *, SCENE(n), 0xA7C + j * 4);
        if (F(uint16_t, c, 0x64)) continue;
        F(uint16_t, c, 0x64) = 8;
        jeu_anim_lancer(c, 8);
        uint8_t *sc = F(uint8_t *, SCENE(n), 0xA74 + j * 4);
        int v = F(int, sc, 0x4C) - 3000;
        F(int, sc, 0x4C) = v < 0 ? 0 : v;
        F(int, PARTIE(SCENE(n)), 0x10 + j * 4) = F(int, F(uint8_t *, SCENE(n), 0xA74 + j * 4), 0x4C) + 10000;
    }
}

/* 0x41C7A0 : place les ennemis et objets de départ du niveau */
static void __fastcall placer_depart(uint8_t *n) {
    uint8_t *p = PARTIE(SCENE(n));
    unsigned monde = MONDE(p), niv = niveau_table(p);
    const uint8_t *liste = DEPART_NIVEAU[niv + ((NB_JOUEURS(p) * 5 - 5) + monde) * 6];
    ((M0)0x0041F2E0)(SCENE(n));
    if (!liste) return;
    for (int i = 0; i < 8; i++) {
        const uint8_t *d = liste + i * 16;                      /* sorte d'entrée, type, x, y, étage */
        int x = *(const int *)(d + 4), y = *(const int *)(d + 8);
        uint16_t etage = *(const uint16_t *)(d + 12);
        if (d[0] == 0) break;
        if (d[0] == 1)
            ((void (THISCALL *)(void *, int, int, uint32_t, uint32_t, uint32_t))0x0041F290)(SCENE(n), x, y, etage, d[1], 1);
        else if (d[0] == 2)
            apparition(n, x, y, etage, (int8_t)d[1]);
    }
}

/* 0x41C860 : panneaux déjà terminés au début du niveau */
static void __fastcall panneaux_depart(uint8_t *n) {
    uint8_t *p = PARTIE(SCENE(n));
    const uint8_t *carte = PANNEAUX_DEPART[niveau_table(p) + MONDE(p) * 6];
    for (int etage = 0; etage < 4; etage++)
        for (int col = 0; col < 8; col++)
            if (carte[etage * 8 + col])
                ((M1)0x00423110)(F(void *, SCENE(n), 0x920 + (etage * 8 + col) * 4), 2);
}

/* 0x41C8F0 : début du niveau (méthode 2) */
static void __fastcall niveau_debut(uint8_t *n) {
    uint8_t *s = SCENE(n);
    int t = F(int, s, 0x18);
    if (t == 0 || t < 0) {
        uint8_t *p = PARTIE(s);
        F(int, n, 0xE8) = PERIODE_APPARITION[niveau_table(p) + NB_JOUEURS(p) * 6];
        F(uint16_t, s, 0x8D0) = 1;
    }
    jeu_maj_record(SCENE(n));
}

/* 0x41C960 : une image de jeu (méthode 3) */
static void __fastcall niveau_image(uint8_t *n) {
    void **vt = VT(n);
    if (((M0i)vt[7])(n)) {                                      /* niveau gagné */
        void *msg = F(void *, SCENE(n), 0xA90);
        ((Lancer3)VT(msg)[5])(msg, 0x140, 0xF0, 0);
        F(uint16_t, SCENE(n), 0x8D0) = 0x10;
        n[0xE2] = 0;
    } else if (((M0i)vt[8])(n)) {                               /* tous à terre */
        F(uint16_t, SCENE(n), 0x8D0) = 0x11;
        uint8_t *p = PARTIE(SCENE(n));
        if (F(int, p, 0x218)) {                                 /* il reste des crédits : proposer de continuer */
            void *msg = F(void *, SCENE(n), 0xA90);
            ((Lancer3)VT(msg)[5])(msg, 0x140, 0xF0, 0);
            n[0xE2] = 0;
        } else {
            F(uint16_t, p, 0xA) = 2;
            F(int, SCENE(n), 0x18) = 0xB4;
            n[0xE2] = 2;
        }
    }
    uint8_t *s = SCENE(n);
    uint16_t opt = OPTIONS(PARTIE(s));
    if (!(opt & 0x1000)) {
        if (opt & 2) ((M0)VT(s)[12])(s); else ((M0)VT(s)[11])(s);
    }
    s = SCENE(n);
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) {
        uint8_t *jo = F(uint8_t *, s, 0x918 + j * 4);
        if (F(int, jo, 0x2C)) ((M1)0x0041F430)(s, (uint32_t)jo);
        s = SCENE(n);
        jo = F(uint8_t *, s, 0x918 + j * 4);
        if (F(uint8_t *, jo, 0x4C)[9] & 0x10) ((M1)0x0041EFC0)(s, (uint32_t)jo);
        s = SCENE(n);
    }
    for (int i = 0; i < 8; i++) {                               /* les ouvriers « panneaux » au travail */
        uint8_t *e = F(uint8_t *, n, 0x68 + i * 4);
        if (F(int, e, 0x2C) && F(uint16_t, F(uint8_t *, e, 0x4C), 8))
            ((M1)0x0041F1B0)(SCENE(n), (uint32_t)e);
    }
    jeu_maj_record(SCENE(n));
    ((M1)0x0041EDB0)(SCENE(n), 0);
    compter_ennemis(n);
    apparitions(n);
}

static void __fastcall bilan_preparer(uint8_t *n);
static void __fastcall bilan_decompte(uint8_t *n);
static void __fastcall bilan_scores(uint8_t *n);
static void __fastcall bilan_points(uint8_t *n);
static void __fastcall bilan_sortie(uint8_t *n);
/* 0x41CAE0 : fin de niveau, étape par étape (méthode 4) */
static void __fastcall niveau_fin(uint8_t *n) {
    switch (n[0xE2]) {
    case 0: bilan_preparer(n); break;
    case 1: bilan_decompte(n); break;
    case 2: bilan_scores(n); break;
    case 3: bilan_points(n); break;
    case 4: bilan_sortie(n); break;
    }
    jeu_maj_record(SCENE(n));
    ((M1)0x0041EDB0)(SCENE(n), 1);
}

/* =====================================================================
 *  Bilan de fin de niveau et écran « Continuer ? »
 *  Objets d'affichage du niveau : 0x88 curseur, 0x8C.. 14 textes et images,
 *  0xC4/0xC8 scores, 0xCC/0xD0 et 0xD4/0xD8 compteurs ; 0xDC/0xDE/0xE0 décomptes,
 *  0xE4 choix (0 oui, 1 non)
 * ===================================================================== */
#define OBJ(n, off)       F(uint8_t *, n, off)
#define VALEUR(o)         F(uint16_t, o, 0x4C)                  /* nombre affiché */
#define ENTREES_NOUVELLES(s) F(uint32_t, F(uint8_t *, s, 0x8D4), 0xC)   /* touches juste appuyées */
#define VALIDER 0x10001
static int fini_minuteur(uint8_t *s) { int t = F(int, s, 0x18); return t == 0 || t < 0; }
static void positionner(void *o, int x, int y) { ((void (THISCALL *)(void *, int, int))0x00401060)(o, x, y); }
static uint16_t panneaux_de(uint8_t *s, uint8_t c) { return (uint16_t)((int (THISCALL *)(void *, uint32_t))0x0041EE50)(s, c); }
static uint16_t panneaux2_de(uint8_t *s, uint8_t c) { return (uint16_t)((int (THISCALL *)(void *, uint32_t))0x0041EEA0)(s, c); }
static void son_scene(uint8_t *s, int n) { void *o = F(void *, s, 0xA98); ((Son2)VT(o)[1])(o, n, 0x140); }
/* affiche une liste d'images (animation, x, y ; terminée par 0xFFFF) avec les objets 0x8C.. */
static void afficher_liste(uint8_t *n, const uint8_t *liste) {
    for (int i = 0; *(const uint16_t *)liste != 0xFFFF; i++, liste += 12) {
        uint8_t *o = OBJ(n, 0x8C + i * 4);
        ((Lancer3)VT(o)[5])(o, *(const int *)(liste + 4), *(const int *)(liste + 8), 0);
        uint16_t a = *(const uint16_t *)liste;
        o = OBJ(n, 0x8C + i * 4);
        F(uint16_t, o, 0x66) = a;
        jeu_anim_lancer(o, a);
    }
}
/* ligne des tables de bilan : selon le personnage du joueur 1 et le mode */
static int ligne_bilan(uint8_t *p) { return (int8_t)p[0x18] - 2 + (p[8] & 0xF) * 2; }
static void nouvelle_entree(uint8_t *s) {                      /* remet à zéro la lecture des touches */
    void *e = F(void *, s, 0x8D4);
    if (e) { ((M1)VT(e)[0])(e, 1); F(void *, s, 0x8D4) = NULL; }
    void *m = nouveau(0x24);
    F(void *, s, 0x8D4) = m ? (jeu_menus_construire(m), m) : NULL;
}

/* NOUVEAU (édition DX) : Entrée, Espace, Échap ou A / Croix pendant un décompte du bilan :
   il se termine d'un coup (un seul « bip »), comme dans les jeux récents. La musique n'est pas
   touchée. Le rejeu (outil de test) garde le décompte d'origine. */
static int passer_bilan(uint8_t *s) {
    return !bp_rejeu_mode() && ((ENTREES_NOUVELLES(s) & VALIDER) || bp_touche_passer());
}
/* 0x41CBA0 : étape 0 : une fois le message affiché, prépare le décompte des panneaux */
static void __fastcall bilan_preparer(uint8_t *n) {
    if (!F(int, F(uint8_t *, SCENE(n), 0xA90), 0x38)) return;
    nouvelle_entree(SCENE(n));
    uint8_t *p = PARTIE(SCENE(n));
    afficher_liste(n, (const uint8_t *)0x00458F40 + ligne_bilan(p) * 0x48);
    const int *pos = (const int *)0x00458E30;
    for (int j = 0; j < NB_JOUEURS(PARTIE(SCENE(n))); j++) {
        positionner(OBJ(n, 0xCC + j * 4), pos[j * 2], pos[j * 2 + 1]);
        F(uint16_t, n, 0xDC + j * 2) = panneaux_de(SCENE(n), PARTIE(SCENE(n))[0x18 + j * 12]);
    }
    positionner(OBJ(n, 0xD4), ((const int *)0x00458E40)[0], ((const int *)0x00458E40)[1]);
    F(uint16_t, n, 0xE0) = panneaux_de(SCENE(n), 2);
    F(int, SCENE(n), 0x18) = 60;
    n[0xE2] = 1;
}
/* 0x41CD90 : étape 1 : décompte des panneaux de chacun ; puis résultat (16 = égalité) */
static void __fastcall bilan_decompte(uint8_t *n) {
    int vite = passer_bilan(SCENE(n));
    if (!vite && !fini_minuteur(SCENE(n))) return;
    son_scene(SCENE(n), 1);
    for (int j = 0; j < NB_JOUEURS(PARTIE(SCENE(n))); j++) {
        uint16_t *c = &F(uint16_t, n, 0xDC + j * 2);
        if (vite) { VALEUR(OBJ(n, 0xCC + j * 4)) += *c; *c = 0; }   /* tout d'un coup */
        else if (*c) { (*c)--; VALEUR(OBJ(n, 0xCC + j * 4))++; }
    }
    if (vite) { VALEUR(OBJ(n, 0xD4)) += F(uint16_t, n, 0xE0); F(uint16_t, n, 0xE0) = 0; }
    else if (F(uint16_t, n, 0xE0)) { F(uint16_t, n, 0xE0)--; VALEUR(OBJ(n, 0xD4))++; }
    for (int i = 0; i < 3; i++)
        if (F(uint16_t, n, 0xDC + i * 2)) { F(int, SCENE(n), 0x18) = 6; return; }
    int res;
    uint16_t v = VALEUR(OBJ(n, 0xD4));
    if (v == 0x10) res = 0;
    else if (v > 0x10) res = 2;
    else { res = 1; F(uint16_t, PARTIE(SCENE(n)), 0xA) = 1; }
    const uint8_t *t = (const uint8_t *)0x00458ED4 + res * 24;
    for (int k = 0; k < 2; k++, t += 12) {
        uint8_t *o = OBJ(n, 0xC0 - k * 4);
        ((Lancer3)VT(o)[5])(o, *(const int *)t, *(const int *)(t + 4), 0);
        uint16_t a = *(const uint16_t *)(t - 4);
        o = OBJ(n, 0xC0 - k * 4);
        F(uint16_t, o, 0x66) = a;
        jeu_anim_lancer(o, a);
    }
    const uint8_t *u = (const uint8_t *)0x00458F18 + res * 12;
    uint8_t *o = OBJ(n, 0xB8);
    /* CHANGEMENT (édition DX) : « BRAVO ! » / « REESSAYE ! », agrandis, remontent de 312 à
       296 : centrés dans la place libre du cadre sombre, sous les scores */
    ((Lancer3)VT(o)[5])(o, *(const int *)(u + 4), *(const int *)(u + 8) - 16, 0);
    uint16_t a = *(const uint16_t *)u;
    o = OBJ(n, 0xB8);
    F(uint16_t, o, 0x66) = a;
    jeu_anim_lancer(o, a);
    n[0xE2] = res == 1 ? 2 : 4;
    F(int, SCENE(n), 0x18) = 600;
}
/* 0x41CF80 : étape 2 : écran des scores (bonus restant à compter) */
static void __fastcall bilan_scores(uint8_t *n) {
    uint8_t *s = SCENE(n);
    if (!(ENTREES_NOUVELLES(s) & VALIDER) && !passer_bilan(s) && !fini_minuteur(s)) return;
    for (int i = 0; i < 14; i++) ((M0)VT(OBJ(n, 0x8C + i * 4))[6])(OBJ(n, 0x8C + i * 4));
    for (int i = 0; i < 4; i++) ((M0)0x00401110)(OBJ(n, 0xCC + i * 4));
    uint8_t *p = PARTIE(SCENE(n));
    afficher_liste(n, (const uint8_t *)0x00459060 + ligne_bilan(p) * 0xA8);
    p = PARTIE(SCENE(n));
    if (p[8] & 2) {                                             /* 2 joueurs */
        for (int j = 0; j < 2; j++) {
            positionner(OBJ(n, 0xC4 + j * 4), ((const int *)0x00458E78)[j * 2], ((const int *)0x00458E7C)[j * 2]);
            F(int, OBJ(n, 0xC4 + j * 4), 0x4C) = F(int, F(uint8_t *, SCENE(n), 0xA74 + j * 4), 0x4C);
            positionner(OBJ(n, 0xCC + j * 4), ((const int *)0x00458E48)[j * 2], ((const int *)0x00458E4C)[j * 2]);
            positionner(OBJ(n, 0xD4 + j * 4), ((const int *)0x00458E58)[j * 2], ((const int *)0x00458E5C)[j * 2]);
            uint16_t b = 0;
            if (F(int, F(uint8_t *, SCENE(n), 0x918 + j * 4), 0x2C)) {
                VALEUR(OBJ(n, 0xCC + j * 4)) = panneaux_de(SCENE(n), PARTIE(SCENE(n))[0x18 + j * 12]);
                b = panneaux2_de(SCENE(n), PARTIE(SCENE(n))[0x18 + j * 12]);
            } else VALEUR(OBJ(n, 0xCC + j * 4)) = 0;
            VALEUR(OBJ(n, 0xD4 + j * 4)) = b;
        }
    } else {
        positionner(OBJ(n, 0xC4), ((const int *)0x00458E88)[0], ((const int *)0x00458E88)[1]);
        F(int, OBJ(n, 0xC4), 0x4C) = F(int, F(uint8_t *, SCENE(n), 0xA74), 0x4C);
        positionner(OBJ(n, 0xCC), ((const int *)0x00458E68)[0], ((const int *)0x00458E68)[1]);
        positionner(OBJ(n, 0xD4), ((const int *)0x00458E70)[0], ((const int *)0x00458E70)[1]);
        VALEUR(OBJ(n, 0xCC)) = panneaux_de(SCENE(n), PARTIE(SCENE(n))[0x18]);
        VALEUR(OBJ(n, 0xD4)) = panneaux2_de(SCENE(n), PARTIE(SCENE(n))[0x18]);
    }
    F(int, SCENE(n), 0x18) = 0x78;
    n[0xE2] = 3;
}
/* 0x41D210 : étape 3 : les panneaux se transforment en points (100 et 300 chacun) */
static void __fastcall bilan_points(uint8_t *n) {
    int vite = passer_bilan(SCENE(n));
    if (!vite && !fini_minuteur(SCENE(n))) return;
    int compte = 0;
    for (int j = 0; j < NB_JOUEURS(PARTIE(SCENE(n))); j++) {
        uint8_t *score = F(uint8_t *, SCENE(n), 0xA74 + j * 4);
        if (vite) {                                             /* tous les points d'un coup */
            uint16_t a = VALEUR(OBJ(n, 0xCC + j * 4)), b = VALEUR(OBJ(n, 0xD4 + j * 4));
            F(int, score, 0x4C) += a * 100 + b * 300;
            VALEUR(OBJ(n, 0xCC + j * 4)) = 0; VALEUR(OBJ(n, 0xD4 + j * 4)) = 0;
            if (a || b) { son_scene(SCENE(n), 1); }
        }
        else if (VALEUR(OBJ(n, 0xCC + j * 4))) { VALEUR(OBJ(n, 0xCC + j * 4))--; F(int, score, 0x4C) += 100; compte++; }
        else if (VALEUR(OBJ(n, 0xD4 + j * 4))) { VALEUR(OBJ(n, 0xD4 + j * 4))--; F(int, score, 0x4C) += 300; compte++; }
        F(int, OBJ(n, 0xC4 + j * 4), 0x4C) = F(int, F(uint8_t *, SCENE(n), 0xA74 + j * 4), 0x4C);
    }
    if (compte) { son_scene(SCENE(n), 1); F(int, SCENE(n), 0x18) = 6; return; }
    F(int, SCENE(n), 0x18) = 600;
    n[0xE2] = 4;
}
/* 0x41D310 / 0x41D640 : dernière étape : fondu de sortie, puis fin de la scène */
static void __fastcall bilan_sortie(uint8_t *n) {
    uint8_t *s = SCENE(n);
    if (!(ENTREES_NOUVELLES(s) & VALIDER) && !passer_bilan(s) && !fini_minuteur(s)) return;
    ((void (THISCALL *)(void *, int, int))0x00402220)(s, 1, 0x20);
    F(uint16_t, SCENE(n), 0x8D0) = 2;
}
static void __fastcall continuer_sortie(uint8_t *n) {
    uint8_t *s = SCENE(n);
    if (!fini_minuteur(s)) return;
    ((void (THISCALL *)(void *, int, int))0x00402220)(s, 1, 0x20);
    F(uint16_t, SCENE(n), 0x8D0) = 2;
}
/* NOUVEAU : « CREDIT 10 » devient « 10 CREDITS » (« 1 CREDIT », « 0 CREDIT ») : le texte est
   écrit par interface.c à la place de l'image « CREDIT » et du compteur */
static uint8_t *s_fenetre_continuer;
/* CORRECTION (vu en ligne : « Continuer ? » par-dessus le bilan d'un niveau gagné) : le niveau qui
   a montré « Continuer ? » était oublié sans que ce pointeur soit effacé. Le niveau suivant,
   souvent créé à la même adresse, passait pour lui : OUI / NON et les crédits étaient redessinés
   sur son bilan. Appelée par la destruction de tout niveau (niveaux_objets.c, base_detruire). */
void niveau_oublier(uint8_t *n) { if (s_fenetre_continuer == n) s_fenetre_continuer = NULL; }
int niveau_credits_affiches(void) {          /* crédits à écrire sous OUI / NON, ou -1 */
    uint8_t *n = s_fenetre_continuer;
    if (!n || SCENE(n) != partie_scene() || n[0xE2] < 1) return -1;
    if (F(uint16_t, SCENE(n), 0x8D0) != 0x11 && F(uint16_t, SCENE(n), 0x8D0) != 2) return -1;   /* tous à terre (ou sa sortie) */
    uint8_t *o = OBJ(n, 0x8C); if (!o || !F(int, o, 0x2C)) return -1;   /* fenêtre affichée */
    uint32_t c = F(uint32_t, PARTIE(SCENE(n)), 0x218);
    return (c & 0x10000000) ? -1 : (int)c;
}
int niveau_continuer_choix(void) {            /* NOUVEAU : OUI (0) / NON (1) à dessiner, ou -1 */
    uint8_t *n = s_fenetre_continuer;
    if (!n || SCENE(n) != partie_scene() || n[0xE2] < 1) return -1;
    if (F(uint16_t, SCENE(n), 0x8D0) != 0x11 && F(uint16_t, SCENE(n), 0x8D0) != 2) return -1;   /* tous à terre (ou sa sortie) */
    uint8_t *o = OBJ(n, 0x8C); if (!o || !F(int, o, 0x2C)) return -1;
    return F(int, n, 0xE4) ? 1 : 0;
}
/* 0x41D380 : « Continuer ? » : prépare l'écran (oui / non et crédits restants) */
static void __fastcall continuer_preparer(uint8_t *n) {
    if (!F(int, F(uint8_t *, SCENE(n), 0xA90), 0x38)) return;
    nouvelle_entree(SCENE(n));
    F(int, n, 0xE4) = 0;
    const uint8_t *l = (const uint8_t *)0x00458E90;
    for (int i = 0; *(const uint16_t *)l != 0xFFFF; i++, l += 12) {
        if (*(const uint16_t *)l == 6) continue;   /* « CREDIT » : écrit par interface.c (d'origine : pas affiché si crédits illimités) */
        /* CHANGEMENT (édition DX) : OUI / NON (12) et « CHOIX / OK: ENTREE » (13) sont
           dessinés par interface.c : le mot choisi plus gros et plus clair, et le bouton
           « valider » de l'appareil utilisé (plus de soulignement) */
        if (*(const uint16_t *)l == 12 || *(const uint16_t *)l == 13) continue;
        uint8_t *o = OBJ(n, 0x8C + i * 4);
        ((Lancer3)VT(o)[5])(o, *(const int *)(l + 4), *(const int *)(l + 8), 0);
        uint16_t a = *(const uint16_t *)l;
        o = OBJ(n, 0x8C + i * 4);
        F(uint16_t, o, 0x66) = a;
        jeu_anim_lancer(o, a);
    }
    if (!(F(uint32_t, PARTIE(SCENE(n)), 0x218) & 0x10000000)) {
        /* compteur pas affiché (comme d'origine avec les crédits illimités) : texte d'interface.c */
        VALEUR(OBJ(n, 0xCC)) = (uint16_t)F(uint32_t, PARTIE(SCENE(n)), 0x218);
    }
    s_fenetre_continuer = n;
    n[0xE2]++;                                                 /* (le soulignement 0x88 n'est plus lancé) */
}
/* 0x41D500 : « Continuer ? » : choix oui / non */
static void __fastcall continuer_choix(uint8_t *n) {
    uint8_t *s = SCENE(n);
    uint32_t t = ENTREES_NOUVELLES(s);
    if (t & VALIDER) {
        void *sons = F(void *, s, 0xA98);
        ((Son2)VT(sons)[1])(sons, 0, 0x140);
        uint8_t *p = PARTIE(SCENE(n));
        uint32_t cr = F(uint32_t, p, 0x218);
        if (F(int, n, 0xE4) == 0) {                             /* oui : un crédit de moins */
            if (!(cr & 0x10000000)) {
                F(uint32_t, p, 0x218) = cr - 1;
                VALEUR(OBJ(n, 0xCC)) = (uint16_t)F(uint32_t, PARTIE(SCENE(n)), 0x218);
            }
        } else {                                                /* non : fin de la partie */
            if (!(cr & 0x10000000)) { F(uint32_t, p, 0x218) = 0; VALEUR(OBJ(n, 0xCC)) = 0; }
            F(uint16_t, PARTIE(SCENE(n)), 0xA) = 2;
        }
        F(int, SCENE(n), 0x18) = 60;
        n[0xE2] = 2;
    } else if (((t & 0x100010) && F(int, n, 0xE4)) || ((t & 0x200020) && !F(int, n, 0xE4))) {
        F(int, n, 0xE4) = !F(int, n, 0xE4);                     /* gauche : oui, droite : non */
        void *sons = F(void *, s, 0xA98);
        ((Son2)VT(sons)[1])(sons, 1, 0x140);
    }
    uint8_t *c = OBJ(n, 0x88);                                  /* curseur */
    int x = ((const int *)0x00458E28)[F(int, n, 0xE4)];
    uint8_t *ph = F(uint8_t *, c, 0x28);
    if (ph) { F(double, ph, 0x10) = x; F(int, F(void *, ph, 8), 0x14) = x; }
    else F(int, c, 0x14) = x;
}
/* 0x41D350 : écran « Continuer ? » (méthode 5) */
static void __fastcall continuer_ecran(uint8_t *n) {
    switch (n[0xE2]) {
    case 0: continuer_preparer(n); break;
    case 1: continuer_choix(n); break;
    case 2: continuer_sortie(n); break;
    }
}

/* =====================================================================
 *  Niveau de boss (classe 0x42FC70, dérivée du niveau normal)
 *  0xEC boss, 0xF0 cœurs du boss (carte de tuiles, valeur = vie),
 *  0xF4 portrait du boss, 0xF8 croix « vaincu » sur le portrait
 * ===================================================================== */
/* 0x41A2C0 : début (méthode 2) : le boss arrive, avec ses cœurs et son portrait */
static void __fastcall boss_debut(uint8_t *n) {
    uint16_t monde = MONDE(PARTIE(SCENE(n)));
    uint8_t *b = OBJ(n, 0xEC);
    ((Lancer3)VT(b)[5])(b, 0x140, ((const int *)0x00458C50)[monde], ((const uint16_t *)0x00458C68)[monde]);
    positionner(OBJ(n, 0xF0), 0x1E0, 0x1BC);
    uint8_t *pt = OBJ(n, 0xF4);
    ((Lancer3)VT(pt)[5])(pt, 0x1CC, 0x1CC, 0);
    niveau_debut(n);
}
/* 0x41A340 : une image (méthode 3) : cœurs du boss ; croix sur le portrait une fois vaincu */
static void __fastcall boss_image(uint8_t *n) {
    niveau_image(n);
    F(uint32_t, OBJ(n, 0xF0), 0x4C) = F(uint16_t, OBJ(n, 0xEC), 0x6C);
    uint8_t *x = OBJ(n, 0xF8);
    if (F(int, x, 0x2C) || F(int, OBJ(n, 0xF0), 0x4C)) return;
    ((Lancer3)VT(x)[5])(x, 0x1CC, 0x1CC, 0);
    F(int, OBJ(n, 0xF8), 0x1C) = F(int, OBJ(n, 0xF4), 0x1C) + 1;
}
/* 0x41A3A0 : niveau terminé ? (méthode 7) : tous les panneaux finis, et boss vaincu
 * (ou plus de 15 panneaux pris par les ennemis : partie perdue) */
static int __fastcall boss_fini(uint8_t *n) {
    if (!niveau_fini(n)) return 0;
    if (!F(int, OBJ(n, 0xEC), 0x2C)) return 1;
    return panneaux_de(SCENE(n), 2) >= 0x10;
}
/* 0x41A3E0 : redessin (méthode 1) */
static void __fastcall boss_redessiner(uint8_t *n) {
    ((M0)0x0041DD20)(n);
    ((M0)0x00412250)(OBJ(n, 0xF0));
}
/* 0x41A400 : le boss du niveau (méthode 6) */
static void *__fastcall boss_objet(uint8_t *n) { return OBJ(n, 0xEC); }

/* =====================================================================
 *  Niveau bonus (classe 0x42FC50) : casser les 32 blocs avant la fin du temps.
 *  0x88 chronomètre, 0x8C bonus de temps, 0x90/0x94 scores, 0x98.. 32 blocs [étage*8+colonne],
 *  0x118 cadre, 0x11C.. textes du bilan, 0x134 terminé, 0x138 jeu d'objets cachés (0..3),
 *  0x13C étape du bilan
 * ===================================================================== */
#define X_COLONNE ((const int *)0x00453420)                     /* centre des 8 colonnes */
#define XO(o) F(int, o, 0x14)
#define YO(o) F(int, o, 0x18)
#define Y_BLOC    ((const int *)0x00453440)                     /* [étage] */

/* 0x4195A0 : mise en place : les 32 blocs, le cadre, le chronomètre, et le jeu d'objets cachés */
static void __fastcall bonus_placer(uint8_t *n) {
    for (int etage = 0; etage < 4; etage++)
        for (int col = 0; col < 8; col++) {
            uint8_t *b = OBJ(n, 0x98 + (etage * 8 + col) * 4);
            ((Lancer3)VT(b)[5])(b, X_COLONNE[col], Y_BLOC[etage], 0);
        }
    uint8_t *c = OBJ(n, 0x118);
    /* NOUVEAU : « TEMPS » en grand, à 12 points des chiffres, centré en hauteur dans la barre */
    ((Lancer3)VT(c)[5])(c, 484, 467, 0);
    positionner(OBJ(n, 0x88), 0x210, 459);
    F(int, OBJ(n, 0x88), 0x70) = 0;
    ((M1)0x00405C20)(OBJ(n, 0x88), ((const uint32_t *)0x00458A8C)[NB_JOUEURS(PARTIE(SCENE(n)))]);   /* durée */
    uint32_t r = (uint32_t)hasard(); r += bp_temps();
    F(uint32_t, n, 0x138) = r & 3;
}
/* 0x419670 : début (méthode 2) : le chronomètre démarre à la fin de l'introduction */
static void __fastcall bonus_debut(uint8_t *n) {
    uint8_t *s = SCENE(n);
    if (fini_minuteur(s)) {
        F(int, OBJ(n, 0x88), 0x68) = 0;
        F(int, OBJ(n, 0x88), 0x64) = 0;
        F(uint16_t, SCENE(n), 0x8D0) = 1;
    }
    jeu_maj_record(SCENE(n));
}
/* 0x419BC0 : terminé ? (tous les blocs cassés, ou temps écoulé) ; arrête alors le chronomètre */
static int __fastcall bonus_fini(uint8_t *n) {
    if (F(int, n, 0x134)) return 1;
    uint8_t *chrono = OBJ(n, 0x88);
    if (!F(int, chrono, 0x60))
        for (int i = 0; i < 32; i++)
            if (F(int, OBJ(n, 0x98 + i * 4), 0x2C)) return 0;
    F(uint16_t, chrono, 0x6C) = 0;
    F(int, chrono, 0x68) = 1;
    F(int, chrono, 0x64) = 1;
    F(int, SCENE(n), 0x18) = 60;
    F(int, n, 0x134) = 1;
    return 1;
}
/* 0x419C40 : un joueur frappe : casse le bloc devant lui (coup fort avec le bonus n° 2) ;
 * 200 points, et parfois un objet caché */
static void THISCALL bonus_frapper(uint8_t *n, uint8_t *j) {
    int x = F(int, j, 0x30) == 1 ? XO(j) + 0x30 : XO(j) - 0x30;
    if (x < 0) x = 0; else if (x >= 0x280) x = 0x27F;
    int col = x / 80;
    uint16_t et = F(int16_t, F(uint8_t *, j, 0x4C), 8) == 2 ? J_ETAGE(j) - 1 : J_ETAGE(j);
    uint8_t *b = OBJ(n, 0x98 + (col + et * 8) * 4);
    if (!F(int, b, 0x2C)) return;
    int d = x - X_COLONNE[col];
    if (d < 0) d = X_COLONNE[col] - x;
    if (d > 0x24) return;
    int force = J_BONUS(j) == 2 ? 3 : 1;
    void *sons = F(void *, SCENE(n), 0xA98);
    ((Son2)VT(sons)[1])(sons, 10, XO(b));
    if (!((int (THISCALL *)(void *, uint32_t))0x00423400)(b, force)) return;   /* bloc cassé ? */
    F(int, F(uint8_t *, SCENE(n), 0xA74 + J_NUMERO(j) * 4), 0x4C) += 200;
    ((void (THISCALL *)(void *, int, int, int, uint32_t))0x0041F220)(SCENE(n), XO(b), YO(b) - 0x10, 200, J_PERSO(j));
    uint16_t f = F(int16_t, F(uint8_t *, j, 0x4C), 8) == 2 ? J_ETAGE(j) - 1 : J_ETAGE(j);
    uint8_t objet = ((const uint8_t *)0x00458A98)[col + (f + F(int, n, 0x138) * 4) * 8];
    ((void (THISCALL *)(void *, int, int, uint32_t, uint32_t, uint32_t))0x0041F290)(SCENE(n), XO(b), YO(b), f, objet, 0);
}
/* 0x4196B0 : une image (méthode 3) */
static void __fastcall bonus_image(uint8_t *n) {
    if (bonus_fini(n) && fini_minuteur(SCENE(n))) {
        void *msg = F(void *, SCENE(n), 0xA90);
        ((Lancer3)VT(msg)[5])(msg, 0x140, 0xF0, 0);
        F(uint16_t, SCENE(n), 0x8D0) = 0x10;
        n[0x13C] = 0;
    }
    uint8_t *s = SCENE(n);
    if (OPTIONS(PARTIE(s)) & 2) ((M0)VT(s)[12])(s); else ((M0)VT(s)[11])(s);
    s = SCENE(n);
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) {
        uint8_t *jo = F(uint8_t *, s, 0x918 + j * 4);
        if (F(int, jo, 0x2C)) ((M1)0x0041F430)(s, (uint32_t)jo);
        jo = F(uint8_t *, SCENE(n), 0x918 + j * 4);
        if (F(uint16_t, F(uint8_t *, jo, 0x4C), 8) & 0x4000) bonus_frapper(n, jo);   /* étape « frappe » */
        s = SCENE(n);
    }
    jeu_maj_record(SCENE(n));
    ((M1)0x0041EDB0)(SCENE(n), 0);
}
/* 0x419810 : bilan, étape 0 : textes, scores et temps restant */
static void __fastcall bonus_bilan_preparer(uint8_t *n) {
    if (!F(int, F(uint8_t *, SCENE(n), 0xA90), 0x38)) return;
    const uint8_t *l = (const uint8_t *)0x00458B30 + ligne_bilan(PARTIE(SCENE(n))) * 0x48;
    for (int i = 0; *(const uint16_t *)l != 0xFFFF; i++, l += 12) {
        uint8_t *o = OBJ(n, 0x11C + i * 4);
        ((Lancer3)VT(o)[5])(o, *(const int *)(l + 4), *(const int *)(l + 8), 0);
        uint16_t a = *(const uint16_t *)l;
        o = OBJ(n, 0x11C + i * 4);
        F(uint16_t, o, 0x66) = a;
        jeu_anim_lancer(o, a);
    }
    if (OPTIONS(PARTIE(SCENE(n))) & 2) {
        for (int j = 0; j < 2; j++) {
            positionner(OBJ(n, 0x90 + j * 4), ((const int *)0x00458B18)[j * 2], ((const int *)0x00458B18)[j * 2 + 1]);
            F(int, OBJ(n, 0x90 + j * 4), 0x4C) = F(int, F(uint8_t *, SCENE(n), 0xA74 + j * 4), 0x4C);
        }
    } else {
        positionner(OBJ(n, 0x90), ((const int *)0x00458B28)[0], ((const int *)0x00458B28)[1]);
        F(int, OBJ(n, 0x90), 0x4C) = F(int, F(uint8_t *, SCENE(n), 0xA74), 0x4C);
    }
    positionner(OBJ(n, 0x8C), 0x120, 0xD0);
    ((M1)0x00405C20)(OBJ(n, 0x8C), F(uint32_t, OBJ(n, 0x88), 0x4C) - 0x3B);    /* temps restant */
    F(int, OBJ(n, 0x8C), 0x74) = 1;
    F(int, SCENE(n), 0x18) = 0x78;
    n[0x13C]++;
}
/* 0x419990 : bilan, étape 1 : chaque seconde restante rapporte 100 points */
/* CHANGEMENT (édition DX) : comme le bilan des niveaux normaux, Entrée / Espace / Échap /
   Croix-A donnent tout le reste d'un coup (pas en rejeu) */
static void __fastcall bonus_bilan_temps(uint8_t *n) {
    int vite = passer_bilan(SCENE(n));
    if (!vite && !fini_minuteur(SCENE(n))) return;
    uint8_t *t = OBJ(n, 0x8C);
    uint32_t v = F(uint32_t, t, 0x4C);
    if (v >= 0x3C) {
        uint32_t k = vite ? v / 0x3C : 1;                        /* secondes données d'un coup */
        F(uint32_t, t, 0x4C) = v - 0x3C * k;
        son_scene(SCENE(n), 1);
        for (int j = 0; j < NB_JOUEURS(PARTIE(SCENE(n))); j++) {
            uint8_t *sc = F(uint8_t *, SCENE(n), 0xA74 + j * 4);
            F(int, sc, 0x4C) += 100 * (int)k;
            F(int, OBJ(n, 0x90 + j * 4), 0x4C) = F(int, F(uint8_t *, SCENE(n), 0xA74 + j * 4), 0x4C);
        }
        F(int, SCENE(n), 0x18) = 6;
        return;
    }
    nouvelle_entree(SCENE(n));
    F(int, SCENE(n), 0x18) = 600;
    n[0x13C]++;
}
/* 0x419AF0 : bilan, étape 2 : sortie (niveau réussi) */
static void __fastcall bonus_bilan_sortie(uint8_t *n) {
    uint8_t *s = SCENE(n);
    if (!(ENTREES_NOUVELLES(s) & VALIDER) && !fini_minuteur(s)) return;
    F(uint16_t, PARTIE(s), 0xA) = 1;
    ((void (THISCALL *)(void *, int, int))0x00402220)(SCENE(n), 1, 0x20);
    F(uint16_t, SCENE(n), 0x8D0) = 2;
    s = SCENE(n);
    void *e = F(void *, s, 0x8D4);
    if (e) { ((M1)VT(e)[0])(e, 1); F(void *, SCENE(n), 0x8D4) = NULL; }
    void *m = nouveau(0x34);
    F(void *, SCENE(n), 0x8D4) = m ? (((M1)0x00412D20)(m, (uint32_t)PARTIE(SCENE(n))), m) : NULL;   /* entrées normales */
}
/* 0x4197A0 : fin du niveau bonus (méthode 4) */
static void __fastcall bonus_fin(uint8_t *n) {
    switch (n[0x13C]) {
    case 0: bonus_bilan_preparer(n); break;
    case 1: bonus_bilan_temps(n); break;
    case 2: bonus_bilan_sortie(n); break;
    }
    jeu_maj_record(SCENE(n));
    ((M1)0x0041EDB0)(SCENE(n), 1);
}
/* 0x419DA0 : redessin (méthode 1) */
static void __fastcall bonus_redessiner(uint8_t *n) {
    for (int i = 0; i < 2; i++) jeu_score_rafraichir(OBJ(n, 0x90 + i * 4));
    ((M0)0x00405D90)(OBJ(n, 0x88));
    ((M0)0x00405D90)(OBJ(n, 0x8C));
}

void niveau_install(void (*hook)(uint32_t, void *)) {
    hook(0x0041DCB0, (void *)apparition);
    hook(0x0041D8C0, (void *)compter_ennemis);
    hook(0x0041DA00, (void *)apparitions);
    hook(0x0041D670, (void *)niveau_fini);
    hook(0x0041D870, (void *)tous_a_terre);
    hook(0x0041D950, (void *)continuer);
    hook(0x0041C7A0, (void *)placer_depart);
    hook(0x0041C860, (void *)panneaux_depart);
    hook(0x0041C8F0, (void *)niveau_debut);
    hook(0x0041C960, (void *)niveau_image);
    hook(0x0041CAE0, (void *)niveau_fin);
    hook(0x0041CBA0, (void *)bilan_preparer);
    hook(0x0041CD90, (void *)bilan_decompte);
    hook(0x0041CF80, (void *)bilan_scores);
    hook(0x0041D210, (void *)bilan_points);
    hook(0x0041D310, (void *)bilan_sortie);
    hook(0x0041D640, (void *)continuer_sortie);
    hook(0x0041D380, (void *)continuer_preparer);
    hook(0x0041D500, (void *)continuer_choix);
    hook(0x0041D350, (void *)continuer_ecran);
    hook(0x0041A2C0, (void *)boss_debut);
    hook(0x0041A340, (void *)boss_image);
    hook(0x0041A3A0, (void *)boss_fini);
    hook(0x0041A3E0, (void *)boss_redessiner);
    hook(0x0041A400, (void *)boss_objet);
    hook(0x004195A0, (void *)bonus_placer);
    hook(0x00419670, (void *)bonus_debut);
    hook(0x00419BC0, (void *)bonus_fini);
    hook(0x00419C40, (void *)bonus_frapper);
    hook(0x004196B0, (void *)bonus_image);
    hook(0x00419810, (void *)bonus_bilan_preparer);
    hook(0x00419990, (void *)bonus_bilan_temps);
    hook(0x00419AF0, (void *)bonus_bilan_sortie);
    hook(0x004197A0, (void *)bonus_fin);
    hook(0x00419DA0, (void *)bonus_redessiner);
    bp_log("Niveau : 35 fonctions remplacées");
}
