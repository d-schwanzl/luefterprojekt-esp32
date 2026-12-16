/*
 * main.cpp - fan controller (ESP32-H2)
 *
 * Controls a PWM-driven fan in four speed stages, operated by push buttons
 * (ON, OFF, UP, DOWN) or through the web interface. The speed is measured
 * from the tacho signal; if the fan stands still although it is being
 * driven, the controller enters the FAULT state.
 *
 * Communication with the web interface (JSON lines over USB serial):
 *   ESP32 -> Web : measured values and states, see GatewaySerial.cpp
 *   Web -> ESP32 : {"type":"command","action":"ein|aus|hoch|runter"}
 *                  (handled in processIncomingSerial())
 *
 * Sequence in loop(): read commands -> evaluate buttons -> set PWM ->
 * measure speed -> determine state -> update displays and gateway.
 */

#include <Arduino.h>
#include <ArduinoJson.h>
#include "GatewaySerial.h"
#include "PinMap.h"
#include "DisplayController.h"
#include "TachoStage.h"

int8_t displayState = 1; // 0 = ON, 1 = OFF, 2 = FAULT

uint16_t currentRpm = 0;
unsigned long lastDisplayUpdate = 0;
const unsigned long DISPLAY_INTERVAL = 100; // ms
bool faultSuppressed = false;               // true during the start boost: no fault detection

uint8_t measuredStage = 0; // Current fan stage (0..9), derived from the RPM, not the RPM itself

int8_t lastDisplayState = -1; // -1 forces an update on the first pass

uint8_t latestStage = 0; // latest stage (0..9) from the RPM
int stableStage = 0;     // stable stage, sent to the gateway
int stageChangeTime = 0;
int candidateStage = 0;

// Status flags for the web interface
bool ledFanOn = false;
bool ledFanOff = true;
bool ledFanFault = false;

const uint32_t DEBOUNCE_MS = 50;

// Separate debounce timestamp for each button
volatile uint32_t lastLuefterOnTime = 0;
volatile uint32_t lastLuefterOffTime = 0;

int targetStage = -1; // requested stage 0..4, -1 = off

unsigned long boostStartTime = 0;

bool boostActive = false;
volatile uint8_t currentDutyCycle = 0; // 0..255, inverted: 255 = off

enum luefter_zustand_t
{
  LUEFTER_AUS = 0,
  LUEFTER_EIN = 1,
  LUEFTER_STOERUNG = 3,
  Tasternichtgedrueckt = 4 // currently unused
};
// Requests from the UP/DOWN buttons and the web interface
enum luefter_pwm_stage
{
  LUEFTER_STAGE_0 = 0, // no request pending
  LUEFTER_STAGE_UP = 1,
  LUEFTER_STAGE_DOWN = 2
};

volatile luefter_zustand_t fanState = LUEFTER_AUS;
volatile luefter_pwm_stage stageRequest = LUEFTER_STAGE_0;

// Interrupt handlers for the OFF and ON push buttons (debounced)
void IRAM_ATTR LuefterOffISR()
{
  uint32_t now = millis();
  if (now - lastLuefterOffTime < DEBOUNCE_MS)
    return;
  lastLuefterOffTime = now;
  fanState = LUEFTER_AUS;
}

void IRAM_ATTR LuefterOnISR()
{
  uint32_t now = millis();
  if (now - lastLuefterOnTime < DEBOUNCE_MS)
  {
    lastLuefterOnTime = now; // restart the debounce timer on every edge
    return;
  }
  lastLuefterOnTime = now;
  if (fanState != LUEFTER_STOERUNG)
  {
    fanState = LUEFTER_EIN;
  }
}

// Polls the up/down buttons: sets a one-shot request on the first press and
// re-arms only after the button has been released for 30 ms
void tasterHochRunterVerarbeiten()
{
  static bool upArmed = true, downArmed = true;
  static uint32_t upReleaseTime = 0, downReleaseTime = 0;
  const uint32_t RELEASE_STABLE_MS = 30;

  bool upPressed = (digitalRead(BUTTON_UP_PIN) == LOW);
  bool downPressed = (digitalRead(BUTTON_DOWN_PIN) == LOW);

  if (upPressed)
  {
    upReleaseTime = 0;
    if (upArmed)
    {
      stageRequest = LUEFTER_STAGE_UP;
      upArmed = false;
    }
  }
  else
  {
    if (upReleaseTime == 0)
      upReleaseTime = millis();
    else if (millis() - upReleaseTime >= RELEASE_STABLE_MS)
      upArmed = true;
  }

  if (downPressed)
  {
    downReleaseTime = 0;
    if (downArmed)
    {
      stageRequest = LUEFTER_STAGE_DOWN;
      downArmed = false;
    }
  }
  else
  {
    if (downReleaseTime == 0)
      downReleaseTime = millis();
    else if (millis() - downReleaseTime >= RELEASE_STABLE_MS)
      downArmed = true;
  }
}

// Short pulse: drive the pin LOW for 10 ms, then release it (pull-up takes over); used for the status LEDs
void latchPuls(uint8_t pin)
{
  digitalWrite(pin, LOW);
  pinMode(pin, OUTPUT);
  delay(10);
  pinMode(pin, INPUT_PULLUP);
}


void setup()
{

  Serial.begin(115200);
  initGatewaySerial(115200);

  pinMode(TACHO_PIN, INPUT_PULLDOWN);
  pinMode(BUTTON_OFF_PIN, INPUT);
  pinMode(BUTTON_ON_PIN, INPUT);
  pinMode(BUTTON_DOWN_PIN, INPUT_PULLUP);
  pinMode(BUTTON_UP_PIN, INPUT_PULLUP);
  pinMode(OUTPUT_PWM_PIN, OUTPUT);

  pinMode(DATA_PIN, OUTPUT);
  pinMode(LATCH_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);

  digitalWrite(DATA_PIN, LOW);
  digitalWrite(LATCH_PIN, LOW);
  digitalWrite(CLOCK_PIN, LOW);

  // Show 0 on both displays
  sendeDaten(0, 0);

  pinMode(LED_ON_PIN, INPUT_PULLUP);
  pinMode(LED_OFF_PIN, INPUT_PULLUP);
  pinMode(LED_FAULT_PIN, OUTPUT);

  digitalWrite(LED_ON_PIN, LOW);
  digitalWrite(LED_OFF_PIN, LOW);
  digitalWrite(LED_FAULT_PIN, LOW);

  attachInterrupt(
      digitalPinToInterrupt(BUTTON_OFF_PIN),
      LuefterOffISR,
      RISING);

  attachInterrupt(
      digitalPinToInterrupt(BUTTON_ON_PIN),
      LuefterOnISR,
      RISING);

  initTacho(TACHO_PIN);

  ledcAttach(OUTPUT_PWM_PIN, 25000, 8);
  ledcWrite(OUTPUT_PWM_PIN, 0);


}

// Handles the commands (on, off, up, down) sent by the web interface
void processIncomingSerial()
{
  if (Serial.available() > 0)
  {
    String input = Serial.readStringUntil('\n');
    input.trim();
    if (input.length() == 0)
      return;

    StaticJsonDocument<128> doc;
    DeserializationError error = deserializeJson(doc, input);
    if (error)
      return; // ignore invalid JSON

    if (doc["type"] == "command")
    {
      String action = doc["action"];

      if (action == "ein")
      {
        if (fanState != LUEFTER_STOERUNG)
        {
          fanState = LUEFTER_EIN;
        }
      }
      else if (action == "aus")
      {
        fanState = LUEFTER_AUS;
      }
      else if (action == "hoch")
      {
        stageRequest = LUEFTER_STAGE_UP;
      }
      else if (action == "runter")
      {
        stageRequest = LUEFTER_STAGE_DOWN;
      }
    }
  }



}


void loop()
{
processIncomingSerial();  

  tasterHochRunterVerarbeiten();
  if (fanState == LUEFTER_EIN)
  {
    if (stageRequest == LUEFTER_STAGE_UP)
    {
      if (targetStage == -1)
      {
        targetStage = 0;
        boostActive = false;
      }
      if (targetStage < 4)
      {
        targetStage++;
       
      }
      stageRequest = LUEFTER_STAGE_0;
    }

    if (stageRequest == LUEFTER_STAGE_DOWN)
    {
      if (targetStage > 0)
      {
        targetStage--;
       
      }
      stageRequest = LUEFTER_STAGE_0;
    }

    // PWM is inverted: 255 = fan off, 0 = full speed
    switch (targetStage)
    {
    case 0:
      ledcWrite(OUTPUT_PWM_PIN, 255);
      currentDutyCycle = 255;
      boostActive = false; // re-arm the boost for the next start in stage 1
      faultSuppressed = false;
      break;
      

case 1: // Stage 1: lowest speed, starts with a 1300 ms boost
  if (!boostActive)
  {
    boostStartTime = millis();
    ledcWrite(OUTPUT_PWM_PIN, 0);
    currentDutyCycle = 0;
    boostActive = true;
    faultSuppressed = true;
  }
  else
  {
    unsigned long t = millis() - boostStartTime;
    if (t >= 1300)
    {
      ledcWrite(OUTPUT_PWM_PIN, 240); // target value for stage 1
      currentDutyCycle = 240;
    }
    if (t >= 2500)
    {
      faultSuppressed = false;   // fault detection is active from here on
    }
  }
  break;

    case 2:
      ledcWrite(OUTPUT_PWM_PIN, 220);
      currentDutyCycle = 220;
      boostActive = true; // no boost needed above stage 1
      faultSuppressed = false;
      break;

    case 3:
      ledcWrite(OUTPUT_PWM_PIN, 175);
      currentDutyCycle = 175;
      boostActive = true;
      faultSuppressed = false;
      break;

    case 4:
      ledcWrite(OUTPUT_PWM_PIN, 0);
      currentDutyCycle = 0;
      boostActive = true;
      faultSuppressed = false;
      break;
    }
  }

  if (fanState == LUEFTER_AUS)
  {

    ledcWrite(OUTPUT_PWM_PIN, 255);
    currentDutyCycle = 255;
    targetStage = -1;
  }

  // returns 0 if the fan stands still
  currentRpm = processTachoRpm();

  if (millis() - lastDisplayUpdate >= DISPLAY_INTERVAL)
  {
    lastDisplayUpdate = millis();

    uint8_t currentStage = getStageFromRpm(currentRpm);

    static uint8_t lastLoggedStage = 255;
    if (currentStage != lastLoggedStage)
    {
      lastLoggedStage = currentStage;
    }

    latestStage = currentStage;
  }
  measuredStage = latestStage;


// Evaluate state: ON / OFF / FAULT

  if (measuredStage == 0 && targetStage > 0)
  {
    // Ignore standstill during the start boost
    if (!faultSuppressed)
    {
      fanState = LUEFTER_STOERUNG;
      displayState = 2;

      ledcWrite(OUTPUT_PWM_PIN, 255);
      currentDutyCycle = 255;
      targetStage = -1;
    }
  }

  else if (currentDutyCycle < 255 && measuredStage >= 1)
  {
    displayState = 0;
  }
  else
  {
    if (fanState != LUEFTER_STOERUNG)
    {
      displayState = 1;
    }
  }

  // On state change: update the status LEDs and web interface flags
  if (displayState != lastDisplayState)
  {
    digitalWrite(LED_ON_PIN, LOW);
    digitalWrite(LED_OFF_PIN, LOW);
    digitalWrite(LED_FAULT_PIN, LOW);
    setzeSignalZustand(false);



    switch (displayState)
    {
    case 0:
      
      latchPuls(LED_ON_PIN);
     
      ledFanOn = true;
      ledFanOff = false;
      ledFanFault = false;
      break;

    case 1:
       latchPuls(LED_OFF_PIN);
     
      ledFanOff = true;
      ledFanOn = false;
      ledFanFault = false;

      break;

    case 2:

    ledFanFault = true;
      ledFanOn = false;
      ledFanOff = false;
      break;
    }

    lastDisplayState = displayState;
  }

  int barLevel = (fanState  == LUEFTER_AUS || targetStage < 0) ? 0 : targetStage;
  if (barLevel > 4)
    barLevel = 4;
  if (barLevel < 0)
    barLevel = 0;

  blinken(displayState);  // Blink the fault LED while in FAULT state






  if (latestStage != candidateStage)
  {
    candidateStage = latestStage;
    stageChangeTime = millis();
  }
 // Update outputs only after the stage has been unchanged for more than 100 ms
 if (millis() - stageChangeTime > 100)
  { 
  sendeBalkenAnzeige(barLevel); // requested stage (0..4) on the bar display
  sendeSegment(latestStage);     // measured stage (0..9) on the 7-segment display
  stableStage = candidateStage;

  // Send values to the gateway
  sendeWertLedLuefterAus(ledFanOff);
  sendeWertLedLuefterAn(ledFanOn);
  sendeWertLedLuefterStoerung(ledFanFault);
  sendeBalkenWertBeiAenderung(barLevel);
  sendeSegmentWertbeiAenderung(stableStage); 
  // Send the fan speed; small changes (up to 45 RPM) are ignored
static uint16_t displayedRpm = 0;
if (currentRpm == 0 || abs((int)currentRpm - (int)displayedRpm) > 45)
{
  displayedRpm = currentRpm;
}
sendeAktuelleRPM(displayedRpm);
  }


  delay(1);
}
