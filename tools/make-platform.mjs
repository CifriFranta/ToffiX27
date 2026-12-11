// Vyrobi boards.txt, platform.txt a tools/check-core.py balicku desky Toffi X27 z nainstalovaneho jadra Philhower (rp2040:rp2040).
//
// Deska Toffi X27 prebira jadro, varianty a nastroje Philhoweru (build.core=rp2040:rp2040). Arduino ale pri prevzatem jadru
// nastavi {runtime.platform.path} na slozku tohoto balicku, a platform.txt Philhoweru pres ni hleda sve soubory (lib/, tools/,
// boot2/, include/). Proto ma balicek vlastni kopii platform.txt, kde je {runtime.platform.path} nahrazene slozkou jadra
// odvozenou z {build.core.path}. Volby z menu Philhoweru jsou zapsane napevno (zadne menu) - deska se neda spatne nastavit.
//
// Pouziti (Node 22):
//   node make-platform.mjs <slozka jadra Philhower> <slozka verze FW> <verze balicku, napr. 0.4.0>
// Priklad:
//   node make-platform.mjs "%LOCALAPPDATA%/Arduino15/packages/rp2040/hardware/rp2040/6.3.0" "../FW_ToffiX27_V0.04_261203" 0.4.0

import { readFileSync, writeFileSync, mkdirSync, cpSync, rmSync, readdirSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { fileURLToPath } from 'node:url';

/// slozka nastroju (tools/ vedle tohoto skriptu) se sablonami skriptu balicku
const TOOLS_DIR = dirname(fileURLToPath(import.meta.url));

/// deska Philhoweru, ze ktere se vychazi
const SOURCE_BOARD = 'rpipico2w';
/// identifikator desky v balicku (FQBN toffix27:rp2040:toffix27)
const TARGET_BOARD = 'toffix27';
/// nazev desky v Arduinu
const BOARD_NAME = 'Toffi X27';
/// volby menu zapsane napevno; ostatni menu dostanou prvni (vychozi) volbu jako v Arduinu
const FIXED_OPTIONS = {
  flash: '4194304_2097152',   // 4 MB: 2 MB program, 2 MB souborovy system
  ipbtstack: 'ipv4onlybig',   // IPv4, 10 spojeni TCP, heap 32 kB - s vychozimi 5 spojenimi se stranka nenacte cela
};
/// nahrada {runtime.platform.path} v platform.txt Philhoweru
const CORE_PLATFORM_PATH = 'toffi.core.platform.path';
/// vlastnosti mimo preklad (nahravani, hledani portu, ladeni): Arduino v nich nezna build.core.path, takze cesta k jadru
/// by se nedosadila - pouzivaji {runtime.platform.path} = slozka balicku a soubory z jadra si balicek nese sam
const OUTSIDE_BUILD = /^(discovery|pluggable_discovery|debug|tools)\./;
/// soubory jadra, ktere potrebuji vlastnosti mimo preklad (cesty relativne ke slozce jadra)
const COPIED_FROM_CORE = ['tools/uf2conv.py', 'tools/espota.py', 'tools/pluggable_discovery.py', 'tools/pyserial'];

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
properties.set('name', BOARD_NAME);
// Verze balicku do prekladu (TOFFIX27_REQUIRE v ToffiX27.h) - vzdy souhlasi s verzi desky ve spravci desek.
const [versionMajor, versionMinor, versionPatch] = packageVersion.split('.');
const versionFlags = `-DTOFFIX27_VERSION_MAJOR=${versionMajor} -DTOFFIX27_VERSION_MINOR=${versionMinor} -DTOFFIX27_VERSION_PATCH=${versionPatch}`;
properties.set('build.extra_flags', [properties.get('build.extra_flags'), versionFlags].filter(Boolean).join(' '));
properties.set('build.core', 'rp2040:' + base.get('build.core'));          // jadro Philhoweru
properties.set('build.variant', 'rp2040:' + base.get('build.variant'));    // varianta Philhoweru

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

// ---- platform.txt: kopie Philhoweru s cestami do jeho slozky a kontrolou verze jadra ----
let platform = readFileSync(join(philhowerDir, 'platform.txt'), 'utf8').replace(/\r\n/g, '\n');
platform = platform
  .replace(/^name=.*$/m, `name=${BOARD_NAME}`)
  .replace(/^version=.*$/m, `version=${packageVersion}`)
  .split('\n')
  .map((line) => (OUTSIDE_BUILD.test(line) ? line : line.replaceAll('{runtime.platform.path}', `{${CORE_PLATFORM_PATH}}`)))
  .join('\n');
if (/^recipe\.hooks\.prebuild\./m.test(platform)) {
  console.error('platform.txt Philhoweru uz ma recipe.hooks.prebuild - upravit cislovani kontroly jadra');
  process.exit(1);
}
platform = [
  '# Platforma Toffi X27 - vyrobeno skriptem tools/make-platform.mjs, rucne neupravovat.',
  `# Kopie platform.txt jadra Philhower rp2040:rp2040 ${philhowerVersion}: v prekladu je {runtime.platform.path} (slozka tohoto`,
  `# balicku) nahrazene {${CORE_PLATFORM_PATH}} = slozka jadra Philhower. Nahravani, hledani portu a ladeni (discovery.*,`,
  '# pluggable_discovery.*, debug.*, tools.*) build.core.path neznaji - zustava v nich {runtime.platform.path} a potrebne',
  '# soubory jadra (tools/uf2conv.py, espota.py, pluggable_discovery.py, pyserial, lib/<cip>/*.tcl) jsou kopie v balicku.',
  '',
  platform.trimEnd(),
  '',
  '# ---- Toffi X27 ----',
  '# slozka jadra Philhower (build.core.path = <jadro>/cores/rp2040)',
  `${CORE_PLATFORM_PATH}={build.core.path}/../..`,
  '# pred prekladem overit, ze je nainstalovana verze jadra, ze ktere je tahle kopie platform.txt',
  `toffi.core.required=${philhowerVersion}`,
  'recipe.hooks.prebuild.1.pattern="{runtime.tools.pqt-python3.path}/python3" -I "{runtime.platform.path}/tools/check-core.py" "{build.core.path}" "{toffi.core.required}"',
  '# po prekladu: ma-li sketch slozku data/, obraz souboroveho systemu <projekt>.fs.uf2 (tools/build-fs.py)',
  'recipe.hooks.objcopy.postobjcopy.1.pattern="{runtime.tools.pqt-python3.path}/python3" -I "{runtime.platform.path}/tools/build-fs.py" "{build.source.path}" "{build.path}" "{build.project_name}" {build.fs_start} {build.fs_end} "{runtime.tools.pqt-mklittlefs.path}" "{runtime.tools.pqt-picotool.path}"',
  '# po prekladu: program do slozky build/ sketche jako <sketch>.bin a .bin.gz pro nahrani pres Wi-Fi (tools/export-bin.py, od 0.5.6)',
  'recipe.hooks.objcopy.postobjcopy.2.pattern="{runtime.tools.pqt-python3.path}/python3" -I "{runtime.platform.path}/tools/export-bin.py" "{build.source.path}" "{build.path}" "{build.project_name}"',
  '# programator "Souborovy system robota (data/)" (programmers.txt): nahraje obraz souboroveho systemu (tools/upload-fs.py)',
  'tools.toffifs.cmd={runtime.tools.pqt-python3.path}/python3',
  'tools.toffifs.program.params.verbose=',
  'tools.toffifs.program.params.quiet=',
  'tools.toffifs.program.pattern="{cmd}" -I "{runtime.platform.path}/tools/upload-fs.py" "{serial.port}" "{build.path}/{build.project_name}.fs.uf2"',
  '',
].join('\n');
if (/^recipe\.hooks\.objcopy\.postobjcopy\./m.test(readFileSync(join(philhowerDir, 'platform.txt'), 'utf8'))) {
  console.error('platform.txt Philhoweru uz ma recipe.hooks.objcopy.postobjcopy - upravit cislovani obrazu souboroveho systemu');
  process.exit(1);
}
writeFileSync(join(versionDir, 'platform.txt'), platform);

// ---- soubory jadra pro nahravani, hledani portu a ladeni ----
mkdirSync(join(versionDir, 'tools'), { recursive: true });
const skipCache = { filter: (source) => !source.includes('__pycache__') };
for (const item of COPIED_FROM_CORE) {
  rmSync(join(versionDir, item), { recursive: true, force: true });
  cpSync(join(philhowerDir, item), join(versionDir, item), { recursive: true, ...skipCache });
}
for (const chip of readdirSync(join(philhowerDir, 'lib'), { withFileTypes: true })) {
  if (!chip.isDirectory()) continue;
  for (const file of readdirSync(join(philhowerDir, 'lib', chip.name))) {
    if (!file.endsWith('.tcl')) continue;
    mkdirSync(join(versionDir, 'lib', chip.name), { recursive: true });
    cpSync(join(philhowerDir, 'lib', chip.name, file), join(versionDir, 'lib', chip.name, file));
  }
}

// ---- souborovy system robota: skripty a programator ----
for (const script of ['build-fs.py', 'upload-fs.py', 'export-bin.py']) {
  cpSync(join(TOOLS_DIR, 'fs', script), join(versionDir, 'tools', script));
}
writeFileSync(join(versionDir, 'programmers.txt'), [
  '# Programatory desky Toffi X27 - vyrobeno skriptem tools/make-platform.mjs, rucne neupravovat.',
  '# Souborovy system robota: Projekt -> Nahrat pomoci programatoru nahraje obraz ze slozky data/ sketche.',
  'toffifs.name=Souborovy system robota (data/)',
  'toffifs.program.tool=toffifs',
  'toffifs.program.tool.default=toffifs',
  '',
].join('\n'));

// ---- tools/check-core.py: kontrola verze jadra ----
writeFileSync(join(versionDir, 'tools', 'check-core.py'), `# Kontrola pred prekladem desky Toffi X27: prevzate jadro Philhower musi mit verzi, ze ktere je platform.txt balicku.
# Vyrobeno skriptem tools/make-platform.mjs. Pouziti: python3 check-core.py <build.core.path> <pozadovana verze>
import os
import sys

core_path, required = sys.argv[1], sys.argv[2]
installed = os.path.basename(os.path.dirname(os.path.dirname(os.path.normpath(core_path))))
if installed != required:
    sys.stderr.write("Toffi X27: deska potrebuje jadro Raspberry Pi Pico/RP2040/RP2350 (Earle Philhower) verze %s, "
                     "nainstalovana je %s. Ve spravci desek nainstalujte verzi %s.\\n" % (required, installed, required))
    sys.exit(1)
`);

console.log(`Hotovo: ${versionDir} (jadro ${philhowerVersion}, balicek ${packageVersion})`);
console.log('Volby: ' + chosen.join(' '));
