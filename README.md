# Firmware Toffi X27 – balíček desky pro Arduino

Toffi X27 – závodní stopař s Raspberry Pi Pico 2 W. Firmware je **balíček desky** pro správce desek Arduina:
v seznamu desek přibude deska **Toffi X27** s pevným nastavením a knihovna **ToffiX27** s ukázkou.

## Co je ve složce

| Co | K čemu |
|---|---|
| `FW_ToffiX27_V<x.y.z>_RRMMDD/` | jedna verze balíčku (obsah, který se instaluje); verze podle správce desek, např. `V0.4.0` |
| `…/boards.txt`, `…/platform.txt`, `…/cores/`, `…/variants/`, `…/pico-sdk/`, `…/lib/`, `…/tools/`, knihovny Philhoweru v `…/libraries/` | deska Toffi X27 (od 0.5.7 samostatná); **vyrábí je `tools/make-platform.mjs` a `tools/build-core.mjs`, ručně neupravovat** |
| `tools/fs/` | předloha skriptu `export-bin.py` (kopie přeloženého programu do `build/` sketche), kterou `make-platform.mjs` kopíruje do verze |
| `…/libraries/ToffiX27/src/` | firmware (knihovna `#include <ToffiX27.h>`) |
| `…/libraries/ToffiX27/examples/` | ukázky (Soubor → Příklady → ToffiX27) |
| `…/libraries/ToffiX27/extras/Stranka/` | zdroj stránky robota; do `src/WebFiles.h` ji převede `build-web.mjs` |
| `tools/make-platform.mjs` | vyrobí samostatnou desku verze z jádra Philhower (převezme potřebné soubory) |
| `tools/build-core.mjs` | předpřeloží jádro a knihovny Philhoweru, které firmware používá (`lib/toffix27-core.a`, `lib/toffix27-libraries.a`) |
| `tools/build-package.mjs` | zabalí verzi do `dist/ToffiX27-<x.y.z>.zip` a zapíše ji i s nástroji do `package_toffix27_index.json` |
| `tools/mirror-tools.mjs` | stáhne kopii nástrojů (překladač, python, picotool, openocd) do `dist/nastroje/` pro vydání `nastroje` |
| `package_toffix27_index.json` | seznam verzí pro správce desek |

## Deska Toffi X27

- Vychází z desky **Raspberry Pi Pico 2W** jádra **Raspberry Pi Pico/RP2040/RP2350 (Earle Philhower)**.
- **Od 0.5.7 samostatná:** balíček nese z Philhoweru (0.5.7: **6.5.0**) vše potřebné – jádro a knihovny, které firmware
  používá, **předpřeložené** (při překladu sketche se nepřekládají), hlavičky pico-sdk, `lib/` pro RP2350, variantu Pico 2 W
  a běžné knihovny (Wire, Servo, SD, …). Nástroje (překladač, python, picotool, openocd) instaluje správce desek z vydání
  **`nastroje`** tohoto repozitáře. Philhower **nemusí být nainstalovaný** a jeho nové verze desku nezmění; na novější
  Philhower se přechází jen novou verzí balíčku. (0.4.0–0.5.6 potřebovaly nainstalovaný Philhower 6.4.0.)
- Čistý překlad sketche robota ~60 s místo ~130 s (zbytek je knihovna ToffiX27 a sketch), opakovaný ~10 s.
- Nastavení napevno (v Arduinu se nedá změnit): flash 4 MB (2 MB program, 2 MB soubory), **IPv4 s 10 spojeními**
  (s výchozími 5 se stránka robota nenačte celá), CPU 150 MHz, ostatní volby výchozí.
- Program se píše do `setup1()` a `loop1()` (běží na core 1); `setup()` a `loop()` pro core 0 (Wi-Fi a stránka)
  jsou v knihovně a ve sketchi se nepíšou.

## Verze firmware ve sketchi (od 0.5.3)

Hned pod `#include <ToffiX27.h>` napsat `TOFFIX27_REQUIRE(0, 5, 7);` (verze, pro kterou je sketch psaný). S jinou verzí desky
Toffi X27 překlad skončí hláškou, kterou verzi nainstalovat; čísla verze dosazuje deska (`TOFFIX27_VERSION_MAJOR/MINOR/PATCH`,
`TOFFIX27_VERSION_TEXT`). Sketch přeložený pro jinou desku než Toffi X27 skončí chybou s návodem.

## Program s pevným taktem (od 0.5.3)

`Robot.waitTick()` na začátku `loop1()` počká na konec dalšího tiku obsluhy (2 ms) a vrátí, kolik tiků od minulého volání
proběhlo (1 = krok stihl tik). Krok programu pak pracuje s čerstvými daty z tiku; výkon motorů nastavený v kroku provede
až další tik.

## Datový kanál program ↔ stránka (od 0.5.3)

- Program: `Wifi.writeData(data, délka)` pošle zprávu (nejvýš `ToffiWifi::DATA_MAX` = 4096 B) všem otevřeným stránkám,
  `Wifi.dataAvailable()` vrátí délku další zprávy od stránky, `Wifi.readData(buffer, velikost)` ji přečte. Nic z toho nečeká:
  plná fronta (32 kB ven, 8 kB dovnitř) zprávu odmítne (`writeData` vrátí `false`); bez otevřené stránky se zprávy zahazují.
- Stránka: stejné spojení WebSocket jako stav (port 81), `ws.binaryType = 'arraybuffer'`; zprávy programu jsou binární rámce
  (jedna zpráva = jeden rámec), zprávu programu pošle `ws.send(ArrayBuffer / Uint8Array)`. Textové rámce dál nesou stav a terminál.

## Stránky robota a vlastní stránka (od 0.5.0)

- Stránky firmware jsou vložené v programu: `/index.html` (robot), `/diag.html` (diagnostika).
- Soubory nahrané do souborového systému robota (LittleFS, 2 MB) jsou na adresách **`/fs/…`**
  (soubor `/index.html` souborového systému = `http://<robot>/fs/index.html`).
- Když je v souborovém systému **`index.html`**, ukáže `/` **rozcestník** (Stránka robota / Vlastní stránka)
  a stránky firmware mají v menu odkaz Rozcestník. Bez něj ukáže `/` stránku robota.
- Ve vlastní stránce odkazovat **relativně** (`obrazek.png`, ne `/obrazek.png`) – absolutní adresa by vedla
  na stránky firmware.
- **Soubory přes Wi-Fi (od 0.5.5):** soubory vlastní stránky patří do složky **`data/`** ve složce sketche; na stránce
  robota **Soubory** přetáhnout složku `data/` (stejná jména se přepíšou, ostatní zůstanou), mazání; jen ve stoji.
  Programátor „Souborový systém robota (data/)“ (0.5.1–0.5.6) od **0.5.7 není**.
- Souborový systém se při startu jen připojí, **nikdy se sám neformátuje** (zápis do flash by zastavil tik na core 1);
  nepřipravený systém = žádná vlastní stránka. **Nové Pico** (souborový systém ještě není): na stránce Soubory
  **Připravit souborový systém** (od 0.5.7; smaže všechny soubory, potvrzuje se druhým kliknutím, jen ve stoji).

## Nahrání programu přes Wi-Fi (od 0.5.6)

- Při každém překladu (Ověřit i Nahrát) uloží balíček přeložený program do složky **`build/`** ve složce sketche:
  `<sketch>.bin` a zabalený `<sketch>.bin.gz` (asi třetinový, robot ho rozbalí sám).
- Na stránce robota **Soubory → Nahrát program** přetáhnout složku `build/` (vybere se `.bin.gz`) nebo jeden soubor.
  Robot zkontroluje začátek souboru (jiný soubor odmítne a nic nepřepíše), uloží ho, restartuje se a zavaděč jádra
  program přepíše; stránka počká, až se robot vrátí (asi 10 s). Jen ve stoji; při slabé baterii stránka varuje.
- **Poprvé** se verze 0.5.6 a novější nahrává přes USB, když je v robotu starší verze – ta program přes Wi-Fi přijmout neumí.
- Složku `build/` nedávat do gitu (dá se kdykoli přeložit znovu).

## Instalace

Jednoduchý návod krok za krokem: [INSTALACE.md](INSTALACE.md).

1. **Správce desek** – v Arduinu (Soubor → Předvolby → Další adresy správce desek) přidat adresu seznamu verzí
   `https://raw.githubusercontent.com/CifriFranta/ToffiX27/main/package_toffix27_index.json` a ve správci desek
   nainstalovat „Toffi X27“ (stáhne balíček i nástroje). Adresa Philhoweru od 0.5.7 není potřeba.
   **Nová verze se nabídne až po obnovení seznamu:** IDE 2 ho stahuje jen při spuštění (restartovat IDE),
   IDE 1.8 při otevření správce desek. Soubor `.zip` se stahuje jen přes `http(s)`.
2. Vybrat desku **Toffi X27**, otevřít Soubor → Příklady → ToffiX27 → ToffiX27_Demo.

Rozpracovaná verze se zkouší ručně: obsah složky verze do `<složka sketchů>/hardware/toffix27dev/rp2040/` (v `boards.txt`
a `platform.txt` jiný název, aby se nepletla s vydanou), nástroje vezme z nainstalované vydané verze. Arduino restartovat.

## Převzaté části

- Deska (`platform.txt`, `boards.txt`, jádro, knihovny, `lib/`, `tools/`) je převzatá z jádra
  [arduino-pico](https://github.com/earlephilhower/arduino-pico) (Earle F. Philhower, III; licence LGPL-2.1, v balíčku
  `LICENSE-arduino-pico`); hlavičky pico-sdk (Raspberry Pi, BSD-3-Clause, `pico-sdk/LICENSE.TXT`). Jádro a použité
  knihovny jsou v balíčku předpřeložené, jejich zdroje jsou v arduino-pico ve stejné verzi.
- Nástroje ve vydání `nastroje` jsou beze změny kopie z [pico-quick-toolchain](https://github.com/earlephilhower/pico-quick-toolchain)
  (GCC a další, licence a zdroje tamtéž).
- `src/hw/quadrature_encoder.pio.h` a `src/hw/ws2812.pio.h` jsou přeložené programy PIO z
  [pico-examples](https://github.com/raspberrypi/pico-examples) (licence BSD-3-Clause).

## Nová verze

1. Zkopírovat poslední složku verze na `FW_ToffiX27_V<nová verze>_<dnešní datum>`; starou verzi neměnit.
2. Upravit firmware v `libraries/ToffiX27/` a verzi v `library.properties`.
3. `node tools/make-platform.mjs "<jádro Philhower>" FW_ToffiX27_V<x.y.z>_RRMMDD <x.y.z>`
   (jádro např. `%LOCALAPPDATA%/Arduino15/packages/rp2040/hardware/rp2040/6.5.0`; jen na počítači, kde se balíček vyrábí),
   pak `node tools/build-core.mjs FW_ToffiX27_V<x.y.z>_RRMMDD "<jádro Philhower>"` (předpřeložené jádro a knihovny).
4. Po změně stránky ve složce knihovny: `node extras/Stranka/build-web.mjs extras/Stranka/data .`
5. Přeložit ukázku, pak `node tools/build-package.mjs FW_ToffiX27_V<x.y.z>_RRMMDD https://github.com/CifriFranta/ToffiX27/releases/download/v<x.y.z>/`.
6. Při jiné verzi nástrojů než v posledním vydání `nastroje`: `node tools/mirror-tools.mjs` a nahrát `dist/nastroje/*`
   do vydání `nastroje` (`gh release upload nastroje dist/nastroje/* --clobber`).
