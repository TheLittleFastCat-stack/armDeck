#ifndef GPSAPI_H
#define GPSAPI_H

#include <Arduino.h>

int initGPS();
String readGPS(String type);
String statsGPS(String type);
String updateGPS();
uint32_t gps_to_epoch();

#endif