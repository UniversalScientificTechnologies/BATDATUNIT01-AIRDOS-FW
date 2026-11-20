// Power-off of the unit: ship mode, with the C21 discharge before it.
#pragma once

// Ship mode (charger BATFET off). On battery power the MCU loses power here
// and never returns; with external power the charger ignores it and the
// function returns after 5 s - the caller continues (afterIgnoredPowerOff()).
void powerOff();

// Discharge C21 (1024 Hz on the RTC INTA pin, 3 s), then powerOff().
// Needed when the analog board connector is disconnected.
void powerOffWithDischarge();
