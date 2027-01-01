/* ESP-NOW Home — strato di piattaforma di PicoC per l'ESP rete e funzioni delle automazioni.
 *
 * Lo script dell'utente definisce void automazioni(), chiamata 10 volte al secondo come in automazioni.cpp.
 * Funzioni disponibili (stessi nomi e significato di src/rete/auto_api.h; i parametri tra [] sono facoltativi):
 *   double temperatura(nome), umidita(nome), batteria(nome), pressione(nome), luce(nome), co2(nome), rumore(nome),
 *          rumore_picco(nome), aria(nome), temperatura_sonda(nome),
 *          potenza(nome), energia(nome), corrente(nome), tensione(nome)
 *   int acceso(nome[, ch]), spento(nome[, ch]), aperto(nome), chiuso(nome), movimento(nome), online(nome)
 *   int da_quanto(nome)
 *   void accendi(nome[, ch]), spegni(nome[, ch]), commuta(nome[, ch]), accendi_per(nome, secondi[, ch])
 *   void muovi(nome, pct), ferma(nome); double posizione(nome); int in_movimento(nome)   (nodo motore)
 *   int stampa_in_corso(nome); double stampa_percentuale(nome), stampa_manca(nome)   (stampante 3D)
 *   void imposta_soglia(nome, gradi); double soglia(nome)   (termostato: accendi/spegni = automatico/spento)
 *   void avviso(formato, ...)              %d %i %u %ld %f %.1f %s %c %%
 *   void annuncia(formato, ...)            annuncio sugli Echo scelti (come avviso)
 *   int ora_valida(), ora(), minuto(), giorno_settimana(), alle(h, m), tra(h1, m1, h2, m2)
 *   int dopo_alba([min]), dopo_tramonto([min]), buio([min]), giorno([min]), minuti_alba(), minuti_tramonto()
 *   int quando(cond), appena(cond), ogni(secondi), cambiato(valore)
 *   int isnan(valore)                      vero se il valore manca (sensore offline o sconosciuto)
 *   math.h, string.h, ctype.h, stdbool.h con #include
 * quando/ogni/cambiato ricordano lo stato del loro punto nello script (riga e colonna della chiamata).
 */
#ifdef __GLIBC__
#define _GNU_SOURCE
#endif
#include "picoc.h"
#include "interpreter.h"
#include "enh_bridge.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#endif

#define SCRIPT_HEAP     (192 * 1024)   /* heap + stack dell'interprete (in PSRAM) */
#define LOAD_BUDGET     200000L        /* istruzioni per caricare lo script (inizializzazioni globali) */
#define TICK_BUDGET     50000L         /* istruzioni per un giro di automazioni() */
#define MAX_EVENTS      256

extern long PicocStepBudget;           /* parse.c */

/* ============================================================
 * Piattaforma
 * ============================================================ */
static char *errBuf = NULL;            /* dove finiscono i messaggi d'errore di PicoC */
static int errCap = 0, errPos = 0;

static int errWrite(void *cookie, const char *buf, int n)
{
    (void)cookie;
    for (int k = 0; k < n; k++)
        if (errBuf && errPos < errCap - 1) errBuf[errPos++] = buf[k];
    if (errBuf) errBuf[errPos] = 0;
    return n;
}

static FILE *errFile = NULL;

#ifdef __GLIBC__
static ssize_t errWriteGlibc(void *cookie, const char *buf, size_t n) { return errWrite(cookie, buf, (int)n); }
#endif

void PlatformInit(Picoc *pc) { (void)pc; }
void PlatformCleanup(Picoc *pc) { (void)pc; }
char *PlatformGetLine(char *Buf, int MaxLen, const char *Prompt) { (void)Buf; (void)MaxLen; (void)Prompt; return NULL; }
int PlatformGetCharacter() { return -1; }
void PlatformPutc(unsigned char OutCh, union OutputStreamInfo *Stream) { (void)Stream; char c = OutCh; errWrite(NULL, &c, 1); }

char *PlatformReadFile(Picoc *pc, const char *FileName)
{
    ProgramFailNoParser(pc, "niente file: %s\n", FileName);
    return NULL;
}

void PicocPlatformScanFile(Picoc *pc, const char *FileName) { PlatformReadFile(pc, FileName); }

void PlatformExit(Picoc *pc, int RetVal)
{
    pc->PicocExitValue = RetVal;
    longjmp(pc->PicocExitBuf, 1);
}

/* ============================================================
 * Eventi: quando / ogni / cambiato (stato per punto dello script)
 * ============================================================ */
static struct { long key; char seen; char prevB; double prevF; unsigned long last; } events[MAX_EVENTS];
static int nEvents = 0;
static int dryRun = 0;                 /* controllo "a secco": i comandi non partono, gli eventi non contano */

void enh_script_reset_events(void) { nEvents = 0; memset(events, 0, sizeof(events)); }

static int eventSlot(struct ParseState *Parser)
{
    long key = ((long)Parser->Line << 12) | (Parser->CharacterPos & 0xFFF);
    for (int k = 0; k < nEvents; k++) if (events[k].key == key) return k;
    if (nEvents >= MAX_EVENTS) ProgramFail(Parser, "troppi quando()/ogni()/cambiato() (massimo %d)", MAX_EVENTS);
    events[nEvents].key = key;
    return nEvents++;
}

static void Cquando(struct ParseState *P, struct Value *R, struct Value **A, int N)
{
    int v = A[0]->Val->Integer != 0;
    int k = eventSlot(P);
    if (!events[k].seen) { events[k].seen = 1; events[k].prevB = v; R->Val->Integer = 0; return; }
    R->Val->Integer = v && !events[k].prevB;
    events[k].prevB = v;
}

static void Cogni(struct ParseState *P, struct Value *R, struct Value **A, int N)
{
    unsigned long now = enh_millis(), s = (unsigned long)A[0]->Val->Integer;
    int k = eventSlot(P);
    if (!events[k].seen) { events[k].seen = 1; events[k].last = now; R->Val->Integer = 0; return; }
    if (now - events[k].last < s * 1000UL) { R->Val->Integer = 0; return; }
    events[k].last = now;
    R->Val->Integer = 1;
}

static void Ccambiato(struct ParseState *P, struct Value *R, struct Value **A, int N)
{
    double v = A[0]->Val->FP;
    int k = eventSlot(P);
    if (!events[k].seen) { events[k].seen = 1; events[k].prevF = v; R->Val->Integer = 0; return; }
    double p = events[k].prevF;
    R->Val->Integer = (v != v) != (p != p) || (v == v && v != p);  /* v != v: NAN */
    events[k].prevF = v;
}

/* ============================================================
 * Funzioni delle automazioni
 * ============================================================ */
/* Argomenti delle funzioni con "...": quelli oltre i parametri fissi non sono in A[] ma restano sullo stack
 * dell'interprete uno dopo l'altro (come li legge la printf di PicoC); senza parametri fissi il primo sta subito
 * dopo l'array (vuoto) dei parametri. fixed = numero di parametri fissi del prototipo. */
static struct Value *argAt(struct Value **A, int fixed, int i)
{
    if (i < fixed) return A[i];
    struct Value *v = fixed ? A[fixed - 1] : (struct Value *)A;
    int k = fixed ? fixed - 1 : 0;
    for (; k < i; k++) v = (struct Value *)((char *)v + MEM_ALIGN(sizeof(struct Value) + TypeStackSizeValue(v)));
    return v;
}

static int argInt(struct Value *v) { return v->Typ->Base == TypeFP ? (int)v->Val->FP : v->Val->Integer; }

#define NOME(i) ((const char *)A[i]->Val->Pointer)
/* parametro facoltativo intero numero i di una funzione con `fixed` parametri fissi */
#define OPT(fixed, i, def) (N > (i) ? argInt(argAt(A, (fixed), (i))) : (def))

static void Ctemperatura(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_temperatura(NOME(0)); }
static void Cumidita(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_umidita(NOME(0)); }
static void Cbatteria(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_batteria(NOME(0)); }
static void Cpressione(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_pressione(NOME(0)); }
static void Cluce(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_luce(NOME(0)); }
static void Cco2(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_co2(NOME(0)); }
static void Crumore(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_rumore(NOME(0)); }
static void Crumore_picco(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_rumore_picco(NOME(0)); }
static void Caria(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_aria(NOME(0)); }
static void Cpotenza(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_potenza(NOME(0)); }
static void Cenergia(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_energia(NOME(0)); }
static void Ccorrente(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_corrente(NOME(0)); }
static void Ctensione(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_tensione(NOME(0)); }
static void Ctemperatura_sonda(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_temperatura_sonda(NOME(0)); }
static void Cacceso(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_acceso(NOME(0), OPT(1, 1, 0)); }
static void Cspento(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_spento(NOME(0), OPT(1, 1, 0)); }
static void Caperto(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_aperto(NOME(0)); }
static void Cchiuso(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_chiuso(NOME(0)); }
static void Cmovimento(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_movimento(NOME(0)); }
static void Conline(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_online(NOME(0)); }
static void Cda_quanto(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = (int)enh_da_quanto(NOME(0)); }
static void Caccendi(struct ParseState *P, struct Value *R, struct Value **A, int N) { if (!dryRun) enh_accendi(NOME(0), OPT(1, 1, 0)); }
static void Cmuovi(struct ParseState *P, struct Value *R, struct Value **A, int N) { if (!dryRun) enh_muovi(NOME(0), A[1]->Val->Integer); }
static void Cferma(struct ParseState *P, struct Value *R, struct Value **A, int N) { if (!dryRun) enh_ferma(NOME(0)); }
static void Cposizione(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_posizione(NOME(0)); }
static void Cin_movimento(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_in_movimento(NOME(0)); }
static void Cstampa_in_corso(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_stampa_in_corso(NOME(0)); }
static void Cstampa_percentuale(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_stampa_percentuale(NOME(0)); }
static void Cstampa_manca(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_stampa_manca(NOME(0)); }
static void Cimposta_soglia(struct ParseState *P, struct Value *R, struct Value **A, int N) { if (!dryRun) enh_imposta_soglia(NOME(0), A[1]->Val->FP); }
static void Csoglia(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->FP = enh_soglia(NOME(0)); }
static void Cspegni(struct ParseState *P, struct Value *R, struct Value **A, int N) { if (!dryRun) enh_spegni(NOME(0), OPT(1, 1, 0)); }
static void Ccommuta(struct ParseState *P, struct Value *R, struct Value **A, int N) { if (!dryRun) enh_commuta(NOME(0), OPT(1, 1, 0)); }
static void Caccendi_per(struct ParseState *P, struct Value *R, struct Value **A, int N)
{
    if (!dryRun) enh_accendi_per(NOME(0), (unsigned long)A[1]->Val->Integer, OPT(2, 2, 0));
}

/* avviso("formato", ...) e annuncia("formato", ...): %d %i %u %ld %x %f %.Nf %e %g %s %c %% */
static void formatta(struct ParseState *P, struct Value **A, int N, const char *fn, char *out, int dim)
{
    char spec[16];
    const char *f = NOME(0);
    int o = 0, arg = 1;
    while (*f && o < dim - 1) {
        if (*f != '%') { out[o++] = *f++; continue; }
        if (f[1] == '%') { out[o++] = '%'; f += 2; continue; }
        int s = 0;
        spec[s++] = *f++;
        while (*f && strchr("0123456789.-+ #l", *f) && s < (int)sizeof(spec) - 2) spec[s++] = *f++;
        char conv = *f ? *f++ : 0;
        spec[s] = 0;
        if (!conv) break;
        if (arg >= N) ProgramFail(P, "%s(): manca il valore per %%%c", fn, conv);
        struct Value *v = argAt(A, 1, arg++);
        char tmp[64];
        int base = v->Typ->Base;
        if (conv == 's') {
            snprintf(spec + s, sizeof(spec) - s, "s");
            snprintf(tmp, sizeof(tmp), spec, (base == TypePointer || base == TypeArray) ? (const char *)v->Val->Pointer : "?");
        } else if (strchr("fFeEgG", conv)) {
            double d = base == TypeFP ? v->Val->FP : (double)v->Val->Integer;
            spec[s] = conv; spec[s + 1] = 0;
            snprintf(tmp, sizeof(tmp), spec, d);
        } else {
            long l = base == TypeFP ? (long)v->Val->FP : (base == TypeLong || base == TypeUnsignedLong) ? v->Val->LongInteger : v->Val->Integer;
            char *lp = strchr(spec, 'l');
            if (lp) *lp = 0;  /* sempre come long qui sotto */
            size_t sl = strlen(spec);
            spec[sl] = 'l'; spec[sl + 1] = conv == 'i' ? 'd' : conv; spec[sl + 2] = 0;
            snprintf(tmp, sizeof(tmp), spec, l);
        }
        for (char *t = tmp; *t && o < dim - 1; t++) out[o++] = *t;
    }
    out[o] = 0;
}
static void Cavviso(struct ParseState *P, struct Value *R, struct Value **A, int N)
{
    char out[160];
    formatta(P, A, N, "avviso", out, sizeof(out));
    if (!dryRun) enh_avviso(out);
}
static void Cannuncia(struct ParseState *P, struct Value *R, struct Value **A, int N)
{
    char out[160];
    formatta(P, A, N, "annuncia", out, sizeof(out));
    if (!dryRun) enh_annuncia(out);
}

static void Cisnan(struct ParseState *P, struct Value *R, struct Value **A, int N) { double v = A[0]->Val->FP; R->Val->Integer = v != v; }

static void Cora_valida(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_ora_valida(); }
static void Cora(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_ora(); }
static void Cminuto(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_minuto(); }
static void Cgiorno_settimana(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_giorno_settimana(); }
static void Calle(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_alle(A[0]->Val->Integer, A[1]->Val->Integer); }
static void Ctra(struct ParseState *P, struct Value *R, struct Value **A, int N)
{
    R->Val->Integer = enh_tra(A[0]->Val->Integer, A[1]->Val->Integer, A[2]->Val->Integer, A[3]->Val->Integer);
}
static void Cdopo_alba(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_dopo_alba(OPT(0, 0, 0)); }
static void Cdopo_tramonto(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_dopo_tramonto(OPT(0, 0, 0)); }
static void Cbuio(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_buio(OPT(0, 0, 0)); }
static void Cgiorno(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_giorno(OPT(0, 0, 0)); }
static void Cminuti_alba(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_minuti_alba(); }
static void Cminuti_tramonto(struct ParseState *P, struct Value *R, struct Value **A, int N) { R->Val->Integer = enh_minuti_tramonto(); }

static struct LibraryFunction EnhFunctions[] = {
    {Ctemperatura, "double temperatura(char *);"},
    {Cumidita, "double umidita(char *);"},
    {Cbatteria, "double batteria(char *);"},
    {Cpressione, "double pressione(char *);"},
    {Cluce, "double luce(char *);"},
    {Cco2, "double co2(char *);"},
    {Crumore, "double rumore(char *);"},
    {Crumore_picco, "double rumore_picco(char *);"},
    {Caria, "double aria(char *);"},
    {Cpotenza, "double potenza(char *);"},
    {Cenergia, "double energia(char *);"},
    {Ccorrente, "double corrente(char *);"},
    {Ctensione, "double tensione(char *);"},
    {Ctemperatura_sonda, "double temperatura_sonda(char *);"},
    {Cacceso, "int acceso(char *, ...);"},
    {Cspento, "int spento(char *, ...);"},
    {Caperto, "int aperto(char *);"},
    {Cchiuso, "int chiuso(char *);"},
    {Cmovimento, "int movimento(char *);"},
    {Conline, "int online(char *);"},
    {Cda_quanto, "int da_quanto(char *);"},
    {Caccendi, "void accendi(char *, ...);"},
    {Cmuovi, "void muovi(char *, int);"},
    {Cferma, "void ferma(char *);"},
    {Cposizione, "double posizione(char *);"},
    {Cin_movimento, "int in_movimento(char *);"},
    {Cstampa_in_corso, "int stampa_in_corso(char *);"},
    {Cstampa_percentuale, "double stampa_percentuale(char *);"},
    {Cstampa_manca, "double stampa_manca(char *);"},
    {Cimposta_soglia, "void imposta_soglia(char *, double);"},
    {Csoglia, "double soglia(char *);"},
    {Cspegni, "void spegni(char *, ...);"},
    {Ccommuta, "void commuta(char *, ...);"},
    {Caccendi_per, "void accendi_per(char *, int, ...);"},
    {Cavviso, "void avviso(char *, ...);"},
    {Cannuncia, "void annuncia(char *, ...);"},
    {Cora_valida, "int ora_valida();"},
    {Cora, "int ora();"},
    {Cminuto, "int minuto();"},
    {Cgiorno_settimana, "int giorno_settimana();"},
    {Calle, "int alle(int, int);"},
    {Ctra, "int tra(int, int, int, int);"},
    {Cdopo_alba, "int dopo_alba(...);"},
    {Cdopo_tramonto, "int dopo_tramonto(...);"},
    {Cbuio, "int buio(...);"},
    {Cgiorno, "int giorno(...);"},
    {Cminuti_alba, "int minuti_alba();"},
    {Cminuti_tramonto, "int minuti_tramonto();"},
    {Cisnan, "int isnan(double);"},
    {Cquando, "int quando(int);"},
    {Cquando, "int appena(int);"},
    {Cogni, "int ogni(int);"},
    {Ccambiato, "int cambiato(double);"},
    {NULL, NULL}
};

void PlatformLibraryInit(Picoc *pc) { LibraryAdd(pc, &EnhFunctions[0]); }

/* ============================================================
 * Interprete
 * ============================================================ */
static Picoc *active = NULL;
static char *activeSrc = NULL;

/* "automazioni:12:5 messaggio" -> riga 12, testo "messaggio" (PicoC scrive prima la riga di codice e la ^) */
static void finishError(char *err, int errLen, int *riga)
{
    const char *p = errBuf ? errBuf : "";
    const char *pos = NULL;
    for (const char *q = p; (q = strstr(q, "automazioni:")) != NULL; q++) pos = q;
    if (!pos) for (const char *q = p; (q = strstr(q, "giro:")) != NULL; q++) pos = q;
    int line = 0;
    const char *msg = p;
    if (pos) {
        const char *c = strchr(pos, ':');
        line = atoi(c + 1);
        const char *sp = strchr(c + 1, ' ');
        if (sp) msg = sp + 1;
    }
    if (riga) *riga = strncmp(pos ? pos : "", "giro:", 5) == 0 ? 0 : line;
    if (!strncmp(msg, "VariableGet Ident: ", 19)) msg += 19;
    /* i messaggi più comuni in italiano */
    static const char *const tr[][2] = {
        {"is undefined", "non esiste (nome sbagliato o manca la dichiarazione?)"},
        {"expression expected", "manca un'espressione"},
        {"';' expected", "manca il ';' (alla fine di questa riga o di quella prima)"},
        {"'}' expected", "manca la '}'"},
        {"')' expected", "manca la ')'"},
        {"bad type declaration", "dichiarazione non valida"},
        {"identifier expected", "manca un nome"},
        {"identifier not expected here", "manca il ';' (alla fine della riga prima?) o c'e' una parola di troppo"},
        {"is already defined", "e' gia' definito"},
        {"not enough arguments to", "mancano argomenti nella chiamata a"},
        {"too many arguments to", "troppi argomenti nella chiamata a"},
        {"division by zero", "divisione per zero"},
    };
    char buf[256];
    snprintf(buf, sizeof(buf), "%s", msg);
    for (unsigned k = 0; k < sizeof(tr) / sizeof(tr[0]); k++) {
        char *f = strstr(buf, tr[k][0]);
        if (!f) continue;
        char rest[256];
        snprintf(rest, sizeof(rest), "%s", f + strlen(tr[k][0]));
        snprintf(f, sizeof(buf) - (f - buf), "%s%s", tr[k][1], rest);
    }
    snprintf(err, errLen, "%s", buf);
    /* toglie gli a capo finali */
    int n = strlen(err);
    while (n > 0 && (err[n - 1] == '\n' || err[n - 1] == '\r' || err[n - 1] == ' ')) err[--n] = 0;
    if (!n) snprintf(err, errLen, "errore sconosciuto");
}

static Picoc *newInstance(void)
{
    if (!errFile) {
#ifdef __GLIBC__
        /* prova sul PC (Linux) */
        cookie_io_functions_t io = {NULL, errWriteGlibc, NULL, NULL};
        errFile = fopencookie(NULL, "w", io);
#else
        errFile = funopen(NULL, NULL, errWrite, NULL, NULL);
#endif
        if (errFile) setvbuf(errFile, NULL, _IONBF, 0);  /* niente buffer: il messaggio serve subito */
    }
    Picoc *pc = (Picoc *)calloc(1, sizeof(Picoc));
    if (!pc) return NULL;
    PicocInitialize(pc, SCRIPT_HEAP);
    pc->CStdOut = errFile;
    return pc;
}

static void freeInstance(Picoc *pc)
{
    if (!pc) return;
    PicocCleanup(pc);
    free(pc);
}

/* Carica src in pc (definizioni e inizializzazioni globali) e controlla che ci sia automazioni(). */
static int loadInto(Picoc *pc, const char *src, char *err, int errLen, int *riga)
{
    if (PicocPlatformSetExitPoint(pc)) {
        PicocStepBudget = 0;
        finishError(err, errLen, riga);
        return 0;
    }
    PicocStepBudget = LOAD_BUDGET;
    PicocParse(pc, "automazioni", src, strlen(src), true, false, false, false);
    PicocStepBudget = 0;
    if (!VariableDefined(pc, TableStrRegister(pc, "automazioni"))) {
        snprintf(err, errLen, "manca la funzione void automazioni() { ... }");
        if (riga) *riga = 0;
        return 0;
    }
    return 1;
}

static int tickOn(Picoc *pc, char *err, int errLen, int *riga)
{
    static const char call[] = "automazioni();";
    if (PicocPlatformSetExitPoint(pc)) {
        PicocStepBudget = 0;
        finishError(err, errLen, riga);
        return 0;
    }
    PicocStepBudget = TICK_BUDGET;
    PicocParse(pc, "giro", call, sizeof(call) - 1, true, true, false, false);
    PicocStepBudget = 0;
    return 1;
}

static void setErr(char *err, int errLen)
{
    errBuf = err;
    errCap = errLen;
    errPos = 0;
    if (err && errLen) err[0] = 0;
}

/* Ogni nome seguito da "(" nel testo deve essere una funzione conosciuta, anche se quella riga non viene eseguita
 * durante la verifica (PicoC cerca i nomi solo quando li esegue: un "acendi" in un if mai vero passerebbe). */
static int checkCalls(Picoc *pc, const char *src, char *err, int errLen, int *riga)
{
    static const char *const kw[] = {"if", "while", "for", "switch", "return", "sizeof", "do", "else", "case",
                                     "int", "char", "double", "float", "long", "short", "void", "unsigned", "signed",
                                     "struct", "union", "enum", "typedef", "static", "const", NULL};
    int line = 1;
    const char *p = src;
    while (*p) {
        if (p[0] == '/' && p[1] == '/') { while (*p && *p != '\n') p++; continue; }
        if (p[0] == '/' && p[1] == '*') {
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/')) { if (*p == '\n') line++; p++; }
            if (*p) p += 2;
            continue;
        }
        if (*p == '"' || *p == '\'') {
            char q = *p++;
            while (*p && *p != q && *p != '\n') { if (*p == '\\' && p[1]) p++; p++; }
            if (*p == q) p++;
            continue;
        }
        if (*p == '#') { while (*p && *p != '\n') p++; continue; }  /* #include, #define */
        if (*p == '\n') { line++; p++; continue; }
        if (isalpha((unsigned char)*p) || *p == '_') {
            const char *st = p;
            while (isalnum((unsigned char)*p) || *p == '_') p++;
            int n = p - st;
            const char *q = p;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == '(' && n < 64) {
                char name[64];
                memcpy(name, st, n);
                name[n] = 0;
                int isKw = 0;
                for (int k = 0; kw[k]; k++) if (!strcmp(kw[k], name)) { isKw = 1; break; }
                if (!isKw && !VariableDefined(pc, TableStrRegister(pc, name))) {
                    snprintf(err, errLen, "'%s' non esiste (nome sbagliato o manca la dichiarazione?)", name);
                    if (riga) *riga = line;
                    return 0;
                }
            }
            continue;
        }
        p++;
    }
    return 1;
}

int enh_script_check(const char *src, char *err, int errLen, int *riga)
{
    char tmp[512];
    setErr(tmp, sizeof(tmp));
    Picoc *pc = newInstance();
    if (!pc) { snprintf(err, errLen, "memoria insufficiente"); return 0; }
    dryRun = 1;
    int savedN = nEvents;
    nEvents = 0;
    int ok = loadInto(pc, src, err, errLen, riga);
    if (ok) ok = checkCalls(pc, src, err, errLen, riga);
    if (ok) {
        setErr(tmp, sizeof(tmp));
        ok = tickOn(pc, err, errLen, riga);
    }
    dryRun = 0;
    nEvents = savedN;  /* lo script attivo tiene i suoi eventi */
    freeInstance(pc);
    setErr(NULL, 0);
    return ok;
}

int enh_script_load(const char *src, char *err, int errLen, int *riga)
{
    char tmp[512];
    enh_script_unload();
    setErr(tmp, sizeof(tmp));
    Picoc *pc = newInstance();
    if (!pc) { snprintf(err, errLen, "memoria insufficiente"); return 0; }
    /* PicoC tiene i riferimenti al testo: resta in memoria finché lo script è attivo (ESP rete: nella PSRAM) */
#ifdef ESP_PLATFORM
    activeSrc = (char *)heap_caps_malloc(strlen(src) + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!activeSrc) activeSrc = (char *)malloc(strlen(src) + 1);
    if (activeSrc) strcpy(activeSrc, src);
#else
    activeSrc = strdup(src);
#endif
    enh_script_reset_events();
    if (!activeSrc || !loadInto(pc, activeSrc, err, errLen, riga)) {
        freeInstance(pc);
        free(activeSrc);
        activeSrc = NULL;
        setErr(NULL, 0);
        return 0;
    }
    active = pc;
    setErr(NULL, 0);
    return 1;
}

int enh_script_tick(char *err, int errLen, int *riga)
{
    if (!active) return 1;
    char tmp[512];
    setErr(tmp, sizeof(tmp));
    int ok = tickOn(active, err, errLen, riga);
    setErr(NULL, 0);
    if (!ok) enh_script_unload();  /* dopo un errore lo stato dell'interprete non è affidabile: si ferma */
    return ok;
}

int enh_script_loaded(void) { return active != NULL; }

void enh_script_unload(void)
{
    freeInstance(active);
    active = NULL;
    free(activeSrc);
    activeSrc = NULL;
}
