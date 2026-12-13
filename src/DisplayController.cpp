/**
 * DisplayController.cpp
 *
*Drives the bar display (5 levels, 0 to 4) and the 7-segment display
*through two cascaded shift registers (74HC595).
*Three additional pins control the fan status LEDs (ON, OFF, FAULT).
 */


#include "DisplayController.h"
#include "PinMap.h"

// Variables for blinking the FAULT LED(1Hz)
unsigned long letzteBlinkZeit = 0;
bool signalZustand = false;

// Currently displayed values for the 7-segment display and the bar display
byte aktuellesSegment = 0; // Index 0..9 für 7-Segment
byte aktuellesLED = 0;     // Index 0..4 für Balkenanzeige

// Unit 2: Bar display (2nd register)
const byte barPatterns[10] = {
  0b11111111, // 0 LEDs aktiv        
  0b11111110, // 1 LED  aktiv
  0b11111100, // 2 LEDs aktiv
  0b11111000, // 3 LEDs aktiv   
  0b11110000, // 4 LEDs aktiv  
  0b11111111,
  0b11111111,
  0b11111111,
  0b11111111,
  0b11111111
  };

// Unit 1: 7-Segment display (1st register)
const byte digitPatterns[10] = {
  0b01000000, // 0: Zahl 0 aktiv
  0b01111001, // 1  Zahl 1 aktiv
  0b00100100, // 2  Zahl 2 aktiv
  0b00110000, // 3  Zahl 3 aktiv
  0b00011001, // 4  Zahl 4 aktiv
  0b00010010, // 5  Zahl 5 aktiv
  0b00000010, // 6  Zahl 6 aktiv
  0b01111000, // 7  Zahl 7 aktiv
  0b00000000, // 8  Zahl 8 aktiv
  0b00010000  // 9  Zahl 9 aktiv
};

void displayBegin()
{
  // Pins 7-Segment / Balken
  pinMode(DATA_PIN, OUTPUT);
  pinMode(LATCH_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);

  digitalWrite(DATA_PIN, LOW);
  digitalWrite(LATCH_PIN, LOW);
  digitalWrite(CLOCK_PIN, LOW);
  
  // Initialwert setzen (Display '0', Balken 'S0')
  sendeDaten(0, 0);

  // Pins Baustein 1
  pinMode(LED_ON_PIN, OUTPUT);
  pinMode(LED_OFF_PIN, OUTPUT);
  pinMode(LED_FAULT_PIN, OUTPUT);

  digitalWrite(LED_ON_PIN, LOW);
  digitalWrite(LED_OFF_PIN, LOW);
  digitalWrite(LED_FAULT_PIN, LOW);
}

// Eine kleine Funktion, damit die .ino den Zustand von außen ändern kann:
void setzeSignalZustand(bool zustand)
{
  signalZustand = zustand;
}

// Hier stehen die Funktionsdefinitionen der Datei display-controller.cpp.
void blinken(int8_t zustand)
{
  if (zustand == 2)
  {
    if (millis() - letzteBlinkZeit >= 500)
    {
      letzteBlinkZeit = millis();
      signalZustand = !signalZustand;
      digitalWrite(LED_FAULT_PIN, signalZustand);
    }
  }
}

// Hauptfunktion: Sendet beide Bytes synchron an die Kaskade
void sendeDaten(byte segmentIndex, byte ledIndex)
{
  aktuellesSegment = segmentIndex; // Index merken
  aktuellesLED = ledIndex;         // Index merken



  digitalWrite(LATCH_PIN, LOW);

  //1. shiftOut -> Daten werden ins zweite Register geschoben, nach zweitem shiftout.
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, digitPatterns[aktuellesSegment]);

  // 2. shiftOut -> Daten von Segment werden an Segment übergeben und die Daten von Balkenanzeige werden an Balkenregister übergeben
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, barPatterns[aktuellesLED]);

  //Aktiviert die Ausgabe für beide Register
  digitalWrite(LATCH_PIN, HIGH);
}

// Hilfsfunktion: Nur 7-Segment ändern
void sendeSegment(byte segmentIndex)
{
  sendeDaten(segmentIndex, aktuellesLED);
}

// Hilfsfunktion: Nur Balkenanzeige ändern
void sendeBalkenAnzeige(byte ledIndex)
{ 
  sendeDaten(aktuellesSegment, ledIndex);
}


