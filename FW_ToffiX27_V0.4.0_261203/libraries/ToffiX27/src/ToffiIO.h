#ifndef TOFFI_IO_H
#define TOFFI_IO_H

// =============================== MAPA PINU ================================
// Raspberry Pi Pico 2 W na desce Toffi Pi Pico 27. Arduino pin = cislo GPIO (jadro Philhower).
// Zdroj: projectMemory/pico/pinova-mapa-pico-w.md (praporky ve schematu `GPn/FUNKCE`).
//
//  GPIO | Funkce        | Poznamka
//  -----|---------------|-----------------------------------------------------
//    0  | TX            | UART0 -> prevodnik urovni na SERIAL/M3 (5 V)
//    1  | RX            | UART0 <- prevodnik urovni
//    2  | PH1           | U2 DRV8876 -> CN12 = pravy motor, smer (overeno na desce 2026-10-22)
//    3  | EN1           | U2 -> pravy motor, PWM
//    4  | PH2           | U3 DRV8876 -> CN13 = levy motor, smer
//    5  | EN2           | U3 -> levy motor, PWM
//    6  | ENC1 A        | CN12 = enkoder praveho motoru, vnejsi pull-up na 3V3
//    7  | ENC1 B        |
//    8  | ENC2 A        | CN13 = enkoder leveho motoru, vnejsi pull-up na 3V3
//    9  | ENC2 B        |
//   10  | ENTER         | tlacitko na GND, interni pull-up
//   11  | ON            | osvetleni desky cidel
//   12  | TRIG          | ultrazvuk (ENC3) pres prevodnik urovni
//   13  | ECHO          | ultrazvuk (ENC3) pres prevodnik urovni
//   14  | B0            | adresa muxu desky cidel + A0 muxu U6
//   15  | B1            | adresa muxu desky cidel + A1 muxu U6
//   16  | B2            | adresa muxu desky cidel
//   17  | B3            | adresa muxu desky cidel
//   18  | SLEEP         | nSLEEP obou driveru, vnejsi pull-down 10k
//   19  | PMODE         | PMODE obou driveru, vnejsi pull-down 10k, zachyti se pri probuzeni
//   20  | SDA           | I2C0 (CN3), pull-up 4k7
//   21  | SCL           | I2C0 (CN3), pull-up 4k7
//   22  | LED_DIN       | data WS2812 (WS1-WS8) pres prevodnik Q5
//   26  | AD            | ADC0 - vystup muxu desky cidel
//   27  | MUX           | ADC1 - vystup muxu U6 (IPROPI1, IPROPI2, AN1, AN2)
//   28  | VBAT          | ADC2 - napeti baterie pres delic 20k/10k (x 1/3)
//  23, 24, 25, 29 - interni piny Pico 2 W (WiFi cip), nepouzivat.
// =========================================================================

// ====== Motory (2x DRV8876, rezim PH/EN) ======
// Nazvy podle schematu (praporky GP2/PH1 ...); fyzicky U2 (PH1/EN1) toci pravym a U3 (PH2/EN2) levym motorem.
/// U2, pravy motor - smer
#define GPIO_PH1        2
/// U2, pravy motor - PWM
#define GPIO_EN1        3
/// U3, levy motor - smer
#define GPIO_PH2        4
/// U3, levy motor - PWM
#define GPIO_EN2        5
/// nSLEEP obou driveru (0 = spanek)
#define GPIO_SLEEP     18
/// PMODE obou driveru (0 = PH/EN, 1 = PWM), zachyti se pri probuzeni
#define GPIO_PMODE     19

// ====== Enkodery (kvadratura, pary na sousednich GPIO kvuli PIO) ======
/// enkoder praveho motoru (CN12), faze A
#define GPIO_ENC1_A     6
/// enkoder praveho motoru (CN12), faze B
#define GPIO_ENC1_B     7
/// enkoder leveho motoru (CN13), faze A
#define GPIO_ENC2_A     8
/// enkoder leveho motoru (CN13), faze B
#define GPIO_ENC2_B     9

// ====== Tlacitko ======
/// tlacitko ENTER na GND, interni pull-up (stisk = LOW)
#define GPIO_ENTER     10

// ====== Deska cidel cary (mux 16 kanalu) ======
/// osvetleni cidel (1 = zapnuto)
#define GPIO_ON        11
/// adresa muxu, bit 0 (sdileno s A0 muxu U6)
#define GPIO_B0        14
/// adresa muxu, bit 1 (sdileno s A1 muxu U6)
#define GPIO_B1        15
/// adresa muxu, bit 2
#define GPIO_B2        16
/// adresa muxu, bit 3
#define GPIO_B3        17
/// analogovy vystup muxu desky cidel
#define GPIO_AD        26
/// ADC vstup GPIO_AD
#define ADC_AD          0

// ====== Mux U6 (TMUX1204) - proudy motoru a analogove vstupy CN6 ======
// Adresa = GPIO_B0 (A0) a GPIO_B1 (A1), sdilena s deskou cidel; po zmene adresy nechat ustalit.
/// vystup muxu U6
#define GPIO_MUX       27
/// ADC vstup GPIO_MUX
#define ADC_MUX         1
/// adresa B1 B0 = 00: proud U2 = pravy motor (1 V/A)
#define MUX_IPROPI1     0
/// adresa 01: proud U3 = levy motor (1 V/A)
#define MUX_IPROPI2     1
/// adresa 10: analogovy vstup AN1 (CN6)
#define MUX_AN1         2
/// adresa 11: analogovy vstup AN2 (CN6)
#define MUX_AN2         3

// ====== Napeti baterie ======
/// baterie pres delic 20k/10k
#define GPIO_VBAT      28
/// ADC vstup GPIO_VBAT
#define ADC_VBAT        2
/// napeti baterie = napeti na pinu x 3
#define VBAT_DIVIDER    3

// ====== Ultrazvuk (ENC3) ======
/// spousteci pulz
#define GPIO_TRIG      12
/// odezva
#define GPIO_ECHO      13

// ====== Komunikace ======
/// UART0 TX (SERIAL/M3)
#define GPIO_TX         0
/// UART0 RX (SERIAL/M3)
#define GPIO_RX         1
/// I2C0 SDA (CN3)
#define GPIO_SDA       20
/// I2C0 SCL (CN3)
#define GPIO_SCL       21

// ====== WS2812 (WS1-WS8) ======
/// data WS2812
#define GPIO_LED_DIN   22
/// pocet WS2812 na desce
#define LED_COUNT       8

#endif // TOFFI_IO_H
