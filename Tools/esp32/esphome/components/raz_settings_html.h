#pragma once
static const char RAZ_SETTINGS_HTML[] = R"settings_eof(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>RAZ Settings &amp; Serial Console</title>
<style>
  :root { --bg:#0f172a; --card:#1e293b; --accent:#38bdf8; --ok:#22c55e; --warn:#f59e0b; --purp:#a78bfa; --teal:#2dd4bf; --err:#ef4444; --txt:#f1f5f9; --mut:#94a3b8; }
  * { box-sizing:border-box; }
  body { font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--txt); margin:0; padding:12px; }
  .wrap { max-width:580px; margin:0 auto; }
  h1 { font-size:1.12rem; margin:0 0 10px; display:flex; justify-content:space-between; align-items:center; gap:6px; flex-wrap:wrap; }
  .badges { display:flex; gap:6px; align-items:center; }
  .badge { font-size:0.73rem; padding:4px 9px; border-radius:99px; background:#334155; font-weight:700; }
  .nav { display:flex; gap:8px; margin-bottom:10px; }
  .nav a { flex:1; text-align:center; text-decoration:none; padding:7px; border-radius:7px; background:#1e293b; border:1px solid #334155; color:var(--mut); font-size:0.78rem; font-weight:700; }
  .card { background:var(--card); border:1px solid #334155; border-radius:10px; padding:12px; margin-bottom:12px; }
  .card h2 { font-size:0.94rem; margin:0 0 8px; color:var(--accent); display:flex; justify-content:space-between; align-items:center; }
  .card.ser h2 { color:var(--purp); }
  .card.cfg h2 { color:var(--teal); }
  label { display:block; font-size:0.76rem; color:var(--mut); margin-bottom:3px; }
  input[type="text"], select { width:100%; padding:8px; border-radius:6px; border:1px solid #475569; background:#0f172a; color:var(--txt); font-family:monospace; margin-bottom:8px; font-size:0.84rem; }
  .row2 { display:grid; grid-template-columns:1fr 1fr; gap:8px; }
  .row4 { display:grid; grid-template-columns:1fr 1fr; gap:6px; }
  @media (min-width:480px) { .row4 { grid-template-columns:repeat(4, 1fr); } }
  .btn-row { display:flex; gap:8px; flex-wrap:wrap; margin-top:6px; }
  button { flex:1; min-width:96px; padding:9px 10px; border:none; border-radius:7px; font-weight:700; font-size:0.81rem; cursor:pointer; background:var(--accent); color:#0f172a; }
  button.ok { background:var(--ok); }
  button.teal { background:var(--teal); }
  button.purp { background:var(--purp); }
  button.warn { background:var(--warn); }
  button.err { background:var(--err); color:#fff; }
  button.sec { background:#475569; color:var(--txt); }
  button.mode-active { outline:2px solid #fff; box-shadow:0 0 0 2px var(--accent); }
  button:disabled { opacity:0.45; cursor:not-allowed; }
  .chips { display:flex; gap:6px; flex-wrap:wrap; margin:6px 0 8px; }
  .chip { padding:5px 9px; border-radius:99px; background:#0f172a; border:1px solid #475569; color:var(--txt); font-family:monospace; font-size:0.75rem; cursor:pointer; }
  .chip:hover { border-color:var(--accent); }
  .hint { font-size:0.76rem; color:var(--mut); margin-bottom:8px; line-height:1.35; }
  pre { background:#020617; padding:9px; border-radius:6px; font-size:0.74rem; max-height:210px; overflow:auto; margin:0; color:#cbd5e1; white-space:pre-wrap; word-break:break-word; }
</style>
</head>
<body>
<div class="wrap">
  <h1>
    RAZ Settings &amp; Serial
    <span class="badges">
      <span id="modeBadge" class="badge">SWD</span>
      <span id="vapeBadge" class="badge">Not Read</span>
    </span>
  </h1>

  <div class="nav">
    <a href="/">&larr; Main Flasher</a>
    <a href="/studio">Image Studio</a>
    <a href="/optics">Optics Lab</a>
  </div>

  <!-- 1. Bridge Mode & One-Click Remote Serial Launch -->
  <div class="card">
    <h2>1. Programmer Bridge Mode</h2>
    <div class="hint">Switches the ESP32-C6 pins immediately and syncs with Home Assistant.</div>
    <div class="row4">
      <button id="m_swd"    class="sec"  onclick="setBridgeMode('swd')">SWD</button>
      <button id="m_normal" class="sec"  onclick="setBridgeMode('normal')">Normal Serial</button>
      <button id="m_cc1"    class="sec"  onclick="setBridgeMode('cc1')">1-Wire CC1</button>
      <button id="m_cc2"    class="sec"  onclick="setBridgeMode('cc2')">1-Wire CC2</button>
    </div>
    <div class="hint" style="margin:10px 0 4px;">One-click remote test (writes vape flash flag &rarr; reboots vape &rarr; switches bridge &rarr; waits 5.5s for 2-Wire / 3.6s for 1-Wire &rarr; pings):</div>
    <div class="btn-row">
      <button class="teal" id="btnSyncRtc" onclick="syncVapeTime()">Sync Time Now</button>
      <button class="purp" id="btnAuto2w"  onclick="remoteSwitchAndTest('normal')">Boot Vape &rarr; 2-Wire</button>
      <button class="teal" id="btnAutoCc1" onclick="remoteSwitchAndTest('cc1')">Boot Vape &rarr; 1W CC1</button>
      <button class="teal" id="btnAutoCc2" onclick="remoteSwitchAndTest('cc2')">Boot Vape &rarr; 1W CC2</button>
    </div>
  </div>

  <!-- 2. Vape Persistent Settings (0x3FF000 SET1) -->
  <div class="card cfg">
    <h2>2. Vape Flash Settings (0x3FF000)</h2>
    <div id="cfgStatus" class="hint">Tap "Read From Vape" to inspect the current SET1 settings stored on the vape.</div>
    <div class="btn-row" style="margin-bottom:10px;">
      <button class="sec" id="btnReadCfg"  onclick="readVapeSettings()">Read From Vape</button>
      <button class="ok"  id="btnWriteCfg" onclick="writeVapeSettings()">Write &amp; Reboot Vape</button>
    </div>

    <div class="row2">
      <div>
        <label>Brightness</label>
        <select id="s_bright">
          <option value="1">10%</option><option value="2">20%</option>
          <option value="3">30%</option><option value="4">40%</option>
          <option value="5" selected>50%</option><option value="6">60%</option>
          <option value="7">70%</option><option value="8">80%</option>
          <option value="9">90%</option><option value="10">100%</option>
        </select>
      </div>
      <div>
        <label>Main Sleep Countdown</label>
        <select id="s_main_slp"></select>
      </div>
    </div>

    <div class="row2">
      <div>
        <label>Gallery Sleep Countdown</label>
        <select id="s_gal_slp"></select>
      </div>
      <div>
        <label>Serial Display Countdown</label>
        <select id="s_ser_slp"></select>
      </div>
    </div>

    <div class="row2">
      <div>
        <label>1-Wire Serial Auto-Detect (CC1/CC2)</label>
        <select id="s_onewire">
          <option value="0">OFF</option>
          <option value="1">ON (Auto CC1 / CC2)</option>
        </select>
      </div>
      <div>
        <label>2-Wire Normal Serial on Boot (after 5s)</label>
        <select id="s_boot2w">
          <option value="0">OFF (Stay SWD)</option>
          <option value="1">ON (Auto 2-Wire)</option>
        </select>
      </div>
    </div>

    <div class="row2">
      <div>
        <label>TV1 Default PWM (PA5)</label>
        <select id="s_tv1_pwm"></select>
      </div>
      <div>
        <label>TV2 Default PWM (PB8)</label>
        <select id="s_tv2_pwm"></select>
      </div>
    </div>
<div class="row2">
  <div>
    <label>TV1 (PA5) MIC Auto</label>
    <select id="s_tv1_auto">
      <option value="0">OFF</option>
      <option value="1">AUTO (MIC PA3)</option>
    </select>
  </div>
  <div>
    <label>TV2 (PB8) MIC Auto</label>
    <select id="s_tv2_auto">
      <option value="0">OFF</option>
      <option value="1">AUTO (MIC PA3)</option>
    </select>
  </div>
</div>

    <label>MOSFET PWM Frequency</label>
    <select id="s_pwm_freq">
      <option value="0">100 Hz</option>
      <option value="1">500 Hz</option>
      <option value="2" selected>1 kHz</option>
      <option value="3">5 kHz</option>
      <option value="4">10 kHz</option>
      <option value="5">20 kHz</option>
    </select>
  </div>

  <!-- 3. Local Serial Test Console -->
  <div class="card ser">
    <h2>3. Serial Test Console</h2>
    <div class="chips">
      <span class="chip" onclick="sendSerialCmd('!PING')">!PING</span>
      <span class="chip" onclick="sendSerialCmd('!STAT')">!STAT</span>
      <span class="chip" onclick="sendSerialCmd('!TIME')">!TIME</span>
      <span class="chip" onclick="sendSerialCmd('!MAIN')">!MAIN</span>
      <span class="chip" onclick="sendSerialCmd('!GALLERY')">!GALLERY</span>
      <span class="chip" onclick="sendSerialCmd('!WAKE')">!WAKE</span>
      <span class="chip" onclick="sendSerialCmd('!CLR 0000')">!CLR</span>
      <span class="chip" onclick="sendSerialCmd('!BL 50')">!BL 50</span>
      <span class="chip" onclick="sendSerialCmd('Hello from ESP32!')">Hello</span>
      <span class="chip" onclick="sendSerialCmd('!SWD')">!SWD</span>

    </div>
    <div class="row2" style="grid-template-columns:1fr auto;align-items:center;">
      <input type="text" id="serInput" placeholder="Type message or !RPC command..." style="margin-bottom:0;"
             onkeydown="if(event.key==='Enter') sendSerialInput()">
      <button class="purp" id="btnSendSer" onclick="sendSerialInput()" style="flex:0 0 auto;">Send</button>
    </div>
  </div>

  <div class="card">
    <h2>Console &amp; Log</h2>
    <pre id="logBox">Ready.</pre>
  </div>
</div>

<script>
const SETTINGS_ADDR  = 0x3FF000;
const SETTINGS_MAGIC = 0x31544553; // "SET1"
const SLEEP_SECS     = [10, 15, 20, 25, 30, 35, 40, 45, 50, 60];
let currentBridgeCode = 0; // 0=SWD, 1=Normal, 2=CC1, 3=CC2
let lastRawSector = null;

function log(msg) {
  const b = document.getElementById('logBox');
  b.textContent = `[${new Date().toLocaleTimeString()}] ${msg}\n` + b.textContent;
}

function populateDropdowns() {
  ['s_main_slp', 's_gal_slp', 's_ser_slp'].forEach(id => {
    const sel = document.getElementById(id);
    SLEEP_SECS.forEach((s, idx) => {
      const o = document.createElement('option');
      o.value = String(idx);
      o.textContent = `${s} sec`;
      sel.appendChild(o);
    });
    const inf = document.createElement('option');
    inf.value = '10';
    inf.textContent = '∞ (Never)';
    sel.appendChild(inf);
  });
  document.getElementById('s_main_slp').value = '0';
  document.getElementById('s_gal_slp').value  = '2';
  document.getElementById('s_ser_slp').value  = '10';

  ['s_tv1_pwm', 's_tv2_pwm'].forEach(id => {
    const sel = document.getElementById(id);
    for (let i = 1; i <= 10; i++) {
      const o = document.createElement('option');
      o.value = String(i);
      o.textContent = `${i * 10}%`;
      sel.appendChild(o);
    }
    sel.value = '2';
  });
}

function updateModeUI(modeName, code) {
  currentBridgeCode = code;
  const mb = document.getElementById('modeBadge');
  mb.textContent = modeName;
  mb.style.background = (code === 0) ? '#1e40af' : '#6d28d9';

  const map = ['m_swd', 'm_normal', 'm_cc1', 'm_cc2'];
  map.forEach((id, idx) => {
    document.getElementById(id).classList.toggle('mode-active', idx === code);
  });
}

async function refreshBridgeMode() {
  try {
    const r = await fetch('/api/bridge_mode');
    const j = await r.json();
    updateModeUI(j.mode, j.code);
  } catch (e) {
    log(`Bridge status error: ${e.message}`);
  }
}

async function setBridgeMode(modeKey) {
  try {
    const r = await fetch(`/api/bridge_mode?mode=${modeKey}`, { method: 'POST' });
    const j = await r.json();
    if (!r.ok || !j.ok) throw new Error(JSON.stringify(j));
    updateModeUI(j.mode, j.code);
    log(`Bridge switched -> ${j.mode} (${j.baud} baud)`);
    return true;
  } catch (e) {
    log(`Mode switch error: ${e.message}`);
    return false;
  }
}

async function ensureSwdForSpi() {
  if (currentBridgeCode !== 0) {
    log('Leaving serial mode (!SWD) before reading/writing flash...');
    await setBridgeMode('swd');
    await new Promise(res => setTimeout(res, 150));
  }
}

async function spiInit() {
  for (let attempt = 1; attempt <= 2; attempt++) {
    const r = await fetch('/api/spi_init', { method: 'POST' });
    const j = await r.json();
    if (r.ok && j.ok) return j;
    if (attempt < 2) await new Promise(res => setTimeout(res, 250));
    else throw new Error(`SPI loader failed (JEDEC=${j.jedec || 'NONE'})`);
  }
}

async function spiFinish() {
  try { await fetch('/api/spi_finish', { method: 'POST' }); } catch (_) {}
}

function loadStructIntoForm(sec) {
  const dv = new DataView(sec.buffer, sec.byteOffset, sec.byteLength);
  const magic = dv.getUint32(0, true);
  const ver   = dv.getUint16(4, true);
const autoMask = dv.getUint8(15);

  if (magic !== SETTINGS_MAGIC || ver !== 1) {
    document.getElementById('cfgStatus').textContent =
      'No saved SET1 block found at 0x3FF000 yet — showing defaults. Tap "Write & Reboot Vape" to save.';
    document.getElementById('vapeBadge').textContent = 'Defaults';
    document.getElementById('vapeBadge').style.background = '#92400e';
    return false;
  }

  document.getElementById('s_bright').value   = String(Math.min(10, Math.max(1, dv.getUint8(6))));
  document.getElementById('s_main_slp').value = String(Math.min(10, dv.getUint8(7)));
  document.getElementById('s_gal_slp').value  = String(Math.min(10, dv.getUint8(8)));
  document.getElementById('s_ser_slp').value  = String(Math.min(10, dv.getUint8(9)));
  document.getElementById('s_onewire').value  = String(dv.getUint8(10) ? 1 : 0);
  document.getElementById('s_tv1_pwm').value  = String(Math.min(10, Math.max(1, dv.getUint8(11))));
  document.getElementById('s_tv2_pwm').value  = String(Math.min(10, Math.max(1, dv.getUint8(12))));
  document.getElementById('s_pwm_freq').value = String(Math.min(5, dv.getUint8(13)));
  document.getElementById('s_boot2w').value   = String(dv.getUint8(14) ? 1 : 0);
  document.getElementById('s_tv1_auto').value = (autoMask !== 0xFF && (autoMask & 1)) ? '1' : '0';
  document.getElementById('s_tv2_auto').value = (autoMask !== 0xFF && (autoMask & 2)) ? '1' : '0';

  document.getElementById('cfgStatus').textContent =
    `Loaded SET1 v${ver} from 0x3FF000 (1W=${dv.getUint8(10)?'ON':'OFF'}, 2W-Boot=${dv.getUint8(14)?'ON':'OFF'}).`;
  document.getElementById('vapeBadge').textContent = 'Synced';
  document.getElementById('vapeBadge').style.background = '#166534';
  return true;
}

function buildSectorFromForm() {
  const sec = new Uint8Array(4096);
  sec.fill(0xFF);
  const dv = new DataView(sec.buffer);
const autoMask = (parseInt(document.getElementById('s_tv1_auto').value, 10) ? 1 : 0) |
                 (parseInt(document.getElementById('s_tv2_auto').value, 10) ? 2 : 0);

  dv.setUint32(0, SETTINGS_MAGIC, true);
  dv.setUint16(4, 1, true);
  dv.setUint8(6,  parseInt(document.getElementById('s_bright').value, 10));
  dv.setUint8(7,  parseInt(document.getElementById('s_main_slp').value, 10));
  dv.setUint8(8,  parseInt(document.getElementById('s_gal_slp').value, 10));
  dv.setUint8(9,  parseInt(document.getElementById('s_ser_slp').value, 10));
  dv.setUint8(10, parseInt(document.getElementById('s_onewire').value, 10));
  dv.setUint8(11, parseInt(document.getElementById('s_tv1_pwm').value, 10));
  dv.setUint8(12, parseInt(document.getElementById('s_tv2_pwm').value, 10));
  dv.setUint8(13, parseInt(document.getElementById('s_pwm_freq').value, 10));
  dv.setUint8(14, parseInt(document.getElementById('s_boot2w').value, 10));
  dv.setUint8(15, autoMask);
  return sec;
}

async function readVapeSettings() {
  const btn = document.getElementById('btnReadCfg');
  btn.disabled = true;
  let active = false;
  try {
    await ensureSwdForSpi();
    const j = await spiInit();
    active = true;
    const r = await fetch(`/api/spi_read_sector?addr=${SETTINGS_ADDR}`);
    if (!r.ok) throw new Error(`HTTP ${r.status}: ${await r.text()}`);
    lastRawSector = new Uint8Array(await r.arrayBuffer());
    await spiFinish();
    active = false;

    const found = loadStructIntoForm(lastRawSector);
    log(`Read 0x3FF000 OK (JEDEC=${j.jedec}, SET1=${found ? 'valid' : 'empty/defaults'}).`);
    return true;
  } catch (e) {
    log(`Read settings error: ${e.message}`);
    document.getElementById('vapeBadge').textContent = 'Error';
    document.getElementById('vapeBadge').style.background = '#991b1b';
    return false;
  } finally {
    if (active) await spiFinish();
    btn.disabled = false;
  }
}

async function writeVapeSettings() {
  const btn = document.getElementById('btnWriteCfg');
  btn.disabled = true;
  let active = false;
  try {
    await ensureSwdForSpi();
    const j = await spiInit();
    active = true;
    const sec = buildSectorFromForm();
    const r = await fetch(`/api/spi_write_sector?addr=${SETTINGS_ADDR}`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/octet-stream' },
      body: sec
    });
    if (!r.ok) throw new Error(`HTTP ${r.status}: ${await r.text()}`);
    await spiFinish();
    active = false;

    document.getElementById('vapeBadge').textContent = 'Saved';
    document.getElementById('vapeBadge').style.background = '#166534';
    log(`Saved SET1 to 0x3FF000 (JEDEC=${j.jedec}) and rebooted vape.`);
    return true;
  } catch (e) {
    log(`Write settings error: ${e.message}`);
    return false;
  } finally {
    if (active) await spiFinish();
    btn.disabled = false;
  }
}

async function remoteSwitchAndTest(targetMode) {
  const btns = ['btnAuto2w', 'btnAutoCc1', 'btnAutoCc2'].map(id => document.getElementById(id));
  btns.forEach(b => b.disabled = true);
  try {
    if (!lastRawSector) {
      await readVapeSettings();
    }
    if (targetMode === 'normal') {
      document.getElementById('s_onewire').value = '0';
      document.getElementById('s_boot2w').value  = '1';
    } else {
      document.getElementById('s_onewire').value = '1';
      document.getElementById('s_boot2w').value  = '0';
    }
    const ok = await writeVapeSettings();
    if (!ok) return;

    // Immediately switch ESP32-C6 bridge so CC pins present the right idle state after reboot
    await setBridgeMode(targetMode);
    const waitMs = (targetMode === 'normal') ? 5500 : 3600;
    log(`Waiting ${(waitMs / 1000).toFixed(1)}s for vape SWD boot guard to hand off to serial...`);
    await new Promise(res => setTimeout(res, waitMs));
    await sendSerialCmd('!PING');
  } finally {
    btns.forEach(b => b.disabled = false);
  }
}

async function syncVapeTime() {
  const btn = document.getElementById('btnSyncRtc');
  btn.disabled = true;
  try {
    const n  = new Date();
    const y  = n.getFullYear() % 100;
    const mo = n.getMonth() + 1;
    const d  = n.getDate();
    const h  = n.getHours();
    const mi = n.getMinutes();
    const s  = n.getSeconds();
    const wd = n.getDay() === 0 ? 7 : n.getDay();
    const q  = `y=${y}&mo=${mo}&d=${d}&h=${h}&mi=${mi}&s=${s}&wd=${wd}`;
    const r  = await fetch(`/api/rtc_sync?${q}`, { method: 'POST' });
    const j  = await r.json();
    if (!r.ok || !j.ok) throw new Error(JSON.stringify(j));
    log(`RTC synced -> ${j.time} (via ${j.via}, mb=${j.addr})`);
  } catch (e) {
    log(`RTC sync error: ${e.message}`);
  } finally {
    btn.disabled = false;
  }
}



async function sendSerialCmd(cmd) {
  if (!cmd) return;
  const btn = document.getElementById('btnSendSer');
  btn.disabled = true;
  try {
    log(`TX > ${cmd}`);
    const r = await fetch('/api/serial_send', {
      method: 'POST',
      headers: { 'Content-Type': 'text/plain' },
      body: cmd
    });
    const j = await r.json();
    if (!r.ok || !j.ok) {
      log(`TX ERR: ${j.error || r.status}`);
      return;
    }
    if (j.replies && j.replies.length > 0) {
      j.replies.forEach(line => log(`RX < ${line}`));
    } else {
      log('(no reply within 200ms)');
    }
  } catch (e) {
    log(`Serial error: ${e.message}`);
  } finally {
    btn.disabled = false;
  }
}

function sendSerialInput() {
  const inp = document.getElementById('serInput');
  const val = inp.value.trim();
  if (!val) return;
  inp.value = '';
  sendSerialCmd(val);
}

// Poll unsolicited RX lines every 1s while in 2-wire serial mode
setInterval(async () => {
  if (currentBridgeCode !== 1) return;
  try {
    const r = await fetch('/api/serial_rx');
    const j = await r.json();
    if (j.lines && j.lines.length > 0) {
      j.lines.forEach(line => log(`RX < ${line}`));
    }
  } catch (_) {}
}, 1000);

populateDropdowns();
refreshBridgeMode();
</script>
</body>
</html>
)settings_eof";
