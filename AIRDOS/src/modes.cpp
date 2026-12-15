#include "modes.h"

Button classifyPress(uint32_t heldMs)
{
  if (heldMs > kButtonStuckMs) return Button::Stuck;
  if (heldMs > kButtonLongMs) return Button::Long;
  return Button::Short;
}

static Mode otherUsbMode(Mode m)
{
  return m == Mode::UsbSdReader ? Mode::UsbI2c : Mode::UsbSdReader;
}

Mode nextMode(Mode current, const Inputs &in, bool vbusGone)
{
  switch (current)
  {
    case Mode::Start:
      // Analog board disconnected, or the button held at start-up.
      if (!in.analogConnected || in.buttonDown) return Mode::UsbSdReader;
      return Mode::Measure;

    case Mode::Measure:
      // Long press: power-off - not with external power, where ship mode
      // would only disconnect the battery (no charging, the unit dies when
      // USB goes); not readable (Unknown): power-off as before.
      if (in.button == Button::Long && in.externalPower != Tristate::Yes) return Mode::PowerOff;
      // Analog board pulled out: with external power the unit cannot switch
      // off - the USB service mode (card reader) as after a start without
      // it; otherwise (no or unknown power) discharge and power-off.
      if (!in.analogConnected)
        return in.externalPower == Tristate::Yes ? Mode::UsbSdReader : Mode::DischargeOff;
      if (in.batteryLow) return Mode::PowerOff;
      return Mode::Measure;

    case Mode::UsbSdReader:
    case Mode::UsbI2c:
      // USB gone: into the measurement (a restart by the watchdog) when the
      // analog part is in, otherwise discharge and power-off.
      if (vbusGone) return in.analogConnected ? Mode::Halt : Mode::DischargeOff;
      if (in.button == Button::Long)  // refused with USB (or a host on it)
        return in.externalPower == Tristate::Yes || in.usbHost ? current : Mode::PowerOff;
      if (in.button == Button::Short) return otherUsbMode(current);
      return current;

    case Mode::DischargeOff:
      // The analog board put back in before the power went off: inserting it
      // starts only a unit that is already off - a restart instead.
      return in.analogConnected ? Mode::Halt : current;

    default:
      return current;
  }
}

bool usbVbusGone(uint8_t &count, const Inputs &in)
{
  // Never while a host is connected or the USB master owns the bus.
  if (in.usbHost || !in.busMine) return false;
  if (in.externalPower == Tristate::No)
  {
    if (count < 255) count++;
  }
  else
  {
    count = 0;
  }
  return count > 10;
}

Mode afterIgnoredPowerOff(Mode from, bool discharged)
{
  switch (from)
  {
    case Mode::UsbSdReader:
    case Mode::UsbI2c:
      return discharged ? Mode::Halt : otherUsbMode(from);
    default:
      return from;
  }
}
