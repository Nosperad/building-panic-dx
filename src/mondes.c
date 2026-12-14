/* =====================================================================
 *  Scènes des 5 mondes (décor et événements propres à chaque monde) - réécriture
 * =====================================================================
 *  Chaque monde a sa scène de partie, dérivée de la scène commune (partie.c) :
 *    monde 1 (0x42FD78) : décor seul
 *    monde 2 (0x42FDB0) : chutes de caisses (avec tremblement d'annonce)
 *    monde 3 (0x42FDE8) : vols d'oiseaux, ennemis volants qui lâchent des objets
 *    monde 4 (0x42FE20) : bords dangereux (on peut tomber), chariots, ennemis volants
 *    monde 5 (0x42FE58) : vent qui pousse tout le monde, rafales annoncées
 *  Le décor animé est en 0x9C0 ; les objets propres au monde à partir de 0xAA0.
 *  Les minuteurs des événements dépendent du niveau dans le monde (tables du jeu).
 */
#include "objet_base.h"


typedef void *(THISCALL *M0p)(void *);

static void (*const erreur)(int, int, const char *) = (void (*)(int, int, const char *))0x00406A60;
static uint32_t tirage(void) { uint32_t r = (uint32_t)hasard(); return r + bp_temps(); }

#define SONS(s)       F(void *, s, 0xA98)
#define DECOR(s)      F(void *, s, 0x9C0)
#define NIVEAU_OBJ(s) F(uint8_t *, s, 0xA9C)
#define SPECIAL(s)    (PARTIE(s)[9] & 2)                 /* mode spécial (option 0x200) */

/* niveau dans le monde (en mode spécial, toujours la table n° 6) */
static unsigned niv(uint8_t *s) { uint8_t *p = PARTIE(s); return (p[9] & 2) ? 6 : F(uint16_t, p, 6); }
static int minuteur_fini(uint8_t *s) { int t = F(int, s, 0x18); return t == 0 || t < 0; }

static void lancer(void *o, int x, int y, uint32_t a) { ((M3)VT(o)[5])(o, (uint32_t)x, (uint32_t)y, a); }
static void son(uint8_t *s, int n, int x) { ((M2)VT(SONS(s))[1])(SONS(s), (uint32_t)n, (uint32_t)x); }
static void pal_anim_ajouter(uint8_t *s, uint32_t a) { jeu_pal_anim_ajouter(s, a); }
static void pal_anim_retirer(uint8_t *s, uint32_t a) { jeu_pal_anim_retirer(s, a, 0); }
static int echec(int code, int n) { erreur(code, n, (const char *)0x004533F8); return 0; }
#define DETRUIRE(off) do { void *o_ = F(void *, s, off); if (o_) { detruire(o_); F(void *, s, off) = NULL; } } while (0)
#define DESACTIVER(off) do { void *o_ = F(void *, s, off); if (o_) desactiver(o_); } while (0)

/* méthodes communes (partie.c) appelées par leur adresse d'origine */
#define PARTIE_CONSTRUIRE(s, desc, a) ((void (THISCALL *)(void *, uint32_t, void *))0x0041F610)(s, desc, a)
#define PARTIE_DETRUIRE(s)     ((M0)0x0041F7A0)(s)
#define PARTIE_PREPARER(s)     ((M0)0x0041E970)(s)
#define PARTIE_DEPART(s)       ((M0)0x0041F810)(s)
#define PARTIE_JEU(s)          ((M0)0x0041F920)(s)
#define PARTIE_FINI(s)         ((M0)0x0041F9D0)(s)
#define PARTIE_A_TERRE(s)      ((M0)0x0041FA30)(s)
#define PARTIE_TOUT_ARRETER(s) ((M0)0x0041F590)(s)
#define EN_PAUSE(s)            F(int, s, 0x14)

/* le décor animé du monde (0x403220), avec son jeu d'animations selon le niveau */
static int creer_decor(uint8_t *s, uint32_t img_off, const uint32_t *tables, int code) {
    void *o = nouveau(0x4C);
    if (o) jeu_decor_construire(o, s, IMG(s, img_off), tables[niv(s)]);
    DECOR(s) = o;
    if (!o) return echec(code, 1);
    return 1;
}
static void lancer_decor(uint8_t *s) { jeu_objet_activer(DECOR(s)); }

/* ennemi volant qui lâche des objets (0x4111B0) : il dépose dans les objets bonus de la scène */
static void *creer_volant(uint8_t *s) {
    uint8_t *o = nouveau(0xD0);
    if (o) {
        ((void (THISCALL *)(void *, void *, void *, void *, void *))0x004111B0)(o, s, IMAGES(s), s + 0x918, SONS(s));
        F(uint8_t *, o, 0xA4) = s + 0x9A0;
        F(int, o, 0x8C) = 8;
    }
    return o;
}

/* =====================================================================
 *  Monde 1
 * ===================================================================== */

/* 0x41FB40 : décor */
static int __fastcall m1_creer(uint8_t *s) { return creer_decor(s, 0x9C, (const uint32_t *)0x00453340, 0x1F48); }

/* 0x41FE90 : mise en place (mondes 1, 2 et 5) */
static void __fastcall m_preparer(uint8_t *s) {
    PARTIE_PREPARER(s);
    lancer_decor(s);
}

/* 0x41FAB0 : constructeur */
static uint8_t *THISCALL m1_construire(uint8_t *s, void *a) {
    PARTIE_CONSTRUIRE(s, 0x00453470, a);
    VT(s) = (void **)0x0042FD78;
    m1_creer(s);
    m_preparer(s);
    return s;
}

/* 0x41FB10 : destruction (le destructeur est celui de la partie) */
static uint8_t *THISCALL m1_supprimer(uint8_t *s, uint32_t f) {
    PARTIE_DETRUIRE(s);
    if (f & 1) liberer(s);
    return s;
}

/* =====================================================================
 *  Monde 2 : caisses qui tombent
 *  0xAA0.. caisses [3]   0xAAC compte à rebours   0xAB0 vague (0..3)
 * ===================================================================== */

/* 0x41FD30 : décor et caisses */
static int __fastcall m2_creer(uint8_t *s) {
    if (!creer_decor(s, 0xA0, (const uint32_t *)0x00453360, 0x1F49)) return 0;
    for (int i = 0; i < 3; i++) {
        void *o = nouveau(0x7C);
        if (o) ((void (THISCALL *)(void *, void *, void *, void *, void *))0x00411560)(o, s, IMG(s, 0x80), s + 0x918, SONS(s));
        F(void *, s, 0xAA0 + i * 4) = o;
        if (!o) return echec(0x1F49, 2);
    }
    return 1;
}

/* 0x41FC10 : constructeur */
static uint8_t *THISCALL m2_construire(uint8_t *s, void *a) {
    PARTIE_CONSTRUIRE(s, 0x00453870, a);
    F(int, s, 0xAAC) = 0;
    F(uint16_t, s, 0xAB0) = 0;
    VT(s) = (void **)0x0042FDB0;
    F(void *, s, 0xAA0) = F(void *, s, 0xAA4) = F(void *, s, 0xAA8) = NULL;
    m2_creer(s);
    m_preparer(s);
    return s;
}

/* 0x41FCB0 : destructeur */
static void __fastcall m2_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FDB0;
    for (int i = 0; i < 3; i++) DETRUIRE(0xAA0 + i * 4);
    PARTIE_DETRUIRE(s);
}
static uint8_t *THISCALL m2_supprimer(uint8_t *s, uint32_t f) {   /* 0x41FC90 */
    m2_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x41FEB0 : départ du niveau : premier compte à rebours */
static void __fastcall m2_depart(uint8_t *s) {
    PARTIE_DEPART(s);
    if (!minuteur_fini(s)) return;
    F(uint16_t, s, 0xAB0) = 0;
    F(int, s, 0xAAC) = ((const int *)0x0045B268)[niv(s)];
}

/* 0x420090 : fait tomber une caisse (s'il en reste une libre) */
static void THISCALL m2_lacher_caisse(uint8_t *s, int x, int y) {
    for (int i = 0; i < 3; i++) {
        uint8_t *c = F(uint8_t *, s, 0xAA0 + i * 4);
        if (ACTIF(c)) continue;
        uint32_t sorte = tirage() % 3;
        ((M3)0x00411720)(F(void *, s, 0xAA0 + i * 4), (uint32_t)x, (uint32_t)y, sorte);
        son(s, 6, x);
        return;
    }
}

/* 0x41FF60 : chute de caisses : tremblement d'annonce, puis une vague de caisses
 * (au-dessus d'une colonne fixe ou du joueur visé) */
static void __fastcall m2_caisses(uint8_t *s) {
    int deux = (OPTIONS(PARTIE(s)) & 0x202) != 0;
    if (--F(int, s, 0xAAC) != 0) {
        if (F(int, s, 0xAAC) == 0x3C) {
            son(s, 4, 0x140);
            ((M2)0x00402920)(s, 0x3C, 2);                              /* tremblement */
        }
        return;
    }
    for (int k = 0; k < (int)((const uint16_t *)0x0045B248)[niv(s) + deux * 7]; k++) {
        int x = ((const int *)0x0045B288)[F(uint16_t, s, 0xAB0) + (k + deux * 3) * 4];
        if (x == 0xFFFF) x = F(int, JOUEUR(s, k), 0x14);              /* au-dessus du joueur */
        m2_lacher_caisse(s, x, -0x10);
    }
    if (++F(uint16_t, s, 0xAB0) >= 4) F(uint16_t, s, 0xAB0) = 0;
    F(int, s, 0xAAC) = ((const int *)0x0045B268)[niv(s)];
}

/* 0x41FF10 : jeu */
static void __fastcall m2_jeu(uint8_t *s) {
    PARTIE_JEU(s);
    if (EN_PAUSE(s)) return;
    uint8_t *n = NIVEAU_OBJ(s);
    if (((M0p)VT(n)[6])(n)) {                                         /* le boss, s'il y en a un */
        n = NIVEAU_OBJ(s);
        uint8_t *b = ((M0p)VT(n)[6])(n);
        if (F(uint8_t *, b, 0x4C)[9] & 0x10) F(int, s, 0xAAC) = 1;     /* il déclenche une chute tout de suite */
    }
    m2_caisses(s);
}

/* 0x420100 : tout arrêter */
static void __fastcall m2_tout_arreter(uint8_t *s) {
    PARTIE_TOUT_ARRETER(s);
    for (int i = 0; i < 3; i++) DESACTIVER(0xAA0 + i * 4);
}

/* =====================================================================
 *  Monde 3 : oiseaux et ennemis volants
 *  0xAA0.. ennemis volants [2]   0xAA8.. ? [3]   0xAB4.. oiseaux [3]
 *  0xAC0 compte à rebours des ennemis volants   0xAC4 compte à rebours des oiseaux
 * ===================================================================== */

/* 0x4202B0 : décor et objets */
static int __fastcall m3_creer(uint8_t *s) {
    if (!creer_decor(s, 0xA4, (const uint32_t *)0x00453380, 0x1F4A)) return 0;
    for (int i = 0; i < 3; i++) {
        void *o = nouveau(0x7C);
        if (o) ((void (THISCALL *)(void *, void *, void *, void *))0x004141B0)(o, s, IMAGES(s), SONS(s));
        F(void *, s, 0xAA8 + i * 4) = o;
        if (!o) return echec(0x1F4A, 2);
    }
    for (int i = 0; i < 3; i++) {
        void *o = nouveau(0x80);
        if (o) ((void (THISCALL *)(void *, void *, void *, void *, void *))0x0040D980)(o, s, IMAGES(s), SONS(s), s + 0x918);
        F(void *, s, 0xAB4 + i * 4) = o;
        if (!o) return echec(0x1F4A, 3);
    }
    if (!SPECIAL(s))
        for (int i = 0; i < 2; i++)
            if (!(F(void *, s, 0xAA0 + i * 4) = creer_volant(s))) return echec(0x1F4A, 4);
    return 1;
}

/* 0x420540 : mise en place */
static void __fastcall m3_preparer(uint8_t *s) {
    PARTIE_PREPARER(s);
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) JOUEUR(s, j)[0x6D] = 1;
    for (int k = 0; k < 3; k++) {
        const uint8_t *e = (const uint8_t *)0x0045B328 + (niv(s) * 3 + k) * 12;   /* x, y, sorte */
        lancer(F(void *, s, 0xAA8 + k * 4), *(const int *)e, *(const int *)(e + 4), *(const uint16_t *)(e + 8));
    }
    lancer_decor(s);
}

/* 0x420130 : constructeur */
static uint8_t *THISCALL m3_construire(uint8_t *s, void *a) {
    PARTIE_CONSTRUIRE(s, 0x00453C70, a);
    F(int, s, 0xAC0) = F(int, s, 0xAC4) = 0;
    VT(s) = (void **)0x0042FDE8;
    for (int i = 0; i < 8; i++) F(void *, s, 0xAA0 + i * 4) = NULL;
    m3_creer(s);
    m3_preparer(s);
    return s;
}

/* 0x4201F0 : destructeur */
static void __fastcall m3_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FDE8;
    for (int i = 0; i < 3; i++) DETRUIRE(0xAB4 + i * 4);
    for (int i = 0; i < 3; i++) DETRUIRE(0xAA8 + i * 4);
    for (int i = 0; i < 2; i++) DETRUIRE(0xAA0 + i * 4);
    PARTIE_DETRUIRE(s);
}
static uint8_t *THISCALL m3_supprimer(uint8_t *s, uint32_t f) {   /* 0x4201D0 */
    m3_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* comptes à rebours de départ (mondes 3 et 4) : le second événement est décalé
 * d'une demi-période du premier */
static void comptes_depart(uint8_t *s, const int *periode1, const int *periode2) {
    F(int, s, 0xAC4) = periode1[niv(s)];
    int t = periode2[niv(s)];
    F(int, s, 0xAC0) = t;
    if (t != -1) F(int, s, 0xAC0) = (int)((uint32_t)periode1[niv(s)] >> 1) + t;
}

/* 0x420670 : départ du niveau */
static void __fastcall m3_depart(uint8_t *s) {
    PARTIE_DEPART(s);
    if (minuteur_fini(s)) comptes_depart(s, (const int *)0x0045B2E8, (const int *)0x0045B308);
}

/* 0x420740 : vol d'oiseaux (formation tirée au hasard) */
static void __fastcall m3_oiseaux(uint8_t *s) {
    if (--F(int, s, 0xAC4) != 0) {
        if (F(int, s, 0xAC4) == 0x1E) son(s, 0x13, 0x140);           /* on les entend arriver */
        return;
    }
    const uint8_t *t;
    unsigned n = niv(s);
    if (n == 0)      t = (const uint8_t *)0x0045B428 + (tirage() & 5) * 24;
    else if (n <= 3) t = (const uint8_t *)0x0045B4B8 + (tirage() & 5) * 24;
    else if (n <= 6) t = (const uint8_t *)0x0045B548 + (tirage() & 5) * 24;
    else             t = s;                                           /* (jamais atteint) */
    for (int k = 0; k < 3; k++, t += 8) {
        uint16_t sorte = *(const uint16_t *)(t + 4);
        if (!sorte) continue;
        uint8_t *o = F(uint8_t *, s, 0xAB4 + k * 4);
        lancer(o, *(const int *)t, -0x40, sorte);
        F(uint16_t, F(uint8_t *, s, 0xAB4 + k * 4), 0x7E) = (uint16_t)(k * 30);   /* départs décalés */
    }
    F(int, s, 0xAC4) = ((const int *)0x0045B2E8)[niv(s)];
}

/* 0x420980 / 0x4211F0 : fait entrer un ennemi volant (s'il en reste un libre) */
static void volant_entrer(uint8_t *s, int nb, int x, uint32_t sorte) {
    for (int i = 0; i < nb; i++) {
        uint8_t *o = F(uint8_t *, s, 0xAA0 + i * 4);
        if (ACTIF(o)) continue;
        lancer(o, x, ((const int *)0x00457388)[sorte & 0xFFFF], sorte);
        return;
    }
}
static void THISCALL m3_volant_entrer(uint8_t *s, int x, uint32_t sorte) { volant_entrer(s, 2, x, sorte); }
static void THISCALL m4_volant_entrer(uint8_t *s, int x, uint32_t sorte) { volant_entrer(s, 4, x, sorte); }

/* entrées d'ennemis volants : n paires (x, sorte) tirées d'une table */
static void volants(uint8_t *s, void (THISCALL *entrer)(uint8_t *, int, uint32_t), const uint8_t *t, int n) {
    for (int k = 0; k < n; k++, t += 8) entrer(s, *(const int *)t, *(const uint16_t *)(t + 4));
}

/* 0x420890 : ennemis volants (niveaux 3 et 4 du monde) */
static void __fastcall m3_volants(uint8_t *s) {
    if (--F(int, s, 0xAC0) != 0) {
        if (F(int, s, 0xAC0) == 0x3C) son(s, 0xF, 0x140);
        return;
    }
    uint32_t r = tirage() & 7;
    unsigned n = niv(s);
    if (n == 3)      volants(s, m3_volant_entrer, (const uint8_t *)0x0045AC20 + r * 16, 2);
    else if (n == 4) volants(s, m3_volant_entrer, (const uint8_t *)0x0045ACA0 + r * 16, 2);
    F(int, s, 0xAC0) = ((const int *)0x0045B308)[niv(s)];
}

/* 0x420710 : jeu */
static void __fastcall m3_jeu(uint8_t *s) {
    PARTIE_JEU(s);
    if (EN_PAUSE(s)) return;
    m3_oiseaux(s);
    if (!SPECIAL(s)) m3_volants(s);
}

/* 0x4209D0 : tout arrêter */
static void __fastcall m3_tout_arreter(uint8_t *s) {
    PARTIE_TOUT_ARRETER(s);
    for (int i = 0; i < 2; i++) DESACTIVER(0xAA0 + i * 4);
    for (int i = 0; i < 3; i++) DESACTIVER(0xAA8 + i * 4);
    for (int i = 0; i < 3; i++) DESACTIVER(0xAB4 + i * 4);
}

/* =====================================================================
 *  Monde 4 : bords de l'immeuble, chariots, ennemis volants
 *  0xAA0.. ennemis volants [4]   0xAB0.. ? [2]   0xAB8.. chariots [2]
 *  0xAC0 compte à rebours des ennemis volants   0xAC4 compte à rebours des chariots
 * ===================================================================== */

/* 0x420C20 : décor et objets */
static int __fastcall m4_creer(uint8_t *s) {
    if (!creer_decor(s, 0xA8, (const uint32_t *)0x004533A0, 0x1F4B)) return 0;
    for (int i = 0; i < 2; i++) {
        void *o = nouveau(0x6C);
        if (o) jeu_anime_construire(o, s, IMG(s, 0xF8), 0x0043D408, 0);
        F(void *, s, 0xAB0 + i * 4) = o;
        if (!o) return echec(0x1F4B, 2);
        ((M1)VT(o)[1])(o, 3);
    }
    for (int i = 0; i < 2; i++) {
        void *o = nouveau(0x84);
        if (o) ((void (THISCALL *)(void *, void *, void *, void *, void *))0x0040E150)(o, s, IMG(s, 0x100), SONS(s), s + 0x918);
        F(void *, s, 0xAB8 + i * 4) = o;
        if (!o) return echec(0x1F4B, 3);
    }
    if (!SPECIAL(s))
        for (int i = 0; i < 4; i++)
            if (!(F(void *, s, 0xAA0 + i * 4) = creer_volant(s))) return echec(0x1F4B, 4);
    return 1;
}

/* 0x420EC0 : mise en place */
static void __fastcall m4_preparer(uint8_t *s) {
    PARTIE_PREPARER(s);
    lancer_decor(s);
    for (int k = 0; k < 2; k++) lancer(F(void *, s, 0xAB0 + k * 4), ((const int *)0x0045B5D8)[k], 0xF0, 0);
    pal_anim_ajouter(s, 0x00455D68);
}

/* 0x420A40 : constructeur */
static uint8_t *THISCALL m4_construire(uint8_t *s, void *a) {
    PARTIE_CONSTRUIRE(s, 0x00454070, a);
    F(int, s, 0xAC4) = 0;
    VT(s) = (void **)0x0042FE20;
    for (int i = 0; i < 8; i++) F(void *, s, 0xAA0 + i * 4) = NULL;
    m4_creer(s);
    m4_preparer(s);
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++)
        ((M1)0x00414E40)(JOUEUR(s, j), (uint32_t)IMAGES(s));
    return s;
}

/* 0x420B50 : destructeur */
static void __fastcall m4_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FE20;
    pal_anim_retirer(s, 0x00455D68);
    for (int i = 0; i < 2; i++) DETRUIRE(0xAB8 + i * 4);
    for (int i = 0; i < 2; i++) DETRUIRE(0xAB0 + i * 4);
    for (int i = 0; i < 4; i++) DETRUIRE(0xAA0 + i * 4);
    PARTIE_DETRUIRE(s);
}
static uint8_t *THISCALL m4_supprimer(uint8_t *s, uint32_t f) {   /* 0x420B30 */
    m4_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x420F10 : départ du niveau */
static void __fastcall m4_depart(uint8_t *s) {
    PARTIE_DEPART(s);
    if (minuteur_fini(s)) comptes_depart(s, (const int *)0x0045B5F0, (const int *)0x0045B610);
}

/* 0x421240 : les chariots passent */
static void __fastcall m4_chariots(uint8_t *s) {
    for (int k = 0; k < 2; k++) {
        uint8_t *o = F(uint8_t *, s, 0xAB8 + k * 4);
        lancer(o, ((const int *)0x0045B5E0)[k], -0x10, 0);
        uint8_t c = ((const uint8_t *)0x0045B5E8)[k];
        uint8_t *corps = F(uint8_t *, F(uint8_t *, s, 0xAB8 + k * 4), 0x64);
        if (corps) corps[0x38] = c;
    }
}

/* 0x4210E0 : ennemis volants (niveaux 1, 3 et 4 du monde) */
static void __fastcall m4_volants(uint8_t *s) {
    if (--F(int, s, 0xAC0) != 0) {
        if (F(int, s, 0xAC0) == 0x3C) son(s, 0xF, 0x140);
        return;
    }
    uint32_t r = tirage() & 7;
    unsigned n = niv(s);
    if (n == 1)      volants(s, m4_volant_entrer, (const uint8_t *)0x0045AC20 + r * 16, 2);
    else if (n == 3) volants(s, m4_volant_entrer, (const uint8_t *)0x0045ACA0 + r * 16, 2);
    else if (n == 4) volants(s, m4_volant_entrer, (const uint8_t *)0x0045AD20 + r * 32, 4);
    F(int, s, 0xAC0) = ((const int *)0x0045B610)[niv(s)];
}

/* 0x420FB0 : jeu : un joueur trop près du bord risque la chute */
static void __fastcall m4_jeu(uint8_t *s) {
    PARTIE_JEU(s);
    if (EN_PAUSE(s)) return;
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) {
        uint8_t *jo = JOUEUR(s, j);
        if (!ACTIF(jo) || F(int, jo, 0x78) || J_ETAT(jo) == 8 || J_BONUS(jo) == 4) continue;
        int x = F(int, jo, 0x14);
        if (x < 0x20) {
            if (jeu_joueur_capture(jo, 0x10, 1)) son(s, 0x18, 0x20);
        } else if (x > 0x260) {
            if (jeu_joueur_capture(jo, 0x20, 1)) son(s, 0x18, 0x260);
        }
    }
    if (--F(int, s, 0xAC4) == 0) {
        m4_chariots(s);
        F(int, s, 0xAC4) = ((const int *)0x0045B5F0)[niv(s)];
    }
    if (!SPECIAL(s)) m4_volants(s);
}

/* 0x421290 : tout arrêter */
static void __fastcall m4_tout_arreter(uint8_t *s) {
    PARTIE_TOUT_ARRETER(s);
    pal_anim_retirer(s, 0x00455D68);
    for (int i = 0; i < 4; i++) DESACTIVER(0xAA0 + i * 4);
    for (int i = 0; i < 2; i++) DESACTIVER(0xAB0 + i * 4);
    for (int i = 0; i < 2; i++) DESACTIVER(0xAB8 + i * 4);
}

/* =====================================================================
 *  Monde 5 : le vent
 *  0xAA0.. ennemis à pousser [0xBA0]   0xBA4.. rafales visibles [2]   0xBAC compte à rebours
 * ===================================================================== */
#define VENT ((const double *)0x0045B630)                 /* [étage + 4 * (sens + 2 * niveau)] */

/* 0x421480 : décor et rafales */
static int __fastcall m5_creer(uint8_t *s) {
    if (!creer_decor(s, 0xAC, (const uint32_t *)0x004533C0, 0x1F4C)) return 0;
    for (int i = 0; i < 2; i++) {
        void *o = nouveau(0x8C);
        if (o) ((void (THISCALL *)(void *, void *, void *, void *, void *))0x00412270)(o, s, IMG(s, 0x11C), SONS(s), s + 0x918);
        F(void *, s, 0xBA4 + i * 4) = o;
        if (!o) return echec(0x1F4C, 2);
    }
    return 1;
}

/* 0x421300 : constructeur : relève tous les ennemis du niveau pour le vent */
static uint8_t *THISCALL m5_construire(uint8_t *s, void *a) {
    PARTIE_CONSTRUIRE(s, 0x00454470, a);
    F(int, s, 0xBAC) = 0;
    VT(s) = (void **)0x0042FE58;
    m5_creer(s);
    m_preparer(s);
    F(int, s, 0xBA0) = 0;
    for (int off = 8; off < 0x88; off += 4) {
        void *e = F(void *, NIVEAU_OBJ(s), off);
        if (e) F(void *, s, 0xAA0 + F(int, s, 0xBA0)++ * 4) = e;
    }
    return s;
}

/* 0x4213D0 : destructeur */
static void __fastcall m5_detruire(uint8_t *s) {
    VT(s) = (void **)0x0042FE58;
    pal_anim_retirer(s, ((const uint32_t *)0x0045B7F0)[niv(s)]);
    pal_anim_retirer(s, 0x00456060);
    for (int i = 0; i < 2; i++) DETRUIRE(0xBA4 + i * 4);
    PARTIE_DETRUIRE(s);
}
static uint8_t *THISCALL m5_supprimer(uint8_t *s, uint32_t f) {   /* 0x4213B0 */
    m5_detruire(s);
    if (f & 1) liberer(s);
    return s;
}

/* 0x4215E0 : départ du niveau */
static void __fastcall m5_depart(uint8_t *s) {
    PARTIE_DEPART(s);
    if (!minuteur_fini(s)) return;
    pal_anim_ajouter(s, ((const uint32_t *)0x0045B7F0)[niv(s)]);
    pal_anim_ajouter(s, 0x00456060);
    F(int, s, 0xBAC) = ((const int *)0x0045B810)[niv(s)];
}

/* étage d'un joueur : en saut (état 2) on compte l'étage du dessous */
static unsigned etage_joueur(uint8_t *jo) {
    unsigned e = J_ETAGE(jo);
    if (F(uint16_t, F(uint8_t *, jo, 0x4C), 8) == 2) e--;
    return e & 0xFFFF;
}

/* pousse un objet : sa position (en virgule flottante, dans son corps physique) avance
 * de la force du vent à son étage */
static void pousser(uint8_t *o, int indice) {
    uint8_t *corps = F(uint8_t *, o, 0x28);
    double x = F(double, corps, 0x10) + VENT[indice];
    if (corps) {
        F(double, corps, 0x10) = x;
        F(int, F(uint8_t *, corps, 8), 0x14) = (int)x;
    } else F(int, o, 0x14) = (int)x;
}

/* 0x421720 : le vent pousse joueurs, ennemis et objets bonus */
static void __fastcall m5_vent(uint8_t *s) {
    uint32_t sens = 0;                                        /* sens du vent : donné par le boss s'il y en a un */
    uint8_t *n = NIVEAU_OBJ(s);
    if (((M0p)VT(n)[6])(n)) { n = NIVEAU_OBJ(s); sens = F(uint16_t, ((M0p)VT(n)[6])(n), 0x70); }
    sens &= 0xFFFF;
    for (int j = 0; j < NB_JOUEURS(PARTIE(s)); j++) {
        uint8_t *jo = JOUEUR(s, j);
        if (!ACTIF(jo) || J_PHASE(jo)) continue;
        pousser(jo, (int)(etage_joueur(jo) + 4 * (sens + 2 * niv(s))));
    }
    for (int i = 0; i < F(int, s, 0xBA0); i++) {
        uint8_t *e = F(uint8_t *, s, 0xAA0 + i * 4);
        if (!ACTIF(e) || F(int, e, 0x78)) continue;
        pousser(e, (int)(F(uint16_t, e, 0x72) + 4 * (sens + 2 * niv(s))));
    }
    for (int i = 0; i < 8; i++) {
        uint8_t *o = F(uint8_t *, s, 0x9A0 + i * 4);
        if (!ACTIF(o)) continue;
        if ((int)F(double, F(uint8_t *, o, 0x64), 0x30) != 0) continue;     /* seulement les objets posés */
        pousser(o, (int)(F(uint16_t, o, 0x6A) + 4 * (sens + 2 * niv(s))));
    }
}

/* 0x421960 : rafale visible */
static void __fastcall m5_rafale(uint8_t *s) {
    const uint16_t *t = (const uint16_t *)0x00457290 + (tirage() & 7) * 2;
    for (int k = 0; k < 2; k++) lancer(F(void *, s, 0xBA4 + k * 4), 0, -0x20, (uint16_t)(t[k] | 0x10));
}

/* 0x421670 : jeu */
static void __fastcall m5_jeu(uint8_t *s) {
    PARTIE_JEU(s);
    if (EN_PAUSE(s)) return;
    m5_vent(s);
    if (--F(int, s, 0xBAC) != 0) return;
    m5_rafale(s);
    F(int, s, 0xBAC) = ((const int *)0x0045B810)[niv(s)];
}

/* 0x4216E0 / 0x421700 : le vent souffle encore en fin de niveau */
static void __fastcall m5_fini(uint8_t *s) { PARTIE_FINI(s); m5_vent(s); }
static void __fastcall m5_a_terre(uint8_t *s) { PARTIE_A_TERRE(s); m5_vent(s); }

/* 0x4219B0 : tout arrêter */
static void __fastcall m5_tout_arreter(uint8_t *s) {
    PARTIE_TOUT_ARRETER(s);
    pal_anim_retirer(s, ((const uint32_t *)0x0045B7F0)[niv(s)]);
    pal_anim_retirer(s, 0x00456060);
    for (int i = 0; i < 2; i++) DESACTIVER(0xBA4 + i * 4);
}

void mondes_install(void (*hook)(uint32_t, void *)) {
    hook(0x0041FB40, (void *)m1_creer);
    hook(0x0041FE90, (void *)m_preparer);
    hook(0x0041FAB0, (void *)m1_construire);
    hook(0x0041FB10, (void *)m1_supprimer);
    hook(0x0041FD30, (void *)m2_creer);
    hook(0x0041FC10, (void *)m2_construire);
    hook(0x0041FCB0, (void *)m2_detruire);
    hook(0x0041FC90, (void *)m2_supprimer);
    hook(0x0041FEB0, (void *)m2_depart);
    hook(0x00420090, (void *)m2_lacher_caisse);
    hook(0x0041FF60, (void *)m2_caisses);
    hook(0x0041FF10, (void *)m2_jeu);
    hook(0x00420100, (void *)m2_tout_arreter);
    hook(0x004202B0, (void *)m3_creer);
    hook(0x00420540, (void *)m3_preparer);
    hook(0x00420130, (void *)m3_construire);
    hook(0x004201F0, (void *)m3_detruire);
    hook(0x004201D0, (void *)m3_supprimer);
    hook(0x00420670, (void *)m3_depart);
    hook(0x00420740, (void *)m3_oiseaux);
    hook(0x00420980, (void *)m3_volant_entrer);
    hook(0x004211F0, (void *)m4_volant_entrer);
    hook(0x00420890, (void *)m3_volants);
    hook(0x00420710, (void *)m3_jeu);
    hook(0x004209D0, (void *)m3_tout_arreter);
    hook(0x00420C20, (void *)m4_creer);
    hook(0x00420EC0, (void *)m4_preparer);
    hook(0x00420A40, (void *)m4_construire);
    hook(0x00420B50, (void *)m4_detruire);
    hook(0x00420B30, (void *)m4_supprimer);
    hook(0x00420F10, (void *)m4_depart);
    hook(0x00421240, (void *)m4_chariots);
    hook(0x004210E0, (void *)m4_volants);
    hook(0x00420FB0, (void *)m4_jeu);
    hook(0x00421290, (void *)m4_tout_arreter);
    hook(0x00421480, (void *)m5_creer);
    hook(0x00421300, (void *)m5_construire);
    hook(0x004213D0, (void *)m5_detruire);
    hook(0x004213B0, (void *)m5_supprimer);
    hook(0x004215E0, (void *)m5_depart);
    hook(0x00421720, (void *)m5_vent);
    hook(0x00421960, (void *)m5_rafale);
    hook(0x00421670, (void *)m5_jeu);
    hook(0x004216E0, (void *)m5_fini);
    hook(0x00421700, (void *)m5_a_terre);
    hook(0x004219B0, (void *)m5_tout_arreter);
}
