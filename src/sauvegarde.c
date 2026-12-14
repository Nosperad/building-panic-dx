/* =====================================================================
 *  Sauvegarde bpfdat.dat (classe 0x42F9B4) - réécriture
 * =====================================================================
 *  L'objet « sauvegarde » appartient au directeur (champ 0x0C). Il contient la partie en
 *  cours et, à partir de 0x30, l'image exacte du fichier bpfdat.dat (0x20C octets) :
 *    0x04 monde en cours        0x06 niveau en cours        0x08 options de partie
 *    0x0C 1 = dernier monde fini
 *    0x18 / 0x24 joueurs 1 et 2 : personnage (0xFF = aucun), score (+4), cœurs (+8)
 *    --- fichier ---
 *    0x30  signature (4 octets, comparée à 0x4576E8)
 *    0x34  classement 1 joueur : 10 entrées de 0x18 octets
 *    0x124 classement 2 joueurs : 10 entrées de 0x18 octets
 *          entrée : personnage (0..2), nom (8 lettres, 0..37), score (+0x14, décroissant)
 *    0x214 dernier monde atteint (0..4)    0x218 réglage (valeur par défaut 0x4578D0)
 *    0x21C touches : 2 joueurs × 8 actions (index 0..49 dans la table des touches)
 *
 *  Le fichier est lu à la construction (et vérifié : s'il est abîmé, on repart des
 *  valeurs par défaut de l'exe) et réécrit à la destruction, c'est-à-dire à la fermeture
 *  du jeu, exactement comme l'original.
 */
#include "jeu.h"


#define FICHIER       ((const char *)0x0045795C)          /* "bpfdat.dat" */
#define TAILLE        0x20C
#define SIGNATURE     ((const uint8_t *)0x004576E8)
#define DEFAUT_1J     ((const uint8_t *)0x004576EC)       /* classements par défaut */
#define DEFAUT_2J     ((const uint8_t *)0x004577DC)
#define DEFAUT_MONDE  (*(const uint16_t *)0x004578CC)
#define DEFAUT_REGLAGE (*(const uint32_t *)0x004578D0)
#define TOUCHES_DEFAUT ((const uint16_t *)0x004578D4)     /* 2 × 8 */
#define ENTREE_1J(o, i) ((uint8_t *)(o) + 0x34 + (i) * 0x18)
#define ENTREE_2J(o, i) ((uint8_t *)(o) + 0x124 + (i) * 0x18)
#define TOUCHES(o)    ((uint16_t *)((uint8_t *)(o) + 0x21C))
#define MONDE_MAX(o)  F(uint16_t, o, 0x214)

typedef int (THISCALL *Fichier)(void *, const char *, void *, uint32_t);
/* en enregistrement / rejeu (outil de test), copie de travail à la place de bpfdat.dat */
/* en ligne, l'invité joue sur une copie de la sauvegarde de l'hôte (la sienne n'est pas touchée) */
#define NOM_FICHIER       (bp_en_ligne_sauvegarde() ? bp_en_ligne_sauvegarde() : bp_rejeu_sauvegarde() ? bp_rejeu_sauvegarde() : FICHIER)
#define lire_fichier(o)   ((Fichier)0x00401AB0)(o, NOM_FICHIER, (uint8_t *)(o) + 0x30, TAILLE)
#define ecrire_fichier(o) ((Fichier)0x00401B50)(o, NOM_FICHIER, (uint8_t *)(o) + 0x30, TAILLE)

/* 0x412BD0 : copie une entrée du classement (personnage, nom, score) */
static void __stdcall copier_entree(uint8_t *dst, const uint8_t *src) {
    dst[0] = src[0];
    for (int i = 0; i < 8; i++) F(uint16_t, dst, 2 + 2 * i) = F(uint16_t, src, 2 + 2 * i);
    F(uint32_t, dst, 0x14) = F(uint32_t, src, 0x14);
}
/* 0x412C10 : joueur sans personnage, score 0, 8 cœurs */
static void __stdcall vider_joueur(uint8_t *j) {
    j[0] = 0xFF;
    F(uint32_t, j, 4) = 0;
    F(uint16_t, j, 8) = 8;
}
/* 0x412C30 : remet les deux joueurs à zéro */
static void __fastcall vider_joueurs(uint8_t *o) {
    for (int i = 0; i < 2; i++) vider_joueur(o + 0x18 + 0xC * i);
}
/* 0x412C50 : entrée vide (nom fait de la lettre n° 37, score 0) */
static void __stdcall vider_entree(uint8_t *e) {
    e[0] = 0xFF;
    for (int i = 0; i < 8; i++) F(uint16_t, e, 2 + 2 * i) = 0x25;
    F(uint32_t, e, 0x14) = 0;
}
/* 0x412B30 : valeurs par défaut */
static void __fastcall valeurs_defaut(uint8_t *o) {
    for (int i = 0; i < 4; i++) o[0x30 + i] = SIGNATURE[i];
    for (int i = 0; i < 10; i++) {
        copier_entree(ENTREE_1J(o, i), DEFAUT_1J + i * 0x18);
        copier_entree(ENTREE_2J(o, i), DEFAUT_2J + i * 0x18);
    }
    MONDE_MAX(o) = DEFAUT_MONDE;
    F(uint32_t, o, 0x218) = DEFAUT_REGLAGE;
    for (int i = 0; i < 16; i++) TOUCHES(o)[i] = TOUCHES_DEFAUT[i];
}
/* 0x4129B0 : le fichier lu est-il valable ? (signature, classements triés, valeurs dans
 * les bornes). Renvoie 0 s'il faut repartir des valeurs par défaut. */
static int __fastcall fichier_valable(uint8_t *o) {
    for (int i = 0; i < 4; i++) if (o[0x30 + i] != SIGNATURE[i]) return 0;
    uint32_t prec1 = 99999999, prec2 = 99999999;
    for (int k = 0; k < 10; k++) {
        uint8_t *a = ENTREE_1J(o, k), *b = ENTREE_2J(o, k);
        if ((int8_t)a[0] < 0 || (int8_t)a[0] > 2) return 0;
        if ((int8_t)b[0] < 0 || (int8_t)b[0] > 2) return 0;
        for (int i = 0; i < 8; i++) {
            if (F(uint16_t, a, 2 + 2 * i) > 0x25) return 0;
            if (F(uint16_t, b, 2 + 2 * i) > 0x25) return 0;
        }
        if (F(uint32_t, a, 0x14) > prec1) return 0;
        if (F(uint32_t, b, 0x14) > prec2) return 0;
        prec1 = F(uint32_t, a, 0x14);
        prec2 = F(uint32_t, b, 0x14);
    }
    if (MONDE_MAX(o) > 4) return 0;
    for (int i = 0; i < 16; i++) if (TOUCHES(o)[i] >= 50) return 0;
    return 1;
}
/* 0x4128A0 : constructeur : lit bpfdat.dat */
static uint8_t *__fastcall sauvegarde_construire(uint8_t *o) {
    ((void (__fastcall *)(void *))0x00401A70)(o);
    F(uint16_t, o, 4) = F(uint16_t, o, 6) = F(uint16_t, o, 8) = F(uint16_t, o, 0xA) = 0;
    F(int, o, 0xC) = 0;
    VT(o) = (void **)0x0042F9B4;
    if (!lire_fichier(o) || !fichier_valable(o)) valeurs_defaut(o);
    vider_joueurs(o);
    return o;
}
/* 0x412950 : destructeur : réécrit bpfdat.dat */
static void __fastcall sauvegarde_detruire(uint8_t *o) {
    VT(o) = (void **)0x0042F9B4;
    ecrire_fichier(o);
    bp_en_ligne_garder_records((uint8_t *)o + 0x30);           /* NOUVEAU : invité en ligne, garde ses records */
    ((void (__fastcall *)(void *))0x00401AA0)(o);
}
static uint8_t *THISCALL sauvegarde_supprimer(uint8_t *o, uint32_t f) { /* 0x412930 */
    sauvegarde_detruire(o);
    if (f & 1) liberer(o);
    return o;
}
/* 0x412AB0 / 0x412AD0 : lit l'entrée i du classement 1 ou 2 joueurs */
static void THISCALL lire_1j(uint8_t *o, int i, uint8_t *dst)  { copier_entree(dst, ENTREE_1J(o, i)); }
static void THISCALL lire_2j(uint8_t *o, int i, uint8_t *dst)  { copier_entree(dst, ENTREE_2J(o, i)); }
/* 0x412AF0 / 0x412B10 : écrit l'entrée i du classement 1 ou 2 joueurs */
static void THISCALL ecrire_1j(uint8_t *o, int i, const uint8_t *src) { copier_entree(ENTREE_1J(o, i), src); }
static void THISCALL ecrire_2j(uint8_t *o, int i, const uint8_t *src) { copier_entree(ENTREE_2J(o, i), src); }
/* 0x412C80 : passe au monde suivant ; renvoie son numéro, ou 0 après le dernier monde */
static uint16_t __fastcall monde_suivant(uint8_t *o) {
    F(uint16_t, o, 6) = 0;
    F(int, o, 0xC) = 0;
    if (F(uint16_t, o, 4) >= 4) {
        F(uint16_t, o, 4) = 4;
        MONDE_MAX(o) = 4;
        F(int, o, 0xC) = 1;
        return 0;
    }
    uint16_t m = F(uint16_t, o, 4) + 1;
    F(uint16_t, o, 4) = m;
    if (m > MONDE_MAX(o)) MONDE_MAX(o) = m;
    return m;
}
/* 0x412CD0 : touche par défaut (joueur, action) */
static uint16_t __stdcall touche_defaut(int joueur, int action) { return TOUCHES_DEFAUT[joueur * 8 + action]; }
/* 0x412CF0 : choisit une touche (joueur, action, index < 50) */
static void THISCALL poser_touche(uint8_t *o, int joueur, int action, uint32_t index) {
    uint16_t v = (uint16_t)index;
    if (v < 50) TOUCHES(o)[joueur * 8 + action] = v;
}

void sauvegarde_install(void (*hook)(uint32_t, void *)) {
    hook(0x004128A0, (void *)sauvegarde_construire);
    hook(0x00412950, (void *)sauvegarde_detruire);
    hook(0x00412930, (void *)sauvegarde_supprimer);
    hook(0x004129B0, (void *)fichier_valable);
    hook(0x00412AB0, (void *)lire_1j);
    hook(0x00412AD0, (void *)lire_2j);
    hook(0x00412AF0, (void *)ecrire_1j);
    hook(0x00412B10, (void *)ecrire_2j);
    hook(0x00412B30, (void *)valeurs_defaut);
    hook(0x00412BD0, (void *)copier_entree);
    hook(0x00412C10, (void *)vider_joueur);
    hook(0x00412C30, (void *)vider_joueurs);
    hook(0x00412C50, (void *)vider_entree);
    hook(0x00412C80, (void *)monde_suivant);
    hook(0x00412CD0, (void *)touche_defaut);
    hook(0x00412CF0, (void *)poser_touche);
    bp_log("Sauvegarde : 16 fonctions remplacées");
}
