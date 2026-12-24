#pragma once
static const char RAZ_STUDIO_HTML[] = R"studio_eof(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1">
<title>RAZ Image &amp; Animation Studio v3</title>
<style>
  :root { --bg:#0f172a; --card:#1e293b; --accent:#38bdf8; --ok:#22c55e; --warn:#f59e0b; --purp:#a78bfa; --teal:#2dd4bf; --err:#ef4444; --txt:#f1f5f9; --mut:#94a3b8; }
  * { box-sizing:border-box; }
  body { font-family:system-ui,-apple-system,sans-serif; background:var(--bg); color:var(--txt); margin:0; padding:12px; }
  .wrap { max-width:580px; margin:0 auto; }
  h1 { font-size:1.12rem; margin:0 0 10px; display:flex; justify-content:space-between; align-items:center; gap:6px; flex-wrap:wrap; }
  .badges { display:flex; gap:6px; }
  .badge { font-size:0.73rem; padding:4px 9px; border-radius:99px; background:#334155; font-weight:700; }
  .card { background:var(--card); border:1px solid #334155; border-radius:10px; padding:12px; margin-bottom:12px; }
  .card h2 { font-size:0.94rem; margin:0 0 8px; color:var(--accent); display:flex; justify-content:space-between; align-items:center; }
  .card.work h2 { color:var(--teal); }
  .card.gal h2 { color:var(--purp); }
  .tabs { display:grid; grid-template-columns:1fr 1fr; gap:8px; margin-bottom:12px; }
  .tab { padding:10px; border:1px solid #334155; border-radius:8px; background:#1e293b; color:var(--mut); font-weight:700; cursor:pointer; text-align:center; font-size:0.86rem; }
  .tab.active { background:var(--accent); color:#0f172a; border-color:var(--accent); }
  .tab.active.purp { background:var(--purp); border-color:var(--purp); }
  .pills { display:flex; gap:6px; flex-wrap:wrap; margin:6px 0 8px; }
  .pill { padding:5px 10px; border-radius:99px; border:1px solid #475569; background:#0f172a; color:var(--mut); font-size:0.75rem; font-weight:700; cursor:pointer; }
  .pill.active { background:var(--accent); color:#0f172a; border-color:var(--accent); }
  label { display:block; font-size:0.76rem; color:var(--mut); margin-bottom:3px; }
  input[type="text"], input[type="number"], select { width:100%; padding:8px; border-radius:6px; border:1px solid #475569; background:#0f172a; color:var(--txt); font-family:monospace; margin-bottom:8px; font-size:0.83rem; }
  input[type="file"] { width:100%; padding:6px; border-radius:6px; border:1px dashed #475569; background:#0f172a; color:var(--txt); margin-bottom:8px; font-size:0.82rem; }
  input[type="range"] { width:100%; margin:2px 0 8px; accent-color:var(--accent); }
  .chk-row { display:flex; align-items:center; gap:7px; font-size:0.78rem; color:var(--mut); margin:6px 0 2px; }
  .chk-row input { width:auto; margin:0; accent-color:var(--teal); }
  .row2 { display:grid; grid-template-columns:1fr 1fr; gap:8px; }
  .row3 { display:grid; grid-template-columns:1fr 1fr 1fr; gap:8px; }
  .btn-row { display:flex; gap:8px; flex-wrap:wrap; margin-top:6px; }
  button { flex:1; min-width:100px; padding:9px 10px; border:none; border-radius:7px; font-weight:700; font-size:0.82rem; cursor:pointer; background:var(--accent); color:#0f172a; }
  button.ok { background:var(--ok); }
  button.teal { background:var(--teal); }
  button.purp { background:var(--purp); }
  button.warn { background:var(--warn); }
  button.err { background:var(--err); color:#fff; }
  button.sec { background:#475569; color:var(--txt); }
  button:disabled { opacity:0.45; cursor:not-allowed; }
  .preview-wrap { display:flex; flex-direction:column; align-items:center; background:#020617; border-radius:8px; padding:10px; border:1px solid #334155; margin-bottom:10px; }
  canvas { image-rendering:pixelated; border:1px solid #475569; background:#000; max-width:100%; }
  .thumb-grid { display:grid; grid-template-columns:repeat(auto-fill, minmax(66px, 1fr)); gap:6px; max-height:220px; overflow-y:auto; padding:6px; background:#020617; border:1px solid #334155; border-radius:8px; margin-top:6px; }
  .thumb { display:flex; flex-direction:column; align-items:center; gap:3px; padding:4px; border-radius:6px; border:2px solid #1e293b; background:#0f172a; cursor:pointer; text-align:center; }
  .thumb.selected { border-color:var(--accent); background:#172554; }
  .thumb.edited { border-color:var(--ok); }
  .thumb canvas { max-width:54px; max-height:54px; border:none; }
  .thumb-lbl { font-size:0.63rem; color:var(--mut); line-height:1.15; word-break:break-word; }
  .bar-bg { width:100%; height:11px; background:#0f172a; border-radius:6px; overflow:hidden; margin:8px 0 2px; border:1px solid #334155; }
  .bar-fill { height:100%; width:0%; background:var(--ok); transition:width 0.1s; }
  .item { display:flex; align-items:center; justify-content:space-between; gap:8px; background:#0f172a; border:1px solid #334155; border-radius:7px; padding:8px; margin-bottom:6px; font-size:0.82rem; }
  .item-meta { color:var(--mut); font-size:0.73rem; font-family:monospace; }
  .item button { flex:0 0 auto; min-width:auto; padding:5px 8px; font-size:0.75rem; }
  .hint { font-size:0.76rem; color:var(--mut); margin-bottom:8px; line-height:1.35; }
  pre { background:#020617; padding:9px; border-radius:6px; font-size:0.74rem; max-height:170px; overflow:auto; margin:0; color:var(--mut); white-space:pre-wrap; word-break:break-word; }
  .hidden { display:none !important; }
</style>
</head>
<body>
<div class="wrap">
  <h1>
    RAZ Studio v3
    <span class="badges">
      <span id="layoutBadge" class="badge">XD0011V5</span>
      <span id="espBadge" class="badge">Offline</span>
    </span>
  </h1>

  <!-- ESP32-C6 Bridge Connection -->
  <div class="card">
    <label>ESP32-C6 Bridge URL (Port 8080)</label>
    <div class="row2" style="grid-template-columns:1fr auto;align-items:center;">
      <input type="text" id="espUrl" value="http://192.168.1.50:8080" style="margin-bottom:0;">
      <button class="sec" id="btnDetect" onclick="detectConnectedVape()" style="flex:0 0 auto;">Detect Vape</button>
    </div>
  </div>

  <!-- Working 4 MB SPI Flash Image Manager -->
  <div class="card work">
    <h2>Working 4 MB SPI Flash Image</h2>
    <div id="workStatus" class="hint">No base .bin loaded — load a stock .bin to visually browse &amp; edit all icons/animations offline, or flash slots directly to a vape.</div>
    <input type="file" id="workBinFile" accept=".bin,.binF" class="hidden" onchange="loadWorkingBinFile(this.files[0])">
    <input type="file" id="manifestFile" accept=".json" class="hidden" onchange="importManifestFile(this.files[0])">
    <div class="btn-row">
      <button class="sec" onclick="document.getElementById('workBinFile').click()">Load Base .bin</button>
      <button class="sec" id="btnPullWork" onclick="pullWorkingBinFromVape()">Pull From Vape</button>
      <button class="teal" id="btnSaveWork" onclick="saveWorkingBin()" disabled>Save Full .bin</button>
    </div>
    <div class="btn-row">
      <button class="ok" id="btnFlashDirty" onclick="flashWorkingBin(true)" disabled>Flash Edited Only</button>
      <button class="warn" id="btnFlashFull" onclick="flashWorkingBin(false)" disabled>Flash Full .bin &rarr; Vape</button>
    </div>
    <label class="chk-row">
      <input type="checkbox" id="chkPreserveSettings" checked>
      Preserve target vape's SET1 settings sector (0x3FF000) during Full Flash
    </label>
    <div class="bar-bg"><div id="progBar" class="bar-fill"></div></div>
  </div>

  <!-- Mode Tabs -->
  <div class="tabs">
    <div id="tabStock" class="tab active" onclick="setMode('stock')">Stock Asset Patcher</div>
    <div id="tabGallery" class="tab" onclick="setMode('gallery')">Custom Gallery (GRAZ)</div>
  </div>

  <!-- Stock Layout, Filter & Visual Icon/Asset Selector -->
  <div id="stockPanel" class="card">
    <h2>1. Firmware Variant &amp; Asset Picker</h2>
    <div class="row2">
      <div>
        <label>Firmware Layout (Auto-Detected)</label>
        <select id="layoutSelect" onchange="onLayoutChange()">
          <option value="v5">XD0011V5 (38 slots)</option>
          <option value="v9">XD0011V9 (40 slots)</option>
          <option value="v9_nohdr">V9 No-Header / NY Mint (38 slots)</option>
          <option value="old_nohdr">Older No-Header / 54f (41 slots)</option>
        </select>
      </div>
      <div>
        <label>Custom Manifest</label>
        <button class="sec" onclick="document.getElementById('manifestFile').click()" style="width:100%;">Import manifest.json</button>
      </div>
    </div>

    <div class="pills">
      <span class="pill active" id="flt_all"   onclick="setSlotFilter('all')">All</span>
      <span class="pill"        id="flt_main"  onclick="setSlotFilter('main')">BGs &amp; Anims</span>
      <span class="pill"        id="flt_icons" onclick="setSlotFilter('icons')">Static Icons</span>
      <span class="pill"        id="flt_small" onclick="setSlotFilter('small')">Theme / Digits</span>
    </div>

    <label>Selected Asset Slot</label>
    <select id="stockSlot" onchange="onSlotChange(true)"></select>

    <div class="btn-row">
      <button class="sec" id="btnPreviewSlot" onclick="previewExistingSlot()" disabled>Preview Slot From .bin</button>
      <button class="sec" id="btnSaveSlotPng" onclick="saveExistingSlotPng()" disabled>Save Slot PNG</button>
    </div>

    <div id="thumbWrap" class="hidden">
      <div class="hint" style="margin:8px 0 2px;">Tap any thumbnail from your loaded .bin to select it (green border = edited):</div>
      <div id="thumbGrid" class="thumb-grid"></div>
    </div>
  </div>

  <!-- Media Editor & RGB565 Live Preview -->
  <div class="card">
    <h2>2. Load Replacement Photo / Video &amp; Adjust</h2>
    <input type="file" id="mediaFile" accept="image/*,video/*" onchange="loadMedia(this.files[0])">

    <div class="preview-wrap">
      <canvas id="previewCanvas" width="128" height="160" style="width:192px;height:240px;"></canvas>
      <div id="previewInfo" class="hint" style="margin:6px 0 0;">128×160 • Big-Endian RGB565 Preview</div>
    </div>

    <div class="row3">
      <div>
        <label>Fit Mode</label>
        <select id="fitMode" onchange="renderPreview()">
          <option value="cover">Cover (Crop)</option>
          <option value="contain">Contain (Fit)</option>
          <option value="stretch">Stretch</option>
        </select>
      </div>
      <div>
        <label>Rotate</label>
        <select id="rotDeg" onchange="renderPreview()">
          <option value="0">0°</option>
          <option value="90">90°</option>
          <option value="180">180°</option>
          <option value="270">270°</option>
        </select>
      </div>
      <div>
        <label>Zoom (<span id="zoomVal">1.00</span>×)</label>
        <input type="range" id="zoom" min="0.5" max="3.0" step="0.05" value="1.0" oninput="renderPreview()">
      </div>
    </div>

    <div class="row2">
      <div>
        <label>Pan X (<span id="panXVal">0</span>)</label>
        <input type="range" id="panX" min="-100" max="100" step="1" value="0" oninput="renderPreview()">
      </div>
      <div>
        <label>Pan Y (<span id="panYVal">0</span>)</label>
        <input type="range" id="panY" min="-100" max="100" step="1" value="0" oninput="renderPreview()">
      </div>
    </div>

    <div class="row2">
      <div>
        <label>Brightness (<span id="briVal">100</span>%)</label>
        <input type="range" id="bri" min="40" max="180" step="2" value="100" oninput="renderPreview()">
      </div>
      <div>
        <label>Contrast (<span id="conVal">100</span>%)</label>
        <input type="range" id="con" min="50" max="180" step="2" value="100" oninput="renderPreview()">
      </div>
    </div>

    <!-- Video / Animation Controls -->
    <div id="videoControls" class="hidden" style="border-top:1px solid #334155;padding-top:8px;margin-top:4px;">
      <div class="row3">
        <div>
          <label>Start (sec)</label>
          <input type="number" id="vidStart" value="0" step="0.1" min="0" onchange="seekPreview()">
        </div>
        <div>
          <label>End (sec)</label>
          <input type="number" id="vidEnd" value="2.0" step="0.1" min="0.1">
        </div>
        <div>
          <label>Frames</label>
          <input type="number" id="vidFrames" value="42" min="1" max="100">
        </div>
      </div>
      <div id="galleryDelayRow" class="hidden">
        <label>Frame Delay (ms) — 50ms = 20 FPS, 33ms = 30 FPS</label>
        <input type="number" id="galDelayMs" value="50" min="15" max="1000">
      </div>
    </div>

    <!-- Stock Action Buttons -->
    <div id="stockActions" class="btn-row">
      <button class="teal" id="btnApplyWork" onclick="applySlotToWorkingBin()">Apply to Working .bin</button>
      <button class="ok" id="btnFlashStock" onclick="flashStockSlotDirect()">Flash Slot Direct (RMW)</button>
      <button class="sec" onclick="exportCurrentSlotBin()">Export Slot .bin</button>
    </div>

    <!-- Gallery Add Button -->
    <div id="galleryAddActions" class="btn-row hidden">
      <button class="purp" id="btnAddGallery" onclick="addToGallery()">+ Add to Gallery Playlist</button>
    </div>
  </div>

  <!-- Custom Gallery Playlist & TOC Flasher -->
  <div id="galleryPanel" class="card gal hidden">
    <h2>3. Gallery Playlist &amp; TOC (0x3FE000)</h2>
    <div id="galUsage" class="hint">0 / 102 full-screen frames used (0 KB / 4088 KB)</div>
    <div id="galList"></div>
    <div class="btn-row">
      <button class="ok" id="btnFlashGallery" onclick="flashGalleryAll()">Flash Gallery &rarr; Vape</button>
      <button class="teal" id="btnSaveGalleryBin" onclick="saveGalleryAs4MBBin()">Save 4MB Gallery .bin</button>
      <button class="sec" onclick="clearGallery()">Clear</button>
    </div>
  </div>

  <div class="card">
    <h2>Log</h2>
    <pre id="logBox">Ready. Load a base 4MB .bin to browse &amp; edit all icons/animations offline, or tap Detect Vape.</pre>
  </div>
</div>

<video id="srcVideo" muted playsinline class="hidden"></video>

<script>
const FLASH_SIZE       = 4 * 1024 * 1024;
const SECTOR_SIZE      = 4096;
const GALLERY_TOC_ADDR     = 0x3FE000;
const SETTINGS_SECTOR_ADDR = 0x3FF000;
const GALLERY_MAGIC    = 0x5A415247; // "GRAZ"

function mkRange(idPre, namePre, startAddr, count, step, w, h, group, frames = 1) {
  const arr = [];
  for (let i = 0; i < count; i++) {
    const num = String(i).padStart(2, '0');
    arr.push({ id: `${idPre}_${num}`, name: `${namePre} #${num}`, addr: startAddr + i * step, w, h, frames, group });
  }
  return arr;
}

// Verified exact asset tables from all 10 extracted flavor manifests
const LAYOUTS = {
  v5: {
    label: "XD0011V5",
    slots: [
      { id:"norm_bg",    name:"Normal Background",  addr:0x000008, w:128, h:160, frames:1,  group:"main" },
      { id:"boost_bg",   name:"Boost Background",   addr:0x00A008, w:128, h:160, frames:1,  group:"main" },
      { id:"norm_ban",   name:"Normal Idle Banner", addr:0x026A68, w:128, h:35,  frames:32, group:"main" },
      { id:"boost_ban",  name:"Boost Idle Banner",  addr:0x06CA68, w:128, h:35,  frames:32, group:"main" },
      { id:"norm_anim",  name:"Normal Puff Anim",   addr:0x0B2A68, w:128, h:160, frames:42, group:"main" },
      { id:"boost_anim", name:"Boost Puff Anim",    addr:0x256A68, w:128, h:160, frames:42, group:"main" },
      ...mkRange("mode",  "Mode Icon",         0x0204E8, 2,  0x2E40, 74, 80, "icons"),
      ...mkRange("batt",  "Batt Icon",         0x014008, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("juice", "E-Juice Icon",      0x01A278, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("theme", "Theme Icon",        0x026168, 2,  0x0480, 24, 24, "small")
    ]
  },
  v9: {
    label: "XD0011V9",
    slots: [
      { id:"norm_bg",    name:"Normal Background",  addr:0x000008, w:128, h:160, frames:1,  group:"main" },
      { id:"boost_bg",   name:"Boost Background",   addr:0x00A008, w:128, h:160, frames:1,  group:"main" },
      { id:"norm_ban",   name:"Normal Idle Banner", addr:0x026A68, w:118, h:32,  frames:32, group:"main" },
      { id:"boost_ban",  name:"Boost Idle Banner",  addr:0x061A68, w:118, h:32,  frames:32, group:"main" },
      { id:"norm_anim",  name:"Normal Puff Anim",   addr:0x09CA68, w:128, h:160, frames:42, group:"main" },
      { id:"boost_anim", name:"Boost Puff Anim",    addr:0x240A68, w:128, h:160, frames:42, group:"main" },
      ...mkRange("mode",  "Mode Icon",         0x0204E8, 2,  0x2E40, 74, 80, "icons"),
      ...mkRange("batt",  "Batt Icon",         0x014008, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("juice", "E-Juice Icon",      0x01A278, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("theme", "Status/Theme Icon", 0x3E4A68, 4,  0x0480, 24, 24, "small")
    ]
  },
  v9_nohdr: {
    label: "V9 No-Hdr",
    slots: [
      { id:"norm_bg",    name:"Normal Background",  addr:0x000000, w:128, h:160, frames:1,  group:"main" },
      { id:"boost_bg",   name:"Boost Background",   addr:0x00A000, w:128, h:160, frames:1,  group:"main" },
      { id:"norm_ban",   name:"Normal Idle Banner", addr:0x026A60, w:118, h:32,  frames:32, group:"main" },
      { id:"boost_ban",  name:"Boost Idle Banner",  addr:0x061A60, w:118, h:32,  frames:32, group:"main" },
      { id:"norm_anim",  name:"Normal Puff Anim",   addr:0x09CA60, w:128, h:160, frames:42, group:"main" },
      { id:"boost_anim", name:"Boost Puff Anim",    addr:0x240A60, w:128, h:160, frames:42, group:"main" },
      ...mkRange("mode",  "Mode Icon",         0x0204E0, 2,  0x2E40, 74, 80, "icons"),
      ...mkRange("batt",  "Batt Icon",         0x014000, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("juice", "E-Juice Icon",      0x01A270, 14, 0x0708, 30, 30, "icons"),
      ...mkRange("theme", "Theme Icon",        0x026160, 2,  0x0480, 24, 24, "small")
    ]
  },
  old_nohdr: {
    label: "Old No-Hdr",
    slots: [
      { id:"norm_bg",    name:"Normal Background",  addr:0x000000, w:128, h:160, frames:1,  group:"main" },
      { id:"puff_all",   name:"Full Puff Anim",     addr:0x124710, w:128, h:160, frames:54, group:"main" },
      ...mkRange("ban",   "Banner Anim",       0x08B0B0, 10, 0xF570, 42, 68, "main", 11),
      ...mkRange("mode",  "Mode Icon",         0x014640, 2,  0x2EE0, 75, 80, "icons"),
      ...mkRange("iconA", "Batt/Juice Icon",   0x00A000, 14, 0x0BE0, 40, 38, "icons"),
      ...mkRange("iconB", "UI Icon 43x36",     0x01A400, 2,  0x0C18, 43, 36, "icons"),
      ...mkRange("iconC", "UI Icon 72x36",     0x01BC30, 2,  0x1440, 72, 36, "icons"),
      ...[0x3408CA, 0x340B54, 0x340C58, 0x340D5C, 0x340E60, 0x340F64, 0x341068, 0x34116C, 0x341270].map((a, i) => ({
        id: `dig_0${i}`, name: `Small Digit #0${i}`, addr: a, w: 10, h: 13, frames: 1, group: "small"
      }))
    ]
  }
};

let appMode       = 'stock';
let activeLayout  = 'v5';
let slotFilter    = 'all';
let mediaType     = null; // 'image' | 'video'
let srcImg        = null;
let mediaName     = 'asset';
let galleryItems  = [];

let workingFlash  = null;     // Uint8Array(4 MB)
let workingName   = 'raz_spiflash';
let dirtySectors  = new Set();
let editedSlotIds = new Set();

const canvas = document.getElementById('previewCanvas');
const ctx    = canvas.getContext('2d', { willReadFrequently: true });
const srcVid = document.getElementById('srcVideo');

/* --- Auto-bind Bridge URL (same-origin relative paths when hosted on /studio) --- */
const isHostedOnBridge =
  location.protocol === 'http:' &&
  (location.port === '8080' || location.pathname.startsWith('/studio'));

if (isHostedOnBridge) {
  document.getElementById('espUrl').value = location.origin;
} else {
  const savedUrl = localStorage.getItem('raz_esp_url');
  if (savedUrl) document.getElementById('espUrl').value = savedUrl;
}

document.getElementById('espUrl').addEventListener('change', e => {
  const cleaned = e.target.value.trim().replace(/\/+$/, '');
  if (!isHostedOnBridge) localStorage.setItem('raz_esp_url', cleaned);
});

function espBase() {
  let u = document.getElementById('espUrl').value.trim().replace(/\/+$/, '');
  if (isHostedOnBridge && (!u || u === location.origin)) return '';
  if (u && !/^https?:\/\//i.test(u)) u = 'http://' + u;
  if (u && !/:\d+$/.test(u)) u += ':8080';
  return u;
}

function apiUrl(path) {
  const base = espBase();
  return (!base || base === location.origin) ? path : (base + path);
}

function log(msg) {
  const b = document.getElementById('logBox');
  b.textContent = `[${new Date().toLocaleTimeString()}] ${msg}\n` + b.textContent;
}

function setProgress(pct) {
  document.getElementById('progBar').style.width = Math.max(0, Math.min(100, pct)) + '%';
}

function isSectorErasedFF(buf, off) {
  for (let i = 0; i < SECTOR_SIZE; i++) if (buf[off + i] !== 0xFF) return false;
  return true;
}

function detectLayoutFromSectors(sec0, sec380k) {
  const hdr = String.fromCharCode(...sec0.subarray(0, 8));
  if (hdr === 'XD0011V5') return { key: 'v5', magic: hdr };
  if (hdr === 'XD0011V9') return { key: 'v9', magic: hdr };
  let ffCount = 0;
  for (let i = 0; i < sec380k.length; i++) if (sec380k[i] === 0xFF) ffCount++;
  return (ffCount / sec380k.length > 0.95)
    ? { key: 'old_nohdr', magic: '(no header)' }
    : { key: 'v9_nohdr',  magic: '(no header)' };
}

function getFilteredSlots() {
  const all = LAYOUTS[activeLayout].slots;
  if (slotFilter === 'all') return all;
  return all.filter(s => s.group === slotFilter);
}

function populateSlotDropdown(keepId) {
  const sel = document.getElementById('stockSlot');
  const slots = getFilteredSlots();
  sel.innerHTML = '';

  const groups = { main: [], icons: [], small: [] };
  slots.forEach(s => (groups[s.group] || groups.icons).push(s));

  const labels = { main: 'Backgrounds & Animations', icons: 'Static Icons', small: 'Theme / Small Digits' };
  Object.keys(groups).forEach(gk => {
    if (groups[gk].length === 0) return;
    const og = document.createElement('optgroup');
    og.label = labels[gk];
    groups[gk].forEach(s => {
      const opt = document.createElement('option');
      opt.value = s.id;
      const mark = editedSlotIds.has(s.id) ? '✓ ' : '';
      opt.textContent = `${mark}${s.name} (0x${s.addr.toString(16).toUpperCase().padStart(6,'0')}, ${s.w}×${s.h}${s.frames > 1 ? ', ' + s.frames + 'f' : ''})`;
      og.appendChild(opt);
    });
    sel.appendChild(og);
  });

  if (keepId && slots.some(s => s.id === keepId)) sel.value = keepId;
  renderThumbGrid();
  onSlotChange(false);
}

function setSlotFilter(f) {
  slotFilter = f;
  ['all', 'main', 'icons', 'small'].forEach(k => {
    document.getElementById('flt_' + k).classList.toggle('active', k === f);
  });
  populateSlotDropdown(document.getElementById('stockSlot').value);
}

function applyLayout(key, sourceNote) {
  if (!LAYOUTS[key]) return;
  activeLayout = key;
  const sel = document.getElementById('layoutSelect');
  if (Array.from(sel.options).some(o => o.value === key)) sel.value = key;
  const badge = document.getElementById('layoutBadge');
  badge.textContent = LAYOUTS[key].label;
  badge.style.background = '#1e40af';
  populateSlotDropdown(null);
  if (sourceNote) log(`Layout: ${LAYOUTS[key].label} (${LAYOUTS[key].slots.length} slots — ${sourceNote})`);
}

function onLayoutChange() {
  applyLayout(document.getElementById('layoutSelect').value, 'manual');
}

function getSelectedSlot() {
  const id = document.getElementById('stockSlot').value;
  return LAYOUTS[activeLayout].slots.find(s => s.id === id) || LAYOUTS[activeLayout].slots[0];
}

function getTargetDims() {
  if (appMode === 'stock') {
    const s = getSelectedSlot();
    return { w: s.w, h: s.h, frames: s.frames };
  }
  return {
    w: 128,
    h: 160,
    frames: mediaType === 'video' ? parseInt(document.getElementById('vidFrames').value || '24', 10) : 1
  };
}

function sizePreviewCanvas(w, h) {
  canvas.width  = w;
  canvas.height = h;
  const maxDim = Math.max(w, h);
  let scale = Math.max(1, Math.min(8, Math.floor(220 / maxDim)));
  if (maxDim >= 120) scale = (h < 60) ? 2.5 : 1.5;
  canvas.style.width  = Math.round(w * scale) + 'px';
  canvas.style.height = Math.round(h * scale) + 'px';
}

function setMode(m) {
  appMode = m;
  document.getElementById('tabStock').className   = 'tab' + (m === 'stock' ? ' active' : '');
  document.getElementById('tabGallery').className = 'tab' + (m === 'gallery' ? ' active purp' : '');
  document.getElementById('stockPanel').classList.toggle('hidden', m !== 'stock');
  document.getElementById('stockActions').classList.toggle('hidden', m !== 'stock');
  document.getElementById('galleryPanel').classList.toggle('hidden', m !== 'gallery');
  document.getElementById('galleryAddActions').classList.toggle('hidden', m !== 'gallery');
  document.getElementById('galleryDelayRow').classList.toggle('hidden', m !== 'gallery');
  onSlotChange(false);
}

function onSlotChange(autoPreviewFromBin) {
  const d = getTargetDims();
  sizePreviewCanvas(d.w, d.h);
  document.getElementById('previewInfo').textContent = `${d.w}×${d.h} • ${d.frames} frame(s) • BE RGB565`;

  const vf = document.getElementById('vidFrames');
  if (appMode === 'stock') {
    vf.value = d.frames;
    vf.disabled = true;
  } else {
    vf.disabled = false;
  }

  highlightSelectedThumb();
  if (mediaType) {
    renderPreview();
  } else if (autoPreviewFromBin && workingFlash && appMode === 'stock') {
    previewExistingSlot();
  }
}

function updateWorkingUI() {
  const has = workingFlash !== null;
  document.getElementById('btnSaveWork').disabled    = !has;
  document.getElementById('btnFlashFull').disabled   = !has;
  document.getElementById('btnPreviewSlot').disabled = !has;
  document.getElementById('btnSaveSlotPng').disabled = !has;
  document.getElementById('btnFlashDirty').disabled  = !(has && dirtySectors.size > 0);
  document.getElementById('thumbWrap').classList.toggle('hidden', !has);

  const st = document.getElementById('workStatus');
  if (!has) {
    st.textContent = 'No base .bin loaded — load a stock .bin to visually browse & edit all icons/animations offline, or flash slots directly to a vape.';
  } else {
    const edits = editedSlotIds.size > 0
      ? `${editedSlotIds.size} slot(s) edited • ${dirtySectors.size} dirty 4KB sectors`
      : 'Unmodified base image';
    st.textContent = `Loaded: ${workingName} (${(workingFlash.length / 1024).toFixed(0)} KB • ${LAYOUTS[activeLayout].label}) — ${edits}`;
  }
}

/* --- Visual Thumbnail Grid (Rendered Live From Working .bin) --- */

function drawRgb565ToCtx(targetCtx, buf, offset, w, h) {
  if (offset + w * h * 2 > buf.length) return;
  const imgData = targetCtx.createImageData(w, h);
  const d = imgData.data;
  let p = offset;
  for (let i = 0; i < d.length; i += 4) {
    const v = (buf[p] << 8) | buf[p + 1];
    p += 2;
    d[i]     = (((v >> 11) & 0x1F) * 255 + 15) / 31;
    d[i + 1] = (((v >> 5)  & 0x3F) * 255 + 31) / 63;
    d[i + 2] = ((v & 0x1F) * 255 + 15) / 31;
    d[i + 3] = 255;
  }
  targetCtx.putImageData(imgData, 0, 0);
}

function renderThumbGrid() {
  const grid = document.getElementById('thumbGrid');
  grid.innerHTML = '';
  if (!workingFlash) return;

  const selId = document.getElementById('stockSlot').value;
  getFilteredSlots().forEach(s => {
    const div = document.createElement('div');
    div.className = 'thumb' + (s.id === selId ? ' selected' : '') + (editedSlotIds.has(s.id) ? ' edited' : '');
    div.dataset.slotId = s.id;
    div.onclick = () => {
      document.getElementById('stockSlot').value = s.id;
      highlightSelectedThumb();
      previewExistingSlot();
      const d = getTargetDims();
      document.getElementById('vidFrames').value = d.frames;
    };

    const tc = document.createElement('canvas');
    tc.width  = s.w;
    tc.height = s.h;
    const scale = Math.min(52 / s.w, 52 / s.h, 3);
    tc.style.width  = Math.max(18, Math.round(s.w * scale)) + 'px';
    tc.style.height = Math.max(18, Math.round(s.h * scale)) + 'px';
    drawRgb565ToCtx(tc.getContext('2d'), workingFlash, s.addr, s.w, s.h);

    const lbl = document.createElement('div');
    lbl.className = 'thumb-lbl';
    lbl.textContent = s.name.replace('Background', 'BG').replace('Idle Banner', 'Ban').replace('Puff Anim', 'Anim') + (s.frames > 1 ? ` (${s.frames}f)` : '');

    div.appendChild(tc);
    div.appendChild(lbl);
    grid.appendChild(div);
  });
}

function highlightSelectedThumb() {
  const selId = document.getElementById('stockSlot').value;
  document.querySelectorAll('#thumbGrid .thumb').forEach(el => {
    el.classList.toggle('selected', el.dataset.slotId === selId);
  });
}

function previewExistingSlot() {
  if (!workingFlash) return;
  const s = getSelectedSlot();
  sizePreviewCanvas(s.w, s.h);
  drawRgb565ToCtx(ctx, workingFlash, s.addr, s.w, s.h);
  document.getElementById('previewInfo').textContent =
    `Working .bin: ${s.name} (0x${s.addr.toString(16).toUpperCase()}, ${s.w}×${s.h}${s.frames > 1 ? ', f0/' + s.frames : ''})`;
}

function saveExistingSlotPng() {
  if (!workingFlash) return;
  const s = getSelectedSlot();
  const tmp = document.createElement('canvas');
  tmp.width = s.w;
  tmp.height = s.h;
  drawRgb565ToCtx(tmp.getContext('2d'), workingFlash, s.addr, s.w, s.h);
  tmp.toBlob(blob => {
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `${s.id}_0x${s.addr.toString(16)}_${s.w}x${s.h}.png`;
    document.body.appendChild(a);
    a.click();
    setTimeout(() => { document.body.removeChild(a); URL.revokeObjectURL(url); }, 1000);
    log(`Saved PNG: ${a.download}`);
  }, 'image/png');
}

/* --- Import manifest.json From flash_asset_tool.py --- */

async function importManifestFile(file) {
  if (!file) return;
  try {
    const entries = JSON.parse(await file.text());
    if (!Array.isArray(entries) || entries.length === 0) throw new Error('Empty or invalid manifest.json');

    const byIdx = new Map();
    entries.forEach(e => {
      if (!byIdx.has(e.idx)) {
        const w = parseInt(e.w, 10), h = parseInt(e.h, 10);
        const frames = parseInt(e.frames || 1, 10);
        const cat = String(e.category || `Asset_${e.idx}`).replace(/_f\d+$/, '');
        const group = (frames > 1 || (w >= 120 && h >= 100)) ? 'main' : ((w <= 24 && h <= 24) ? 'small' : 'icons');
        byIdx.set(e.idx, {
          id: `mf_${e.idx}`,
          name: cat,
          addr: parseInt(e.offset, 16),
          w, h, frames, group
        });
      }
    });

    const slots = Array.from(byIdx.values());
    LAYOUTS.custom = { label: "Custom JSON", slots };
    const sel = document.getElementById('layoutSelect');
    if (!Array.from(sel.options).some(o => o.value === 'custom')) {
      const opt = document.createElement('option');
      opt.value = 'custom';
      opt.textContent = `Imported Manifest (${slots.length} slots)`;
      sel.appendChild(opt);
    } else {
      sel.querySelector('option[value="custom"]').textContent = `Imported Manifest (${slots.length} slots)`;
    }
    applyLayout('custom', `imported ${file.name}`);
  } catch (e) {
    log(`Manifest import error: ${e.message}`);
  }
}

/* --- Load / Pull / Save Working 4 MB .bin --- */

async function loadWorkingBinFile(file) {
  if (!file) return;
  try {
    const raw = new Uint8Array(await file.arrayBuffer());
    if (raw.length < 0x390000) throw new Error(`Expected 4 MB SPI dump, got ${raw.length} bytes.`);
    workingFlash = new Uint8Array(FLASH_SIZE);
    workingFlash.fill(0xFF);
    workingFlash.set(raw.subarray(0, Math.min(raw.length, FLASH_SIZE)));
    workingName = file.name.replace(/\.[^.]+$/, '');
    dirtySectors.clear();
    editedSlotIds.clear();

    const det = detectLayoutFromSectors(
      workingFlash.subarray(0, 4096),
      workingFlash.subarray(0x380000, 0x381000)
    );
    applyLayout(det.key, `from ${file.name}, header=${det.magic}`);
    updateWorkingUI();
    previewExistingSlot();
  } catch (e) {
    log(`Load .bin error: ${e.message}`);
  }
}

function triggerDownload(bytes, filename) {
  const blob = new Blob([bytes], { type: 'application/octet-stream' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  document.body.appendChild(a);
  a.click();
  setTimeout(() => { document.body.removeChild(a); URL.revokeObjectURL(url); }, 1000);
}

function saveWorkingBin() {
  if (!workingFlash) return;
  const tag = editedSlotIds.size > 0 ? '_patched' : '_backup';
  const fname = `${workingName}_${LAYOUTS[activeLayout].label.replace(/\s+/g,'')}${tag}.bin`;
  triggerDownload(workingFlash, fname);
  log(`Saved 4 MB image to phone: ${fname}`);
}

/* --- Media Loading & RGB565 Encoding --- */

function loadMedia(file) {
  if (!file) return;
  mediaName = file.name.replace(/\.[^.]+$/, '');
  const url = URL.createObjectURL(file);

  if (file.type.startsWith('video/')) {
    mediaType = 'video';
    srcImg = null;
    srcVid.src = url;
    srcVid.onloadedmetadata = () => {
      document.getElementById('videoControls').classList.remove('hidden');
      document.getElementById('vidStart').value = '0';
      document.getElementById('vidEnd').value   = Math.min(srcVid.duration || 2.0, 3.0).toFixed(1);
      if (appMode === 'gallery') document.getElementById('vidFrames').value = '24';
      onSlotChange(false);
      seekPreview();
      log(`Loaded video "${file.name}" (${srcVid.videoWidth}×${srcVid.videoHeight}, ${srcVid.duration.toFixed(2)}s)`);
    };
  } else {
    mediaType = 'image';
    document.getElementById('videoControls').classList.add('hidden');
    const img = new Image();
    img.onload = () => {
      srcImg = img;
      onSlotChange(false);
      log(`Loaded image "${file.name}" (${img.naturalWidth}×${img.naturalHeight})`);
    };
    img.src = url;
  }
}

function seekPreview() {
  if (mediaType !== 'video') return;
  const t = parseFloat(document.getElementById('vidStart').value) || 0;
  srcVid.onseeked = () => renderPreview();
  srcVid.currentTime = Math.min(t, Math.max(0, (srcVid.duration || 0.1) - 0.01));
}

function drawSourceToCanvas(source, sw, sh) {
  const dw = canvas.width, dh = canvas.height;
  const fit  = document.getElementById('fitMode').value;
  const rot  = parseInt(document.getElementById('rotDeg').value, 10) * Math.PI / 180;
  const zoom = parseFloat(document.getElementById('zoom').value);
  const panX = parseInt(document.getElementById('panX').value, 10);
  const panY = parseInt(document.getElementById('panY').value, 10);
  const bri  = document.getElementById('bri').value;
  const con  = document.getElementById('con').value;

  document.getElementById('zoomVal').textContent = zoom.toFixed(2);
  document.getElementById('panXVal').textContent = panX;
  document.getElementById('panYVal').textContent = panY;
  document.getElementById('briVal').textContent  = bri;
  document.getElementById('conVal').textContent  = con;

  ctx.save();
  ctx.filter = 'none';
  ctx.fillStyle = '#000';
  ctx.fillRect(0, 0, dw, dh);

  ctx.filter = `brightness(${bri}%) contrast(${con}%)`;
  ctx.translate(dw / 2 + panX, dh / 2 + panY);
  ctx.rotate(rot);

  const rotated = (Math.abs(Math.sin(rot)) > 0.5);
  const effW = rotated ? dh : dw;
  const effH = rotated ? dw : dh;

  let drawW = effW, drawH = effH;
  if (fit !== 'stretch') {
    const scale = (fit === 'cover') ? Math.max(effW / sw, effH / sh) : Math.min(effW / sw, effH / sh);
    drawW = sw * scale;
    drawH = sh * scale;
  }
  drawW *= zoom;
  drawH *= zoom;

  ctx.drawImage(source, -drawW / 2, -drawH / 2, drawW, drawH);
  ctx.restore();
}

function canvasToRgb565BE() {
  const imgData = ctx.getImageData(0, 0, canvas.width, canvas.height);
  const d = imgData.data;
  const out = new Uint8Array(canvas.width * canvas.height * 2);
  let o = 0;
  for (let i = 0; i < d.length; i += 4) {
    const r = d[i], g = d[i + 1], b = d[i + 2];
    const v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
    out[o++] = (v >> 8) & 0xFF;
    out[o++] = v & 0xFF;
    d[i]     = (r & 0xF8);
    d[i + 1] = (g & 0xFC);
    d[i + 2] = (b & 0xF8);
  }
  ctx.putImageData(imgData, 0, 0);
  return out;
}

function renderPreview() {
  if (mediaType === 'image' && srcImg) {
    drawSourceToCanvas(srcImg, srcImg.naturalWidth, srcImg.naturalHeight);
    canvasToRgb565BE();
  } else if (mediaType === 'video' && srcVid.readyState >= 2) {
    drawSourceToCanvas(srcVid, srcVid.videoWidth, srcVid.videoHeight);
    canvasToRgb565BE();
  }
}

function seekVideoAsync(timeSec) {
  return new Promise(resolve => {
    srcVid.onseeked = () => resolve();
    srcVid.currentTime = Math.min(Math.max(0, timeSec), Math.max(0, (srcVid.duration || 0.1) - 0.01));
  });
}

async function encodeCurrentAsset(targetFrames) {
  const frameBytes = canvas.width * canvas.height * 2;
  const out = new Uint8Array(frameBytes * targetFrames);

  if (mediaType === 'image' && srcImg) {
    drawSourceToCanvas(srcImg, srcImg.naturalWidth, srcImg.naturalHeight);
    const single = canvasToRgb565BE();
    for (let f = 0; f < targetFrames; f++) out.set(single, f * frameBytes);
    return out;
  }

  if (mediaType === 'video' && srcVid.readyState >= 2) {
    const t0 = parseFloat(document.getElementById('vidStart').value) || 0;
    const t1 = Math.max(t0 + 0.05, parseFloat(document.getElementById('vidEnd').value) || srcVid.duration || 2.0);
    for (let f = 0; f < targetFrames; f++) {
      const frac = targetFrames > 1 ? f / (targetFrames - 1) : 0;
      await seekVideoAsync(t0 + frac * (t1 - t0));
      drawSourceToCanvas(srcVid, srcVid.videoWidth, srcVid.videoHeight);
      out.set(canvasToRgb565BE(), f * frameBytes);
      setProgress(Math.round(((f + 1) / targetFrames) * 35));
    }
    return out;
  }

  throw new Error('Load a replacement photo or video first.');
}

/* --- ESP32-C6 Bridge SPI Helpers (with retries + explicit error reporting) --- */

async function spiInit() {
  let lastErr = '';
  for (let attempt = 1; attempt <= 2; attempt++) {
    const r = await fetch(apiUrl('/api/spi_init'), { method: 'POST' });
    const txt = await r.text();
    let j = null;
    try { j = JSON.parse(txt); } catch (_) {}
    if (r.ok && j && j.ok) return j;
    lastErr = j ? `SRAM loader failed (JEDEC=${j.jedec || 'NONE'})` : `HTTP ${r.status}: ${txt}`;
    if (attempt < 2) {
      log(`SPI init retry (${lastErr})...`);
      await new Promise(res => setTimeout(res, 250));
    }
  }
  throw new Error(lastErr);
}

async function spiReadSector(sectorAddr) {
  let lastErr = '';
  for (let attempt = 1; attempt <= 3; attempt++) {
    try {
      const r = await fetch(apiUrl(`/api/spi_read_sector?addr=${sectorAddr}`));
      if (r.ok) {
        const buf = new Uint8Array(await r.arrayBuffer());
        if (buf.length === SECTOR_SIZE) return buf;
        lastErr = `Short read (${buf.length} B)`;
      } else {
        lastErr = `HTTP ${r.status}: ${await r.text()}`;
      }
    } catch (e) {
      lastErr = e.message || String(e);
    }
    if (attempt < 3) await new Promise(res => setTimeout(res, 250 * attempt));
  }
  throw new Error(`spi_read_sector(0x${sectorAddr.toString(16)}) failed: ${lastErr}`);
}

async function spiWriteBatch(startAddr, bytes) {
  let lastErr = '';
  for (let attempt = 1; attempt <= 5; attempt++) {
    try {
      const r = await fetch(apiUrl(`/api/spi_write_sector?addr=${startAddr}`), {
        method: 'POST',
        headers: { 'Content-Type': 'application/octet-stream' },
        body: bytes
      });
      if (r.ok) return;
      lastErr = `HTTP ${r.status}: ${await r.text()}`;
    } catch (e) {
      lastErr = e.message || String(e);
    }
    log(`Retry ${attempt}/5 @ 0x${startAddr.toString(16)} (${lastErr})`);
    await new Promise(res => setTimeout(res, 350 * attempt));
  }
  throw new Error(`spi_write_sector(0x${startAddr.toString(16)}) failed after 5 retries: ${lastErr}`);
}

async function spiWriteSector(sectorAddr, data4k) {
  return spiWriteBatch(sectorAddr, data4k);
}

async function spiFinish() {
  try {
    await fetch(apiUrl('/api/spi_finish'), { method: 'POST' });
  } catch (_) {}
}

async function detectConnectedVape() {
  const btn = document.getElementById('btnDetect');
  const b   = document.getElementById('espBadge');
  btn.disabled = true;
  let loaderActive = false;

  try {
    const targetDesc = espBase() || location.origin;
    log(`Probing vape via ${targetDesc}/api/spi_init ...`);

    const j = await spiInit();
    loaderActive = true;
    b.textContent = `SPI ${j.jedec}`;
    b.style.background = '#166534';
    log(`Target connected! JEDEC=${j.jedec} (${(j.size_bytes / 1048576).toFixed(1)} MB). Reading layout...`);

    const sec0 = await spiReadSector(0);
    const hdr = String.fromCharCode(...sec0.subarray(0, 8));
    let sec380k = new Uint8Array(SECTOR_SIZE);
    if (hdr !== 'XD0011V5' && hdr !== 'XD0011V9') {
      sec380k = await spiReadSector(0x380000);
    }

    const det = detectLayoutFromSectors(sec0, sec380k);
    applyLayout(det.key, `JEDEC=${j.jedec}, header=${det.magic}`);
  } catch (e) {
    const msg = e.message || String(e);
    const isNetErr = /Failed to fetch|NetworkError|Load failed/i.test(msg);
    b.textContent = isNetErr ? 'Bridge Offline' : 'Probe Error';
    b.style.background = '#991b1b';
    log(`Detect failed (${apiUrl('/api/spi_init')}): ${msg}`);
  } finally {
    if (loaderActive) await spiFinish();
    btn.disabled = false;
  }
}

async function flashWorkingBin(dirtyOnly) {
  if (!workingFlash) return;
  const preserveSettings = document.getElementById('chkPreserveSettings').checked;
  const b1 = document.getElementById('btnFlashDirty');
  const b2 = document.getElementById('btnFlashFull');
  b1.disabled = b2.disabled = true;
  setProgress(1);

  let wakeLock = null;
  let loaderActive = false;
  let writtenSectors = 0;
  let lastOkAddr = 0;

  try {
    if ('wakeLock' in navigator) {
      try {
        wakeLock = await navigator.wakeLock.request('screen');
        log('Screen Wake Lock active.');
      } catch (_) {}
    }

    let sectors = [];
    if (dirtyOnly) {
      sectors = Array.from(dirtySectors).sort((a, b) => a - b);
    } else {
      const limit = preserveSettings ? SETTINGS_SECTOR_ADDR : FLASH_SIZE;
      for (let addr = 0; addr < limit; addr += SECTOR_SIZE) {
        if (!isSectorErasedFF(workingFlash, addr)) sectors.push(addr);
      }
    }
    if (sectors.length === 0) throw new Error('No sectors to write.');

    const j = await spiInit();
    loaderActive = true;
    log(`Flashing ${sectors.length} sector(s) (${dirtyOnly ? 'Edited Only' : 'Full Image'}) to JEDEC=${j.jedec}...`);
    const t0 = Date.now();

    let i = 0;
    let batchesDone = 0;
    while (i < sectors.length) {
      const runStart = sectors[i];
      let runCount = 1;

      while (
        runCount < 4 &&
        (i + runCount) < sectors.length &&
        sectors[i + runCount] === runStart + (runCount * SECTOR_SIZE)
      ) {
        runCount++;
      }

      const runLen = runCount * SECTOR_SIZE;
      await spiWriteBatch(runStart, workingFlash.subarray(runStart, runStart + runLen));

      i += runCount;
      writtenSectors = i;
      lastOkAddr = runStart + runLen;
      batchesDone++;

      const pct = Math.round((writtenSectors / sectors.length) * 100);
      setProgress(pct);
      if ((batchesDone & 7) === 0 || writtenSectors === sectors.length) {
        const elapsed = Math.max(0.1, (Date.now() - t0) / 1000);
        const kbps = (writtenSectors * 4) / elapsed;
        log(`Wrote ${writtenSectors}/${sectors.length} sectors (${pct}%, ${kbps.toFixed(1)} KB/s)`);
      }
    }

    await spiFinish();
    loaderActive = false;
    log(`FLASH COMPLETE! Wrote ${sectors.length} sectors in ${((Date.now() - t0) / 1000).toFixed(1)}s and rebooted vape.`);
  } catch (e) {
    log(`Flash error: ${e.message || e}`);
    if (writtenSectors > 0) {
      log(`Progress saved up to 0x${lastOkAddr.toString(16)} (${writtenSectors} sectors).`);
    }
  } finally {
    if (loaderActive) await spiFinish();
    if (wakeLock) {
      try { await wakeLock.release(); } catch (_) {}
    }
    updateWorkingUI();
  }
}

async function pullWorkingBinFromVape() {
  const btn = document.getElementById('btnPullWork');
  btn.disabled = true;
  setProgress(1);
  let wakeLock = null;
  let loaderActive = false;

  try {
    if ('wakeLock' in navigator) {
      try { wakeLock = await navigator.wakeLock.request('screen'); } catch (_) {}
    }
    const j = await spiInit();
    loaderActive = true;
    log(`Pulling full 4 MB SPI Flash (JEDEC=${j.jedec}) into phone RAM...`);
    const buf = new Uint8Array(FLASH_SIZE);
    const totalSectors = FLASH_SIZE / SECTOR_SIZE;
    const t0 = Date.now();

    for (let s = 0; s < totalSectors; s++) {
      const addr = s * SECTOR_SIZE;
      buf.set(await spiReadSector(addr), addr);
      if ((s & 15) === 0 || s + 1 === totalSectors) {
        setProgress(Math.round(((s + 1) / totalSectors) * 100));
      }
    }
    await spiFinish();
    loaderActive = false;

    workingFlash = buf;
    workingName  = `raz_spiflash_${j.jedec.replace(/^0x/i,'')}`;
    dirtySectors.clear();
    editedSlotIds.clear();

    const det = detectLayoutFromSectors(
      workingFlash.subarray(0, 4096),
      workingFlash.subarray(0x380000, 0x381000)
    );
    applyLayout(det.key, `pulled in ${((Date.now() - t0) / 1000).toFixed(1)}s, header=${det.magic}`);
    updateWorkingUI();
    previewExistingSlot();
  } catch (e) {
    log(`Pull error: ${e.message || e}`);
  } finally {
    if (loaderActive) await spiFinish();
    if (wakeLock) {
      try { await wakeLock.release(); } catch (_) {}
    }
    btn.disabled = false;
  }
}

async function applySlotToWorkingBin() {
  if (!workingFlash) {
    alert('Load a base 4 MB .bin (or Pull From Vape) first, or use "Flash Slot Direct (RMW)".');
    return;
  }
  const slot = getSelectedSlot();
  const btn  = document.getElementById('btnApplyWork');
  btn.disabled = true;
  setProgress(5);
  try {
    sizePreviewCanvas(slot.w, slot.h);
    log(`Encoding ${slot.frames}f for ${slot.name} (${slot.w}×${slot.h})...`);
    const payload = await encodeCurrentAsset(slot.frames);
    if (slot.addr + payload.length > workingFlash.length) throw new Error('Slot exceeds 4 MB flash.');

    workingFlash.set(payload, slot.addr);
    const firstSec = slot.addr & ~0xFFF;
    const lastSec  = (slot.addr + payload.length - 1) & ~0xFFF;
    for (let sec = firstSec; sec <= lastSec; sec += SECTOR_SIZE) dirtySectors.add(sec);
    editedSlotIds.add(slot.id);

    setProgress(100);
    updateWorkingUI();
    populateSlotDropdown(slot.id);
    log(`Applied ${slot.name} (${payload.length} B @ 0x${slot.addr.toString(16)}) to Working .bin.`);
  } catch (e) {
    log(`Apply error: ${e.message || e}`);
  } finally {
    btn.disabled = false;
  }
}

async function spiWriteRangeRMW(startAddr, payload, progBase, progSpan) {
  const endAddr      = startAddr + payload.length;
  const firstSector  = startAddr & ~0xFFF;
  const lastSector   = (endAddr - 1) & ~0xFFF;
  const totalSectors = ((lastSector - firstSector) / SECTOR_SIZE) + 1;

  let done = 0;
  for (let sec = firstSector; sec <= lastSector; sec += SECTOR_SIZE) {
    const sliceStart = Math.max(sec, startAddr);
    const sliceEnd   = Math.min(sec + SECTOR_SIZE, endAddr);
    const len        = sliceEnd - sliceStart;
    let sectorBuf    = (len < SECTOR_SIZE) ? await spiReadSector(sec) : new Uint8Array(SECTOR_SIZE);

    sectorBuf.set(payload.subarray(sliceStart - startAddr, sliceStart - startAddr + len), sliceStart - sec);
    await spiWriteSector(sec, sectorBuf);

    done++;
    setProgress(progBase + Math.round((done / totalSectors) * progSpan));
  }
}

async function flashStockSlotDirect() {
  const slot = getSelectedSlot();
  const btn  = document.getElementById('btnFlashStock');
  btn.disabled = true;
  setProgress(2);
  let loaderActive = false;

  try {
    sizePreviewCanvas(slot.w, slot.h);
    log(`Encoding ${slot.frames}f for ${slot.name} (${LAYOUTS[activeLayout].label})...`);
    const payload = await encodeCurrentAsset(slot.frames);
    const j = await spiInit();
    loaderActive = true;
    log(`SPI Loader OK (${j.jedec}). Writing ${payload.length} B @ 0x${slot.addr.toString(16)}...`);
    await spiWriteRangeRMW(slot.addr, payload, 35, 63);
    await spiFinish();
    loaderActive = false;
    setProgress(100);
    log(`SUCCESS! Patched ${slot.name} directly on vape and rebooted.`);
  } catch (e) {
    log(`Direct Flash Error: ${e.message || e}`);
  } finally {
    if (loaderActive) await spiFinish();
    btn.disabled = false;
  }
}

async function exportCurrentSlotBin() {
  try {
    const d = getTargetDims();
    const payload = await encodeCurrentAsset(d.frames);
    const fname = `${mediaName}_${d.w}x${d.h}_${d.frames}f_rgb565be.bin`;
    triggerDownload(payload, fname);
    log(`Exported raw slot asset: ${fname} (${payload.length} B)`);
  } catch (e) {
    log(`Export Error: ${e.message}`);
  }
}

/* --- Custom Gallery TOC Builder --- */

async function addToGallery() {
  const btn = document.getElementById('btnAddGallery');
  btn.disabled = true;
  setProgress(5);
  try {
    const frames  = (mediaType === 'video') ? Math.max(1, parseInt(document.getElementById('vidFrames').value || '24', 10)) : 1;
    const delayMs = (frames > 1) ? Math.max(15, parseInt(document.getElementById('galDelayMs').value || '50', 10)) : 0;
    const bytes   = await encodeCurrentAsset(frames);

    const used = galleryItems.reduce((s, it) => s + it.bytes.length, 0);
    if (used + bytes.length > GALLERY_TOC_ADDR) {
      throw new Error('Exceeds 4 MB SPI Flash capacity! Reduce frames or remove an item.');
    }

    galleryItems.push({
      name: mediaName, w: canvas.width, h: canvas.height, frames, delayMs,
      stride: canvas.width * canvas.height * 2, bytes
    });
    renderGalleryList();
    setProgress(100);
    log(`Added "${mediaName}" (${frames}f, ${(bytes.length / 1024).toFixed(0)} KB) to Gallery.`);
  } catch (e) {
    log(`Add Error: ${e.message}`);
  } finally {
    btn.disabled = false;
  }
}

function removeGalleryItem(idx) { galleryItems.splice(idx, 1); renderGalleryList(); }
function clearGallery() { galleryItems = []; renderGalleryList(); }

function renderGalleryList() {
  const list = document.getElementById('galList');
  list.innerHTML = '';
  let addr = 0, totalFrames = 0;

  galleryItems.forEach((it, idx) => {
    const div = document.createElement('div');
    div.className = 'item';
    div.innerHTML = `
      <div>
        <div><strong>#${idx + 1} ${it.name}</strong></div>
        <div class="item-meta">0x${addr.toString(16).padStart(6,'0')} • ${it.w}×${it.h} • ${it.frames}f${it.frames > 1 ? ' @ ' + it.delayMs + 'ms' : ''}</div>
      </div>
      <button class="err" onclick="removeGalleryItem(${idx})">✕</button>
    `;
    list.appendChild(div);
    addr += it.bytes.length;
    totalFrames += it.frames;
  });

  document.getElementById('galUsage').textContent =
    `${totalFrames} / 102 full-screen frames used (${(addr / 1024).toFixed(0)} KB / ${(GALLERY_TOC_ADDR / 1024).toFixed(0)} KB)`;
}

function buildGalleryTocSector() {
  const buf = new Uint8Array(SECTOR_SIZE);
  buf.fill(0xFF);
  const dv = new DataView(buf.buffer);
  dv.setUint32(0, GALLERY_MAGIC, true);
  dv.setUint16(4, 1, true);
  dv.setUint16(6, galleryItems.length, true);

  let flashAddr = 0;
  galleryItems.forEach((it, i) => {
    const off = 8 + i * 16;
    dv.setUint32(off + 0,  flashAddr, true);
    dv.setUint8 (off + 4,  0);
    dv.setUint8 (off + 5,  0);
    dv.setUint8 (off + 6,  it.w);
    dv.setUint8 (off + 7,  it.h);
    dv.setUint16(off + 8,  it.frames, true);
    dv.setUint16(off + 10, it.delayMs, true);
    dv.setUint32(off + 12, it.stride, true);
    flashAddr += it.bytes.length;
  });
  return buf;
}

function saveGalleryAs4MBBin() {
  if (galleryItems.length === 0) { alert('Add at least one photo or video first.'); return; }
  const img = new Uint8Array(FLASH_SIZE);
  img.fill(0xFF);
  dirtySectors.clear();
  editedSlotIds.clear();

  let addr = 0;
  galleryItems.forEach(it => {
    img.set(it.bytes, addr);
    for (let s = addr & ~0xFFF; s < addr + it.bytes.length; s += SECTOR_SIZE) dirtySectors.add(s);
    addr += it.bytes.length;
  });
  img.set(buildGalleryTocSector(), GALLERY_TOC_ADDR);
  dirtySectors.add(GALLERY_TOC_ADDR);
  editedSlotIds.add('gallery_toc');

  workingFlash = img;
  workingName  = `raz_gallery_${galleryItems.length}items`;
  updateWorkingUI();

  const fname = `${workingName}_4096KB.bin`;
  triggerDownload(img, fname);
  log(`Saved 4 MB Gallery image (${fname}) and loaded into Working .bin.`);
}

async function flashGalleryAll() {
  if (galleryItems.length === 0) { alert('Add at least one photo or video first.'); return; }
  const btn = document.getElementById('btnFlashGallery');
  btn.disabled = true;
  setProgress(2);
  let wakeLock = null;
  let loaderActive = false;

  try {
    if ('wakeLock' in navigator) {
      try { wakeLock = await navigator.wakeLock.request('screen'); } catch (_) {}
    }
    await spiInit();
    loaderActive = true;
    const totalBytes = galleryItems.reduce((s, it) => s + it.bytes.length, 0);
    let flashAddr = 0, writtenBytes = 0;

    for (let i = 0; i < galleryItems.length; i++) {
      const it = galleryItems[i];
      log(`Flashing #${i + 1} "${it.name}" @ 0x${flashAddr.toString(16)} (${it.bytes.length} B)...`);
      const span = Math.max(1, Math.round((it.bytes.length / totalBytes) * 90));
      const base = 5 + Math.round((writtenBytes / totalBytes) * 90);
      await spiWriteRangeRMW(flashAddr, it.bytes, base, span);
      flashAddr    += it.bytes.length;
      writtenBytes += it.bytes.length;
    }

    log(`Writing GRAZ TOC (${galleryItems.length} entries) @ 0x${GALLERY_TOC_ADDR.toString(16)}...`);
    await spiWriteSector(GALLERY_TOC_ADDR, buildGalleryTocSector());
    await spiFinish();
    loaderActive = false;
    setProgress(100);
    log(`GALLERY FLASH COMPLETE! Rebooted MCU — press button 10× fast to view.`);
  } catch (e) {
    log(`GALLERY ERROR: ${e.message || e}`);
  } finally {
    if (loaderActive) await spiFinish();
    if (wakeLock) {
      try { await wakeLock.release(); } catch (_) {}
    }
    btn.disabled = false;
  }
}

applyLayout('v5');
updateWorkingUI();
</script>
</body>
</html>
)studio_eof";
