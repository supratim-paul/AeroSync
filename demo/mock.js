/* GitHub Pages demo: replaces the ESP32 /api/* endpoints with simulated data. */
(() => {
  const BOOT = 'demo', START = Date.now() - 3 * 3600e3;
  const LIM = {limit: 300, mq3Limit: 300, tempLimit: 50}, BASE = {gas: 620, co: 480, mq3: 410};
  const HZ = ['flame', 'co', 'gas', 'temp', 'mq3'];
  const NAME = {flame: 'Flame', co: 'Carbon monoxide', gas: 'Gas and smoke', temp: 'High temperature', mq3: 'Alcohol vapour'};
  const UNIT = {flame: '', co: 'counts', gas: 'counts', temp: '°C', mq3: 'counts'};
  const active = {}, muted = {}, past = [];
  let seq = 0;
  const noise = (t, k) => { const s = Math.sin(t / 1000 * 12.9898 + k * 78.233) * 43758.5453; return s - Math.floor(s) - .5; };
  const at = (t, hz) => ({
    temp: +(27 + 2 * Math.sin(t / 9e5) + noise(t, 1) * .4 + (hz.temp ? 30 : 0)).toFixed(1),
    hum: +(55 + 4 * Math.cos(t / 12e5) + noise(t, 2)).toFixed(1),
    gas: Math.round(BASE.gas + 25 * Math.sin(t / 7e5) + noise(t, 3) * 20 + (hz.gas ? 500 : 0)),
    co: Math.round(BASE.co + 20 * Math.sin(t / 8e5) + noise(t, 4) * 15 + (hz.co ? 450 : 0)),
    mq3: Math.round(BASE.mq3 + 15 * Math.sin(t / 6e5) + noise(t, 5) * 12 + (hz.mq3 ? 450 : 0))
  });
  const events = now => [
    ...Object.entries(active).map(([h, s]) => ({hazard: h, name: NAME[h], started: s.t, ended: null, value: at(now, active)[h] ?? 1,
      peak: at(now, active)[h] ?? 1, silenced: muted[h] || 0, end_reason: null, boot: BOOT, hseq: s.n, unit: UNIT[h]})),
    ...past].slice(-20);
  const json = (b, status = 200) => Promise.resolve(new Response(JSON.stringify(b), {status, headers: {'Content-Type': 'application/json'}}));

  const live = () => {
    const now = Date.now(), v = at(now, active);
    const mask = HZ.reduce((m, h, i) => m | (active[h] ? 1 << i : 0), 0);
    const mm = HZ.reduce((m, h, i) => m | (muted[h] ? 1 << i : 0), 0);
    return {online: true, lastUpdate: now, serverTime: now, database: {ok: true, error: ''}, command: null, events: events(now),
      device: {boot: BOOT, seq: ++seq, temp: v.temp, hum: v.hum, co: v.co, gas: v.gas, mq3: v.mq3,
        coBase: BASE.co, gasBase: BASE.gas, mq3Base: BASE.mq3, baseline: true, ...LIM, flame: active.flame ? 1 : 0,
        mask, mutedMask: mm, hzSeq: HZ.map(h => active[h]?.n || 0), alert: !!mask, alertText: '', muted: !!mask && !(mask & ~mm),
        warmup: 0, uptime: Math.floor((now - START) / 1000), rssi: -54, ssid: 'Demo network', ip: '192.168.4.1'}};
  };
  const history = range => {
    const span = {live: 3e5, '1h': 36e5, '24h': 864e5, '7d': 6048e5}[range] || 36e5;
    const bucket = {live: 2e3, '1h': 3e4, '24h': 6e5, '7d': 36e5}[range] || 3e4;
    const end = Date.now(), start = end - span, points = [];
    for (let b = Math.ceil(start / bucket) * bucket; b <= end; b += bucket) {
      const v = at(b, {}); points.push({t: b, ...v, temp_max: v.temp + .3, mq2: v.gas, mq2_max: v.gas + 12, mq3_max: v.mq3 + 8, mq7: v.co, mq7_max: v.co + 10, flame: 0, n: 1});
    }
    return {range, start, end, bucket, oldest: start, points, events: events(end)};
  };
  const check = () => ({checkedAt: Date.now(), samples: 360, sensors: [
    {key: 'dht', name: 'DHT22 temperature and humidity', state: 'ok', detail: 'Temperature and humidity readings are responding.'},
    {key: 'mq2', name: 'MQ2 gas and smoke', state: 'ok', detail: 'Signal present.'},
    {key: 'mq3', name: 'MQ3 alcohol and vapour', state: 'ok', detail: 'Signal present.'},
    {key: 'mq7', name: 'MQ7 carbon monoxide', state: 'ok', detail: 'Signal present.'},
    {key: 'flame', name: 'Flame sensor', state: 'manual', detail: 'Cannot self-test; test carefully with a small flame.'}]});

  const realFetch = window.fetch.bind(window);
  window.fetch = (url, opt = {}) => {
    const u = String(url), path = u.split('?')[0].replace(/^.*\/api\//, '/api/');
    if (!path.startsWith('/api/')) return realFetch(url, opt);
    if (path === '/api/live') return json(live());
    if (path === '/api/history') return json(history(new URLSearchParams(u.split('?')[1]).get('range')));
    if (path === '/api/check') return json(check());
    if (path === '/api/mute') {
      const mask = JSON.parse(opt.body || '{}').mask | 0;
      HZ.forEach((h, i) => { if (mask & (1 << i) && active[h]) muted[h] = Date.now(); });
      return json({message: 'Alert silenced.'});
    }
    return json({message: 'Demo only: nothing was changed.'});
  };

  /* demo controls */
  const bar = document.createElement('div');
  bar.style.cssText = 'position:fixed;left:8px;bottom:8px;z-index:50;display:flex;gap:6px;flex-wrap:wrap;align-items:center;padding:8px 10px;border-radius:12px;background:#1c1c1c;border:1px solid #444;font:500 12px Poppins,sans-serif;color:#eee;max-width:calc(100vw - 16px)';
  bar.innerHTML = '<span>Demo data. Simulate:</span>' + HZ.map(h => `<button data-h="${h}" style="font:inherit;padding:4px 8px;border-radius:8px;border:1px solid #666;background:#2a2a2a;color:#eee;cursor:pointer">${NAME[h]}</button>`).join('');
  bar.onclick = e => {
    const h = e.target.dataset?.h; if (!h) return;
    if (active[h]) { const s = active[h]; past.push({hazard: h, name: NAME[h], started: s.t, ended: Date.now(), value: 0, peak: at(Date.now(), active)[h] ?? 1, silenced: muted[h] || 0, end_reason: 'cleared', boot: BOOT, hseq: s.n, unit: UNIT[h]}); delete active[h]; delete muted[h]; }
    else active[h] = {t: Date.now(), n: ++seq};
  };
  document.addEventListener('DOMContentLoaded', () => { document.body.appendChild(bar); const c = document.getElementById('csv'); if (c) c.hidden = true; });
})();
