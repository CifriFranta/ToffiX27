#include "SensorScan.h"       // trida SensorScan + globalni instance
#include "../ToffiIO.h"       // GPIO_B0..B3, ADC_AD, ADC_MUX, MUX_IPROPI1, MUX_IPROPI2
#include "hardware/adc.h"     // adc_select_input, adc_set_round_robin, adc_fifo_*, adc_run, adc_set_clkdiv
#include "hardware/dma.h"     // dma_claim_unused_channel, dma_channel_*
#include "hardware/pio.h"     // pio_claim_free_sm_and_add_program_for_gpio_range, pio_sm_*
#include "hardware/clocks.h"  // clock_configure_int_divider, clock_get_hz
#include "hardware/gpio.h"    // gpio_set_function
#include "sensor_mux.pio.h"   // program PIO pro adresu multiplexeru

namespace hw {  // moduly hardwaru v prostoru hw - jmena se nesrazi s uzivatelskym programem

SensorScan sensorScan;

/// pocet kanalu multiplexeru desky cidel
static constexpr uint32_t CHANNELS = 16;
/// prevodu ADC na kanal: stridave vstup cidel (sude) a vstup muxu proudu (liche), po 4
static constexpr uint32_t SAMPLES_PER_CHANNEL = 8;
/// v kanalu se pouziji prevody cidel s timto poradim (prvni dva se zahodi - ustaleni po prepnuti adresy)
static constexpr uint32_t SENSOR_SAMPLE_A = 4;
static constexpr uint32_t SENSOR_SAMPLE_B = 6;
/// a prevody muxu proudu s timto poradim
static constexpr uint32_t CURRENT_SAMPLE_A = 5;
static constexpr uint32_t CURRENT_SAMPLE_B = 7;
/// mux proudu U6 ma adresu z GPIO_B0/B1 = dva nejnizsi bity kanalu cidel
static constexpr uint32_t CURRENT_ADDRESS_MASK = 3;
/// kanalu cidel, pri kterych U6 ukazuje jeden proud (16 / 4) - kazdy dava 2 prevody, celkem 8 jako AnalogMux::SAMPLES
static constexpr uint32_t CURRENT_WINDOWS = CHANNELS / (CURRENT_ADDRESS_MASK + 1);
/// vsech prevodu jednoho cteni
static constexpr uint32_t TOTAL_SAMPLES = CHANNELS * SAMPLES_PER_CHANNEL;
/// takty ADC na jeden prevod (pevne v hardwaru)
static constexpr uint32_t ADC_CYCLES_PER_SAMPLE = 96;
/// delic systemovych hodin pro ADC i PIO (150 MHz / 4 = 37,5 MHz, ADC smi nejvys 48 MHz)
static constexpr uint32_t CLOCK_DIVIDER = 4;
/// takty PIO navic na kanal v programu sensor_mux (mov pins, mov y, jmp x a posledni jmp y)
static constexpr uint32_t PIO_CYCLES_PER_CHANNEL_EXTRA = 4;
/// cekani PIO na kanal: doba kanalu = SAMPLES_PER_CHANNEL prevodu
static constexpr uint32_t PIO_HOLD_CYCLES = SAMPLES_PER_CHANNEL * ADC_CYCLES_PER_SAMPLE - PIO_CYCLES_PER_CHANNEL_EXTRA;
/// nejdelsi cekani na konec cteni (us) - cteni trva asi 328 us a bezi mezi tiky, takze je pri prevzeti hotove
static constexpr uint32_t FINISH_TIMEOUT_US = 500;
/// nejvetsi hodnota ADC (12 bitu)
static constexpr uint16_t ADC_MASK = 0x0FFF;
/// vstupy ADC ve stridani: cidla a mux proudu
static constexpr uint32_t ROUND_ROBIN_INPUTS = (1u << ADC_AD) | (1u << ADC_MUX);

/// vzorky jednoho cteni (pise DMA)
static uint16_t samples[TOTAL_SAMPLES];
/// blok PIO, stavovy automat a adresa programu
static PIO  scanPio = nullptr;
static uint scanSm = 0;
static uint scanOffset = 0;
/// kanal DMA
static int  scanDma = -1;
/// cteni bezi
static bool running = false;

/**
 * @brief Prepne adresni piny GPIO_B0..B3 na PIO (behem cteni), nebo zpet na bezne GPIO (digitalWrite).
 * @param toPio true = PIO, false = SIO.
 */
static void __not_in_flash_func(setAddressPins)(bool toPio) {
  for (uint pin = GPIO_B0; pin <= GPIO_B3; pin++) {
    if (toPio) {
      pio_gpio_init(scanPio, pin);
    } else {
      gpio_set_function(pin, GPIO_FUNC_SIO);
    }
  }
}

/**
 * @brief Hodnota ADC vzorku (12 bitu).
 * @param index Poradi vzorku v cteni.
 * @return Hodnota 0..4095.
 */
static uint32_t __not_in_flash_func(sampleValue)(uint32_t index) {
  return samples[index] & ADC_MASK;
}

// Hodiny ADC ze systemovych hodin / 4 (stejne jako PIO), program PIO, kanal DMA z FIFO ADC do pole.
bool SensorScan::begin() {
  // ADC a PIO ze stejnych hodin: adresa a prevody nemohou ujet. Prevod pak trva 96 / 37,5 MHz = 2,56 us.
  clock_configure_int_divider(clk_adc, 0, CLOCKS_CLK_ADC_CTRL_AUXSRC_VALUE_CLKSRC_PLL_SYS, clock_get_hz(clk_sys), CLOCK_DIVIDER);

  // PIO: adresa multiplexeru na 4 pinech, takt PIO = takt ADC
  if (!pio_claim_free_sm_and_add_program_for_gpio_range(&sensor_mux_program, &scanPio, &scanSm, &scanOffset,
                                                         GPIO_B0, GPIO_B3 - GPIO_B0 + 1, true)) {
    return false;
  }
  pio_sm_config config = sensor_mux_program_get_default_config(scanOffset);
  sm_config_set_out_pins(&config, GPIO_B0, GPIO_B3 - GPIO_B0 + 1);
  sm_config_set_clkdiv_int_frac8(&config, CLOCK_DIVIDER, 0);
  pio_sm_set_consecutive_pindirs(scanPio, scanSm, GPIO_B0, GPIO_B3 - GPIO_B0 + 1, true);
  pio_sm_init(scanPio, scanSm, scanOffset, &config);
  pio_sm_set_enabled(scanPio, scanSm, true);   // ceka na start (pull)

  // DMA: kazdy prevod z FIFO ADC do pole vzorku
  scanDma = dma_claim_unused_channel(false);
  if (scanDma < 0) {
    return false;
  }
  dma_channel_config dmaConfig = dma_channel_get_default_config(scanDma);
  channel_config_set_transfer_data_size(&dmaConfig, DMA_SIZE_16);
  channel_config_set_read_increment(&dmaConfig, false);
  channel_config_set_write_increment(&dmaConfig, true);
  channel_config_set_dreq(&dmaConfig, DREQ_ADC);
  dma_channel_configure(scanDma, &dmaConfig, samples, &adc_hw->fifo, TOTAL_SAMPLES, false);

  ready = true;
  return true;
}

// ADC do volneho behu se stridanim vstupu, FIFO a DMA, adresni piny PIO, start PIO a ADC hned po sobe.
bool __not_in_flash_func(SensorScan::start)() {
  if (!ready) {
    return false;
  }
  adc_select_input(ADC_AD);                       // prvni prevod z cidel, dalsi stridave mux proudu a cidla
  adc_set_round_robin(ROUND_ROBIN_INPUTS);
  adc_set_clkdiv(0);                              // prevody hned po sobe (96 taktu)
  adc_fifo_setup(true, true, 1, false, false);    // FIFO, pozadavek DMA od 1 vzorku, bez chyboveho bitu, 12 bitu
  adc_fifo_drain();
  dma_channel_set_write_addr(scanDma, samples, false);
  dma_channel_set_trans_count(scanDma, TOTAL_SAMPLES, true);
  setAddressPins(true);

  // start: PIO hned nastavi adresu 0, ADC zacne prevadet - faze mezi nimi je pokazde stejna
  pio_sm_put(scanPio, scanSm, PIO_HOLD_CYCLES);
  adc_run(true);
  running = true;
  return true;
}

// Ceka na DMA, zastavi ADC, vrati piny, FIFO a vyber vstupu; prumery cidel a proudu.
bool __not_in_flash_func(SensorScan::finish)(uint16_t *raw, uint32_t *currents) {
  if (!running) {
    return false;
  }
  const uint32_t startUs = time_us_32();
  bool done = true;
  while (dma_channel_is_busy(scanDma)) {
    if (time_us_32() - startUs > FINISH_TIMEOUT_US) {
      done = false;
      break;
    }
  }
  const uint32_t waitedUs = time_us_32() - startUs;
  if (waitedUs > waitMaxUs) {
    waitMaxUs = waitedUs;
  }

  // ADC a piny zpet do bezneho rezimu (baterie a zalozni cteni ctou ADC primo a adresu pres digitalWrite)
  adc_run(false);
  adc_set_round_robin(0);
  if (!done) {
    // cteni nedobehlo: DMA zrusit, PIO vratit na start programu (ceka na dalsi start)
    dma_channel_abort(scanDma);
    pio_sm_clear_fifos(scanPio, scanSm);
    pio_sm_restart(scanPio, scanSm);
    pio_sm_exec(scanPio, scanSm, pio_encode_jmp(scanOffset));
    timeouts = timeouts + 1;
  }
  adc_fifo_drain();
  adc_fifo_setup(false, false, 0, false, false);
  setAddressPins(false);
  running = false;
  if (!done) {
    return false;
  }

  // cidla: prumer dvou ustalenych prevodu kazdeho kanalu
  for (uint32_t channel = 0; channel < CHANNELS; channel++) {
    const uint32_t base = channel * SAMPLES_PER_CHANNEL;
    raw[channel] = (uint16_t)((sampleValue(base + SENSOR_SAMPLE_A) + sampleValue(base + SENSOR_SAMPLE_B)) / 2);
  }

  // proudy: kanaly cidel, kdy U6 ukazuje IPROPI1 nebo IPROPI2, po dvou prevodech - prumer 8 prevodu
  uint32_t sumIpropi1 = 0;
  uint32_t sumIpropi2 = 0;
  for (uint32_t channel = 0; channel < CHANNELS; channel++) {
    const uint32_t base = channel * SAMPLES_PER_CHANNEL;
    const uint32_t pair = sampleValue(base + CURRENT_SAMPLE_A) + sampleValue(base + CURRENT_SAMPLE_B);
    if ((channel & CURRENT_ADDRESS_MASK) == MUX_IPROPI1) {
      sumIpropi1 += pair;
    } else if ((channel & CURRENT_ADDRESS_MASK) == MUX_IPROPI2) {
      sumIpropi2 += pair;
    }
  }
  currents[0] = sumIpropi1 / (CURRENT_WINDOWS * 2);
  currents[1] = sumIpropi2 / (CURRENT_WINDOWS * 2);
  return true;
}

}  // namespace hw
