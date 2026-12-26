/*
  Noodle Tree - 8 LED noodles + star, web dashboard with live 3D preview
  Board : Seeed XIAO ESP32S3   (Arduino-ESP32 core 3.x)

  Pins (each noodle via its own NPN transistor, e.g. BC337/S8050: pin -> 220R -> base, 10k base->GND;
        a logic-level MOSFET such as SI2302/AO3400 also works: pin -> 100R -> gate, 10k gate->GND)
    D0 D1 D2 D3 : green noodles, 4 inner spirals   (one brightness for all 4)
    D4 D5 D6 D7 : red, white, blue, yellow - 4 outer spirals (each its own brightness)
    D8          : star = WS2812B data in (LED VDD to 5V, GND to GND)
    D9          : slide switch to GND  closed = on, open = off
    D10         : push button to GND   short press = next pattern, long press = on/off

  Open http://noodletree.local (or the IP shown on Serial Monitor, 115200 baud).
  If your WiFi isn't found it starts a hotspot "NoodleTree" (pass 12345678) -> http://192.168.4.1
*/
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>

const char* WIFI_SSID = "YOUR_WIFI";
const char* WIFI_PASS = "YOUR_PASSWORD";

const uint8_t CH_PIN[8] = { D0, D1, D2, D3, D4, D5, D6, D7 };
const uint8_t STAR_PIN = D8, SW_PIN = D9, BTN_PIN = D10;

const int PWM_FREQ = 18000;          // 2048 x 18 kHz fits the S3's 40 MHz LEDC clock
const int PWM_BITS = 11;
const int PWM_FULL = (1 << PWM_BITS);   // 2048 = 100 % on (valid on core 3.x and 4.x)

// ---------- settings (saved in flash) ----------
struct {
  uint8_t on = 1, star = 1;
  uint8_t m = 80;                    // master %
  uint8_t g = 70;                    // green group %
  uint8_t c[4] = { 80, 60, 80, 80 }; // red, white, blue, yellow %
  uint8_t p = 0;                     // pattern
  uint16_t s = 100;                  // speed % (20..300)
  uint8_t sc = 0;                    // star colour preset (see STAR_COL), 6 = rainbow
  uint8_t sb = 70;                   // star brightness %
} S;
const int NSTAR = 7;
const uint8_t STAR_COL[6][3] = { {255,150,60}, {255,120,0}, {255,0,0}, {0,255,30}, {0,60,255}, {170,0,255} };
uint8_t starRGB[3];                  // current star colour (linear) for the app preview
const int NPAT = 10;   // Steady Breathe Spin Twinkle Heartbeat Candle Swap Comet Sparkle Sequence

WebServer server(80);
Preferences prefs;
float out[8];                        // current linear output 0..1 (what the app previews)
float onFade = 0;                    // smooth power on/off
float sparkle[8];
uint32_t saveAt = 0;
extern uint32_t fullUntil;

const char PAGE[] PROGMEM = R"HTMLPAGE(
<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0c0912"><title>Noodle Tree</title>
<style>
:root{--bg:#0c0912;--card:#16121d;--card2:#1d1826;--line:rgba(255,255,255,.07);--txt:#f2eff7;--mut:#8d859b;
--pur:#8b5cf6;--pur2:#6d3fe0;--yel:#f2d24a;--grn:#34d058;--red:#ff4d5e;--wht:#f4f1ea;--blu:#3d8bff;--ylw:#ffc928}
*{box-sizing:border-box;margin:0;padding:0;-webkit-tap-highlight-color:transparent}
body{background:radial-gradient(1200px 600px at 80% -10%,#2a1748 0,transparent 60%),radial-gradient(900px 500px at -10% 110%,#2b2208 0,transparent 55%),var(--bg);
color:var(--txt);font:15px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;min-height:100vh}
.wrap{max-width:1180px;margin:0 auto;padding:18px 16px 40px;display:grid;gap:14px;grid-template-columns:1fr}
@media(min-width:900px){.wrap{grid-template-columns:1.05fr 1fr;align-items:start}.span{grid-column:1/-1}}
.card{background:var(--card);border:1px solid var(--line);border-radius:22px;padding:18px}
.row{display:flex;align-items:center;gap:12px}.sp{flex:1}
.mut{color:var(--mut);font-size:13px}.h{font-size:15px;font-weight:600}
header .hi{color:var(--mut);font-size:13px}header h1{font-size:24px;font-weight:700;letter-spacing:-.3px}
.pill{font-size:12px;padding:4px 10px;border-radius:99px;background:rgba(52,208,88,.12);color:#5fe07c;white-space:nowrap}
.pill.off{background:rgba(255,77,94,.12);color:#ff7d89}
.pwr{width:46px;height:46px;border-radius:50%;border:0;background:var(--card2);color:var(--mut);font-size:20px;display:grid;place-items:center;cursor:pointer;transition:.25s;border:1px solid var(--line)}
.pwr.on{background:linear-gradient(135deg,var(--pur),var(--yel));color:#160d24;box-shadow:0 0 24px rgba(139,92,246,.45)}
.hero{position:relative;overflow:hidden;border:0;background:linear-gradient(120deg,#7c3aed 0%,#a855f7 38%,#e5b84a 85%,#f2d24a 100%);color:#fff}
.hero:after{content:"";position:absolute;right:-60px;top:-60px;width:220px;height:220px;border-radius:50%;background:rgba(255,255,255,.12)}
.hero .big{font-size:46px;font-weight:700;letter-spacing:-1px;line-height:1.1}
.hero .tag{display:inline-block;margin-top:6px;font-size:12px;background:rgba(20,10,40,.28);padding:4px 10px;border-radius:99px}
input[type=range]{-webkit-appearance:none;appearance:none;width:100%;height:30px;background:transparent;cursor:pointer;touch-action:pan-y}
input[type=range]::-webkit-slider-runnable-track{height:8px;border-radius:9px;background:var(--trk,rgba(255,255,255,.12))}
input[type=range]::-moz-range-track{height:8px;border-radius:9px;background:var(--trk,rgba(255,255,255,.12))}
input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:24px;height:24px;margin-top:-8px;border-radius:50%;background:#fff;border:4px solid var(--th,#8b5cf6);box-shadow:0 2px 10px rgba(0,0,0,.4)}
input[type=range]::-moz-range-thumb{width:16px;height:16px;border-radius:50%;background:#fff;border:4px solid var(--th,#8b5cf6)}
.hero input{--trk:rgba(255,255,255,.35);--th:#6d28d9;position:relative;z-index:1;margin-top:10px}
#cv{width:100%;height:440px;display:block;border-radius:16px;background:radial-gradient(70% 60% at 50% 45%,#1d1530 0,#0f0b16 70%);touch-action:none;cursor:grab}
.pv{position:relative;padding:10px}.pv .ov{position:absolute;left:22px;top:20px;right:22px;display:flex;gap:8px;pointer-events:none}
.chip{font-size:12px;padding:5px 11px;border-radius:99px;background:rgba(22,18,29,.75);border:1px solid var(--line);backdrop-filter:blur(6px)}
.list{display:grid;gap:10px;margin-top:12px}
.item{background:var(--card2);border:1px solid var(--line);border-radius:16px;padding:10px 14px 4px}
.ring{width:42px;height:42px;flex:none}.ring circle{fill:none;stroke-width:5}.ring .bg{stroke:rgba(255,255,255,.08)}
.ring .fg{stroke-linecap:round;transform:rotate(-90deg);transform-origin:50% 50%;transition:stroke-dashoffset .2s}
.val{font-weight:700;font-size:16px;min-width:46px;text-align:right}
.pats{display:grid;grid-template-columns:repeat(auto-fill,minmax(104px,1fr));gap:9px;margin-top:12px}
.pat{background:var(--card2);border:1px solid var(--line);border-radius:14px;padding:11px 12px;cursor:pointer;transition:.2s;text-align:left;color:var(--txt);font:inherit}
.pat b{display:block;font-size:14px;font-weight:600}.pat span{font-size:11.5px;color:var(--mut)}
.pat.act{border-color:transparent;background:linear-gradient(var(--card2),var(--card2)) padding-box,linear-gradient(120deg,var(--pur),var(--yel)) border-box;box-shadow:0 0 18px rgba(139,92,246,.25)}
.pat.act b{background:linear-gradient(90deg,#c4a5ff,var(--yel));-webkit-background-clip:text;background-clip:text;color:transparent}
.bars{display:flex;align-items:flex-end;gap:9px;height:150px;margin-top:14px;padding:0 2px;position:relative}
.bar{flex:1;border-radius:7px 7px 4px 4px;background:rgba(139,92,246,.18);position:relative;height:100%}
.bar i{position:absolute;left:0;right:0;bottom:0;border-radius:7px 7px 4px 4px;transition:height .1s linear}
.lbl{display:flex;gap:9px;margin-top:6px}.lbl span{flex:1;text-align:center;font-size:11px;color:var(--mut)}
.tgl{width:44px;height:26px;border-radius:99px;background:rgba(255,255,255,.12);position:relative;cursor:pointer;border:0;flex:none;transition:.2s}
.tgl:after{content:"";position:absolute;left:3px;top:3px;width:20px;height:20px;border-radius:50%;background:#fff;transition:.2s}
.tgl.on{background:linear-gradient(90deg,var(--pur),var(--yel))}.tgl.on:after{left:21px}
.sws{display:flex;gap:10px;margin:12px 2px 2px;flex-wrap:wrap}
.sw{width:34px;height:34px;border-radius:50%;border:2px solid transparent;cursor:pointer;padding:0;box-shadow:inset 0 0 0 2px rgba(0,0,0,.25)}
.sw.act{border-color:#fff;box-shadow:0 0 14px rgba(255,255,255,.35)}
.warn{display:none;margin-top:8px;font-size:12px;color:#ff9aa5}
</style></head><body>
<div class="wrap">
 <header class="row span" style="padding:4px 4px 2px">
  <div><div class="hi">Hello,</div><h1>Noodle Tree</h1></div><div class="sp"></div>
  <span id="st" class="pill">● Live</span>
  <button id="pwr" class="pwr" title="Power">⏻</button>
 </header>

 <div style="display:grid;gap:14px">
  <section class="card hero">
   <div style="position:relative;z-index:1;font-size:14px;opacity:.92">Master brightness</div>
   <div class="big" id="mv" style="position:relative;z-index:1">--%</div>
   <div class="tag" id="mtag" style="position:relative;z-index:1">Pattern · --</div>
   <input id="m" type="range" min="0" max="100" value="80">
  </section>
  <section class="card pv">
   <canvas id="cv"></canvas>
   <div class="ov"><span class="chip" id="pname">--</span><div class="sp"></div><span class="chip">Drag to rotate</span></div>
  </section>
  <section class="card">
   <div class="row"><div class="h">Live output</div><div class="sp"></div><span class="mut" id="watt">-- W</span></div>
   <div class="bars" id="bars"></div><div class="lbl" id="lbl"></div>
   <div class="warn" id="warn">Can't reach the tree. Check WiFi.</div>
  </section>
 </div>

 <div style="display:grid;gap:14px">
  <section class="card">
   <div class="row"><div class="h">Spirals</div><div class="sp"></div><span class="mut">5 controls · 8 noodles</span></div>
   <div class="list" id="chs"></div>
   <div class="row item" style="margin-top:10px;padding:12px 14px">
    <svg class="ring" viewBox="0 0 42 42"><path d="M21 6l4.4 9 9.9 1.4-7.2 7 1.7 9.8L21 28.6l-8.8 4.6 1.7-9.8-7.2-7 9.9-1.4z" fill="#f2d24a"/></svg>
    <div><div class="h">Star light</div><div class="mut" id="stn">WS2812B on top</div></div><div class="sp"></div>
    <div class="val" id="v_sb">--%</div><button id="star" class="tgl on"></button>
   </div>
   <div class="sws" id="sws"></div>
   <input id="sb" type="range" min="0" max="100" style="--th:#f2d24a;--trk:#f2d24a33">
  </section>
  <section class="card">
   <div class="row"><div class="h">Patterns</div><div class="sp"></div><span class="mut" id="spv">Speed 1.0×</span></div>
   <div class="pats" id="pats"></div>
   <input id="s" type="range" min="20" max="300" value="100" style="margin-top:12px;--th:#f2d24a">
  </section>
 </div>
</div>
<script>
const $=id=>document.getElementById(id);
const PATS=[["Steady","All on"],["Breathe","Slow fade"],["Spin","Colours chase"],["Twinkle","Gentle shimmer"],["Heartbeat","Double pulse"],["Candle","Warm flicker"],["Swap","Green ↔ colours"],["Comet","Light circles tree"],["Sparkle","Random pops"],["Sequence","One by one"]];
const GROUPS=[["g","Green","4 inner spirals","#34d058"],["r","Red","Outer spiral","#ff4d5e"],["w","White","Outer spiral","#f4f1ea"],["b","Blue","Outer spiral","#3d8bff"],["y","Yellow","Outer spiral","#ffc928"]];
const CH_COL=["#34d058","#34d058","#34d058","#34d058","#ff4d5e","#f4f1ea","#3d8bff","#ffc928"];
const CH_LBL=["G1","G2","G3","G4","R","W","B","Y"];
let S={on:1,m:80,g:70,r:80,w:60,b:80,y:80,p:0,s:100,star:1,sc:0,sb:70},live=new Array(8).fill(0),ok=true,starRGB=[255,150,60];
const STARS=[["Warm white","#ff9a3c"],["Gold","#ff7800"],["Red","#ff0000"],["Green","#00ff1e"],["Blue","#003cff"],["Purple","#aa00ff"],["Rainbow","conic-gradient(red,yellow,lime,cyan,blue,magenta,red)"]];

/* ---------- controls ---------- */
const CIRC=2*Math.PI*16;
$('chs').innerHTML=GROUPS.map(([k,n,d,c])=>`<div class="item"><div class="row">
<svg class="ring" viewBox="0 0 42 42"><circle class="bg" cx="21" cy="21" r="16"/><circle id="rg_${k}" class="fg" cx="21" cy="21" r="16" stroke="${c}" stroke-dasharray="${CIRC}" stroke-dashoffset="${CIRC}"/></svg>
<div><div class="h">${n}</div><div class="mut">${d}</div></div><div class="sp"></div><div class="val" id="v_${k}">--%</div></div>
<input id="${k}" type="range" min="0" max="100" style="--th:${c};--trk:${c}33"></div>`).join('');
$('pats').innerHTML=PATS.map(([n,d],i)=>`<button class="pat" data-i="${i}"><b>${n}</b><span>${d}</span></button>`).join('');
$('bars').innerHTML=CH_COL.map((c,i)=>`<div class="bar"><i id="br${i}" style="background:linear-gradient(${c},${c}88);box-shadow:0 0 14px ${c}55"></i></div>`).join('');
$('sws').innerHTML=STARS.map(([n,c],i)=>`<button class="sw" data-i="${i}" title="${n}" style="background:${c}"></button>`).join('');
$('lbl').innerHTML=CH_LBL.map(l=>`<span>${l}</span>`).join('');

let tmr={};
function send(q,now){clearTimeout(tmr[q.split('=')[0]]);const go=()=>fetch('/set?'+q).then(r=>r.json()).then(j=>{Object.assign(S,j);paint(true)}).catch(()=>{});
 if(now)go();else tmr[q.split('=')[0]]=setTimeout(go,60);}
function paint(fromServer){
 $('mv').textContent=S.m+'%'; if(!fromServer||document.activeElement!==$('m'))$('m').value=S.m;
 $('mtag').textContent='Pattern · '+PATS[S.p][0]; $('pname').textContent=PATS[S.p][0]+(S.on?'':' · off');
 GROUPS.forEach(([k])=>{$('v_'+k).textContent=S[k]+'%';$('rg_'+k).setAttribute('stroke-dashoffset',(CIRC*(1-S[k]/100)).toFixed(2));
   if(!fromServer||document.activeElement!==$(k))$(k).value=S[k];});
 document.querySelectorAll('.pat').forEach(b=>b.classList.toggle('act',+b.dataset.i===S.p));
 $('s').value=S.s;$('spv').textContent='Speed '+(S.s/100).toFixed(1)+'×';
 $('pwr').classList.toggle('on',!!S.on);$('star').classList.toggle('on',!!S.star);
 document.querySelectorAll('.sw').forEach(b=>b.classList.toggle('act',+b.dataset.i===S.sc));
 $('v_sb').textContent=S.sb+'%';$('stn').textContent='WS2812B · '+STARS[S.sc][0];if(!fromServer||document.activeElement!==$('sb'))$('sb').value=S.sb;
}
$('m').oninput=e=>{S.m=+e.target.value;paint();send('m='+S.m)};
GROUPS.forEach(([k])=>$(k).oninput=e=>{S[k]=+e.target.value;paint();send(k+'='+S[k])});
$('s').oninput=e=>{S.s=+e.target.value;paint();send('s='+S.s)};
$('pats').onclick=e=>{const b=e.target.closest('.pat');if(!b)return;S.p=+b.dataset.i;paint();send('p='+S.p,1)};
$('pwr').onclick=()=>{S.on=S.on?0:1;paint();send('on='+S.on,1)};
$('star').onclick=()=>{S.star=S.star?0:1;paint();send('star='+S.star,1)};
$('sws').onclick=e=>{const b=e.target.closest('.sw');if(!b)return;S.sc=+b.dataset.i;paint();send('sc='+S.sc,1)};
$('sb').oninput=e=>{S.sb=+e.target.value;paint();send('sb='+S.sb)};

function poll(){fetch('/live',{cache:'no-store'}).then(r=>r.text()).then(t=>{
  const a=t.split(','),n=a.slice(0,8).map(Number);if(n.length===8&&n.every(x=>!isNaN(x)))live=n;
  if(a.length>8&&(+a[8]!==S.p||+a[9]!==S.on)){S.p=+a[8];S.on=+a[9];paint(true);}   // button/switch on the tree
  if(a.length>12)starRGB=[+a[10],+a[11],+a[12]];
  setOk(true);}).catch(()=>setOk(false)).finally(()=>setTimeout(poll,110));}
function setOk(v){if(v===ok)return;ok=v;$('st').textContent=v?'● Live':'● Offline';$('st').classList.toggle('off',!v);$('warn').style.display=v?'none':'block';}
fetch('/state').then(r=>r.json()).then(j=>{Object.assign(S,j);paint(true)}).catch(()=>paint());poll();

/* ---------- live 3D preview (geometry = the printed tree) ---------- */
const cv=$('cv'),cx=cv.getContext('2d');let W,H,DPR;
function fit(){DPR=Math.min(2,devicePixelRatio||1);W=cv.clientWidth;H=cv.clientHeight;cv.width=W*DPR;cv.height=H*DPR;}
addEventListener('resize',fit);fit();
const D2R=Math.PI/180;
// channel centre-lines (mm): r = r0 + k*z, angle = ph + w*z, z 0..200
const SP=[];for(let j=0;j<4;j++)SP.push({r0:49.16,k:-.23526,w:-1.7311,ph:-45+90*j,ch:j});
for(let j=0;j<4;j++)SP.push({r0:53.75,k:-.23545,w:1.4671,ph:90*j,ch:4+j});
const NS=90;SP.forEach(s=>{s.p=[];for(let i=0;i<=NS;i++){const z=191*i/NS,r=s.r0+s.k*z,a=(s.ph+s.w*z)*D2R;s.p.push([r*Math.cos(a),r*Math.sin(a),z]);}});
let yaw=0.4,pitch=0.2,drag=null,lastT=performance.now(),idle=0,disp=new Array(8).fill(0),starOn=1;
cv.onpointerdown=e=>{drag={x:e.clientX,y:e.clientY,yaw,pitch};cv.setPointerCapture(e.pointerId);cv.style.cursor='grabbing'};
cv.onpointermove=e=>{if(!drag)return;yaw=drag.yaw+(e.clientX-drag.x)*.01;pitch=Math.max(-.15,Math.min(.75,drag.pitch+(e.clientY-drag.y)*.006));idle=0};
cv.onpointerup=cv.onpointercancel=()=>{drag=null;cv.style.cursor='grab'};
function P(x,y,z){const cy=Math.cos(yaw),sy=Math.sin(yaw),cp=Math.cos(pitch),sp=Math.sin(pitch);
 let X=x*cy-y*sy,Y=x*sy+y*cy,Z=z-128;const d=Y*cp-Z*sp;Z=Y*sp+Z*cp;Y=d;
 const f=520/(520+Y),s=H/330;return[W/2+X*f*s,H*0.50-Z*f*s,Y];}
function ell(z,r,col,lw,back){cx.beginPath();for(let i=0;i<=64;i++){const a=i/64*2*Math.PI,q=P(r*Math.cos(a),r*Math.sin(a),z);
 if(back!==undefined&&((q[2]>0)!==back)){cx.moveTo(...q.slice(0,2));continue}i?cx.lineTo(q[0],q[1]):cx.moveTo(q[0],q[1]);}cx.strokeStyle=col;cx.lineWidth=lw;cx.stroke();}
function hex(c,a){const n=parseInt(c.slice(1),16);return`rgba(${n>>16},${n>>8&255},${n&255},${a})`}
function noodles(back){
 cx.globalCompositeOperation='lighter';
 SP.forEach(s=>{const v=disp[s.ch],col=CH_COL[s.ch];
  const pts=s.p.map(q=>P(...q));
  // body of the printed arm
  cx.globalCompositeOperation='source-over';cx.lineCap='round';cx.lineJoin='round';
  stroke(pts,back,`rgba(225,220,235,${back?.10:.22})`,4.2);
  if(v<.01)return;
  cx.globalCompositeOperation='lighter';const k=back?.45:1;
  stroke(pts,back,hex(col,.10*v*k),16);stroke(pts,back,hex(col,.22*v*k),8);
  stroke(pts,back,hex(col,.95*Math.min(1,v*1.4)*k),2.4);
  if(v>.55)stroke(pts,back,`rgba(255,255,255,${(v-.55)*.9*k})`,1);});
 cx.globalCompositeOperation='source-over';}
function stroke(pts,back,style,lw){cx.beginPath();let pen=false;
 for(let i=0;i<pts.length;i++){const q=pts[i],b=q[2]>0;if(b!==back){pen=false;continue}
  if(!pen){if(i>0&&(pts[i-1][2]>0)===back)cx.moveTo(pts[i-1][0],pts[i-1][1]);else cx.moveTo(q[0],q[1]);pen=true}else cx.lineTo(q[0],q[1]);}
 cx.strokeStyle=style;cx.lineWidth=lw*DPR/DPR;cx.stroke();}
function base(back){
 const c=back?'rgba(210,200,230,.10)':'rgba(230,220,245,.22)';
 ell(-10,55.6,c,3,back);ell(0,53.8,c,1,back);           // tree foot ring
 ell(-6,60,back?'rgba(242,210,74,.10)':'rgba(242,210,74,.28)',1.2,back);ell(-20,60,back?'rgba(242,210,74,.08)':'rgba(242,210,74,.22)',1.2,back);}
function holderSides(){
 for(const sg of[1,-1]){let best=null;for(let i=0;i<360;i+=2){const a=i*D2R,q=P(60*Math.cos(a),60*Math.sin(a),-6);if(!best||(sg*q[0]>sg*best[0])){best=q;best.a=a;}}
  const q2=P(60*Math.cos(best.a),60*Math.sin(best.a),-20);cx.beginPath();cx.moveTo(best[0],best[1]);cx.lineTo(q2[0],q2[1]);cx.strokeStyle='rgba(242,210,74,.25)';cx.lineWidth=1.2;cx.stroke();}}
function topper(){
 // cone silhouette
 const z0=190.7,z1=252.7,r0=14.9,r1=3.6;let L=null,R=null,L1=null,R1=null;
 for(let i=0;i<360;i+=3){const a=i*D2R,q=P(r0*Math.cos(a),r0*Math.sin(a),z0),q1=P(r1*Math.cos(a),r1*Math.sin(a),z1);
  if(!L||q[0]<L[0])L=q;if(!R||q[0]>R[0])R=q;if(!L1||q1[0]<L1[0])L1=q1;if(!R1||q1[0]>R1[0])R1=q1;}
 const g=cx.createLinearGradient(L[0],0,R[0],0);g.addColorStop(0,'#7a5a14');g.addColorStop(.45,'#e7c25a');g.addColorStop(1,'#6e4f10');
 cx.beginPath();cx.moveTo(L[0],L[1]);cx.lineTo(L1[0],L1[1]);cx.lineTo(R1[0],R1[1]);cx.lineTo(R[0],R[1]);
 for(let i=0;i<=40;i++){const a=i/40*2*Math.PI,q=P(r0*Math.cos(a),r0*Math.sin(a),z0);if(q[2]<0||i==0)cx.lineTo(q[0],q[1]);}
 cx.closePath();cx.fillStyle=g;cx.fill();
 // star (faceted, in the XZ plane)
 const zc=259.2,pts=[];for(let k=0;k<10;k++){const a=(90+36*k)*D2R,r=k%2?9:22;pts.push(P(r*Math.cos(a),0,zc+r*Math.sin(a)));}
 const c0=P(0,0,zc);
 const sm=Math.max(...starRGB)/255,sk=sm>0?255/Math.max(...starRGB):0,sc0=starRGB.map(v=>Math.round(v*sk));
 if(starOn&&sm>.01){cx.globalCompositeOperation='lighter';const gl=cx.createRadialGradient(c0[0],c0[1],0,c0[0],c0[1],H*.17);gl.addColorStop(0,`rgba(${sc0},${.65*sm})`);gl.addColorStop(1,`rgba(${sc0},0)`);cx.fillStyle=gl;cx.beginPath();cx.arc(c0[0],c0[1],H*.16,0,7);cx.fill();cx.globalCompositeOperation='source-over';}
 for(let k=0;k<10;k++){const a=pts[k],b=pts[(k+1)%10];cx.beginPath();cx.moveTo(c0[0],c0[1]);cx.lineTo(a[0],a[1]);cx.lineTo(b[0],b[1]);cx.closePath();
  const base=k%2?[200,190,170]:[150,140,120],mix=starOn?Math.min(1,sm*1.3):0;
  cx.fillStyle=`rgb(${base.map((v,i)=>Math.round(v*(1-mix)+(sc0[i]*.75+(k%2?64:0))*mix))})`;cx.fill();}
}
function frame(t){const dt=Math.min(.05,(t-lastT)/1000);lastT=t;idle+=dt;if(!drag&&idle>1.5)yaw+=dt*.35;
 for(let i=0;i<8;i++)disp[i]+=(live[i]-disp[i])*Math.min(1,dt*14);starOn=S.on&&S.star;
 cx.setTransform(DPR,0,0,DPR,0,0);cx.clearRect(0,0,W,H);
 // floor glow
 const tot=disp.reduce((a,b)=>a+b,0)/8,f=P(0,0,-20),fg=cx.createRadialGradient(f[0],f[1],0,f[0],f[1],W*.45);
 fg.addColorStop(0,`rgba(139,92,246,${.10+.25*tot})`);fg.addColorStop(1,'rgba(139,92,246,0)');cx.fillStyle=fg;cx.fillRect(0,0,W,H);
 base(true);noodles(true);holderSides();topper();base(false);noodles(false);
 // bars
 for(let i=0;i<8;i++)$('br'+i).style.height=(disp[i]*100).toFixed(1)+'%';
 requestAnimationFrame(frame);}
setInterval(()=>{const w=live.reduce((a,b)=>a+b,0)*0.2*5;$('watt').textContent='≈ '+w.toFixed(1)+' W';},300);
requestAnimationFrame(frame);
</script></body></html>

)HTMLPAGE";

// ---------- patterns ----------
// angular order of the 8 spirals around the tree (inner/outer interleave)
const uint8_t RING[8] = { 0, 4, 1, 5, 2, 6, 3, 7 };
inline float frac(float x) { return x - floorf(x); }
inline float wave(float x) { return 0.5f - 0.5f * cosf(2 * PI * x); }   // 0..1..0 over x=0..1

float pattern(int ch, float t) {
  bool inner = ch < 4;
  int k = inner ? ch : ch - 4;
  int pos = 0; for (int i = 0; i < 8; i++) if (RING[i] == ch) pos = i;
  switch (S.p) {
    default:
    case 0: return 1;                                              // Steady
    case 1: return 0.12f + 0.88f * wave(t / 4.0f);                 // Breathe
    case 2: {                                                      // Spin
      float x = frac(t / 2.4f - k / 4.0f);
      float f = powf(wave(x), 3);
      return inner ? 0.25f + 0.75f * powf(wave(frac(-t / 2.4f - k / 4.0f + 0.5f)), 3) : 0.08f + 0.92f * f;
    }
    case 3: {                                                      // Twinkle
      float a = sinf(1.7f * t + ch * 2.1f) * sinf(0.93f * t + ch * 1.3f) + 0.35f * sinf(3.1f * t + ch * 4.7f);
      return constrain(0.55f + 0.45f * a, 0.05f, 1.0f);
    }
    case 4: {                                                      // Heartbeat
      float x = frac(t / 1.3f);
      float b = expf(-powf(x / 0.06f, 2)) + 0.7f * expf(-powf((x - 0.24f) / 0.07f, 2));
      return 0.1f + 0.9f * fminf(1, b);
    }
    case 5: {                                                      // Candle
      float n = 0.55f * sinf(7.3f * t + ch) * sinf(2.9f * t + ch * 3) + 0.3f * sinf(17.7f * t + ch * 5) * sinf(1.1f * t);
      return constrain(0.72f + 0.28f * n, 0.3f, 1.0f);
    }
    case 6: {                                                      // Swap
      float x = wave(t / 3.0f);
      return inner ? 0.05f + 0.95f * x : 0.05f + 0.95f * (1 - x);
    }
    case 7: {                                                      // Comet
      float x = frac(t / 2.6f - pos / 8.0f);
      return 0.04f + 0.96f * expf(-x * 6.0f);
    }
    case 8: return 0.06f + 0.94f * sparkle[ch];                    // Sparkle
    case 9: {                                                      // Sequence: G, R, W, B, Y
      int grp = inner ? 0 : k + 1;
      float x = frac(t / 5.0f - grp / 5.0f);
      return 0.05f + 0.95f * (x < 0.4f ? wave(x / 0.4f) : 0);
    }
  }
}

uint16_t gammaDuty(float v) {
  if (v >= 0.999f) return PWM_FULL;                       // fully on, no off-gap at all
  return (uint16_t)(powf(constrain(v, 0, 1), 2.2f) * PWM_FULL + 0.5f);
}

void updateLights() {
  static uint32_t last = 0; static float t = 0;
  uint32_t now = millis(); float dt = (now - last) / 1000.0f; last = now;
  if (dt > 0.1f) dt = 0.1f;
  t += dt * S.s / 100.0f;

  // sparkle state
  for (int i = 0; i < 8; i++) {
    sparkle[i] *= expf(-dt * 3.5f * S.s / 100.0f);
    if (random(10000) < (int)(dt * 8000 * S.s / 100.0f)) sparkle[i] = 1;
  }
  onFade += ((S.on ? 1.0f : 0.0f) - onFade) * fminf(1, dt * 6);

  for (int ch = 0; ch < 8; ch++) {
    float lvl = (ch < 4 ? S.g : S.c[ch - 4]) / 100.0f;
    out[ch] = onFade * (S.m / 100.0f) * lvl * pattern(ch, t);
    if (fullUntil > millis()) out[ch] = 1.0f;
    ledcWrite(CH_PIN[ch], gammaDuty(out[ch]));
  }
  // ---- star (WS2812B) ----
  float avg = 0; for (int ch = 0; ch < 8; ch++) avg += pattern(ch, t); avg /= 8;
  float sv = onFade * S.star * (S.m / 100.0f) * (S.sb / 100.0f) * (S.p == 0 ? 1.0f : 0.35f + 0.65f * avg);
  float rgb[3];
  if (S.sc >= 6) {                                   // rainbow
    float h = frac(t / 6.0f) * 6;
    rgb[0] = constrain(fabsf(h - 3) - 1, 0, 1); rgb[1] = constrain(2 - fabsf(h - 2), 0, 1); rgb[2] = constrain(2 - fabsf(h - 4), 0, 1);
  } else for (int i = 0; i < 3; i++) rgb[i] = STAR_COL[S.sc][i] / 255.0f;
  for (int i = 0; i < 3; i++) starRGB[i] = (uint8_t)(rgb[i] * sv * 255 + 0.5f);
  static uint32_t lastStar = 0; static uint32_t lastPacked = 0xFFFFFFFF;
  uint8_t g8 = (uint8_t)(powf(sv, 2.2f) * 255 + 0.5f);          // gamma on brightness
  uint8_t r = rgb[0] * g8, g = rgb[1] * g8, b = rgb[2] * g8;
  uint32_t packed = (r << 16) | (g << 8) | b;
  if (packed != lastPacked && now - lastStar >= 20) { rgbLedWrite(STAR_PIN, r, g, b); lastPacked = packed; lastStar = now; }
}

// ---------- settings storage ----------
void load() {
  prefs.begin("tree", true);
  if (prefs.getBytesLength("S") == sizeof(S)) prefs.getBytes("S", &S, sizeof(S));
  prefs.end();
  S.p %= NPAT; S.s = constrain(S.s, 20, 300); S.sc %= NSTAR; S.sb = constrain(S.sb, 0, 100);
}
void markDirty() { saveAt = millis() + 1500; }
void saveIfDue() {
  if (saveAt && millis() > saveAt) {
    saveAt = 0; prefs.begin("tree", false); prefs.putBytes("S", &S, sizeof(S)); prefs.end();
  }
}

// ---------- web ----------
String stateJson() {
  char b[200];
  snprintf(b, sizeof(b), "{\"on\":%d,\"star\":%d,\"m\":%d,\"g\":%d,\"r\":%d,\"w\":%d,\"b\":%d,\"y\":%d,\"p\":%d,\"s\":%d,\"sc\":%d,\"sb\":%d}",
           S.on, S.star, S.m, S.g, S.c[0], S.c[1], S.c[2], S.c[3], S.p, S.s, S.sc, S.sb);
  return String(b);
}
uint8_t pct(const String& v) { return (uint8_t)constrain(v.toInt(), 0, 100); }

void handleSet() {
  for (int i = 0; i < server.args(); i++) {
    String k = server.argName(i), v = server.arg(i);
    if (k == "on") S.on = v.toInt() ? 1 : 0;
    else if (k == "star") S.star = v.toInt() ? 1 : 0;
    else if (k == "m") S.m = pct(v);
    else if (k == "g") S.g = pct(v);
    else if (k == "r") S.c[0] = pct(v);
    else if (k == "w") S.c[1] = pct(v);
    else if (k == "b") S.c[2] = pct(v);
    else if (k == "y") S.c[3] = pct(v);
    else if (k == "p") S.p = constrain(v.toInt(), 0, NPAT - 1);
    else if (k == "s") S.s = constrain(v.toInt(), 20, 300);
    else if (k == "sc") S.sc = constrain(v.toInt(), 0, NSTAR - 1);
    else if (k == "sb") S.sb = pct(v);
  }
  markDirty();
  server.send(200, "application/json", stateJson());
}
// http://noodletree.local/diag   - what the PWM hardware is really doing on each pin
//   /diag?full=1  forces every channel to 100 % for 10 s (bypasses app levels and patterns)
uint32_t fullUntil = 0;
void handleDiag() {
  if (server.hasArg("full")) fullUntil = millis() + 10000;
  String t = "pin   GPIO  freq(Hz)  duty/2048  output%\n";
  char b[80];
  for (int i = 0; i < 8; i++) {
    snprintf(b, sizeof(b), "D%d    %-4d  %-8u  %-9u  %.0f\n", i, CH_PIN[i], ledcReadFreq(CH_PIN[i]), ledcRead(CH_PIN[i]), out[i] * 100);
    t += b;
  }
  t += fullUntil > millis() ? "\nFULL-ON TEST running (10 s)\n" : "\nAdd ?full=1 to force all 8 to 100 % for 10 s\n";
  server.send(200, "text/plain", t);
}

void handleLive() {
  char b[128]; int n = 0;
  for (int i = 0; i < 8; i++) n += snprintf(b + n, sizeof(b) - n, "%.3f,", out[i]);
  snprintf(b + n, sizeof(b) - n, "%d,%d,%d,%d,%d", S.p, S.on, starRGB[0], starRGB[1], starRGB[2]);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "text/plain", b);
}

// ---------- button + switch ----------
void checkInputs() {
  static bool lastBtn = HIGH; static uint32_t downAt = 0; static bool longDone = false;
  bool b = digitalRead(BTN_PIN);
  if (b == LOW && lastBtn == HIGH) { downAt = millis(); longDone = false; }
  if (b == LOW && !longDone && millis() - downAt > 800) { S.on = !S.on; longDone = true; markDirty(); }
  if (b == HIGH && lastBtn == LOW && !longDone && millis() - downAt > 30) { S.p = (S.p + 1) % NPAT; S.on = 1; markDirty(); }
  lastBtn = b;

  static int lastSw = -1; static uint32_t swAt = 0;
  int sw = digitalRead(SW_PIN);
  if (lastSw == -1) lastSw = sw;                       // ignore the position at boot
  if (sw != lastSw && millis() - swAt > 50) { swAt = millis(); lastSw = sw; S.on = (sw == LOW); markDirty(); }
}

void setup() {
  Serial.begin(115200);
  load();
  for (int i = 0; i < 8; i++) {
    // fixed LEDC channel i for pin i (channels 0/1, 2/3, 4/5, 6/7 share a timer - all same settings)
    if (!ledcAttachChannel(CH_PIN[i], PWM_FREQ, PWM_BITS, i)) Serial.printf("PWM FAILED on D%d\n", i);
    ledcWrite(CH_PIN[i], 0);
  }
  delay(1500);
  Serial.println("PWM check (pin, GPIO, frequency):");
  for (int i = 0; i < 8; i++) Serial.printf("  D%d  GPIO%-2d  %u Hz\n", i, CH_PIN[i], ledcReadFreq(CH_PIN[i]));
  rgbLedWrite(STAR_PIN, 0, 0, 0);
  pinMode(BTN_PIN, INPUT_PULLUP);
  pinMode(SW_PIN, INPUT_PULLUP);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print("Connecting");
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 10000) { delay(20); updateLights(); if (millis() % 500 < 20) Serial.print('.'); }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("\nOpen http://%s  or  http://noodletree.local\n", WiFi.localIP().toString().c_str());
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.softAP("NoodleTree", "12345678");
    Serial.println("\nHotspot 'NoodleTree' (12345678) -> open http://192.168.4.1");
  }
  MDNS.begin("noodletree");

  server.on("/", []() { server.send_P(200, "text/html", PAGE); });
  server.on("/state", []() { server.send(200, "application/json", stateJson()); });
  server.on("/set", handleSet);
  server.on("/live", handleLive);
  server.on("/diag", handleDiag);
  server.begin();
}

void loop() {
  server.handleClient();
  static uint32_t last = 0;
  if (millis() - last >= 10) { last = millis(); updateLights(); checkInputs(); }
  saveIfDue();
}
