#include "usb_mode.h"

#include <avr/wdt.h>

#include <drivers/pca9541.h>
#include <drivers/xdos_i2c.h>

#include "bms_env.h"
#include "output.h"
#include "board.h"

using namespace xdos;

// ---- I2C bus switch PCA9541 ----

bool i2c_switch_forceTakeBus()
{
  return pca9541::forceTakeBus(PCA9541_ADDR);
}

bool i2c_switch_isBusMine()
{
  return pca9541::isBusMine(PCA9541_ADDR);
}

// ---- USB service mode ----

// Analog board disconnected (or the button held at start-up): the USB of
// the FT260 serves the SD card as a card reader, or the I2C bus as a USB-I2C
// bridge; the button switches between them. The service mode ends when VBUS
// is missing (no USB host connected, bus ours); with the bus held by the PC
// tool (USB-I2C) VBUS cannot be read and the mode ends only with a restart.

// First entry: LEDs, watchdog, 3 s for the voltages to settle.
static void usbServiceBegin()
{
  blinkLeds(true,false,false,80,5);
  digitalWrite(LED1, HIGH);
  digitalWrite(LED2, LOW);
  digitalWrite(LED3, LOW);

  wdt_enable(WDTO_2S);  // watchdog for preventing I2C hanging

  if (i2c_switch_isBusMine())
    getChargerVBUSVoltage();

  for (uint8_t i = 0; i < 3; i++)
  {
    wdt_reset();
    delay(1000); // waiting for stable voltage
  }
  wdt_reset();
}

// Entry action of UsbSdReader / UsbI2c: tone, card reader or USB-I2C.
static void usbModeEnter(Mode mode)
{
  playUSBModeChangeTone();          // Signal mode change to user

  if (mode == Mode::UsbSdReader)
  {
    digitalWrite(LED3, HIGH);
    digitalWrite(EXT_I2C_EN, LOW);  // USB-SD mode: external 3V3 I2C supply off
    digitalWrite(SDmode, HIGH);     // SD card reader oscilator on
    i2cWriteReg(SD_READER_ADDR, 0x00, 0b00010011); // card reader on, register 0: 0b0001 0 01 1
  }
  else
  {
    digitalWrite(LED3, LOW);
    digitalWrite(EXT_I2C_EN, HIGH); // USB-I2C mode: external 3V3 I2C supply on
    i2cWriteReg(SD_READER_ADDR, 0x00, 0b00010000); // card reader off, register 0: 0b0001 0 00 0
    digitalWrite(SDmode, LOW);      // SD card reader oscilator off
  }
  delay(1000);
}

Mode usbServiceRun(Mode mode)
{
  static bool started = false;
  static uint8_t vbusMissing = 0;  // passes in a row without VBUS

  if (!started)
  {
    started = true;
    usbServiceBegin();
  }
  usbModeEnter(mode);

  while (true)
  {
    Inputs in = boardReadPins();
    // VBUS only without a host, so a connected PC never powers the unit off.
    boardReadBus(in, !in.usbHost);
    digitalWrite(LED2, !in.busMine); // red led when I2C is not mine

    wdt_reset();
    if (usbVbusGone(vbusMissing, in))
    {
      Serial1.println("#PowerOff by usb disconected");
      return nextMode(mode, in, true);
    }
    wdt_reset();

    if (in.buttonDown)
    {
      in.button = waitButtonRelease();
      Mode next = nextMode(mode, in);
      if (next != mode) return next;
    }
  }
}
