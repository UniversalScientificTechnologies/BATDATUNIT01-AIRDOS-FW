// Measurement: peak detector and ADC, integration blocks of 10 s,
// $START/$E/$STOP output, $ENV and $BATT scheduling.
#pragma once

#include "config.h"
#include "modes.h"

// Number of the integration block ($START, $STOP, $ENV, $BATT).
uint16_t blockCount();

void measurementTimersInit();
// Runs the measurement; decides at the end of every block (nextMode()) and
// returns the next mode when the measurement is to be left. Called again
// (a power-off that did not happen) it finishes that end of block and
// continues with the same block count.
Mode measurementRun();
