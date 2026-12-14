/* =====================================================================
 *  Interface ajoutée : textes du menu titre et écrans du jeu en ligne - NOUVEAU (version 2.0)
 * =====================================================================
 *  Les textes sont écrits avec l'alphabet du jeu lui-même (image BMP_MOJI : lettres de
 *  16 x 16 points, même style vert que le menu d'origine), avec les couleurs exactes du
 *  menu (image BMP_MODESEL). Dans une scène du jeu, ces couleurs sont prises dans la palette
 *  de la scène : les textes suivent donc les fondus au noir comme tout le reste.
 *
 *  Menu titre (scène 1, voir ecrans.c) :
 *    hors ligne : 1 PLAYER / 2 PLAYERS / ONLINE / OPTIONS
 *                 OPTIONS -> CONTROLS (écran des touches d'origine) / CONTROLLER / DISPLAY / SOUND
 *                 ONLINE -> HOST GAME / JOIN GAME -> adresse de l'hôte (clavier, Ctrl+V, manette)
 *    en ligne   : 2 PLAYERS / LEAVE ONLINE
 *  Retour en arrière : Retour arrière (clavier), Rond (PS5), B (Xbox).
 *
 *  Passage au jeu en ligne sans coupure : fondu au noir, puis le jeu se relance derrière
 *  l'écran noir (« /relance ») ; l'ancien ne se ferme que lorsque le nouveau a ouvert sa
 *  fenêtre (événement BuildingPanicRelance). Le jeu en ligne doit repartir d'un jeu qui
 *  vient de démarrer : c'est la seule façon d'être sûr que les deux PC sont identiques.
 */
#include "bp.h"
#include <math.h>
#ifndef F
#define F(type, o, off) (*(type *)((uint8_t *)(o) + (off)))   /* champ d'un objet du jeu */
#endif
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* image de travail 640x480 (allouée : une variable statique de cette taille décalerait la
   zone réservée au jeu d'origine, voir reserve.S) */
static uint32_t *image_travail(void) { static uint32_t *i; if (!i) i = malloc(640 * 480 * 4); return i; }

/* ---------------- alphabet du jeu ---------------- */
static uint8_t s_moji[64][256];            /* BMP_MOJI : 256 x 64 points, index de couleur */
static int s_moji_ok;
static const uint8_t RGB_MENU[7][3] = {    /* couleurs du menu d'origine (BMP_MODESEL, index 1 à 7) */
    { 248, 248, 248 }, { 192, 240, 144 }, { 160, 208, 64 }, { 48, 160, 16 }, { 32, 128, 8 }, { 16, 96, 0 }, { 8, 48, 0 } };

static void charger_moji(void) {
    if (s_moji_ok) return;
    s_moji_ok = -1;
    HRSRC r = FindResourceA(g_image_jeu, "BMP_MOJI", (LPCSTR)RT_BITMAP);
    if (!r) { bp_log("Interface : BMP_MOJI introuvable"); return; }
    const BITMAPINFOHEADER *h = (const BITMAPINFOHEADER *)LockResource(LoadResource(g_image_jeu, r));
    if (!h || h->biWidth != 256 || h->biBitCount != 8) { bp_log("Interface : BMP_MOJI inattendu"); return; }
    int nc = h->biClrUsed ? (int)h->biClrUsed : 256;
    const uint8_t *pix = (const uint8_t *)h + h->biSize + nc * 4;
    int haut = h->biHeight > 0 ? h->biHeight : -h->biHeight;
    for (int y = 0; y < 64 && y < haut; y++) {
        int sy = h->biHeight > 0 ? haut - 1 - y : y;             /* image enregistrée à l'envers */
        memcpy(s_moji[y], pix + sy * 256, 256);
    }
    /* CORRECTION (dessin d'origine) : le « 2 » a un point manquant dans l'ombre de sa base (en bas
       à droite) ; invisible en petit, il se voyait dans le grand compte à rebours du versus */
    s_moji[12][2 * 16 + 13] = 165; s_moji[13][2 * 16 + 13] = 165; s_moji[13][2 * 16 + 14] = 166;
    /* CORRECTION (dessin d'origine, signalé en jeu) : le « V » (case 31) a deux points d'ombre très
       foncés isolés contre son bord gauche (3e et 4e rangées) : retirés */
    s_moji[16 + 2][15 * 16] = 0; s_moji[16 + 3][15 * 16] = 0;
    s_moji_ok = 1;
}

/* case de la lettre dans BMP_MOJI (16 par rangée), -1 si absente */
static int case_lettre(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
    if (c >= 'G' && c <= 'V') return 16 + c - 'G';
    if (c >= 'W' && c <= 'Z') return 32 + c - 'W';
    switch (c) {
    case '!': return 38; case '?': return 39; case '-': return 40;
    case '[': return 51; case ';': return 52; case ':': return 53; case ']': return 54;
    case ',': return 55; case '.': return 56;
    case '\x01': return 59; case '\x02': return 60; case '\x03': return 61; case '\x04': return 62;   /* flèches haut, bas, gauche, droite */
    }
    return -1;
}

/* NOUVEAU : réécrit une ligne de texte (16 points de haut) dans une image du jeu qui utilise
   le même alphabet (mêmes index de couleur 160 à 166 que BMP_MOJI). pixels : image Windows
   enregistrée à l'envers (biHeight > 0), « pas » octets par ligne. La ligne est d'abord effacée,
   puis le texte est centré ; « avance » = écart entre deux lettres (15 dans le jeu). */
/* NOUVEAU : écrit un texte dans une zone fixe (x0, y0, largeur w, 16 de haut) d'une image 8 bits
   à l'envers (BMP). Si les cases de 16 ne tiennent pas, les lettres sont serrées (sans leurs
   colonnes vides), puis rétrécies si besoin : les zones des images du jeu ne bougent pas. */
static void encre(int k, int *a, int *b) {
    int cx = (k % 16) * 16, cy = (k / 16) * 16; *a = 16; *b = 0;
    for (int i = 0; i < 16; i++) for (int j = 0; j < 16; j++) if (s_moji[cy + j][cx + i]) { if (i < *a) *a = i; if (i + 1 > *b) *b = i + 1; }
    if (*a >= *b) { *a = 0; *b = 6; }
}
void interface_texte_zone(uint8_t *pixels, int pas, int haut, int x0, int y0, int w, const char *t) {
    charger_moji();
    if (s_moji_ok != 1) return;
    #define PX(x, y) pixels[(haut - 1 - (y)) * pas + (x)]
    for (int j = 0; j < 16; j++) for (int i = 0; i < w; i++) PX(x0 + i, y0 + j) = 0;
    int n = (int)strlen(t);
    if (n * 16 <= w) {                                           /* place normale : cases de 16, centré */
        x0 += (w - n * 16) / 2;
        for (int c = 0; c < n; c++) {
            int k = case_lettre(t[c]); if (k < 0) continue;
            for (int j = 0; j < 16; j++) for (int i = 0; i < 16; i++) {
                uint8_t v = s_moji[(k / 16) * 16 + j][(k % 16) * 16 + i];
                if (v) PX(x0 + c * 16 + i, y0 + j) = v;
            }
        }
        return;
    }
    int a[48], b[48], k[48], total = 0; if (n > 48) n = 48;
    for (int c = 0; c < n; c++) { k[c] = case_lettre(t[c]); if (k[c] >= 0) encre(k[c], &a[c], &b[c]); else { a[c] = 0; b[c] = 6; } total += b[c] - a[c]; }
    int ecart = n > 1 ? (w - total) / (n - 1) : 0; if (ecart > 2) ecart = 2; if (ecart < 0) ecart = 0;
    int place = w - ecart * (n - 1);
    int x = x0 + (total < place ? (place - total) / 2 : 0);
    /* CORRECTION (lettres coupées dans les fenêtres de fin de niveau : bas du R de « JOUEUR »,
       côté droit du U de « PERDU ») : quand le mot est serré, chaque largeur était arrondie à
       part ; leur somme dépassait la zone et la fin de la dernière lettre était coupée. Les
       lettres sont maintenant placées d'après la largeur cumulée : elles remplissent exactement
       la zone. Chaque colonne prend le milieu de la colonne d'origine (lettres symétriques). */
    int cumul = 0;
    for (int c = 0; c < n; c++) {
        int lc = b[c] - a[c], gw = lc;
        if (total > place) {
            x = x0 + (cumul * place + total / 2) / total;
            gw = x0 + ((cumul + lc) * place + total / 2) / total - x;
        }
        cumul += lc;
        if (gw >= 1 && k[c] >= 0)
            for (int j = 0; j < 16; j++) for (int i = 0; i < gw && x + i < x0 + w; i++) {
                uint8_t v = s_moji[(k[c] / 16) * 16 + j][(k[c] % 16) * 16 + a[c] + (i * lc + lc / 2) / gw];
                if (v) PX(x + i, y0 + j) = v;
            }
        x += gw + ecart;
    }
    #undef PX
}
void interface_texte_image(uint8_t *pixels, int pas, int larg, int haut, int y, const char *t, int avance) {
    charger_moji();
    if (s_moji_ok != 1) return;
    for (int j = 0; j < 16 && y + j < haut; j++) memset(pixels + (haut - 1 - (y + j)) * pas, 0, larg);
    int n = (int)strlen(t), x = (larg - (n - 1) * avance - 16) / 2;
    for (; *t; t++, x += avance) {
        int c = case_lettre(*t);
        if (c < 0) continue;
        int cx = (c % 16) * 16, cy = (c / 16) * 16;
        for (int j = 0; j < 16 && y + j < haut; j++)
            for (int i = 0; i < 16; i++) {
                int px = x + i; if (px < 0 || px >= larg) continue;
                uint8_t v = s_moji[cy + j][cx + i];
                if (v) pixels[(haut - 1 - (y + j)) * pas + px] = v;
            }
    }
}

/* NOUVEAU : textes de l'écran des touches (OPTIONS / CONTROLS). Cet écran est une carte de
   40 x 30 cases (0x450508) dont chaque case est le n° d'une lettre de BMP_MOJI (37 = vide).
   On y réécrit les lignes selon la langue : « 1PLAYER » devient « PLAYER 1 » ; en français
   tout est traduit. */
static void carte_ligne(uint16_t *carte, int l, int c, const char *t) {
    for (int i = 0; i < 40; i++) if (i >= c - 1) carte[l * 40 + i] = 37;   /* efface la fin de ligne */
    for (; *t && c < 40; t++, c++) { int k = *t == ' ' ? 37 : case_lettre(*t); carte[l * 40 + c] = (uint16_t)(k < 0 ? 37 : k); }
}
static void carte_effacer(uint16_t *carte, int l, int c0, int c1) { for (int c = c0; c <= c1; c++) carte[l * 40 + c] = 37; }
void interface_langue_appliquer(void) {
    uint16_t *carte = (uint16_t *)0x00450508;
    DWORD ancien;
    if (!VirtualProtect(carte, 1200 * 2, PAGE_READWRITE, &ancien)) return;
    int fr = g_cfg.langue;
    carte_effacer(carte, 3, 0, 39); carte_ligne(carte, 3, fr ? 11 : 12, fr ? "CONFIG. DES TOUCHES" : "KEY CONFIGURATION");
    carte_effacer(carte, 6, 0, 39);
    carte_ligne(carte, 6, 13, fr ? "JOUEUR 1" : "PLAYER 1");
    carte_ligne(carte, 6, 26, fr ? "JOUEUR 2" : "PLAYER 2");
    /* ATTACK = lancer un objet (0x415320), ATTACK2 = attaque au plafond (0x415360) : entrees.c, partie.c */
    static const char *EN[8] = { "JUMP", "THROW", "BASH", "CREATE", "UP", "DOWN", "LEFT", "RIGHT" };
    static const char *FR[8] = { "SAUT", "LANCER", "COGNER", "CREER", "HAUT", "BAS", "GAUCHE", "DROITE" };
    for (int i = 0; i < 8; i++) { carte_effacer(carte, 8 + i * 2, 0, 12); carte_ligne(carte, 8 + i * 2, 4, fr ? FR[i] : EN[i]); }
    /* CHANGEMENT (édition DX) : PAR DEFAUT à gauche et RETOUR à droite, sur une même
       ligne (25), au lieu de l'un sous l'autre (lignes 24 et 26) */
    carte_effacer(carte, 24, 0, 39); carte_effacer(carte, 26, 0, 39); carte_effacer(carte, 25, 0, 39);
    carte_ligne(carte, 25, interface_touches_col(0), fr ? "PAR DEFAUT" : "DEFAULT");
    carte_ligne(carte, 25, interface_touches_col(1), fr ? "RETOUR" : "EXIT");
    VirtualProtect(carte, 1200 * 2, ancien, &ancien);
}

/* colonne (cases de 16 points) de PAR DEFAUT (0) et RETOUR (1) : centrés en x 192 et x 448 */
int interface_touches_col(int i) {
    int n = i ? (g_cfg.langue ? 6 : 4) : (g_cfg.langue ? 10 : 7);
    return ((i ? 448 : 192) - n * 8 + 8) / 16;
}

/* couleurs des lettres pour l'image en cours : celles de la palette de la scène (fondus compris) */
static uint32_t s_coul[7];
static void couleurs_scene(void *scene, const uint32_t *lut, int lumiere) {
    const uint8_t *norm = scene ? F(const uint8_t *, scene, 0x3C) : NULL;
    if (norm && lut) {
        /* CORRECTION : une couleur des lettres absente de la palette de la scène gardait toute sa
           lumière pendant un fondu au noir (contour des lettres visible sur l'écran noir). On
           mesure le fondu en cours sur la couleur la plus claire de la palette. */
        int mi = -1, ms = 0;
        for (int i = 0; i < 256; i++) { int t = norm[i * 4] + norm[i * 4 + 1] + norm[i * 4 + 2]; if (t > ms) { ms = t; mi = i; } }
        if (mi >= 0 && ms > 0) {
            uint32_t c = lut[mi]; int t = ((c >> 16) & 255) + ((c >> 8) & 255) + (c & 255);
            lumiere = t * 256 / ms; if (lumiere > 256) lumiere = 256;
        }
    }
    for (int k = 0; k < 7; k++) {
        int trouve = -1;
        if (norm && lut)
            for (int i = 0; i < 256; i++)
                if (norm[i * 4] == RGB_MENU[k][0] && norm[i * 4 + 1] == RGB_MENU[k][1] && norm[i * 4 + 2] == RGB_MENU[k][2]) { trouve = i; break; }
        if (trouve >= 0) s_coul[k] = lut[trouve];
        else s_coul[k] = 0xFF000000u | (RGB_MENU[k][0] * lumiere / 256) << 16 | (RGB_MENU[k][1] * lumiere / 256) << 8 | (RGB_MENU[k][2] * lumiere / 256);
    }
}

/* écrit un texte (majuscules, chiffres, . : - ! ?) ; x, y = coin haut gauche ; 16 points par lettre.
   CORRECTION d'aspect : « I » et « 1 » sont des lettres étroites au milieu de leur case de 16 ;
   avec 16 points pour chacune, « PARTI » montrait un I décollé du T. Elles prennent 11 points
   (2 de moins de chaque côté). */
static int etroite(char c) { return c == 'I' || c == 'i' || c == '1'; }
/* NOUVEAU : icônes des boutons dans les aides (style choisi pour l'édition DX) : 16 lignes, une nuance
   de lettre par point (0 clair ... 6 foncé, comme les lettres du jeu), '.' transparent.
   Fabriquées par un petit programme (cercles et lettres dessinés point par point). */
typedef struct { int w; const char *l[16]; } Icone;
static const Icone ICONE_ROND = { 16, {
    ".....666666.....",
    "...6611111166...",
    "..611111111116..",
    ".61111666611116.",
    ".61116666661116.",
    "6222662222662226",
    "6226622222266226",
    "6226622222266226",
    "6336633333366336",
    "6336633333366336",
    "6333663333663336",
    ".64446666664446.",
    ".64444666644446.",
    "..644444444446..",
    "...6644444466...",
    ".....666666....." } };
static const Icone ICONE_B = { 16, {
    ".....666666.....",
    "...6611111166...",
    "..611111111116..",
    ".61111111111116.",
    ".61116666611116.",
    "6222266226622226",
    "6222266226622226",
    "6222266666222226",
    "6333366336633336",
    "6333366336633336",
    "6333366666333336",
    ".64444444444446.",
    ".64444444444446.",
    "..644444444446..",
    "...6644444466...",
    ".....666666....." } };
static const Icone ICONE_CROIX = { 16, {   /* croix symétrique : traits de 2 points, se croisant sur 2 lignes */
    ".....666666.....",
    "...6611111166...",
    "..611111111116..",
    ".61111111111116.",
    ".61166111166116.",
    "6222266226622226",
    "6222226666222226",
    "6222222662222226",
    "6333333663333336",
    "6333336666333336",
    "6333366336633336",
    ".64466444466446.",
    ".64444444444446.",
    "..644444444446..",
    "...6644444466...",
    ".....666666....." } };
static const Icone ICONE_A = { 16, {
    ".....666666.....",
    "...6611111166...",
    "..611111111116..",
    ".61111111111116.",
    ".61111166111116.",
    "6222226666222226",
    "6222266226622226",
    "6222266226622226",
    "6333366666633336",
    "6333366336633336",
    "6333366336633336",
    ".64444444444446.",
    ".64444444444446.",
    "..644444444446..",
    "...6644444466...",
    ".....666666....." } };
static const Icone ICONE_ECHAP = { 42, {
    ".6666666666666666666666666666666666666666.",
    "611111111111111111111111111111111111111116",
    "611111111111111111111111111111111111111116",
    "611111111111111111111111111111111111111116",
    "611166666611666661661166116666116666611116",
    "622266222226622222662266266226626622662226",
    "622266222226622222662266266226626622662226",
    "622266666226622222666666266666626666622226",
    "633366333336633333663366366336636633333336",
    "633366333336633333663366366336636633333336",
    "633366666633666663663366366336636633333336",
    "644444444444444444444444444444444444444446",
    "644444444444444444444444444444444444444446",
    "644444444444444444444444444444444444444446",
    "655555555555555555555555555555555555555556",
    ".6666666666666666666666666666666666666666." } };
static const Icone ICONE_ESC = { 28, {
    ".66666666666666666666666666.",
    "6111111111111111111111111116",
    "6111111111111111111111111116",
    "6111111111111111111111111116",
    "6111666666116666611666661116",
    "6222662222266222226622222226",
    "6222662222266222226622222226",
    "6222666662226666226622222226",
    "6333663333333336636633333336",
    "6333663333333336636633333336",
    "6333666666366666333666663336",
    "6444444444444444444444444446",
    "6444444444444444444444444446",
    "6444444444444444444444444446",
    "6555555555555555555555555556",
    ".66666666666666666666666666." } };
static const Icone ICONE_ENTREE = { 49, {
    ".66666666666666666666666666666666666666666666666.",
    "6111111111111111111111111111111111111111111111116",
    "6111111111111111111111111111111111111111111111116",
    "6111111111111111111111111111111111111111111111116",
    "6111666666166116616666661666661166666616666661116",
    "6222662222266626622266222662266266222226622222226",
    "6222662222266666622266222662266266222226622222226",
    "6222666662266666622266222666662266666226666622226",
    "6333663333366366633366333666633366333336633333336",
    "6333663333366336633366333663663366333336633333336",
    "6333666666366336633366333663366366666636666663336",
    "6444444444444444444444444444444444444444444444446",
    "6444444444444444444444444444444444444444444444446",
    "6444444444444444444444444444444444444444444444446",
    "6555555555555555555555555555555555555555555555556",
    ".66666666666666666666666666666666666666666666666." } };
static const Icone ICONE_ENTER = { 42, {
    ".6666666666666666666666666666666666666666.",
    "611111111111111111111111111111111111111116",
    "611111111111111111111111111111111111111116",
    "611111111111111111111111111111111111111116",
    "611166666616611661666666166666616666611116",
    "622266222226662662226622266222226622662226",
    "622266222226666662226622266222226622662226",
    "622266666226666662226622266666226666622226",
    "633366333336636663336633366333336666333336",
    "633366333336633663336633366333336636633336",
    "633366666636633663336633366666636633663336",
    "644444444444444444444444444444444444444446",
    "644444444444444444444444444444444444444446",
    "644444444444444444444444444444444444444446",
    "655555555555555555555555555555555555555556",
    ".6666666666666666666666666666666666666666." } };
/* icône selon l'appareil utilisé en dernier : '\x06' retour (Rond, B, ECHAP / ESC),
   '\x07' valider (Croix, A, ENTREE / ENTER) */
static const Icone *icone(char c) {
    int a = pads_appareil();
    if (c == '\x06') return a == 2 ? &ICONE_ROND : a == 1 ? &ICONE_B : g_cfg.langue ? &ICONE_ECHAP : &ICONE_ESC;
    return a == 2 ? &ICONE_CROIX : a == 1 ? &ICONE_A : g_cfg.langue ? &ICONE_ENTREE : &ICONE_ENTER;
}
/* NOUVEAU : tabulation '\t' : le texte reprend à s_tab points du début de la ligne (colonne des
   valeurs OUI / NON de la page MANETTE, édition DX) */
static int s_tab;
static int largeur_texte(const char *t) {
    int w = 0;
    for (; *t; t++) w = *t == '\t' ? s_tab : w + ((*t == '\x06' || *t == '\x07') ? icone(*t)->w + 2 : etroite(*t) ? 11 : 16);
    return w;
}
int interface_largeur_retour(void) { return largeur_texte("\x06: "); }
/* NOUVEAU : « _ » (absent de l'alphabet du jeu) : le « - » descendu au pied des lettres */
static int descente_souligne(void) {
    static int d = -1;
    if (d >= 0) return d;
    int bas_tiret = 0, bas_lettre = 0, kt = case_lettre('-'), ka = case_lettre('E');
    for (int j = 0; j < 16; j++) for (int i = 0; i < 16; i++) {
        uint8_t v = s_moji[(kt / 16) * 16 + j][(kt % 16) * 16 + i], w = s_moji[(ka / 16) * 16 + j][(ka % 16) * 16 + i];
        if (v >= 160 && v <= 166) bas_tiret = j;
        if (w >= 160 && w <= 166) bas_lettre = j;
    }
    return d = bas_lettre > bas_tiret ? bas_lettre - bas_tiret : 0;
}
static void ecrire(uint32_t *rgb, int x, int y, const char *t) {
    if (s_moji_ok != 1) return;
    int x0 = x;
    for (; *t; x += etroite(*t) ? 11 : 16, t++) {
        if (*t == '\t') { x = x0 + s_tab - 16; continue; }      /* (la boucle ajoute 16) */
        if (*t == '\x06' || *t == '\x07') {                  /* NOUVEAU : icône de bouton (retour / valider) */
            const Icone *ic = icone(*t);
            for (int j = 0; j < 16; j++) for (int i = 0; i < ic->w; i++) {
                char v = ic->l[j][i]; int px = x + i, py = y + j;
                if (v != '.' && px >= 0 && px < 640 && py >= 0 && py < 480) rgb[py * 640 + px] = s_coul[v - '0'];
            }
            x += ic->w + 2 - 16;                                 /* (la boucle ajoute 16) */
            continue;
        }
        int c = case_lettre(*t == '_' ? '-' : *t), dy = *t == '_' ? descente_souligne() : 0;
        if (c < 0) continue;
        int cx = (c % 16) * 16, cy = (c / 16) * 16, dx = etroite(*t) ? -2 : 0;
        for (int j = 0; j < 16; j++) {
            int py = y + j + dy; if (py < 0 || py >= 480 || j + dy > 15) continue;
            for (int i = 0; i < 16; i++) {
                int px = x + dx + i; if (px < 0 || px >= 640) continue;
                uint8_t v = s_moji[cy + j][cx + i];
                if (v >= 160 && v <= 166) rgb[py * 640 + px] = s_coul[v - 160];
            }
        }
    }
}
static void ecrire_centre(uint32_t *rgb, int y, const char *t) { ecrire(rgb, 320 - largeur_texte(t) / 2, y, t); }
/* ligne centrée ; commençant par '\x05' : en rouge (alerte) */
static void ecrire_ligne(uint32_t *rgb, int y, const char *t) {
    if (t[0] != '\x05') { ecrire_centre(rgb, y, t); return; }
    uint32_t sauve[7]; memcpy(sauve, s_coul, sizeof sauve);
    for (int k = 0; k < 7; k++) { uint32_t g = RGB_MENU[k][1]; s_coul[k] = 0xFF000000u | g << 16 | (g / 5) << 8 | (g / 6); }
    ecrire_centre(rgb, y, t + 1);
    memcpy(s_coul, sauve, sizeof sauve);
}
/* bande assombrie derrière un message posé sur le jeu */
static void assombrir(uint32_t *rgb, int y0, int y1) {
    for (int y = y0 < 0 ? 0 : y0; y < y1 && y < 480; y++)
        for (int x = 0; x < 640; x++) { uint32_t *p = &rgb[y * 640 + x]; *p = 0xFF000000u | ((*p >> 2) & 0x3F3F3F); }
}

/* ---------------- menu titre ---------------- */
static int s_page;                         /* 0 menu, 1 ONLINE (HOST / JOIN), 2 adresse de l'hôte */
static char s_adresse[48];
static DWORD s_clignote;

int interface_page(void) { return s_page; }
/* NOUVEAU : partie trouvée sur le réseau de la maison (page de l'adresse). L'adresse de l'hôte est
   remplie toute seule, « PARTIE TROUVEE ! » clignote, et on rejoint au bout de 3 secondes.
   Si le joueur touche à l'adresse, plus rien n'est automatique jusqu'à la prochaine visite. */
static char s_local[48];                   /* adresse remplie automatiquement ("" : aucune) */
static DWORD s_local_depuis;               /* quand elle a été trouvée */
static int s_local_refus;                  /* le joueur a modifié l'adresse : pas d'automatique */
static int local_actif(void) { return s_local[0] && !strcmp(s_adresse, s_local); }
void interface_page_choisir(int p) {
    if (p == 2 && s_page != 2) {
        if (s_local[0] && !strcmp(s_adresse, s_local)) s_adresse[0] = 0;   /* ancienne adresse trouvée : oubliée */
        s_local[0] = 0; s_local_refus = 0; s_local_depuis = 0;
        bp_en_ligne_local_oublier();                         /* anciennes annonces : ignorées */
    }
    s_page = p;
}
/* appelée à chaque image sur la page de l'adresse ; 1 = rejoindre maintenant (3 s écoulées).
   CORRECTION : une fois la partie trouvée et l'adresse remplie, on ne l'efface plus jamais tout
   seul (avant, une annonce perdue effaçait l'adresse : elle clignotait et la connexion ne partait
   jamais). C'est comme si le joueur avait tapé l'adresse, et Entrée est « appuyée » 3 s après. */
int interface_local_maj(void) {
    if (s_local_refus) return 0;                                   /* le joueur a pris la main */
    if (!s_local[0]) {
        char a[48];
        if (!s_adresse[0] && bp_en_ligne_local(a, sizeof a)) {
            strcpy(s_local, a); strcpy(s_adresse, a); s_local_depuis = GetTickCount();
            bp_log("EN LIGNE : adresse remplie toute seule (%s), connexion dans 3 s", a);
        }
        return 0;
    }
    if (strcmp(s_adresse, s_local)) {                              /* adresse modifiée : plus d'automatique */
        s_local[0] = 0; s_local_refus = 1;
        bp_log("EN LIGNE : adresse modifiée, connexion automatique annulée");
        return 0;
    }
    return GetTickCount() - s_local_depuis >= 3000;
}
int interface_local_trouve(void) { return local_actif(); }
const char *interface_adresse(void) { return s_adresse; }

/* ---- pages du menu OPTIONS (3 OPTIONS, 4 CONTROLLER, 5 DISPLAY, 6 SOUND) ---- */
static const char *oui_non(int v) { return v ? TX("ON", "OUI") : TX("OFF", "NON"); }
static char s_ligne[4][32];
static int s_affichage_depart[3] = { -1 };                    /* fenêtre, lissage, vsync au lancement */
static int *reglage(int page, int i) {                        /* réglage de la ligne i, NULL si aucun */
    if (page == 4) return i == 0 ? &g_cfg.rumble : i == 1 ? &g_cfg.light : NULL;
    if (page == 5) return i == 0 ? &g_cfg.windowed : NULL;   /* les autres réglages restent dans BuildingPanic.ini */
    if (page == 6) return i == 0 ? &g_cfg.music : i == 1 ? &g_cfg.effects : NULL;
    if (page == 7) return i == 0 ? &g_cfg.langue : NULL;
    return NULL;
}
/* change le réglage de la ligne (sens -1 / +1, 0 = Entrée) */
void interface_option_changer(int i, int sens) {
    if (s_affichage_depart[0] < 0) { s_affichage_depart[0] = g_cfg.windowed; s_affichage_depart[1] = g_cfg.smooth; s_affichage_depart[2] = g_cfg.vsync; }
    int *v = reglage(s_page, i); if (!v) return;
    if (s_page == 6) { *v += sens ? sens : 1; if (*v > 10) *v = sens ? 10 : 0; if (*v < 0) *v = 0; }
    else *v = !*v;
    if (s_page == 4 && i == 0 && *v) pads_vibration_essai();   /* VIBRATION mise sur ON : on la sent */
    if (s_page == 7) { interface_langue_appliquer(); ressources_langue_changee(); }   /* textes déjà affichés aussi */             /* écran des touches dans la nouvelle langue */
}
/* l'affichage demande-t-il une relance (plein écran / fenêtre, lissage, vsync) ? */
/* aperçu de la lumière PS5 : page CONTROLLER, curseur sur PS5 LIGHT ; 0 aucun, 1 bleu/vert en alternance, 2 éteinte */
int interface_apercu_lumiere(void) {
    void *d = *(void **)0x0045E5D0; if (!d) return 0;
    uint8_t *s = *(uint8_t **)((uint8_t *)d + 8);
    if (!s || *(uint32_t *)s != 0x0042FEB0 || s_page != 4 || F(uint16_t, s, 0x8DA) != 1) return 0;
    return g_cfg.light ? 1 : 2;
}
int interface_affichage_change(void) {
    return s_affichage_depart[0] >= 0 && (g_cfg.windowed != s_affichage_depart[0] || g_cfg.smooth != s_affichage_depart[1] || g_cfg.vsync != s_affichage_depart[2]);
}

/* lignes du menu selon la page et le mode ; renvoie leur nombre */
int interface_lignes(const char **l) {
    if (s_page == 1) { l[0] = TX("HOST GAME", "HEBERGER"); l[1] = TX("JOIN GAME", "REJOINDRE"); return 2; }
    if (s_page == 9) { l[0] = TX("1 PLAYER", "1 JOUEUR"); l[1] = TX("2 PLAYERS", "2 JOUEURS"); return 2; }   /* NOUVEAU : AVENTURE */
    if (s_page == 3) {
        l[0] = TX("CONTROLS", "TOUCHES"); l[1] = TX("CONTROLLER", "MANETTE"); l[2] = TX("DISPLAY", "AFFICHAGE");
        l[3] = TX("SOUND", "SON"); l[4] = TX("LANGUAGE", "LANGUE"); return 5;
    }
    if (s_page == 4) {
        /* CHANGEMENT (édition DX) : OUI / NON alignés en colonne, un espace après les
           deux-points de l'intitulé le plus long */
        const char *a = TX("VIBRATION:", "VIBRATIONS:"), *b = TX("LIGHTS:", "LUMIERES:");
        int la = largeur_texte(a), lb = largeur_texte(b);
        s_tab = (la > lb ? la : lb) + 16;
        snprintf(s_ligne[0], 32, "%s\t%s", a, oui_non(g_cfg.rumble));
        snprintf(s_ligne[1], 32, "%s\t%s", b, oui_non(g_cfg.light));
        l[0] = s_ligne[0]; l[1] = s_ligne[1]; return 2;
    }
    if (s_page == 5) {
        snprintf(s_ligne[0], 32, TX("SCREEN:  %s", "ECRAN:  %s"), g_cfg.windowed ? TX("WINDOW", "FENETRE") : TX("FULL", "PLEIN"));
        l[0] = s_ligne[0]; return 1;
    }
    if (s_page == 6) {
        /* flèches seulement dans le sens possible (pas de gauche à 0, pas de droite à 10) */
        snprintf(s_ligne[0], 32, TX("MUSIC:    %s %02d %s", "MUSIQUE:    %s %02d %s"), g_cfg.music > 0 ? "\x03" : " ", g_cfg.music, g_cfg.music < 10 ? "\x04" : " ");
        snprintf(s_ligne[1], 32, TX("EFFECTS:  %s %02d %s", "BRUITAGES:  %s %02d %s"), g_cfg.effects > 0 ? "\x03" : " ", g_cfg.effects, g_cfg.effects < 10 ? "\x04" : " ");
        l[0] = s_ligne[0]; l[1] = s_ligne[1]; return 2;
    }
    if (s_page == 7) {
        snprintf(s_ligne[0], 32, "%s:  %s", TX("LANGUAGE", "LANGUE"), g_cfg.langue ? "FRANCAIS" : "ENGLISH");
        l[0] = s_ligne[0]; return 1;
    }
    if (s_page == 2) { l[0] = TX("HOST ADDRESS:", "ADRESSE HOTE:"); return 1; }
    if (bp_en_ligne_actif()) {
        /* CHANGEMENT (édition DX) : AVENTURE et VERSUS au lieu de NOUVELLE PARTIE (à 2, en ligne) */
        l[0] = TX("ADVENTURE", "AVENTURE"); l[1] = "VERSUS"; l[2] = TX("LEADERBOARD", "CLASSEMENT");
        l[3] = TX("LEAVE ONLINE", "QUITTER EN LIGNE"); return 4;
    }
    /* CHANGEMENT (édition DX) : AVENTURE (puis 1 ou 2 joueurs) et VERSUS au lieu de 1 / 2 JOUEURS */
    l[0] = TX("ADVENTURE", "AVENTURE"); l[1] = "VERSUS"; l[2] = TX("ONLINE", "EN LIGNE");
    l[3] = TX("LEADERBOARD", "CLASSEMENT"); l[4] = "OPTIONS"; l[5] = TX("EXIT GAME", "QUITTER"); return 6;
}
int interface_y_ligne(int i) {                               /* centre (le curseur d'origine : 256, 288, 320) */
    /* menus de 2 lignes (ONLINE, menu en ligne) : une ligne plus bas, sinon ils paraissent trop hauts */
    /* nombre de lignes de la page (sans refabriquer les textes : appelé plusieurs fois par image) */
    static const int NB[10] = { 6, 2, 0, 5, 2, 1, 2, 1, 0, 2 };
    int n = s_page == 0 && bp_en_ligne_actif() ? 4 : s_page >= 0 && s_page < 10 ? NB[s_page] : 0;
    int bas = s_page == 1 || s_page == 9;
    /* CHANGEMENT (édition DX) : menu principal (6 lignes) et OPTIONS (5 lignes) centrés en
       y 328, entre le logo et le copyright (avant : 240 + 32 i, trop haut depuis la ligne DISCORD retirée) */
    if (n >= 6 || s_page == 3) return 328 - (n - 1) * 16 + 32 * i;
    if (s_page >= 4 && s_page <= 7) return 304 - (n - 1) * 16 + 32 * i;        /* réglages : centrés entre le logo et l'aide */
    return 256 + 32 * (i + bas);
}


/* saisie de l'adresse : touches du clavier (message WM_CHAR) et collage */
void interface_caractere(unsigned c) {
    if (s_page != 2) return;
    size_t n = strlen(s_adresse);
    if (c == 0x16) {                                            /* Ctrl+V : coller */
        if (!OpenClipboard(NULL)) return;
        HANDLE h = GetClipboardData(CF_TEXT);
        const char *t = h ? (const char *)GlobalLock(h) : NULL;
        if (t) {
            for (; *t && n < sizeof s_adresse - 1; t++)
                if ((*t >= '0' && *t <= '9') || *t == '.' || *t == ':' || *t == '-' || (*t >= 'a' && *t <= 'z') || (*t >= 'A' && *t <= 'Z'))
                    s_adresse[n++] = (*t >= 'a' && *t <= 'z') ? *t - 32 : *t;
            s_adresse[n] = 0;
            GlobalUnlock(h);
        }
        CloseClipboard();
        return;
    }
    if (c >= 'a' && c <= 'z') c -= 32;
    if (((c >= '0' && c <= '9') || c == '.' || c == ':' || c == '-' || (c >= 'A' && c <= 'Z')) && n < sizeof s_adresse - 1) {
        s_adresse[n] = (char)c; s_adresse[n + 1] = 0;
    }
}
/* manette ou flèches sur l'adresse : haut / bas changent le dernier caractère, droite en ajoute un */
void interface_adresse_manette(int haut, int bas, int droite) {
    static const char roue[] = "0123456789.";
    size_t n = strlen(s_adresse);
    if (droite && n < sizeof s_adresse - 1) { s_adresse[n] = '0'; s_adresse[n + 1] = 0; return; }
    if (!(haut || bas)) return;
    if (!n) { s_adresse[0] = '0'; s_adresse[1] = 0; n = 1; if (haut) return; }
    const char *p = strchr(roue, s_adresse[n - 1]);
    int k = p ? (int)(p - roue) : 0, m = (int)sizeof roue - 1;
    k = (k + (haut ? 1 : m - 1)) % m;
    s_adresse[n - 1] = roue[k];
}
void interface_adresse_effacer(void) { size_t n = strlen(s_adresse); if (n) s_adresse[n - 1] = 0; }

/* le menu est-il affiché ? (scène titre, curseur présent, pas dans l'écran des touches) */
#define VT_TITRE 0x0042FEB0u
static void *scene_choix(void) {                               /* choix du personnage / du monde (scène 3) */
    void *d = *(void **)0x0045E5D0; if (!d) return NULL;
    void *s = *(void **)((uint8_t *)d + 8);
    return s && *(uint32_t *)s == 0x0042FBC0 ? s : NULL;
}
static void *scene_titre(void) {
    void *d = *(void **)0x0045E5D0; if (!d) return NULL;
    void *s = *(void **)((uint8_t *)d + 8);
    return s && *(uint32_t *)s == VT_TITRE ? s : NULL;
}

/* NOUVEAU (édition DX) : le cadre du choix (curseur 0x8F8 de la scène 3) prend la couleur
   du héros qu'il entoure : bleu pour le héros au casque (personnage 0), vert d'origine pour
   l'autre. Choix du personnage : animations 0 et 2, cadre 224 × 224 ; choix du niveau :
   animations 1 et 3, cadre 96 × 224 (couleur du héros choisi par le joueur 1). Centré sur
   l'objet, bord de 8 points. Ses trois verts (48,160,16), (160,208,64), (192,240,144) deviennent
   des bleus en permutant les composantes (r, v, b) -> (b, r, v) : les fondus sont gardés.
   L'intérieur (portraits, étiquettes) n'est pas touché.
   CORRECTION : avant, seul le choix du niveau était concerné ; au retour vers le choix du
   personnage, le cadre repassait au vert d'origine. */
static void cadre_bleu(uint32_t *rgb) {
    uint8_t *s = scene_choix(); if (!s || s[0x8D8] != 0) return;
    uint8_t *o = F(uint8_t *, s, 0x8F8);
    if (!o || !F(int, o, 0x2C)) return;
    uint16_t a = F(uint16_t, o, 0x66); if (a > 3) return;
    int dx = (a == 1 || a == 3) ? 48 : 112, dy = 112;
    int cx = F(int, o, 0x14), cy = F(int, o, 0x18);
    for (int y = cy - dy; y < cy + dy; y++) {
        if (y < 0 || y >= 480) continue;
        int bord_y = y < cy - dy + 8 || y >= cy + dy - 8;
        for (int x = cx - dx; x < cx + dx; x++) {
            if (x < 0 || x >= 640) continue;
            if (!bord_y && x >= cx - dx + 8 && x < cx + dx - 8) continue;     /* intérieur */
            uint32_t *q = &rgb[y * 640 + x]; int r = *q >> 16 & 255, v = *q >> 8 & 255, bl = *q & 255;
            if (v <= r || v <= bl) continue;                              /* pas un vert du cadre */
            *q = 0xFF000000u | (uint32_t)bl << 16 | (uint32_t)r << 8 | (uint32_t)v;
        }
    }
}

/* NOUVEAU (édition DX : crénelage du contour bleu du logo) : le jeu tourne en 640 × 480 et
   ses images n'ont pas de demi-transparence (une couleur est transparente ou non) : les bords
   arrondis du logo tombaient en marches d'escalier. Au menu, le logo lissé (logo_dx.rgba, couleurs
   complètes et opacité progressive sur les bords) est donc dessiné ici par-dessus l'image du jeu
   (BMP_TITLE, objet 0x8E8 centré en (320, 140)), dont les bords sont rentrés d'un point. Il suit
   les fondus du menu. */
extern const uint8_t bp_logo_dx_rgba[560 * 160 * 4];
static void logo_lisse(uint32_t *rgb, uint8_t *s) {
    uint8_t *o = F(uint8_t *, s, 0x8E8);
    if (!o || !F(int, o, 0x2C)) return;
    int x0 = F(int, o, 0x14) - 280, y0 = F(int, o, 0x18) - 80;
    int lum = (s_coul[0] >> 8 & 255) * 256 / 248; if (lum > 256) lum = 256;
    for (int y = 0; y < 160; y++) {
        int py = y0 + y; if (py < 0 || py >= 480) continue;
        const uint8_t *q = bp_logo_dx_rgba + y * 560 * 4;
        for (int x = 0; x < 560; x++, q += 4) {
            int a = q[3], px = x0 + x; if (!a || px < 0 || px >= 640) continue;
            uint32_t *d = &rgb[py * 640 + px], v = *d;
            int r = q[0] * lum >> 8, g = q[1] * lum >> 8, b = q[2] * lum >> 8;
            r = ((v >> 16 & 255) * (255 - a) + r * a) / 255; g = ((v >> 8 & 255) * (255 - a) + g * a) / 255; b = ((v & 255) * (255 - a) + b * a) / 255;
            *d = 0xFF000000u | (uint32_t)r << 16 | (uint32_t)g << 8 | (uint32_t)b;
        }
    }
}

/* NOUVEAU : attente de l'autre joueur en ligne. Simple bandeau en bas de l'image (l'écran n'est
   plus assombri : il clignotait quand le jeu repartait par à-coups). Coupure : écran assombri. */
void interface_bandeau_attente(uint32_t *rgb) {
    charger_moji(); couleurs_scene(NULL, NULL, 256);
    if (bp_en_ligne_coupure()) {
        for (int i = 0; i < 640 * 480; i++) rgb[i] = 0xFF000000u | ((rgb[i] >> 2) & 0x3F3F3F);
        ecrire_ligne(rgb, 226, TX("\x05" "CONNECTION LOST", "\x05" "CONNEXION PERDUE")   /* CORRECTION : "\x05C" était lu comme un seul caractère (\x5C) */);
        ecrire_ligne(rgb, 254, TX("RECONNECTING...", "RECONNEXION..."));
        return;
    }
    /* CHANGEMENT (édition DX) : plus de message « EN ATTENTE DU JOUEUR » pour les petites
       attentes, il restait parfois affiché sans raison ; seule une vraie coupure est signalée */
}

/* NOUVEAU : classement : une flèche clignote à côté du titre, vers l'autre tableau
   (→ à droite de « MODE 1 JOUEUR », ← à gauche de « MODE 2 JOUEURS ») */
/* bleu du héros au casque (texte du joueur 2 : écran de victoire du versus, saisie du nom) */
static const uint8_t BLEU[7][3] = { { 232, 248, 255 }, { 168, 216, 255 }, { 96, 168, 248 }, { 48, 112, 232 },
                                    { 24, 72, 192 }, { 16, 48, 136 }, { 8, 24, 80 } };
static void couleurs_bleues(void) {
    for (int k = 0; k < 7; k++) s_coul[k] = 0xFF000000u | (uint32_t)BLEU[k][0] << 16 | BLEU[k][1] << 8 | BLEU[k][2];
}
/* NOUVEAU (édition DX) : saisie du nom au classement :
   - « ENTREZ LE NOM DU JOUEUR 1 » (au joueur 2 : « JOUEUR 2 » en bleu) ;
   - « ↑↓: LETTRE   [retour]: EFFACER   [valider]: FIN », avec les boutons de l'appareil utilisé ;
   - une flèche fixe devant le rang de chaque record (au lieu d'un « | » clignotant) */
static void saisie_nom(uint32_t *rgb, const uint32_t *lut) {
    int j, y[2], deux;
    if (!ecrans_saisie_nom_infos(&j, y, &deux)) return;
    uint8_t *d = *(uint8_t **)0x0045E5D0; uint8_t *s = *(uint8_t **)(d + 8);
    charger_moji(); couleurs_scene(s, lut, 256);
    uint32_t vert[7]; memcpy(vert, s_coul, sizeof vert);
    for (int k = 0; k < 2; k++) {
        if (y[k] < 0) continue;
        if (k == 1) couleurs_bleues();
        ecrire(rgb, 104, y[k], "\x04");
        memcpy(s_coul, vert, sizeof s_coul);
    }
    const char *debut = TX("ENTER THE NAME OF ", "ENTREZ LE NOM DU "), *qui = j ? TX("PLAYER 2", "JOUEUR 2") : TX("PLAYER 1", "JOUEUR 1");
    int x = 320 - (largeur_texte(debut) + largeur_texte(qui)) / 2;
    ecrire(rgb, x, 422, debut);
    if (j == 1) couleurs_bleues();
    ecrire(rgb, x + largeur_texte(debut), 422, qui);
    memcpy(s_coul, vert, sizeof s_coul);
    ecrire_centre(rgb, 450, TX("\x01\x02: LETTER   \x06: ERASE   \x07: DONE", "\x01\x02: LETTRE   \x06: EFFACER   \x07: FIN"));
    (void)deux;
}
static void fleches_classement(uint32_t *rgb, const uint32_t *lut) {
    uint8_t *d = *(uint8_t **)0x0045E5D0; if (!d) return;
    uint8_t *s = *(uint8_t **)(d + 8);
    if (!s || *(uint32_t *)s != 0x0042FB78 || F(uint16_t, s, 0x8D0) != 1) return;   /* classement, consultation */
    int etape = F(uint8_t, s, 0x8D8);
    if (etape > 1 || (GetTickCount() / 400) % 2) return;
    uint8_t *o = F(uint8_t *, s, 0x9E4 + etape * 4); if (!o) return;
    int x = F(int, o, 0x14), y = F(int, o, 0x18) - 8;
    charger_moji(); couleurs_scene(s, lut, 256);
    if (etape == 0) ecrire(rgb, x + 98 + 10, y, "\x04");
    else ecrire(rgb, x - 106 - 10 - 16, y, "\x03");
}

/* NOUVEAU (édition DX ; remplace le texte caché « NOSPERAD ») : sous le
   copyright de D-Yama, une ligne fixe dans la même petite police et les mêmes couleurs :
   « 2026 EDITION DX PAR NOSPERAD » (anglais : « 2026 DX EDITION BY NOSPERAD »), son année sous
   « 2001 » ; et la version du jeu (« V1.0 ») en bas à droite. Le copyright (objet 0x8F0, image
   256 × 8 à taille réelle) est centré en (320, 448), soit x 192 à 448, y 444 à 452 : « 2001 »
   commence au point 13 de l'image, soit x = 205 à l'écran ; notre ligne va 2 points dessous.
   Les deux lignes suivent les fondus du menu. */
static void petite_ligne(uint32_t *rgb, int x0, int y0, const char *t) {
    static uint8_t niv[8][320];
    int w = ressources_petit_texte(t, niv);
    int lum = (s_coul[0] >> 8 & 255) * 256 / 248; if (lum > 256) lum = 256;   /* fondus */
    for (int j = 0; j < 8; j++) for (int i = 0; i < w; i++) {
        int n = niv[j][i]; if (!n) continue;
        int px = x0 + i, py = y0 + j; if (px < 0 || px >= 640 || py < 0 || py >= 480) continue;
        uint8_t c[3]; ressources_niveau_rgb(n, c);
        rgb[py * 640 + px] = 0xFF000000u | (uint32_t)(c[0] * lum / 256) << 16 | (uint32_t)(c[1] * lum / 256) << 8 | (uint32_t)(c[2] * lum / 256);
    }
}
/* CHANGEMENT (édition DX) : le copyright et notre ligne sont centrés sous les choix du menu
   principal (texte à partir de x = 232, centre = 232 + moitié de la ligne la plus large), et non
   plus alignés sur « 2001 ». Le copyright est placé par ecrans.c avec interface_x_copyright(). */
static int centre_menu(void) {
    const char *l[6] = { TX("ADVENTURE", "AVENTURE"), "VERSUS", TX("ONLINE", "EN LIGNE"),
                         TX("LEADERBOARD", "CLASSEMENT"), "OPTIONS", TX("EXIT GAME", "QUITTER") };
    int m = 0; for (int i = 0; i < 6; i++) { int w = largeur_texte(l[i]); if (w > m) m = w; }
    return 232 + m / 2;
}
int interface_x_copyright(void) {                                  /* centre de l'objet 0x8F0 (image de 256 points) */
    static uint8_t niv[8][320];
    int fin = g_cfg.langue ? 104 + ressources_petit_texte("TOUS DROITS RESERVES.", niv) : 253;   /* fin du texte dans l'image */
    return centre_menu() - fin / 2 + 128;
}
static void credits_version(uint32_t *rgb, uint8_t *s) {
    uint8_t *cr = F(uint8_t *, s, 0x8F0);
    if (cr && F(int, cr, 0x2C) && F(int, cr, 0x18) == 0x1C0) {
        F(int, cr, 0x14) = interface_x_copyright();                /* suit aussi un changement de langue */
        const char *t = g_cfg.langue ? "2026 EDITION DX PAR NOSPERAD." : "2026 DX EDITION BY NOSPERAD.";
        static uint8_t niv[8][320];
        petite_ligne(rgb, centre_menu() - ressources_petit_texte(t, niv) / 2, 454, t);
    }
    static uint8_t niv[8][320];
    int w = ressources_petit_texte("V" BP_VERSION, niv);
    petite_ligne(rgb, 640 - 8 - w, 468, "V" BP_VERSION);           /* coin en bas à droite */
}

/* ---------------- NOUVEAU : mode VERSUS (textes et écran de victoire) ----------------
   État tenu par niveaux_speciaux.c (versus_etat) ; tout est compté en images du jeu. */
typedef struct { int ok, w, h, pas; const uint8_t *px; uint32_t pal[256]; uint8_t cle; } ImageRes;
/* image 8 bits des ressources du jeu (lue sur place) ; cle = couleur transparente (coin haut gauche) */
static void image_res(ImageRes *im, const char *nom) {
    if (im->ok) return;
    im->ok = -1;
    HRSRC r = FindResourceA(g_image_jeu, nom, (LPCSTR)RT_BITMAP);
    const BITMAPINFOHEADER *h = r ? (const BITMAPINFOHEADER *)LockResource(LoadResource(g_image_jeu, r)) : NULL;
    if (!h || h->biBitCount != 8 || h->biHeight <= 0) { bp_log("Interface : %s inattendu", nom); return; }
    int nc = h->biClrUsed ? (int)h->biClrUsed : 256;
    const RGBQUAD *q = (const RGBQUAD *)((const uint8_t *)h + h->biSize);
    for (int i = 0; i < nc; i++) im->pal[i] = (uint32_t)q[i].rgbRed << 16 | (uint32_t)q[i].rgbGreen << 8 | q[i].rgbBlue;
    im->px = (const uint8_t *)(q + nc);
    im->w = h->biWidth; im->h = h->biHeight; im->pas = (im->w + 3) & ~3;
    im->cle = im->px[(im->h - 1) * im->pas];                    /* coin haut gauche (image à l'envers) */
    im->ok = 1;
}
static uint32_t lumiere_rgb(uint32_t c, int lum) {
    return 0xFF000000u | ((c >> 16 & 255) * lum / 256) << 16 | ((c >> 8 & 255) * lum / 256) << 8 | (c & 255) * lum / 256;
}
/* copie le rectangle (sx, sy, sw, sh) de l'image, agrandi e/16 fois, centré sur (cx, cy) */
static void image_dessiner(uint32_t *rgb, const ImageRes *im, int sx, int sy, int sw, int sh, int cx, int cy, int e, int lum) {
    if (im->ok != 1) return;
    int dw = sw * e / 16, dh = sh * e / 16, x0 = cx - dw / 2, y0 = cy - dh / 2;
    for (int y = 0; y < dh; y++) {
        int py = y0 + y; if (py < 0 || py >= 480) continue;
        const uint8_t *ligne = im->px + (im->h - 1 - (sy + y * sh / dh)) * im->pas;
        for (int x = 0; x < dw; x++) {
            int px = x0 + x; if (px < 0 || px >= 640) continue;
            uint8_t v = ligne[sx + x * sw / dw];
            if (v != im->cle) rgb[py * 640 + px] = lumiere_rgb(im->pal[v], lum);
        }
    }
}
/* texte agrandi e/16 fois, centré sur (cx, cy) ; coul = 7 nuances (claire -> foncée) */
static void texte_grand(uint32_t *rgb, int cx, int cy, const char *t, int e, const uint32_t *coul) {
    if (s_moji_ok != 1) return;
    int w = largeur_texte(t) * e / 16, n = 16 * e / 16, x = cx - w / 2, y0 = cy - n / 2;
    for (; *t; t++) {
        int c = case_lettre(*t), lw = (etroite(*t) ? 11 : 16) * e / 16, dx = etroite(*t) ? -2 * e / 16 : 0;
        if (c >= 0)
            for (int y = 0; y < n; y++) for (int i = 0; i < n; i++) {
                uint8_t v = s_moji[(c / 16) * 16 + y * 16 / n][(c % 16) * 16 + i * 16 / n];
                if (v < 160 || v > 166) continue;
                int px = x + dx + i, py = y0 + y;
                if (px >= 0 && px < 640 && py >= 0 && py < 480) rgb[py * 640 + px] = coul[v - 160];
            }
        x += lw;
    }
}
/* une coupe du haut de l'écran (grande coupe de BMP_WINCUP, 24 x 24) centrée sur (cx, cy) :
   gagnée, elle est dessinée ; sinon on voit sa forme en sombre, bordée de pointillés */
static void coupe_hud(uint32_t *rgb, const ImageRes *im, int cx, int cy, int pleine, int lum) {
    if (im->ok != 1) return;
    if (pleine) { image_dessiner(rgb, im, 0, 16, 24, 24, cx, cy, 16, lum); return; }
    /* forme sombre élargie d'un point tout autour (sinon, pointillés compris, elle paraissait
       plus petite que la vraie coupe) ; les pointillés sont sur ce bord ajouté */
    #define DEDANS(x, y) ((x) >= 0 && (x) < 24 && (y) >= 0 && (y) < 24 && im->px[(im->h - 1 - (16 + (y))) * im->pas + (x)] != im->cle)
    #define LARGE(x, y) (DEDANS(x, y) || DEDANS((x) - 1, y) || DEDANS((x) + 1, y) || DEDANS(x, (y) - 1) || DEDANS(x, (y) + 1))
    uint32_t point = lumiere_rgb(0xB0A070, lum);
    for (int y = -1; y < 25; y++) for (int x = -1; x < 25; x++) {
        if (!LARGE(x, y)) continue;
        int px = cx - 12 + x, py = cy - 12 + y;
        if (px < 0 || px >= 640 || py < 0 || py >= 480) continue;
        uint32_t *p = &rgb[py * 640 + px];
        if (!DEDANS(x, y) && ((x + y) & 1)) *p = point;               /* pointillés */
        else *p = 0xFF000000u | ((*p >> 2) & 0x3F3F3F);                 /* forme sombre */
    }
    #undef LARGE
    #undef DEDANS
}
static void versus_noir(uint32_t *rgb, int noir) {
    /* transition vers une autre manche : l'écran passe au noir par-dessus tout (0,4 s) et y reste
       jusqu'à la nouvelle scène, qui s'ouvre elle-même en fondu : rien de l'ancienne carte ne
       peut réapparaître entre les deux */
    int a = noir >= 24 ? 0 : 256 - noir * 256 / 24;
    for (int i = 0; i < 640 * 480; i++) {
        uint32_t p = rgb[i];
        rgb[i] = 0xFF000000u | ((p >> 16 & 255) * a / 256) << 16 | ((p >> 8 & 255) * a / 256) << 8 | (p & 255) * a / 256;
    }
}
static void versus_dessiner_tout(uint32_t *rgb, const uint32_t *lut);
static void versus_dessiner(uint32_t *rgb, const uint32_t *lut) {
    /* garde de noir : entre la fin d'une manche (écran au noir) et les premières images de la
       suivante, l'ancienne scène est détruite et la nouvelle pas encore fondue : on reste au noir
       (sinon les personnages réapparaissaient une fraction de seconde) ; 30 images au plus */
    static int garde, entree;
    #define NOIR_TOUT() for (int i = 0; i < 640 * 480; i++) rgb[i] = 0xFF000000u
    const BPVersus *v = versus_etat();
    if (!v->actif) {
        if (garde && garde++ < 30) NOIR_TOUT();
        else garde = 0;
        return;
    }
    if (garde) { garde = 0; entree = 4; }
    versus_dessiner_tout(rgb, lut);
    if (v->noir) { versus_noir(rgb, v->noir); if (v->noir >= 24) garde = 1; }
    if (entree) { entree--; NOIR_TOUT(); }
    #undef NOIR_TOUT
}
static void versus_dessiner_tout(uint32_t *rgb, const uint32_t *lut) {
    const BPVersus *v = versus_etat();
    charger_moji();
    couleurs_scene(partie_scene(), lut, 256);
    int lum = (s_coul[0] >> 16 & 255) * 256 / 248; if (lum > 256) lum = 256;   /* suit les fondus */
    /* le « 1-1 » (monde-niveau) de la barre du bas n'a pas de sens en versus : on le recouvre avec
       la même barre prise 512 points plus loin (motif de briques de 128 points, rien d'autre là) */
    for (int y = 452; y < 480; y++) memcpy(&rgb[y * 640 + 4], &rgb[y * 640 + 4 + 512], 72 * 4);
    /* 3 emplacements de coupes : J1 à droite de son visage (remplis de gauche à droite), J2 à
       gauche du sien (remplis de droite à gauche) */
    static ImageRes coupes;
    image_res(&coupes, "BMP_WINCUP");
    for (int i = 0; i < 3; i++) {
        coupe_hud(rgb, &coupes, 122 + 28 * i, 17, v->coupes[0] > i, lum);   /* bien à l'écart des visages */
        coupe_hud(rgb, &coupes, 518 - 28 * i, 17, v->coupes[1] > i, lum);
    }
    if (v->chiffre < 0 && !v->egalite && !v->gagnant) return;
    static const uint8_t OR[7][3] = { { 255, 255, 216 }, { 255, 240, 128 }, { 248, 208, 56 }, { 224, 168, 24 },
                                      { 192, 128, 8 }, { 144, 88, 0 }, { 96, 56, 0 } };
    uint32_t dore[7];
    for (int k = 0; k < 7; k++) dore[k] = lumiere_rgb((uint32_t)OR[k][0] << 16 | OR[k][1] << 8 | OR[k][2], lum);
    /* bleu (personnage 0, au casque) et vert (personnage 1) : couleurs de chaque héros */
    uint32_t bleu[7];
    for (int k = 0; k < 7; k++) bleu[k] = lumiere_rgb((uint32_t)BLEU[k][0] << 16 | BLEU[k][1] << 8 | BLEU[k][2], lum);
    char t[32];
    if (v->chiffre > 0) {                                           /* NOUVEAU : fond carré, le même pour 3, 2 et 1 */
        for (int y = 240 - 64; y < 240 + 64; y++) for (int x = 320 - 64; x < 320 + 64; x++) {
            uint32_t *p = &rgb[y * 640 + x];
            *p = ((x + y) & 1) ? 0xFF000000u | ((*p >> 2) & 0x3F3F3F) : 0xFF000000u | ((*p >> 1) & 0x7F7F7F);
        }
    }
    if (v->chiffre == 0) {                                          /* bandeau seulement pour « MANCHE X » (pas pour 3, 2, 1) */
        /* bandeau : plus large que haut (le cadre du jeu était trop haut et trop étroit), damier
           sombre comme les cadres du jeu ; il s'ouvre en largeur en 0,2 s */
        /* CHANGEMENT (édition DX) : 472 de large : il s'arrête pile au bord des fenêtres
           (montants en 76-83 et 556-563) */
        int lw = 472 * (v->t < 12 ? v->t + 1 : 12) / 12, x0 = 320 - lw / 2, y0 = 240 - 48;
        for (int y = y0; y < y0 + 96; y++) for (int x = x0; x < x0 + lw; x++) {
            uint32_t *p = &rgb[y * 640 + x];
            *p = ((x + y) & 1) ? 0xFF000000u | ((*p >> 2) & 0x3F3F3F) : 0xFF000000u | ((*p >> 1) & 0x7F7F7F);
        }
    }
    if (v->chiffre == 0 && v->t >= 12) {                            /* « MANCHE X » */
        snprintf(t, sizeof t, TX("ROUND %d", "MANCHE %d"), v->manche);
        texte_grand(rgb, 320, 240, t, 40, s_coul);
    } else if (v->chiffre > 0) {                                    /* 3, 2, 1 : arrive en grand, puis se pose */
        int k = (v->t - 120) % 60, e = k < 8 ? 112 - k * 4 : 80;
        t[0] = (char)('0' + v->chiffre); t[1] = 0;
        texte_grand(rgb, 320, 240, t, e, s_coul);                   /* vert du jeu (édition DX) */
    }
    if (v->egalite && !v->gagnant) texte_grand(rgb, 320, 226, TX("DRAW", "EGALITE"), 28, s_coul);
    if (v->attente && !v->gagnant) ecrire_centre(rgb, 312 - 8, TX("\x07: CONTINUE", "\x07: CONTINUER"));   /* au lieu de « TOUCHE ENTREE » */
    if (!v->gagnant) return;
    /* écran de victoire : fond assombri, rayons dorés qui tournent derrière le héros, VICTOIRE en
       or, son portrait (choix du personnage), JOUEUR X, ses 3 coupes en grand qui sautillent */
    static ImageRes portraits;
    image_res(&portraits, "BMP_CHAR_SELECT");
    int f = v->t, ap = f < 30 ? f : 30;                             /* apparition (0,5 s) */
    assombrir(rgb, 0, 480);
    double a0 = f * 0.012;
    for (int y = 40; y < 330; y++) for (int x = 150; x < 490; x++) {
        double dx = x - 320, dy = y - 190, d = sqrt(dx * dx + dy * dy);
        if (d < 20 || d > 170) continue;
        double ang = atan2(dy, dx) + a0, r = fmod(ang * 12 / (2 * M_PI) + 64, 1.0);
        if (r > 0.5) continue;
        int force = (int)((170 - d) * 90 / 150) * ap / 30 * lum / 256;
        uint32_t *p = &rgb[y * 640 + x];
        int R = (*p >> 16 & 255) + force * 255 / 100, G = (*p >> 8 & 255) + force * 200 / 100, B = (*p & 255) + force * 60 / 100;
        *p = 0xFF000000u | (uint32_t)(R > 255 ? 255 : R) << 16 | (uint32_t)(G > 255 ? 255 : G) << 8 | (uint32_t)(B > 255 ? 255 : B);
    }
    int perso = v->perso == 1 ? 1 : 0;
    image_dessiner(rgb, &portraits, perso * 192, 0, 192, 192, 320, 190, 8 + 8 * ap / 30, lum);
    texte_grand(rgb, 320, 50, TX("VICTORY!", "VICTOIRE !"), 32 + 16 * ap / 30, dore);
    snprintf(t, sizeof t, TX("PLAYER %d", "JOUEUR %d"), v->gagnant);
    texte_grand(rgb, 320, 318, t, 32, perso ? s_coul : bleu);       /* bleu : héros au casque ; vert : l'autre */
    for (int i = 0; i < 3; i++) {                                   /* une coupe toutes les 0,25 s */
        if (f < 20 + i * 15) continue;
        int saut = (int)(fabs(sin(f * 0.07 + i * 0.9)) * 8);
        image_dessiner(rgb, &coupes, 0, 16, 24, 24, 224 + i * 96, 398 - saut, 48, lum);
    }
    /* CHANGEMENT (édition DX) : au lieu de « TOUCHE ENTREE », REVANCHE à gauche et QUITTER
       à droite (bien espacés), flèche fixe devant le choix */
    if (f >= 300) {
        const char *o[2] = { TX("REMATCH", "REVANCHE"), TX("QUIT", "QUITTER") };
        for (int i = 0; i < 2; i++) {
            int cx = i ? 448 : 192, w = largeur_texte(o[i]);
            ecrire(rgb, cx - w / 2, 444, o[i]);
            if (v->choix == i) ecrire(rgb, cx - w / 2 - 24, 444, "\x04");
        }
    }
}

/* NOUVEAU : menu de pause (REPRENDRE / QUITTER) sous le mot PAUSE. Seul l'hôte (ou le joueur
   hors ligne) le voit et s'en sert : ses choix passent par les commandes déjà partagées en ligne
   (touche pause, retour au menu). L'invité garde le simple « PAUSE ». */
static int partie_en_pause(void) {
    uint8_t *sp = partie_scene();
    return sp && F(int, sp, 0x14);
}
static void menu_pause(uint32_t *rgb, const uint32_t *lut) {
    static int choix, actif, fait, quitter_dans, reprendre_dans; static uint8_t avant[5];
    if (!partie_en_pause() || (bp_en_ligne_role() == 2 && bp_en_ligne_actif())) { actif = 0; fait = 0; quitter_dans = reprendre_dans = 0; return; }
    /* CHANGEMENT (édition DX) : REPRENDRE laisse le menu affiché un court instant (20 images,
       1/3 s) pendant le son de validation, au lieu de disparaître d'un coup */
    if (reprendre_dans && --reprendre_dans == 0) bp_pause_reprendre();
    /* CORRECTION (signalé en jeu) : QUITTER détruisait la partie tout de suite, et avec elle ses
       bruitages : le son de validation (SE_OK, 0,5 s) était coupé net. Le retour au menu attend
       maintenant la fin du son (32 images). */
    if (quitter_dans && --quitter_dans == 0) director_request_menu();
    uint8_t k[256]; bp_touches_locales(k);
    static const uint8_t dik[5] = { 0xC8, 0xD0, 0x1C, 0x39, 0x0E };      /* haut, bas, Entrée, Espace, retour (Rond / B) */
    int nouv[5];
    /* CHANGEMENT (édition DX) : START (qui appuie à la fois sur Entrée et sur la touche
       pause F2) ne valide plus le choix : il sert seulement à reprendre, même sur QUITTER */
    int start = k[0x3C] != 0;
    for (int i = 0; i < 5; i++) { int v = (k[dik[i]] || (i == 2 && k[0x9C])) && !(i == 2 && start); nouv[i] = v && !avant[i]; avant[i] = (uint8_t)v; }
    static int joueur;                                              /* joueur qui a fait pause (1 / 2) */
    if (!actif) {                                                   /* la pause vient de commencer */
        actif = 1; fait = 0; choix = 0; nouv[0] = nouv[1] = nouv[2] = nouv[3] = nouv[4] = 0;
        /* CHANGEMENT (édition DX) : la tête du curseur est celle du personnage de qui a fait
           pause (couleur de sa manette) : la manette qui tient START, sinon le clavier (joueur 1) ;
           en ligne, seul l'hôte a le menu : son personnage */
        joueur = bp_en_ligne_actif() ? bp_en_ligne_role() : pads_start_tenu();
        if (joueur != 2) joueur = 1;
    }
    /* CHANGEMENT (édition DX) : comme au menu principal : la petite tête du joueur va
       d'une ligne à l'autre, avec le même bruitage (son 1 en déplacement, son 0 au choix) */
    void *sons = partie_scene() ? F(void *, partie_scene(), 0xA98) : NULL;
    typedef void (__attribute__((thiscall)) *Son)(void *, uint32_t, int);
    if (fait) {}                                                    /* choix fait : on n'y touche plus */
    else if (nouv[0] || nouv[1]) { choix = !choix; if (sons) ((Son)(*(void ***)sons)[1])(sons, 1, 0x140); }
    else if (nouv[2] || nouv[3] || nouv[4]) {
        /* NOUVEAU (édition DX) : Rond / B (retour) reprend la partie, quelle que soit la ligne */
        if (nouv[4]) choix = 0;
        if (sons) ((Son)(*(void ***)sons)[1])(sons, 0, 0x140);
        if (choix == 0) reprendre_dans = 20;                        /* REPRENDRE (après le petit délai) */
        else quitter_dans = 32;                                     /* QUITTER : menu principal (en ligne : menu en ligne), après le son */
        fait = 1;
    }
    charger_moji(); couleurs_scene(partie_scene(), lut, 256);
    /* CHANGEMENT (édition DX) : la bande (266 à 330) a le fond à pointillés du « MANCHE X »
       du versus (on voit le jeu au travers) ; les deux mots gardent leurs couleurs, centrés dans
       la bande (10 points au-dessus et au-dessous) */
    for (int y = 266; y < 330; y++) for (int x = 0; x < 640; x++) {
        uint32_t *q = &rgb[y * 640 + x];
        *q = ((x + y) & 1) ? 0xFF000000u | ((*q >> 2) & 0x3F3F3F) : 0xFF000000u | ((*q >> 1) & 0x7F7F7F);
    }
    const char *l[2] = { TX("RESUME", "REPRENDRE"), TX("QUIT", "QUITTER") };
    for (int i = 0; i < 2; i++) ecrire_centre(rgb, 276 + i * 28, l[i]);
    /* tête du curseur (BMP_PMARK) : le héros au casque ou le héros vert, selon qui a fait pause */
    static ImageRes tetes;
    image_res(&tetes, "BMP_PMARK");
    uint8_t *sp = partie_scene(), *pa = sp ? F(uint8_t *, sp, 0x914) : NULL;   /* objet partie */
    int j = joueur == 2 && pa && (F(uint16_t, pa, 8) & 0x202) ? 1 : 0;   /* à 1 joueur : toujours le joueur 1 */
    int vert = pa && pa[0x18 + j * 12] == 1;
    int gauche = 320 - largeur_texte(l[choix]) / 2;
    image_dessiner(rgb, &tetes, vert ? 30 : 1, 0, vert ? 28 : 29, 24, gauche - 25, 276 + choix * 28 + 8, 16, 256);
}
/* NOUVEAU : qualité de la connexion en ligne, en bas à droite : barres et ping en ms */
static void ping(uint32_t *rgb, int en_jeu) {
    int p = bp_en_ligne_ping();
    charger_moji(); couleurs_scene(NULL, NULL, 256);
    char t[16]; if (p < 0) snprintf(t, sizeof t, "-- MS"); else snprintf(t, sizeof t, "%d MS", p > 999 ? 999 : p);
    int barres = p < 0 ? 0 : p < 50 ? 4 : p < 100 ? 3 : p < 180 ? 2 : 1;
    uint32_t c = barres >= 3 ? 0xFF40D040u : barres == 2 ? 0xFFF0C020u : 0xFFE04030u;
    int w = largeur_texte(t), total = w + 12 + 18;                  /* texte, écart de 12, 4 barres (18) */
    /* menu en ligne : en bas à droite (marges de 16) ; pause en partie : centré sur la barre du bas */
    /* versus : le temps est au milieu de la barre du bas, le ping va à droite (même marge que le menu) */
    int x = en_jeu && !versus_etat()->actif ? 320 - total / 2 : 624 - total, haut = en_jeu ? 459 : 448;
    ecrire(rgb, x, haut, t);
    int bas = haut + 16, bx0 = x + w + 12;
    for (int b = 0; b < 4; b++) {                                   /* 4 barres de 3 points, hauteurs 4 à 16 */
        int h = 4 + b * 4, bx = bx0 + b * 5;
        for (int y = bas - h; y < bas; y++) for (int xx = bx; xx < bx + 3; xx++) {
            uint32_t *q = &rgb[y * 640 + xx];
            *q = b < barres ? c : 0xFF000000u | ((*q >> 2) & 0x3F3F3F);   /* barre éteinte : juste assombrie */
        }
    }
}

/* ---------------- dessin, à chaque image (render.c) ---------------- */
void interface_dessiner(uint32_t *rgb, const uint32_t *lut) {
    if (bp_en_ligne_message_attente()) interface_bandeau_attente(rgb);   /* le jeu repart : le message reste un moment */
    versus_dessiner(rgb, lut);                                    /* NOUVEAU : mode VERSUS */
    cadre_bleu(rgb);                                              /* NOUVEAU : cadre du choix du niveau */
    menu_pause(rgb, lut);
    if (bp_en_ligne_actif() && (scene_titre() ? interface_page() == 0 : partie_en_pause())) ping(rgb, !scene_titre());
    /* NOUVEAU : partie en pause parce qu'un joueur a quitté la fenêtre du jeu */
    /* (CHANGEMENT : plus de bandeau « JOUEUR X ABSENT » ; la pause automatique reste) */
    /* NOUVEAU : crédits restants de l'écran « Continuer ? » (singulier à 0 ou 1) */
    int credits = niveau_credits_affiches();
    if (credits >= 0) {
        char t[24]; snprintf(t, sizeof t, credits > 1 ? "%d CREDITS" : "%d CREDIT", credits);
        charger_moji(); couleurs_scene(partie_scene(), lut, 256);
        ecrire_centre(rgb, 264 - 8, t);
    }
    /* NOUVEAU : les deux jeux ne montrent plus la même chose (ne devrait jamais arriver) */
    if (bp_en_ligne_desync_visible()) {
        charger_moji(); couleurs_scene(NULL, NULL, 256);
        assombrir(rgb, 8, 68);
        ecrire_ligne(rgb, 16, TX("\x05GAMES OUT OF SYNC!", "\x05PARTIES DESYNCHRONISEES !"));
        ecrire_centre(rgb, 42, TX("PLEASE RESTART ONLINE GAME", "RELANCEZ LA PARTIE EN LIGNE"));
    }
    fleches_classement(rgb, lut);
    saisie_nom(rgb, lut);
    /* NOUVEAU : « Continuer ? » : le mot choisi plus gros (20 points) et plus clair, l'autre un
       peu assombri ; puis « CHOIX: ← OU → » et « [bouton valider]: VALIDER » (au lieu de l'image
       « OK: ENTREE ») */
    int choix = niveau_continuer_choix();
    if (choix >= 0) {
        charger_moji(); couleurs_scene(partie_scene(), lut, 256);
        /* CHANGEMENT : le mot choisi garde les couleurs normales (le plus clair faisait mal aux
           yeux) ; c'est l'autre qui est nettement assombri */
        uint32_t sombre[7];
        for (int k = 0; k < 7; k++) sombre[k] = s_coul[k < 4 ? k + 3 : 6];
        texte_grand(rgb, 264, 216, TX("YES", "OUI"), choix == 0 ? 20 : 16, choix == 0 ? s_coul : sombre);
        texte_grand(rgb, 376, 216, TX("NO", "NON"), choix == 1 ? 20 : 16, choix == 1 ? s_coul : sombre);
        ecrire_centre(rgb, 296 - 8, TX("SELECT: \x03 OR \x04", "CHOIX: \x03 OU \x04"));
        ecrire_centre(rgb, 312 - 8, TX("\x07: CONFIRM", "\x07: VALIDER"));
    }
    /* NOUVEAU : choix du personnage / du monde : l'aide « CHOIX: ← OU →   [valider]: VALIDER »
       remplace la 2e ligne de l'image (trop étroite pour l'icône) ; message 0x8F4 en (320, 416) */
    uint8_t *sc = scene_choix();
    /* NOUVEAU (édition DX) : choix du personnage : le cadre est bleu quand il entoure le
       héros au casque (bleu), dans tous les modes. Seuls les points verts de sa bordure (8 points
       d'épaisseur, cadre de 224 x 224 centré sur le portrait) sont repeints */
    if (sc) {
        uint8_t *cadre = F(uint8_t *, sc, 0x8F8);
        if (cadre && F(int, cadre, 0x2C) && (F(uint16_t, cadre, 0x66) == 0 || F(uint16_t, cadre, 0x66) == 2)
            && F(int, cadre, 0x14) == ((const int *)0x00458240)[0]) {
            int cx = F(int, cadre, 0x14), cy = F(int, cadre, 0x18);
            for (int y = cy - 112; y < cy + 112; y++) for (int x = cx - 112; x < cx + 112; x++) {
                if (y < 0 || y >= 480 || x < 0 || x >= 640) continue;
                if (x >= cx - 104 && x < cx + 104 && y >= cy - 104 && y < cy + 104) continue;   /* intérieur */
                uint32_t *q = &rgb[y * 640 + x]; int r = *q >> 16 & 255, g = *q >> 8 & 255, b = *q & 255;
                if (g < r + 30 || g < b + 30) continue;                 /* pas un vert du cadre */
                int nb = g + 20 > 255 ? 255 : g + 20;
                *q = 0xFF000000u | (uint32_t)(r * 2 / 5) << 16 | (uint32_t)(g * 3 / 4) << 8 | (uint32_t)nb;
            }
        }
    }
    if (sc) {
        uint8_t *m = F(uint8_t *, sc, 0x8F4);
        if (m && F(int, m, 0x2C) && F(uint16_t, m, 0x66) <= 1) {
            charger_moji(); couleurs_scene(sc, lut, 256);
            ecrire_centre(rgb, 428 - 8, TX("SELECT: \x03 OR \x04   \x07: CONFIRM", "CHOIX: \x03 OU \x04   \x07: VALIDER"));
        }
    }
    /* NOUVEAU : fin de monde : « [bouton valider]: CONTINUER » au lieu de l'image « TOUCHE ENTREE » */
    void *fin = ecrans_fin_attente();
    if (fin) { charger_moji(); couleurs_scene(fin, lut, 256); ecrire_centre(rgb, 312 - 8, TX("\x07: CONTINUE", "\x07: CONTINUER")); }
    uint8_t *s = scene_titre();
    if (!s) return;
    uint8_t *curseur = F(uint8_t *, s, 0x8FC);
    uint16_t etat = F(uint16_t, s, 0x8D0);
    if (!curseur || !F(int, curseur, 0x2C)) return;              /* menu pas encore apparu */
    logo_lisse(rgb, s);                                           /* NOUVEAU : logo DX aux bords lissés */
    credits_version(rgb, s);                                      /* NOUVEAU : ligne de crédit et version */
    if (etat == 0x13 && F(uint8_t, s, 0x8D8) >= 2) {              /* écran des touches */
        /* NOUVEAU : icône du bouton retour devant RETOUR (ligne 25 de la carte des lettres) */
        if (F(uint8_t, s, 0x8D8) <= 3) {
            charger_moji(); couleurs_scene(s, lut, 256);
            ecrire(rgb, interface_touches_col(1) * 16 - interface_largeur_retour(), 400, "\x06:");
        }
        return;
    }
    charger_moji();
    couleurs_scene(s, lut, 256);
    const char *l[6]; int n = interface_lignes(l);
    if (s_page == 2) {                                            /* adresse de l'hôte */
        char t[64];
        int vis = (GetTickCount() - s_clignote) % 1000 < 600;
        snprintf(t, sizeof t, "%s%s", s_adresse, vis && !local_actif() ? "_" : " ");   /* CHANGEMENT : « _ » au lieu de « - » */
        ecrire(rgb, 232, interface_y_ligne(0) - 8, l[0]);
        ecrire(rgb, 232, interface_y_ligne(1) - 8, t);
        if (!local_actif()) ecrire(rgb, 232, interface_y_ligne(2) - 8, TX("\x07: JOIN", "\x07: REJOINDRE"));   /* une ligne plus haut (édition DX) */
        else if ((GetTickCount() - s_local_depuis) % 600 < 400)               /* partie de la maison : clignote */
            ecrire(rgb, 232, interface_y_ligne(2) - 8, TX("GAME FOUND!", "PARTIE TROUVEE !"));   /* juste sous l'adresse, comme le titre au-dessus */
        return;
    }
    for (int i = 0; i < n; i++) ecrire(rgb, 232, interface_y_ligne(i) - 8, l[i]);
    if (s_page >= 4 && s_page <= 7) {                            /* CHANGEMENT : le bon bouton selon l'appareil */
        ecrire_centre(rgb, 384, TX("\x03\x04 CHANGE   \x06: BACK", "\x03\x04 CHANGER   \x06: RETOUR"));
    }
}

/* ---------------- écrans hors des scènes (connexion, messages) ---------------- */
/* lignes centrées sur fond noir ; lumiere 0..256 pour les fondus */
void interface_ecran(const char *const *lignes, int n, int lumiere) {
    uint32_t *img = image_travail(); if (!img) return;
    charger_moji();
    for (int i = 0; i < 640 * 480; i++) img[i] = 0xFF000000u;
    couleurs_scene(NULL, NULL, lumiere < 0 ? 0 : lumiere > 256 ? 256 : lumiere);
    int y = 240 - n * 14;
    for (int i = 0; i < n; i++, y += 28) {
        if (!lignes[i] || !lignes[i][0]) continue;
        if (lignes[i][0] == '\x05') {                            /* ligne d'alerte : même lettres, en rouge */
            uint32_t sauve[7]; memcpy(sauve, s_coul, sizeof sauve);
            for (int k = 0; k < 7; k++) {
                int g = (int)RGB_MENU[k][1] * (lumiere < 0 ? 0 : lumiere > 256 ? 256 : lumiere) / 256;
                s_coul[k] = 0xFF000000u | (uint32_t)g << 16 | (uint32_t)(g / 5) << 8 | (uint32_t)(g / 6);
            }
            ecrire_centre(img, y, lignes[i] + 1);
            memcpy(s_coul, sauve, sizeof sauve);
        } else ecrire_centre(img, y, lignes[i]);
    }
    render_rgb(img);
}

/* message par-dessus la dernière image du jeu, assombrie (attente de l'autre joueur) */
void interface_attente_sur_jeu(void) {             /* dernière image du jeu, ses textes, et le bandeau d'attente */
    uint32_t *img = image_travail(); if (!img) return;
    memcpy(img, render_image(), 640 * 480 * 4);
    interface_dessiner(img, render_lut());              /* menu, bandeaux (dont celui de l'attente) */
    render_rgb(img);
}
/* ---------------- relance sans coupure ---------------- */
static HANDLE s_evt;
/* attend que le nouveau jeu ait ouvert sa fenêtre, puis ferme celui-ci (fil à part : le jeu,
   passé en arrière-plan derrière la nouvelle fenêtre, ne tourne plus) */
static DWORD WINAPI attendre_relance(void *e) {
    WaitForSingleObject((HANDLE)e, 15000);
    bp_log("Relance : le nouveau jeu a pris la main");
    PostMessageA(*(HWND *)0x0045E5CC, WM_CLOSE, 0, 0);
    return 0;
}
/* lance le nouveau jeu derrière l'écran noir ; l'ancien se fermera quand le nouveau sera prêt */
void interface_relancer(const char *arguments) {
    if (s_evt) return;
    s_evt = CreateEventA(NULL, TRUE, FALSE, "BuildingPanicRelance");
    ResetEvent(s_evt);
    char a[200]; snprintf(a, sizeof a, "/relance %s", arguments ? arguments : "");
    AllowSetForegroundWindow(ASFW_ANY);
    if (!g_cfg.windowed)                   /* l'ancienne fenêtre reste devant la barre des tâches jusqu'au bout */
        SetWindowPos(*(HWND *)0x0045E5CC, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);    /* le nouveau jeu pourra passer au premier plan (sinon : barre des tâches visible) */
    bp_relancer_sans_fermer(a);
    CloseHandle(CreateThread(NULL, 0, attendre_relance, s_evt, 0, NULL));
}
/* menu titre directement, sans l'ouverture animée (retour du jeu en ligne, annulation) */
static int s_titre_direct;
void interface_titre_direct(int oui) { s_titre_direct = oui; }
int interface_titre_direct_prendre(void) { int r = s_titre_direct; s_titre_direct = 0; return r; }
/* côté nouveau jeu : fenêtre ouverte (noire), l'ancien peut se fermer */
void interface_relance_prete(void) {
    HANDLE e = OpenEventA(EVENT_MODIFY_STATE, FALSE, "BuildingPanicRelance");
    if (e) { SetEvent(e); CloseHandle(e); }
}
int interface_est_relance(void) { return strstr(GetCommandLineA(), "/relance") != NULL; }
