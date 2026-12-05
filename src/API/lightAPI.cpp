#include <Arduino.h>
#include <FastLED.h>
#include "utils.h"

#include "API/lightAPI.h"


#define NUM_LEDS 10
#define DATA_PIN 16
#define LED_TYPE WS2812B

CRGB leds[NUM_LEDS];


#define laser 4
#define uv 5


void lightBegin(){
    FastLED.addLeds<LED_TYPE, DATA_PIN, GRB>(leds, NUM_LEDS);
    FastLED.setBrightness(0);

    pinMode(laser, OUTPUT);
    pinMode(uv, OUTPUT);
}

String setLaser(String state){
    Serial.println(state);
    digitalWrite (laser, state.toInt());
    return "";
}

String setUv(String state){
    PCF8574write(uv, !(state.toInt()));
    Serial.println(state);
    return "";
}

int rgb[] = {0, 0, 0};



String ledSetColor(String color){

    if(color == "white"){rgb[0] = 255 ; rgb[1] = 255 ; rgb[2] = 255 ;}
    if(color == "red"){rgb[0] = 255 ; rgb[1] = 0 ; rgb[2] = 0 ;}
    if(color == "green"){rgb[0] = 0 ; rgb[1] = 255 ; rgb[2] = 0 ;}
    if(color == "blue"){rgb[0] = 0 ; rgb[1] = 0 ; rgb[2] = 255 ;}
    if(color == "pink"){rgb[0] = 255 ; rgb[1] = 190 ; rgb[2] = 200 ;}
    if(color == "orange"){rgb[0] = 255 ; rgb[1] = 165 ; rgb[2] = 0 ;}

    for (int i = 0; i < 13; ++i) {
        leds[i] = CRGB(rgb[0], rgb[1], rgb[2]);
    }
    FastLED.show();

    return "";
}

String ledSetBright(String b){
    
    FastLED.setBrightness(b.toInt());

    return "";
}

String ledSetAnim(){
    return "";
}

String ledAnimUpdate(){
    return "";
}


