#include "measurement.h"

#include <SPI.h>
#include <avr/wdt.h>
#include <util/atomic.h>

#include "board.h"
#include "output.h"

static uint16_t count = 0;
static uint16_t histogram[CHANNELS];
static uint16_t event_time[MAX_EVENTS];
static uint8_t event_time2[MAX_EVENTS];
static uint16_t event_channel[MAX_EVENTS];
static uint16_t events_counter;
static boolean clicks = false;

// Number of 5 s periods in the running integration block; changed by the
// Timer 1 ISR, hence volatile.
static volatile uint8_t store = 0;
// System time: Timer 3 runs free and wraps every 65536 ticks (8.39 s), less
// than a block; the wraps are the upper 16 bits (32 bits: 6.4 days).
static volatile uint16_t timer3Wraps = 0;
static uint32_t blockStart;  // system time for $START

static uint8_t batt = 0;
static uint8_t env = 0;

// Timer 1 interrupt service routine (ISR)
ISR(TIMER1_COMPA_vect)
{
  store++;
  TCNT1 = 0; // Reset Counter
}

ISR(TIMER3_OVF_vect)
{
  timer3Wraps++;
}

// System time in ticks, continuous over the Timer 3 wraps.
static uint32_t systemTicks()
{
  uint16_t wraps, ticks;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
  {
    ticks = TCNT3;
    wraps = timer3Wraps;
    if (TIFR3 & (1 << TOV3))  // wrapped, its ISR has not run yet
    {
      ticks = TCNT3;
      wraps++;
    }
  }
  return ((uint32_t)wraps << 16) | ticks;
}

// $START, $E lines and $STOP of the finished block; the last line without
// its line end. systime is the system time for $STOP.
static void printBlock(Print &o, uint32_t systime)
{
  // Output of system time of stat the integration
  o.print(F("$START,"));
  o.print(count);
  o.print(',');
  o.println(blockStart);

  // Evens out
  for(uint16_t n=1; n<events_counter; n++)
  {
     if (n>=MAX_EVENTS) break;
     uint32_t long_event_time;
     if (0 == event_time2[n])  
     {
       long_event_time =  event_time[n];
     }
     else
     {
       long_event_time =  _5S + event_time[n];
     };
     
     o.print(F("$E,"));
     o.print(long_event_time);
     o.print(',');
     o.println(event_channel[n]);
  }

  // End of integration
  o.print(F("$STOP,"));
  o.print(count);
  o.print(',');
  o.print(rtcSeconds());
  o.print('.');
  o.print(rtcHundredths());
  o.print(',');
  o.print(systime);
  o.print(',');
  o.print(events_counter-1);

  for(uint16_t n=0; n<CHANNELS; n++)
  {
    o.print(',');
    o.print(histogram[n]);
  }
}

// Data out
// rp: the block is handed over to the RP2040 too (rpLinkBegin()).
static void DataOut(bool rp)
{
  enableSD();

  readRTC();

  // Read once: the block may be printed twice (no SD card).
  uint32_t systime = systemTicks();

  sdOpen();
  {
    // With the RP2040 the block goes to Serial1 only once, in its window.
    Out o(TO_SD | (rp ? 0 : TO_DEBUG));
    printBlock(o, systime);
    o.println();
  }
  sdClose();

  if (!sdCardPresent())
  {
    // No card: the block goes to the FT260 (HID, with the RTS handshake)
    // and to the debug terminal - unless the debug copy went there already.
    Out o(TO_HID | (TO_USB & ~TO_DEBUG));
    printBlock(o, systime);
    o.println();
  }

  if (rp && rpLinkReady())
  {
    Out o(TO_USB);  // Serial1: the RP2040
    printBlock(o, systime);
    o.println();
    rpLinkDone();
  }

  if (count > MAX_MEASUREMENTS)
  {
    count = 0;
    logNextFile();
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
  TCNT3 = 0;          // reset Timer 3 counter
  timer3Wraps = 0;
  TIFR3 = 1<<TOV3;
  TIMSK3 = 1<<TOIE3;  // the wraps are counted
  
  sei(); // re-enable interrupts
}

// Decision at the end of a block (measurement stopped): the button (a
// short press toggles the clicks, a long one powers off unless external
// power is present), then the analog board (and VBUS when it is out) - and
// nextMode(). Leaving for the USB service mode drops the block in which
// the analog board was pulled out.
static Mode blockEndDecision()
{
  Button button = Button::None;
  if (buttonPressed())
  {
    Inputs power = boardReadPins();
    boardReadBus(power, true);  // a long press with USB is refused at once
    button = waitButtonRelease(power.externalPower == Tristate::Yes, true);
    if (button == Button::Short)  // clicks only with a short press
    {
      playClickChangeTone();
      clicks = !clicks;
    }
  }
  Inputs in = boardReadPins();
  in.button = button;
  // VBUS only for a long press or with the analog board out: power-off,
  // refused power-off or the USB service mode
  if (!in.analogConnected || button == Button::Long) boardReadBus(in, true);
  Mode next = nextMode(Mode::Measure, in);
  if (button == Button::Long) reportPowerOffPress(next != Mode::PowerOff);
  return next;
}

// Rest of the end of a block: data out, $ENV / $BATT, next block.
static void finishBlock()
{
  store = 0;
  batt++;
  env++;

  digitalWrite(DRESET, HIGH);
  digitalWrite(DSET, LOW);

  wdt_enable(WDTO_8S);  // watchdog for preventing I2C hanging

  uint8_t chg = chargerTrackVbus();  // USB plugged in: charger set up again

  // AIRDOS05: the RP2040 powered now, it starts while the block is written;
  // the power stays on for $ENV too and goes off with rpLinkEnd().
  bool rp = rpLinkBegin();

  // The card powered once for the whole end of the block (block, $ENV,
  // $BATT, $ERROR): their own enableSD()/disableSD() only count.
  enableSD();
  sdMaintenance();  // a failed card: error tone, a new try every 5 min

  DataOut(rp);  // Save data from integration time
  for(int n=0; n<CHANNELS; n++) // reset histogram
  {
    histogram[n]=0;
  };
  events_counter = 1; // Start events from 1 (because 0 is record of death time)

  if (env >= 5*6) // Environment out every 5 minutes
  {
    env = 0;
    writeEnv(count);
  };

  // Battery status every 30 minutes; near the low limit (no USB, below
  // VBAT_WATCH_MV) in every block - the discharge curve on the card and the
  // power-off check
  bool battWritten = false;
  if (batt >= 30*6 || batteryWatchNeeded())
  {
    batt = 0;
    writeBatt(count);
    battWritten = true;
  };

  // Charger state changed: $CHG, on USB in/out with a $BATT (stage 20)
  if (chg & CHG_CHANGED) writeChg(count, (chg & CHG_USB) && !battWritten);

  if (rp) rpLinkEnd();

  disableSD();  // card really off, SPI back to the ADC

  // Red: an error - the card failed, is full or missing, or the analog
  // part is out.
  digitalWrite(LED_ERROR, !sdCardPresent() || !boardReadPins().analogConnected);
  
  // dummy conversion (reset ADC)
  digitalWrite(DSET, HIGH);
  digitalWrite(DRESET, LOW); // L on CONV
  SPI.transfer16(0x0000);
  digitalWrite(DRESET, HIGH);

  wdt_disable();

  count++;            // Next integration
  TCNT1 = 0;          // reset Timer 1 counter
  blockStart = systemTicks();
}

// The end of a block was left for another mode (power-off that did not
// happen): measurementRun() finishes it first when called again.
static bool blockEndPending = false;
static bool started = false;

// First block: empty histogram, a dummy conversion, timers from zero.
static void measurementBegin()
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

  TCNT1 = 0;          // reset Timer 1 counter
  blockStart = systemTicks();
  
  store = 0;
  batt = 0;
  env = 0;
}

Mode measurementRun()
{
  if (!started)
  {
    started = true;
    measurementBegin();
  }
  else if (blockEndPending)
  {
    blockEndPending = false;
    finishBlock();
  }

  // dosimeter integration
  while(true)
  {
    while((PINB & 1)==0) // Waiting for signal drop
    {
      if (store >= 2) // Data out every 10 s
      {
        Mode next = blockEndDecision();
        if (next != Mode::Measure)
        {
          blockEndPending = true;
          return next;
        }
        finishBlock();
      }
    };
    // Signal is going down, we can run ADC
    // delayMicroseconds(4); // This delay is done in cycle overhead
    digitalWrite(DRESET, LOW); // L on CONV
    uint16_t adcVal = SPI.transfer16(0x0000); // 0c8000 +/GND, 0x0000 +/-

    if (clicks)
    {
      if (adcVal>=CHANNELS) PORTD ^= 0x10; // green LED (LED_CARD, PD4) blinks with every event above threshold
    };
    
    if (adcVal<CHANNELS)  // Record single event if energy is above threshold
    {   
      histogram[adcVal]++;
    }
    else
    {
      if (events_counter<MAX_EVENTS) 
      {
        uint16_t reltime = TCNT1;
        event_time[events_counter] = reltime;
        event_time2[events_counter] = store;
        event_channel[events_counter] = adcVal;
      }
      events_counter++;
    }
    digitalWrite(DRESET, HIGH);
  }
}
