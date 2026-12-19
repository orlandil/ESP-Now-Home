// Pagina /etichetta: da stampare e attaccare al dispositivo (telecamera, citofono, stampante 3D). Due QR fatti qui nel browser, senza
// librerie né internet: il primo collega il telefono alla rete di configurazione, il secondo apre il dispositivo.
// I dati da /api/stato: indirizzo, apSsid, apPass (assente = rete di configurazione aperta, come sulla stampante).
// qr(testo): codice QR in modo byte, correzione M, versioni 1-4 (fino a 62 caratteri), ISO/IEC 18004.
#pragma once

static const char PAGINA_ETICHETTA[] = R"HTML(<!DOCTYPE html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP-NOW Home</title>
<style>body{margin:0;padding:16px;background:#fff;color:#14272A;font:14px/1.35 system-ui,sans-serif}
.e{width:90mm;box-sizing:border-box;border:1px dashed #889;border-radius:3mm;padding:4mm;display:flex;gap:5mm;break-inside:avoid}
.e>div{flex:1;min-width:0;font-size:8.5pt;overflow-wrap:anywhere}.e b{display:block;font-size:9.5pt}.e svg{width:100%;display:block;margin:1.5mm 0}
.m{font-family:ui-monospace,monospace;font-size:8.5pt}h1{font-size:18px}button{font:inherit;padding:9px 16px;margin:14px 0}p{max-width:560px}
@media print{.no{display:none}body{padding:0}}@page{margin:10mm}</style></head><body>
<h1 class="no" id="t"></h1><p class="no" id="p"></p>
<div class="e" id="e" hidden><div><b id="a"></b><span id="a2"></span><div id="q1"></div><div class="m" id="w"></div></div>
<div><b id="c"></b><span id="c2"></span><div id="q2"></div><div class="m" id="u"></div></div></div>
<button class="no" id="b" hidden></button>
<script>
const Q=new URLSearchParams(location.search),K=Q.get("k")||localStorage.getItem("camk")||"",
EN=(Q.get("lang")||localStorage.getItem("lang")||(navigator.language.startsWith("it")?"it":"en"))==="en",I=(a,b)=>EN?b:a,$=i=>document.getElementById(i);
function qr(t){
 const d=[...new TextEncoder().encode(t)],V=[[16,10,1],[28,16,1],[44,26,1],[32,18,2]],v=V.findIndex(x=>d.length<=x[0]*x[2]-2)+1;
 if(!v)throw Error("QR");
 const [nd,ne,nb]=V[v-1],tot=nd*nb,n=17+4*v;
 let bit="0100"+d.length.toString(2).padStart(8,"0")+d.map(x=>x.toString(2).padStart(8,"0")).join("")+"0000";
 bit=bit.slice(0,tot*8);while(bit.length%8)bit+="0";
 const cw=bit.match(/.{8}/g).map(x=>parseInt(x,2));for(let i=0;cw.length<tot;i++)cw.push(i%2?17:236);
 // correzione d'errore: Reed-Solomon su GF(256), polinomio 0x11D
 const mul=(a,b)=>{let r=0;for(;b;b>>=1){if(b&1)r^=a;a=a<<1^(a&128?285:0)}return r};
 let g=[1],x=1;for(let i=0;i<ne;i++){const h=[...g,0];g.forEach((c,j)=>h[j+1]^=mul(c,x));g=h;x=mul(x,2)}
 const bl=[],ec=[];for(let b=0;b<nb;b++){const p=cw.slice(b*nd,b*nd+nd),r=[...p,...Array(ne).fill(0)];
  for(let i=0;i<nd;i++){const f=r[i];if(f)g.forEach((c,j)=>r[i+j]^=mul(c,f))}bl.push(p);ec.push(r.slice(nd))}
 const out=[];for(let i=0;i<nd;i++)bl.forEach(p=>out.push(p[i]));for(let i=0;i<ne;i++)ec.forEach(p=>out.push(p[i]));
 const m=Array.from({length:n},()=>Array(n).fill(null)),put=(r,c,s)=>{if(r>=0&&c>=0&&r<n&&c<n)m[r][c]=s};
 for(const [r,c] of [[0,0],[0,n-7],[n-7,0]])for(let i=-1;i<8;i++)for(let j=-1;j<8;j++){const k=Math.max(Math.abs(i-3),Math.abs(j-3));put(r+i,c+j,k!=2&&k<4?1:0)}
 if(v>1)for(let i=-2;i<3;i++)for(let j=-2;j<3;j++)m[n-7+i][n-7+j]=Math.max(Math.abs(i),Math.abs(j))!=1?1:0;
 for(let i=8;i<n-8;i++)m[6][i]=m[i][6]=i%2?0:1;
 const fmt=mk=>{let f=mk,r=f<<10;for(let i=14;i>9;i--)if(r>>i&1)r^=1335<<i-10;f=(f<<10|r)^21522;   // livello M = 00
  for(let i=0;i<15;i++){const s=f>>i&1;
   if(i<6)m[i][8]=s;else if(i<8)m[i+1][8]=s;else if(i==8)m[8][7]=s;else m[8][14-i]=s;
   if(i<8)m[8][n-1-i]=s;else m[n-15+i][8]=s}m[n-8][8]=1};
 fmt(0);
 const z=[];let up=1;const all=out.map(x=>x.toString(2).padStart(8,"0")).join("");
 for(let c=n-1;c>0;c-=2){if(c==6)c--;for(let i=0;i<n;i++){const r=up?n-1-i:i;for(const k of [c,c-1])if(m[r][k]===null){z.push([r,k]);m[r][k]=+(all[z.length-1]||0)}}up=!up}
 const M=[(r,c)=>(r+c)%2,r=>r%2,(r,c)=>c%3,(r,c)=>(r+c)%3,(r,c)=>((r>>1)+(c/3|0))%2,(r,c)=>r*c%2+r*c%3,(r,c)=>(r*c%2+r*c%3)%2,(r,c)=>((r+c)%2+r*c%3)%2];
 // penalità della norma: righe di 5 o più uguali, quadrati 2x2, finti mirini, squilibrio tra neri e bianchi
 const pen=()=>{let p=0,s=0;const R=m.map(r=>r.join("")),C=m.map((_,i)=>m.map(r=>r[i]).join(""));
  for(const l of [...R,...C]){for(const g of l.match(/0{5,}|1{5,}/g)||[])p+=g.length-2;for(let i=0;i+11<=n;i++){const w=l.substr(i,11);if(w=="10111010000"||w=="00001011101")p+=40}}
  for(let i=0;i<n;i++)for(let j=0;j<n;j++){s+=m[i][j];if(i&&j&&m[i][j]==m[i-1][j]&&m[i][j]==m[i][j-1]&&m[i][j]==m[i-1][j-1])p+=3}
  return p+10*Math.floor(Math.abs(s*20-n*n*10)/(n*n))};
 const ap=k=>{for(const [r,c] of z)if(!M[k](r,c))m[r][c]^=1};
 let best=0,min=1e9;for(let k=0;k<8;k++){ap(k);fmt(k);const p=pen();if(p<min){min=p;best=k}ap(k)}ap(best);fmt(best);
 let h="";m.forEach((r,i)=>r.forEach((s,j)=>{if(s)h+=`M${j+4} ${i+4}h1v1h-1z`}));
 return `<svg viewBox="0 0 ${n+8} ${n+8}" shape-rendering="crispEdges"><path fill="#fff" d="M0 0h${n+8}v${n+8}H0z"/><path d="${h}"/></svg>`}
document.documentElement.lang=EN?"en":"it";
$("t").textContent=I("Etichetta da stampare","Label to print");
fetch("/api/stato"+(K?"?k="+encodeURIComponent(K):"")).then(r=>{if(!r.ok)throw 0;return r.json()}).then(s=>{
 const u="http://"+s.indirizzo;
 const ap=!s.apPass;
 $("p").textContent=ap?I("Attaccala al dispositivo. La rete di configurazione è aperta solo finché non gli dai il WiFi di casa: dopo, se serve ancora, la sua password è quella del WiFi di casa.",
  "Stick it on the device. The setup network is open only until you give it your home WiFi: after that, if it is needed again, its password is your home WiFi one."):I("Attaccala al dispositivo. Chi la legge può entrare nella sua rete di configurazione: mettila dove non la vede un estraneo.",
  "Stick it on the device. Anyone who reads it can join its setup network: put it where strangers cannot see it.");
 $("a").textContent=I("1. Prima volta","1. First time");$("a2").textContent=I("Collegati a questo WiFi e scegli quello di casa. Se la pagina non si apre: http://192.168.4.1","Join this WiFi and choose your home one. If the page does not open: http://192.168.4.1");
 $("c").textContent=I("2. Poi, dal WiFi di casa","2. Then, from your home WiFi");$("c2").textContent=I("Inquadra per aprire il dispositivo. Va bene anche dal computer.","Scan to open the device. It works from a computer too.");
 $("q1").innerHTML=qr(ap?`WIFI:T:nopass;S:${s.apSsid};;`:`WIFI:T:WPA;S:${s.apSsid};P:${s.apPass};;`);$("w").textContent=s.apSsid+(ap?"":" · "+s.apPass);
 $("q2").innerHTML=qr(u);$("u").textContent=u;
 $("b").textContent=I("Stampa","Print");$("b").onclick=()=>print();$("e").hidden=$("b").hidden=false;
}).catch(()=>{$("p").textContent=I("Aprila dalle impostazioni del dispositivo (chiave mancante).","Open it from the device's settings (missing key).")});
</script></body></html>)HTML";
