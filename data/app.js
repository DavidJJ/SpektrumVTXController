const BAND_NAMES = ['Fatshark', 'Race', 'E', 'B', 'A'];

async function loadConfig() {
  const res = await fetch('/api/config');
  const cfg = await res.json();

  document.getElementById('band').value       = cfg.band ?? 1;
  document.getElementById('channel').value    = cfg.channel ?? 0;
  document.getElementById('powerLevel').value = cfg.powerLevel ?? 3;
  document.getElementById('wifiSsid').value   = cfg.wifiSsid ?? '';
  document.getElementById('wifiPass').value   = cfg.wifiPass ?? '';

  const tbody = document.getElementById('freqTable');
  tbody.innerHTML = '';
  (cfg.freqTable || []).forEach((row, b) => {
    const tr = document.createElement('tr');
    const th = document.createElement('td');
    th.textContent = `${b} ${BAND_NAMES[b] || ''}`;
    tr.appendChild(th);
    row.forEach((freq, c) => {
      const td = document.createElement('td');
      const input = document.createElement('input');
      input.type = 'number';
      input.id = `f_${b}_${c}`;
      input.value = freq;
      td.appendChild(input);
      tr.appendChild(td);
    });
    tbody.appendChild(tr);
  });
}

async function saveConfig() {
  const freqTable = [];
  for (let b = 0; b < 5; b++) {
    const row = [];
    for (let c = 0; c < 8; c++) {
      const el = document.getElementById(`f_${b}_${c}`);
      row.push(el ? parseInt(el.value, 10) : 0);
    }
    freqTable.push(row);
  }

  const cfg = {
    band:       parseInt(document.getElementById('band').value, 10),
    channel:    parseInt(document.getElementById('channel').value, 10),
    powerLevel: parseInt(document.getElementById('powerLevel').value, 10),
    wifiSsid:   document.getElementById('wifiSsid').value,
    wifiPass:   document.getElementById('wifiPass').value,
    freqTable,
    protocol:   'smartaudio',
  };

  const status = document.getElementById('status');
  try {
    const res = await fetch('/api/config', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify(cfg),
    });
    if (res.ok) {
      status.className = 'ok';
      status.textContent = 'Saved. Device will restart.';
    } else {
      status.className = 'err';
      status.textContent = `Error: ${res.status}`;
    }
  } catch (e) {
    status.className = 'err';
    status.textContent = `Network error: ${e.message}`;
  }
}

loadConfig();
