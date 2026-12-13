#include "TachoStage.h"

#define MIN_PULSE_US 2000 // // Puls muss mindestens 2 ms dauern

// Thresholds
static uint16_t stageThresholds[NUM_STAGES] = {
    0,    // Stufe 0: Stand
    200,  // Stufe 1
    250,  // Stufe 2
    350,  // Stufe 3
    550,  // Stufe 4
    750,  // Stufe 5
    950,  // Stufe 6
    1150, // Stufe 7
    1350, // Stufe 8
    1600  // Stufe 9
};

// ISR-Variablen
volatile uint32_t pulseCount = 0;
volatile uint32_t pulseStartTime = 0;
static uint8_t tachoPinNumber = 0;

// Interrupt Service Routine: reagiert auf beide Flanken
void IRAM_ATTR onTachoPulse()
{
  uint32_t now = micros();
  if (digitalRead(tachoPinNumber) == HIGH)
  {
    pulseStartTime = now; // Puls beginnt
  }
  else if (pulseStartTime != 0)
  {
    if (now - pulseStartTime >= MIN_PULSE_US) // Puls lang genug?
      pulseCount = pulseCount + 1;
    pulseStartTime = 0;
  }
}

// Initialisiere den Tacho-Pin
void initTacho(uint8_t tachoPin)
{
  tachoPinNumber = tachoPin;
  pinMode(tachoPin, INPUT_PULLDOWN);
  attachInterrupt(digitalPinToInterrupt(tachoPin), onTachoPulse, CHANGE);
}

// Berechnet die aktuelle RPM aus der Impulszahl in einem 700-ms-Fenster
uint16_t processTachoRpm()
{
  static uint32_t windowStart = 0;
  static uint16_t rpm = 0;

  uint32_t now = millis();
  uint32_t elapsedMs = now - windowStart;
  if (elapsedMs >= 700)
  {
    noInterrupts();
    uint32_t pulses = pulseCount;
    pulseCount = 0;
    interrupts();

    rpm = (uint16_t)((pulses * 60000UL / elapsedMs) / PULSES_PER_REV);
    windowStart = now;
    // Serial.printf("t=%lu elapsedMs=%lu impulse=%lu rpm=%u\n", now, elapsedMs, pulses, rpm);
  }
  return rpm;
}

// Interne Hilfsfunktion ohne Hysterese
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

// Stufenberechnung inklusive Hysterese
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