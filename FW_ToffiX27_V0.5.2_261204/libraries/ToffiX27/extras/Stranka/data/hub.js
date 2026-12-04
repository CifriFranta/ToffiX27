// Rozcestník robota Toffi X27: záhlaví stejné jako na ostatních stránkách robota (název robota, síla Wi-Fi, spojení).
//
// Robot posílá po WebSocketu (port 81) stav ({"type":"status",…}) 10× za sekundu; rozcestník z něj bere jen údaje
// do záhlaví. Zpět posílá jen "ping" (stránka žije).

const SOCKET_PORT = 81;
const STALE_MS = 1500;          // bez stavu déle než tohle = „bez spojení“
const RECONNECT_MS = 3000;      // bez stavu déle než tohle = spojení zavřít a navázat znovu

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

// Pošle příkaz robotu; bez spojení se zahodí.
function send(command) {
  if (socket && socket.readyState === WebSocket.OPEN) socket.send(command);
}

// Hlavička: jméno robota, spojení a síla Wi-Fi; status = null = bez spojení.
function updateTopbar(status) {
  const connection = document.getElementById('connection');
  connection.classList.toggle('is-online', status !== null);
  connection.textContent = status ? 'Připojeno' : 'Bez spojení';
  const count = status ? wifiBars(status.rssi) : 0;
  document.querySelectorAll('#wifi-bars span').forEach((bar, i) => bar.classList.toggle('is-on', i < count));
  document.getElementById('wifi-bars').title = status ? 'Wi-Fi ' + status.rssi + ' dBm' : 'Wi-Fi bez spojení';
  updateBattery(status);  // battery.js
  if (status) {
    const name = document.getElementById('robot-name');
    name.textContent = status.name;
    name.title = status.name;  // celý název i při zkrácení
  }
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
      updateTopbar(message);
    }
  };
  ws.onclose = () => { if (ws === socket) socket = null; };
}

// Hlídá čerstvost stavu: zastaralý = bez spojení, dlouho nic = nové připojení.
setInterval(() => {
  const age = Date.now() - lastStatusMs;
  if (age > STALE_MS) updateTopbar(null);
  if (!socket || age > RECONNECT_MS && socket.readyState !== WebSocket.CONNECTING) {
    if (socket) socket.close();
    lastStatusMs = Date.now() - STALE_MS;  // dát novému spojení čas, než se zase zavře
    connectSocket();
  }
}, 500);

// Každou sekundu "ping": robot spojení, ze kterého 3 s nic nepřišlo, zavře jako mrtvé.
setInterval(() => send('ping'), 1000);
