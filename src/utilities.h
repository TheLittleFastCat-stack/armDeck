#ifndef SPLITSTRING_H
#define SPLITSTRING_H

#pragma once
#include <Arduino.h>
#include <vector>
std::vector<String> splitString(const String &input, char delimiter);
String writeFile(const char* fileName, const String& text);
void PCF8574begin();
void PCF8574write(int pin, int state);
void PCF8591begin();
int PCF8591read(int pin);
void PCF8591write(int val);
String startAudio(String frequency, String duration);
void updateAudio();
int PCF8574read(int pin);
String readPath(String selectedFile);

#endif