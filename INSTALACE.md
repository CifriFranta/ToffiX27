# Instalace desky Toffi X27 do Arduina

Jednoduchý návod, jak do Arduino IDE přidat desku **Toffi X27** (závodní stopař s Raspberry Pi Pico 2 W)
a nahrát do robota první program. Funguje v Arduino IDE 1.8.19 i v IDE 2.

## 1. Adresa správce desek

**Soubor → Předvolby → Další adresy správce desek** – vložit adresu (v IDE 1.8 oddělit od jiných adres čárkou):

```
https://raw.githubusercontent.com/CifriFranta/ToffiX27/main/package_toffix27_index.json
```

Potvrdit **OK**.

## 2. Deska Toffi X27

**Nástroje → Vývojová deska → Manažer desek**, vyhledat **Toffi X27** a nainstalovat nejnovější verzi.
Správce desek stáhne balíček i nástroje (překladač asi 130 MB). Jiné jádro (Raspberry Pi Pico) instalovat není potřeba –
deska Toffi X27 má od 0.5.7 všechno v sobě.

## 3. Výběr desky a ukázka

1. **Nástroje → Vývojová deska → Toffi X27**. Nic dalšího se nenastavuje, deska má všechno napevno.
2. **Soubor → Příklady → ToffiX27 → ToffiX27_Demo**.
3. **Ověřit** (✓) – ukázka se musí přeložit bez chyby.

## 4. Nahrání do robota

- **Poprvé:** držet tlačítko **BOOTSEL** na Picu a připojit USB kabel (pak pustit). V počítači se objeví disk
  **RP2350**. V **Nástroje → Port** vybrat **UF2 Board** a dát **Nahrát** (→).
- **Příště:** robot se hlásí jako sériový port (COMx) – vybrat ho v **Nástroje → Port** a dát **Nahrát**.
- **Přes Wi-Fi (od 0.5.6):** po překladu je program ve složce **`build/`** sketche. Na stránce robota
  **Soubory → Nahrát program** přetáhnout složku `build/`; robot se sám restartuje s novým programem.

## Vlastní program

Program se píše do **`setup1()`** a **`loop1()`**, na začátek patří:

```cpp
#include <ToffiX27.h>
TOFFIX27_REQUIRE(0, 5, 7);   // verze desky, pro kterou je program psaný
```

`setup()` a `loop()` se nepíšou – jsou v knihovně (Wi-Fi a stránka robota).

## Když něco nejde

| Problém | Řešení |
|---|---|
| Toffi X27 není v Manažeru desek | zkontrolovat adresu z kroku 1; IDE 2 restartovat (seznam stahuje jen při spuštění) |
| Překlad hlásí špatnou verzi Toffi X27 | nainstalovat verzi desky z hlášky, nebo upravit čísla v `TOFFIX27_REQUIRE` |
| „multiple definition of setup“ | program přesunout do `setup1()` / `loop1()` |
| „…jen pro desku Toffi X27“ | vybrat desku Toffi X27 (krok 3) |
| Port robota se neobjeví | nahrát znovu přes BOOTSEL (krok 4 – Poprvé); zkusit jiný kabel (některé jen nabíjí) |

## Nová verze

Nová verze desky se v Manažeru desek nabídne jako **aktualizace** (IDE 1.8 při otevření Manažeru desek,
IDE 2 po restartu). Stačí dát **Aktualizovat**.
