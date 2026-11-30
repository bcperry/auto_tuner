#pragma once

#include <stdint.h>

constexpr int LOW = 0, HIGH = 1, OUTPUT = 1, INPUT_PULLUP = 2;
constexpr int D2 = 2, D3 = 3, D4 = 4, D5 = 5, D6 = 6, D7 = 7;
constexpr int D8 = 8, D9 = 9, D10 = 10, A0 = 14;
constexpr int MSBFIRST = 1, ADC_11db = 3;

uint32_t micros();
uint32_t millis();
int digitalRead(int pin);
void digitalWrite(int pin, int value);
void pinMode(int pin, int mode);
void delay(unsigned long ms);
void delayMicroseconds(unsigned int us);
uint16_t analogRead(int pin);
void analogReadResolution(int bits);
void analogSetPinAttenuation(int pin, int attenuation);
void shiftOut(int data, int clock, int order, uint8_t value);

struct FakeSerial {
  void begin(unsigned long) {}
  int available() { return 0; }
  int read() { return -1; }
  void println(const char*) {}
  template <typename... Args>
  void printf(const char*, Args...) {}
};
extern FakeSerial Serial;
