/* =====================================================================
 *  Mode en ligne : 2 joueurs, chacun sur son propre PC - NOUVEAU (version 2.0)
 * =====================================================================
 *  Principe (« lockstep ») : le jeu est déterministe (mêmes touches aux mêmes images
 *  => même partie, vérifié par l'outil de rejeu). Les deux PC font donc tourner le jeu
 *  complet chacun de leur côté et s'envoient seulement leurs touches, image par image.
 *  L'image n° f n'est calculée que lorsque les touches des DEUX joueurs pour f sont
 *  connues. Les touches lues à l'image f servent à l'image f + RETARD : ce petit retard
 *  (quelques images) laisse le temps aux touches de traverser internet.
 *
 *  L'hôte est le joueur 1, l'invité le joueur 2. Chacun joue avec SES touches habituelles
 *  (sa configuration, ses touches J1 ou J2, sa manette) : on n'envoie pas des touches mais
 *  des ACTIONS (saut, lancer, haut...), que les deux jeux retraduisent ensuite en touches
 *  du joueur 1 (hôte) ou du joueur 2 (invité) selon la configuration de la partie.
 *  Hors des niveaux (menus, saisie du nom, options, logo) on envoie l'état brut des
 *  touches utiles du clavier (flèches, Entrée, lettres...), mis en commun.
 *
 *  Pour que les deux parties restent identiques (comme pour le rejeu) :
 *    - même exe des deux côtés (empreinte comparée à la connexion) ;
 *    - la connexion a lieu au lancement, avant que le jeu ne crée quoi que ce soit ;
 *    - l'hôte envoie sa sauvegarde (classement, mondes, touches) : l'invité joue dessus
 *      (copie de travail) sans toucher à la sienne ;
 *    - horloge virtuelle des tirages au hasard (bp_temps : 16 ms par image) ;
 *    - le jeu continue même quand sa fenêtre n'est pas au premier plan ;
 *    - pause et retour au titre passent par le réseau et ont lieu à la même image.
 *  Une empreinte de chaque image est échangée : si les deux écrans diffèrent, le journal
 *  le signale (« DÉSYNCHRONISATION »).
 *
 *  Lancement : touche F5 sur l'écran titre (le jeu se relance avec « /enligne »), ou un
 *  raccourci vers BuildingPanicDX.exe /enligne. Une petite fenêtre demande alors Héberger ou
 *  Rejoindre (adresse de l'hôte) ; les choix sont retenus dans en_ligne.ini (dossier des
 *  données du joueur). L'hôte ouvre automatiquement le port de sa box si elle le permet
 *  (UPnP) et affiche les adresses à donner à l'autre joueur.
 *
 *  OUTIL DE TEST : le fichier « bp_en_ligne.txt » à côté du jeu remplace la fenêtre,
 *  une commande par ligne :
 *    heberger [port]            ou   rejoindre <adresse> [port]
 *    retard <images>            (3 par défaut)
 *    manette <1|2>              (OUTIL DE TEST : deux jeux sur le même PC, une manette chacun)
 *    latence <ms>, perte <%>    (OUTIL DE TEST : imite une connexion lointaine)
 */
#include <winsock2.h>
#include <ws2tcpip.h>
#include "bp.h"
#ifndef F
#define F(type, o, off) (*(type *)((uint8_t *)(o) + (off)))   /* champ d'un objet du jeu */
#endif
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ole2.h>
#include <oleauto.h>

#define PORT_DEFAUT   45505                /* < 49152 : la Freebox refuse les ports au-dessus */
#define MAGIE         0x4C4E5042u          /* « BPNL » */
#define PROTOCOLE     1
#define NB            256                  /* mémoire circulaire des images (doit rester >> retard) */
#define MAX_PAR_ENVOI 32                   /* images répétées dans chaque envoi (pertes) */
#define DELAI_COUPURE 30000                /* ms sans nouvelles : connexion perdue (on abandonne) */
#define DELAI_RECONNEXION 3000             /* ms sans nouvelles : « connexion perdue, reconnexion... » */
#define TABLE_DIK     ((const uint16_t *)0x004578F8)
#define TOUCHES_DEFAUT ((const uint16_t *)0x004578D4)
#define DIK_F2        0x3C

/* une image d'entrées d'un joueur */
typedef struct {
    uint64_t brut;      /* touches utiles du clavier (liste s_liste), pour les menus */
    uint8_t  actions;   /* 0 saut, 1 lancer, 2 plafond, 3 coloriage, 4 haut, 5 bas, 6 gauche, 7 droite */
    uint8_t  ctrl;      /* 1 pause, 2 retour à l'écran titre, 4 fenêtre du jeu quittée (absent) */
    uint16_t libre;
} ENTREE;

/* ---------------- état ---------------- */
static int s_role;                         /* 0 hors ligne, 1 hôte (J1), 2 invité (J2) */
static DWORD s_message_attente;            /* dernier affichage de « WAITING FOR PLAYER » */
static int s_volontaire;                   /* LEAVE ONLINE choisi : le départ de l'autre est normal */
static int s_actif;                        /* connexion établie, partie synchronisée */
static int s_fini;                         /* l'autre est parti ou la connexion est perdue */
static char s_adresse[128];
static int s_port = PORT_DEFAUT, s_retard = 3, s_retard_choisi, s_manette, s_latence, s_perte;
static SOCKET s_sock = INVALID_SOCKET;
static struct sockaddr_in s_pair;
static uint32_t s_image;                   /* image en cours (la prochaine à calculer) */
static ENTREE s_loc[NB], s_dist[NB];
static uint32_t s_dist_num[NB];            /* n° d'image de chaque case reçue (+1 ; 0 = vide) */
static uint32_t s_loc_fin;                 /* images locales connues : 0 .. s_loc_fin-1 */
static uint32_t s_dist_fin;                /* images distantes connues sans trou : 0 .. s_dist_fin-1 */
static uint32_t s_pair_recu;               /* l'autre a reçu nos images 0 .. s_pair_recu-1 */
static uint32_t s_empreinte[NB];
static uint32_t s_empr_dist_num = 0xFFFFFFFF, s_empr_dist;   /* dernière empreinte de l'autre */
static uint32_t s_desync = 0xFFFFFFFF;
static DWORD s_dernier_envoi, s_dernier_recu, s_attente_depuis;
static uint16_t s_cfg_locale[16];          /* MES touches (ma sauvegarde à moi) */
static uint8_t s_touches[256];             /* touches données au jeu pour l'image en cours */
static uint32_t s_touches_image = 0xFFFFFFFF;
static volatile LONG s_demande_titre;
static uint8_t s_liste[64]; static int s_nliste;   /* touches transmises telles quelles */
static uint32_t s_empreinte_exe;
static char s_sauvegarde_invite[MAX_PATH];
static uint8_t s_classement_hote[0xF0];          /* classement 2 joueurs reçu de l'hôte (10 × 0x18) */

int bp_en_ligne_role(void) { return s_role; }
/* message « WAITING FOR PLAYER » affiché il y a moins d'une seconde : on le garde (pas de clignotement) */
static uint8_t s_absent_image;                   /* joueurs absents (bit 1 = J1, bit 2 = J2) à l'image en cours */
static DWORD s_desync_quand;
static int s_ping = -1;                          /* temps aller-retour en µs (lissé), -1 = inconnu */
/* CORRECTION : horloge précise (l'horloge de Windows avance par pas de 16 ms : ping de 0 ou 16) */
static DWORD horloge_us(void) {
    static LARGE_INTEGER f; LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (DWORD)((c.QuadPart / f.QuadPart) * 1000000 + (c.QuadPart % f.QuadPart) * 1000000 / f.QuadPart);
}
int bp_en_ligne_ping(void) { int p = s_actif && s_ping >= 0 ? (s_ping + 500) / 1000 : -1; return p == 0 ? 1 : p; }   /* en ms (1 au minimum) */
/* NOUVEAU : messages à l'écran pendant le jeu en ligne */
int bp_en_ligne_coupure(void) { return s_actif && !s_fini && (int)(GetTickCount() - s_dernier_recu) > DELAI_RECONNEXION; }
int bp_en_ligne_desync_visible(void) { return s_actif && s_desync_quand && GetTickCount() - s_desync_quand < 8000; }
int bp_en_ligne_absent(void) {                    /* joueurs absents, seulement quand la partie est en pause */
    void *sp = s_actif ? partie_scene() : NULL;
    return sp && *(int *)((uint8_t *)sp + 0x14) ? s_absent_image : 0;
}
int bp_en_ligne_message_attente(void) { return s_actif && s_message_attente && GetTickCount() - s_message_attente < 1500; }
int bp_en_ligne_actif(void) { return s_actif; }
int bp_en_ligne_manette(void) { return s_manette; }
uint32_t bp_en_ligne_image_num(void) { return s_image; }
const char *bp_en_ligne_sauvegarde(void) { return s_actif && s_role == 2 ? s_sauvegarde_invite : NULL; }
void bp_en_ligne_demande_titre(void) { InterlockedExchange(&s_demande_titre, 1); }


/* ---------------- réglages (bp_en_ligne.txt) ---------------- */
void bp_en_ligne_lire_reglages(void) {
#ifdef BP_FINAL
    return;                                           /* outil de test : absent de la version finale */
#endif
    if (strstr(GetCommandLineA(), "/titre")) return;    /* retour au menu : pas de reconnexion de test */
    char chemin[MAX_PATH]; GetModuleFileNameA(NULL, chemin, MAX_PATH);
    { char *b = strrchr(chemin, '\\'); if (b) b[1] = 0; else chemin[0] = 0; }
    strcat(chemin, "bp_en_ligne.txt");
    FILE *f = fopen(chemin, "rb"); if (!f) return;
    char l[200];
    while (fgets(l, sizeof l, f)) {
        char mot[32] = "", a[128] = ""; int n = 0;
        if (sscanf(l, "%31s %127s %d", mot, a, &n) < 1) continue;
        if (!strcmp(mot, "heberger")) { s_role = 1; if (atoi(a) > 0) s_port = atoi(a); }
        else if (!strcmp(mot, "rejoindre")) { s_role = 2; strncpy(s_adresse, a, sizeof s_adresse - 1); if (n > 0) s_port = n; }
        else if (!strcmp(mot, "retard") && atoi(a) >= 1 && atoi(a) <= 30) { s_retard = atoi(a); s_retard_choisi = 1; }
#ifndef BP_FINAL
        else if (!strcmp(mot, "manette")) s_manette = atoi(a);
        else if (!strcmp(mot, "latence")) s_latence = atoi(a);
        else if (!strcmp(mot, "perte")) s_perte = atoi(a);
#endif
    }
    fclose(f);
    if (s_role) bp_log("EN LIGNE : %s %s port %d, retard %d images%s", s_role == 1 ? "hôte" : "invité",
                       s_adresse, s_port, s_retard, s_manette ? " (test : une manette par jeu)" : "");
}

/* ---------------- envoi (avec latence et pertes imitées, outil de test) ---------------- */
typedef struct { DWORD quand; int n; uint8_t d[600]; } DIFFERE;
static DIFFERE s_file[128]; static int s_nfile;
static void envoyer_vraiment(const uint8_t *d, int n) {
    sendto(s_sock, (const char *)d, n, 0, (struct sockaddr *)&s_pair, sizeof s_pair);
}
static void envoyer(const uint8_t *d, int n) {
    if (s_perte && rand() % 100 < s_perte) return;
    if (!s_latence) { envoyer_vraiment(d, n); return; }
    if (s_nfile < 128 && n <= 600) { s_file[s_nfile].quand = GetTickCount() + s_latence; s_file[s_nfile].n = n; memcpy(s_file[s_nfile].d, d, n); s_nfile++; }
}
static void vider_file(void) {
    DWORD t = GetTickCount(); int k = 0;
    for (int i = 0; i < s_nfile; i++) {
        if ((int)(t - s_file[i].quand) >= 0) envoyer_vraiment(s_file[i].d, s_file[i].n);
        else s_file[k++] = s_file[i];
    }
    s_nfile = k;
}

/* en-tête commun : magie (4), type (1) */
static int entete(uint8_t *d, char type) { memcpy(d, &(uint32_t){ MAGIE }, 4); d[4] = (uint8_t)type; return 5; }

/* ---------------- empreinte de l'exe (les deux jeux doivent être identiques) ---------------- */
static uint32_t empreinte_exe(void) {
    char nom[MAX_PATH]; GetModuleFileNameA(NULL, nom, MAX_PATH);
    FILE *f = fopen(nom, "rb"); if (!f) return 0;
    uint32_t h = 2166136261u; uint8_t b[65536]; size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) for (size_t i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; }
    fclose(f); return h;
}

/* touches d'un fichier de sauvegarde (0x1EC dans le fichier), sinon touches par défaut */
static void lire_touches(const uint8_t *sv, int taille, uint16_t *t) {
    if (taille == 0x20C && !memcmp(sv, (const void *)0x004576E8, 4)) memcpy(t, sv + 0x1EC, 32);
    else memcpy(t, TOUCHES_DEFAUT, 32);
    for (int i = 0; i < 16; i++) if (t[i] >= 50) t[i] = TOUCHES_DEFAUT[i];
}
static int lire_fichier(const char *nom, uint8_t *buf, int max) {
    char c[MAX_PATH]; bp_chemin_donnees(nom, c);
    FILE *f = fopen(c, "rb"); if (!f) return 0;
    int n = (int)fread(buf, 1, max, f); fclose(f); return n;
}


/* NOUVEAU : à la fin d'une session en ligne, l'invité garde les records faits pendant la partie.
   « fichier » est l'image de la copie de travail (0x20C octets). Chaque entrée de son classement
   2 joueurs absente du classement reçu de l'hôte est un nouveau record : on l'insère, à sa place
   (scores décroissants), dans le classement 2 joueurs du vrai bpfdat.dat de l'invité. */
static int meme_entree(const uint8_t *a, const uint8_t *b) {
    return a[0] == b[0] && !memcmp(a + 2, b + 2, 16) && !memcmp(a + 0x14, b + 0x14, 4);
}
void bp_en_ligne_garder_records(const uint8_t *fichier) {
    if (!s_actif || s_role != 2 || memcmp(fichier, (const void *)0x004576E8, 4)) return;
    uint8_t moi[0x20C];
    if (lire_fichier("bpfdat.dat", moi, sizeof moi) != 0x20C || memcmp(moi, (const void *)0x004576E8, 4)) {
        /* pas encore de sauvegarde chez l'invité : valeurs d'usine de l'exe */
        memset(moi, 0, sizeof moi);
        memcpy(moi, (const void *)0x004576E8, 4);
        memcpy(moi + 0x04, (const void *)0x004576EC, 0xF0);
        memcpy(moi + 0xF4, (const void *)0x004577DC, 0xF0);
        memcpy(moi + 0x1E4, (const void *)0x004578CC, 2);
        memcpy(moi + 0x1E8, (const void *)0x004578D0, 4);
        memcpy(moi + 0x1EC, (const void *)0x004578D4, 32);
    }
    uint8_t *cl = moi + 0xF4; int ajouts = 0;
    uint8_t hote[0xF0]; memcpy(hote, s_classement_hote, sizeof hote);
    for (int i = 0; i < 10; i++) {
        const uint8_t *e = fichier + 0xF4 + i * 0x18;
        int deja = 0;
        for (int j = 0; j < 10 && !deja; j++) if (meme_entree(e, hote + j * 0x18)) { deja = 1; hote[j * 0x18] = 0xEE; }  /* chaque entrée de l'hôte ne compte qu'une fois */
        for (int j = 0; j < 10 && !deja; j++) if (meme_entree(e, cl + j * 0x18)) deja = 1;
        if (deja) continue;
        uint32_t sc; memcpy(&sc, e + 0x14, 4);
        int p = 0; while (p < 10) { uint32_t s2; memcpy(&s2, cl + p * 0x18 + 0x14, 4); if (sc > s2) break; p++; }
        if (p >= 10) continue;                                   /* pas assez bon pour le classement de l'invité */
        memmove(cl + (p + 1) * 0x18, cl + p * 0x18, (size_t)(9 - p) * 0x18);
        memcpy(cl + p * 0x18, e, 0x18);
        ajouts++;
    }
    if (!ajouts) return;
    char c[MAX_PATH]; bp_chemin_donnees("bpfdat.dat", c);
    FILE *f = fopen(c, "wb"); if (f) { fwrite(moi, 1, sizeof moi, f); fclose(f); }
    bp_log("EN LIGNE : %d record(s) de la session ajouté(s) au classement 2 joueurs de l'invité", ajouts);
}

/* ---------------- adresses à afficher, ouverture du port de la box (UPnP) ---------------- */
static char s_ip_locale[64], s_ip_publique[64];
static volatile int s_upnp;                /* 0 en cours, 1 port ouvert, 2 impossible */
static int s_upnp_ouvert;

/* adresse de ce PC sur le réseau de la maison : celle qu'utiliserait une sortie vers internet */
static void chercher_ip_locale(void) {
    SOCKET t = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons(53); a.sin_addr.s_addr = inet_addr("8.8.8.8");
    if (t != INVALID_SOCKET && !connect(t, (struct sockaddr *)&a, sizeof a)) {   /* rien n'est envoyé (UDP) */
        struct sockaddr_in m; int l = sizeof m;
        if (!getsockname(t, (struct sockaddr *)&m, &l)) strncpy(s_ip_locale, inet_ntoa(m.sin_addr), sizeof s_ip_locale - 1);
    }
    if (t != INVALID_SOCKET) closesocket(t);
}

/* Interfaces COM de Windows pour l'UPnP (hnetcfg.dll), déclarées ici car l'en-tête natupnp.h
   manque au compilateur. Méthodes appelées par leur rang dans la table (0-2 IUnknown,
   3-6 IDispatch, puis celles de l'interface). */
static const GUID CLSID_UPNPNAT = { 0xAE1E00AA, 0x3FD5, 0x403C, { 0x8A, 0x27, 0x2B, 0xBD, 0xC3, 0x0C, 0xD0, 0xE1 } };
static const GUID IID_IUPNPNAT  = { 0xB171C812, 0xCC76, 0x485A, { 0x94, 0xD8, 0xB6, 0xB3, 0xA2, 0x79, 0x4E, 0x99 } };
#define METHODE(o, n) ((*(void ***)(o))[n])
#define LIBERER(o) ((ULONG (WINAPI *)(void *))METHODE(o, 2))(o)
static void *s_collection;                 /* ports ouverts de la box (gardé pour refermer à la fin) */
static DWORD WINAPI ouvrir_port(void *x) {
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    void *nat = NULL, *col = NULL, *map = NULL;
    if (FAILED(CoCreateInstance(&CLSID_UPNPNAT, NULL, CLSCTX_INPROC_SERVER, &IID_IUPNPNAT, &nat)) || !nat) { s_upnp = 2; return 0; }
    /* IUPnPNAT::get_StaticPortMappingCollection (NULL si la box ne répond pas en UPnP) */
    for (int essai = 0; essai < 3 && !col; essai++) {
        ((HRESULT (WINAPI *)(void *, void **))METHODE(nat, 7))(nat, &col);
        if (!col) Sleep(1000);
    }
    if (!col) { LIBERER(nat); s_upnp = 2; bp_log("EN LIGNE : la box ne permet pas d'ouvrir le port automatiquement"); return 0; }
    BSTR udp = SysAllocString(L"UDP"), desc = SysAllocString(L"Building Panic DX en ligne");
    wchar_t ipw[64]; MultiByteToWideChar(CP_ACP, 0, s_ip_locale, -1, ipw, 64);
    BSTR client = SysAllocString(ipw);
    ((HRESULT (WINAPI *)(void *, long, BSTR))METHODE(col, 10))(col, s_port, udp);            /* Remove (ancienne) */
    HRESULT h = ((HRESULT (WINAPI *)(void *, long, BSTR, long, BSTR, VARIANT_BOOL, BSTR, void **))METHODE(col, 11))
                (col, s_port, udp, s_port, client, VARIANT_TRUE, desc, &map);               /* Add */
    if (SUCCEEDED(h) && map) {
        BSTR ext = NULL;
        ((HRESULT (WINAPI *)(void *, BSTR *))METHODE(map, 7))(map, &ext);                  /* get_ExternalIPAddress */
        if (ext) { WideCharToMultiByte(CP_ACP, 0, ext, -1, s_ip_publique, sizeof s_ip_publique, NULL, NULL); SysFreeString(ext); }
        LIBERER(map);
        s_collection = col; s_upnp_ouvert = 1; s_upnp = 1;
        bp_log("EN LIGNE : port %d ouvert sur la box (adresse internet %s)", s_port, s_ip_publique);
    } else { LIBERER(col); s_upnp = 2; bp_log("EN LIGNE : la box a refusé d'ouvrir le port (0x%08X)", (unsigned)h); }
    SysFreeString(udp); SysFreeString(desc); SysFreeString(client);
    LIBERER(nat);
    return 0;
}
static DWORD WINAPI fermer_port_fil(void *x) {
    (void)x;
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    BSTR udp = SysAllocString(L"UDP");
    ((HRESULT (WINAPI *)(void *, long, BSTR))METHODE(s_collection, 10))(s_collection, s_port, udp);
    SysFreeString(udp); LIBERER(s_collection);
    bp_log("EN LIGNE : port refermé sur la box");
    return 0;
}
/* CORRECTION : la box peut mettre longtemps à répondre (voire jamais) ; le jeu restait alors
   ouvert en arrière-plan après sa fermeture. On referme le port dans un fil à part, et on
   n'attend pas plus de 2 secondes. */
static void fermer_port(void) {
    if (!s_upnp_ouvert || !s_collection) return;
    s_upnp_ouvert = 0;
    HANDLE h = CreateThread(NULL, 0, fermer_port_fil, NULL, 0, NULL);
    if (h) { if (WaitForSingleObject(h, 2000) == WAIT_TIMEOUT) bp_log("EN LIGNE : la box ne répond pas, port laissé ouvert"); CloseHandle(h); }
    s_collection = NULL;
}

/* touche C : l'adresse à donner à l'autre joueur va dans le presse-papiers (à coller dans un message) */
static DWORD s_copie;
static void copier_adresse(void) {
    const char *a = s_ip_publique;                       /* l'adresse publique seulement (à la maison, JOIN GAME trouve la partie) */
    if (!a[0] || !OpenClipboard(NULL)) return;
    EmptyClipboard();
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, 64 * sizeof(wchar_t));
    if (g) { wchar_t *w = GlobalLock(g); MultiByteToWideChar(CP_ACP, 0, a, -1, w, 64); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); }
    CloseClipboard();
    s_copie = GetTickCount() | 1;
    bp_log("EN LIGNE : adresse copiée (%s)", a);
}

/* écran d'attente de la connexion (police du jeu, fondu d'apparition) */
static DWORD s_ecran_debut;
static void afficher_attente(void) {
    if (!s_ecran_debut) s_ecran_debut = GetTickCount();
    int lum = (int)(GetTickCount() - s_ecran_debut) * 256 / 400;
    /* CHANGEMENT (édition DX) : l'invité ne voit « CONNEXION A ... » que si la connexion
       prend plus d'une seconde (sinon il clignotait une fraction de seconde avant « CONNECTE ! ») */
    if (s_role != 1) { lum = ((int)(GetTickCount() - s_ecran_debut) - 1000) * 256 / 400; if (lum < 0) lum = 0; }
    char l_ip[64];
    if (s_role == 1) {
        if (s_upnp == 0) snprintf(l_ip, sizeof l_ip, "%s", TX("SEARCHING...", "RECHERCHE..."));
        else if (s_upnp == 1 && s_ip_publique[0]) snprintf(l_ip, sizeof l_ip, "%s", s_ip_publique);
        else snprintf(l_ip, sizeof l_ip, TX("\x05OPEN PORT %d UDP", "\x05OUVRIR LE PORT %d UDP"), s_port);   /* en rouge */
        /* l'adresse de la maison n'est plus montrée : à la maison, JOIN GAME trouve la partie tout seul */
        const char *l[] = { TX("ONLINE GAME", "PARTIE EN LIGNE"), "", TX("WAITING FOR PLAYER 2...", "EN ATTENTE DU JOUEUR 2..."), "", TX("YOUR IP ADDRESS:", "TON ADRESSE IP:"), l_ip, "",
                            !s_ip_publique[0] ? "" : s_copie && GetTickCount() - s_copie < 3000 ? TX("ADDRESS COPIED!", "ADRESSE COPIEE !") : TX("C: COPY ADDRESS", "C: COPIER ADRESSE"), TX("\x06: CANCEL", "\x06: ANNULER") };
        interface_ecran(l, 9, lum);
        {   /* box sans réponse : nouvel essai toutes les 10 secondes (l'écran se met à jour tout seul) */
            static DWORD essai;
            if (s_upnp == 2 && !s_manette && GetTickCount() - essai > 10000) {
                essai = GetTickCount(); s_upnp = 0;
                CloseHandle(CreateThread(NULL, 0, ouvrir_port, NULL, 0, NULL));
            }
        }
    } else {
        const char *l[] = { TX("ONLINE GAME", "PARTIE EN LIGNE"), "", TX("CONNECTING TO", "CONNEXION A"), s_adresse, "", TX("\x06: CANCEL", "\x06: ANNULER") };
        interface_ecran(l, 6, lum);
    }
}
/* message en police du jeu pendant quelques secondes (la fenêtre reste vivante) */
static void ecran_message(const char *l1, const char *l2, DWORD ms) {
    const char *l[] = { l1, "", l2 ? l2 : "" };
    DWORD t0 = GetTickCount();
    while (GetTickCount() - t0 < ms) {
        DWORD e = GetTickCount() - t0;
        int lum = e < 300 ? (int)e * 256 / 300 : e > ms - 300 ? (int)(ms - e) * 256 / 300 : 256;
        interface_ecran(l, 3, lum);
        MSG m; while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { if (m.message == WM_KEYDOWN || m.message == WM_CHAR) continue; TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(15);
    }
}

/* relance du jeu (le nouveau démarre, celui-ci se ferme) */
void bp_relancer_sans_fermer(const char *arguments) {
    char exe[MAX_PATH], dir[MAX_PATH]; GetModuleFileNameA(NULL, exe, MAX_PATH); strcpy(dir, exe);
    char *b = strrchr(dir, '\\'); if (b) *b = 0;
    STARTUPINFOA si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    char cmd[MAX_PATH + 200]; snprintf(cmd, sizeof cmd, "\"%s\" %s", exe, arguments ? arguments : "");
    if (CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    bp_log("Relance du jeu %s", arguments ? arguments : "");
}
void bp_relancer(const char *arguments) {
    char exe[MAX_PATH], dir[MAX_PATH]; GetModuleFileNameA(NULL, exe, MAX_PATH); strcpy(dir, exe);
    char *b = strrchr(dir, '\\'); if (b) *b = 0;
    STARTUPINFOA si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
    char cmd[MAX_PATH + 64]; snprintf(cmd, sizeof cmd, "\"%s\" %s", exe, arguments ? arguments : "");
    if (CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    bp_log("Relance du jeu %s", arguments ? arguments : "");
    PostMessageA(*(HWND *)0x0045E5CC, WM_CLOSE, 0, 0);
}

/* Avant la fenêtre du jeu : relance depuis le menu ONLINE (« /enligne heberger » ou
   « /enligne rejoindre <adresse> »). bp_en_ligne.txt (outil de test) passe avant. */
void bp_en_ligne_choisir(void) {
    if (s_role) return;
    const char *cl = GetCommandLineA(), *p = strstr(cl, "/enligne ");
    if (!p) return;
    p += 9;
    if (!strncmp(p, "heberger", 8)) s_role = 1;
    else if (!strncmp(p, "rejoindre ", 10)) {
        s_role = 2; p += 10;
        int n = 0; while (*p && *p != ' ' && *p != '"' && n < (int)sizeof s_adresse - 1) s_adresse[n++] = *p++;
        s_adresse[n] = 0;
        char *dp = strrchr(s_adresse, ':');                       /* « adresse:port » accepté */
        if (dp && atoi(dp + 1) > 0) { s_port = atoi(dp + 1); *dp = 0; }
    }
    if (s_role) bp_log("EN LIGNE : %s %s", s_role == 1 ? "héberger" : "rejoindre", s_adresse);
}

/* ---------------- NOUVEAU : découverte sur le réseau de la maison ----------------
   L'hôte qui attend s'annonce chaque seconde (diffusion UDP sur le port de jeu + 1) ; l'écran
   JOIN GAME écoute ce port : si une annonce arrive, l'adresse de l'hôte est remplie toute seule. */
#define PORT_ANNONCE (PORT_DEFAUT + 1)
static SOCKET s_annonce = INVALID_SOCKET, s_ecoute = INVALID_SOCKET;
static void annoncer_local(void) {
    static DWORD dernier;
    if (GetTickCount() - dernier < 500) return;                  /* deux fois par seconde (le Wi-Fi perd des annonces) */
    dernier = GetTickCount();
    if (s_annonce == INVALID_SOCKET) {
        s_annonce = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s_annonce == INVALID_SOCKET) return;
        BOOL oui = TRUE; setsockopt(s_annonce, SOL_SOCKET, SO_BROADCAST, (const char *)&oui, sizeof oui);
    }
    uint8_t d[8]; int k = entete(d, 'D'); uint16_t p = (uint16_t)s_port; memcpy(d + k, &p, 2); k += 2;
    struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons(PORT_ANNONCE);
    a.sin_addr.s_addr = INADDR_BROADCAST;
    sendto(s_annonce, (const char *)d, k, 0, (struct sockaddr *)&a, sizeof a);
    unsigned long ip = inet_addr(s_ip_locale);                 /* aussi vers x.y.z.255 (VPN, plusieurs cartes réseau) */
    if (s_ip_locale[0] && ip != INADDR_NONE) {
        a.sin_addr.s_addr = ip | htonl(0xFF);
        sendto(s_annonce, (const char *)d, k, 0, (struct sockaddr *)&a, sizeof a);
    }
}
static DWORD s_local_vu; static char s_local_adr[48];
static int ecouter_local(void) {                         /* ouvre l'écoute (une fois) ; lit les annonces reçues */
    if (s_ecoute == INVALID_SOCKET) {
        static int essai; if (essai) return 0; essai = 1;       /* un seul essai par lancement */
        WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) return 0;
        s_ecoute = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (s_ecoute == INVALID_SOCKET) return 0;
        BOOL oui = TRUE; setsockopt(s_ecoute, SOL_SOCKET, SO_REUSEADDR, (const char *)&oui, sizeof oui);
        struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons(PORT_ANNONCE); a.sin_addr.s_addr = INADDR_ANY;
        u_long nb = 1; ioctlsocket(s_ecoute, FIONBIO, &nb);
        if (bind(s_ecoute, (struct sockaddr *)&a, sizeof a)) { closesocket(s_ecoute); s_ecoute = INVALID_SOCKET; return 0; }
        BOOL b = TRUE; setsockopt(s_ecoute, SOL_SOCKET, SO_BROADCAST, (const char *)&b, sizeof b);
        chercher_ip_locale();
    }
    {   /* NOUVEAU : on demande aussi « qui héberge ? » deux fois par seconde : l'hôte répond
           directement à ce PC (une réponse directe se perd beaucoup moins en Wi-Fi qu'une diffusion) */
        static DWORD dernier;
        if (GetTickCount() - dernier >= 500) {
            dernier = GetTickCount();
            uint8_t q[8]; int k = entete(q, 'R');
            struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons(PORT_DEFAUT);
            a.sin_addr.s_addr = INADDR_BROADCAST;
            sendto(s_ecoute, (const char *)q, k, 0, (struct sockaddr *)&a, sizeof a);
            unsigned long ip = inet_addr(s_ip_locale);
            if (s_ip_locale[0] && ip != INADDR_NONE) { a.sin_addr.s_addr = ip | htonl(0xFF); sendto(s_ecoute, (const char *)q, k, 0, (struct sockaddr *)&a, sizeof a); }
        }
    }
    uint8_t d[64]; struct sockaddr_in de; int l = sizeof de, n;
    while ((n = recvfrom(s_ecoute, (char *)d, sizeof d, 0, (struct sockaddr *)&de, &l)) > 0) {
        l = sizeof de;
        if (n < 7 || memcmp(d, &(uint32_t){ MAGIE }, 4) || d[4] != 'D') continue;
        uint16_t p; memcpy(&p, d + 5, 2);
        if (p == PORT_DEFAUT) snprintf(s_local_adr, sizeof s_local_adr, "%s", inet_ntoa(de.sin_addr));
        else snprintf(s_local_adr, sizeof s_local_adr, "%s:%u", inet_ntoa(de.sin_addr), p);
        if (!s_local_vu) bp_log("EN LIGNE : partie trouvée sur le réseau de la maison : %s", s_local_adr);
        s_local_vu = GetTickCount() | 1;
    }
    return 1;
}
/* l'hôte s'annonce chaque seconde : vu il y a moins de 2,5 s = il attend toujours */
int bp_en_ligne_local(char *adresse, int max) {
    ecouter_local();
    if (!s_local_vu || GetTickCount() - s_local_vu > 6000) { s_local_vu = 0; return 0; }   /* 6 s sans annonce : l'hôte est parti */
    snprintf(adresse, max, "%s", s_local_adr);
    return 1;
}
void bp_en_ligne_local_oublier(void) { ecouter_local(); s_local_vu = 0; }   /* vide les annonces en attente */

/* ---------------- connexion (au lancement, avant la création du jeu) ---------------- */
static int attendre_message(uint8_t *d, int max, struct sockaddr_in *de) {
    int l = sizeof *de;
    int n = recvfrom(s_sock, (char *)d, max, 0, (struct sockaddr *)de, &l);
    if (n < 0) return -1;                                   /* plus rien à lire */
    if (n < 5 || memcmp(d, &(uint32_t){ MAGIE }, 4)) return 0;
    return n;
}
static int pomper(void) {   /* garde la fenêtre vivante, affiche l'attente ; 0 si le joueur abandonne (Échap) */
    static DWORD dernier;
    if (GetTickCount() - dernier >= 20) { dernier = GetTickCount(); afficher_attente(); }
    if (s_role == 1) annoncer_local();
    {   /* Rond (PS5) / B (Xbox) : la manette envoie Retour arrière hors partie */
        uint8_t k[256]; pads_merge_keys(memset(k, 0, sizeof k));
        if (k[0x0E]) return 0;
    }
    MSG m;
    while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) return 0;
        if (m.message == WM_KEYDOWN && (m.wParam == VK_ESCAPE || m.wParam == VK_BACK)) return 0;   /* Échap / Retour arrière */
        if (m.message == WM_KEYDOWN && m.wParam == 'C' && s_role == 1) { copier_adresse(); continue; }
        TranslateMessage(&m); DispatchMessageA(&m);
    }
    return 1;
}

static int s_retour_titre;                 /* après un abandon : le jeu commence au menu titre */
static int abandonner(const char *pourquoi) {   /* retour au jeu hors ligne */
    if (pourquoi) ecran_message(pourquoi, TX("BACK TO MENU", "RETOUR AU MENU"), 2500);
    s_retour_titre = 1;
    if (s_sock != INVALID_SOCKET) { closesocket(s_sock); s_sock = INVALID_SOCKET; }
    fermer_port();
    pads_config_locale(NULL);
    bp_log("EN LIGNE : abandon, jeu hors ligne");
    s_role = 0;
    return 0;
}
/* Renvoie 1 si la partie en ligne peut commencer, 0 pour jouer hors ligne. */
int bp_en_ligne_connecter(void) {
    if (!s_role) return 0;
    WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) return abandonner(TX("NETWORK ERROR", "ERREUR RESEAU"));
    s_sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    u_long nb = 1; ioctlsocket(s_sock, FIONBIO, &nb);
    s_empreinte_exe = empreinte_exe();
    {   /* touches transmises telles quelles hors des niveaux : les 50 touches du jeu + Entrée, Retour arrière, F2 */
        for (int i = 0; i < 50; i++) s_liste[s_nliste++] = (uint8_t)TABLE_DIK[i];
        s_liste[s_nliste++] = 0x1C; s_liste[s_nliste++] = 0x0E; s_liste[s_nliste++] = DIK_F2;
    }
    uint8_t sv[0x20C]; int nsv = lire_fichier("bpfdat.dat", sv, sizeof sv);
    lire_touches(sv, nsv, s_cfg_locale);              /* mes touches à moi */
    pads_config_locale(s_cfg_locale);                 /* mes manettes suivent aussi mes touches */
    uint8_t d[700]; struct sockaddr_in de;
    DWORD debut = GetTickCount(), dernier = 0;

    if (s_role == 1) {                                 /* ---- hôte ---- */
        struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_port = htons((u_short)s_port);
        a.sin_addr.s_addr = s_manette ? htonl(INADDR_LOOPBACK) : INADDR_ANY;   /* test sur un seul PC : rien n'est ouvert vers l'extérieur */
        if (bind(s_sock, (struct sockaddr *)&a, sizeof a)) return abandonner(TX("PORT ALREADY IN USE", "PORT DEJA UTILISE"));
        bp_log("EN LIGNE : en attente d'un joueur sur le port %d", s_port);
        chercher_ip_locale();
        if (!s_manette) CloseHandle(CreateThread(NULL, 0, ouvrir_port, NULL, 0, NULL));   /* ouverture du port de la box */
        else s_upnp = 2;
        int accueilli = 0;
        for (;;) {
            if (!pomper()) return abandonner(NULL);
            int n = attendre_message(d, sizeof d, &de);
            if (n >= 5 && d[4] == 'R') {                  /* NOUVEAU : « qui héberge ? » : réponse directe */
                uint8_t r[8]; int k = entete(r, 'D'); uint16_t p = (uint16_t)s_port; memcpy(r + k, &p, 2); k += 2;
                sendto(s_sock, (const char *)r, k, 0, (struct sockaddr *)&de, sizeof de);
                continue;
            }
            if (n >= 13 && d[4] == 'H') {             /* bonjour : protocole (4), empreinte de l'exe (4) */
                uint32_t proto, ex; memcpy(&proto, d + 5, 4); memcpy(&ex, d + 9, 4);
                s_pair = de;
                if (proto != PROTOCOLE || ex != s_empreinte_exe) {
                    int k = entete(d, 'X'); envoyer_vraiment(d, k);
                    bp_log("EN LIGNE : refusé, version du jeu différente chez l'autre joueur");
                    continue;
                }
                /* NOUVEAU : invité sur le réseau de la maison : 2 images de retard au lieu de 3 (plus réactif) */
                if (!s_retard_choisi) {
                    uint32_t ip = ntohl(de.sin_addr.s_addr);
                    int maison = (ip >> 24) == 10 || (ip >> 16) == 0xC0A8 || (ip >> 20) == 0xAC1 || (ip >> 24) == 127;
                    s_retard = maison ? 2 : 3;
                }
                /* bienvenue : retard (4), taille de la sauvegarde (4), sauvegarde */
                int k = entete(d, 'B');
                memcpy(d + k, &s_retard, 4); k += 4;
                memcpy(d + k, &nsv, 4); k += 4;
                memcpy(d + k, sv, nsv); k += nsv;
                envoyer_vraiment(d, k);
                if (!accueilli) bp_log("EN LIGNE : joueur arrivé (%s)", inet_ntoa(de.sin_addr));
                accueilli = 1;
            } else if (accueilli && n >= 5 && (d[4] == 'P' || d[4] == 'I') && de.sin_addr.s_addr == s_pair.sin_addr.s_addr && de.sin_port == s_pair.sin_port) break;
            Sleep(2);
        }
    } else {                                           /* ---- invité ---- */
        struct addrinfo ind = { 0 }, *r = NULL; ind.ai_family = AF_INET; ind.ai_socktype = SOCK_DGRAM;
        char port[16]; sprintf(port, "%d", s_port);
        if (getaddrinfo(s_adresse, port, &ind, &r) || !r) return abandonner(TX("ADDRESS NOT FOUND", "ADRESSE INTROUVABLE"));
        memcpy(&s_pair, r->ai_addr, sizeof s_pair); freeaddrinfo(r);
        struct sockaddr_in a = { 0 }; a.sin_family = AF_INET; a.sin_addr.s_addr = s_manette ? htonl(INADDR_LOOPBACK) : INADDR_ANY;
        bind(s_sock, (struct sockaddr *)&a, sizeof a);
        for (;;) {
            if (!pomper()) return abandonner(NULL);
            if (GetTickCount() - debut > 120000) return abandonner(TX("HOST NOT RESPONDING", "L HOTE NE REPOND PAS"));
            if (GetTickCount() - dernier >= 250) {
                dernier = GetTickCount();
                int k = entete(d, 'H'); uint32_t p = PROTOCOLE;
                memcpy(d + k, &p, 4); memcpy(d + k + 4, &s_empreinte_exe, 4); envoyer_vraiment(d, k + 8);
            }
            int n = attendre_message(d, sizeof d, &de);
            if (n >= 5 && d[4] == 'X') return abandonner(TX("DIFFERENT GAME VERSION", "VERSION DU JEU DIFFERENTE"));
            if (n >= 13 && d[4] == 'B') {
                int ret, taille; memcpy(&ret, d + 5, 4); memcpy(&taille, d + 9, 4);
                if (taille < 0 || taille > 0x20C || n < 13 + taille) continue;
                s_retard = ret;
                bp_chemin_donnees("bp_en_ligne_sauvegarde.dat", s_sauvegarde_invite);
                DeleteFileA(s_sauvegarde_invite);           /* pas de sauvegarde chez l'hôte : valeurs d'usine */
                if (taille) { FILE *f = fopen(s_sauvegarde_invite, "wb"); if (f) { fwrite(d + 13, 1, taille, f); fclose(f); } }
                /* classement 2 joueurs de l'hôte au départ : ce qui n'y est pas à la fin = records de la session */
                memcpy(s_classement_hote, taille == 0x20C ? d + 13 + 0xF4 : (const uint8_t *)0x004577DC, 0xF0);
                int k = entete(d, 'P'); envoyer_vraiment(d, k);
                bp_log("EN LIGNE : connecté à l'hôte, retard %d images", s_retard);
                break;
            }
            Sleep(2);
        }
    }
    /* les RETARD premières images : aucune touche des deux côtés */
    memset(s_loc, 0, sizeof s_loc); memset(s_dist, 0, sizeof s_dist); memset(s_dist_num, 0, sizeof s_dist_num);
    s_loc_fin = s_dist_fin = (uint32_t)s_retard;
    s_pair_recu = 0;
    s_dernier_recu = GetTickCount();
    {   /* fondu au noir de l'écran d'attente */
        const char *l[] = { TX("CONNECTED!", "CONNECTE !"), "", TX("READY TO PLAY!", "PRET A JOUER !") };
        DWORD t0 = GetTickCount();                                   /* environ 2 secondes, fondus compris */
        while (GetTickCount() - t0 < 2200) {
            DWORD e = GetTickCount() - t0;
            interface_ecran(l, 3, e < 300 ? (int)e * 256 / 300 : e > 1900 ? (int)(2200 - e) * 256 / 300 : 256);
            MSG m; while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { if (m.message == WM_KEYDOWN || m.message == WM_CHAR) continue; TranslateMessage(&m); DispatchMessageA(&m); }

            Sleep(15);
        }
    }
    s_actif = 1;
    return 1;
}

/* ---------------- lecture de MES entrées pour une image ---------------- */
static int dik_de(uint16_t idx) { return idx < 50 ? TABLE_DIK[idx] : 0; }
static ENTREE echantillonner(void) {
    uint8_t k[256]; bp_clavier_local(k);
    ENTREE e = { 0 };
    for (int a = 0; a < 8; a++) {
        int d1 = dik_de(s_cfg_locale[a]), d2 = dik_de(s_cfg_locale[8 + a]);   /* mes touches J1 ou J2 */
        if ((d1 && k[d1]) || (d2 && k[d2])) e.actions |= (uint8_t)(1 << a);
    }
    for (int i = 0; i < s_nliste; i++) if (k[s_liste[i]]) e.brut |= 1ull << i;
    if (k[DIK_F2]) e.ctrl |= 1;
    if (InterlockedExchange(&s_demande_titre, 0)) e.ctrl |= 2;
    if (!*(volatile int *)0x0045E5D4) e.ctrl |= 4;                 /* NOUVEAU : ma fenêtre n'est plus active */
    return e;
}

/* ---------------- envoi / réception des entrées ---------------- */
static void envoyer_entrees(void) {
    uint8_t d[600]; int k = entete(d, 'I');
    uint32_t premier = s_pair_recu;
    if (s_loc_fin - premier > MAX_PAR_ENVOI) premier = s_loc_fin - MAX_PAR_ENVOI;
    uint8_t n = (uint8_t)(s_loc_fin - premier);
    uint32_t hnum = s_image ? s_image - 1 : 0xFFFFFFFF, h = s_image ? s_empreinte[(s_image - 1) % NB] : 0;
    memcpy(d + k, &premier, 4); k += 4; d[k++] = n;
    memcpy(d + k, &s_dist_fin, 4); k += 4;                 /* accusé de réception */
    memcpy(d + k, &hnum, 4); k += 4; memcpy(d + k, &h, 4); k += 4;
    for (uint32_t f = premier; f < s_loc_fin; f++) { memcpy(d + k, &s_loc[f % NB], sizeof(ENTREE)); k += sizeof(ENTREE); }
    envoyer(d, k);
    s_dernier_envoi = GetTickCount();
}
static void comparer_empreinte(uint32_t num, uint32_t h) {
    if (num == 0xFFFFFFFF || num >= s_image || s_image - num >= NB) { s_empr_dist_num = num; s_empr_dist = h; return; }
    if (s_empreinte[num % NB] != h && s_desync == 0xFFFFFFFF) {
        s_desync = num; s_desync_quand = GetTickCount() | 1;
        bp_log("EN LIGNE : DÉSYNCHRONISATION à l'image %u (les deux écrans diffèrent)", num);
    }
}
static void recevoir(void) {
    uint8_t d[700]; struct sockaddr_in de;
    for (;;) {
        int n = attendre_message(d, sizeof d, &de);
        if (n < 0) break;                                   /* plus rien à lire */
        if (n == 0) continue;                               /* message étranger */
        if (de.sin_addr.s_addr != s_pair.sin_addr.s_addr || de.sin_port != s_pair.sin_port) {
            /* NOUVEAU : après une coupure, la box de l'autre peut lui avoir donné un autre port :
               on accepte ses entrées depuis la nouvelle adresse (même jeu : signature vérifiée) */
            if (d[4] != 'I' || (int)(GetTickCount() - s_dernier_recu) < 2000) continue;
            bp_log("EN LIGNE : l'autre joueur revient depuis %s:%d", inet_ntoa(de.sin_addr), ntohs(de.sin_port));
            s_pair = de;
        }
        s_dernier_recu = GetTickCount();
        if (d[4] == 'Q') { if (!s_fini && !s_volontaire) { s_fini = 1; bp_log("EN LIGNE : l'autre joueur a quitté"); } continue; }
        if (d[4] == 'G' && n >= 9) { d[4] = 'g'; envoyer(d, 9); continue; }          /* NOUVEAU : ping : on renvoie tel quel */
        if (d[4] == 'g' && n >= 9) {                                                 /* réponse : temps aller-retour */
            DWORD t; memcpy(&t, d + 5, 4);
            int rtt = (int)(horloge_us() - t);                                       /* en microsecondes */
            if (rtt >= 0 && rtt < 10000000) s_ping = s_ping < 0 ? rtt : (s_ping * 3 + rtt) / 4;
            continue;
        }
        if (d[4] == 'B' && s_role == 2) { int k = entete(d, 'P'); envoyer_vraiment(d, k); continue; }   /* bienvenue répétée */
        if (d[4] == 'H' && s_role == 1) continue;
        if (d[4] != 'I' || n < 22) continue;
        uint32_t premier, recu, hnum, h; uint8_t nb = d[9];
        memcpy(&premier, d + 5, 4); memcpy(&recu, d + 10, 4); memcpy(&hnum, d + 14, 4); memcpy(&h, d + 18, 4);
        if (n < 22 + nb * (int)sizeof(ENTREE)) continue;
        if (recu > s_pair_recu && recu <= s_loc_fin) s_pair_recu = recu;
        for (int i = 0; i < nb; i++) {
            uint32_t f = premier + i;
            if (f < s_dist_fin || f >= s_dist_fin + NB / 2) continue;
            memcpy(&s_dist[f % NB], d + 22 + i * sizeof(ENTREE), sizeof(ENTREE));
            s_dist_num[f % NB] = f + 1;
        }
        while (s_dist_num[s_dist_fin % NB] == s_dist_fin + 1) s_dist_fin++;
        comparer_empreinte(hnum, h);
    }
}

/* ---------------- touches du jeu pour l'image en cours (identiques sur les deux PC) ---------------- */
static int dans_un_niveau(void) {   /* en partie, hors menu « Continuer ? » (même règle que les manettes) */
    void *sp = partie_scene();
    void *ent = sp ? *(void **)((uint8_t *)sp + 0x8D4) : NULL;
    return sp && !(ent && *(uint32_t *)ent == 0x0042F9C0);
}
static void composer(uint32_t f) {
    const ENTREE *e[2];
    e[0] = s_role == 1 ? &s_loc[f % NB] : &s_dist[f % NB];     /* joueur 1 = hôte */
    e[1] = s_role == 1 ? &s_dist[f % NB] : &s_loc[f % NB];     /* joueur 2 = invité */
    const volatile uint16_t *cfg = g_bind ? g_bind : (const volatile uint16_t *)TOUCHES_DEFAUT;
    memset(s_touches, 0, 256);
    if (dans_un_niveau()) {
        for (int j = 0; j < 2; j++) for (int a = 0; a < 8; a++)
            if (e[j]->actions & (1 << a)) { int d = dik_de(cfg[j * 8 + a]); if (d) s_touches[d] = 0x80; }
    } else {   /* menus (titre, choix du personnage, « Continuer ? ») : l'hôte seul ;
                  nom au classement : celui dont c'est le tour, chacun sur son PC */
        int qui = ecrans_saisie_nom_joueur() == 1 ? 1 : 0;
        for (int i = 0; i < s_nliste; i++) if (e[qui]->brut & (1ull << i)) s_touches[s_liste[i]] = 0x80;
    }
    if ((e[0]->ctrl | e[1]->ctrl) & 1) s_touches[DIK_F2] = 0x80;          /* pause : n'importe lequel des deux */
    /* NOUVEAU : pause automatique quand un joueur quitte la fenêtre du jeu pendant un niveau.
       Calculé une seule fois par image, à partir des entrées des deux joueurs : identique sur
       les deux PC. Seul le départ met en pause ; le retour ne reprend pas (touche pause). */
    {
        static uint32_t deja = 0xFFFFFFFF; static uint8_t avant, a_faire; static int f2;
        if (f != deja) {
            deja = f; f2 = 0;
            uint8_t abs = (uint8_t)((e[0]->ctrl & 4 ? 1 : 0) | (e[1]->ctrl & 4 ? 2 : 0));
            a_faire = (uint8_t)((a_faire | (abs & ~avant)) & abs);    /* départs pas encore traités */
            avant = abs; s_absent_image = abs;
            uint8_t *sp = a_faire && dans_un_niveau() ? partie_scene() : NULL;
            if (sp) {
                if (F(int, sp, 0x14)) a_faire = 0;                      /* déjà en pause */
                else if (F(uint16_t, sp, 0x8D0) == 1 && !((e[0]->ctrl | e[1]->ctrl) & 1)) { f2 = 1; a_faire = 0; }
            }
        }
        if (f2) s_touches[DIK_F2] = 0x80;
    }
    if (e[0]->ctrl & 2) director_demande_titre_synchro();                /* retour au titre : l'hôte seul */
    s_touches_image = f;
}

/* l'autre est parti (1) ou la connexion est perdue (2) : message, puis retour au menu hors ligne */
void bp_en_ligne_depart_volontaire(void) { s_volontaire = 1; }
static void fin_de_session(void) {
    static DWORD debut; static int relance;
    if (!debut) debut = GetTickCount();
    DWORD e = GetTickCount() - debut;
    const char *l[] = { s_fini == 2 ? TX("CONNECTION LOST", "CONNEXION PERDUE") : s_role == 1 ? TX("PLAYER 2 HAS LEFT", "LE JOUEUR 2 EST PARTI") : TX("PLAYER 1 HAS LEFT", "LE JOUEUR 1 EST PARTI"), "", TX("BACK TO MENU", "RETOUR AU MENU") };
    interface_ecran(l, 3, e < 300 ? (int)e * 256 / 300 : e > 2700 ? (int)(3000 - (e > 3000 ? 3000 : e)) * 256 / 300 : 256);
    if (e >= 3000 && !relance) { relance = 1; interface_relancer("/titre"); }
}

/* Appelée par la boucle principale avant chaque image : 1 si l'image peut être calculée. */
int bp_en_ligne_pret(void) {
    if (!s_actif) return 1;
    if (s_fini) { fin_de_session(); return 0; }
    {   /* NOUVEAU : mesure du ping (aller-retour) toutes les demi-secondes */
        static DWORD dernier;
        if (GetTickCount() - dernier >= 500) {
            dernier = GetTickCount();
            uint8_t d[9]; int k = entete(d, 'G'); DWORD t = horloge_us(); memcpy(d + k, &t, 4); envoyer(d, k + 4);
        }
    }
    recevoir();
    vider_file();
    if (s_fini) { fin_de_session(); return 0; }
    /* mes entrées pour l'image s_image + RETARD (une seule lecture par image) */
    if (s_loc_fin < s_image + (uint32_t)s_retard + 1 && s_loc_fin - s_pair_recu < NB / 2) {
        s_loc[s_loc_fin % NB] = echantillonner();
        s_loc_fin++;
        envoyer_entrees();
    } else if (GetTickCount() - s_dernier_envoi >= 15) envoyer_entrees();   /* répétition (pertes) */
    if (s_dist_fin > s_image) {
        if (s_attente_depuis) {
            DWORD duree = GetTickCount() - s_attente_depuis;
            if ((int)duree > 200) bp_log("EN LIGNE : attente de l'autre joueur %u ms (image %u)", (unsigned)duree, s_image);
        }
        s_attente_depuis = 0;
        composer(s_image);
        return 1;
    }
    if (!s_attente_depuis) s_attente_depuis = GetTickCount() | 1;
    {   /* attente visible à l'écran au-delà d'1,5 s ; le message reste ensuite au moins 1 s (pas de clignotement) */
        static DWORD dernier;
        /* CORRECTION : seulement après 2 s d'attente continue. Avant, une attente d'une image (normale
           en réseau) dans la seconde et demie suivant un message le relançait : il ne partait plus,
           et l'écran redessiné sans les textes ajoutés faisait clignoter le menu. */
        if (bp_en_ligne_coupure() && GetTickCount() - dernier > 100) {   /* seulement une vraie coupure (3 s sans nouvelles) */
            dernier = GetTickCount(); s_message_attente = GetTickCount();
            interface_attente_sur_jeu();
        }
    }
    if ((int)(GetTickCount() - s_dernier_recu) > DELAI_COUPURE) {
        s_fini = 2; bp_log("EN LIGNE : connexion perdue");
    }
    return 0;
}

/* juste après la création du directeur : en ligne, on commence directement au choix du
   personnage à deux (l'hôte choisit) ; après un retour hors ligne, au menu titre */
void bp_en_ligne_debut(void *d) {
    uint8_t *sv = F(uint8_t *, d, 0x0C);
    if (s_actif && sv) {
        F(uint16_t, sv, 8) = 0x102;                                           /* 2 joueurs */
        F(int, sv, 0x218) = (F(uint32_t, sv, 0x218) & 0x10000000) ? -1 : 10;  /* crédits (comme le menu) */
        /* CHANGEMENT : on arrive sur le menu en ligne (NOUVELLE PARTIE / CLASSEMENT / QUITTER EN LIGNE) */
        F(uint16_t, d, 0x12) = 1;                                             /* menu titre... */
        interface_titre_direct(1);                                            /* ...sans l'ouverture animée */
    } else if (s_retour_titre || strstr(GetCommandLineA(), "/titre")) {
        F(uint16_t, d, 0x12) = 1;                                             /* menu titre... */
        interface_titre_direct(1);                                            /* ...sans l'ouverture animée */
        if (strstr(GetCommandLineA(), "/display")) ecrans_menu_rouvrir(5, 0); /* retour sur OPTIONS / DISPLAY */
    }
}

/* lecture du clavier par le jeu (peut avoir lieu plusieurs fois par image) */
void bp_en_ligne_clavier(uint8_t keys[256]) {
    if (s_touches_image != s_image) composer(s_image);
    memcpy(keys, s_touches, 256);
}

/* fin de chaque image affichée : empreinte, image suivante */
void bp_en_ligne_image(const uint8_t *pix, int pitch, const PALETTEENTRY *pal) {
    if (!s_actif) return;
    uint32_t h = 2166136261u;
    for (int y = 0; y < 480; y++) { const uint8_t *s = pix + y * pitch; for (int x = 0; x < 640; x++) { h ^= s[x]; h *= 16777619u; } }
    if (pal) for (int i = 0; i < 256; i++) { h ^= pal[i].peRed | pal[i].peGreen << 8 | pal[i].peBlue << 16; h *= 16777619u; }
    s_empreinte[s_image % NB] = h;
    s_image++;
    if (s_empr_dist_num != 0xFFFFFFFF && s_empr_dist_num < s_image) { uint32_t n = s_empr_dist_num; s_empr_dist_num = 0xFFFFFFFF; comparer_empreinte(n, s_empr_dist); }
    if ((s_image % 600) == 0) bp_log("EN LIGNE : image %u, %s", s_image, s_desync == 0xFFFFFFFF ? "synchronisés" : "DÉSYNCHRONISÉS");
}

/* fin du jeu : prévenir l'autre */
void bp_en_ligne_arreter(void) {
    if (!s_actif || s_sock == INVALID_SOCKET) { fermer_port(); return; }
    uint8_t d[8]; int k = entete(d, 'Q');
    for (int i = 0; i < 5; i++) { envoyer_vraiment(d, k); Sleep(5); }
    bp_log("EN LIGNE : fin (%u images%s)", s_image, s_desync == 0xFFFFFFFF ? ", toujours synchronisés" : ", désynchronisés");
    closesocket(s_sock); s_sock = INVALID_SOCKET;
    s_actif = 0;
    fermer_port();
}
