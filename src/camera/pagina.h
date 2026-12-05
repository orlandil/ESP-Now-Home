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
input[type=range]{width:100%;padding:0}label{display:flex;flex-direction:column;gap:4px;font-size:14px;color:var(--muted)}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:10px}
.badge.mov{left:auto;right:8px;background:#d9534f;display:none}
.zona{position:relative;margin-top:10px;background:#000;border-radius:10px;overflow:hidden;aspect-ratio:4/3;user-select:none;touch-action:none}
.zona img{width:100%;height:100%;object-fit:contain;display:block}
.zgrid{position:absolute;inset:0;display:grid;grid-template-columns:repeat(8,1fr);grid-template-rows:repeat(6,1fr)}
.zgrid div{border:1px solid rgba(255,255,255,.15);cursor:pointer}.zgrid div.on{background:rgba(240,176,79,.35);border-color:rgba(240,176,79,.6)}
.meter{height:10px;border-radius:5px;background:var(--bg);overflow:hidden;position:relative;margin-top:6px}
.meter i{position:absolute;left:0;top:0;bottom:0;background:var(--accent)}.meter b{position:absolute;top:0;bottom:0;width:2px;background:#d9534f}
</style></head><body><main>
<h1>Telecamera</h1>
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

<h2>Impostazioni</h2>
<div class="card"><div class="grid">
  <label>Lingua<select id="cLang"><option value="it">Italiano</option><option value="en">English</option></select></label>
  <label>Una foto ogni<select id="cInt"><option value="0">mai (solo diretta)</option><option value="5">5 s</option><option value="10">10 s</option><option value="30">30 s</option><option value="60">1 min</option><option value="300">5 min</option><option value="600">10 min</option></select></label>
  <label>Tieni le foto per<select id="cGio"><option value="0">finché c'è spazio</option><option value="3">3 giorni</option><option value="7">7 giorni</option><option value="14">14 giorni</option><option value="30">30 giorni</option><option value="90">90 giorni</option></select></label>
  <label>Risoluzione<select id="cRis"><option value="10">640×480</option><option value="11">800×600</option><option value="12">1024×768</option><option value="13">1280×720</option><option value="14">1280×1024</option><option value="15">1600×1200</option></select></label>
  <label>Qualità<select id="cQua"><option value="8">alta (foto più pesanti)</option><option value="12">media</option><option value="20">bassa (più leggere)</option></select></label>
  <label>Orientamento<select id="cCap"><option value="0">normale</option><option value="1">capovolta (180°)</option></select></label>
</div><p class="muted">Le modifiche valgono subito. <a href="/wifi" style="color:var(--accent)">Cambia WiFi</a></p><p class="muted" id="apInfo"></p></div>

<h2>Movimento</h2>
<div class="card">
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
</div>
</main>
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
"media":"medium","bassa (più leggere)":"low (smaller)","Orientamento":"Orientation","normale":"normal","capovolta (180°)":"upside down (180°)",
"Le modifiche valgono subito.":"Changes apply at once.","Rete di configurazione (se manca il WiFi): «{0}», password {1}":"Configuration network (when the WiFi is missing): “{0}”, password {1}","Cambia WiFi":"Change WiFi","Movimento":"Motion","Rileva il movimento":"Detect motion",
"no":"no","sì (confronto tra le foto)":"yes (comparing photos)","Sensibilità":"Sensitivity","1 (poca)":"1 (low)","10 (tanta)":"10 (high)",
"Raffica fino a":"Burst until","10 s dopo l'ultimo movimento":"10 s after the last motion","30 s dopo l'ultimo movimento":"30 s after the last motion",
"1 min dopo l'ultimo movimento":"1 min after the last motion","2 min dopo l'ultimo movimento":"2 min after the last motion",
"Foto nella raffica":"Photos in the burst","2 al secondo":"2 per second","1 al secondo":"1 per second",
"Zona controllata: tocca i riquadri per escluderli o includerli (per esempio una finestra con gli alberi o una tenda).":
"Watched area: tap the squares to leave them out or put them back (for example a window with trees or a curtain).","Tutta":"All",
"Diretta non disponibile (forse la sta già guardando qualcun altro)":"Live view not available (maybe someone else is already watching)",
"ora non ancora sincronizzata":"time not synchronised yet","microSD assente":"no microSD",
"nessuna scheda (o non risponde)":"no card (or not answering)","non formattata FAT32":"not formatted as FAT32",
"non scrive (rovinata o protetta)":"cannot write (damaged or protected)","errori di scrittura":"write errors",
"non montata":"not mounted","non ancora controllata":"not checked yet","CAMERA NON AVVIATA · ":"CAMERA NOT STARTED · ",
"PSRAM assente: massimo 640×480 · ":"no PSRAM: 640×480 at most · ","{0} foto salvate dall'avvio":"{0} photos saved since start-up",
"Chiave mancante o errata: apri la pagina con ?k=<chiave>":"Key missing or wrong: open the page with ?k=<key>",
"Telecamera non raggiungibile":"Camera unreachable","Rilevamento spento":"Detection off",
"Cambiamento adesso: {0}% della zona · scatta sopra {1}%":"Change now: {0}% of the area · triggers above {1}%",
" · MOVIMENTO IN CORSO":" · MOTION NOW","{0} movimenti dall'avvio":"{0} motion events since start-up","nessuna foto salvata":"no photos saved",
"Scegli un'ora":"Choose an hour","Movimento delle {0}: {1} foto":"Motion at {0}: {1} photos","{0} foto":"{0} photos"};
function T(s,...a){const r=LANG==="en"&&EN[s]||s;return a.length?r.replace(/\{(\d)\}/g,(_,k)=>a[k]):r;}
const ORIG=new WeakMap();
function traduci(){
  document.documentElement.lang=LANG; document.title=T("Telecamera"); $("#cLang").value=LANG;
  const w=document.createTreeWalker(document.body,NodeFilter.SHOW_TEXT);
  for(let n;(n=w.nextNode());){
    if(n.parentElement.closest("script,style,#stato,#mInfo,#archInfo,#ore,#eventi,#giorno,#archT"))continue;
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
function snap(){ if(live)return; const i=$("#live"); i.onload=i.onerror=()=>{snapTimer=setTimeout(snap,2000)}; i.src=q("/foto.jpg","&t="+Date.now()); }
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
    if(s.apPass)$("#apInfo").textContent=T("Rete di configurazione (se manca il WiFi): «{0}», password {1}",s.apSsid,s.apPass);
    movStato(s.movimento);
    for(const [id,k] of [["#mAtt","attivo"],["#mSens","sens"],["#mDur","durata"],["#mFps","fps"]]){
      const el=$(id); if(document.activeElement===el)continue;
      if(![...el.options].some(o=>o.value==s.mov[k])) el.add(new Option(String(s.mov[k]),s.mov[k]));
      el.value=s.mov[k];
    }
    if(!zonaPend){ zona=BigInt("0x"+s.mov.zona); disegnaZona(); }
    for(const [id,k] of [["#cInt","intervallo"],["#cGio","giorni"],["#cRis","risoluzione"],["#cQua","qualita"],["#cCap","capovolta"]]){
      const el=$(id); if(document.activeElement===el)continue;
      if(![...el.options].some(o=>o.value==s.cfg[k])) el.add(new Option(String(s.cfg[k]),s.cfg[k]));
      el.value=s.cfg[k];
    }
  }).catch(e=>{ $("#stato").textContent=T(e.message=="401"?"Chiave mancante o errata: apri la pagina con ?k=<chiave>":"Telecamera non raggiungibile"); });
}
for(const [id,k] of [["#cInt","intervallo"],["#cGio","giorni"],["#cRis","risoluzione"],["#cQua","qualita"],["#cCap","capovolta"]])
  $(id).onchange=()=>api(`/api/config?${k}=${$(id).value}`).then(stato);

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
setInterval(()=>{ if(document.hidden||$("#mAtt").value!=="1")return; api("/api/movimento").then(movStato).catch(()=>{}); },1000);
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
function zFoto(){ const i=$("#zImg"); i.onload=i.onerror=()=>setTimeout(zFoto,30000); i.src=q("/foto.jpg","&t="+Date.now()); }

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

$("#cLang").onchange=()=>{ LANG=$("#cLang").value; localStorage.setItem("lang",LANG); traduci(); setLive(live); stop(); stato(); if(day)ore(day); giorni(); };
traduci(); snap(); stato(); giorni(); zFoto();
setInterval(stato,10000); setInterval(giorni,60000);
</script></body></html>)HTML";

static const char PAGINA_WIFI[] = R"HTML(<!DOCTYPE html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>WiFi della telecamera</title>
<style>body{margin:0;background:#121418;color:#eceef2;font:16px/1.4 system-ui,sans-serif}main{max-width:420px;margin:0 auto;padding:16px}
input,button,select{font:inherit;width:100%;padding:11px;margin:6px 0;border-radius:10px;border:1px solid #2b2f37;background:#1c1f25;color:inherit}
button{background:#f0b04f;color:#1b1d21;font-weight:600;border:0}.n{display:block;width:100%;text-align:left;background:#1c1f25;color:inherit;border:1px solid #2b2f37;font-weight:400}
p{color:#9097a3;font-size:14px}</style></head><body><main>
<h2>WiFi della telecamera <span style="font-weight:400;color:#9097a3">· Camera WiFi</span></h2>
<p>Scegli il WiFi di casa. La telecamera si riavvia e si collega; poi la trovi su http://esp-now-home-cam.local<br>
<i>Choose the home WiFi. The camera restarts and connects; then you find it at http://esp-now-home-cam.local</i></p>
<button type="button" id="scan">Cerca reti · Scan networks</button><div id="nets"></div>
<form method="post" action="/api/wifi">
<input name="ssid" id="ssid" placeholder="Nome della rete · Network name" required>
<input name="pass" type="password" placeholder="Password">
<button type="submit">Collega · Connect</button></form>
<script>
const K=new URLSearchParams(location.search).get("k")||localStorage.getItem("camk")||"";
document.getElementById("scan").onclick=()=>{const b=document.getElementById("scan");b.textContent="Ricerca… · Searching…";
fetch("/api/reti"+(K?"?k="+encodeURIComponent(K):"")).then(r=>r.json()).then(n=>{b.textContent="Cerca reti · Scan networks";
const seen=new Set();document.getElementById("nets").innerHTML=n.sort((a,b)=>b.rssi-a.rssi).filter(x=>!seen.has(x.ssid)&&seen.add(x.ssid))
.map(x=>`<button type=button class=n onclick="document.getElementById('ssid').value=this.dataset.s" data-s="${x.ssid.replace(/"/g,'&quot;')}">${x.ssid.replace(/</g,'&lt;')} (${x.rssi} dBm)</button>`).join("")||"<p>Nessuna rete trovata · No networks found</p>";})
.catch(()=>b.textContent="Cerca reti · Scan networks");};
</script></main></body></html>)HTML";
