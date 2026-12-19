# Trova dispositivi

🇬🇧 [English](README.md) · 🇮🇹 Italiano

Un piccolo programma per computer che trova da solo, nella rete di casa, i dispositivi di ESP-NOW Home con una pagina
web: telecamere, citofono, stampante 3D, pannelli ed ESP rete. Serve soprattutto a chi ha **solo una telecamera o solo
la stampante**, senza il resto del sistema: niente indirizzi IP da cercare nel router.

## Come si usa

> **Finora provato solo su Linux (Ubuntu).** Le versioni per Windows e Mac si compilano, ma non le ha ancora provate
> nessuno: se lo fai, apri una segnalazione e racconta com'è andata.

1. Scarica il file del tuo sistema. Non c'è niente da installare.

   | Sistema | File |
   |---|---|
   | Windows 10/11 | `esp-now-home-finder-windows.exe` |
   | Mac con chip Apple (M1 e successivi) | `esp-now-home-finder-mac-apple-silicon` |
   | Mac con processore Intel | `esp-now-home-finder-mac-intel` |
   | Linux (PC) | `esp-now-home-finder-linux-x64` |
   | Linux (Raspberry Pi a 64 bit) | `esp-now-home-finder-linux-arm64` |

2. Aprilo: nel browser compare una pagina con i dispositivi trovati (di solito in una decina di secondi).
3. Premi **Apri** sul tuo dispositivo e salva la pagina nei preferiti. Telecamere, citofono e stampante mostrano anche il
   nome fisso (`http://….local`, con le ultime 4 cifre del MAC). Le telecamere abbinate all'ESP rete si aprono nella sua
   pagina, che ha la loro chiave (e chiede il PIN).

Il programma non è firmato, quindi la prima volta il sistema chiede conferma:
- **Windows**: *Ulteriori informazioni* → *Esegui comunque*.
- **Mac**: apri il Terminale, scrivi `chmod +x ` (con lo spazio), trascina il file nella finestra e premi Invio; poi
  fai doppio clic sul file. Se il Mac lo blocca: *Impostazioni di Sistema → Privacy e sicurezza → Apri comunque*. Se
  chiede di cercare dispositivi nella rete locale, consenti.
- **Linux**: `chmod +x` sul file, poi aprilo.

## Un dispositivo nuovo

Un dispositivo che non conosce ancora il tuo WiFi non è nella rete di casa: ne crea una sua, `ESP-NOW-Home-Cam`,
`ESP-NOW-Home-Citofono` o `Stampante-3D-…`. Collega il computer a quella rete, apri il programma (o premi **Cerca di
nuovo**) e premi **Scegli il WiFi di casa**. Poi torna sul tuo WiFi e cerca ancora.

**Se regali una telecamera**: la sua rete ha una password casuale, scritta sul monitor seriale a ogni avvio e in fondo
alle impostazioni della pagina della telecamera. Con i firmware dal 2026-12-19 la telecamera prepara da sola l'etichetta
da stampare, con i QR: `http://192.168.4.1/etichetta` dalla sua rete, oppure ⚙ → Generali. Una telecamera usata da sola, non abbinata
all'ESP rete, non ha una chiave: la vede chiunque sia collegato alla stessa rete WiFi.

## Telefono e tablet

Il programma è per computer. Dal telefono prova con il nome: `http://esp-now-home-cam.local` (telecamera),
`http://esp-now-home-citofono.local`, `http://stampante-3d.local`. Su iPhone e iPad di solito funziona, su Android
dipende dalla versione.

## Come funziona

- Chiede in rete (mDNS) chi offre il servizio `_esp-now-home._tcp` e intanto prova la porta 80 di tutti gli indirizzi
  della rete: così trova anche i dispositivi con un firmware più vecchio.
- Ogni dispositivo risponde a `GET /enh.json` con tipo, nome, MAC e versione (`lib/protocol/annuncio.h`); mai chiavi o
  password.
- La pagina è servita solo a questo computer. Il programma non manda niente su internet e non salva niente. Si chiude
  con **Chiudi il programma**, oppure da solo circa 3 minuti dopo che hai chiuso la pagina.
- Le reti più grandi di 1024 indirizzi si controllano solo in parte (i 254 più vicini al computer).
- Dal terminale: `-testo` scrive l'elenco senza aprire il browser, `-no-browser` scrive solo l'indirizzo.

## Compilarlo

Serve [Go](https://go.dev/dl/) 1.24 o successivo, nessun'altra libreria: `./compila.sh` crea in `dist/` i file di tutti
i sistemi; `go test .` fa le prove.
