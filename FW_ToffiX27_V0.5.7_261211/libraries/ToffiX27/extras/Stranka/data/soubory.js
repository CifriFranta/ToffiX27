// Stránka Soubory robota Toffi X27 (od 0.5.5): obsah souborového systému robota (vlastní stránka na /fs/…), nahrání
// složky data/ nebo souborů a mazání – přes Wi-Fi, bez překladu. Soubory se stejným jménem se přepíšou, ostatní zůstanou.
//
// Od 0.5.6 i nový program (.bin / .bin.gz ze složky build/ sketche).
// HTTP: GET /api/files (seznam a místo), POST /api/upload?path=/cesta (soubor ve formuláři), POST /api/delete?path=/cesta,
// POST /api/program (program ve formuláři, pak restart), POST /api/format (prázdný souborový systém, od 0.5.7).
// Měnit jde jen ve stoji (zápis do flash na chvíli zastaví tik obsluhy); robot jinak odpoví chybou.
// Stav robota (záhlaví, běží program) jako ostatní stránky po WebSocketu (port 81).

const SOCKET_PORT = 81;
const STALE_MS = 1500;          // bez stavu déle než tohle = „bez spojení“
const RECONNECT_MS = 3000;      // bez stavu déle než tohle = spojení zavřít a navázat znovu

let socket = null;
let lastStatusMs = 0;
let robotStatus = null;
let filesInfo = null;
let uploading = false;

const byId = id => document.getElementById(id);

// Počet čárek síly signálu 0–4 podle RSSI v dBm.
function wifiBars(rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -65) return 3;
  if (rssi >= -75) return 2;
  if (rssi >= -85) return 1;
  return 0;
}

// Velikost v B / kB.
function formatSize(bytes) {
  if (bytes < 1024) return bytes + ' B';
  return (bytes / 1024).toLocaleString('cs-CZ', { maximumFractionDigits: 1 }) + ' kB';
}

// Řádek do výpisu nahrávání.
function logLine(text) {
  const log = byId('upload-log');
  log.textContent += text + '\n';
  log.scrollTop = log.scrollHeight;
}

// Smí se teď nahrávat a mazat?
function canWrite() {
  return robotStatus !== null && !robotStatus.running && filesInfo !== null && filesInfo.writable && !uploading;
}

// Záhlaví a stav nahrávání podle stavu robota a seznamu souborů.
function showState() {
  const online = robotStatus !== null;
  const connection = byId('connection');
  connection.classList.toggle('is-online', online);
  connection.textContent = online ? 'Připojeno' : 'Bez spojení';
  const bars = online ? wifiBars(robotStatus.rssi) : 0;
  document.querySelectorAll('#wifi-bars span').forEach((bar, i) => bar.classList.toggle('is-on', i < bars));
  updateBattery(robotStatus);
  if (online) {
    byId('robot-name').textContent = robotStatus.name;
    byId('nav-hub').hidden = !robotStatus.userPage;
  }

  const state = byId('file-state');
  let text = 'Lze nahrávat.';
  let bad = false;
  if (!online) {
    text = 'Bez spojení s robotem.';
    bad = true;
  } else if (robotStatus.running) {
    text = 'Robot jede – soubory jdou měnit jen ve stoji.';
    bad = true;
  } else if (filesInfo && !filesInfo.mounted) {
    text = 'Souborový systém robota není připravený – dej Připravit souborový systém.';
    bad = true;
  } else if (uploading) {
    text = 'Nahrávám…';
  }
  state.textContent = text;
  state.classList.toggle('is-bad', bad);
  const enabled = canWrite();
  byId('drop-zone').classList.toggle('is-disabled', !enabled);
  byId('pick-folder').disabled = !enabled;
  byId('pick-files').disabled = !enabled;
  document.querySelectorAll('#file-table button').forEach(button => { button.disabled = !enabled; });
  // pripravit jde i neexistujici souborovy system (nove Pico), jen ve stoji a mimo nahravani
  byId('format').disabled = !online || robotStatus.running || uploading || formatting;
}

// Seznam souborů a místo ve flash.
async function loadFiles() {
  try {
    const response = await fetch('/api/files', { cache: 'no-store' });
    filesInfo = await response.json();
  } catch (error) {
    filesInfo = null;
  }
  const table = byId('file-table');
  table.innerHTML = '';
  if (!filesInfo) {
    byId('space').textContent = 'Seznam se nepodařilo načíst.';
    showState();
    return;
  }
  byId('space').textContent = filesInfo.mounted
    ? 'Obsazeno ' + formatSize(filesInfo.usedBytes) + ' z ' + formatSize(filesInfo.totalBytes) + ', souborů ' + filesInfo.files.length + '.'
    : 'Souborový systém není připojený.';
  const files = filesInfo.files.slice().sort((a, b) => a.path.localeCompare(b.path));
  for (const file of files) {
    const row = table.insertRow();
    const name = row.insertCell();
    const link = document.createElement('a');
    link.href = '/fs' + file.path;
    link.textContent = file.path;
    link.target = '_blank';
    name.appendChild(link);
    const size = row.insertCell();
    size.className = 'size';
    size.textContent = formatSize(file.size);
    const actions = row.insertCell();
    actions.className = 'actions';
    const remove = document.createElement('button');
    remove.textContent = 'Smazat';
    remove.addEventListener('click', () => deleteFile(file.path));
    actions.appendChild(remove);
  }
  showState();
}

// Konec práce se soubory: robot pustí jádro programu, které bylo po dobu zápisu odstavené (jinak ho pustí sám po 2 s).
async function filesDone() {
  try {
    await fetch('/api/files-done', { method: 'POST' });
  } catch (error) {
    // robot ho pusti sam
  }
}

// Smaže jeden soubor.
async function deleteFile(path) {
  if (!canWrite()) return;
  const response = await fetch('/api/delete?path=' + encodeURIComponent(path), { method: 'POST' });
  logLine(response.ok ? 'smazáno ' + path : 'nesmazáno ' + path + ': ' + await response.text());
  await filesDone();
  await loadFiles();
}

// Nahraje seznam {path, file} postupně, jeden soubor po druhém.
async function uploadAll(items) {
  if (!canWrite() || items.length === 0) return;
  uploading = true;
  showState();
  byId('upload-log').textContent = '';
  let failed = 0;
  for (const item of items) {
    const form = new FormData();
    form.append('file', item.file, item.file.name);
    try {
      const response = await fetch('/api/upload?path=' + encodeURIComponent(item.path), { method: 'POST', body: form });
      if (response.ok) {
        logLine('nahráno ' + item.path + ' (' + formatSize(item.file.size) + ')');
      } else {
        failed++;
        logLine('CHYBA ' + item.path + ': ' + await response.text());
      }
    } catch (error) {
      failed++;
      logLine('CHYBA ' + item.path + ': spojení selhalo');
    }
  }
  await filesDone();
  logLine(failed ? 'Hotovo, chyb: ' + failed : 'Hotovo, nahráno souborů: ' + items.length);
  uploading = false;
  await loadFiles();
}

// Soubory z výběru složky: cesta bez první složky (vybraná složka data/ = kořen robota).
byId('pick-folder').addEventListener('change', event => {
  const items = Array.from(event.target.files).map(file => {
    const parts = file.webkitRelativePath.split('/');
    return { path: '/' + parts.slice(1).join('/'), file };
  });
  event.target.value = '';
  uploadAll(items);
});

// Jednotlivé soubory do kořene.
byId('pick-files').addEventListener('change', event => {
  const items = Array.from(event.target.files).map(file => ({ path: '/' + file.name, file }));
  event.target.value = '';
  uploadAll(items);
});

/**
 * Projde přetaženou položku (soubor nebo složku) a přidá soubory s cestou.
 * @param {FileSystemEntry} entry Položka.
 * @param {string} prefix Cesta v robotu pro tuto položku.
 * @param {Array} items Výstup {path, file}.
 */
async function collectEntry(entry, prefix, items) {
  if (entry.isFile) {
    const file = await new Promise((resolve, reject) => entry.file(resolve, reject));
    items.push({ path: prefix, file });
    return;
  }
  const reader = entry.createReader();
  let entries;
  do {
    entries = await new Promise((resolve, reject) => reader.readEntries(resolve, reject));
    for (const child of entries) {
      await collectEntry(child, prefix + '/' + child.name, items);
    }
  } while (entries.length > 0);
}

// Přetažení: přetažená složka = kořen robota (její obsah), přetažené soubory do kořene.
const dropZone = byId('drop-zone');
dropZone.addEventListener('dragover', event => {
  event.preventDefault();
  dropZone.classList.add('is-over');
});
dropZone.addEventListener('dragleave', () => dropZone.classList.remove('is-over'));
dropZone.addEventListener('drop', async event => {
  event.preventDefault();
  dropZone.classList.remove('is-over');
  if (!canWrite()) return;
  const entries = Array.from(event.dataTransfer.items).map(item => item.webkitGetAsEntry()).filter(Boolean);
  const items = [];
  for (const entry of entries) {
    await collectEntry(entry, entry.isDirectory ? '' : '/' + entry.name, items);
  }
  uploadAll(items);
});

byId('refresh').addEventListener('click', loadFiles);

// ====== Připravit souborový systém (od 0.5.7) ======
// POST /api/format: smaže všechny soubory a založí prázdný souborový systém (nové Pico, nebo vymazání všeho).
// Potvrzení druhým kliknutím do FORMAT_CONFIRM_MS (bez dialogu prohlížeče).

const FORMAT_CONFIRM_MS = 4000;
const FORMAT_LABEL = 'Připravit souborový systém';
let formatArmedMs = 0;     // kdy bylo tlačítko poprvé stisknuto (0 = čeká na první stisk)
let formatting = false;    // příprava právě běží

byId('format').addEventListener('click', async () => {
  const button = byId('format');
  if (Date.now() - formatArmedMs > FORMAT_CONFIRM_MS) {
    formatArmedMs = Date.now();
    button.textContent = 'Opravdu smazat všechny soubory? Klikni znovu';
    setTimeout(() => {
      if (Date.now() - formatArmedMs >= FORMAT_CONFIRM_MS) button.textContent = FORMAT_LABEL;
    }, FORMAT_CONFIRM_MS);
    return;
  }
  formatArmedMs = 0;
  button.textContent = FORMAT_LABEL;
  formatting = true;
  showState();
  byId('upload-log').textContent = '';
  try {
    const response = await fetch('/api/format', { method: 'POST' });
    logLine(response.ok ? 'Souborový systém připraven (prázdný).' : 'CHYBA: ' + await response.text());
  } catch (error) {
    logLine('CHYBA: spojení selhalo');
  }
  formatting = false;
  await loadFiles();
});

// ====== Nový program přes Wi-Fi (od 0.5.6) ======
// POST /api/program (soubor ve formuláři): robot zkontroluje začátek souboru, uloží ho a po odpovědi se restartuje;
// zavaděč jádra pak program přepíše do flash a spustí. Stránka mezitím ztratí spojení a čeká, až se robot vrátí.

const LOW_BATTERY_MV = 6800;      // pod tímhle napětím baterie jen varovat (na USB je napětí baterie u nuly)
const USB_ONLY_MV = 1000;         // pod tímhle robot běží jen z USB
const PROGRAM_RETURN_MS = 60000;  // jak dlouho čekat na návrat robota po restartu

let programPhase = '';            // '' | 'upload' | 'restart' | 'done' | 'error'
let programSentMs = 0;            // kdy robot program přijal
let programMsBefore = 0;          // čas od zapnutí robota před restartem (stav "ms")

// Řádek do výpisu nahrávání programu.
function programLine(text) {
  const log = byId('program-log');
  log.textContent += text + '\n';
  log.scrollTop = log.scrollHeight;
}

// Stav panelu programu podle stavu robota a fáze nahrávání.
function showProgramState() {
  const state = byId('program-state');
  const online = robotStatus !== null;
  let text = 'Lze nahrát nový program.';
  let bad = false;
  if (programPhase === 'upload') {
    text = 'Nahrávám program…';
  } else if (programPhase === 'restart') {
    text = 'Robot se restartuje a přepisuje program…';
  } else if (!online) {
    text = 'Bez spojení s robotem.';
    bad = true;
  } else if (robotStatus.running) {
    text = 'Robot jede – program jde nahrát jen ve stoji.';
    bad = true;
  } else if (filesInfo && !filesInfo.mounted) {
    text = 'Souborový systém robota není připravený – dej Připravit souborový systém.';
    bad = true;
  } else if (robotStatus.batteryMv > USB_ONLY_MV && robotStatus.batteryMv < LOW_BATTERY_MV) {
    text = 'Baterie je slabá (' + (robotStatus.batteryMv / 1000).toLocaleString('cs-CZ', { minimumFractionDigits: 2 }) + ' V) – nahrát jde, ale raději ji nabij.';
    bad = true;
  }
  state.textContent = text;
  state.classList.toggle('is-bad', bad);
  const enabled = canWrite() && programPhase !== 'upload' && programPhase !== 'restart';
  byId('program-drop').classList.toggle('is-disabled', !enabled);
  byId('pick-program').disabled = !enabled;
}

// Hlídá návrat robota po restartu: nový stav s menším časem od zapnutí = robot naběhl s novým programem.
function watchProgramReturn() {
  if (programPhase !== 'restart') return;
  if (robotStatus !== null && robotStatus.ms < programMsBefore) {
    programPhase = 'done';
    programLine('Robot je zpět s novým programem (' + Math.round((Date.now() - programSentMs) / 1000) + ' s).');
    loadFiles();
  } else if (Date.now() - programSentMs > PROGRAM_RETURN_MS) {
    programPhase = 'error';
    programLine('CHYBA: robot se do ' + PROGRAM_RETURN_MS / 1000 + ' s nevrátil – zkontroluj ho (případně nahraj program přes USB).');
  }
  showProgramState();
}

/**
 * Vybere program ze seznamu souborů: přednost má zabalený .bin.gz, jinak .bin (ne obraz souborového systému .fs.bin).
 * @param {File[]} files Soubory.
 * @returns {File|null} Program, nebo null.
 */
function pickProgramFile(files) {
  const programs = files.filter(file => !file.name.includes('.fs.'));
  return programs.find(file => file.name.endsWith('.bin.gz')) || programs.find(file => file.name.endsWith('.bin')) || null;
}

// Nahraje program s průběhem (XMLHttpRequest kvůli procentům); po úspěchu čeká na restart robota.
function uploadProgram(file) {
  if (!file) {
    programLine('CHYBA: žádný soubor .bin.gz ani .bin');
    return;
  }
  if (!canWrite() || programPhase === 'upload' || programPhase === 'restart') return;
  programPhase = 'upload';
  programMsBefore = robotStatus.ms;
  byId('program-log').textContent = '';
  programLine('nahrávám ' + file.name + ' (' + formatSize(file.size) + ')');
  showProgramState();
  const form = new FormData();
  form.append('file', file, file.name);
  const request = new XMLHttpRequest();
  request.open('POST', '/api/program');
  request.upload.onprogress = event => {
    if (event.lengthComputable) byId('program-meter').style.width = (event.loaded / event.total * 100).toFixed(1) + '%';
  };
  request.onload = () => {
    if (request.status === 200) {
      programPhase = 'restart';
      programSentMs = Date.now();
      byId('program-meter').style.width = '100%';
      programLine('Robot program přijal, restartuje se.');
    } else {
      programPhase = 'error';
      byId('program-meter').style.width = '0';
      programLine('CHYBA: ' + request.responseText);
    }
    showProgramState();
  };
  request.onerror = () => {
    programPhase = 'error';
    byId('program-meter').style.width = '0';
    programLine('CHYBA: spojení selhalo');
    showProgramState();
  };
  request.send(form);
}

byId('pick-program').addEventListener('change', event => {
  const file = pickProgramFile(Array.from(event.target.files));
  event.target.value = '';
  uploadProgram(file);
});

// Přetažení: složka build/ (vybere se program z ní) nebo přímo soubor.
const programDrop = byId('program-drop');
programDrop.addEventListener('dragover', event => {
  event.preventDefault();
  programDrop.classList.add('is-over');
});
programDrop.addEventListener('dragleave', () => programDrop.classList.remove('is-over'));
programDrop.addEventListener('drop', async event => {
  event.preventDefault();
  programDrop.classList.remove('is-over');
  const entries = Array.from(event.dataTransfer.items).map(item => item.webkitGetAsEntry()).filter(Boolean);
  const items = [];
  for (const entry of entries) {
    await collectEntry(entry, '/' + entry.name, items);
  }
  uploadProgram(pickProgramFile(items.map(item => item.file)));
});

// Spojení pro stav robota.
function connectSocket() {
  const ws = new WebSocket('ws://' + location.hostname + ':' + SOCKET_PORT + '/');
  socket = ws;
  ws.onmessage = event => {
    if (ws !== socket || typeof event.data !== 'string') return;
    let message;
    try {
      message = JSON.parse(event.data);
    } catch (error) {
      return;
    }
    if (message.type !== 'status') return;
    const wasRunning = robotStatus ? robotStatus.running : null;
    robotStatus = message;
    lastStatusMs = Date.now();
    if (wasRunning !== message.running) loadFiles();   // po zastaveni jde zase psat
    showState();
    showProgramState();
    watchProgramReturn();
  };
  ws.onclose = () => {
    if (ws === socket) socket = null;
  };
}

// Hlídá čerstvost stavu a obnovuje spojení; každou sekundu "ping" (robot jinak tiché spojení zavře).
setInterval(() => {
  const age = Date.now() - lastStatusMs;
  if (age > STALE_MS && robotStatus !== null) {
    robotStatus = null;
    showState();
    showProgramState();
  }
  watchProgramReturn();
  if (!socket || (age > RECONNECT_MS && socket.readyState !== WebSocket.CONNECTING)) {
    if (socket) socket.close();
    lastStatusMs = Date.now() - STALE_MS;
    connectSocket();
  }
}, 500);
setInterval(() => {
  if (socket && socket.readyState === WebSocket.OPEN) socket.send('ping');
}, 1000);

showState();
showProgramState();
loadFiles();
