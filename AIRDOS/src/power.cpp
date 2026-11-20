#include "power.h"

#include <avr/wdt.h>

#include <drivers/bq25628.h>
#include <drivers/pcf85263a.h>

#include "config.h"
#include "output.h"
#include "usb_mode.h"

// Power off without discharging C21: power-off tone, then disable charger BATFET
// (ship mode). Used for intentional power-off by button - skipping the C21 discharge
// keeps the QON node high so the device stays off (see powerOffWithDischarge).
//
// On battery power the MCU loses power inside this function and never returns. If external
// (USB) power is present the charger ignores the shutdown and the MCU keeps running; in that
// case this function waits a few seconds and then returns, so the caller can resume normal
// operation instead of being left in an undefined state where it might corrupt data.
void powerOff()
{
    i2c_switch_forceTakeBus();

    wdt_reset();
    playPowerOffTone();

    // Disable charger BATFET (ship mode) - removes power when running from battery.
    xdos::bq25628::writeReg(xdos::bq25628::kRegCtrl2, 0x0A, CHARGER_ADDR);

    // Give the power path time to actually cut power. Keep the watchdog fed so we do not
    // reset mid-shutdown. If we are still running after this, the shutdown was ignored
    // (external power present) - return so the caller can resume normal operation.
    for(uint8_t i=0; i<5; i++)
    {
      wdt_reset();
      delay(1000);
    }

    Serial1.println("#PowerOff ignored (external power present), resuming");
    wdt_reset();
}

// Discharge C21 via 1024 Hz on the RTC INTA pin, then power off.
// Needed only when the connector is disconnected (EXT_DETECTION floating).
void powerOffWithDischarge()
{
    i2c_switch_forceTakeBus();


    // 1024 Hz to #INTA: 0x27 = 0x00 CLK output on INTA, 0x28 = 0x95 COF
    static const uint8_t clkOut[] = {0x00, 0x95};
    xdos::pcf85263a::writeRegs(0x27, clkOut, sizeof(clkOut), RTC_ADDR);

    wdt_reset();
    delay(1000); // Vaiting for capacitor discharge
    wdt_reset();
    delay(1000);
    wdt_reset();
    delay(1000);
    wdt_reset();

    // High-Z on #INTA: 0x27 = 0x03, 0x28 = 0x95 COF
    static const uint8_t highZ[] = {0x03, 0x95};
    xdos::pcf85263a::writeRegs(0x27, highZ, sizeof(highZ), RTC_ADDR);

    powerOff();
}

void powerOffByButton()
{
  uint8_t led1=digitalRead(LED1);
  uint8_t led2=digitalRead(LED2);
  uint8_t led3=digitalRead(LED3); 

  digitalWrite(LED1, HIGH);
  digitalWrite(LED2, HIGH);
  digitalWrite(LED3, HIGH);

  uint32_t startMs = millis();
  bool armed = false;       // set once the 3 s countdown completes
  while(!digitalRead(BTN_USER_A))
  {
      uint32_t nowMs = millis();
      if(nowMs%500==0)
        wdt_reset();
      if(nowMs-startMs>1000)
        digitalWrite(LED1, LOW);

      if(nowMs-startMs>2000)
        digitalWrite(LED2, LOW);
      if(nowMs-startMs>3000)
      {
        digitalWrite(LED3, LOW);
        armed = true;
      }
      if(nowMs-startMs>15000) // button stuck/blocked: abort, do not power off
      {
        Serial1.println("#PowerOff aborted: button held too long");
        digitalWrite(LED1, led1);
        digitalWrite(LED2, led2);
        digitalWrite(LED3, led3);
        return;
      }
  }

  // Button released. Power off only if the countdown completed - this requires a
  // deliberate press-and-release, so a stuck/blocked button never powers the device off.
  if(armed)
  {
    Serial1.println("#PowerOff by button");
    powerOff(); // returns only if shutdown was ignored (external power present)
  }

  // Reached if released before the countdown finished, or if powerOff() returned because
  // external power kept the device on. Restore LED state and resume normal operation.
  digitalWrite(LED1, led1);
  digitalWrite(LED2, led2);
  digitalWrite(LED3, led3);
}
