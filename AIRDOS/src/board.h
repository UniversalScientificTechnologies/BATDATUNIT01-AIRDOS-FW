// Board BATDATUNIT01: pins and their initial state, inputs for the modes
// (modes.h), the button with its LED countdown.
#pragma once

#include "config.h"
#include "modes.h"

// Pins and power rails at start-up (analog board powered, SD card reader
// off, external I2C off, SPI to the ADC).
void boardInit();

// GPIO inputs: analog board, USB host, button down (a few us). The I2C
// inputs and the button event are left empty.
Inputs boardReadPins();

// I2C inputs: owner of the bus and VBUS (Unknown when the bus is not ours).
// VBUS is read only when no host is connected (as before); readVbus also
// prints the raw value on Serial1 then.
void boardReadBus(Inputs &in, bool readVbus);

// The button is down: LEDs as a countdown (all on, off after 1, 2 and 3 s),
// wait for the release, restore the LEDs and return the event. Held over
// 15 s gives Stuck while the button is still down.
Button waitButtonRelease();
