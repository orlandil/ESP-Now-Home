// Telecamera — pagine incorporate nel firmware (per la prova dal browser; la pagina vera sarà quella dell'ESP rete).
// La chiave d'accesso, se c'è, si passa nell'indirizzo: http://esp-now-home-cam.local/?k=...
// Lingua: italiano o inglese, scelta in Impostazioni o con ?lang=it|en (la pagina dell'ESP rete la passa nel link);
// resta salvata nel browser. Come nella pagina dell'ESP rete: chiave = testo italiano, i testi fissi si traducono da soli.
#pragma once

static const char PAGINA[] = R"HTML(<!DOCTYPE html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Telecamera</title>
<style>
:root{--bg:#121418;--card:#1c1f25;--text:#eceef2;--muted:#9097a3;--line:#2b2f37;--accent:#f0b04f}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--text);font:16px/1.4 system-ui,sans-serif}
main{max-width:860px;margin:0 auto;padding:12px}h1{font-size:21px;margin:4px 0 10px}h2{font-size:15px;color:var(--muted);text-transform:uppercase;letter-spacing:.04em;margin:18px 2px 8px}
.card{background:var(--card);border-radius:14px;padding:12px;margin-bottom:10px}
.view{position:relative;background:#000;border-radius:10px;overflow:hidden;aspect-ratio:4/3;display:grid;place-items:center}
.view img{width:100%;height:100%;object-fit:contain;display:block}
.badge{position:absolute;left:8px;top:8px;background:rgba(0,0,0,.6);padding:3px 8px;border-radius:8px;font-size:13px}
.row{display:flex;gap:8px;flex-wrap:wrap;margin-top:10px}.row>*{flex:1}
button,select,input{font:inherit;color:inherit;background:var(--bg);border:1px solid var(--line);border-radius:10px;padding:9px 12px}
button{cursor:pointer;font-weight:600}button.on{background:var(--accent);color:#1b1d21;border-color:var(--accent)}
.muted{color:var(--muted);font-size:14px}.hours{display:flex;flex-wrap:wrap;gap:6px;margin-top:8px}.hours button{flex:0 0 auto;padding:6px 10px}
input[type=range]{width:100%;padding:0;accent-color:var(--accent)}label{display:flex;flex-direction:column;gap:4px;font-size:14px;color:var(--muted)}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px}
.badge.mov{left:auto;right:8px;background:#d9534f;display:none}
.zona{position:relative;margin-top:10px;background:#000;border-radius:10px;overflow:hidden;aspect-ratio:4/3;user-select:none;touch-action:none}
.zona img{width:100%;height:100%;object-fit:contain;display:block}
.zgrid{position:absolute;inset:0;display:grid;grid-template-columns:repeat(8,1fr);grid-template-rows:repeat(6,1fr)}
.zgrid div{border:1px solid rgba(255,255,255,.15);cursor:pointer}.zgrid div.on{background:rgba(240,176,79,.35);border-color:rgba(240,176,79,.6)}
.meter{height:10px;border-radius:5px;background:var(--bg);overflow:hidden;position:relative;margin-top:6px}
.meter i{position:absolute;left:0;top:0;bottom:0;background:var(--accent)}.meter b{position:absolute;top:0;bottom:0;width:2px;background:#d9534f}
header{display:flex;align-items:center;gap:8px}header h1{flex:1}
.icon{font-size:24px;line-height:1;padding:4px 10px;background:none;border:0;color:var(--muted)}
dialog{border:0;border-radius:18px;padding:0;background:var(--card);color:var(--text);width:min(860px,calc(100vw - 24px));max-height:calc(100vh - 48px)}
dialog::backdrop{background:rgba(0,0,0,.55)}.hidden{display:none!important}
.dlg{padding:16px;display:flex;flex-direction:column;gap:12px}.dlg h3{margin:0;font-size:19px;display:flex;align-items:center;gap:8px}
.dlg h3 span{flex:1}.dlg h3 button{border:0;background:none;font-size:26px;line-height:1;padding:0 6px;color:var(--muted)}
#setMenu,.setgroup{display:flex;flex-direction:column;gap:10px}
.item{display:flex;align-items:center;gap:10px;padding:10px 12px;border-radius:10px;background:var(--bg);border:0;text-align:left;width:100%;font-weight:400}
.item .grow{flex:1;min-width:0}.item .grow>span{font-weight:600}.item small{display:block;color:var(--muted);font-size:13px;overflow-wrap:anywhere}
.chev{color:var(--muted);font-size:20px;line-height:1}
.sect{background:var(--bg);border-radius:14px;padding:14px}.sect select,.sect input,.sect button{background:var(--card)}.sect .muted:last-child{margin-bottom:0}
@media(min-width:700px){#setDlg>.dlg{height:min(760px,calc(100vh - 48px))}
  .setgrid{flex:1;min-height:0;display:grid;grid-template-columns:220px minmax(0,1fr);gap:16px}#setPane{overflow:auto}
  #setMenu{gap:4px}#setMenu .item{background:none}#setMenu .item.sel{background:var(--bg);box-shadow:inset 3px 0 var(--accent)}#setMenu .chev{display:none}}
.rprev{position:sticky;top:-14px;z-index:1;background:var(--bg);margin:-14px -14px 4px;padding:14px 14px 8px;border-radius:14px 14px 0 0}
.rprev .view{width:min(100%,360px);margin:0 auto}.rg h3{font-size:14px;margin:14px 2px 6px;color:var(--text)}.rg h3:first-child{margin-top:0}
.rg label{flex-direction:row;align-items:center;justify-content:space-between;gap:8px;margin:6px 0}.rg label>span{flex:1}
.rg label select{flex:0 0 46%}.rg label input[type=range]{flex:0 0 46%}.rg label b{flex:0 0 3.2em;text-align:right;color:var(--text);font-weight:600}
.rg label.off{opacity:.45}.rg label.mio>span::after{content:" •";color:var(--accent)}details summary{cursor:pointer;color:var(--muted);font-size:14px;margin:12px 2px 4px}
.sect h4{margin:0 0 10px;font-size:15px}label.chk{flex-direction:row;align-items:center;gap:10px;color:var(--text);margin:10px 2px 0}
label.chk input{width:20px;height:20px;padding:0;accent-color:var(--accent)}button.rosso{background:#d9534f;border-color:#d9534f;color:#fff}
</style></head><body><main>
<header><h1>Telecamera</h1><button class="icon" id="setBtn" title="Impostazioni" aria-label="Impostazioni">⚙</button></header>
<div class="card">
  <div class="view"><img id="live" alt=""><span class="badge" id="badge">Foto</span><span class="badge mov" id="movBadge">● Movimento</span></div>
  <div class="row">
    <button id="bLive">Diretta</button>
    <button id="bFlash">Flash</button>
  </div>
  <p class="muted" id="stato">…</p>
</div>

<h2>Archivio</h2>
<div class="card">
  <div class="row"><select id="giorno"></select></div>
  <div class="hours" id="ore"></div>
  <div id="movBox" style="display:none"><p class="muted" style="margin:10px 2px 0">Movimenti</p><div class="hours" id="eventi"></div></div>
  <div id="player" style="display:none;margin-top:10px">
    <div class="view"><img id="arch" alt=""><span class="badge" id="archT"></span></div>
    <input type="range" id="pos" min="0" max="0" value="0" style="margin-top:10px">
    <div class="row"><button id="bPrev">‹</button><button id="bPlay">Riproduci</button><button id="bNext">›</button>
      <select id="vel"><option value="200">5 foto/s</option><option value="100">10 foto/s</option><option value="500">2 foto/s</option></select></div>
  </div>
  <p class="muted" id="archInfo"></p>
</div>

</main>
<dialog id="setDlg"><div class="dlg">
<h3><button id="setBack" class="hidden" aria-label="Indietro">‹</button><span id="setTitle">Impostazioni</span><button id="setX" aria-label="Chiudi">×</button></h3>
<div class="setgrid">
<nav id="setMenu">
  <button class="item" type="button" data-g="gen"><span class="grow"><span>Generali</span><small data-sum="gen"></small></span><span class="chev">›</span></button>
  <button class="item" type="button" data-g="reg"><span class="grow"><span>Regolazioni</span><small data-sum="reg"></small></span><span class="chev">›</span></button>
  <button class="item" type="button" data-g="mov"><span class="grow"><span>Movimento</span><small data-sum="mov"></small></span><span class="chev">›</span></button>
</nav>
<div id="setPane">
<div class="setgroup hidden" data-group="gen"><section class="sect">
  <div class="grid">
  <label>Lingua<select id="cLang"><option value="it">Italiano</option><option value="en">English</option></select></label>
  <label>Una foto ogni<select id="cInt"><option value="0">mai (solo diretta)</option><option value="5">5 s</option><option value="10">10 s</option><option value="30">30 s</option><option value="60">1 min</option><option value="300">5 min</option><option value="600">10 min</option></select></label>
  <label>Tieni le foto per<select id="cGio"><option value="0">finché c'è spazio</option><option value="3">3 giorni</option><option value="7">7 giorni</option><option value="14">14 giorni</option><option value="30">30 giorni</option><option value="90">90 giorni</option></select></label>
  <label>Risoluzione<select id="cRis"><option value="10">640×480</option><option value="11">800×600</option><option value="12">1024×768</option><option value="13">1280×720</option><option value="14">1280×1024</option><option value="15">1600×1200</option></select></label>
  <label>Qualità<select id="cQua"><option value="8">alta (foto più pesanti)</option><option value="12">media</option><option value="20">bassa (più leggere)</option></select></label>
</div>
  <p class="muted">Le modifiche valgono subito. <a href="/wifi" style="color:var(--accent)">Cambia WiFi</a></p><p class="muted" id="apInfo"></p>
</section>
<section class="sect">
  <h4>Indirizzo</h4>
  <p class="muted">Si apre sempre con <b id="nInd"></b>, anche se cambi router.</p>
  <div class="grid"><label>Nome a scelta (facoltativo)<input id="nNome" maxlength="30" placeholder="giardino"></label></div>
  <div class="row"><button id="nBtn">Salva il nome</button><button id="nEti">Etichetta con QR</button></div>
  <p class="muted" id="nInfo"></p>
</section>
<section class="sect">
  <h4>microSD</h4>
  <p id="sdRiga" style="margin:4px 2px"></p>
  <div class="meter" id="sdBar"><i id="sdLiv"></i></div>
  <p class="muted" id="sdDett"></p>
</section>
<section class="sect">
  <h4>Cancella i dati</h4>
  <div class="grid"><label>Periodo<select id="dPer"><option value="ora">ultima ora</option><option value="oggi">oggi</option><option value="settimana">ultima settimana</option><option value="tutto">tutto</option></select></label></div>
  <label class="chk"><input type="checkbox" id="dFoto" checked>Foto e raffiche del movimento</label>
  <label class="chk"><input type="checkbox" id="dLog" checked>Log della telecamera</label>
  <div class="row"><button id="dBtn">Cancella</button></div>
  <p class="muted">Si cancellano dalla microSD della telecamera e non si possono recuperare.</p>
  <p class="muted" id="dInfo"></p>
</section>
<section class="sect">
  <h4>Impostazioni di fabbrica</h4>
  <p class="muted">Cancella WiFi, nome a scelta, abbinamento a ESP-NOW Home, immagine, foto periodiche e movimento. Restano il firmware, le foto sulla microSD e la password della rete di configurazione (l'etichetta vale ancora). Si può fare anche premendo RST 5 volte di fila, una ogni 2 secondi circa.</p>
  <div class="row"><button id="fBtn">Ripristina</button></div>
  <p class="muted" id="fInfo"></p>
</section></div>

<div class="setgroup hidden" data-group="reg"><section class="sect">
  <div class="rprev"><div class="view"><img id="rImg" alt=""></div></div>
  <div class="rg" id="rg"></div>
  <div class="row"><button id="rDef">Valori predefiniti</button></div>
  <p class="muted">Le modifiche valgono subito, anche per le foto salvate e il rilevamento del movimento. Il punto arancione segna quelle cambiate da te; le altre restano come le sceglie il sensore. Telecamera montata a testa in giù: ribaltata e specchiata.</p>
  <p class="muted" id="rSens"></p>
</section></div>

<div class="setgroup hidden" data-group="mov"><section class="sect">
  <div class="grid">
    <label>Rileva il movimento<select id="mAtt"><option value="0">no</option><option value="1">sì (confronto tra le foto)</option></select></label>
    <label>Sensibilità<select id="mSens"><option value="1">1 (poca)</option><option value="2">2</option><option value="3">3</option><option value="4">4</option><option value="5">5</option><option value="6">6</option><option value="7">7</option><option value="8">8</option><option value="9">9</option><option value="10">10 (tanta)</option></select></label>
    <label>Raffica fino a<select id="mDur"><option value="10">10 s dopo l'ultimo movimento</option><option value="30">30 s dopo l'ultimo movimento</option><option value="60">1 min dopo l'ultimo movimento</option><option value="120">2 min dopo l'ultimo movimento</option></select></label>
    <label>Foto nella raffica<select id="mFps"><option value="2">2 al secondo</option><option value="1">1 al secondo</option></select></label>
  </div>
  <p class="muted" id="mInfo" style="margin-bottom:0">…</p>
  <div class="meter"><i id="mLiv"></i><b id="mSog"></b></div>
  <p class="muted">Zona controllata: tocca i riquadri per escluderli o includerli (per esempio una finestra con gli alberi o una tenda).
    <button id="mTutta" style="padding:4px 10px;margin-left:6px">Tutta</button></p>
  <div class="zona"><img id="zImg" alt=""><div class="zgrid" id="zGrid"></div></div>
</section></div>
</div></div></div></dialog>

<script>
"use strict";
const $=s=>document.querySelector(s);
// ---- lingua ----
const LQ=new URLSearchParams(location.search).get("lang");
if(LQ==="it"||LQ==="en")localStorage.setItem("lang",LQ);
let LANG=localStorage.getItem("lang")||(/^it\b/i.test(navigator.language||"it")?"it":"en");
const EN={"Telecamera":"Camera","Foto":"Photo","● Movimento":"● Motion","Diretta":"Live","● Diretta":"● Live","Ferma diretta":"Stop live",
"Archivio":"Archive","Movimenti":"Motion events","Riproduci":"Play","Pausa":"Pause","5 foto/s":"5 photos/s","10 foto/s":"10 photos/s",
"2 foto/s":"2 photos/s","Impostazioni":"Settings","Lingua":"Language","Una foto ogni":"One photo every","mai (solo diretta)":"never (live only)",
"Tieni le foto per":"Keep photos for","finché c'è spazio":"while there is space","3 giorni":"3 days","7 giorni":"7 days","14 giorni":"14 days",
"30 giorni":"30 days","90 giorni":"90 days","Risoluzione":"Resolution","Qualità":"Quality","alta (foto più pesanti)":"high (bigger photos)",
"media":"medium","bassa (più leggere)":"low (smaller)",
"Le modifiche valgono subito.":"Changes apply at once.","Rete di configurazione (se manca il WiFi): «{0}», password {1}":"Configuration network (when the WiFi is missing): “{0}”, password {1}","Cambia WiFi":"Change WiFi","Movimento":"Motion","Rileva il movimento":"Detect motion",
"no":"no","sì (confronto tra le foto)":"yes (comparing photos)","Sensibilità":"Sensitivity","1 (poca)":"1 (low)","10 (tanta)":"10 (high)",
"Raffica fino a":"Burst until","10 s dopo l'ultimo movimento":"10 s after the last motion","30 s dopo l'ultimo movimento":"30 s after the last motion",
"1 min dopo l'ultimo movimento":"1 min after the last motion","2 min dopo l'ultimo movimento":"2 min after the last motion",
"Foto nella raffica":"Photos in the burst","2 al secondo":"2 per second","1 al secondo":"1 per second",
"Zona controllata: tocca i riquadri per escluderli o includerli (per esempio una finestra con gli alberi o una tenda).":
"Watched area: tap the squares to leave them out or put them back (for example a window with trees or a curtain).","Tutta":"All",
"Diretta non disponibile (forse la sta già guardando qualcun altro)":"Live view not available (maybe someone else is already watching)",
"ora non ancora sincronizzata":"time not synchronised yet","microSD assente":"no microSD",
"nessuna scheda (o non risponde)":"no card (or not answering)",
"Non pronta: {0}":"Not ready: {0}","{0} · piena al {1} % ({2} di {3}, liberi {4})":"{0} · {1} % full ({2} of {3}, {4} free)",
"archivio: {0} giorni, dal {1}":"archive: {0} days, since {1}","archivio: 1 giorno, dal {1}":"archive: 1 day, since {1}",
"archivio vuoto":"archive empty","log {0} KB":"log {0} KB",
"sotto il {0} % libero si cancellano i giorni più vecchi":"below {0} % free the oldest days are deleted",
"microSD piena al {0} %":"microSD {0} % full","senza microSD":"no microSD","non formattata FAT32":"not formatted as FAT32",
"non scrive (rovinata o protetta)":"cannot write (damaged or protected)","errori di scrittura":"write errors",
"non montata":"not mounted","non ancora controllata":"not checked yet","CAMERA NON AVVIATA · ":"CAMERA NOT STARTED · ",
"PSRAM assente: massimo 640×480 · ":"no PSRAM: 640×480 at most · ","{0} foto salvate dall'avvio":"{0} photos saved since start-up",
"Chiave mancante o errata: apri la pagina con ?k=<chiave>":"Key missing or wrong: open the page with ?k=<key>",
"Telecamera non raggiungibile":"Camera unreachable","Rilevamento spento":"Detection off",
"Cambiamento adesso: {0}% della zona · scatta sopra {1}%":"Change now: {0}% of the area · triggers above {1}%",
" · MOVIMENTO IN CORSO":" · MOTION NOW","{0} movimenti dall'avvio":"{0} motion events since start-up","nessuna foto salvata":"no photos saved",
"Scegli un'ora":"Choose an hour","Regolazioni":"Adjustments","Generali":"General","una foto ogni {0}":"one photo every {0}",
"nessuna foto salvata in automatico":"no automatic photos","ribaltata":"flipped","specchiata":"mirrored","orientamento normale":"normal orientation",
"{0} regolazioni cambiate":"{0} adjustments changed","1 regolazione cambiata":"1 adjustment changed","valori del sensore":"sensor values",
"acceso · sensibilità {0}":"on · sensitivity {0}","spento":"off","movimento in corso":"motion now","Valori predefiniti":"Default values",
"Le modifiche valgono subito, anche per le foto salvate e il rilevamento del movimento. Il punto arancione segna quelle cambiate da te; le altre restano come le sceglie il sensore. Telecamera montata a testa in giù: ribaltata e specchiata.":
"Changes apply at once, also to saved photos and motion detection. The orange dot marks the ones you changed; the others stay as the sensor sets them. Camera mounted upside down: flipped and mirrored.",
"Orientamento":"Orientation","Ribaltata (sottosopra)":"Flipped (upside down)","Specchiata (destra ↔ sinistra)":"Mirrored (left ↔ right)",
"Immagine":"Image","Luminosità":"Brightness","Contrasto":"Contrast","Saturazione (colori)":"Saturation (colours)","Nitidezza":"Sharpness",
"Riduzione del rumore":"Noise reduction","Effetto":"Effect","nessuno":"none","negativo":"negative","bianco e nero":"black and white",
"rossastro":"reddish","verdastro":"greenish","bluastro":"bluish","seppia":"sepia","Bilanciamento del bianco":"White balance",
"Automatico":"Automatic","Guadagno automatico dei colori":"Automatic colour gain","Luce":"Light","automatica":"automatic","sole":"sunny",
"nuvoloso":"cloudy","ufficio":"office","casa":"home","Esposizione":"Exposure","Esposizione automatica":"Automatic exposure",
"Esposizione automatica avanzata (DSP)":"Advanced automatic exposure (DSP)","Livello dell'esposizione":"Exposure level",
"Esposizione a mano":"Manual exposure","Guadagno (amplificazione)":"Gain (amplification)","Guadagno automatico":"Automatic gain",
"Guadagno a mano":"Manual gain","Guadagno massimo":"Maximum gain","Avanzate":"Advanced","Correzione dei pixel neri":"Black pixel correction",
"Correzione dei pixel bianchi":"White pixel correction","Correzione gamma":"Gamma correction","Correzione della lente":"Lens correction",
"Riduzione della risoluzione (DCW)":"Downsize (DCW)","Barre colorate di prova":"Test colour bars","sì":"yes",
"Sensore {0}":"Sensor {0}","Sensore {0} · regolazioni non disponibili con la camera spenta":"Sensor {0} · adjustments not available while the camera is off",
"altro":"other","non avviato":"not started","regolazione sconosciuta":"unknown adjustment",
"Movimento delle {0}: {1} foto":"Motion at {0}: {1} photos","{0} foto":"{0} photos",
"Cancella i dati":"Delete data","Periodo":"Time range","ultima ora":"last hour","oggi":"today","ultima settimana":"last week",
"tutto":"all time","Foto e raffiche del movimento":"Photos and motion bursts","Log della telecamera":"Camera log","Cancella":"Delete",
"Si cancellano dalla microSD della telecamera e non si possono recuperare.":"They are deleted from the camera's microSD and cannot be recovered.",
"Scegli cosa cancellare":"Choose what to delete","Tocca di nuovo per cancellare":"Tap again to delete",
"Cancello… {0} file finora":"Deleting… {0} files so far","Fatto: {0} file cancellati":"Done: {0} files deleted",
"niente da cancellare":"nothing to delete","periodo non valido":"invalid time range","cancellazione già in corso":"a deletion is already running",
"Errore: {0}":"Error: {0}",
"Indirizzo":"Address","Si apre sempre con":"It always opens at",", anche se cambi router.":", even if you change router.",
"Nome a scelta (facoltativo)":"Name of your choice (optional)","Salva il nome":"Save the name","Etichetta con QR":"Label with QR",
"Si apre anche con http://{0}.local":"It also opens at http://{0}.local","nome non utilizzabile":"name not usable",
"nome già usato da un altro dispositivo":"name already used by another device","Nessun nome a scelta":"No name of your choice",
"Impostazioni di fabbrica":"Factory settings","Ripristina":"Restore","Tocca di nuovo per ripristinare":"Tap again to restore",
"Cancella WiFi, nome a scelta, abbinamento a ESP-NOW Home, immagine, foto periodiche e movimento. Restano il firmware, le foto sulla microSD e la password della rete di configurazione (l'etichetta vale ancora). Si può fare anche premendo RST 5 volte di fila, una ogni 2 secondi circa.":
"Deletes WiFi, name of your choice, pairing with ESP-NOW Home, image, periodic photos and motion settings. The firmware, the photos on the microSD and the configuration network password stay (the label is still valid). It can also be done by pressing RST 5 times in a row, about every 2 seconds.",
"Fatto: la telecamera si riavvia. Per configurarla di nuovo collegati alla rete «{0}» e apri http://192.168.4.1":
"Done: the camera is restarting. To set it up again join the network “{0}” and open http://192.168.4.1"};
function T(s,...a){const r=LANG==="en"&&EN[s]||s;return a.length?r.replace(/\{(\d)\}/g,(_,k)=>a[k]):r;}
let nMod=false,nMsg=false;   // nome a scelta: campo modificato, errore mostrato
const ORIG=new WeakMap();
function traduci(){
  document.documentElement.lang=LANG; document.title=T("Telecamera"); $("#cLang").value=LANG;
  const w=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT);
  for(let n;(n=w.nextNode());){
    if(n.parentElement.closest("script,style,#stato,#mInfo,#archInfo,#ore,#eventi,#giorno,#archT,#rg,#rSens,#setTitle,#dInfo,#fInfo,#nInd,#nInfo,[data-sum]"))continue;
    const o=ORIG.get(n)??n.nodeValue,k=o.trim(); if(!k||!EN[k])continue;
    ORIG.set(n,o); n.nodeValue=LANG==="en"?o.replace(k,()=>EN[k]):o;
  }
}
const K=new URLSearchParams(location.search).get("k")||localStorage.getItem("camk")||"";
if(K)localStorage.setItem("camk",K);
const q=(p,extra="")=>p+(p.includes("?")?"&":"?")+(K?"k="+encodeURIComponent(K):"")+extra;
const api=p=>fetch(q(p)).then(r=>{if(!r.ok)throw new Error(r.status);return r.json()});
let live=false,snapTimer=0,flash=false,files=[],day="",hour="",ev="",playTimer=0,zona=0n,zonaPend=0;

// ---- vista ----
// la telecamera tiene al massimo 7 collegamenti: con le impostazioni aperte la foto qui sotto (coperta) non si aggiorna
function snap(){ if(live)return; if($("#setDlg").open){ snapTimer=setTimeout(snap,1000); return; } const i=$("#live"); i.onload=i.onerror=()=>{snapTimer=setTimeout(snap,2000)}; i.src=q("/foto.jpg","&t="+Date.now()); }
function setLive(on){
  live=on; clearTimeout(snapTimer);
  $("#bLive").classList.toggle("on",on); $("#bLive").textContent=T(on?"Ferma diretta":"Diretta");
  $("#badge").textContent=T(on?"● Diretta":"Foto");
  const i=$("#live");
  if(on){ i.onload=null; i.onerror=()=>{setLive(false); $("#stato").textContent=T("Diretta non disponibile (forse la sta già guardando qualcun altro)");}; i.src=q("http://"+location.hostname+":81/stream"); }
  else { i.src=""; snap(); }
}
$("#bLive").onclick=()=>setLive(!live);
$("#bFlash").onclick=()=>{flash=!flash; $("#bFlash").classList.toggle("on",flash); fetch(q("/api/flash?on="+(flash?1:0)));};
document.addEventListener("visibilitychange",()=>{ if(document.hidden&&live)setLive(false); });

// ---- stato e impostazioni ----
function stato(){
  api("/api/stato").then(s=>{
    const ora=s.oraOk?new Date(s.ora*1000).toLocaleString(LANG==="en"?"en-GB":"it-IT"):T("ora non ancora sincronizzata");
    const sd=s.sd.ok?`microSD ${s.sd.usata} / ${s.sd.totale} MB`:s.sd.errore?`microSD: ${T(s.sd.errore)}`:T("microSD assente");
    $("#bFlash").style.display=s.flash===false?"none":"";
    const cam=!s.camera.ok?T("CAMERA NON AVVIATA · "):s.camera.psram?"":T("PSRAM assente: massimo 640×480 · ");
    $("#stato").textContent=`${cam}${ora} · ${sd} · ${T("{0} foto salvate dall'avvio",s.salvate)}${s.rssi!=null?` · WiFi ${s.rssi} dBm`:""}`;
    $("#nInd").textContent="http://"+s.indirizzo; if(document.activeElement!==$("#nNome")&&!nMod)$("#nNome").value=s.nome||"";
    if(!nMsg)$("#nInfo").textContent=s.nome?T("Si apre anche con http://{0}.local",s.nome):"";
    if(s.apSsid)apNome=s.apSsid;
    if(s.apPass)$("#apInfo").textContent=T("Rete di configurazione (se manca il WiFi): «{0}», password {1}",s.apSsid,s.apPass);
    movStato(s.movimento); regStato(s.reg,s.camera);
    for(const [id,k] of [["#mAtt","attivo"],["#mSens","sens"],["#mDur","durata"],["#mFps","fps"]]){
      const el=$(id); if(document.activeElement===el)continue;
      if(![...el.options].some(o=>o.value==s.mov[k])) el.add(new Option(String(s.mov[k]),s.mov[k]));
      el.value=s.mov[k];
    }
    if(!zonaPend){ zona=BigInt("0x"+s.mov.zona); disegnaZona(); }
    for(const [id,k] of [["#cInt","intervallo"],["#cGio","giorni"],["#cRis","risoluzione"],["#cQua","qualita"]]){
      const el=$(id); if(document.activeElement===el)continue;
      if(![...el.options].some(o=>o.value==s.cfg[k])) el.add(new Option(String(s.cfg[k]),s.cfg[k]));
      el.value=s.cfg[k];
    }
    sdStato(s.sd); dMostra(s.cancella); ultimo=s; renderSum();
  }).catch(e=>{ $("#stato").textContent=T(e.message=="401"?"Chiave mancante o errata: apri la pagina con ?k=<chiave>":"Telecamera non raggiungibile"); });
}
for(const [id,k] of [["#cInt","intervallo"],["#cGio","giorni"],["#cRis","risoluzione"],["#cQua","qualita"]])
  $(id).onchange=()=>api(`/api/config?${k}=${$(id).value}`).then(stato);

// ---- stato della microSD (come Impostazioni → Sistema → Storico dell'ESP rete) ----
const fmtMb=mb=>mb>=1024?`${(mb/1024).toFixed(1).replace(".",LANG==="en"?".":",")} GB`:`${mb} MB`;
function sdPct(sd){ return sd&&sd.ok&&sd.totale?Math.round(sd.usata*100/sd.totale):null; }
function sdStato(sd){
  const p=sdPct(sd);
  $("#sdBar").style.display=p==null?"none":"";
  if(p==null){ $("#sdRiga").textContent=sd&&sd.errore?T("Non pronta: {0}",T(sd.errore)):T("microSD assente"); $("#sdDett").textContent=""; return; }
  $("#sdLiv").style.width=p+"%"; $("#sdLiv").style.background=p>=100-(sd.minLibero||10)?"#d9534f":"";
  $("#sdRiga").textContent=T("{0} · piena al {1} % ({2} di {3}, liberi {4})",sd.tipo||"microSD",p,fmtMb(sd.usata),fmtMb(sd.totale),fmtMb(sd.totale-sd.usata));
  const d=[];
  if(sd.giorni)d.push(T(sd.giorni>1?"archivio: {0} giorni, dal {1}":"archivio: 1 giorno, dal {1}",sd.giorni,fmtDay(sd.dal)));
  else d.push(T("archivio vuoto"));
  if(sd.logKb!=null)d.push(T("log {0} KB",sd.logKb));
  d.push(T("sotto il {0} % libero si cancellano i giorni più vecchi",sd.minLibero||10));
  $("#sdDett").textContent=d.join(" · ");
}

// ---- cancellazione (come nei browser: ultima ora, oggi, ultima settimana, tutto) ----
let dConf=0,dSegui=false;
function dReset(){ clearTimeout(dConf); dConf=0; $("#dBtn").textContent=T("Cancella"); $("#dBtn").classList.remove("rosso"); }
function dMostra(c){
  if(!c)return;
  $("#dBtn").disabled=c.attiva;
  if(c.attiva)$("#dInfo").textContent=T("Cancello… {0} file finora",c.file);
  else if(dSegui){ dSegui=false; $("#dInfo").textContent=T("Fatto: {0} file cancellati",c.file); day=""; giorni(); }
}
function dPoll(){ api("/api/stato").then(s=>{ dMostra(s.cancella); if(s.cancella&&s.cancella.attiva)setTimeout(dPoll,1000); }).catch(()=>setTimeout(dPoll,2000)); }
$("#dBtn").onclick=()=>{
  const foto=$("#dFoto").checked,log=$("#dLog").checked;
  if(!foto&&!log){ $("#dInfo").textContent=T("Scegli cosa cancellare"); return; }
  if(!dConf){ dConf=setTimeout(dReset,5000); $("#dBtn").textContent=T("Tocca di nuovo per cancellare"); $("#dBtn").classList.add("rosso"); return; }
  dReset(); $("#dInfo").textContent="";
  fetch(q(`/api/cancella?periodo=${$("#dPer").value}&foto=${foto?1:0}&log=${log?1:0}`))
    .then(async r=>{ if(!r.ok)throw new Error(await r.text()); return r.json(); })
    .then(s=>{ dSegui=true; dMostra(s.cancella); if(s.cancella.attiva)setTimeout(dPoll,1000); })
    .catch(e=>{ $("#dInfo").textContent=T("Errore: {0}",T(e.message)); });
};

// ---- impostazioni di fabbrica ----
let fConf=0,apNome="ESP-NOW-Home-Cam";
function fReset(){ clearTimeout(fConf); fConf=0; $("#fBtn").textContent=T("Ripristina"); $("#fBtn").classList.remove("rosso"); }
$("#fBtn").onclick=()=>{
  if(!fConf){ fConf=setTimeout(fReset,5000); $("#fBtn").textContent=T("Tocca di nuovo per ripristinare"); $("#fBtn").classList.add("rosso"); return; }
  fReset(); $("#fInfo").textContent="";
  fetch(q("/api/fabbrica"),{method:"POST"}).then(async r=>{ if(!r.ok)throw new Error(await r.text());
    localStorage.removeItem("camk"); $("#fBtn").disabled=true;
    $("#fInfo").textContent=T("Fatto: la telecamera si riavvia. Per configurarla di nuovo collegati alla rete «{0}» e apri http://192.168.4.1",apNome); })
    .catch(e=>{ $("#fInfo").textContent=T("Errore: {0}",T(e.message)); });
};

// ---- regolazioni ----
// [nome in /api/config?reg=, etichetta, scelte (null = cursore)]; quelle che il sensore non ha non arrivano in s.reg
const SINO=["no","sì"];
const REG=[
  ["Orientamento",[["ribaltata","Ribaltata (sottosopra)",SINO],["specchiata","Specchiata (destra ↔ sinistra)",SINO]]],
  ["Immagine",[["lum","Luminosità"],["contr","Contrasto"],["sat","Saturazione (colori)"],["nitid","Nitidezza"],["rumore","Riduzione del rumore"],
    ["effetto","Effetto",["nessuno","negativo","bianco e nero","rossastro","verdastro","bluastro","seppia"]]]],
  ["Bilanciamento del bianco",[["awb","Automatico",SINO],["awbGain","Guadagno automatico dei colori",SINO],
    ["wbModo","Luce",["automatica","sole","nuvoloso","ufficio","casa"]]]],
  ["Esposizione",[["aec","Esposizione automatica",SINO],["aec2","Esposizione automatica avanzata (DSP)",SINO],["aeLiv","Livello dell'esposizione"],
    ["aecVal","Esposizione a mano"]]],
  ["Guadagno (amplificazione)",[["agc","Guadagno automatico",SINO],["agcGain","Guadagno a mano"],
    ["gainMax","Guadagno massimo",["2×","4×","8×","16×","32×","64×","128×"]]]],
  ["Avanzate",[["bpc","Correzione dei pixel neri",SINO],["wpc","Correzione dei pixel bianchi",SINO],["gamma","Correzione gamma",SINO],
    ["lente","Correzione della lente",SINO],["dcw","Riduzione della risoluzione (DCW)",SINO],["barre","Barre colorate di prova",SINO]]]];
let regFirma="",regPend=0;
function regStato(r,cam){
  if(ultimo){ ultimo.reg=r; ultimo.camera=cam; renderSum(); }
  $("#rSens").textContent=T(cam.ok?"Sensore {0}":"Sensore {0} · regolazioni non disponibili con la camera spenta",T(cam.sensore||"non avviato"));
  if(regPend)return;  // una modifica appena mandata: si aspetta la sua risposta
  const v={ribaltata:[r.ribaltata,0,1,0],specchiata:[r.specchiata,0,1,0]};
  for(const k in r)if(Array.isArray(r[k]))v[k]=r[k];
  const firma=Object.keys(v).join()+LANG;
  if(firma!==regFirma){ regFirma=firma; regDisegna(v); }
  for(const [k,[val,,,mio]] of Object.entries(v)){
    const el=$("#r_"+k); if(!el||document.activeElement===el)continue;
    el.value=val; regValore(el); el.closest("label").classList.toggle("mio",!!mio);
  }
  // il valore a mano conta solo con l'automatico spento (e il massimo solo con l'automatico acceso)
  const off=(k,on)=>{const el=$("#r_"+k); if(el)el.closest("label").classList.toggle("off",!on);};
  if(v.aec){ off("aecVal",!v.aec[0]); off("aeLiv",!!v.aec[0]); }
  if(v.agc){ off("agcGain",!v.agc[0]); off("gainMax",!!v.agc[0]); }
  if(v.awb) off("wbModo",!!v.awb[0]);
}
function regDisegna(v){
  let h="";
  for(const [gr,voci] of REG){
    const qui=voci.filter(x=>v[x[0]]); if(!qui.length)continue;
    let g=`<h3>${T(gr)}</h3>`;
    for(const [k,et,sc] of qui){
      const [,lo,hi]=v[k];
      g+=`<label><span>${T(et)}</span>`+(sc?`<select id="r_${k}">${sc.slice(0,hi-lo+1).map((t,n)=>`<option value="${lo+n}">${T(t)}</option>`).join("")}</select>`
        :`<input type="range" id="r_${k}" min="${lo}" max="${hi}" step="1"><b></b>`)+`</label>`;
    }
    h+=gr==="Avanzate"?`<details><summary>${T(gr)}</summary>${g.replace(/^<h3>.*?<\/h3>/,"")}</details>`:g;
  }
  $("#rg").innerHTML=h;
}
function regValore(el){ const b=el.nextElementSibling; if(b&&b.tagName==="B")b.textContent=(el.min<0&&el.value>0?"+":"")+el.value; }
$("#rg").addEventListener("input",e=>{ if(e.target.type==="range")regValore(e.target); });
$("#rg").addEventListener("change",e=>{
  const el=e.target,k=el.id.slice(2);
  const p=k==="ribaltata"?"capovolta="+el.value:k==="specchiata"?"specchiata="+el.value:`reg=${k}&v=${el.value}`;
  regInvia(p);
});
$("#rDef").onclick=()=>regInvia("reg=predefinite");
function regInvia(p){
  regPend++;
  api("/api/config?"+p).then(s=>{ regPend--; regStato(s.reg,s.camera); setTimeout(rFoto,p.includes("predefinite")?1500:400); })
    .catch(()=>{ regPend--; stato(); });
}
// anteprima accanto alle regolazioni: ogni 3 s, solo quando si vede
let rVisto=false,rTimer=0;
function rFoto(){ clearTimeout(rTimer); if(!rVisto||document.hidden)return; const i=$("#rImg");
  i.onload=i.onerror=()=>{rTimer=setTimeout(rFoto,3000)}; i.src=q("/foto.jpg","&t="+Date.now()); }
new IntersectionObserver(e=>{ rVisto=e[0].isIntersecting; if(rVisto)rFoto(); }).observe($("#rImg").closest(".sect"));

// ---- movimento ----
function movStato(m){
  $("#movBadge").style.display=m.inCorso?"block":"none";
  $("#mInfo").textContent=!m.attivo?T("Rilevamento spento"):
    `${T("Cambiamento adesso: {0}% della zona · scatta sopra {1}%",m.livello.toFixed(1),m.soglia.toFixed(1))}${m.inCorso?T(" · MOVIMENTO IN CORSO"):""} · ${T("{0} movimenti dall'avvio",m.eventi)}`;
  const max=Math.max(10,m.soglia*3);
  $("#mLiv").style.width=Math.min(100,m.livello/max*100)+"%";
  $("#mSog").style.left=Math.min(100,m.soglia/max*100)+"%";
}
for(const [id,k] of [["#mAtt","mov"],["#mSens","sens"],["#mDur","durata"],["#mFps","fps"]])
  $(id).onchange=()=>api(`/api/config?${k}=${$(id).value}`).then(stato);
setInterval(()=>{ if(document.hidden||$("#mAtt").value!=="1"||($("#setDlg").open&&setG!=="mov"))return; api("/api/movimento").then(movStato).catch(()=>{}); },1000);
const zg=$("#zGrid");
for(let k=0;k<48;k++){ const d=document.createElement("div"); d.dataset.k=k; zg.appendChild(d); }
function disegnaZona(){ [...zg.children].forEach(d=>d.classList.toggle("on",!!((zona>>BigInt(d.dataset.k))&1n))); }
function salvaZona(){ clearTimeout(zonaPend); zonaPend=setTimeout(()=>{ api("/api/config?zona="+zona.toString(16).padStart(12,"0")).then(()=>{zonaPend=0;}).catch(()=>{zonaPend=0;}); },600); }
// tocco o trascinamento: tutti i riquadri toccati prendono lo stato opposto del primo
let zDrag=null;
zg.onpointerdown=e=>{ const d=e.target.closest("[data-k]"); if(!d)return; zDrag=!((zona>>BigInt(d.dataset.k))&1n); zTocca(d); zg.setPointerCapture(e.pointerId); };
zg.onpointermove=e=>{ if(zDrag===null)return; const d=document.elementFromPoint(e.clientX,e.clientY); if(d&&d.parentNode===zg)zTocca(d); };
zg.onpointerup=zg.onpointercancel=()=>{ if(zDrag!==null){ zDrag=null; salvaZona(); } };
function zTocca(d){ const b=1n<<BigInt(d.dataset.k); zona=zDrag?zona|b:zona&~b; if(!zona)zona=b; disegnaZona(); }
$("#mTutta").onclick=()=>{ zona=(1n<<48n)-1n; disegnaZona(); salvaZona(); };
// foto sotto la griglia della zona: ogni 5 s, solo quando si vede
let zVisto=false,zTimer=0;
function zFoto(){ clearTimeout(zTimer); if(!zVisto||document.hidden)return; const i=$("#zImg");
  i.onload=i.onerror=()=>{zTimer=setTimeout(zFoto,5000)}; i.src=q("/foto.jpg","&t="+Date.now()); }
new IntersectionObserver(e=>{ zVisto=e[0].isIntersecting; if(zVisto)zFoto(); }).observe($(".zona"));

// ---- finestra delle impostazioni (come sulla pagina dell'ESP rete) ----
// gruppi gen, reg, mov; "" = elenco (solo sul telefono: dai 700 px l'elenco è sempre a sinistra)
const SET_NAMES={gen:"Generali",reg:"Regolazioni",mov:"Movimento"};
const setWide=matchMedia("(min-width:700px)");
let setG="",ultimo=null;
function setGo(g){
  setG=g||(setWide.matches?"gen":"");
  const wide=setWide.matches;
  document.querySelectorAll(".setgroup").forEach(d=>d.classList.toggle("hidden",d.dataset.group!==setG));
  document.querySelectorAll("#setMenu .item").forEach(b=>b.classList.toggle("sel",b.dataset.g===setG));
  $("#setMenu").classList.toggle("hidden",!wide&&!!setG);
  $("#setBack").classList.toggle("hidden",wide||!setG);
  $("#setTitle").textContent=T(!wide&&setG?SET_NAMES[setG]:"Impostazioni");
  $("#setPane").scrollTop=$("#setDlg").scrollTop=0;
}
$("#setMenu").onclick=e=>{ const b=e.target.closest("[data-g]"); if(b)setGo(b.dataset.g); };
$("#setBack").onclick=()=>setGo("");
$("#setX").onclick=()=>$("#setDlg").close();
$("#setBtn").onclick=()=>{ $("#setDlg").showModal(); setGo(""); stato(); };
setWide.addEventListener("change",()=>{ if($("#setDlg").open)setGo(setG); });
// telefono: il tasto "indietro" (Esc) torna all'elenco invece di chiudere
$("#setDlg").addEventListener("cancel",e=>{ if(!setWide.matches&&setG){ e.preventDefault(); setGo(""); } });
// clic fuori dalla finestra: chiude
$("#setDlg").addEventListener("click",e=>{ if(e.target===$("#setDlg"))$("#setDlg").close(); });
// riassunto sotto il nome di ogni gruppo
function renderSum(){
  const s=ultimo; if(!s)return;
  const put=(g,...t)=>$(`[data-sum=${g}]`).textContent=t.filter(Boolean).join(" · ");
  const txt=id=>{ const o=$(id).selectedOptions[0]; return o?o.text:""; };
  put("gen",LANG==="en"?"English":"Italiano",s.cfg.intervallo?T("una foto ogni {0}",txt("#cInt")):T("nessuna foto salvata in automatico"),txt("#cRis"),sdPct(s.sd)!=null?T("microSD piena al {0} %",sdPct(s.sd)):T("senza microSD"));
  const r=s.reg||{},n=Object.values(r).filter(v=>Array.isArray(v)&&v[3]).length;
  put("reg",r.ribaltata&&T("ribaltata"),r.specchiata&&T("specchiata"),!r.ribaltata&&!r.specchiata&&T("orientamento normale"),
    n?T(n>1?"{0} regolazioni cambiate":"1 regolazione cambiata",n):T("valori del sensore"));
  put("mov",s.mov.attivo?T("acceso · sensibilità {0}",s.mov.sens):T("spento"),s.movimento&&s.movimento.inCorso&&T("movimento in corso"));
}

// ---- archivio ----
const fmtDay=g=>`${g.slice(6,8)}/${g.slice(4,6)}/${g.slice(0,4)}`;
function giorni(){
  api("/api/giorni").then(g=>{
    const sel=$("#giorno"); const keep=sel.value;
    sel.innerHTML=g.length?g.map(x=>`<option value="${x}">${fmtDay(x)}</option>`).join(""):`<option value=''>${T("nessuna foto salvata")}</option>`;
    if(g.includes(keep))sel.value=keep;
    if(sel.value&&sel.value!==day)ore(sel.value); else if(day)listaEventi(day);
  }).catch(()=>{});
}
$("#giorno").onchange=()=>ore($("#giorno").value);
function listaEventi(g){
  api("/api/eventi?giorno="+g).then(e=>{
    if(g!==day)return;
    $("#movBox").style.display=e.length?"":"none";
    $("#eventi").innerHTML=e.map(x=>`<button data-e="${x.ora}">${x.ora.slice(0,2)}:${x.ora.slice(2,4)}:${x.ora.slice(4,6)} <span class="muted">(${x.n})</span></button>`).join("");
    evidenzia();
  }).catch(()=>{});
}
function ore(g){
  day=g; $("#ore").innerHTML=""; $("#eventi").innerHTML=""; $("#movBox").style.display="none"; $("#player").style.display="none";
  if(!g)return;
  listaEventi(g);
  api("/api/ore?giorno="+g).then(h=>{
    $("#ore").innerHTML=h.map(x=>`<button data-h="${x.ora}">${x.ora}:00 <span class="muted">(${x.n})</span></button>`).join("");
    $("#archInfo").textContent=h.length?T("Scegli un'ora"):"";
  });
}
$("#ore").onclick=e=>{const b=e.target.closest("[data-h]"); if(b)apriOra(b.dataset.h);};
$("#eventi").onclick=e=>{const b=e.target.closest("[data-e]"); if(b)apriEvento(b.dataset.e);};
function evidenzia(){
  [...$("#ore").children].forEach(b=>b.classList.toggle("on",!ev&&b.dataset.h===hour));
  [...$("#eventi").children].forEach(b=>b.classList.toggle("on",b.dataset.e===ev));
}
function apriEvento(e){
  ev=e; hour=""; stop(); evidenzia();
  api(`/api/evento?giorno=${day}&ora=${e}`).then(f=>{
    files=f; $("#player").style.display=f.length?"":"none";
    $("#pos").max=Math.max(0,f.length-1); $("#pos").value=0; mostra(0);
    $("#archInfo").textContent=T("Movimento delle {0}: {1} foto",`${e.slice(0,2)}:${e.slice(2,4)}:${e.slice(4,6)}`,f.length);
  });
}
function apriOra(h){
  hour=h; ev=""; stop(); evidenzia();
  api(`/api/foto?giorno=${day}&ora=${h}`).then(f=>{
    files=f; $("#player").style.display=f.length?"":"none";
    $("#pos").max=Math.max(0,f.length-1); $("#pos").value=0; mostra(0);
    $("#archInfo").textContent=T("{0} foto",f.length);
  });
}
function mostra(k){
  if(!files.length)return; k=Math.max(0,Math.min(files.length-1,k)); $("#pos").value=k;
  const f=files[k];
  if(ev){ $("#arch").src=q(`/sd/${day}/EV/${ev}/${f}.jpg`); $("#archT").textContent=`${fmtDay(day)} ${ev.slice(0,2)}:${ev.slice(2,4)}:${ev.slice(4,6)} · ${k+1}/${files.length}`; return; }
  $("#arch").src=q(`/sd/${day}/${hour}/${f}.jpg`);
  $("#archT").textContent=`${fmtDay(day)} ${f.slice(0,2)}:${f.slice(2,4)}:${f.slice(4,6)}`;
}
$("#pos").oninput=()=>mostra(+$("#pos").value);
$("#bPrev").onclick=()=>{stop();mostra(+$("#pos").value-1);};
$("#bNext").onclick=()=>{stop();mostra(+$("#pos").value+1);};
function stop(){clearTimeout(playTimer);playTimer=0;$("#bPlay").textContent=T("Riproduci");$("#bPlay").classList.remove("on");}
function passo(){ const k=+$("#pos").value+1; if(k>=files.length){stop();return;}
  const i=$("#arch"); i.onload=()=>{ if(playTimer)playTimer=setTimeout(passo,+$("#vel").value); }; mostra(k); }
$("#bPlay").onclick=()=>{ if(playTimer){stop();return;} if(+$("#pos").value>=files.length-1)mostra(0);
  $("#bPlay").textContent=T("Pausa"); $("#bPlay").classList.add("on"); playTimer=setTimeout(passo,10); };

$("#cLang").onchange=()=>{ LANG=$("#cLang").value; localStorage.setItem("lang",LANG); traduci(); setLive(live); stop(); stato(); if(day)ore(day); giorni();
  if($("#setDlg").open)setGo(setG); };
$("#nNome").oninput=()=>{nMod=true};
$("#nBtn").onclick=()=>fetch(q("/api/nome","&v="+encodeURIComponent($("#nNome").value.trim()))).then(async r=>{
  nMsg=!r.ok; if(!r.ok){ $("#nInfo").textContent=T("Errore: {0}",T(await r.text())); return; }
  const s=await r.json(); nMod=false; $("#nNome").value=s.nome; $("#nInfo").textContent=s.nome?T("Si apre anche con http://{0}.local",s.nome):T("Nessun nome a scelta"); }).catch(()=>{});
$("#nEti").onclick=()=>window.open(q("/etichetta","&lang="+LANG),"_blank");
traduci(); snap(); stato(); giorni();
setInterval(stato,10000); setInterval(giorni,60000);
</script></body></html>)HTML";

static const char PAGINA_WIFI[] = R"HTML(<!DOCTYPE html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>WiFi della telecamera</title>
<style>*{box-sizing:border-box}body{margin:0;background:#121418;color:#eceef2;font:16px/1.4 system-ui,sans-serif}main{max-width:420px;margin:0 auto;padding:16px}
input,button,select{font:inherit;width:100%;padding:11px;margin:6px 0;border-radius:10px;border:1px solid #2b2f37;background:#1c1f25;color:inherit}
button{background:#f0b04f;color:#1b1d21;font-weight:600;border:0}.n{display:block;width:100%;text-align:left;background:#1c1f25;color:inherit;border:1px solid #2b2f37;font-weight:400}
p{color:#9097a3;font-size:14px}.box{border:1px solid #2b2f37;border-radius:10px;background:#1c1f25;padding:12px 14px;margin:12px 0}.ip{display:block;font-size:22px;font-weight:700;color:#f0b04f;word-break:break-all;margin:8px 0;-webkit-user-select:all;user-select:all}.err{border-color:#d9534f}</style></head><body><main>
<h2>WiFi della telecamera <span style="font-weight:400;color:#9097a3">· Camera WiFi</span></h2>
<p>Scegli il WiFi di casa. Alla fine qui compare il suo indirizzo.<br>
<i>Choose the home WiFi. Its address will appear here at the end.</i></p>
<div id="esito"></div>
<div id="scelta">
<button type="button" id="scan">Cerca reti · Scan networks</button><div id="nets"></div>
<form id="fw" method="post" action="/api/wifi">
<input name="ssid" id="ssid" placeholder="Nome della rete · Network name" required>
<input name="pass" type="password" placeholder="Password">
<input name="nome" id="nome" maxlength="30" placeholder="Nome, facoltativo · Name, optional (giardino)">
<p>Con un nome, per esempio <i>giardino</i>, la apri anche con http://giardino.local · With a name, such as <i>garden</i>, you can also open it at http://garden.local</p>
<button type="submit">Collega · Connect</button></form></div>
<p><a href="/etichetta" style="color:#f0b04f">Etichetta da stampare · Label to print</a></p>
<script>
const K=new URLSearchParams(location.search).get("k")||localStorage.getItem("camk")||"";
const $=i=>document.getElementById(i),Q=K?"?k="+encodeURIComponent(K):"",es=c=>String(c).replace(/[&<>"]/g,x=>"&#"+x.charCodeAt(0)+";");
let fisso="",giro=0,persi=0;
fetch("/enh.json").then(r=>r.json()).then(s=>{fisso=s.indirizzo||""}).catch(()=>{});
const box=(h,e)=>{$("esito").innerHTML='<div class="box'+(e?' err':'')+'">'+h+'</div>'};
const copia=(b,t)=>{const x=document.createElement("textarea");x.value=t;x.readOnly=true;x.style.cssText="position:fixed;top:0;opacity:0";
document.body.append(x);x.select();x.setSelectionRange(0,99);let ok=false;try{ok=document.execCommand("copy")}catch(e){}x.remove();
b.textContent=ok?"Copiato · Copied":"Tieni premuto sull'indirizzo · Press and hold the address"};
function fatto(e){$("scelta").style.display="none";const u="http://"+e.ip;
box(`<b>Collegata a ${es(e.ssid)} · Connected</b><p>Segnati questo indirizzo: è quello della telecamera.<br><i>Write this address down: it is your camera's.</i></p>
<span class="ip">${u}</span><button type="button" id="cp">Copia · Copy</button>
<p>Torna sul WiFi di casa e aprilo nel browser. Vale anche http://${es(fisso)}, ma non tutti i browser lo aprono.<br>
<i>Go back to your home WiFi and open it in the browser. http://${es(fisso)} works too, but not in every browser.</i></p>`);
$("cp").onclick=ev=>copia(ev.target,u)}
function errore(e){$("scelta").style.display="";const m={password:["Password sbagliata.","Wrong password."],assente:["Rete non trovata: troppo lontana, o solo a 5 GHz.","Network not found: too far, or 5 GHz only."]}[e.errore]||["Collegamento non riuscito.","Could not connect."];
box(`<b>${m[0]} · ${m[1]}</b><p>Non è cambiato niente: riprova.<br><i>Nothing has changed: try again.</i></p>
<button type="button" class="n" id="forza">Salva lo stesso (per un'altra casa) · Save anyway (for another home)</button>`,1);
$("forza").onclick=()=>{if($("ssid").value)invia(true)}}
function segui(){const g=++giro;persi=0;$("scelta").style.display="none";
box("<b>Mi collego… · Connecting…</b><p>Può volerci mezzo minuto: resta su questa pagina.<br><i>It can take half a minute: stay on this page.</i></p>");
const t=()=>{if(g!=giro)return;const c=new AbortController(),x=setTimeout(()=>c.abort(),3000);
fetch("/api/wifi/esito"+Q,{signal:c.signal,cache:"no-store"}).then(r=>r.ok?r.json():Promise.reject()).then(e=>{persi=0;if(g!=giro)return;
if(e.stato=="ok")fatto(e);else if(e.stato=="errore")errore(e);else setTimeout(t,1000)})
.catch(()=>{if(++persi==8)box(`<b>Non sento più la telecamera · Lost contact with the camera</b><p>Il telefono è passato a un'altra rete. Torna sulla rete della telecamera e riapri questa pagina: trovi l'indirizzo. Oppure, dal WiFi di casa, prova http://${es(fisso)}<br>
<i>Your phone has moved to another network. Go back to the camera's network and reopen this page to see the address. Or, from your home WiFi, try http://${es(fisso)}</i></p>`);setTimeout(t,1500)}).finally(()=>clearTimeout(x))};
setTimeout(t,1200)}
function invia(forza){const b=new URLSearchParams(new FormData($("fw")));if(forza)b.set("forza","1");
fetch("/api/wifi"+Q,{method:"POST",body:b}).then(async r=>{if(!r.ok&&r.status!=409)throw Error(await r.text());
if(forza){$("scelta").style.display="none";box(`<b>Salvato · Saved</b><p>Quando sarà vicino a quella rete si collegherà da sola: http://${es(fisso)}<br><i>It will connect by itself when that network is in range: http://${es(fisso)}</i></p>`)}else segui()})
.catch(e=>box("<b>"+es(e.message)+"</b>",1))}
$("fw").onsubmit=e=>{e.preventDefault();invia(false)};
fetch("/api/wifi/esito"+Q,{cache:"no-store"}).then(r=>r.ok?r.json():{}).then(e=>{if(e.stato=="corso")segui();else if(e.stato=="ok"&&location.hostname!=e.ip&&!location.hostname.endsWith(".local"))fatto(e)}).catch(()=>{});
fetch("/api/stato"+(K?"?k="+encodeURIComponent(K):"")).then(r=>r.ok?r.json():{}).then(s=>{document.getElementById("nome").value=s.nome||""}).catch(()=>{});
document.getElementById("scan").onclick=()=>{const b=document.getElementById("scan");b.textContent="Ricerca… · Searching…";
fetch("/api/reti"+(K?"?k="+encodeURIComponent(K):"")).then(r=>r.json()).then(n=>{b.textContent="Cerca reti · Scan networks";
const seen=new Set();document.getElementById("nets").innerHTML=n.sort((a,b)=>b.rssi-a.rssi).filter(x=>!seen.has(x.ssid)&&seen.add(x.ssid))
.map(x=>`<button type=button class=n onclick="document.getElementById('ssid').value=this.dataset.s" data-s="${x.ssid.replace(/"/g,'&quot;')}">${x.ssid.replace(/</g,'&lt;')} (${x.rssi} dBm)</button>`).join("")||"<p>Nessuna rete trovata · No networks found</p>";})
.catch(()=>b.textContent="Cerca reti · Scan networks");};
</script></main></body></html>)HTML";
