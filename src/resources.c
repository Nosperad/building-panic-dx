/* =====================================================================
 *  Chargement des images et des sons - réécriture
 * =====================================================================
 *  Toutes les images (BMP 256 couleurs) et tous les bruitages (WAV) sont rangés
 *  à l'intérieur de BPANIC.EXE, sous forme de « ressources » Windows.
 *
 *  Objet image (12 octets) : 0x0 en-tête BITMAPINFO, 0x4 pixels, 0x8 couleurs.
 */
#include "bp.h"
#include <dsound.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

typedef struct { BITMAPINFO *info; uint8_t *pixels; void *couleurs; } Image;
#define g_dsound (*(IDirectSound **)0x0045EC1C)


/* NOUVEAU (édition DX) : textes des images réécrits avec l'alphabet du jeu.
   « 1PLAYER » (le joueur 1) devient « PLAYER 1 » ; « 1P / 2P CHALLENGE » (le mode à 1 ou
   2 joueurs) devient « 1 PLAYER / 2 PLAYERS », comme le nouveau menu ; l'aide de la saisie
   du nom suit la nouvelle saisie (ecrans.c). Lignes de 16 points : y = haut de la ligne. */
static int s_un_joueur;   /* NOUVEAU : partie à 1 joueur : « A TOI DE JOUER ! » au lieu de « A VOUS DE JOUER ! » */
static const struct { const char *image; int y; const char *en, *fr; int avance_en, avance_fr; } TEXTES[] = {
    { "BMP_MESSAGE_SELECT",  0,  "PLAYER 1 SELECT PLEASE", "JOUEUR 1: CHOISISSEZ", 14, 15 },
    { "BMP_MESSAGE_SELECT",  24, "", "", 15, 15 },        /* aide : écrite par interface.c (avec l'icône du bouton) */
    { "BMP_MESSAGE_SELECT",  40, NULL, "CHOISISSEZ LE NIVEAU", 15, 15 },
    { "BMP_MESSAGE_SELECT",  64, "", "", 15, 15 },
    /* CHANGEMENT (édition DX) : un seul « ! » (« OK! GAME START!! » d'origine) */
    { "BMP_MESSAGE_SELECT",  80, "OK! GAME START!", "A VOUS DE JOUER !", 15, 14 },   /* « A TOI DE JOUER ! » à 1 joueur (ressources_un_joueur) */   /* zone de 240 points seulement (rectangle 0x438228) */
    /* CHANGEMENT (édition DX) : saisie du nom : les deux lignes sont écrites par interface.c
       (« ENTREZ LE NOM DU JOUEUR X », JOUEUR 2 en bleu ; aide avec les icônes des boutons) */
    { "BMP_MESSAGE_RANKING", 0,  "", "", 15, 15 },
    { "BMP_MESSAGE_RANKING", 24, "", "", 15, 15 },
    { "BMP_MESSAGE_RANKING", 40, "", "", 15, 15 },
    { "BMP_MESSAGE_RANKING", 64, "", "", 15, 15 },
    /* aides du bas du classement retirées : des flèches clignotantes à côté du titre les remplacent */
    { "BMP_MESSAGE_RANKING", 80, "", "", 15, 15 },
    { "BMP_MESSAGE_RANKING", 96, "", "", 15, 15 },
    { "BMP_LOGO_SUB",        0,  "1 PLAYER MODE", "MODE 1 JOUEUR", 15, 15 },
    { "BMP_LOGO_SUB",        16, "2 PLAYERS MODE", "MODE 2 JOUEURS", 15, 15 },
};
/* NOUVEAU : textes des fenêtres en partie (BMP_WNDMSG, 224 × 216). Chaque mot est une zone
   fixe lue par les animations du jeu (table de rectangles 0x4397B0...) ; on réécrit les mots
   dans leurs zones. « 1PLAYER » devient « PLAYER 1 » (« JOUEUR 1 ») ; en français tout est
   traduit. « TIME » partageait le T de « CREDIT » : en français, « TEMPS » va dans une place
   libre de l'image et son rectangle (même taille) y pointe. */
static void zone_rect(uint32_t adresse, int l, int h, int r, int b) {
    int *p = (int *)adresse; DWORD ancien;
    if (!VirtualProtect(p, 16, PAGE_READWRITE, &ancien)) return;
    p[0] = l; p[1] = h; p[2] = r; p[3] = b;
    VirtualProtect(p, 16, ancien, &ancien);
}
static void textes_fenetres(Image *im) {
    BITMAPINFOHEADER *h = &im->info->bmiHeader;
    if (h->biWidth != 224 || h->biHeight != 216 || h->biBitCount != 8) return;
    int pas = 224, haut = 216;
    static uint8_t *origine;                                     /* image d'origine (déjà corrigée) */
    if (!origine && (origine = malloc((size_t)pas * haut))) memcpy(origine, im->pixels, (size_t)pas * haut);
    if (!origine) return;
    DWORD ancien; VirtualProtect(im->pixels, (size_t)pas * haut, PAGE_READWRITE, &ancien);
    memcpy(im->pixels, origine, (size_t)pas * haut);
    uint8_t *px = im->pixels; int fr = g_cfg.langue;
    #define Z(x, y, w, t) interface_texte_zone(px, pas, haut, x, y, w, t)
    /* le mot tient en 88 points : il reste une espace avant le chiffre (« JOUEUR 1 ») */
    Z(0, 0, 96, ""); Z(0, 0, 88, fr ? "JOUEUR" : "PLAYER"); Z(96, 0, 16, "1");   /* « PLAYER » seul : rectangle 0x4397B0 */
    Z(112, 0, 96, ""); Z(112, 0, 88, fr ? "JOUEUR" : "PLAYER"); Z(208, 0, 16, "2");
    zone_rect(0x004397B0, 0, 0, 96, 16);
    if (!fr) Z(0, 128, 208, "OK: ENTER");                         /* au lieu de « OK :ENTER » (édition DX) */
    if (fr) {
        Z(0, 16, 64, "PERDU"); Z(64, 16, 64, "NUL"); Z(128, 16, 80, "ENNEMI");
        Z(160, 32, 48, "GAGNE");
        Z(0, 48, 112, "BRAVO !"); Z(112, 48, 96, "ENCORE !");
        /* CHANGEMENT (édition DX) : « ENCORE! » devient « REESSAYE ! » (1 joueur) ou
           « REESSAYEZ ! » (2 joueurs), écrit sur la ligne « SELECT : <-OR-> » (0,112), qui ne sert
           plus (l'écran « Continuer ? » écrit son aide lui-même, animation 13 jamais lancée) */
        Z(0, 112, 208, "");
        if (s_un_joueur) Z(24, 112, 160, "REESSAYE !"); else Z(16, 112, 176, "REESSAYEZ !");
        Z(0, 64, 208, s_un_joueur ? "REESSAYER ?" : "ON REJOUE ?");   /* CHANGEMENT : à 1 joueur */
        Z(0, 80, 208, "NOUVEAU DUEL?");
        Z(0, 96, 48, "OUI"); Z(112, 96, 48, "NON");
        /* CORRECTION : l'ancienne aide « CHOIX … U » était réécrite ici sur la même ligne (0,112)
           que « REESSAYE(Z) ! » et en effaçait le début : « CHOIXAYEZU » quand les ennemis gagnent.
           Cette aide ne sert plus (animation 13 jamais lancée) : retirée. */
        Z(0, 128, 208, "OK: ENTREE");                        /* au lieu de « OK :ENTER » décalé */
        Z(0, 144, 208, "TOUCHE ENTREE");
        Z(80, 160, 48, "PERDU");
        Z(152, 192, 64, "TEMPS");
    }
    /* NOUVEAU (édition DX) : « GAGNE » ne grossit plus, il clignote à sa taille de base
       (voir game_engine.c, animation 18). On l'écrit sur 64 points dans la place du grand « WIN »
       (88,192 : rectangle n° 25), ramenée à 16 de haut, de la largeur de « PERDU » (0,16 : 64).
       (Les rectangles de BMP_WNDMSG commencent en 0x4397A0 : n° k en 0x4397A0 + 16 k.) */
    for (int y = 192; y < 216; y++) for (int x = 88; x < 152; x++) px[(haut - 1 - y) * pas + x] = 0;
    Z(88, 192, 64, fr ? "GAGNE" : "WIN");
    zone_rect(0x00439930, 88, 192, 152, 208);
    /* NOUVEAU (édition DX) : « GAGNE » / « PERDU » un peu plus grands : leur rectangle
       d'arrivée (n° 16, en 0x4399B0 + 16 x 16) passe de 64 x 16 à 72 x 18 */
    zone_rect(0x00439AB0, -36, -9, 36, 9);
    #undef Z
    /* CHANGEMENT (édition DX) : « BRAVO ! » et « REESSAYE(Z) ! » (animations 4 et 5,
       rectangles 5 et 6) une fois et demie plus grands (rectangles d'arrivée 5 et 6) */
    if (fr) {
        if (s_un_joueur) zone_rect(0x00439800, 24, 112, 184, 128); else zone_rect(0x00439800, 16, 112, 192, 128);
    } else zone_rect(0x00439800, 112, 48, 208, 64);
    { int *r = (int *)0x00439800, l = (r[2] - r[0]) * 3 / 4;
      zone_rect(0x00439A00, -84, -12, 84, 12); zone_rect(0x00439A10, -l, -12, l, 12); }
    zone_rect(0x004398E0, fr ? 152 : 80, fr ? 192 : 176, fr ? 216 : 144, fr ? 208 : 192);
    VirtualProtect(im->pixels, (size_t)pas * haut, ancien, &ancien);
}

/* NOUVEAU : petite police de 8 points des mentions (copyright, en-têtes du classement,
   « PRESENTED BY »). Lettres relevées dans les images du jeu (U composé d'après O et K) ;
   chiffres 1 à 5 : niveaux de couleur (blanc, vert clair, vert, vert foncé, vert très foncé). */
static const struct { char c; const char *l[8]; } PETITES[] = {
    { 'A', { "..333...", ".22522..", "1155.11.", "11111115", "11555115", "225..225", "335..335", ".55...55" } },
    { 'D', { "333333..", "2255522.", "115..115", "115..115", "115..115", "225..225", "33333355", ".555555." } },
    { 'E', { "3333333.", "22555555", "115.....", "111111..", "1155555.", "225.....", "3333333.", ".5555555" } },
    { 'G', { ".33333..", "2255522.", "115...55", "115.....", "115.111.", "225..225", ".3333335", "..555555" } },
    { 'I', { "3333..", ".2255.", ".115..", ".115..", ".115..", ".225..", "3333..", ".5555." } },
    { 'M', { "33...33.", "222.2225", "11111115", "11515115", "115.5115", "225..225", "335..335", ".55...55" } },
    { 'N', { "33...33.", "222..225", "1111.115", "11511115", "115.1115", "225..225", "335..335", ".55...55" } },
    { 'O', { ".33333..", "2255522.", "115..115", "115..115", "115..115", "225..225", ".3333355", "..55555." } },
    { 'P', { "333333..", "2255522.", "115..115", "11111155", "1155555.", "225.....", "335.....", ".55....." } },
    { 'R', { "333333..", "2255522.", "115..115", "11111155", "1151155.", "225.22..", "335..33.", ".55...55" } },
    { 'S', { ".33333..", "2255522.", "115...55", ".11111..", "..55511.", "22...225", ".3333355", "..55555." } },
    { 'T', { "333333..", ".522555.", "..115...", "..115...", "..115...", "..225...", "..335...", "...55..." } },
    { 'U', { "33...33.", "225..225", "115..115", "115..115", "115..115", "225..225", ".3333355", "..55555." } },
    { '.', { "...", "...", "...", "...", "...", "11.", "225", ".55" } },   /* NOUVEAU : « RESERVED. » */
    { 'V', { "33...33.", "225..225", ".11.1155", ".115115.", "..11155.", "..2225..", "...355..", "....5..." } },
    /* NOUVEAU (ligne « 2026 EDITION DX PAR NOSPERAD » et « V1.0 », interface.c) : chiffres 2, 0,
       1 et Y relevés dans le copyright d'origine (BMP_CRIGHT) ; 6, X et B dessinés dans le même
       style (6 d'après le 0, X d'après le V, B d'après le D et le P) */
    { '2', { ".3333..", "225522.", ".55.115", "...1155", "..1155.", ".2255..", "333333.", ".555555" } },
    { '0', { ".3333..", "225522.", "115.115", "115.115", "115.115", "225.225", ".333355", "..5555." } },
    { '1', { ".33.", "2225", ".115", ".115", ".115", ".225", ".335", "..55" } },
    { '6', { ".3333..", "225522.", "115..55", "111111.", "115.115", "225.225", ".333355", "..5555." } },
    { 'Y', { "33..33.", "225.225", "115.115", ".111155", "..1155.", "..225..", "..335..", "...55.." } },
    { 'X', { "33...33.", "225..225", ".115115.", "..1115..", ".115115.", "225..225", "335..335", ".55...55" } },
    { 'B', { "333333..", "2255522.", "115..115", "11111155", "115..115", "225..225", "33333355", ".555555." } },
};
static const uint8_t NIVEAU_RGB[6][3] = { { 0, 0, 0 }, { 248, 248, 248 }, { 192, 240, 144 }, { 160, 208, 64 }, { 48, 160, 16 }, { 16, 96, 0 } };
/* écrit t en petite police dans l'image (8 bits, à l'envers) ; renvoie la largeur écrite */
static int petit_texte(Image *im, int x, int y, const char *t, int ecrire) {
    BITMAPINFOHEADER *h = &im->info->bmiHeader;
    int larg = h->biWidth, haut = h->biHeight, pas = (larg + 3) & ~3, x0 = x;
    int idx[6] = { 0 };
    for (int n = 1; n < 6; n++)                                   /* couleur de chaque niveau dans la palette de l'image */
        for (int i = 1; i < (h->biClrUsed ? (int)h->biClrUsed : 256); i++) { RGBQUAD q = im->info->bmiColors[i];
            if (q.rgbRed == NIVEAU_RGB[n][0] && q.rgbGreen == NIVEAU_RGB[n][1] && q.rgbBlue == NIVEAU_RGB[n][2]) { idx[n] = i; break; } }
    for (; *t; t++) {
        if (*t == ' ') { x += 4; continue; }
        int g = -1;
        for (size_t k = 0; k < sizeof PETITES / sizeof PETITES[0]; k++) if (PETITES[k].c == *t) g = (int)k;
        if (g < 0) continue;
        int w = (int)strlen(PETITES[g].l[0]);
        if (ecrire)
            for (int j = 0; j < 8; j++) for (int i = 0; i < w; i++) {
                char v = PETITES[g].l[j][i];
                if (v >= '1' && v <= '5' && x + i < larg && y + j < haut) im->pixels[(haut - 1 - (y + j)) * pas + x + i] = (uint8_t)idx[v - '0'];
            }
        x += w;
    }
    return x - x0;
}
/* NOUVEAU : texte de la petite police en niveaux de couleur (1 blanc ... 5 vert très foncé, 0
   vide) pour interface.c, qui le dessine lui-même à l'écran ; renvoie la largeur */
int ressources_petit_texte(const char *t, uint8_t niv[8][320]) {
    int x = 0;
    memset(niv, 0, 8 * 320);
    for (; *t; t++) {
        if (*t == ' ') { x += 4; continue; }
        int g = -1;
        for (size_t k = 0; k < sizeof PETITES / sizeof PETITES[0]; k++) if (PETITES[k].c == *t) g = (int)k;
        if (g < 0) continue;
        int w = (int)strlen(PETITES[g].l[0]);
        for (int j = 0; j < 8; j++) for (int i = 0; i < w && x + i < 320; i++) {
            char v = PETITES[g].l[j][i];
            if (v >= '1' && v <= '5') niv[j][x + i] = (uint8_t)(v - '0');
        }
        x += w;
    }
    return x;
}
void ressources_niveau_rgb(int n, uint8_t rgb[3]) { rgb[0] = NIVEAU_RGB[n][0]; rgb[1] = NIVEAU_RGB[n][1]; rgb[2] = NIVEAU_RGB[n][2]; }
static void effacer_zone(Image *im, int x0, int y0, int x1, int y1) {
    BITMAPINFOHEADER *h = &im->info->bmiHeader;
    int haut = h->biHeight, pas = (h->biWidth + 3) & ~3;
    for (int y = y0; y < y1; y++) memset(im->pixels + (haut - 1 - y) * pas + x0, 0, x1 - x0);
}
/* mentions en français : copyright, en-têtes du classement, « PRESENTED BY » ; l'image d'origine
   est gardée pour revenir à l'anglais sans relancer */
/* NOUVEAU (édition DX) : étiquettes du choix du niveau (BMP_BG_SELECT, 256 × 96). Chaque
   étiquette est faite de 4 tuiles de 16 points posées par la carte du décor : le mot (tuiles 88
   à 90, x 128 à 176, commun aux 5 étiquettes) puis le chiffre (tuiles 91 à 95, x 176 à 256).
   « STAGE1 » devient « STAGE 1 » (chiffres décalés de 3 points vers la droite dans leur tuile),
   et en français « NIVEAU 1 » (mot réécrit avec la petite police du jeu, collé à droite). Les
   couleurs de cette image diffèrent d'un point des niveaux de la petite police : on prend la plus
   proche de la palette. */
static void textes_choix_niveau(Image *im) {
    const int pas = 256, haut = 96; uint8_t *px = im->pixels;
    #define P(x, y) px[(haut - 1 - (y)) * pas + (x)]
    uint8_t fond = P(128, 80);
    for (int t = 0; t < 5; t++) {
        int x0 = 176 + 16 * t;
        for (int y = 80; y < 96; y++) for (int x = x0 + 15; x >= x0; x--) P(x, y) = x - 3 >= x0 ? P(x - 3, y) : fond;
    }
    if (g_cfg.langue) {
        int idx[6] = { 0 };
        for (int n = 1; n < 6; n++) {
            int best = 1 << 30;
            for (int i = 1; i < 256; i++) { RGBQUAD q = im->info->bmiColors[i];
                int dr = q.rgbRed - NIVEAU_RGB[n][0], dg = q.rgbGreen - NIVEAU_RGB[n][1], db = q.rgbBlue - NIVEAU_RGB[n][2];
                int e = dr * dr + dg * dg + db * db; if (e < best) { best = e; idx[n] = i; } }
        }
        for (int y = 80; y < 96; y++) for (int x = 128; x < 176; x++) P(x, y) = fond;
        const char *mot = "NIVEAU"; int largeur = 0;
        for (const char *c = mot; *c; c++) for (size_t k = 0; k < sizeof PETITES / sizeof PETITES[0]; k++)
            if (PETITES[k].c == *c) largeur += (int)strlen(PETITES[k].l[0]);
        int x = 176 - largeur;
        for (const char *c = mot; *c; c++) {
            int g = -1;
            for (size_t k = 0; k < sizeof PETITES / sizeof PETITES[0]; k++) if (PETITES[k].c == *c) g = (int)k;
            if (g < 0) continue;
            int w = (int)strlen(PETITES[g].l[0]);
            for (int j = 0; j < 8; j++) for (int i = 0; i < w; i++) {
                char v = PETITES[g].l[j][i];
                if (v >= '1' && v <= '5' && x + i >= 128 && x + i < 176) P(x + i, 84 + j) = (uint8_t)idx[v - '0'];
            }
            x += w;
        }
    }
    #undef P
}
static void textes_petits(Image *im, const char *nom) {
    BITMAPINFOHEADER *h = &im->info->bmiHeader;
    int k = !strcmp(nom, "BMP_CRIGHT") ? 0 : !strcmp(nom, "BMP_RANK_HED") ? 1 : !strcmp(nom, "BMP_LOGO") ? 2 : !strcmp(nom, "BMP_DEMOPLAY") ? 3
          : !strcmp(nom, "BMP_BG_SELECT") ? 4 : -1;
    if (k < 0 || h->biBitCount != 8 || h->biHeight <= 0) return;
    size_t taille = (size_t)((h->biWidth + 3) & ~3) * h->biHeight;
    static uint8_t *origine[5];
    if (!origine[k] && (origine[k] = malloc(taille))) memcpy(origine[k], im->pixels, taille);
    if (!origine[k]) return;
    DWORD ancien; VirtualProtect(im->pixels, taille, PAGE_READWRITE, &ancien);
    memcpy(im->pixels, origine[k], taille);
    if (k == 4 && h->biWidth == 256 && h->biHeight == 96) textes_choix_niveau(im);   /* (les deux langues) */
    if (g_cfg.langue) {
        if (k == 0 && h->biWidth == 256) { effacer_zone(im, 96, 0, 256, 8); petit_texte(im, 104, 0, "TOUS DROITS RESERVES.", 1); }
        if (k == 1 && h->biWidth == 368) {
            effacer_zone(im, 0, 0, 32, 8); petit_texte(im, 0, 0, "RANG", 1);
            effacer_zone(im, 96, 0, 128, 8); petit_texte(im, 96, 0, "NOM", 1);
        }
        if (k == 2 && h->biWidth == 312) {
            effacer_zone(im, 100, 0, 212, 8);
            petit_texte(im, 156 - petit_texte(im, 0, 0, "PRESENTE PAR", 0) / 2, 0, "PRESENTE PAR", 1);
        }
        if (k == 3 && h->biWidth == 136 && h->biHeight == 16) {          /* « DEMO PLAY » : « DEMO » */
            effacer_zone(im, 0, 0, 136, 16);
            interface_texte_zone(im->pixels, 136, 16, 36, 0, 64, "DEMO");
        }
    }
    VirtualProtect(im->pixels, taille, ancien, &ancien);
}
static void textes_joueurs(Image *im, const char *nom) {
    BITMAPINFOHEADER *h = &im->info->bmiHeader;
    if (h->biHeight <= 0 || h->biBitCount != 8) return;
    int larg = h->biWidth, haut = h->biHeight, pas = (larg + 3) & ~3;
    DWORD ancien = 0; int ouvert = 0;
    for (size_t i = 0; i < sizeof TEXTES / sizeof TEXTES[0]; i++) {
        if (strcmp(TEXTES[i].image, nom)) continue;
        const char *t = g_cfg.langue ? TEXTES[i].fr : TEXTES[i].en;
        if (t && s_un_joueur && !strcmp(t, "A VOUS DE JOUER !")) t = "A TOI DE JOUER !";
        /* les images sont modifiées sur place : la première fois, on garde les lignes d'origine
           pour pouvoir les remettre (retour à l'anglais sans relancer le jeu) */
        static uint8_t *origine[sizeof TEXTES / sizeof TEXTES[0]];
        if (!origine[i] && TEXTES[i].y + 16 <= haut && (origine[i] = malloc((size_t)pas * 16)))
            for (int j = 0; j < 16; j++) memcpy(origine[i] + j * pas, im->pixels + (haut - 1 - (TEXTES[i].y + j)) * pas, pas);
        if (!t && !origine[i]) continue;
        if (!ouvert) { VirtualProtect(im->pixels, (SIZE_T)pas * haut, PAGE_READWRITE, &ancien); ouvert = 1; }
        if (!t) { for (int j = 0; j < 16; j++) memcpy(im->pixels + (haut - 1 - (TEXTES[i].y + j)) * pas, origine[i] + j * pas, pas); continue; }
        int zone = !strcmp(nom, "BMP_MESSAGE_SELECT") && TEXTES[i].y == 80 ? 240 : larg;
        interface_texte_image(im->pixels, pas, zone, haut, TEXTES[i].y, t, g_cfg.langue ? TEXTES[i].avance_fr : TEXTES[i].avance_en);
    }
    if (ouvert) VirtualProtect(im->pixels, (SIZE_T)pas * haut, ancien, &ancien);
}

/* NOUVEAU (Building Panic DX, logo fourni par NOSPERAD) : le logo du menu principal (BMP_TITLE,
   560 × 160) est remplacé : ビルパニック et « Building Panic DX » sur un fond bleu foncé qui suit
   les lettres. L'image a été ramenée aux 33 couleurs du logo d'origine (mêmes numéros de palette,
   noir n° 32 = transparent) : à l'écran, les images passent par la palette de la scène, où ces
   couleurs existent. Ses bords sont rentrés d'un point : au menu, interface.c dessine par-dessus
   la version lissée (logo_dx.rgba), dont les bords se fondent dans le décor. Données :
   logo_dx.bin et logo_dx.rgba (musiques.S), faites par logo_dx.py. */
extern const uint8_t bp_logo_dx[560 * 160];
static void logo_dx(Image *im) {
    BITMAPINFOHEADER *h = &im->info->bmiHeader;
    if (h->biWidth != 560 || h->biHeight != 160 || h->biBitCount != 8) return;
    DWORD ancien; VirtualProtect(im->pixels, sizeof bp_logo_dx, PAGE_READWRITE, &ancien);
    memcpy(im->pixels, bp_logo_dx, sizeof bp_logo_dx);
    VirtualProtect(im->pixels, sizeof bp_logo_dx, ancien, &ancien);
}
/* 0x404300 : charge une image depuis les ressources du jeu */
static int __attribute__((thiscall)) image_charger(Image *im, const char *nom) {
    HRSRC r = FindResourceA(g_image_jeu, nom, RT_BITMAP);
    if (!r) return 0;
    BITMAPINFO *bi = (BITMAPINFO *)LockResource(LoadResource(g_image_jeu, r));
    im->info = bi;
    if (!bi) return 0;
    im->couleurs = (uint8_t *)bi + 0x2C;
    im->pixels = (uint8_t *)bi + sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD);   /* toujours 256 couleurs */
    if ((uintptr_t)nom > 0xFFFF && !strcmp(nom, "BMP_WNDMSG")) textes_fenetres(im);   /* (« OK :ENTER » n'est plus affiché : remplacé par interface.c) */
    if ((uintptr_t)nom > 0xFFFF) textes_joueurs(im, nom);
    if ((uintptr_t)nom > 0xFFFF) textes_petits(im, nom);
    if ((uintptr_t)nom > 0xFFFF && !strcmp(nom, "BMP_TITLE")) logo_dx(im);   /* NOUVEAU : logo Building Panic DX */
    if ((uintptr_t)nom > 0xFFFF && !strcmp(nom, "BMP_MOJI") && im->info->bmiHeader.biWidth == 256 && im->info->bmiHeader.biHeight > 20) {
        /* CORRECTION (dessin d'origine) : deux points d'ombre très foncés isolés à gauche du « V »
           (case 31 : x 240, y 18 et 19) ; même retouche que l'alphabet d'interface.c */
        int haut = im->info->bmiHeader.biHeight;
        DWORD ancien; VirtualProtect(im->pixels, 256 * (size_t)haut, PAGE_READWRITE, &ancien);
        im->pixels[(haut - 1 - 18) * 256 + 240] = 0; im->pixels[(haut - 1 - 19) * 256 + 240] = 0;
        VirtualProtect(im->pixels, 256 * (size_t)haut, ancien, &ancien);
    }
    return 1;
}

/* 0x404250 : oublie l'image (les ressources n'ont pas besoin d'être libérées) */
static void __attribute__((fastcall)) image_liberer(Image *im) { im->info = NULL; im->pixels = NULL; }

/* 0x4042A0 : copie l'image dans une surface (par son contexte de dessin Windows) */
/* NOUVEAU : on retient les dernières copies d'images dans des surfaces, pour pouvoir les refaire
   quand la langue change (sinon les textes déjà chargés restaient dans l'ancienne langue) */
static struct { const BITMAPINFO *info; HDC dc; int x, y; char nom[24]; uint8_t *bits; int w, h; } s_copies[64];
static int s_nb_copies;
/* NOUVEAU : choix du personnage : le message final suit le nombre de joueurs (tutoiement à 1) */
void ressources_un_joueur(int un) {
    if (s_un_joueur == !!un) return;
    s_un_joueur = !!un;
    ressources_langue_changee();
}
void ressources_langue_changee(void) {
    for (int i = 0; i < s_nb_copies; i++) {
        if (!s_copies[i].nom[0]) continue;
        Image im; HRSRC r = FindResourceA(g_image_jeu, s_copies[i].nom, RT_BITMAP); if (!r) continue;
        BITMAPINFO *bi = (BITMAPINFO *)LockResource(LoadResource(g_image_jeu, r));
        if (bi != s_copies[i].info) continue;
        im.info = bi; im.couleurs = (uint8_t *)bi + 0x2C;
        im.pixels = (uint8_t *)bi + sizeof(BITMAPINFOHEADER) + 256 * sizeof(RGBQUAD);
        if (!strcmp(s_copies[i].nom, "BMP_WNDMSG")) textes_fenetres(&im);
        textes_joueurs(&im, s_copies[i].nom);
        textes_petits(&im, s_copies[i].nom);
        uint8_t *d; int w, h, p; const PALETTEENTRY *pal;
        if (!ddraw_is_surface_dc(s_copies[i].dc, &d, &w, &h, &p, &pal)) continue;   /* surface disparue */
        if (d != s_copies[i].bits || w != s_copies[i].w || h != s_copies[i].h) continue;   /* ce n'est plus la même surface */
        int l = bi->bmiHeader.biWidth, hh = bi->bmiHeader.biHeight;
        bp_StretchDIBits(s_copies[i].dc, s_copies[i].x, s_copies[i].y, l, hh, 0, 0, l, hh, im.pixels, bi, DIB_RGB_COLORS, SRCCOPY);
    }
}
static int __attribute__((thiscall)) image_dessiner(Image *im, HDC dc, int x, int y) {
    int l = im->info->bmiHeader.biWidth, h = im->info->bmiHeader.biHeight;
    {   /* image de texte : copie retenue */
        static const char *const TEXTUELLES[] = { "BMP_WNDMSG", "BMP_MESSAGE_SELECT", "BMP_MESSAGE_RANKING", "BMP_LOGO_SUB",
                                                  "BMP_CRIGHT", "BMP_RANK_HED", "BMP_LOGO", "BMP_DEMOPLAY" };
        for (size_t k = 0; k < sizeof TEXTUELLES / sizeof TEXTUELLES[0]; k++) {
            HRSRC r = FindResourceA(g_image_jeu, TEXTUELLES[k], RT_BITMAP);
            if (!r || LockResource(LoadResource(g_image_jeu, r)) != im->info) continue;
            int i = 0;
            while (i < s_nb_copies && !(s_copies[i].dc == dc && s_copies[i].x == x && s_copies[i].y == y)) i++;
            if (i == s_nb_copies) { if (s_nb_copies < 64) s_nb_copies++; else i = 0; }
            s_copies[i].info = im->info; s_copies[i].dc = dc; s_copies[i].x = x; s_copies[i].y = y;
            { uint8_t *b; int w, h, p; const PALETTEENTRY *pal;
              if (ddraw_is_surface_dc(dc, &b, &w, &h, &p, &pal)) { s_copies[i].bits = b; s_copies[i].w = w; s_copies[i].h = h; }
              else s_copies[i].bits = NULL; }
            snprintf(s_copies[i].nom, sizeof s_copies[i].nom, "%s", TEXTUELLES[k]);
            break;
        }
    }
    return bp_StretchDIBits(dc, x, y, l, h, 0, 0, l, h, im->pixels, im->info, DIB_RGB_COLORS, SRCCOPY);
}

/* 0x4042F0 / 0x4042E0 : largeur / hauteur */
static int __attribute__((fastcall)) image_largeur(Image *im) { return im->info ? im->info->bmiHeader.biWidth : 0; }
static int __attribute__((fastcall)) image_hauteur(Image *im) { return im->info ? im->info->bmiHeader.biHeight : 0; }

/* 0x405300 : charge un bruitage (ressource « WAVE ») dans un tampon DirectSound */
static int son_charger_(IDirectSoundBuffer **tampon, const char *nom);
static int WINAPI son_charger(IDirectSoundBuffer **tampon, const char *nom) {
    static int ok, rate;
    int r = son_charger_(tampon, nom);
    if (r) ok++; else { rate++; bp_log("Bruitage %s : chargement impossible", nom ? nom : "?"); }
    if (r && (ok == 1 || ok % 10 == 0)) bp_log("Bruitages chargés : %d (échecs : %d)", ok, rate);
    return r;
}
static int son_charger_(IDirectSoundBuffer **tampon, const char *nom) {
    if (!g_dsound || !nom) return 0;
    HRSRC r = FindResourceA(g_image_jeu, nom, "WAVE");
    if (!r) return 0;
    const uint8_t *riff = (const uint8_t *)LockResource(LoadResource(g_image_jeu, r));
    DWORD taille_res = SizeofResource(g_image_jeu, r);
    if (!riff || taille_res < 12 || memcmp(riff, "RIFF", 4) || memcmp(riff + 8, "WAVE", 4)) return 0;
    /* parcours des blocs du fichier WAV : « fmt » (format) et « data » (le son) */
    const WAVEFORMATEX *fmt = NULL; const uint8_t *donnees = NULL; DWORD taille = 0;
    for (DWORD p = 12; p + 8 <= taille_res; ) {
        DWORD n = *(const DWORD *)(riff + p + 4);
        if (!memcmp(riff + p, "fmt ", 4)) fmt = (const WAVEFORMATEX *)(riff + p + 8);
        else if (!memcmp(riff + p, "data", 4)) { donnees = riff + p + 8; taille = n; if (p + 8 + n > taille_res) taille = taille_res - p - 8; }
        p += 8 + ((n + 1) & ~1u);
    }
    if (!fmt || !donnees || !taille) return 0;
    if (*tampon) { (*tampon)->lpVtbl->Release(*tampon); *tampon = NULL; }
    DSBUFFERDESC d; memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DSBCAPS_STATIC | DSBCAPS_CTRLPAN | DSBCAPS_CTRLVOLUME;   /* comme l'original (0xC2) */
    d.dwBufferBytes = taille;
    d.lpwfxFormat = (WAVEFORMATEX *)fmt;
    if (g_dsound->lpVtbl->CreateSoundBuffer(g_dsound, &d, tampon, NULL) != DS_OK) return 0;
    void *p1, *p2; DWORD n1, n2;
    if ((*tampon)->lpVtbl->Lock(*tampon, 0, taille, &p1, &n1, &p2, &n2, 0) != DS_OK) return 0;
    memcpy(p1, donnees, n1);
    if (p2 && n2) memcpy(p2, donnees + n1, n2);
    return (*tampon)->lpVtbl->Unlock(*tampon, p1, n1, p2, n2) == DS_OK;
}

void resources_install(void (*hook)(uint32_t, void *)) {
    hook(0x00404300, (void *)image_charger);
    hook(0x00404250, (void *)image_liberer);
    hook(0x00404240, (void *)image_liberer);
    hook(0x004042A0, (void *)image_dessiner);
    hook(0x004042F0, (void *)image_largeur);
    hook(0x004042E0, (void *)image_hauteur);
    hook(0x00405300, (void *)son_charger);
    bp_log("Images et sons : 7 fonctions remplacées");
}
