#include "Arduino.h"

#include <Arduino_GFX_Library.h>

extern Arduino_DataBus *bus;
extern Arduino_GFX *gfx;


#define battery 48

float voltage = 0;
float lastVoltage = 0;

float percent = 0;

String readB(){
    pinMode(battery, INPUT);
    voltage = analogRead(battery);

    percent = map(voltage, 0, 4095, 0, 3.3) * 2;
    percent = map(percent, 0, 4.25, 0, 100);
    if(voltage != lastVoltage){
        gfx->fillRect(0, 0, 40, 10, RGB565_GREEN);
        gfx->setCursor(0, 11);
        gfx->setTextSize(1);
        gfx->println(percent);
    }
    return (String)percent;
    
}
