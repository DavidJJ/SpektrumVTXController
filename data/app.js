// Band index -> letter / full name (matches API freqTable row order: F=0,R=1,E=2,B=3,A=4)
var BAND       = ['F', 'R', 'E', 'B', 'A'];
var BAND_NAMES = ['Fatshark', 'Raceband', 'E', 'B', 'A'];
// Display order for collapsible groups
var BAND_ORDER = [0, 1, 2, 3, 4];
var bandExpanded = [true, false, false, false, false];

// Frequency-table limits (firmware VTX_FREQ_MIN_MHZ / VTX_FREQ_MAX_MHZ)
var FREQ_MIN = 5000;
var FREQ_MAX = 5999;

// Spektrum-defined power level ranges (fixed — cannot be changed by user)
var SPEKTRUM_POWER = [
  'Off',
  '1–14 mW',
  '15–25 mW',
  '26–99 mW',
  '100–299 mW',
  '300–600 mW',
  '601 mW+',
  'Manual',
];

var cfg = {
  band: 0, channel: 0, powerLevel: 3,
  wifiMode: 'ap', wifiSsid: '', wifiPass: '',
  apSsid: 'SRXL-VTX-CTRL', apPass: '', apChannel: 9,
  wifiAutoOff: true,
  protocol: 'smartaudio',
  receiver: 'auto',
  // 8 entries, one per Spektrum level (0-7).
  // outputValue = VTX protocol power value; outputLabel = display string.
  vtxPowerMap: [
    {outputValue: 0, outputLabel: 'Off'},   // 0: Off
    {outputValue: 1, outputLabel: '25'},    // 1: 1-14 mW
    {outputValue: 1, outputLabel: '25'},    // 2: 15-25 mW
    {outputValue: 2, outputLabel: '100'},   // 3: 26-99 mW
    {outputValue: 2, outputLabel: '100'},   // 4: 100-299 mW
    {outputValue: 3, outputLabel: '200'},   // 5: 300-600 mW
    {outputValue: 3, outputLabel: '200'},   // 6: 601 mW+
    {outputValue: 0, outputLabel: ''},      // 7: Manual
  ],
  freqTable: [
    [5740,5760,5780,5800,5820,5840,5860,5880], // F
    [5658,5695,5732,5769,5806,5843,5880,5917], // R
    [5705,5685,5665,5645,5885,5905,5925,5945], // E
    [5733,5752,5771,5790,5809,5828,5847,5866], // B
    [5865,5845,5825,5805,5785,5765,5745,5725], // A
  ],
};

var editTarget = null;
var deleteTarget = null;
var addCh = 1;

// ── SSE ──────────────────────────────────────────────────────────
var es = new EventSource('/api/events');

var lastState = null;

es.addEventListener('state', function(e) {
  lastState = JSON.parse(e.data);
  renderState(lastState);
});

// Redraws the status card. Also called after the config loads or changes,
// because labels come from the frequency table and power map, and the board
// only resends state when the state itself changes.
function renderState(s) {
  if (!s) return;
  var dot      = document.getElementById('vtxDot');
  var stText   = document.getElementById('vtxStatusText');
  var stSub    = document.getElementById('vtxStatusSub');
  var connDot  = document.getElementById('connDot');

  if (s.vtxLinked) {
    dot.className = 'dot dot-green';
    stText.textContent = 'Connected';
    connDot.className = 'conn-dot online';
  } else {
    dot.className = 'dot dot-gray';
    stText.textContent = 'No VTX';
    connDot.className = 'conn-dot';
  }

  if (s.vtxSettingsValid) {
    var ver = protocolLabel(s.vtxProtocol, s.vtxProtocolVersion);
    stSub.textContent = ver;
    document.getElementById('vtxBadge').textContent = ver;
    document.getElementById('st-freq').textContent  = vtxFreqText(s);
    document.getElementById('st-power').textContent = powerLabel(s);
    document.getElementById('st-pit').hidden     = !s.vtxPitMode;
    document.getElementById('st-pit-sep').hidden = !s.vtxPitMode;
  } else {
    stSub.textContent = 'No settings';
    document.getElementById('st-freq').textContent  = '— MHz';
    document.getElementById('st-power').textContent = '—';
  }

  var sync = syncLine(s);
  setSyncLine(sync[0], sync[1]);

  var rx = s.rxType === 'srxl2' ? 'SRXL2' : s.rxType === 'satellite' ? 'SAT' : 'RX';
  document.getElementById('st-srxl').textContent = rx + (s.srxlActive ? ' OK' : ' —');
}

function protocolLabel(protocol, version) {
  if (protocol === 'smartaudio') {
    return version === 21 ? 'SA V2.1' : version === 2 ? 'SA V2' : 'SA V1';
  }
  if (protocol === 'tramp')   return 'Tramp';
  if (protocol === 'openvtx') return 'OpenVTX';
  if (protocol === 'hdzero')  return 'HDZero';
  return protocol || 'VTX';
}

// "R1 · 5658 MHz". Names the channel by the given band/channel when known
// (5880 MHz is both F8 and R7), else by the first table match, else just MHz.
function freqText(freq, band, channel) {
  if (band != null && band < BAND.length && channel < 8) {
    return BAND[band] + (channel + 1) + ' · ' + freq + ' MHz';
  }
  for (var b = 0; b < cfg.freqTable.length; b++) {
    var c = cfg.freqTable[b].indexOf(freq);
    if (c >= 0) return BAND[b] + (c + 1) + ' · ' + freq + ' MHz';
  }
  return freq + ' MHz';
}

// Power-map label for a raw VTX power value, plus the value itself.
function powerValueText(value) {
  for (var i = 0; i < cfg.vtxPowerMap.length; i++) {
    var entry = cfg.vtxPowerMap[i];
    if (entry && entry.outputLabel && entry.outputValue === value) {
      return entry.outputLabel + ' (' + value + ')';
    }
  }
  return 'power ' + value;
}

function powerLabel(s) {
  var text = powerValueText(s.vtxPowerValue);
  if (s.vtxPowerDbm) text += ' · ' + s.vtxPowerDbm + ' dBm';
  return text;
}

// Channel the VTX is on: its own report, else the requested channel when the
// frequency matches it (protocols like Tramp only report MHz).
function vtxFreqText(s) {
  if (s.vtxBand !== 255) return freqText(s.vtxFreqMhz, s.vtxBand, s.vtxChannel);
  if (s.reqFreqMhz === s.vtxFreqMhz && s.reqBand !== 255) {
    return freqText(s.vtxFreqMhz, s.reqBand, s.reqChannel);
  }
  return freqText(s.vtxFreqMhz);
}

function requestText(s) {
  var parts = [];
  if (s.reqFreqMhz) parts.push(freqText(s.reqFreqMhz, s.reqBand, s.reqChannel));
  if (s.reqPowerValue != null) parts.push(powerValueText(s.reqPowerValue));
  return parts.join(', ');
}

// [cssClass, text] describing whether the VTX confirmed the last request.
function syncLine(s) {
  switch (s.vtxSync) {
    case 1: return ['pending', '⏳ Sending to VTX: ' + requestText(s)];
    case 2: return ['ok',      '✓ VTX confirmed ' + requestText(s)];
    case 3: return ['err',     '✗ VTX did not accept ' + requestText(s)];
    default: return ['', s.vtxSettingsValid ? 'No change requested since boot' : ''];
  }
}

function setSyncLine(cls, text) {
  var el = document.getElementById('st-sync');
  el.className   = 'sync-line ' + cls;
  el.textContent = text;
}

// The browser reconnects by itself; the board resends state on connect.
es.onerror = function() {
  document.getElementById('connDot').className  = 'conn-dot';
  document.getElementById('vtxDot').className   = 'dot dot-gray';
  document.getElementById('vtxStatusText').textContent = 'Controller unreachable';
  document.getElementById('vtxStatusSub').textContent  = 'Reconnecting… values below may be out of date';
  setSyncLine('', '');
};

// ── Load / Save config ────────────────────────────────────────────
async function loadConfig() {
  try {
    var res = await fetch('/api/config');
    if (!res.ok) return;
    var data = await res.json();
    if (data.band        != null) cfg.band        = data.band;
    if (data.channel     != null) cfg.channel     = data.channel;
    if (data.powerLevel  != null) cfg.powerLevel  = data.powerLevel;
    if (data.wifiMode    != null) cfg.wifiMode    = data.wifiMode;
    if (data.wifiSsid    != null) cfg.wifiSsid    = data.wifiSsid;
    if (data.wifiPass    != null) cfg.wifiPass    = data.wifiPass;
    if (data.apSsid      != null) cfg.apSsid      = data.apSsid;
    if (data.apPass      != null) cfg.apPass      = data.apPass;
    if (data.apChannel   != null) cfg.apChannel   = data.apChannel;
    if (data.wifiAutoOff != null) cfg.wifiAutoOff = data.wifiAutoOff;
    if (data.protocol    != null) cfg.protocol    = data.protocol;
    if (data.receiver    != null) cfg.receiver    = data.receiver;
    if (data.freqTable   && data.freqTable.length)   cfg.freqTable   = data.freqTable;
    if (data.vtxPowerMap && data.vtxPowerMap.length) cfg.vtxPowerMap = data.vtxPowerMap;
  } catch (err) {
    console.warn('loadConfig failed, using defaults');
  }
  renderAll();
  renderState(lastState);
  loadWifiStatus();
}

function renderAll() {
  document.getElementById('vtxBand').value    = cfg.band;
  document.getElementById('vtxChannel').value = cfg.channel;
  document.getElementById('vtxPower').value   = cfg.powerLevel;
  updateChips();

  document.getElementById('apSsid').value    = cfg.apSsid;
  document.getElementById('apPass').value    = cfg.apPass;
  document.getElementById('apChannel').value = cfg.apChannel;
  document.getElementById('clientSsid').value = cfg.wifiSsid;
  document.getElementById('clientPass').value  = cfg.wifiPass;
  document.getElementById('wifiAutoOff').checked = cfg.wifiAutoOff;
  setWifiMode(cfg.wifiMode, true);

  document.getElementById('vtxProtocol').value = cfg.protocol;
  document.getElementById('rxMode').value      = cfg.receiver;
  renderBandGroups();
  renderPowerMap();
}

function updateChips() {
  var entry = cfg.vtxPowerMap[cfg.powerLevel];
  document.getElementById('chipBand').textContent    = BAND[cfg.band] || '?';
  document.getElementById('chipChannel').textContent = cfg.channel + 1;
  // What this level actually sends to the VTX, per the power map
  document.getElementById('chipPower').textContent   =
    !entry ? '?' : (entry.outputLabel || 'value ' + entry.outputValue);
}

// `extra` adds request-only fields, e.g. {restart: true}
async function postConfig(extra) {
  return fetch('/api/config', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify(Object.assign({
      band:       cfg.band,
      channel:    cfg.channel,
      powerLevel: cfg.powerLevel,
      wifiMode:   cfg.wifiMode,
      wifiSsid:   cfg.wifiSsid,
      wifiPass:   cfg.wifiPass,
      apSsid:     cfg.apSsid,
      apPass:     cfg.apPass,
      apChannel:  cfg.apChannel,
      wifiAutoOff: cfg.wifiAutoOff,
      protocol:   cfg.protocol,
      receiver:   cfg.receiver,
      freqTable:   cfg.freqTable,
      vtxPowerMap: cfg.vtxPowerMap,
    }, extra || {})),
  });
}

// ── Tabs ─────────────────────────────────────────────────────────
document.querySelectorAll('.tab').forEach(function(tab) {
  tab.addEventListener('click', function() {
    document.querySelectorAll('.tab').forEach(function(t) { t.classList.remove('active'); });
    document.querySelectorAll('.panel').forEach(function(p) { p.classList.remove('active'); });
    tab.classList.add('active');
    document.getElementById('panel-' + tab.dataset.tab).classList.add('active');
    if (tab.dataset.tab === 'wifi') loadWifiStatus();
  });
});

// ── VTX Tab ───────────────────────────────────────────────────────
// Progress and the VTX's answer show in the status card's sync line, which
// the board's state updates drive. Only failures before the request reaches
// the controller are written there from here; the next state replaces them.
async function applyVtxSettings() {
  var band    = parseInt(document.getElementById('vtxBand').value);
  var channel = parseInt(document.getElementById('vtxChannel').value);
  if (!cfg.freqTable[band][channel]) {
    setSyncLine('err', '✗ ' + BAND[band] + (channel + 1) + ' has no frequency set. Add one under Config first.');
    return;
  }
  cfg.band       = band;
  cfg.channel    = channel;
  cfg.powerLevel = parseInt(document.getElementById('vtxPower').value);
  updateChips();
  try {
    var res = await fetch('/api/vtx', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({ band: cfg.band, channel: cfg.channel, powerLevel: cfg.powerLevel }),
    });
    if (!res.ok) setSyncLine('err', '✗ Not sent: ' + await errorText(res));
  } catch (err) {
    setSyncLine('err', '✗ Not sent: network error');
  }
}

// ── WiFi Tab ──────────────────────────────────────────────────────
function setWifiMode(mode, silent) {
  cfg.wifiMode = mode;
  var isAp = mode === 'ap';
  var apBtn = document.getElementById('modeApBtn');
  var clientBtn = document.getElementById('modeClientBtn');
  apBtn.classList.toggle('active', isAp);
  clientBtn.classList.toggle('active', !isAp);
  apBtn.setAttribute('aria-selected', isAp);
  clientBtn.setAttribute('aria-selected', !isAp);
  document.getElementById('apSection').classList.toggle('hidden', !isAp);
  document.getElementById('clientSection').classList.toggle('hidden', isAp);
  document.getElementById('clientStatusCard').classList.toggle('hidden', isAp);
}

async function saveWifiSettings() {
  var isAp = cfg.wifiMode === 'ap';
  var msgEl = document.getElementById(isAp ? 'wifiMsg' : 'clientMsg');
  if (isAp) {
    // WPA2 needs 8-63 characters; anything else and the hotspot won't start
    var pass = document.getElementById('apPass').value;
    if (pass.length > 0 && (pass.length < 8 || pass.length > 63)) {
      showMsg(msgEl, 'err', 'Hotspot password must be 8–63 characters, or empty for an open network.');
      return;
    }
    cfg.apSsid    = document.getElementById('apSsid').value;
    cfg.apPass    = document.getElementById('apPass').value;
    cfg.apChannel = parseInt(document.getElementById('apChannel').value);
  } else {
    cfg.wifiSsid = document.getElementById('clientSsid').value;
    cfg.wifiPass = document.getElementById('clientPass').value;
  }
  try {
    var res = await fetch('/api/config', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({
        band: cfg.band, channel: cfg.channel, powerLevel: cfg.powerLevel,
        wifiMode: cfg.wifiMode, wifiSsid: cfg.wifiSsid, wifiPass: cfg.wifiPass,
        apSsid: cfg.apSsid, apPass: cfg.apPass, apChannel: cfg.apChannel,
        protocol: cfg.protocol, freqTable: cfg.freqTable,
        restart: true,
      }),
    });
    showMsg(msgEl, res.ok ? 'ok' : 'err',
      res.ok ? 'Saved. Device will restart.' : 'Error: ' + res.status);
  } catch (err) {
    showMsg(msgEl, 'err', 'Network error');
  }
}

// Applies live on the controller: no restart
async function saveWifiAutoOff() {
  var box = document.getElementById('wifiAutoOff');
  var msg = document.getElementById('autoOffMsg');
  cfg.wifiAutoOff = box.checked;
  try {
    var res = await postConfig();
    if (!res.ok) throw new Error(await errorText(res));
    showMsg(msg, 'ok', cfg.wifiAutoOff
      ? 'Saved. Wi-Fi will turn off once the receiver has been linked for 3 seconds.'
      : 'Saved. Wi-Fi stays on.');
  } catch (err) {
    cfg.wifiAutoOff = !box.checked;
    box.checked = cfg.wifiAutoOff;
    showMsg(msg, 'err', 'Not saved: ' + (err.message || 'network error'));
  }
}

// The board scans in the background: 202 means "still scanning", poll again.
async function scanNetworks() {
  var list = document.getElementById('networkList');
  list.innerHTML = '<div class="network-empty">Scanning…</div>';
  var deadline = Date.now() + 15000;
  try {
    while (Date.now() < deadline) {
      var res = await fetch('/api/scan');
      if (res.status === 200) {
        renderNetworks(await res.json());
        return;
      }
      if (res.status !== 202) throw new Error(res.status);
      await new Promise(function(r) { setTimeout(r, 500); });
    }
    list.innerHTML = '<div class="network-empty">Scan timed out.</div>';
  } catch (err) {
    list.innerHTML = '<div class="network-empty">Scan failed.</div>';
  }
}

async function loadWifiStatus() {
  try {
    var res = await fetch('/api/wifi');
    if (!res.ok) return;
    var w = await res.json();
    document.getElementById('connStatusDot').className = 'dot ' + (w.connected ? 'dot-green' : 'dot-gray');
    document.getElementById('connStatusText').textContent =
      w.connected ? 'Connected to ' + w.ssid : 'Not connected (running hotspot "' + w.ssid + '")';
    document.getElementById('connIp').textContent = w.connected ? w.ip : '—';
    document.getElementById('connGw').textContent = w.connected ? w.gateway : '—';
    if (!w.connected) document.getElementById('apAddressVal').textContent = w.ip;
    // Named after the hotspot in both modes (Bonjour/mDNS)
    var host = w.hostname ? w.hostname + '.local' : '—';
    document.getElementById('apHostVal').textContent = host;
    document.getElementById('connHost').textContent  = host;
  } catch (err) {
    console.warn('loadWifiStatus failed');
  }
}

function renderNetworks(networks) {
  var list = document.getElementById('networkList');
  if (!networks || !networks.length) {
    list.innerHTML = '<div class="network-empty">No networks found.</div>';
    return;
  }
  list.innerHTML = networks.map(function(n) {
    var level = n.rssi >= -55 ? 4 : n.rssi >= -65 ? 3 : n.rssi >= -75 ? 2 : 1;
    var bars = [1,2,3,4].map(function(i) {
      return '<div class="signal-bar' + (i <= level ? ' on' : '') + '" style="height:' + (i*3+2) + 'px"></div>';
    }).join('');
    return '<div class="network-item" onclick="selectNetwork(\'' + esc(n.ssid) + '\')">'
      + '<div class="network-info">'
      + '<span class="network-name">' + esc(n.ssid) + '</span>'
      + '<span class="network-sec">' + (n.secure ? 'WPA2' : 'Open') + '</span>'
      + '</div>'
      + '<div class="signal-bars">' + bars + '</div>'
      + '</div>';
  }).join('');
}

function selectNetwork(ssid) {
  document.getElementById('clientSsid').value = ssid;
  document.querySelectorAll('.network-item').forEach(function(el) {
    el.classList.toggle('selected',
      el.querySelector('.network-name').textContent === ssid);
  });
}

function togglePassVis(id, btn) {
  var input = document.getElementById(id);
  if (input.type === 'password') { input.type = 'text';     btn.textContent = '🙈'; }
  else                           { input.type = 'password'; btn.textContent = '👁'; }
}

// ── Config Tab ────────────────────────────────────────────────────
// The protocol driver and the receiver are chosen at boot, so a change only
// takes effect through Save Config, which makes the controller restart.
function saveProtocol() {
  var msg = document.getElementById('configMsg');
  if (document.getElementById('vtxProtocol').value === cfg.protocol &&
      document.getElementById('rxMode').value === cfg.receiver) {
    msg.className = 'status-msg';
    return;
  }
  msg.className   = 'status-msg pending';
  msg.textContent = 'Press Save Config to apply. The controller will restart.';
}

async function saveConfig() {
  cfg.protocol = document.getElementById('vtxProtocol').value;
  cfg.receiver = document.getElementById('rxMode').value;
  var msg = document.getElementById('configMsg');
  try {
    var res = await postConfig();
    if (!res.ok) {
      showMsg(msg, 'err', 'Error: ' + await errorText(res));
      return;
    }
    var body = await res.json();
    showMsg(msg, 'ok', body.restart ? 'Saved. The controller is restarting to apply it…'
                                    : 'Config saved.');
  } catch (err) {
    showMsg(msg, 'err', 'Network error');
  }
}

// The frequency table and the power map share one card, switched by its tabs.
function setConfigTable(which) {
  var freq = which === 'freq';
  var freqBtn = document.getElementById('tableFreqBtn');
  var pmapBtn = document.getElementById('tablePmapBtn');
  freqBtn.classList.toggle('active', freq);
  pmapBtn.classList.toggle('active', !freq);
  freqBtn.setAttribute('aria-selected', freq);
  pmapBtn.setAttribute('aria-selected', !freq);
  document.getElementById('freqCard').classList.toggle('hidden', !freq);
  document.getElementById('pmapCard').classList.toggle('hidden', freq);
}

function updateExportWarning() {
  document.getElementById('exportWifiWarn').classList.toggle('hidden',
    !document.getElementById('exportWifi').checked);
}

// Export asks for a file name first, defaulting to the hotspot name, so
// exports from several controllers don't all land as the same file.
var EXPORT_DEFAULT_NAME = 'spektrum-vtx-config';

// A name every OS accepts: characters that are illegal in file names somewhere
// (\ / : * ? " < > | and control characters) become hyphens, and a trailing
// ".json" is dropped because the page adds it.
function exportFileBase(name) {
  var base = String(name || '')
    .replace(/[\\/:*?"<>|\x00-\x1f]+/g, '-')
    .replace(/\.json$/i, '')
    .replace(/^[\s.-]+|[\s.-]+$/g, '');
  return base || EXPORT_DEFAULT_NAME;
}

function exportConfig() {
  var input = document.getElementById('exportName');
  input.value = exportFileBase(cfg.apSsid);
  document.getElementById('exportModalWifiWarn').classList.toggle('hidden',
    !document.getElementById('exportWifi').checked);
  showModal('exportModal');
  input.focus();
  input.select();
}

// Fetched rather than linked: the server's Content-Disposition names the file
// spektrum-vtx-config.json, and that wins over a link's download attribute.
async function confirmExport() {
  var wifi = document.getElementById('exportWifi').checked ? '1' : '0';
  var name = exportFileBase(document.getElementById('exportName').value) + '.json';
  var msg  = document.getElementById('configMsg');
  hideModal('exportModal');
  try {
    var res = await fetch('/api/export?wifi=' + wifi);
    if (!res.ok) {
      showMsg(msg, 'err', 'Export failed: ' + await errorText(res));
      return;
    }
    var url = URL.createObjectURL(await res.blob());
    var a = document.createElement('a');
    a.href = url;
    a.download = name;
    document.body.appendChild(a);
    a.click();
    a.remove();
    // Some browsers read the blob after click() returns
    setTimeout(function() { URL.revokeObjectURL(url); }, 10000);
    showMsg(msg, 'ok', 'Exported ' + name + '.');
  } catch (err) {
    showMsg(msg, 'err', 'Export failed: network error');
  }
}

function renderBandGroups() {
  var container = document.getElementById('freqBands');
  var html = '';

  BAND_ORDER.forEach(function(bi) {
    var freqs = cfg.freqTable[bi] || [];
    var isOpen = bandExpanded[bi];
    var setCount = freqs.filter(function(f) { return f > 0; }).length;

    html += '<div class="band-group" id="band-group-' + bi + '">'
      + '<div class="band-hdr" onclick="toggleBand(' + bi + ')">'
      + '<span class="band-chip">' + BAND[bi] + '</span>'
      + '<span class="band-hdr-name">' + BAND_NAMES[bi] + '</span>'
      + '<span class="band-hdr-count">' + setCount + '/8</span>'
      + '<button class="band-add-btn" onclick="event.stopPropagation();showAddDialog(' + bi + ')" title="Add">+</button>'
      + '<span class="band-chevron' + (isOpen ? ' open' : '') + '">›</span>'
      + '</div>';

    html += '<div class="band-rows' + (isOpen ? '' : ' hidden') + '">';
    for (var ci = 0; ci < 8; ci++) {
      var freq = freqs[ci] || 0;
      html += '<div class="band-row' + (ci % 2 ? ' band-row-alt' : '') + '">'
        + '<span class="ch-label">CH ' + (ci + 1) + '</span>';
      if (freq) {
        html += '<span class="ch-freq">' + freq + ' MHz</span>'
          + '<div class="row-actions">'
          + '<button class="icon-btn" onclick="showEditDialog(' + bi + ',' + ci + ')" title="Edit">✎</button>'
          + '<button class="icon-btn danger" onclick="showDeleteDialog(' + bi + ',' + ci + ')" title="Delete">🗑</button>'
          + '</div>';
      } else {
        html += '<span class="ch-freq ch-empty">—</span>'
          + '<div class="row-actions">'
          + '<button class="icon-btn accent" onclick="showAddDialog(' + bi + ',' + (ci + 1) + ')" title="Set">+</button>'
          + '</div>';
      }
      html += '</div>';
    }
    html += '</div></div>';
  });

  container.innerHTML = html;
}

function toggleBand(bi) {
  bandExpanded[bi] = !bandExpanded[bi];
  var group = document.getElementById('band-group-' + bi);
  group.querySelector('.band-rows').classList.toggle('hidden', !bandExpanded[bi]);
  group.querySelector('.band-chevron').classList.toggle('open', bandExpanded[bi]);
}

// ── Spektrum → VTX Power Mapping (4-column table) ────────────────
function renderPowerMap() {
  var container = document.getElementById('powerMapRows');
  if (!container) return;
  var html = '';
  SPEKTRUM_POWER.forEach(function(range, i) {
    var entry = cfg.vtxPowerMap[i] || {outputValue: 0, outputLabel: ''};
    html += '<div class="pmap-row">'
      + '<span class="pmap-in-val">' + i + '</span>'
      + '<span class="pmap-in-lbl">' + range + '</span>'
      + '<input class="pmap-out-val" type="number" min="0" max="9999" value="' + entry.outputValue
      + '" onchange="setPowerMapField(' + i + ',\'outputValue\',this.value)" placeholder="0">'
      + '<input class="pmap-out-lbl" type="text" maxlength="12" value="' + esc(entry.outputLabel)
      + '" onchange="setPowerMapField(' + i + ',\'outputLabel\',this.value)" placeholder="">'
      + '</div>';
  });
  container.innerHTML = html;
}

function setPowerMapField(i, field, val) {
  if (!cfg.vtxPowerMap[i]) cfg.vtxPowerMap[i] = {outputValue: 0, outputLabel: ''};
  if (field === 'outputValue') cfg.vtxPowerMap[i].outputValue = parseInt(val) || 0;
  else                         cfg.vtxPowerMap[i].outputLabel = val;
  postConfig().catch(function(){});
  updateChips();
  renderState(lastState);
}

// ── Add Dialog ────────────────────────────────────────────────────
function showAddDialog(bi, ch) {
  addCh = ch || 1;
  document.getElementById('addBand').value = (bi != null) ? bi : '';
  document.getElementById('addChannelVal').textContent = addCh;
  document.getElementById('addFreq').value = '';
  showModal('addModal');
}

function stepChannel(delta) {
  addCh = Math.min(8, Math.max(1, addCh + delta));
  document.getElementById('addChannelVal').textContent = addCh;
}

function confirmAdd() {
  var bandVal = document.getElementById('addBand').value;
  var freq    = parseInt(document.getElementById('addFreq').value);
  if (bandVal === '') { alert('Please select a band.'); return; }
  if (!validFreq(freq)) {
    alert('Enter a frequency from ' + FREQ_MIN + ' to ' + FREQ_MAX + ' MHz.');
    return;
  }
  var bi = parseInt(bandVal);
  var ci = addCh - 1;
  cfg.freqTable[bi][ci] = freq;
  renderBandGroups();
  renderState(lastState);
  hideModal('addModal');
  postConfig().catch(function(){});
}

// ── Edit Dialog ───────────────────────────────────────────────────
function showEditDialog(bi, ci) {
  editTarget = {bi: bi, ci: ci};
  var freq = cfg.freqTable[bi][ci];
  document.getElementById('editBandLabel').textContent    = BAND[bi];
  document.getElementById('editChannelLabel').textContent = ci + 1;
  document.getElementById('editFreq').value               = freq;
  document.getElementById('editEntryChip').textContent    =
    'Band ' + BAND[bi] + '  ·  Channel ' + (ci + 1) + '  ·  ' + freq + ' MHz';
  showModal('editModal');
}

function confirmEdit() {
  if (!editTarget) return;
  var freq = parseInt(document.getElementById('editFreq').value);
  if (!validFreq(freq)) {
    alert('Enter a frequency from ' + FREQ_MIN + ' to ' + FREQ_MAX + ' MHz.');
    return;
  }
  cfg.freqTable[editTarget.bi][editTarget.ci] = freq;
  renderBandGroups();
  renderState(lastState);
  hideModal('editModal');
  postConfig().catch(function(){});
  editTarget = null;
}

// ── Delete Dialog ─────────────────────────────────────────────────
function showDeleteDialog(bi, ci) {
  deleteTarget = {bi: bi, ci: ci};
  var freq = cfg.freqTable[bi][ci];
  document.getElementById('deleteDesc').textContent =
    'This will remove Band ' + BAND[bi] + ' / Channel ' + (ci + 1) + ' / ' + freq
    + ' MHz from the VTX table. This action cannot be undone.';
  showModal('deleteModal');
}

function confirmDelete() {
  if (!deleteTarget) return;
  cfg.freqTable[deleteTarget.bi][deleteTarget.ci] = 0;
  renderBandGroups();
  renderState(lastState);
  hideModal('deleteModal');
  postConfig().catch(function(){});
  deleteTarget = null;
}

// ── File Imports ──────────────────────────────────────────────────
// Two imports share one hidden file input:
//   'vtxctlr'    — this controller's own export, a full restore
//   'betaflight' — a Betaflight VTX table file, which
//                  only fills the frequency table and the power map
// Each one recognises the other's file and points the user to it, instead
// of half-loading it.
var importKind = null;

function importFile(kind) {
  importKind = kind;
  document.getElementById('jsonUpload').click();
}

function handleJsonUpload(event) {
  var file = event.target.files[0];
  var kind = importKind;
  event.target.value = '';
  if (!file || !kind) return;
  var msg = document.getElementById('configMsg');
  var reader = new FileReader();
  reader.onload = function(e) {
    var data;
    try {
      data = JSON.parse(e.target.result);
    } catch (err) {
      showMsg(msg, 'err', 'Not a JSON file.');
      return;
    }
    if (!data || typeof data !== 'object' || Array.isArray(data)) {
      showMsg(msg, 'err', 'Unrecognised file.');
      return;
    }
    if (kind === 'betaflight') applyBetaflightImport(data, msg);
    else                       applyVtxctlrImport(data, msg);
  };
  reader.readAsText(file);
}

function isVtxctlrFile(data) {
  return typeof data.version === 'number' && !!(data.freqTable || data.vtxPowerMap);
}

function applyBetaflightImport(data, msg) {
  if (!data.vtx_table) {
    showMsg(msg, 'err', isVtxctlrFile(data)
      ? 'This is a VTXCTLR config. Use Import VTXCTLR Config instead.'
      : 'Not a Betaflight VTX table: no "vtx_table".');
    return;
  }
  var result = importBetaflightTable(data.vtx_table);
  if (result.error) {
    showMsg(msg, 'err', result.error);
    return;
  }
  cfg.freqTable = result.table;
  if (result.powerMap) cfg.vtxPowerMap = result.powerMap;
  renderBandGroups();
  renderPowerMap();
  updateChips();
  renderState(lastState);
  postConfig().catch(function(){});
  // Long enough to read the bands and the power mapping it chose
  showMsg(msg, 'ok', result.note, 30000);
}

// Restores a file from Export Config. Every field is optional, as on the
// device (VtxConfig::fromJson), so a file exported without Wi-Fi keeps this
// unit's network setup. All fields are checked before anything is applied.
var WIFI_KEYS = ['wifiMode', 'wifiSsid', 'wifiPass', 'apSsid', 'apPass', 'apChannel'];
var EXPORT_VERSION = 1;  // firmware VtxConfig::EXPORT_VERSION

async function applyVtxctlrImport(data, msg) {
  var parsed = parseVtxctlrConfig(data);
  if (parsed.error) {
    showMsg(msg, 'err', parsed.error);
    return;
  }
  var next = parsed.config;
  var wifiChanged = WIFI_KEYS.some(function(k) {
    return k in next && next[k] !== cfg[k];
  });
  var protocolChanged = ('protocol' in next && next.protocol !== cfg.protocol) ||
                        ('receiver' in next && next.receiver !== cfg.receiver);
  Object.keys(next).forEach(function(k) { cfg[k] = next[k]; });
  renderAll();
  renderState(lastState);

  var note = 'Restored ' + parsed.restored.join(', ') + '.';
  if (parsed.skipped.length) note += ' Skipped (invalid): ' + parsed.skipped.join(', ') + '.';
  try {
    // A protocol change restarts on its own; Wi-Fi needs asking for
    var res = await postConfig(wifiChanged ? {restart: true} : null);
    if (!res.ok) {
      showMsg(msg, 'err', 'Error: ' + await errorText(res));
      return;
    }
    var body = await res.json();
    if (body.restart) {
      note += ' The controller is restarting to apply the '
        + (protocolChanged && wifiChanged ? 'protocol, receiver and Wi-Fi settings'
           : protocolChanged ? 'protocol and receiver' : 'Wi-Fi settings') + '…';
    }
    showMsg(msg, 'ok', note, 30000);
  } catch (err) {
    showMsg(msg, 'err', 'Network error');
  }
}

// Returns {config, restored, skipped} with only the valid fields, or {error}.
function parseVtxctlrConfig(data) {
  if (data.vtx_table) {
    return {error: 'This is a Betaflight VTX table. Use Import Betaflight VTX Table instead.'};
  }
  if (!isVtxctlrFile(data)) {
    return {error: 'Not a VTXCTLR config: expected "version" and "freqTable" from Export Config.'};
  }
  if (data.version > EXPORT_VERSION) {
    return {error: 'This file is format version ' + data.version + '; this firmware reads up to '
      + EXPORT_VERSION + '. Update the firmware first.'};
  }
  var config = {}, restored = [], skipped = [];
  function take(key, ok, label) {
    if (!(key in data)) return;
    if (ok(data[key])) { config[key] = data[key]; if (label) restored.push(label); }
    else skipped.push(key);
  }
  function isInt(v, lo, hi) { return Number.isInteger(v) && v >= lo && v <= hi; }
  function isStr(v, max) { return typeof v === 'string' && v.length <= max; }

  if ('freqTable' in data) {
    var ft = importFreqTable(data.freqTable);
    if (ft.error) return {error: 'Frequency table: ' + ft.error};
    config.freqTable = ft.table;
    restored.push('frequency table');
  }
  if ('vtxPowerMap' in data) {
    var pm = data.vtxPowerMap;
    var pmOk = Array.isArray(pm) && pm.length === SPEKTRUM_POWER.length && pm.every(function(e) {
      return e && isInt(e.outputValue, 0, 9999) && isStr(e.outputLabel, 12);
    });
    if (!pmOk) return {error: 'Power map must have ' + SPEKTRUM_POWER.length
      + ' entries, each a value 0–9999 and a label up to 12 characters.'};
    config.vtxPowerMap = pm.map(function(e) {
      return {outputValue: e.outputValue, outputLabel: e.outputLabel};
    });
    restored.push('power map');
  }
  var protocols = Array.prototype.map.call(
    document.getElementById('vtxProtocol').options, function(o) { return o.value; });
  take('protocol', function(v) { return protocols.indexOf(v) >= 0; }, 'protocol');
  var receivers = Array.prototype.map.call(
    document.getElementById('rxMode').options, function(o) { return o.value; });
  take('receiver', function(v) { return receivers.indexOf(v) >= 0; }, 'receiver');
  take('band',       function(v) { return isInt(v, 0, BAND.length - 1); });
  take('channel',    function(v) { return isInt(v, 0, 7); });
  take('powerLevel', function(v) { return isInt(v, 0, SPEKTRUM_POWER.length - 1); });
  if ('band' in config || 'channel' in config || 'powerLevel' in config) {
    restored.push('band/channel/power');
  }
  take('wifiMode',  function(v) { return v === 'ap' || v === 'client'; });
  take('wifiSsid',  function(v) { return isStr(v, 32); });
  take('wifiPass',  function(v) { return isStr(v, 63); });
  take('apSsid',    function(v) { return isStr(v, 32); });
  take('apPass',    function(v) {
    return typeof v === 'string' && (v.length === 0 || (v.length >= 8 && v.length <= 63));
  });
  take('apChannel', function(v) { return isInt(v, 1, 13); });
  take('wifiAutoOff', function(v) { return typeof v === 'boolean'; }, 'Wi-Fi auto-off');
  if (WIFI_KEYS.some(function(k) { return k in config; })) restored.push('Wi-Fi settings');
  if (!restored.length) return {error: 'Nothing to restore in this file.'};
  return {config: config, restored: restored, skipped: skipped};
}

function validFreq(f) {
  return typeof f === 'number' && f >= FREQ_MIN && f <= FREQ_MAX;
}

function importFreqTable(table) {
  if (!Array.isArray(table) || table.length !== BAND.length) {
    return {error: 'freqTable must have ' + BAND.length + ' bands (F, R, E, B, A).'};
  }
  for (var b = 0; b < table.length; b++) {
    if (!Array.isArray(table[b]) || table[b].length !== 8) {
      return {error: 'Band ' + BAND[b] + ' must have 8 channels.'};
    }
    for (var c = 0; c < 8; c++) {
      if (table[b][c] !== 0 && !validFreq(table[b][c])) {
        return {error: BAND[b] + (c + 1) + ': ' + table[b][c] + ' is not 0 or ' + FREQ_MIN + '–' + FREQ_MAX + ' MHz.'};
      }
    }
  }
  return {table: table, note: 'Frequency table imported.'};
}

function importBetaflightTable(vt) {
  if (!vt || !Array.isArray(vt.bands_list)) return {error: 'Betaflight file has no bands_list.'};
  var table = cfg.freqTable.map(function(row) { return row.slice(); });
  var used = [], skipped = [];
  vt.bands_list.forEach(function(band) {
    var bi = BAND.indexOf(String(band.letter || '').toUpperCase());
    var freqs = band.frequencies || [];
    var ok = bi >= 0 && freqs.length === 8 &&
             freqs.every(function(f) { return f === 0 || validFreq(f); });
    if (!ok) { skipped.push(band.letter || band.name || '?'); return; }
    table[bi] = freqs.slice();
    used.push(band.letter);
  });
  if (!used.length) return {error: 'No bands in the file match F, R, E, B or A.'};
  var note = 'Imported bands ' + used.join(', ') + '.';
  if (skipped.length) note += ' Skipped: ' + skipped.join(', ') + '.';
  var result = {table: table, note: note};
  var power = mapBetaflightPower(vt.powerlevels_list, cfg.vtxPowerMap);
  if (power) {
    result.powerMap = power.map;
    result.note += ' ' + power.note;
  }
  return result;
}

// Top of each Spektrum power range in mW, indexed like SPEKTRUM_POWER.
// Off (0) and Manual (7) are not ranges, so an import leaves them alone.
var SPEKTRUM_POWER_MAX_MW = [null, 14, 25, 99, 299, 600, Infinity, null];

// Best guess from a Betaflight powerlevels_list to Spektrum's levels 1-6.
// The label is taken as the mW figure, since `value` is whatever the VTX
// protocol wants (an index for SmartAudio 1/2, dBm for 2.1, mW for Tramp);
// a label that isn't a number falls back to the value. Each Spektrum level
// gets the strongest Betaflight level that stays within its range, or the
// weakest one if every level is above it, so the guess never overshoots
// except where the VTX has nothing lower. Returns null when nothing usable.
function mapBetaflightPower(list, current) {
  if (!Array.isArray(list)) return null;
  var levels = [];
  list.forEach(function(p) {
    if (!p || typeof p.value !== 'number' || p.value < 0 || p.value > 9999) return;
    var label = String(p.label == null ? '' : p.label).trim().slice(0, 12);
    var mw = parseFloat(label);
    if (!(mw > 0)) mw = p.value;
    if (!(mw > 0)) return;
    levels.push({value: Math.round(p.value), label: label || String(p.value), mw: mw});
  });
  if (!levels.length) return null;
  levels.sort(function(a, b) { return a.mw - b.mw; });

  var map = [];
  for (var i = 0; i < SPEKTRUM_POWER.length; i++) {
    var cur = current && current[i];
    map.push(cur ? {outputValue: cur.outputValue, outputLabel: cur.outputLabel}
                 : {outputValue: 0, outputLabel: ''});
  }
  var groups = [];  // runs of Spektrum levels sharing one Betaflight level
  for (var lvl = 1; lvl <= 6; lvl++) {
    var pick = levels[0];
    levels.forEach(function(l) { if (l.mw <= SPEKTRUM_POWER_MAX_MW[lvl]) pick = l; });
    map[lvl] = {outputValue: pick.value, outputLabel: pick.label};
    var last = groups[groups.length - 1];
    if (last && last.pick === pick) last.to = lvl;
    else groups.push({from: lvl, to: lvl, pick: pick});
  }
  var unused = levels.filter(function(l) {
    return !groups.some(function(g) { return g.pick === l; });
  });
  var note = 'Power map: ' + groups.map(function(g) {
    return (g.from === g.to ? g.from : g.from + '–' + g.to) + ' → ' + g.pick.label
      + (g.pick.label === String(g.pick.value) ? '' : ' (' + g.pick.value + ')');
  }).join(', ') + '.';
  if (unused.length) {
    note += ' Not used: ' + unused.map(function(l) { return l.label; }).join(', ') + '.';
  }
  return {map: map, note: note + ' Check it below.'};
}

// ── Modals ────────────────────────────────────────────────────────
function showModal(id) { document.getElementById(id).classList.remove('hidden'); }
function hideModal(id) { document.getElementById(id).classList.add('hidden'); }

function overlayClick(event, id) {
  if (event.target === event.currentTarget) hideModal(id);
}

// ── Helpers ───────────────────────────────────────────────────────
async function errorText(res) {
  try {
    var body = await res.json();
    if (body && body.error) return body.error;
  } catch (err) {}
  return 'HTTP ' + res.status;
}

function showMsg(el, type, text, holdMs) {
  el.className = 'status-msg ' + type;
  el.textContent = text;
  clearTimeout(el._hideTimer);
  el._hideTimer = setTimeout(function() { el.className = 'status-msg'; }, holdMs || 6000);
}

function esc(s) {
  return String(s)
    .replace(/&/g, '&amp;')
    .replace(/</g, '&lt;')
    .replace(/>/g, '&gt;')
    .replace(/"/g, '&quot;')
    .replace(/'/g, '&#39;');
}

// ── Boot ─────────────────────────────────────────────────────────
loadConfig();
