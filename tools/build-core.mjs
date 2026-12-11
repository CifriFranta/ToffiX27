// Predprelozene jadro desky Toffi X27 (od 0.5.7): jadro Philhower prelozene jednou se stejnymi volbami jako deska, aby se pri
// prekladu sketche uz neprekladalo (cisty preklad ~130 s -> jen sketch a knihovny).
//
// Pouziti (Node 22, po tools/make-platform.mjs se stejnym jadrem Philhower):
//   node tools/build-core.mjs <slozka verze> <slozka jadra Philhower> [arduino-cli.exe]
//
// Co udela:
//   1. docasna kopie balicku, ve ktere cores/rp2040 a ArduinoCore-API maji plne zdroje Philhoweru (v balicku jen hlavicky),
//   2. preklad prazdneho sketche (arduino-cli) - prelozi cele jadro se stejnymi volbami a priznaky verze jako deska,
//   3. objekty jadra bez souboru varianty (ty Arduino preklada dal sam) -> <verze>/lib/toffix27-core.a.
// Archiv plati jen pro tuto verzi balicku - po kazde zmene balicku (make-platform.mjs) vyrobit znovu.

import { readFileSync, writeFileSync, mkdirSync, rmSync, cpSync, readdirSync, statSync, symlinkSync, unlinkSync, existsSync, lstatSync } from 'node:fs';
import { join, resolve, extname, relative, dirname } from 'node:path';
import { tmpdir } from 'node:os';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';

/// jmeno desky v balicku
const TARGET = 'toffix27';
/// predprelozene jadro v lib/ balicku (stejne jmeno jako v make-platform.mjs)
const CORE_ARCHIVE = 'toffix27-core.a';
/// predprelozene knihovny Philhoweru v lib/ balicku (stejne jmeno jako v make-platform.mjs)
const LIBRARIES_ARCHIVE = 'toffix27-libraries.a';
/// pripony zdroju
const SOURCE_EXTENSIONS = new Set(['.c', '.cpp', '.S']);

const [versionArg, philhowerArg, cliArg] = process.argv.slice(2);
if (!versionArg || !philhowerArg) {
  console.error('Pouziti: node tools/build-core.mjs <slozka verze> <slozka jadra Philhower> [arduino-cli.exe]');
  process.exit(1);
}
const firmwareDir = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const versionDir = resolve(firmwareDir, versionArg);
const philhowerDir = resolve(philhowerArg);
const arduinoData = join(process.env.LOCALAPPDATA || '', 'Arduino15');
const arduinoCli = cliArg || join(process.env.LOCALAPPDATA || '', 'Programs', 'arduino-cli', 'arduino-cli.exe');

/**
 * Hodnota vlastnosti ze souboru Arduina (klic=hodnota).
 * @param {string} file Cesta k souboru.
 * @param {string} key Klic.
 * @returns {string} Hodnota; konci chybou, kdyz chybi.
 */
function property(file, key) {
  const line = readFileSync(file, 'utf8').split(/\r?\n/).find((text) => text.startsWith(key + '='));
  if (!line) {
    console.error(`V ${file} chybi ${key}=`);
    process.exit(1);
  }
  return line.slice(key.length + 1).trim();
}

// ---- kontrola: balicek je ze stejneho jadra ----
const platformFile = join(versionDir, 'platform.txt');
const boardsFile = join(versionDir, 'boards.txt');
const packageCore = property(platformFile, 'toffi.core.philhower');
const philhowerVersion = property(join(philhowerDir, 'platform.txt'), 'version');
if (packageCore !== philhowerVersion) {
  console.error(`Balicek je z jadra Philhower ${packageCore}, zadane jadro je ${philhowerVersion}`);
  process.exit(1);
}
const variant = property(boardsFile, `${TARGET}.build.variant`);
const coreName = property(boardsFile, `${TARGET}.build.core`);

// ---- 1. docasna kopie balicku s plnymi zdroji jadra ----
const workDir = join(tmpdir(), 'toffix27-build-core');
const sketchbook = join(workDir, 'sketchbook');
const tempBoardDir = join(sketchbook, 'hardware', 'toffix27core', 'rp2040');
/// slozky jadra Philhoweru jen odkazem (junction) v docasne kopii
const LINKED_FOLDERS = ['pico-sdk', 'FreeRTOS-Kernel'];

/** @brief Zrusi odkazy na slozky Philhoweru (pred mazanim docasne slozky - mazani nesmi projit do jadra Philhoweru). */
function removeLinks() {
  for (const folder of LINKED_FOLDERS) {
    const link = join(tempBoardDir, folder);
    if (existsSync(link) && lstatSync(link).isSymbolicLink()) {
      unlinkSync(link);
    }
  }
}

removeLinks();   // po predchozim spadlem behu
rmSync(workDir, { recursive: true, force: true });
cpSync(versionDir, tempBoardDir, { recursive: true });
for (const folder of [join('cores', coreName), 'ArduinoCore-API']) {
  rmSync(join(tempBoardDir, folder), { recursive: true, force: true });
  cpSync(join(philhowerDir, folder === 'ArduinoCore-API' ? 'ArduinoCore-API' : join('cores', 'rp2040')), join(tempBoardDir, folder),
    { recursive: true });
}
// zdroje jadra odkazuji relativne i na zdroje mimo jadro (pico-sdk, FreeRTOS-Kernel, lib/tlsf) - v balicku nejsou;
// velke slozky jen odkazem (junction, bez kopirovani)
for (const folder of LINKED_FOLDERS) {
  rmSync(join(tempBoardDir, folder), { recursive: true, force: true });   // kopie hlavicek z balicku (ne odkaz)
  symlinkSync(join(philhowerDir, folder), join(tempBoardDir, folder), 'junction');
}
cpSync(join(philhowerDir, 'lib', 'tlsf'), join(tempBoardDir, 'lib', 'tlsf'), { recursive: true });
// bez odkazu na archivy, ktere se teprve vyrabi; bez kopie programu do build/
const tempPlatform = readFileSync(join(tempBoardDir, 'platform.txt'), 'utf8')
  .replace(` "{runtime.platform.path}/lib/${CORE_ARCHIVE}"`, '')
  .replace(` "{runtime.platform.path}/lib/${LIBRARIES_ARCHIVE}"`, '')
  .replace(/^recipe\.hooks\.objcopy\.postobjcopy\..*$/gm, '');
writeFileSync(join(tempBoardDir, 'platform.txt'), tempPlatform);

// cesty z pocitace, na kterem se archivy vyrabeji (jmeno uzivatele, slozky), nesmi zustat v ladicich informacich ani v textech
// hlaseni (__FILE__): docasna slozka -> "toffix27", slozka Arduina (prekladac, systemove hlavicky) -> "arduino15"
// (oba tvary lomitek; preklad bezi s pracovni slozkou v docasne slozce)
const prefixMaps = [[workDir, 'toffix27'], [arduinoData, 'arduino15']]
  .flatMap(([path, name]) => [[path, name], [path.replaceAll('\\', '/'), name]])
  .map(([path, name]) => `-ffile-prefix-map=${path}=${name}`)
  .join(' ');
const tempBoards = readFileSync(join(tempBoardDir, 'boards.txt'), 'utf8')
  .replace(new RegExp(`^(${TARGET}\\.build\\.extra_flags=.*)$`, 'm'), `$1 ${prefixMaps}`);
writeFileSync(join(tempBoardDir, 'boards.txt'), tempBoards);

// knihovny Philhoweru, ktere jsou v balicku jen hlavickami (predprelozene): do docasne kopie plne zdroje
const precompiledLibraries = readdirSync(join(versionDir, 'libraries')).filter((name) => {
  const folder = join(versionDir, 'libraries', name);
  const hasSources = readdirSync(folder, { recursive: true }).some((file) => SOURCE_EXTENSIONS.has(extname(String(file))));
  return !hasSources && existsSync(join(philhowerDir, 'libraries', name));
});
for (const library of precompiledLibraries) {
  rmSync(join(tempBoardDir, 'libraries', library), { recursive: true, force: true });
  cpSync(join(philhowerDir, 'libraries', library), join(tempBoardDir, 'libraries', library), { recursive: true });
}

// ---- 2. preklad sketche s knihovnou ToffiX27 a hlavni hlavickou kazde predprelozene knihovny (prelozi jadro a knihovny) ----
const sketchDir = join(workDir, 'CoreSketch');
mkdirSync(sketchDir, { recursive: true });
const libraryIncludes = precompiledLibraries
  .filter((library) => existsSync(join(philhowerDir, 'libraries', library, 'src', library + '.h')))
  .map((library) => `#include <${library}.h>`);
writeFileSync(join(sketchDir, 'CoreSketch.ino'), ['#include <ToffiX27.h>', ...libraryIncludes, 'void setup1() {}', 'void loop1() {}', ''].join('\n'));
const configFile = join(workDir, 'arduino-cli.yaml');
writeFileSync(configFile, [
  'directories:',
  `  data: ${JSON.stringify(arduinoData)}`,
  `  user: ${JSON.stringify(sketchbook)}`,
  '',
].join('\n'));
const buildDir = join(workDir, 'build');
console.log(`Prekladam jadro Philhower ${philhowerVersion} s volbami desky...`);
try {
  execFileSync(arduinoCli, ['compile', '--config-file', configFile, '--fqbn', `toffix27core:rp2040:${TARGET}`,
    '--build-path', buildDir, sketchDir], { stdio: ['ignore', 'ignore', 'inherit'], cwd: workDir });
} catch (error) {
  removeLinks();
  console.error('Preklad jadra selhal (chyby vyse).');
  process.exit(1);
}

// ---- 3. archiv jadra bez souboru varianty ----
const variantDir = join(versionDir, 'variants', variant);
const variantObjects = new Set(readdirSync(variantDir).filter((name) => SOURCE_EXTENSIONS.has(extname(name))).map((name) => name + '.o'));
const coreObjects = readdirSync(join(buildDir, 'core'), { recursive: true })
  .filter((name) => name.endsWith('.o') && !variantObjects.has(name))
  .map((name) => join(buildDir, 'core', name));
const gccDir = join(arduinoData, 'packages', 'rp2040', 'tools', 'pqt-gcc');
const gccVersion = readdirSync(gccDir).sort().pop();
const ar = join(gccDir, gccVersion, 'bin', 'arm-none-eabi-ar.exe');
const archive = join(versionDir, 'lib', CORE_ARCHIVE);
mkdirSync(dirname(archive), { recursive: true });
rmSync(archive, { force: true });
// q = pridat bez nahrazovani: objekty se stejnym jmenem z ruznych podslozek (napr. init.c.o) musi zustat vsechny
execFileSync(ar, ['qcs', archive, ...coreObjects], { cwd: join(buildDir, 'core') });

// ---- 4. archiv predprelozenych knihoven ----
const libraryObjects = [];
for (const library of precompiledLibraries) {
  const folder = join(buildDir, 'libraries', library);
  if (!existsSync(folder)) {
    removeLinks();
    console.error(`Knihovna ${library} se v prekladu s ToffiX27 neprelozila - firmware ji nepouziva, z predprelozenych ji vyradit`);
    process.exit(1);
  }
  for (const name of readdirSync(folder, { recursive: true })) {
    if (String(name).endsWith('.o')) {
      libraryObjects.push(join(folder, String(name)));
    }
  }
}
const librariesArchive = join(versionDir, 'lib', LIBRARIES_ARCHIVE);
rmSync(librariesArchive, { force: true });
execFileSync(ar, ['qcs', librariesArchive, ...libraryObjects]);

removeLinks();
rmSync(workDir, { recursive: true, force: true });
console.log(`Hotovo: ${relative(firmwareDir, archive)} (${coreObjects.length} objektu, ${Math.round(statSync(archive).size / 1024)} kB, ` +
  `bez varianty: ${[...variantObjects].join(', ') || 'zadne'})`);
// kontrola: v archivech nesmi zustat cesty z tohoto pocitace
const home = (process.env.USERPROFILE || '').toLowerCase();
for (const file of [archive, librariesArchive]) {
  const text = readFileSync(file).toString('latin1').toLowerCase();
  for (const leak of [home, home.replaceAll('\\', '/'), firmwareDir.toLowerCase(), firmwareDir.toLowerCase().replaceAll('\\', '/')]) {
    if (leak && text.includes(leak)) {
      console.error(`V ${relative(firmwareDir, file)} zustala cesta z tohoto pocitace (${leak}) - nevydavat`);
      process.exit(1);
    }
  }
}
console.log(`Hotovo: ${relative(firmwareDir, librariesArchive)} (${libraryObjects.length} objektu, ` +
  `${Math.round(statSync(librariesArchive).size / 1024)} kB): ${precompiledLibraries.join(', ')}`);
