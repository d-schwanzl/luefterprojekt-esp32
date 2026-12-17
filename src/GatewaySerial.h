/**
 * GatewaySerial.h
 *
 * Serial interface between the ESP32 and the JavaScript gateway on the PC.
 *
 * Transmit direction (ESP32 -> Web): send*() functions. Each value is sent
 * only when it changes, as a JSON line: {"type":"<name>","value":<number>}.
 *
 * Receive direction (Web -> ESP32): processIncomingSerial().
 */
#ifndef GATEWAY_SERIAL_H
#define GATEWAY_SERIAL_H

#include <Arduino.h>

// Initializes the serial connection to the gateway.
void initGatewaySerial(unsigned long baudrate);

// Sends the bar display level (0..4) when it changes.
void sendBarLevelOnChange(int barLevel);

// Sends the 7-segment digit (0..9) when it changes.
void sendDigitOnChange(int digit);

// Sends the current fan speed (RPM) when it changes.
void sendCurrentRpm(int currentRpm);

// Fan status LEDs (OFF, ON, FAULT): each sends its state when it changes.
void sendLedFanOff(bool ledFanOff);
void sendLedFanOn(bool ledFanOn);
void sendLedFanFault(bool ledFanFault);

// Processes incoming commands from the web interface (Web -> hardware).
// Expected format: {"type":"command","action":"ein|aus|hoch|runter"}
void processIncomingSerial();

#endif
