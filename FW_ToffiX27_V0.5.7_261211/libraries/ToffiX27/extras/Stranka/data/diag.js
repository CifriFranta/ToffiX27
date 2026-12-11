// Stránka Diagnostika robota Toffi X27: statistika tiku obsluhy na core 1, core 0 a Wi-Fi, surové hodnoty čidel.
//
// Robot posílá po WebSocketu (port 81) stav ({"type":"status",…}) 10× za sekundu – stejný jako pro hlavní stránku –
// a výpis knihovny ({"type":"log","text":…}). Příkazy zpět jako text: "statsreset" (vynulovat statistiku tiku),
// "test <…>" (test hardwaru, vykoná tik jen ve stoji), "ping" (stránka žije).

const SOCKET_PORT = 81;
const STALE_MS = 1500;          // bez stavu déle než tohle = „bez spojení“
const RECONNECT_MS = 3000;      // bez stavu déle než tohle = spojení zavřít a navázat znovu
const TICK_PERIOD_US = 2000;    // perioda tiku obsluhy (ToffiTick.h)
const LATE_WARN_US = 100;       // zpoždění tiku nad tuhle hranici je podezřelé
const WORK_WARN_US = 1000;      // práce v tiku nad polovinu periody je podezřelá
const SENSOR_COUNT = 16;
const LOG_MAX = 20000;          // kolik znaků výpis knihovny drží

let socket = null;
let lastStatusMs = 0;
let rateTicks = null;           // počet tiků na začátku měření rychlosti
let rateMs = 0;                 // čas začátku měření rychlosti – čas robota (status.ms), ne prohlížeče

// Počet čárek síly signálu 0–4 podle RSSI v dBm.
function wifiBars(rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -65) return 3;
  if (rssi >= -75) return 2;
  if (rssi >= -85) return 1;
  return 0;
}

// Pošle příkaz robotu; bez spojení se zahodí.
function send(command) {
  if (socket && socket.readyState === WebSocket.OPEN) socket.send(command);
}

// Text prvku podle id.
function setText(id, text) {
  document.getElementById(id).textContent = text;
}

// Číslo s mezerami po tisících.
function formatNumber(value) {
  return value.toLocaleString('cs-CZ');
}

// Doba běhu z ms jako h:mm:ss.
function formatUptime(ms) {
  const s = Math.floor(ms / 1000);
  const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60;
  return h + ':' + String(m).padStart(2, '0') + ':' + String(s % 60).padStart(2, '0');
}

// Kontrolka: bez stavu šedá, jinak zelená (v pořádku) nebo oranžová (podezřelé).
function setLamp(id, status, good) {
  const lamp = document.getElementById(id);
  lamp.classList.toggle('is-on', status !== null);
  lamp.classList.toggle('is-good', status !== null && good);
  lamp.classList.toggle('is-warn', status !== null && !good);
}

// Tabulka čidel: hlavička s čísly a dva řádky (read, readRaw).
const sensorTable = document.getElementById('sensor-table');
const sensorCells = { read: [], raw: [] };
(function buildSensorTable() {
  const head = sensorTable.insertRow();
  head.appendChild(document.createElement('th')).textContent = 'Čidlo';
  for (let k = 0; k < SENSOR_COUNT; k++) head.appendChild(document.createElement('th')).textContent = k;
  for (const [key, label] of [['read', 'read 0–1000'], ['raw', 'readRaw ADC']]) {
    const row = sensorTable.insertRow();
    row.appendChild(document.createElement('th')).textContent = label;
    for (let k = 0; k < SENSOR_COUNT; k++) {
      const cell = row.insertCell();
      cell.textContent = '–';
      if (key === 'raw') cell.className = 'raw';
      sensorCells[key].push(cell);
    }
  }
})();

// Rozpad tiku: části v pořadí TickPart (src/TickProfile.h), nejdelší doba každé od vynulování.
const PROFILE_PARTS = ['Příkazy', 'Tlačítko', 'Baterie', 'Motory (hw)', 'Proudy', 'Čidla', 'Enkodéry',
  'Robot: vstupy', 'Robot: logika', 'Zvuk', 'Motory', 'LED'];
const profileTable = document.getElementById('profile-table');
const profileCells = [];
(function buildProfileTable() {
  const head = profileTable.insertRow();
  const row = profileTable.insertRow();
  for (const name of PROFILE_PARTS) {
    head.appendChild(document.createElement('th')).textContent = name;
    const cell = row.insertCell();
    cell.textContent = '–';
    profileCells.push(cell);
  }
})();

// Hlavička: jméno robota, spojení a síla Wi-Fi.
function updateTopbar(status) {
  const connection = document.getElementById('connection');
  connection.classList.toggle('is-online', status !== null);
  connection.textContent = status ? 'Připojeno' : 'Bez spojení';
  const count = status ? wifiBars(status.rssi) : 0;
  document.querySelectorAll('#wifi-bars span').forEach((bar, i) => bar.classList.toggle('is-on', i < count));
  document.getElementById('wifi-bars').title = status ? 'Wi-Fi ' + status.rssi + ' dBm' : 'Wi-Fi bez spojení';
  updateBattery(status);  // battery.js
  if (status) {
    setText('robot-name', status.name);
    document.getElementById('robot-name').title = status.name;  // celý název i při zkrácení
  }
  // Odkaz na rozcestník jen tehdy, když je v souborovém systému robota vlastní stránka (je poslední v menu, nic neposune).
  if (status) document.getElementById('nav-hub').hidden = !status.userPage;
}

// Tiky za sekundu z přírůstku počtu tiků (měří se přes ~1 s, po vynulování znovu). Čas je z robota (status.ms):
// zprávy po Wi-Fi chodí nepravidelně (po otevření stránky i po několika najednou), čas příjmu by rychlost zkreslil.
function tickRate(status) {
  const now = status.ms;
  if (rateTicks === null || status.core1Ticks < rateTicks || now < rateMs) {
    rateTicks = status.core1Ticks;
    rateMs = now;
    return null;
  }
  if (now - rateMs < 1000) return undefined;
  const rate = Math.round((status.core1Ticks - rateTicks) * 1000 / (now - rateMs));
  rateTicks = status.core1Ticks;
  rateMs = now;
  return rate;
}

// Zobrazí stav robota; null = bez spojení.
function showStatus(status) {
  updateTopbar(status);
  if (!status) {
    for (const id of ['lamp-rate', 'lamp-missed', 'lamp-late', 'lamp-work']) setLamp(id, null, false);
    rateTicks = null;
    return;
  }

  const rate = tickRate(status);
  if (rate !== undefined) {
    setText('tick-rate', rate === null ? '–' : formatNumber(rate));
    setLamp('lamp-rate', status, rate === null || Math.abs(rate - 1e6 / TICK_PERIOD_US) <= 5);
  }
  setText('tick-total', 'celkem ' + formatNumber(status.core1Ticks));
  setText('tick-missed', formatNumber(status.core1MissedTicks));
  setLamp('lamp-missed', status, status.core1MissedTicks === 0);
  setText('tick-late', formatNumber(status.core1LateMaxUs) + ' µs');
  setLamp('lamp-late', status, status.core1LateMaxUs <= LATE_WARN_US);
  const share = Math.round(status.core1WorkMaxUs * 100 / TICK_PERIOD_US);
  setText('tick-work', formatNumber(status.core1WorkMaxUs) + ' µs');
  setText('tick-work-share', share + ' % periody ' + formatNumber(TICK_PERIOD_US) + ' µs');
  setLamp('lamp-work', status, status.core1WorkMaxUs <= WORK_WARN_US);
  document.getElementById('tick-work-meter').style.width = Math.min(100, share) + '%';
  if (status.profile) {
    status.profile.forEach((us, i) => { if (profileCells[i]) profileCells[i].textContent = formatNumber(us) + ' µs'; });
    setText('audio-isr', 'Přerušení tónu nebo zvuku: nejdelší jedno ' + formatNumber(status.audioIsrMaxUs)
      + ' µs, nejvíc za jeden tik ' + formatNumber(status.audioIsrTickMaxUs) + ' µs (jen obsluha, bez režie fronty alarmů).');
  }

  setText('rssi', status.rssi ? status.rssi + ' dBm' : 'vlastní síť robota');
  setText('clients', status.clients + ' ze 4');
  setText('free-heap', Math.round(status.freeHeap / 1024) + ' kB');
  setText('uptime', formatUptime(status.ms));
  setText('wifi-joins', status.rssi || status.wifiJoins ? formatNumber(status.wifiJoins) + '×' : 'vlastní síť robota');
  setText('core0-loop', status.core0LoopMaxUs < 10000 ? formatNumber(status.core0LoopMaxUs) + ' µs'
                                                       : formatNumber(Math.round(status.core0LoopMaxUs / 1000)) + ' ms');
  setText('ring-overrun', status.ringOverrun0to1 + ' / ' + status.ringOverrun1to0);

  // Testy jen ve stoji; ukazatel tlačítka ze stavu.
  document.querySelectorAll('[data-test]').forEach(button => { button.disabled = status.running; });
  setText('test-hint', status.running ? 'Program běží – testy jsou až ve stoji.'
                                      : 'Jen když program stojí – za jízdy robot test odmítne a napíše to do výpisu.');
  const indicator = document.getElementById('button-indicator');
  indicator.textContent = 'Tlačítko: ' + (status.button ? 'stisknuté' : 'puštěné');
  indicator.classList.toggle('is-pressed', status.button);

  for (let k = 0; k < SENSOR_COUNT; k++) {
    sensorCells.read[k].textContent = status.sensors[k];
    sensorCells.raw[k].textContent = status.raw[k];
  }
}

// Výpis knihovny: připsat text, držet nejvýš LOG_MAX znaků a zůstat dole.
const logBox = document.getElementById('log');
function appendLog(text) {
  logBox.textContent = (logBox.textContent + text).slice(-LOG_MAX);
  logBox.scrollTop = logBox.scrollHeight;
}

// Nové spojení; zprávy a zavření starého spojení se ignorují, aby stránka neměla víc spojení naráz.
function connectSocket() {
  const ws = new WebSocket('ws://' + location.hostname + ':' + SOCKET_PORT + '/');
  socket = ws;
  ws.onmessage = event => {
    if (ws !== socket) return;
    let message;
    try { message = JSON.parse(event.data); } catch (e) { return; }
    if (message.type === 'status') {
      lastStatusMs = Date.now();
      showStatus(message);
    } else if (message.type === 'log') {
      appendLog(message.text);
    }
  };
  ws.onclose = () => { if (ws === socket) socket = null; };
}

// Hlídá čerstvost stavu: zastaralý = bez spojení, dlouho nic = nové připojení.
setInterval(() => {
  const age = Date.now() - lastStatusMs;
  if (age > STALE_MS) showStatus(null);
  if (!socket || age > RECONNECT_MS && socket.readyState !== WebSocket.CONNECTING) {
    if (socket) socket.close();
    lastStatusMs = Date.now() - STALE_MS;  // dát novému spojení čas, než se zase zavře
    logBox.textContent = '';               // robot nové stránce pošle historii výpisu
    connectSocket();
  }
}, 500);

// Každou sekundu "ping": robot spojení, ze kterého 3 s nic nepřišlo, zavře jako mrtvé.
setInterval(() => send('ping'), 1000);

document.getElementById('stats-reset').addEventListener('click', () => {
  send('statsreset');
  rateTicks = null;
});

// Testy hardwaru: tlačítko pošle "test <…>" (robot ho vykoná jen ve stoji).
document.querySelectorAll('[data-test]').forEach(button =>
  button.addEventListener('click', () => send('test ' + button.dataset.test)));

// Smazat: jen výpis na této stránce (historie v robotu zůstává pro další stránky).
document.getElementById('log-clear').addEventListener('click', () => { logBox.textContent = ''; });
