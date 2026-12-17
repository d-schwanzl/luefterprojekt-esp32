/**
 * DisplayController.cpp
 *
 * Drives the bar display (0 to 4) and the 7-segment display
 * through two cascaded shift registers (74HC595).
 * Three additional pins control the fan status LEDs (ON, OFF, FAULT).
 */


#include "DisplayController.h"
#include "PinMap.h"

// Variables for blinking the FAULT LED(1Hz)
unsigned long lastBlinkTime = 0;
bool faultLedOn = false;

// Currently displayed values for the 7-segment display and the bar display
byte currentDigit = 0; // index 0..9
byte currentBarLevel = 0;     // index 0..4

// Unit 1: 7-Segment display (1st register)
// A 0 bit lights the segment (active low)
const byte digitPatterns[10] = {
  0b01000000, // 0: digit 0
  0b01111001, // 1  digit 1
  0b00100100, // 2  digit 2
  0b00110000, // 3  digit 3
  0b00011001, // 4  digit 4
  0b00010010, // 5  digit 5
  0b00000010, // 6  digit 6
  0b01111000, // 7  digit 7
  0b00000000, // 8  digit 8
  0b00010000  // 9  digit 9
};


// Unit 2: Bar display (2nd register)
// A 0 bit lights the LED (active low)
const byte barPatterns[10] = {
  0b11111111, // 0 LEDs lit        
  0b11111110, // 1 LED lit
  0b11111100, // 2 LEDs lit
  0b11111000, // 3 LEDs lit   
  0b11110000, // 4 LEDs lit  
  0b11111111, // 5..9: unused, all LEDs off
  0b11111111,
  0b11111111,
  0b11111111,
  0b11111111
  };


void displayBegin()
{
  // Shift register pins
  pinMode(DATA_PIN, OUTPUT);
  pinMode(LATCH_PIN, OUTPUT);
  pinMode(CLOCK_PIN, OUTPUT);

  digitalWrite(DATA_PIN, LOW);
  digitalWrite(LATCH_PIN, LOW);
  digitalWrite(CLOCK_PIN, LOW);
  
  // Set the initial value (display '0', bar 0)
  sendeDaten(0, 0);

  // Status LED pins
  pinMode(LED_ON_PIN, OUTPUT);
  pinMode(LED_OFF_PIN, OUTPUT);
  pinMode(LED_FAULT_PIN, OUTPUT);

  digitalWrite(LED_ON_PIN, LOW);
  digitalWrite(LED_OFF_PIN, LOW);
  digitalWrite(LED_FAULT_PIN, LOW);
}

// Sets the blink state of the fault LED from outside (main.cpp calls it on every state change)
void setzeSignalZustand(bool ledOn)
{
  faultLedOn = ledOn;
}

// Blinks the fault LED at 1 Hz (toggles every 500 ms) while state == 2 (FAULT)
void blinken(int8_t state)
{
  if (state == 2)
  {
    if (millis() - lastBlinkTime >= 500)
    {
      lastBlinkTime = millis();
      faultLedOn = !faultLedOn;
      digitalWrite(LED_FAULT_PIN, faultLedOn);
    }
  }
}

// Main function: sends both bytes to the cascade in one transfer
void sendeDaten(byte segmentIndex, byte ledIndex)
{
  currentDigit = segmentIndex; // remember the index
  currentBarLevel = ledIndex; // remember the index



  digitalWrite(LATCH_PIN, LOW);

  // 1st shiftOut: digit byte. After the 2nd shiftOut it sits in the second register.
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, digitPatterns[currentDigit]);

  // 2nd shiftOut: bar byte. The digit byte moves on to the second register, the bar byte stays in the first.
  shiftOut(DATA_PIN, CLOCK_PIN, MSBFIRST, barPatterns[currentBarLevel]);

  // Latch: both registers show the new data at the same time
  digitalWrite(LATCH_PIN, HIGH);
}

// Helper: changes only the 7-segment display
void sendeSegment(byte segmentIndex)
{
  sendeDaten(segmentIndex, currentBarLevel);
}

// Helper: changes only the bar display
void sendeBalkenAnzeige(byte ledIndex)
{ 
  sendeDaten(currentDigit, ledIndex);
}


