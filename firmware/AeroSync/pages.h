// Pages served by the ESP32 itself (backup view and WiFi setup).
#pragma once

#define PAGE_STYLE R"css(<style>
*{box-sizing:border-box;font-style:normal}
body{margin:0;background:#000;color:#fff;font:400 16px/24px Poppins,Manrope,Geist,sans-serif}
main{max-width:680px;margin:0 auto;padding:24px 16px}
h1{font-size:30px;line-height:36px;font-weight:600;margin:0 0 16px;text-wrap:balance}
p{margin:0 0 16px;color:#b5b5b5;text-wrap:pretty}
.card{background:#181818;border:1px solid #313131;border-radius:16px;padding:16px;margin-bottom:12px}
.row{display:flex;justify-content:space-between;gap:12px;padding:8px 0}
label{display:block;font-size:14px;line-height:20px;font-weight:500;margin-bottom:4px}
input{font:inherit;width:100%;background:#1f1f1f;color:#fff;border:1px solid #313131;border-radius:8px;padding:8px 12px;margin-bottom:16px}
button{font:600 16px/24px Poppins,Manrope,Geist,sans-serif;padding:8px 12px;border-radius:8px;border:0;background:#fff;color:#000;cursor:pointer;margin:0 8px 8px 0;transition:opacity 300ms cubic-bezier(.22,1,.36,1),transform 500ms cubic-bezier(.22,1,.36,1)}
button:hover{opacity:.85}button:active{transform:scale(.98)}
:focus-visible{outline:2px solid #7cc4ff;outline-offset:2px}
@media (prefers-reduced-motion:reduce){button{transition:opacity 300ms cubic-bezier(.22,1,.36,1)}button:active{transform:none}}
</style>)css"

const char LOCAL_PAGE[] PROGMEM =
R"h(<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>AeroSync device view</title>)h"
PAGE_STYLE
R"h(</head><body><main><h1>AeroSync device view</h1>
<p id="banner" role="status">Connecting to the device</p>
<div class="card" id="rows"></div>
<button id="bm">Mute buzzer</button><button id="br">Recalibrate sensors</button>
<p>Backup view served by the ESP32. History and reports are on the AeroSync server. <a href="/wifi" style="color:#7cc4ff">WiFi setup</a></p>
<p>Learning prototype. Not a certified safety device.</p></main>
<script>
const $=i=>document.getElementById(i);let armed=0;
$('bm').onclick=()=>fetch('/mute').then(load);
$('br').onclick=()=>{if(!armed){armed=1;$('br').textContent='Tap again in clean air';setTimeout(()=>{armed=0;$('br').textContent='Recalibrate sensors'},4000);return}armed=0;$('br').textContent='Recalibrate sensors';fetch('/recal').then(load)};
async function load(){try{const d=await(await fetch('/data')).json();
$('banner').textContent=d.alert?'Danger: '+d.alertText:d.warmup>0?'Sensors warming up, '+d.warmup+' s left':'All readings normal';
const r=[['Temperature',d.temp===null?'No data':d.temp+' °C'],['Humidity',d.hum===null?'No data':d.hum+' %'],['MQ7 carbon monoxide',d.co+' counts'],['MQ2 gas and smoke',d.gas+' counts'],['Flame',d.flame?'Detected':'None'],['Buzzer',d.muted?'Muted':'Armed']];
if(d.mq3!==null)r.splice(4,0,['MQ3 alcohol',d.mq3+' counts']);
$('rows').innerHTML=r.map(x=>'<div class="row"><span>'+x[0]+'</span><span>'+x[1]+'</span></div>').join('');
$('bm').textContent=d.muted?'Unmute buzzer':'Mute buzzer';}catch(e){$('banner').textContent='Device not reachable. Check that you are on the same WiFi.'}}
load();setInterval(load,2000);
</script></body></html>)h";

const char SETUP_PAGE[] PROGMEM =
R"h(<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>AeroSync WiFi setup</title>)h"
PAGE_STYLE
R"h(</head><body><main><h1>WiFi setup</h1><p>Enter a 2.4 GHz network. Hazard detection keeps running while you do this.</p>
<form class="card" id="f">
<label for="s">Network name</label><input id="s" name="ssid" maxlength="32" required>
<label for="p">Password (leave empty for an open network)</label><input id="p" name="pass" type="password" maxlength="63">
<label for="u">AeroSync server address</label><input id="u" name="server" type="url" placeholder="Leave empty to keep the saved one">
<label for="k">Setup hotspot password</label><input id="k" name="key" type="password" required>
<button>Save and connect</button></form>
<p id="m" role="status"></p><a href="/" style="color:#7cc4ff">Back to device view</a></main>
<script>
const m=document.getElementById('m');
document.getElementById('f').onsubmit=async e=>{e.preventDefault();
const r=await fetch('/wifi/save',{method:'POST',body:new URLSearchParams(new FormData(e.target))});m.textContent=await r.text();
if(r.ok){const t=setInterval(async()=>{try{const s=await(await fetch('/wifi/status')).text();m.textContent=s;if(!s.startsWith('Connecting'))clearInterval(t)}catch(x){}},2000)}};
</script></body></html>)h";
