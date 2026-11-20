// USB service mode (analog board disconnected or button held at start-up):
// SD card reader or USB-I2C bridge; I2C bus switch PCA9541 between the MCU
// and the USB-I2C bridge.
#pragma once

#include "config.h"
#include "modes.h"

// ---- I2C bus switch PCA9541 ----

bool i2c_switch_forceTakeBus();
bool i2c_switch_isBusMine();

// ---- USB service mode ----

// Runs UsbSdReader or UsbI2c (entry action, then the loop) and returns the
// next mode: the other USB mode (button), PowerOff (long press) or
// DischargeOff (VBUS missing).
Mode usbServiceRun(Mode mode);
