/* =====================================================================
 *  OUTIL DE TEST : enregistrement et rejeu d'une partie (absent de la version finale)
 * =====================================================================
 *  But : vérifier qu'une modification du code ne change rien au jeu, sans rejouer à la main.
 *
 *  Le mode se choisit avec le fichier « bp_rejeu.txt » à côté du jeu, qui contient un mot :
 *  « enregistrer », « rejouer », ou n'importe quoi d'autre (outil désactivé).
 *  Enregistrer : écrire « enregistrer » dans bp_rejeu.txt, puis jouer.
 *    Le jeu note les touches lues à chaque image (bp_rejeu.dat) et une empreinte de
 *    chaque image affichée (bp_images_ref.dat). On termine en quittant le jeu (Échap).
 *  Rejouer : écrire « rejouer » dans bp_rejeu.txt, puis lancer le jeu.
 *    Les touches enregistrées remplacent le clavier et les manettes ; chaque image est
 *    comparée à la référence. À la fin, le jeu se ferme tout seul et écrit le résultat
 *    dans bp_rejeu_resultat.txt (et dans le journal) ; la première image différente est
 *    enregistrée dans bp_rejeu_difference.bmp.
 *
 *  Pour que tout se reproduise à l'identique, dans ces deux modes :
 *    - l'horloge que le jeu ajoute à ses tirages au hasard (timeGetTime) est remplacée par
 *      une horloge virtuelle qui avance de 16 ms par image (bp_temps) ;
 *    - la sauvegarde de départ est figée : bpfdat.dat est copiée une fois dans
 *      bp_rejeu_depart.dat à l'enregistrement, et le jeu lit et écrit une copie de travail
 *      (bp_rejeu_travail.dat) : le vrai bpfdat.dat n'est jamais touché ;
 *    - le jeu continue même s'il n'est pas au premier plan, et les retours au titre par
 *      Retour arrière / bouton Back (hors touches enregistrées) sont désactivés.
 */
#include "bp.h"
#include <stdio.h>
#include <string.h>

#ifndef BP_FINAL

static int s_mode;                       /* 0 normal, 1 enregistrement, 2 rejeu */
static uint32_t s_images;                /* images affichées depuis le début */
static FILE *s_touches, *s_empreintes;   /* fichiers en cours */
static uint32_t *s_ref; static uint32_t s_nref;   /* empreintes de référence (rejeu) */
static uint32_t s_diff_premiere = 0xFFFFFFFF, s_diff_total;
static char s_dossier[MAX_PATH], s_sauvegarde[MAX_PATH];

static const char *chemin(const char *nom) {
    static char c[4][MAX_PATH]; static int i;
    i = (i + 1) & 3;
    snprintf(c[i], MAX_PATH, "%s%s", s_dossier, nom);
    return c[i];
}
static int existe(const char *nom) { return GetFileAttributesA(chemin(nom)) != INVALID_FILE_ATTRIBUTES; }

int bp_rejeu_mode(void) { return s_mode; }

/* horloge pour les tirages au hasard du jeu */
uint32_t bp_temps(void) {
    if (bp_en_ligne_actif()) return 1000000u + bp_en_ligne_image_num() * 16u;   /* en ligne : même horloge sur les deux PC */
    return s_mode ? 1000000u + s_images * 16u : timeGetTime();
}

/* nom du fichier de sauvegarde à utiliser (NULL : bpfdat.dat habituel) */
const char *bp_rejeu_sauvegarde(void) { return s_mode ? s_sauvegarde : NULL; }

void bp_rejeu_demarrer(void) {
    GetModuleFileNameA(NULL, s_dossier, MAX_PATH);
    { char *b = strrchr(s_dossier, '\\'); if (b) b[1] = 0; else s_dossier[0] = 0; }
    {   /* bp_rejeu.txt : « enregistrer », « rejouer », ou autre chose (outil désactivé) */
        FILE *f = fopen(chemin("bp_rejeu.txt"), "rb");
        char mot[32] = { 0 };
        if (f) { fread(mot, 1, sizeof mot - 1, f); fclose(f); }
        if (!strncmp(mot, "enregistrer", 11)) s_mode = 1;
        else if (!strncmp(mot, "rejouer", 7)) s_mode = 2;
    }
    if (!s_mode) return;
    snprintf(s_sauvegarde, MAX_PATH, "%s", chemin("bp_rejeu_travail.dat"));
    if (s_mode == 1) {
        CopyFileA(chemin("bpfdat.dat"), chemin("bp_rejeu_depart.dat"), FALSE);   /* pas de bpfdat : départ « usine » */
        if (!existe("bpfdat.dat")) DeleteFileA(chemin("bp_rejeu_depart.dat"));
        s_touches = fopen(chemin("bp_rejeu.dat"), "wb");
        s_empreintes = fopen(chemin("bp_images_ref.dat"), "wb");
        if (s_touches) fwrite("BPREJ1", 1, 6, s_touches);
        bp_log("REJEU : enregistrement en cours (bp_rejeu.dat)");
    } else {
        s_touches = fopen(chemin("bp_rejeu.dat"), "rb");
        char t[6];
        if (!s_touches || fread(t, 1, 6, s_touches) != 6 || memcmp(t, "BPREJ1", 6)) {
            bp_log("REJEU : bp_rejeu.dat absent ou abîmé, rejeu annulé");
            if (s_touches) fclose(s_touches);
            s_touches = NULL; s_mode = 0; return;
        }
        FILE *r = fopen(chemin("bp_images_ref.dat"), "rb");
        if (r) {
            fseek(r, 0, SEEK_END); long n = ftell(r); fseek(r, 0, SEEK_SET);
            s_nref = (uint32_t)(n / 4); s_ref = malloc(n > 0 ? n : 4);
            if (s_ref) s_nref = (uint32_t)fread(s_ref, 4, s_nref, r); else s_nref = 0;
            fclose(r);
        }
        s_empreintes = fopen(chemin("bp_images.dat"), "wb");
        bp_log("REJEU : rejeu de bp_rejeu.dat (%u images de référence)", s_nref);
    }
    /* copie de travail de la sauvegarde, identique à chaque fois */
    DeleteFileA(s_sauvegarde);
    if (existe("bp_rejeu_depart.dat")) CopyFileA(chemin("bp_rejeu_depart.dat"), s_sauvegarde, FALSE);
}

static void terminer(void) {
    char t[300];
    if (s_diff_total == 0)
        snprintf(t, sizeof t, "REJEU : %u images, toutes identiques à la référence (%u images de référence)", s_images, s_nref);
    else
        snprintf(t, sizeof t, "REJEU : DIFFÉRENCE dès l'image %u (%u images différentes sur %u)", s_diff_premiere, s_diff_total, s_images);
    bp_log("%s", t);
    FILE *f = fopen(chemin("bp_rejeu_resultat.txt"), "wb");
    if (f) { fputs(t, f); fputs("\r\n", f); fclose(f); }
    if (s_empreintes) fclose(s_empreintes);
    ExitProcess(s_diff_total ? 2 : 0);
}

/* à chaque lecture du clavier par le jeu : enregistre ou remplace les touches.
   Renvoie 1 si le clavier ne doit pas être lu (rejeu). */
int bp_rejeu_clavier(uint8_t keys[256]) {
    if (s_mode == 1 && s_touches) {
        uint8_t liste[256]; int n = 0;
        for (int i = 1; i < 256; i++) if (keys[i] & 0x80) liste[n++] = (uint8_t)i;
        uint8_t nb = (uint8_t)n;
        fwrite(&nb, 1, 1, s_touches);
        if (n) fwrite(liste, 1, n, s_touches);
        return 0;
    }
    if (s_mode == 2) {
        memset(keys, 0, 256);
        int nb = fgetc(s_touches);
        if (nb == EOF) terminer();                                   /* fin de l'enregistrement */
        for (int i = 0; i < nb; i++) { int k = fgetc(s_touches); if (k == EOF) terminer(); keys[k] = 0x80; }
        return 1;
    }
    return 0;
}

/* image n° s_images à l'écran : 0 = rien à faire */
static void sauver_bmp(const uint8_t *pix, int pitch, const PALETTEENTRY *pal) {
    FILE *f = fopen(chemin("bp_rejeu_difference.bmp"), "wb");
    if (!f) return;
    BITMAPFILEHEADER fh = { 0x4D42, 0, 0, 0, sizeof fh + sizeof(BITMAPINFOHEADER) + 1024 };
    fh.bfSize = fh.bfOffBits + 640 * 480;
    BITMAPINFOHEADER ih = { sizeof ih, 640, 480, 1, 8, BI_RGB, 640 * 480, 0, 0, 256, 0 };
    fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
    for (int i = 0; i < 256; i++) { uint8_t q[4] = { pal ? pal[i].peBlue : i, pal ? pal[i].peGreen : i, pal ? pal[i].peRed : i, 0 }; fwrite(q, 4, 1, f); }
    for (int y = 479; y >= 0; y--) fwrite(pix + y * pitch, 1, 640, f);
    fclose(f);
}
void bp_rejeu_image(const uint8_t *pix, int pitch, const PALETTEENTRY *pal) {
    if (!s_mode) return;
    uint32_t h = 2166136261u;                                       /* empreinte FNV-1a */
    for (int y = 0; y < 480; y++) { const uint8_t *s = pix + y * pitch; for (int x = 0; x < 640; x++) { h ^= s[x]; h *= 16777619u; } }
    if (pal) for (int i = 0; i < 256; i++) { h ^= pal[i].peRed | pal[i].peGreen << 8 | pal[i].peBlue << 16; h *= 16777619u; }
    if (s_empreintes) {
        fwrite(&h, 4, 1, s_empreintes);
        if ((s_images & 63) == 0) { fflush(s_empreintes); if (s_mode == 1 && s_touches) fflush(s_touches); }
    }
    if (s_mode == 2) {
        if (s_images >= s_nref || s_ref[s_images] != h) {
            if (!s_diff_total) { s_diff_premiere = s_images; sauver_bmp(pix, pitch, pal); }
            s_diff_total++;
        }
    }
    s_images++;
}

/* fin normale du jeu : ferme les fichiers (sinon les dernières images seraient perdues) */
void bp_rejeu_arreter(void) {
    if (s_touches) { fclose(s_touches); s_touches = NULL; }
    if (s_empreintes) { fclose(s_empreintes); s_empreintes = NULL; }
}
#else   /* version finale : aucun rejeu */
int bp_rejeu_mode(void) { return 0; }
uint32_t bp_temps(void) { return bp_en_ligne_actif() ? 1000000u + bp_en_ligne_image_num() * 16u : timeGetTime(); }
const char *bp_rejeu_sauvegarde(void) { return NULL; }
void bp_rejeu_demarrer(void) {}
int bp_rejeu_clavier(uint8_t keys[256]) { (void)keys; return 0; }
void bp_rejeu_image(const uint8_t *pix, int pitch, const PALETTEENTRY *pal) { (void)pix; (void)pitch; (void)pal; }
void bp_rejeu_arreter(void) {}
#endif
