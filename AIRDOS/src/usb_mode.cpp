#include "usb_mode.h"

#include <avr/wdt.h>

#include <drivers/bq25628.h>
#include <drivers/pca9541.h>
#include <drivers/xdos_i2c.h>

#include "board.h"

using namespace xdos;

// ---- USB service mode ----

// Analog board disconnected (or the button held at start-up): the USB of
// the FT260 serves the SD card as a card reader, or the I2C bus as a USB-I2C
// bridge; the button switches between them. The service mode ends when VBUS
// is missing (no USB host connected, bus ours); with the bus held by the PC
// tool (USB-I2C) VBUS cannot be read and the mode ends only with a restart.

// First entry: LEDs, watchdog, 3 s for the voltages to settle.
static void usbServiceBegin()
{
  blinkLeds(false,false,true,80,5);
  digitalWrite(LED_USB, HIGH);    // orange: USB service mode
  digitalWrite(LED_CARD, LOW);
  digitalWrite(LED_ERROR, LOW);

  wdt_enable(WDTO_2S);  // watchdog for preventing I2C hanging

  if (pca9541::isBusMine(PCA9541_ADDR))
    bq25628::vbusAdcHigh(CHARGER_ADDR);  // first read after start-up, value not used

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
    // The card really off, then on as setup() leaves it. Coming from the
    // measurement the card was put into SPI mode (SD.begin()) and stays in
    // it until a real power cycle: the CS line (PB4, wired straight to the
    // MAX14502) held high back-powers the "off" card to ~1.8 V (SDSTRESS,
    // 20. 11. 2026) - so the reader found no card. Off: CS low after the
    // supply; on: CS high before it. The other lines go through the
    // multiplexer, on the ADC side here.
    digitalWrite(SS, HIGH);
    digitalWrite(SPI_MUX_SEL, HIGH);  // MCU SPI to the ADC, the card free for the reader
    digitalWrite(SDpower, LOW);       // card off ...
    digitalWrite(SS, LOW);            // ... really: no back-powering through CS
    delay(300);
    digitalWrite(SS, HIGH);           // CS high before the supply
    digitalWrite(SDpower, HIGH);      // SD card power on
    delay(100);
    digitalWrite(LED_CARD, HIGH);   // green: card reader
    digitalWrite(EXT_I2C_EN, LOW);  // USB-SD mode: external 3V3 I2C supply off
    digitalWrite(SDmode, HIGH);     // SD card reader oscilator on
    i2cWriteReg(SD_READER_ADDR, 0x00, 0b00010011); // card reader on, register 0: 0b0001 0 01 1
  }
  else
  {
    digitalWrite(LED_CARD, LOW);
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
    digitalWrite(LED_ERROR, !in.busMine); // red: I2C held by the PC (FT260)

    wdt_reset();
    if (usbVbusGone(vbusMissing, in))
    {
      Mode next = nextMode(mode, in, true);
      if (next == Mode::Halt)
        Serial1.println(F("#USB gone, analog part in: restart to the measurement"));
      else
        Serial1.println(F("#PowerOff by usb disconected"));
      return next;
    }
    wdt_reset();

    if (in.buttonDown)
    {
      in.button = waitButtonRelease(in.externalPower == Tristate::Yes || in.usbHost, false);
      Mode next = nextMode(mode, in);
      if (in.button == Button::Long) reportPowerOffPress(next != Mode::PowerOff);
      if (next != mode) return next;
    }
  }
}
