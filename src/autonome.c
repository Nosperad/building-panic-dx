/* =====================================================================
 *  Exe autonome : Building Panic en un seul fichier
 * =====================================================================
 *  Le fichier BuildingPanicDX.exe contient :
 *    - tout le nouveau code (les mêmes sources que dinput.dll) ;
 *    - à la fin du fichier, une copie de BPANIC.EXE (2001), suivie d'une petite
 *      signature de 12 octets : "BPANIC01" puis la taille de la copie.
 *
 *  Au démarrage :
 *    1. on place l'image de BPANIC.EXE en mémoire à son adresse d'origine 0x400000.
 *       Cette zone est réservée d'avance dans notre propre exe (tableau RESERVE
 *       ci-dessous), pour que Windows n'y mette rien d'autre ;
 *    2. on résout ses imports (fonctions de Windows qu'il appelle) ;
 *    3. on installe les détournements (bp_demarrer, main.c), exactement comme la DLL ;
 *    4. on appelle directement le point d'entrée du jeu (notre WinMain, mainloop.c).
 *
 *  L'image d'origine ne sert plus qu'à fournir les images, les sons et les tables de
 *  données : aucune de ses instructions n'est exécutée (allocation, libération et hasard
 *  sont réécrits dans game_engine.c).
 */
#include "bp.h"
#include <stdio.h>
#include <string.h>

#define BASE_JEU     0x00400000u
#define TAILLE_JEU   0x004A6000u               /* SizeOfImage de BPANIC.EXE */
#define WINMAIN_JEU  0x004030C0u              /* point d'entrée du jeu (réécrit dans mainloop.c) */

void bp_demarrer(HMODULE exe);                                                    /* main.c */
HRESULT WINAPI DirectInputCreateA(HINSTANCE h, DWORD v, void **o, void *u);       /* main.c */

/* Zone réservée : notre exe est chargé à 0x100000 (voir build_exe.sh) et ce tableau
   non initialisé (aucune place dans le fichier) recouvre 0x400000 - 0x8A6000. */
extern uint8_t RESERVE[0x00900000];       /* reserve.S */

static void echec(const char *texte) {
    wchar_t t[400];                                    /* les sources sont en UTF-8 */
    MultiByteToWideChar(CP_UTF8, 0, texte, -1, t, 400);
    MessageBoxW(NULL, t, L"Building Panic DX", MB_OK | MB_ICONERROR);
    ExitProcess(1);
}

/* Le jeu demande sa propre « instance » (GetModuleHandleA(NULL)) pour trouver ses
   ressources et son icône : on lui donne l'image placée à 0x400000. */
static HMODULE WINAPI module_du_jeu(LPCSTR nom) {
    return nom ? GetModuleHandleA(nom) : (HMODULE)BASE_JEU;
}

/* lit la copie de BPANIC.EXE collée à la fin de notre fichier */
static uint8_t *lire_copie(DWORD *taille) {
    char chemin[MAX_PATH];
    GetModuleFileNameA(NULL, chemin, MAX_PATH);
    HANDLE f = CreateFileA(chemin, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return NULL;
    uint8_t *copie = NULL;
    char fin[12]; DWORD lu = 0;
    LARGE_INTEGER t; GetFileSizeEx(f, &t);
    if (t.QuadPart > 12 && SetFilePointer(f, -12, NULL, FILE_END) != INVALID_SET_FILE_POINTER &&
        ReadFile(f, fin, 12, &lu, NULL) && lu == 12 && !memcmp(fin, "BPANIC01", 8)) {
        *taille = *(DWORD *)(fin + 8);
        if (*taille < t.QuadPart - 12 && (copie = VirtualAlloc(NULL, *taille, MEM_COMMIT, PAGE_READWRITE))) {
            LARGE_INTEGER pos; pos.QuadPart = t.QuadPart - 12 - *taille;
            SetFilePointerEx(f, pos, NULL, FILE_BEGIN);
            if (!ReadFile(f, copie, *taille, &lu, NULL) || lu != *taille) { VirtualFree(copie, 0, MEM_RELEASE); copie = NULL; }
        }
    }
    CloseHandle(f);
    return copie;
}

/* place les en-têtes et les sections à leur adresse d'origine */
static void placer_image(const uint8_t *copie, DWORD taille) {
    const IMAGE_DOS_HEADER *dos = (const void *)copie;
    if (taille < 0x400 || dos->e_magic != IMAGE_DOS_SIGNATURE) echec("Copie du jeu abîmée.");
    const IMAGE_NT_HEADERS32 *nt = (const void *)(copie + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.ImageBase != BASE_JEU ||
        nt->OptionalHeader.SizeOfImage != TAILLE_JEU) echec("Copie du jeu inattendue.");
    uint8_t *base = (uint8_t *)BASE_JEU;
    DWORD ancien;
    if (!VirtualProtect(base, TAILLE_JEU, PAGE_EXECUTE_READWRITE, &ancien)) echec("Zone mémoire du jeu inaccessible.");
    memcpy(base, copie, nt->OptionalHeader.SizeOfHeaders);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        DWORD n = s->SizeOfRawData < s->Misc.VirtualSize ? s->SizeOfRawData : s->Misc.VirtualSize;
        if (!s->Misc.VirtualSize) n = s->SizeOfRawData;
        if (s->PointerToRawData + n > taille || s->VirtualAddress + n > TAILLE_JEU) echec("Copie du jeu abîmée.");
        memcpy(base + s->VirtualAddress, copie + s->PointerToRawData, n);
    }
}

/* remplit la table des imports du jeu */
static void resoudre_imports(void) {
    uint8_t *base = (uint8_t *)BASE_JEU;
    IMAGE_NT_HEADERS32 *nt = (void *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (IMAGE_IMPORT_DESCRIPTOR *d = (void *)(base + dir.VirtualAddress); d->Name; d++) {
        const char *dll = (const char *)base + d->Name;
        /* DirectInput : notre propre fonction (qui transmet au vrai dinput.dll de Windows).
           Ainsi, un ancien dinput.dll resté dans le dossier n'est jamais chargé. */
        int dinput = !_stricmp(dll, "DINPUT.dll");
        HMODULE m = dinput ? NULL : LoadLibraryA(dll);
        if (!dinput && !m) { char t[300]; snprintf(t, sizeof t, "Bibliothèque introuvable : %s", dll); echec(t); }
        IMAGE_THUNK_DATA32 *noms = (void *)(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk : d->FirstThunk));
        IMAGE_THUNK_DATA32 *adr = (void *)(base + d->FirstThunk);
        for (; noms->u1.AddressOfData; noms++, adr++) {
            FARPROC f = NULL; const char *nom = NULL;
            if (IMAGE_SNAP_BY_ORDINAL32(noms->u1.Ordinal)) {
                if (m) f = GetProcAddress(m, (LPCSTR)(uintptr_t)IMAGE_ORDINAL32(noms->u1.Ordinal));
            } else {
                nom = (const char *)((IMAGE_IMPORT_BY_NAME *)(base + noms->u1.AddressOfData))->Name;
                if (dinput) f = !strcmp(nom, "DirectInputCreateA") ? (FARPROC)DirectInputCreateA : NULL;
                else if (!_stricmp(dll, "KERNEL32.dll") && !strcmp(nom, "GetModuleHandleA")) f = (FARPROC)module_du_jeu;
                else f = GetProcAddress(m, nom);
            }
            if (!f) { char t[300]; snprintf(t, sizeof t, "Fonction introuvable : %s / %s", dll, nom ? nom : "(numéro)"); echec(t); }
            adr->u1.Function = (DWORD)(uintptr_t)f;
        }
    }
}

static DWORD WINAPI fermeture_forcee(void *code) {
    Sleep(4000);
    bp_log("Fermeture bloquée : fin forcée du jeu");
    TerminateProcess(GetCurrentProcess(), (UINT)(intptr_t)code);
    return 0;
}
/* appelée dès que la fenêtre est détruite : le jeu se termine au plus tard 4 secondes après */
void bp_garde_fou_fermeture(void) {
    static int lance; if (lance++) return;
    CloseHandle(CreateThread(NULL, 0, fermeture_forcee, (void *)0, 0, NULL));
}
int WINAPI WinMain(HINSTANCE inst, HINSTANCE prec, LPSTR ligne, int affichage) {
    if ((uintptr_t)RESERVE > BASE_JEU || (uintptr_t)RESERVE + sizeof RESERVE < BASE_JEU + TAILLE_JEU)
    {
        char t[200];
        snprintf(t, sizeof t, "Zone mémoire du jeu mal placée : exe chargé à %p, zone à %p.",
                 (void *)GetModuleHandleA(NULL), (void *)RESERVE);
        echec(t);
    }
    DWORD taille = 0;
    uint8_t *copie = lire_copie(&taille);
    if (!copie) echec("Données du jeu introuvables à la fin du fichier.");
    placer_image(copie, taille);
    VirtualFree(copie, 0, MEM_RELEASE);
    resoudre_imports();
    bp_demarrer((HMODULE)BASE_JEU);
    /* OUTIL DE DÉVELOPPEMENT : la bibliothèque C de 2001 ne doit plus jamais tourner.
       Ses dernières pages de code deviennent non exécutables : un appel oublié se
       verrait aussitôt dans le journal (PLANTAGE). */
#ifndef BP_FINAL
    { DWORD ancien; VirtualProtect((void *)0x00427000, 0x0042F000 - 0x00427000, PAGE_READONLY, &ancien); }
#endif
    /* Le démarrage de la bibliothèque C de 2001 (0x426100) n'est plus utilisé : il ne préparait
       rien pour le jeu lui-même (seulement ses propres fichiers, sa mémoire et ses erreurs).
       On appelle directement le point d'entrée du jeu, avec l'instance de l'image d'origine. */
    int r = ((int (WINAPI *)(HINSTANCE, HINSTANCE, LPSTR, int))WINMAIN_JEU)((HINSTANCE)BASE_JEU, NULL, ligne, affichage);
    /* NOUVEAU : garde-fou : si la fermeture se bloque (box, manette, son...), le jeu se termine
       quand même au bout de 3 secondes, au lieu de rester invisible dans le gestionnaire des tâches */
    bp_garde_fou_fermeture();
    bp_en_ligne_arreter();
    pads_arreter();                                  /* manettes éteintes */
    bp_rejeu_arreter();
    ExitProcess((UINT)r);
    return r;
}
