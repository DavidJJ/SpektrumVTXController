#!/usr/bin/env node
// Serves the web UI in data/ with a fake controller API, so the UI can be
// worked on and screenshotted without a board. Mirrors lib/WebUI/src/WebUI.cpp.
// No dependencies: needs only Node 22+ (for a stable --watch).
//
//   node --watch tools/mock-server.js [--port 8080] [--scenario connected]
//
// Files are read from data/ on every request, so edits show up on refresh.
// --watch restarts the server when this file changes; without it, a running
// server keeps serving the old fake API.
// Switch scenarios while running by opening /mock/<name> in another tab
// (/mock lists them). State and config live in memory and reset on restart.

const http = require('http');
const fs = require('fs');
const path = require('path');

const DATA = path.join(__dirname, '..', 'data');

function arg(name, fallback) {
  const i = process.argv.indexOf('--' + name);
  return i > 0 && process.argv[i + 1] ? process.argv[i + 1] : fallback;
}
const PORT = Number(arg('port', 8080));

// ── Config (VtxConfig::loadDefaults) ────────────────────────────────
const cfg = {
  wifiMode: 'ap', wifiSsid: '', wifiPass: '',
  apSsid: 'SRXL-VTX-CTRL', apPass: '', apChannel: 9, wifiAutoOff: true,
  band: 1, channel: 0, powerLevel: 3,
  protocol: 'smartaudio', receiver: 'auto',
  freqTable: [
    [5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880],
    [5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917],
    [5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945],
    [5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866],
    [5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725],
  ],
  vtxPowerMap: [
    { outputValue: 0, outputLabel: 'Off' },
    { outputValue: 1, outputLabel: '25' },
    { outputValue: 1, outputLabel: '25' },
    { outputValue: 2, outputLabel: '100' },
    { outputValue: 2, outputLabel: '100' },
    { outputValue: 3, outputLabel: '200' },
    { outputValue: 3, outputLabel: '200' },
    { outputValue: 0, outputLabel: '' },
  ],
};
const CONFIG_KEYS = Object.keys(cfg);

// Route rules from lib/WebApi/src/WebApi.{h,cpp}; test/test_web_api pins them
const NUM_BANDS = 5, NUM_CHANNELS = 8;  // VTX_NUM_BANDS, VTX_NUM_CHANNELS
const WEB_MAX_POWER_LEVEL = 6;           // level 7 ("Manual") only comes from the receiver

// ── Fake VTX ─────────────────────────────────────────────────────────
// How the simulated hardware behaves; scenarios change these.
const sim = {
  vtxLinked: true,
  rejects: false,       // VTX answers but keeps its old settings
  confirmMs: 700,       // time from request to the VTX's readback
  pitMode: false,
  rxType: 'srxl2',      // 'srxl2' | 'satellite' | ''
  srxlActive: true,
  unreachable: false,   // controller drops off Wi-Fi (SSE refused)
};

const state = {
  vtxLinked: true, vtxSettingsValid: true,
  vtxProtocol: 'smartaudio', vtxProtocolVersion: 2,
  vtxFreqMhz: 0, vtxBand: 0, vtxChannel: 0,
  vtxPowerValue: 0, vtxPowerLevel: 0, vtxPowerDbm: 0, vtxPitMode: false,
  vtxSync: 0, reqSeq: 0, reqFreqMhz: 0, reqBand: 255, reqChannel: 255,
  srxlActive: true, rxType: 'srxl2',
};
let seq = 0;

// SmartAudio 2.0 power indices 0-3 map to these dBm; Tramp values are mW.
function dbmFor(value) {
  if (cfg.protocol === 'tramp') return value > 0 ? Math.round(10 * Math.log10(value)) : 0;
  return [14, 20, 23, 26][value] || 0;
}

// The VTX now reports band/channel/power from cfg.
function vtxTunesTo(band, channel, powerLevel) {
  const value = (cfg.vtxPowerMap[powerLevel] || {}).outputValue || 0;
  const tramp = cfg.protocol === 'tramp';
  Object.assign(state, {
    vtxFreqMhz: cfg.freqTable[band][channel],
    vtxBand: tramp ? 255 : band,   // Tramp reports MHz only
    vtxChannel: tramp ? 255 : channel,
    vtxPowerValue: value,
    vtxPowerLevel: powerLevel,
    vtxPowerDbm: dbmFor(value),
  });
}

function applySim() {
  const tramp = cfg.protocol === 'tramp';
  Object.assign(state, {
    vtxLinked: sim.vtxLinked,
    vtxSettingsValid: sim.vtxLinked,
    vtxProtocol: cfg.protocol,
    vtxProtocolVersion: tramp ? 0 : 2,
    vtxPitMode: sim.pitMode,
    srxlActive: sim.srxlActive,
    rxType: cfg.receiver === 'auto' ? sim.rxType : cfg.receiver,
  });
}

function boot() {
  applySim();
  vtxTunesTo(cfg.band, cfg.channel, cfg.powerLevel);
  Object.assign(state, { vtxSync: 0, reqSeq: 0, reqFreqMhz: 0, reqBand: 255, reqChannel: 255 });
  delete state.reqPowerValue;
}

// ── Scenarios ────────────────────────────────────────────────────────
const SCENARIOS = {
  connected:   'SmartAudio VTX on SRXL2, confirms requests',
  'no-vtx':    'No VTX answering',
  rejected:    'VTX answers but refuses every change',
  slow:        'VTX takes 4 s to confirm, so "Sending…" stays visible',
  'tramp-pit': 'IRC Tramp VTX in pit mode, on a Spektrum satellite',
  'no-rx':     'VTX fine, no receiver traffic',
  unreachable: 'Controller drops off the network',
};

// tramp-pit rewrites part of the config; leaving it puts that part back.
let beforeTramp = null;

function setScenario(name) {
  if (beforeTramp && name !== 'tramp-pit') {
    Object.assign(cfg, beforeTramp);
    beforeTramp = null;
  }
  Object.assign(sim, {
    vtxLinked: true, rejects: false, confirmMs: 700, pitMode: false,
    rxType: 'srxl2', srxlActive: true, unreachable: false,
  });
  switch (name) {
    case 'no-vtx': sim.vtxLinked = false; break;
    case 'rejected': sim.rejects = true; break;
    case 'slow': sim.confirmMs = 4000; break;
    case 'tramp-pit':
      if (!beforeTramp) {
        beforeTramp = { protocol: cfg.protocol, receiver: cfg.receiver, vtxPowerMap: cfg.vtxPowerMap };
      }
      cfg.protocol = 'tramp';
      cfg.receiver = 'satellite';
      cfg.vtxPowerMap = [0, 25, 25, 100, 100, 200, 400, 0].map((v, i) =>
        ({ outputValue: v, outputLabel: i === 0 ? 'Off' : i === 7 ? '' : String(v) }));
      sim.pitMode = true;
      sim.rxType = 'satellite';
      break;
    case 'no-rx': sim.srxlActive = false; sim.rxType = ''; break;
    case 'unreachable': sim.unreachable = true; dropClients(); break;
  }
  boot();
  pushState();
}

// ── SSE ──────────────────────────────────────────────────────────────
const clients = new Set();

function pushState() {
  const msg = 'event: state\ndata: ' + JSON.stringify(state) + '\n\n';
  for (const res of clients) res.write(msg);
}

function dropClients() {
  for (const res of clients) res.destroy();
  clients.clear();
}

// A restart takes the controller away for a few seconds, like the board.
let downUntil = 0;
function restart() {
  setTimeout(() => {
    downUntil = Date.now() + 3000;
    dropClients();
    boot();
  }, 300);
}

// ── HTTP ─────────────────────────────────────────────────────────────
function send(res, status, body, headers) {
  const isStr = typeof body === 'string';
  res.writeHead(status, Object.assign({
    'Content-Type': isStr ? 'text/plain; charset=utf-8' : 'application/json',
    'Cache-Control': 'no-store',
  }, headers));
  res.end(isStr ? body : JSON.stringify(body));
}

function readJson(req) {
  return new Promise((resolve) => {
    let raw = '';
    req.on('data', (c) => { raw += c; });
    req.on('end', () => {
      try { resolve(JSON.parse(raw)); } catch { resolve(null); }
    });
  });
}

const MIME = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css',
  '.json': 'application/json', '.png': 'image/png', '.svg': 'image/svg+xml', '.ico': 'image/x-icon' };

function serveStatic(res, urlPath) {
  const rel = urlPath === '/' ? 'index.html' : decodeURIComponent(urlPath).replace(/^\/+/, '');
  const file = path.resolve(DATA, rel);
  if (!file.startsWith(DATA + path.sep)) return send(res, 404, 'Not found');
  fs.readFile(file, (err, buf) => {
    if (err) return send(res, 404, 'Not found');
    res.writeHead(200, { 'Content-Type': MIME[path.extname(file)] || 'application/octet-stream',
      'Cache-Control': 'no-store' });
    res.end(buf);
  });
}

// Same rule as hostnameFromSsid() in lib/Config/src/Hostname.cpp
function hostnameFromSsid(ssid) {
  const h = String(ssid || '').toLowerCase()
    .replace(/[^a-z0-9]+/g, '-').replace(/^-+/, '').slice(0, 63).replace(/-+$/, '');
  return h || 'srxl-vtx-ctrl';
}

let scanReadyAt = 0;
const NETWORKS = [
  { ssid: 'HangarNet', rssi: -48, secure: true, authMode: 'WPA2' },
  { ssid: 'FieldOps-5G', rssi: -61, secure: true, authMode: 'WPA2/3' },
  { ssid: 'PitLane Guest', rssi: -70, secure: false, authMode: 'Open' },
  { ssid: 'DIRECT-printer', rssi: -82, secure: true, authMode: 'WPA2' },
];

const server = http.createServer(async (req, res) => {
  const url = new URL(req.url, 'http://localhost');
  const route = req.method + ' ' + url.pathname;

  // Scenario control, outside the firmware's API
  if (url.pathname === '/mock' || url.pathname === '/mock/') {
    const list = Object.entries(SCENARIOS).map(([n, d]) =>
      `<li><a href="/mock/${n}">${n}</a> — ${d}</li>`).join('');
    res.writeHead(200, { 'Content-Type': 'text/html; charset=utf-8' });
    return res.end(`<!DOCTYPE html><title>Mock scenarios</title><body style="font:14px sans-serif">
      <h3>Scenarios</h3><ul>${list}</ul><p><a href="/">Open the UI</a></p>`);
  }
  if (url.pathname.startsWith('/mock/')) {
    const name = url.pathname.slice(6);
    if (!SCENARIOS[name]) return send(res, 404, 'Unknown scenario. See /mock');
    setScenario(name);
    console.log('scenario:', name);
    return send(res, 200, 'Scenario "' + name + '" active. Reload the UI if it changed protocol or receiver.\n');
  }

  if (url.pathname.startsWith('/api/') && (sim.unreachable || Date.now() < downUntil)) {
    return req.socket.destroy();
  }

  switch (route) {
    case 'GET /api/events':
      res.writeHead(200, { 'Content-Type': 'text/event-stream', 'Cache-Control': 'no-store',
        Connection: 'keep-alive' });
      res.write('retry: 1000\nevent: state\ndata: ' + JSON.stringify(state) + '\n\n');
      clients.add(res);
      req.on('close', () => clients.delete(res));
      return;

    case 'GET /api/config':
      return send(res, 200, cfg);

    case 'GET /api/export': {
      const out = Object.assign({ version: 1 }, cfg);
      if (url.searchParams.get('wifi') !== '1') {
        for (const k of ['wifiMode', 'wifiSsid', 'wifiPass', 'apSsid', 'apPass', 'apChannel']) delete out[k];
      }
      return send(res, 200, JSON.stringify(out, null, 2), {
        'Content-Type': 'application/json',
        'Content-Disposition': 'attachment; filename="spektrum-vtx-config.json"',
      });
    }

    case 'POST /api/config': {  // WebApi::postConfig
      const body = await readJson(req);
      if (!body) return send(res, 400, { error: 'invalid JSON' });
      const before = cfg.protocol + '/' + cfg.receiver;
      for (const k of CONFIG_KEYS) if (k in body) cfg[k] = body[k];
      const doRestart = !!body.restart || before !== cfg.protocol + '/' + cfg.receiver;
      if (doRestart) restart();
      return send(res, 200, doRestart ? { ok: true, restart: true } : { ok: true });
    }

    case 'POST /api/vtx': {  // WebApi::postVtx
      const body = await readJson(req);
      if (!body) return send(res, 400, { error: 'invalid JSON' });
      const band = body.band ?? cfg.band;
      const ch = body.channel ?? cfg.channel;
      const power = body.powerLevel ?? cfg.powerLevel;
      if (band >= NUM_BANDS || ch >= NUM_CHANNELS || power > WEB_MAX_POWER_LEVEL) return send(res, 400, { error: 'out of range' });
      if (!cfg.freqTable[band][ch]) return send(res, 400, { error: 'no frequency set for this channel' });
      Object.assign(cfg, { band, channel: ch, powerLevel: power });

      seq = seq === 0xFFFF ? 1 : seq + 1;
      const mySeq = seq;
      Object.assign(state, {
        reqSeq: mySeq, vtxSync: 1,
        reqFreqMhz: cfg.freqTable[band][ch], reqBand: band, reqChannel: ch,
        reqPowerValue: (cfg.vtxPowerMap[power] || {}).outputValue || 0,
      });
      pushState();
      if (sim.vtxLinked) {
        setTimeout(() => {
          if (state.reqSeq !== mySeq) return;
          if (sim.rejects) state.vtxSync = 3;
          else { vtxTunesTo(band, ch, power); state.vtxSync = 2; }
          pushState();
        }, sim.confirmMs);
      }
      return send(res, 200, { ok: true, seq: mySeq });
    }

    case 'GET /api/scan':
      if (!scanReadyAt) {
        scanReadyAt = Date.now() + 1500;
        return send(res, 202, { scanning: true });
      }
      if (Date.now() < scanReadyAt) return send(res, 202, { scanning: true });
      scanReadyAt = 0;
      return send(res, 200, NETWORKS);

    case 'GET /api/wifi': {
      const sta = cfg.wifiMode === 'client' && !!cfg.wifiSsid;
      const hostname = hostnameFromSsid(cfg.apSsid);
      return send(res, 200, sta
        ? { hostname, mode: 'client', connected: true, ssid: cfg.wifiSsid, ip: '192.168.1.42',
            gateway: '192.168.1.1', rssi: -48 }
        : { hostname, mode: 'ap', connected: false, ssid: cfg.apSsid, ip: '192.168.1.1' });
    }
  }

  if (url.pathname.startsWith('/api/')) return send(res, 404, 'Not found');
  if (req.method === 'GET') return serveStatic(res, url.pathname);
  send(res, 404, 'Not found');
});

// The firmware's field names, pinned by test/test_web_api. If the fake objects
// above drift from them, stop here rather than serve a UI the board can't.
function checkContract() {
  const c = JSON.parse(fs.readFileSync(path.join(__dirname, '..', 'test', 'fixtures', 'api-contract.json')));
  const diff = (have, want) => [
    ...want.filter((k) => !have.includes(k)).map((k) => 'missing ' + k),
    ...have.filter((k) => !want.includes(k)).map((k) => 'extra ' + k),
  ];
  const problems = [
    ...diff(Object.keys(state).filter((k) => !c.stateOptional.includes(k)), c.state).map((p) => 'state: ' + p),
    ...diff(Object.keys(cfg), c.config).map((p) => 'config: ' + p),
  ];
  if (problems.length) {
    console.error('mock-server.js has drifted from test/fixtures/api-contract.json:\n  ' +
      problems.join('\n  '));
    process.exit(1);
  }
}

const initial = arg('scenario', 'connected');
if (!SCENARIOS[initial]) {
  console.error('Unknown scenario "' + initial + '". Choose from: ' + Object.keys(SCENARIOS).join(', '));
  process.exit(1);
}
setScenario(initial);
checkContract();

server.listen(PORT, () => {
  console.log(`Web UI:     http://localhost:${PORT}/`);
  console.log(`Scenarios:  http://localhost:${PORT}/mock  (now: ${initial})`);
});
