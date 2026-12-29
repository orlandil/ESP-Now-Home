// La pagina web (una sola, senza librerie esterne). Scritta in italiano; con il browser in un'altra
// lingua i testi passano dal dizionario EN (chiave = testo italiano esatto, {0} = valori) e i messaggi
// del firmware da tr() (espressioni regolari per quelli con una parte variabile).
// Niente confirm()/alert(): le azioni pericolose chiedono un secondo tocco sullo stesso pulsante.
#pragma once

static const char PAGINA[] = R"rawliteral(<!DOCTYPE html>
<html lang="it"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Stampante 3D</title>
<style>
:root{--blu:#0E7C86;--aranc:#F28C28;--sf:#f3f7f7;--card:#fff;--tx:#14272A;--tx2:#5b6e70;--bordo:#d6e2e3;--rosso:#c0392b}
@media(prefers-color-scheme:dark){:root{--blu:#3FB8C1;--sf:#0f1a1b;--card:#182729;--tx:#e6eeee;--tx2:#9db0b2;--bordo:#2b3d3f}}
*{box-sizing:border-box}
body{margin:0;font:15px/1.4 system-ui,sans-serif;background:var(--sf);color:var(--tx)}
header{display:flex;align-items:center;gap:10px;padding:12px 16px;background:var(--card);border-bottom:1px solid var(--bordo)}
header h1{font-size:18px;margin:0;flex:1}
.chip{font-size:13px;padding:3px 10px;border-radius:12px;background:var(--bordo)}
.chip.ok{background:var(--blu);color:#fff}.chip.no{background:var(--rosso);color:#fff}
main{max-width:900px;margin:0 auto;padding:12px;display:grid;gap:12px;grid-template-columns:1fr}
@media(min-width:760px){main{grid-template-columns:1fr 1fr}.largo{grid-column:1/3}}
.card{background:var(--card);border:1px solid var(--bordo);border-radius:12px;padding:14px;min-width:0}
.card h2{font-size:14px;margin:0 0 10px;color:var(--tx2);font-weight:600;text-transform:uppercase;letter-spacing:.04em}
.temp{display:flex;gap:16px}.temp div{flex:1}
.temp b{font-size:28px;font-weight:600}.temp small{color:var(--tx2)}
canvas{width:100%;height:110px;display:block;margin-top:10px}
.vel{display:flex;align-items:center;gap:8px;flex-wrap:wrap}
.vel .val{font-size:34px;font-weight:700;min-width:96px;text-align:center}
button{font:inherit;border:1px solid var(--bordo);background:var(--sf);color:var(--tx);border-radius:8px;padding:8px 12px;cursor:pointer}
button.pri{background:var(--blu);border-color:var(--blu);color:#fff}
button.per{background:var(--rosso);border-color:var(--rosso);color:#fff}
button.sicuro{background:var(--aranc);border-color:var(--aranc);color:#fff}
button:disabled{opacity:.45;cursor:default}
button.pic{padding:4px 9px;font-size:13px}
dialog{border:1px solid var(--bordo);border-radius:12px;background:var(--sf);color:var(--tx);padding:18px;max-width:420px}
dialog::backdrop{background:#0008}
dialog .btns{display:flex;flex-wrap:wrap;gap:8px;margin-top:14px;justify-content:flex-end}
input[type=text],input[type=password],input[type=number],select{font:inherit;width:100%;padding:8px;border:1px solid var(--bordo);border-radius:8px;background:var(--sf);color:var(--tx);min-width:0}
.riga{display:flex;gap:8px;align-items:center;margin-top:8px;flex-wrap:wrap}
#log{height:260px;overflow:auto;background:var(--sf);border-radius:8px;padding:8px;font:12px/1.35 ui-monospace,monospace;white-space:pre-wrap;word-break:break-all}
#log .s{color:var(--aranc)}#log .n{color:var(--tx2)}
.nota{color:var(--tx2);font-size:13px}
.err{color:var(--rosso)}
.avviso{color:var(--aranc);font-weight:600}
#codaL{margin:6px 0 10px;padding-left:22px}#codaL li{margin:4px 0;word-break:break-all}
#msg{position:fixed;left:50%;bottom:16px;transform:translateX(-50%);background:var(--tx);color:var(--card);padding:12px 18px;border-radius:8px;font-size:1.05em;font-weight:600;box-shadow:0 4px 16px #0006;display:none;z-index:9;max-width:90%}
details summary{cursor:pointer;font-weight:600}
progress{width:100%;height:10px;accent-color:var(--aranc)}
#fase{font-size:20px;font-weight:600}
#nomeFile{word-break:break-all}
.dati{display:flex;gap:18px;flex-wrap:wrap;margin:8px 0}.dati div small{display:block;color:var(--tx2);font-size:12px}
.dati b{font-size:18px}
#zona{border:2px dashed var(--bordo);border-radius:10px;padding:10px;text-align:center;color:var(--tx2);margin-top:8px}
#zona.su{border-color:var(--aranc);color:var(--aranc)}
table{border-collapse:collapse;width:100%}
#file td{padding:7px 4px;border-top:1px solid var(--bordo);vertical-align:middle}
#file td.n{word-break:break-all;width:100%}#file td.b{white-space:nowrap;text-align:right}
#file tr.att td.n{color:var(--aranc);font-weight:600}
.gruppo{border-top:1px solid var(--bordo);padding:10px 0}
.gruppo h3{font-size:14px;margin:0 0 6px}
.campi{display:grid;grid-template-columns:repeat(auto-fill,minmax(120px,1fr));gap:8px}
.campi label{font-size:12px;color:var(--tx2)}
.campi input.cam{border-color:var(--aranc);background:color-mix(in srgb,var(--aranc) 12%,var(--sf))}
#rete td{text-align:center;font-size:12px;padding:6px 2px;border:1px solid var(--card);color:#14272A}
#modifiche li{margin:2px 0}
</style></head><body>
<header><h1 data-t>Stampante 3D</h1><span id="mac" class="nota"></span><span id="usb" class="chip" data-t>Non collegata</span></header>
<main>
<section class="card largo"><h2 data-t>Stampa</h2>
 <div id="fase">–</div><div id="nomeFile" class="nota"></div>
 <progress id="avanz" value="0" max="1000" hidden></progress>
 <div class="dati" id="dati" hidden><div><small data-t>Fatto</small><b id="pct">–</b></div>
  <div><small data-t>Trascorso</small><b id="tras">–</b></div>
  <div><small data-t>Manca</small><b id="manca">–</b></div>
  <div><small data-t>Fine verso le</small><b id="fine">–</b></div></div>
 <div class="riga" id="bottoni"><button id="bPausa" class="pri" onclick="pausaRiprendi()" data-t>Pausa</button>
  <button id="bFerma" onclick="sicuro(this,()=>manda({cmd:'ferma'}))" data-t>Ferma</button>
  <button id="bEmerg" class="per" onclick="sicuro(this,()=>manda({cmd:'emergenza'}))" data-t>Stop d'emergenza</button></div>
 <div id="coda" hidden><h2 style="margin-top:14px" data-t>In coda</h2><div id="codaNota" class="nota"></div><ol id="codaL"></ol>
  <button id="bAvanti" class="pri" onclick="manda({cmd:'avanti'})" data-t>Piatto libero: stampa il prossimo</button></div></section>
<section class="card"><h2 data-t>Temperature</h2>
 <div class="temp"><div><small data-t>Ugello</small><br><b id="tu">–</b> <small id="tuo"></small></div>
 <div><small data-t>Piatto</small><br><b id="tp">–</b> <small id="tpo"></small></div></div>
 <canvas id="graf"></canvas></section>
<section class="card"><h2 data-t>Velocità</h2>
 <div class="vel"><button onclick="vel(-10)">−10</button><button onclick="vel(-5)">−5</button>
 <span class="val" id="v">–</span><button onclick="vel(5)">+5</button><button onclick="vel(10)">+10</button>
 </div>
 <div class="vel" style="margin-top:8px"><button onclick="velA(50)">50 %</button><button onclick="velA(80)">80 %</button>
 <button onclick="velA(90)">90 %</button><button onclick="velA(100)">100 %</button></div>
 <h2 style="margin-top:14px" data-t>Flusso</h2>
 <div class="vel"><button onclick="flu(-1)">−1</button><span class="val" id="f" style="font-size:24px">–</span>
 <button onclick="flu(1)">+1</button><button onclick="fluA(100)">100 %</button></div>
</section>
<section class="card largo" id="cardAz"><h2 data-t>Preriscalda</h2>
 <div class="riga"><button class="az pri" onclick="prerisc(200,60)">PLA 200° / 60°</button>
  <button class="az pri" onclick="prerisc(240,70)">PETG 240° / 70°</button>
  <button class="az" onclick="prerisc(0,0)" data-t>Spegni</button></div>
 <div class="riga"><label class="nota" data-t>Ugello</label><input type="number" id="azU" min="0" max="280" step="5" style="width:80px">
  <label class="nota" data-t>Piatto</label><input type="number" id="azP" min="0" max="110" step="5" style="width:80px">
  <button class="az" onclick="prerisc(+$('azU').value,+$('azP').value)" data-t>Scalda</button></div>
 <h2 style="margin-top:16px" data-t>Calibrazione del piatto</h2>
 <div class="nota" data-t>Livellamento automatico completo: scalda il piatto (e l'ugello a 150°, senza farlo colare), azzera gli assi, misura il piano in tutti i punti, salva la mesh nella stampante e spegne. Togli prima eventuali residui dal piatto e dall'ugello.</div>
 <div class="riga"><label class="nota" data-t>Piatto a</label><select id="calP" style="width:auto"><option value="60">60°</option><option value="70">70°</option>
  <option value="80">80°</option><option value="0" data-t>freddo</option></select>
  <button id="bCal" class="az pri" onclick="sicuro(this,()=>manda({cmd:'calibra',p:+$('calP').value}))" data-t>Calibra il piatto</button>
  <button id="bCalNo" onclick="manda({cmd:'calibra_annulla'})" hidden data-t>Annulla</button></div>
 <div id="calSt" class="nota" style="margin-top:6px"></div><progress id="calPr" max="1" hidden></progress></section>
<section class="card largo" id="cardFile"><h2 data-t>File</h2>
 <div id="sdst" class="nota"></div>
 <div id="zona"><span data-t>Trascina qui i file .gcode, oppure</span> <button onclick="$('scegli').click()" data-t>Scegli i file</button>
  <input type="file" id="scegli" accept=".gcode,.gco,.g" multiple hidden></div>
 <progress id="prc" value="0" max="100" hidden></progress><div id="mc" class="nota"></div>
 <table id="file"></table></section>
<dialog id="dLiv"><h3 id="dLivFile" style="margin-top:0;word-break:break-all"></h3>
 <p data-t>Livello il piano prima di stampare?</p>
 <div class="nota" data-t>Sì: un G29 con il piatto in temperatura. No: usa la mesh salvata nella stampante.</div>
 <div class="btns"><button onclick="$('dLiv').close()" data-t>Annulla</button>
  <button onclick="partiStampa(false)" data-t>No, usa quella salvata</button>
  <button class="pri" onclick="partiStampa(true)" data-t>Sì, livella</button></div></dialog>
<section class="card largo"><h2 data-t>Console</h2>
 <div id="log"></div>
 <div class="riga"><input type="text" id="cmd" placeholder="G-code, es. M105" autocomplete="off" style="flex:1">
 <button class="pri" onclick="invia()" data-t>Invia</button></div>
 <label class="nota"><input type="checkbox" id="auto" checked> <span data-t>scorri in fondo</span></label></section>
<section class="card largo"><details id="par"><summary data-t>Parametri della stampante</summary>
 <p class="nota" data-t>Valori salvati nella memoria della stampante (M503). Si cambiano solo quando non stampa; prima di salvare vedi l'elenco delle modifiche.</p>
 <label class="nota" style="display:block;margin:8px 0"><input type="checkbox" id="limiti" onchange="manda({cmd:'limiti',on:this.checked})"> <b data-t>Usa questi limiti anche nelle stampe</b><br>
 <span data-t>Velocità e accelerazioni massime (M203, M201) restano quelle salvate qui: le righe che lo slicer scrive nel file vengono saltate. Senza la spunta valgono quelle dello slicer.</span></label>
 <div class="riga"><button onclick="leggiPar()" data-t>Leggi dalla stampante</button><span id="parst" class="nota"></span></div>
 <div id="gruppi"></div>
 <div id="salva" hidden><ul id="modifiche"></ul>
  <label class="nota" id="fuoriL" hidden><input type="checkbox" id="fuori"> <span data-t>Sì, i valori fuori dal solito sono giusti</span></label>
  <div class="riga"><button class="pri" id="bSalva" onclick="salvaPar()" data-t>Salva nella stampante</button>
  <button onclick="annullaPar()" data-t>Annulla le modifiche</button></div></div>
</details></section>
<section class="card largo"><details id="imp"><summary data-t>Impostazioni</summary>
 <h2 style="margin-top:12px">WiFi</h2><div id="wst" class="nota"></div><div id="wpr" hidden></div>
 <div class="riga"><select id="reti" style="flex:1"><option value="" data-t>— scegli una rete —</option></select>
 <button onclick="scan()" data-t>Cerca</button></div>
 <div class="riga"><input type="text" id="ssid" placeholder="Nome della rete"></div>
 <div class="riga"><input type="password" id="pw" placeholder="Password" style="flex:1"><button class="pri" onclick="wifi()" data-t>Collega</button></div>
 <h2 style="margin-top:16px" data-t>Indirizzo</h2><div id="ind" class="nota" style="overflow-wrap:anywhere"></div>
 <div class="riga"><input type="text" id="nome" maxlength="30" placeholder="Nome a scelta (stampante)" style="flex:1"><button onclick="manda({cmd:'nome',v:$('nome').value.trim()})" data-t>Salva</button></div>
 <p class="nota"><a href="/etichetta" target="_blank" style="color:inherit" data-t>Etichetta da stampare</a></p>
 <h2 style="margin-top:16px">ESP-NOW Home</h2><div id="enh" class="nota"></div>
 <h2 style="margin-top:16px" data-t>Firmware</h2><div id="ver" class="nota"></div>
 <div class="riga"><input type="file" id="bin" accept=".bin"><button onclick="ota()" data-t>Aggiorna</button></div>
 <progress id="pr" value="0" max="100" hidden></progress><div id="om" class="nota"></div>
 <h2 style="margin-top:16px" data-t>Impostazioni di fabbrica</h2><p class="nota" data-t>Cancella WiFi, nome a scelta, abbinamento a ESP-NOW Home, flusso e scelta dei limiti. Restano il firmware, i file sulla microSD e i parametri salvati nella stampante. Si può fare anche premendo RST 5 volte di fila, una ogni 2 secondi circa.</p>
 <div class="riga"><button onclick="sicuro(this,fabbrica)" data-t>Ripristina</button></div><div id="fab" class="nota"></div>
</details></section>
</main><div id="msg"></div>
<script>
const EN={"Impostazioni di fabbrica":"Factory settings","Ripristina":"Restore","Impostazioni di fabbrica: riavvio":"Factory settings: restarting",
"Aggiornamento in corso":"Update in progress","Cancellazione non riuscita":"Could not delete the settings",
"Cancella WiFi, nome a scelta, abbinamento a ESP-NOW Home, flusso e scelta dei limiti. Restano il firmware, i file sulla microSD e i parametri salvati nella stampante. Si può fare anche premendo RST 5 volte di fila, una ogni 2 secondi circa.":"Deletes WiFi, name of your choice, pairing with ESP-NOW Home, flow and the choice of limits. The firmware, the files on the microSD and the parameters saved in the printer stay. It can also be done by pressing RST 5 times in a row, about every 2 seconds.",
"Per configurarla di nuovo collegati alla rete «{0}» e apri http://192.168.4.1":"To set it up again join the network “{0}” and open http://192.168.4.1",
"Indirizzo":"Address","Nome a scelta (stampante)":"Name of your choice (printer)","Etichetta da stampare":"Label to print","Salva":"Save","Copia":"Copy","Copiato":"Copied",
"Tieni premuto sull'indirizzo":"Press and hold the address","Mi collego, può volerci mezzo minuto...":"Connecting, it can take half a minute...","Password sbagliata":"Wrong password",
"Rete non trovata (o solo a 5 GHz)":"Network not found (or 5 GHz only)","Collegamento non riuscito":"Could not connect","Non è cambiato niente: riprova.":"Nothing has changed: try again.",
"Salva lo stesso (per un'altra casa)":"Save anyway (for another home)","Collegata a {0}":"Connected to {0}","Segnati l'indirizzo della stampante, poi torna sul WiFi di casa e aprilo nel browser:":"Write down the printer's address, then go back to your home WiFi and open it in the browser:",
"Nome o password troppo lunghi":"Name or password too long","Non durante la stampa":"Not while printing","WiFi salvata":"WiFi saved","Nome salvato":"Name saved","Nome non utilizzabile":"Name cannot be used","Nome già usato da un altro dispositivo":"Name already used by another device",
"Stampante 3D":"3D printer","Non collegata":"Not connected","Collegata":"Connected","Non risponde":"Not answering",
"Temperature":"Temperatures","Ugello":"Nozzle","Piatto":"Bed","Velocità":"Speed","Flusso":"Flow","Console":"Console",
"Invia":"Send","scorri in fondo":"auto-scroll","Impostazioni":"Settings","— scegli una rete —":"— choose a network —",
"Cerca":"Scan","Abbinata (dispositivo n. {0})":"Paired (device no. {0})",
"Collegata all'ESP rete, non abbinata: aggiungila dalla pagina di ESP-NOW Home (Aggiungi dispositivo)":"Connected to the ESP rete, not paired: add it from the ESP-NOW Home page (Add device)",
"ESP rete non trovata (esp-now-home.local)":"ESP rete not found (esp-now-home.local)","Collega":"Connect","Firmware":"Firmware","Aggiorna":"Update","Nome della rete":"Network name",
"Collegata a {0} · {1} · segnale {2} dBm":"Connected to {0} · {1} · signal {2} dBm","Non collegata a {0}":"Not connected to {0}",
"Nessuna WiFi configurata":"No WiFi configured","Rete di configurazione accesa: {0}":"Setup network on: {0}",
"Versione {0}":"Version {0}","Scegli il file .bin":"Choose the .bin file","Invio...":"Sending...",
"Aggiornato: riavvio, ricarica la pagina tra 20 secondi":"Updated: restarting, reload the page in 20 seconds",
"Non aggiornato: {0}":"Not updated: {0}","Stampante non collegata":"Printer not connected","Mi collego a {0}":"Connecting to {0}",
"Non è un firmware ESP32":"Not an ESP32 firmware","Non è un firmware di Stampante USB":"Not a Stampante USB firmware",
"File troppo grande per questa scheda":"File too large for this board","Errore di scrittura nella flash":"Flash write error",
"Aggiornamento non riuscito":"Update failed","Trasferimento interrotto":"Transfer interrupted","Connessione persa":"Connection lost",
"Stampa":"Print","Fatto":"Done","Trascorso":"Elapsed","Manca":"Remaining","Fine verso le":"Ends around","Pausa":"Pause",
"Riprendi":"Resume","Ferma":"Stop","Stop d'emergenza":"Emergency stop","Sicuro?":"Sure?","Nessuna stampa":"No print",
"Stampa in corso":"Printing","Stampa avviata: controllo il file ({0} %), poi parte da sola":"Print started: checking the file ({0} %), then it starts by itself","Riscalda l'ugello":"Heating the nozzle","Riscalda il piatto":"Heating the bed",
"Livellamento automatico completo: scalda il piatto (e l'ugello a 150°, senza farlo colare), azzera gli assi, misura il piano in tutti i punti, salva la mesh nella stampante e spegne. Togli prima eventuali residui dal piatto e dall'ugello.":"Full automatic leveling: heats the bed (and the nozzle to 150°, without oozing), homes the axes, probes the whole bed, saves the mesh in the printer and turns everything off. Clean any residue off the bed and the nozzle first.",
"Piatto a":"Bed at","freddo":"cold","Calibra il piatto":"Calibrate the bed",
"Scaldo piatto e ugello":"Heating bed and nozzle","Scaldo il piatto":"Heating the bed","Scaldo l'ugello":"Heating the nozzle",
"Azzero gli assi":"Homing the axes","Misuro il piano":"Probing the bed","Salvo la mesh":"Saving the mesh","Spengo":"Turning off",
"{0} (passo {1} di {2}) · {3}":"{0} (step {1} of {2}) · {3}","Calibrazione finita in {0}: mesh salvata":"Calibration done in {0}: mesh saved",
"Calibrazione annullata":"Calibration cancelled","Calibrazione interrotta: {0}":"Calibration stopped: {0}",
"Sta calibrando il piatto":"Calibrating the bed","Sta già calibrando":"Already calibrating","Non sta calibrando":"Not calibrating",
"Sta stampando":"Printing","Temperatura non valida":"Invalid temperature","USB staccata":"USB unplugged",
"La stampante si è fermata o riavviata":"The printer stopped or restarted","Bloccati durante la calibrazione":"Locked during the calibration",
"Sta calibrando il piatto: aggiorna alla fine":"Calibrating the bed: update when it is done","Livellamento":"Bed leveling","Aspetta i movimenti":"Waiting for the moves","Va in pausa...":"Pausing...",
"In pausa":"Paused","Si ferma...":"Stopping...","Si ferma: finisce il {0} (non si interrompe), poi spegne tutto":"Stopping: the printer finishes {0} (it cannot be interrupted), then switches everything off","Finita in {0}":"Finished in {0}","Fermata":"Stopped","Errore: {0}":"Error: {0}",
"File":"Files","Trascina qui i file .gcode, oppure":"Drop .gcode files here, or","Scegli i file":"Choose files","Livella il piano (G29) prima di stampare":"Level the bed (G29) before printing",
"Annulla":"Cancel","Livello il piano prima di stampare?":"Level the bed before printing?","Sì: un G29 con il piatto in temperatura. No: usa la mesh salvata nella stampante.":"Yes: a G29 with the bed up to temperature. No: the mesh saved in the printer is used.","No, usa quella salvata":"No, use the saved one","Sì, livella":"Yes, level","Stampa {0}":"Print {0}","livella il piano":"bed leveling",
"microSD {0} · {1} libera su {2}":"microSD {0} · {1} free of {2}","microSD non pronta: {0}":"microSD not ready: {0}",
"Nessun file":"No files","Scarica":"Download","Elimina":"Delete","Carico {0}...":"Uploading {0}...","Caricato {0}":"Uploaded {0}",
"Non caricato {0}: {1}":"Not uploaded {0}: {1}","Parametri della stampante":"Printer parameters",
"Valori salvati nella memoria della stampante (M503). Si cambiano solo quando non stampa; prima di salvare vedi l'elenco delle modifiche.":
"Values saved in the printer's memory (M503). They can be changed only when it is not printing; before saving you see the list of changes.",
"Usa questi limiti anche nelle stampe":"Use these limits for prints too",
"Velocità e accelerazioni massime (M203, M201) restano quelle salvate qui: le righe che lo slicer scrive nel file vengono saltate. Senza la spunta valgono quelle dello slicer.":"Maximum speeds and accelerations (M203, M201) stay the ones saved here: the lines the slicer writes in the file are skipped. Unticked, the slicer's apply.",
"Leggi dalla stampante":"Read from the printer","Leggo...":"Reading...","Letti alle {0}":"Read at {0}",
"Copia sulla microSD: {0}":"Copy on the microSD: {0}","Bloccati durante la stampa":"Locked while printing",
"Sì, i valori fuori dal solito sono giusti":"Yes, the unusual values are right","Salva nella stampante":"Save to the printer",
"Annulla le modifiche":"Cancel the changes","fuori dal solito":"unusual","Spunta la conferma dei valori fuori dal solito":"Tick the confirmation of the unusual values",
"Passi per mm":"Steps per mm","Velocità massime (mm/s)":"Max feedrates (mm/s)","Accelerazioni massime (mm/s²)":"Max accelerations (mm/s²)",
"Accelerazioni (mm/s²)":"Accelerations (mm/s²)","Avanzate":"Advanced","Offset di home (mm)":"Home offset (mm)",
"Offset della sonda (mm)":"Probe offset (mm)","PID dell'ugello":"Nozzle PID","PID del piatto":"Bed PID","Preriscaldamento {0}":"Preheat {0}",
"Corrente dei motori (mA)":"Motor current (mA)","Hybrid threshold (mm/s)":"Hybrid threshold (mm/s)","Input shaping {0}":"Input shaping {0}",
"Carico e scarico del filamento (mm)":"Filament load and unload (mm)","Ripresa dopo un blackout":"Power-loss recovery",
"Estrusore":"Extruder","Stampa|acc":"Print","Ritrazione":"Retraction","Spostamenti":"Travel","Segmento minimo (µs)":"Min segment (µs)",
"Avanzamento minimo":"Min feedrate","Spostamento minimo":"Min travel feedrate","Junction deviation":"Junction deviation",
"Ugello °C":"Nozzle °C","Piatto °C":"Bed °C","Ventola":"Fan","Frequenza (Hz)":"Frequency (Hz)","Smorzamento":"Damping",
"Carico":"Load","Scarico":"Unload","Attiva (1) / spenta (0)":"On (1) / off (0)","Griglia del livellamento (mm)":"Bed leveling mesh (mm)",
"da {0} a {1} mm":"from {0} to {1} mm","Nessuna modifica":"No changes","Righe rimandate: {0}":"Lines resent: {0}",
"Sta già stampando":"Already printing","La stampante non risponde":"The printer does not answer","microSD non pronta":"microSD not ready",
"Nome del file non valido":"Invalid file name","File non trovato":"File not found","Non sta stampando":"Not printing",
"Non è in pausa":"Not paused","È il file in stampa":"It is the file being printed","Non riesco a cancellarlo":"Cannot delete it",
"Durante la stampa i parametri non si cambiano":"Parameters cannot be changed while printing","Sto già ricevendo un altro file":"Already receiving another file",
"Solo file .gcode, .gco o .g":"Only .gcode, .gco or .g files","Spazio insufficiente sulla microSD":"Not enough space on the microSD",
"Non riesco a scrivere sulla microSD":"Cannot write to the microSD","Errore di scrittura sulla microSD":"microSD write error","a {0} KB":"at {0} KB",
"Caricato {0}, lo controllo...":"Uploaded {0}, checking it...","{0} caricato e controllato":"{0} uploaded and checked",
"{0} non è integro ({1}): l'ho cancellato, caricalo di nuovo":"{0} is not intact ({1}): deleted, upload it again",
"non riesco a rileggerlo":"cannot read it back","errore di lettura":"read error","rovinato sulla microSD":"damaged on the microSD",
"Sto ancora controllando il file di prima":"Still checking the previous file","Sto ancora controllando il file":"Still checking the file","Sto ancora controllando il file: la stampa parte appena ho finito":"Still checking the file: printing starts as soon as I am done",
"Memoria insufficiente":"Not enough memory","Pezzo troppo grande":"Chunk too large",
"Non riesco a rinominare il file":"Cannot rename the file","Caricato":"Uploaded",
"nessuna scheda, o non formattata FAT32":"no card, or not FAT32","non scrive (rovinata o protetta)":"does not write (damaged or protected)",
"scheda tolta o non risponde":"card removed or not answering","errore di lettura":"read error","errore di scrittura":"write error",
"la stampante si è riavviata":"the printer restarted","USB staccata":"USB unplugged","la stampante non risponde più":"the printer stopped answering",
"errore di lettura della microSD":"microSD read error",
"La S2 si è riavviata durante la stampa: cerco il punto e riparto...":"The S2 restarted during the print: finding the point and resuming...",
"dopo il riavvio della S2 la microSD non è pronta":"after the S2 restarted the microSD is not ready",
"dopo il riavvio della S2 la stampante non risponde":"after the S2 restarted the printer does not answer",
"la stampante non dice dov'è l'ugello":"the printer does not say where the nozzle is",
"il file in stampa non c'è più o è cambiato":"the file being printed is gone or has changed",
"non si riprende: la stampante si è riavviata anche lei":"cannot resume: the printer restarted too",
"non si riprende: la stampante si è riavviata anche lei o l'ugello è stato spostato":"cannot resume: the printer restarted too or the nozzle was moved",
"non si riprende: il file finisce prima della riga detta dalla stampante":"cannot resume: the file ends before the line reported by the printer","stop d'emergenza: spegni e riaccendi la stampante":"emergency stop: switch the printer off and on"};
const it=(localStorage.lang||navigator.language||'it').startsWith('it');
function T(s,...a){let r=it?s.split('|')[0]:(EN[s]||s.split('|')[0]);a.forEach((v,i)=>r=r.replace('{'+i+'}',v));return r}
// messaggi del firmware con una parte variabile
const SRV=[[/^Mi collego a (.*)$/,'Mi collego a {0}'],[/^Parametro non ammesso: (.*)$/,'Parametro non ammesso: {0}'],
 [/^la stampante segnala: (.*)$/,'la stampante segnala: {0}'],[/^la stampante chiede la riga (\d+), che non c'è più$/,"la stampante chiede la riga {0}, che non c'è più"],
 [/^la riga (\d+) non arriva giusta neanche dopo (\d+) tentativi$/,'la riga {0} non arriva giusta neanche dopo {1} tentativi'],
 [/^non si riprende: l'ugello non è dove dovrebbe \((.*)\)$/,"non si riprende: l'ugello non è dove dovrebbe ({0})"],
 [/^(.*) in coda: parte dopo questa stampa, con Piatto libero$/,'{0} in coda: parte dopo questa stampa, con Piatto libero'],
 [/^(.*) non va in coda: (.*)$/,'{0} non va in coda: {1}'],[/^Coda piena \(massimo (\d+) file\)$/,'Coda piena (massimo {0} file)']];
Object.assign(EN,{"Parametro non ammesso: {0}":"Parameter not allowed: {0}","la stampante segnala: {0}":"the printer reports: {0}",
 "la stampante chiede la riga {0}, che non c'è più":"the printer asks for line {0}, which is no longer available",
 "la riga {0} non arriva giusta neanche dopo {1} tentativi":"line {0} still arrives wrong after {1} attempts",
 "non si riprende: l'ugello non è dove dovrebbe ({0})":"cannot resume: the nozzle is not where it should be ({0})",
 "{0} in coda: parte dopo questa stampa, con Piatto libero":"{0} queued: it starts after this print, with Plate clear",
 "{0} non va in coda: {1}":"{0} not queued: {1}","Coda piena (massimo {0} file)":"Queue full (at most {0} files)",
 "In coda":"Queued","In coda: {0}":"Queue: {0}","Piatto libero: stampa il prossimo":"Plate clear: print the next one","Togli":"Remove",
 "Partono uno alla volta: a fine stampa togli il pezzo e premi Piatto libero":"They start one at a time: when a print ends remove the part and press Plate clear",
 "Stampa finita: togli il pezzo dal piatto, poi premi Piatto libero":"Print finished: remove the part from the plate, then press Plate clear",
 "Il piatto deve essere libero":"The plate must be clear", "Rinomina":"Rename","Nuovo nome per {0}":"New name for {0}","Nome nuovo non valido (al massimo 80 caratteri, non deve iniziare con un punto)":"Invalid new name (at most 80 characters, must not start with a dot)",
 "C'è già un file con quel nome":"A file with that name already exists","Non riesco a rinominarlo":"Cannot rename it","Sto ancora controllando il file":"Still checking the file","La coda è vuota":"The queue is empty","Sta ancora stampando":"Still printing"});
function tr(s){for(const [re,k] of SRV){const m=re.exec(s);if(m)return T(k,...m.slice(1))}return T(s)}
function $(i){return document.getElementById(i)}
if(!it){document.documentElement.lang='en';document.querySelectorAll('[data-t]').forEach(e=>e.textContent=T(e.textContent.trim()));
 document.title=T('Stampante 3D');$('ssid').placeholder=T('Nome della rete');$('nome').placeholder=T('Nome a scelta (stampante)')}
function msg(s){const m=$('msg');m.textContent=s;m.style.display='block';clearTimeout(m.t);m.t=setTimeout(()=>m.style.display='none',8000)}
let ws,S={stampa:{}},ultimaRiga=0;const storia=[];
function manda(o){if(ws&&ws.readyState==1)ws.send(JSON.stringify(o))}
function apri(){ws=new WebSocket('ws://'+location.host+'/ws');
 ws.onmessage=e=>{const d=JSON.parse(e.data);
  if(d.evt=='stato')stato(d);else if(d.evt=='console')righe(d.righe);else if(d.evt=='file')elenco(d.file);
  else if(d.evt=='parametri')parametri(d);else if(d.evt=='reti')reti(d.reti);else if(d.evt=='msg'){msg(tr(d.testo));if(d.testo=='Impostazioni di fabbrica: riavvio')$('fab').textContent=T('Per configurarla di nuovo collegati alla rete «{0}» e apri http://192.168.4.1',S.apSsid||'Stampante-3D-xxxx')}else if(d.evt=='controllo')controllo(d)};
function controllo(d){const t=d.ok?T('{0} caricato e controllato',d.n):T('{0} non è integro ({1}): l\'ho cancellato, caricalo di nuovo',d.n,T(d.errore));$('mc').textContent=t;msg(t)}
 ws.onclose=()=>{$('usb').textContent=T('Connessione persa');$('usb').className='chip no';setTimeout(apri,2000)}}
// un'azione pericolosa: il primo tocco chiede "Sicuro?", il secondo (entro 4 s) la fa
let daStampare='';
function chiediStampa(n){daStampare=n;$('dLivFile').textContent=T(IN_CORSO.includes(S.stampa.fase)?'In coda: {0}':'Stampa {0}',n);$('dLiv').showModal()}
function partiStampa(liv){$('dLiv').close();manda({cmd:'stampa',n:daStampare,livella:liv})}
function sicuro(b,f){if(b.dataset.s){delete b.dataset.s;b.textContent=b.dataset.t0;b.classList.remove('sicuro');f();return}
 b.dataset.t0=b.textContent;b.dataset.s=1;b.textContent=T('Sicuro?');b.classList.add('sicuro');
 clearTimeout(b.tm);b.tm=setTimeout(()=>{if(b.dataset.s){delete b.dataset.s;b.textContent=b.dataset.t0;b.classList.remove('sicuro')}},4000)}
function fabbrica(){manda({cmd:'fabbrica'})}
function gradi(v){return v==null?'–':v.toFixed(1)+'°'}
function durata(s){if(s==null||s<0)return'–';s=Math.round(s);const h=Math.floor(s/3600),m=Math.floor(s%3600/60);
 return h?h+' h '+String(m).padStart(2,'0')+' min':m?m+' min':s+' s'}
function ora(t){return t.toLocaleTimeString(it?'it-IT':'en-GB',{hour:'2-digit',minute:'2-digit'})}
const IN_CORSO=['stampa','vaInPausa','pausa','ferma','riprende'];
function stampa(d){const p=d.stampa||{},f=p.fase||'niente',inCorso=IN_CORSO.includes(f);let t;
 if(f=='stampa')t=d.attesa=='M109'?T("Riscalda l'ugello"):d.attesa=='M190'?T('Riscalda il piatto'):d.attesa=='G28'?"Homing":
  d.attesa=='G29'?T('Livellamento'):T('Stampa in corso');
 else if(f=='vaInPausa')t=T('Va in pausa...');else if(f=='riprende')t=T('La S2 si è riavviata durante la stampa: cerco il punto e riparto...');else if(f=='pausa')t=T('In pausa');else if(f=='ferma')t=d.attesa=='G29'||d.attesa=='G28'?T('Si ferma: finisce il {0} (non si interrompe), poi spegne tutto',d.attesa):T('Si ferma...');
 else if(f=='finita')t=T('Finita in {0}',durata(p.secondi));else if(f=='fermata')t=T('Fermata');
 else if(f=='errore')t=T('Errore: {0}',tr(p.errore||''));else t=T('Nessuna stampa');
 const w=d.inAttesa,att=w&&!inCorso;if(att)t=T('Stampa avviata: controllo il file ({0} %), poi parte da sola',w.pct??100);
 $('fase').textContent=t;$('fase').className=f=='errore'?'err':'';
 $('nomeFile').textContent=att?w.file+(w.livella?' · '+T('livella il piano'):''):(p.file||'')+(p.livella?' · '+T('livella il piano'):'')+(d.rimandate?' · '+T('Righe rimandate: {0}',d.rimandate):'');
 const mostra=f!='niente'&&!att;$('avanz').hidden=!mostra&&!att;$('dati').hidden=!mostra;
 const pc=att?(w.pct??100)/100:p.tot?p.letti/p.tot:0;$('avanz').value=pc*1000;$('pct').textContent=(pc*100).toFixed(1)+' %';
 $('tras').textContent=durata(p.secondi);$('manca').textContent=inCorso?durata(p.manca):'–';
 $('fine').textContent=inCorso&&p.manca!=null&&f!='pausa'?ora(new Date(Date.now()+p.manca*1000)):'–';
 $('bottoni').hidden=!inCorso;$('bPausa').textContent=T(f=='pausa'?'Riprendi':'Pausa');
 $('bPausa').disabled=f=='vaInPausa'||f=='ferma'||f=='riprende';$('bFerma').disabled=f=='ferma';
 document.querySelectorAll('.bStampa').forEach(b=>{b.disabled=!inCorso&&!d.risponde;b.textContent=T(inCorso?'In coda':'Stampa')});
 coda(d.coda||[],inCorso,f);
 const a=d.azione||{},cal=a.fase=='calibra';azioni(a,inCorso);
 if(cal)document.querySelectorAll('.bStampa').forEach(b=>b.disabled=true);
 bloccaPar(inCorso||cal);if(cal&&PAR.length)$('parst').textContent=T('Bloccati durante la calibrazione')}
function azioni(a,inCorso){const cal=a.fase=='calibra',st=$('calSt');
 document.querySelectorAll('.az').forEach(b=>b.disabled=inCorso||cal||!S.risponde);
 $('bCalNo').hidden=!cal;$('calPr').hidden=!cal;
 if(cal){$('calPr').value=a.passi?a.passo/a.passi:0;st.textContent=T('{0} (passo {1} di {2}) · {3}',T(a.testo),a.passo+1,a.passi,durata(a.secondi));st.className='nota'}
 else if(a.fase=='finita'){st.textContent=T('Calibrazione finita in {0}: mesh salvata',durata(a.secondi));st.className='nota'}
 else if(a.fase=='annullata'){st.textContent=T('Calibrazione annullata');st.className='nota'}
 else if(a.fase=='errore'){st.textContent=T('Calibrazione interrotta: {0}',T(a.errore||''));st.className='nota err'}
 else st.textContent=''}
function prerisc(u,p){if(!(u>=0&&u<=280&&p>=0&&p<=110)){msg(T('Temperatura non valida'));return}
 manda({cmd:'preriscalda',u,p});$('azU').value=u;$('azP').value=p;localStorage.prerisc=JSON.stringify([u,p])}
try{const v=JSON.parse(localStorage.prerisc||'[200,60]');$('azU').value=v[0];$('azP').value=v[1]}catch(e){}
// coda di stampa (più vassoi): il prossimo parte solo con "Piatto libero", dopo aver tolto il pezzo
function coda(c,inCorso,f){$('coda').hidden=!c.length;if(!c.length)return;
 $('codaL').innerHTML=c.map((v,i)=>'<li>'+esc(v[0])+(v[1]?' · '+T('livella il piano'):'')+' <button class="pic" onclick="manda({cmd:\'coda_togli\',i:'+i+'})">'+T('Togli')+'</button></li>').join('');
 $('codaNota').textContent=inCorso?T('Partono uno alla volta: a fine stampa togli il pezzo e premi Piatto libero'):f=='finita'?T('Stampa finita: togli il pezzo dal piatto, poi premi Piatto libero'):T('Il piatto deve essere libero');
 $('codaNota').className=!inCorso&&f=='finita'?'nota avviso':'nota';
 $('bAvanti').hidden=inCorso;$('bAvanti').disabled=!S.risponde}
function pausaRiprendi(){manda({cmd:S.stampa.fase=='pausa'?'riprendi':'pausa'})}
function stato(d){const prima=S.stampa&&S.stampa.file;S=d;const u=$('usb');
 if(!d.usb){u.textContent=T('Non collegata');u.className='chip no'}
 else if(!d.risponde){u.textContent=T('Non risponde');u.className='chip no'}
 else{u.textContent=T('Collegata');u.className='chip ok'}
 $('mac').textContent=d.macchina||'';
 $('tu').textContent=gradi(d.ugello);$('tuo').textContent=d.ugelloObj?'→ '+d.ugelloObj.toFixed(0)+'°':'';
 $('tp').textContent=gradi(d.piatto);$('tpo').textContent=d.piattoObj?'→ '+d.piattoObj.toFixed(0)+'°':'';
 $('v').textContent=d.velocita!=null?d.velocita+' %':'–';
 $('f').textContent=d.flusso!=null?d.flusso+' %':'–';
 if(d.limiti!=null)$('limiti').checked=d.limiti;
 stampa(d);if(prima!=(d.stampa&&d.stampa.file))evidenzia();
 const sd=d.sd||{};$('sdst').textContent=sd.ok?T('microSD {0} · {1} libera su {2}',sd.tipo,mb(sd.liberi),mb(sd.mb)):T('microSD non pronta: {0}',T(sd.errore||''));
 $('sdst').className=sd.ok?'nota':'nota err';
 const w=d.wifi;let t=w.collegata?T('Collegata a {0} · {1} · segnale {2} dBm',w.ssid,w.ip,w.rssi):
  (w.ssid?T('Non collegata a {0}',w.ssid):T('Nessuna WiFi configurata'));
 if(w.ap)t+=' · '+T('Rete di configurazione accesa: {0}',w.ap);$('wst').textContent=t;
 provaWifi(d);
 if(!w.collegata&&!$('imp').dataset.aperto){$('imp').open=true;$('imp').dataset.aperto=1}
 const e=d.enh||{};$('enh').textContent=e.id?T('Abbinata (dispositivo n. {0})',e.id):e.collegata?
  T("Collegata all'ESP rete, non abbinata: aggiungila dalla pagina di ESP-NOW Home (Aggiungi dispositivo)"):T("ESP rete non trovata (esp-now-home.local)");
 $('ver').textContent=T('Versione {0}',d.versione)+(d.firmware?' · '+d.firmware:'');
 if(d.ugello!=null){storia.push([Date.now(),d.ugello,d.ugelloObj,d.piatto,d.piattoObj]);while(storia.length>600)storia.shift();grafico()}}
function mb(v){return v>=1024?(v/1024).toFixed(1)+' GB':v+' MB'}
function grafico(){const c=$('graf'),r=c.getBoundingClientRect(),dp=devicePixelRatio||1;c.width=r.width*dp;c.height=r.height*dp;
 const g=c.getContext('2d');g.scale(dp,dp);const W=r.width,H=r.height;if(storia.length<2)return;
 let max=50;storia.forEach(p=>{for(let i=1;i<5;i++)if(p[i]>max)max=p[i]});max=Math.ceil(max/50)*50;
 const t0=Date.now()-600000,x=t=>(t-t0)/600000*W,y=v=>H-4-(v/max)*(H-8);
 const cs=getComputedStyle(document.body);g.strokeStyle=cs.getPropertyValue('--bordo');g.lineWidth=1;
 for(let v=50;v<max;v+=50){g.beginPath();g.moveTo(0,y(v));g.lineTo(W,y(v));g.stroke()}
 [[1,'#F28C28',[]],[2,'#F28C28',[4,4]],[3,cs.getPropertyValue('--blu'),[]],[4,cs.getPropertyValue('--blu'),[4,4]]].forEach(([i,col,da])=>{
  g.strokeStyle=col;g.setLineDash(da);g.lineWidth=1.6;g.beginPath();let su=false;
  storia.forEach(p=>{if(p[i]==null)return;const X=x(p[0]),Y=y(p[i]);su?g.lineTo(X,Y):g.moveTo(X,Y);su=true});g.stroke()});g.setLineDash([])}
function esc(t){return String(t).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/"/g,'&quot;')}
function righe(a){const l=$('log');let h='';a.forEach(r=>{if(r[0]<=ultimaRiga)return;ultimaRiga=r[0];const t=esc(r[2]);
 h+=r[1]=='>'?'<span class="s">&gt; '+t+'</span>\n':t[0]=='['?'<span class="n">'+t+'</span>\n':t+'\n'});
 if(!h)return;l.insertAdjacentHTML('beforeend',h);while(l.childNodes.length>600)l.removeChild(l.firstChild);
 if($('auto').checked)l.scrollTop=l.scrollHeight}
function invia(){const c=$('cmd'),g=c.value.trim();if(!g)return;manda({cmd:'gcode',g});c.value=''}
$('cmd').addEventListener('keydown',e=>{if(e.key=='Enter')invia()});
function velA(v){v=Math.max(10,Math.min(500,v));manda({cmd:'vel',v});$('v').textContent=v+' %';S.velocita=v}
function vel(d){velA((S.velocita!=null?S.velocita:100)+d)}
function fluA(v){v=Math.max(10,Math.min(300,v));manda({cmd:'flusso',v});$('f').textContent=v+' %'}
function flu(d){fluA((S.flusso!=null?S.flusso:100)+d);S.flusso=(S.flusso!=null?S.flusso:100)+d}
// ---- file ----
let FILE=[];
function dim(b){return b>=1048576?(b/1048576).toFixed(1)+' MB':Math.ceil(b/1024)+' KB'}
function elenco(a){FILE=a;const t=$('file');if(!a.length){t.innerHTML='<tr><td class="nota">'+T('Nessun file')+'</td></tr>';return}
 const inCorso=IN_CORSO.includes(S.stampa.fase);
 t.innerHTML=a.map(f=>{const n=esc(f[0]),dt=f[2]?new Date(f[2]*1000).toLocaleString(it?'it-IT':'en-GB',{day:'2-digit',month:'2-digit',hour:'2-digit',minute:'2-digit'}):'';
  return '<tr data-n="'+n+'"><td class="n">'+n+'<br><span class="nota">'+dim(f[1])+(dt?' · '+dt:'')+'</span></td><td class="b">'+
  '<button class="pri pic bStampa"'+(!inCorso&&!S.risponde?' disabled':'')+' onclick="chiediStampa(this.closest(\'tr\').dataset.n)">'+T(inCorso?'In coda':'Stampa')+'</button> '+
  '<button class="pic" onclick="scarica(this)">'+T('Scarica')+'</button> '+
  '<button class="pic" onclick="rinomina(this)">'+T('Rinomina')+'</button> '+
  '<button class="pic" onclick="sicuro(this,()=>manda({cmd:\'elimina\',n:this.closest(\'tr\').dataset.n}))">'+T('Elimina')+'</button></td></tr>'}).join('');
 evidenzia()}
function evidenzia(){const n=IN_CORSO.includes(S.stampa.fase)?S.stampa.file:'';
 document.querySelectorAll('#file tr').forEach(r=>r.classList.toggle('att',!!n&&r.dataset.n==n))}
function rinomina(b){const n=b.closest('tr').dataset.n,x=prompt(T('Nuovo nome per {0}',n),n.replace(/\.(gcode|gco|g)$/i,''));
 if(x&&x.trim())manda({cmd:'rinomina',n,nuovo:x.trim()})}
function scarica(b){location.href='/api/scarica?p='+encodeURIComponent(b.closest('tr').dataset.n)}
const daCaricare=[];let caricando=false;
function carica(files){for(const f of files)daCaricare.push(f);if(!caricando)prossimoCarico()}
function trCarico(t){const m=t.match(/^(.*) \(a (\d+) KB\)$/);return m?T(m[1])+' ('+T('a {0} KB',m[2])+')':T(t)}
function prossimoCarico(){const f=daCaricare.shift();if(!f){caricando=false;$('prc').hidden=true;return}
 caricando=true;const fd=new FormData();fd.append('file',f,f.name);const x=new XMLHttpRequest();x.open('POST','/api/carica');
 $('prc').hidden=false;$('prc').value=0;$('mc').textContent=T('Carico {0}...',f.name);
 x.upload.onprogress=e=>{if(e.lengthComputable)$('prc').value=e.loaded*100/e.total};
 x.onload=()=>{$('mc').textContent=x.status==200?T('Caricato {0}, lo controllo...',f.name):T('Non caricato {0}: {1}',f.name,trCarico(x.responseText.trim()));prossimoCarico()};
 x.onerror=()=>{$('mc').textContent=T('Non caricato {0}: {1}',f.name,T('Trasferimento interrotto'));prossimoCarico()};x.send(fd)}
$('scegli').addEventListener('change',e=>{carica(e.target.files);e.target.value=''});
const zona=$('zona');['dragenter','dragover'].forEach(t=>document.addEventListener(t,e=>{e.preventDefault();zona.classList.add('su')}));
['dragleave','drop'].forEach(t=>document.addEventListener(t,e=>{e.preventDefault();if(t=='drop'||!e.relatedTarget)zona.classList.remove('su')}));
document.addEventListener('drop',e=>{if(e.dataTransfer.files.length)carica(e.dataTransfer.files)});
// ---- parametri della stampante ----
// [codice, titolo, nomi dei valori, lettere che scelgono la riga (non modificabili), intervalli sensati]
const GR=[['M92','Passi per mm',{E:'Estrusore'},'',{X:[20,400],Y:[20,400],Z:[100,2000],E:[50,2000]}],
 ['M203','Velocità massime (mm/s)',{E:'Estrusore'},'',{X:[10,1000],Y:[10,1000],Z:[1,60],E:[5,200]}],
 ['M201','Accelerazioni massime (mm/s²)',{E:'Estrusore'},'',{X:[100,20000],Y:[100,20000],Z:[10,1000],E:[100,20000]}],
 ['M204','Accelerazioni (mm/s²)',{P:'Stampa|acc',R:'Ritrazione',T:'Spostamenti'},'',{P:[100,20000],R:[100,20000],T:[100,20000]}],
 ['M205','Avanzate',{B:'Segmento minimo (µs)',S:'Avanzamento minimo',T:'Spostamento minimo',J:'Junction deviation'},'',{J:[0.005,0.3]}],
 ['M206','Offset di home (mm)',{},'',{X:[-50,50],Y:[-50,50],Z:[-20,20]}],
 ['M851','Offset della sonda (mm)',{},'',{X:[-60,60],Y:[-60,60],Z:[-5,5]}],
 ['M301',"PID dell'ugello",{},'',{P:[1,100],I:[0,50],D:[0,500]}],
 ['M304','PID del piatto',{},'',{P:[1,500],I:[0,100],D:[0,3000]}],
 ['M145','Preriscaldamento {0}',{H:'Ugello °C',B:'Piatto °C',F:'Ventola'},'S',{H:[150,300],B:[0,120],F:[0,255]}],
 ['M906','Corrente dei motori (mA)',{E:'Estrusore'},'T',{X:[200,1500],Y:[200,1500],Z:[200,1500],E:[200,1500]}],
 ['M913','Hybrid threshold (mm/s)',{E:'Estrusore'},'T',{}],
 ['M593','Input shaping {0}',{F:'Frequenza (Hz)',D:'Smorzamento'},'*',{F:[5,200],D:[0,1]}],
 ['M603','Carico e scarico del filamento (mm)',{L:'Carico',U:'Scarico'},'',{L:[0,1000],U:[0,1000]}],
 ['M413','Ripresa dopo un blackout',{S:'Attiva (1) / spenta (0)'},'',{S:[0,1]}]];
let PAR=[],RETE=[];
function leggiPar(){manda({cmd:'parametri'});$('parst').textContent=T('Leggo...')}
$('par').addEventListener('toggle',()=>{if($('par').open&&!PAR.length&&S.risponde)leggiPar()});
// "echo:  M92 X80.00 Y80.00" → {c:'M92',sel:[],v:[['X','80.00'],...]}
function analizza(testo){PAR=[];RETE=[];testo.split('\n').forEach(l=>{l=l.replace(/^echo:/,'').trim();if(!l||l[0]==';')return;
 const t=l.split(/\s+/),c=t[0].toUpperCase();
 if(c=='G29'){const m=/I(\d+)\s+J(\d+)\s+Z(-?[\d.]+)/.exec(l);if(m){(RETE[+m[2]]=RETE[+m[2]]||[])[+m[1]]=+m[3]}return}
 const g=GR.find(x=>x[0]==c);if(!g)return;const e={c,g,sel:[],v:[]};
 t.slice(1).forEach(k=>{const m=/^([A-Z])(-?[\d.]*)$/.exec(k);if(!m)return;
  if(!m[2]&&g[3]=='*')e.sel.push(k);else if(g[3]==m[1])e.sel.push(k);else if(m[2])e.v.push([m[1],m[2]])});
 if(e.v.length)PAR.push(e)})}
function parametri(d){analizza(d.testo||'');$('parst').textContent=T('Letti alle {0}',ora(new Date()))+
 (d.copia?' · '+T('Copia sulla microSD: {0}',d.copia.replace('/parametri/','')):'');
 const G=$('gruppi');let h='';PAR.forEach((e,i)=>{const g=e.g,sel=e.sel.join(' ');
  h+='<div class="gruppo"><h3>'+esc(T(g[1],sel)+(g[3]&&g[3]!='*'&&sel&&!g[1].includes('{0}')?' · '+sel:''))+'</h3><div class="campi">'+
  e.v.map(([k,v],j)=>'<label>'+esc(g[2][k]?T(g[2][k]):k)+'<input type="number" step="any" data-i="'+i+'" data-j="'+j+'" value="'+esc(v)+'"></label>').join('')+'</div></div>'});
 if(RETE.length){let mn=1e9,mx=-1e9;RETE.forEach(r=>r.forEach(z=>{mn=Math.min(mn,z);mx=Math.max(mx,z)}));
  const m=Math.max(Math.abs(mn),Math.abs(mx),0.05);
  h+='<div class="gruppo"><h3>'+T('Griglia del livellamento (mm)')+' <span class="nota">'+T('da {0} a {1} mm',mn.toFixed(3),mx.toFixed(3))+'</span></h3><table id="rete">'+
  RETE.slice().reverse().map(r=>'<tr>'+r.map(z=>{const a=Math.min(1,Math.abs(z)/m);
   return '<td style="background:'+(z<0?'rgba(63,184,193,':'rgba(242,140,40,')+(0.15+0.75*a)+')">'+z.toFixed(3)+'</td>'}).join('')+'</tr>').join('')+'</table></div>'}
 G.innerHTML=h;G.querySelectorAll('input').forEach(x=>x.addEventListener('input',modifiche));modifiche();bloccaPar(IN_CORSO.includes(S.stampa.fase))}
function bloccaPar(b){document.querySelectorAll('#gruppi input,#bSalva').forEach(x=>x.disabled=b);
 if(b&&PAR.length)$('parst').textContent=T('Bloccati durante la stampa')}
function cambiati(){const out=[];let fuori=false;const el=[];
 PAR.forEach((e,i)=>{let diverso=false;const v=e.v.map(([k,x],j)=>{const inp=document.querySelector('#gruppi input[data-i="'+i+'"][data-j="'+j+'"]');
  const n=inp.value.trim();const cam=n!==''&&+n!==+x;inp.classList.toggle('cam',cam);
  if(cam){diverso=true;const r=e.g[4][k];const f=r&&(+n<r[0]||+n>r[1]);if(f)fuori=true;
   el.push(T(e.g[1],e.sel.join(' '))+' · '+(e.g[2][k]?T(e.g[2][k]):k)+': '+x+' → '+n+(f?' ('+T('fuori dal solito')+')':''))}
  return [k,cam?n:x]});
  if(diverso)out.push([e.c,...e.sel,...v.map(([k,x])=>k+x)].join(' '))});return {out,fuori,el}}
function modifiche(){const {out,fuori,el}=cambiati();$('salva').hidden=!out.length;
 $('modifiche').innerHTML=el.map(t=>'<li>'+esc(t)+'</li>').join('');$('fuoriL').hidden=!fuori;if(!fuori)$('fuori').checked=false}
function salvaPar(){const {out,fuori}=cambiati();if(!out.length){msg(T('Nessuna modifica'));return}
 if(fuori&&!$('fuori').checked){msg(T('Spunta la conferma dei valori fuori dal solito'));return}
 sicuro($('bSalva'),()=>{manda({cmd:'parametri_salva',g:out});$('parst').textContent=T('Leggo...')})}
function annullaPar(){manda({cmd:'parametri_annulla'});$('parst').textContent=T('Leggo...')}
// ---- impostazioni ----
function scan(){manda({cmd:'scan'})}
function reti(a){const s=$('reti');s.innerHTML='<option value="">'+T('— scegli una rete —')+'</option>';
 a.sort((x,y)=>y[1]-x[1]).forEach(r=>{if(!r[0])return;const o=document.createElement('option');o.value=r[0];
 o.textContent=r[0]+' ('+r[1]+' dBm'+(r[2]?' 🔒':'')+')';s.appendChild(o)})}
$('reti').addEventListener('change',e=>{if(e.target.value)$('ssid').value=e.target.value});
let wprH='',nomeH=null,provata=false;
function wifi(forza){const ssid=$('ssid').value.trim();if(ssid){provata=!forza;wprH='';manda({cmd:'wifi',ssid,pass:$('pw').value,forza:!!forza})}}
// esito della prova della WiFi e indirizzo: si vede da chi configura (192.168.4.1), non da chi è già sull'indirizzo giusto
function provaWifi(d){const w=d.wifi,e=$('wpr'),qui=location.hostname,u='http://'+w.ip;let h='';
 if(w.prova=='corso')h='<b>'+T('Mi collego, può volerci mezzo minuto...')+'</b>';
 else if(w.prova=='errore'&&(provata||qui=='192.168.4.1'))h='<b class="err">'+T(w.errore=='password'?'Password sbagliata':w.errore=='assente'?'Rete non trovata (o solo a 5 GHz)':'Collegamento non riuscito')+'</b><p class="nota">'+T('Non è cambiato niente: riprova.')+'</p><button onclick="wifi(true)">'+T("Salva lo stesso (per un'altra casa)")+'</button>';
 else if(w.collegata&&w.ap&&qui!=w.ip&&!qui.endsWith('.local'))h='<b>'+T('Collegata a {0}',esc(w.ssid))+'</b><p class="nota">'+T("Segnati l'indirizzo della stampante, poi torna sul WiFi di casa e aprilo nel browser:")+'</p><b style="font-size:20px;display:block;margin:8px 0;user-select:all;-webkit-user-select:all">'+u+'</b><button class="pri" onclick="copia(this,\''+u+'\')">'+T('Copia')+'</button>';
 if(h!=wprH){wprH=h;e.innerHTML=h;e.hidden=!h;e.style.cssText=h?'border:1px solid currentColor;border-radius:10px;padding:12px;margin:10px 0':''}
 const i=['http://'+d.indirizzo];if(d.nome)i.push('http://'+d.nome+'.local');if(w.ip)i.push(u);$('ind').textContent=i.join(' · ');
 if(nomeH!==d.nome){nomeH=d.nome;$('nome').value=d.nome||''}}
function copia(b,t){const x=document.createElement('textarea');x.value=t;x.readOnly=true;x.style.cssText='position:fixed;top:0;opacity:0';document.body.append(x);x.select();x.setSelectionRange(0,99);
 let ok=false;try{ok=document.execCommand('copy')}catch(e){}x.remove();b.textContent=T(ok?'Copiato':"Tieni premuto sull'indirizzo")}
function ota(){const f=$('bin').files[0];if(!f){$('om').textContent=T('Scegli il file .bin');return}
 const x=new XMLHttpRequest();x.open('POST','/api/ota');x.setRequestHeader('Content-Type','application/octet-stream');$('pr').hidden=false;$('om').textContent=T('Invio...');
 x.upload.onprogress=e=>{if(e.lengthComputable)$('pr').value=e.loaded*100/e.total};
 x.onload=()=>{$('pr').hidden=true;$('om').textContent=x.status==200?T('Aggiornato: riavvio, ricarica la pagina tra 20 secondi'):T('Non aggiornato: {0}',T(x.responseText.trim()))};
 x.onerror=()=>{$('pr').hidden=true;$('om').textContent=T('Non aggiornato: {0}',T('Trasferimento interrotto'))};x.send(f)}
addEventListener('resize',grafico);apri();
</script></body></html>)rawliteral";
