# ESP-NOW Home

Sistema domotico **completamente locale**, solo hardware ESP32: un'alternativa a Tuya Smart senza cloud.

```
Nodi ⇄ ESP-NOW ⇄ ESP radio ⇄ UART ⇄ ESP rete ⇄ WiFi ⇄ Browser / HMI / Telecamere / Alexa
```

- **Nodi ESP-NOW**: relè (anche multicanale, tasto locale), temperatura/umidità, PIR, contatto porta; a batteria
  con deep sleep. Messaggi cifrati AES-128-GCM con contatore anti-replay.
- **ESP radio** (ESP32): solo ESP-NOW, inoltra all'ESP rete via UART.
- **ESP rete** (ESP32-S3): registro, abbinamento, pagina web (WebSocket, PIN), automazioni in C++ o scritte dalla
  pagina (interprete PicoC), alba/tramonto, Alexa in locale (emulazione Hue), aggiornamenti senza cavo (OTA) di tutte
  le schede.
- **Telecamere** (ESP32-S3-CAM): diretta, foto periodiche su microSD, archivio, rilevamento del movimento confrontando
  le foto, raffiche.
- **HMI**: componente esterno per ESPHome (cartella `hmi/`).

Tutte le decisioni, i dettagli dei protocolli e lo stato delle fasi sono in [`CLAUDE.md`](CLAUDE.md).

## Compilare
PlatformIO + framework Arduino (core 3.x tramite pioarduino), un ambiente per scheda in `platformio.ini`
(`radio`, `rete`, `nodo_rele`, `nodo_temp`, `nodo_pir`, `nodo_contatto`, `camera_s3`, ...). Il sensore porta a
batteria è un progetto a parte in `reed_batt/`.

```
pio run -e rete -t upload      # primo caricamento con il cavo
pio run -e rete -t ota         # poi senza cavo (PIN: variabile ENH_PIN o quello predefinito)
pio run -e rete -t otafs       # pagina web
```

Lingua del progetto: italiano.
