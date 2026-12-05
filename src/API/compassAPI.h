#ifndef COMPASSAPI_H
#define COMPASSAPI_H

#include <Arduino.h>

// Tilt-compensated compass: QMC5883P (0x2C) + MPU-6050 (0x68), raw I2C access.
// Call Wire.begin(SDA, SCL) before beginCompass().

void   beginCompass();            // init both sensors, loads saved calibration if present
int    updateCompass();           // returns 1 if the heading changed, 0 otherwise
String getHeading();              // heading in degrees (0 = north, clockwise)

// --- Calibration (all blocking; rotate the board through ALL orientations) ---
String calibrateCompass(uint32_t ms = 15000);  // hard-iron offsets (min/max)
String mapCompassAxes(uint32_t ms = 20000);    // finds the mag-to-accel axis mapping
String autoCalibrateCompass();                 // both of the above, then saves
String saveCompassCalibration();               // store offsets + mapping in flash (NVS)
bool   loadCompassCalibration();               // returns true if a saved calibration was found

// --- Settings ---
void setCompassForward(float x, float y, float z);  // accel axis that defines "forward"
void setCompassDeclination(float degrees);          // east positive
void setCompassDebug(bool enabled);                 // print heading to Serial on every update

#endif