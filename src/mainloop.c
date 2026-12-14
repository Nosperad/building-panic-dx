/* =====================================================================
 *  Démarrage, fenêtre et boucle principale - réécriture
 * =====================================================================
 *  0x4030C0 : point d'entrée du jeu (WinMain) : une seule instance, création de la fenêtre,
 *             initialisation de l'affichage et du son, création du directeur, puis boucle :
 *             tant que le jeu est au premier plan, une image par tour ; sinon on attend.
 *  0x402FB0 : création de la fenêtre.
 *  0x402CC0 : procédure de fenêtre (messages de Windows).
 */
#include "jeu.h"

#define g_instance      (*(HINSTANCE *)0x0045E5C8)
#define g_fenetre       (*(HWND *)0x0045E5CC)
#define g_directeur     (*(void **)0x0045E5D0)
#define g_actif         (*(int *)0x0045E5D4)
#define g_multimedia_ok (*(int *)0x0045E5D8)
#define g_plein_ecran   (*(int *)0x00456998)
#define g_musique_on    (*(int *)0x0045EC38)
#define NOM_JEU         "BPanic Ver1.07"   /* nom de la fenêtre et du verrou d'instance unique */

typedef void (__attribute__((thiscall)) *Detruire)(void *, int);
typedef int  (__attribute__((fastcall)) *Methode)(void *);
static const Methode construire_directeur  = (Methode)0x00407790;
static const Methode image_du_directeur    = (Methode)0x00407880;
static const Methode reprendre_directeur   = (Methode)0x004078C0;   /* redessine après une absence */
static int  (*const init_multimedia)(void) = (int (*)(void))0x00405E50;   /* affichage, son, clavier */
static void (*const liberer_multimedia)(void) = (void (*)(void))0x00406740;
static void (*const musique_finie)(void)   = (void (*)(void))0x00406E40;
static void (*const musique_reprendre)(void) = (void (*)(void))0x00406E80;
static void (*const musique_pause)(void)   = (void (*)(void))0x00406EE0;

/* 0x402CC0 : messages de Windows */
static LRESULT CALLBACK procedure_fenetre(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: case WM_MOVE: case WM_SIZE:
        return 0;
    case WM_DESTROY:                                  /* fermeture : tout libérer */
        bp_garde_fou_fermeture();                     /* NOUVEAU : fin forcée si la fermeture se bloque */
        if (g_directeur) { ((Detruire)(*(void ***)g_directeur)[0])(g_directeur, 1); g_directeur = NULL; }
        liberer_multimedia();
        PostQuitMessage(0);
        return 0;
    case WM_ACTIVATEAPP:                              /* le jeu passe au premier plan ou en arrière-plan */
        g_actif = (int)wp;
        if (!wp) { musique_pause(); return 0; }
        if (!g_directeur) return 0;
        if (!bp_en_ligne_actif()) reprendre_directeur(g_directeur);   /* en ligne, la partie n'a pas été interrompue */
        { void *scene = *(void **)((uint8_t *)g_directeur + 8);
          if (!(scene && *(int *)((uint8_t *)scene + 0x14))) musique_reprendre(); }   /* sauf si la partie est en pause */
        return 0;
    case WM_SETCURSOR:                                /* pas de curseur de souris */
        if (g_plein_ecran || !g_cfg.windowed) SetCursor(NULL);
        return 1;
    case WM_CHAR:                                     /* NOUVEAU : saisie de l'adresse (menu ONLINE) */
        interface_caractere((unsigned)wp);
        return 0;
    /* NOUVEAU : Alt seul n'ouvre plus le menu système de la fenêtre (qui figeait le jeu).
       Alt+F4 ferme toujours le jeu. */
    case WM_SYSKEYDOWN:
        if (wp == VK_MENU) { pads_clavier_utilise(); return 0; }
        break;
    case WM_SYSCOMMAND:
        if ((wp & 0xFFF0) == SC_KEYMENU) return 0;
        break;
    case WM_KEYDOWN:                                  /* CHANGEMENT : Échap ne quitte plus le jeu (menu QUITTER) ; il sert de retour */
        pads_clavier_utilise();                       /* NOUVEAU : les aides à l'écran parlent du clavier */
        return 0;
    case WM_PALETTECHANGED:
        return 0;
    case MM_MCINOTIFY:                                /* fin du morceau de musique */
        if (wp == MCI_NOTIFY_SUCCESSFUL && g_musique_on) {
            char etat[32] = "";
            my_mciSendStringA("status midi mode", etat, sizeof etat, NULL);
            if (etat[0] == 's' && etat[1] == 't') musique_finie();       /* « stopped » */
        }
        return 0;
    }
    return DefWindowProcA(h, msg, wp, lp);
}


/* 0x402FB0 : crée la fenêtre du jeu (plein écran, sans bordure ; render.c l'ajuste ensuite) */
static int creer_fenetre(HINSTANCE inst, int affichage) {
    g_instance = inst;
    WNDCLASSA wc = { 0 };
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_BYTEALIGNCLIENT;
    wc.lpfnWndProc = procedure_fenetre;
    wc.hInstance = inst;
    wc.hIcon = LoadIconA(inst, "BPANICON");
    wc.hCursor = g_cfg.windowed ? LoadCursorA(NULL, IDC_ARROW) : NULL;   /* NOUVEAU : plein écran : jamais de curseur */
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszClassName = NOM_JEU;
    if (!RegisterClassA(&wc)) return 0;
    /* relance invisible en plein écran : fenêtre « toujours devant » le temps que l'ancien jeu se
       ferme, pour que la barre des tâches ne passe jamais devant (window_setup l'enlève ensuite) */
    DWORD ex = interface_est_relance() && !g_cfg.windowed ? WS_EX_TOPMOST : 0;
    g_fenetre = CreateWindowExA(ex, NOM_JEU, BP_NOM " " BP_VERSION, WS_POPUP, 0, 0,
                                GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), NULL, NULL, inst, NULL);
    if (!g_fenetre) return 0;
    if (!g_cfg.windowed) { SetCursor(NULL); ShowCursor(FALSE); }   /* NOUVEAU : pas de curseur pendant les transitions */
    ShowWindow(g_fenetre, affichage);
    UpdateWindow(g_fenetre);
    return 1;
}

/* 0x4030C0 : point d'entrée du jeu */
static int WINAPI point_entree(HINSTANCE inst, HINSTANCE prec, LPSTR ligne, int affichage) {
    /* OUTIL DE TEST en ligne : un 2e jeu (l'invité) peut tourner sur le même PC */
    const char *verrou = bp_en_ligne_role() == 2 && bp_en_ligne_manette() ? NOM_JEU " invite" : NOM_JEU;
    int relance = interface_est_relance();
    if (!relance) {
        CreateMutexA(NULL, TRUE, verrou);
        if (GetLastError() != 0) return 1;           /* déjà lancé */
    }
    bp_en_ligne_choisir();                           /* relancé depuis le menu ONLINE : héberger ou rejoindre */
    g_plein_ecran = 1;
    if (!creer_fenetre(inst, affichage)) return 1;
    if (relance) {
        /* le nouveau jeu passe tout de suite au premier plan : la barre des tâches ne se montre
           que pour une fenêtre plein écran qui n'est pas au premier plan */
        SetForegroundWindow(g_fenetre); SetActiveWindow(g_fenetre);
        /* CORRECTION : on s'assure que notre fenêtre est vraiment peinte en noir et affichée à
           l'écran AVANT que l'ancien jeu ne se ferme (sinon on apercevait le bureau un instant) */
        {
            HDC dc = GetDC(g_fenetre); RECT r; GetClientRect(g_fenetre, &r);
            FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); ReleaseDC(g_fenetre, dc);
            MSG x; while (PeekMessageA(&x, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&x); DispatchMessageA(&x); }
            HMODULE dwm = LoadLibraryA("dwmapi.dll");
            HRESULT (WINAPI *dwm_vider)(void) = dwm ? (HRESULT (WINAPI *)(void))GetProcAddress(dwm, "DwmFlush") : NULL;
            if (dwm_vider) { dwm_vider(); dwm_vider(); }             /* deux images affichées par Windows */
            else Sleep(50);
        }
        /* NOUVEAU : relance invisible (interface.c) : notre fenêtre noire recouvre celle de
           l'ancien jeu, qui peut alors se fermer ; on attend qu'il ait libéré le verrou */
        interface_relance_prete();
        for (int i = 0; i < 300; i++) {
            HANDLE m = CreateMutexA(NULL, TRUE, verrou);
            if (GetLastError() != ERROR_ALREADY_EXISTS) break;
            CloseHandle(m);
            MSG x; while (PeekMessageA(&x, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&x); DispatchMessageA(&x); }
            Sleep(30);
        }
        SetForegroundWindow(g_fenetre);                  /* l'ancien jeu est fermé : premier plan */
    }
    g_multimedia_ok = init_multimedia();
    if (!g_multimedia_ok) return 1;
    bp_en_ligne_connecter();                         /* mode en ligne : connexion avant tout (sinon hors ligne) */
    void *d = nouveau(0x18);
    g_directeur = d ? (construire_directeur(d), d) : NULL;
    if (!g_directeur || !*(int *)((uint8_t *)g_directeur + 4)) return 1;
    bp_en_ligne_debut(g_directeur);                  /* en ligne : choix du personnage ; retour : menu titre */
    bp_log("Boucle principale démarrée");
    MSG m;
    for (;;) {
        while (!PeekMessageA(&m, NULL, 0, 0, PM_NOREMOVE)) {
            if (!g_actif && !bp_rejeu_mode() && !bp_en_ligne_actif()) WaitMessage();   /* en arrière-plan : le jeu attend (sauf rejeu, en ligne) */
            else if (!bp_en_ligne_pret()) Sleep(1);                /* en ligne : touches de l'autre pas encore arrivées */
            else if (!image_du_directeur(g_directeur)) DestroyWindow(g_fenetre);
        }
        if (!GetMessageA(&m, NULL, 0, 0)) break;
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return (int)m.wParam;
}

void mainloop_install(void (*hook)(uint32_t, void *)) {
    hook(0x004030C0, (void *)point_entree);
    hook(0x00402FB0, (void *)creer_fenetre);
    hook(0x00402CC0, (void *)procedure_fenetre);
    bp_log("Démarrage : 3 fonctions remplacées");
}
