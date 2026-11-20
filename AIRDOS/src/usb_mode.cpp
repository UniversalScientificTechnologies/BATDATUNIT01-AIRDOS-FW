#include "usb_mode.h"

#include <avr/wdt.h>

#include <drivers/pca9541.h>
#include <drivers/xdos_i2c.h>

#include "bms_env.h"
#include "output.h"
#include "power.h"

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

//když je odpojena analogová část:
// - bud je připojené USB 
//      - tlačítem se mění se mody:
//           - card reader
//           - usb-hid
// - nebo usb připojené není a pak se zařízení za chvilku vypne.
// když jsme v modu usb-hid a obslužný program přebral správu I2C, tak nedovedeme číst napětí z CHARGERU
// pokud obslužný sw nepřepne,lze vypnout jen restartem
void usbServiceMode()
{
    blinkLeds(true,false,false,80,5);
    digitalWrite(LED1, HIGH);
    digitalWrite(LED2, LOW);
    digitalWrite(LED3, LOW);

    bool UsbModeSDreader = true;    // wanted SD reader mode
    bool UsbModeChanged = true;  // USB device need to be changed
    bool i2c_switch_to_usb = !i2c_switch_isBusMine();

    wdt_enable(WDTO_2S);  // watchdog for preventing I2C hanging
    
    if(!i2c_switch_to_usb)
      getChargerVBUSVoltage();

    wdt_reset();
    delay(1000); // Vaiting for stable voltage
    wdt_reset();
    delay(1000); // Vaiting for stable voltage
    wdt_reset();
    delay(1000); // Vaiting for stable voltage
    wdt_reset();

    uint8_t cable_disconected=0;
    while(true)
    {      
      bool usb_phy_connected = (digitalRead(ENUM_FTDI_USB) == LOW);
      i2c_switch_to_usb = !i2c_switch_isBusMine();
      digitalWrite(LED2, i2c_switch_to_usb); //red led when I2C is not mmine
      

      // USB mode LED indication:
      // USB-SD  -> slow blink on LED1
      // USB-I2C -> double blink on LED2+LED3
     /*uint32_t nowMs = millis();
      if (UsbModeSDreader)
      {
        bool ledOn = (nowMs%800ul) >= 400ul;        
        digitalWrite(LED1, ledOn ? HIGH : LOW);
        digitalWrite(LED2, LOW);
        digitalWrite(LED3, LOW);
      }
      else
      {
        uint16_t phase = (uint16_t)(nowMs % 800ul);
        bool ledOn = (phase < 100) || ((phase >= 200) && (phase < 300));
        digitalWrite(LED1, LOW);
        digitalWrite(LED2, ledOn ? HIGH : LOW);
        digitalWrite(LED3, ledOn ? HIGH : LOW);
      }*/

      wdt_reset();
      
      // Never evaluate local power-off while USB cable is physically connected
      // or while USB master owns I2C switch (USB-I2C mode).
      if (!usb_phy_connected && !i2c_switch_to_usb)
      {
        // Is VBUS (USB) present?
        uint8_t vbus = getChargerVBUSVoltage();
        Serial1.println(vbus);
        if (vbus < 17) // < 4.5 V
        {
          cable_disconected++;
          if(cable_disconected >10)
          {
            Serial1.println("#PowerOff by usb disconected");
            return; //No power on vbus - end.
          }
        }
        else
        {
          cable_disconected=0;
        }
      }
      
      wdt_reset();

      if (UsbModeChanged)
      {
        UsbModeChanged = false;
        playUSBModeChangeTone();          // Signal mode change to user
        
        if (UsbModeSDreader)
        {
          digitalWrite(LED3, HIGH);

          // USB-SD mode: keep external 3V3 I2C supply off.
        
          digitalWrite(EXT_I2C_EN, LOW);

          // SD card reader ON
          digitalWrite(SDmode, HIGH);   // SD card reader oscilator on
          
          // SD card reader on (charger stays as default enabled)
          i2cWriteReg(SD_READER_ADDR, 0x00, 0b00010011); // card reader, register 0: 0b0001 0 01 1
        }
        else
        {
          digitalWrite(LED3, LOW);

          // USB-I2C mode: enable external 3V3 I2C supply.
          //digitalWrite(POWER3V3, HIGH);    // Analog power 3.3 V 
          //digitalWrite(POWER5V, HIGH);     // Analog power 5 V
          //on on boot

          digitalWrite(EXT_I2C_EN, HIGH);

          // SD card reader off
          i2cWriteReg(SD_READER_ADDR, 0x00, 0b00010000); // card reader, register 0: 0b0001 0 00 0
          // SD card reader OFF
          digitalWrite(SDmode, LOW);   // SD card reader oscilator off
        }
        delay(1000);
      };

      if (!digitalRead(BTN_USER_A))
      {
        UsbModeSDreader = !UsbModeSDreader;
        UsbModeChanged = true;
        powerOffByButton();
      }
    }

}
