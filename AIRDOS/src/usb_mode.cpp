#include "usb_mode.h"

#include <Wire.h>
#include <avr/wdt.h>

#include "bms_env.h"
#include "output.h"
#include "power.h"

// ---- I2C bus switch PCA9541 ----

#define PCA9541_ADDR  0x70      
#define REG_CONTROL   0x01
#define REG_ISTAT     0x02

#define CTL_MYBUS   (1<<0)
#define CTL_NMYBUS  (1<<1)
#define CTL_BUSON   (1<<2)
#define CTL_NBUSON  (1<<3)
#define CTL_BUSINIT (1<<4)

#define MYBUS_PAIR  (CTL_MYBUS | CTL_NMYBUS)   // 0x03
#define BUSON_PAIR  (CTL_BUSON | CTL_NBUSON)   // 0x0C

static inline bool isMine(uint8_t r)  
{ 
  return ((r & MYBUS_PAIR) == 0) || ((r & MYBUS_PAIR) == MYBUS_PAIR); // bity shodné = moje
}

static inline bool isBusOn(uint8_t r) 
{ 
  return ((r & BUSON_PAIR) != 0) && ((r & BUSON_PAIR) != BUSON_PAIR); // bity různé = ON
}   

static uint8_t pca_readCtrl() {
  Wire.beginTransmission(PCA9541_ADDR);
  Wire.write(REG_CONTROL);
  Wire.endTransmission(false);                 // repeated start
  Wire.requestFrom((uint8_t)PCA9541_ADDR, (uint8_t)1);
  return Wire.read();
}

static void pca_writeCtrl(uint8_t v) {
  Wire.beginTransmission(PCA9541_ADDR);
  Wire.write(REG_CONTROL);
  Wire.write(v);
  Wire.endTransmission();
}

bool i2c_switch_forceTakeBus() 
{
  for (uint8_t i = 0; i < 4; i++) {
    uint8_t r = pca_readCtrl();

    if (isMine(r) && isBusOn(r)) {
      pca_writeCtrl(r | CTL_BUSINIT);   // mám ji → pro jistotu pročisti downstream
      delay(2);                          // ať se 9 hodin + STOP stihne dokončit
      return true;
    }

    uint8_t keep = r & 0xC0;             // zachovej TESTON/NTESTON
    pca_writeCtrl(!isMine(r) ? (keep | MYBUS_PAIR)                 // nárokuj (odpojí druhého)
                             : (keep | MYBUS_PAIR | BUSON_PAIR));  // moje, ale OFF → připoj
    delay(1);
  }
  return false;
}

bool i2c_switch_isBusMine() 
{
  uint8_t r = pca_readCtrl();
  return isMine(r) && isBusOn(r);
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
          Wire.beginTransmission(SD_READER_ADDR); // card reader address
          Wire.write((uint8_t)0x00); // Start register
          Wire.write((uint8_t)0b00010011); // 0b0001 0 01 1
          Wire.endTransmission();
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
          Wire.beginTransmission(SD_READER_ADDR); // card reader address
          Wire.write((uint8_t)0x00); // Start register
          Wire.write((uint8_t)0b00010000); // 0b0001 0 00 0
          Wire.endTransmission();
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
