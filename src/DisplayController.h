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
// digit: number 0..9, barLevel: number of lit bars 0..4
void writeDisplays(uint8_t digit, uint8_t barLevel);

// Updates only the 7-segment display (digit 0..9); the bar display is unchanged.
void showDigit(uint8_t digit);

// Updates only the bar display (0..4 LEDs); the 7-segment display is unchanged.
void showBarLevel(uint8_t barLevel);

// Blinks the fault LED at 1 Hz while state == 2 (FAULT).
// Must be called regularly from loop().
void blinkFaultLed(int8_t state);

// Resets the blink state. main.cpp calls this on every state change so that
// blinking restarts cleanly from the beginning.
void setFaultLedState(bool ledOn);

#endif

