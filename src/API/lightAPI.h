#ifndef LIGHTAPI_H
#define LIGHTAPI_H

#include <Arduino.h>

void lightBegin();
String setLaser(String state);
String setUv(String state);
String ledSetColor(String color);
String ledSetBright(String bright);
String ledSetAnim();
String ledAnimUpdate();

#endif