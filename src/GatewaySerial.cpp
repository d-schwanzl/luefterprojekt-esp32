/**
 * GatewaySerial.cpp
 *
 * Senderichtung ESP32 -> PC: schickt Messwerte und Zustände der
 * Lüftersteuerung als JSON-Zeilen über die serielle Schnittstelle an das
 * JavaScript-Gateway, z. B. {"type":"currentRpm","value":1200}.
 *
 * Die Gegenrichtung (Befehle vom Browser/Gateway an den ESP32) wird
 * nicht hier, sondern in <main.cpp/processIncomingSerial()> verarbeitet.
 *
 * Werte werden nur bei Änderung gesendet, damit die Leitung nicht mit
 * identischen Daten geflutet wird.
 */

 
#include "GatewaySerial.h"

static int lastSentBarLevel = -1;  
static int lastSentDigit = -1;
static int lastSentRpm = -1;

static bool lastSentLedOff = 1;
static bool lastSentLedOn = 1;
static bool lastSentLedFault = 1;

void initGatewaySerial(unsigned long baudrate)
{
  Serial.begin(baudrate);
}

void sendeBalkenWertBeiAenderung(int barLevel)
{

  if (barLevel != lastSentBarLevel)
  {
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
