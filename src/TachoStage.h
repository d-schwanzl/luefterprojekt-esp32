/**
 * TachoStage.h
 *
 * Interface for measuring the fan speed and mapping it to a stage (0..9).
 */

#ifndef TACHO_STAGE_H
#define TACHO_STAGE_H
#include <Arduino.h>

// Configuration constants
#define NUM_STAGES 10
#define HYSTERESIS 35 // RPM
const int PULSES_PER_REV = 2; // tacho pulses per revolution

// Function declarations
// Tacho ISR, attached by initTacho()
void onTachoPulse();
// Configures the tacho pin and attaches the interrupt
void initTacho(uint8_t tachoPin);
// Returns the speed in RPM, updated every 700 ms; call it in every loop() pass
uint16_t processTachoRpm();
// Maps RPM to a stage (0 = standstill, 1..9), with hysteresis
uint8_t getStageFromRpm(uint16_t rpm);

#endif // TACHO_STAGE_H
