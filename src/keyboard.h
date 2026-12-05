#ifndef KEYBOARD_H
#define KEYBOARD_H

#include <Arduino.h>

String readKeyboard();
int updateKeyboard();
int getEncoder();
void beginEncoder();
int getEncoderSw();

#endif