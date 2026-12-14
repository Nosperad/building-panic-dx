/* Musique : remplace les commandes MCI du jeu par un petit séquenceur MIDI.
 * Le synthétiseur Windows est ouvert une seule fois au démarrage : plus de gel de
 * plusieurs secondes au début de chaque niveau. */
#include "bp.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct { uint32_t tick; uint8_t st, d1, d2, len; uint32_t tempo; uint8_t *sysex; uint32_t sxlen; } Ev;
static Ev *g_ev; static int g_nev; static int g_div = 96;
static HMIDIOUT g_out;
static volatile int g_playing, g_quit_thread;
static volatile int g_pos;           /* index du prochain évènement */
static volatile int g_ended;         /* morceau terminé */
static HWND g_notify;
static CRITICAL_SECTION g_cs; static int g_cs_init;
static volatile int g_ouverture;          /* ouverture du synthé en cours */
static volatile int g_relancer;           /* synthé enfin prêt : renvoyer instruments et réglages des canaux */

static uint32_t rd32(const uint8_t *p) { return (p[0] << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
static uint32_t vlq(const uint8_t **p, const uint8_t *e) { uint32_t v = 0; while (*p < e) { uint8_t c = *(*p)++; v = (v << 7) | (c & 0x7F); if (!(c & 0x80)) break; } return v; }

static void free_song(void) {
    for (int i = 0; i < g_nev; i++) free(g_ev[i].sysex);
    free(g_ev); g_ev = NULL; g_nev = 0;
}
#ifdef BP_AUTONOME
extern const uint8_t *const bp_musiques[7], *const bp_musiques_fin[7];   /* musiques.S */
#endif
static int load_song(const char *path) {
    free_song();
    long n; uint8_t *d = NULL;
#ifdef BP_AUTONOME
    /* exe autonome : les musiques sont dans l'exe (musiques.S), retrouvées par le nom du fichier */
    { const char *nom = strrchr(path, '\\'); nom = nom ? nom + 1 : path;
      for (int i = 0; i < 7; i++) {
          char m[16]; snprintf(m, sizeof m, "BPBGM%02d.MID", i + 1);
          if (!_stricmp(nom, m)) { n = bp_musiques_fin[i] - bp_musiques[i]; d = malloc(n); memcpy(d, bp_musiques[i], n); break; }
      } }
#endif
    if (!d) {
        FILE *f = fopen(path, "rb"); if (!f) { bp_log("MIDI introuvable : %s", path); return 0; }
        fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
        d = malloc(n); fread(d, 1, n, f); fclose(f);
    }
    if (n < 14 || memcmp(d, "MThd", 4)) { free(d); return 0; }
    int ntr = (d[10] << 8) | d[11]; g_div = (d[12] << 8) | d[13]; if (g_div <= 0 || (g_div & 0x8000)) g_div = 96;
    int cap = 4096; g_ev = malloc(cap * sizeof(Ev));
    const uint8_t *p = d + 8 + rd32(d + 4), *end = d + n;
    for (int t = 0; t < ntr && p + 8 <= end; t++) {
        if (memcmp(p, "MTrk", 4)) break;
        uint32_t len = rd32(p + 4); const uint8_t *q = p + 8, *te = q + len; if (te > end) te = end;
        uint32_t tick = 0; uint8_t run = 0;
        while (q < te) {
            tick += vlq(&q, te); if (q >= te) break;
            uint8_t st = *q;
            if (st & 0x80) q++; else st = run;
            Ev e; memset(&e, 0, sizeof e); e.tick = tick; e.st = st;
            if (st == 0xFF) {
                uint8_t type = *q++; uint32_t l = vlq(&q, te);
                if (type == 0x51 && l == 3) { e.tempo = (q[0] << 16) | (q[1] << 8) | q[2]; e.len = 0xFF; }
                q += l; if (type == 0x2F) break;
                if (e.len != 0xFF) continue;
            } else if (st == 0xF0 || st == 0xF7) {
                uint32_t l = vlq(&q, te); e.sysex = malloc(l + 1); e.sysex[0] = 0xF0;
                memcpy(e.sysex + (st == 0xF0 ? 1 : 0), q, l); e.sxlen = l + (st == 0xF0 ? 1 : 0); q += l; e.len = 0xF0;
            } else {
                run = st; int nd = ((st & 0xF0) == 0xC0 || (st & 0xF0) == 0xD0) ? 1 : 2;
                e.d1 = q < te ? *q++ : 0; if (nd == 2) e.d2 = q < te ? *q++ : 0; e.len = nd;
            }
            if (g_nev == cap) { cap *= 2; g_ev = realloc(g_ev, cap * sizeof(Ev)); }
            g_ev[g_nev++] = e;
        }
        p = p + 8 + len;
    }
    free(d);
    /* tri stable par tick (on garde l'ordre des pistes à tick égal) */
    for (int i = 0; i < g_nev; i++) g_ev[i].d2 |= 0; /* rien */
    { /* insertion stable */
        for (int i = 1; i < g_nev; i++) { Ev k = g_ev[i]; int j = i - 1;
            while (j >= 0 && g_ev[j].tick > k.tick) { g_ev[j + 1] = g_ev[j]; j--; } g_ev[j + 1] = k; } }
    bp_log("Musique chargée : %s (%d évènements)", path, g_nev);
    return 1;
}

static void all_notes_off(void) {
    if (!g_out) return;
    for (int c = 0; c < 16; c++) { midiOutShortMsg(g_out, 0xB0 | c | (123 << 8)); midiOutShortMsg(g_out, 0xB0 | c | (64 << 8)); }
}
/* CORRECTION (signalé en jeu : musique à 1/10 inaudible, bruitages à 1/10 bien audibles) : le
   réglage multipliait à la fois la force des notes ET le volume des canaux par v/10 ; or le synthé
   applique chacun au carré : à 1/10 on tombait vers -80 dB. Maintenant seul le volume des canaux
   (CC7) est réglé, avec la même courbe en décibels que les bruitages (bp_volume_db, ressources.c) :
   le volume MIDI vaut 40 × log10(CC7 / 127) dB, donc CC7 est multiplié par 10^(dB / 4000).
   Le CC7 d'origine de chaque canal est retenu (100 par défaut) et réappliqué quand le réglage
   change pendant le morceau (menu OPTIONS). */
#include <math.h>
static uint8_t s_cc7[16] = { 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100, 100 };
static int s_vol_applique = -1;
static int cc7_echelle(int cc7) {
    int v = (int)(cc7 * pow(10.0, bp_volume_db(g_cfg.music) / 4000.0) + 0.5);
    return v < 0 ? 0 : v > 127 ? 127 : v;
}
static void volume_canaux(void) {        /* (sous g_cs) */
    s_vol_applique = g_cfg.music;
    if (!g_out) return;
    for (int c = 0; c < 16; c++) midiOutShortMsg(g_out, 0xB0 | c | (7 << 8) | (cc7_echelle(s_cc7[c]) << 16));
}
static void send_ev(const Ev *e) {
    if (!g_out) return;
    if (e->len == 0xF0) {
        MIDIHDR h; memset(&h, 0, sizeof h); h.lpData = (LPSTR)e->sysex; h.dwBufferLength = e->sxlen;
        if (midiOutPrepareHeader(g_out, &h, sizeof h) == 0) { midiOutLongMsg(g_out, &h, sizeof h);
            for (int i = 0; i < 50 && !(h.dwFlags & MHDR_DONE); i++) Sleep(1);
            midiOutUnprepareHeader(g_out, &h, sizeof h); }
        return;
    }
    if (e->len == 0xFF) return;
    {   /* NOUVEAU : volume de la musique (menu OPTIONS, 0 à 10) : volume des canaux (CC7) */
        int d2 = e->d2, t = e->st & 0xF0;
        if (t == 0x90 && d2 && g_cfg.music <= 0) return;          /* volume 0 : aucune note */
        if (t == 0xB0 && e->d1 == 7) { s_cc7[e->st & 15] = (uint8_t)d2; d2 = cc7_echelle(d2); }
        midiOutShortMsg(g_out, e->st | (e->d1 << 8) | (d2 << 16));
    }
}

static DWORD WINAPI seq_thread(void *a) {
    LARGE_INTEGER fq, t0, now; QueryPerformanceFrequency(&fq);
    timeBeginPeriod(1);
    while (!g_quit_thread) {
        if (!g_playing) { Sleep(5); continue; }
        /* (re)démarrage depuis g_pos : on recalcule le temps à partir du début */
        EnterCriticalSection(&g_cs);
        g_relancer = 0;
        uint32_t tempo = 500000; double us = 0; uint32_t lt = 0; int pos = g_pos;
        for (int i = 0; i < pos && i < g_nev; i++) { us += (double)(g_ev[i].tick - lt) * tempo / g_div; lt = g_ev[i].tick; if (g_ev[i].len == 0xFF) tempo = g_ev[i].tempo; }
        /* on rejoue l'état des canaux (programmes, contrôleurs) jusqu'à pos */
        memset(s_cc7, 100, sizeof s_cc7); volume_canaux();         /* NOUVEAU : volume (si le morceau n'en donne pas) */
        for (int i = 0; i < pos && i < g_nev; i++) { uint8_t t = g_ev[i].st & 0xF0; if (t == 0xB0 || t == 0xC0 || t == 0xE0 || g_ev[i].len == 0xF0) send_ev(&g_ev[i]); }
        LeaveCriticalSection(&g_cs);
        QueryPerformanceCounter(&t0);
        double base_us = us;
        while (g_playing && !g_quit_thread && !g_relancer) {
            EnterCriticalSection(&g_cs);
            if (g_pos >= g_nev) { LeaveCriticalSection(&g_cs); g_playing = 0; g_ended = 1; all_notes_off();
                if (g_notify) PostMessageA(g_notify, MM_MCINOTIFY, MCI_NOTIFY_SUCCESSFUL, 1);
                break; }
            if (g_cfg.music != s_vol_applique) volume_canaux();     /* NOUVEAU : réglage changé pendant le morceau */
            Ev *e = &g_ev[g_pos];
            double ev_us = us + (double)(e->tick - lt) * tempo / g_div;
            QueryPerformanceCounter(&now);
            double el = (double)(now.QuadPart - t0.QuadPart) * 1e6 / fq.QuadPart + base_us;
            if (el + 500 < ev_us) { LeaveCriticalSection(&g_cs); DWORD ms = (DWORD)((ev_us - el) / 1000); Sleep(ms > 10 ? 10 : (ms ? ms : 1)); continue; }
            us = ev_us; lt = e->tick; if (e->len == 0xFF) tempo = e->tempo;
            send_ev(e); g_pos++;
            LeaveCriticalSection(&g_cs);
        }
    }
    return 0;
}

/* Le synthé de Windows peut mettre plusieurs secondes à s'ouvrir (10 s vu sur un portable).
   CORRECTION : il est ouvert à part (prewarm), SANS bloquer le jeu : tant qu'il n'est pas prêt,
   la musique avance en silence. Avant, le jeu restait figé à l'écran titre pendant ce temps
   (et en ligne, l'autre joueur attendait). */
static void open_out(void) {
    if (g_out || g_ouverture) return;
    MMRESULT r = midiOutOpen(&g_out, MIDI_MAPPER, 0, 0, CALLBACK_NULL);
    if (r) { g_out = NULL; bp_log("Sortie MIDI indisponible (%u)", r); }
}
static DWORD WINAPI prewarm(void *a) {
    DWORD t = GetTickCount(); HMIDIOUT h = NULL;
    MMRESULT r = midiOutOpen(&h, MIDI_MAPPER, 0, 0, CALLBACK_NULL);     /* hors verrou : long */
    EnterCriticalSection(&g_cs);
    if (r) bp_log("Sortie MIDI indisponible (%u)", r);
    else if (!g_out) { g_out = h; g_relancer = 1; } else midiOutClose(h);
    g_ouverture = 0;
    LeaveCriticalSection(&g_cs);
    bp_log("Synthé MIDI ouvert en %u ms", GetTickCount() - t); return 0; }
void midi_prewarm(void) {
    if (!g_cs_init) { InitializeCriticalSection(&g_cs); g_cs_init = 1; }
    g_ouverture = 1;
    CloseHandle(CreateThread(NULL, 0, prewarm, NULL, 0, NULL));
    HANDLE fil = CreateThread(NULL, 0, seq_thread, NULL, 0, NULL);
    if (fil) CloseHandle(fil);                                    /* le fil tourne seul jusqu'à la fermeture */
}

int midi_en_cours(void) { return g_playing; }   /* NOUVEAU : un morceau est en train de jouer */
static void lower(char *d, const char *s, int n) { int i = 0; for (; s[i] && i < n - 1; i++) d[i] = (s[i] >= 'A' && s[i] <= 'Z') ? s[i] + 32 : s[i]; d[i] = 0; }
MCIERROR WINAPI my_mciSendStringA(LPCSTR cmd, LPSTR ret, UINT retlen, HWND cb) {
    char c[400]; lower(c, cmd, sizeof c);
    if (ret && retlen) ret[0] = 0;
    if (!strncmp(c, "open ", 5)) {
        const char *a = strchr(cmd, '"'), *b = a ? strchr(a + 1, '"') : NULL;
        char path[300] = { 0 }; if (a && b && b - a - 1 < 299) memcpy(path, a + 1, b - a - 1);
        g_playing = 0; Sleep(2);
        EnterCriticalSection(&g_cs); open_out(); all_notes_off(); int ok = load_song(path); g_pos = 0; g_ended = 0; LeaveCriticalSection(&g_cs);
        return ok ? 0 : MCIERR_FILE_NOT_FOUND;
    }
    if (!strncmp(c, "close", 5)) { g_playing = 0; Sleep(2); EnterCriticalSection(&g_cs); all_notes_off(); free_song(); g_pos = 0; LeaveCriticalSection(&g_cs); return 0; }
    if (!strncmp(c, "stop", 4)) { g_playing = 0; Sleep(2); EnterCriticalSection(&g_cs); all_notes_off(); LeaveCriticalSection(&g_cs); return 0; }
    if (!strncmp(c, "seek", 4)) { g_playing = 0; Sleep(2); EnterCriticalSection(&g_cs); all_notes_off(); g_pos = 0; g_ended = 0; LeaveCriticalSection(&g_cs); return 0; }
    if (!strncmp(c, "play", 4)) {
        if (strstr(c, "notify")) g_notify = cb;
        if (g_nev == 0) return MCIERR_DEVICE_NOT_READY;
        if (g_pos >= g_nev) g_pos = 0;
        g_ended = 0; g_playing = 1; return 0;
    }
    if (!strncmp(c, "status", 6)) {
        const char *m = g_playing ? "playing" : "stopped";
        if (ret && retlen > 8) strcpy(ret, m);
        return 0;
    }
    bp_log("MCI non géré : %s", cmd);
    return 0;
}
