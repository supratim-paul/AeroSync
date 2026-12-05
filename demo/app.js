'use strict';
const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"']/g, c => ({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
const HZ = ['flame', 'co', 'gas', 'temp', 'mq3'];
const BIT = h => 1 << HZ.indexOf(h);
const clock = ms => new Date(ms).toLocaleTimeString('en-GB');
const stamp = ms => new Date(ms).toLocaleString('en-GB', {day:'numeric', month:'short', hour:'2-digit', minute:'2-digit', second:'2-digit'});
const store = {
  get(){ try { return JSON.parse(localStorage.getItem('aerosync.seen')) || []; } catch { return []; } },
  set(v){ try { localStorage.setItem('aerosync.seen', JSON.stringify(v.slice(-200))); } catch {} }
};
document.querySelectorAll('[data-icon]').forEach(e => e.innerHTML = ICONS[e.dataset.icon]);

let live = null, range = '1h', history_ = null;

/* ---------- navigation and reveals ---------- */
const menu = $('menu'), toggle = $('toggle');
function setMenu(open){
  menu.classList.toggle('open', open);
  toggle.setAttribute('aria-expanded', open);
  toggle.setAttribute('aria-label', open ? 'Close menu' : 'Open menu');
  document.body.style.overflow = open ? 'hidden' : '';
}
toggle.onclick = () => setMenu(!menu.classList.contains('open'));
menu.onclick = e => { if (e.target.closest('a')) setMenu(false); };
addEventListener('keydown', e => { if (e.key === 'Escape') setMenu(false); });
const spy = new IntersectionObserver(list => list.forEach(x => {
  if (!x.isIntersecting) return;
  menu.querySelectorAll('a').forEach(a => a.hash === '#' + x.target.id ? a.setAttribute('aria-current', 'true') : a.removeAttribute('aria-current'));
}), {rootMargin: '-30% 0px -60% 0px'});
document.querySelectorAll('main section').forEach(s => spy.observe(s));
const reveal = new IntersectionObserver(list => list.forEach(x => {
  if (x.isIntersecting) { x.target.classList.remove('hide'); reveal.unobserve(x.target); }
}), {rootMargin: '0px 0px -40px 0px'});
document.querySelectorAll('.reveal').forEach(s => { s.classList.add('hide'); reveal.observe(s); });

/* ---------- live cards ---------- */
function level(rise, limit, bit, d){
  if (d.mask & bit) return ['bad', 'Danger'];
  if (!d.baseline) return ['wait', 'Warming up'];
  return rise >= limit * 0.6 ? ['warn', 'Warning'] : ['ok', 'Normal'];
}
function gasCard(icon, name, raw, base, limit, bit, d){
  const rise = d.baseline ? Math.max(0, raw - base) : 0;
  const fault = raw < 20 || raw > 4075;
  return {icon, name, value: raw, unit: 'counts', state: level(rise, limit, bit, d),
    note: d.baseline ? `Rise ${rise} above clean air, limit ${limit}` : 'Reference is set after warming up',
    health: fault ? 'Check wiring: reading at the end of range' : 'Signal present'};
}
function cards(d){
  const noDht = d.temp === null;
  const list = [
    {icon:'temp', name:'Temperature', value: noDht ? null : d.temp.toFixed(1), unit:'°C',
      state: d.mask & BIT('temp') ? ['bad','Danger'] : noDht ? ['wait','No data'] : d.temp >= d.tempLimit - 5 ? ['warn','Warning'] : ['ok','Normal'],
      note:`Danger above ${d.tempLimit} °C`, health: noDht ? 'DHT22 not responding' : 'DHT22 responding'},
    {icon:'hum', name:'Humidity', value: noDht ? null : d.hum.toFixed(1), unit:'%',
      state: noDht ? ['wait','No data'] : ['ok','Normal'], note:'Shown for information, no alert limit',
      health: noDht ? 'DHT22 not responding' : 'DHT22 responding'},
    gasCard('mq2', 'MQ2 gas and smoke', d.gas, d.gasBase, d.limit, BIT('gas'), d),
    d.mq3 === null
      ? {icon:'mq3', name:'MQ3 alcohol and vapour', value:null, unit:'', state:['wait','No data'], note:'Upload the firmware with MQ3 enabled', health:'No sensor configured', none:true}
      : gasCard('mq3', 'MQ3 alcohol and vapour', d.mq3, d.mq3Base, d.mq3Limit, BIT('mq3'), d),
    gasCard('mq7', 'MQ7 carbon monoxide', d.co, d.coBase, d.limit, BIT('co'), d),
    {icon:'flame', name:'Flame', value: d.mask & 1 ? 'Detected' : 'None', unit:'', state: d.mask & 1 ? ['bad','Danger'] : ['ok','Normal'],
      note:'Infrared sensor, digital output', health:'A digital sensor cannot report its own faults'}
  ];
  return list;
}
function renderCards(){
  const d = live.device;
  if (!d) { $('cards').innerHTML = '<div class="empty">Waiting for the first reading. Power the device and connect to the ESP32 dashboard.</div>'; return; }
  $('cards').innerHTML = cards(d).map(c => {
    const state = live.online || c.none ? c.state : ['wait', 'Offline'];
    return `<article class="card ${state[0]} ${live.online ? '' : 'stale'}">
      <div class="head"><span class="icon">${ICONS[c.icon]}</span><span class="pill caption-3 ${state[0]}">${state[1]}</span></div>
      <h3 class="title-3">${c.name}</h3>
      <div class="value">${c.value === null ? 'No data' : c.value} <span class="title-4 muted">${c.value === null ? '' : c.unit}</span></div>
      <p class="body-6">${c.note}</p>
      <p class="caption-5 muted">${live.online ? c.health : 'Last known value'} · ${clock(live.lastUpdate)}</p></article>`;
  }).join('');
}

/* ---------- status, system, history list ---------- */
function banner(cls, text){ const b = $('banner'); b.className = 'banner title-3 ' + cls; if (b.textContent !== text) b.textContent = text; }
function rows(list){ return list.map(([k, v]) => `<div><dt>${k}</dt><dd>${esc(v)}</dd></div>`).join(''); }
const active = () => live.events.filter(e => !e.ended);

function reading(e){
  if (e.hazard === 'flame') return 'Flame detected';
  const d = live.device;
  const now = !e.ended && d ? d[e.hazard] : null;
  if (now !== null && now !== undefined) return `Reading ${now} ${e.unit}`;
  return e.peak === null ? 'Reading not captured' : `Peak ${e.peak} ${e.unit}`;
}

function renderStatus(){
  const d = live.device, a = active();
  const c = $('conn');
  c.textContent = live.online ? 'Device online' : 'Device offline';
  c.className = 'pill caption-3 ' + (live.online ? 'ok' : 'bad');
  if (!live.online) banner('warn', d ? 'Device offline. It still detects hazards and sounds its own buzzer.' : 'No data from the device yet.');
  else if (a.length) banner('bad', 'Danger: ' + a.map(e => e.name).join(', '));
  else if (d.warmup > 0) banner('warn', `Sensors warming up, ${d.warmup} s left. Gas alerts start afterwards.`);
  else banner('ok', 'No hazard detected');

  const up = d ? `${Math.floor(d.uptime / 3600)} h ${Math.floor(d.uptime % 3600 / 60)} min` : 'No data';
  const signal = d && live.online && d.rssi !== null ? `${d.rssi} dBm, ${d.rssi > -60 ? 'strong' : d.rssi > -75 ? 'fair' : 'weak'}` : 'No data';
  $('wifiNow').innerHTML = rows([
    ['Status', live.online ? 'Connected' : 'Disconnected'],
    [live.online ? 'Network' : 'Last known network', d?.ssid || 'No data'],
    ['Signal', signal], ['Device address', d?.ip || 'No data']]);
  const sensorsBad = d && (d.temp === null || [d.co, d.gas, d.mq3 ?? 100].some(v => v < 20 || v > 4075));
  const health = !live.database.ok ? 'Error' : !live.online ? 'Disconnected' : sensorsBad ? 'Error: check sensors' : a.length ? 'Active hazard' : d.warmup > 0 ? 'Warming up' : 'Healthy';
  $('sys').innerHTML = rows([
    ['Overall health', health],
    ['ESP32', live.online ? 'Connected' : 'Disconnected'],
    ['Database', live.database.ok ? 'Connected' : 'Error: ' + live.database.error],
    ['Active alerts', a.length ? a.map(e => e.name).join(', ') : 'None reported'],
    ['Device buzzer', !d || !live.online ? 'Unknown' : !d.mask ? 'Idle' : d.mask & ~d.mutedMask ? 'Active' : 'Silenced'],
    ['Sensors', !d || !live.online ? 'Unknown' : sensorsBad ? 'Error: see live cards' : 'Available'],
    ['WiFi signal', signal], ['Uptime', up],
    ['Last sensor update', live.lastUpdate ? stamp(live.lastUpdate) : 'Never']]);

  $('events').innerHTML = live.events.length ? live.events.map(e => `
    <div class="item ${e.ended ? '' : 'bad'}"><div><p class="title-3">${e.name}</p>
    <p class="caption-2 muted">Started ${stamp(e.started)}. ${e.ended ? `Ended ${clock(e.ended)}, ${e.end_reason}` : 'Still active'}</p></div>
    <div><p class="body-5">${reading(e)}</p><p class="caption-5 muted">${e.silenced ? 'Silenced ' + clock(e.silenced) : ''}</p></div></div>`).join('')
    : '<div class="empty">No alerts recorded yet. Hazard events appear here with their time and reading.</div>';

  if (live.command) {
    const el = live.command.kind === 'WIFI' ? $('wifiMsg') : live.command.kind === 'RECAL' ? $('recalMsg') : null;
    if (el && el.dataset.watch) {
      const s = live.command.state;
      el.textContent = {queued:'Waiting for the device', sent:'Sent to the device, waiting for the result',
        done: live.command.kind === 'WIFI' ? 'Connected to the new network' : 'Sensors recalibrated',
        failed:'Connection failed. The previous network was restored.',
        expired:'No confirmation from the device. Check its connection status.'}[s];
      if (!['queued','sent'].includes(s)) delete el.dataset.watch;
    }
  }
}

/* ---------- summary and sensor health ---------- */
let health = null, healthAt = 0;
const STATE = {ok:['ok','Healthy'], check:['warn','Needs attention'], fault:['bad','Fault'], offline:['bad','Offline'], manual:['wait','Manual test']};
function summary(){
  const a = live ? active() : [];
  const issues = health ? health.sensors.filter(s => ['check','fault'].includes(s.state)).length : 0;
  const offline = !live || !live.online;
  const tile = (href, label, cls, value) => `<a href="#${href}"><p class="caption-2 muted">${label}</p><p class="title-3 ${cls}">${value}</p></a>`;
  $('summary').innerHTML =
    tile('alerts', 'Active alerts', offline ? 'warn' : a.length ? 'bad' : 'ok', offline ? 'Unknown' : a.length || 'None') +
    tile('system', 'Device', offline ? 'bad' : 'ok', offline ? 'Offline' : 'Online') +
    tile('health', 'Sensor health', offline || !health ? 'warn' : issues ? 'warn' : 'ok', offline ? 'Unknown' : !health ? 'Checking' : issues ? issues + ' to check' : 'Healthy') +
    tile('live', 'Last update', '', live?.lastUpdate ? clock(live.lastUpdate) : 'Never');
}
async function checkSensors(manual){
  healthAt = Date.now();
  if (manual) { $('check').disabled = true; $('checkNote').textContent = 'Checking sensors'; }
  try {
    const r = await fetch('/api/check');
    if (!r.ok) throw new Error();
    health = await r.json();
    $('healthList').innerHTML = health.sensors.map(s => `<article class="card"><span class="pill caption-3 ${STATE[s.state][0]}">${STATE[s.state][1]}</span><h3 class="title-3">${s.name}</h3><p class="body-6 muted">${s.detail}</p></article>`).join('');
    $('checkNote').textContent = `Checked at ${clock(health.checkedAt)} using ${health.samples} readings.`;
  } catch {
    health = null;
    $('healthList').innerHTML = '';
    $('checkNote').textContent = 'The check could not run. Make sure server.py is running.';
  }
  $('check').disabled = false;
  summary();
}
$('check').onclick = () => checkSensors(true);

/* ---------- alerts: popup, 30 s sound, vibration ---------- */
let audio = null, soundTimer = null, soundUntil = 0;
const seen = store.get();
const popup = $('popup');

async function enableSound(){
  try {
    audio = audio || new (window.AudioContext || window.webkitAudioContext)();
    await audio.resume();
  } catch {}
  const on = audio && audio.state === 'running';
  $('sound').innerHTML = ICONS.bell + (on ? 'Alert sound enabled' : 'Enable alert sound');
  return on;
}
$('sound').onclick = async () => { if (await enableSound()) beep(); };
// Browsers allow audio only after the user has interacted with the page
addEventListener('pointerdown', () => { if (!audio) enableSound(); }, {once:true});

function beep(){
  if (!audio || audio.state !== 'running') return;
  const o = audio.createOscillator(), g = audio.createGain(), t = audio.currentTime;
  o.type = 'square'; o.frequency.setValueAtTime(880, t); o.frequency.setValueAtTime(660, t + 0.25);
  g.gain.setValueAtTime(0.2, t); g.gain.setValueAtTime(0, t + 0.5);
  o.connect(g).connect(audio.destination); o.start(t); o.stop(t + 0.5);
}
function stopSound(){
  clearInterval(soundTimer); soundTimer = null;
  try { navigator.vibrate?.(0); } catch {}
}
function startSound(){
  stopSound();
  soundUntil = Date.now() + 30000;
  const tick = () => {
    if (Date.now() >= soundUntil) return stopSound();
    beep();
    try { navigator.vibrate?.([400, 200]); } catch {}
  };
  tick(); soundTimer = setInterval(tick, 700);
}
const key = e => `${e.boot}.${e.hazard}.${e.hseq}`;
function alerts(){
  const a = active();
  const fresh = a.filter(e => !seen.includes(key(e)));
  if (fresh.length) {
    fresh.forEach(e => seen.push(key(e)));
    store.set(seen);
    $('popNote').textContent = audio?.state === 'running' ? '' : 'Tap anywhere to allow sound.';
    if (!popup.open) popup.showModal();
    startSound();
  }
  if (popup.open) {
    $('popList').innerHTML = a.length ? a.map(e => `<div class="item bad"><div><p class="title-3">${e.name}</p><p class="caption-2 muted">${stamp(e.started)}</p></div><p class="body-5">${reading(e)}</p></div>`).join('')
      : '<p class="body-3">The hazard has cleared. Check the area before you continue.</p>';
    $('stop').textContent = a.length ? 'STOP ALERT' : 'Close';
    $('dismiss').hidden = !a.length;
  }
}
popup.addEventListener('pointerdown', async () => { if (audio?.state !== 'running' && await enableSound()) $('popNote').textContent = ''; });
popup.addEventListener('close', stopSound);
$('dismiss').onclick = () => popup.close();
$('stop').onclick = async () => {
  stopSound();
  const mask = active().reduce((m, e) => m | BIT(e.hazard), 0);   // only what is on screen
  if (!mask) return popup.close();
  const r = await post('/api/mute', {mask});
  if (r.ok) popup.close();
  else $('popNote').textContent = 'Dashboard sound stopped. ' + r.message + ' Use the button on the device.';
};

/* ---------- forms ---------- */
async function post(url, body){
  try {
    const r = await fetch(url, {method:'POST', headers:{'Content-Type':'application/json'}, body: JSON.stringify(body)});
    const j = await r.json();
    return {ok: r.ok, message: j.message};
  } catch { return {ok:false, message:'The server did not answer. Check that server.py is running.'}; }
}
function invalid(form, name, bad){ form.elements[name].setAttribute('aria-invalid', bad); return bad; }
async function submit(form, msg, url, body){
  const b = form.querySelector('button'); b.disabled = true;
  msg.textContent = 'Sending';
  const r = await post(url, body);
  msg.textContent = r.message;
  if (r.ok) msg.dataset.watch = '1';
  b.disabled = false;
}
$('wifiForm').onsubmit = e => {
  e.preventDefault();
  const f = e.target, ssid = f.elements.ssid.value, password = f.elements.password.value, pin = f.elements.pin.value;
  const bad = [invalid(f, 'ssid', !ssid.trim()), invalid(f, 'password', password.length > 0 && password.length < 8), invalid(f, 'pin', !/^\d{6}$/.test(pin))];
  if (bad.some(Boolean)) return $('wifiMsg').textContent = 'Enter a network name, a password of 8 or more characters (or none) and the 6 digit PIN.';
  submit(f, $('wifiMsg'), '/api/wifi', {ssid, password, pin});
  f.elements.password.value = '';
};
$('recalForm').onsubmit = e => {
  e.preventDefault();
  const f = e.target, pin = f.elements.pin.value;
  if (invalid(f, 'pin', !/^\d{6}$/.test(pin))) return $('recalMsg').textContent = 'Enter the 6 digit PIN.';
  submit(f, $('recalMsg'), '/api/recalibrate', {pin});
};

/* ---------- analytics ---------- */
const CHARTS = [
  {key:'temp', name:'Temperature', unit:'°C'}, {key:'hum', name:'Humidity', unit:'%'},
  {key:'mq2', name:'MQ2 gas and smoke', unit:'counts', base:'gasBase', lim:'limit'},
  {key:'mq3', name:'MQ3 alcohol and vapour', unit:'counts', base:'mq3Base', lim:'mq3Limit'},
  {key:'mq7', name:'MQ7 carbon monoxide', unit:'counts', base:'coBase', lim:'limit'},
  {key:'hazard', name:'Hazard detection history'}
];
$('charts').innerHTML = CHARTS.map(c => `<article class="card"><h3 class="title-3">${c.name}</h3><div class="chart" id="ch_${c.key}"><div class="skeleton"></div></div></article>`).join('');
const empty = t => `<div class="empty body-6">${t}</div>`;
const axisTime = ms => range === '7d' ? new Date(ms).toLocaleDateString('en-GB', {day:'numeric', month:'short'})
  : new Date(ms).toLocaleTimeString('en-GB', range === 'live' ? {} : {hour:'2-digit', minute:'2-digit'});
function xAxis(h, W, L){
  return [0, .5, 1].map((f, i) => `<text x="${L + f * (W - L - 8)}" y="196" text-anchor="${['start','middle','end'][i]}">${axisTime(h.start + f * (h.end - h.start))}</text>`).join('');
}
function lineChart(c){
  const box = $('ch_' + c.key), h = history_;
  const pts = h.points.filter(p => p[c.key] !== null);
  if (!pts.length) { box.innerHTML = empty(c.key === 'mq3' && live?.device?.mq3 === null ? 'The device is not sending MQ3 readings yet.' : 'No records in this period yet.'); return; }
  const W = Math.max(box.clientWidth, 240), L = 48, d = live?.device;
  const limit = c.key === 'temp' ? d?.tempLimit : c.base && d?.baseline ? d[c.base] + d[c.lim] : null;
  const peak = p => p[c.key + '_max'] ?? p[c.key];
  const vals = pts.flatMap(p => [p[c.key], peak(p)]).concat(limit ?? []);
  let lo = Math.min(...vals), hi = Math.max(...vals);
  const pad = Math.max((hi - lo) * .1, 1); lo -= pad; hi += pad;
  const x = t => L + Math.max(0, (t - h.start) / (h.end - h.start)) * (W - L - 8);
  const y = v => 172 - (v - lo) / (hi - lo) * 152;
  let path = '', prev = 0;
  pts.forEach(p => {
    const gap = !prev || p.t - prev > h.bucket * 2.5;       // never join across missing data
    path += `${gap ? 'M' : 'L'}${x(p.t).toFixed(1)} ${y(p[c.key]).toFixed(1)}`;
    if (gap) path += 'h0.1';
    prev = p.t;
  });
  const grid = [0,1,2,3].map(i => { const v = lo + (hi - lo) * i / 3;
    return `<path d="M${L} ${y(v)}H${W - 8}" stroke="#313131"/><text x="${L - 8}" y="${y(v) + 4}" text-anchor="end">${v.toFixed(0)}</text>`; }).join('');
  box.innerHTML = `<svg viewBox="0 0 ${W} 200" role="img" aria-label="${c.name} over time in ${c.unit}">
    <text x="0" y="12">${c.unit}</text>${grid}${xAxis(h, W, L)}
    ${limit == null ? '' : `<path d="M${L} ${y(limit)}H${W - 8}" stroke="#ff6b6b" stroke-dasharray="4 4"/>`}
    <path d="${path}" fill="none" stroke="#7cc4ff" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"/>
    <circle r="4" fill="#fff" opacity="0"/></svg>
    <div class="tip caption-5"></div>
    <div class="legend caption-5"><span><b></b>${h.range === 'live' ? 'Reading' : 'Average'}</span>${limit == null ? '' : '<span><b class="lim"></b>Danger limit now</span>'}</div>`;
  const svg = box.querySelector('svg'), tip = box.querySelector('.tip'), dot = box.querySelector('circle');
  const hide = () => { tip.style.opacity = 0; dot.setAttribute('opacity', 0); };
  svg.onpointerleave = hide;
  svg.onpointermove = svg.onpointerdown = ev => {
    const r = svg.getBoundingClientRect(), mx = (ev.clientX - r.left) * W / r.width;
    const p = pts.reduce((a, b) => Math.abs(x(b.t) - mx) < Math.abs(x(a.t) - mx) ? b : a);
    dot.setAttribute('cx', x(p.t)); dot.setAttribute('cy', y(p[c.key])); dot.setAttribute('opacity', 1);
    tip.innerHTML = `${stamp(p.t)}<br>${p[c.key].toFixed(1)} ${c.unit}${h.range === 'live' ? '' : `, highest ${peak(p).toFixed(1)}`}`;
    tip.style.opacity = 1;
    tip.style.transform = `translateX(${Math.max(0, Math.min(x(p.t) * r.width / W, r.width - tip.offsetWidth))}px)`;
  };
}
function hazardChart(){
  const box = $('ch_hazard'), h = history_;
  if (!h.events.length) { box.innerHTML = empty(h.points.length ? 'No hazard detected in the recorded part of this period.' : 'No records in this period yet.'); return; }
  const W = Math.max(box.clientWidth, 240), L = 80;
  const names = {flame:'Flame', co:'MQ7', gas:'MQ2', temp:'Heat', mq3:'MQ3'};
  const x = t => L + Math.min(1, Math.max(0, (t - h.start) / (h.end - h.start))) * (W - L - 8);
  box.innerHTML = `<svg viewBox="0 0 ${W} 200" role="img" aria-label="Hazard events over time">
    ${HZ.map((z, i) => `<text x="0" y="${28 + i * 32}">${names[z]}</text><path d="M${L} ${24 + i * 32}H${W - 8}" stroke="#313131"/>`).join('')}
    ${h.events.map(e => { const a = x(e.started), b = x(e.ended ?? h.end), i = HZ.indexOf(e.hazard);
      return `<rect x="${Math.min(a, W - 12)}" y="${16 + i * 32}" width="${Math.max(4, b - a)}" height="16" rx="4" fill="#ff6b6b"><title>${e.name}: ${stamp(e.started)} to ${e.ended ? stamp(e.ended) : 'now'}</title></rect>`; }).join('')}
    ${xAxis(h, W, L)}</svg><div class="legend caption-5"><span><b class="lim"></b>Hazard active</span></div>`;
}
function draw(){ if (!history_) return; CHARTS.forEach(c => c.key === 'hazard' ? hazardChart() : lineChart(c)); }
function ranges(){
  const age = history_?.oldest ? history_.end - history_.oldest : 0;
  const need = {'24h': 3600000, '7d': 86400000};
  document.querySelectorAll('.range').forEach(b => {
    const k = b.dataset.range;
    b.disabled = need[k] !== undefined && age < need[k] && k !== range;
    b.setAttribute('aria-pressed', k === range);
  });
  $('rangeNote').textContent = age < 86400000 ? 'Longer ranges unlock as more history is recorded.' : '';
}
let histBusy = false, histAt = 0;
async function loadHistory(force){
  const every = {live:2000, '1h':10000, '24h':60000, '7d':300000}[range];
  if (!force && (histBusy || Date.now() - histAt < every)) return;
  histBusy = true; histAt = Date.now();
  const asked = range;
  try {
    const r = await fetch('/api/history?range=' + asked);
    if (!r.ok) throw new Error();
    const h = await r.json();
    if (asked === range) { history_ = h; ranges(); if (!document.querySelector('.chart:hover')) draw(); }
  } catch {
    CHARTS.forEach(c => $('ch_' + c.key).innerHTML = empty('History could not be loaded. Check that the server is running. Trying again.'));
    histAt = 0;
  }
  histBusy = false;
}
document.querySelectorAll('.range').forEach(b => b.onclick = () => {
  range = b.dataset.range;
  $('csv').href = '/api/export.csv?range=' + range;
  $('report').href = '#';
$('report').removeAttribute('download');
$('report').onclick = e => { e.preventDefault(); window.print(); };
  ranges(); loadHistory(true);
});
$('report').href = '#';
$('report').removeAttribute('download');
$('report').onclick = e => { e.preventDefault(); window.print(); };
let resizeTimer;
addEventListener('resize', () => { clearTimeout(resizeTimer); resizeTimer = setTimeout(draw, 200); });

/* ---------- main loop ---------- */
async function poll(){
  try {
    const r = await fetch('/api/live', {signal: AbortSignal.timeout(4000)});
    if (!r.ok) throw new Error();
    live = await r.json();
    renderStatus(); renderCards(); alerts(); loadHistory(false); summary();
    if (Date.now() - healthAt > 10000) checkSensors(false);
  } catch {
    $('conn').textContent = 'Server offline'; $('conn').className = 'pill caption-3 bad';
    banner('bad', 'Cannot reach the AeroSync server. Values on screen are not current.');
    if (live) live.online = false;
    health = null; summary(); $('healthList').innerHTML = ''; $('checkNote').textContent = 'Server offline, so sensor health is unknown.';
    document.querySelectorAll('#cards .card').forEach(c => c.classList.add('stale'));
    document.querySelectorAll('#cards .pill').forEach(p => { p.textContent = 'Offline'; p.className = 'pill caption-3 wait'; });
    $('sys').innerHTML = rows([['Overall health', 'Server disconnected']]);
    $('wifiNow').innerHTML = rows([['Status', 'Unknown']]);
  }
  setTimeout(poll, 2000);
}
poll();
