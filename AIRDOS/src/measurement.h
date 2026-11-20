// Measurement: peak detector and ADC, integration blocks of 10 s,
// $START/$E/$STOP output, $ENV and $BATT scheduling.
#pragma once

#include "config.h"

extern uint16_t count;    // number of the integration block

void measurementTimersInit();
void measurementRun();    // never returns
