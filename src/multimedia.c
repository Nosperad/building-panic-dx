/* =====================================================================
 *  Initialisation et libération de l'affichage, du son et des entrées - réécriture
 * =====================================================================
 *  0x405E50 : tout initialiser (DirectDraw, surfaces, DirectSound, DirectInput).
 *  0x405EA0 : DirectDraw (plein écran exclusif, mode 8 bits).
 *  0x405F60 : surface principale avec 2 tampons arrière (1 si refusé) + tampon de travail.
 *  0x406030 : DirectSound (tampon principal 22 050 Hz, 16 bits, stéréo).
 *  0x4061E0 : DirectInput (clavier, souris, jusqu'à 2 manettes).
 *  0x406740 : libère tout, dans l'ordre d'origine.
 *  0x406880 / 0x4068D0 : palette ; 0x406900 : surface hors écran ; 0x406A90 : écran noir.
 *  0x406980 / 0x406A60 : boîte d'erreur puis fermeture du jeu.
 *
 *  Les objets DirectX sont appelés par leur table de méthodes, exactement comme le
 *  jeu d'origine (DirectDraw est en réalité notre version logicielle, ddraw_soft.c).
 *  Une erreur de son ou d'entrée est muette (0x406A80) : le jeu continue sans.
 */
#include "bp.h"

/* variables globales du jeu */
#define g_instance  (*(HINSTANCE *)0x0045E5C8)
#define g_fenetre   (*(HWND *)0x0045E5CC)
#define g_largeur   (*(uint32_t *)0x00456990)
#define g_hauteur   (*(uint32_t *)0x00456994)
#define g_dd        (*(void **)0x0045EC08)      /* IDirectDraw7 */
#define g_ecran     (*(void **)0x0045EC0C)      /* surface principale */
#define g_travail   (*(void **)0x0045EC10)      /* tampon arrière (on dessine dedans) */
#define g_palette   (*(void **)0x0045EC14)
#define g_ds        (*(void **)0x0045EC1C)      /* IDirectSound */
#define g_ds_princ  (*(void **)0x0045EC20)      /* tampon de son principal */
#define g_di        (*(void **)0x0045EC24)      /* IDirectInput */
#define g_clavier   (*(void **)0x0045EC28)
#define g_souris    (*(void **)0x0045EC2C)
#define g_manettes  ((void **)0x0045EBC8)       /* 2 manettes DirectInput */
#define g_nb_manettes (*(uint16_t *)0x0045EC34)
#define ETAT_TOUCHES ((uint8_t *)0x0045E6B8)    /* états du clavier (0x400 octets) */

/* identifiants et formats DirectX rangés dans l'exe */
#define IID_DD7          ((const void *)0x004306A0)
#define IID_DIDEVICE2    ((const void *)0x00430690)
#define GUID_CLAVIER     ((const void *)0x004305E0)
#define GUID_SOURIS      ((const void *)0x004305F0)
#define FORMAT_CLAVIER   ((const void *)0x00430598)
#define FORMAT_SOURIS    ((const void *)0x004305C8)
#define FORMAT_MANETTE   ((const void *)0x004305B0)

/* textes d'erreur (japonais, Shift-JIS) rangés dans l'exe */
#define TXT_DDRAW    ((const char *)0x004569A0)
#define TXT_SURFACE  ((const char *)0x004569C8)
#define TXT_PALETTE  ((const char *)0x004569F8)
#define TXT_DINPUT   ((const char *)0x00456A28)
#define TXT_DSOUND   ((const char *)0x00456A98)
#define TXT_CLAVIER  ((const char *)0x00456AD8)
#define TXT_MANETTE  ((const char *)0x00456B00)
#define TXT_SOURIS   ((const char *)0x00456B58)
#define FMT_ERREUR   ((const char *)0x00456B78)
#define FMT_ERREUR2  ((const char *)0x00456BB0)
#define TITRE_JEU    ((const char *)0x00456080)

HRESULT WINAPI DirectInputCreateA(HINSTANCE h, DWORD v, void **o, void *u);   /* main.c */
HRESULT WINAPI DirectSoundCreate(const GUID *g, void **o, void *u);

/* appel d'une méthode COM par son décalage dans la table (tous les arguments font 32 bits) */
typedef uintptr_t U;
typedef HRESULT (WINAPI *C1)(void *);
typedef HRESULT (WINAPI *C2)(void *, U);
typedef HRESULT (WINAPI *C3)(void *, U, U);
typedef HRESULT (WINAPI *C4)(void *, U, U, U);
typedef HRESULT (WINAPI *C5)(void *, U, U, U, U);
typedef HRESULT (WINAPI *C6)(void *, U, U, U, U, U);
#define COM(o, off, T) ((T)((*(void ***)(o))[(off) / 4]))
#define LIBERER(p) do { if (p) { COM(p, 0x08, C1)(p); (p) = NULL; } } while (0)

/* modes de coopération DirectInput */
#define DISCL_EXCLUSIVE_    1
#define DISCL_NONEXCLUSIVE_ 2
#define DISCL_FOREGROUND_   4

/* 0x406A80 : erreur muette (son, entrées secondaires) */
static int erreur_muette(void) { return 0; }

/* 0x406980 : affiche l'erreur puis ferme le jeu ; renvoie toujours 0 */
static int erreur(int code, HRESULT hr, const char *texte, int sous_code) {
    char msg[256];
    if (g_dd) {                                       /* rend la main au bureau */
        COM(g_dd, 0x50, C3)(g_dd, (U)g_fenetre, 8);   /* SetCooperativeLevel(NORMAL) */
        COM(g_dd, 0x4C, C1)(g_dd);                    /* RestoreDisplayMode */
    }
    ShowWindow(g_fenetre, SW_SHOWMINIMIZED);
    UpdateWindow(g_fenetre);
    if (!sous_code) wsprintfA(msg, FMT_ERREUR, code, hr, texte);
    else            wsprintfA(msg, FMT_ERREUR2, code, hr, sous_code, texte);
    /* CORRECTION : les textes sont en japonais (Shift-JIS) ; MessageBoxA les affichait
     * illisibles sur un Windows non japonais. On les convertit en Unicode (page 932). */
    WCHAR wmsg[256], wtitre[64];
    if (MultiByteToWideChar(932, 0, msg, -1, wmsg, 256) &&
        MultiByteToWideChar(932, 0, TITRE_JEU, -1, wtitre, 64))
        MessageBoxW(GetActiveWindow(), wmsg, wtitre, MB_OK);
    else
        MessageBoxA(GetActiveWindow(), msg, TITRE_JEU, MB_OK);
    PostMessageA(g_fenetre, WM_CLOSE, 0, 0);
    return 0;
}
/* 0x406A60 : même chose sans sous-code */
static int erreur3(int code, HRESULT hr, const char *texte) { return erreur(code, hr, texte, 0); }

/* 0x405EA0 : DirectDraw en plein écran exclusif, mode 8 bits */
static int init_directdraw(void) {
    HRESULT hr = my_DirectDrawCreateEx(NULL, &g_dd, IID_DD7, NULL);
    if (hr) { LIBERER(g_dd); return erreur3(10, hr, TXT_DDRAW); }
    hr = COM(g_dd, 0x50, C3)(g_dd, (U)g_fenetre, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN);
    if (hr) { LIBERER(g_dd); return erreur3(11, hr, TXT_DDRAW); }
    hr = COM(g_dd, 0x54, C6)(g_dd, g_largeur, g_hauteur, 8, 0, 0);   /* SetDisplayMode */
    if (hr) return erreur3(13, hr, TXT_DDRAW);
    return 1;
}

/* 0x405F60 : surface principale à 2 tampons arrière (1 si la carte refuse) */
static int init_surfaces(void) {
    DDSURFACEDESC2 d;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    d.dwBackBufferCount = 2;
    if (COM(g_dd, 0x18, C4)(g_dd, (U)&d, (U)&g_ecran, 0)) {          /* CreateSurface */
        d.dwBackBufferCount = 1;
        HRESULT hr = COM(g_dd, 0x18, C4)(g_dd, (U)&d, (U)&g_ecran, 0);
        if (hr) return erreur3(20, hr, TXT_SURFACE);
    }
    d.ddsCaps.dwCaps = DDSCAPS_BACKBUFFER;            /* l'original réutilise la même structure */
    HRESULT hr = COM(g_ecran, 0x30, C3)(g_ecran, (U)&d.ddsCaps, (U)&g_travail);   /* GetAttachedSurface */
    if (hr) return erreur3(22, hr, TXT_SURFACE);
    return 1;
}

/* 0x406030 : DirectSound, tampon principal 22 050 Hz 16 bits stéréo, joué en boucle */
static int init_son(void) {
    HRESULT hr = DirectSoundCreate(NULL, &g_ds, NULL);
    if (hr) { LIBERER(g_ds); return erreur_muette(); }       /* code 0x28 */
    hr = COM(g_ds, 0x18, C3)(g_ds, (U)g_fenetre, 2);          /* SetCooperativeLevel(PRIORITY) */
    if (hr) { LIBERER(g_ds); return erreur_muette(); }       /* code 0x29 */
    /* DSBUFFERDESC de DirectX 7 (0x24 octets) : taille, options = tampon principal, le reste à 0 */
    uint32_t desc[9] = { 0x24, 1 };
    hr = COM(g_ds, 0x0C, C4)(g_ds, (U)desc, (U)&g_ds_princ, 0);   /* CreateSoundBuffer(PRIMARY) */
    if (hr) { LIBERER(g_ds_princ); LIBERER(g_ds); return erreur_muette(); }   /* code 0x2A */
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 2, 22050, 88200, 4, 16, 0 };
    hr = COM(g_ds_princ, 0x38, C2)(g_ds_princ, (U)&f);         /* SetFormat */
    if (hr) { LIBERER(g_ds_princ); LIBERER(g_ds); return erreur_muette(); }   /* code 0x2B */
    COM(g_ds_princ, 0x30, C4)(g_ds_princ, 0, 0, 1);            /* Play(en boucle) */
    return 1;
}

/* 0x4062A0 / 0x406590 : clavier ou souris (non exclusif, au premier plan) */
static int init_peripherique(const void *guid, const void *format, void **dest) {
    void *tmp = NULL;
    HRESULT hr = COM(g_di, 0x0C, C4)(g_di, (U)guid, (U)&tmp, 0);    /* CreateDevice */
    if (hr) return erreur_muette();
    hr = COM(tmp, 0x00, C3)(tmp, (U)IID_DIDEVICE2, (U)dest);        /* vers IDirectInputDevice2 */
    LIBERER(tmp);
    if (hr) { LIBERER(*dest); return erreur_muette(); }
    hr = COM(*dest, 0x2C, C2)(*dest, (U)format);                    /* SetDataFormat */
    if (hr) { LIBERER(*dest); return erreur_muette(); }
    hr = COM(*dest, 0x34, C3)(*dest, (U)g_fenetre, DISCL_NONEXCLUSIVE_ | DISCL_FOREGROUND_);
    if (hr) { LIBERER(*dest); return erreur_muette(); }
    return 1;
}
static int init_clavier(void) {                                     /* 0x4062A0 */
    return init_peripherique(GUID_CLAVIER, FORMAT_CLAVIER, &g_clavier);
}
static int init_souris(void) {                                      /* 0x406590 */
    return init_peripherique(GUID_SOURIS, FORMAT_SOURIS, &g_souris);
}

/* 0x4063B0 : prépare la manette n : axes absolus, X et Y de -1000 à +1000 */
static int init_manette(int n) {
    void *m = g_manettes[n];
    if (!m) return 0;
    if (COM(m, 0x2C, C2)(m, (U)FORMAT_MANETTE)) { LIBERER(g_manettes[n]); return erreur_muette(); }
    if (COM(m, 0x34, C3)(m, (U)g_fenetre, DISCL_EXCLUSIVE_ | DISCL_FOREGROUND_)) {
        LIBERER(g_manettes[n]); return erreur_muette();
    }
    struct { DWORD taille, entete, objet, comment, valeur; } mode = { 0x14, 0x10, 0, 0, 0 };
    if (COM(m, 0x18, C3)(m, 2, (U)&mode)) { LIBERER(g_manettes[n]); return erreur_muette(); }   /* DIPROP_AXISMODE */
    struct { DWORD taille, entete, objet, comment; LONG mini, maxi; } plage = { 0x18, 0x10, 0, 1, -1000, 1000 };
    if (COM(m, 0x18, C3)(m, 4, (U)&plage)) { LIBERER(g_manettes[n]); return erreur_muette(); }  /* DIPROP_RANGE, axe X */
    plage.objet = 4;
    if (COM(m, 0x18, C3)(m, 4, (U)&plage)) { LIBERER(g_manettes[n]); return erreur_muette(); }  /* axe Y */
    return 1;
}

/* 0x4066A0 : appelée par DirectInput pour chaque manette branchée.
 * L'original en gardait 2 au plus (IDirectInputDevice2 rangés en 0x45EBC8, nombre en 0x45EC34).
 * CORRECTION (déjà en place avant cette réécriture, voir apply_data_fixes dans game_engine.c) :
 * les manettes sont gérées par le module (pads.c, PS5/Xbox) ; le jeu n'en énumère donc
 * plus aucune, sinon la même manette serait lue deux fois. */
static BOOL WINAPI manette_trouvee(const uint8_t *instance, void *contexte) {
    (void)instance; (void)contexte;
    return FALSE;                                       /* arrêter l'énumération */
}

/* 0x4061E0 : DirectInput (le clavier est indispensable, le reste est facultatif) */
static int init_entrees(void) {
    g_manettes[0] = g_manettes[1] = NULL;
    HRESULT hr = DirectInputCreateA(g_instance, 0x700, &g_di, NULL);
    if (hr) return erreur3(0x32, hr, TXT_DINPUT);
    if (init_clavier()) COM(g_clavier, 0x1C, C1)(g_clavier);       /* Acquire */
    if (init_souris())  COM(g_souris, 0x1C, C1)(g_souris);
    COM(g_di, 0x10, C5)(g_di, 4, (U)manette_trouvee, 0, 1);         /* EnumDevices(manettes branchées) */
    for (int i = 0; i < g_nb_manettes; i++)
        if (init_manette(i)) COM(g_manettes[i], 0x1C, C1)(g_manettes[i]);
    return 1;
}

/* 0x405E50 : tout initialiser */
static int init_multimedia(void) {
    if (!init_directdraw() || !init_surfaces()) return 0;
    memset(ETAT_TOUCHES, 0, 0x400);
    init_son();
    init_entrees();
    return 1;
}

/* 0x406740 : tout libérer (ordre d'origine) */
static void liberer_multimedia(void) {
    for (int i = 0; i < g_nb_manettes; i++)
        if (g_manettes[i]) { COM(g_manettes[i], 0x20, C1)(g_manettes[i]); LIBERER(g_manettes[i]); }   /* Unacquire */
    if (g_souris)  { COM(g_souris, 0x20, C1)(g_souris);   LIBERER(g_souris); }
    if (g_clavier) { COM(g_clavier, 0x20, C1)(g_clavier); LIBERER(g_clavier); }
    LIBERER(g_di);
    if (g_dd) {
        COM(g_dd, 0x50, C3)(g_dd, (U)g_fenetre, 8);   /* SetCooperativeLevel(NORMAL) */
        COM(g_dd, 0x4C, C1)(g_dd);                    /* RestoreDisplayMode */
    }
    if (g_ds_princ) { COM(g_ds_princ, 0x48, C1)(g_ds_princ); LIBERER(g_ds_princ); }   /* Stop */
    LIBERER(g_ds);
    LIBERER(g_palette);
    LIBERER(g_ecran);
    LIBERER(g_dd);
}

/* 0x406880 : crée une palette 8 bits (les drapeaux des 256 couleurs sont remis à zéro) */
static int creer_palette(void **pal, PALETTEENTRY *couleurs) {
    for (int i = 0; i < 256; i++) couleurs[i].peFlags = 0;
    HRESULT hr = COM(g_dd, 0x14, C5)(g_dd, DDPCAPS_8BIT, (U)couleurs, (U)pal, 0);   /* CreatePalette */
    if (hr) return erreur3(0x20, hr, TXT_PALETTE);
    return 1;
}
/* 0x4068D0 : installe la palette sur l'écran */
static int poser_palette(void **pal) {
    HRESULT hr = COM(g_ecran, 0x7C, C2)(g_ecran, (U)*pal);                         /* SetPalette */
    if (hr) return erreur3(0x21, hr, TXT_PALETTE);
    return 1;
}
/* 0x406900 : crée une surface hors écran (largeur, hauteur) ; NULL si échec */
static void *creer_surface(uint32_t largeur, uint32_t hauteur) {
    DDSURFACEDESC2 d;
    void *s = NULL;
    memset(&d, 0, sizeof d);
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | DDSD_HEIGHT | DDSD_WIDTH;
    d.dwHeight = hauteur;
    d.dwWidth = largeur;
    d.ddsCaps.dwCaps = DDSCAPS_OFFSCREENPLAIN;
    if (COM(g_dd, 0x18, C4)(g_dd, (U)&d, (U)&s, 0)) return NULL;
    return s;
}
/* 0x406A90 : remplit le tampon de travail en noir */
static void ecran_noir(void) {
    DDBLTFX fx;
    memset(&fx, 0, sizeof fx);
    fx.dwSize = sizeof fx;
    COM(g_travail, 0x14, C6)(g_travail, 0, 0, 0, DDBLT_COLORFILL | DDBLT_WAIT, (U)&fx);   /* Blt */
}

void multimedia_install(void (*hook)(uint32_t, void *)) {
    hook(0x00405E50, (void *)init_multimedia);
    hook(0x00405EA0, (void *)init_directdraw);
    hook(0x00405F60, (void *)init_surfaces);
    hook(0x00406030, (void *)init_son);
    hook(0x004061E0, (void *)init_entrees);
    hook(0x004062A0, (void *)init_clavier);
    hook(0x004063B0, (void *)init_manette);
    hook(0x00406590, (void *)init_souris);
    hook(0x004066A0, (void *)manette_trouvee);
    hook(0x00406740, (void *)liberer_multimedia);
    hook(0x00406880, (void *)creer_palette);
    hook(0x004068D0, (void *)poser_palette);
    hook(0x00406900, (void *)creer_surface);
    hook(0x00406980, (void *)erreur);
    hook(0x00406A60, (void *)erreur3);
    hook(0x00406A90, (void *)ecran_noir);
}
