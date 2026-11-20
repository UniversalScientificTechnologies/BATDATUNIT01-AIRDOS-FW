#include "measurement.h"

#include <SPI.h>
#include <avr/wdt.h>

#include "bms_env.h"
#include "output.h"
#include "power.h"
#include "rtc.h"

uint16_t count = 0;
uint16_t histogram[CHANNELS];
uint16_t event_time[MAX_EVENTS];
uint8_t event_time2[MAX_EVENTS];
uint16_t event_channel[MAX_EVENTS];
uint16_t events_counter;
boolean clicks = false;

// Number of 5 s periods in the running integration block; changed by the
// Timer 1 ISR, hence volatile.
volatile uint8_t store = 0;
uint8_t batt = 0;
uint8_t env = 0;

// Timer 1 interrupt service routine (ISR)
ISR(TIMER1_COMPA_vect)
{
  store++;
  TCNT1 = 0; // Reset Counter
}

// Data out
static void DataOut()
{
  enableSD();

  readRTC();

  // make a string for assembling the data to log:
  String dataString = "";
  
  // Output of system time of stat the integration
  dataString += "$START,";
  dataString += String(count);
  dataString += ",";
  dataString += String(event_time[0]);

  // Evens out
  for(uint16_t n=1; n<events_counter; n++)
  {
     if (n>=MAX_EVENTS) break;
     uint32_t long_event_time;
     if (0 == event_time2[n])  
     {
       //long_event_time =  2 * _5S - event_time[n];
       long_event_time =  event_time[n];
     }
     else
     {
       //long_event_time =  _5S - event_time[n];
       long_event_time =  _5S + event_time[n];
     };
     
     dataString += "\r\n";
     dataString += "$E,";
     dataString += String(long_event_time);
     dataString += ",";
     dataString += String(event_channel[n]);
  }

  
  // End of integration
  dataString += "\r\n$STOP,";
  dataString += String(count);
  dataString += ",";
  dataString += String(rtc_current_time_s);
  dataString += ".";
  dataString += String(rtc_current_time_s100);
  dataString += ",";
  {
    uint16_t systime = TCNT3L; // read system time
    systime |= TCNT3H<<8;
    dataString += String(systime);
  };
  dataString += ",";
  dataString += String(events_counter-1);

  for(uint16_t n=0; n<CHANNELS; n++)
  {
    dataString += ",";
    dataString += String(histogram[n]);
  }


  #ifdef DEBUG
    Serial1.println(dataString);  // Debug output to debug terminal        
  #endif

  writeToSD(dataString);

  if(!SDinserted)
  {
    digitalWrite(LED2, HIGH);
    // Debug output if SD card is not inserted
    uint16_t i=0;
    uint16_t len = dataString.length();
    while(true)
    {
      for(uint8_t n=0; n<255; n++) if (!digitalRead(RTS)) break;
      {delayMicroseconds(50);Serial.print(dataString[i++]);}
      if (i>len) break;
      //delay(2);
    }
    Serial.println();             // print to HID
    Serial1.println(dataString);  // print to debug terminal
  }
  digitalWrite(LED3, LOW);
  digitalWrite(LED2, LOW);


  if (count > MAX_MEASUREMENTS)
  {
    count = 0;
    nextLogFile();
  }

  disableSD();

}

void measurementTimersInit()
{
  cli(); // disable interrupts during setup
  // Configure Timer 1 interrupt
  // F_clock = 8 MHz, prescaler = 1024, Fs = 7.8125 kHz (128 us / tick)
  TCCR1A = 0;
  //TCCR1B = 1<<WGM12 | 0<<CS12 | 1<<CS11 | 1<<CS10;
  TCCR1B = 1<<WGM12 | 1<<CS12 | 0<<CS11 | 1<<CS10;
  // OCR1A = ((F_clock / prescaler) / Fs) - 1
  OCR1A = _5S;      // Set sampling frequency Fs, period 5 s
  TCNT1 = 0;          // reset Timer 1 counter
  TIMSK1 = 1<<OCIE1A; // Enable Timer 1 interrupt

  // Configure Timer 3 interrupt
  // F_clock = 8 MHz, prescaler = 1024, Fs = 7.8125 kHz (128 us / tick)
  TCCR3A = 0;
  TCCR3B = 1<<CS32 | 0<<CS31 | 1<<CS30;
  TCNT3H = 0;          // reset Timer 1 counter
  TCNT3L = 0;          // reset Timer 1 counter
  
  sei(); // re-enable interrupts
}

inline void PostIntegration() __attribute__((always_inline));

inline void PostIntegration()
{
  store = 0;
  batt++;
  env++;

  digitalWrite(LED2, digitalRead(ACONNECT));
  if (digitalRead(ACONNECT))  // Analog part is disconnected?
  {
    powerOffWithDischarge();
  }

  digitalWrite(DRESET, HIGH);
  digitalWrite(DSET, LOW);

  wdt_enable(WDTO_8S);  // watchdog for preventing I2C hanging

  DataOut();  // Save data from integration time
  for(int n=0; n<CHANNELS; n++) // reset histogram
  {
    histogram[n]=0;
  };
  events_counter = 1; // Start events from 1 (because 0 is record of death time)

  if (env >= 5*6) // Environment out every 5 minutes
  {
    env = 0;
    EnvOut();
  };

  if (batt >= 30*6) // Battery status every 30 minutes
  {
    batt = 0;
    BattOut();
  };
  
  // dummy conversion (reset ADC)
  digitalWrite(DSET, HIGH);
  digitalWrite(DRESET, LOW); // L on CONV
  SPI.transfer16(0x0000);
  digitalWrite(DRESET, HIGH);

  wdt_disable();

  count++;            // Next integration
  TCNT1 = 0;          // reset Timer 1 counter
  uint16_t systime = TCNT3L; // read system time
  systime |= TCNT3H<<8;
  event_time[0] = systime;
}

void measurementRun()
{
  for(int n=0; n<CHANNELS; n++) // reset histogram
  {
    histogram[n]=0;
  };
  events_counter = 1; // reset event counter

  // dummy conversion
  digitalWrite(DSET, HIGH);
  digitalWrite(DRESET, LOW);
  SPI.transfer16(0x0000);
  digitalWrite(DRESET, HIGH);

  {
    TCNT1 = 0;          // reset Timer 1 counter
    uint16_t systime = TCNT3L; // read system time
    systime |= TCNT3H<<8;
    event_time[0] = systime;
  }
  
  store = 0;
  batt = 0;
  env = 0;
  // dosimeter integration
  while(true)
  {
    while((PINB & 1)==0) // Waiting for signal drop
    {
      if (store >= 2) // Data out every 10 s
      {
        if (!digitalRead(BTN_USER_A))
        {
          playClickChangeTone();
          clicks = !clicks;
          powerOffByButton();
        };

        PostIntegration();
      }
    };
    // Signal is going down, we can run ADC
    // delayMicroseconds(4); // This delay is done in cycle overhead
    digitalWrite(DRESET, LOW); // L on CONV
    uint16_t adcVal = SPI.transfer16(0x0000); // 0c8000 +/GND, 0x0000 +/-

    if (clicks)
    {
      //if (adcVal>=CHANNELS) PORTD ^= 0x80; // digitalWrite(BUZZER, !digitalRead(BUZZER)); // buzzer click
      if (adcVal>=CHANNELS) PORTD ^= 0x20; // LED2 blick
      //if (adcVal>=CHANNELS) PORTD ^= 0xA0; // LED2 blick & BUZZER click
    };
    
    if (adcVal<CHANNELS)  // Record single event if energy is above threshold
    {   
      histogram[adcVal]++;
    }
    else
    {
//adcVal = 65535;
      if (events_counter<MAX_EVENTS) 
      {
        uint16_t reltime = TCNT1; //uint16_t reltime = TCNT1L; reltime |= TCNT1H<<8;
//reltime = 40000;
        event_time[events_counter] = reltime;
        event_time2[events_counter] = store;
        event_channel[events_counter] = adcVal;
      }
      events_counter++;
    }
    digitalWrite(DRESET, HIGH);
  }
}
