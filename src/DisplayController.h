/**
 * DisplayController.h
 *
 * Drives the bar display and the 7-segment display through cascaded shift
 * registers, and blinks the fault LED.
 */

#ifndef DISPLAY_CONTROLLER_H
#define DISPLAY_CONTROLLER_H

#include <Arduino.h>

// Configures the shift register and status LED pins and resets both
// displays to 0. Currently not called from main.cpp.
void displayBegin();

// Sends both displays to the shift register cascade in one transfer.
// segmentIndex: digit 0..9, ledIndex: number of lit bars 0..4
void sendeDaten(uint8_t segmentIndex, uint8_t ledIndex);

// Updates only the 7-segment display (digit 0..9); the bar display is unchanged.
void sendeSegment(uint8_t segmentIndex);

// Updates only the bar display (0..4 LEDs); the 7-segment display is unchanged.
void sendeBalkenAnzeige(uint8_t ledIndex);

// Blinks the fault LED at 1 Hz while state == 2 (FAULT).
// Must be called regularly from loop().
void blinken(int8_t zustand);

// Resets the blink state. main.cpp calls this on every state change so that
// blinking restarts cleanly from the beginning.
void setzeSignalZustand(bool zustand);

#endif

