// USB service mode (analog board disconnected or button held at start-up):
// SD card reader or USB-I2C bridge.
#pragma once

#include "config.h"
#include "modes.h"

// Runs UsbSdReader or UsbI2c (entry action, then the loop) and returns the
// next mode: the other USB mode (button), PowerOff (long press) or
// DischargeOff (VBUS missing).
Mode usbServiceRun(Mode mode);
