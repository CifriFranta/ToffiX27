// Vlastni kopie nastroju (od 0.5.7): stahne vsechny soubory nastroju ze seznamu verzi Toffi X27 (package_toffix27_index.json,
// pkg.tools - vsechny systemy) do dist/nastroje/ a overi kontrolni soucty. Soubory se pak nahraji do vydani "nastroje"
// na GitHubu (gh release upload nastroje dist/nastroje/*) a seznam verzi na ne odkazuje (tools/build-package.mjs) -
// instalace desky tak nezavisi na strankach Philhoweru.
//
// Pouziti (Node 22, po tools/build-package.mjs):
//   node tools/mirror-tools.mjs
// Uz stazene soubory se spravnym kontrolnim souctem se nestahuji znovu.

import { readFileSync, writeFileSync, existsSync, mkdirSync } from 'node:fs';
import { join, resolve, dirname } from 'node:path';
import { createHash } from 'node:crypto';
import { fileURLToPath } from 'node:url';

const FIRMWARE_DIR = resolve(dirname(fileURLToPath(import.meta.url)), '..');
const INDEX_FILE = join(FIRMWARE_DIR, 'package_toffix27_index.json');
const MIRROR_DIR = join(FIRMWARE_DIR, 'dist', 'nastroje');

/**
 * Kontrolni soucet souboru ve tvaru seznamu verzi ("SHA-256:...").
 * @param {Buffer} data Obsah.
 * @returns {string} Soucet.
 */
function checksumOf(data) {
  return 'SHA-256:' + createHash('sha256').update(data).digest('hex');
}

const index = JSON.parse(readFileSync(INDEX_FILE, 'utf8'));
const tools = index.packages[0].tools || [];
mkdirSync(MIRROR_DIR, { recursive: true });

// puvodni adresy souboru: seznam verzi Philhoweru (nas seznam uz odkazuje na vlastni kopii)
const PHILHOWER_INDEX = join(process.env.LOCALAPPDATA || '', 'Arduino15', 'package_rp2040_index.json');
const originalUrls = new Map();
for (const pkg of JSON.parse(readFileSync(PHILHOWER_INDEX, 'utf8')).packages) {
  for (const tool of pkg.tools || []) {
    for (const system of tool.systems) {
      originalUrls.set(system.archiveFileName, system.url);
    }
  }
}

// soubory nastroju (stejny soubor muze byt u vic systemu)
const files = new Map();
for (const tool of tools) {
  for (const system of tool.systems) {
    const known = files.get(system.archiveFileName);
    if (known && known.checksum !== system.checksum) {
      console.error(`Soubor ${system.archiveFileName} ma u ruznych systemu ruzny kontrolni soucet`);
      process.exit(1);
    }
    const source = originalUrls.get(system.archiveFileName);
    if (!source) {
      console.error(`Soubor ${system.archiveFileName} neni v seznamu verzi Philhoweru (${PHILHOWER_INDEX})`);
      process.exit(1);
    }
    files.set(system.archiveFileName, { checksum: system.checksum, source });
  }
}

let downloaded = 0;
let totalBytes = 0;
for (const [name, file] of files) {
  const target = join(MIRROR_DIR, name);
  if (existsSync(target) && checksumOf(readFileSync(target)) === file.checksum) {
    totalBytes += readFileSync(target).length;
    continue;
  }
  process.stdout.write(`stahuji ${name} ... `);
  const response = await fetch(file.source);
  if (!response.ok) {
    console.error(`chyba ${response.status} (${file.source})`);
    process.exit(1);
  }
  const data = Buffer.from(await response.arrayBuffer());
  if (checksumOf(data) !== file.checksum) {
    console.error(`kontrolni soucet nesouhlasi (${file.source})`);
    process.exit(1);
  }
  writeFileSync(target, data);
  downloaded++;
  totalBytes += data.length;
  console.log(`${Math.round(data.length / 1e6)} MB`);
}
console.log(`Hotovo: ${files.size} souboru nastroju v dist/nastroje (${Math.round(totalBytes / 1e6)} MB), nove stazeno ${downloaded}.`);
console.log('Na GitHub: gh release upload nastroje dist/nastroje/* -R <repozitar> --clobber');
