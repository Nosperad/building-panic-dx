/* Point d'entrée du module : il se fait passer pour dinput.dll, que BPANIC.EXE charge au démarrage,
 * puis il redirige les appels du jeu vers nos remplaçants (affichage, musique, manettes). */
#include "bp.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <SDL.h>

BPConfig g_cfg = { 1, 0, 0, 0, 1, 1, 10, 10, 0 };
static char g_logpath[MAX_PATH];
static CRITICAL_SECTION g_logcs;

void bp_log(const char *fmt, ...) {
    char buf[600]; va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    EnterCriticalSection(&g_logcs);
    FILE *f = fopen(g_logpath, "a");
    if (f) { DWORD t = GetTickCount(); fprintf(f, "[%7u.%03u] %s\n", (unsigned)(t / 1000 % 10000000), (unsigned)(t % 1000), buf); fclose(f); }
    LeaveCriticalSection(&g_logcs);
}

/* ---------- vrai dinput.dll (on transmet les appels) ---------- */
static HMODULE g_real;
static FARPROC real(const char *n) {
    if (!g_real) { char p[MAX_PATH]; GetSystemDirectoryA(p, MAX_PATH); strcat(p, "\\dinput.dll"); g_real = LoadLibraryA(p); }
    return g_real ? GetProcAddress(g_real, n) : NULL;
}
typedef HRESULT (WINAPI *PFN_C)(HINSTANCE, DWORD, void **, void *);
typedef HRESULT (WINAPI *PFN_CX)(HINSTANCE, DWORD, REFIID, void **, void *);
__declspec(dllexport) HRESULT WINAPI DirectInputCreateA(HINSTANCE h, DWORD v, void **o, void *u) {
#ifdef BP_AUTONOME
    h = GetModuleHandleA(NULL);   /* DirectInput exige un vrai module chargé par Windows : l'image du jeu (0x400000) n'en est pas un */
#endif
    PFN_C f = (PFN_C)real("DirectInputCreateA"); return f ? f(h, v, o, u) : E_FAIL;
}
__declspec(dllexport) HRESULT WINAPI DirectInputCreateW(HINSTANCE h, DWORD v, void **o, void *u) { PFN_C f = (PFN_C)real("DirectInputCreateW"); return f ? f(h, v, o, u) : E_FAIL; }
__declspec(dllexport) HRESULT WINAPI DirectInputCreateEx(HINSTANCE h, DWORD v, REFIID r, void **o, void *u) { PFN_CX f = (PFN_CX)real("DirectInputCreateEx"); return f ? f(h, v, r, o, u) : E_FAIL; }

/* ---------- table d'imports du jeu ---------- */
int patch_iat(HMODULE mod, const char *dll, const char *func, int ordinal, void *repl, void **orig) {
    uint8_t *base = (uint8_t *)mod;
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return 0;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(base + dir.VirtualAddress); d->Name; d++) {
        if (_stricmp((char *)base + d->Name, dll)) continue;
        IMAGE_THUNK_DATA *names = (void *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA *addrs = (void *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, addrs++) {
            int match;
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) match = ordinal && IMAGE_ORDINAL(names->u1.Ordinal) == (DWORD)ordinal;
            else match = func && !strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, func);
            if (!match) continue;
            DWORD old; VirtualProtect(&addrs->u1.Function, sizeof(void *), PAGE_READWRITE, &old);
            if (orig) *orig = (void *)addrs->u1.Function;
            addrs->u1.Function = (DWORD_PTR)repl;
            VirtualProtect(&addrs->u1.Function, sizeof(void *), old, &old);
            return 1;
        }
    }
    return 0;
}

/* StretchDIBits vers une de nos surfaces : conversion des couleurs comme le ferait Windows */
typedef int (WINAPI *PFN_SDB)(HDC, int, int, int, int, int, int, int, int, const void *, const BITMAPINFO *, UINT, DWORD);
static PFN_SDB g_orig_sdb;
int WINAPI bp_StretchDIBits(HDC dc, int xd, int yd, int wd, int hd, int xs, int ys, int ws, int hs,
                                   const void *bits, const BITMAPINFO *bi, UINT use, DWORD rop) {
    uint8_t *dst; int dw, dh, dp; const PALETTEENTRY *pal;
    if (bi && bi->bmiHeader.biBitCount == 8 && bi->bmiHeader.biCompression == BI_RGB && wd == ws && hd == hs && rop == SRCCOPY &&
        ddraw_is_surface_dc(dc, &dst, &dw, &dh, &dp, &pal)) {
        int bw = bi->bmiHeader.biWidth, bh = bi->bmiHeader.biHeight, up = bh > 0; if (bh < 0) bh = -bh;
        /* comme GDI : chaque couleur de l'image est remplacée par la plus proche de la palette de la surface
           (voir ci-dessous pour le cas des couleurs en double) */
        uint8_t map[256]; int ncol = bi->bmiHeader.biClrUsed ? (int)bi->bmiHeader.biClrUsed : 256;
        for (int i = 0; i < 256; i++) {
            if (!pal || i >= ncol || use != DIB_RGB_COLORS) { map[i] = (uint8_t)i; continue; }
            const RGBQUAD *c = &bi->bmiColors[i];
            /* comme Windows : la PREMIÈRE couleur identique de la palette est choisie. Important pour le noir :
               il devient l'index 0, que le jeu traite comme transparent (fond des points « 50 / 100 ») */
            int best = 0, bd = 1 << 30;
            for (int j = 0; j < 256; j++) { int dr = pal[j].peRed - c->rgbRed, dg = pal[j].peGreen - c->rgbGreen, db = pal[j].peBlue - c->rgbBlue;
                int d = dr * dr + dg * dg + db * db; if (d < bd) { bd = d; best = j; if (!d) break; } }
            map[i] = (uint8_t)best;
        }
        int sp = (bw + 3) & ~3;
        for (int y = 0; y < hd; y++) {
            int dy = yd + y, sy = ys + y; if (dy < 0 || dy >= dh || sy < 0 || sy >= bh) continue;
            const uint8_t *srow = (const uint8_t *)bits + (up ? (bh - 1 - sy) : sy) * sp;
            for (int x = 0; x < wd; x++) { int dx = xd + x, sx = xs + x; if (dx < 0 || dx >= dw || sx < 0 || sx >= bw) continue; dst[dy * dp + dx] = map[srow[sx]]; }
        }
        return hd;
    }
    return g_orig_sdb(dc, xd, yd, wd, hd, xs, ys, ws, hs, bits, bi, use, rop);
}

/* ---------- emplacement des fichiers du joueur (sauvegarde, réglages) ----------
   Version finale : dans %APPDATA%\Building Panic\ ; rien n'est créé à côté de l'exe.
     Exception : si un fichier « portable.txt » est posé à côté de l'exe, tout reste à côté
     de l'exe (pour garder sa sauvegarde sur une clé USB).
     Au premier lancement, un ancien bpfdat.dat / BuildingPanic.ini posé à côté de l'exe est
     recopié (pas déplacé) dans %APPDATA%.
   Version de test : à côté de l'exe (les essais ne touchent pas aux vraies données). */
static char s_donnees[MAX_PATH];
static void dossier_exe(char *out) {
    GetModuleFileNameA(NULL, out, MAX_PATH);
    char *b = strrchr(out, '\\'); if (b) b[1] = 0; else out[0] = 0;
}
void bp_chemin_donnees(const char *nom, char *out) {
    if (strchr(nom, ':') || nom[0] == '\\') { snprintf(out, MAX_PATH, "%s", nom); return; }   /* déjà complet */
    snprintf(out, MAX_PATH, "%s%s", s_donnees, nom);
}
static void donnees_preparer(void) {
    char exe[MAX_PATH]; dossier_exe(exe);
    strcpy(s_donnees, exe);
#ifdef BP_FINAL
    char p[MAX_PATH]; snprintf(p, MAX_PATH, "%sportable.txt", exe);
    if (GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES) return;               /* mode portable */
    char app[MAX_PATH];
    if (!GetEnvironmentVariableA("APPDATA", app, MAX_PATH)) return;            /* très improbable : à côté de l'exe */
    snprintf(s_donnees, MAX_PATH, "%s\\Building Panic\\", app);
    CreateDirectoryA(s_donnees, NULL);
    static const char *const fichiers[] = { "bpfdat.dat", "BuildingPanic.ini" };
    for (int i = 0; i < 2; i++) {                                              /* reprise unique */
        char src[MAX_PATH], dst[MAX_PATH];
        snprintf(src, MAX_PATH, "%s%s", exe, fichiers[i]);
        snprintf(dst, MAX_PATH, "%s%s", s_donnees, fichiers[i]);
        if (GetFileAttributesA(dst) == INVALID_FILE_ATTRIBUTES && CopyFileA(src, dst, TRUE))
            bp_log("Repris depuis le dossier du jeu : %s", fichiers[i]);
    }
#endif
}

/* ---------- configuration ---------- */
/* NOUVEAU : enregistrement des réglages choisis dans le menu OPTIONS */
void config_enregistrer(void) {
    char p[MAX_PATH]; bp_chemin_donnees("BuildingPanic.ini", p);
    char v[12];
    #define ECRIRE(sec, cle, val) do { snprintf(v, sizeof v, "%d", val); WritePrivateProfileStringA(sec, cle, v, p); } while (0)
    ECRIRE("affichage", "vsync", g_cfg.vsync);
    ECRIRE("affichage", "lissage", g_cfg.smooth);
    ECRIRE("affichage", "echelle_entiere", g_cfg.integer_scale);
    ECRIRE("affichage", "fenetre", g_cfg.windowed);
    ECRIRE("manettes", "vibrations", g_cfg.rumble);
    ECRIRE("manettes", "lumiere", g_cfg.light);
    ECRIRE("son", "musique", g_cfg.music);
    ECRIRE("son", "bruitages", g_cfg.effects);
    ECRIRE("jeu", "langue", g_cfg.langue);
    #undef ECRIRE
    bp_log("Réglages enregistrés");
}
static void load_config(void) {
    char p[MAX_PATH]; bp_chemin_donnees("BuildingPanic.ini", p);
    g_cfg.vsync = GetPrivateProfileIntA("affichage", "vsync", 1, p);
    g_cfg.smooth = GetPrivateProfileIntA("affichage", "lissage", 0, p);
    g_cfg.integer_scale = GetPrivateProfileIntA("affichage", "echelle_entiere", 0, p);
    g_cfg.windowed = GetPrivateProfileIntA("affichage", "fenetre", 0, p);
    g_cfg.rumble = GetPrivateProfileIntA("manettes", "vibrations", 1, p);
    g_cfg.light = GetPrivateProfileIntA("manettes", "lumiere", 1, p);
    g_cfg.music = GetPrivateProfileIntA("son", "musique", 10, p);
    g_cfg.effects = GetPrivateProfileIntA("son", "bruitages", 10, p);
    g_cfg.langue = GetPrivateProfileIntA("jeu", "langue", 0, p) == 1;
    if (bp_rejeu_mode()) g_cfg.langue = 0;              /* OUTIL DE TEST : le rejeu se compare à des images en anglais */
    WritePrivateProfileStringA("jeu", "discord", NULL, p);       /* CHANGEMENT : Discord retiré du jeu : */
    WritePrivateProfileStringA("jeu", "discord_id", NULL, p);    /* ses anciennes lignes sont effacées */
    if (g_cfg.music < 0 || g_cfg.music > 10) g_cfg.music = 10;
    if (g_cfg.effects < 0 || g_cfg.effects > 10) g_cfg.effects = 10;
    if (GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) {
        FILE *f = fopen(p, "w");
        if (f) { fputs("; Building Panic - réglages (0 = non, 1 = oui)\n[affichage]\nvsync=1\nlissage=0\nechelle_entiere=0\nfenetre=0\n\n[manettes]\nvibrations=1\n", f); fclose(f); }
    }
}

#ifndef BP_FINAL
/* OUTIL DE DÉVELOPPEMENT : en cas de plantage, note l'adresse fautive et les registres */
static LONG WINAPI plantage(EXCEPTION_POINTERS *e) {
    CONTEXT *c = e->ContextRecord;
    bp_log("PLANTAGE code %08lX à %08lX  eax=%08lX ebx=%08lX ecx=%08lX edx=%08lX esi=%08lX edi=%08lX esp=%08lX ebp=%08lX",
           e->ExceptionRecord->ExceptionCode, (unsigned long)(uintptr_t)e->ExceptionRecord->ExceptionAddress,
           c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Esp, c->Ebp);
#ifdef BP_AUTONOME
    bp_log("  exe autonome chargé à %p", (void *)GetModuleHandleA(NULL));
#else
    bp_log("  module dinput.dll chargé à %p", (void *)GetModuleHandleA("dinput.dll"));
#endif
    uint32_t *pile = (uint32_t *)c->Esp;
    for (int i = 0; i < 24; i++) bp_log("  pile[%02d] = %08X", i, pile[i]);
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

/* image du jeu d'origine en mémoire (0x400000) : ressources, imports */
HMODULE g_image_jeu;

/* Démarrage commun aux deux versions : la DLL (appelée par DllMain) et l'exe autonome
   (appelée par autonome.c une fois l'image du jeu placée en mémoire). */
void bp_demarrer(HMODULE exe) {
    g_image_jeu = exe;
    InitializeCriticalSection(&g_logcs);
#ifdef BP_FINAL
    /* version finale : journal dans le dossier temporaire de Windows, rien dans le dossier du jeu */
    GetTempPathA(MAX_PATH, g_logpath);
    strcat(g_logpath, "BuildingPanic.log");
    DeleteFileA(g_logpath);
#else
    /* OUTIL DE DÉVELOPPEMENT : journal à côté du jeu, gestionnaire de plantage */
    GetModuleFileNameA(NULL, g_logpath, MAX_PATH);
    { char *b = strrchr(g_logpath, '\\'); if (b) b[1] = 0; else g_logpath[0] = 0; }
    strcat(g_logpath, "bp_module.log");
    DeleteFileA(g_logpath);
    SetUnhandledExceptionFilter(plantage);
#endif
    bp_rejeu_demarrer();                                /* outil de test : enregistrement / rejeu */
    bp_en_ligne_lire_reglages();                        /* mode en ligne (bp_en_ligne.txt) */
#ifndef BP_FINAL
    if (bp_en_ligne_role() == 2 && bp_en_ligne_manette()) {   /* OUTIL DE TEST : 2e jeu sur le même PC, son propre journal */
        char *b = strrchr(g_logpath, '\\'); if (b) strcpy(b + 1, "bp_module_invite.log"); DeleteFileA(g_logpath);
        bp_en_ligne_lire_reglages();
    }
#endif
    donnees_preparer();                                 /* emplacement de la sauvegarde et des réglages */
    bp_log("%s %s (affichage SDL2, musique, manettes)", BP_NOM, BP_VERSION);
    /* relance : attendre la fermeture de l'instance précédente (le jeu refuse 2 instances) */
    if (!(bp_en_ligne_role() == 2 && bp_en_ligne_manette()) && !interface_est_relance())   /* relance : attendue dans mainloop.c */
    for (int i = 0; i < 100; i++) { HANDLE m = OpenMutexA(SYNCHRONIZE, FALSE, "BPanic Ver1.07"); if (!m) break; CloseHandle(m); Sleep(100); }
    typedef BOOL (WINAPI *PFN_DPI)(HANDLE);
    PFN_DPI dpi = (PFN_DPI)GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDpiAwarenessContext");
    if (!dpi || !dpi((HANDLE)-4)) SetProcessDPIAware();
    load_config();
    SDL_SetMainReady();
    int a = patch_iat(exe, "DDRAW.dll", "DirectDrawCreateEx", 0, (void *)my_DirectDrawCreateEx, NULL);
    int b = patch_iat(exe, "WINMM.dll", "mciSendStringA", 0, (void *)my_mciSendStringA, NULL);
    int c = patch_iat(exe, "GDI32.dll", "StretchDIBits", 0, (void *)bp_StretchDIBits, (void **)&g_orig_sdb);
    bp_log("Redirections : affichage=%d musique=%d images=%d", a, b, c);
    game_engine_install();
    midi_prewarm();
    pads_start();
}

#ifndef BP_AUTONOME
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, void *res) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(h);
    bp_demarrer(GetModuleHandleA(NULL));
    return TRUE;
}
#endif
