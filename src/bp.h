/* Building Panic - nouvelle base (module chargé dans BPANIC.EXE)
 * Remplace l'affichage DirectDraw (rendu logiciel 8 bits -> SDL2), la musique MCI
 * (séquenceur MIDI maison, sans gel au changement de niveau) et ajoute les manettes
 * directement dans l'état clavier lu par le jeu. */
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <ddraw.h>
#include <mmsystem.h>
#include <stdint.h>

/* journal (%TEMP%\bp_module.log) */
void bp_log(const char *fmt, ...);

/* configuration (BuildingPanic.ini à côté du jeu, optionnelle) */
typedef struct {
    int vsync;          /* 1 = synchronisation verticale */
    int smooth;         /* 0 = pixels nets, 1 = lissage */
    int integer_scale;  /* 1 = agrandissement en multiple entier uniquement */
    int windowed;       /* 1 = fenêtre au lieu du plein écran */
    int rumble;         /* vibrations */
    int light;          /* barre lumineuse des manettes PS5 */
    int music;          /* volume de la musique, 0 à 10 */
    int effects;        /* volume des bruitages, 0 à 10 */
    int langue;         /* 0 anglais (d'origine), 1 français */
} BPConfig;
/* texte selon la langue choisie (menu OPTIONS / LANGUAGE) */
#define TX(anglais, francais) (g_cfg.langue ? (francais) : (anglais))
void interface_langue_appliquer(void);
void ressources_langue_changee(void);
int bp_touche_passer(void);
int bp_en_ligne_ping(void);
void bp_pause_reprendre(void);
void bp_touches_locales(uint8_t k[256]);
void hud_avant_couche(void *scene, int couche);
void hud_apres_couche(void *scene, int couche);
void hud_contour_couleurs(uint32_t *rgb);
void bp_garde_fou_fermeture(void);   /* autonome.c */
int niveau_credits_affiches(void);
void bp_en_ligne_garder_records(const uint8_t *fichier);
int bp_en_ligne_coupure(void);
void interface_bandeau_attente(uint32_t *rgb);
void interface_attente_sur_jeu(void);          /* plus de nouvelles depuis 3 s : reconnexion en cours */
int bp_en_ligne_desync_visible(void);   /* désynchronisation détectée il y a moins de 8 s */
int bp_en_ligne_local(char *adresse, int max);   /* un hôte de la maison s'est annoncé il y a moins de 2,5 s */
void bp_en_ligne_local_oublier(void);
int interface_local_maj(void);
int interface_local_trouve(void);
int bp_en_ligne_absent(void);           /* partie en pause : joueurs sortis de la fenêtre (bits 1 / 2) */   /* textes de l'écran des touches (carte de cases) */
extern BPConfig g_cfg;
void config_enregistrer(void);   /* écrit BuildingPanic.ini (menu OPTIONS) */

/* fenêtre et rendu */
extern HWND g_hwnd;
extern HMODULE g_image_jeu;   /* image du jeu d'origine (ressources) */
void render_frame(const uint8_t *pix, int pitch, const PALETTEENTRY *pal);
void window_setup(HWND hwnd);

/* DirectDraw logiciel */
HRESULT WINAPI my_DirectDrawCreateEx(GUID *g, void **dd, REFIID iid, IUnknown *outer);
int ddraw_is_surface_dc(HDC dc, uint8_t **bits, int *w, int *h, int *pitch, const PALETTEENTRY **pal);

int WINAPI bp_StretchDIBits(HDC, int, int, int, int, int, int, int, int, const void *, const BITMAPINFO *, UINT, DWORD);

/* musique */
MCIERROR WINAPI my_mciSendStringA(LPCSTR cmd, LPSTR ret, UINT retlen, HWND cb);
void midi_prewarm(void);

/* manettes -> état clavier du jeu */
void pads_start(void);
void pads_merge_keys(uint8_t keys[256]);
int ressources_petit_texte(const char *t, uint8_t niv[8][320]);   /* NOUVEAU : petite police (interface.c) */
void ressources_niveau_rgb(int n, uint8_t rgb[3]);
/* NOUVEAU : nom et version publics (édition DX) : « Building Panic DX 1.0 » */
#define BP_NOM "Building Panic DX"
#define BP_VERSION "1.0"
int interface_x_copyright(void);              /* NOUVEAU : copyright centré sous le menu (ecrans.c) */
long bp_volume_db(int v);                    /* NOUVEAU : volume 0..10 -> centièmes de dB (musique et bruitages) */
void niveau_oublier(uint8_t *n);              /* CORRECTION : niveau détruit (fenêtre « Continuer ? ») */
void pads_frame(const uint32_t *rgb640x480);   /* lecture des cœurs sur l'image finale */
void hook_keyboard_device(void);

void game_engine_install(void);
void director_request_menu(void);
void bp_chemin_donnees(const char *nom, char *out);   /* chemin d'un fichier du joueur (main.c) */
/* outil de test : enregistrement et rejeu (rejeu.c) */
int bp_rejeu_mode(void);                    /* 0 normal, 1 enregistrement, 2 rejeu */
uint32_t bp_temps(void);                    /* horloge des tirages au hasard (virtuelle en rejeu) */
const char *bp_rejeu_sauvegarde(void);      /* fichier de sauvegarde à utiliser, ou NULL */
void bp_rejeu_demarrer(void);
int bp_rejeu_clavier(uint8_t keys[256]);
void bp_rejeu_image(const uint8_t *pix, int pitch, const PALETTEENTRY *pal);
void bp_rejeu_arreter(void);
/* mode en ligne (reseau.c) */
void bp_en_ligne_lire_reglages(void);
void bp_en_ligne_choisir(void);             /* lancement avec /enligne : fenêtre Héberger / Rejoindre */
void bp_relancer(const char *arguments);
void bp_relancer_sans_fermer(const char *arguments);
void bp_en_ligne_depart_volontaire(void);   /* LEAVE ONLINE : les deux jeux repartent hors ligne */
void bp_en_ligne_debut(void *directeur);    /* en ligne : première scène = choix du personnage à 2 */
/* interface ajoutée (interface.c) */
void interface_dessiner(uint32_t *rgb, const uint32_t *lut);
void interface_ecran(const char *const *lignes, int n, int lumiere);
int interface_page(void);
void interface_page_choisir(int p);
const char *interface_adresse(void);
int interface_lignes(const char **l);
int interface_y_ligne(int i);
void interface_caractere(unsigned c);
void interface_adresse_manette(int haut, int bas, int droite);
void interface_adresse_effacer(void);
void interface_relancer(const char *arguments);
int interface_apercu_lumiere(void);
void interface_texte_zone(uint8_t *pixels, int pas, int haut, int x0, int y0, int w, const char *t);
void interface_texte_image(uint8_t *pixels, int pas, int larg, int haut, int y, const char *t, int avance);
void interface_option_changer(int i, int sens);
void ecrans_menu_rouvrir(int page, int ligne);
int interface_affichage_change(void);
void interface_titre_direct(int oui);
int interface_titre_direct_prendre(void);
void interface_relance_prete(void);
int interface_est_relance(void);
void render_rgb(const uint32_t *rgb640x480);
const uint32_t *render_lut(void);
const uint32_t *render_image(void);          /* dernière image du jeu en couleurs */
int director_scene_numero(void);
int bp_en_ligne_connecter(void);            /* 1 en ligne, 0 hors ligne, -1 quitter */
int bp_en_ligne_role(void);                 /* 0 hors ligne, 1 hôte (J1), 2 invité (J2) */
int bp_en_ligne_actif(void);
int bp_en_ligne_message_attente(void);
int bp_en_ligne_manette(void);              /* OUTIL DE TEST : seule manette lue (1 ou 2), 0 = toutes */
uint32_t bp_en_ligne_image_num(void);
const char *bp_en_ligne_sauvegarde(void);   /* copie de travail de l'invité, ou NULL */
void bp_en_ligne_demande_titre(void);
int bp_en_ligne_pret(void);
void bp_en_ligne_clavier(uint8_t keys[256]);
void bp_en_ligne_image(const uint8_t *pix, int pitch, const PALETTEENTRY *pal);
void bp_en_ligne_arreter(void);
void bp_clavier_local(uint8_t k[256]);      /* clavier + manettes de CE PC (game_engine.c) */
void director_demande_titre_synchro(void);  /* retour au titre décidé par le réseau */
void pads_config_locale(const uint16_t *t); /* touches de ce PC pour traduire les manettes */
void pads_saisie_nom(int oui);
void pads_arreter(void);
void pads_vibration_essai(void);
void ressources_volume_force(int v);         /* -1 : volume des bruitages ; sinon 0..10 pour le prochain son */               /* saisie du nom : les manettes n'envoient plus de lettres */
int ecrans_saisie_nom_joueur(void);
int ecrans_saisie_nom_infos(int *joueur, int y[2], int *deux);
int pads_start_tenu(void);                   /* NOUVEAU : joueur dont la manette tient START (0 : aucune) */
int midi_en_cours(void);                     /* NOUVEAU : un morceau est en train de jouer */   /* NOUVEAU : saisie du nom en cours (interface.c) */
void *partie_scene(void);                  /* scène de partie en cours, ou NULL */
void joueurs_etats(int etat[2]);
enum { VIB_DEGAT, VIB_PLAFOND };              /* types de vibration (réglages dans pads.c) */
void pads_vibration(int joueur, int type);           /* retour à l'écran titre */
extern volatile uint16_t *g_bind;            /* touches choisies dans le jeu (2 x 8 index) */
#define GAME_KEY_DIK ((const uint16_t *)0x004578F8)   /* index -> code de touche DirectInput (50 touches) */

/* utilitaires */
int patch_iat(HMODULE mod, const char *dll, const char *func, int ordinal, void *repl, void **orig);

/* NOUVEAU : mode VERSUS (niveaux_speciaux.c), lu par interface.c pour ses textes */
typedef struct {
    int actif;          /* une manche de versus est en cours */
    int manche;         /* numéro de la manche (1...) */
    int chiffre;        /* annonce : -1 rien, 0 « MANCHE X », 3 / 2 / 1 compte à rebours */
    int t;              /* images depuis le début de l'annonce ou de l'écran de victoire */
    int egalite;        /* fin de manche à égalité */
    int gagnant;        /* 0, ou 1 / 2 : écran de victoire de ce joueur */
    int perso;          /* personnage du gagnant */
    int coupes[2];      /* coupes de chaque joueur */
    int choix;          /* écran de victoire : 0 REVANCHE, 1 QUITTER */
    int jouees;         /* manches déjà jouées dans cette partie, égalités comprises (musique) */
    int attente;        /* fin de manche : « [valider]: CONTINUER » affiché */
    int noir;           /* transition vers une autre manche : images depuis son début (0 : aucune) */
} BPVersus;
const BPVersus *versus_etat(void);
void director_relancer_partie(int monde);   /* recrée la scène de partie sur ce monde (versus) */
void scene_pal_anim_retarder(void *s, void *a);   /* scene.c : retarde une animation de palette d'une image */
int interface_touches_col(int i);   /* écran des touches : colonne de PAR DEFAUT (0) / RETOUR (1) */
int pads_appareil(void);            /* pads.c : appareil utilisé en dernier : 0 clavier, 1 Xbox, 2 PS5 */
void pads_clavier_utilise(void);
int interface_largeur_retour(void);  /* largeur de « icône retour: » (écran des touches) */
int niveau_continuer_choix(void);   /* niveau.c : « Continuer ? » : 0 OUI, 1 NON, -1 pas affiché */
void *ecrans_fin_attente(void);     /* ecrans.c : écran de fin de monde qui attend une touche, ou NULL */
void ressources_un_joueur(int un);   /* resources.c : « A TOI DE JOUER ! » (1) ou « A VOUS DE JOUER ! » (0) */
