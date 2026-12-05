
#ifndef RTCAPI_H
#define RTCAPI_H

#include <Arduino.h>

String beginRTC();
String getTime(String type);
String setTime(String year, String month, String day, String hour, String minute, String second);
String setTimeGps();

#endif