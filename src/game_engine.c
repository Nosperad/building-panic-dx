/* =====================================================================
 *  Réécriture progressive du moteur de Building Panic
 * =====================================================================
 *  Chaque fonction ci-dessous remplace une fonction de BPANIC.EXE d'origine :
 *  au démarrage, un saut est écrit au début de la fonction d'origine vers notre
 *  version. Les adresses (0x40....) sont celles du jeu original, pour s'y retrouver
 *  avec la décompilation.
 *
 *  Variables du jeu original utilisées ici (adresses fixes dans BPANIC.EXE) :
 */
#include "bp.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define G(type, addr) (*(type *)(addr))
#define g_keys        ((uint8_t *)0x0045EAB8)   /* état des 256 touches, lu par tout le jeu */
#define g_primary     G(IDirectDrawSurface7 *, 0x0045EC0C)
#define g_music_on    G(int, 0x0045EC38)
#define g_music_loop  G(int, 0x0045EC3C)
#define g_game_hwnd   G(HWND, 0x0045E5CC)
volatile uint16_t *g_bind;   /* touches choisies : 2 joueurs x 8 actions (index de la table des touches) */

static void hook(uint32_t addr, void *fn) {
    uint8_t *p = (uint8_t *)addr; DWORD old;
    VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old);
    p[0] = 0xE9; *(int32_t *)(p + 1) = (int32_t)((uint8_t *)fn - (p + 5));
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}
static void poke(uint32_t addr, const void *bytes, int n) {
    DWORD old; VirtualProtect((void *)addr, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy((void *)addr, bytes, n); VirtualProtect((void *)addr, n, old, &old);
}

/* ---------------------------------------------------------------------
 *  0x406AD0 : fin d'image. Attend la prochaine image (60 par seconde
 *  exactement, horloge haute précision) puis affiche.
 *  Original : attendait 16 ms APRÈS l'affichage avec une horloge imprécise
 *  -> 52 images/s environ sur un PC récent.
 * --------------------------------------------------------------------- */
static LARGE_INTEGER s_freq, s_next;
static int frame_end(void) {
    LARGE_INTEGER now;
    if (!s_freq.QuadPart) { QueryPerformanceFrequency(&s_freq); timeBeginPeriod(1); QueryPerformanceCounter(&s_next); }
    int64_t step = s_freq.QuadPart / 60;
    QueryPerformanceCounter(&now);
    if (now.QuadPart - s_next.QuadPart > step * 3) s_next = now;        /* gros retard (chargement) : on se recale */
    for (;;) {
        QueryPerformanceCounter(&now);
        int64_t left = s_next.QuadPart - now.QuadPart;
        if (left <= 0) break;
        if (left > s_freq.QuadPart / 500) Sleep(1);                     /* plus de 2 ms : on dort */
    }
    s_next.QuadPart += step;
    if (g_primary) g_primary->lpVtbl->Flip(g_primary, NULL, 0);
    return 1;
}

/* ---------------------------------------------------------------------
 *  0x406B50 : lecture du clavier (une fois par image) dans g_keys.
 *  On lit directement le clavier Windows (plus de DirectInput) et on y ajoute
 *  les manettes. Codes = codes DirectInput (DIK_*) attendus par le jeu.
 * --------------------------------------------------------------------- */
static uint8_t s_vk[256];
static void input_init(void) {
    for (int dik = 1; dik < 256; dik++) {
        UINT sc = dik & 0x7F; if (dik & 0x80) sc |= 0xE000;
        s_vk[dik] = (uint8_t)MapVirtualKeyA(sc, MAPVK_VSC_TO_VK_EX);
    }
    /* lettres et chiffres : lus d'après la lettre écrite sur la touche (et non sa position).
       Ainsi, sur un clavier AZERTY, appuyer sur A donne bien A dans le jeu et dans la configuration. */
    static const char *rangees[] = { "\x02" "1234567890", "\x10" "QWERTYUIOP", "\x1E" "ASDFGHJKL", "\x2C" "ZXCVBNM" };
    for (int r = 0; r < 4; r++) { int dik = (uint8_t)rangees[r][0];
        for (const char *c = rangees[r] + 1; *c; c++) s_vk[dik++] = (uint8_t)*c; }
    s_vk[0xC8] = VK_UP; s_vk[0xD0] = VK_DOWN; s_vk[0xCB] = VK_LEFT; s_vk[0xCD] = VK_RIGHT;
}
static void input_lire_vraiment(void);
static void touches_passer(void);
static void input_read(void) {
    memset(g_keys, 0, 256);
    if (bp_en_ligne_actif()) bp_en_ligne_clavier(g_keys);               /* en ligne : touches des deux PC */
    else if (bp_rejeu_mode() == 2) bp_rejeu_clavier(g_keys);            /* rejeu : touches enregistrées */
    else {
        input_lire_vraiment();
        if (bp_rejeu_mode() == 1) bp_rejeu_clavier(g_keys);             /* enregistrement */
    }
    touches_passer();
}
/* clavier (si la fenêtre est au premier plan) et manettes de CE PC, pour le mode en ligne */
/* NOUVEAU : Échap ne ferme plus le jeu. Pendant un niveau c'est la pause (F2) ; ailleurs, le
   retour (Retour arrière). */
static int echap_touche(void) {
    void *sp = partie_scene();
    void *ent = sp ? *(void **)((uint8_t *)sp + 0x8D4) : NULL;
    int niveau = sp && !(ent && *(uint32_t *)ent == 0x0042F9C0);    /* pas dans « Continuer ? » */
    return niveau ? 0x3C : 0x0E;
}
/* (CHANGEMENT : Retour arrière ou Échap maintenu ne ramène plus au menu : QUITTER du menu de pause) */
/* NOUVEAU : menu de pause, REPRENDRE : une pression de la touche pause (F2) à la prochaine lecture */
static volatile LONG s_f2;
void bp_pause_reprendre(void) { InterlockedExchange(&s_f2, 1); }
/* touches de CE PC (clavier et manettes), sans aucun traitement : menu de pause (interface.c) */
void bp_touches_locales(uint8_t k[256]) {
    memset(k, 0, 256);
    if (GetForegroundWindow() == g_game_hwnd)
        for (int dik = 1; dik < 256; dik++) if (s_vk[dik] && (GetAsyncKeyState(s_vk[dik]) & 0x8000)) k[dik] = 0x80;
    pads_merge_keys(k);
}
void bp_clavier_local(uint8_t k[256]) {
    memset(k, 0, 256);
    if (GetForegroundWindow() == g_game_hwnd) {
        for (int dik = 1; dik < 256; dik++) if (s_vk[dik] && (GetAsyncKeyState(s_vk[dik]) & 0x8000)) k[dik] = 0x80;
        if (k[0x01]) k[echap_touche()] = 0x80;              /* NOUVEAU : Échap = pause en partie, retour ailleurs */
    }
    pads_merge_keys(k);
    if (InterlockedExchange(&s_f2, 0)) k[0x3C] = 0x80;     /* REPRENDRE du menu de pause */
}
static void input_lire_vraiment(void) {
    if (GetForegroundWindow() != g_game_hwnd) return;
    for (int dik = 1; dik < 256; dik++) if (s_vk[dik] && (GetAsyncKeyState(s_vk[dik]) & 0x8000)) g_keys[dik] = 0x80;
    if (g_keys[0x01]) g_keys[echap_touche()] = 0x80;       /* NOUVEAU : Échap = pause en partie, retour ailleurs */
    pads_merge_keys(g_keys);
    if (InterlockedExchange(&s_f2, 0)) g_keys[0x3C] = 0x80;   /* REPRENDRE du menu de pause */
}
/* NOUVEAU : Échap, Retour arrière, Espace ou Entrée viennent d'être enfoncés ? (pour quitter la
   démonstration et le classement, passer l'introduction). Calculé une fois par image, à la lecture
   du clavier : plusieurs écrans peuvent le demander sans se gêner. */
static int s_passer;
static void touches_passer(void) {
    static const uint8_t dik[] = { 0x0E, 0x39, 0x1C, 0x9C, 0x01 };
    static uint8_t avant[5];
    s_passer = 0;
    for (int i = 0; i < 5; i++) { uint8_t k = g_keys[dik[i]] & 0x80; if (k && !avant[i]) s_passer = 1; avant[i] = k; }
}
int bp_touche_passer(void) { return s_passer; }
/* 0x406BA0 : touche enfoncée ? */
static uint8_t key_down(uint32_t dik) { return g_keys[dik & 0xFFFF] & 0x80; }
/* 0x406BC0 / 0x406C30 : manettes lues par le jeu lui-même -> désactivé (le module s'en occupe) */
static void joy_read(uint32_t n) { }
static uint8_t joy_down(uint32_t what, uint32_t n) { return 0; }

/* ---------------------------------------------------------------------
 *  0x406D00 et suivantes : musique (fichiers BPBGM0x.MID)
 * --------------------------------------------------------------------- */
static void music_play(const char *file, int loop) {
    char full[MAX_PATH], cmd[MAX_PATH + 64]; char *fp;
    my_mciSendStringA("close midi", NULL, 0, NULL);
    if (!GetFullPathNameA(file, MAX_PATH, full, &fp)) strcpy(full, file);
    snprintf(cmd, sizeof cmd, "open \"%s\" type sequencer alias midi", full);
    if (my_mciSendStringA(cmd, NULL, 0, NULL)) return;
    my_mciSendStringA("seek midi to start", NULL, 0, NULL);
    if (my_mciSendStringA("play midi notify", NULL, 0, g_game_hwnd) == 0) { g_music_on = 1; g_music_loop = loop; }
}
static void music_play_once(const char *file) { music_play(file, 0); }
static void music_close(void) {                                  /* 0x406EA0 */
    if (g_music_on) { my_mciSendStringA("stop midi", NULL, 0, NULL); my_mciSendStringA("close midi", NULL, 0, NULL); g_music_on = 0; }
}
static void music_finished(void) {                               /* 0x406E40 : fin du morceau */
    if (!g_music_loop) { music_close(); return; }
    my_mciSendStringA("seek midi to start", NULL, 0, NULL);
    my_mciSendStringA("play midi notify", NULL, 0, g_game_hwnd);
}
static void music_resume(void) { if (g_music_on) my_mciSendStringA("play midi notify", NULL, 0, g_game_hwnd); }  /* 0x406E80 */
static void music_pause(void) { if (g_music_on) my_mciSendStringA("stop midi", NULL, 0, NULL); }               /* 0x406EE0 */

/* ---------------------------------------------------------------------
 *  0x401AB0 / 0x401B50 : sauvegarde (scores, niveaux, touches) bpfdat.dat
 *  Original : dans C:\Windows (redirigé par Windows ailleurs).
 *  Maintenant : dans %APPDATA%\\Building Panic\\ (version finale) ou à côté du jeu
 *  (version de test, ou portable.txt) : voir bp_chemin_donnees (main.c).
 *  Si une ancienne sauvegarde existe, elle est reprise au premier lancement.
 * --------------------------------------------------------------------- */
static void save_path(const char *name, char *out) { bp_chemin_donnees(name, out); }   /* voir main.c */
/* touches d'usine (index dans la table des touches du jeu, voir TOUCHES ci-dessous) :
   ordre des 8 actions : saut, lancer, attaque plafond, coloriage, haut, bas, gauche, droite */
static const uint16_t TOUCHES_USINE[16] = {
    15, 16, 27, 14,  35, 28, 26, 13,     /* J1 : F G R E  + Z S Q D */
    21, 22, 24, 20,  46, 47, 48, 49,     /* J2 : L M O K  + flèches */
};
static int __stdcall save_store(const char *name, const void *buf, int size);
static int __stdcall save_load(const char *name, void *buf, int size) {
    if (size == 0x20C) g_bind = (volatile uint16_t *)((uint8_t *)buf + 0x1EC);   /* touches en cours (lues par les manettes) */
    char p[MAX_PATH]; save_path(name, p);
    FILE *f = fopen(p, "rb");
    if (!f) {   /* ancienne sauvegarde (C:\Windows virtualisé) */
        char w[MAX_PATH]; GetWindowsDirectoryA(w, MAX_PATH); strcat(w, "\\"); strcat(w, name);
        f = fopen(w, "rb"); if (f) bp_log("Ancienne sauvegarde reprise : %s", w);
    }
    if (!f) return 0;
    fread(buf, 1, size, f); fclose(f);
    if (size == 0x20C) {   /* une seule fois : passage aux nouvelles touches d'usine (ZQSD / flèches) */
        char ini[MAX_PATH]; save_path("BuildingPanic.ini", ini);
        if (GetPrivateProfileIntA("clavier", "disposition", 0, ini) < 2) {
            memcpy((uint8_t *)buf + 0x1EC, TOUCHES_USINE, sizeof TOUCHES_USINE);
            save_store(name, buf, size);
            WritePrivateProfileStringA("clavier", "disposition", "2", ini);
            bp_log("Touches remises aux nouveaux réglages d'usine (J1 ZQSD, J2 flèches)");
        }
    }
    return 1;
}
static int __stdcall save_store(const char *name, const void *buf, int size) {
    char p[MAX_PATH]; save_path(name, p);
    FILE *f = fopen(p, "wb"); if (!f) return 0;
    fwrite(buf, 1, size, f); fclose(f);
    return 1;
}

/* ---------------------------------------------------------------------
 *  Corrections des données du jeu (appliquées en mémoire : BPANIC.EXE reste d'origine)
 * --------------------------------------------------------------------- */
/* Change la durée (en images) de chaque étape d'une animation : table = jeu d'animations
   (premier champ : liste des animations), étapes de 12 octets (durée, ..., suite en +10). */
/* arrête une animation sur sa première image (qui reste affichée) */
static void figer_animation(uint32_t table, int n) {
    uint8_t *e = ((uint8_t **)*(uint32_t *)table)[n];
    DWORD old; VirtualProtect(e, 12, PAGE_READWRITE, &old);
    *(uint16_t *)(e + 10) = 0;                                    /* « suite » : fin, on reste là */
    VirtualProtect(e, 12, old, &old);
}
/* change l'image de l'étape k d'une animation : rectangle pris dans le dessin (liste à table + 4)
   et rectangle d'arrivée autour du point de l'objet (liste à table + 8, donne la taille affichée) */
static void image_etape(uint32_t table, int n, int k, uint16_t rect, uint16_t arrivee) {
    uint8_t *e = ((uint8_t **)*(uint32_t *)table)[n] + 12 * k;
    DWORD old; VirtualProtect(e, 12, PAGE_READWRITE, &old);
    *(uint16_t *)(e + 2) = rect; *(uint16_t *)(e + 4) = arrivee;
    VirtualProtect(e, 12, old, &old);
}
/* NOUVEAU : animation de palette (étapes de 8 octets : durée, jeu de couleurs, -, suite) : chaque
   étape dure « duree » images */
static void ralentir_palette(uint32_t anim, int16_t duree) {
    uint8_t *e = *(uint8_t **)anim;
    for (int k = 0; k < 16; k++, e += 8) {
        DWORD old; VirtualProtect(e, 2, PAGE_READWRITE, &old);
        *(int16_t *)e = duree;
        VirtualProtect(e, 2, old, &old);
        if (*(int16_t *)(e + 6) != 2) break;                      /* dernière étape */
    }
}
static void ralentir_animation(uint32_t table, int n, uint16_t duree) {
    uint8_t *e = ((uint8_t **)*(uint32_t *)table)[n];
    for (int k = 0; k < 16; k++, e += 12) {
        DWORD old; VirtualProtect(e, 2, PAGE_READWRITE, &old);
        *(uint16_t *)e = duree;
        VirtualProtect(e, 2, old, &old);
        if (*(uint16_t *)(e + 10) != 2) break;                    /* dernière étape */
    }
}
/* CORRECTION (édition DX, affichage seulement, aucune mécanique touchée) :
   - pièces et points à ramasser (table 0x436D80, animations 5-8 au sol et 14-17 en l'air) :
     chaque image restait 2 trames (5 tours par seconde), maintenant 4 ;
   - écran de défaite (table 0x438788, animations 5 et 6) : les deux héros assis changeaient
     d'image à chaque trame (tête « en marteau-piqueur »), maintenant toutes les 10 trames ;
   - étoiles qui tournent (table 0x437658, animation 0 : au-dessus des héros assis et d'un
     joueur étourdi en partie) : 3 trames par image, maintenant 6. */
static void animations_ralenties(void) {
    for (int n = 5; n <= 8; n++) ralentir_animation(0x00436D80, n, 4);
    for (int n = 14; n <= 17; n++) ralentir_animation(0x00436D80, n, 4);
    ralentir_animation(0x00438788, 5, 10);
    ralentir_animation(0x00438788, 6, 10);
    /* NOUVEAU (édition DX, affichage seulement) : ennemis assis, sonnés, de l'écran de
       monde terminé (animations 7 à 9) : comme les héros assis, 1 -> 10 trames par image */
    for (int n = 7; n <= 9; n++) ralentir_animation(0x00438788, n, 10);
    ralentir_animation(0x00437658, 0, 6);    /* étoiles (héros assis, joueur étourdi) : 3 -> 6 trames par image */
    /* NOUVEAU (édition DX, affichage seulement) :
       - lampes tournantes au plafond (repères d'étage, table 0x43D330, animations 0-2 : seule leur
         couleur compte pour le jeu, pas le rythme) : 3 -> 6 trames par image ;
       - « PAUSE » (table 0x43DCB0, animation 0) : clignote 2 fois moins vite (16 -> 32 trames) ;
       - cadre du choix du personnage / du monde (table 0x438350) : fixe tant qu'on choisit
         (animations 0 et 1 arrêtées sur l'image visible), puis clignote au rythme lent
         (animations 2 et 3 : 2 -> 16 trames) une fois le choix fait. */
    for (int n = 0; n <= 2; n++) ralentir_animation(0x0043D330, n, 6);
    ralentir_animation(0x0043DCB0, 0, 32);
    figer_animation(0x00438350, 0); figer_animation(0x00438350, 1);
    ralentir_animation(0x00438350, 2, 16); ralentir_animation(0x00438350, 3, 16);
    /* NOUVEAU (édition DX, affichage seulement) :
       - joueur attrapé / étourdi (animation 10 des personnages, tables 0x433F00 et 0x434918) :
         la tête changeait d'image à chaque trame, maintenant toutes les 4 ;
       - « GAGNE » / « PERDU » des fins de manche (textes 0x439B60, animations 18 et 19) : ils
         alternaient une grande et une petite image (zoom mal proportionné) ; « GAGNE » clignote
         maintenant à taille fixe (image vide 0 / image 25, voir resources.c) et « PERDU » reste fixe. */
    ralentir_animation(0x00433F00, 10, 4); ralentir_animation(0x00434918, 10, 4);
    image_etape(0x00439B60, 18, 0, 0, 0); image_etape(0x00439B60, 18, 1, 25, 16);   /* 64 x 16, comme PERDU */
    image_etape(0x00439B60, 19, 0, 16, 16);
    ralentir_animation(0x00439250, 0, 32);  /* « DEMO » : clignote 2 fois moins vite (16 -> 32 trames) */
    /* NOUVEAU (édition DX, affichage seulement) :
       - ennemis touchés : clignotent 2 fois moins vite, toujours aussi longtemps. Ouvriers : leur
         animation 7 (2 -> 4 trames, tables 0x43A098, 0x43A178, 0x43A260, 0x43A358, 0x43A498) ;
         autres ennemis : animation de palette du coup (0x455A80 + 16 × variante, 5 variantes) et
         celle de l'oiseau (0x455B78) : 2 -> 4 trames ;
       - objet lâché par un ennemi : pendant sa chute il alternait l'objet et sa silhouette blanche
         (animations 9 à 13 de 0x436D80) : on aurait dit le clignotement de fin. Il reste maintenant
         dessiné normalement ; il ne clignote plus que ses 5 dernières secondes (objets.c). */
    static const uint32_t OUVRIERS[5] = { 0x0043A098, 0x0043A178, 0x0043A260, 0x0043A358, 0x0043A498 };
    for (int i = 0; i < 5; i++) ralentir_animation(OUVRIERS[i], 7, 4);
    for (int i = 0; i < 5; i++) ralentir_palette(0x00455A80 + 16 * i, 4);
    ralentir_palette(0x00455B78, 4);
    for (int n = 9; n <= 13; n++) {
        const uint8_t *e0 = ((uint8_t **)*(uint32_t *)0x00436D80)[n];
        image_etape(0x00436D80, n, 1, *(const uint16_t *)(e0 + 2), *(const uint16_t *)(e0 + 4));
    }
}

/* CORRECTION (défaut d'origine) : « PAUSE » clignote en alternant le mot et une image
   censée être vide (jeu d'animations 0x43DCB0, animation 0, étape 1). Cette image vide est
   en réalité un pixel de 1 x 1 pris en (0, 0) du dessin BMP_PAUSE, qui est vert foncé : un
   point restait visible au milieu de la barre. On prend à la place le pixel (12, 0), transparent. */
static void pause_sans_point(void) {
    const uint32_t jeu = 0x0043DCB0;
    const uint8_t *etape = ((const uint8_t **)*(uint32_t *)jeu)[0] + 12;          /* étape 1 */
    int *r = (int *)(*(uint8_t **)(jeu + 4) + 16 * *(const uint16_t *)(etape + 2)); /* rectangle source */
    if (r[0] != 0 || r[1] != 0 || r[2] != 1 || r[3] != 1) return;                 /* pas la donnée attendue */
    DWORD old; VirtualProtect(r, 16, PAGE_READWRITE, &old);
    r[0] = 12; r[2] = 13;
    VirtualProtect(r, 16, old, &old);
}
static void apply_data_fixes(void) {
    /* touches d'usine (utilisées sans sauvegarde et par « réglages d'usine ») */
    poke(0x004578D4, TOUCHES_USINE, sizeof TOUCHES_USINE);
    /* le jeu n'énumère plus les manettes lui-même (le module les gère) */
    static const uint8_t no_joy[5] = { 0x33, 0xC0, 0xC2, 0x08, 0x00 };   /* xor eax,eax ; ret 8 */
    poke(0x004066A0, no_joy, sizeof no_joy);   /* (réécrit aussi dans multimedia.c, qui passe après) */
}

void sprites_install(void (*hook)(uint32_t, void *));
void scene_install(void (*hook)(uint32_t, void *));
void director_install(void (*hook)(uint32_t, void *));
void mainloop_install(void (*hook)(uint32_t, void *));
void resources_install(void (*hook)(uint32_t, void *));
void joueurs_install(void (*hook)(uint32_t, void *));
void ouvriers_install(void (*hook)(uint32_t, void *));
void ouvriers_actions_install(void (*hook)(uint32_t, void *));
void ennemis2_install(void (*hook)(uint32_t, void *));
void objets_install(void (*hook)(uint32_t, void *));
void niveau_install(void (*hook)(uint32_t, void *));
void partie_install(void (*hook)(uint32_t, void *));
void mondes_install(void (*hook)(uint32_t, void *));
void niveaux_objets_install(void (*hook)(uint32_t, void *));
void niveaux_speciaux_install(void (*hook)(uint32_t, void *));
void ecrans_install(void (*hook)(uint32_t, void *));
void panneaux_install(void (*hook)(uint32_t, void *));
void physique_install(void (*hook)(uint32_t, void *));
void noyau_install(void (*hook)(uint32_t, void *));
void decors_install(void (*hook)(uint32_t, void *));
void compteurs_install(void (*hook)(uint32_t, void *));
void ressources_install(void (*hook)(uint32_t, void *));
void multimedia_install(void (*hook)(uint32_t, void *));
void sauvegarde_install(void (*hook)(uint32_t, void *));
void entrees_install(void (*hook)(uint32_t, void *));

/* ---------------------------------------------------------------------
 *  Bibliothèque C de 2001 (Visual C++ 6) : les trois fonctions que le jeu utilise
 * --------------------------------------------------------------------- */
/* 0x4260D0 : rand() de Visual C++ 6, même formule et même graine (1 : le jeu n'appelle
   jamais srand), pour obtenir exactement les mêmes tirages que l'original. */
static uint32_t s_graine = 1;
static int hasard(void) {
    s_graine = s_graine * 214013u + 2531011u;
    return (int)((s_graine >> 16) & 0x7FFF);
}
#ifdef BP_AUTONOME
/* 0x426050 / 0x425800 : allocation (operator new) et libération (free).
   Seulement dans l'exe autonome : la DLL garde l'allocateur d'origine, car la bibliothèque
   de 2001 y tourne encore et libère elle-même certains blocs.
   CORRECTION : la mémoire allouée est mise à zéro. L'original rendait parfois des restes
   d'anciens objets dans les champs que le jeu oublie d'initialiser ; le zéro est la valeur
   qu'ils avaient presque toujours (mémoire neuve), et le comportement devient constant. */
static void *nouveau_bloc(size_t n) { return calloc(1, n ? n : 1); }
static void liberer_bloc(void *p) { free(p); }
#endif

void game_engine_install(void) {
    input_init();
    apply_data_fixes();
    animations_ralenties();
    pause_sans_point();
    hook(0x004260D0, hasard);
#ifdef BP_AUTONOME
    hook(0x00426050, nouveau_bloc);
    hook(0x00425800, liberer_bloc);
#endif
    hook(0x00406AD0, frame_end);
    hook(0x00406B50, input_read);
    hook(0x00406BA0, key_down);
    hook(0x00406BC0, joy_read);
    hook(0x00406C30, joy_down);
    hook(0x00406D00, music_play);
    hook(0x00406E30, music_play_once);
    hook(0x00406E40, music_finished);
    hook(0x00406E80, music_resume);
    hook(0x00406EA0, music_close);
    hook(0x00406EE0, music_pause);
    hook(0x00401AB0, save_load);
    hook(0x00401B50, save_store);
    sprites_install(hook);
    scene_install(hook);
    director_install(hook);
    mainloop_install(hook);
    resources_install(hook);
    joueurs_install(hook);
    ouvriers_install(hook);
    ouvriers_actions_install(hook);
    ennemis2_install(hook);
    objets_install(hook);
    niveau_install(hook);
    partie_install(hook);
    mondes_install(hook);
    niveaux_objets_install(hook);
    niveaux_speciaux_install(hook);
    ecrans_install(hook);
    panneaux_install(hook);
    physique_install(hook);
    noyau_install(hook);
#ifdef BP_FINAL
    decors_install(hook);
    compteurs_install(hook);
    ressources_install(hook);
    multimedia_install(hook);
    sauvegarde_install(hook);
    entrees_install(hook);
#else
    {   /* outil de mise au point : bp_sans.txt liste les parties à ne pas remplacer */
        char sans[256] = "";
        FILE *f = fopen("bp_sans.txt", "r");
        if (f) { size_t n = fread(sans, 1, sizeof sans - 1, f); sans[n] = 0; fclose(f); bp_log("bp_sans.txt : %s", sans); }
        if (!strstr(sans, "decors")) decors_install(hook);
        if (!strstr(sans, "compteurs")) compteurs_install(hook);
        if (!strstr(sans, "ressources")) ressources_install(hook);
        if (!strstr(sans, "multimedia")) multimedia_install(hook);
        if (!strstr(sans, "sauvegarde")) sauvegarde_install(hook);
        if (!strstr(sans, "entrees")) entrees_install(hook);
    }
#endif
    bp_log("Moteur : 13 fonctions du jeu remplacées par la nouvelle version");
}
