/* Manettes Xbox (XInput), PS5 DualSense et PS4 DualShock 4 (HID, USB et Bluetooth), 2 joueurs.
 * Les boutons sont injectés directement dans l'état clavier que le jeu lit via DirectInput
 * (aucune frappe simulée). Vibrations : perte d'un cœur (lue sur l'image du jeu) et attaque plafond. */
#include "bp.h"
#include <setupapi.h>
#include <hidsdi.h>
#include <string.h>
#include <stdlib.h>

/* ---- touches envoyées au jeu (codes DirectInput) ---- */
enum { A_JUMP, A_ATTACK, A_UP, A_WALL, A_MUP, A_MDOWN, A_MLEFT, A_MRIGHT };
/* code de la touche attribuée à une action d'un joueur : on lit la configuration du jeu,
   donc les manettes suivent toujours les touches choisies au clavier */
static const uint16_t *g_cfg_locale;   /* en ligne : MES touches (pas celles de la partie de l'hôte) */
void pads_config_locale(const uint16_t *t) { g_cfg_locale = t; }
static uint8_t key_of(int joueur, int action) {
    const volatile uint16_t *t = g_cfg_locale ? (const volatile uint16_t *)g_cfg_locale : g_bind ? g_bind : (const volatile uint16_t *)0x004578D4;
    uint16_t idx = t[joueur * 8 + action];
    return idx < 50 ? (uint8_t)GAME_KEY_DIK[idx] : 0;
}
#define DIK_UP_ 0xC8
#define DIK_DOWN_ 0xD0
#define DIK_LEFT_ 0xCB
#define DIK_RIGHT_ 0xCD
#define DIK_ENTER_ 0x1C
#define DIK_F2_ 0x3C

#define B_UP 0x0001
#define B_DOWN 0x0002
#define B_LEFT 0x0004
#define B_RIGHT 0x0008
#define B_START 0x0010
#define B_BACK 0x0020
#define B_L3 0x0040      /* NOUVEAU : clics des sticks (mêmes valeurs qu'XInput) */
#define B_R3 0x0080
#define B_LB 0x0100
#define B_RB 0x0200
#define B_A 0x1000
#define B_B 0x2000
#define B_X 0x4000
#define B_Y 0x8000
#define STICK_T 14000
#define TRIG_T 80

/* un axe du stick gauche : direction retenue (-1, 0, +1), dernière direction relâchée et quand */
typedef struct { int dir, ancien; DWORD lache; } AXE;
typedef struct {
    volatile int used, alive; int kind;       /* 1 XInput, 2 manette Sony (DualSense, ou DualShock 4 si ds4) */
    int ds4;                                  /* NOUVEAU : manette PS4 (DualShock 4) */
    uint8_t seq; int leds_liberees; DWORD envoi;   /* Bluetooth : n° de séquence, animation de connexion arrêtée, dernier envoi */
    volatile int slot; int xi;
    HANDLE hr, hw; int bt, outlen, inlen;
    volatile uint16_t buttons; volatile int16_t lx, ly; volatile uint8_t lt, rt;
    volatile uint8_t rum_lo, rum_hi; volatile DWORD rum_until; volatile int rum_dirty, ds_dirty; int ds_sent;
    DWORD back_since; int back_done, prev_up;
    AXE axe_x, axe_y;                              /* stick gauche (voir stick_axe) */
    char path[300];
} PAD;
#define MAXPAD 6
static PAD g_pad[MAXPAD];
static volatile uint8_t g_padkeys[256];
static volatile int g_in_game;
/* NOUVEAU (édition DX) : une seule manette commande les menus (comme l'hôte en ligne) :
   - la manette n° 1, dans tous les menus (menu principal, OPTIONS, choix du personnage et du
     niveau, « Continuer ? », classement…) ;
   - sauf la pause : la manette qui l'a demandée (START) commande seule son menu (REPRENDRE /
     QUITTER, Rond / B) ; une pause au clavier est à la manette 1 ;
   - et la saisie du nom au classement : la manette du joueur dont c'est le tour d'écrire.
   En ligne : toujours la manette 1 de chaque PC (pas d'exception).
   En partie à 1 joueur, la manette 2 n'a aucun effet, même START (pas de pause par elle).
   Le clavier, lui, garde la main partout. Calculé à chaque image par pads_frame. */
static volatile int g_maitre = 1, g_un_joueur;

/* ---------------- état clavier ---------------- */
void pads_merge_keys(uint8_t keys[256]) { for (int i = 0; i < 256; i++) keys[i] |= g_padkeys[i]; }
static volatile int g_saisie_nom;   /* saisie du nom au classement : pas de touches de jeu (ce sont des lettres) */

typedef HRESULT (WINAPI *PFN_GDS)(void *self, DWORD cb, void *data);
static PFN_GDS g_orig_gds; static void *g_kbd;
static HRESULT WINAPI hook_gds(void *self, DWORD cb, void *data) {
    HRESULT r = g_orig_gds(self, cb, data);
    if (self == g_kbd && cb == 256 && data) {
        if (r != 0) {   /* clavier pas encore « acquis » (fenêtre pas au premier plan au lancement) */
            typedef HRESULT (WINAPI *PFN_ACQ)(void *);
            ((PFN_ACQ)(*(void ***)self)[7])(self);
            r = g_orig_gds(self, cb, data);
        }
        if (r == 0) pads_merge_keys(data);
    }
    return r;
}
void hook_keyboard_device(void) {
    void *dev = *(void **)0x0045EC28;            /* clavier DirectInput du jeu */
    if (!dev) { bp_log("Clavier DirectInput introuvable"); return; }
    void **vt = *(void ***)dev;
    DWORD old; if (!VirtualProtect(&vt[9], 4, PAGE_EXECUTE_READWRITE, &old)) { bp_log("Impossible d'intercepter le clavier"); return; }
    g_kbd = dev; g_orig_gds = (PFN_GDS)vt[9]; vt[9] = (void *)hook_gds;
    VirtualProtect(&vt[9], 4, old, &old);
    bp_log("Manettes branchées sur le clavier du jeu");
}

/* Stick gauche -> direction (-1, 0, +1) sur un axe, sans faux appuis :
   - hystérésis : il faut dépasser STICK_T pour appuyer, et revenir sous STICK_REL pour relâcher ;
   - anti-rebond : relâché brusquement, le stick dépasse un instant le centre de l'autre côté
     (ressort) ; pendant STICK_REBOND ms après un relâchement, la direction opposée est ignorée.
     (Sinon : un saut vers le haut faisait parfois descendre d'un étage.) */
#define STICK_REL    8000
#define STICK_REBOND 150
static int stick_axe(int v, AXE *a) {
    DWORD t = GetTickCount();
    if ((a->dir > 0 && v < STICK_REL) || (a->dir < 0 && v > -STICK_REL)) {   /* relâché */
        a->ancien = a->dir; a->dir = 0; a->lache = t; return 0;
    }
    if (a->dir) return a->dir;
    int d = v > STICK_T ? 1 : v < -STICK_T ? -1 : 0;
    if (d && d == -a->ancien && t - a->lache < STICK_REBOND) return 0;      /* rebond du ressort */
    return a->dir = d;
}

void pads_saisie_nom(int oui) { g_saisie_nom = oui; }
static void keys_for(PAD *p, uint8_t *k) {
    int j = p->slot - 1; uint16_t b = p->buttons;
    #define PRESS(a) do { uint8_t d_ = g_saisie_nom ? 0 : key_of(j, a); if (d_) k[d_] = 0x80; } while (0)
    int sx = stick_axe(p->lx, &p->axe_x), sy = stick_axe(p->ly, &p->axe_y);
    int left = (b & B_LEFT) || sx < 0, right = (b & B_RIGHT) || sx > 0;
    int up = (b & B_UP) || sy > 0, down = (b & B_DOWN) || sy < 0;
    int menu = !g_in_game;   /* flèches et Entrée pour les menus (pas en partie : les flèches sont au J2) */
    if (left && !right) { PRESS(A_MLEFT); if (menu) k[DIK_LEFT_] = 0x80; }
    if (right && !left) { PRESS(A_MRIGHT); if (menu) k[DIK_RIGHT_] = 0x80; }
    if (up && !down) { PRESS(A_MUP); if (menu) k[DIK_UP_] = 0x80; }
    if (down && !up) { PRESS(A_MDOWN); if (menu) k[DIK_DOWN_] = 0x80; }
    if (b & B_A) { PRESS(A_JUMP); k[DIK_ENTER_] = 0x80; }
    if (b & B_B) { PRESS(A_WALL); if (menu) k[0x0E] = 0x80; }   /* menus : Rond / B = retour arrière */
    if (b & B_X) PRESS(A_ATTACK);
    if (p->lt > TRIG_T || p->rt > TRIG_T) PRESS(A_ATTACK);   /* L2 / R2 : attaque (le demi-tour automatique a été retiré, choix de l'édition DX) */
    if (b & (B_Y | B_LB | B_RB)) PRESS(A_UP);
    if (b & B_START) { k[DIK_ENTER_] = 0x80; k[DIK_F2_] = 0x80; }
    #undef PRESS
}

/* ---------------- XInput ---------------- */
typedef struct { DWORD packet; uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; } XSTATE;
typedef DWORD (WINAPI *PFN_XGET)(DWORD, XSTATE*);
typedef DWORD (WINAPI *PFN_XSET)(DWORD, uint16_t*);
static PFN_XGET XGet; static PFN_XSET XSet;

static int slot_taken(int s) { for (int i = 0; i < MAXPAD; i++) if (g_pad[i].used && g_pad[i].alive && g_pad[i].slot == s) return 1; return 0; }
static PAD *new_pad(int kind) {
    for (int i = 0; i < MAXPAD; i++) if (!g_pad[i].used) { PAD *p = &g_pad[i]; memset(p, 0, sizeof *p);
        p->kind = kind; p->slot = !slot_taken(1) ? 1 : !slot_taken(2) ? 2 : 0; p->used = 1; p->alive = 1; return p; }
    return NULL;
}
static void reassign(void) {
    for (int i = 0; i < MAXPAD; i++) { PAD *p = &g_pad[i];
        if (p->used && p->alive && !p->slot) { if (!slot_taken(1)) p->slot = 1; else if (!slot_taken(2)) p->slot = 2;
            if (p->slot) { p->rum_dirty = 1; bp_log("Manette en attente -> JOUEUR %d", p->slot); } } }
}

/* ---------------- DualSense ---------------- */
/* Couleur de la barre lumineuse PS5 de chaque joueur (indice = numéro du joueur, 1 ou 2) :
   0 éteinte, 1 bleu (personnage 0 : l'ouvrier au casque), 2 vert (personnage 1).
   Calculée à chaque image par lumieres_partie(). */
static volatile uint8_t g_lumiere[3];
static uint32_t crc_table[256];
static void crc_init(void) { for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; crc_table[i] = c; } }
static uint32_t crc32_(uint32_t crc, const uint8_t *d, int n) { crc = ~crc; while (n--) crc = crc_table[(crc ^ *d++) & 0xFF] ^ (crc >> 8); return ~crc; }
static volatile int g_eteindre;     /* fermeture du jeu : lumières et vibrations coupées */
/* CORRECTION (manettes PS5 en Bluetooth : voyant du joueur et couleur absents ou aléatoires) :
   le rapport Bluetooth 0x31 était décalé d'un octet. Format réel (pilote Linux hid-playstation
   et SDL) : [0] 0x31, [1] n° de séquence × 16, [2] 0x10 (valeur obligatoire), puis les 47 octets
   communs à l'USB à partir de [3], et le CRC32 (amorce 0xA2) en [74..77]. Avant, les données
   commençaient en [2] : la force de vibration tombait dans les drapeaux « lumière / voyants »,
   d'où une lumière qui ne changeait que pendant certaines vibrations, avec de fausses couleurs.
   Windows n'accepte une écriture que de la taille de son plus grand rapport de sortie
   (OutputReportByteLength, 547 octets en Bluetooth) : on complète par des zéros.
   NOUVEAU : manette PS4 (DualShock 4) : rapport 0x05 en USB, 0x11 en Bluetooth (même CRC),
   barre lumineuse seulement (elle n'a pas de voyants de joueur).
   Octets communs PS5 (depuis le début de la partie commune) : 0 vibration (0x01 compatible,
   0x02 choix), 1 drapeaux (0x04 barre, 0x08 libérer les lumières, 0x10 voyants du joueur),
   2 / 3 moteurs droit (aigu) / gauche (grave), 38 drapeaux (0x02 réglage de la barre, 0x04
   vibration améliorée), 41 réglage de la barre (0x02 : éteindre l'animation de connexion),
   42 luminosité des voyants (2 = faible), 43 voyants (J1 0x04, J2 0x0A), 44-46 rouge, vert, bleu. */
static void ds_couleur(PAD *p, uint8_t rgb[3]) {
    int js = g_eteindre ? 0 : bp_en_ligne_actif() ? bp_en_ligne_role() : p->slot;
    uint8_t l = (js == 1 || js == 2) && g_cfg.light ? g_lumiere[js] : 0;   /* OPTIONS : lumière coupée */
    if (l == 1)      { rgb[0] = 0; rgb[1] = 0x40; rgb[2] = 0xFF; }   /* bleu */
    else if (l == 2) { rgb[0] = 0; rgb[1] = 0xFF; rgb[2] = 0x30; }   /* vert */
    else             { rgb[0] = rgb[1] = rgb[2] = 0; }               /* éteinte */
}
static void ds_send(PAD *p) {
    uint8_t r[1024]; memset(r, 0, sizeof r); int len;
    int taille = p->outlen > 0 && p->outlen <= (int)sizeof r ? p->outlen : 0;
    /* joueur dirigé par la manette : son n° de branchement, ou en ligne le joueur de ce PC */
    int js = g_eteindre ? 0 : bp_en_ligne_actif() ? bp_en_ligne_role() : p->slot;
    uint8_t rgb[3]; ds_couleur(p, rgb);   /* barre lumineuse : couleur du personnage dirigé, éteinte hors partie */
    if (p->ds4) {
        uint8_t *e;
        if (p->bt) { r[0] = 0x11; r[1] = 0xC4; e = r + 3; len = taille > 78 ? taille : 78; }   /* HID + CRC, 4 ms */
        else       { r[0] = 0x05; e = r + 1; len = taille ? taille : 32; }
        e[0] = 0x01 | 0x02;                                   /* vibration, barre lumineuse */
        e[3] = p->rum_hi; e[4] = p->rum_lo;                   /* moteur droit (aigu), gauche (grave) */
        e[5] = rgb[0]; e[6] = rgb[1]; e[7] = rgb[2];
        if (g_eteindre) { e[5] = 0; e[6] = 0; e[7] = 0x40; }       /* fermeture : bleu par défaut d'une PS4 */
    } else {
        uint8_t *e;
        if (p->bt) { r[0] = 0x31; r[1] = (uint8_t)(p->seq << 4); r[2] = 0x10; e = r + 3; len = taille > 78 ? taille : 78; }
        else       { r[0] = 0x02; e = r + 1; len = taille ? taille : 48; }
        p->seq = (uint8_t)((p->seq + 1) & 15);
        e[0] = 0x01 | 0x02; e[2] = p->rum_hi; e[3] = p->rum_lo; e[38] = 0x04;
        if (g_eteindre) {
            /* CHANGEMENT (édition DX) : à la fermeture du jeu, la manette n'est plus
               entièrement éteinte (on aurait dit qu'elle était hors tension) : vibrations coupées,
               et ses lumières sont rendues à la manette (drapeau 0x08 « libérer les lumières »,
               comme SDL et Linux) : elle reprend son allure normale. */
            e[1] = 0x08;
            /* CORRECTION (signalé en jeu) : en Bluetooth, la manette ainsi libérée restait éteinte
               (au bureau de Windows elle est bleue) : on lui remet le bleu par défaut que lui
               donne aussi le pilote Linux (0, 0, 128), sans voyant de joueur */
            if (p->bt) { e[1] = 0x04 | 0x10; e[42] = 0x02; e[43] = 0; e[44] = 0; e[45] = 0; e[46] = 128; }
        } else if (p->bt && !p->leds_liberees) {
            /* Bluetooth : à la connexion la manette joue une animation (barre bleue qui pulse) et
               ignore la couleur et les voyants tant qu'elle dure : on l'arrête d'abord (comme Linux),
               dans un rapport à part, puis on libère les lumières (comme SDL). */
            e[38] |= 0x02; e[41] = 0x02; e[1] = 0x08;
            p->leds_liberees = 1;
        } else {
            e[1] = 0x04 | 0x10;
            e[42] = 0x02;
            e[43] = js == 1 ? 0x04 : js == 2 ? 0x0A : 0;
            e[44] = rgb[0]; e[45] = rgb[1]; e[46] = rgb[2];
        }
    }
    if (p->bt) { uint8_t h = 0xA2; uint32_t c = crc32_(0, &h, 1); c = crc32_(c, r, 74); memcpy(r + 74, &c, 4); }
    DWORD w; p->envoi = GetTickCount();
    if (!WriteFile(p->hw, r, len, &w, NULL)) bp_log("Écriture manette %s refusée (%s, %d octets, erreur %lu)", p->ds4 ? "PS4" : "PS5", p->bt ? "Bluetooth" : "USB", len, GetLastError());
    else if (!p->ds_sent) { p->ds_sent = 1; bp_log("Manette %s joueur %d : vibration/lumière OK", p->ds4 ? "PS4" : "PS5", p->slot); }
}
/* CHANGEMENT : en Bluetooth, l'état complet (vibration, couleur, voyant) est aussi renvoyé toutes les
   500 ms : un rapport perdu ou ignoré (animation de connexion) se rattrape tout seul, et la liaison
   reste active (SDL envoie de même un rapport toutes les 500 ms). En USB : seulement aux changements. */
static DWORD WINAPI ds_writer(void *a) {
    PAD *p = a;
    if (p->bt) { if (!bp_en_ligne_manette() || p->slot == bp_en_ligne_manette()) ds_send(p); Sleep(20); }   /* arrêt de l'animation */
    while (p->alive) {
        int renvoi = p->bt && GetTickCount() - p->envoi >= 500;
        if (p->ds_dirty || renvoi) { p->ds_dirty = 0;
            if (!bp_en_ligne_manette() || p->slot == bp_en_ligne_manette()) ds_send(p); }   /* test : chaque jeu sa manette */
        Sleep(4);
    }
    return 0;
}
static void ds_parse(PAD *p, const uint8_t *r, int n) {
    const uint8_t *s; uint8_t b0, b1, l2, r2;
    if (p->ds4) {   /* NOUVEAU : PS4 : USB 0x01, Bluetooth 0x11 (ou 0x01 court avant le mode complet) */
        if (r[0] == 0x11 && n >= 12) s = r + 3; else if (r[0] == 0x01 && n >= 10) s = r + 1; else return;
        b0 = s[4]; b1 = s[5]; l2 = s[7]; r2 = s[8];
    }
    else if (r[0] == 0x31 && n >= 12) { s = r + 2; b0 = s[7]; b1 = s[8]; l2 = s[4]; r2 = s[5]; }
    else if (r[0] == 0x01 && !p->bt && n >= 11) { s = r + 1; b0 = s[7]; b1 = s[8]; l2 = s[4]; r2 = s[5]; }
    else if (r[0] == 0x01 && p->bt && n >= 10) { s = r + 1; b0 = s[4]; b1 = s[5]; l2 = s[7]; r2 = s[8]; }
    else return;
    uint16_t b = 0;
    switch (b0 & 0x0F) { case 0: b |= B_UP; break; case 1: b |= B_UP | B_RIGHT; break; case 2: b |= B_RIGHT; break;
        case 3: b |= B_DOWN | B_RIGHT; break; case 4: b |= B_DOWN; break; case 5: b |= B_DOWN | B_LEFT; break;
        case 6: b |= B_LEFT; break; case 7: b |= B_UP | B_LEFT; break; }
    if (b0 & 0x10) b |= B_X; if (b0 & 0x20) b |= B_A; if (b0 & 0x40) b |= B_B; if (b0 & 0x80) b |= B_Y;
    if (b1 & 0x01) b |= B_LB; if (b1 & 0x02) b |= B_RB; if (b1 & 0x10) b |= B_BACK; if (b1 & 0x20) b |= B_START; if (b1 & 0x40) b |= B_L3; if (b1 & 0x80) b |= B_R3;
    /* CORRECTION : stick poussé à fond vers le haut (octet 0) : (128 - 0) * 256 = 32768 ne tient pas
       dans un entier 16 bits signé et devenait -32768, c'est-à-dire « bas ». On borne à 32767. */
    { int y = (128 - (int)s[1]) * 256; if (y > 32767) y = 32767;
      p->lx = (int16_t)(((int)s[0] - 128) * 256); p->ly = (int16_t)y; } p->lt = l2; p->rt = r2; p->buttons = b;
}
static DWORD WINAPI ds_reader(void *a) {
    PAD *p = a; uint8_t buf[128]; DWORD n;
    while (p->alive) { if (!ReadFile(p->hr, buf, p->inlen, &n, NULL)) { p->alive = 0; break; } ds_parse(p, buf, (int)n); }
    bp_log("Manette %s joueur %d débranchée", p->ds4 ? "PS4" : "PS5", p->slot);
    Sleep(20); CloseHandle(p->hr); CloseHandle(p->hw); p->buttons = 0; p->slot = 0; p->used = 0;
    return 0;
}
static void hid_scan(void) {
    GUID g; HidD_GetHidGuid(&g);
    HDEVINFO set = SetupDiGetClassDevsA(&g, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA d; d.cbSize = sizeof d;
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, NULL, &g, i, &d); i++) {
        union { SP_DEVICE_INTERFACE_DETAIL_DATA_A det; char buf[600]; } u; u.det.cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);
        if (!SetupDiGetDeviceInterfaceDetailA(set, &d, &u.det, sizeof u, NULL, NULL)) continue;
        const char *path = u.det.DevicePath; int known = 0;
        for (int k = 0; k < MAXPAD; k++) if (g_pad[k].used && g_pad[k].kind == 2 && !strcmp(g_pad[k].path, path)) known = 1;
        if (known) continue;
        HANDLE h = CreateFileA(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES at; at.Size = sizeof at; HIDP_CAPS caps; memset(&caps, 0, sizeof caps);
        /* PS5 : DualSense 0x0CE6, DualSense Edge 0x0DF2 ; NOUVEAU PS4 : DualShock 4 0x05C4 et 0x09CC,
           adaptateur sans fil 0x0BA0 */
        int ok = HidD_GetAttributes(h, &at) && at.VendorID == 0x054C && (at.ProductID == 0x0CE6 || at.ProductID == 0x0DF2
                 || at.ProductID == 0x05C4 || at.ProductID == 0x09CC || at.ProductID == 0x0BA0);
        int ds4 = ok && at.ProductID != 0x0CE6 && at.ProductID != 0x0DF2;
        if (ok) { PHIDP_PREPARSED_DATA pp; if (HidD_GetPreparsedData(h, &pp)) { HidP_GetCaps(pp, &caps); HidD_FreePreparsedData(pp); } else ok = 0; }
        CloseHandle(h);
        if (!ok || caps.UsagePage != 1 || (caps.Usage != 5 && caps.Usage != 4)) continue;
        HANDLE hr = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        HANDLE hw = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (hr == INVALID_HANDLE_VALUE || hw == INVALID_HANDLE_VALUE) {
            if (hr != INVALID_HANDLE_VALUE) CloseHandle(hr); if (hw != INVALID_HANDLE_VALUE) CloseHandle(hw);
            bp_log("Manette PS5 vue mais inaccessible"); continue; }
        PAD *p = new_pad(2); if (!p) { CloseHandle(hr); CloseHandle(hw); continue; }
        strncpy(p->path, path, sizeof p->path - 1); p->hr = hr; p->hw = hw; p->ds4 = ds4;
        p->inlen = caps.InputReportByteLength; p->outlen = caps.OutputReportByteLength; p->bt = caps.InputReportByteLength > 64;
        bp_log("Manette %s (%s) -> JOUEUR %d", ds4 ? "PS4" : "PS5", p->bt ? "Bluetooth" : "USB", p->slot);
        p->rum_dirty = 1;
        CloseHandle(CreateThread(NULL, 0, ds_reader, p, 0, NULL)); CloseHandle(CreateThread(NULL, 0, ds_writer, p, 0, NULL));
    }
    SetupDiDestroyDeviceInfoList(set);
}
static void xinput_poll(int scan) {
    if (!XGet) return;
    for (int i = 0; i < 4; i++) {
        PAD *p = NULL; for (int k = 0; k < MAXPAD; k++) if (g_pad[k].used && g_pad[k].kind == 1 && g_pad[k].xi == i) p = &g_pad[k];
        if (!p && !scan) continue;
        XSTATE st; memset(&st, 0, sizeof st);
        if (XGet(i, &st) != 0) { if (p) { bp_log("Manette Xbox joueur %d débranchée", p->slot); p->alive = 0; p->used = 0; p->slot = 0; } continue; }
        if (!p) { p = new_pad(1); if (!p) continue; p->xi = i; bp_log("Manette Xbox -> JOUEUR %d", p->slot); }
        p->buttons = st.buttons & 0xF3FF; p->lx = st.lx; p->ly = st.ly; p->lt = st.lt; p->rt = st.rt;
    }
}

/* ---------------- vibrations ---------------- */
static void rumble(int slot, uint8_t lo, uint8_t hi, DWORD ms) {
    if (!g_cfg.rumble) return;
    for (int i = 0; i < MAXPAD; i++) { PAD *p = &g_pad[i];
        if (p->used && p->alive && p->slot == slot) { p->rum_lo = lo; p->rum_hi = hi; p->rum_until = GetTickCount() + ms; p->rum_dirty = 1; } }
}
static void rumble_update(void) {
    DWORD now = GetTickCount();
    for (int i = 0; i < MAXPAD; i++) { PAD *p = &g_pad[i];
        if (!p->used || !p->alive) continue;
        if ((p->rum_lo || p->rum_hi) && (int)(now - p->rum_until) >= 0) { p->rum_lo = p->rum_hi = 0; p->rum_dirty = 1; }
        if (!p->rum_dirty) continue; p->rum_dirty = 0;
        if (p->kind == 1 && XSet) { uint16_t v[2] = { (uint16_t)(p->rum_lo * 257), (uint16_t)(p->rum_hi * 257) }; XSet(p->xi, v); }
        else if (p->kind == 2) p->ds_dirty = 1;
    }
}

/* ---------------- cœurs (lus sur l'image 640x480 du jeu, avant mise à l'échelle) ---------------- */
/* =====================================================================
 *  VIBRATIONS : réglages (force basse fréquence, force haute fréquence, durée en ms)
 *  Pour ajouter une vibration à un moment du jeu : ajouter une ligne ici, puis appeler
 *  pads_vibration(joueur, VIB_...) à l'endroit voulu (ou dans pads_frame ci-dessous).
 * ===================================================================== */
static const struct { uint8_t lo, hi; uint16_t ms; } VIBRATIONS[] = {
    [VIB_DEGAT]   = {  90, 150, 110 },   /* coup reçu (y compris le dernier cœur) : comme l'attaque au plafond (édition DX) */
    [VIB_PLAFOND] = {  90, 150, 110 },   /* attaque au plafond */
};
/* NOUVEAU : fermeture du jeu : vibrations arrêtées, lumières des manettes PS5 rendues à la
   manette (allure normale) ; PS4 : barre bleue par défaut */
void pads_arreter(void) {
    g_eteindre = 1;
    for (int i = 0; i < MAXPAD; i++) { PAD *p = &g_pad[i];
        if (!p->used || !p->alive) continue;
        p->rum_lo = p->rum_hi = 0;
        if (p->kind == 2) ds_send(p);
        else if (p->kind == 1 && XSet) { uint16_t v[2] = { 0, 0 }; XSet(p->xi, v); }
    }
}
/* NOUVEAU : petite vibration d'essai (menu OPTIONS, VIBRATION mise sur ON) */
/* CHANGEMENT (édition DX) : nettement plus forte, pour bien sentir la différence entre
   OUI et NON (les vibrations du jeu ne changent pas) */
void pads_vibration_essai(void) { for (int s = 1; s <= 2; s++) rumble(s, 0xA8, 0xD0, 200); }   /* (un peu moins forte et moins longue) */

void pads_vibration(int joueur, int type) {
    if (bp_en_ligne_actif()) {   /* en ligne : seulement les manettes de CE PC, pour SON joueur */
        if (joueur != bp_en_ligne_role()) return;
        for (int s = 1; s <= 2; s++) if (!bp_en_ligne_manette() || s == bp_en_ligne_manette())
            rumble(s, VIBRATIONS[type].lo, VIBRATIONS[type].hi, VIBRATIONS[type].ms);
        return;
    }
    rumble(joueur, VIBRATIONS[type].lo, VIBRATIONS[type].hi, VIBRATIONS[type].ms);
}

/* Surveillance de l'état de chaque joueur (octet 0x6A de l'objet joueur), à chaque image :
     1 marche, 5 coloriage, 6 attaque au plafond, 7 arrivée au sol en début de niveau,
     9 touché (perd un cœur), 10 touché, dernier cœur perdu */
/* La barre lumineuse ne s'allume que pendant une vraie partie (pas la démo ni les écrans
   de menu), dans la couleur du personnage que dirige la manette. L'objet partie (en 0x914
   de la scène) donne : options en +8 (0x1000 démo, 0x202 deux joueurs) et le personnage
   de chaque joueur en +0x18 + 0x0C × joueur. */
/* NOUVEAU (édition DX) : au choix du personnage, la barre prend déjà la couleur de celui
   que montre le curseur (bleu : héros au casque, vert : l'autre ; à 2, le joueur 2 a l'autre).
   Retour au menu : éteinte. Choix validé : la couleur reste, sans s'éteindre, jusqu'à ce que la
   partie prenne le relais (écrans intermédiaires compris) et jusqu'à la fin de la partie. */
static void lumieres_partie(void) {
    static uint8_t tenue[3];                                       /* couleurs gardées entre le choix et la partie */
    uint8_t l[3] = { 0, 0, 0 };
    uint8_t *sp = partie_scene();
    uint8_t *pa = sp ? *(uint8_t **)(sp + 0x914) : NULL;
    uint8_t *d = *(uint8_t **)0x0045E5D0, *sc = d ? *(uint8_t **)(d + 8) : NULL;
    uint32_t vt = sc ? *(uint32_t *)sc : 0;
    if (pa) {
        uint16_t opt = *(uint16_t *)(pa + 8);
        if (!(opt & 0x1000)) {
            int n = ((opt & 0x202) != 0) + 1;
            for (int j = 0; j < n; j++) l[j + 1] = pa[0x18 + 0x0C * j] ? 2 : 1;
        }
        memcpy(tenue, l, sizeof tenue);                            /* (versus : pas de coupure entre deux manches) */
    } else if (vt == 0x0042FBC0) {                                 /* choix du personnage / du monde */
        uint8_t *pc = *(uint8_t **)(sc + 0x8E0);
        int perso = sc[0x8D8] ? 1 : 0, deux = pc && (*(uint16_t *)(pc + 8) & 0x202);
        l[1] = perso ? 2 : 1;
        if (deux) l[2] = perso ? 1 : 2;
        memcpy(tenue, l, sizeof tenue);
    } else if (vt == 0x0042FEB0 || vt == 0x0042FB78) memset(tenue, 0, sizeof tenue);   /* titre, classement */
    else memcpy(l, tenue, sizeof tenue);                           /* entre deux scènes */
    {   /* menu OPTIONS, PS5 LIGHT : aperçu (ON : bleu puis vert chaque seconde ; OFF : éteinte) */
        int a = interface_apercu_lumiere();
        if (a == 1) l[1] = l[2] = (GetTickCount() / 1000) % 2 ? 2 : 1;
    }
    if (l[1] != g_lumiere[1] || l[2] != g_lumiere[2]) {
        g_lumiere[1] = l[1]; g_lumiere[2] = l[2];
        for (int i = 0; i < MAXPAD; i++) if (g_pad[i].used && g_pad[i].alive && g_pad[i].kind == 2) g_pad[i].ds_dirty = 1;
    }
}

/* NOUVEAU : n° du joueur (1 / 2) dont la manette tient START en ce moment, 0 si aucune
   (menu pause : tête du joueur qui a fait pause) */
int pads_start_tenu(void) {
    for (int i = 0; i < MAXPAD; i++) { PAD *p = &g_pad[i];
        if (p->used && p->alive && (p->buttons & B_START) && (p->slot == 1 || p->slot == 2)) return p->slot; }
    return 0;
}
/* NOUVEAU : appareil utilisé en dernier (0 clavier, 1 manette Xbox, 2 manette PS5), pour que
   les aides à l'écran nomment le bon bouton (interface.c) */
static int g_appareil;
int pads_appareil(void) { return g_appareil; }
void pads_clavier_utilise(void) { g_appareil = 0; }
static void appareil_maj(void) {
    static uint16_t avant[MAXPAD];
    for (int i = 0; i < MAXPAD; i++) {
        PAD *p = &g_pad[i];
        if (!p->used || !p->alive) { avant[i] = 0; continue; }
        uint16_t b = p->buttons;
        int bouge = p->lx > 20000 || p->lx < -20000 || p->ly > 20000 || p->ly < -20000 || p->lt > TRIG_T || p->rt > TRIG_T;
        if ((b & ~avant[i]) || bouge) g_appareil = p->kind == 2 ? 2 : 1;
        avant[i] = b;
    }
}
void pads_frame(const uint32_t *img) {
    static int prec[2] = { -1, -1 };
    appareil_maj();
    g_saisie_nom = ecrans_saisie_nom_joueur() >= 0;   /* saisie du nom au classement en cours ? */
    lumieres_partie();
    int e[2]; joueurs_etats(e);
    {   /* en partie, sauf quand la partie affiche un menu (« Continuer ? » : lecture des menus,
           classe 0x42F9C0, en 0x8D4 de la scène) : la manette y envoie alors aussi flèches et Entrée */
        void *sp = partie_scene();
        void *ent = sp ? *(void **)((uint8_t *)sp + 0x8D4) : NULL;
        g_in_game = sp && !(ent && *(uint32_t *)ent == 0x0042F9C0) && !*(int *)((uint8_t *)sp + 0x14);   /* en pause : menu */
        /* NOUVEAU : manette qui commande les menus (voir g_maitre) */
        static int pause_avant, maitre_pause = 1;
        int en_pause = sp && *(int *)((uint8_t *)sp + 0x14), ligne = bp_en_ligne_actif();
        if (en_pause && !pause_avant) maitre_pause = !ligne && pads_start_tenu() == 2 ? 2 : 1;
        pause_avant = en_pause;
        int m = 1;
        if (!ligne) {
            if (en_pause) m = maitre_pause;
            else if (g_saisie_nom) m = ecrans_saisie_nom_joueur() == 1 ? 2 : 1;
        }
        if (m == 1 && !slot_taken(1)) m = 2;                       /* plus de manette 1 : la 2 prend la main */
        g_maitre = m;
        uint8_t *pa = sp ? *(uint8_t **)((uint8_t *)sp + 0x914) : NULL;
        g_un_joueur = pa && (*(uint16_t *)(pa + 8) & 0x202) == 0;
    }
    for (int j = 0; j < 2; j++) {
        /* CHANGEMENT (édition DX) : la manette vibre dès qu'il arrive quelque chose au
           personnage, dans tous les modes : touché (9), dernier cœur (10), mais aussi attrapé,
           assommé, électrisé, coup d'un objet tombé ou de l'autre joueur (état 8), même sans
           cœur perdu (versus) */
        if (e[j] != prec[j] && prec[j] >= 0 && (e[j] == 8 || e[j] == 9 || e[j] == 10)) {
            pads_vibration(j + 1, VIB_DEGAT);
            bp_log("Dégâts joueur %d%s", j + 1, e[j] == 10 ? " (dernier cœur)" : e[j] == 8 ? " (attrapé / étourdi)" : "");
        }
        prec[j] = e[j];
    }
}


/* ---------------- boucle des manettes ---------------- */
static DWORD WINAPI pad_thread(void *a) {
    const char *xn[] = { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" };
    for (int i = 0; i < 3 && !XGet; i++) { HMODULE m = LoadLibraryA(xn[i]);
        if (m) { XGet = (PFN_XGET)GetProcAddress(m, "XInputGetState"); XSet = (PFN_XSET)GetProcAddress(m, "XInputSetState"); } }
    crc_init();
    DWORD last_scan = 0;
    for (;;) {
        DWORD now = GetTickCount(); int scan = now - last_scan >= 2000;
        if (scan) { last_scan = now; hid_scan(); reassign(); }
        xinput_poll(scan);
        uint8_t k[256]; memset(k, 0, sizeof k);
        for (int i = 0; i < MAXPAD; i++) { PAD *p = &g_pad[i];
            if (!p->used || !p->alive || !p->slot) continue;
            if (bp_en_ligne_manette() && p->slot != bp_en_ligne_manette()) continue;   /* test : chaque jeu sa manette */
            if (!g_in_game && p->slot != g_maitre) continue;           /* menus : une seule manette */
            if (g_in_game && g_un_joueur && p->slot == 2) continue;    /* partie à 1 joueur : manette 2 sans effet */
            keys_for(p, k);
            int up = (p->buttons & (B_Y | B_LB | B_RB)) != 0;
            p->prev_up = up;
            /* (CHANGEMENT : Create / Share / Back maintenu ne ramène plus au menu : QUITTER du menu de pause) */
        }
        memcpy((void *)g_padkeys, k, 256);
        rumble_update();
        Sleep(3);
    }
    return 0;
}
void pads_start(void) { CloseHandle(CreateThread(NULL, 0, pad_thread, NULL, 0, NULL)); }
