#include <Arduino.h>
#include <FastLED.h>
#include "utilities.h"
#include <Preferences.h>

#include "API/lightAPI.h"

Preferences prefs;

#define NUM_LEDS 8
#define DATA_PIN 5
#define LED_TYPE WS2812B

CRGB leds[NUM_LEDS];


#define laser 4
#define uv 5


void lightBegin(){
    FastLED.addLeds<LED_TYPE, DATA_PIN, GRB>(leds, NUM_LEDS);
    FastLED.setBrightness(0);

    pinMode(laser, OUTPUT);
    pinMode(uv, OUTPUT);

    if(prefs.getString("color") == ""){prefs.putString("color", "white");}
    color = prefs.getString("color");
    ledSetColor(color);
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

int rgb[] = {255, 255, 255};

String color = "";

String ledSetColor(String c){
    color = c;

    if(color == "white"){rgb[0] = 255 ; rgb[1] = 255 ; rgb[2] = 255 ;}
    if(color == "red"){rgb[0] = 255 ; rgb[1] = 0 ; rgb[2] = 0 ;}
    if(color == "green"){rgb[0] = 0 ; rgb[1] = 255 ; rgb[2] = 0 ;}
    if(color == "blue"){rgb[0] = 0 ; rgb[1] = 0 ; rgb[2] = 255 ;}
    if(color == "pink"){rgb[0] = 255 ; rgb[1] = 190 ; rgb[2] = 200 ;}
    if(color == "orange"){rgb[0] = 255 ; rgb[1] = 165 ; rgb[2] = 0 ;}

    for (int i = 0; i < NUM_LEDS; ++i) {
        leds[i] = CRGB(rgb[0], rgb[1], rgb[2]);
    }
    FastLED.show();

    return "";
}

String ledSetColorRaw(String r, String g, String b){

    for (int i = 0; i < NUM_LEDS; ++i) {
        leds[i] = CRGB(r.toInt(), g.toInt(), b.toInt());
    }
    FastLED.show();

    return "";
}

int brightness = 0;

String ledSetBright(String b){

    brightness = b.toInt();
    
    FastLED.setBrightness(b.toInt());

    return "";
}

String animation = "";

String ledSetAnim(String anim){
    animation = anim;

    return "";
}

bool blink = 0;
int hue = 0;

String ledAnimUpdate(){
    if(animation != "static"){
        if(animation == "blink"){blink = !blink; FastLED.setBrightness(map(blink, 0, 1, 0, brightness)); ledSetColor(color);}
        if(animation == "rainbow"){
            for (int i = 0; i < NUM_LEDS; ++i) {
                leds[i] = CHSV(hue, 255, 255);
            }
            FastLED.show();

            hue ++;
            if(hue > 255){hue = 0;}
        }
    }
    else{ledSetColor(color); ledSetBright((String)brightness);}

    return "";
}


