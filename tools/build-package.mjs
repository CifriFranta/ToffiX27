// Zabali jednu verzi firmware (slozku FW_ToffiX27_V<x.y.z>_RRMMDD) do dist/ToffiX27-<x.y.z>.zip a zapise ji do seznamu
// verzi pro spravce desek package_toffix27_index.json (stejna verze se prepise, ostatni zustanou).
//
// Pouziti (Node 22, Windows - zip dela C:\Windows\System32\tar.exe):
//   node tools/build-package.mjs <slozka verze> [zakladni adresa pro stazeni]
// Bez adresy se do seznamu zapise file:/// cesta ke slozce dist (instalace z disku). Pro web napr.
//   node tools/build-package.mjs FW_ToffiX27_V0.4.0_261203 https://example.com/toffix27/
//
// Nastroje (prekladac, picotool, python...) jsou nastroje jadra Philhower rp2040 ve verzi, ze ktere je platform.txt
// balicku (toffi.core.required); jejich seznam se bere ze seznamu verzi Philhoweru v Arduino15.

import { readFileSync, writeFileSync, existsSync, mkdirSync, rmSync, statSync } from 'node:fs';
import { join, resolve, basename, dirname } from 'node:path';
import { createHash } from 'node:crypto';
import { execFileSync } from 'node:child_process';
import { pathToFileURL, fileURLToPath } from 'node:url';

const FIRMWARE_DIR = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const INDEX_FILE = join(FIRMWARE_DIR, 'package_toffix27_index.json');
const DIST_DIR = join(FIRMWARE_DIR, 'dist');
const PACKAGE_NAME = 'toffix27';
const ARCHITECTURE = 'rp2040';
const TAR = 'C:\\Windows\\System32\\tar.exe';
const PHILHOWER_INDEX = join(process.env.LOCALAPPDATA || '', 'Arduino15', 'package_rp2040_index.json');

const [versionArg, baseUrlArg] = process.argv.slice(2);
if (!versionArg) {
  console.error('Pouziti: node tools/build-package.mjs <slozka verze> [zakladni adresa pro stazeni]');
  process.exit(1);
}
const versionDir = resolve(FIRMWARE_DIR, versionArg);
const folderName = basename(versionDir);

/**
 * Hodnota vlastnosti ze souboru Arduina (klic=hodnota).
 * @param {string} file Cesta k souboru.
 * @param {string} key Klic.
 * @returns {string} Hodnota; konci chybou, kdyz chybi.
 */
function property(file, key) {
  const match = readFileSync(file, 'utf8').match(new RegExp('^' + key.replace(/\./g, '\\.') + '=(.*)$', 'm'));
  if (!match) {
    console.error(`V ${file} chybi ${key}=`);
    process.exit(1);
  }
  return match[1].trim();
}

const platformFile = join(versionDir, 'platform.txt');
const version = property(platformFile, 'version');
const platformName = property(platformFile, 'name');
const coreRequired = property(platformFile, 'toffi.core.philhower');   // jadro Philhower, ze ktereho je balicek (od 0.5.7)
const libraryVersion = property(join(versionDir, 'libraries', 'ToffiX27', 'library.properties'), 'version');

// Nazev slozky, platform.txt a knihovna musi mit stejnou verzi.
if (folderName.split('_')[2] !== 'V' + version || libraryVersion !== version) {
  console.error(`Verze nesouhlasi: slozka ${folderName}, platform.txt ${version}, library.properties ${libraryVersion}`);
  process.exit(1);
}

// Desky z boards.txt (nazvy pro spravce desek).
const boards = readFileSync(join(versionDir, 'boards.txt'), 'utf8')
  .split(/\r?\n/)
  .map((line) => line.match(/^[^.#]+\.name=(.*)$/))
  .filter(Boolean)
  .map((match) => ({ name: match[1].trim() }));

// Nastroje (od 0.5.7): ty z jadra Philhower dane verze, ktere platform.txt balicku opravdu pouziva ({runtime.tools.<jmeno>.path}
// a prekladac {build.toolchainpkg}); jejich popisy se soubory ke stazeni se zkopiruji do seznamu Toffi X27, takze spravce desek
// je nainstaluje s balickem a jadro Philhower (ani jeho adresa v predvolbach) neni potreba.
if (!existsSync(PHILHOWER_INDEX)) {
  console.error(`Chybi seznam verzi Philhoweru: ${PHILHOWER_INDEX}`);
  process.exit(1);
}
const philhowerPackage = JSON.parse(readFileSync(PHILHOWER_INDEX, 'utf8')).packages.find((p) => p.name === 'rp2040');
const philhowerPlatform = philhowerPackage?.platforms.find((p) => p.architecture === 'rp2040' && p.version === coreRequired);
if (!philhowerPlatform) {
  console.error(`V seznamu Philhoweru neni jadro rp2040 ${coreRequired}`);
  process.exit(1);
}
const usedTools = new Set([...readFileSync(platformFile, 'utf8').matchAll(/\{runtime\.tools\.([A-Za-z0-9_-]+)\.path\}/g)].map((m) => m[1]));
for (const line of readFileSync(join(versionDir, 'boards.txt'), 'utf8').split(/\r?\n/)) {
  const toolchain = line.match(/^[^.#]+\.build\.toolchainpkg=(.*)$/);
  if (toolchain) usedTools.add(toolchain[1].trim());
}
const toolsDependencies = philhowerPlatform.toolsDependencies
  .filter((tool) => usedTools.has(tool.name))
  .map((tool) => ({ packager: PACKAGE_NAME, name: tool.name, version: tool.version }));
// Soubory nastroju z vlastni kopie: vydani "nastroje" ve stejnem repozitari jako balicek (tools/mirror-tools.mjs je stahne,
// pak se nahraji na GitHub); bez adresy webu slozka dist/nastroje. Soubory a kontrolni soucty jsou stejne jako u Philhoweru.
const TOOLS_RELEASE = 'nastroje';
const toolsBaseUrl = baseUrlArg
  ? baseUrlArg.replace(/\/+$/, '').replace(/\/[^/]+$/, '/' + TOOLS_RELEASE + '/')
  : pathToFileURL(join(DIST_DIR, TOOLS_RELEASE)).href + '/';
const toolDefinitions = toolsDependencies.map((dependency) => {
  const definition = philhowerPackage.tools.find((tool) => tool.name === dependency.name && tool.version === dependency.version);
  if (!definition) {
    console.error(`V seznamu Philhoweru chybi nastroj ${dependency.name} ${dependency.version}`);
    process.exit(1);
  }
  return {
    ...definition,
    systems: definition.systems.map((system) => ({ ...system, url: toolsBaseUrl + system.archiveFileName })),
  };
});

// Zip: jedna korenova slozka s obsahem verze (spravce desek ji pri instalaci odstrani).
mkdirSync(DIST_DIR, { recursive: true });
const archiveFileName = `ToffiX27-${version}.zip`;
const archive = join(DIST_DIR, archiveFileName);
rmSync(archive, { force: true });
execFileSync(TAR, ['-a', '-c', '-f', archive, '-C', dirname(versionDir), folderName], { stdio: 'inherit' });
const bytes = readFileSync(archive);
const checksum = 'SHA-256:' + createHash('sha256').update(bytes).digest('hex');

const baseUrl = baseUrlArg ? (baseUrlArg.endsWith('/') ? baseUrlArg : baseUrlArg + '/') : pathToFileURL(DIST_DIR).href + '/';
const platformEntry = {
  name: platformName,
  architecture: ARCHITECTURE,
  version,
  category: 'Contributed',
  help: { online: '' },
  url: baseUrl + archiveFileName,
  archiveFileName,
  checksum,
  size: String(statSync(archive).size),
  boards,
  toolsDependencies,
};

// Seznam verzi: stejnou verzi nahradit, ostatni nechat, serazeno od nejnovejsi.
const index = existsSync(INDEX_FILE)
  ? JSON.parse(readFileSync(INDEX_FILE, 'utf8'))
  : { packages: [{ name: PACKAGE_NAME, maintainer: 'Cifri', websiteURL: '', help: { online: '' }, platforms: [], tools: [] }] };
const pkg = index.packages.find((p) => p.name === PACKAGE_NAME);
pkg.platforms = pkg.platforms.filter((p) => p.version !== version);
pkg.platforms.push(platformEntry);
// nastroje balicku (stejny nastroj a verze jen jednou, s adresami vlastni kopie)
pkg.tools = (pkg.tools || []).filter((tool) =>
  !toolDefinitions.some((definition) => definition.name === tool.name && definition.version === tool.version));
pkg.tools.push(...toolDefinitions);
const numeric = (v) => v.split('.').map(Number);
pkg.platforms.sort((a, b) => {
  const [x, y] = [numeric(a.version), numeric(b.version)];
  for (let i = 0; i < 3; i++) if (x[i] !== y[i]) return y[i] - x[i];
  return 0;
});
writeFileSync(INDEX_FILE, JSON.stringify(index, null, 2) + '\n');

console.log(`Zabaleno: dist/${archiveFileName} (${platformEntry.size} B, ${checksum})`);
console.log('Nastroje: ' + toolsDependencies.map((tool) => `${tool.name} ${tool.version}`).join(', '));
console.log(`Seznam verzi: ${INDEX_FILE}`);
console.log(`Adresa pro spravce desek: ${pathToFileURL(INDEX_FILE).href}`);
