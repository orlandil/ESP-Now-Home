/* ESP-NOW Home — ponte tra l'interprete PicoC (C) e le automazioni dell'ESP rete (C++, src/rete/auto_engine.cpp).
 * Le funzioni enh_* sono implementate nell'ESP rete; enh_script_* sono l'interfaccia dell'interprete. */
#ifndef ENH_BRIDGE_H
#define ENH_BRIDGE_H

#ifdef __cplusplus
extern "C" {
#endif

/* ---- implementate dall'ESP rete (auto_engine.cpp) ---- */
double enh_temperatura(const char *nome);
double enh_umidita(const char *nome);
void enh_muovi(const char *nome, int pct);
void enh_ferma(const char *nome);
double enh_posizione(const char *nome);
int enh_in_movimento(const char *nome);
int enh_stampa_in_corso(const char *nome);
double enh_stampa_percentuale(const char *nome);
double enh_stampa_manca(const char *nome);
void enh_imposta_soglia(const char *nome, double gradi);
double enh_soglia(const char *nome);
double enh_pressione(const char *nome);
double enh_luce(const char *nome);
double enh_co2(const char *nome);
double enh_rumore(const char *nome);
double enh_rumore_picco(const char *nome);
double enh_aria(const char *nome);
double enh_potenza(const char *nome);
double enh_energia(const char *nome);
double enh_corrente(const char *nome);
double enh_tensione(const char *nome);
double enh_temperatura_sonda(const char *nome);
double enh_batteria(const char *nome);
int    enh_acceso(const char *nome, int ch);
int    enh_spento(const char *nome, int ch);
int    enh_aperto(const char *nome);
int    enh_chiuso(const char *nome);
int    enh_movimento(const char *nome);
int    enh_online(const char *nome);
long   enh_da_quanto(const char *nome);
void   enh_accendi(const char *nome, int ch);
void   enh_spegni(const char *nome, int ch);
void   enh_commuta(const char *nome, int ch);
void   enh_accendi_per(const char *nome, unsigned long secondi, int ch);
void   enh_avviso(const char *testo);
void   enh_annuncia(const char *testo);
int    enh_ora_valida(void);
int    enh_ora(void);
int    enh_minuto(void);
int    enh_giorno_settimana(void);
int    enh_alle(int h, int m);
int    enh_tra(int h1, int m1, int h2, int m2);
int    enh_dopo_alba(int min);
int    enh_dopo_tramonto(int min);
int    enh_buio(int min);
int    enh_giorno(int min);
int    enh_minuti_alba(void);
int    enh_minuti_tramonto(void);
unsigned long enh_millis(void);

/* ---- interprete (platform_enh.c) ----
 * Tutte da chiamare dallo stesso task alla volta (l'ESP rete le protegge con un mutex). */
/* Carica lo script e lo rende attivo. 0 = errore (messaggio e riga in err / *riga). */
int  enh_script_load(const char *src, char *err, int errLen, int *riga);
/* Controlla uno script senza toccare quello attivo: lo carica in un interprete a parte e fa un giro "a secco"
 * (i comandi non partono). 0 = errore. */
int  enh_script_check(const char *src, char *err, int errLen, int *riga);
/* Un giro di automazioni() dello script attivo. 0 = errore (lo script viene fermato). */
int  enh_script_tick(char *err, int errLen, int *riga);
int  enh_script_loaded(void);
void enh_script_unload(void);
/* quando()/ogni()/cambiato() ripartono da zero (es. appena l'ora diventa valida) */
void enh_script_reset_events(void);

#ifdef __cplusplus
}
#endif
#endif
