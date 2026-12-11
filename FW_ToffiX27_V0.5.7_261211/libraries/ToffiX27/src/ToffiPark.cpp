#include "ToffiPark.h"            // verejne API tohoto modulu
#include "pico/multicore.h"       // multicore_doorbell_* - zvonky mezi jadry
#include "hardware/irq.h"         // irq_add_shared_handler, irq_set_enabled
#include "hardware/sync.h"        // save_and_disable_interrupts
#include "pico/time.h"            // time_us_32

/// zvonek pro odstaveni core 1 (-1 = nepripraveno)
static int parkDoorbell = -1;
/// core 0 zada odstaveni (dokud true, core 1 stoji)
static volatile bool parkRequested = false;
/// core 1 potvrdil, ze stoji ve smycce v RAM
static volatile bool parkAcknowledged = false;

/**
 * @brief Obsluha zvonku na core 1: kdyz zvoni nas zvonek, zustane ve smycce v RAM s vypnutym prerusenim, dokud core 0 zada
 *        odstaveni; mezitim vyrizuje zadosti jadra Philhower o uspani (zapis do flash) - nejdriv smaze zvonek, pak potvrdi.
 */
static void __not_in_flash_func(parkIrq)() {
  if (parkDoorbell < 0 || !multicore_doorbell_is_set_current_core(parkDoorbell)) {
    return;
  }
  multicore_doorbell_clear_current_core(parkDoorbell);
  const uint32_t interruptState = save_and_disable_interrupts();
  parkAcknowledged = true;
  while (parkRequested) {
    // zadost jadra Philhower (idleOtherCore pred zapisem do flash): smazat jeho zvonek a potvrdit, ze core 1 stoji
    if (!__otherCoreIdled) {
      multicore_doorbell_clear_current_core(_MFIFO::_doorbell);
      __otherCoreIdled = true;
    }
  }
  // zadna zadost nesmi zustat viset - obsluha Philhower by jinak po probuzeni cekala na pusteni, ktere neprijde
  multicore_doorbell_clear_current_core(_MFIFO::_doorbell);
  __otherCoreIdled = false;
  parkAcknowledged = false;
  restore_interrupts(interruptState);
}

// Zvonek pro core 1 a obsluha jeho preruseni na core 1 (zvonky sdileji jedno preruseni, kazda obsluha kontroluje svuj).
void parkInit() {
  parkDoorbell = multicore_doorbell_claim_unused(0b10, false);   // jen core 1
  if (parkDoorbell < 0) {
    return;
  }
  const uint irq = multicore_doorbell_irq_num(parkDoorbell);
  irq_add_shared_handler(irq, parkIrq, PICO_SHARED_IRQ_HANDLER_HIGHEST_ORDER_PRIORITY);
  irq_set_enabled(irq, true);
}

// Zazvoni core 1 a ceka na potvrzeni.
bool parkCore1(uint32_t timeoutUs) {
  if (parkDoorbell < 0) {
    return false;
  }
  if (parkAcknowledged) {
    return true;
  }
  parkRequested = true;
  multicore_doorbell_set_other_core(parkDoorbell);
  const uint32_t startUs = time_us_32();
  while (!parkAcknowledged) {
    if (time_us_32() - startUs > timeoutUs) {
      parkRequested = false;
      return false;
    }
  }
  return true;
}

// Konec odstaveni.
void releaseCore1() {
  parkRequested = false;
  while (parkAcknowledged) {
  }
}

// Stoji core 1?
bool core1IsParked() {
  return parkAcknowledged;
}
