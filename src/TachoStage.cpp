/**
 * TachoStage.cpp
 *
 * Counts the tacho pulses by interrupt, calculates the RPM and maps it to a
 * stage with hysteresis.
 */

#include "TachoStage.h"

#define MIN_PULSE_US 2000 // shorter HIGH pulses are ignored as noise (2 ms)

// Lower RPM threshold of each stage
static uint16_t stageThresholds[NUM_STAGES] = {
    0,    // stage 0: standstill
    200,  // stage 1
    250,  // stage 2
    350,  // stage 3
    550,  // stage 4
    750,  // stage 5
    950,  // stage 6
    1150, // stage 7
    1350, // stage 8
    1600  // stage 9
};

// Shared with the ISR
volatile uint32_t pulseCount = 0;
volatile uint32_t pulseStartTime = 0;
static uint8_t tachoPinNumber = 0;

// Triggered on both edges: counts a pulse only if it stayed HIGH long enough
void IRAM_ATTR onTachoPulse()
{
  uint32_t now = micros();
  if (digitalRead(tachoPinNumber) == HIGH)
  {
    pulseStartTime = now; // pulse starts
  }
  else if (pulseStartTime != 0)
  {
    if (now - pulseStartTime >= MIN_PULSE_US) // long enough?
      pulseCount = pulseCount + 1;
    pulseStartTime = 0;
  }
}

// Configures the tacho pin and attaches the interrupt
void initTacho(uint8_t tachoPin)
{
  tachoPinNumber = tachoPin;
  pinMode(tachoPin, INPUT_PULLDOWN);
  attachInterrupt(digitalPinToInterrupt(tachoPin), onTachoPulse, CHANGE);
}

// Calculates the RPM from the pulses counted in a window of at least 700 ms.
// One pulse corresponds to about 43 RPM (resolution).
uint16_t processTachoRpm()
{
  static uint32_t windowStart = 0;
  static uint16_t rpm = 0;

  uint32_t now = millis();
  uint32_t elapsedMs = now - windowStart;
  if (elapsedMs >= 700)
  {
    // read and reset the counter without the ISR interfering
    noInterrupts();
    uint32_t pulses = pulseCount;
    pulseCount = 0;
    interrupts();

    rpm = (uint16_t)((pulses * 60000UL / elapsedMs) / PULSES_PER_REV);
    windowStart = now;
  }
  return rpm;
}

// Internal helper: stage for an RPM value, without hysteresis
static uint8_t rawRpmToStage(uint16_t rpm)
{
  for (int8_t i = NUM_STAGES - 1; i >= 0; i--)
  {
    if (rpm >= stageThresholds[i])
    {
      return i;
    }
  }
  return 0;
}

// Stage calculation with hysteresis
uint8_t getStageFromRpm(uint16_t rpm)
{
  static uint8_t currentStage = 0;

  if (rpm == 0)
  {
    currentStage = 0;
    return 0;
  }

  uint8_t rawStage = rawRpmToStage(rpm);
  if (rawStage < 1)
    rawStage = 1;

  if (rawStage > currentStage)
  {
    if (rawStage == 1 || rpm >= stageThresholds[rawStage] + HYSTERESIS)
    {
      currentStage = rawStage;
    }
  }
  else if (rawStage < currentStage)
  {
    if (rpm < stageThresholds[currentStage] - HYSTERESIS)
    {
      currentStage = rawStage;
    }
  }

  return currentStage;
}