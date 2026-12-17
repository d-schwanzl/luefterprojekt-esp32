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
unsigned long lastStageUpdate = 0;
const unsigned long STAGE_UPDATE_INTERVAL = 100; // ms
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
volatile uint32_t lastFanOnTime = 0;
volatile uint32_t lastFanOffTime = 0;

int targetStage = -1; // requested stage 0..4, -1 = off

unsigned long boostStartTime = 0;

bool boostActive = false;
volatile uint8_t currentDutyCycle = 0; // 0..255, inverted: 255 = off

enum FanStateType
{
  FAN_OFF = 0,
  FAN_ON = 1,
  FAN_FAULT = 3,
};
// Requests from the UP/DOWN buttons and the web interface
enum StageRequestType
{
  STAGE_REQUEST_NONE = 0, // no request pending
  STAGE_REQUEST_UP = 1,
  STAGE_REQUEST_DOWN = 2
};

volatile FanStateType fanState = FAN_OFF;
volatile StageRequestType stageRequest = STAGE_REQUEST_NONE;

// Interrupt handlers for the OFF and ON push buttons (debounced)
void IRAM_ATTR fanOffISR()
{
  uint32_t now = millis();
  if (now - lastFanOffTime < DEBOUNCE_MS)
    return;
  lastFanOffTime = now;
  fanState = FAN_OFF;
}

void IRAM_ATTR fanOnISR()
{
  uint32_t now = millis();
  if (now - lastFanOnTime < DEBOUNCE_MS)
  {
    lastFanOnTime = now; // restart the debounce timer on every edge
    return;
  }
  lastFanOnTime = now;
  if (fanState != FAN_FAULT)
  {
    fanState = FAN_ON;
  }
}

// Polls the up/down buttons: sets a one-shot request on the first press and
// re-arms only after the button has been released for 30 ms
void handleUpDownButtons()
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
      stageRequest = STAGE_REQUEST_UP;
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
      stageRequest = STAGE_REQUEST_DOWN;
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
void pulseLatch(uint8_t pin)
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
  writeDisplays(0, 0);

  pinMode(LED_ON_PIN, INPUT_PULLUP);
  pinMode(LED_OFF_PIN, INPUT_PULLUP);
  pinMode(LED_FAULT_PIN, OUTPUT);

  digitalWrite(LED_ON_PIN, LOW);
  digitalWrite(LED_OFF_PIN, LOW);
  digitalWrite(LED_FAULT_PIN, LOW);

  attachInterrupt(
      digitalPinToInterrupt(BUTTON_OFF_PIN),
      fanOffISR,
      RISING);

  attachInterrupt(
      digitalPinToInterrupt(BUTTON_ON_PIN),
      fanOnISR,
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
        if (fanState != FAN_FAULT)
        {
          fanState = FAN_ON;
        }
      }
      else if (action == "aus")
      {
        fanState = FAN_OFF;
      }
      else if (action == "hoch")
      {
        stageRequest = STAGE_REQUEST_UP;
      }
      else if (action == "runter")
      {
        stageRequest = STAGE_REQUEST_DOWN;
      }
    }
  }



}


void loop()
{
processIncomingSerial();  

  handleUpDownButtons();
  if (fanState == FAN_ON)
  {
    if (stageRequest == STAGE_REQUEST_UP)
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
      stageRequest = STAGE_REQUEST_NONE;
    }

    if (stageRequest == STAGE_REQUEST_DOWN)
    {
      if (targetStage > 0)
      {
        targetStage--;
       
      }
      stageRequest = STAGE_REQUEST_NONE;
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

  if (fanState == FAN_OFF)
  {

    ledcWrite(OUTPUT_PWM_PIN, 255);
    currentDutyCycle = 255;
    targetStage = -1;
  }

  // returns 0 if the fan stands still
  currentRpm = processTachoRpm();

  if (millis() - lastStageUpdate >= STAGE_UPDATE_INTERVAL)
  {
    lastStageUpdate = millis();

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
      fanState = FAN_FAULT;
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
    if (fanState != FAN_FAULT)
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
    setFaultLedState(false);



    switch (displayState)
    {
    case 0:
      
      pulseLatch(LED_ON_PIN);
     
      ledFanOn = true;
      ledFanOff = false;
      ledFanFault = false;
      break;

    case 1:
       pulseLatch(LED_OFF_PIN);
     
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

  int barLevel = (fanState  == FAN_OFF || targetStage < 0) ? 0 : targetStage;
  if (barLevel > 4)
    barLevel = 4;
  if (barLevel < 0)
    barLevel = 0;

  blinkFaultLed(displayState);  // Blink the fault LED while in FAULT state






  if (latestStage != candidateStage)
  {
    candidateStage = latestStage;
    stageChangeTime = millis();
  }
 // Update outputs only after the stage has been unchanged for more than 100 ms
 if (millis() - stageChangeTime > 100)
  { 
  showBarLevel(barLevel); // requested stage (0..4) on the bar display
  showDigit(latestStage);     // measured stage (0..9) on the 7-segment display
  stableStage = candidateStage;

  // Send values to the gateway
  sendLedFanOff(ledFanOff);
  sendLedFanOn(ledFanOn);
  sendLedFanFault(ledFanFault);
  sendBarLevelOnChange(barLevel);
  sendDigitOnChange(stableStage); 
  // Send the fan speed; small changes (up to 45 RPM) are ignored
static uint16_t displayedRpm = 0;
if (currentRpm == 0 || abs((int)currentRpm - (int)displayedRpm) > 45)
{
  displayedRpm = currentRpm;
}
sendCurrentRpm(displayedRpm);
  }


  delay(1);
}
