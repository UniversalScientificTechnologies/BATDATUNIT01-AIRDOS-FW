// USB service mode (analog board disconnected or button held at start-up):
// SD card reader or USB-I2C bridge; I2C bus switch PCA9541 between the MCU
// and the USB-I2C bridge.
#pragma once

#include "config.h"

// ---- I2C bus switch PCA9541 ----

bool i2c_switch_forceTakeBus();
bool i2c_switch_isBusMine();

// ---- USB service mode ----

void usbServiceMode();
