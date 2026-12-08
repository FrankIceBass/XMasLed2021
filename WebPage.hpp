#pragma once

#include <pgmspace.h>

// ============================================================================
// Pagina di amministrazione Web salvata in Flash (PROGMEM)
//
// - Occupa 0 byte di RAM: ESP8266WebServer::send_P la trasmette direttamente
//   dalla memoria Flash.
// - Completamente autocontenuta (nessun CDN esterno): funziona in rete locale
//   anche in assenza di accesso a Internet sullo smartphone.
// - Interfaccia responsive (mobile e desktop) con animazioni CSS leggere,
//   controllo effetti/spegnimento, stato Light Sleep, orario NTP e gestione
//   della fascia oraria di funzionamento.
// ============================================================================
static const char kAdminPageHtml[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="it">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="theme-color" content="#0b1120">
<title>XMasLed 2021 — Pannello di Controllo</title>
<style>
:root{
  --bg1:#090f1d;--bg2:#111a2e;--card:rgba(21,31,54,.78);--card-border:rgba(255,255,255,.09);
  --text:#f1f5f9;--muted:#94a3b8;--accent:#38bdf8;--red:#ef4444;--green:#22c55e;
  --amber:#f59e0b;--purple:#a855f7;--radius:18px;
}
*{box-sizing:border-box;margin:0;padding:0;-webkit-tap-highlight-color:transparent}
body{
  font-family:-apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,Helvetica,Arial,sans-serif;
  color:var(--text);min-height:100vh;overflow-x:hidden;
  background:radial-gradient(circle at 15% 10%,rgba(239,68,68,.16),transparent 38%),
             radial-gradient(circle at 85% 15%,rgba(56,189,248,.16),transparent 40%),
             radial-gradient(circle at 50% 90%,rgba(168,85,247,.14),transparent 45%),
             linear-gradient(160deg,var(--bg1),var(--bg2));
  padding:18px 14px 40px;
}
.snow{position:fixed;inset:0;pointer-events:none;z-index:0;overflow:hidden}
.snow i{
  position:absolute;top:-12px;width:6px;height:6px;border-radius:50%;
  background:rgba(255,255,255,.45);filter:blur(.5px);
  animation:fall linear infinite;
}
@keyframes fall{
  0%{transform:translateY(-10vh) translateX(0);opacity:0}
  10%{opacity:.7}
  90%{opacity:.5}
  100%{transform:translateY(105vh) translateX(24px);opacity:0}
}
.wrap{position:relative;z-index:1;max-width:900px;margin:0 auto;display:grid;gap:16px}
.card{
  background:var(--card);border:1px solid var(--card-border);border-radius:var(--radius);
  backdrop-filter:blur(12px);-webkit-backdrop-filter:blur(12px);
  padding:18px;box-shadow:0 12px 32px rgba(0,0,0,.32);
  transition:border-color .25s ease,transform .25s ease;
}
.hero{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:14px}
.brand{display:flex;align-items:center;gap:12px}
.logo{
  width:46px;height:46px;border-radius:14px;display:grid;place-items:center;font-size:22px;
  background:linear-gradient(135deg,#ef4444,#a855f7 55%,#38bdf8);
  box-shadow:0 0 24px rgba(168,85,247,.45);
}
h1{font-size:1.35rem;letter-spacing:-.02em;line-height:1.15}
.sub{font-size:.82rem;color:var(--muted);margin-top:2px}
.clock-box{text-align:right}
.clock{font-size:1.65rem;font-weight:700;font-variant-numeric:tabular-nums;letter-spacing:.03em}
.badges{display:flex;flex-wrap:wrap;gap:8px;margin-top:14px}
.pill{
  display:inline-flex;align-items:center;gap:6px;font-size:.78rem;font-weight:600;
  padding:5px 11px;border-radius:999px;background:rgba(255,255,255,.06);
  border:1px solid rgba(255,255,255,.08);color:var(--text);
}
.dot{width:8px;height:8px;border-radius:50%;background:var(--muted)}
.dot.on{background:var(--green);box-shadow:0 0 10px var(--green);animation:pulse 1.8s infinite}
.dot.warn{background:var(--amber);box-shadow:0 0 10px var(--amber);animation:pulse 1.4s infinite}
.dot.sleep{background:var(--accent);box-shadow:0 0 10px var(--accent)}
@keyframes pulse{0%,100%{opacity:1;transform:scale(1)}50%{opacity:.5;transform:scale(.82)}}

.led-bar{
  height:7px;border-radius:999px;margin-top:14px;overflow:hidden;
  background:rgba(255,255,255,.08);position:relative;
}
.led-bar::after{
  content:"";position:absolute;inset:0;border-radius:999px;opacity:0;transition:opacity .4s;
  background:linear-gradient(90deg,#ef4444,#f59e0b,#22c55e,#38bdf8,#a855f7,#ef4444);
  background-size:220% 100%;animation:flow 4s linear infinite;
}
.led-bar.on::after{opacity:1}
@keyframes flow{0%{background-position:0% 50%}100%{background-position:220% 50%}}

.power-row{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:12px}
.sec-title{font-size:.95rem;font-weight:700;letter-spacing:.01em;margin-bottom:12px;display:flex;align-items:center;justify-content:space-between;gap:8px}
.btn{
  border:0;border-radius:13px;padding:12px 18px;font-size:.92rem;font-weight:700;cursor:pointer;
  color:#fff;display:inline-flex;align-items:center;justify-content:center;gap:8px;
  transition:transform .14s ease,box-shadow .2s ease,opacity .2s ease;
}
.btn:active{transform:scale(.96)}
.btn-off{background:linear-gradient(135deg,#dc2626,#991b1b);box-shadow:0 6px 20px rgba(220,38,38,.35)}
.btn-on{background:linear-gradient(135deg,#16a34a,#15803d);box-shadow:0 6px 20px rgba(34,197,94,.35)}
.btn-primary{background:linear-gradient(135deg,#2563eb,#7c3aed);box-shadow:0 6px 20px rgba(99,102,241,.35)}
.btn-ghost{background:rgba(255,255,255,.08);border:1px solid rgba(255,255,255,.12);color:var(--text);padding:8px 12px;font-size:.8rem}

.effects-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
@media(min-width:640px){.effects-grid{grid-template-columns:repeat(3,minmax(0,1fr))}}
@media(min-width:820px){.effects-grid{grid-template-columns:repeat(4,minmax(0,1fr))}}
.fx{
  position:relative;text-align:left;padding:14px 13px;border-radius:14px;cursor:pointer;
  background:rgba(255,255,255,.045);border:1px solid rgba(255,255,255,.08);color:var(--text);
  transition:transform .15s ease,background .2s ease,border-color .2s ease,box-shadow .2s ease;
}
.fx:hover{background:rgba(255,255,255,.085);transform:translateY(-2px)}
.fx:active{transform:scale(.97)}
.fx.active{
  background:linear-gradient(135deg,rgba(56,189,248,.22),rgba(168,85,247,.22));
  border-color:rgba(56,189,248,.75);
  box-shadow:0 0 20px rgba(56,189,248,.24);
}
.fx-id{font-size:.7rem;color:var(--muted);font-weight:700;text-transform:uppercase;letter-spacing:.06em}
.fx-name{font-size:.9rem;font-weight:700;margin-top:4px;line-height:1.25}
.fx-swatch{position:absolute;top:12px;right:12px;width:10px;height:10px;border-radius:50%}

.form-grid{display:grid;grid-template-columns:1fr;gap:12px}
@media(min-width:640px){.form-grid{grid-template-columns:repeat(3,minmax(0,1fr))}}
.field label{display:block;font-size:.78rem;color:var(--muted);margin-bottom:6px;font-weight:600}
.field input,.field select{
  width:100%;padding:11px 12px;border-radius:12px;border:1px solid rgba(255,255,255,.14);
  background:rgba(9,15,29,.75);color:var(--text);font-size:.95rem;outline:none;
}
.field input:focus,.field select:focus{border-color:var(--accent);box-shadow:0 0 0 3px rgba(56,189,248,.2)}
.switch-row{display:flex;align-items:center;justify-content:space-between;gap:12px;margin-bottom:14px}
.switch{position:relative;display:inline-block;width:52px;height:30px;flex-shrink:0}
.switch input{opacity:0;width:0;height:0}
.slider{
  position:absolute;inset:0;border-radius:999px;background:rgba(255,255,255,.16);
  transition:.25s;cursor:pointer;
}
.slider::before{
  content:"";position:absolute;height:24px;width:24px;left:3px;bottom:3px;border-radius:50%;
  background:#fff;transition:.25s;box-shadow:0 2px 6px rgba(0,0,0,.35);
}
.switch input:checked+.slider{background:var(--green)}
.switch input:checked+.slider::before{transform:translateX(22px)}
.sched-footer{display:flex;flex-wrap:wrap;align-items:center;justify-content:space-between;gap:12px;margin-top:14px}
.hint{font-size:.8rem;color:var(--muted);line-height:1.4}

.stats{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
@media(min-width:640px){.stats{grid-template-columns:repeat(4,minmax(0,1fr))}}
.stat{background:rgba(255,255,255,.04);border:1px solid rgba(255,255,255,.07);border-radius:12px;padding:10px 12px}
.stat-k{font-size:.72rem;color:var(--muted);text-transform:uppercase;letter-spacing:.05em}
.stat-v{font-size:.98rem;font-weight:700;margin-top:3px;font-variant-numeric:tabular-nums}
.meter{height:5px;border-radius:999px;background:rgba(255,255,255,.1);margin-top:6px;overflow:hidden}
.meter>i{display:block;height:100%;width:0;border-radius:999px;background:linear-gradient(90deg,var(--green),var(--amber),var(--red));transition:width .35s ease}

.toast{
  position:fixed;left:50%;bottom:20px;transform:translateX(-50%) translateY(24px);
  background:rgba(15,23,42,.95);border:1px solid rgba(56,189,248,.45);color:#fff;
  padding:10px 16px;border-radius:12px;font-size:.86rem;font-weight:600;
  opacity:0;pointer-events:none;transition:opacity .25s,transform .25s;z-index:20;
  box-shadow:0 10px 30px rgba(0,0,0,.45);
}
.toast.show{opacity:1;transform:translateX(-50%) translateY(0)}
@media(max-width:520px){.clock-box{text-align:left;width:100%}}
</style>
</head>
<body>
<div class="snow" id="snow" aria-hidden="true"></div>
<main class="wrap">
  <!-- Intestazione e stato live -->
  <section class="card">
    <div class="hero">
      <div class="brand">
        <div class="logo" aria-hidden="true">&#10052;</div>
        <div>
          <h1>XMasLed 2021</h1>
          <div class="sub">NodeMCU ESP8266 &middot; Pannello di Amministrazione</div>
        </div>
      </div>
      <div class="clock-box">
        <div class="clock" id="clock">--:--:--</div>
        <div class="sub" id="ntpLabel">Sincronizzazione NTP...</div>
      </div>
    </div>

    <div class="badges">
      <span class="pill"><span class="dot" id="ledDot"></span><span id="fxBadge">Caricamento...</span></span>
      <span class="pill"><span class="dot" id="pwrDot"></span><span id="pwrBadge">Stato energia...</span></span>
      <span class="pill" id="schedBadge">Orario: disattivato</span>
    </div>
    <div class="led-bar" id="ledBar"></div>
  </section>

  <!-- Controllo rapido accensione/spegnimento ed effetti -->
  <section class="card">
    <div class="power-row" style="margin-bottom:14px">
      <div>
        <div class="sec-title" style="margin-bottom:2px">Controllo Luci</div>
        <div class="hint">Scegli un effetto oppure spegni la striscia (Light Sleep automatico dopo 5 min).</div>
      </div>
      <div style="display:flex;gap:8px;flex-wrap:wrap">
        <button class="btn btn-ghost" id="btnRefresh" type="button">Aggiorna</button>
        <button class="btn btn-off" id="btnPower" type="button">Spegni LED</button>
      </div>
    </div>
    <div class="effects-grid" id="effectsGrid"></div>
  </section>

  <!-- Programmazione oraria -->
  <section class="card">
    <div class="switch-row">
      <div>
        <div class="sec-title" style="margin-bottom:2px">Orari di Funzionamento</div>
        <div class="hint">Accensione e spegnimento automatici sincronizzati via NTP (ora italiana).</div>
      </div>
      <label class="switch" aria-label="Abilita programmazione oraria">
        <input type="checkbox" id="schedEnabled">
        <span class="slider"></span>
      </label>
    </div>

    <div class="form-grid">
      <div class="field">
        <label for="startTime">Orario Accensione</label>
        <input id="startTime" type="time" value="17:00">
      </div>
      <div class="field">
        <label for="endTime">Orario Spegnimento</label>
        <input id="endTime" type="time" value="23:30">
      </div>
      <div class="field">
        <label for="schedEffect">Effetto Automatico</label>
        <select id="schedEffect"></select>
      </div>
    </div>

    <div class="sched-footer">
      <div class="hint" id="overrideHint">Supporta anche fasce notturne a cavallo della mezzanotte.</div>
      <button class="btn btn-primary" id="btnSaveSched" type="button">Salva Programmazione</button>
    </div>
  </section>

  <!-- Diagnostica di sistema -->
  <section class="card">
    <div class="sec-title">Diagnostica Dispositivo</div>
    <div class="stats">
      <div class="stat">
        <div class="stat-k">Carico CPU</div>
        <div class="stat-v" id="stCpu">--</div>
        <div class="meter"><i id="cpuBar"></i></div>
      </div>
      <div class="stat"><div class="stat-k">Loop / Freq</div><div class="stat-v" id="stLoop">--</div></div>
      <div class="stat"><div class="stat-k">Indirizzo IP</div><div class="stat-v" id="stIp">--</div></div>
      <div class="stat"><div class="stat-k">WiFi RSSI</div><div class="stat-v" id="stRssi">--</div></div>
      <div class="stat"><div class="stat-k">RAM Libera</div><div class="stat-v" id="stHeap">--</div></div>
      <div class="stat"><div class="stat-k">Blocco Max</div><div class="stat-v" id="stBlock">--</div></div>
      <div class="stat"><div class="stat-k">Uptime</div><div class="stat-v" id="stUptime">--</div></div>
      <div class="stat"><div class="stat-k">Ultimo Boot</div><div class="stat-v" id="stReset">--</div></div>
    </div>
  </section>
</main>

<div class="toast" id="toast" role="status" aria-live="polite"></div>

<script>
const SWATCHES=[
  "#475569","#3b82f6","#ef4444","#dc2626","#f97316","#a855f7",
  "#ec4899","#22c55e","#14b8a6","#16a34a","#ef4444","#eab308",
  "#38bdf8","#06b6d4","#bae6fd","#f59e0b","#fb7185","#ea580c","#6366f1","#dc2626"
];
let state={effect:0,lastNonZeroEffect:2,effects:[],pollMs:4000,timer:null};

function $(id){return document.getElementById(id)}
function toast(msg){
  const el=$("toast");el.textContent=msg;el.classList.add("show");
  clearTimeout(el._t);el._t=setTimeout(()=>el.classList.remove("show"),2600);
}
function pad2(n){return String(n).padStart(2,"0")}
function fmtUptime(s){
  const d=Math.floor(s/86400),h=Math.floor((s%86400)/3600),m=Math.floor((s%3600)/60);
  return d>0?`${d}g ${h}h ${m}m`:h>0?`${h}h ${m}m`:`${m}m ${s%60}s`;
}
function fmtCountdown(s){return `${pad2(Math.floor(s/60))}:${pad2(s%60)}`}

function buildSnow(){
  const host=$("snow");
  for(let i=0;i<18;i++){
    const f=document.createElement("i");
    f.style.left=(Math.random()*100).toFixed(1)+"%";
    f.style.animationDuration=(8+Math.random()*10).toFixed(1)+"s";
    f.style.animationDelay=(-Math.random()*12).toFixed(1)+"s";
    const sz=(3+Math.random()*4).toFixed(1)+"px";
    f.style.width=sz;f.style.height=sz;
    host.appendChild(f);
  }
}

function renderEffects(){
  const grid=$("effectsGrid"),sel=$("schedEffect");
  grid.innerHTML="";sel.innerHTML="";
  state.effects.forEach(fx=>{
    const b=document.createElement("button");
    b.type="button";
    b.className="fx"+(fx.id===state.effect?" active":"");
    b.dataset.id=fx.id;
    const sw=SWATCHES[fx.id%SWATCHES.length];
    b.innerHTML=`<span class="fx-swatch" style="background:${sw};box-shadow:0 0 8px ${sw}"></span>`+
                `<div class="fx-id">${fx.id===0?"OFF":"Effetto #"+fx.id}</div>`+
                `<div class="fx-name">${fx.name}</div>`;
    b.onclick=()=>selectEffect(fx.id);
    grid.appendChild(b);

    if(fx.id>0){
      const o=document.createElement("option");
      o.value=fx.id;o.textContent=`#${fx.id} - ${fx.name}`;
      sel.appendChild(o);
    }
  });
}

function updateActiveCards(){
  document.querySelectorAll(".fx").forEach(el=>{
    el.classList.toggle("active",Number(el.dataset.id)===state.effect);
  });
}

function applyStatus(d){
  state.effect=d.effect;
  if(d.effect>0) state.lastNonZeroEffect=d.effect;
  updateActiveCards();

  const isOn=d.effect>0;
  $("ledBar").classList.toggle("on",isOn);
  $("ledDot").className="dot"+(isOn?" on":"");
  $("fxBadge").textContent=isOn?`Acceso: ${d.effectName}`:"Luci spente";

  const btnPwr=$("btnPower");
  btnPwr.className="btn "+(isOn?"btn-off":"btn-on");
  btnPwr.textContent=isOn?"Spegni LED":"Accendi LED";

  $("clock").textContent=d.time||"--:--:--";
  $("ntpLabel").textContent=d.timeSynced?"Sincronizzato via NTP (Italia)":"In attesa di sincronizzazione NTP...";

  const pwrDot=$("pwrDot"),pwrBadge=$("pwrBadge");
  if(d.powerState==="sleep"){
    pwrDot.className="dot sleep";
    pwrBadge.textContent="In Light Sleep (risparmio)";
  }else if(d.powerState==="idle_countdown"){
    pwrDot.className="dot warn";
    pwrBadge.textContent=`Sleep tra ${fmtCountdown(d.sleepInSec||0)}`;
  }else{
    pwrDot.className="dot on";
    pwrBadge.textContent="Modalita' attiva";
  }

  if(d.schedule){
    const s=d.schedule;
    const range=`${pad2(s.startHour)}:${pad2(s.startMinute)} - ${pad2(s.endHour)}:${pad2(s.endMinute)}`;
    $("schedBadge").textContent=s.enabled?`Orario: ${range}`:"Orario: disattivato";
    $("overrideHint").textContent=s.manualOverride
      ?"Override manuale attivo: l'orario riprendera' al prossimo cambio fascia."
      :"Supporta anche fasce notturne a cavallo della mezzanotte.";
  }

  const cpu=d.cpuLoadPct||0;
  $("stCpu").textContent=`${cpu}% (${d.cpuFreqMHz||80} MHz)`;
  $("cpuBar").style.width=`${Math.min(100,cpu)}%`;
  $("stLoop").textContent=`${d.avgLoopUs||0} us (${d.loopHz||0} Hz)`;
  $("stIp").textContent=d.ip||"--";
  $("stRssi").textContent=`${d.wifiRssi} dBm`;
  $("stHeap").textContent=`${((d.freeHeap||0)/1024).toFixed(1)} KB (${d.heapFrag||0}%)`;
  $("stBlock").textContent=`${((d.maxFreeBlock||0)/1024).toFixed(1)} KB`;
  $("stUptime").textContent=fmtUptime(d.uptimeSec||0);
  $("stReset").textContent=d.resetReason||"--";

  // Rallenta il polling quando la scheda e' in sleep per minimizzare i risvegli
  const nextPoll=(d.powerState==="sleep")?15000:4000;
  if(nextPoll!==state.pollMs){
    state.pollMs=nextPoll;
    schedulePoll();
  }
}

async function fetchStatus(wake=false){
  try{
    const r=await fetch(wake?"/status?wake=1":"/status");
    if(!r.ok) return;
    applyStatus(await r.json());
  }catch(_){}
}

async function loadInitial(){
  try{
    const [fxRes,stRes]=await Promise.all([fetch("/effects"),fetch("/status?wake=1")]);
    if(fxRes.ok){
      const fxData=await fxRes.json();
      state.effects=fxData.effects||[];
      renderEffects();
    }
    if(stRes.ok){
      const st=await stRes.json();
      applyStatus(st);
      if(st.schedule){
        $("schedEnabled").checked=!!st.schedule.enabled;
        $("startTime").value=`${pad2(st.schedule.startHour)}:${pad2(st.schedule.startMinute)}`;
        $("endTime").value=`${pad2(st.schedule.endHour)}:${pad2(st.schedule.endMinute)}`;
        $("schedEffect").value=String(st.schedule.effectId||2);
      }
    }
  }catch(_){toast("Errore di connessione alla scheda");}
}

async function selectEffect(id){
  try{
    const r=await fetch("/command",{
      method:"POST",
      headers:{"Content-Type":"application/json"},
      body:JSON.stringify({effect:id})
    });
    const data=await r.json();
    if(r.ok){
      toast(id===0?"LED spenti (Light Sleep tra 5 min)":"Effetto attivato");
      await fetchStatus(false);
    }else{
      toast(data.message||"Errore comando");
    }
  }catch(_){toast("Scheda non raggiungibile");}
}

async function saveSchedule(){
  const [sh,sm]=$("startTime").value.split(":").map(Number);
  const [eh,em]=$("endTime").value.split(":").map(Number);
  const payload={
    enabled:$("schedEnabled").checked,
    startHour:sh,startMinute:sm,
    endHour:eh,endMinute:em,
    effectId:Number($("schedEffect").value)
  };
  try{
    const r=await fetch("/schedule",{
      method:"POST",
      headers:{"Content-Type":"application/json"},
      body:JSON.stringify(payload)
    });
    const data=await r.json();
    if(r.ok){
      toast("Programmazione salvata in memoria");
      await fetchStatus(false);
    }else{
      toast(data.message||"Errore salvataggio");
    }
  }catch(_){toast("Errore di rete");}
}

function schedulePoll(){
  clearInterval(state.timer);
  state.timer=setInterval(()=>fetchStatus(false),state.pollMs);
}

$("btnPower").onclick=()=>selectEffect(state.effect>0?0:state.lastNonZeroEffect);
$("btnRefresh").onclick=()=>{toast("Aggiornamento stato...");fetchStatus(true);};
$("btnSaveSched").onclick=saveSchedule;

buildSnow();
loadInitial();
schedulePoll();
</script>
</body>
</html>
)rawliteral";
