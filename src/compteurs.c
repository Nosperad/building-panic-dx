/* =====================================================================
 *  Compteurs et textes affichés avec des tuiles - réécriture
 * =====================================================================
 *  Tous dérivent du décor en mosaïque (decors.c) : chaque chiffre/lettre est une tuile
 *  recopiée dans la surface du décor seulement quand sa valeur change.
 *  - Compteur à 2 chiffres (0x42F178) : 0x4C valeur (0..99), 0x4E valeur affichée,
 *    0x50 clignote, 0x54 caché, 0x58 minuteur de clignotement, 0x5C zéros de tête masqués,
 *    0x60 « un chiffre significatif a déjà été écrit ».
 *  - Score à 8 chiffres (0x42F1C8) : 0x4C valeur (0..99 999 999), 0x50 affichée,
 *    0x54 clignote, 0x58 caché, 0x5C minuteur, 0x60 zéros masqués, 0x64 chiffre écrit.
 *  - Nom à 8 lettres (0x42F1A0, saisie du classement) : 0x4C 8 caractères
 *    (0-9 chiffres, 10-37 lettres et signes), 0x5C les 8 affichés, 0x6C clignote, 0x70 caché,
 *    0x74 minuteur.
 *  - Chronomètre « minutes:secondes » (0x42F228), voir plus bas.
 */
#include "objet_base.h"
#include <windows.h>



#define DESC(o)   F(int *, o, 0x34)

static void decor_construire(void *o, void *s, void *img, const void *desc) {
    ((void *(THISCALL *)(void *, void *, void *, const void *))0x00403220)(o, s, img, desc);
}
static void decor_detruire(void *o)   { ((M0)0x004032D0)(o); }
static void decor_activer(void *o)    { ((M0)0x00403350)(o); }
static void decor_bouger(void *o)     { ((M0)0x00403510)(o); }
static int  decor_dessiner(void *o)   { return ((M0i)0x00403520)(o); }
static int  tuile(void *o, uint32_t n, RECT *r) {
    return ((int (THISCALL *)(void *, uint32_t, RECT *))0x00403740)(o, n, r);
}

/* Écrit les chiffres de « valeur » (un par tuile, de gauche à droite).
 * Si « masquer » est vrai, les zéros de tête deviennent la tuile vide n° 10
 * (le dernier chiffre est toujours écrit). */
static void ecrire_chiffres(uint8_t *o, uint32_t valeur, const uint32_t *div, int n,
                            int masquer, uint8_t *ecrit) {
    *ecrit = 0;
    for (int i = 0; i < n; i++) {
        int t = DESC(o)[2];
        RECT r = { i * t, 0, i * t + t, t };
        uint32_t c = valeur / div[i];
        valeur %= div[i];
        if (masquer && !*ecrit && c == 0 && i != n - 1) tuile(o, 10, &r);
        else { *ecrit = 1; tuile(o, c, &r); }
    }
}
static const uint32_t DIV2[2] = { 10, 1 };                       /* table 0x456158 */
static const uint32_t DIV8[8] = { 10000000, 1000000, 100000, 10000, 1000, 100, 10, 1 };   /* 0x456680 */

/* clignotement : bascule « caché » toutes les 16 images */
static void clignoter(uint8_t *o, int o_clig, int o_cache, int o_mint) {
    if (!F(int, o, o_clig)) return;
    if (++F(int16_t, o, o_mint) > 15) {
        F(int16_t, o, o_mint) = 0;
        F(int, o, o_cache) = !F(int, o, o_cache);
    }
}

/* =====================================================================
 *  Compteur à 2 chiffres
 * ===================================================================== */

/* 0x403F80 : constructeur (scène, image, zéros de tête masqués) */
static uint8_t *THISCALL cpt2_construire(uint8_t *o, void *s, void *img, uint32_t masquer) {
    decor_construire(o, s, img, (const void *)0x00456210);
    F(uint16_t, o, 0x4E) = 0xFFFF;
    F(uint16_t, o, 0x4C) = 0;
    F(int, o, 0x50) = F(int, o, 0x54) = 0;
    F(uint16_t, o, 0x58) = 0;
    F(uint32_t, o, 0x5C) = masquer;
    o[0x60] = 0;
    VT(o) = (void **)0x0042F178;
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 4;
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall cpt2_detruire(uint8_t *o) { VT(o) = (void **)0x0042F178; decor_detruire(o); }  /* 0x404000 */
static uint8_t *THISCALL cpt2_supprimer(uint8_t *o, uint32_t f) {      /* 0x403FE0 */
    cpt2_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x404010 : à l'activation */
static void __fastcall cpt2_activer(uint8_t *o) {
    decor_activer(o);
    F(uint16_t, o, 0x4E) = 0xFFFF;
    F(uint16_t, o, 0x4C) = 0;
    F(int, o, 0x50) = F(int, o, 0x54) = 0;
    F(uint16_t, o, 0x58) = 0;
}
/* 0x404040 : une image */
static void __fastcall cpt2_image(uint8_t *o) {
    decor_bouger(o);
    int16_t v = F(int16_t, o, 0x4C);
    if (v < 0) F(uint16_t, o, 0x4C) = 0;
    else if (v > 99) F(uint16_t, o, 0x4C) = 99;
    clignoter(o, 0x50, 0x54, 0x58);
    if (F(uint16_t, o, 0x4C) != F(uint16_t, o, 0x4E)) {
        ecrire_chiffres(o, F(uint16_t, o, 0x4C), DIV2, 2, F(int, o, 0x5C), o + 0x60);
        F(uint16_t, o, 0x4E) = F(uint16_t, o, 0x4C);
    }
}
/* 0x404140 : dessin (sauf pendant la phase cachée du clignotement) */
static int __fastcall cpt2_dessiner(uint8_t *o) { return F(int, o, 0x54) ? 1 : decor_dessiner(o); }
/* 0x404160 : redessine tout (après la perte de l'écran) */
static int __fastcall cpt2_rafraichir(uint8_t *o) {
    if (!ACTIF(o)) return 0;
    ((M0)VT(o)[3])(o);
    ecrire_chiffres(o, F(uint16_t, o, 0x4C), DIV2, 2, F(int, o, 0x5C), o + 0x60);
    F(uint16_t, o, 0x4E) = F(uint16_t, o, 0x4C);
    return 2;
}

/* =====================================================================
 *  Score à 8 chiffres
 * ===================================================================== */

/* 0x404630 : constructeur (scène, image, zéros de tête masqués) */
static uint8_t *THISCALL score_construire(uint8_t *o, void *s, void *img, uint32_t masquer) {
    decor_construire(o, s, img, (const void *)0x00456750);
    F(int, o, 0x50) = -1;
    F(int, o, 0x4C) = F(int, o, 0x54) = F(int, o, 0x58) = 0;
    F(uint16_t, o, 0x5C) = 0;
    F(uint32_t, o, 0x60) = masquer;
    o[0x64] = 0;
    VT(o) = (void **)0x0042F1C8;
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 4;
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall score_detruire(uint8_t *o) { VT(o) = (void **)0x0042F1C8; decor_detruire(o); }  /* 0x4046B0 */
static uint8_t *THISCALL score_supprimer(uint8_t *o, uint32_t f) {     /* 0x404690 */
    score_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x4046C0 : à l'activation */
static void __fastcall score_activer(uint8_t *o) {
    decor_activer(o);
    F(int, o, 0x50) = -1;
    F(int, o, 0x4C) = F(int, o, 0x54) = F(int, o, 0x58) = 0;
    F(uint16_t, o, 0x5C) = 0;
}
/* 0x4046E0 : une image */
static void __fastcall score_image(uint8_t *o) {
    decor_bouger(o);
    int32_t v = F(int32_t, o, 0x4C);
    if (v < 0) F(int, o, 0x4C) = 0;
    else if (v > 99999999) F(int, o, 0x4C) = 99999999;
    clignoter(o, 0x54, 0x58, 0x5C);
    if (F(int, o, 0x4C) != F(int, o, 0x50)) {
        ecrire_chiffres(o, F(uint32_t, o, 0x4C), DIV8, 8, F(int, o, 0x60), o + 0x64);
        F(int, o, 0x50) = F(int, o, 0x4C);
    }
}
/* 0x4047E0 : dessin */
static int __fastcall score_dessiner(uint8_t *o) { return F(int, o, 0x58) ? 1 : decor_dessiner(o); }
/* 0x404800 : redessine tout */
static int __fastcall score_rafraichir(uint8_t *o) {
    if (!ACTIF(o)) return 0;
    ((M0)VT(o)[3])(o);
    ecrire_chiffres(o, F(uint32_t, o, 0x4C), DIV8, 8, F(int, o, 0x60), o + 0x64);
    F(int, o, 0x50) = F(int, o, 0x4C);
    return 8;
}

/* =====================================================================
 *  Nom à 8 lettres
 * ===================================================================== */
#define CAR(o)  ((uint16_t *)((uint8_t *)(o) + 0x4C))
#define VU(o)   ((uint16_t *)((uint8_t *)(o) + 0x5C))

/* 0x4043B0 : constructeur */
static uint8_t *THISCALL nom_construire(uint8_t *o, void *s, void *img) {
    decor_construire(o, s, img, (const void *)0x00456658);
    VT(o) = (void **)0x0042F1A0;
    F(int, o, 0x6C) = F(int, o, 0x70) = 0;
    F(uint16_t, o, 0x74) = 0;
    for (int i = 0; i < 8; i++) VU(o)[i] = CAR(o)[i] = 0;
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 4;
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall nom_detruire(uint8_t *o) { VT(o) = (void **)0x0042F1A0; decor_detruire(o); }  /* 0x404430 */
static uint8_t *THISCALL nom_supprimer(uint8_t *o, uint32_t f) {       /* 0x404410 */
    nom_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x404440 : à l'activation */
static void __fastcall nom_activer(uint8_t *o) {
    decor_activer(o);
    F(int, o, 0x6C) = F(int, o, 0x70) = 0;
    F(uint16_t, o, 0x74) = 0;
}
/* 0x4045B0 : recopie les lettres qui ont changé */
static void __fastcall nom_ecrire(uint8_t *o) {
    for (int i = 0; i < 8; i++) {
        if (CAR(o)[i] == VU(o)[i]) continue;
        int t = DESC(o)[2];
        RECT r = { i * t, 0, i * t + t, t };
        tuile(o, CAR(o)[i], &r);
        VU(o)[i] = CAR(o)[i];
    }
}
/* 0x404460 : une image */
static void __fastcall nom_image(uint8_t *o) {
    clignoter(o, 0x6C, 0x70, 0x74);
    nom_ecrire(o);
}
/* 0x404490 : dessin */
static int __fastcall nom_dessiner(uint8_t *o) { return F(int, o, 0x70) ? 1 : decor_dessiner(o); }
/* 0x4044B0 : copie un nom entier */
static void THISCALL nom_poser(uint8_t *o, const uint16_t *n) { for (int i = 0; i < 8; i++) CAR(o)[i] = n[i]; }
/* 0x404590 : lit le nom */
static void THISCALL nom_lire(uint8_t *o, uint16_t *n) { for (int i = 0; i < 8; i++) n[i] = CAR(o)[i]; }
/* 0x4044D0 : pose un caractère (hors limites -> 0) */
static void THISCALL nom_caractere(uint8_t *o, uint32_t i, uint32_t c) {
    i &= 0xFFFF; c &= 0xFFFF;
    if (i >= 8) return;
    CAR(o)[i] = c < 38 ? c : 0;
}
/* 0x404510 : lettre suivante (après la dernière on revient au « A », n° 10) */
static void THISCALL nom_suivant(uint8_t *o, uint32_t i) {
    i &= 0xFFFF;
    if (i >= 8) return;
    uint16_t c = CAR(o)[i] + 1;
    CAR(o)[i] = c < 38 ? c : 10;
}
/* 0x404550 : lettre précédente (avant le « A » on passe au dernier signe, n° 37) */
static void THISCALL nom_precedent(uint8_t *o, uint32_t i) {
    i &= 0xFFFF;
    if (i >= 8) return;
    uint16_t c = CAR(o)[i] - 1;
    CAR(o)[i] = c > 9 ? c : 37;
}
/* 0x404610 : oublie ce qui est affiché (tout sera recopié, sauf les caractères n° 0) */
static void __fastcall nom_oublier(uint8_t *o) { for (int i = 0; i < 8; i++) VU(o)[i] = 0; }

/* =====================================================================
 *  Chronomètre « minutes:secondes » (0x42F228)
 * =====================================================================
 *  Champs : 0x4C temps en images (60 par seconde ; décalé de +59 pour arrondir à la
 *  seconde supérieure), 0x50 minutes, 0x54 secondes, 0x58/0x5C minutes/secondes affichées,
 *  0x60 temps écoulé, 0x64 arrêté (clignote), 0x68 caché (phase du clignotement),
 *  0x6C minuteur du clignotement, 0x70 sens (0 = compte à rebours, 1 = monte),
 *  0x74 toujours visible.
 *  Tuiles : M M : S S (les chiffres des secondes sont aux cases 3 et 4).
 */
#define CHRONO_MAX 0x34BBF        /* 59:59 + 59 images */

/* 0x405D50 : chiffre des dizaines (rang 0) ou des unités (rang 1) ; au-delà de 60 -> 0 */
static uint32_t THISCALL chrono_chiffre(void *o, uint32_t v, uint32_t rang) {
    (void)o;
    if (v > 60) return 0;
    return (rang & 0xFFFF) == 0 ? v / 10 : v % 10;
}
/* écrit deux chiffres à partir de la case « debut » */
static void chrono_ecrire(uint8_t *o, uint32_t v, int debut) {
    for (int i = 0; i < 2; i++) {
        int t = DESC(o)[2];
        RECT r = { (i + debut) * t, 0, (i + debut) * t + t, t };
        tuile(o, chrono_chiffre(o, v, i), &r);
    }
}
/* 0x405C50 : découpe le temps en minutes et secondes et recopie ce qui a changé */
static void __fastcall chrono_afficher(uint8_t *o) {
    uint32_t v = F(uint32_t, o, 0x4C);
    if (v < 3600) F(uint32_t, o, 0x50) = 0;
    else { F(uint32_t, o, 0x50) = v / 3600; v %= (v / 3600) * 3600; }
    F(uint32_t, o, 0x54) = v / 60;
    if (F(int, o, 0x50) != F(int, o, 0x58)) {
        chrono_ecrire(o, F(uint32_t, o, 0x50), 0);
        F(int, o, 0x58) = F(int, o, 0x50);
    }
    if (F(int, o, 0x54) != F(int, o, 0x5C)) {
        chrono_ecrire(o, F(uint32_t, o, 0x54), 3);
        F(int, o, 0x5C) = F(int, o, 0x54);
    }
}
/* 0x405AB0 : constructeur (scène, image) */
static uint8_t *THISCALL chrono_construire(uint8_t *o, void *s, void *img) {
    decor_construire(o, s, img, (const void *)0x00456968);
    F(int, o, 0x58) = F(int, o, 0x5C) = -1;
    F(int, o, 0x4C) = 0;
    F(int, o, 0x64) = F(int, o, 0x68) = F(int, o, 0x70) = 1;
    F(int, o, 0x50) = F(int, o, 0x54) = F(int, o, 0x60) = 0;
    F(uint16_t, o, 0x6C) = 0;
    F(int, o, 0x74) = 0;
    VT(o) = (void **)0x0042F228;
    if (!ACTIF(o)) F(uint16_t, o, 0xC) = 4;
    F(int, o, 0x10) = 0;
    return o;
}
static void __fastcall chrono_detruire(uint8_t *o) { VT(o) = (void **)0x0042F228; decor_detruire(o); }  /* 0x405B40 */
static uint8_t *THISCALL chrono_supprimer(uint8_t *o, uint32_t f) {    /* 0x405B20 */
    chrono_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x405C20 : règle la durée (en images) ; remet le reste à zéro */
static void THISCALL chrono_regler(uint8_t *o, uint32_t duree) {
    uint32_t v = duree + 59;
    F(uint32_t, o, 0x4C) = v < CHRONO_MAX ? v : 0;
    F(int, o, 0x60) = F(int, o, 0x50) = F(int, o, 0x54) = 0;
    F(int, o, 0x58) = F(int, o, 0x5C) = -1;
}
/* 0x405B50 : à l'activation (arrêté, caché) */
static void __fastcall chrono_activer(uint8_t *o) {
    decor_activer(o);
    chrono_regler(o, 0);
    F(int, o, 0x64) = F(int, o, 0x68) = 1;
    F(uint16_t, o, 0x6C) = 0;
    chrono_afficher(o);
}
/* 0x405B80 : une image : clignote s'il est arrêté, sinon avance d'une image */
static void __fastcall chrono_image(uint8_t *o) {
    decor_bouger(o);
    if (F(int, o, 0x64)) {
        if (++F(int16_t, o, 0x6C) > 15) {
            F(uint16_t, o, 0x6C) = 0;
            F(int, o, 0x68) = !F(int, o, 0x68);
        }
    } else {
        int fini = 0;
        /* CORRECTION (bug de la réécriture, pas du jeu d'origine) : le sens était inversé ; le
           chronomètre du niveau bonus montait au lieu de descendre (0x405B80 : 0 = compte à rebours) */
        if (!F(int, o, 0x70)) {                       /* compte à rebours : arrêt à 0:00 */
            if (--F(uint32_t, o, 0x4C) <= 59) { F(uint32_t, o, 0x4C) = 59; fini = 1; }
        } else {                                      /* chronomètre : arrêt à 59:59 */
            if (++F(uint32_t, o, 0x4C) >= CHRONO_MAX) { F(uint32_t, o, 0x4C) = CHRONO_MAX; fini = 1; }
        }
        if (fini) {                                   /* temps écoulé : arrêté et clignotant */
            F(uint16_t, o, 0x6C) = 0;
            F(int, o, 0x60) = F(int, o, 0x68) = F(int, o, 0x64) = 1;
        }
    }
    chrono_afficher(o);
}
/* 0x405C00 : dessin (rien pendant la phase cachée, sauf s'il est « toujours visible ») */
static int __fastcall chrono_dessiner(uint8_t *o) {
    if (!F(int, o, 0x74) && F(int, o, 0x68)) return 1;
    return decor_dessiner(o);
}
/* 0x405D90 : redessine tout (après la perte de l'écran) */
static void __fastcall chrono_rafraichir(uint8_t *o) {
    if (!ACTIF(o)) return;
    ((M0)VT(o)[3])(o);
    chrono_ecrire(o, F(uint32_t, o, 0x50), 0);
    F(int, o, 0x58) = F(int, o, 0x50);
    chrono_ecrire(o, F(uint32_t, o, 0x54), 3);
    F(int, o, 0x5C) = F(int, o, 0x54);
}

/* 0x404230 : constructeur d'une image DIB (voir resources.c) */
static void *__fastcall dib_construire(void **o) { o[0] = o[1] = NULL; return o; }
void compteurs_install(void (*hook)(uint32_t, void *)) {
    hook(0x00403F80, (void *)cpt2_construire);
    hook(0x00404000, (void *)cpt2_detruire);
    hook(0x00403FE0, (void *)cpt2_supprimer);
    hook(0x00404010, (void *)cpt2_activer);
    hook(0x00404040, (void *)cpt2_image);
    hook(0x00404140, (void *)cpt2_dessiner);
    hook(0x00404160, (void *)cpt2_rafraichir);
    hook(0x00404630, (void *)score_construire);
    hook(0x004046B0, (void *)score_detruire);
    hook(0x00404690, (void *)score_supprimer);
    hook(0x004046C0, (void *)score_activer);
    hook(0x004046E0, (void *)score_image);
    hook(0x004047E0, (void *)score_dessiner);
    hook(0x00404800, (void *)score_rafraichir);
    hook(0x004043B0, (void *)nom_construire);
    hook(0x00404430, (void *)nom_detruire);
    hook(0x00404410, (void *)nom_supprimer);
    hook(0x00404440, (void *)nom_activer);
    hook(0x004045B0, (void *)nom_ecrire);
    hook(0x00404460, (void *)nom_image);
    hook(0x00404490, (void *)nom_dessiner);
    hook(0x004044B0, (void *)nom_poser);
    hook(0x00404590, (void *)nom_lire);
    hook(0x004044D0, (void *)nom_caractere);
    hook(0x00404510, (void *)nom_suivant);
    hook(0x00404550, (void *)nom_precedent);
    hook(0x00404610, (void *)nom_oublier);
    hook(0x00404230, (void *)dib_construire);
    hook(0x00405AB0, (void *)chrono_construire);
    hook(0x00405B40, (void *)chrono_detruire);
    hook(0x00405B20, (void *)chrono_supprimer);
    hook(0x00405C20, (void *)chrono_regler);
    hook(0x00405B50, (void *)chrono_activer);
    hook(0x00405B80, (void *)chrono_image);
    hook(0x00405C00, (void *)chrono_dessiner);
    hook(0x00405C50, (void *)chrono_afficher);
    hook(0x00405D50, (void *)chrono_chiffre);
    hook(0x00405D90, (void *)chrono_rafraichir);
}
