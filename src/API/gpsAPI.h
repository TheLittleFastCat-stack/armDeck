#ifndef GPSAPI_H
#define GPSAPI_H

#include <Arduino.h>

int initGPS();
String readGPS(String type);
String statsGPS(String type);
String updateGPS();
uint32_t gps_to_epoch();

String setTarget(String lat, String lon);
String getDirection();
String saveLocation(String name, String lat, String lon);

#endif