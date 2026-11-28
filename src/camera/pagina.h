// Telecamera — pagine incorporate nel firmware (per la prova dal browser; la pagina vera sarà quella dell'ESP rete).
// La chiave d'accesso, se c'è, si passa nell'indirizzo: http://esp-now-home-cam.local/?k=...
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
  <label>Una foto ogni<select id="cInt"><option value="0">mai (solo diretta)</option><option value="5">5 s</option><option value="10">10 s</option><option value="30">30 s</option><option value="60">1 min</option><option value="300">5 min</option><option value="600">10 min</option></select></label>
  <label>Tieni le foto per<select id="cGio"><option value="0">finché c'è spazio</option><option value="3">3 giorni</option><option value="7">7 giorni</option><option value="14">14 giorni</option><option value="30">30 giorni</option><option value="90">90 giorni</option></select></label>
  <label>Risoluzione<select id="cRis"><option value="10">640×480</option><option value="11">800×600</option><option value="12">1024×768</option><option value="13">1280×720</option><option value="14">1280×1024</option><option value="15">1600×1200</option></select></label>
  <label>Qualità<select id="cQua"><option value="8">alta (foto più pesanti)</option><option value="12">media</option><option value="20">bassa (più leggere)</option></select></label>
  <label>Orientamento<select id="cCap"><option value="0">normale</option><option value="1">capovolta (180°)</option></select></label>
</div><p class="muted">Le modifiche valgono subito. <a href="/wifi" style="color:var(--accent)">Cambia WiFi</a></p></div>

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
const K=new URLSearchParams(location.search).get("k")||localStorage.getItem("camk")||"";
if(K)localStorage.setItem("camk",K);
const q=(p,extra="")=>p+(p.includes("?")?"&":"?")+(K?"k="+encodeURIComponent(K):"")+extra;
const api=p=>fetch(q(p)).then(r=>{if(!r.ok)throw new Error(r.status);return r.json()});
let live=false,snapTimer=0,flash=false,files=[],day="",hour="",ev="",playTimer=0,zona=0n,zonaPend=0;

// ---- vista ----
function snap(){ if(live)return; const i=$("#live"); i.onload=i.onerror=()=>{snapTimer=setTimeout(snap,2000)}; i.src=q("/foto.jpg","&t="+Date.now()); }
function setLive(on){
  live=on; clearTimeout(snapTimer);
  $("#bLive").classList.toggle("on",on); $("#bLive").textContent=on?"Ferma diretta":"Diretta";
  $("#badge").textContent=on?"● Diretta":"Foto";
  const i=$("#live");
  if(on){ i.onload=null; i.onerror=()=>{setLive(false); $("#stato").textContent="Diretta non disponibile (forse la sta già guardando qualcun altro)";}; i.src=q("http://"+location.hostname+":81/stream"); }
  else { i.src=""; snap(); }
}
$("#bLive").onclick=()=>setLive(!live);
$("#bFlash").onclick=()=>{flash=!flash; $("#bFlash").classList.toggle("on",flash); fetch(q("/api/flash?on="+(flash?1:0)));};
document.addEventListener("visibilitychange",()=>{ if(document.hidden&&live)setLive(false); });

// ---- stato e impostazioni ----
function stato(){
  api("/api/stato").then(s=>{
    const ora=s.oraOk?new Date(s.ora*1000).toLocaleString("it-IT"):"ora non ancora sincronizzata";
    const sd=s.sd.ok?`microSD ${s.sd.usata} / ${s.sd.totale} MB`:"microSD assente";
    $("#bFlash").style.display=s.flash===false?"none":"";
    const cam=!s.camera.ok?"CAMERA NON AVVIATA · ":s.camera.psram?"":"PSRAM assente: massimo 640×480 · ";
    $("#stato").textContent=`${cam}${ora} · ${sd} · ${s.salvate} foto salvate dall'avvio${s.rssi!=null?` · WiFi ${s.rssi} dBm`:""}`;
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
  }).catch(e=>{ $("#stato").textContent=e.message=="401"?"Chiave mancante o errata: apri la pagina con ?k=<chiave>":"Telecamera non raggiungibile"; });
}
for(const [id,k] of [["#cInt","intervallo"],["#cGio","giorni"],["#cRis","risoluzione"],["#cQua","qualita"],["#cCap","capovolta"]])
  $(id).onchange=()=>api(`/api/config?${k}=${$(id).value}`).then(stato);

// ---- movimento ----
function movStato(m){
  $("#movBadge").style.display=m.inCorso?"block":"none";
  $("#mInfo").textContent=!m.attivo?"Rilevamento spento":
    `Cambiamento adesso: ${m.livello.toFixed(1)}% della zona · scatta sopra ${m.soglia.toFixed(1)}%${m.inCorso?" · MOVIMENTO IN CORSO":""} · ${m.eventi} movimenti dall'avvio`;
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
    sel.innerHTML=g.length?g.map(x=>`<option value="${x}">${fmtDay(x)}</option>`).join(""):"<option value=''>nessuna foto salvata</option>";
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
    $("#archInfo").textContent=h.length?"Scegli un'ora":"";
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
    $("#archInfo").textContent=`Movimento delle ${e.slice(0,2)}:${e.slice(2,4)}:${e.slice(4,6)}: ${f.length} foto`;
  });
}
function apriOra(h){
  hour=h; ev=""; stop(); evidenzia();
  api(`/api/foto?giorno=${day}&ora=${h}`).then(f=>{
    files=f; $("#player").style.display=f.length?"":"none";
    $("#pos").max=Math.max(0,f.length-1); $("#pos").value=0; mostra(0);
    $("#archInfo").textContent=`${f.length} foto`;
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
function stop(){clearTimeout(playTimer);playTimer=0;$("#bPlay").textContent="Riproduci";$("#bPlay").classList.remove("on");}
function passo(){ const k=+$("#pos").value+1; if(k>=files.length){stop();return;}
  const i=$("#arch"); i.onload=()=>{ if(playTimer)playTimer=setTimeout(passo,+$("#vel").value); }; mostra(k); }
$("#bPlay").onclick=()=>{ if(playTimer){stop();return;} if(+$("#pos").value>=files.length-1)mostra(0);
  $("#bPlay").textContent="Pausa"; $("#bPlay").classList.add("on"); playTimer=setTimeout(passo,10); };

snap(); stato(); giorni(); zFoto();
setInterval(stato,10000); setInterval(giorni,60000);
</script></body></html>)HTML";

static const char PAGINA_WIFI[] = R"HTML(<!DOCTYPE html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>WiFi della telecamera</title>
<style>body{margin:0;background:#121418;color:#eceef2;font:16px/1.4 system-ui,sans-serif}main{max-width:420px;margin:0 auto;padding:16px}
input,button,select{font:inherit;width:100%;padding:11px;margin:6px 0;border-radius:10px;border:1px solid #2b2f37;background:#1c1f25;color:inherit}
button{background:#f0b04f;color:#1b1d21;font-weight:600;border:0}.n{display:block;width:100%;text-align:left;background:#1c1f25;color:inherit;border:1px solid #2b2f37;font-weight:400}
p{color:#9097a3;font-size:14px}</style></head><body><main>
<h2>WiFi della telecamera</h2>
<p>Scegli il WiFi di casa. La telecamera si riavvia e si collega; poi la trovi su http://esp-now-home-cam.local</p>
<button type="button" id="scan">Cerca reti</button><div id="nets"></div>
<form method="post" action="/api/wifi">
<input name="ssid" id="ssid" placeholder="Nome della rete" required>
<input name="pass" type="password" placeholder="Password">
<button type="submit">Collega</button></form>
<script>
const K=new URLSearchParams(location.search).get("k")||localStorage.getItem("camk")||"";
document.getElementById("scan").onclick=()=>{const b=document.getElementById("scan");b.textContent="Ricerca…";
fetch("/api/reti"+(K?"?k="+encodeURIComponent(K):"")).then(r=>r.json()).then(n=>{b.textContent="Cerca reti";
const seen=new Set();document.getElementById("nets").innerHTML=n.sort((a,b)=>b.rssi-a.rssi).filter(x=>!seen.has(x.ssid)&&seen.add(x.ssid))
.map(x=>`<button type=button class=n onclick="document.getElementById('ssid').value=this.dataset.s" data-s="${x.ssid.replace(/"/g,'&quot;')}">${x.ssid.replace(/</g,'&lt;')} (${x.rssi} dBm)</button>`).join("")||"<p>Nessuna rete trovata</p>";})
.catch(()=>b.textContent="Cerca reti");};
</script></main></body></html>)HTML";
