# ESP-NOW Home — Manuale utente

🇬🇧 [English](manual.md) · 🇮🇹 Italiano

Come montare, collegare e usare il sistema. Per i dettagli tecnici (protocolli, scelte di progetto) vedi
[`CLAUDE.it.md`](../CLAUDE.it.md).

**Indice**
1. [Come è fatto il sistema](#1-come-è-fatto-il-sistema)
2. [Cosa serve](#2-cosa-serve)
3. [Caricare il firmware](#3-caricare-il-firmware)
4. [ESP radio + ESP rete (il centro del sistema)](#4-esp-radio--esp-rete-il-centro-del-sistema)
5. [Nodo relè](#5-nodo-relè)
6. [Nodo sensori (riconosce da solo i sensori)](#6-nodo-sensori-riconosce-da-solo-i-sensori)
7. [Sensore di movimento (PIR) e contatto porta](#7-sensore-di-movimento-pir-e-contatto-porta)
8. [Nodo motore (passo-passo)](#8-nodo-motore-passo-passo)
9. [Alimentazione a batteria](#9-alimentazione-a-batteria)
10. [Telecamera](#10-telecamera)
11. [Aggiungere un dispositivo](#11-aggiungere-un-dispositivo)
12. [La pagina web e l'app sul telefono](#12-la-pagina-web-e-lapp-sul-telefono)
13. [Il pannello HMI](#13-il-pannello-hmi)
14. [Automazioni](#14-automazioni)
15. [Alexa, MQTT, Telegram, Home Assistant, Tuya e Shelly](#15-alexa-mqtt-telegram-home-assistant-tuya-e-shelly)
16. [Accesso da fuori casa](#16-accesso-da-fuori-casa)
17. [Aggiornare il firmware senza cavo](#17-aggiornare-il-firmware-senza-cavo)
18. [Sicurezza](#18-sicurezza)
19. [Riepilogo dei pin](#19-riepilogo-dei-pin)
20. [Problemi comuni](#20-problemi-comuni)

---

## 1. Come è fatto il sistema

```
  NODI (relè, sensori)          ESP radio            ESP rete              chi lo usa
 ┌──────────────────┐        ┌───────────┐  cavo  ┌────────────┐  WiFi   pagina web / app
 │ ESP32-C3         │ ESP-NOW│  ESP32    │◀──────▶│  ESP32-S3  │◀──────▶ pannello HMI
 │ relè, sensori,   │◀──────▶│ solo radio│  UART  │ registro,  │         Alexa
 │ PIR, contatti    │        └───────────┘        │ pagina,    │◀──────▶ telecamere
 └──────────────────┘                             │ automazioni│
                                                  └────────────┘
```

- I **nodi** parlano solo via radio (ESP-NOW, cifrato) con l'**ESP radio**: non usano il WiFi di casa,
  rispondono in pochi millisecondi e a batteria durano a lungo.
- L'**ESP radio** passa tutto all'**ESP rete** con tre fili.
- L'**ESP rete** è l'unica scheda sul WiFi di casa: tiene l'elenco dei dispositivi, fa girare le automazioni e
  offre la pagina web, il pannello e Alexa.
- Le **telecamere** sono sul WiFi (le immagini sono troppo pesanti per ESP-NOW).

Tutto funziona anche senza internet.

## 2. Cosa serve

| Parte | Scheda consigliata | Note |
|---|---|---|
| ESP rete | ESP32-S3 N16R8 (es. YD-ESP32-S3, ESP32-S3 CAM senza camera, o DevKitC-1) | 16 MB flash, 8 MB PSRAM |
| ESP radio | ESP32 classico (DevKit / WROOM) | |
| Nodi | ESP32-C3 (Super Mini per i sensori, DevKitM-1 per i relè) | |
| Relè economici | modulo "ESP-01S Relay" (ESP8266) | firmware dedicato, solo relè a un canale |
| Sensori economici | ESP-01S (ESP8266) con un sensore I2C, DS18B20 o DHT | firmware dedicato, sensori riconosciuti da soli |
| Telecamera | ESP32-S3-CAM N16R8 con OV3660/OV2640 e microSD | |
| Citofono (facoltativo) | la stessa ESP32-S3-CAM sulla sua scheda audio ES8388 (pulsante K2, altoparlante, microfono) | |
| Pannello touch (facoltativo) | Guition ESP32-S3-4848S040 (480 × 480) | firmware suo o ESPHome (capitolo 13) |
| Storico (facoltativo) | modulo microSD SPI a 3,3 V + scheda FAT32 | capitolo 4 |
| Alimentazione | 5 V USB per radio + rete (anche un solo alimentatore) | |

## 3. Caricare il firmware

**Il modo facile, dal browser** (senza installare niente): apri **https://orlandil.github.io/ESP-Now-Home/** con Chrome o Edge su un computer, collega
la scheda con un cavo USB che porta i dati, premi **Installa** sotto la scheda giusta e scegli la porta. Scrive il
firmware dell'ultima versione pubblicata (per l'ESP rete anche la sua pagina web). Alla domanda se cancellare il
dispositivo rispondi sì per una scheda nuova, no per tenere WiFi e abbinamento. Se la scheda non si trova, tieni
premuto **BOOT**, premi e lascia **RST**, lascia BOOT e riprova. Telefoni, Firefox e Safari non possono (niente Web
Serial).

**Con PlatformIO** (per cambiare il codice): serve [PlatformIO](https://platformio.org/) (in VS Code). Ogni scheda ha il suo **ambiente** in `platformio.ini`:

| Scheda | Ambiente |
|---|---|
| ESP rete | `rete` (+ `otafs` per la pagina web) |
| ESP radio | `radio` |
| Nodo relè | `nodo_rele` |
| Relè ESP-01S | `nodo_esp01s` |
| Sensori ESP-01S | `nodo_esp01s_sensori` |
| Nodo sensori | `nodo_sensori` (da USB) · `nodo_sensori_batt` (a batteria) |
| Nodo motore | `nodo_motore` |
| Termostato | `nodo_termostato` |
| PIR | `nodo_pir` · `nodo_pir_batt` |
| Contatto porta | `nodo_contatto` · a batteria: progetto `reed_batt/` |
| Telecamera | `camera_s3` (ESP32-S3-CAM) · `camera` (ESP32-CAM AI-Thinker) |
| Citofono | `citofono` |
| Pannello HMI (firmware suo) | `hmi` |

**La prima volta con il cavo USB:**
```
pio run -e rete -t upload          # firmware
pio run -e rete -t uploadfs        # pagina web (solo ESP rete)
```
Dalla seconda volta si aggiorna senza cavo (capitolo 17).

> Se la scheda non entra in caricamento: tieni premuto **BOOT**, premi e rilascia **RST**, rilascia BOOT.

## 4. ESP radio + ESP rete (il centro del sistema)

### Collegamento tra le due schede

Tre fili, **incrociati** (il TX di una va nell'RX dell'altra):

```
   ESP radio (ESP32)                 ESP rete (ESP32-S3)
  ┌─────────────────┐               ┌─────────────────┐
  │          GPIO17 ├─── TX ──▶ RX ─┤ GPIO18          │
  │          GPIO16 ├─── RX ◀── TX ─┤ GPIO17          │
  │             GND ├───────────────┤ GND             │
  │              5V ├───┐       ┌───┤ 5V              │
  └─────────────────┘   │       │   └─────────────────┘
                        └── 5 V ┘   (un alimentatore USB per tutte e due va bene)
```

I pin stampati **TX/RX** delle schede restano liberi: servono per il caricamento e il monitor seriale.

### Riavvio reciproco (consigliato)

Altri due fili, ognuno con una **resistenza da 1 kΩ** in serie (vanno bene da 470 Ω a 1 kΩ): se una delle due schede
resta bloccata per 10 minuti, l'altra la riavvia dal suo pin di reset. Se l'ESP rete non riparte dopo un riavvio
voluto (per esempio dopo un aggiornamento), la radio la riavvia già dopo 3 minuti.

```
   ESP radio (ESP32)                 ESP rete (ESP32-S3)
  ┌─────────────────┐               ┌─────────────────┐
  │          GPIO33 ├──[ 1 kΩ ]─────┤ RST (EN)        │
  │              EN ├─────[ 1 kΩ ]──┤ GPIO14          │
  └─────────────────┘               └─────────────────┘
```

- Sulla radio (DevKit 30 pin) GPIO33 è **D33** ed **EN** è il primo pin della stessa fila; sull'ESP rete (YD-ESP32-S3)
  **RST** è il terzo pin della fila di sinistra e **GPIO14** è vicino ai pin della microSD.
- Se tace di nuovo, il tentativo successivo è dopo 30 minuti, poi ogni ora. Mai durante un aggiornamento. Lo storico
  registra "ESP rete riavviata dalla radio..." o "La radio non risponde da N minuti: la riavvio" (anche su Telegram,
  tra gli errori).
- Senza questi fili tutto funziona come prima.
- I 10 minuti lasciano finire anche il caricamento dal cavo USB più lungo (l'immagine completa `-factory.bin`, 2-4
  minuti), durante il quale la scheda non parla con l'altra. Se lasci una scheda ferma in modalità caricamento più a
  lungo, l'altra la riavvia: in quel caso stacca prima uno dei due fili.

### Primo avvio dell'ESP rete

1. Accendi l'ESP rete con il cavo USB collegato al PC e apri il monitor seriale (115200): a ogni avvio scrive la
   **password della sua rete di configurazione**, per esempio
   `Rete di configurazione (quando serve): "ESP-NOW-Home", password "k7mp-xq4r-2tzw"`. Ogni scheda ha la sua,
   creata a caso la prima volta. **Scrivila su un'etichetta sulla scatola.** Non conoscendo ancora il tuo WiFi,
   l'ESP rete accende la sua rete **`ESP-NOW-Home`** con quella password.
2. Collegati con il telefono: si apre da sola la pagina di configurazione (altrimenti apri `http://192.168.4.1`).
3. Entra con il PIN predefinito **`1234`**, scegli la rete di casa, scrivi la password, **Collega**.
4. L'ESP rete si riavvia sul WiFi di casa. Da lì la pagina è su **`http://esp-now-home.local`**
   (o sull'indirizzo IP che il router le dà: conviene **prenotarlo** nel router, così non cambia).
5. Cambia il PIN da *Impostazioni → Generali → PIN di accesso*.

**PIN dimenticato?** Apri la scatola e premi il tasto **RST** dell'ESP rete **5 volte di fila** (una ogni 2 secondi
circa, aspettando ogni volta i lampi del LED): a ogni pressione contata il LED fa tanti lampi bianchi quante le
pressioni fino a lì, alla quinta 3 lampi verdi lunghi. Il PIN torna `1234` e i browser devono rifare l'accesso. Non si perde nient'altro (dispositivi, automazioni,
impostazioni restano); nella cronologia resta "PIN riportato a quello predefinito dalla scheda". Funziona solo con
le mani sulla scheda, quindi nessuno può farlo dalla rete.

Se il WiFi di casa non va per più di 30 s, la rete `ESP-NOW-Home` si riaccende da sola per riconfigurarla.

**Guida di benvenuto**: la prima volta che la pagina si apre sul WiFi di casa (PIN ancora `1234`, nessun
dispositivo) una breve guida chiede la lingua, un PIN nuovo e la provincia (per alba e tramonto), poi spiega come
aggiungere il primo dispositivo. Ogni passo si può saltare; non torna più.

**Etichetta**: *Impostazioni → Rete → WiFi → Stampa l'etichetta con i codici QR* apre una pagina da stampare e
attaccare alla scatola: un codice QR collega il telefono alla rete di configurazione, l'altro apre la pagina.

**Copia di sicurezza**: *Impostazioni → Sistema → Copia di sicurezza → Scarica la copia* salva un file con tutti i
dispositivi (con le loro chiavi), le impostazioni, i collegamenti, le automazioni e le regole. Con un'ESP rete nuova,
o dopo un guasto, **Ripristina da un file…** rimette tutto com'era senza riabbinare niente: l'ESP rete si riavvia e
i nodi la riconoscono. Il file contiene le password (WiFi, Telegram, Home Assistant): tienilo per te.

### Ventola della scatola (facoltativa)

Una ventolina da 3 cm (5 V o 12 V) comandata dalla temperatura interna dell'ESP rete, con un modulo MOSFET
**HW-517**:

```
  ESP rete                  modulo HW-517                ventola
 ┌─────────┐              ┌───────────────┐
 │ GPIO21  ├──────────────┤ SIG (IN)      │
 │ GND     ├──────────────┤ GND           │
 └─────────┘              │         OUT+  ├──── rosso (+)
   alimentazione ventola  │         OUT−  ├──── nero  (−)
   5 V o 12 V  (+) ───────┤ VIN+          │
               (−) ───────┤ VIN−          │
                          └───────────────┘
```
- Ventola da **5 V**: VIN+ dal 5 V della scheda.
- Ventola da **12 V**: alimentatore da 12 V a parte, con il suo **−** unito al GND dell'ESP rete.

Si regola da *Impostazioni → Sistema → Ventola*: automatica (di serie accesa sopra **55 °C**, spenta sotto **47 °C**),
sempre accesa o spenta. Lì vedi anche la temperatura del chip: a scatola chiusa guarda quanto sale e sistema le soglie.
Prova "Sempre accesa": se invece la ventola si ferma, il modulo va al contrario (va cambiato `FAN_ACTIVE_HIGH`
in `src/rete/ventola.h`).

### Avviso di blackout (facoltativo)

L'UPS della scatola tiene accese ESP rete e radio quando manca la corrente, ma senza fili l'ESP rete non se ne
accorge. Con **due partitori** (quattro resistenze da 100 kΩ) avvisa quando la corrente manca e quando torna, e
misura la batteria dell'UPS:

```
  5 V in ingresso all'UPS ──[ 100 kΩ ]──┬── GPIO4  ESP rete
  (l'alimentatore)                      └─[ 100 kΩ ]── GND

  + delle celle 18650 (B+) ─[ 100 kΩ ]──┬── GPIO5  ESP rete      (facoltativo: batteria)
                                        └─[ 100 kΩ ]── GND
```
- Il 5 V va preso **prima** dell'UPS (dal suo ingresso USB-C), non dalla sua uscita: l'uscita resta a 5 V anche
  senza corrente.
- La batteria va presa dal **B+ delle celle** (polo + del portabatterie), non da UPS+: se in
  *Alimentazione* la batteria segna quasi 5 V stai misurando l'uscita, e l'avviso di batteria scarica non arriverà
  mai.
- Un condensatore da 100 nF tra ogni GPIO e GND rende la lettura più ferma (non obbligatorio).

Si accende da *Impostazioni → Sistema → Alimentazione* ("Controlla la corrente", "Misura anche la batteria
dell'UPS"): **di serie è spento**, perché senza i fili leggerebbe 0 V e crederebbe che manchi la corrente. Lì vedi
la tensione in ingresso, quella della batteria (con una percentuale indicativa) e quanti blackout ci sono stati. Con
la batteria misurata, il suo simbolo e la percentuale compaiono anche in cima alla pagina, accanto a "Casa" e al
pallino del collegamento, e sui pannelli con il firmware proprio accanto all'ora: verde con il fulmine quando la
corrente c'è (l'UPS la ricarica), arancione durante un blackout, rosso dal 20 % in giù; il tocco apre *Sistema*. Senza
il filo della batteria non compare nulla.

Quando la corrente manca per più di 3 s arriva l'avviso "Manca la corrente (dalle 14:02)", quando torna "Corrente
tornata alle 14:35 (mancava da 33 minuti)"; con la batteria sotto 3,4 V durante un blackout, "Batteria dell'UPS
quasi scarica". Finiscono negli eventi dello storico e su **Telegram** (notifica "Avvisi"). Se durante il blackout
anche il router è spento, i messaggi di Telegram partono appena la rete torna (fino a un'ora dopo).

**Risparmio durante il blackout** (automatico con il controllo acceso):
- **WiFi**: se il router non risponde per 2 minuti, l'ESP rete spegne il WiFi e lo riprova ogni 5 minuti per 30 s; **niente rete di
  configurazione** (trasmetterebbe a vuoto). Quando la corrente torna riprova subito il router e aspetta 3 minuti
  prima di accendere la rete di configurazione, il tempo che il router riparta.
- **Ventola**: ferma, anche se è impostata "Sempre accesa"; si accende solo sopra **70 °C** (spenta sotto 62 °C).
- **Batteria scarica** (serve il partitore della batteria e, per spegnere la radio, il filo GPIO14 → EN del
  riavvio reciproco): con "Con la batteria scarica spegni il sistema finché torna la corrente" (acceso di serie) e la
  batteria sotto la soglia (**3,3 V** di serie, si sceglie tra 3,2 e 3,5 V) per 30 s arriva l'avviso "Batteria
  dell'UPS a 3,28 V: la centralina si spegne finché torna la corrente"; poi la radio viene tenuta spenta e l'ESP rete
  dorme. Ogni minuto si sveglia per un attimo a guardare l'ingresso dell'UPS: quando la corrente torna riparte da sola,
  libera la radio e scrive "Corrente tornata: centralina riaccesa dopo N minuti". Il consumo scende da ~1,5 W a poche
  decine di mA: l'autonomia passa da ore a giorni.
- La protezione vera delle celle (sotto ~2,8 V si rovinano) resta quella della scheda UPS o delle celle protette: il
  software allunga l'autonomia ma non arriva a zero consumi.

### LED di stato

Il LED colorato dell'ESP rete (sulla scheda, visibile dal coperchio della scatola) dice come sta il sistema:

| LED | Significato |
|---|---|
| Verde che "respira" piano ogni 10 s | Tutto a posto |
| Azzurro che lampeggia | Finestra di abbinamento aperta ("Aggiungi dispositivo") |
| Giallo lento | Automazioni disattivate dopo 3 riavvii per errore (vedi capitolo 14) |
| Rosso che respira | La radio non risponde: controlla i 3 fili UART e l'alimentazione della radio |
| Rosso a lampi brevi | Temperatura pericolosa nella scatola (da 85 °C): controlla la ventola e l'aerazione |
| Arancione che respira piano | Manca la corrente: l'ESP rete va a batteria (con il controllo dell'alimentazione acceso) |
| Rosso che lampeggia veloce | Manca la corrente e la batteria dell'UPS è quasi scarica: presto l'ESP rete si spegne |
| Bianco che lampeggia | La microSD non funziona più: lo storico non si salva (la pagina dice cosa fare) |
| Rosa che respira | Temperatura alta nella scatola (da 70 °C) |
| Blu lento | Nessun WiFi: è accesa la rete di configurazione "ESP-NOW-Home" |
| Viola veloce | Aggiornamento del firmware in corso |

### Storico su microSD (facoltativo)

Con una scheda microSD l'ESP rete tiene lo **storico delle misure** (ogni 5 minuti, più le medie orarie) e degli
**eventi** (avvisi, dispositivi che vanno offline e tornano online, movimento, porte aperte e chiuse, batterie
scariche, riavvii). La pagina li mostra come grafici ed elenchi, e tutto si può esportare in CSV.

Serve un **modulo microSD SPI a 3,3 V** (piedini `3V3 CS MOSI CLK MISO GND`), **non l'OpenLog**: l'OpenLog scrive
soltanto quello che riceve sulla seriale e non può rileggere i file.

```
  ESP rete (S3)            modulo microSD (3,3 V)
 ┌─────────┐              ┌──────────┐
 │ 3V3     ├──────────────┤ 3V3      │
 │ GPIO10  ├──────────────┤ CS       │
 │ GPIO11  ├──────────────┤ MOSI     │
 │ GPIO12  ├──────────────┤ CLK      │
 │ GPIO13  ├──────────────┤ MISO     │
 │ GND     ├──────────────┤ GND      │
 └─────────┘              └──────────┘
```
- Nella scatola principale il modulo (17 × 18 mm) va **saldato con il suo pettine maschio** nell'angolo dietro a
  sinistra della millefori, con la presa della scheda verso la parete sinistra: il modulo sporge oltre la millefori
  come la radio, e la microSD si toglie e si rimette dalla **fessura nel fianco sinistro** (c'è un incavo per
  l'unghia), senza aprire la scatola.
- Scheda formattata **FAT32** (fino a 32 GB lo sono già; quelle più grandi vanno riformattate).
- La scheda si può togliere e rimettere a sistema acceso: l'ESP rete riprova ogni 30 s. **⚙ → Sistema → Storico (microSD)**
  dice se è pronta e quanto spazio resta; dalla console seriale: `storico`.
- File (si aprono sul PC con Excel o LibreOffice: separatore `;`, virgola decimale):
  `storico/eventi/2026-11.csv` (uno al mese), `storico/dati/<MAC>/2026-11-29.csv` (ogni 5 minuti, uno al giorno),
  `storico/dati/<MAC>/ore-2026-11.csv` (minimo/media/massimo di ogni ora), `storico/dati/<MAC>/nome.txt` (nome del
  dispositivo). Una cartella per dispositivo, con il nome del suo MAC: un dispositivo rimosso e riabbinato ritrova
  il suo storico.
- **Copia di sicurezza delle automazioni della pagina**: ogni versione salvata con **Salva e attiva** viene copiata
  anche in `storico/script/automazioni-2026-11-30_14-15-00.c` (data e ora del salvataggio; le versioni vecchie
  restano). Le automazioni stanno comunque nella memoria dell'ESP rete e girano anche senza scheda: la copia è solo
  di sicurezza, e si rifà quando la scheda viene rimessa se nel frattempo lo script è cambiato. **⚙ → Sistema → Storico
  (microSD)** mostra la data dell'ultima copia con **Scarica**. Per recuperare una versione si apre il file e se ne
  incolla il testo nell'editor **</>**.
- **Copia dei dispositivi**: a ogni cambio (dispositivo aggiunto, rinominato, rimosso...) l'elenco dei dispositivi
  abbinati, con le loro chiavi e il MAC della radio, viene copiato in `storico/config/registro.bin` (la copia di prima
  resta in `registro-prec.bin`). Se l'ESP rete si rompe o va azzerato, su quello nuovo si mette la stessa microSD e
  **⚙ → Sistema → Storico (microSD) → Dispositivi → Ripristina** (due tocchi): i dispositivi tornano tutti, senza
  riabbinarli, e l'ESP rete si riavvia. **Attenzione**: la copia contiene le chiavi dei dispositivi in chiaro; chi ha
  la scheda in mano può comandarli. Tieni la microSD come una chiave di casa (la pagina non la fa scaricare).
- Con meno del 10 % libero si cancellano i giorni più vecchi dei dati da 5 minuti; medie orarie ed eventi restano.
  Una scheda da 8 GB basta per molti anni.
- Le misure si salvano solo quando l'ESP rete conosce l'ora (NTP); gli eventi dei primi secondi dopo un riavvio si
  tengono da parte e si scrivono appena l'ora è nota.

### Sostituire la radio

I nodi abbinati parlano al MAC della radio che li ha abbinati. Se la radio si rompe e ne metti un'altra (caricata con il
firmware `radio`), l'ESP rete se ne accorge all'avvio e le dà il MAC e i numeri di sequenza di quella vecchia: la radio
nuova si riavvia da sola e i dispositivi continuano a funzionare senza riabbinarli (avviso sulla pagina: *Radio nuova:
ora usa il MAC della precedente*). Radio ed ESP rete vanno aggiornati insieme.

### La scatola

Il disegno da stampare in 3D è in `case/Main box/main_box.scad` (si apre con [OpenSCAD](https://openscad.org);
nel pannello *Customizer* si sceglie cosa vedere o esportare). Dentro: ESP rete e radio su una millefori 90 × 70 mm
(innestate su pettini femmina, quindi estraibili), il modulo HW-517 della ventola e un UPS LX-2BUPS con due celle
18650, che tiene acceso il sistema per qualche ora durante un blackout. La ventola da 50 mm è nel coperchio. Il coperchio ha due
linguette sul lato dietro: si infilano nelle finestre della parete tenendolo inclinato, poi si abbassa il davanti;
per aprirlo si toglie la **vite davanti** (M3 × 10 autofilettante, al centro), si solleva il davanti (ruota sul
retro) e oltre una trentina di gradi si sfila. Le antenne delle due schede sporgono dalla millefori, ai lati opposti della scatola.

**Dima della millefori**: stampa `case/Main box/main_box_template.pdf` al **100 %** (controlla il righello da 50 mm)
e appoggiala sulla millefori dal lato dei componenti, con il davanti (UPS) in basso. I quadrati sono i pin dei
pettini da saldare: 2 × 15 per la radio, 2 × 22 per l'ESP rete (pettini femmina, file a 25,4 mm) e 1 × 6 per il
modulo microSD (il suo pettine maschio). È fatta per una millefori da 7 × 9 cm con **31 × 26 fori**: con un numero
diverso, o se il primo pin della radio non sta a circa 12,5 mm dal capo con l'antenna, si ridisegnano insieme dima e
scatola (parametri `millefori_griglia` e `radio_pin1` nel .scad).

**Interruttore di accensione** (sulla parete davanti, a destra): l'UPS non si spegne mai da solo, quindi c'è un
interruttore a bilanciere (foro 7,1 × 19,5 mm, cornice 10 × 21). Va sul filo **+5 V tra l'uscita dell'UPS (UPS+) e la
millefori**; il − resta collegato. Così a interruttore spento le celle continuano a caricarsi dalla USB-C.

**Antenna esterna (facoltativa)**: sul fianco destro, accanto all'antenna dell'ESP rete, c'è un foro da 6,5 mm
chiuso da una pellicola sottile. Serve se l'ESP rete ha il connettore IPEX per l'antenna esterna: si sfonda la
pellicola con un cacciavite (o una punta da 6,5), si monta un connettore SMA o RP-SMA da pannello con il dado dentro
e lo si collega alla scheda con un cavetto IPEX. Sulle schede con il connettore IPEX e l'antenna stampata può servire
spostare un ponticello (resistenza da 0 Ω) per usare quella esterna: guarda la documentazione della scheda.

## 5. Nodo relè

Scheda ESP32-C3 DevKitM-1 + un modulo relè (meglio se con optoisolatore).

```
   ESP32-C3                      modulo relè 1 canale
  ┌──────────┐                 ┌──────────────────────┐
  │  GPIO4   ├─────────────────┤ IN                   │      ┌── lampada / carico
  │  5V      ├─────────────────┤ VCC         COM  ────┼──────┤
  │  GND     ├─────────────────┤ GND         NO   ────┼──────┘  (NO = aperto a riposo)
  └──────────┘                 └──────────────────────┘
       tasto BOOT (GPIO9): pressione breve = accendi/spegni · RST 5 volte = dimentica l'abbinamento
```

- Più canali: in `platformio.ini` aggiungi all'ambiente `build_flags = -DNODE_TYPE=1 -DRELAY_PINS=4,5,6,7`.
- Modulo che si accende con il pin **basso**: aggiungi `-DRELAY_ACTIVE=LOW`.
- Dopo un blackout il relè torna **com'era**, **spento** o **acceso**: si sceglie in *Modifica* sulla pagina.

> ⚠️ **230 V**: i fili della rete elettrica vanno solo sui morsetti COM/NO del relè, in una scatola chiusa.
> Se non sei pratico, fallo fare a un elettricista.

### Nodo termostato

Un relè che si accende e si spegne **da solo** in base a una temperatura, come la ventola della scatola: per un
termosifone elettrico, una caldaia (il contatto "TA" del termostato ambiente), un tappetino riscaldante, un
ventilatore o un condizionatore. Ambiente `nodo_termostato` (ESP32-C3 Super Mini), collegamenti come il nodo relè qui
sopra: relè su **GPIO4** (`-DRELAY_PINS=n` per cambiarlo, `-DRELAY_ACTIVE=LOW` per i moduli che si accendono con il
pin basso).

Il nodo non ha un sensore suo: il **sensore di riferimento** si sceglie tra quelli che hai già (qualsiasi dispositivo
con una temperatura, anche la sonda DS18B20 di un nodo sensori) e l'ESP rete manda la sua temperatura al termostato
ogni minuto e a ogni cambio. La decisione la prende **il nodo**: se l'ESP rete, la radio o il sensore smettono di
rispondere, dopo **5 minuti senza temperatura il relè si spegne**.

Nella pagina la scheda del termostato mostra la temperatura del sensore, cosa sta facendo il relè (*Scalda*), la
**soglia** con **− / +** (passi di 0,5 °C) e tre pulsanti: **Spento**, **Auto** (automatico), **Acceso** (sempre
acceso). In **⋯ → Termostato**:
- **Sensore di riferimento**.
- **Funzione**: **Riscaldamento** (acceso sotto la soglia) o **Raffrescamento** (acceso sopra).
- **Isteresi**, da 0,2 a 2 °C. Riscaldamento, soglia 20 °C, isteresi 0,5: si accende a **19,5 °C** o meno e si spegne
  quando arriva a **20 °C** (raffrescamento: acceso a 20,5, spento a 20). La riga sotto le scelte scrive le due
  temperature.

Fra due cambi del relè decisi dalla temperatura passa almeno **1 minuto** (caldaie e compressori non amano gli scatti
ravvicinati); i tuoi comandi (modo, soglia) valgono subito. Modo, soglia, isteresi e funzione restano nel nodo: dopo un
blackout riparte com'era, con il relè spento finché non arriva la prima temperatura. Tasto BOOT: pressione breve =
Auto ↔ Spento. Sull'HMI e con Alexa è un interruttore (acceso = automatico, spento =
spento); nelle automazioni `accendi`/`spegni` mettono automatico/spento, `acceso` dice se il relè è acceso adesso,
`imposta_soglia(n, °C)` e `soglia(n)` cambiano e leggono la soglia (capitolo 14).

> ⚠️ Per una **caldaia** il relè va al posto del (o in parallelo al) contatto del termostato ambiente, i due morsetti
> "TA": un contatto pulito, niente 230 V. Controlla il manuale della caldaia.

### Modulo relè ESP-01S (ESP8266)

I moduli economici "ESP-01S Relay" (la basetta con il relè su cui si innesta l'ESP-01S) hanno un firmware
dedicato, ambiente `nodo_esp01s`. Sulla pagina compaiono come un normale relè a un canale.

```
   basetta "ESP-01S Relay"                    ESP-01S innestato sopra
  ┌───────────────────────────────┐          (relè comandato da GPIO0)
  │ VCC  5 V ◀── alimentatore 5 V │
  │ GND      ◀── GND              │          LED blu (GPIO2): lampeggia finché
  │ COM  ──┐                      │          il modulo non è abbinato
  │ NO   ──┴── lampada / carico   │
  └───────────────────────────────┘
```

1. **Primo caricamento** con un adattatore USB per ESP-01. Con quelli a programmazione automatica ("ESP PROG", con il
   solo pulsante RST) basta lanciare il caricamento; con quelli con il deviatore "PROG/UART" va messo su PROG prima di
   collegarli; con quelli senza niente GPIO0 va collegato a GND mentre si dà corrente. L'ESP-01S si toglie dalla basetta del relè:
   `pio run -e nodo_esp01s -t upload`. Poi si rimette sulla basetta.
2. All'accensione il LED blu lampeggia: dalla pagina **Aggiungi dispositivo** e si conferma come per gli altri nodi.
3. Gli aggiornamenti successivi arrivano senza cavo: `pio run -e nodo_esp01s -t ota` o dalla pagina.

- Il modulo **non ha tasti**. Per fargli dimenticare l'abbinamento: **accendi e spegni 5 volte di fila**, restando
  acceso meno di 5 s ogni volta; alla quinta accensione il LED lampeggia (capitolo 11, "Reset"). Di solito non serve: rimuovendo il
  dispositivo dalla pagina il modulo se ne accorge da solo.
- Il relè si accende con GPIO0 basso (provato con la basetta "ESP-01S Relay"). Se il tuo fa il contrario di
  quello che mostra la pagina: aggiungi `-DRELAY_ACTIVE=HIGH` ai `build_flags` dell'ambiente.
- Un tasto si può aggiungere su GPIO3 (RX) verso GND con `-DBUTTON_PIN=3`: pressione breve = commuta.
- Alcune basette vecchie per "ESP-01" (non S) comandano il relè con un microcontrollore e comandi seriali:
  con quelle questo firmware non funziona.
- Solo alimentazione da rete: l'ESP-01S non può dormire a batteria.

#### La scatola

`case/ESP-01S relay/esp01s_relay.scad`, file `esp01s_relay_esp01s_print.3mf` (la basetta "ESP-01S Relay" con i
morsetti a vite, 54,5 × 35 × 28 mm) e `esp01s_relay_lc_print.3mf` (la basetta più lunga con il microcontrollore
STC, 66 × 38 × 29 mm). Nel Customizer `scheda` sceglie la basetta. La basetta appoggia su due binari (sotto restano
libere le saldature) e la tiene giù un piolo del coperchio: niente viti nella basetta. I morsetti guardano la parete
davanti: le feritoie sono aperte in alto, così la basetta si cala dentro con i fili già avvitati, e il coperchio ha
delle linguette che chiudono le feritoie fino ai fili. Sotto ogni feritoia, fuori, un occhiello per una fascetta che
tiene i fili. Sulla "ESP-01S Relay" un foro sul fianco destro arriva al tasto RST con uno stuzzicadenti. Coperchio con
4 viti autofilettanti M3 × 10, alette laterali con foro Ø 4 per fissarla.

> ⚠️ **230 V** sui morsetti del relè: stampala in PETG (o ABS/ASA), chiudi sempre il coperchio prima di dare corrente
> e mettila dove non si tocca (per esempio dentro una scatola di derivazione).

Le misure delle basette sono **stimate dalle foto**: controllale con il calibro prima di stampare (la tabella
`basette()` in cima al .scad). La prima stampa è una prova.

### Sensori su ESP-01S (ESP8266)

Un ESP-01S con un sensore (per esempio i termometri fatti prima con ESPHome) diventa un **nodo sensori** come
quello del capitolo 6: ambiente `nodo_esp01s_sensori`. All'accensione cerca da solo cosa c'è collegato.

```
   ESP-01S                     sensore I2C (AHT10/20, SHT3x/4x, HTU21D, BMP/BME280, BME680, BH1750, SCD40/41)
  ┌──────────────┐            ┌──────────────┐
  │ 3V3 ─────────┼────────────┤ VCC          │
  │ GND ─────────┼────────────┤ GND          │
  │ GPIO0 ───────┼────────────┤ SDA o SCL    │   il verso non conta: il firmware prova tutti e due
  │ GPIO2 ───────┼────────────┤ SCL o SDA    │
  └──────────────┘            └──────────────┘
   oppure un filo solo: DS18B20 o DHT22/DHT11 su GPIO2 (o GPIO0), con 4,7 kΩ verso 3,3 V
```

- Riconosce gli stessi sensori del nodo C3, tranne il microfono MAX4466 e il MiCS-5524: sull'ESP-01S l'ingresso
  analogico non arriva ai piedini. I sensori I2C si possono mettere anche in più sullo stesso bus.
- Con un sensore I2C collegato i due pin sono occupati: niente DS18B20/DHT insieme.
- GPIO0 e GPIO2 devono essere alti all'accensione, se no l'ESP-01S non parte: le resistenze di pull-up dei moduli
  (già montate su quasi tutti) bastano.
- Il LED blu non si usa (GPIO2 è un pin del sensore). Per sapere se è abbinato guarda la pagina o la seriale.
- Primo caricamento con l'adattatore USB come per il relè: `pio run -e nodo_esp01s_sensori -t upload`; poi
  `pio run -e nodo_esp01s_sensori -t ota` o dalla pagina. Un ESP-01S che oggi gira con ESPHome si può provare a
  caricare senza cavo con l'OTA di ESPHome (`esphome upload <suo file .yaml> --file .pio/build/nodo_esp01s_sensori/firmware.bin`);
  se non riesce, con l'adattatore.
- Dimenticare l'abbinamento: 5 accensioni rapide di fila, come il relè. Legge ogni 10 s e invia come il nodo C3
  (0,3 °C, 2 %, ... e comunque ogni 5 min); fa anche da ripetitore della rete a maglia.
- L'ESP-01S scalda un po' il sensore se è attaccato al modulo: meglio tenerlo a qualche centimetro, con i fili.

## 6. Nodo sensori (riconosce da solo i sensori)

Scheda **ESP32-C3 Super Mini**, ambiente `nodo_sensori` (o `nodo_sensori_batt`). All'accensione il nodo
**cerca da solo** i sensori collegati: puoi metterne anche più di uno insieme.

| Sensore | Misura | Dove si collega |
|---|---|---|
| AHT10, AHT20 | temperatura, umidità | I2C |
| SHT30/31, SHT40/41/45 | temperatura, umidità (più precisi) | I2C |
| HTU21D, SHT21, Si7021 | temperatura, umidità | I2C |
| BMP280 | temperatura, pressione | I2C |
| BME280 | temperatura, umidità, pressione | I2C |
| BME680 | temperatura, umidità, pressione, qualità dell'aria | I2C |
| BH1750 | luce (lux) | I2C |
| SCD40, SCD41 | CO₂ (solo da USB: a batteria consuma troppo) | I2C |
| DS18B20 | temperatura (anche sonda impermeabile) | filo singolo, GPIO10 |
| DHT22, DHT11 | temperatura, umidità | filo singolo, GPIO10 |
| MAX4466 | rumore (livello 0-100) | analogico, GPIO1 |
| MiCS-5524 | gas: CO, alcoli, VOC (qualità dell'aria; solo da USB, va attivato, vedi sotto) | analogico, GPIO0 |

### Sensori I2C (tutti sugli stessi 4 fili)

```
   ESP32-C3 Super Mini            sensore I2C (es. AHT20+BMP280)
  ┌───────────────┐             ┌──────────────┐
  │  3V3          ├─────────────┤ VCC (VIN)    │
  │  GND          ├─────────────┤ GND          │
  │  GPIO6 (SDA)  ├─────────────┤ SDA          │
  │  GPIO7 (SCL)  ├─────────────┤ SCL          │
  └───────────────┘             └──────────────┘
```

Più sensori I2C: **in parallelo** sugli stessi fili (VCC con VCC, SDA con SDA, ...):

```
  3V3  ──┬──────────┬──────────┐
  GND  ──┼──┬───────┼──┬───────┼──┐
  SDA  ──┼──┼──┬────┼──┼──┬────┼──┼──┐
  SCL  ──┼──┼──┼──┬─┼──┼──┼──┬─┼──┼──┼──┐
        AHT20      BH1750      SCD40
```

### DS18B20 o DHT22 (filo singolo)

Serve una resistenza da **4,7 kΩ** tra il filo dati e 3,3 V (molti moduli ce l'hanno già).
Su questo pin va **un solo tipo**: o DS18B20 o DHT.

```
   ESP32-C3                        DS18B20 (sonda)          DHT22
  ┌──────────┐                   ┌──────────────┐        ┌──────────┐
  │  3V3     ├───┬───────────────┤ VCC (rosso)  │   o    │ VCC (+)  │
  │          │  [4,7 kΩ]         │              │        │          │
  │  GPIO10  ├───┴───────────────┤ DATA (giallo)│        │ DATA     │
  │  GND     ├───────────────────┤ GND (nero)   │        │ GND (−)  │
  └──────────┘                   └──────────────┘        └──────────┘
```

Se c'è già un altro sensore di temperatura, il DS18B20 diventa la **sonda** (seconda temperatura: es. acqua,
terreno, esterno con il cavo).

### Microfono MAX4466 (rumore)

```
   ESP32-C3                MAX4466
  ┌──────────┐           ┌──────────┐
  │  3V3     ├───────────┤ VCC      │
  │  GND     ├───────────┤ GND      │
  │  GPIO1   ├───────────┤ OUT      │
  └──────────┘           └──────────┘
```
Il livello va da 0 (silenzio) a 100 (fondo scala): non sono decibel veri, ma servono per le automazioni
(es. "rumore forte di notte"). Il trimmer sul retro del modulo regola la sensibilità.

### Sensore di gas MiCS-5524 (facoltativo)

È l'unico sensore che **non si riconosce da solo** (ha solo un'uscita analogica): si attiva togliendo il `;` dalla
riga `-DMICS_PIN=0` di `[env:nodo_sensori]` in `platformio.ini` e ricaricando il firmware. Solo da USB: il riscaldatore
consuma circa 30 mA.

```
   ESP32-C3 Super Mini                       MiCS-5524
  ┌───────────────┐                        ┌──────────┐
  │  5V           ├────────────────────────┤ 5V (VCC) │
  │  GND          ├──────────────┬─────────┤ GND      │
  │               │              └─────────┤ EN       │  (EN a GND = riscaldatore acceso)
  │  GPIO0        ├──┬── 100 kΩ ───────────┤ A0 (OUT) │
  └───────────────┘  └── 100 kΩ ── GND     └──────────┘
```
L'uscita del modulo arriva fino a 5 V: il partitore con due resistenze da 100 kΩ la dimezza (il GPIO regge al
massimo 3,3 V). La misura è la **resistenza del sensore in kΩ**, come la "qualità dell'aria" del BME680: più è alta,
più l'aria è pulita; scende con CO, alcol, solventi, fumo. Non è una concentrazione in ppm: serve per accorgersi dei
cambiamenti (es. `if (aria("cucina") < 50) avviso(...)`, con la soglia scelta guardando il grafico).
- La prima misura arriva **3 minuti** dopo l'accensione (il riscaldatore deve scaldarsi); i primi giorni di vita il
  sensore si assesta e i valori scendono o salgono piano.
- Il calcolo usa la resistenza di carico del modulo, `MICS_RL` (47 kΩ se non indicato): quando hai il modulo, guarda
  quella tra l'uscita A0 e GND e scrivila con `-DMICS_RL=...`.
- Se c'è anche un BME680, la "qualità dell'aria" viene dal BME680.

### Verificare cosa ha trovato

Collega il nodo al PC e apri il monitor seriale (`pio device monitor`): all'avvio stampa per esempio
```
Cerco i sensori...
Sensori: AHT20(0x38) BMP280(0x76) DS18B20
21.4 °C (AHT20)  48.0 % (AHT20)  1016.3 hPa (BMP280)  11.6 °C sonda (DS18B20)
```
Sulla pagina, in *Modifica* del dispositivo, la riga **Sensori** dice quali chip sta usando.
Scrivi `stato` nel monitor seriale per rifare la lettura.

> I sensori si cercano **all'accensione**: dopo averne aggiunto o tolto uno, premi **RESET**. Se all'accensione non
> ne trova nessuno (contatto incerto, sensore lento ad accendersi) riprova da solo: subito 3 volte, poi dopo 1, 5 e 15
> minuti (a batteria ai 3 risvegli successivi). Vale anche per il sensore del pannello. Se un sensore che c'era non
> risponde più, lo storico lo scrive ("sensore non risponde") e in ⚙ → **Diagnosi** c'è il pulsante
> **Cerca di nuovo i sensori**, che rifà la ricerca senza riavviare.

### La scatolina (versione USB)

Il disegno è in `case/C3 node/c3_node.scad`; i file da stampare sono `c3_node_bottom.3mf` e `c3_node_lid.3mf`
(coperchio a faccia in giù). La scheda scalda, quindi **i sensori stanno fuori**: si innestano nelle prese che escono
dal coperchio e restano in aria, lontani dalla C3.

1. Ritaglia una millefori di **13 × 25 fori** e stampa al 100 % la dima `c3_node_template.pdf`: allarga a 3 mm i 4 fori
   d'angolo (le viti).
2. **Sotto** la millefori salda due pettini femmina da 8 per la C3 (quadratini della dima); la C3 si infila capovolta,
   con la USB-C verso il bordo indicato.
3. **Sopra** salda i pettini femmina delle prese (pallini; il pallino grande è il VCC, segnato anche sul coperchio
   con un triangolino) e collegale alla C3:

| Presa | Pin (dal VCC) | C3 |
|---|---|---|
| I2C × 3 | VCC, GND, SCL, SDA | 3V3, GND, GPIO7, GPIO6 (le tre prese in parallelo) |
| 1W | VCC, segnale, GND | GPIO10, con una resistenza da 4,7 kΩ tra segnale e 3V3 |
| MIC | VCC, segnale, GND | GPIO1 |
| PIR | VCC, segnale, GND | GPIO3 (PIR o reed: firmware `nodo_pir` / `nodo_contatto`) |

4. Chiudi con 4 viti autofilettanti **M3 × 20** (attraversano coperchio e millefori e si avvitano nelle colonnine).
   Il pulsante BOOT si preme con uno stuzzicadenti dalla fessura sotto la scatola.

Un modulo con i pin in un altro ordine si collega alla presa con 4 cavetti Dupont femmina-femmina.

**Versione a batteria** (`case/C3 node/c3_node_battery.scad`, file `c3_node_battery_bottom.3mf` e
`c3_node_battery_lid.3mf`): la Super Mini sta sulla sua base di espansione ("ESP32-C3 Expansion Board"), la
LiPo piatta sotto la base (5 mm) con la spina nel JST. I pin G-V-S della base restano **a vista** ai due lati: i
sensori si collegano con cavetti Dupont femmina-femmina. Sopra la C3 passa un ponte; la USB-C si raggiunge dal tunnel
sul fianco. 4 viti M3 × 12 agli angoli; per il pulsante BOOT si toglie il coperchio.

## 7. Sensore di movimento (PIR) e contatto porta

Scheda ESP32-C3 Super Mini. Il segnale va su **GPIO3** (a batteria sveglia la scheda: servono GPIO0-5).

```
   PIR (AM312)                          contatto reed (porta/finestra)
  ┌──────────┐     ┌──────────┐        ┌──────────┐
  │ VCC      ├─────┤ 3V3      │        │ GPIO3    ├────┐
  │ OUT      ├─────┤ GPIO3    │        │          │   ═╪═  reed (si chiude con il magnete)
  │ GND      ├─────┤ GND      │        │ GND      ├────┘
  └──────────┘     └──────────┘        └──────────┘
                    ESP32-C3              ESP32-C3
```
- PIR: 1 = movimento. Contatto: porta chiusa = magnete vicino = reed chiuso; porta aperta = **Aperto**.
- Il reed non ha bisogno di resistenze: il firmware usa quella interna (anche in deep sleep).

## 8. Nodo motore (passo-passo)

Muove un motorino **28BYJ-48 da 5 V** con la sua schedina **ULN2003**: tende o tapparelle leggere, valvole,
mangiatoie, una persiana da puntare. Scheda ESP32-C3 Super Mini, ambiente `nodo_motore`.

```
   ESP32-C3 Super Mini           driver ULN2003                28BYJ-48
  ┌───────────────┐            ┌─────────────────┐
  │  GPIO4        ├────────────┤ IN1             │          (spina bianca
  │  GPIO5        ├────────────┤ IN2       motor ├══════════ a 5 fili)
  │  GPIO6        ├────────────┤ IN3             │
  │  GPIO7        ├────────────┤ IN4             │
  │  GND          ├─────┬──────┤ −               │
  └───────────────┘     │  ┌───┤ + (5 V)         │
                        │  │   └─────────────────┘
   alimentatore 5 V  (−)┘  └(+)    (anche il 5V della scheda, se l'alimentatore regge ~250 mA in più)
```
- Da fermo le bobine sono spente: il motore non scalda e non consuma (il riduttore tiene la posizione).
- Movimento ad **accelerazione costante**: parte e si ferma in modo dolce, anche con ■.

**Finecorsa (facoltativi)**: microswitch "normalmente aperti" che si chiudono quando il meccanismo li preme.

```
   ESP32-C3                 switch del chiuso (0 %)       switch dell'aperto (100 %)
  ┌──────────┐
  │  GPIO3   ├──────────────┐
  │  GPIO10  ├──────────────┼──────────────┐
  │  GND     ├────────┐    ═╪═ (COM / NO)  ═╪═ (COM / NO)
  └──────────┘        └─────┴──────────────┘
```
Si attivano dalla pagina (*⋯ → Taratura → Finecorsa*), senza riprogrammare:
- **Nessuno**: taratura a software (sotto).
- **Solo sul chiuso**: andando allo 0 % il motore prosegue piano finché non tocca lo switch. Così ritrova la posizione
  da solo, anche dopo un blackout. Il pulsante **Trova lo 0 % (finecorsa)** lo porta piano sullo switch; la corsa si
  tara poi con **Qui è aperto**.
- **Chiuso e aperto**: come sopra anche sul 100 %, e c'è la **taratura automatica**. Il motore va **piano** sullo switch
  del chiuso, poi su quello dell'aperto, e misura la corsa da solo.

Nell'uso normale con i finecorsa il motore va alla velocità scelta fino a poco prima della fine, poi si **accosta**
piano allo switch. In *Modifica* la riga **Switch** mostra in diretta se sono premuti (anche quando non sono in uso):
premili a mano per controllare i fili prima di attivarli.

**Taratura** (una volta, dalla pagina: *⋯ → Taratura*):
1. Con **−1 giro ◀◀ ◀ ▶ ▶▶ +1 giro** porta il motore dove deve stare **chiuso** → **Qui è chiuso (0 %)**
   (i pulsanti si possono premere più volte di fila: i passi si sommano; la corsa non ha limiti).
2. Portalo dove deve stare **aperto** → **Qui è aperto (100 %)**. Se l'hai portato "all'indietro", il verso si
   inverte da solo.
3. Scegli la **velocità** (oltre "Veloce" il 28BYJ-48 può perdere passi se fa fatica).
4. Con i due finecorsa: controlla con **◀** che il motore vada verso il chiuso (altrimenti **Inverti verso**), poi
   **Taratura automatica**.

**Uso**: sulla scheda del dispositivo la posizione in %, il cursore (il motore parte quando lo rilasci) e
**▼ ■ ▲** (chiudi, ferma, apri). Il tasto **BOOT** del nodo: pressione breve = va all'altro capo (o si ferma se
si sta muovendo). Con Alexa: "Alexa, apri / chiudi Tenda", "Alexa, imposta Tenda al 30 %".

Se manca la corrente mentre il motore si muove, la posizione diventa **incerta** (lo dice la scheda): con il
finecorsa del chiuso si risistema da solo all'accensione (piano), altrimenti rifai la taratura.

### La scatola

`case/Motor node/motor_node.scad`, file `motor_node_bottom.3mf` e `motor_node_lid.3mf` (coperchio a faccia
in giù). Dentro: la C3 sulla base di espansione con la LiPo sotto (al massimo circa 18 × 34 × 5 mm, oppure
25 × 31 × 5), infilata tra 4 angolari e su 2 pernini nei suoi fori, e il modulo ULN2003, che appoggia su 4 piedini
stampati (niente distanziali) e viene tenuto giù dal coperchio. Collegamenti con cavetti Dupont femmina-femmina:
GPIO4, 5, 6, 7 → IN1, IN2, IN3, IN4; V e G della base → + e − del modulo. La spina del motore si infila dallo
**scasso** in alto a sinistra (prendila di lato dall'intaglio nella parete); i fili dei finecorsa escono dal
passaggio sfondabile. Coperchio con 4 viti autofilettanti M3 × 10.

## 9. Alimentazione a batteria

Ambienti `*_batt`: il nodo dorme (deep sleep), si sveglia, misura, invia e torna a dormire.

```
   batteria LiPo / 18650 (3,7 V)
      (+) ──┬────────────────────────▶ pin 5V della Super Mini (ingresso del regolatore)
            │
          [1 MΩ]
            ├────────────────────────▶ GPIO4  (misura della batteria)
          [1 MΩ]    ┌── 100 nF ──┐
            │       │            │
      (−) ──┴───────┴────────────┴───▶ GND
```
- La pagina mostra la tensione; sotto **3,4 V** avvisa che è scarica.
- **Togli il LED rosso** di alimentazione della Super Mini: da solo consuma ~1 mA (svuota la batteria in poche settimane).
- Sensori: una lettura al minuto, invio se cambia qualcosa e comunque ogni 5 minuti. Offline dopo 16 minuti di silenzio.
- **Dimenticare l'abbinamento**: premi **RESET 5 volte di fila**, come su tutti i dispositivi (capitolo 11, "Reset").

## 10. Telecamera

ESP32-S3-CAM N16R8, ambiente `camera_s3`. Basta l'alimentazione USB (i pin della camera e della microSD sono già
sulla scheda). Si collega al WiFi come l'ESP rete: la prima volta accende la rete **`ESP-NOW-Home-Cam`**
per scegliere il WiFi di casa, con una password tutta sua che compare sul monitor seriale a ogni avvio (scrivila su
un'etichetta). Quando è collegata, la password è anche in fondo alle impostazioni della pagina della telecamera.

**Indirizzo ed etichetta con QR**: ogni telecamera (e il citofono) ha un nome fisso con le ultime 4 cifre del suo
MAC, per esempio `http://esp-now-home-cam-a1b2.local`, che resta lo stesso anche se il router le cambia l'IP. In ⚙ →
**Generali** → *Indirizzo* puoi aggiungere un **nome a scelta** (*giardino* → `http://giardino.local`; si può scrivere
anche insieme al WiFi, la prima volta) e aprire l'**etichetta** da stampare: un QR collega il telefono alla rete di
configurazione, l'altro apre la telecamera. L'etichetta si fa anche prima di dare alla telecamera un WiFi: collegati a
`ESP-NOW-Home-Cam` e apri `http://192.168.4.1/etichetta`. I nomi `.local` su Android dipendono dalla versione.
Non tutti i browser li aprono: l'indirizzo IP funziona sempre. La pagina in cui scegli il WiFi **lo mostra alla fine**, con
un tasto per copiarlo; se la password è sbagliata o la rete non si trova lo dice, e non cambia niente. Per preparare una
telecamera per un'altra casa usa **Salva lo stesso**.

**Impostazioni di fabbrica** (telecamere e citofono; lo stesso gesto vale su tutti i dispositivi, capitolo 11): premi **RST 5 volte di fila**, una ogni 2 secondi circa (va bene
anche togliere e ridare corrente). A ogni pressione la telecamera fa un debole colpetto di luce, lo stesso di ogni
accensione; alla quinta fa 6 lampi, cancella le impostazioni e riaccende la sua rete di configurazione. Oppure dalla sua
pagina: ⚙ → **Generali** → *Impostazioni di fabbrica* → **Ripristina**. Si cancellano WiFi, nome a scelta, abbinamento,
immagine, foto periodiche e movimento; restano il firmware, le foto sulla microSD e la password della rete di
configurazione, quindi l'etichetta vale ancora. Se era abbinata all'ESP rete, toglila dalla pagina e aggiungila di nuovo.

**Telecamera usata da sola** (senza ESP rete, per esempio regalata): il programma [Trova dispositivi](../finder/README.it.md)
per Windows, Mac e Linux la trova nella rete di casa e apre la sua pagina, senza cercare l'indirizzo IP. Trova anche
citofono, stampante 3D, pannelli ed ESP rete. Finché non è abbinata la telecamera non ha una chiave: la vede chiunque sia
sulla stessa WiFi.

Poi si aggiunge come gli altri dispositivi (capitolo 11). Sulla pagina: anteprima, **diretta**, flash (LED bianco)
e **Archivio e impostazioni** (foto salvate sulla microSD, intervallo, rilevamento del movimento con la zona da
controllare, **Regolazioni** dell'immagine). Sulla pagina della telecamera restano diretta e archivio; il tasto ⚙ apre
le impostazioni divise in **Generali**, **Regolazioni** e **Movimento**, come sulla pagina dell'ESP rete. Nelle Regolazioni: ribaltata e specchiata (montata a testa in giù: tutte e
due), luminosità, contrasto, colori, nitidezza, effetti, bilanciamento del bianco, esposizione e guadagno (automatici o a
mano) e alcune correzioni avanzate; con un'anteprima accanto. Quali ci sono dipende dal sensore (OV3660, OV2640...).
Valgono subito e restano dopo un riavvio; **Valori predefiniti** torna a quelli del sensore.

**Stato della microSD**, nelle informazioni della telecamera (pagina web: ⋯ → *Modifica*; pannello HMI: pressione
lunga sulla telecamera) e nella pagina della telecamera (⚙ → **Generali** → *microSD*): tipo di scheda, quanto è piena
(barra e %), spazio usato e libero, quanti giorni di foto ci sono nell'archivio e da quando, dimensione del log. Sotto
il 10 % libero la telecamera cancella da sola i giorni più vecchi (lì la barra diventa rossa). La telecamera lo manda all'ESP rete ogni minuto.

**Cancellare le registrazioni** (pagina della telecamera → ⚙ → **Generali** → *Cancella i dati*), come nei browser:
scegli il **periodo** (*ultima ora*, *oggi*, *ultima settimana*, *tutto*) e cosa cancellare (**foto e raffiche del
movimento**, **log della telecamera**), poi **Cancella** e un secondo tocco per confermare. I file si tolgono dalla
microSD della telecamera e non si recuperano; con tante foto ci vuole un po' (la pagina mostra quante ne ha già
tolte) e intanto non salva foto nuove. Tutti i periodi tranne *tutto* vogliono l'ora della telecamera (NTP).

**In Home Assistant**: aggiungi l'integrazione *MJPEG IP Camera* con *MJPEG URL*
`http://<IP della telecamera>:81/stream?k=<chiave>` e *Still image URL* `http://<IP della telecamera>/foto.jpg?k=<chiave>`
(niente utente né password, verifica SSL spenta). La chiave è nel link **Archivio e impostazioni** della finestra
della telecamera (il testo dopo `k=`, 32 caratteri); cambia se la telecamera viene abbinata di nuovo. Prenota l'IP
della telecamera nel router. Una sola diretta alla volta: mentre la guarda Home Assistant, la pagina torna alle foto.
Con MQTT acceso la telecamera compare da sola anche come sensore di movimento.

**Telecamere di altri sistemi** (per esempio telecamere ESPHome già usate da Home Assistant): *Impostazioni → Collegamenti → Telecamere
di altri sistemi → Aggiungi telecamera*, con nome, stanza, indirizzo della foto e, se c'è, della diretta. Con
`esp32_camera_web_server` di ESPHome di solito sono `http://<IP della telecamera>:8081/` (foto) e
`http://<IP della telecamera>:8080/` (diretta). Sulla telecamera non cambia niente. Si hanno anteprima e diretta, non il
flash, l'archivio o il rilevamento del movimento. Al massimo 8; non contano tra i dispositivi. Le immagini le legge il
browser, solo con la pagina aperta. Se la diretta non parte entro 10 secondi (spesso la sta guardando qualcun altro) si
torna alle foto. Queste telecamere spesso non hanno password: non aprire mai le loro porte sul router.

**Diagnostica**: con la microSD la telecamera tiene un registro dei suoi messaggi (`/log.txt` sulla scheda, con data e
ora, al massimo 2 MB), utile se ha smesso di rispondere: `http://<IP della telecamera>/api/log?sd=1&k=<chiave>`
oppure leggendo la scheda dal PC. Se perde la WiFi di casa per più di 15 minuti si riavvia da sola. Le impostazioni
(WiFi, abbinamento, risoluzione, movimento) hanno una copia di riserva nella memoria interna: se si rovinano, la
telecamera le ripristina da sola all'avvio.

**Citofono** (ambiente `citofono`: la stessa telecamera con la scheda audio ES8388 e il pulsante K2): quando
suonano, lo sanno tutte le pagine aperte, tutti i pannelli HMI e le chat Telegram (pagina: din-don e finestra con la
diretta; pannelli: la foto del citofono). La **prima postazione che prende la chiamata** la tiene e le altre
chiudono la loro finestra con "Ha risposto ...". Nella pagina la prende qualunque tocco dentro la finestra (diretta,
ascolta, parla, flash, l'immagine); chiuderla con × no, così continua a suonare altrove. Sul pannello col suo
firmware: un tocco sulla foto o **Rispondi**; sui pannelli ESPHome e sulla pallina Xiaozhi: ascoltare / rispondere.
Una chiamata si può prendere fino a 3 minuti dopo lo squillo.
Nella finestra della telecamera della pagina, **Ascolta** fa sentire il microfono del citofono e **Parla** manda la
tua voce: un tocco apre il microfono, un altro lo chiude, e si può parlare e ascoltare insieme (il citofono toglie
l'eco del suo altoparlante). I browser danno il microfono solo alle pagine HTTPS: dal PC si può dire a Chrome di
fidarsi dell'indirizzo dell'ESP rete (`chrome://flags` → *Insecure origins treated as secure*); dal telefono per ora
si ascolta ma non si parla. La scheda del citofono è fissa (pin nel capitolo 19): si carica come la telecamera, la
prima volta via USB dalla presa COM (tieni BOOT, premi RST).

## 11. Aggiungere un dispositivo

1. Sulla pagina premi **+** (*Aggiungi dispositivo*): la ricerca resta aperta **60 secondi**.
2. Accendi il dispositivo nuovo (oppure, se era già abbinato, premi il suo tasto **RST 5 volte di fila**). Un nodo
   appena caricato **con il cavo USB** si fa trovare da solo, anche se era abbinato: l'ESP rete lo riconosce e tiene
   nome, stanza e le scelte fatte dalla pagina (Alexa, MQTT, conferma, sensore del termostato, strada). Un
   aggiornamento via radio invece non gli fa perdere l'abbinamento. Anche un nodo alimentato già abbinato altrove (per esempio provato da chi l'ha preparato) si fa trovare da solo se **entro 30 secondi**
   dall'accensione la sua radio non risponde; lo stesso se la sua radio tace per 10 minuti. Resta abbinato alla radio
   di prima finché un'altra ESP rete non lo accetta. I nodi a batteria no: per loro serve RST 5 volte.
3. Compare nell'elenco con tipo e segnale: premi **Aggiungi ›**, scegli **nome** e **stanza**.
4. Fatto: da qui i messaggi sono cifrati con una chiave solo sua.

Dispositivi accesi fuori dai 60 secondi vengono ignorati (nessuno può aggiungersi da solo).

**Rimuovere**: *⋯* sul dispositivo → *Rimuovi dispositivo* (tocca due volte per confermare).
Un nodo a batteria va poi resettato a mano (RST 5 volte) per poterlo riabbinare.

**Reset: uguale su tutti i dispositivi.** Premi **RST 5 volte di fila**, una ogni 2 secondi circa (ognuna entro 5 s
dall'avvio precedente). Va bene anche togliere e ridare corrente 5 volte: è il modo per l'ESP-01S, che non ha tasti.
Non contano i riavvii dopo un aggiornamento, un crash o un calo di tensione. **Premi, aspetta il lampo, premi di
nuovo**: a ogni pressione contata il LED del dispositivo fa tanti lampi quante le pressioni fino a lì (LED blu del
C3 Super Mini e dell'ESP-01S relè, LED RGB dell'ESP rete, flash delle telecamere), alla quinta 3 lampi lunghi.
Che cosa fa dipende dal dispositivo:

| Dispositivo | RST 5 volte |
|---|---|
| Nodi (relè, motore, termostato, sensori, PIR, contatto, ESP-01S) | dimentica l'abbinamento: il nodo rimanda gli HELLO, pronto per **Aggiungi** |
| Telecamere, citofono, stampante 3D | impostazioni di fabbrica: WiFi, nome, abbinamento, impostazioni (capitolo 10) |
| Pannello C++ | impostazioni di fabbrica: WiFi, PIN e preferenze; riparte dalla schermata del WiFi e non va riabbinato |
| ESP rete | **solo il PIN** torna `1234` (capitolo 4): non si perde nient'altro |
| Radio | niente: non ha impostazioni sue |

**Muri spessi e più piani (rete a maglia)**: i nodi alimentati dalla corrente (relè, motore, termostato, sensori da USB,
ESP-01S) fanno anche da **ripetitori**. Non c'è niente da impostare: se un dispositivo non arriva alla radio, il
messaggio passa da un altro nodo a corrente che sente tutti e due (al massimo un passaggio), anche per l'abbinamento e
gli aggiornamenti. La cifratura resta tra radio e dispositivo: il ripetitore inoltra senza poter leggere. In **Modifica**
(e nella pagina di dettaglio del pannello):
- **Collegamento radio**: *diretto* o *tramite* quale nodo passa adesso, e la percentuale dei messaggi arrivati negli
  ultimi scambi (sotto il 90 % il collegamento è debole: avvicina la radio o metti un nodo a corrente a metà strada).
- **Strada verso la radio**: *Automatica* (consigliata), *Diretta* oppure *Tramite* un nodo scelto da te. Se la strada
  scelta non risponde, il messaggio prova comunque tutte le altre.
- **Fa da ripetitore per gli altri**: acceso di serie; si spegne per un nodo che non vuoi carico di messaggi altrui.

Serve il firmware del 2026-12 (versione 3) su radio, ESP rete e su tutti i nodi coinvolti; i nodi a batteria passano
dai ripetitori ma non ripetono (dormono). Un nodo con il firmware vecchio funziona come prima, solo diretto.

**Quanti**: fino a **60 dispositivi** in tutto. Di questi, al massimo **8 dispositivi WiFi** (telecamere, citofono, pannelli HMI
HMI) collegati insieme. Al massimo **12 collegamenti** aperti insieme con l'ESP rete (pagine, telefoni, pannelli,
telecamere). Un nodo con più relè o sensori vale uno.

## 12. La pagina web e l'app sul telefono

- Indirizzo: **`http://esp-now-home.local`** oppure l'IP dell'ESP rete. Si entra con il PIN; il browser lo ricorda.
- **Avvisi sulla salute** in alto nella pagina, in parole semplici e con che cosa fare: un dispositivo che riceve meno
  del 70 % dei messaggi (troppo lontano dalla radio: avvicinalo, o metti a metà strada un nodo alimentato a rete, fa
  da ripetitore da solo) o con il segnale WiFi scarso, un'ESP rete con poca memoria libera, la microSD dell'ESP rete
  quasi piena. Il pannello con il suo firmware mostra gli stessi avvisi in una striscia arancione nella home.
- **Conferma**: per un relè importante (per esempio il teleruttore generale), **⋯** → **Chiedi conferma prima di
  accendere o spegnere**: il primo tocco chiede "Spegnere?", il comando parte solo toccando di nuovo entro 4 secondi.
  Vale sulla pagina e sui pannelli con il firmware proprio, non per automazioni, Alexa, Telegram e MQTT.
- **Scheda unica**: più dispositivi (relè, sensori, contatti, movimento) in una scheda sola, per esempio le tante
  entità di Home Assistant di un unico apparecchio: **⋯** su uno di loro → **Unisci in una scheda sola…**. Le altre
  entità dello stesso apparecchio sono già proposte; per ognuna un'etichetta, l'ordine e **In vista**: quelle non in
  vista compaiono con **Mostra altri**, o da sole se vanno in allarme. Nomi, automazioni e storico non cambiano;
  **⋯** sulla scheda la modifica o la scioglie. Sul pannello con il firmware proprio è una tessera: il tocco la apre.
- **Ordine**: il pulsante **⇅** accanto al nome di una stanza sposta i suoi dispositivi con ▲ ▼; da lì **Ordine delle
  stanze** sposta le stanze. L'ordine lo tiene l'ESP rete, quindi il pannello HMI con il suo firmware mostra lo
  stesso, e dal pannello si cambia in *Impostazioni → Schermo → Riordina* (frecce = stanze, tocco su una stanza = i
  suoi dispositivi); quello che non hai ordinato resta in ordine alfabetico, in fondo ("Senza stanza" sempre ultima).
- In alto, il **tempo**: adesso e i prossimi 3 giorni (massima, minima, probabilità di pioggia dal 30 %). Le previsioni
  vengono da [Open-Meteo](https://open-meteo.com) (gratis, senza account), scaricate dall'ESP rete ogni ora per la
  posizione scelta in *Impostazioni → Generali → Casa*: senza posizione la striscia non compare. Dalla console:
  `meteo` (`meteo aggiorna` per scaricarle subito). L'icona di ogni giorno è il tempo tipico: pioggia o neve solo se
  ne è previsto almeno 1 mm con una probabilità di almeno il 40 %, altrimenti sole o nuvole dalla nuvolosità media
  (la nebbia del mattino non fa diventare nebbia tutto il giorno). **Tocca** il tempo di adesso o un giorno per il suo
  **dettaglio**: massima e minima, pioggia (probabilità e millimetri), vento, indice UV, alba e tramonto, e 12 ore, una ogni 2
  (oggi da adesso in poi).
  In *Impostazioni → Generali → Meteo* due aggiunte, spente di serie: **qualità dell'aria e pollini** (indice europeo
  da Open-Meteo: un pallino colorato, dal verde "buona" al viola "pessima", e nel dettaglio di oggi polveri e pollini) e
  **allerte meteo** gialle, arancioni e rosse della regione scelta (MeteoAlarm), lette
  ogni 3 ore: l'icona del tempo prende il colore dell'allerta e sotto compare da quando a quando vale.
- **Calendari** (per la pagina Calendario dei pannelli HMI): *Impostazioni → Collegamenti → Calendari → Aggiungi
  calendario*, con nome e colore, poi **un link iCal** (iCloud: nell'app Calendario, condividi il calendario e attiva
  *Calendario pubblico*, poi copia il link `webcal://…`; Google: *Impostazioni del calendario → Indirizzo segreto in
  formato iCal*) **oppure un file .ics** (al massimo 256 KB, per esempio un calendario esportato). Al massimo 6.
  L'ESP rete li rilegge ogni 15 minuti (subito con *Aggiorna adesso*) e tiene in memoria solo gli eventi del mese
  (al massimo 80); sotto ogni calendario c'è quanti eventi ha trovato o l'errore. Eventi ripetuti, eccezioni ed
  eventi annullati sono capiti. La memoria flash si scrive solo quando cambi i calendari o carichi un file; i file
  restano anche quando si aggiorna la pagina. Dalla console: `calendario` (`calendario aggiorna`). Nella pagina
  principale, sotto il meteo, una striscia mostra gli eventi di oggi e dei prossimi giorni; toccandola si apre il mese,
  con un punto sui giorni che hanno eventi (tocca un giorno per vederli). Dal computer il mese è sempre visibile
  accanto agli eventi, e su uno schermo largo meteo e calendario passano in una colonna a destra.
- I dispositivi sono divisi per **stanza**; *⋯* su ognuno apre nome, stanza, dettagli (e la taratura per i motori).
  - **Relè**: tocca l'interruttore. **Sensori**: temperatura e umidità in grande, le altre misure sotto.
  - **Motore**: posizione in %, cursore (parte quando lo rilasci), **▼ ■ ▲** = chiudi, ferma, apri.
  - **Termostato**: temperatura del suo sensore, soglia con **− / +**, **Spento / Auto / Acceso**; sensore, funzione
    e isteresi in **⋯** (capitolo 5).
  - **Telecamera**: anteprima; toccala per la diretta e l'archivio.
- **📈** sulla scheda di un sensore (o di un dispositivo a batteria): lo **storico** delle misure, in grafici su 24 ore,
  7 giorni, 30 giorni o un anno (passa con il dito o il mouse sul grafico per leggere i valori; su 30 giorni e un anno
  la fascia chiara è l'intervallo minimo–massimo). **Esporta CSV** scarica i dati mostrati. Solo con la microSD
  (capitolo 4).
- **↺** in alto (solo con la microSD): lo **storico eventi**, mese per mese, con un filtro (avvisi, online e offline,
  movimento e contatti) e l'esportazione CSV. Gli eventi nuovi compaiono con la finestra aperta. In fondo, come nei
  browser, gli eventi si possono cancellare: scegli *Ultima ora*, *Oggi*, *Ultima settimana* o *Da sempre*,
  **Cancella** e un secondo tocco per confermare. Si cancellano solo gli eventi; le misure restano.
- **</>** in alto: le automazioni. **⚙** : impostazioni, in quattro gruppi: **Generali** (lingua, tema,
  casa, PIN, esci), **Rete** (WiFi), **Collegamenti** (Alexa, MQTT, Telegram, Home Assistant, calendari, telecamere di altri
  sistemi), **Sistema** (ventola, storico,
  aggiornamento del firmware). Per cambiare WiFi: *Rete → Cambia rete*.
  Con le impostazioni aperte i dati (temperatura, ventola, segnale, ora...) si aggiornano ogni 5 secondi.
- **Lingua**: *Impostazioni → Generali → Lingua* → Italiano o English. Vale per il browser in cui la scegli (ognuno può avere la
  sua); di serie segue la lingua del browser. Anche gli avvisi dell'ESP rete vengono tradotti. La pagina della
  telecamera, aperta da "Archivio e impostazioni", prende la stessa lingua (e ha la sua scelta in *Impostazioni*).
  Il pannello HMI e la console seriale restano in italiano.
- **Tema**: *Impostazioni → Generali → Tema* → Automatico (chiaro o scuro come il dispositivo), Chiaro o Scuro. Come
  la lingua, vale per il browser in cui lo scegli.
- **Disposizione**: subito sotto, *Che cosa sta al centro della pagina* → Casa (le stanze, come sempre), **Una stanza
  alla volta** (le stanze come schede, a sinistra o in alto sul telefono, con la temperatura; si vede solo quella
  scelta), **Calendario**
  (il mese grande con gli eventi scritti nei giorni; il giorno toccato si vede nell'agenda accanto) o **Energia**
  (la potenza di adesso sommando i dispositivi che la misurano, i kWh di oggi e del mese dallo storico della microSD,
  il consumo di oggi ora per ora e chi consuma adesso). Le stanze restano sotto. Vale per il browser in cui la scegli:
  il tablet in cucina sul Calendario, il PC sull'Energia. Nelle altre disposizioni, se qualche dispositivo misura la
  potenza, sotto il calendario c'è un riassunto: adesso, oggi, il mese e i tre che consumano di più.
- **Energia** (stessa pagina, compare se qualche dispositivo misura la potenza; vale per tutta la casa, non solo per il
  browser): *Misura di tutta la casa* → il dispositivo sul contatore generale (per esempio il teleruttore generale).
  Allora la potenza e i kWh sono i suoi e gli altri dispositivi, che ci passano dentro, si mostrano ma non si
  sommano; senza, si sommano i dispositivi. Un dispositivo dentro un gruppo prende il nome del gruppo. I kWh di oggi e
  del mese vengono dal **contatore dell'energia** del dispositivo quando c'è (prese e teleruttori Tuya con la misura:
  l'ESP rete somma i Wh che mandano), altrimenti sono una stima dalla potenza salvata nello storico. Il contatore parte
  da quando c'è questa versione: il totale di sempre che mostra l'app Tuya resta nel suo cloud. Sotto si tolgono dal riassunto quelli che non servono.
  **Mostra anche il costo in euro** con il prezzo al kWh della bolletta (tutto compreso): accanto ai kWh compare la spesa.
- **Riquadri**: Arrotondati (di serie), **Squadrati** (angoli dritti, più dispositivi sullo schermo) o **Grandi**
  (un'unica griglia senza titoli, la stanza scritta in cima a ogni riquadro, testi e pulsanti grandi: per un tablet
  appeso da toccare e leggere da lontano). Vanno con
  ogni disposizione e con il tema chiaro o scuro; anche questi valgono per il browser in cui li scegli.
- Il **pallino** accanto a "Casa" è verde quando la pagina è collegata all'ESP rete e **lampeggia** a ogni messaggio
  (almeno ogni 5 secondi). Se smette di lampeggiare il collegamento è perso: la pagina si ricollega da sola.

**Come app sul telefono** (icona sulla schermata Home, si apre a tutto schermo). Le stesse istruzioni, con
l'indirizzo giusto già scritto, sono nella pagina: pulsante **📱** in alto.
- **iPhone**: apri l'indirizzo **IP** in Safari → *Condividi* → *Aggiungi alla schermata Home*.
- **Android**: in Chrome menu ⋮ → *Aggiungi a schermata Home*. Per averla a tutto schermo, una volta sola:
  `chrome://flags` → *Insecure origins treated as secure* → scrivi `http://<IP dell'ESP rete>` → *Enabled*
  → riavvia Chrome → menu ⋮ → *Installa app*.

Usa l'**IP** e non `esp-now-home.local`: così l'app funziona anche da fuori casa (capitolo 16).

## 13. Il pannello HMI

Due strade: un pannello **ESPHome** (con Home Assistant) riceve il componente `espnow_home`, descritto per primo;
oppure il pannello Guition usa **un firmware suo** e gli basta l'ESP rete ("Il pannello con il suo firmware", più sotto).

I pannelli touch con ESPHome (per esempio Guition ESP32-S3 480×480 con LVGL) si collegano all'ESP rete con il
componente in [`hmi/`](../hmi): mostrano i dispositivi negli **slot** e possono aggiungerne di nuovi dal display.

Il pacchetto è pensato per i pannelli costruiti con *esphome-modular-lvgl-buttons* (servono `hmi_slots.h` e la
pagina `main_config_page`); per altri progetti ESPHome il componente `espnow_home` si può usare da solo.

**Installazione** (in Home Assistant, cartella `/config/esphome/`):
1. Copia `hmi/components/espnow_home/` tra i componenti esterni del progetto del pannello, e `hmi/pages/`,
   `hmi/buttons/`, `hmi/custom_components/` al loro posto.
2. Nel file del pannello includi il pacchetto `pages/espnow_home.yaml` con le variabili:
   ```yaml
   packages:
     espnow_home: !include
       file: pages/espnow_home.yaml
       vars:
         enh_host: esp-now-home.local     # o l'IP dell'ESP rete
         enh_pin: !secret espnow_home_pin
         enh_room: Sala                   # stanza dei dispositivi aggiunti da questo pannello
   ```
3. In `secrets.yaml`: `espnow_home_pin: "1234"` (il PIN della pagina, tra virgolette). Compila e carica da ESPHome.

**Uso**:
- Tocco lungo su uno slot → scegli un dispositivo: quelli di ESP-NOW Home si chiamano **"ESP · nome"**.
- **Relè**: tocco = acceso/spento. **Sensori**: uno slot per misura (temperatura, umidità, pressione, luce, CO₂, ...).
- **Motore**: lo slot mostra la posizione sotto l'icona ("apre 35 %"); il tocco lo porta all'altro capo, o lo ferma
  se si sta muovendo. C'è anche lo slot sensore "posizione".
- **Termostato**: slot interruttore (acceso = automatico, spento = spento) con la temperatura sotto l'icona ("scalda
  20.4°" mentre scalda, altrimenti temperatura > soglia); lo slot sensore "temperatura" mostra quella del suo sensore.
- **Telecamere**: tocco = immagine.
- **Citofono**: quando suonano, il pannello si riaccende e mostra la sua telecamera a tutto schermo ("Suonano ·
  nome"); si chiude toccando l'immagine o con *Chiudi*, da solo dopo 60 secondi (`enh_ring_timeout`; una telecamera
  aperta dagli slot dopo 120, `enh_cam_timeout`). Per un pannello che non deve aprirsi: `enh_ring: "false"` tra le
  variabili.
- **Rispondere dal pannello** (facoltativo, pacchetto `pages/espnow_home_audio.yaml`): sulla diretta del citofono
  compaiono *Ascolta* e *Tieni per parlare* (si parla a turno: mentre si tiene premuto l'altoparlante del pannello
  tace). Il pannello **senza relè** ha già l'amplificatore (NS4168) con il connettore "Speak": basta un altoparlante
  da 4-8 ohm. Il microfono (INMP441) va aggiunto con qualche saldatura. Collegamenti e piedini in testa al file;
  la versione con i relè non ha audio a bordo.
- **Xiaozhi Ball** (pallina con assistente vocale ESPHome): con `pages/espnow_home_ball.yaml` diventa un citofono.
  Quando suonano fa il din-don e mostra la foto del citofono (ogni 10 s); tocco = rispondi / chiudi, dito tenuto =
  parla (a turno). L'assistente vocale resta. Gli agganci da fare nel file della pallina sono elencati in testa al
  pacchetto.
- *Config → Aggiungi*: cerca e abbina un dispositivo nuovo dal pannello.
- Facoltativo: `enh_relay` espone il relè del pannello come dispositivo di ESP-NOW Home.

### Il pannello con il suo firmware (senza Home Assistant)

Lo stesso pannello Guition ESP32-S3-4848S040 può usare un firmware di questo progetto al posto di ESPHome (ambiente
`hmi`, cartella [`src/hmi/`](../src/hmi)): serve solo l'ESP rete, non Home Assistant.

**Primo caricamento** (con il cavo USB; sostituisce ESPHome su quel pannello). Facoltativa ma consigliata, una copia
della flash vecchia per tornare indietro: `esptool.py --port /dev/ttyUSB0 read-flash 0 0x1000000 backup.bin` (si
rimette con `write-flash 0 backup.bin`). Poi `pio run -e hmi -t upload`. Da lì in poi via WiFi:
`pio run -e hmi -t ota --upload-port <IP del pannello>` (chiede il PIN della pagina salvato nel pannello). Durante un
aggiornamento il pannello mostra la percentuale mentre riceve il file, poi scrive "Installo..." e spegne lo schermo
per qualche secondo: è normale.

**Primo avvio**: il pannello mostra due codici QR. Con il telefono, il primo collega alla rete del pannello
(`ESP-NOW-Home-Pannello-XXXX`), il secondo apre la sua pagina di configurazione: scegli il WiFi di casa, scrivi la
password e il **PIN della pagina**, **Salva**. Il pannello si collega e va da solo alla home. Senza telefono,
**Configura qui sul pannello** apre la schermata del WiFi (password con la tastiera), poi le impostazioni chiedono il
PIN della pagina; l'ESP rete la trova da solo (`esp-now-home.local`, oppure scrivi il suo IP). La rete del pannello
si riaccende da sola quando il PIN è sbagliato o il WiFi manca da 2 minuti, e *Impostazioni → Rete → Configura dal
telefono* mostra di nuovo i codici QR. *Impostazioni → Sistema → Questo pannello → Etichetta del pannello* mostra i
due QR dell'etichetta (rete del pannello, indirizzo del pannello); *Stampa l'etichetta* mostra il QR della pagina da
stampare dal telefono.

**Schermate**: il pannello fa quasi tutto quello che fa la pagina web; restano solo sulla pagina la scrittura delle
automazioni e la configurazione delle integrazioni (broker MQTT, calendari, telecamere di altri sistemi).
- **Home**: ora, meteo (tocco = il dettaglio di oggi, con gli altri giorni e le ore), eventi di oggi e domani (tocco = il mese), poi i dispositivi per stanza. **Tocco** = il comando
  (relè acceso/spento, termostato automatico/spento, tenda all'altro capo); il nuovo stato si vede subito. Una
  telecamera: tocco = la diretta (più foto al secondo; se qualcun altro la sta già guardando, foto una dopo l'altra).
  Sensori, contatti e PIR al tocco non fanno nulla.
- **Tocco lungo** su qualsiasi dispositivo = la sua **pagina di dettaglio**: comandi (canali del relè, soglia e modo del
  termostato, cursore e ▼ ■ ▲ della tenda), misure, nome e stanza, "dopo un'interruzione di corrente", visibile su
  Alexa / MQTT (solo se quell'integrazione è accesa), sensore, riscaldamento/raffrescamento e isteresi del termostato,
  taratura della tenda (col PIN), strada verso la radio e "fa da ripetitore" (rete a maglia, capitolo 11),
  informazioni (tipo, segnale, collegamento, batteria, MAC) e **Rimuovi** (col PIN, poi un secondo
  tocco per confermare).
- **Storico** (con la microSD nell'ESP rete, capitolo 4, "Storico su microSD"): nella pagina di dettaglio **Grafici** (24 ore,
  7 giorni, 30 giorni con la fascia minimo-massimo, anno; il dito sul grafico mostra valore e ora) ed **Eventi** di quel
  dispositivo; l'icona dell'orologio con la freccia in alto nella home apre gli eventi di tutta la casa, mese per mese,
  filtrabili (Avvisi, Rete, Movimento). Quelli nuovi compaiono da soli.
- **+** in alto (accanto all'ingranaggio) = **Aggiungi dispositivo**: col PIN l'ESP rete ascolta per 60 s, i dispositivi
  trovati compaiono con tipo e segnale; se ne tocca uno, si dà nome e stanza.
- **Riposo**: dopo il tempo scelto senza tocchi: ora grande, temperatura di casa ed esterna, meteo e, in basso a
  sinistra, gli eventi di oggi non ancora finiti (o di domani), al massimo tre righe. Sopra il logo si può mettere
  un'**informazione a scelta**: un sensore, lo stato di un dispositivo, la batteria dell'UPS o la **stampa 3D**
  (percentuale e tempo che manca; si vede solo durante una stampa). Dalle schermate da leggere (dettaglio, stampa, grafici,
  eventi, calendario, meteo) il riposo arriva dopo almeno 5 minuti; dalle impostazioni mai. Il tocco resta attivo: un tocco in qualsiasi punto lo
  sveglia, e quel tocco non preme niente nella home; un tocco su uno dei giorni del meteo lo sveglia direttamente sul
  dettaglio di quel giorno.
- **Impostazioni** (ingranaggio), a gruppi come la pagina, ognuno con un riassunto sotto il nome:
  **Schermo** (luminosità, luminosità e tempo del riposo, orientamento 0°/90°/180°/270° di schermo e tocco insieme: il nuovo va confermato con il pulsante al centro entro 12 s, altrimenti torna com'era; temperature del riposo: "Dentro casa" con l'icona della casa con il termometro e "Fuori" con quella del sole con il termometro, ognuna con la sua umidità se il sensore ce l'ha; "Sopra il logo" = l'informazione a scelta; ordine di stanze e dispositivi) ·
  **Generali** (posizione della casa in sola lettura; **cambio del PIN dell'ESP rete**: PIN attuale, nuovo due volte:
  cambia per la pagina e per tutti i pannelli) · **Rete** (WiFi del pannello; indirizzo dell'ESP rete e PIN con cui il
  pannello entra: qui il pannello *impara* il PIN, non lo cambia) · **Collegamenti** (Alexa e MQTT accesi/spenti col
  PIN, "Collega un Echo", Echo autorizzati con "Dimentica"; MQTT va prima configurato dalla pagina) · **Sistema**
  (ventola della scatola: modo e soglie, stato dell'ESP rete, microSD, questo pannello).

**Il sensore di temperatura del pannello** (AHT10 su GPIO43/44, come negli HMI di Home Assistant): letto ogni 30 s,
−2 °C di correzione (il pannello lo scalda). È la temperatura di casa del riposo. Per averlo sulla pagina web, nello
storico e nelle automazioni abbina il pannello come un dispositivo qualsiasi: **Aggiungi dispositivo** sulla pagina,
compare come "Sensori" (WiFi), conferma con nome e stanza. Nota: GPIO43/44 sono anche la seriale: se il sensore
risponde la seriale si ferma dopo i messaggi di avvio (`-DSENSORE_PANNELLO=0` per tenerla durante le prove).

**Citofono**: quando suonano il pannello si accende con la foto del citofono e il pulsante **Rispondi**, poi
**Riaggancia** (senza microfono si ascolta soltanto). Il pannello senza relè ha l'amplificatore NS4168 (connettore "Speak", altoparlante da 4-8 ohm). Con un
microfono INMP441 (SCK/WS su BCLK/LRCLK dell'amplificatore, SD su GPIO41, L/R a GND; si compila con
`-DAUDIO_PIN_MIC=41`) si ascolta e si parla insieme: il pannello toglie l'eco del
suo altoparlante. Una chiamata dura al massimo 3 minuti. Sul pannello **con i relè** i piedini 1, 2, 40 comandano i
relè: lì l'audio non va usato.

**Abbina il telefono** (notifiche dell'iPhone, come uno smartwatch): *Impostazioni → Rete → Abbina il telefono*
(il pannello riparte; si accende e spegne anche dalla pagina web, *Impostazioni → Collegamenti → Bluetooth dei pannelli*). Poi sull'iPhone: *Impostazioni → Bluetooth*, tocca il nome che il pannello mostra
("ESP-NOW Home XXXX"), **Abbina** e consenti le notifiche. Ogni notifica compare in alto sul pannello: messaggi
(WhatsApp, SMS…) con **Cancella** (anche sul telefono) e **Nascondi** (solo qui); chiamate con **Rispondi** /
**Rifiuta**, poi **Riaggancia**. La voce resta sull'iPhone: il pannello ha solo il Bluetooth a basso consumo, non
quello delle cuffie. Un solo pannello si abbina al telefono e fa da ponte: le notifiche arrivano anche agli altri
pannelli e alla pagina web, e i loro tasti tornano al telefono attraverso il ponte. Il ponte va scelto vicino a dove
si tiene il telefono (portata del Bluetooth, una decina di metri). Il simbolo del Bluetooth accanto alla batteria (o
in alto a destra nel riposo) è blu col telefono collegato, grigio quando lo aspetta; lo stesso simbolo compare nella
pagina web accanto alla batteria (barrato se il telefono non è collegato: toccalo per sapere da quanto e come
ricollegarlo). Rispondere scrivendo non si può:
Apple lo concede solo all'Apple Watch. Con il Bluetooth acceso il pannello disegna a strisce più basse (resta più
memoria per il WiFi). Se dopo l'avvio il WiFi non si collega pur vedendo la rete, il pannello riparte una volta senza
Bluetooth e lo riaccende da solo appena il WiFi va bene; un router spento o che sta ripartendo non conta.

## 14. Automazioni

### Regole (con i menu, senza codice)

**</>** → **Regole** → **+ Nuova regola**. Una regola è "**quando** succede qualcosa, **allora** fai qualcosa":
- **Quando**: un dispositivo cambia stato (si apre, si chiude, si accende o si spegne, vede movimento, non risponde
  più...), una misura supera o scende sotto un valore (temperatura, umidità, luce, potenza...), a un'ora precisa,
  oppure all'alba o al tramonto (con minuti prima o dopo). Per stati e misure si può chiedere "da almeno N minuti di
  fila" (per esempio: porta aperta da 10 minuti).
- **Quali giorni** e **solo se**: è buio, è giorno, oppure tra due ore.
- **Allora** (fino a 4 azioni): accendi, spegni o commuta un relè, accendi per N minuti, manda un avviso (pagina,
  pannelli, cronologia, Telegram), porta una tenda a una posizione, imposta un termostato.

Una regola scatta una volta, nell'istante in cui il suo "quando" diventa vero. Nell'elenco: casella attiva/spenta,
la regola in una frase, l'ultima volta che è scattata, **Prova adesso** (esegue subito le azioni), **Modifica** e
**In codice** (scrive la stessa regola in C nel codice qui sotto, come funzione `regola_N()`, e la toglie
dall'elenco; da lì si cambia come codice). Le regole seguono la stessa pausa del codice e restano nella copia di
sicurezza e negli aggiornamenti.

### Codice (per i casi più complicati)

Si scrivono in un C semplificato direttamente dalla pagina (**</>**), poi *Verifica* e *Salva e attiva*.
Girano sull'ESP rete 10 volte al secondo. Con la microSD ogni versione salvata viene copiata anche sulla scheda
(capitolo 4, "Storico su microSD"). Ci si riferisce ai dispositivi **con il loro nome**.

Lo stato si vede in *Impostazioni → Generali → Automazioni*: lì (o nell'editor **</>**) **Metti in pausa** ferma
tutte le automazioni, anche quelle scritte in `automazioni.cpp`, finché non si preme **Riprendi** (la pausa resta
anche dopo un riavvio; in alto nella pagina compare l'avviso "Automazioni in pausa"). Un `accendi_per()` già partito
si spegne comunque all'ora prevista.

```c
// Corridoio: con il movimento, se è buio, luce accesa per 3 minuti
if (quando(movimento("PIR corridoio")) && buio(0))
  accendi_per("Luce corridoio", 180);

// Luci del giardino: dal tramonto alle 23:30
if (quando(dopo_tramonto(0))) accendi("Luci giardino");
if (alle(23, 30)) spegni("Luci giardino");

// Porta aperta di notte: avviso sulla pagina
if (quando(aperto("Porta ingresso")) && tra(23, 0, 6, 0))
  avviso("Porta aperta alle %02d:%02d", ora(), minuto());

// Bagno umido: aspiratore
if (umidita("Clima bagno") > 70) accendi("Aspiratore");
if (umidita("Clima bagno") < 60) spegni("Aspiratore");

// Tenda: si apre a metà al mattino, si chiude al tramonto
if (alle(8, 0)) muovi("Tenda soggiorno", 50);
if (quando(dopo_tramonto(0))) muovi("Tenda soggiorno", 0);

// Aria viziata (sensore SCD40): avviso
if (quando(co2("Clima soggiorno") > 1200)) avviso("Apri le finestre: CO2 alta");
```

| Funzione | Cosa fa |
|---|---|
| `temperatura(n)` `umidita(n)` `pressione(n)` `luce(n)` `co2(n)` `rumore(n)` `temperatura_sonda(n)` `batteria(n)` | letture (se manca il dato: `isnan(valore)` è vero) |
| `acceso(n)` `spento(n)` `aperto(n)` `chiuso(n)` `movimento(n)` `online(n)` | vero/falso |
| `accendi(n)` `spegni(n)` `commuta(n)` `accendi_per(n, secondi)` | comandi (il canale è un secondo numero facoltativo: `accendi("Luci", 1)`) |
| `muovi(n, pct)` `ferma(n)` `posizione(n)` `in_movimento(n)` | motore passo-passo (posizione 0-100 %) |
| `imposta_soglia(n, gradi)` `soglia(n)` | termostato: cambia / legge la soglia (es. 18 °C di notte). `accendi`/`spegni` = automatico/spento, `acceso` = relè acceso adesso |
| `stampa_in_corso(n)` `stampa_percentuale(n)` `stampa_manca(n)` | stampante 3D via USB (`stampante/`, in prova): sta stampando (anche in pausa), % fatta, minuti che mancano |
| `avviso("testo", ...)` | messaggio sulla pagina (come `printf`) |
| `ora()` `minuto()` `giorno_settimana()` `alle(h, m)` `tra(h1, m1, h2, m2)` | tempo |
| `buio(min)` `giorno(min)` `dopo_alba(min)` `dopo_tramonto(min)` | sole (serve la posizione in *Impostazioni → Generali → Casa*) |
| `quando(condizione)` | vero **una volta** quando la condizione diventa vera |
| `ogni(secondi)` `cambiato(valore)` | ripetere / accorgersi dei cambiamenti |

L'elenco completo è nell'**aiuto** dell'editor. Un errore mostra la riga; se un'automazione blocca la scheda per
tre volte di fila, le automazioni si disattivano da sole (avviso sulla pagina) finché non le correggi.

## 15. Alexa, MQTT, Telegram, Home Assistant, Tuya e Shelly

### Alexa

Alexa vede relè, motori e termostati come **luci** (per un motore la luminosità è la posizione; un termostato acceso =
automatico, spento = spento), senza skill e senza cloud.

L'ESP rete si presenta ad Alexa come un bridge Philips Hue, e un bridge Hue sa descrivere **solo luci**: ad Alexa
arriva quindi solo quello che si può comandare come una luce.

| Dispositivo | Su Alexa | Cosa si può dire |
|---|---|---|
| Relè (ogni canale; anche il relè di un pannello e gli interruttori di Home Assistant) | sì, luce | "accendi / spegni Luce soggiorno" |
| Motore (tende, tapparelle, valvole) | sì, luce dimmerabile | "apri / chiudi Tenda", "imposta Tenda al 30 %" |
| Termostato | sì, luce | "accendi Termostato" = automatico, "spegni" = spento (la soglia no) |
| Sensori (temperatura, umidità, pressione, luce, CO₂...) | **no** | — |
| PIR, contatti porta/finestra | **no** | — |
| Telecamere, citofono | **no** | — |

Per avere anche i sensori su Alexa: accendi **MQTT** (qui sotto), così tutti i dispositivi compaiono in Home
Assistant, e da Home Assistant li porti su Alexa (Nabu Casa o la skill Alexa di Home Assistant). Luci, tende e
termostati possono restare sull'emulazione Hue, che funziona senza internet.
1. *Impostazioni → Collegamenti → Alexa*: attiva, poi **Collega un Echo** (la finestra resta aperta 5 minuti).
2. Nell'app Alexa: *Dispositivi → + → Aggiungi dispositivo → Luce → Altro → Cerca dispositivi*.
3. "Alexa, accendi Luce soggiorno". Un relè si nasconde ad Alexa da *Modifica → Visibile su Alexa*.

**Account Amazon: liste, annunci, timer e sveglie** (facoltativo). Nella stessa sezione, **Collega le liste di Alexa**:
si entra ad Amazon una volta, nel proprio browser (la password resta ad Amazon), e si incolla l'indirizzo della pagina
finale. È un accesso **non ufficiale**, lo stesso di Home Assistant: se Amazon cambia qualcosa può smettere di
funzionare. L'ESP rete lo usa con calma, una richiesta alla volta, e tiene l'accesso solo per sé.
- **Liste** (Spesa, Cose da fare): nella pagina e sui pannelli, si aggiungono, si spuntano e si tolgono voci. Finché
  Amazon non conferma, la voce ha il simbolo dell'attesa; se non va, l'ESP rete riprova da solo.
- **Annunci**: le automazioni fanno parlare gli Echo (azione *Fai un annuncio sugli Echo*, `annuncia()` nel codice),
  su tutti o solo su quelli scelti; **Prova** ne manda uno subito.
- **Timer e sveglie**: quelli attivi degli Echo (timer, sveglie e promemoria delle prossime 24 ore) compaiono nella
  pagina e sui pannelli, solo quando ce n'è qualcuno.

### MQTT (Home Assistant, Node-RED, openHAB…)

Facoltativo e **spento di serie**: finché è spento l'ESP rete non apre nessun collegamento. Serve un **broker** MQTT
nella rete di casa (in Home Assistant: il componente aggiuntivo *Mosquitto broker*, poi l'integrazione *MQTT*).
1. *Impostazioni → Collegamenti → MQTT*: spunta **Usa MQTT**, poi scrivi l'indirizzo del **Broker** (es. l'IP di Home Assistant),
   la **Porta** (di solito 1883), **Utente** e **Password** del broker (in Home Assistant, un utente creato apposta)
   → **Salva**. La riga **Stato** dice **collegato**, oppure perché non lo è.
2. Con **Discovery di Home Assistant** spuntato i dispositivi compaiono da soli in Home Assistant (*Impostazioni →
   Dispositivi e servizi → MQTT*), con il nome e la stanza della pagina: relè = interruttori, motore = tapparella
   (posizione 0-100 %), termostato = clima (spento / riscalda o raffresca, soglia), sensori, movimento e contatti,
   tensione e batteria scarica, segnale (disattivato di serie). Rinominando o togliendo un dispositivo dalla pagina
   si aggiorna anche Home Assistant.
   Un dispositivo si lascia fuori da MQTT con **Modifica → Visibile su MQTT** (anche dalla pagina di dettaglio del
   pannello): le sue entità e i suoi argomenti conservati vengono tolti e i comandi MQTT per lui sono ignorati.
3. Gli altri programmi (Node-RED, openHAB, ioBroker…) usano direttamente gli argomenti. Prefisso `enh` (si può
   cambiare); `<id>` = il numero del dispositivo che si vede in **Modifica**:

| Argomento | Contenuto |
|---|---|
| `enh/status` | `online` / `offline` (l'ESP rete; `offline` anche quando sparisce) |
| `enh/<id>/state` | stato in JSON, es. `{"name":"Lampada","room":"Sala","type":"rele","on":[true],"rssi":-52}`; secondo il dispositivo anche `temp`, `hum`, `press`, `lux`, `co2`, `batt` (V), `lowBatt`, `active` (movimento / contatto aperto), `pos`, `moving`, `thermo` |
| `enh/<id>/avail` | `online` / `offline` (il dispositivo) |
| `enh/<id>/set/relay1` | `ON`, `OFF` o `TOGGLE` (`relay2`… per gli altri canali) |
| `enh/<id>/set/position` | motore: `0`-`100` |
| `enh/<id>/set/cover` | motore: `OPEN`, `CLOSE`, `STOP` |
| `enh/<id>/set/mode` | termostato: `off`, `auto`, `on` |
| `enh/<id>/set/setpoint` | termostato: soglia in °C, es. `21.5` |

L'ESP rete resta al comando: pagina, HMI, automazioni e Alexa funzionano anche senza broker, e i comandi che arrivano
da MQTT passano dagli stessi controlli di quelli della pagina. Gli stati sono *conservati* (retained): chi si collega
dopo trova subito l'ultimo stato. MQTT semplice su TCP (senza TLS), dentro la rete di casa come la pagina.

### Telegram (notifiche sul telefono, anche fuori casa)

Facoltativo e **spento di serie**. È l'ESP rete che chiama i server di Telegram (HTTPS): nessuna porta aperta sul
router, nessuna VPN, nessun altro computer. Le notifiche arrivano anche con la pagina chiusa e il telefono fuori casa.
1. Su Telegram scrivi a **@BotFather**, manda `/newbot`, scegli nome e nome utente del bot: BotFather risponde con un
   **token** (`123456789:AA…`). Tienilo per te: chi lo ha comanda il bot.
2. **Impostazioni → Collegamenti → Telegram**: spunta **Usa un bot Telegram**, incolla il **token**, scegli le
   **notifiche** → **Salva**. La riga **Bot** mostra `@nome` del bot quando il token funziona.
3. **Collega una chat** (la finestra resta aperta 5 minuti), poi scrivi `/start` al bot dal telefono (o in un gruppo
   dove l'hai aggiunto). Al massimo 4 chat; solo le chat collegate ricevono le notifiche e possono dare comandi, le
   altre ricevono un rifiuto. **Togli** ne scollega una; **Manda una prova** manda un messaggio di prova.

Notifiche da scegliere: citofono (con la foto della telecamera), avvisi delle automazioni (`avviso()`), errori
(dispositivo che non risponde, automazioni ferme), batteria scarica, ESP rete riaccesa (per esempio dopo
un'interruzione di corrente); spente di serie: dispositivi offline / di nuovo online, movimento, porte e finestre
aperte / chiuse.

Comandi nella chat (il nome può essere anche solo una parte, per esempio `cucina`):

| Comando | Cosa fa |
|---|---|
| `/stato` | come sta la casa: dispositivi, misure, quelli offline |
| `/accendi nome` `/spegni nome` | relè acceso / spento (`nome 2` per il canale 2); termostato in automatico / spento |
| `/apri nome` `/chiudi nome` | motore (tenda) tutto aperto / chiuso |
| `/foto nome` | foto di una telecamera (senza nome se ce n'è una sola) |
| `/aiuto` | l'elenco dei comandi |

Una notifica parte entro ~2 s. Senza internet la casa funziona lo stesso; le notifiche di quel momento vanno perse.

### I dispositivi di Home Assistant in ESP-NOW Home

Il contrario di MQTT: luci, interruttori e sensori che stanno già in Home Assistant (Zigbee, Tuya, Shelly…)
compaiono sulla pagina, sui pannelli, nelle automazioni, nello storico e nei comandi di Telegram come i dispositivi
ESP-NOW. Facoltativo e **spento di serie**. Niente broker: l'ESP rete si collega all'API WebSocket di Home Assistant
(`ws://<indirizzo>:8123/api/websocket`) e segue solo le entità scelte.
1. In Home Assistant: il tuo **profilo → Sicurezza → Token di accesso a lunga durata → Crea token**, e copialo (Home
   Assistant lo mostra una volta sola).
2. **Impostazioni → Collegamenti → Home Assistant**: spunta **Usa i dispositivi di Home Assistant**, scrivi
   **Indirizzo** (`homeassistant.local` o l'IP) e **Porta** (8123), incolla il **token** → **Salva**. La riga
   **Stato** dice **collegato** con la versione di Home Assistant, oppure perché no.
3. **Aggiungi da Home Assistant**: l'elenco delle entità utilizzabili, con la ricerca. Scegline una, dalle un nome e
   una stanza → **Aggiungi**. Un sensore può unirsi a un dispositivo sensori di Home Assistant già aggiunto
   (**Dispositivo → Insieme a …**): così temperatura e umidità della stessa stanza fanno una sola card.

| Entità di Home Assistant | Diventa |
|---|---|
| `switch`, `light`, `input_boolean`, `fan` | relè a un canale (accendi, spegni, commuta) |
| `binary_sensor` movimento / occupazione / presenza / in movimento / vibrazione | sensore di movimento |
| gli altri `binary_sensor` (porta, finestra, garage…) | contatto porta/finestra (on = aperto) |
| `sensor` di temperatura (°C o °F), umidità, pressione, luce (lx), CO2, potenza (W), energia (kWh), corrente (A), tensione (V) | dispositivo sensori (una seconda temperatura diventa la "sonda") |

Al massimo 48 entità. **Togli** nell'elenco smette di usare un'entità (il dispositivo se ne va con la sua ultima
entità); **Rimuovi** in **Modifica** toglie tutto il dispositivo. Questi dispositivi non vanno mai su MQTT (sarebbero
doppi in Home Assistant) e su Alexa solo se spunti **Visibile su Alexa**. Se Home Assistant è spento o non risponde
risultano offline (un solo avviso, non un evento per dispositivo) e tornano da soli; i dispositivi ESP-NOW non ne
risentono. WebSocket semplice senza TLS, dentro la rete di casa.

### I dispositivi Tuya / Smart Life, in locale

Prese, interruttori e teleruttori Tuya (app Smart Life o Tuya Smart) comandati **direttamente in rete**, senza cloud e
senza Home Assistant: l'ESP rete parla con ogni dispositivo con il protocollo locale Tuya (versioni 3.3, 3.4 e 3.5).
Compaiono come gli altri dispositivi ("Online · Tuya"): pagina, pannelli, automazioni, storico, Telegram; Alexa e MQTT
si accendono dalla scheda del dispositivo (spenti di serie, per non avere doppioni se ci sono ancora nell'app o in
Home Assistant).

Serve la **chiave locale** di ogni dispositivo: l'ESP rete la scarica da solo, una volta sola, senza computer.
1. Nell'app: **Io → ⚙ Impostazioni → Account e sicurezza → User Code**.
2. Nella pagina **Impostazioni → Collegamenti → Dispositivi Tuya** (o sul pannello **Impostazioni → Collegamenti →
   Aggiungi dispositivi Tuya**, con il PIN): scrivi lo User Code e tocca **Collega l'app Smart Life**.
3. Compare un QR (vale 3 minuti). Nell'app **+ → Scansiona**, inquadralo e conferma (l'app dice "Home Assistant": è
   lo stesso accesso, niente account sviluppatore). Il QR va inquadrato da un altro schermo: se la pagina è aperta sul
   telefono, usa il pannello o un computer.
4. L'ESP rete scarica dispositivi e chiavi e li trova in rete dai loro annunci: compare l'elenco, **Aggiungi** quelli
   che vuoi (sul pannello: tocca il dispositivo, poi nome e stanza).

L'accesso al cloud non si conserva: finito lo scaricamento l'ESP rete lo dimentica, e le chiavi restano solo
nell'ESP rete. In alternativa le chiavi si prendono sul computer con `tools/tuya_chiavi.py` (vedi l'inizio del file)
e si carica il file che scrive con **Carica il file dei dispositivi…**.

| Dispositivo Tuya | Diventa |
|---|---|
| interruttore (`switch_1`, `switch`, `switch_led`) | relè a un canale |
| potenza, tensione, corrente, energia (contatore: i Wh che il dispositivo manda, sommati), temperatura, umidità | dispositivo sensori "*nome* misure" |

Al massimo 16 dispositivi. L'ESP rete tiene un collegamento sempre aperto con ciascuno: i cambi fatti dall'app o dal
pulsante arrivano subito. Se il router cambia l'indirizzo di un dispositivo, lo ritrova da solo dai suoi annunci.
Non si usano in locale: i dispositivi a batteria (dormono e parlano solo con il cloud), le telecamere e i telecomandi
IR. Un dispositivo accetta **un solo collegamento locale alla volta**: se lo usa un altro programma (per esempio
LocalTuya), l'ESP rete non riesce a collegarsi. La chiave cambia solo se riabbini il dispositivo nell'app: in quel
caso **Togli** il dispositivo, rifai l'accesso con il QR e aggiungilo di nuovo.

### I dispositivi Shelly, in locale

Relè, prese e misuratori Shelly comandati **direttamente in rete**, senza cloud e senza Home Assistant, sia i modelli
Gen1 (Shelly 1, 1PM, 2.5, Plug S…) sia i Gen2 e successivi (Plus, Pro, Mini, Gen3, Gen4). Non servono chiavi: solo
l'indirizzo. *Impostazioni → Collegamenti → Dispositivi Shelly*: **Cerca in rete** li trova da soli (o scrivi
l'indirizzo), poi **Aggiungi**. Se lo Shelly ha la password, va tolta nella sua pagina o nell'app Shelly.

| Shelly | Diventa |
|---|---|
| relè (fino a 4) | relè con un canale per ognuno |
| potenza, tensione, corrente, energia (il contatore dello Shelly), temperatura | dispositivo sensori "*nome* misure" |

Al massimo 8. L'ESP rete legge ognuno ogni 5 secondi: i cambi fatti dall'app o dal pulsante arrivano entro quel tempo.
Come per Tuya, Alexa e MQTT si accendono dalla scheda del dispositivo. Dai un indirizzo fisso allo Shelly nel router:
se cambia, **Togli** e aggiungilo di nuovo.

## 16. Accesso da fuori casa

Gli ESP non sono mai esposti direttamente a internet: si usa una **VPN**. Due strade separate:
- **La VPN del router di casa** (molti router hanno un server OpenVPN o WireGuard): sul telefono l'app della VPN del
  router accesa → apri l'**IP** dell'ESP rete. Non serve altro in casa, nemmeno Home Assistant.
- **Tailscale** installato su un computer sempre acceso di casa (per esempio come app di Home Assistant) in modalità
  *subnet router* (annuncia la rete di casa, es. `192.168.1.0/24`): nessuna porta da aprire sul router. Sul
  telefono: app Tailscale accesa → apri l'**IP** dell'ESP rete.

I nomi `.local` da fuori non funzionano.

## 17. Aggiornare il firmware senza cavo

**Aggiornamenti automatici** (il modo facile): ogni giorno l'ESP rete chiede a GitHub se c'è una versione nuova; se
c'è, compare un avviso in alto nella pagina e in *Impostazioni → Sistema → Aggiornamenti*, con la versione installata
e quella nuova. **Aggiorna tutto** aggiorna un dispositivo alla volta, con un elenco che mostra come è andata per
ognuno: prima i nodi radio (quelli a batteria al prossimo risveglio), poi telecamere, citofono, pannelli e stampante
3D, poi la radio, la pagina e per ultima l'ESP rete. Un dispositivo che non risponde, o il cui firmware non è nella
versione pubblicata (per esempio il reed a batteria), viene saltato: se era solo spento o
non raggiungibile, l'ESP rete se lo ricorda e "Aggiorna tutto" resta disponibile (con l'elenco dei *rimasti indietro*)
per aggiornare solo lui: l'avviso compare quando torna acceso, non finché è spento. Quello il cui firmware non è nella versione pubblicata va aggiornato a
mano come sotto. **Ferma** si ferma dopo il dispositivo in corso. Il pannello con il suo firmware ha la
stessa sezione (*Impostazioni → Sistema*), con il PIN. Il firmware caricato a mano (sotto) non viene confrontato con
la versione pubblicata: si aggiorna di nuovo al prossimo "Aggiorna tutto".

- **Dalla pagina**: *Impostazioni → Sistema → Aggiornamento del firmware* → scegli il dispositivo e il file `.bin`
  (si trova in `.pio/build/<ambiente>/firmware.bin`) → **Aggiorna**.
- **Da PlatformIO**:
  ```
  pio run -e rete -t ota              # ESP rete
  pio run -e rete -t otafs            # pagina web (poi ricaricala nel browser)
  pio run -e radio -t ota             # ESP radio
  pio run -e nodo_sensori -t ota      # un nodo (se ce n'è più d'uno: --upload-port <id o nome>)
  pio run -e nodo_esp01s -t ota       # relè ESP-01S (sensori: -e nodo_esp01s_sensori)
  pio run -e camera_s3 -t ota         # telecamera (citofono: -e citofono)
  pio run -e hmi -t ota --upload-port <IP del pannello>   # pannello HMI col suo firmware
  ```
  Indirizzo e PIN: `custom_ota_host` / `custom_ota_pin` in `platformio.ini`, oppure le variabili `ENH_HOST` / `ENH_PIN`.
- L'ESP rete rifiuta un firmware del tipo sbagliato (es. quello di un relè su un sensore, o quello di un nodo ESP32
  su un modulo ESP-01S).
- Durata indicativa: ESP rete ~30 s, radio ~45 s, nodo ESP32-C3 ~1 minuto, relè ESP-01S ~20 s.
- I nodi a batteria ricevono l'aggiornamento al risveglio successivo e restano svegli finché non finisce.

## 18. Sicurezza

Il sistema funziona solo dentro casa: niente cloud, niente account, e niente è raggiungibile da internet.

**Cosa è protetto**

| Parte | Protezione |
|---|---|
| Radio (nodi ⇄ ESP radio) | dopo l'abbinamento ogni messaggio è cifrato e autenticato con **AES-128-GCM**, con una **chiave diversa per ogni nodo**. Un vicino con un ESP32 non può né leggere i messaggi né mandare comandi falsi. Un **contatore** che non si ripete mai, neanche dopo un blackout, scarta i messaggi registrati e rimandati (*replay*) |
| Ripetitori (rete a maglia) | il nodo che fa da ripetitore inoltra il messaggio così com'è: non ha la chiave dell'altro e non può né leggerlo né cambiarlo |
| Abbinamento | un dispositivo nuovo viene accettato solo nei **60 s** dopo **Aggiungi dispositivo**, e solo dopo la conferma dalla pagina o dall'HMI |
| Pagina web, app, HMI | accesso con il **PIN**; poi il browser tiene un token casuale (64 bit dal generatore hardware del chip; al massimo 16 dispositivi ricordati). **5 PIN sbagliati = 1 minuto di blocco**, sia per la pagina sia per l'OTA. Cambiare il PIN fa uscire tutti i dispositivi ricordati |
| Dispositivi WiFi (relè dell'HMI, telecamere) | possono mandare comandi solo con il PIN o con la chiave ricevuta all'abbinamento; altrimenti possono solo farsi trovare durante la ricerca di 60 s |
| Telecamere | foto, live e archivio richiedono la chiave della telecamera, impostata dall'ESP rete all'abbinamento |
| Alexa | spenta di default; quando è accesa risponde solo agli Echo collegati durante la finestra **Collega un Echo** di 5 minuti (gli altri ricevono un errore) |
| Aggiornamento del firmware (OTA) | richiede il PIN; l'ESP rete rifiuta un firmware del tipo sbagliato e ne controlla l'MD5 prima di attivarlo |
| MQTT | spento di serie; la password del broker resta nell'ESP rete e non viene mai rimandata alla pagina |
| Telegram | spento di serie; il token del bot resta nell'ESP rete e non viene mai rimandato alla pagina; ricevono le notifiche e danno comandi solo le chat collegate nella finestra di 5 minuti di **Collega una chat**. I messaggi passano dai server di Telegram |
| Dispositivi di Home Assistant | spento di serie; il token di accesso resta nell'ESP rete e non viene mai rimandato alla pagina. Dà pieno accesso a Home Assistant: l'ESP rete lo usa solo per leggere le entità scelte e accenderle e spegnerle. Se perdi l'ESP rete, revocalo in Home Assistant |
| Da fuori casa | nessuna porta aperta sul router: solo attraverso una VPN (quella del router o Tailscale, capitolo 16), che è cifrata |

**Limiti noti**
- **La chiave viaggia in chiaro una volta**, all'abbinamento (PAIR_OK). Chi ascoltasse proprio in quei 60 s, a
  portata di radio, potrebbe catturarla. Abbina i dispositivi quando non c'è nessuno di sospetto nei paraggi; è
  previsto uno scambio di chiavi (ECDH).
- **La pagina usa HTTP, non HTTPS**: dentro la rete di casa PIN, token e chiave delle telecamere viaggiano in chiaro.
  Li vede solo chi è già collegato alla tua WiFi, che a sua volta è cifrata (WPA2/WPA3). Da fuori viaggiano dentro
  la VPN.
- **Il PIN è corto** (4-8 cifre). Con 4 cifre, chi è già sulla tua WiFi può provarle tutte in circa 33 ore.
- **Accesso fisico = controllo completo**: con il cavo USB si leggono le chiavi e dalla console seriale si imposta
  un PIN nuovo (è così che si recupera un PIN dimenticato). Il firmware non è firmato e la flash non è cifrata.
- **La copia dei dispositivi sulla microSD** (capitolo 4) contiene le loro chiavi in chiaro: chi prende la scheda può
  comandarli. La pagina non la fa scaricare, ma la scheda va tenuta al sicuro come la scatola.
- **Alexa** riconosce gli Echo solo dall'indirizzo IP (limite dell'emulazione Hue).
- **MQTT** è senza TLS: chi può pubblicare sul broker può comandare i dispositivi. Proteggi il broker con utente e
  password (Mosquitto di Home Assistant lo fa di serie).

**Cosa puoi fare tu**
- Cambia subito il PIN predefinito (`1234`) e usa **almeno 6 cifre** (**Impostazioni → Generali → PIN di accesso**).
- Tieni la WiFi di casa con **WPA2 o WPA3** e una buona password; metti gli ospiti sulla **rete ospiti** del router.
- **Non aprire mai porte** sul router verso gli ESP: per l'accesso da fuori usa solo la VPN.
- Riserva nel router l'IP degli Echo (prenotazione DHCP), così nessun altro dispositivo lo prende.
- Tieni la scatola in un posto non accessibile liberamente agli estranei.
- Non pubblicare mai il PIN, il `secrets.yaml` di Home Assistant, i file `.ovpn` o il `platformio.ini` con
  `custom_ota_pin`.

## 19. Riepilogo dei pin

| Scheda | Pin | Uso |
|---|---|---|
| **ESP rete** (ESP32-S3) | GPIO17 → / GPIO18 ← | UART verso la radio (TX / RX) |
| | GPIO21 | ventola (modulo HW-517) |
| | GPIO4 / GPIO5 | avviso di blackout: 5 V in ingresso all'UPS / batteria, con partitore 100 kΩ + 100 kΩ (facoltativo) |
| | GPIO48 | LED di stato (RGB) |
| | GPIO2 | LED della scheda (spento) |
| | GPIO10 / 11 / 12 / 13 | microSD: CS / MOSI / CLK / MISO (facoltativa) |
| | GPIO14 | → 1 kΩ → EN della radio (riavvio reciproco, facoltativo) |
| **ESP radio** (ESP32) | GPIO17 → / GPIO16 ← | UART verso l'ESP rete (TX / RX) |
| | GPIO33 | → 1 kΩ → RST dell'ESP rete (riavvio reciproco, facoltativo) |
| **Nodo relè** (C3 DevKitM-1) | GPIO4 (o `RELAY_PINS`) | relè |
| | GPIO9 (BOOT) | tasto: breve = commuta |
| **Relè ESP-01S** (ESP8266) | GPIO0 | relè (sulla basetta) |
| | GPIO2 | LED blu: lampeggia se non abbinato |
| | GPIO3 (facoltativo) | tasto con `-DBUTTON_PIN=3` |
| **Sensori ESP-01S** (ESP8266) | GPIO0 / GPIO2 | I2C (SDA e SCL in un verso o nell'altro) oppure DS18B20 / DHT |
| **Nodo sensori** (C3 Super Mini) | GPIO6 / GPIO7 | I2C SDA / SCL |
| | GPIO10 | DS18B20 o DHT (con 4,7 kΩ verso 3,3 V) |
| | GPIO1 | MAX4466 |
| | GPIO0 (facoltativo) | MiCS-5524 con `-DMICS_PIN=0` (partitore 100 kΩ + 100 kΩ) |
| | GPIO4 | batteria (partitore 1 MΩ + 1 MΩ) |
| **Nodo motore** (C3 Super Mini) | GPIO4, 5, 6, 7 | IN1-IN4 del driver ULN2003 |
| | GPIO3 / GPIO10 (facoltativi) | finecorsa del chiuso / dell'aperto, verso GND |
| | GPIO9 (BOOT) | breve = altro capo / ferma |
| **Termostato** (C3 Super Mini) | GPIO4 | relè (temperatura da un sensore scelto nella pagina) |
| | GPIO9 (BOOT) | breve = automatico / spento |
| **PIR / contatto** (C3 Super Mini) | GPIO3 | uscita PIR / reed verso GND |
| | GPIO4 | batteria (partitore) |
| **Citofono** (ESP32-S3-CAM + scheda ES8388) | GPIO21 | pulsante K2 |
| | GPIO14 / GPIO47 | I2C del codec ES8388 SDA / SCL |
| | GPIO1 / 3 / 42 / 46 / 41 | I2S MCLK / BCLK / LRCK / verso l'altoparlante / dal microfono |
| | GPIO2 | accensione dell'amplificatore |
| **Pannello HMI** (Guition 4848S040, firmware suo) | GPIO38 | retroilluminazione |
| | GPIO19 / GPIO45 | touch (GT911) SDA / SCL |
| | GPIO43 / GPIO44 | sensore di temperatura AHT10 (anche la porta seriale) |
| | GPIO1 / 2 / 40 (41) | audio: NS4168 BCLK / LRCLK / DOUT (SD del microfono INMP441), solo versione senza relè |

## 20. Problemi comuni

| Problema | Cosa fare |
|---|---|
| Il pallino accanto a "Casa" è grigio o non lampeggia | collegamento con l'ESP rete perso: aspetta qualche secondo (si ricollega da solo), poi ricarica |
| `esp-now-home.local` non si apre | usa l'IP; su Firefox con "DNS su HTTPS" i nomi `.local` non vanno |
| La pagina non si aggiorna dopo un aggiornamento | ricaricala (su telefono: chiudi e riapri l'app) |
| Manca il pulsante ↺ e le schede non hanno 📈 | la microSD non è pronta: ⚙ → Sistema → Storico (microSD) dice perché (scheda assente, non FAT32, collegamenti) |
| Il dispositivo nuovo non compare | ricerca aperta (60 s)? Il nodo è già abbinato? Premi RST 5 volte e riprova |
| Un nodo è "Non raggiungibile" | alimentazione, distanza dalla radio; a batteria guarda la tensione. Troppo lontano: un nodo a corrente a metà strada fa da ripetitore da solo (capitolo 11) |
| Il nodo sensori non trova un sensore | fili SDA/SCL invertiti? Alimentazione 3,3 V? Premi RESET dopo aver collegato |
| Un dispositivo non va e non si capisce perché | ⚙ → **Diagnosi**: scegli il dispositivo. Sopra c'è quello che sa l'ESP rete (anche se è offline: ultimo messaggio, segnale, strada radio, misure mancanti, riavvio annunciato), sotto il rapporto del dispositivo (da quanto è acceso, perché si è riavviato, memoria, WiFi, sensori e, se il programma si è fermato per un errore, dove: *Ultimo errore salvato*). **Copia** lo mette negli appunti per mandarlo a chi ti aiuta. C'è anche sui pannelli: Impostazioni → **Diagnosi**, in fondo |
| Dopo un riavvio la S3 non riparte (caratteri strani sulla seriale) | togli e ridai corrente |
| PIN dimenticato | collega l'ESP rete al PC, monitor seriale: `pin 5678` imposta un PIN nuovo |
| Il LED di stato respira rosso | la radio non risponde: controlla i fili UART e l'alimentazione della radio |
| Tra gli eventi c'è "memoria interna quasi esaurita" o "stack del task ... quasi esaurito" | l'ESP rete ha lavorato al limite (lo scrive una volta per accensione). ⚙ → Rete → WiFi, riga **Memoria**, mostra la RAM interna libera adesso e la più bassa dall'accensione; dalla console seriale `memoria` elenca anche lo stack dei task. Se succede spesso, segnalalo con queste righe |
| Il telefono si scollega dopo un po' con lo schermo spento | è voluto: un client che non riceve più (oltre 12 messaggi in coda) viene chiuso per non riempire la memoria; quando torni sulla pagina si ricollega da sola |
