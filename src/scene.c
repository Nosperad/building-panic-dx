/* =====================================================================
 *  Gestionnaire de scène - réécriture
 * =====================================================================
 *  Chaque écran du jeu (titre, partie, options...) est une « scène ». Une scène range
 *  ses objets (joueurs, ennemis, tirs, effets, décor animé) dans 5 couches. Chaque couche
 *  est une liste chaînée qui commence par un objet « tête » vide.
 *
 *  À chaque image, la scène :
 *    1. lit les entrées (méthode 4 de la scène),
 *    2. met à jour tous les objets, couche par couche (méthode 2 de chaque objet),
 *    3. applique un éventuel fondu de couleurs,
 *    4. dessine tous les objets, couche par couche (méthode 3 de chaque objet).
 *
 *  Champs de la scène (décalages en octets) :
 *    0x10 arret        1 = rien n'est dessiné cette image (changement de scène)
 *    0x14 pause        1 = objets dessinés mais plus mis à jour
 *    0x18 compteur     décompté à chaque image
 *    0x1C tetes[5]     objet tête de chaque couche
 *    0x30 nombre[5]    nombre d'objets par couche (16 bits)
 *    0x848/0x849/0x84A/0x84E  fondus de couleurs en cours (voir 0x4024F0 et suivantes)
 *  Champs d'un objet : 0x04 suivant, 0x08 précédent, 0x0C couche (16 bits).
 *
 *  Les méthodes d'objets C++ sont appelées par leur table (vtable) : premier champ de l'objet.
 */
#include "jeu.h"
#include <ddraw.h>

#define NCOUCHES 5

typedef struct Obj Obj;
struct Obj { void **vt; Obj *suivant; Obj *precedent; uint16_t couche; };

#define SC_ARRET(s)    F(int, s, 0x10)
#define SC_PAUSE(s)    F(int, s, 0x14)
#define SC_COMPTEUR(s) F(int, s, 0x18)
#define SC_TETES(s)    (&F(Obj *, s, 0x1C))
#define SC_NOMBRE(s)   (&F(int16_t, s, 0x30))

typedef void (THISCALL *Methode0)(void *);
typedef void (THISCALL *Methode2)(void *, void *, uint32_t);
#define APPEL(o, n)            ((Methode0)((*(void ***)(o))[n]))(o)


/* 0x401F60 : ajoute un objet en tête de sa couche */
static int16_t *THISCALL scene_ajouter(void *s, Obj *o) {
    Obj *tete = SC_TETES(s)[o->couche];
    o->suivant = tete->suivant;
    if (tete->suivant) tete->suivant->precedent = o;
    o->precedent = tete;
    tete->suivant = o;
    SC_NOMBRE(s)[o->couche]++;
    return &SC_NOMBRE(s)[o->couche];
}

/* 0x401FB0 : retire un objet de sa couche */
static int16_t *THISCALL scene_retirer(void *s, Obj *o) {
    Obj *tete = SC_TETES(s)[o->couche];
    if (tete->suivant == o) {
        tete->suivant = o->suivant;
        if (o->suivant) o->suivant->precedent = tete;
    } else {
        o->precedent->suivant = o->suivant;
        if (o->suivant) o->suivant->precedent = o->precedent;
    }
    SC_NOMBRE(s)[o->couche]--;
    return &SC_NOMBRE(s)[o->couche];
}

/* 0x4020C0 : met à jour tous les objets */
static void THISCALL scene_mettre_a_jour(void *s) {
    for (int c = 0; c < NCOUCHES; c++) {
        if (!SC_TETES(s)[c]->suivant) continue;
        /* méthode 3 de la scène : préparation de la couche (reçoit la tête et le nombre d'objets) */
        ((Methode2)((*(void ***)s)[3]))(s, SC_TETES(s)[c], (uint16_t)SC_NOMBRE(s)[c]);
        for (Obj *o = SC_TETES(s)[c]->suivant; o; o = o->suivant) APPEL(o, 2);
    }
}

/* 0x402120 : dessine tous les objets (la couche 0 en premier, donc tout au fond) */
static void THISCALL scene_dessiner(void *s) {
    for (int c = 0; c < NCOUCHES; c++) {
        hud_avant_couche(s, c);                  /* NOUVEAU : fond assombri sous les scores (partie) */
        for (Obj *o = SC_TETES(s)[c]->suivant; o; o = o->suivant) APPEL(o, 3);
        hud_apres_couche(s, c);
    }
}

/* =====================================================================
 *  Couleurs : fondus, tremblement de l'écran, animations de palette
 * =====================================================================
 *  Le jeu affiche 256 couleurs (palette). Un fondu modifie la palette petit à petit.
 *    0x004 palette          palette affichée
 *    0x008 palette2         deuxième palette (même contenu)
 *    0x03C couleurs         couleurs normales de l'écran (4 octets par couleur : R V B -)
 *    0x040 actuelles[256]   couleurs pendant le fondu
 *    0x440 pas[256]         quantité ajoutée/retirée à chaque image, par composante
 *    0x840 debut, 0x842 nombre   plage de couleurs concernée
 *    0x844 etapes           images restantes
 *    0x848 sortie           fondu vers 1 = noir, 2 = blanc
 *    0x849 entree           fondu depuis 1 = noir, 2 = blanc
 *    0x84A tremblement      1 = horizontal, 2 = vertical ; 0x84C durée
 *    0x84E nb_anims         animations de palette en cours (8 au plus, 0x850...)
 */
#define PAL(s)       F(IDirectDrawPalette *, s, 0x04)
#define PAL2(s)      F(IDirectDrawPalette *, s, 0x08)
#define NORMALES(s)  F(uint8_t *, s, 0x3C)
#define ACTUELLES(s) (&F(uint8_t, s, 0x40))
#define PAS(s)       (&F(uint8_t, s, 0x440))
#define DEBUT(s)     F(uint16_t, s, 0x840)
#define NOMBRE(s)    F(uint16_t, s, 0x842)
#define ETAPES(s)    F(uint16_t, s, 0x844)
#define SORTIE(s)    F(uint8_t, s, 0x848)
#define ENTREE(s)    F(uint8_t, s, 0x849)
#define TREMBLE(s)   F(uint8_t, s, 0x84A)
#define TREMBLE_T(s) F(uint16_t, s, 0x84C)
#define NB_ANIMS(s)  F(int16_t, s, 0x84E)

static void pal_ecrire(IDirectDrawPalette *p, int debut, int n, void *c) {
    p->lpVtbl->SetEntries(p, 0, debut, n, (PALETTEENTRY *)c);
}

/* 0x402150 : commence un fondu vers le noir (1) ou le blanc (2) */
static void THISCALL fondu_sortie(void *s, uint32_t mode, uint32_t etapes, uint32_t debut, uint32_t nombre) {
    if (!PAL(s) || ENTREE(s) || SORTIE(s)) return;
    etapes &= 0xFFFF; nombre &= 0xFFFF;
    SORTIE(s) = (uint8_t)mode;
    if (etapes > 0x100) etapes = 0x100;
    ETAPES(s) = (uint16_t)etapes; DEBUT(s) = (uint16_t)debut; NOMBRE(s) = (uint16_t)nombre;
    uint8_t pas = etapes ? (uint8_t)(0x100 / etapes) : 0;
    for (uint32_t i = 0; i < nombre; i++) { uint8_t *q = PAS(s) + i * 4; q[0] = q[1] = q[2] = pas; }
}

/* 0x402260 : commence un fondu depuis le noir (1) ou le blanc (2) vers les couleurs normales */
static void THISCALL fondu_entree(void *s, uint32_t mode, uint32_t etapes, uint32_t debut, uint32_t nombre) {
    if (!PAL(s) || SORTIE(s)) return;
    etapes &= 0xFFFF; debut &= 0xFFFF; nombre &= 0xFFFF;
    ENTREE(s) = (uint8_t)mode;
    if (etapes > 0x100) etapes = 0x100;
    ETAPES(s) = (uint16_t)etapes; DEBUT(s) = (uint16_t)debut; NOMBRE(s) = (uint16_t)nombre;
    for (uint32_t i = 0; i < nombre; i++) {
        uint8_t *a = ACTUELLES(s) + i * 4, *q = PAS(s) + i * 4; const uint8_t *n = NORMALES(s) + (debut + i) * 4;
        for (int c = 0; c < 3; c++) {
            if ((uint8_t)mode == 1) { a[c] = 0;    q[c] = (uint8_t)(etapes ? n[c] / etapes + 1 : 1); }
            else                    { a[c] = 0xFF; q[c] = (uint8_t)(etapes ? (0xFF - n[c]) / etapes + 1 : 1); }
        }
        a[3] = 0;
    }
    pal_ecrire(PAL(s), debut, nombre, ACTUELLES(s));
}

/* 0x4024F0 : une image du fondu vers le noir / blanc */
static void THISCALL fondu_sortie_image(void *s) {
    uint8_t *a = ACTUELLES(s);
    if (PAL(s)->lpVtbl->GetEntries(PAL(s), 0, DEBUT(s), NOMBRE(s), (PALETTEENTRY *)a) != 0) return;
    for (int i = 0; i < NOMBRE(s); i++, a += 4) {
        const uint8_t *q = a + 0x400;
        for (int c = 0; c < 3; c++) {
            if (SORTIE(s) == 1) a[c] = q[c] < a[c] ? a[c] - q[c] : 0;               /* vers le noir */
            else                a[c] = a[c] < 0xFF - q[c] ? a[c] + q[c] : 0xFF;     /* vers le blanc */
        }
        a[3] = 0;
    }
    pal_ecrire(PAL(s), DEBUT(s), NOMBRE(s), ACTUELLES(s));
    if (--ETAPES(s) == 0) SORTIE(s) = 0;
}

/* 0x402690 : une image du fondu vers les couleurs normales */
static void THISCALL fondu_entree_image(void *s) {
    uint8_t *a = ACTUELLES(s); const uint8_t *n = NORMALES(s) + DEBUT(s) * 4;
    for (int i = 0; i < NOMBRE(s); i++, a += 4, n += 4) {
        const uint8_t *q = a + 0x400;
        for (int c = 0; c < 3; c++) {
            if (ENTREE(s) == 1) a[c] = (int)a[c] < (int)n[c] - (int)q[c] ? a[c] + q[c] : n[c];   /* éclaircit */
            else                a[c] = (unsigned)q[c] + n[c] < a[c] ? a[c] - q[c] : n[c];       /* assombrit */
        }
    }
    if (--ETAPES(s) == 0) {     /* terminé : couleurs normales exactes */
        pal_ecrire(PAL(s), DEBUT(s), NOMBRE(s), NORMALES(s) + DEBUT(s) * 4);
        ENTREE(s) = 0;
        return;
    }
    pal_ecrire(PAL(s), DEBUT(s), NOMBRE(s), ACTUELLES(s));
}

/* 0x402920 : fait trembler l'écran (1 = horizontal, 2 = vertical) pendant n images */
static void THISCALL tremblement(void *s, uint32_t n, uint32_t mode) {
    if (TREMBLE(s)) return;
    TREMBLE(s) = (uint8_t)mode;
    TREMBLE_T(s) = (uint16_t)(n & 0xFFFE);
}

/* 0x402950 : une image de tremblement : décale tous les objets mobiles */
static void THISCALL tremblement_image(void *s) {
    static const int DECALAGE[4] = { -2, 2, -4, 4 };     /* table du jeu en 0x4330B0 */
    int d = DECALAGE[TREMBLE_T(s) & 3];
    if (TREMBLE(s) == 1 || TREMBLE(s) == 2) {
        int champ = TREMBLE(s) == 1 ? 0x14 : 0x18;       /* x ou y */
        for (int c = 0; c < NCOUCHES; c++)
            for (Obj *o = SC_TETES(s)[c]->suivant; o; o = o->suivant)
                if (F(int, o, 0x10)) F(int, o, champ) += d;
    }
    if (--TREMBLE_T(s) == 0) TREMBLE(s) = 0;
}

/* Animations de palette (eau qui scintille, lumières...) : jusqu'à 8 à la fois.
 *   anim : 0x0 étapes (8 octets : durée, numéro de jeu de couleurs, -, suite), 0x4 couleurs,
 *          0x8 première couleur, 0xA nombre de couleurs
 *   scène : 0x850 anim[8], 0x870 étape[8], 0x890 attente[8], 0x8A0 numéro d'étape[8], 0x8B0 finie[8] */
typedef struct { int16_t duree; uint16_t jeu; uint16_t inutilise; int16_t suite; } PalEtape;
typedef struct { PalEtape *etapes; uint8_t *couleurs; uint16_t debut, nombre; } PalAnim;
#define PA_ANIM(s, i)    (&F(PalAnim *, s, 0x850))[i]
#define PA_ETAPE(s, i)   (&F(PalEtape *, s, 0x870))[i]
#define PA_ATTENTE(s, i) (&F(int16_t, s, 0x890))[i]
#define PA_NUM(s, i)     (&F(int16_t, s, 0x8A0))[i]
#define PA_FINIE(s, i)   (&F(int, s, 0x8B0))[i]

/* 0x402A90 : une image des animations de palette */
static void THISCALL pal_anims_image(void *s) {
    for (int i = 0; i < 8; i++) {
        PalAnim *a = PA_ANIM(s, i); if (!a) continue;
        int16_t t = PA_ATTENTE(s, i);
        if (t == 0) {
            int16_t suite = PA_ETAPE(s, i)->suite;
            if (suite == 0) { PA_FINIE(s, i) = 1; return; }     /* (comme l'original : arrête aussi les suivantes pour cette image) */
            PA_NUM(s, i) = suite == 2 ? PA_NUM(s, i) + 1 : 0;
            PA_ETAPE(s, i) = a->etapes + (uint16_t)PA_NUM(s, i);
            t = PA_ETAPE(s, i)->duree;
        }
        PA_ATTENTE(s, i) = t - 1;
        pal_ecrire(PAL(s), a->debut, a->nombre, a->couleurs + (uint32_t)PA_ETAPE(s, i)->jeu * a->nombre * 4);
    }
}

/* 0x402B70 : démarre une animation de palette */
static void THISCALL pal_anim_ajouter(void *s, PalAnim *a) {
    for (int i = 0; i < 8; i++) if (PA_ANIM(s, i) == a) return;
    for (int i = 0; i < 8; i++) if (!PA_ANIM(s, i)) {
        PA_ANIM(s, i) = a; PA_NUM(s, i) = 0; PA_ETAPE(s, i) = a->etapes;
        PA_ATTENTE(s, i) = a->etapes->duree; PA_FINIE(s, i) = 0; NB_ANIMS(s)++;
        return;
    }
}

/* NOUVEAU : retarde d'une image l'animation de palette a (appelée une image sur deux : 2 fois moins vite) */
void scene_pal_anim_retarder(void *s, void *a) {
    for (int i = 0; i < 8; i++) if (PA_ANIM(s, i) == (PalAnim *)a) { PA_ATTENTE(s, i)++; return; }
}

/* 0x402BF0 : arrête une animation de palette (et remet ses couleurs de départ si demandé) */
static void THISCALL pal_anim_retirer(void *s, PalAnim *a, int remettre) {
    if (remettre && !ENTREE(s) && !SORTIE(s)) pal_ecrire(PAL(s), a->debut, a->nombre, a->couleurs);
    for (int i = 0; i < 8; i++) if (PA_ANIM(s, i) == a) { PA_ANIM(s, i) = NULL; NB_ANIMS(s)--; return; }
}

/* 0x402C70 : change des couleurs dans les deux palettes */
static void THISCALL pal_changer(void *s, uint32_t debut, uint32_t nombre, void *c) {
    pal_ecrire(PAL(s), debut & 0xFFFF, nombre & 0xFFFF, c);
    pal_ecrire(PAL2(s), debut & 0xFFFF, nombre & 0xFFFF, c);
}

/* 0x402020 : une image de la scène */
static void THISCALL scene_image(void *s) {
    if (SC_PAUSE(s)) { APPEL(s, 4); scene_dessiner(s); return; }
    APPEL(s, 4);                                   /* entrées */
    scene_mettre_a_jour(s);
    if (!SC_ARRET(s)) {
        if (F(uint8_t, s, 0x84A)) tremblement_image(s);
        if (F(uint8_t, s, 0x849)) { fondu_entree_image(s); scene_dessiner(s); SC_COMPTEUR(s)--; return; }
        if (F(uint8_t, s, 0x848)) { fondu_sortie_image(s); scene_dessiner(s); SC_COMPTEUR(s)--; return; }
        if (F(uint16_t, s, 0x84E)) pal_anims_image(s);
        scene_dessiner(s);
    }
    SC_COMPTEUR(s)--;
}

/* 0x401C40 : lit les entrées et calcule les touches qui viennent d'être enfoncées / relâchées */
static void THISCALL entrees_lire(uint32_t *e) {
    e[2] = e[1];                 /* état précédent */
    e[1] = 0;
    APPEL(e, 1);                 /* remplit e[1] : un bit par action */
    uint32_t change = e[2] ^ e[1];
    e[3] = change & e[1];        /* viennent d'être enfoncées */
    e[4] = change & ~e[1];       /* viennent d'être relâchées */
}

void scene_install(void (*hook)(uint32_t, void *)) {
    hook(0x00401C40, (void *)entrees_lire);
    hook(0x00401F60, (void *)scene_ajouter);
    hook(0x00401FB0, (void *)scene_retirer);
    hook(0x00402020, (void *)scene_image);
    hook(0x004020C0, (void *)scene_mettre_a_jour);
    hook(0x00402120, (void *)scene_dessiner);
    hook(0x00402150, (void *)fondu_sortie);
    hook(0x00402260, (void *)fondu_entree);
    hook(0x004024F0, (void *)fondu_sortie_image);
    hook(0x00402690, (void *)fondu_entree_image);
    hook(0x00402920, (void *)tremblement);
    hook(0x00402950, (void *)tremblement_image);
    hook(0x00402A90, (void *)pal_anims_image);
    hook(0x00402B70, (void *)pal_anim_ajouter);
    hook(0x00402BF0, (void *)pal_anim_retirer);
    hook(0x00402C70, (void *)pal_changer);
    bp_log("Scène : 16 fonctions remplacées");
}
