// Rules between the modes (src/modes.cpp), 1:1 with the firmware before
// the state machine (see ARCHITEKTURA.md, "Přechody").

#include <unity.h>

#include "modes.h"

void setUp() {}
void tearDown() {}

static Inputs idle()
{
  Inputs in = {};
  in.analogConnected = true;
  in.usbHost = false;
  in.buttonDown = false;
  in.button = Button::None;
  in.busMine = true;
  in.externalPower = Tristate::Yes;
  in.batteryLow = false;
  return in;
}

void test_classify_press()
{
  TEST_ASSERT_EQUAL(Button::Short, classifyPress(0));
  TEST_ASSERT_EQUAL(Button::Short, classifyPress(3000));
  TEST_ASSERT_EQUAL(Button::Long, classifyPress(3001));
  TEST_ASSERT_EQUAL(Button::Long, classifyPress(15000));
  TEST_ASSERT_EQUAL(Button::Stuck, classifyPress(15001));
}

void test_start()
{
  Inputs in = idle();
  TEST_ASSERT_EQUAL(Mode::Measure, nextMode(Mode::Start, in));
  in.analogConnected = false;
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, nextMode(Mode::Start, in));
  in = idle();
  in.buttonDown = true;
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, nextMode(Mode::Start, in));
}

void test_measure()
{
  Inputs in = idle();
  TEST_ASSERT_EQUAL(Mode::Measure, nextMode(Mode::Measure, in));
  in.button = Button::Short;
  TEST_ASSERT_EQUAL(Mode::Measure, nextMode(Mode::Measure, in));
  in.button = Button::Stuck;
  TEST_ASSERT_EQUAL(Mode::Measure, nextMode(Mode::Measure, in));
  in.button = Button::Long;  // external power (idle): refused
  TEST_ASSERT_EQUAL(Mode::Measure, nextMode(Mode::Measure, in));
  in.externalPower = Tristate::No;
  TEST_ASSERT_EQUAL(Mode::PowerOff, nextMode(Mode::Measure, in));
  in.externalPower = Tristate::Unknown;  // not readable: power-off as before
  TEST_ASSERT_EQUAL(Mode::PowerOff, nextMode(Mode::Measure, in));

  // analog board pulled out: power-off without external power ...
  in = idle();
  in.analogConnected = false;
  in.externalPower = Tristate::No;
  TEST_ASSERT_EQUAL(Mode::DischargeOff, nextMode(Mode::Measure, in));
  in.externalPower = Tristate::Unknown;  // not readable: as before
  TEST_ASSERT_EQUAL(Mode::DischargeOff, nextMode(Mode::Measure, in));
  // ... with it the USB service mode (card reader)
  in.externalPower = Tristate::Yes;
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, nextMode(Mode::Measure, in));
  in.button = Button::Long;  // refused with USB: the analog board decides
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, nextMode(Mode::Measure, in));
  in.externalPower = Tristate::No;  // without USB the button first
  TEST_ASSERT_EQUAL(Mode::PowerOff, nextMode(Mode::Measure, in));

  // Low battery: power-off; the button and the analog board first
  in = idle();
  in.batteryLow = true;
  in.externalPower = Tristate::No;
  TEST_ASSERT_EQUAL(Mode::PowerOff, nextMode(Mode::Measure, in));
  in.analogConnected = false;
  TEST_ASSERT_EQUAL(Mode::DischargeOff, nextMode(Mode::Measure, in));
  // ... and only in the measurement
  in = idle();
  in.batteryLow = true;
  TEST_ASSERT_EQUAL(Mode::Measure, nextMode(Mode::Start, in));
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, nextMode(Mode::UsbSdReader, in));

  // USB and VBUS do not matter in the measurement
  in = idle();
  in.usbHost = true;
  in.externalPower = Tristate::No;
  TEST_ASSERT_EQUAL(Mode::Measure, nextMode(Mode::Measure, in));
}

void test_usb_button()
{
  Inputs in = idle();
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, nextMode(Mode::UsbSdReader, in));
  in.button = Button::Short;
  TEST_ASSERT_EQUAL(Mode::UsbI2c, nextMode(Mode::UsbSdReader, in));
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, nextMode(Mode::UsbI2c, in));
  in.button = Button::Stuck;  // no action
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, nextMode(Mode::UsbSdReader, in));
  in.button = Button::Long;  // external power (idle): refused, no toggle
  TEST_ASSERT_EQUAL(Mode::UsbI2c, nextMode(Mode::UsbI2c, in));
  in.externalPower = Tristate::No;
  TEST_ASSERT_EQUAL(Mode::PowerOff, nextMode(Mode::UsbI2c, in));
  in.externalPower = Tristate::Unknown;
  in.usbHost = true;  // a host: USB is there
  TEST_ASSERT_EQUAL(Mode::UsbI2c, nextMode(Mode::UsbI2c, in));
  in.usbHost = false;  // bus at the FT260, VBUS not readable: as before
  TEST_ASSERT_EQUAL(Mode::PowerOff, nextMode(Mode::UsbI2c, in));
  in.externalPower = Tristate::Yes;
  // USB gone: with the analog part in a restart into the measurement
  TEST_ASSERT_EQUAL(Mode::Halt, nextMode(Mode::UsbI2c, in, true));
  in.analogConnected = false;
  TEST_ASSERT_EQUAL(Mode::DischargeOff, nextMode(Mode::UsbI2c, in, true));
  in.analogConnected = true;
}

void test_usb_vbus_counter()
{
  Inputs in = idle();
  uint8_t count = 0;
  in.externalPower = Tristate::No;
  for (uint8_t i = 0; i < 10; i++) TEST_ASSERT_FALSE(usbVbusGone(count, in));
  TEST_ASSERT_TRUE(usbVbusGone(count, in));  // the 11th pass

  // VBUS back: from zero again
  count = 0;
  for (uint8_t i = 0; i < 5; i++) usbVbusGone(count, in);
  in.externalPower = Tristate::Yes;
  TEST_ASSERT_FALSE(usbVbusGone(count, in));
  TEST_ASSERT_EQUAL_UINT8(0, count);

  // With a host or the bus at the FT260 the count is left as it is
  in.externalPower = Tristate::No;
  count = 7;
  in.usbHost = true;
  TEST_ASSERT_FALSE(usbVbusGone(count, in));
  TEST_ASSERT_EQUAL_UINT8(7, count);
  in.usbHost = false;
  in.busMine = false;
  in.externalPower = Tristate::Unknown;
  TEST_ASSERT_FALSE(usbVbusGone(count, in));
  TEST_ASSERT_EQUAL_UINT8(7, count);
}

void test_discharge_off()
{
  Inputs in = idle();
  in.externalPower = Tristate::No;
  in.analogConnected = false;
  TEST_ASSERT_EQUAL(Mode::DischargeOff, nextMode(Mode::DischargeOff, in));
  in.analogConnected = true;  // put back in: restart to the measurement
  TEST_ASSERT_EQUAL(Mode::Halt, nextMode(Mode::DischargeOff, in));
  TEST_ASSERT_EQUAL(Mode::PowerOff, nextMode(Mode::PowerOff, in));  // the button: no change
}

void test_after_ignored_power_off()
{
  TEST_ASSERT_EQUAL(Mode::Measure, afterIgnoredPowerOff(Mode::Measure, false));
  TEST_ASSERT_EQUAL(Mode::Measure, afterIgnoredPowerOff(Mode::Measure, true));
  TEST_ASSERT_EQUAL(Mode::UsbI2c, afterIgnoredPowerOff(Mode::UsbSdReader, false));
  TEST_ASSERT_EQUAL(Mode::UsbSdReader, afterIgnoredPowerOff(Mode::UsbI2c, false));
  TEST_ASSERT_EQUAL(Mode::Halt, afterIgnoredPowerOff(Mode::UsbSdReader, true));
}

int main()
{
  UNITY_BEGIN();
  RUN_TEST(test_classify_press);
  RUN_TEST(test_start);
  RUN_TEST(test_measure);
  RUN_TEST(test_usb_button);
  RUN_TEST(test_usb_vbus_counter);
  RUN_TEST(test_discharge_off);
  RUN_TEST(test_after_ignored_power_off);
  return UNITY_END();
}
