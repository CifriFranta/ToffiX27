# Firmware Toffi X27 – balíček desky pro Arduino

Toffi X27 – závodní stopař s Raspberry Pi Pico 2 W. Firmware je **balíček desky** pro správce desek Arduina:
v seznamu desek přibude deska **Toffi X27** s pevným nastavením a knihovna **ToffiX27** s ukázkou.

## Co je ve složce

| Co | K čemu |
|---|---|
| `FW_ToffiX27_V<x.y.z>_RRMMDD/` | jedna verze balíčku (obsah, který se instaluje); verze podle správce desek, např. `V0.4.0` |
| `…/boards.txt`, `…/platform.txt`, `…/programmers.txt`, `…/tools/`, `…/lib/` | deska Toffi X27; **vyrábí je `tools/make-platform.mjs`, ručně neupravovat** |
| `tools/fs/` | předlohy skriptů souborového systému (`build-fs.py`, `upload-fs.py`), které `make-platform.mjs` kopíruje do verze |
| `…/libraries/ToffiX27/src/` | firmware (knihovna `#include <ToffiX27.h>`) |
| `…/libraries/ToffiX27/examples/` | ukázky (Soubor → Příklady → ToffiX27) |
| `…/libraries/ToffiX27/extras/Stranka/` | zdroj stránky robota; do `src/WebFiles.h` ji převede `build-web.mjs` |
| `tools/make-platform.mjs` | vyrobí `boards.txt` a `platform.txt` verze z nainstalovaného jádra Philhower |
| `tools/build-package.mjs` | zabalí verzi do `dist/ToffiX27-<x.y.z>.zip` a zapíše ji do `package_toffix27_index.json` |
| `package_toffix27_index.json` | seznam verzí pro správce desek |

## Deska Toffi X27

- Vychází z desky **Raspberry Pi Pico 2W** jádra **Raspberry Pi Pico/RP2040/RP2350 (Earle Philhower)** a používá jeho
  překladač a nástroje. Jádro musí být nainstalované ve verzi, ze které je `platform.txt` balíčku (0.4.0: **6.4.0**);
  jinak překlad skončí hláškou s požadovanou verzí.
- Nastavení napevno (v Arduinu se nedá změnit): flash 4 MB (2 MB program, 2 MB soubory), **IPv4 s 10 spojeními**
  (s výchozími 5 se stránka robota nenačte celá), CPU 150 MHz, ostatní volby výchozí.
- Program se píše do `setup1()` a `loop1()` (běží na core 1); `setup()` a `loop()` pro core 0 (Wi-Fi a stránka)
  jsou v knihovně a ve sketchi se nepíšou.

## Stránky robota a vlastní stránka (od 0.5.0)

- Stránky firmware jsou vložené v programu: `/index.html` (robot), `/diag.html` (diagnostika).
- Soubory nahrané do souborového systému robota (LittleFS, 2 MB) jsou na adresách **`/fs/…`**
  (soubor `/index.html` souborového systému = `http://<robot>/fs/index.html`).
- Když je v souborovém systému **`index.html`**, ukáže `/` **rozcestník** (Stránka robota / Vlastní stránka)
  a stránky firmware mají v menu odkaz Rozcestník. Bez něj ukáže `/` stránku robota.
- Ve vlastní stránce odkazovat **relativně** (`obrazek.png`, ne `/obrazek.png`) – absolutní adresa by vedla
  na stránky firmware.
- **Nahrání souborového systému (od 0.5.1):** soubory dát do složky **`data/`** ve složce sketche. Při každém překladu
  z ní balíček postaví obraz `<sketch>.fs.uf2` (bez `data/` nic). Nahrání: **Nástroje → Programátor → „Souborový systém
  robota (data/)“** a pak **Projekt → Nahrát pomocí programátoru** (Ctrl+Shift+U); robot musí být připojený přes USB
  a vybraný jeho port. Nahraje se celý souborový systém (co v `data/` není, zmizí); program v robotu zůstane,
  robot se pak sám restartuje. Program se dál nahrává obyčejně (Ctrl+U).
- Souborový systém se při startu jen připojí, **nikdy se neformátuje** (zápis do flash by zastavil tik na core 1);
  nenaformátovaný systém = žádná vlastní stránka. Kontrola `index.html` je jen při startu.

## Instalace

1. V Arduinu (Soubor → Předvolby → Další adresy správce desek) přidat adresu jádra Philhower
   `https://github.com/earlephilhower/arduino-pico/releases/download/global/package_rp2040_index.json`
   a ve správci desek nainstalovat **Raspberry Pi Pico/RP2040/RP2350** ve verzi, kterou balíček vyžaduje (0.4.0: **6.4.0**).
2. Deska Toffi X27 jedním ze dvou způsobů:
   - **Správce desek** – přidat adresu seznamu verzí
     `https://raw.githubusercontent.com/CifriFranta/ToffiX27/main/package_toffix27_index.json` a nainstalovat „Toffi X27“.
     Soubor `.zip` se stahuje jen přes `http(s)` (adresa `file:///` funguje pro seznam, ne pro `.zip`).
     **Nová verze se nabídne až po obnovení seznamu:** IDE 2 ho stahuje jen při spuštění (restartovat IDE),
     IDE 1.8 při otevření správce desek.
   - **Ručně ze složky** – obsah složky verze zkopírovat do `<složka sketchů>/hardware/toffix27/rp2040/`
     (např. `Dokumenty/Arduino/hardware/toffix27/rp2040/boards.txt`) a Arduino restartovat. Najednou jen jedna verze.
3. Vybrat desku **Toffi X27**, otevřít Soubor → Příklady → ToffiX27 → ToffiX27_Demo.

## Převzaté části

- `platform.txt` a `boards.txt` verzí jsou upravené kopie z jádra [arduino-pico](https://github.com/earlephilhower/arduino-pico)
  (Earle F. Philhower, III; licence LGPL-2.1).
- `src/hw/quadrature_encoder.pio.h` a `src/hw/ws2812.pio.h` jsou přeložené programy PIO z
  [pico-examples](https://github.com/raspberrypi/pico-examples) (licence BSD-3-Clause).

## Nová verze

1. Zkopírovat poslední složku verze na `FW_ToffiX27_V<nová verze>_<dnešní datum>`; starou verzi neměnit.
2. Upravit firmware v `libraries/ToffiX27/` a verzi v `library.properties`.
3. `node tools/make-platform.mjs "<jádro Philhower>" FW_ToffiX27_V<x.y.z>_RRMMDD <x.y.z>`
   (jádro např. `%LOCALAPPDATA%/Arduino15/packages/rp2040/hardware/rp2040/6.4.0`).
4. Po změně stránky ve složce knihovny: `node extras/Stranka/build-web.mjs extras/Stranka/data .`
5. Přeložit ukázku, pak `node tools/build-package.mjs FW_ToffiX27_V<x.y.z>_RRMMDD [adresa webu]`.
