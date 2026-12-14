/* =====================================================================
 *  Écrans hors partie (logo, titre, options...) - réécriture
 * =====================================================================
 *  Scène 0 (classe 0x42FA20) : logo DOKA
 *  Scène 1 (classe 0x42FEB0) : ouverture animée, écran titre, menu, options (touches)
 */
#include "objet_base.h"
static void lancer(void *o, int x, int y) { ((M3)VT(o)[5])(o, (uint32_t)x, (uint32_t)y, 0); }
#include <string.h>
#include <stdio.h>



static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;

#define NOUVELLES(s)  F(uint32_t, ENTREES(s), 0xC)
#define VALIDER       0x10001
#define HAUT          0x400040
#define BAS           0x800080
#define ETAT(s)       F(uint16_t, s, 0x8D0)
#define OBJ(s, off)   F(uint8_t *, s, off)

#define ACTIF_O(o) F(int, o, 0x2C)
static uint32_t tirage(void) { uint32_t r = (uint32_t)hasard(); return r + bp_temps(); }
static int echec(int code, int n) { erreur(code, n, (const char *)0x004533F8); return 0; }
static int minuteur_fini(uint8_t *s) { int t = F(int, s, 0x18); return t == 0 || t < 0; }
static int fondu_fini(uint8_t *s) { return !s[0x849] && !s[0x848]; }
static void fondu_sortie(uint8_t *s) { jeu_fondu_sortie(s, 1, 0x20); }
static void fondu_entree(uint8_t *s) { ((M2)0x004024B0)(s, 1, 0x20); }
static void son(void *sons, int n) { ((M2)VT(sons)[1])(sons, (uint32_t)n, 0x140); }
#define DETRUIRE(off) do { void *o_ = F(void *, s, off); if (o_) { detruire(o_); F(void *, s, off) = NULL; } } while (0)

static void *sprite_anime(uint8_t *s, void *img, uint32_t table) {
    void *o = nouveau(0x6C);
    if (o) jeu_anime_construire(o, s, img, table, 0);
    return o;
}
static void *images(uint8_t *s, int jeu) {                        /* jeu d'images (0x418A70) */
    void *o = nouveau(0x408);
    if (o) ((void (THISCALL *)(void *, int, void *, int))0x00418A70)(o, jeu, F(void *, s, 8), 0);
    return o;
}
static void *bruitages(int jeu) {                                 /* jeu de sons (0x417C50) */
    void *o = nouveau(0x504);
    if (o) ((M1)0x00417C50)(o, (uint32_t)jeu);
    return o;
}
/* place un objet (et son corps physique) sans l'activer */
static void placer_x(uint8_t *o, int x) {
    uint8_t *c = F(uint8_t *, o, 0x28);
    if (c) { F(double, c, 0x10) = (double)x; F(int, F(uint8_t *, c, 8), 0x14) = x; }
    else F(int, o, 0x14) = x;
}
static void afficher(void *o, int x, int y) { jeu_objet_afficher(o, (uint32_t)x, (uint32_t)y); }
static void placer_y(uint8_t *o, int y) {
    uint8_t *c = F(uint8_t *, o, 0x28);
    if (c) { F(double, c, 0x18) = (double)y; F(int, F(uint8_t *, c, 8), 0x18) = y; }
    else F(int, o, 0x18) = y;
}

/* =====================================================================
 *  Scène 0 : logo
 *  0x8D4 entrées   0x8D8 état de la partie   0x8DC images   0x8E0 sons   0x8E4 logo
 *  0x8E8 avancée dans le code secret
 * ===================================================================== */

/* 0x413AF0 : objets */
static int __fastcall logo_creer(uint8_t *s) {
    void *o = nouveau(0x14);
    if (o) ((M0)0x004133A0)(o);
    if (!(F(void *, s, 0x8D4) = o)) return echec(0x1F41, 1);
    if (!(F(void *, s, 0x8DC) = images(s, 0))) return echec(0x1F41, 2);
    if (!(F(void *, s, 0x8E0) = bruitages(0))) return echec(0x1F41, 3);
    if (!(F(void *, s, 0x8E4) = sprite_anime(s, F(void *, OBJ(s, 0x8DC), 0x48), 0x00433118))) return echec(0x1F41, 4);
    return 1;
}

/* 0x413960 : constructeur */
static uint8_t *THISCALL logo_construire(uint8_t *s, uint8_t *partie) {
    jeu_scene_construire(s, 0x00454870);
    F(uint8_t *, s, 0x8D8) = partie;
    F(int, s, 0x8E8) = 0;
    VT(s) = (void **)0x0042FA20;
    if (!logo_creer(s)) { F(int, s, 0xC) = 0; return s; }
    lancer(OBJ(s, 0x8E4), 0x140, 0xF0);
    F(int, s, 0x18) = 300;                                       /* 5 secondes */
    ETAT(s) = 1;
    fondu_entree(s);
    return s;
}

/* 0x413A40 : destructeur */
static void __fastcall logo_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FA20;
    DETRUIRE(0x8E4);
    DETRUIRE(0x8E0);
    DETRUIRE(0x8DC);
    DETRUIRE(0x8D4);
    jeu_scene_detruire(s);
}
static uint8_t *THISCALL logo_supprimer(uint8_t *s, uint32_t f) {   /* 0x413A20 */
    logo_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x413CF0 : pendant le logo : un code secret de 5 touches donne des crédits infinis */
static void __fastcall logo_attendre(uint8_t *s) {
    if (minuteur_fini(s)) {
        fondu_sortie(s);
        ETAT(s) = 2;
        return;
    }
    uint8_t *p = F(uint8_t *, s, 0x8D8);
    if (F(uint32_t, p, 0x218) & 0x10000000) return;               /* déjà obtenu */
    int k = F(int, s, 0x8E8);
    if (k == 5) {
        F(uint16_t, p, 0x214) = 4;
        F(int, p, 0x218) = -1;                                    /* crédits infinis */
        son(OBJ(s, 0x8E0), 0);
    } else if (k < 5 && (F(uint32_t, OBJ(s, 0x8D4), 0xC) & ((const uint32_t *)0x00457AD8)[k]))
        F(int, s, 0x8E8) = k + 1;
}

/* 0x413CD0 : une image */
static void __fastcall logo_tourner(uint8_t *s) {
    switch (ETAT(s)) {
    case 1: logo_attendre(s); break;
    case 2: ((M0)0x00413D80)(s); break;                           /* fin du fondu : scène finie */
    }
}

/* =====================================================================
 *  Scène 1 : ouverture, titre, menu et options
 *  0x8D4 / 0x914 entrées   0x8D8 étape   0x8DA choix du menu (0 1J, 1 2J, 2 options, 0xFF démo)
 *  0x8DC / 0x8E0 compteurs de l'ouverture   0x8E4 état de la partie (réglages)
 *  0x8E8 titre   0x8F0 / 0x8F4 / 0x8F8 menu   0x8FC curseur   0x900 curseur des touches
 *  0x904 ouverture animée   0x908 fond des options   0x90C images   0x910 sons
 *  0x918.. touches affichées [2 joueurs x 8]   0x958 joueur (options)   0x959 ligne (options)
 * ===================================================================== */
#define TITRE_ETAPE(s)     F(uint8_t, s, 0x8D8)   /* étape de l'écran titre */
#define TITRE_OPT_JOUEUR(s) F(uint8_t, s, 0x958)   /* joueur choisi dans les options */
#define TITRE_OPT_LIGNE(s) F(uint8_t, s, 0x959)   /* ligne choisie dans les options */
#define REGLAGES(s) OBJ(s, 0x8E4)
#define SONS(s)     OBJ(s, 0x910)
#define OUVERTURE(s) OBJ(s, 0x904)
#define Y_MENU      ((const int *)0x0045B830)                    /* [choix] */
#define POS_LIGNE   ((const int *)0x0045B8C0)                    /* [ligne] x, y */

/* 0x421D80 : objets */
static int __fastcall titre_creer(uint8_t *s) {
    void *o = nouveau(0x18);
    if (o) ((M0)0x00413470)(o);
    F(void *, s, 0x914) = o;
    if (!o) return echec(0x1F42, 1);
    F(void *, s, 0x8D4) = o;
    static const struct { int off, img; uint32_t table; } spr[6] = {
        { 0x8E8, 0xB4, 0x00433300 }, { 0x8F0, 0xDC, 0x004331E8 }, { 0x8F4, 0xD8, 0x00437C50 },
        { 0x8F8, 0x144, 0x00437CB8 }, { 0x8FC, 0x88, 0x004361B0 }, { 0x900, 0x98, 0x00437FF0 } };
    for (int i = 0; i < 6; i++)
        if (!(F(void *, s, spr[i].off) = sprite_anime(s, F(void *, OBJ(s, 0x90C), spr[i].img), spr[i].table)))
            return echec(0x1F42, i + 2);
    o = nouveau(0xD8);
    if (o) ((void (THISCALL *)(void *, void *, void *))0x004144A0)(o, s, F(void *, OBJ(s, 0x90C), 0x120));
    if (!(F(void *, s, 0x904) = o)) return echec(0x1F42, 8);
    o = nouveau(0x4C);
    interface_langue_appliquer();                                 /* NOUVEAU : textes de l'écran dans la langue choisie */
    if (o) jeu_decor_construire(o, s, F(void *, OBJ(s, 0x90C), 0x5C), 0x00453228);
    if (!(F(void *, s, 0x908) = o)) return echec(0x1F48, 9);
    ((M1)VT(o)[1])(o, 4);
    for (int i = 0; i < 16; i++)
        if (!(F(void *, s, 0x918 + i * 4) = sprite_anime(s, F(void *, OBJ(s, 0x90C), 0x5C), 0x0043EBB8)))
            return echec(0x1F42, 10);
    return 1;
}

/* 0x421A80 : constructeur */
static uint8_t *THISCALL titre_construire(uint8_t *s, uint8_t *partie) {
    jeu_scene_construire(s, 0x00454870);
    F(uint8_t *, s, 0x8E4) = partie;
    TITRE_ETAPE(s) = 1;
    F(uint16_t, s, 0x8DA) = 0;
    F(int, s, 0x8DC) = 0;
    F(int, s, 0x8E0) = 4;
    F(void *, s, 0x914) = NULL;
    TITRE_OPT_JOUEUR(s) = TITRE_OPT_LIGNE(s) = 0;
    VT(s) = (void **)0x0042FEB0;
    memset(s + 0x8E8, 0, 9 * 4);
    memset(s + 0x918, 0, 16 * 4);
    F(void *, s, 0x90C) = images(s, 1);
    F(void *, s, 0x910) = bruitages(1);
    titre_creer(s);
    F(int, s, 0x18) = 0x5A;
    jeu_musique_fermer();
    ((void (*)(const char *))0x00406E30)((const char *)0x0045B938);   /* musique de l'ouverture */
    return s;
}

/* 0x421C00 : destructeur */
static void __fastcall titre_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FEB0;
    jeu_musique_fermer();
    for (int i = 0; i < 16; i++) DETRUIRE(0x918 + i * 4);
    DETRUIRE(0x908); DETRUIRE(0x904); DETRUIRE(0x900); DETRUIRE(0x8FC);
    DETRUIRE(0x8F8); DETRUIRE(0x8F4); DETRUIRE(0x8F0); DETRUIRE(0x8E8);
    DETRUIRE(0x910); DETRUIRE(0x90C); DETRUIRE(0x8D4);           /* (0x914 est le même objet que 0x8D4) */
    jeu_scene_detruire(s);
}
static uint8_t *THISCALL titre_supprimer(uint8_t *s, uint32_t f) {   /* 0x421BE0 */
    titre_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* CHANGEMENT (édition DX) : thème « joueur vert » des menus abandonné et retiré. */

/* --- ouverture animée (états 0x10 / 0x11) --- */
static void ouverture_scene(uint8_t *s, uint16_t n) { ((M1)0x00414670)(OUVERTURE(s), n); }

/* 0x4223B0 : étape 1 */
static void __fastcall ouv_lancer(uint8_t *s) {
    lancer(OUVERTURE(s), 0, 0);
    ouverture_scene(s, F(uint16_t, s, 0x8DC));
    TITRE_ETAPE(s)++;
}
/* 0x422530 : étapes 2 et 7 : attendre que l'image soit en place */
static void __fastcall ouv_attendre_place(uint8_t *s) {
    if (OUVERTURE(s)[0x65]) { F(int, s, 0x18) = 0x5A; TITRE_ETAPE(s)++; }
}
/* 0x4223F0 : étape 3 */
static void __fastcall ouv_suivante(uint8_t *s) {
    if (!minuteur_fini(s)) return;
    ((M0)0x004146D0)(OUVERTURE(s));
    TITRE_ETAPE(s)++;
}
/* 0x422420 : étape 4 */
static void __fastcall ouv_enchainer(uint8_t *s) {
    if (!OUVERTURE(s)[0x66]) return;
    if (++F(int, s, 0x8DC) == 2) { F(int, s, 0x18) = 0x14; TITRE_ETAPE(s)++; }
    else TITRE_ETAPE(s) = 2;
    ouverture_scene(s, F(uint16_t, s, 0x8DC));
}
/* 0x422480 : étape 5 */
static void __fastcall ouv_suivante2(uint8_t *s) {
    if (OUVERTURE(s)[0x65] && minuteur_fini(s)) {
        ((M0)0x004146D0)(OUVERTURE(s));
        TITRE_ETAPE(s)++;
    }
}
/* 0x4224B0 : étape 6 : boucle de 3 images, 4 fois */
static void __fastcall ouv_boucle(uint8_t *s) {
    if (!OUVERTURE(s)[0x66]) return;
    if (--F(int, s, 0x8E0) == 0) {
        F(int, s, 0x8DC) = 0;
        TITRE_ETAPE(s) = 7;
    } else {
        if (++F(int, s, 0x8DC) == 3) F(int, s, 0x8DC) = 0;
        TITRE_ETAPE(s) = 5;
        F(int, s, 0x18) = 0x14;
    }
    ouverture_scene(s, F(uint16_t, s, 0x8DC));
}
static int s_ligne_retour = -1;     /* NOUVEAU : ligne du menu où revenir (VERSUS, CLASSEMENT choisis) */
static int s_page_suivante, s_ligne_suivante;                  /* page du menu à rouvrir (OPTIONS) */
void ecrans_menu_rouvrir(int page, int ligne) { s_page_suivante = page; s_ligne_suivante = ligne; }

/* 0x422560 : étape 8 : le menu apparaît.
   NOUVEAU : les lignes du menu (1 PLAYER / 2 PLAYERS / ONLINE / OPTIONS) sont écrites par
   interface.c avec l'alphabet du jeu ; les images d'origine (0x8F4 « 1P / 2P CHALLENGE »,
   0x8F8 « OPTION ») ne sont plus affichées. */
static void __fastcall ouv_menu(uint8_t *s) {
    if (!minuteur_fini(s)) return;
    lancer(OBJ(s, 0x8E8), 0x140, 0x8C);
    lancer(OBJ(s, 0x8F0), interface_x_copyright(), 0x1C0);   /* CHANGEMENT : centré sous les choix */
    if (s_page_suivante) {                                       /* retour de l'écran des touches, de DISPLAY */
        interface_page_choisir(s_page_suivante);
        F(uint16_t, s, 0x8DA) = (uint16_t)s_ligne_suivante;
        s_page_suivante = 0;
    } else {
        interface_page_choisir(0);
        if (s_ligne_retour >= 0) F(uint16_t, s, 0x8DA) = (uint16_t)s_ligne_retour;   /* NOUVEAU */
    }
    s_ligne_retour = -1;
    if (F(uint16_t, s, 0x8DA) >= 6) F(uint16_t, s, 0x8DA) = 0;
    lancer(OBJ(s, 0x8FC), 0xD0, interface_y_ligne(F(uint16_t, s, 0x8DA)));
    F(int, s, 0x18) = 0x708;                                     /* 30 secondes avant la démo */
    ETAT(s) = 0x12;
}

/* 0x422300 : ouverture (état 0x10) ; Entrée la passe */
static void __fastcall titre_ouverture(uint8_t *s) {
    if (TITRE_ETAPE(s) != 8 && ((NOUVELLES(s) & VALIDER) | bp_touche_passer())) {   /* NOUVEAU : aussi Échap, Espace */
        fondu_sortie(s);
        ETAT(s) = 0x11;
    }
    switch ((int8_t)TITRE_ETAPE(s)) {
    case 1: ouv_lancer(s); break;
    case 2: case 7: ouv_attendre_place(s); break;
    case 3: ouv_suivante(s); break;
    case 4: ouv_enchainer(s); break;
    case 5: ouv_suivante2(s); break;
    case 6: ouv_boucle(s); break;
    case 8: ouv_menu(s); break;
    }
}

/* 0x422610 : ouverture passée (état 0x11) : directement à la fin */
static void __fastcall titre_passer(uint8_t *s) {
    if (!fondu_fini(s)) return;
    ((M1)0x004146A0)(OUVERTURE(s), 0);
    ETAT(s) = 0x10;
    TITRE_ETAPE(s) = 8;
    F(int, s, 0x18) = 0x2D;
    fondu_entree(s);
}

/* 0x422C60 : mode de jeu choisi (0x8DA : 0 aventure à 1 joueur, 1 aventure à 2 joueurs,
   2 NOUVEAU : versus, options 0x202 : le mode « spécial » du jeu d'origine, jamais proposé) */
static void __fastcall titre_mode(uint8_t *s) {
    switch (F(uint16_t, s, 0x8DA)) {
    case 0: F(uint16_t, REGLAGES(s), 8) = 0x101; break;            /* 1 joueur */
    case 1: F(uint16_t, REGLAGES(s), 8) = 0x102; break;            /* 2 joueurs */
    case 2: F(uint16_t, REGLAGES(s), 8) = 0x202; break;            /* versus (sans scores ni classement) */
    }
}
static void lancer_partie(uint8_t *s, int mode) {
    if (mode == 2) s_ligne_retour = 1;                           /* après un versus : sur VERSUS */
    F(uint16_t, s, 0x8DA) = (uint16_t)mode;
    titre_mode(s);
    ETAT(s) = 2;
    fondu_sortie(s);
}

/* déplacement du curseur dans un menu de n lignes (choix en 0x8DA) */
static void menu_curseur(uint8_t *s, uint32_t t, int n) {
    int c = F(uint16_t, s, 0x8DA);                               /* NOUVEAU : le menu boucle */
    if (t & HAUT) { F(int, s, 0x18) = 0x708; if (n < 2) return; c = c == 0 ? n - 1 : c - 1; }
    else if (t & BAS) { F(int, s, 0x18) = 0x708; if (n < 2) return; c = c >= n - 1 ? 0 : c + 1; }
    else return;
    son(SONS(s), 1);
    F(uint16_t, s, 0x8DA) = (uint16_t)c;
    placer_y(OBJ(s, 0x8FC), interface_y_ligne(c));
}
static void menu_aller(uint8_t *s, int page, int choix) {   /* autre page du menu, curseur sur « choix » */
    interface_page_choisir(page);
    F(uint16_t, s, 0x8DA) = (uint16_t)choix;
    placer_y(OBJ(s, 0x8FC), interface_y_ligne(page == 2 ? 1 : choix));
    F(int, s, 0x18) = 0x708;
}
/* L'écran titre lit ses commandes avec la classe « options » (Entrée, haut, bas seulement) :
   Retour arrière (Rond / B sur la manette), gauche et droite sont lus dans l'état du clavier
   tenu par le jeu (le même que celui du rejeu et du jeu en ligne). Bits comme NOUVELLES. */
#define RETOUR 0x20002
#define GAUCHE 0x100010
#define DROITE 0x200020
static uint32_t titre_touches_en_plus(void) {
    static const uint32_t dik[3] = { 0x0E, 0xCB, 0xCD }, bit[3] = { RETOUR, GAUCHE, DROITE };
    static uint8_t avant[3];
    uint32_t t = 0;
    for (int i = 0; i < 3; i++) {
        uint8_t k = ((uint8_t (*)(uint32_t))0x00406BA0)(dik[i]) ? 1 : 0;
        if (k && !avant[i]) t |= bit[i];
        avant[i] = k;
    }
    return t;
}

/* 0x422660 : menu (état 0x12).
   NOUVEAU : 1 PLAYER / 2 PLAYERS / ONLINE / OPTIONS (en ligne : 2 PLAYERS / LEAVE ONLINE) */
static void vers_classement(uint8_t *s);
static int s_touches_direct;   /* écran des touches ouvert depuis OPTIONS sans fondu */
static void __fastcall titre_menu(uint8_t *s) {
    const char *l[6]; int n = interface_lignes(l);
    int page = interface_page();
    if (page == 0 && minuteur_fini(s)) {                         /* rien touché : démonstration */
        F(uint16_t, s, 0x8DA) = 0xFF;
        fondu_sortie(s);
        ETAT(s) = 2;
        return;
    }
    uint32_t t = NOUVELLES(s) | titre_touches_en_plus();
    int c = F(uint16_t, s, 0x8DA);
    if (page == 2) {                                             /* adresse de l'hôte */
        if ((t & VALIDER) || interface_local_maj()) {             /* NOUVEAU : partie de la maison : seule au bout de 3 s */
            if (!interface_adresse()[0]) return;
            son(SONS(s), 0);
            ETAT(s) = 0x16; F(uint16_t, s, 0x8DA) = 2;          /* 2 = rejoindre */
            fondu_sortie(s);
        } else if (t & (RETOUR | GAUCHE)) {                    /* effacer ; vide : retour */
            son(SONS(s), 1);
            if (interface_adresse()[0] && !interface_local_trouve()) interface_adresse_effacer(); else menu_aller(s, 1, 1);
        } else if (t & (HAUT | BAS | DROITE)) {
            interface_adresse_manette((t & HAUT) != 0, (t & BAS) != 0, (t & DROITE) != 0);
        }
        return;
    }
    if (page == 9) {                                             /* NOUVEAU : AVENTURE : 1 JOUEUR / 2 JOUEURS */
        if (t & VALIDER) { son(SONS(s), 0); lancer_partie(s, c); }
        else if (t & RETOUR) { son(SONS(s), 1); menu_aller(s, 0, 0); }
        else menu_curseur(s, t, n);
        return;
    }
    if (page == 3) {                                             /* OPTIONS : CONTROLS / CONTROLLER / DISPLAY / SOUND */
        if (t & VALIDER) {
            son(SONS(s), 0);
            if (c == 0) {                                        /* écran des touches d'origine */
                /* CHANGEMENT : sans fondu au noir, comme les autres pages du menu */
                TITRE_ETAPE(s) = 1;
                ETAT(s) = 0x13;
                s_touches_direct = 1;
            } else menu_aller(s, 3 + c, 0);
        } else if (t & RETOUR) { son(SONS(s), 1); menu_aller(s, 0, 4); }
        else menu_curseur(s, t, n);
        return;
    }
    if (page >= 4) {                                             /* CONTROLLER / DISPLAY / SOUND */
        if (t & (VALIDER | GAUCHE | DROITE)) {
            interface_option_changer(c, (t & GAUCHE) ? -1 : (t & DROITE) ? 1 : 0);
            if (page == 6 && c == 0) ressources_volume_force(g_cfg.music);   /* son d'essai au volume de la musique */
            son(SONS(s), 1);
            ressources_volume_force(-1);
            if (page == 5 && interface_affichage_change()) {      /* plein écran / fenêtre : tout de suite (relance invisible) */
                config_enregistrer();
                ETAT(s) = 0x16; F(uint16_t, s, 0x8DA) = 4;
                fondu_sortie(s);
            }
        } else if (t & RETOUR) {
            son(SONS(s), 1);
            config_enregistrer();
            menu_aller(s, 3, page - 3);
        } else menu_curseur(s, t, n);
        return;
    }
    if (page == 1) {                                             /* ONLINE : HOST GAME / JOIN GAME */
        if (t & VALIDER) {
            son(SONS(s), 0);
            if (c == 0) { ETAT(s) = 0x16; F(uint16_t, s, 0x8DA) = 1; fondu_sortie(s); }   /* 1 = héberger */
            else menu_aller(s, 2, 0);
        } else if (t & RETOUR) { son(SONS(s), 1); menu_aller(s, 0, 2); }
        else menu_curseur(s, t, n);
        return;
    }
    if (t & VALIDER) {
        son(SONS(s), 0);
        if (bp_en_ligne_actif()) {                               /* en ligne : AVENTURE / VERSUS / CLASSEMENT / QUITTER */
            if (c == 0) lancer_partie(s, 1);                     /* aventure à 2 */
            else if (c == 1) lancer_partie(s, 2);                /* versus */
            else if (c == 2) vers_classement(s);
            else { ETAT(s) = 0x16; F(uint16_t, s, 0x8DA) = 3; fondu_sortie(s); }      /* 3 = quitter le jeu en ligne */
            return;
        }
        if (c == 5) { ETAT(s) = 0x16; F(uint16_t, s, 0x8DA) = 5; fondu_sortie(s); return; }   /* EXIT GAME */
        if (c == 4) menu_aller(s, 3, 0);                         /* OPTIONS */
        else if (c == 3) vers_classement(s);                     /* NOUVEAU : LEADERBOARD */
        else if (c == 2) menu_aller(s, 1, 0);                    /* ONLINE */
        else if (c == 1) lancer_partie(s, 2);                    /* NOUVEAU : VERSUS (toujours à 2) */
        else menu_aller(s, 9, 0);                                /* NOUVEAU : AVENTURE -> 1 ou 2 joueurs */
    } else menu_curseur(s, t, n);
}

/* NOUVEAU : menu LEADERBOARD : l'écran du classement, sans nouveau score ; ensuite retour
   direct au menu. Tableau 2 joueurs d'abord en ligne. */
static void vers_classement(uint8_t *s) {
    s_ligne_retour = bp_en_ligne_actif() ? 2 : 3;                /* au retour : sur CLASSEMENT */
    ((void (__fastcall *)(void *))0x00412C30)(REGLAGES(s));      /* aucun joueur : rien à inscrire */
    F(uint16_t, REGLAGES(s), 8) = bp_en_ligne_actif() ? 0x102 : 0x101;
    F(uint16_t, s, 0x8DA) = 0xFE;
    interface_titre_direct(1);
    ETAT(s) = 2;
    fondu_sortie(s);
}

/* NOUVEAU (état 0x16) : fondu au noir, puis passage au jeu en ligne (ou retour hors ligne)
   par une relance invisible du jeu (interface.c) */
static void __fastcall titre_vers_en_ligne(uint8_t *s) {
    if (!fondu_fini(s)) return;
    int quoi = F(uint16_t, s, 0x8DA);
    char a[120];
    if (quoi == 5) {                                             /* EXIT GAME : fermeture après le fondu */
        PostMessageA(*(HWND *)0x0045E5CC, WM_CLOSE, 0, 0);
        ETAT(s) = 0x17;
        return;
    }
    if (quoi == 1) snprintf(a, sizeof a, "/enligne heberger");
    else if (quoi == 2) snprintf(a, sizeof a, "/enligne rejoindre %s", interface_adresse());
    else if (quoi == 4) snprintf(a, sizeof a, "/titre /display");    /* nouveaux réglages d'affichage */
    else { bp_en_ligne_depart_volontaire(); snprintf(a, sizeof a, "/titre"); }
    interface_relancer(a);
    ETAT(s) = 0x17;
}

/* --- options : choix des touches --- */
/* 0x422B30 : affiche les touches des 2 joueurs */
static void __fastcall options_afficher(uint8_t *s) {
    const int *pos = (const int *)0x0045B840;
    for (int i = 0; i < 16; i++) {
        uint8_t *o = OBJ(s, 0x918 + i * 4);
        lancer(o, pos[i * 2], pos[i * 2 + 1]);
        uint16_t k = F(uint16_t, REGLAGES(s), 0x21C + i * 2);
        F(uint16_t, OBJ(s, 0x918 + i * 4), 0x66) = k;
        anim(OBJ(s, 0x918 + i * 4), k);
    }
}
/* 0x422BA0 : touches par défaut */
static void __fastcall options_defaut(uint8_t *s) {
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 8; i++) {
            uint16_t k = (uint16_t)((M2i)0x00412CD0)(REGLAGES(s), (uint32_t)j, (uint32_t)i);
            F(uint16_t, OBJ(s, 0x918 + (j * 8 + i) * 4), 0x66) = k;
            anim(OBJ(s, 0x918 + (j * 8 + i) * 4), k);
            k = (uint16_t)((M2i)0x00412CD0)(REGLAGES(s), (uint32_t)j, (uint32_t)i);
            ((M3)0x00412CF0)(REGLAGES(s), (uint32_t)j, (uint32_t)i, k);
        }
}
/* 0x422AC0 : la touche appuyée devient celle du joueur j pour l'action i */
static void THISCALL options_changer(uint8_t *s, int j, int i, uint32_t touche) {
    uint16_t k = (uint16_t)touche;
    if (k >= 0x32) return;                                       /* aucune touche */
    uint8_t *o = OBJ(s, 0x918 + (i + j * 8) * 4);
    if (F(uint16_t, o, 0x66) == k) return;
    son(SONS(s), 1);
    ((M3)0x00412CF0)(REGLAGES(s), (uint32_t)j, (uint32_t)i, k);
    F(uint16_t, o, 0x66) = k;
    anim(o, k);
}
/* position du curseur (visage) devant la ligne l ; CHANGEMENT : PAR DEFAUT (8) et RETOUR (9)
   sont sur la même ligne (y 408), à gauche et à droite (voir interface.c) */
static int pos_ligne_x(int l) {
    if (l < 8) return POS_LIGNE[l * 2];
    return interface_touches_col(l - 8) * 16 - 24 - (l == 9 ? interface_largeur_retour() : 0);   /* RETOUR : devant son icône */
}
static int pos_ligne_y(int l) { return l < 8 ? POS_LIGNE[l * 2 + 1] : 408; }
/* 0x422810 : étape 1 : l'écran des options apparaît */
static void __fastcall options_ouvrir(uint8_t *s) {
    if (!s_touches_direct && !fondu_fini(s)) return;
    desactiver(OBJ(s, 0x8E8)); desactiver(OBJ(s, 0x8F0)); desactiver(OBJ(s, 0x8F4));
    desactiver(OBJ(s, 0x8F8)); desactiver(OBJ(s, 0x8FC));
    TITRE_ETAPE(s) = 2;
    TITRE_OPT_LIGNE(s) = 0;
    TITRE_OPT_JOUEUR(s) = 0;
    jeu_objet_activer(OBJ(s, 0x908));
    int l = (int8_t)TITRE_OPT_LIGNE(s);
    lancer(OBJ(s, 0x8FC), pos_ligne_x(l), pos_ligne_y(l));
    options_afficher(s);
    /* CORRECTION (signalé en jeu : on ne pouvait pas quitter l'écran des touches tout de suite) :
       l'attente d'origine (minuterie 0x20, pendant le fondu d'entrée) bloquait toutes les touches ;
       ouvert sans fondu depuis OPTIONS, l'écran répond tout de suite */
    F(int, s, 0x18) = s_touches_direct ? 0 : 0x20;
    if (!s_touches_direct) fondu_entree(s);
}
/* 0x4228D0 : étape 2 : choix de la ligne (8 actions, défaut, sortie) */
static void __fastcall options_lignes(uint8_t *s) {
    if (!minuteur_fini(s)) return;
    uint32_t t = NOUVELLES(s);
    if (titre_touches_en_plus() & RETOUR) { son(SONS(s), 0); TITRE_ETAPE(s) = 4; if (!s_touches_direct) fondu_sortie(s); return; }   /* NOUVEAU : retour */
    if (t & VALIDER) {
        son(SONS(s), 0);
        int8_t l = (int8_t)TITRE_OPT_LIGNE(s);
        if (l == 9) { TITRE_ETAPE(s) = 4; if (!s_touches_direct) fondu_sortie(s); }   /* sortie */
        else if (l == 8) options_defaut(s);
        else {
            TITRE_OPT_JOUEUR(s) = 0;
            TITRE_ETAPE(s) = 3;
            lancer(OBJ(s, 0x900), *(const int *)0x0045B910, ((const int *)0x0045B918)[l]);
        }
    } else if (t & HAUT) {                                       /* CHANGEMENT : PAR DEFAUT / RETOUR côte à côte */
        int8_t l = (int8_t)TITRE_OPT_LIGNE(s);
        if (l) { TITRE_OPT_LIGNE(s) = l >= 8 ? 7 : l - 1; son(SONS(s), 1); }
    } else if (t & BAS) {
        if ((int8_t)TITRE_OPT_LIGNE(s) < 8) { TITRE_OPT_LIGNE(s)++; son(SONS(s), 1); }
    } else if ((t & GAUCHE) && (int8_t)TITRE_OPT_LIGNE(s) == 9) { TITRE_OPT_LIGNE(s) = 8; son(SONS(s), 1); }
    else if ((t & DROITE) && (int8_t)TITRE_OPT_LIGNE(s) == 8) { TITRE_OPT_LIGNE(s) = 9; son(SONS(s), 1); }
    int l = (int8_t)TITRE_OPT_LIGNE(s);
    uint8_t *c = OBJ(s, 0x8FC);
    placer_x(c, pos_ligne_x(l));
    placer_y(c, pos_ligne_y(l));
}
/* 0x422A20 : étape 3 : on appuie sur la touche voulue (joueur 1 puis joueur 2) */
static void __fastcall options_touche(uint8_t *s) {
    if (NOUVELLES(s) & VALIDER) {
        son(SONS(s), 0);
        if (!TITRE_OPT_JOUEUR(s)) {
            TITRE_OPT_JOUEUR(s) = 1;
            placer_x(OBJ(s, 0x900), *(const int *)0x0045B914);
        } else {
            TITRE_ETAPE(s) = 2;
            desactiver(OBJ(s, 0x900));
        }
        return;
    }
    options_changer(s, (int8_t)TITRE_OPT_JOUEUR(s), (int8_t)TITRE_OPT_LIGNE(s), F(uint16_t, OBJ(s, 0x914), 0x14));
}
/* 0x422C00 : étape 4 : retour au titre */
static void __fastcall options_fermer(uint8_t *s) {
    if (!s_touches_direct && !fondu_fini(s)) return;
    ((M0)0x00401110)(OBJ(s, 0x908));
    desactiver(OBJ(s, 0x8FC));
    for (int i = 0; i < 16; i++) desactiver(OBJ(s, 0x918 + i * 4));
    if (!s_touches_direct) { ETAT(s) = 0x11; return; }
    /* NOUVEAU : retour immédiat sur OPTIONS (pas d'ouverture ni de fondu) */
    s_touches_direct = 0;
    lancer(OBJ(s, 0x8E8), 0x140, 0x8C);
    lancer(OBJ(s, 0x8F0), interface_x_copyright(), 0x1C0);   /* CHANGEMENT : centré sous les choix */
    interface_page_choisir(3);
    F(uint16_t, s, 0x8DA) = 0;
    lancer(OBJ(s, 0x8FC), 0xD0, interface_y_ligne(0));
    F(int, s, 0x18) = 0x708;
    ETAT(s) = 0x12;
}
/* 0x4227D0 : options (état 0x13) */
static void __fastcall titre_options(uint8_t *s) {
    switch ((int8_t)TITRE_ETAPE(s)) {
    case 1: options_ouvrir(s); break;
    case 2: options_lignes(s); break;
    case 3: options_touche(s); break;
    case 4: options_fermer(s); break;
    }
}

/* 0x4222E0 : attente du début (état 0).
   NOUVEAU : au retour du jeu en ligne, menu directement (comme si l'ouverture était passée) */
static void __fastcall titre_debut(uint8_t *s) {
    if (interface_titre_direct_prendre()) {   /* fond (têtes) en place, menu en fondu depuis le noir */
        ouv_lancer(s);
        ((M1)0x004146A0)(OUVERTURE(s), 0);   /* image finale de l'ouverture (sans les traits) */
        ETAT(s) = 0x10;
        TITRE_ETAPE(s) = 8;
        F(int, s, 0x18) = 0x2D;
        fondu_entree(s);
        return;
    }
    if (minuteur_fini(s)) ETAT(s) = 0x10;
}

/* 0x422C90 : sortie (état 2) : 10 crédits (sauf crédits infinis) */
static void __fastcall titre_sortie(uint8_t *s) {
    if (!fondu_fini(s)) return;
    uint8_t *p = REGLAGES(s);
    F(int, p, 0x218) = (F(uint32_t, p, 0x218) & 0x10000000) ? -1 : 10;
    F(int, s, 0x10) = 1;
}

/* 0x422270 : une image */
static void __fastcall titre_tourner(uint8_t *s) {
    switch (ETAT(s)) {
    case 0:    titre_debut(s); break;
    case 2:    titre_sortie(s); break;
    case 0x10: titre_ouverture(s); break;
    case 0x11: titre_passer(s); break;
    case 0x12: titre_menu(s); break;
    case 0x13: titre_options(s); break;
    case 0x16: titre_vers_en_ligne(s); break;
    case 0x17: break;                                            /* écran noir : le nouveau jeu prend la main */
    }
}

/* 0x422CD0 : scène suivante : 2 = démonstration, 3 = partie */
static int __fastcall titre_suite(uint8_t *s) { uint16_t c = F(uint16_t, s, 0x8DA); return c == 0xFE ? 4 : c != 0xFF ? 3 : 2; }   /* NOUVEAU : 4 = classement */


/* =====================================================================
 *  Scène 3 (classe 0x42FBC0) : choix du personnage, puis du monde de départ
 *  (si des mondes ont été débloqués)
 *  0x8D4 entrées   0x8D8 personnage (0 / 1)   0x8DA monde choisi   0x8DC attente finale
 *  0x8E0 état de la partie   0x8E4 images   0x8E8 sons   0x8EC fond   0x8F0 titre
 *  0x8F4 message   0x8F8 curseur   0x8FC.. mondes verrouillés [3]   0x908.. portraits [2]
 * ===================================================================== */
#define CHOIX_PERSO(s)     F(uint8_t, s, 0x8D8)   /* personnage choisi (0 / 1) */
#define PARTIE_S(s) OBJ(s, 0x8E0)
#define IMG_S(s, off) F(void *, OBJ(s, 0x8E4), off)
#define X_PERSO ((const int *)0x00458240)
#define X_MONDE ((const int *)0x00458248)

/* 0x417F40 : objets */
static int __fastcall choix_creer(uint8_t *s) {
    void *o = nouveau(0x24);
    if (o) jeu_menus_construire(o);
    if (!(F(void *, s, 0x8D4) = o)) return echec(0x1F44, 1);
    if (!(F(void *, s, 0x8E4) = images(s, 3))) return echec(0x1F44, 2);
    if (!(F(void *, s, 0x8E8) = bruitages(3))) return echec(0x1F44, 3);
    o = nouveau(0x4C);
    if (o) jeu_decor_construire(o, s, IMG_S(s, 0xEC), 0x00453250);
    if (!(F(void *, s, 0x8EC) = o)) return echec(0x1F44, 4);
    if (!(F(void *, s, 0x8F0) = sprite_anime(s, IMG_S(s, 0xBC), 0x00438080))) return echec(0x1F44, 5);
    if (!(F(void *, s, 0x8F4) = sprite_anime(s, IMG_S(s, 0xC8), 0x00438268))) return echec(0x1F44, 6);
    if (!(F(void *, s, 0x8F8) = sprite_anime(s, IMG_S(s, 0x110), 0x00438350))) return echec(0x1F44, 7);
    for (int i = 0; i < 3; i++)
        if (!(F(void *, s, 0x8FC + i * 4) = sprite_anime(s, IMG_S(s, 0x114), 0x004383B8))) return echec(0x1F44, 8);
    for (int i = 0; i < 2; i++)
        if (!(F(void *, s, 0x908 + i * 4) = sprite_anime(s, IMG_S(s, 0x124), 0x00438448))) return echec(0x1F44, 9);
    return 1;
}

/* 0x418390 : mise en place */
static void __fastcall choix_preparer(uint8_t *s) {
    jeu_objet_activer(OBJ(s, 0x8EC));
    lancer(OBJ(s, 0x8F0), 0x140, 0x40);
    for (int i = 0; i < 2; i++) {
        lancer(OBJ(s, 0x908 + i * 4), ((const int *)0x00458238)[i], 0xF0);
        F(uint16_t, OBJ(s, 0x908 + i * 4), 0x66) = (uint16_t)i;
        anim(OBJ(s, 0x908 + i * 4), (uint16_t)i);
    }
    F(int, s, 0x18) = 0x3C;
    fondu_entree(s);
    jeu_musique_fermer();
    ((void (*)(const char *, int))0x00406D00)((const char *)0x0045825C, 1);
}

/* 0x417D10 : constructeur */
static uint8_t *THISCALL choix_construire(uint8_t *s, uint8_t *partie) {
    jeu_scene_construire(s, 0x00454C70);
    CHOIX_PERSO(s) = 0;
    F(uint16_t, s, 0x8DA) = 0;
    F(int, s, 0x8DC) = 0x3C;
    F(uint8_t *, s, 0x8E0) = partie;
    memset(s + 0x8E4, 0, 6 * 4);
    VT(s) = (void **)0x0042FBC0;
    memset(s + 0x8FC, 0, 5 * 4);
    /* NOUVEAU : « A TOI DE JOUER ! » à 1 joueur ; choisi avant le chargement des images (sinon
       la première fois l'image gardait l'ancien texte) */
    ressources_un_joueur(F(uint16_t, partie, 8) == 0x101);
    if (choix_creer(s)) choix_preparer(s);
    else F(int, s, 0xC) = 0;
    return s;
}

/* 0x417E10 : destructeur */
static void __fastcall choix_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FBC0;
    jeu_musique_fermer();
    for (int i = 0; i < 2; i++) DETRUIRE(0x908 + i * 4);
    for (int i = 0; i < 3; i++) DETRUIRE(0x8FC + i * 4);
    DETRUIRE(0x8F8); DETRUIRE(0x8F4); DETRUIRE(0x8F0); DETRUIRE(0x8EC);
    DETRUIRE(0x8E8); DETRUIRE(0x8E4); DETRUIRE(0x8D4);
    jeu_scene_detruire(s);
}
static uint8_t *THISCALL choix_supprimer(uint8_t *s, uint32_t f) {   /* 0x417DF0 */
    choix_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x418470 : début : nouvelle partie */
static void __fastcall choix_debut(uint8_t *s) {
    if (!minuteur_fini(s)) return;
    lancer(OBJ(s, 0x8F4), 0x140, 0x1A0);
    lancer(OBJ(s, 0x8F8), X_PERSO[(int8_t)CHOIX_PERSO(s)], 0xF0);
    ((M0)0x00412C30)(PARTIE_S(s));                                /* remise à zéro de la partie */
    uint8_t *p = PARTIE_S(s);
    for (int j = 0; j < (((F(uint16_t, p, 8) & 0x202) != 0) ? 2 : 1); j++) {
        p[0x18 + j * 12] = (uint8_t)j;
        p = PARTIE_S(s);
    }
    F(uint16_t, PARTIE_S(s), 4) = F(uint16_t, s, 0x8DA);
    F(uint16_t, PARTIE_S(s), 6) = 0;
    ETAT(s) = 0x1001;
}

/* 0x418540 : choix du personnage (à 2, le joueur 2 prend l'autre) */
static void __fastcall choix_perso(uint8_t *s) {
    uint32_t t = NOUVELLES(s);
    if (t & VALIDER) {
        uint8_t *p = PARTIE_S(s);
        p[0x18] = CHOIX_PERSO(s);
        p = PARTIE_S(s);
        if (p[8] & 2) p[0x24] = CHOIX_PERSO(s) == 0;
        F(uint16_t, OBJ(s, 0x8F8), 0x66) = 2;
        anim(OBJ(s, 0x8F8), 2);
        son(OBJ(s, 0x8E8), 0);
        if (F(uint16_t, PARTIE_S(s), 0x214) && !(PARTIE_S(s)[9] & 2)) {   /* mondes débloqués : on choisit (pas en versus) */
            ETAT(s) = 0x1002;
            jeu_fondu_sortie(s, 1, 0x40);
        } else {
            ETAT(s) = 2;
            F(uint16_t, OBJ(s, 0x8F4), 0x66) = 2;
            anim(OBJ(s, 0x8F4), 2);
            /* CHANGEMENT (édition DX) : le fondu ne commence plus tout de suite, pour qu'on ait
               le temps de lire « OK! GAME START!! » : il part après la petite attente de choix_sortie
               (1 seconde), comme quand on choisit un monde. Le rejeu (outil de test) garde l'original. */
            if (bp_rejeu_mode()) jeu_fondu_sortie(s, 1, 0x40);
        }
    } else if (t & 0x20002) {                                    /* NOUVEAU : retour au menu titre */
        son(OBJ(s, 0x8E8), 1);
        jeu_fondu_sortie(s, 1, 0x40);
        ETAT(s) = 0x1010;
    } else if ((t & 0x100010) && CHOIX_PERSO(s) == 1) {
        CHOIX_PERSO(s) = 0;
        placer_x(OBJ(s, 0x8F8), X_PERSO[0]);
        son(OBJ(s, 0x8E8), 1);
    } else if ((t & 0x200020) && CHOIX_PERSO(s) == 0) {
        CHOIX_PERSO(s) = 1;
        placer_x(OBJ(s, 0x8F8), X_PERSO[1]);
        son(OBJ(s, 0x8E8), 1);
    }
}

/* 0x4186A0 : passage au choix du monde */
static void __fastcall choix_vers_monde(uint8_t *s) {
    if (!fondu_fini(s)) return;
    desactiver(OBJ(s, 0x8F4));
    for (int i = 0; i < 2; i++) desactiver(OBJ(s, 0x908 + i * 4));
    ((M0)0x00401110)(OBJ(s, 0x8EC));
    DETRUIRE(0x8EC);
    void *o = nouveau(0x4C);
    if (o) jeu_decor_construire(o, s, IMG_S(s, 0xEC), 0x00453278);
    F(void *, s, 0x8EC) = o;
    if (!o) { echec(0x1F44, 10); return; }
    jeu_objet_activer(o);
    F(uint16_t, OBJ(s, 0x8F0), 0x66) = 1;
    anim(OBJ(s, 0x8F0), 1);
    F(uint16_t, OBJ(s, 0x8F8), 0x66) = 1;
    anim(OBJ(s, 0x8F8), 1);
    placer_x(OBJ(s, 0x8F8), X_MONDE[0]);
    F(int, s, 0x18) = 0x3C;
    fondu_entree(s);
    ETAT(s) = 0x1003;
    for (int i = (int)F(uint16_t, PARTIE_S(s), 0x214) - 1; i < 3; i++)   /* mondes encore verrouillés */
        lancer(OBJ(s, 0x8FC + i * 4), ((const int *)0x00458250)[i], 0x100);
}

/* 0x418860 : le message du choix du monde apparaît */
static void __fastcall choix_monde_debut(uint8_t *s) {
    if (!minuteur_fini(s)) return;
    lancer(OBJ(s, 0x8F4), 0x140, 0x1A0);
    F(uint16_t, OBJ(s, 0x8F4), 0x66) = 1;
    anim(OBJ(s, 0x8F4), 1);
    ETAT(s) = 0x1004;
}

/* 0x4188B0 : choix du monde de départ */
static void __fastcall choix_monde(uint8_t *s) {
    uint32_t t = NOUVELLES(s);
    if (t & VALIDER) {
        son(OBJ(s, 0x8E8), 0);
        F(uint16_t, OBJ(s, 0x8F8), 0x66) = 3;
        anim(OBJ(s, 0x8F8), 3);
        F(uint16_t, OBJ(s, 0x8F4), 0x66) = 2;
        anim(OBJ(s, 0x8F4), 2);
        ETAT(s) = 2;
    } else if (t & 0x20002) {                                    /* NOUVEAU : retour au choix du personnage */
        son(OBJ(s, 0x8E8), 1);
        jeu_fondu_sortie(s, 1, 0x40);
        ETAT(s) = 0x1011;
    } else if (t & 0x100010) {
        if (!F(uint16_t, s, 0x8DA)) return;
        F(uint16_t, s, 0x8DA)--;
        placer_x(OBJ(s, 0x8F8), X_MONDE[F(uint16_t, s, 0x8DA)]);
        son(OBJ(s, 0x8E8), 1);
    } else if (t & 0x200020) {
        if (F(uint16_t, s, 0x8DA) >= F(uint16_t, PARTIE_S(s), 0x214)) return;
        F(uint16_t, s, 0x8DA)++;
        placer_x(OBJ(s, 0x8F8), X_MONDE[F(uint16_t, s, 0x8DA)]);
        son(OBJ(s, 0x8E8), 1);
    }
}

/* 0x4189E0 : sortie : petite attente, fondu, puis la partie commence */
static void __fastcall choix_sortie(uint8_t *s) {
    int t = --F(int, s, 0x8DC);
    if (t < 0) {
        if (!fondu_fini(s)) return;
        F(int, PARTIE_S(s), 0x10) = F(int, PARTIE_S(s), 0x14) = 0;
        F(int, s, 0x10) = 1;
    } else if (t == 0) jeu_fondu_sortie(s, 1, 0x40);
}

/* NOUVEAU (état 0x1010) : retour au menu titre (Retour arrière, Rond, B), après le fondu */
static void __fastcall choix_vers_titre(uint8_t *s) {
    if (!fondu_fini(s)) return;
    interface_titre_direct(1);                                   /* le menu, sans l'ouverture animée */
    director_demande_titre_synchro();
    ETAT(s) = 0x1012;                                            /* (attente : le directeur change de scène) */
}
/* NOUVEAU (état 0x1011) : retour du choix du monde au choix du personnage (inverse de 0x4186A0) */
static void __fastcall choix_monde_vers_perso(uint8_t *s) {
    if (!fondu_fini(s)) return;
    desactiver(OBJ(s, 0x8F4));
    for (int i = 0; i < 3; i++) desactiver(OBJ(s, 0x8FC + i * 4));   /* mondes verrouillés */
    ((M0)0x00401110)(OBJ(s, 0x8EC));
    DETRUIRE(0x8EC);
    void *o = nouveau(0x4C);
    if (o) jeu_decor_construire(o, s, IMG_S(s, 0xEC), 0x00453250);   /* fond du choix du personnage */
    F(void *, s, 0x8EC) = o;
    if (!o) { echec(0x1F44, 10); return; }
    jeu_objet_activer(o);
    F(uint16_t, OBJ(s, 0x8F0), 0x66) = 0; anim(OBJ(s, 0x8F0), 0);   /* titre « Player Select » */
    F(uint16_t, OBJ(s, 0x8F8), 0x66) = 0; anim(OBJ(s, 0x8F8), 0);   /* curseur sur le personnage */
    placer_x(OBJ(s, 0x8F8), X_PERSO[(int8_t)CHOIX_PERSO(s)]);
    for (int i = 0; i < 2; i++) {                                    /* portraits */
        lancer(OBJ(s, 0x908 + i * 4), ((const int *)0x00458238)[i], 0xF0);
        F(uint16_t, OBJ(s, 0x908 + i * 4), 0x66) = (uint16_t)i;
        anim(OBJ(s, 0x908 + i * 4), (uint16_t)i);
    }
    lancer(OBJ(s, 0x8F4), 0x140, 0x1A0);                             /* message « select please » */
    F(uint16_t, OBJ(s, 0x8F4), 0x66) = 0; anim(OBJ(s, 0x8F4), 0);
    F(uint16_t, s, 0x8DA) = 0;
    fondu_entree(s);
    ETAT(s) = 0x1001;
}

/* 0x418420 : une image */
static void __fastcall choix_tourner(uint8_t *s) {
    switch (ETAT(s)) {
    case 0:      choix_debut(s); break;
    case 0x1001: choix_perso(s); break;
    case 2:      choix_sortie(s); break;
    case 0x1002: choix_vers_monde(s); break;
    case 0x1003: choix_monde_debut(s); break;
    case 0x1004: choix_monde(s); break;
    case 0x1010: choix_vers_titre(s); break;
    case 0x1011: choix_monde_vers_perso(s); break;
    }
}

/* 0x418A30 : scène suivante : celle du monde choisi */
static int __fastcall choix_suite(uint8_t *s) {
    if (PARTIE_S(s)[9] & 2) F(uint16_t, s, 0x8DA) = 0;         /* NOUVEAU : le versus commence sur la carte 1 */
    F(uint16_t, PARTIE_S(s), 4) = F(uint16_t, s, 0x8DA);
    return ((const uint16_t *)0x0045B118)[F(uint16_t, PARTIE_S(s), 4)];
}


/* =====================================================================
 *  Scène 5 (classe 0x42F250) : fin de monde (monde terminé ou partie perdue)
 *  0x8D4 entrées   0x8D8 état de la partie   0x8DC titre   0x8E0 message
 *  0x8E4.. personnages [6]   0x8FC.. bulles [6]   0x914.. confettis [120]
 *  0xAF4 décor   0xAF8 images   0xAFC sons
 * ===================================================================== */
#define PARTIE_F(s) OBJ(s, 0x8D8)
#define IMG_F(s, off) F(void *, OBJ(s, 0xAF8), off)
static int perdu(uint8_t *s) { return F(uint16_t, PARTIE_F(s), 0xA) == 2; }

/* 0x407190 : objets */
static int __fastcall fin_creer(uint8_t *s) {
    if (!(F(void *, s, 0x8DC) = sprite_anime(s, IMG_F(s, 0xC4), 0x004384D8))) return echec(0x1F46, 1);
    if (!(F(void *, s, 0x8E0) = sprite_anime(s, IMG_F(s, 0x94), 0x00439B60))) return echec(0x1F46, 2);
    for (int i = 0; i < 6; i++) {
        void *o = nouveau(0x70);
        if (o) ((void (THISCALL *)(void *, void *, void *, uint32_t, void *, int))0x00403C80)
                   (o, s, IMG_F(s, 0x40), 0x00438788, IMG_F(s, 0x240), 0);
        if (!(F(void *, s, 0x8E4 + i * 4) = o)) return echec(0x1F46, 3);
        if (!(F(void *, s, 0x8FC + i * 4) = sprite_anime(s, IMG_F(s, 0x4C), 0x00437658))) return echec(0x1F46, 4);
    }
    for (int i = 0; i < 0x78; i++) {
        void *o = nouveau(0x68);
        if (o) ((void (THISCALL *)(void *, void *, void *))0x00414880)(o, s, IMG_F(s, 0x118));
        if (!(F(void *, s, 0x914 + i * 4) = o)) return echec(0x1F46, 5);
    }
    unsigned m = F(uint16_t, PARTIE_F(s), 4);
    void *o = nouveau(0x4C);
    if (o) jeu_decor_construire
               (o, s, IMG_F(s, 4 + ((const uint16_t *)0x00456CE8)[m] * 4), ((const uint32_t *)0x004533E0)[m]);
    if (!(F(void *, s, 0xAF4) = o)) return echec(0x1F46, 6);
    return 1;
}

/* 0x4074E0 : mise en place : les personnages (heureux ou non) */
static void __fastcall fin_preparer(uint8_t *s) {
    ((M1)VT(OBJ(s, 0x8DC))[1])(OBJ(s, 0x8DC), 4);
    ((M1)VT(OBJ(s, 0x8E0))[1])(OBJ(s, 0x8E0), 4);
    lancer(OBJ(s, 0x8DC), 0x140, 0x40);
    jeu_objet_activer(OBJ(s, 0xAF4));
    const uint8_t *t;
    if (perdu(s)) {
        F(uint16_t, OBJ(s, 0x8DC), 0x66) = 1;
        anim(OBJ(s, 0x8DC), 1);
        t = (const uint8_t *)0x00456CA0;
    } else t = (const uint8_t *)0x00456C58;
    for (int i = 0; i < 6; i++, t += 12) {                         /* x, y, animation, en l'air, bulle */
        uint8_t *o = OBJ(s, 0x8E4 + i * 4);
        lancer(o, *(const int *)t, *(const int *)(t + 4));
        uint16_t a = *(const uint16_t *)(t + 8);
        F(uint16_t, OBJ(s, 0x8E4 + i * 4), 0x6A) = a;
        anim(OBJ(s, 0x8E4 + i * 4), a);
        if (t[10] == 1) F(int, OBJ(s, 0x8E4 + i * 4), 0x30) = 1;
        if (t[11]) lancer(OBJ(s, 0x8FC + i * 4), *(const int *)t, *(const int *)(t + 4) - 0x20);
    }
    F(int, s, 0x18) = 0x3C;
    fondu_entree(s);
}

/* 0x406F00 : constructeur */
static uint8_t *THISCALL fin_construire(uint8_t *s, uint8_t *partie) {
    jeu_scene_construire(s, ((const uint32_t *)0x00455470)[F(uint16_t, partie, 4)]);
    F(uint8_t *, s, 0x8D8) = partie;
    F(void *, s, 0x8DC) = F(void *, s, 0x8E0) = F(void *, s, 0xAF4) = NULL;
    VT(s) = (void **)0x0042F250;
    memset(s + 0x8E4, 0, 12 * 4);
    memset(s + 0x914, 0, 0x78 * 4);
    void *e = nouveau(0x24);
    if (e) jeu_menus_construire(e);
    F(void *, s, 0x8D4) = e;
    F(void *, s, 0xAF8) = images(s, 5);
    F(void *, s, 0xAFC) = bruitages(5);
    fin_creer(s);
    fin_preparer(s);
    return s;
}

static uint8_t *s_fin_scene;              /* NOUVEAU : écran de fin de monde qui attend une touche */
void *ecrans_fin_attente(void) { return s_fin_scene; }

/* 0x407060 : destructeur */
static void __fastcall fin_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042F250;
    if (s_fin_scene == s) s_fin_scene = NULL;
    jeu_musique_fermer();
    DETRUIRE(0x8DC);
    DETRUIRE(0xAF4);
    for (int i = 0; i < 0x78; i++) DETRUIRE(0x914 + i * 4);
    for (int i = 0; i < 6; i++) { DETRUIRE(0x8E4 + i * 4); DETRUIRE(0x8FC + i * 4); }
    DETRUIRE(0x8E0); DETRUIRE(0xAFC); DETRUIRE(0xAF8); DETRUIRE(0x8D4);
    jeu_scene_detruire(s);
}
static uint8_t *THISCALL fin_supprimer(uint8_t *s, uint32_t f) {   /* 0x407040 */
    fin_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x407620 : début : musique, message (et enregistrement du progrès si le monde est fini) */
static void __fastcall fin_debut(uint8_t *s) {
    if (!minuteur_fini(s)) return;
    jeu_musique_fermer();
    ((void (*)(const char *))0x00406E30)((const char *)0x00456CF4);
    if (!perdu(s)) ((M0)0x00412C80)(PARTIE_F(s));
    /* CHANGEMENT (édition DX) : au lieu de l'image « TOUCHE ENTREE », interface.c écrit
       « [bouton valider]: CONTINUER » au même endroit (320, 312) */
    s_fin_scene = s;
    ETAT(s) = 1;
}

/* 0x407690 : attente d'une touche */
static void __fastcall fin_attendre(uint8_t *s) {
    if (!(NOUVELLES(s) & VALIDER)) return;
    son(OBJ(s, 0xAFC), 0);
    fondu_sortie(s);
    ETAT(s) = 2;
}

/* 0x407700 : pluie de confettis (monde terminé) */
static void __fastcall fin_confettis(uint8_t *s) {
    for (int i = 0; i < 0x78; i++) {
        uint8_t *o = OBJ(s, 0x914 + i * 4);
        if (ACTIF_O(o)) continue;
        uint32_t y = tirage() % 0x120;
        uint32_t x = tirage() % 0x1C0 + 0xC0;
        ((M3)VT(o)[5])(o, x, (uint32_t)-(int)y, 0);
    }
}

/* 0x4075D0 : une image */
static void __fastcall fin_tourner(uint8_t *s) {
    switch (ETAT(s)) {
    case 0: fin_debut(s); break;
    case 1: fin_attendre(s); break;
    case 2: ((M0)0x00413D80)(s); break;
    }
    if (!perdu(s)) fin_confettis(s);
}

/* 0x4076D0 : scène suivante : classement si perdu, fin du jeu si tout est fini, sinon monde suivant */
static int __fastcall fin_suite(uint8_t *s) {
    uint8_t *p = PARTIE_F(s);
    if (F(uint16_t, p, 0xA) == 2) return 4;
    if (F(int, p, 0xC)) return 6;
    return ((const uint16_t *)0x0045B118)[F(uint16_t, p, 4)];
}


/* =====================================================================
 *  Scène 4 (classe 0x42FB78) : classement, avec saisie du nom en cas de record
 *  0x8D4 / 0xA8C entrées   0x8D8 étape (0 / 1 : tableau 1J / 2J ; 2 / 3 : défilement)
 *  0x8DA position dans le nom   0x8DC répétition des touches   0x8E0 / 0x8E4 rangs des joueurs
 *  0x8E8 nouveau record   0x8EC.. tableau [10] (0x18 : personnage, nom, score en 0x14)
 *  0x9DC état de la partie   0x9E0 titre   0x9E4 / 0x9E8 en-têtes 1J / 2J   0x9EC message
 *  0x9F0 / 0x9F4 décors   0x9F8 curseur clignotant   0x9FC curseur   0xA00.. noms [10]
 *  0xA28.. scores [10]   0xA50.. personnages [10]   0xA78.. repères de record [2]
 *  0xA80 fond   0xA84 images   0xA88 sons
 * ===================================================================== */
#define CLASSEMENT_ETAPE(s) F(uint8_t, s, 0x8D8)   /* 0 / 1 : tableau 1J / 2J ; 2 / 3 : défilement */
#define PARTIE_R(s)  OBJ(s, 0x9DC)
#define IMG_R(s, off) F(void *, OBJ(s, 0xA84), off)
#define SONS_R(s)    OBJ(s, 0xA88)
#define LIGNE(s, i)  ((s) + 0x8EC + (i) * 0x18)
#define RANG(s, j)   F(int, s, 0x8E0 + (j) * 4)
/* NOUVEAU : le texte d'aide du bas a été retiré ; le tableau descend de 20 points */
/* CHANGEMENT (édition DX) : pendant une saisie de nom (nouveau record), le tableau
   remonte de 10 points vers « MODE 1 JOUEUR » (les deux lignes d'aide du bas ont plus de place) ;
   la simple consultation (menu, fin de la démo) ne change pas */
#define DESCENTE     (F(int, s, 0x8E8) ? 10 : 20)
#define Y_NOM(i)     (((const int *)0x00457E68)[i] + DESCENTE)
#define Y_SCORE(i)   (((const int *)0x00457E90)[i] + DESCENTE)
#define Y_PERSO(i)   (((const int *)0x00457EB8)[i] + DESCENTE)
#define ANIM_RECORD  ((const uint16_t *)0x00457EE0)               /* [j*2] fixe, [j*2+1] clignotant */
#define TOUCHES_NOM  ((const uint32_t *)0x004579A8)               /* [j*6] valider, effacer, -, -, haut, bas */
#define FIN_NOM      0x25

static void lire_tableau(uint8_t *s, int deux) {
    for (int i = 0; i < 10; i++)
        ((M2)(deux ? 0x00412AD0 : 0x00412AB0))(PARTIE_R(s), (uint32_t)i, (uint32_t)LIGNE(s, i));
}
/* décale un objet horizontalement (dans son corps physique) */
static int decaler_x(uint8_t *o, double d) {
    uint8_t *c = F(uint8_t *, o, 0x28);
    double x = F(double, c, 0x10) + d;
    if (c) { F(double, c, 0x10) = x; F(int, F(uint8_t *, c, 8), 0x14) = (int)x; }
    else F(int, o, 0x14) = (int)x;
    return F(int, o, 0x14);
}

/* 0x416530 : place les scores de la partie dans le classement */
static void __fastcall classement_inserer(uint8_t *s) {
    for (int i = 0; i < 10; i++) {
        if (PARTIE_R(s)[8] & 2) ((M2)0x00412AD0)(PARTIE_R(s), (uint32_t)i, (uint32_t)LIGNE(s, i));
        else { ((M2)0x00412AB0)(PARTIE_R(s), (uint32_t)i, (uint32_t)LIGNE(s, i)); RANG(s, 1) = 10; }
    }
    for (int j = 0; j < (((F(uint16_t, PARTIE_R(s), 8) & 0x202) != 0) ? 2 : 1); j++) {
        uint32_t score = F(uint32_t, PARTIE_R(s), 0x1C + j * 12);
        int r = 0;
        while (r < 10 && score <= F(uint32_t, LIGNE(s, r), 0x14)) r++;
        if (r < 10) {
            for (int k = 9; k > r; k--)                              /* les suivants descendent */
                ((M2)0x00412BD0)(PARTIE_R(s), (uint32_t)LIGNE(s, k), (uint32_t)LIGNE(s, k - 1));
            uint8_t *l = LIGNE(s, r);
            ((M1)0x00412C50)(PARTIE_R(s), (uint32_t)l);                /* nom vide */
            l[0] = PARTIE_R(s)[0x18 + j * 12];
            F(uint32_t, l, 0x14) = F(uint32_t, PARTIE_R(s), 0x1C + j * 12);
            F(int, s, 0x8E8) = 1;
        }
        RANG(s, j) = r;
    }
    if (RANG(s, 0) >= RANG(s, 1) && RANG(s, 0) != 10) RANG(s, 0)++;   /* le joueur 2 est passé devant */
    if (RANG(s, 0) == 10 && RANG(s, 1) != 10) CLASSEMENT_ETAPE(s) = 1;
}

/* 0x4166B0 : objets */
static int __fastcall classement_creer(uint8_t *s) {
    void *o = nouveau(0x24);
    if (o) jeu_menus_construire(o);
    F(void *, s, 0xA8C) = o;
    if (!o) return echec(0x1F45, 1);
    F(void *, s, 0x8D4) = o;
    if (!(F(void *, s, 0xA84) = images(s, 4))) return echec(0x1F45, 2);
    if (!(F(void *, s, 0xA88) = bruitages(4))) return echec(0x1F45, 3);
    o = nouveau(0x54);
    if (o) ((void (THISCALL *)(void *, void *, void *, uint32_t))0x004037E0)(o, s, IMG_R(s, 0xB0), 0x004532A0);
    if (!(F(void *, s, 0xA80) = o)) return echec(0x1F45, 4);
    static const struct { int off, img; uint32_t table; } spr[6] = {
        { 0x9E0, 0xC0, 0x00437D20 }, { 0x9F0, 0xD0, 0x00437D88 }, { 0x9F4, 0xD4, 0x00437DF0 },
        { 0x9EC, 0xCC, 0x00437ED8 }, { 0x9F8, 0x8C, 0x00437F40 }, { 0x9FC, 0x98, 0x00437FF0 } };
    for (int i = 0; i < 6; i++)
        if (!(F(void *, s, spr[i].off) = sprite_anime(s, IMG_R(s, spr[i].img), spr[i].table))) return echec(0x1F45, 5 + i);
    for (int i = 0; i < 10; i++) {
        o = nouveau(0x78);                                            /* nom */
        if (o) ((void (THISCALL *)(void *, void *, void *))0x004043B0)(o, s, IMG_R(s, 0x5C));
        if (!(F(void *, s, 0xA00 + i * 4) = o)) return echec(0x1F45, 0xB);
        o = nouveau(0x68);                                            /* score */
        if (o) ((void (THISCALL *)(void *, void *, void *, int))0x00404630)(o, s, IMG_R(s, 0x5C), 0);
        if (!(F(void *, s, 0xA28 + i * 4) = o)) return echec(0x1F45, 0xC);
        if (!(F(void *, s, 0xA50 + i * 4) = sprite_anime(s, IMG_R(s, 0x88), 0x004361B0))) return echec(0x1F45, 0xD);
    }
    for (int k = 0; k < 2; k++) {
        o = sprite_anime(s, IMG_R(s, 0xB8), 0x004381A0);
        if (!(F(void *, s, 0x9E4 + k * 4) = o)) return echec(0x1F45, 0xE);
        F(uint16_t, o, 0x66) = (uint16_t)k;
        anim(o, (uint16_t)k);
        o = sprite_anime(s, IMG_R(s, 0xB8), 0x004381A0);
        if (!(F(void *, s, 0xA78 + k * 4) = o)) return echec(0x1F45, 0xF);
        uint16_t a = ANIM_RECORD[k * 2];
        F(uint16_t, o, 0x66) = a;
        anim(o, a);
    }
    return 1;
}

/* 0x416DF0 : mise en place */
static void __fastcall classement_preparer(uint8_t *s) {
    lancer(OBJ(s, 0x9E0), 0x140, 0x30);
    for (int k = 0; k < 2; k++) lancer(OBJ(s, 0x9E4 + k * 4), 0x140 + k * 0x320, 0x68);
    lancer(OBJ(s, 0x9F0), 0x90, 0x114 + DESCENTE);          /* chiffres des rangs */
    lancer(OBJ(s, 0x9F4), 0x140, 0x88 + DESCENTE);          /* en-têtes RANK NAME SCORE TYPE */
    if (PARTIE_R(s)[8] & 2) {                                       /* à 2 joueurs : le tableau 2J d'abord */
        if (!F(int, s, 0x8E8)) CLASSEMENT_ETAPE(s) = 1;
        for (int k = 0; k < 2; k++) decaler_x(OBJ(s, 0x9E4 + k * 4), -800.0);
    }
    for (int i = 0; i < 10; i++) {
        afficher(OBJ(s, 0xA00 + i * 4), 0xB0, Y_NOM(i));
        afficher(OBJ(s, 0xA28 + i * 4), 0x140, Y_SCORE(i));
        lancer(OBJ(s, 0xA50 + i * 4), 0x1E0, Y_PERSO(i));
        ((M1)0x004044B0)(OBJ(s, 0xA00 + i * 4), (uint32_t)(LIGNE(s, i) + 2));
        F(uint32_t, OBJ(s, 0xA28 + i * 4), 0x4C) = F(uint32_t, LIGNE(s, i), 0x14);
        int16_t p = (int8_t)LIGNE(s, i)[0];
        F(int16_t, OBJ(s, 0xA50 + i * 4), 0x66) = p;
        anim(OBJ(s, 0xA50 + i * 4), (uint16_t)p);
    }
    jeu_objet_activer(OBJ(s, 0xA80));
    ((M3)0x00403C20)(OBJ(s, 0xA80), 1, 0, 0x3FE00000);              /* défilement du fond (1, 0.5) */
    fondu_entree(s);
}

/* 0x416260 : constructeur */
static uint8_t *THISCALL classement_construire(uint8_t *s, uint8_t *partie) {
    jeu_scene_construire(s, 0x00455070);
    F(uint8_t *, s, 0x9DC) = partie;
    CLASSEMENT_ETAPE(s) = 0;
    F(uint16_t, s, 0x8DA) = 0;
    F(int, s, 0x8DC) = 0;
    F(int, s, 0x8E8) = 0;
    VT(s) = (void **)0x0042FB78;
    F(void *, s, 0x9E0) = F(void *, s, 0x9F4) = F(void *, s, 0x9EC) = NULL;
    F(void *, s, 0x9F0) = F(void *, s, 0x9F8) = F(void *, s, 0x9FC) = NULL;
    memset(s + 0xA00, 0, 30 * 4);
    F(void *, s, 0x9E4) = F(void *, s, 0x9E8) = NULL;
    F(void *, s, 0xA78) = F(void *, s, 0xA7C) = NULL;
    F(void *, s, 0xA80) = F(void *, s, 0xA84) = F(void *, s, 0xA88) = NULL;
    classement_inserer(s);
    if (classement_creer(s)) classement_preparer(s);
    else F(int, s, 0xC) = 0;
    return s;
}

/* 0x416390 : destructeur */
static void __fastcall classement_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FB78;
    DETRUIRE(0x9E0); DETRUIRE(0x9F4); DETRUIRE(0x9EC); DETRUIRE(0x9F0); DETRUIRE(0x9F8); DETRUIRE(0x9FC);
    for (int i = 0; i < 10; i++) { DETRUIRE(0xA00 + i * 4); DETRUIRE(0xA28 + i * 4); DETRUIRE(0xA50 + i * 4); }
    for (int k = 0; k < 2; k++) { DETRUIRE(0x9E4 + k * 4); DETRUIRE(0xA78 + k * 4); }
    DETRUIRE(0xA80); DETRUIRE(0xA88); DETRUIRE(0xA84); DETRUIRE(0x8D4);
    jeu_scene_detruire(s);
}
static uint8_t *THISCALL classement_supprimer(uint8_t *s, uint32_t f) {   /* 0x416370 */
    classement_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x416FD0 : état 0 : message, puis saisie du nom (record) ou simple affichage */
static void __fastcall classement_debut(uint8_t *s) {
    if (!fondu_fini(s)) return;
    lancer(OBJ(s, 0x9EC), 0x140, 0x1B0 + 20);               /* message de saisie du nom (vide : interface.c) */
    if (F(int, s, 0x8E8)) {
        /* CHANGEMENT (édition DX) : les repères du record (morceau de l'en-tête « 1P / 2P »
           d'origine : depuis l'en-tête réécrit, ils n'étaient plus qu'un « | » clignotant) ne sont
           plus lancés ; interface.c dessine une flèche fixe devant le rang */
        int j = (int8_t)CLASSEMENT_ETAPE(s);
        uint16_t a = ANIM_RECORD[j * 2 + 1];
        F(uint16_t, OBJ(s, 0xA78 + j * 4), 0x66) = a;
        anim(OBJ(s, 0xA78 + j * 4), a);
        lancer(OBJ(s, 0x9FC), 0xB8, Y_NOM(RANG(s, (int8_t)CLASSEMENT_ETAPE(s))) + 0x14);
        int16_t m = (int8_t)CLASSEMENT_ETAPE(s);
        F(int16_t, OBJ(s, 0x9EC), 0x66) = m;
        anim(OBJ(s, 0x9EC), (uint16_t)m);
        ETAT(s) = 0x10;
    } else {
        int16_t m = (int16_t)((int8_t)CLASSEMENT_ETAPE(s) + 2);
        F(int16_t, OBJ(s, 0x9EC), 0x66) = m;
        anim(OBJ(s, 0x9EC), (uint16_t)m);
        F(int, s, 0x18) = 0x708;
        ETAT(s) = 1;
    }
}

/* 0x417330 / 0x417570 : défilement entre les tableaux 1J et 2J */
static void defiler(uint8_t *s, double d) {
    int vers_1j = d > 0;
    for (int k = 0; k < 2; k++) decaler_x(OBJ(s, 0x9E4 + k * 4), d);
    if (vers_1j ? F(int, OBJ(s, 0x9E4), 0x14) >= 0x140 : F(int, OBJ(s, 0x9E8), 0x14) <= 0x140) {
        CLASSEMENT_ETAPE(s) = vers_1j ? 0 : 1;
        uint16_t m = vers_1j ? 2 : 3;
        F(uint16_t, OBJ(s, 0x9EC), 0x66) = m;
        anim(OBJ(s, 0x9EC), m);
    }
    int bord = vers_1j ? 0x290 : -0x90, retour = vers_1j ? -0x90 : 0x290;
#define DEHORS(o) (vers_1j ? F(int, o, 0x14) >= bord : F(int, o, 0x14) <= bord)
    uint8_t *o = OBJ(s, 0x9F0);
    decaler_x(o, d);
    if (DEHORS(OBJ(s, 0x9F0))) placer_x(OBJ(s, 0x9F0), retour);
    for (int i = 0; i < 10; i++) {
        decaler_x(OBJ(s, 0xA00 + i * 4), d);
        decaler_x(OBJ(s, 0xA28 + i * 4), d);
        decaler_x(OBJ(s, 0xA50 + i * 4), d);
        /* un objet sorti d'un côté revient de l'autre avec la ligne du nouveau tableau */
        if (DEHORS(OBJ(s, 0xA00 + i * 4))) {
            ((M1)0x004044B0)(OBJ(s, 0xA00 + i * 4), (uint32_t)(LIGNE(s, i) + 2));
            placer_x(OBJ(s, 0xA00 + i * 4), retour);
        } else if (DEHORS(OBJ(s, 0xA28 + i * 4))) {
            F(uint32_t, OBJ(s, 0xA28 + i * 4), 0x4C) = F(uint32_t, LIGNE(s, i), 0x14);
            placer_x(OBJ(s, 0xA28 + i * 4), retour);
        } else if (DEHORS(OBJ(s, 0xA50 + i * 4))) {
            int16_t p = (int8_t)LIGNE(s, i)[0];
            F(int16_t, OBJ(s, 0xA50 + i * 4), 0x66) = p;
            anim(OBJ(s, 0xA50 + i * 4), (uint16_t)p);
            placer_x(OBJ(s, 0xA50 + i * 4), retour);
        }
    }
#undef DEHORS
}
static void __fastcall classement_vers_1j(uint8_t *s) { defiler(s, 16.0); }
static void __fastcall classement_vers_2j(uint8_t *s) { defiler(s, -16.0); }

/* 0x4170F0 : état 1 : consultation ; gauche / droite changent de tableau */
static void __fastcall classement_voir(uint8_t *s) {
    if (minuteur_fini(s) || (NOUVELLES(s) & VALIDER) || bp_touche_passer()) {   /* NOUVEAU : aussi Échap, Espace */
        fondu_sortie(s);
        ETAT(s) = 2;
        return;
    }
    uint32_t t = NOUVELLES(s);
    switch ((int8_t)CLASSEMENT_ETAPE(s)) {
    case 0:
        if (!(t & 0x200020)) break;
        son(SONS_R(s), 1);
        lire_tableau(s, 1);
        F(int, s, 0x18) = 0x708;
        CLASSEMENT_ETAPE(s) = 3;
        break;
    case 1:
        if (!(t & 0x100010)) break;
        son(SONS_R(s), 1);
        lire_tableau(s, 0);
        F(int, s, 0x18) = 0x708;
        CLASSEMENT_ETAPE(s) = 2;
        break;
    case 2: classement_vers_1j(s); break;
    case 3: classement_vers_2j(s); break;
    }
}

/* 0x4177B0 : saisie du nom du joueur j ; 1 quand c'est fini.
   NOUVEAU (édition DX : la saisie d'origine était déroutante, les touches de jeu du
   joueur étant aussi des lettres) :
     clavier : les lettres s'écrivent directement, Retour arrière efface, Entrée valide ;
     manette : haut / bas changent la lettre, A ou droite passent à la suivante, B ou gauche
               effacent (pendant la saisie, les manettes n'envoient plus de lettres).
   Entrée / A sur une case vide termine le nom (comme l'original). Les touches sont lues
   dans l'état du clavier du jeu (rejeu et jeu en ligne compris). */
static int THISCALL classement_nom(uint8_t *s, int j) {
    pads_saisie_nom(1);
    uint16_t pos = F(uint16_t, s, 0x8DA);
    uint8_t *nom = OBJ(s, 0xA00 + RANG(s, j) * 4);
    uint16_t c = pos < 8 ? F(uint16_t, nom, 0x4C + pos * 2) : 0;
    if (c == FIN_NOM)                                              /* case vide : curseur clignotant */
        lancer(OBJ(s, 0x9F8), F(int, OBJ(s, 0x9FC), 0x14), F(int, OBJ(s, 0x9FC), 0x18) - 0xC);
    else desactiver(OBJ(s, 0x9F8));
    /* (Échap efface aussi : hors partie, il appuie sur Retour arrière, voir game_engine.c) */
    static const uint32_t DIK_NOM[6] = { 0xC8, 0xD0, 0xCD, 0x1C, 0xCB, 0x0E };   /* haut bas droite Entrée gauche Retour */
    static uint8_t avant[6];
    uint32_t tenu = 0, nouv = 0;
    for (int i = 0; i < 6; i++) {
        uint8_t k = ((uint8_t (*)(uint32_t))0x00406BA0)(DIK_NOM[i]) ? 1 : 0;
        if (k) tenu |= 1u << i;
        if (k && !avant[i]) nouv |= 1u << i;
        avant[i] = k;
    }
    for (int sens = 0; sens < 2; sens++) {                         /* haut / bas : lettre suivante / précédente */
        uint32_t m = 1u << sens;
        if (!(tenu & m)) continue;
        if (!(nouv & m)) {                                        /* touche maintenue : répétition */
            uint32_t r = ++F(uint32_t, s, 0x8DC);
            if (r <= 0x1E || (r & 3)) return 0;
        }
        son(SONS_R(s), 1);
        ((M1)(sens ? 0x00404510 : 0x00404550))(OBJ(s, 0xA00 + RANG(s, j) * 4), F(uint16_t, s, 0x8DA));
        return 0;
    }
    if ((nouv & 4) && c == FIN_NOM) { F(int, s, 0x8DC) = 0; return 0; }   /* droite sur une case vide : rien */
    const uint32_t T[2] = { 4 | 8, 16 | 32 };                      /* valider (droite, Entrée), effacer (gauche, Retour) */
    uint8_t *curseur = OBJ(s, 0x9FC);
    if (nouv & T[0]) {                                            /* valider : case suivante ou fin */
        uint16_t p = F(uint16_t, s, 0x8DA);
        uint16_t ch = p < 8 ? F(uint16_t, OBJ(s, 0xA00 + RANG(s, j) * 4), 0x4C + p * 2) : 0;
        if (ch != FIN_NOM) {
            F(uint16_t, s, 0x8DA) = (uint16_t)(p + 1);
            if ((uint16_t)(p + 1) < 8) {
                son(SONS_R(s), 1);
                decaler_x(curseur, 16.0);
                F(int, s, 0x8DC) = 0;
                return 0;
            }
        }
    } else if (nouv & T[1]) {                                     /* effacer */
        desactiver(OBJ(s, 0x9F8));
        if ((int16_t)--F(uint16_t, s, 0x8DA) < 0) {
            F(uint16_t, s, 0x8DA) = 0;
            F(int, s, 0x8DC) = 0;
            return 0;
        }
        son(SONS_R(s), 1);
        uint16_t p = F(uint16_t, s, 0x8DA);
        ((M2)0x004044D0)(OBJ(s, 0xA00 + RANG(s, j) * 4), (uint16_t)(p + 1), FIN_NOM);
        ((M2)0x004044D0)(OBJ(s, 0xA00 + RANG(s, j) * 4), F(uint16_t, s, 0x8DA), FIN_NOM);
        decaler_x(curseur, -16.0);
        F(int, s, 0x8DC) = 0;
        return 0;
    } else {
        uint16_t k = F(uint16_t, OBJ(s, 0xA8C), 0x14);               /* lettre tapée au clavier */
        if (k == 0xFFFF) { F(int, s, 0x8DC) = 0; return 0; }
        ((M2)0x004044D0)(OBJ(s, 0xA00 + RANG(s, j) * 4), F(uint16_t, s, 0x8DA), (uint32_t)k + 0xA);
        desactiver(OBJ(s, 0x9F8));
        if (++F(uint16_t, s, 0x8DA) < 8) {
            son(SONS_R(s), 1);
            decaler_x(curseur, 16.0);
            F(int, s, 0x8DC) = 0;
            return 0;
        }
    }
    son(SONS_R(s), 0);                                            /* nom terminé */
    pads_saisie_nom(0);
    ((M1)0x00404590)(OBJ(s, 0xA00 + RANG(s, j) * 4), (uint32_t)(LIGNE(s, RANG(s, j)) + 2));
    uint16_t a = ANIM_RECORD[j * 2];
    F(uint16_t, OBJ(s, 0xA78 + j * 4), 0x66) = a;
    anim(OBJ(s, 0xA78 + j * 4), a);
    desactiver(OBJ(s, 0x9F8));
    return 1;
}

/* 0x417BC0 : enregistre les classements */
static void __fastcall classement_enregistrer(uint8_t *s) {
    for (int i = 0; i < 10; i++)
        ((M2)((PARTIE_R(s)[8] & 2) ? 0x00412B10 : 0x00412AF0))(PARTIE_R(s), (uint32_t)i, (uint32_t)LIGNE(s, i));
    ((M0)0x00412C30)(PARTIE_R(s));
}

/* NOUVEAU : joueur qui tape son nom en ce moment (0 / 1), -1 sinon (jeu en ligne : chaque
   joueur tape le sien sur son PC, voir reseau.c) */
int ecrans_saisie_nom_joueur(void) {
    void *d = *(void **)0x0045E5D0; if (!d) return -1;
    uint8_t *s = *(uint8_t **)((uint8_t *)d + 8);
    if (!s || *(uint32_t *)s != 0x0042FB78 || ETAT(s) != 0x10) return -1;
    return (int8_t)CLASSEMENT_ETAPE(s);
}

/* NOUVEAU : pour interface.c : saisie du nom en cours ? joueur qui écrit, haut des lignes des
   deux records (-1 : pas de record), partie à 2 joueurs */
int ecrans_saisie_nom_infos(int *joueur, int y[2], int *deux) {
    void *d = *(void **)0x0045E5D0; if (!d) return 0;
    uint8_t *s = *(uint8_t **)((uint8_t *)d + 8);
    if (!s || *(uint32_t *)s != 0x0042FB78 || ETAT(s) != 0x10) return 0;
    *joueur = (int8_t)CLASSEMENT_ETAPE(s);
    for (int k = 0; k < 2; k++) y[k] = RANG(s, k) != 10 ? Y_NOM(RANG(s, k)) : -1;
    *deux = (PARTIE_R(s)[8] & 2) != 0;
    return 1;
}

/* 0x417210 : état 0x10 : saisie des noms (joueur 1 puis joueur 2) */
static void __fastcall classement_saisie(uint8_t *s) {
    if (!classement_nom(s, (int8_t)CLASSEMENT_ETAPE(s))) return;
    if (CLASSEMENT_ETAPE(s) == 0 && RANG(s, 1) != 10) {                      /* au tour du joueur 2 */
        F(uint16_t, s, 0x8DA) = 0;
        F(int, s, 0x8DC) = 0;
        CLASSEMENT_ETAPE(s) = 1;
        uint8_t *c = OBJ(s, 0x9FC);
        int y = Y_NOM(RANG(s, 1)) + 0x14;
        placer_x(c, 0xB8);
        placer_y(c, y);
        int j = (int8_t)CLASSEMENT_ETAPE(s);
        uint16_t a = ANIM_RECORD[j * 2 + 1];
        F(uint16_t, OBJ(s, 0xA78 + j * 4), 0x66) = a;
        anim(OBJ(s, 0xA78 + j * 4), a);
        F(int16_t, OBJ(s, 0x9EC), 0x66) = (int8_t)CLASSEMENT_ETAPE(s);
        anim(OBJ(s, 0x9EC), (uint16_t)(int16_t)(int8_t)CLASSEMENT_ETAPE(s));
        return;
    }
    desactiver(OBJ(s, 0x9EC));
    classement_enregistrer(s);
    fondu_sortie(s);
    ETAT(s) = 2;
}

/* 0x416F70 : une image */
static void __fastcall classement_tourner(uint8_t *s) {
    switch (ETAT(s)) {
    case 0:    classement_debut(s); break;
    case 1:    classement_voir(s); break;
    case 2:    ((M0)0x00413D80)(s); break;
    case 0x10: classement_saisie(s); break;
    }
}

/* 0x417C10 : remise à jour des images */
static void __fastcall classement_redessiner(uint8_t *s) {
    ((M0)0x00404EC0)(OBJ(s, 0xA84));
    for (int i = 0; i < 10; i++) {
        if (OBJ(s, 0xA00 + i * 4)) ((M0)0x00404610)(OBJ(s, 0xA00 + i * 4));
        if (OBJ(s, 0xA28 + i * 4)) jeu_score_rafraichir(OBJ(s, 0xA28 + i * 4));
    }
}


/* =====================================================================
 *  Scène 6 (classe 0x42F670) : fin du jeu (images qui défilent, pellicules, les héros)
 *  0x8D4 entrées   0x8D8 étape   0x8DA.. image affichée par cadre [4]   0x8E4.. cadres [4]
 *  0x8F4.. pellicules [4]   0x904.. héros [2]   0x90C état de la partie   0x910 images
 * ===================================================================== */
#define FIN_ETAPE(s)       F(uint8_t, s, 0x8D8)   /* étape de la fin du jeu */
#define VITESSE_FIN 0.68

/* décale un objet verticalement (dans son corps physique) */
static int decaler_y(uint8_t *o, double d) {
    uint8_t *c = F(uint8_t *, o, 0x28);
    double y = F(double, c, 0x18) + d;
    if (c) { F(double, c, 0x18) = y; F(int, F(uint8_t *, c, 8), 0x18) = (int)y; }
    else F(int, o, 0x18) = (int)y;
    return F(int, o, 0x18);
}

/* 0x40E8C0 : objets */
static int __fastcall finale_creer(uint8_t *s) {
    uint8_t *img = OBJ(s, 0x910);
    for (int i = 0; i < 4; i++) {
        uint16_t n = ((const uint16_t *)0x00457330)[i];
        if (!(F(void *, s, 0x8E4 + i * 4) = sprite_anime(s, F(void *, OBJ(s, 0x910), 4 + n * 4), 0x0043DD88)))
            return echec(0x1F47, 1);
    }
    for (int i = 0; i < 4; i++)
        if (!(F(void *, s, 0x8F4 + i * 4) = sprite_anime(s, F(void *, OBJ(s, 0x910), 0x13C), 0x0043DDF0)))
            return echec(0x1F47, 2);
    for (int k = 0; k < 2; k++) {
        void *o = nouveau(0xC0);
        img = OBJ(s, 0x910);
        if (o) ((void (THISCALL *)(void *, void *, void *, int, int, int))0x00416100)(o, s, img, k, 0, k);
        if (!(F(void *, s, 0x904 + k * 4) = o)) return echec(0x1F47, 3);
    }
    return 1;
}

/* 0x40EAA0 : mise en place */
static void __fastcall finale_preparer(uint8_t *s) {
    for (int i = 0; i < 4; i++) lancer(OBJ(s, 0x8E4 + i * 4), 0x1C0, ((const int *)0x004572F8)[i]);
    for (int i = 0; i < 4; i++)
        lancer(OBJ(s, 0x8F4 + i * 4), ((const int *)0x00457308)[i * 2], ((const int *)0x00457308)[i * 2 + 1]);
    for (int k = 0; k < 2; k++) lancer(OBJ(s, 0x904 + k * 4), ((const int *)0x00457328)[k], 0x130);
    F(int, s, 0x18) = 0x3C;
    ((M2)0x004024B0)(s, 1, 0x40);
    jeu_musique_fermer();
    ((void (*)(const char *))0x00406E30)((const char *)0x00457338);
}

/* 0x40E690 : constructeur */
static uint8_t *THISCALL finale_construire(uint8_t *s, uint8_t *partie) {
    jeu_scene_construire(s, 0x00454870);
    F(uint8_t *, s, 0x90C) = partie;
    FIN_ETAPE(s) = 0;
    VT(s) = (void **)0x0042F670;
    for (int i = 0; i < 4; i++) { F(void *, s, 0x8E4 + i * 4) = NULL; F(uint16_t, s, 0x8DA + i * 2) = 0; }
    memset(s + 0x8F4, 0, 6 * 4);
    void *e = nouveau(0x24);
    if (e) jeu_menus_construire(e);
    F(void *, s, 0x8D4) = e;
    F(void *, s, 0x910) = images(s, 6);
    finale_creer(s);
    finale_preparer(s);
    return s;
}

/* 0x40E7C0 : destructeur */
static void __fastcall finale_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042F670;
    jeu_musique_fermer();
    for (int k = 0; k < 2; k++) DETRUIRE(0x904 + k * 4);
    for (int i = 0; i < 4; i++) DETRUIRE(0x8F4 + i * 4);
    for (int i = 0; i < 4; i++) DETRUIRE(0x8E4 + i * 4);
    DETRUIRE(0x910);
    DETRUIRE(0x8D4);
    jeu_scene_detruire(s);
}
static uint8_t *THISCALL finale_supprimer(uint8_t *s, uint32_t f) {   /* 0x40E7A0 */
    finale_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* les pellicules défilent vers le haut en boucle */
static void pellicules(uint8_t *s) {
    for (int k = 0; k < 4; k++) {
        uint8_t *o = OBJ(s, 0x8F4 + k * 4);
        decaler_y(o, -VITESSE_FIN);
        if (F(int, OBJ(s, 0x8F4 + k * 4), 0x18) <= -0x1E0) placer_y(OBJ(s, 0x8F4 + k * 4), 0x1E0);
    }
}

/* 0x40EB80 : état 0 : attente */
static void __fastcall finale_debut(uint8_t *s) {
    pellicules(s);
    if (minuteur_fini(s)) ETAT(s) = 1;
}

/* 0x40EC50 : défilement des images de fin ; à la dernière, les héros se réjouissent */
static void __fastcall finale_images(uint8_t *s) {
    if (F(uint16_t, s, 0x8E0) == 3 && F(int, OBJ(s, 0x8F0), 0x18) <= 0xF0) {
        for (int k = 0; k < 2; k++) ((M0)0x004161F0)(OBJ(s, 0x904 + k * 4));
        FIN_ETAPE(s) = 1;
        F(int, s, 0x18) = 0x708;
        return;
    }
    for (int i = 0; i < 4; i++) {
        if (i != 0 || F(uint16_t, s, 0x8E0) != 3 || F(int, OBJ(s, 0x8E4), 0x18) < 0xF0)
            decaler_y(OBJ(s, 0x8E4 + i * 4), -VITESSE_FIN);
        uint8_t *o = OBJ(s, 0x8E4 + i * 4);
        if (F(int, o, 0x18) > -0x6C) continue;
        placer_y(o, 0x2D4);                                       /* repart en bas avec l'image suivante */
        uint16_t n = F(uint16_t, s, 0x8DA + i * 2);
        if (n < 3) {
            F(uint16_t, s, 0x8DA + i * 2) = ++n;
            F(uint16_t, OBJ(s, 0x8E4 + i * 4), 0x66) = n;
            anim(OBJ(s, 0x8E4 + i * 4), n);
        }
    }
    pellicules(s);
}

/* 0x40EDE0 : fin : une touche ou 30 secondes */
static void __fastcall finale_attendre(uint8_t *s) {
    if (minuteur_fini(s) || (NOUVELLES(s) & VALIDER)) {
        fondu_sortie(s);
        ETAT(s) = 2;
    }
}

/* 0x40EC30 : état 1 */
static void __fastcall finale_jeu(uint8_t *s) {
    switch ((int8_t)FIN_ETAPE(s)) {
    case 0: finale_images(s); break;
    case 1: finale_attendre(s); break;
    }
}

/* 0x40EB50 : une image */
static void __fastcall finale_tourner(uint8_t *s) {
    switch (ETAT(s)) {
    case 0: finale_debut(s); break;
    case 1: finale_jeu(s); break;
    case 2: ((M0)0x00413D80)(s); break;
    }
}

/* 0x40EE30 : remise à jour des images */
static void __fastcall finale_redessiner(uint8_t *s) { ((M0)0x00404EC0)(OBJ(s, 0x910)); }

/* --- les héros de la fin (classe 0x42FB48, dérivée du joueur) --- */
/* 0x416100 : constructeur */
static uint8_t *THISCALL heros_construire(uint8_t *h, void *s, void *img, int perso, int a, int j) {
    ((void (THISCALL *)(void *, void *, void *, int, int, int))0x00414A50)(h, s, img, perso, a, j);
    VT(h) = (void **)0x0042FB48;
    return h;
}
static uint8_t *THISCALL heros_supprimer(uint8_t *h, uint32_t f) {   /* 0x416130 */
    ((M0)0x00414D60)(h);
    if (f & 1) liberer(h);
    return h;
}
/* 0x416160 : mise en place : immobile, tourné vers la droite */
static void __fastcall heros_preparer(uint8_t *h) {
    ((M0)0x00414EF0)(h);
    uint8_t *c = F(uint8_t *, h, 0x94);
    F(double, c, 0x28) = 0.0;
    F(double, c, 0x30) = 0.0;
    c[0x38] = 0xFF;
    F(int, h, 0x30) = 0;
    anim(h, 1);
}
/* 0x4161F0 : il se réjouit */
static void __fastcall heros_rejouir(uint8_t *h) {
    h[0x6A] = 1;
    h[0x6C] = 1;
    anim(h, 2);
}
/* 0x416200 : saut de joie */
static void __fastcall heros_saut(uint8_t *h) {
    switch ((int8_t)h[0x6C]) {
    case 1:
        if (!F(int, h, 0x38)) return;
        h[0x6C] = 2;
        F(double, F(uint8_t *, h, 0x94), 0x30) = 12.0;
        F(uint8_t *, h, 0x94)[0x39] = 0xFF;
        anim(h, 3);
        break;
    case 2:
        if (!(uint16_t)((M0i)0x00415DA0)(h)) return;              /* retombé */
        h[0x6A] = 0;
        h[0x6C] = 0;
        anim(h, 0xE);
        break;
    }
}
/* 0x4161C0 : une image */
static void __fastcall heros_image(uint8_t *h) {
    if (!ACTIF_O(h)) return;
    if (h[0x6A] == 1) heros_saut(h);
    void *c = F(void *, h, 0x94);
    ((M0)VT(c)[1])(c);
    jeu_anim_avancer(h);
}

/* =====================================================================
 *  Ouverture de l'écran titre (classe 0x42FAA0)
 * =====================================================================
 *  Une image de 160 × 160 pixels dont on ne montre qu'une bande verticale centrée
 *  (demi-largeur 0x68, de 1 à 80), recopiée en 14 morceaux sur l'écran (rectangles
 *  0x457B50 -> destination, 0x457C30 -> source).
 *  Champs : 0x64 phase (0 rien, 1 s'ouvre, 2 se ferme), 0x65 ouverte, 0x66 fermée,
 *  0x68 demi-largeur, 0x6C vitesse, 0x70 DDBLTFX (remplissage noir), 0xD4 surface.
 */
#define OUV_PHASE(o)  ((o)[0x64])
#define OUV_LARG(o)   F(int, o, 0x68)
#define OUV_VIT(o)    F(int, o, 0x6C)
#define OUV_SURF(o)   F(void *, o, 0xD4)
typedef HRESULT (WINAPI *Blt)(void *, RECT *, void *, RECT *, DWORD, void *);
#define BLT(s) ((Blt)(*(void ***)(s))[5])
/* 0x4144A0 : constructeur (scène, image) */
static uint8_t *THISCALL ouv_construire(uint8_t *o, uint8_t *s, void *img) {
    jeu_sprite_construire(o, s, img, (const void *)0x00433298);
    o[0x64] = o[0x65] = o[0x66] = 0;
    OUV_LARG(o) = 1;
    OUV_VIT(o) = 0;
    OUV_SURF(o) = NULL;
    VT(o) = (void **)0x0042FAA0;
    typedef int (*Erreur)(int, HRESULT, const void *);
    void *surf = ((void *(*)(uint32_t, uint32_t))0x00406900)(0xA0, 0xA0);
    OUV_SURF(o) = surf;
    if (!surf) {
        ((Erreur)0x00406A60)(0x1FBA, 0, (const void *)0x00457D10);
        return o;           /* CORRECTION : l'original continuait avec une surface nulle (plantage) */
    }
    HRESULT hr = ((HRESULT (WINAPI *)(void *, void *))(*(void ***)surf)[31])(surf, F(void *, s, 8));   /* SetPalette */
    if (hr) ((Erreur)0x00406A60)(0x1FBA, hr, (const void *)0x00457D10);
    DWORD cle[2] = { 0, 0 };                            /* couleur transparente : 0 */
    hr = ((HRESULT (WINAPI *)(void *, DWORD, void *))(*(void ***)surf)[29])(surf, 8, cle);   /* SetColorKey(SRCBLT) */
    if (hr) ((Erreur)0x00406A60)(0x1FBA, hr, (const void *)0x00457D10);
    memset(o + 0x70, 0, 0x64);
    F(uint32_t, o, 0x70) = 0x64;                        /* DDBLTFX.dwSize */
    if (!F(int, o, 0x2C)) F(uint16_t, o, 0xC) = 1;
    return o;
}
/* 0x4145E0 : destructeur */
static void __fastcall ouv_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042FAA0;
    void *surf = OUV_SURF(o);
    if (surf) { ((ULONG (WINAPI *)(void *))(*(void ***)surf)[2])(surf); OUV_SURF(o) = NULL; }
    jeu_sprite_detruire(o);
}
static uint8_t *THISCALL ouv_supprimer(uint8_t *o, uint32_t f) {       /* 0x4145C0 */
    ouv_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x414650 : à l'apparition : animation choisie (0x5E) */
static void __fastcall ouv_apparaitre(uint8_t *o) {
    jeu_anim_lancer(o, F(uint16_t, o, 0x5E));
    jeu_anim_avancer(o);
}
/* 0x414670 : s'ouvre avec l'animation n (en accélérant) */
static void THISCALL ouv_ouvrir(uint8_t *o, uint32_t n) {
    jeu_anim_lancer(o, n);
    OUV_PHASE(o) = 1;
    o[0x66] = o[0x65] = 0;
    OUV_LARG(o) = 1;
    OUV_VIT(o) = 0;
}
/* 0x4146A0 : grande ouverte tout de suite, avec l'animation n */
static void THISCALL ouv_ouverte(uint8_t *o, uint32_t n) {
    jeu_anim_lancer(o, n);
    o[0x65] = 1;
    OUV_PHASE(o) = o[0x66] = 0;
    OUV_LARG(o) = 0x50;
}
/* 0x4146D0 : se referme */
static void __fastcall ouv_fermer(uint8_t *o) {
    OUV_PHASE(o) = 2;
    o[0x66] = o[0x65] = 0;
    OUV_LARG(o) = 0x50;
}
/* 0x4146F0 : une image */
static void __fastcall ouv_image(uint8_t *o) {
    if (!F(int, o, 0x2C)) return;
    if (OUV_PHASE(o) == 1) {
        OUV_LARG(o) += OUV_VIT(o);
        if (OUV_LARG(o) >= 0x50) { OUV_LARG(o) = 0x50; o[0x65] = 1; OUV_PHASE(o) = 0; }
        else OUV_VIT(o)++;
    } else if (OUV_PHASE(o) == 2) {
        OUV_LARG(o) -= OUV_VIT(o);
        if (OUV_LARG(o) <= 1) { OUV_LARG(o) = 1; o[0x66] = 1; OUV_PHASE(o) = 0; }
        else OUV_VIT(o)--;
    }
}
/* 0x414750 : dessin : bande centrale de l'image, puis 14 morceaux sur l'écran */
static int __fastcall ouv_dessiner(uint8_t *o) {
    if (!F(int, o, 0x2C)) return 1;
    void *surf = OUV_SURF(o);
    RECT src = *F(RECT *, o, 0x50);                     /* image en cours de l'animation */
    RECT dst = { 0x50 - OUV_LARG(o), 0, 0x50 + OUV_LARG(o), 0xA0 };
    BLT(surf)(surf, NULL, NULL, NULL, DDBLT_COLORFILL | DDBLT_WAIT, o + 0x70);
    void *img = F(void *, F(uint8_t *, o, 0x24), 4);
    HRESULT hr = BLT(surf)(surf, &dst, img, &src, DDBLT_KEYSRC | DDBLT_WAIT, NULL);
    if (hr == 0) {
        void *ecran = *(void **)0x0045EC10;
        for (int i = 0; i < 14; i++)
            BLT(ecran)(ecran, (RECT *)(0x00457B50 + 16 * i), surf, (RECT *)(0x00457C30 + 16 * i),
                       DDBLT_KEYSRC | DDBLT_WAIT, NULL);
        return 1;
    }
    if (hr == (HRESULT)0x887601C2) {                     /* DDERR_SURFACELOST */
        ((HRESULT (WINAPI *)(void *))(*(void ***)surf)[27])(surf);   /* Restore */
        ((M0)0x004057F0)(F(void *, o, 0x24));
        return 1;
    }
    return ((int (*)(int, HRESULT, const void *))0x00406A60)(0x1FBA, hr, (const void *)0x00457D38);
}

void ecrans_install(void (*hook)(uint32_t, void *)) {
    hook(0x004144A0, (void *)ouv_construire);
    hook(0x004145E0, (void *)ouv_detruire);
    hook(0x004145C0, (void *)ouv_supprimer);
    hook(0x00414650, (void *)ouv_apparaitre);
    hook(0x00414670, (void *)ouv_ouvrir);
    hook(0x004146A0, (void *)ouv_ouverte);
    hook(0x004146D0, (void *)ouv_fermer);
    hook(0x004146F0, (void *)ouv_image);
    hook(0x00414750, (void *)ouv_dessiner);
    hook(0x00413AF0, (void *)logo_creer);
    hook(0x00413960, (void *)logo_construire);
    hook(0x00413A40, (void *)logo_detruire);
    hook(0x00413A20, (void *)logo_supprimer);
    hook(0x00413CF0, (void *)logo_attendre);
    hook(0x00413CD0, (void *)logo_tourner);
    hook(0x00421D80, (void *)titre_creer);
    hook(0x00421A80, (void *)titre_construire);
    hook(0x00421C00, (void *)titre_detruire);
    hook(0x00421BE0, (void *)titre_supprimer);
    hook(0x004223B0, (void *)ouv_lancer);
    hook(0x00422530, (void *)ouv_attendre_place);
    hook(0x004223F0, (void *)ouv_suivante);
    hook(0x00422420, (void *)ouv_enchainer);
    hook(0x00422480, (void *)ouv_suivante2);
    hook(0x004224B0, (void *)ouv_boucle);
    hook(0x00422560, (void *)ouv_menu);
    hook(0x00422300, (void *)titre_ouverture);
    hook(0x00422610, (void *)titre_passer);
    hook(0x00422C60, (void *)titre_mode);
    hook(0x00422660, (void *)titre_menu);
    hook(0x00422B30, (void *)options_afficher);
    hook(0x00422BA0, (void *)options_defaut);
    hook(0x00422AC0, (void *)options_changer);
    hook(0x00422810, (void *)options_ouvrir);
    hook(0x004228D0, (void *)options_lignes);
    hook(0x00422A20, (void *)options_touche);
    hook(0x00422C00, (void *)options_fermer);
    hook(0x004227D0, (void *)titre_options);
    hook(0x004222E0, (void *)titre_debut);
    hook(0x00422C90, (void *)titre_sortie);
    hook(0x00422270, (void *)titre_tourner);
    hook(0x00422CD0, (void *)titre_suite);
    hook(0x00417F40, (void *)choix_creer);
    hook(0x00418390, (void *)choix_preparer);
    hook(0x00417D10, (void *)choix_construire);
    hook(0x00417E10, (void *)choix_detruire);
    hook(0x00417DF0, (void *)choix_supprimer);
    hook(0x00418470, (void *)choix_debut);
    hook(0x00418540, (void *)choix_perso);
    hook(0x004186A0, (void *)choix_vers_monde);
    hook(0x00418860, (void *)choix_monde_debut);
    hook(0x004188B0, (void *)choix_monde);
    hook(0x004189E0, (void *)choix_sortie);
    hook(0x00418420, (void *)choix_tourner);
    hook(0x00418A30, (void *)choix_suite);
    hook(0x00407190, (void *)fin_creer);
    hook(0x004074E0, (void *)fin_preparer);
    hook(0x00406F00, (void *)fin_construire);
    hook(0x00407060, (void *)fin_detruire);
    hook(0x00407040, (void *)fin_supprimer);
    hook(0x00407620, (void *)fin_debut);
    hook(0x00407690, (void *)fin_attendre);
    hook(0x00407700, (void *)fin_confettis);
    hook(0x004075D0, (void *)fin_tourner);
    hook(0x004076D0, (void *)fin_suite);
    hook(0x00416530, (void *)classement_inserer);
    hook(0x004166B0, (void *)classement_creer);
    hook(0x00416DF0, (void *)classement_preparer);
    hook(0x00416260, (void *)classement_construire);
    hook(0x00416390, (void *)classement_detruire);
    hook(0x00416370, (void *)classement_supprimer);
    hook(0x00416FD0, (void *)classement_debut);
    hook(0x00417330, (void *)classement_vers_1j);
    hook(0x00417570, (void *)classement_vers_2j);
    hook(0x004170F0, (void *)classement_voir);
    hook(0x004177B0, (void *)classement_nom);
    hook(0x00417BC0, (void *)classement_enregistrer);
    hook(0x00417210, (void *)classement_saisie);
    hook(0x00416F70, (void *)classement_tourner);
    hook(0x00417C10, (void *)classement_redessiner);
    hook(0x0040E8C0, (void *)finale_creer);
    hook(0x0040EAA0, (void *)finale_preparer);
    hook(0x0040E690, (void *)finale_construire);
    hook(0x0040E7C0, (void *)finale_detruire);
    hook(0x0040E7A0, (void *)finale_supprimer);
    hook(0x0040EB80, (void *)finale_debut);
    hook(0x0040EC50, (void *)finale_images);
    hook(0x0040EDE0, (void *)finale_attendre);
    hook(0x0040EC30, (void *)finale_jeu);
    hook(0x0040EB50, (void *)finale_tourner);
    hook(0x0040EE30, (void *)finale_redessiner);
    hook(0x00416100, (void *)heros_construire);
    hook(0x00416130, (void *)heros_supprimer);
    hook(0x00416160, (void *)heros_preparer);
    hook(0x004161F0, (void *)heros_rejouir);
    hook(0x00416200, (void *)heros_saut);
    hook(0x004161C0, (void *)heros_image);
}
