// Band index -> letter / full name (matches API freqTable row order: F=0,R=1,E=2,B=3,A=4)
var BAND       = ['F', 'R', 'E', 'B', 'A'];
var BAND_NAMES = ['Fatshark', 'Raceband', 'E', 'B', 'A'];
// Display order for collapsible groups
var BAND_ORDER = [0, 1, 2, 3, 4];
var bandExpanded = [true, false, false, false, false];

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
  apSsid: 'ESP32-VTX', apPass: '', apChannel: 3,
  protocol: 'smartaudio',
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
  var s = JSON.parse(e.data);
  lastState = s;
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
  var syncEl = document.getElementById('st-sync');
  syncEl.className   = 'sync-line ' + sync[0];
  syncEl.textContent = sync[1];

  document.getElementById('st-srxl').textContent = s.srxlActive ? 'SRXL OK' : 'SRXL —';
});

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
      return entry.outputLabel + ' mW (' + value + ')';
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

es.onerror = function() {
  document.getElementById('connDot').className = 'conn-dot';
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
    if (data.protocol    != null) cfg.protocol    = data.protocol;
    if (data.freqTable   && data.freqTable.length)   cfg.freqTable   = data.freqTable;
    if (data.vtxPowerMap && data.vtxPowerMap.length) cfg.vtxPowerMap = data.vtxPowerMap;
  } catch (err) {
    console.warn('loadConfig failed, using defaults');
  }
  renderAll();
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
  setWifiMode(cfg.wifiMode, true);

  document.getElementById('vtxProtocol').value = cfg.protocol;
  renderBandGroups();
  renderPowerMap();
}

function updateChips() {
  var mwMap = ['Off','14mW','25mW','99mW','200mW','400mW','601+'];
  document.getElementById('chipBand').textContent    = BAND[cfg.band] || '?';
  document.getElementById('chipChannel').textContent = cfg.channel + 1;
  document.getElementById('chipPower').textContent   = mwMap[cfg.powerLevel] || '?';
}

async function postConfig() {
  return fetch('/api/config', {
    method: 'POST',
    headers: {'Content-Type': 'application/json'},
    body: JSON.stringify({
      band:       cfg.band,
      channel:    cfg.channel,
      powerLevel: cfg.powerLevel,
      wifiMode:   cfg.wifiMode,
      wifiSsid:   cfg.wifiSsid,
      wifiPass:   cfg.wifiPass,
      apSsid:     cfg.apSsid,
      apPass:     cfg.apPass,
      apChannel:  cfg.apChannel,
      protocol:   cfg.protocol,
      freqTable:   cfg.freqTable,
      vtxPowerMap: cfg.vtxPowerMap,
    }),
  });
}

// ── Tabs ─────────────────────────────────────────────────────────
document.querySelectorAll('.tab').forEach(function(tab) {
  tab.addEventListener('click', function() {
    document.querySelectorAll('.tab').forEach(function(t) { t.classList.remove('active'); });
    document.querySelectorAll('.panel').forEach(function(p) { p.classList.remove('active'); });
    tab.classList.add('active');
    document.getElementById('panel-' + tab.dataset.tab).classList.add('active');
  });
});

// ── VTX Tab ───────────────────────────────────────────────────────
async function applyVtxSettings() {
  cfg.band       = parseInt(document.getElementById('vtxBand').value);
  cfg.channel    = parseInt(document.getElementById('vtxChannel').value);
  cfg.powerLevel = parseInt(document.getElementById('vtxPower').value);
  updateChips();
  var msg = document.getElementById('vtxMsg');
  try {
    var res = await fetch('/api/vtx', {
      method: 'POST',
      headers: {'Content-Type': 'application/json'},
      body: JSON.stringify({ band: cfg.band, channel: cfg.channel, powerLevel: cfg.powerLevel }),
    });
    if (!res.ok) {
      showMsg(msg, 'err', 'Error: ' + res.status);
      return;
    }
    // The firmware only queued the request; wait for the VTX to report it back.
    var body = await res.json();
    msg.className   = 'status-msg pending';
    msg.textContent = 'Sent. Waiting for the VTX to confirm…';
    waitForVtx(msg, body.seq, Date.now() + 8000);
  } catch (err) {
    showMsg(msg, 'err', 'Network error');
  }
}

// Waits until the state shows the firmware acted on request `seq`, then
// reports what the VTX itself read back.
function waitForVtx(msg, seq, deadline) {
  var s = lastState;
  if (s && s.reqSeq === seq) {
    if (s.vtxSync === 2) {
      showMsg(msg, 'ok', 'VTX confirmed: ' + vtxFreqText(s) + ', ' + powerLabel(s));
      return;
    }
    if (s.vtxSync === 3) {
      showMsg(msg, 'err', 'VTX did not accept. Requested ' + requestText(s) +
                          '; VTX reports ' + vtxFreqText(s) + ', ' + powerLabel(s));
      return;
    }
  }
  if (Date.now() > deadline) {
    var why = !s ? 'no status from the controller'
            : s.reqSeq !== seq ? 'the controller has not picked up the request'
            : !s.vtxLinked ? 'the VTX is not responding'
            : 'requested ' + requestText(s) + '; VTX reports ' + vtxFreqText(s) + ', ' + powerLabel(s);
    showMsg(msg, 'err', 'No confirmation: ' + why + '.');
    return;
  }
  setTimeout(function() { waitForVtx(msg, seq, deadline); }, 250);
}

// ── WiFi Tab ──────────────────────────────────────────────────────
function setWifiMode(mode, silent) {
  cfg.wifiMode = mode;
  var isAp = mode === 'ap';
  document.getElementById('modeApBtn').classList.toggle('active', isAp);
  document.getElementById('modeClientBtn').classList.toggle('active', !isAp);
  document.getElementById('apSection').classList.toggle('hidden', !isAp);
  document.getElementById('clientSection').classList.toggle('hidden', isAp);
}

async function saveWifiSettings() {
  var isAp = cfg.wifiMode === 'ap';
  if (isAp) {
    cfg.apSsid    = document.getElementById('apSsid').value;
    cfg.apPass    = document.getElementById('apPass').value;
    cfg.apChannel = parseInt(document.getElementById('apChannel').value);
  } else {
    cfg.wifiSsid = document.getElementById('clientSsid').value;
    cfg.wifiPass = document.getElementById('clientPass').value;
  }
  var msgEl = document.getElementById(isAp ? 'wifiMsg' : 'clientMsg');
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

async function scanNetworks() {
  var list = document.getElementById('networkList');
  list.innerHTML = '<div class="network-empty">Scanning…</div>';
  try {
    var res = await fetch('/api/scan');
    var networks = await res.json();
    renderNetworks(networks);
  } catch (err) {
    list.innerHTML = '<div class="network-empty">Scan failed.</div>';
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
function saveProtocol() {
  cfg.protocol = document.getElementById('vtxProtocol').value;
}

async function saveConfig() {
  cfg.protocol = document.getElementById('vtxProtocol').value;
  var msg = document.getElementById('configMsg');
  try {
    var res = await postConfig();
    showMsg(msg, res.ok ? 'ok' : 'err', res.ok ? 'Config saved.' : 'Error: ' + res.status);
  } catch (err) {
    showMsg(msg, 'err', 'Network error');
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
  if (isNaN(freq) || freq < 5400 || freq > 6000) {
    alert('Enter a valid frequency (5400–6000 MHz).');
    return;
  }
  var bi = parseInt(bandVal);
  var ci = addCh - 1;
  cfg.freqTable[bi][ci] = freq;
  renderBandGroups();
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
  if (isNaN(freq) || freq < 5400 || freq > 6000) {
    alert('Enter a valid frequency (5400–6000 MHz).');
    return;
  }
  cfg.freqTable[editTarget.bi][editTarget.ci] = freq;
  renderBandGroups();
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
  hideModal('deleteModal');
  postConfig().catch(function(){});
  deleteTarget = null;
}

// ── JSON Upload ───────────────────────────────────────────────────
function uploadJson() {
  document.getElementById('jsonUpload').click();
}

function handleJsonUpload(event) {
  var file = event.target.files[0];
  if (!file) return;
  var reader = new FileReader();
  reader.onload = function(e) {
    try {
      var data = JSON.parse(e.target.result);
      if (data.freqTable) {
        cfg.freqTable = data.freqTable;
        renderBandGroups();
        postConfig().catch(function(){});
      }
    } catch (err) {
      alert('Invalid JSON file.');
    }
  };
  reader.readAsText(file);
  event.target.value = '';
}

// ── Modals ────────────────────────────────────────────────────────
function showModal(id) { document.getElementById(id).classList.remove('hidden'); }
function hideModal(id) { document.getElementById(id).classList.add('hidden'); }

function overlayClick(event, id) {
  if (event.target === event.currentTarget) hideModal(id);
}

// ── Helpers ───────────────────────────────────────────────────────
function showMsg(el, type, text) {
  el.className = 'status-msg ' + type;
  el.textContent = text;
  clearTimeout(el._hideTimer);
  el._hideTimer = setTimeout(function() { el.className = 'status-msg'; }, 6000);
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
