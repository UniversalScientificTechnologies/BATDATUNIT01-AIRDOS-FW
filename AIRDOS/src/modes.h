// Modes of the firmware and the rules between them - pure logic without
// hardware, tested natively (AIRDOS/test/test_modes). See ARCHITEKTURA.md,
// "Režimy a stavový automat": every mode has a function runX() (main.cpp)
// that reads the inputs, reacts to them itself and then asks nextMode()
// whether to leave the mode.
#pragma once

#include <stdint.h>

enum class Mode : uint8_t
{
  Start,         // setup(): before the first decision
  Measure,       // measurementRun(), decides at the end of a block
  UsbSdReader,   // USB service mode: SD card reader
  UsbI2c,        // USB service mode: USB-I2C bridge (FT260)
  PowerOff,      // ship mode, the unit is still running after 5 s if powered externally
  DischargeOff,  // discharge C21, then PowerOff
  Halt,          // wait for the watchdog to restart the unit (USB mode left
                 // or the discharge cancelled with the analog part in: the
                 // start goes to the measurement)
};

// The button as one event, after it was released (or held too long).
enum class Button : uint8_t
{
  None,
  Short,   // released within 3 s
  Long,    // held over 3 s, then released
  Stuck,   // held over 15 s - no action
};

enum class Tristate : uint8_t
{
  No,
  Yes,
  Unknown,
};

struct Inputs
{
  bool analogConnected;    // ACONNECT low
  bool usbHost;            // FT260 enumerated by a host (ENUM_FT260_USB low)
  bool buttonDown;         // button pressed right now
  Button button;           // event of a press, filled by the mode function
  bool busMine;            // PCA9541: the I2C bus belongs to the MCU
  Tristate externalPower;  // VBUS; Unknown when it cannot be read (in the
                           // measurement read only with the analog board out)
  bool batteryLow;         // running from the cell and its voltage below the limit (board)
};

const uint32_t kButtonLongMs = 3000;
const uint32_t kButtonStuckMs = 15000;

// Event of a press held for heldMs.
Button classifyPress(uint32_t heldMs);

// The mode to continue in. Measure: at the end of a block; USB modes: in
// every pass of their loop (with vbusGone from usbVbusGone());
// DischargeOff: during the discharge and right before the power goes off.
Mode nextMode(Mode current, const Inputs &in, bool vbusGone = false);

// USB service mode: counts the passes with VBUS missing (only while no host
// is connected and the bus is ours, as before), true after more than 10 in
// a row.
bool usbVbusGone(uint8_t &count, const Inputs &in);

// Where to continue when the power-off did not happen (external power):
// from the measurement back to it; from a USB mode to the other one (the
// press toggled it before the countdown); after the discharge at the end
// of the USB service mode wait for the watchdog.
Mode afterIgnoredPowerOff(Mode from, bool discharged);
