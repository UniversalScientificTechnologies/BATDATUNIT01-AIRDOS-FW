#include "board.h"

#include <avr/wdt.h>

#include "bms_env.h"
#include "usb_mode.h"

void boardInit()
{
  pinMode(ACONNECT, INPUT);       // detection of the analog board
  pinMode(ENUM_FT260_USB, INPUT); // USB host on the FT260
  pinMode(RTS, INPUT);            // handshake of the FT260 UART

  pinMode(BTN_USER_A, INPUT);     // button on the front panel

  pinMode(DRESET, OUTPUT);   // peak detector
  pinMode(DSET, OUTPUT);
  pinMode(CONV, INPUT);

  pinMode(BUZZER, OUTPUT); // Set the buzzer pin as an output
  pinMode(LED1, OUTPUT);
  pinMode(LED2, OUTPUT);
  pinMode(LED3, OUTPUT);

  pinMode(SPI_MUX_SEL, OUTPUT);   // SDcard/ADC
  digitalWrite(SPI_MUX_SEL, HIGH); // ADC

  pinMode(EXT_I2C_EN, OUTPUT);

  pinMode(POWER3V3, OUTPUT);    // Analog power 3.3 V
  digitalWrite(POWER3V3, HIGH); // on
  pinMode(POWER5V, OUTPUT);     // Analog power 5 V
  digitalWrite(POWER5V, HIGH);  // on

  pinMode(SDpower, OUTPUT);  // SDcard interface
  pinMode(SDmode, OUTPUT);
  pinMode(SS, OUTPUT);
  pinMode(MOSI, INPUT);
  pinMode(MISO, INPUT);
  pinMode(SCK, OUTPUT);

  digitalWrite(SDpower, HIGH);   // SD card power on
  digitalWrite(SS, HIGH);        // Disable SD card
  digitalWrite(SCK, LOW);
  delay(100);

  digitalWrite(SDmode, LOW);     // SD card reader oscillator off

  pinMode(EXT_I2C_EN, OUTPUT);    // Disable external I2C
  digitalWrite(EXT_I2C_EN, LOW);
}

Inputs boardReadPins()
{
  Inputs in = {};
  in.analogConnected = digitalRead(ACONNECT) == LOW;
  in.usbHost = digitalRead(ENUM_FT260_USB) == LOW;
  in.buttonDown = digitalRead(BTN_USER_A) == LOW;
  in.button = Button::None;
  in.busMine = true;
  in.externalPower = Tristate::Unknown;
  return in;
}

void boardReadBus(Inputs &in, bool readVbus)
{
  in.busMine = i2c_switch_isBusMine();
  in.externalPower = Tristate::Unknown;
  if (readVbus && in.busMine)
  {
    uint8_t vbus = getChargerVBUSVoltage();
    Serial1.println(vbus);
    in.externalPower = vbus < 17 ? Tristate::No : Tristate::Yes;  // 17: ~4.5 V
  }
}

Button waitButtonRelease()
{
  uint8_t led1 = digitalRead(LED1);
  uint8_t led2 = digitalRead(LED2);
  uint8_t led3 = digitalRead(LED3);

  digitalWrite(LED1, HIGH);
  digitalWrite(LED2, HIGH);
  digitalWrite(LED3, HIGH);

  uint32_t startMs = millis();
  uint32_t heldMs = 0;
  while (digitalRead(BTN_USER_A) == LOW)
  {
    uint32_t nowMs = millis();
    if (nowMs % 500 == 0) wdt_reset();
    heldMs = nowMs - startMs;
    if (heldMs > 1000) digitalWrite(LED1, LOW);
    if (heldMs > 2000) digitalWrite(LED2, LOW);
    if (heldMs > kButtonLongMs) digitalWrite(LED3, LOW);
    if (heldMs > kButtonStuckMs) break;  // stuck or blocked: no power-off
  }

  Button b = classifyPress(heldMs);
  if (b == Button::Stuck) Serial1.println("#PowerOff aborted: button held too long");
  if (b == Button::Long) Serial1.println("#PowerOff by button");

  digitalWrite(LED1, led1);
  digitalWrite(LED2, led2);
  digitalWrite(LED3, led3);
  return b;
}
