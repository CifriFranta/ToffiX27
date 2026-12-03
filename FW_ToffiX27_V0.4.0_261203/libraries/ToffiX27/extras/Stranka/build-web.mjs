// Prevede soubory stranky do src/WebFiles.h knihovny ToffiX27 (nebo sketche), aby byla soucasti programu (do LittleFS se nenahrava).
// Pouziti (Node 22), po kazde zmene stranky, pak znovu prelozit sketch:
//   node build-web.mjs <slozka se strankou> <slozka se src/>
//   napr. ve slozce knihovny ToffiX27: node extras/Stranka/build-web.mjs extras/Stranka/data .

import { readdirSync, readFileSync, writeFileSync, statSync, existsSync } from 'node:fs';
import { join, relative, extname, resolve } from 'node:path';

const [, , dataArg, sketchArg] = process.argv;
if (!dataArg || !sketchArg) {
  console.error('Pouziti: node build-web.mjs <slozka se strankou> <slozka sketche>');
  process.exit(1);
}
const dataDir = resolve(dataArg);
const sketchDir = resolve(sketchArg);
if (!existsSync(dataDir) || !statSync(dataDir).isDirectory()) {
  console.error(`Slozka se strankou neexistuje: ${dataDir}`);
  process.exit(1);
}
if (!existsSync(join(sketchDir, 'src'))) {
  console.error(`Ve slozce sketche chybi src/: ${sketchDir}`);
  process.exit(1);
}
const outputFile = join(sketchDir, 'src', 'WebFiles.h');

/** Typ obsahu podle pripony; soubory s jinou priponou se do programu nedavaji. */
const CONTENT_TYPES = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.js': 'application/javascript; charset=utf-8',
  '.svg': 'image/svg+xml',
  '.woff2': 'font/woff2',
};

/**
 * Vsechny soubory slozky vcetne podslozek.
 * @param {string} dir Slozka.
 * @returns {string[]} Cesty k souborum.
 */
function listFiles(dir) {
  return readdirSync(dir).flatMap(name => {
    const path = join(dir, name);
    return statSync(path).isDirectory() ? listFiles(path) : [path];
  });
}

const files = listFiles(dataDir).filter(path => CONTENT_TYPES[extname(path)]).sort();
let output = '// Vygenerovano skriptem build-web.mjs ze souboru stranky - neupravovat rucne.\n';
output += '#ifndef WEB_FILES_H\n#define WEB_FILES_H\n\n#include <Arduino.h>  // zakladni typy\n\n';
output += '/// Jeden soubor stranky ulozeny v programu.\nstruct WebFile {\n  /// cesta v adrese (napr. "/style.css")\n  const char *path;\n'
        + '  /// typ obsahu pro HTTP\n  const char *contentType;\n  /// obsah souboru\n  const uint8_t *data;\n  /// delka obsahu [B]\n  size_t size;\n};\n\n';
const entries = [];
files.forEach((path, index) => {
  const bytes = readFileSync(path);
  const webPath = '/' + relative(dataDir, path).split('\\').join('/');
  const lines = [];
  for (let i = 0; i < bytes.length; i += 24) lines.push('  ' + [...bytes.subarray(i, i + 24)].map(b => '0x' + b.toString(16).padStart(2, '0')).join(','));
  output += `/// ${webPath}\nstatic const uint8_t WEB_FILE_${index}[] = {\n${lines.join(',\n')}\n};\n\n`;
  entries.push(`  {"${webPath}", "${CONTENT_TYPES[extname(path)]}", WEB_FILE_${index}, ${bytes.length}},`);
  console.log(`${webPath}  ${bytes.length} B`);
});
output += `/// Vsechny soubory stranky.\nstatic const WebFile WEB_FILES[] = {\n${entries.join('\n')}\n};\n\n`;
output += `/// Pocet souboru stranky.\nstatic const size_t WEB_FILE_COUNT = ${entries.length};\n\n#endif // WEB_FILES_H\n`;
writeFileSync(outputFile, output);
console.log(`-> ${relative(sketchDir, outputFile)}`);
