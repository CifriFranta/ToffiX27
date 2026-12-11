// Vyrobi samostatnou platformu desky Toffi X27 z jadra Philhower (rp2040:rp2040) - od 0.5.7.
//
// Balicek si nese vsechno, co z Philhoweru potrebuje, ve stejnem rozlozeni slozek jako Philhower (platform.txt Philhoweru
// pak plati beze zmen cest - {runtime.platform.path} je slozka balicku). Jadro Philhoweru nemusi byt nainstalovane a jeho
// nove verze desku nezmeni; na novejsi Philhower se prechazi jen novou verzi balicku. Nastroje (prekladac, python, picotool)
// instaluje spravce desek podle seznamu verzi balicku (tools/build-package.mjs) v pevnych verzich.
//
// Co se prevezme:
//   - boards.txt: deska rpipico2w s volbami menu napevno (zadne menu - deska se neda spatne nastavit),
//   - platform.txt beze zmen cest + predprelozene jadro lib/toffix27-core.a v sestaveni + kopie programu do build/ sketche,
//   - cores/rp2040 JEN hlavicky (zdroje jadra jsou predprelozene, archiv vyrabi tools/build-core.mjs), ArduinoCore-API/api
//     hlavicky, varianta rpipico2w, include/, boot2/, tools/, lib/ jen pro RP2350 ARM, z pico-sdk jen hlavicky ze slozek,
//     ktere jsou v cestach prekladu (lib/core_inc.txt, lib/rp2350/platform_inc.txt), vybrane knihovny (LIBRARIES).
//
// Pouziti (Node 22), pak tools/build-core.mjs:
//   node tools/make-platform.mjs <slozka jadra Philhower> <slozka verze FW> <verze balicku x.y.z>
// Priklad:
//   node tools/make-platform.mjs "%LOCALAPPDATA%/Arduino15/packages/rp2040/hardware/rp2040/6.5.0" FW_ToffiX27_V0.5.7_261211 0.5.7

import { readFileSync, writeFileSync, mkdirSync, cpSync, rmSync, readdirSync, statSync, existsSync } from 'node:fs';
import { join, dirname, extname } from 'node:path';
import { fileURLToPath } from 'node:url';

/// slozka nastroju (tools/ vedle tohoto skriptu) se sablonami skriptu balicku
const TOOLS_DIR = dirname(fileURLToPath(import.meta.url));

/// deska Philhoweru, ze ktere se vychazi
const SOURCE_BOARD = 'rpipico2w';
/// identifikator desky v balicku (FQBN toffix27:rp2040:toffix27)
const TARGET_BOARD = 'toffix27';
/// nazev desky v Arduinu
const BOARD_NAME = 'Toffi X27';
/// cip desky (lib/<cip>, include/<cip>)
const CHIP = 'rp2350';
/// volby menu zapsane napevno; ostatni menu dostanou prvni (vychozi) volbu jako v Arduinu
const FIXED_OPTIONS = {
  flash: '4194304_2097152',   // 4 MB: 2 MB program, 2 MB souborovy system
  ipbtstack: 'ipv4onlybig',   // IPv4, 10 spojeni TCP, heap 32 kB - s vychozimi 5 spojenimi se stranka nenacte cela
};
/// predprelozene jadro Philhoweru v lib/ balicku (vyrabi tools/build-core.mjs)
const CORE_ARCHIVE = 'toffix27-core.a';
/// knihovny Philhoweru v balicku: co potrebuje firmware Toffi X27 a bezne knihovny pro vlastni programy
/// (knihovny firmware jsou v PRECOMPILED_LIBRARIES)
const LIBRARIES = ['Wire', 'Servo', 'SD', 'SDFS', 'SdFat', 'FatFS', 'VFS', 'Ticker', 'SoftwareSPI'];
/// knihovny Philhoweru predprelozene v lib/toffix27-libraries.a (pouziva je firmware) - v balicku jen jejich hlavicky,
/// Arduino je nehleda ani neprekláda; ostatni knihovny z LIBRARIES jsou ze zdroju
const PRECOMPILED_LIBRARIES = ['EEPROM', 'http-parser', 'LittleFS', 'lwIP_CYW43', 'lwIP_Ethernet', 'MD5Builder', 'PicoOTA', 'SPI',
  'Updater', 'WebServer', 'WiFi'];
/// predprelozene knihovny v lib/ balicku (vyrabi tools/build-core.mjs)
const LIBRARIES_ARCHIVE = 'toffix27-libraries.a';
/// soubory lib/ spolecne vsem cipum (cesty prekladu, obaly funkci)
const LIB_COMMON = ['core_inc.txt', 'core_wrap.txt', 'platform_def.txt', 'platform_undefined.txt'];
/// slozky prevzate cele
const WHOLE_FOLDERS = ['include', 'boot2', 'tools', join('variants', SOURCE_BOARD), join('variants', 'generic'), join('lib', CHIP)];
/// pripony zdroju (do kopii jen s hlavickami nepatri)
const SOURCE_EXTENSIONS = new Set(['.c', '.cpp', '.S']);

const [philhowerDir, versionDir, packageVersion] = process.argv.slice(2);
if (!philhowerDir || !versionDir || !/^\d+\.\d+\.\d+$/.test(packageVersion || '')) {
  console.error('Pouziti: node make-platform.mjs <slozka jadra Philhower> <slozka verze FW> <verze balicku x.y.z>');
  process.exit(1);
}

/**
 * Precte soubor vlastnosti Arduina (klic=hodnota) do seznamu dvojic v puvodnim poradi.
 * @param {string} file Cesta k souboru.
 * @returns {Array<[string, string]>} Dvojice klic, hodnota.
 */
function readProperties(file) {
  const pairs = [];
  for (const line of readFileSync(file, 'utf8').split(/\r?\n/)) {
    if (!line.trim() || line.trimStart().startsWith('#')) continue;
    const equals = line.indexOf('=');
    if (equals > 0) pairs.push([line.slice(0, equals), line.slice(equals + 1)]);
  }
  return pairs;
}

/**
 * Zkopiruje slozku bez docasnych souboru Pythonu.
 * @param {string} from Zdroj.
 * @param {string} to Cil (smaze se predem).
 */
function copyFolder(from, to) {
  rmSync(to, { recursive: true, force: true });
  cpSync(from, to, { recursive: true, filter: (source) => !source.includes('__pycache__') });
}

/**
 * Zkopiruje ze slozky vsechny soubory krome zdroju (hlavicky, .inc, ...), se stejnou strukturou.
 * @param {string} from Zdrojova slozka.
 * @param {string} to Cilova slozka.
 * @returns {number} Pocet zkopirovanych souboru.
 */
function copyHeaders(from, to) {
  let count = 0;
  for (const name of readdirSync(from)) {
    const source = join(from, name);
    const target = join(to, name);
    if (statSync(source).isDirectory()) {
      count += copyHeaders(source, target);
      continue;
    }
    if (SOURCE_EXTENSIONS.has(extname(name))) {
      continue;
    }
    mkdirSync(dirname(target), { recursive: true });
    cpSync(source, target);
    count++;
  }
  return count;
}

/**
 * Slozky hlavicek z cest prekladu Philhoweru (radky -iwithprefixbefore/<slozka>).
 * @param {string} file Soubor s cestami (lib/core_inc.txt, lib/<cip>/platform_inc.txt).
 * @returns {string[]} Slozky relativne ke slozce jadra.
 */
function includeFolders(file) {
  return readFileSync(file, 'utf8').split(/\r?\n/)
    .map((line) => line.trim())
    .filter((line) => line.startsWith('-iwithprefixbefore/'))
    .map((line) => line.slice('-iwithprefixbefore/'.length));
}

// ---- boards.txt: deska rpipico2w s volbami menu zapsanymi napevno ----
const prefix = SOURCE_BOARD + '.';
const menuPrefix = prefix + 'menu.';
const base = new Map();             // vlastnosti desky mimo menu
const menuOptions = new Map();      // menu -> Map(volba -> Map(vlastnost -> hodnota))
for (const [key, value] of readProperties(join(philhowerDir, 'boards.txt'))) {
  if (!key.startsWith(prefix)) continue;
  if (!key.startsWith(menuPrefix)) {
    base.set(key.slice(prefix.length), value);
    continue;
  }
  const [menu, option, ...rest] = key.slice(menuPrefix.length).split('.');
  if (!menuOptions.has(menu)) menuOptions.set(menu, new Map());
  const options = menuOptions.get(menu);
  if (!options.has(option)) options.set(option, new Map());
  if (rest.length) options.get(option).set(rest.join('.'), value);  // bez rest = popisek volby v menu
}

const chosen = [];
const properties = new Map(base);
for (const [menu, options] of menuOptions) {
  const option = FIXED_OPTIONS[menu] ?? options.keys().next().value;
  if (!options.has(option)) {
    console.error(`Menu ${menu} nema volbu ${option}`);
    process.exit(1);
  }
  chosen.push(`${menu}=${option}`);
  for (const [key, value] of options.get(option)) properties.set(key, value);
}
if (properties.get('build.chip') !== CHIP || properties.get('build.toolchainpkg') !== 'pqt-gcc') {
  console.error(`Deska ${SOURCE_BOARD} neni ${CHIP} s prekladacem pqt-gcc (ARM) - upravit CHIP nebo volby`);
  process.exit(1);
}
properties.set('name', BOARD_NAME);
// Verze balicku do prekladu (TOFFIX27_REQUIRE v ToffiX27.h) - vzdy souhlasi s verzi desky ve spravci desek.
const [versionMajor, versionMinor, versionPatch] = packageVersion.split('.');
const versionFlags = `-DTOFFIX27_VERSION_MAJOR=${versionMajor} -DTOFFIX27_VERSION_MINOR=${versionMinor} -DTOFFIX27_VERSION_PATCH=${versionPatch}`;
properties.set('build.extra_flags', [properties.get('build.extra_flags'), versionFlags].filter(Boolean).join(' '));
// jadro a varianta jsou slozky tohoto balicku (cores/rp2040, variants/rpipico2w)
properties.set('build.core', base.get('build.core'));
properties.set('build.variant', base.get('build.variant'));

const philhowerVersion = (readFileSync(join(philhowerDir, 'platform.txt'), 'utf8').match(/^version=(.*)$/m) || [])[1]?.trim();
if (!philhowerVersion) {
  console.error('V platform.txt Philhoweru chybi version=');
  process.exit(1);
}

const boardsLines = [
  '# Deska Toffi X27 - vyrobeno skriptem tools/make-platform.mjs, rucne neupravovat.',
  `# Vychazi z desky ${SOURCE_BOARD} jadra Philhower rp2040:rp2040 ${philhowerVersion}, volby menu napevno:`,
  '#   ' + chosen.join(' '),
  '',
];
for (const [key, value] of properties) boardsLines.push(`${TARGET_BOARD}.${key}=${value}`);
mkdirSync(versionDir, { recursive: true });
writeFileSync(join(versionDir, 'boards.txt'), boardsLines.join('\n') + '\n');

// ---- platform.txt: Philhower beze zmen cest, predprelozene jadro, kopie programu do build/ ----
let platform = readFileSync(join(philhowerDir, 'platform.txt'), 'utf8').replace(/\r\n/g, '\n')
  .replace(/^name=.*$/m, `name=${BOARD_NAME}`)
  .replace(/^version=.*$/m, `version=${packageVersion}`);
const CORE_ARCHIVE_LINK = '"{build.path}/{archive_file}"';
if (!platform.includes(CORE_ARCHIVE_LINK)) {
  console.error('V recipe.c.combine.pattern Philhoweru chybi ' + CORE_ARCHIVE_LINK + ' - upravit pripojeni predprelozeneho jadra');
  process.exit(1);
}
platform = platform.replace(CORE_ARCHIVE_LINK,
  `${CORE_ARCHIVE_LINK} "{runtime.platform.path}/lib/${CORE_ARCHIVE}" "{runtime.platform.path}/lib/${LIBRARIES_ARCHIVE}"`);
if (/^recipe\.hooks\.objcopy\.postobjcopy\./m.test(platform)) {
  console.error('platform.txt Philhoweru uz ma recipe.hooks.objcopy.postobjcopy - upravit cislovani kopie programu do build/');
  process.exit(1);
}
platform = [
  '# Platforma Toffi X27 - vyrobeno skriptem tools/make-platform.mjs, rucne neupravovat.',
  `# Kopie platform.txt jadra Philhower rp2040:rp2040 ${philhowerVersion}; balicek nese potrebne soubory Philhoweru ve stejnem`,
  '# rozlozeni, cesty jsou beze zmen. Jadro je predprelozene (lib/toffix27-core.a, cores/rp2040 jen hlavicky).',
  '',
  platform.trimEnd(),
  '',
  '# ---- Toffi X27 ----',
  `# jadro Philhower, ze ktereho je balicek (jen pro informaci)`,
  `toffi.core.philhower=${philhowerVersion}`,
  '# po prekladu: program do slozky build/ sketche jako <sketch>.bin a .bin.gz pro nahrani pres Wi-Fi (tools/export-bin.py, od 0.5.6);',
  '# soubory data/ a program se do robota nahravaji pres Wi-Fi na strance Soubory',
  'recipe.hooks.objcopy.postobjcopy.1.pattern="{runtime.tools.pqt-python3.path}/python3" -I "{runtime.platform.path}/tools/export-bin.py" "{build.source.path}" "{build.path}" "{build.project_name}"',
  '',
].join('\n');
writeFileSync(join(versionDir, 'platform.txt'), platform);

// ---- soubory Philhoweru ----
// stare soubory predchozich verzi (programator, kontrola jadra, cores/toffix27 z prvniho pokusu)
for (const old of ['programmers.txt', join('tools', 'build-fs.py'), join('tools', 'upload-fs.py'), join('tools', 'check-core.py'),
  join('cores', 'toffix27'), join('lib', 'rp2040'), join('lib', 'rp2350-riscv')]) {
  rmSync(join(versionDir, old), { recursive: true, force: true });
}
for (const folder of WHOLE_FOLDERS) {
  copyFolder(join(philhowerDir, folder), join(versionDir, folder));
}
for (const file of LIB_COMMON) {
  cpSync(join(philhowerDir, 'lib', file), join(versionDir, 'lib', file));
}

// jadro jen hlavicky, ArduinoCore-API jen hlavicky (cores/rp2040/api/*.h na ne odkazuji relativne)
rmSync(join(versionDir, 'cores'), { recursive: true, force: true });
const coreHeaders = copyHeaders(join(philhowerDir, 'cores', 'rp2040'), join(versionDir, 'cores', 'rp2040'));
// jeden prazdny zdroj, at Arduino vzdy slozi archiv jadra {archive_file} (sestaveni ho ceka i bez zdroju varianty)
writeFileSync(join(versionDir, 'cores', 'rp2040', 'toffix27-precompiled.c'),
  '// Toffi X27: jadro Philhower je predprelozene v lib/toffix27-core.a (tools/build-core.mjs); tento prazdny soubor jen zajisti,\n' +
  '// ze Arduino slozi archiv jadra, ktery sestaveni ocekava.\n' +
  'typedef int toffix27_precompiled_core;\n');
rmSync(join(versionDir, 'ArduinoCore-API'), { recursive: true, force: true });
const apiHeaders = copyHeaders(join(philhowerDir, 'ArduinoCore-API', 'api'), join(versionDir, 'ArduinoCore-API', 'api'));

// pico-sdk: jen hlavicky ze slozek v cestach prekladu (zdroje jsou predprelozene v lib/<cip>/libpico*.a)
rmSync(join(versionDir, 'pico-sdk'), { recursive: true, force: true });
const sdkFolders = new Set([
  ...includeFolders(join(philhowerDir, 'lib', 'core_inc.txt')),
  ...includeFolders(join(philhowerDir, 'lib', CHIP, 'platform_inc.txt')),
  `pico-sdk/src/${CHIP}/hardware_regs/include`,        // cesty primo v platform.txt
  'pico-sdk/src/common/pico_binary_info/include',
].filter((folder) => folder.startsWith('pico-sdk/')));
let sdkHeaders = 0;
for (const folder of sdkFolders) {
  if (existsSync(join(philhowerDir, folder))) {
    sdkHeaders += copyHeaders(join(philhowerDir, folder), join(versionDir, folder));
  }
}
// licence pico-sdk (BSD-3-Clause)
cpSync(join(philhowerDir, 'pico-sdk', 'LICENSE.TXT'), join(versionDir, 'pico-sdk', 'LICENSE.TXT'));

// knihovny: vybrane knihovny Philhoweru (knihovna ToffiX27 v libraries/ zustava); predprelozene jen hlavicky
for (const library of [...new Set([...PRECOMPILED_LIBRARIES, ...LIBRARIES])]) {
  const from = join(philhowerDir, 'libraries', library);
  const to = join(versionDir, 'libraries', library);
  if (PRECOMPILED_LIBRARIES.includes(library)) {
    rmSync(to, { recursive: true, force: true });
    copyHeaders(from, to);
    // dot_a_linkage: Arduino by linkoval archiv knihovny, ktery bez zdroju nevznikne (kod je v lib/toffix27-libraries.a)
    const propertiesFile = join(to, 'library.properties');
    const lines = readFileSync(propertiesFile, 'utf8').split(/\r?\n/).filter((line) => !line.startsWith('dot_a_linkage='));
    writeFileSync(propertiesFile, lines.join('\n'));
  } else {
    copyFolder(from, to);
  }
}

// licence Philhoweru (LGPL-2.1) a skript kopie programu do build/
cpSync(join(philhowerDir, 'LICENSE'), join(versionDir, 'LICENSE-arduino-pico'));
cpSync(join(TOOLS_DIR, 'fs', 'export-bin.py'), join(versionDir, 'tools', 'export-bin.py'));

console.log(`Hotovo: ${versionDir} (jadro Philhower ${philhowerVersion}, balicek ${packageVersion})`);
console.log(`Hlavicky: jadro ${coreHeaders}, ArduinoCore-API ${apiHeaders}, pico-sdk ${sdkHeaders} ve ${sdkFolders.size} slozkach; knihovny ${LIBRARIES.length}`);
console.log('Volby: ' + chosen.join(' '));
console.log('Dal: node tools/build-core.mjs ' + versionDir + ' "' + philhowerDir + '"');
