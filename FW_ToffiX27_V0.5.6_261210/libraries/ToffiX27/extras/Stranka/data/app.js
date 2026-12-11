// Stránka robota Toffi X27 – závodního stopaře s Raspberry Pi Pico 2 W: stav robota, čidla, volba programu a terminál.
//
// Robot posílá po WebSocketu (port 81) stav ({"type":"status",…}) 10× za sekundu a text terminálu
// ({"type":"term","text":…}). Příkazy jdou zpět jako text: "start", "stop", "program <číslo>", "term <řádek>".
// Kreslení robota, čidel a grafu je převzaté z dřívějšího webu robota.

const SOCKET_PORT = 81;
const STALE_MS = 1500;        // bez stavu déle než tohle = „bez spojení“
const RECONNECT_MS = 3000;    // bez stavu déle než tohle = spojení zavřít a navázat znovu
const SENSOR_SCALE = 1000;    // pevné měřítko čidel (Robot.sensors.read() 0..1000)
const CONSOLE_MAX = 20000;    // kolik znaků terminál drží

let socket = null;
let lastStatusMs = 0;

// Počet čárek síly signálu 0–4 podle RSSI v dBm.
function wifiBars(rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -65) return 3;
  if (rssi >= -75) return 2;
  if (rssi >= -85) return 1;
  return 0;
}

const BATTERY_CONNECTED_MV = 1000;  // pod tím je baterie odpojená nebo vypnutá vypínačem
const BATTERY_LOW_MV = 7000;        // 3,5 V na článek
const BATTERY_CRITICAL_MV = 6400;   // 3,2 V na článek

// Napětí v mV jako text "7,62 V".
function formatVolts(mv) {
  return (mv / 1000).toLocaleString('cs-CZ', { minimumFractionDigits: 2, maximumFractionDigits: 2 }) + ' V';
}

// Hodnocení napětí baterie: třída pro barvu a krátký popis.
function batteryRating(mv) {
  if (mv < BATTERY_CONNECTED_MV) return { cls: '', text: 'odpojená nebo vypnutá' };
  if (mv < BATTERY_CRITICAL_MV) return { cls: 'is-bad', text: 'kritická – nabít' };
  if (mv < BATTERY_LOW_MV) return { cls: 'is-warn', text: 'nízká' };
  return { cls: '', text: 'v pořádku' };
}

// ====== Oblouk čidel a robot ======
// Jako deska Arc100 P6.5: poloměr 100 mm, rozteč 6,5 mm, čidlo 0 vpravo (pohled shora, předek nahoře).
// Střed oblouku leží ve středu nápravy, souřadnice v mm od tohoto bodu.
const ARC_RADIUS = 100, ARC_PITCH = 6.5, ARC_COUNT = 16;
const ARC_STEP = ARC_PITCH / ARC_RADIUS;
const ARC_HALF = ARC_STEP * (ARC_COUNT - 1) / 2;

// Půdorys robota ze sestavy Toffi X27 ASM (Fusion 360): obrys těla a obdélníky kol a hřídelí [x, y, šířka, výška].
const ROBOT_OUTLINE = 'M-30.6,20.1 L30.6,20.1 L37.5,17.2 L39.1,16.7 L55.1,10.0 L55.1,-10.1 L49.5,-12.4 L49.3,-12.6 L24.6,-42.3 L21.1,-46.8 L19.7,-49.0 L19.5,-49.5 L19.3,-49.5 L19.1,-49.9 L16.3,-54.9 L14.8,-58.0 L12.8,-63.1 L11.6,-67.1 L10.3,-72.6 L9.7,-76.2 L9.1,-82.1 L9.1,-86.7 L9.3,-87.7 L9.9,-88.8 L10.6,-89.4 L11.9,-90.0 L13.3,-90.0 L17.5,-89.3 L17.5,-87.4 L21.9,-86.4 L27.6,-84.8 L30.7,-83.7 L36.8,-81.2 L40.2,-79.6 L45.7,-76.6 L49.3,-74.3 L53.3,-71.4 L54.1,-71.2 L54.6,-71.4 L55.0,-71.8 L64.5,-87.8 L64.8,-88.8 L65.1,-90.2 L65.1,-92.0 L65.0,-92.9 L64.6,-93.8 L64.7,-93.9 L63.7,-95.7 L63.1,-96.4 L62.2,-97.3 L57.9,-100.0 L54.7,-101.7 L54.7,-101.8 L54.6,-101.8 L52.5,-102.9 L47.6,-105.3 L40.3,-108.3 L37.0,-109.3 L36.7,-109.6 L33.0,-110.7 L32.9,-110.8 L32.6,-110.8 L29.4,-111.7 L29.1,-111.8 L27.5,-112.2 L25.4,-112.7 L21.5,-113.5 L13.7,-114.7 L9.8,-115.1 L2.0,-115.5 L-1.9,-115.5 L-9.8,-115.1 L-13.7,-114.7 L-21.4,-113.5 L-26.5,-112.4 L-32.8,-110.8 L-40.3,-108.3 L-47.7,-105.2 L-54.6,-101.8 L-58.0,-99.9 L-58.0,-99.9 L-58.2,-99.7 L-61.3,-97.9 L-62.1,-97.3 L-63.1,-96.4 L-63.7,-95.7 L-64.5,-94.2 L-64.9,-93.0 L-65.1,-91.9 L-65.1,-90.2 L-64.8,-88.8 L-64.5,-87.7 L-55.0,-71.9 L-54.6,-71.4 L-54.1,-71.2 L-53.3,-71.4 L-50.4,-73.5 L-45.6,-76.6 L-40.4,-79.5 L-36.8,-81.2 L-31.5,-83.4 L-27.6,-84.8 L-21.8,-86.4 L-17.4,-87.4 L-17.4,-89.3 L-17.3,-89.3 L-13.3,-90.0 L-11.8,-90.0 L-11.0,-89.6 L-10.3,-89.2 L-9.7,-88.5 L-9.3,-87.7 L-9.0,-86.7 L-9.0,-84.0 L-9.3,-79.3 L-9.6,-76.2 L-10.1,-73.1 L-11.0,-69.4 L-12.5,-63.8 L-14.5,-58.6 L-16.3,-54.9 L-18.9,-50.1 L-21.1,-46.8 L-24.5,-42.3 L-29.5,-36.3 L-29.6,-36.3 L-29.7,-36.1 L-30.6,-35.0 L-42.3,-21.0 L-42.7,-20.6 L-42.9,-20.3 L-49.3,-12.6 L-49.6,-12.2 L-52.5,-11.1 L-52.6,-11.0 L-55.0,-10.1 L-55.0,10.0 L-52.8,11.0 L-52.6,11.0 L-52.5,11.2 L-39.1,16.7 L-38.3,17.0 L-38.0,17.0 Z';
const ROBOT_WHEELS = [[56.58, -20.99, 19.04, 42.06], [-75.62, -21.07, 19.04, 42.06]];
const ROBOT_AXLES = [[55, -1, 1.58, 2.5], [-56.58, -1, 1.58, 2.5]];

function arcPoint(radius, angle) {
  return [radius * Math.sin(angle), -radius * Math.cos(angle)];
}

// Vrátí funkci, která přidá prvek do SVG.
function svgAdder(svg) {
  const ns = 'http://www.w3.org/2000/svg';
  return (name, attributes, text) => {
    const element = document.createElementNS(ns, name);
    for (const key in attributes) element.setAttribute(key, attributes[key]);
    if (text !== undefined) element.textContent = text;
    svg.appendChild(element);
    return element;
  };
}

// Nakreslí čidla s čísly na poloměru numberRadius; vrátí pole obdélníků čidel (index = číslo čidla).
function addArcSensors(add, numberRadius) {
  const sensors = [];
  for (let k = 0; k < ARC_COUNT; k++) {
    const angle = ARC_HALF - k * ARC_STEP;
    const [x, y] = arcPoint(ARC_RADIUS, angle);
    sensors.push(add('rect', { class: 'sensor', x: x - 2.2, y: y - 2.2, width: 4.4, height: 4.4, rx: 0.6,
                               transform: `rotate(${angle * 180 / Math.PI} ${x} ${y})` }));
    const [tx, ty] = arcPoint(numberRadius, angle);
    add('text', { class: 'sensor-number', x: tx, y: ty + 1.3 }, k);
  }
  return sensors;
}

// Deska čidel: obrys mezikruží a čidla. Vrátí pole obdélníků čidel.
function drawSensorArc(svg) {
  const add = svgAdder(svg);
  const edge = ARC_HALF + 0.05;
  const [ox1, oy1] = arcPoint(ARC_RADIUS + 9, -edge), [ox2, oy2] = arcPoint(ARC_RADIUS + 9, edge);
  const [ix1, iy1] = arcPoint(ARC_RADIUS - 13, edge), [ix2, iy2] = arcPoint(ARC_RADIUS - 13, -edge);
  add('path', { class: 'board', d: `M${ox1},${oy1} A${ARC_RADIUS + 9},${ARC_RADIUS + 9} 0 0 1 ${ox2},${oy2} L${ix1},${iy1} A${ARC_RADIUS - 13},${ARC_RADIUS - 13} 0 0 0 ${ix2},${iy2} Z` });

  const sensors = addArcSensors(add, ARC_RADIUS - 7.5);
  const [leftX] = arcPoint(ARC_RADIUS + 9, -edge);
  const [, topY] = arcPoint(ARC_RADIUS + 9, 0);
  const [, bottomY] = arcPoint(ARC_RADIUS - 13, edge);
  svg.setAttribute('viewBox', `${leftX - 4} ${topY - 4} ${-2 * leftX + 8} ${bottomY - topY + 8}`);
  return sensors;
}

// Robot: obrys těla, kola, hřídele a čidla na skutečném místě. Vrátí pole obdélníků čidel.
function drawRobot(svg) {
  const add = svgAdder(svg);
  add('path', { class: 'robot-outline', d: ROBOT_OUTLINE });
  for (const [x, y, width, height] of [...ROBOT_WHEELS, ...ROBOT_AXLES]) add('rect', { class: 'robot-outline', x, y, width, height });
  svg.setAttribute('viewBox', '-80 -120 160 145');
  return addArcSensors(add, ARC_RADIUS + 6.5);
}


// ====== Sloupcový graf čidel ======
const SENSOR_CHART = { width: 640, height: 190, left: 40, right: 6, top: 12, bottom: 20 };

// Nakreslí prázdný graf 16 čidel s pevným měřítkem 0..scale; formatTick = text popisku osy. Vrátí graf pro showSensorChart.
function drawSensorChart(svg, scale, formatTick) {
  const ns = 'http://www.w3.org/2000/svg', size = SENSOR_CHART;
  const add = (parent, name, attributes, text) => {
    const element = document.createElementNS(ns, name);
    for (const key in attributes) element.setAttribute(key, attributes[key]);
    if (text !== undefined) element.textContent = text;
    parent.appendChild(element);
    return element;
  };
  svg.innerHTML = '';
  svg.setAttribute('viewBox', `0 0 ${size.width} ${size.height}`);
  const plotHeight = size.height - size.top - size.bottom;
  const baseline = size.top + plotHeight;

  // mřížka po čtvrtinách rozsahu s popisky
  for (let f = 0; f <= 4; f++) {
    const y = baseline - plotHeight * f / 4;
    add(svg, 'line', { class: f ? 'grid' : 'axis', x1: size.left, x2: size.width - size.right, y1: y, y2: y });
    add(svg, 'text', { class: 'tick', x: size.left - 6, y: y + 3.5 }, formatTick(scale * f / 4));
  }

  const slot = (size.width - size.left - size.right) / 16;
  const chart = { scale, baseline, plotHeight, bars: [], clips: [], titles: [] };
  for (let i = 0; i < 16; i++) {
    const k = 15 - i;                       // zleva čidlo 15 … 0 jako na oblouku
    const x = size.left + i * slot;
    chart.bars[k] = add(svg, 'path', { class: 'bar' });
    chart.bars[k].dataset.x = x + 2;        // 2 px mezera mezi sloupci z obou stran
    chart.bars[k].dataset.w = slot - 4;
    chart.clips[k] = add(svg, 'path', { class: 'clip', d: `M${x + slot / 2 - 4},${size.top - 2} h8 l-4,-6 z`, visibility: 'hidden' });
    add(svg, 'text', { class: 'tick bottom', x: x + slot / 2, y: size.height - 5 }, k);
    const hit = add(svg, 'rect', { class: 'hit', x: x, y: size.top, width: slot, height: plotHeight });
    chart.titles[k] = add(hit, 'title', {}, 'Čidlo ' + k);
  }
  return chart;
}

// Zobrazí hodnoty čidel v grafu; values = null nechá graf prázdný.
function showSensorChart(chart, values) {
  for (let k = 0; k < 16; k++) {
    const bar = chart.bars[k];
    const x = Number(bar.dataset.x), w = Number(bar.dataset.w);
    const value = values ? values[k] : 0;
    const h = Math.min(value / chart.scale, 1) * chart.plotHeight;
    const y = chart.baseline;
    const r = Math.min(4, h, w / 2);
    bar.setAttribute('d', h < 0.5 ? '' :
      `M${x},${y} V${y - h + r} Q${x},${y - h} ${x + r},${y - h} H${x + w - r} Q${x + w},${y - h} ${x + w},${y - h + r} V${y} Z`);
    chart.clips[k].setAttribute('visibility', values && value > chart.scale ? 'visible' : 'hidden');
    chart.titles[k].textContent = 'Čidlo ' + k + (values ? ': ' + value + (value > chart.scale ? ' (nad rozsahem)' : '') : '');
  }
}

// ====== Stránka ======

const robotSensors = drawRobot(document.getElementById('robot'));
const sensorChart = drawSensorChart(document.getElementById('sensor-chart'), SENSOR_SCALE, v => Math.round(v));
const consoleBox = document.getElementById('console');
const ledDots = [];
for (let i = 0; i < 8; i++) {
  const dot = document.createElement('span');
  dot.title = 'LED ' + i;
  document.getElementById('leds').appendChild(dot);
  ledDots.push(dot);
}
let programButtonCount = 0;

// Pošle příkaz robotu; bez spojení se zahodí.
function send(command) {
  if (socket && socket.readyState === WebSocket.OPEN) socket.send(command);
}

// Text prvku podle id.
function setText(id, text) {
  document.getElementById(id).textContent = text;
}

// Tlačítka 1..count pro volbu programu (znovu jen při změně počtu).
function buildProgramButtons(count) {
  if (count === programButtonCount) return;
  programButtonCount = count;
  const box = document.getElementById('program-buttons');
  box.innerHTML = '';
  for (let n = 1; n <= count; n++) {
    const button = document.createElement('button');
    button.textContent = n;
    button.dataset.program = n;
    button.addEventListener('click', () => send('program ' + n));
    box.appendChild(button);
  }
}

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

const LED_DISPLAY_EXPONENT = 0.3;       // čím menší, tím víc svítí slabé barvy (LED v reálu svítí výrazně už na 30 z 255)
const LED_BLUE_EXPONENT = 0.15;         // modrá zvlášť: na obrazovce je modrá tmavá, skutečná modrá LED svítí výrazně
const LED_BLUE_LIGHTEN = 0.35;          // část modré přidaná do zelené (modrá LED vypadá světle modře; do červené ne, to by byla fialová)

// Barva LED pro zobrazení: složky se zesílí plochou křivkou (255 · (v/255)^0.3, modrá ^0.15 a zesvětlí se),
// protože skutečná LED svítí i při malých hodnotách; 24 → 125, modrá 8 → (0, 53, 152). Skutečná hodnota zůstává v popisku LED.
function ledDisplayColor(hex) {
  const value = parseInt(hex.slice(1), 16);
  const channel = (shift, exponent) => {
    const v = (value >> shift) & 255;
    return v ? 255 * Math.pow(v / 255, exponent) : 0;
  };
  const blue = channel(0, LED_BLUE_EXPONENT);
  const red = channel(16, LED_DISPLAY_EXPONENT);
  const green = Math.min(255, channel(8, LED_DISPLAY_EXPONENT) + blue * LED_BLUE_LIGHTEN);
  return `rgb(${Math.round(red)}, ${Math.round(green)}, ${Math.round(blue)})`;
}

// Obarví čidla na robotu: světlejší = víc odraženého světla.
function showRobotSensors(values) {
  for (let k = 0; k < robotSensors.length; k++) {
    const gray = values ? Math.round(25 + Math.min(1, values[k] / SENSOR_SCALE) * 205) : 0;
    robotSensors[k].style.fill = values ? `rgb(${gray},${gray},${gray})` : '';
  }
}

// Celý stav robota do panelů; status = null = bez spojení.
function showStatus(status) {
  updateTopbar(status);
  showRobotSensors(status ? status.sensors : null);
  showSensorChart(sensorChart, status ? status.sensors : null);
  document.getElementById('start').disabled = !status || status.running;
  document.getElementById('stop').disabled = false;   // stop se nikdy nezasedi, jde poslat kdykoli
  if (!status) return;

  buildProgramButtons(status.programCount);
  document.querySelectorAll('#program-buttons button').forEach(button =>
    button.setAttribute('aria-pressed', Number(button.dataset.program) === status.program ? 'true' : 'false'));
  document.getElementById('running').hidden = !status.running;
  setText('button-state', status.button ? 'stisknuto' : 'puštěno');
  const battery = document.getElementById('battery');
  const rating = batteryRating(status.batteryMv);
  battery.className = rating.cls;
  battery.innerHTML = (status.batteryMv / 1000).toFixed(2) + '<small>V</small>';
  battery.title = rating.text;

  setText('position', status.lineVisible ? status.position : 'čára není vidět');
  setText('light', status.light ? 'zapnuté' : 'vypnuté');
  status.leds.forEach((color, i) => {
    const shown = ledDisplayColor(color);
    ledDots[i].style.background = shown;
    ledDots[i].style.boxShadow = color === '#000000' ? '' : `0 0 12px ${shown}`;
    ledDots[i].title = 'LED ' + i + ': ' + color;
  });
  const pairs = [['power', status.motors, '%'], ['current', status.currentMa, 'mA'], ['distance', status.distanceMm, 'mm'], ['encoder', status.encoders, '']];
  for (const [name, values, unit] of pairs) {
    document.getElementById(name + '-left').innerHTML = values[0] + (unit ? '<small>' + unit + '</small>' : '');
    document.getElementById(name + '-right').innerHTML = values[1] + (unit ? '<small>' + unit + '</small>' : '');
  }
}

// Text terminálu na konec; drží se nejvýš CONSOLE_MAX znaků, posouvá se dolů, jen když byl dole.
function appendTerminal(text) {
  const atBottom = consoleBox.scrollTop + consoleBox.clientHeight >= consoleBox.scrollHeight - 4;
  let content = consoleBox.textContent + text.replace(/\r/g, '');
  if (content.length > CONSOLE_MAX) content = content.slice(content.length - CONSOLE_MAX);
  consoleBox.textContent = content;
  if (atBottom) consoleBox.scrollTop = consoleBox.scrollHeight;
}

// Nove spojeni; zpravy a zavreni stareho spojeni se ignoruji, aby stranka nemela vic spojeni naraz (zdvojeny vypis).
function connectSocket() {
  const ws = new WebSocket('ws://' + location.hostname + ':' + SOCKET_PORT + '/');
  socket = ws;
  ws.onmessage = event => {
    if (ws !== socket) return;
    let message;
    try { message = JSON.parse(event.data); } catch (e) { return; }
    if (message.type === 'term') {
      appendTerminal(message.text);
    } else if (message.type === 'termclear') {
      consoleBox.textContent = '';
    } else if (message.type === 'status') {
      lastStatusMs = Date.now();
      showStatus(message);
    }
  };
  ws.onclose = () => { if (ws === socket) socket = null; };
}

// Hlídá čerstvost stavu: zastaralý = bez spojení, dlouho nic = nové připojení (terminál se pak smaže, robot pošle historii).
setInterval(() => {
  const age = Date.now() - lastStatusMs;
  if (age > STALE_MS) showStatus(null);
  if (!socket || age > RECONNECT_MS && socket.readyState !== WebSocket.CONNECTING) {
    if (socket) socket.close();
    lastStatusMs = Date.now() - STALE_MS;  // dát novému spojení čas, než se zase zavře
    consoleBox.textContent = '';
    connectSocket();
  }
}, 500);

// Kazdou sekundu "ping": robot spojeni, ze ktereho 3 s nic neprislo, zavre jako mrtve (zavrena nebo zastavena stranka).
setInterval(() => send('ping'), 1000);

document.getElementById('start').addEventListener('click', () => send('start'));
document.getElementById('stop').addEventListener('click', () => send('stop'));
// Smazat: vypis na strance i pamet terminalu v robotu (robot pak smaze vypis i na ostatnich strankach).
document.getElementById('terminal-clear').addEventListener('click', () => { consoleBox.textContent = ''; send('termclear'); });
document.getElementById('terminal-form').addEventListener('submit', event => {
  event.preventDefault();
  const input = document.getElementById('terminal-text');
  if (!input.value) return;
  send('term ' + input.value);
  input.value = '';
});

showStatus(null);
