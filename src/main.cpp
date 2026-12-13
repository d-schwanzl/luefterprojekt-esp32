/*
Dieser Versionsstand ist funktionsfähig

 * main.cpp: Lüftersteuerung (ESP32)
 
 * Steuert einen PWM-geregelten Lüfter in vier Stufen. Bedienung über
 * physische Taster (Ein, Aus, Hoch, Runter) oder über das Webinterface.
 * Die Drehzahl wird über das Tachosignal gemessen; steht der Lüfter trotz
 * Ansteuerung still, wechselt die Steuerung in den Zustand STÖRUNG.
 */

 /*
 * Kommunikation mit dem Webinterface (JSON-Zeilen über USB-Serial):
 *   ESP32 -> Web : Messwerte/Zustände, siehe GatewaySerial.cpp
 *   Web -> ESP32 : {"type":"command","action":"ein|aus|hoch|runter"}
 *                  (verarbeitet in processIncomingSerial())
 *
 * Ablauf in loop(): Befehle lesen -> Taster auswerten -> PWM setzen ->
 * Drehzahl messen -> Zustand bestimmen -> Anzeigen und Gateway aktualisieren.
 */

#include <Arduino.h>
#include <ArduinoJson.h>
#include "GatewaySerial.h"
#include "PinMap.h"
#include "DisplayController.h"
#include "TachoStage.h"

int8_t displayState = 1; // Startzustand 1 (AUS)

uint16_t currentRpm = 0;
unsigned long lastDisplayUpdate = 0;
const unsigned long DISPLAY_INTERVAL = 100; // ms
bool faultSuppressed = false;          // Verhindert, dass die LED‑Störung Wird beim Boost angezeigt, Die Störung kann erst angegangen werden, wenn der Boost‑Zustand nicht mehr besteht

uint8_t measuredStage = 0; // Current fan stage (0..9), derived from the RPM, not the RPM itself

int8_t lastDisplayState = -1;

// //Modul 1-3

// Modul 3
uint8_t aktuelleZahl = 0; // Ausgabe Zahl auf Anzeige
// Modul 3
int stabileZahl = 0; // Das ist die stabile Zahl die übergeben wird
int lasttimeSegment = 0;
int lastSegment = 0;

// Variablen LEDs der Lüfterstatusanzeige im Webinterface
bool LedLuefterAn = false;
bool LedLuefterAus = true;
bool LedLuefterStoerung = false;

// Modul 1
// Tasterentprellung

const uint32_t DEBOUNCE_MS = 50;

// Variablendeklaration Tachomessung

// Getrennte Entprell-Zeitstempel pro Taster
volatile uint32_t lastLuefterOnTime = 0;
volatile uint32_t lastLuefterOffTime = 0;

// ISR und loop-PWM
int targetStage = -1;

unsigned long boostStartTime = 0;

bool boostAktiv = false;
volatile uint8_t currentDutyCycle = 0; // aktueller PWM-Wert zum Vergleichen, 0-255

// Die Softwarezustände
enum luefter_zustand_t
{
  LUEFTER_AUS = 0,
  LUEFTER_EIN = 1,
  LUEFTER_STOERUNG = 3,
  Tasternichtgedrueckt = 4
};
// Softwarezustände der Taster: hoch, runter
enum luefter_pwm_stage
{
  LUEFTER_STAGE_0 = 0,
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

// Lüfter einschalten
void IRAM_ATTR LuefterOnISR()
{
  uint32_t now = millis();
  if (now - lastLuefterOnTime < DEBOUNCE_MS)
  {
    lastLuefterOnTime = now; // Prell-Timer bei jedem Impuls neu starten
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

  bool upGedrueckt = (digitalRead(Taster_Hochschalten_PWM) == LOW);
  bool downGedrueckt = (digitalRead(Taster_Runterschalten_PWM) == LOW);

  if (upGedrueckt)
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

  if (downGedrueckt)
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


// Setup-Teil
void setup()
{

  Serial.begin(115200);
  initGatewaySerial(115200); // Startet die Serielle Kommunikation mit dem Gateway.

  pinMode(TACHO_PIN, INPUT_PULLDOWN);
  pinMode(Taster_AUS, INPUT);
  pinMode(Taster_EIN, INPUT);
  pinMode(Taster_Runterschalten_PWM, INPUT_PULLUP);
  pinMode(Taster_Hochschalten_PWM, INPUT_PULLUP);
  pinMode(OUTPUT_PWM_PIN, OUTPUT);

  // Pins 7-Segment / Balken
  pinMode(DATA_PIN, OUTPUT);
  pinMode(LATCH_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);

  digitalWrite(DATA_PIN, LOW);
  digitalWrite(LATCH_PIN, LOW);
  digitalWrite(CLOCK_PIN, LOW);

  // Initialwert setzen: Display: Balkenanzeige und 7‑Segment‑Anzeige.
  sendeDaten(0, 0);

  // Pins der Statusanzeige
  pinMode(LED_EIN, INPUT_PULLUP);
  pinMode(LED_AUS, INPUT_PULLUP);
  pinMode(LED_STOERUNG, OUTPUT);

  digitalWrite(LED_EIN, LOW);
  digitalWrite(LED_AUS, LOW);
  digitalWrite(LED_STOERUNG, LOW);

  attachInterrupt(
      digitalPinToInterrupt(Taster_AUS),
      LuefterOffISR,
      RISING);

  attachInterrupt(
      digitalPinToInterrupt(Taster_EIN),
      LuefterOnISR,
      RISING);

  // Tacho-Interrupt auslagern & starten
  initTacho(TACHO_PIN);

  // PWM
  ledcAttach(OUTPUT_PWM_PIN, 25000, 8);
  ledcWrite(OUTPUT_PWM_PIN, 0);


}

// Das ist die Funktion, die die Befehle der vier Tasten verarbeitet, die in den Mikrocontroller gelangen vom Webinterface
void processIncomingSerial()
{
  if (Serial.available() > 0)
  {
    String eingabe = Serial.readStringUntil('\n');
    eingabe.trim();
    if (eingabe.length() == 0)
      return;

    StaticJsonDocument<128> doc;
    DeserializationError error = deserializeJson(doc, eingabe);
    if (error)
      return; // ungültiges JSON ignorieren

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
// Rufe die serielle Eingabe auf: Sind Befehle vom Web-Interface eingetroffen?
processIncomingSerial();  

  tasterHochRunterVerarbeiten(); // Taster gedrückt, physisch hoch/runter
  if (fanState == LUEFTER_EIN)
  {
  // -------------------------------------
  // Stage up/down logic
  // -------------------------------------
  // LUEFTER_STAGE_0   : no up/down request pending
  // LUEFTER_STAGE_UP  : request to go up one fan stage
  // LUEFTER_STAGE_DOWN: request to go down one fan stage
  // stageRequest: pending up/down request. Set by
  //                     tasterHochRunterVerarbeiten() (buttons) or
  //                     processIncomingSerial() (web), and reset to
  //                     LUEFTER_STAGE_0 below once handled.
  // targetStage  : current stage 0..4 (-1 = fan off)



    // Hochschalten (Maximal bis Stufe 4)
    if (stageRequest == LUEFTER_STAGE_UP)
    {
      if (targetStage == -1)
      {
        targetStage = 0;
        boostAktiv = false;
      }
      if (targetStage < 4)
      { // Erlaubt das Hochzählen nur bis max. 4
        targetStage++;
        // Serial.print("[TASTER] HOCH -> Neue Soll-Stufe: ");
      }
      stageRequest = LUEFTER_STAGE_0;
    }

    // Runterschalten (Minimal bis Stufe 0)
    if (stageRequest == LUEFTER_STAGE_DOWN)
    {
      if (targetStage > 0)
      { // Erlaubt das Runterzählen nur bis min. 0
        targetStage--;
        // Serial.print("[TASTER] RUNTER -> Neue Soll-Stufe: ");
      }
      stageRequest = LUEFTER_STAGE_0;
    }

    // Abfrage der Button-Stufe
    switch (targetStage)
    {
    case 0:                           // Stufe Null Lüfter AUS
      ledcWrite(OUTPUT_PWM_PIN, 255); // Lüfter aus (invertiert)
      currentDutyCycle = 255;
      boostAktiv = false; // Scharfschalten für den nächsten Start in Stufe 1
      faultSuppressed = false;
      break;
      

case 1: // Erste Langsame Stufe mit 1300ms Anlaufboost
  if (!boostAktiv)
  {
    boostStartTime = millis();
    ledcWrite(OUTPUT_PWM_PIN, 0);
    currentDutyCycle = 0;
    boostAktiv = true;
    faultSuppressed = true;
  }
  else
  {
    unsigned long t = millis() - boostStartTime;
    if (t >= 1300)
    {
      ledcWrite(OUTPUT_PWM_PIN, 240); // Zielwert für Stufe 1 (invertiert)
      currentDutyCycle = 240;
    }
    if (t >= 2500)
    {
      faultSuppressed = false;   // Störungserkennung erst jetzt aktiv
    }
  }
  break;

    case 2:                           // Zweite Stufe
      ledcWrite(OUTPUT_PWM_PIN, 220); //(invertiert)
      currentDutyCycle = 220;
      boostAktiv = true; // Verriegelt lassen
      faultSuppressed = false;
      break;

    case 3:                           // Dritte Stufe
      ledcWrite(OUTPUT_PWM_PIN, 175); //(invertiert)
      currentDutyCycle = 175;
      boostAktiv = true; // Verriegelt lassen
      faultSuppressed = false;
      break;

    case 4:                         // Vierte Drehstufe (Vollgas)
      ledcWrite(OUTPUT_PWM_PIN, 0); //(invertiert)
      currentDutyCycle = 0;
      boostAktiv = true; // Verriegelt lassen
      faultSuppressed = false;
      break;
    }
  }

  if (fanState == LUEFTER_AUS)
  {

    ledcWrite(OUTPUT_PWM_PIN, 255); //(invertiert)
    currentDutyCycle = 255;
    targetStage = -1;
  }

  // 1. Tacho-Daten verarbeiten (berechnet RPM & fängt Stillstand ab)
  currentRpm = processTachoRpm();

  // 2. Anzeigelogik & Stufenberechnung
  if (millis() - lastDisplayUpdate >= DISPLAY_INTERVAL)
  {
    lastDisplayUpdate = millis();

    uint8_t currentStage = getStageFromRpm(currentRpm);

    static uint8_t lastLoggedStage = 255;
    if (currentStage != lastLoggedStage)
    {
      lastLoggedStage = currentStage;
    }

    aktuelleZahl = currentStage;
  }
  measuredStage = aktuelleZahl;


// Block 1: evaluate state: ON / OFF / FAULT

  if (measuredStage == 0 && targetStage > 0)
  {
    // Bei Booststufe
    if (!faultSuppressed)
    {
      fanState = LUEFTER_STOERUNG;
      displayState = 2; // FAULT

      ledcWrite(OUTPUT_PWM_PIN, 255);
      currentDutyCycle = 255;
      targetStage = -1;
    }
  }

  else if (currentDutyCycle < 255 && measuredStage >= 1)
  {
    displayState = 0; // EIN
  }
  else
  {
    if (fanState != LUEFTER_STOERUNG)
    {
      displayState = 1; // AUS
    }
  }

  // Zustandswechsel verarbeiten Baustein 1: LED an Ausstörung.
  if (displayState != lastDisplayState)
  {
    digitalWrite(LED_EIN, LOW);
    digitalWrite(LED_AUS, LOW);
    digitalWrite(LED_STOERUNG, LOW);
    setzeSignalZustand(false);

    // Serial.print("[STATUS-WECHSEL]: ZUSTAND ");

    switch (displayState)
    {
    case 0:
      
      latchPuls(LED_EIN);
      // Serial.println("0 -> [BETRIEB / EIN] | LED_EIN aktiv");
      LedLuefterAn = true;
      LedLuefterAus = false;
      LedLuefterStoerung = false;
      break;

    case 1:
       latchPuls(LED_AUS);
      // Serial.println("1 -> [AUS] | LED_AUS aktiv");
      LedLuefterAus = true;
      LedLuefterAn = false;
      LedLuefterStoerung = false;

      break;

    case 2:
      // Serial.println("2 -> [STÖRUNG] | LED_STÖRUNG blinkt mit 1 Hz");
      LedLuefterStoerung = true;
      LedLuefterAn = false;
      LedLuefterAus = false;
      break;
    }

    lastDisplayState = displayState;
  }

  /*An Quelldatei des C++‑Display‑Controllers zur Auswertung senden*/
  int balkenWert = (fanState  == LUEFTER_AUS || targetStage < 0) ? 0 : targetStage;
  // Zur Sicherheit auf den Bereich 0..4 begrenzen
  if (balkenWert > 4)
    balkenWert = 4;
  if (balkenWert < 0)
    balkenWert = 0;

  blinken(displayState);  // Sende den Zustand der drei LEDs an die Steuerung






  if (aktuelleZahl != lastSegment)
  {
    lastSegment = aktuelleZahl;
    lasttimeSegment = millis();
  }
  // Keinen falschen Segmentwert-Ausreißer  übergeben(Abfangen): Stufe muss mindestens 100 ms stabil sein.
  if (millis() - lasttimeSegment > 100)
  { 
  sendeBalkenAnzeige(balkenWert); // Sende die Pulsweitenmodulationsstufe: 0-4 an Pin
  sendeSegment(aktuelleZahl);     // Sende den Wert Drehzahlstufe, Geschwindigkeit des Lüfters an Pin
  stabileZahl = lastSegment;

  /*Werte an Gateway senden*/
  sendeWertLedLuefterAus(LedLuefterAus);
  sendeWertLedLuefterAn(LedLuefterAn);
  sendeWertLedLuefterStoerung(LedLuefterStoerung);
  sendeBalkenWertBeiAenderung(balkenWert);
  sendeSegmentWertbeiAenderung(stabileZahl); 
  // Sendet die aktuelle Lüfterdrehzahl zur Verarbeitung
static uint16_t angezeigteRpm = 0;
if (currentRpm == 0 || abs((int)currentRpm - (int)angezeigteRpm) > 45)
{
  angezeigteRpm = currentRpm;
}
sendeAktuelleRPM(angezeigteRpm);
  }


  delay(1);
}
