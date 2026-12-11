// Ukazatel baterie v záhlaví všech stránek robota (Robot, Diagnostika, Rozcestník): 4 čárky podle napětí baterie
// Li-ion 2S ze stavu robota (status.batteryMv). 4 a 3 čárky zeleně, 2 oranžově, 1 červeně a bliká (nabít).
// Čárka ubude hned při poklesu pod hranici, přibude až o hysterezi výš – napětí pod zátěží kolísá.

const BATTERY_LEVEL_MV = [7000, 7400, 7800];  // od tohoto napětí 2, 3 a 4 čárky (3,5 / 3,7 / 3,9 V na článek); níž 1 čárka
const BATTERY_HYSTERESIS_MV = 100;            // o kolik výš musí napětí být, aby čárka přibyla
const BATTERY_NONE_MV = 3000;                 // pod tímhle baterie není připojená (robot jen z USB)

let batteryLevel = null;                      // zobrazený počet čárek; 0 = baterie nepřipojená, null = zatím nic

// Počet čárek 0–4 pro napětí; current = dosud zobrazený počet (hystereze), null = bez hystereze.
function batteryLevelFor(millivolts, current) {
  if (millivolts < BATTERY_NONE_MV) return 0;
  const level = 1 + BATTERY_LEVEL_MV.filter(limit => millivolts >= limit).length;
  if (current === null || current === 0 || level <= current) return level;
  let raised = current;
  while (raised < level && millivolts >= BATTERY_LEVEL_MV[raised - 1] + BATTERY_HYSTERESIS_MV) raised++;
  return raised;
}

// Napětí pod symbolem baterie (od 0.5.5): obal se symbolem a textem se vytvoří hned po načtení, aby záhlaví neposkočilo.
const batteryVolts = (() => {
  const battery = document.getElementById('battery-symbol');
  if (!battery) return null;
  const box = document.createElement('span');
  box.className = 'battery-box';
  battery.replaceWith(box);
  box.appendChild(battery);
  const volts = document.createElement('span');
  volts.className = 'battery-volts';
  volts.textContent = '–,–– V';
  box.appendChild(volts);
  return volts;
})();

// Symbol baterie v záhlaví a napětí pod ním (vždy dvě desetinná místa); status = null = bez spojení (šedý, beze změny počtu čárek).
function updateBattery(status) {
  const battery = document.getElementById('battery-symbol');
  battery.classList.remove('is-good', 'is-warn', 'is-low');
  if (!status) {
    battery.querySelectorAll('span').forEach(bar => bar.classList.remove('is-on'));
    battery.title = 'Baterie – bez spojení';
    if (batteryVolts) batteryVolts.textContent = '–,–– V';
    return;
  }
  if (batteryVolts) batteryVolts.textContent = (status.batteryMv / 1000).toFixed(2).replace('.', ',') + ' V';
  batteryLevel = batteryLevelFor(status.batteryMv, batteryLevel);
  battery.querySelectorAll('span').forEach((bar, i) => bar.classList.toggle('is-on', i < batteryLevel));
  if (batteryLevel >= 3) battery.classList.add('is-good');
  else if (batteryLevel === 2) battery.classList.add('is-warn');
  else if (batteryLevel === 1) battery.classList.add('is-low');
  battery.title = batteryLevel === 0
    ? 'Baterie nepřipojená'
    : 'Baterie ' + (status.batteryMv / 1000).toFixed(2).replace('.', ',') + ' V';
}
