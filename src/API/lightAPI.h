#ifndef LIGHTAPI_H
#define LIGHTAPI_H

#include <Arduino.h>

void lightBegin();
String setLaser(String state);
String setUv(String state);
String ledSetColor(String c);
String ledSetColorRaw(String r, String g, String b);
String ledSetBright(String bright);
String ledSetAnim(String anim);
String ledAnimUpdate();


#endif