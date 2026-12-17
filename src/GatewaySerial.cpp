/**
 * GatewaySerial.cpp
 *
 * Transmit direction ESP32 -> PC: sends measured values and states of the
 * fan controller as JSON lines over the serial interface to the JavaScript
 * gateway, e.g. {"type":"currentRpm","value":1200}.
 *
 * The opposite direction (commands from the browser/gateway to the ESP32) is
 * not handled here but in main.cpp, see processIncomingSerial().
 *
 * Values are sent only when they change, so the line is not flooded with
 * identical data.
 */

 
#include "GatewaySerial.h"

// Last sent values, used to detect changes
static int lastSentBarLevel = -1;  
static int lastSentDigit = -1;
static int lastSentRpm = -1;

static bool lastSentLedOff = 1;
static bool lastSentLedOn = 1;
static bool lastSentLedFault = 1;

// Starts the serial connection to the gateway
void initGatewaySerial(unsigned long baudrate)
{
  Serial.begin(baudrate);
}

// Sends the bar display level (0..4): {"type":"balkenWert","value":<n>}
void sendeBalkenWertBeiAenderung(int barLevel)
{

  // send only when the value has changed
  if (barLevel != lastSentBarLevel)
  {
    // Serial is true only while the USB serial connection is open
    if (Serial)
    {
      Serial.println(barLevel);

      Serial.print("{\"type\":\"balkenWert\",\"value\":");
      Serial.print(barLevel);
      Serial.println("}");
      lastSentBarLevel = barLevel;
    }
  }
}

// Sends the 7-segment digit (0..9): {"type":"SegmentWert","value":<n>}
void sendeSegmentWertbeiAenderung(int digit)
{
  if (digit != lastSentDigit)
  {

    if (Serial)
    {
      Serial.println(digit);
      Serial.print("{\"type\":\"SegmentWert\",\"value\":");
      Serial.print(digit);
      Serial.println("}");
      lastSentDigit = digit;
    }
  }
}

// Sends the fan speed in RPM: {"type":"currentRpm","value":<n>}
void sendeAktuelleRPM(int currentRpm)
{

  if (lastSentRpm != currentRpm)
  {
    if (Serial)
    {

      Serial.println(currentRpm);
      Serial.print("{\"type\":\"currentRpm\",\"value\":");
      Serial.print(currentRpm);
      Serial.println("}");
      lastSentRpm = currentRpm;
    }
  }
}

// Sends the state of the OFF status LED: {"type":"LedLuefterAus","value":0|1}
void sendeWertLedLuefterAus(bool ledFanOff)
{

  if (lastSentLedOff != ledFanOff)
  {
    if (Serial)
    {

      Serial.println(ledFanOff);
      Serial.print("{\"type\":\"LedLuefterAus\",\"value\":");
      Serial.print(ledFanOff);
      Serial.println("}");
      lastSentLedOff = ledFanOff;
    }
  }
}

// Sends the state of the ON status LED: {"type":"LedLuefterAn","value":0|1}
void sendeWertLedLuefterAn(bool ledFanOn)
{

  if (lastSentLedOn != ledFanOn)
  {
    if (Serial)
    {

      Serial.println(ledFanOn);
      Serial.print("{\"type\":\"LedLuefterAn\",\"value\":");
      Serial.print(ledFanOn);
      Serial.println("}");
      lastSentLedOn = ledFanOn;
    }
  }
}

// Sends the state of the FAULT status LED: {"type":"LedLuefterStoerung","value":0|1}
void sendeWertLedLuefterStoerung(bool ledFanFault)
{

  if (lastSentLedFault != ledFanFault)
  {
    if (Serial)
    {

      Serial.println(ledFanFault);
      Serial.print("{\"type\":\"LedLuefterStoerung\",\"value\":");
      Serial.print(ledFanFault);
      Serial.println("}");
      lastSentLedFault = ledFanFault;
    }
  }
}
