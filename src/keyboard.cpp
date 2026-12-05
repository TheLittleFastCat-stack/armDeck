#include "Arduino.h"
#include <ESP32Encoder.h>
#include "utils.h"
#include "Wire.h"

ESP32Encoder encoder;

#define button 14

#define row1 6
#define row2 7
#define row3 5
#define row4 6
#define row5 7         

#define collum1 47
#define collum2 48
#define collum3 45
#define collum4 35
#define collum5 36
#define collum6 37
#define collum7 38
#define collum8 39
#define collum9 40
#define collum10 41
#define collum11 42
#define collum12 2
#define collum13 1

int collumPins[] = {collum1, collum2, collum3, collum4, collum5, collum6, collum7, collum8, collum9, collum10, collum11, collum12, collum13};

String cords[100] = {};
String lastCords[100] = {};

bool firstRun = 1;

String key = "";

String readKeyboard(){
    return key;
}

int lastL = 0;  

bool shiftPressed = 0;
bool symPressed = 0;
bool ctrlPressed = 0;

int updateKeyboard(){
    int l = 0;

    pinMode(row1, INPUT_PULLDOWN);
    pinMode(row2, INPUT_PULLDOWN);
    pinMode(row3, INPUT_PULLDOWN);
    PCF8574write(row4, 1);
    PCF8574write(row5, 1);

    for(int i = 0; i < 13; i++){
        pinMode(collumPins[i], OUTPUT);
        digitalWrite(collumPins[i], 1);
        delayMicroseconds(5);

        if(digitalRead(row1) == 1){cords[l] = String(i) + " 5"; l++;}
        if(digitalRead(row2) == 1){cords[l] = String(i) + " 4"; l++;}
        if(digitalRead(row3) == 1){cords[l] = String(i) + " 3"; l++;}

        Wire.requestFrom(0x27, 1);        // your address
        uint8_t b = Wire.read();

        if((b >> 6) & 1){cords[l] = String(i) + " 2"; l++;}
        if((b >> 7) & 1){cords[l] = String(i) + " 1"; l++;}

        digitalWrite(collumPins[i], 0);
    }

    //if(l > 0){
    //    for(int i = 0; i < l; i++){ Serial.print(cords[i]); Serial.print(" | "); }
    //    Serial.println();
    //}

    for(int a = 0; a < l; a++){
        if(cords[a].endsWith(" 2")){
            String bad = cords[a].substring(0, cords[a].length() - 2) + " 3";
            for(int b2 = 0; b2 < l; b2++){
                if(cords[b2] == bad){
                    for(int k = b2; k < l - 1; k++) cords[k] = cords[k + 1];
                    l--;
                    break;
                }
            }
        }
    }

    String newCord = "";
    bool isNewCord = false;

    if(!firstRun){
        for(int i = 0; i < l && !isNewCord; i++){
            bool found = false;
            for(int j = 0; j < lastL; j++){
                if(cords[i] == lastCords[j]){found = true; break;}
            }
            if(!found){
                newCord = cords[i];
                isNewCord = true;
            }
        }
    }
    firstRun = false;

    for(int i = 0; i < l; i++){lastCords[i] = cords[i];}
    lastL = l;

    if(isNewCord){
        

        if(newCord == "0 1"){key = "ESC";}
        if(newCord == "0 2"){key = "    ";}
        if(newCord == "4 3"){shiftPressed = 1;}
        if(newCord == "4 4"){symPressed = 1;}
        if(newCord == "4 5"){ctrlPressed = 1;}
        if(newCord == "11 4"){key = "\b";}
        if(newCord == "11 5"){key = " ";}
        if(newCord == "12 5"){key = "\n";}

        if(newCord == "1 1"){key = "1";}
        if(newCord == "2 1"){key = "2";}
        if(newCord == "3 1"){key = "3";}
        if(newCord == "4 1"){key = "4";}
        if(newCord == "5 1"){key = "5";}
        if(newCord == "6 1"){key = "6";}
        if(newCord == "7 1"){key = "7";}
        if(newCord == "8 1"){key = "8";}
        if(newCord == "9 1"){key = "9";}
        if(newCord == "10 1"){key = "0";}

        if(newCord == "1 2"){if(shiftPressed){shiftPressed = 0; key = "Q";} else{key = "q";}}
        if(newCord == "2 2"){if(shiftPressed){shiftPressed = 0; key = "W";} else{key = "w";}}
        if(newCord == "3 2"){if(shiftPressed){shiftPressed = 0; key = "E";} else{key = "e";}}
        if(newCord == "4 2"){if(shiftPressed){shiftPressed = 0; key = "R";} else{key = "r";}}
        if(newCord == "5 2"){if(shiftPressed){shiftPressed = 0; key = "T";} else{key = "t";}}
        if(newCord == "6 2"){if(shiftPressed){shiftPressed = 0; key = "Y";} else{key = "y";}}
        if(newCord == "7 2"){if(shiftPressed){shiftPressed = 0; key = "U";} else{key = "u";}}
        if(newCord == "8 2"){if(shiftPressed){shiftPressed = 0; key = "I";} else{key = "i";}}
        if(newCord == "9 2"){if(shiftPressed){shiftPressed = 0; key = "O";} else{key = "o";}}
        if(newCord == "10 2"){if(shiftPressed){shiftPressed = 0; key = "P";} else{key = "p";}}

        if(newCord == "5 3"){if(shiftPressed){shiftPressed = 0; key = "A";} else{key = "a";}}
        if(newCord == "6 3"){if(shiftPressed){shiftPressed = 0; key = "S";} else{key = "s";}}
        if(newCord == "7 3"){if(shiftPressed){shiftPressed = 0; key = "D";} else{key = "d";}}
        if(newCord == "8 3"){if(shiftPressed){shiftPressed = 0; key = "F";} else{key = "f";}}
        if(newCord == "9 3"){if(shiftPressed){shiftPressed = 0; key = "G";} else{key = "g";}}
        if(newCord == "10 3"){if(shiftPressed){shiftPressed = 0; key = "H";} else{key = "h";}}

        if(newCord == "5 4"){if(shiftPressed){shiftPressed = 0; key = "J";} else{key = "j";}}
        if(newCord == "6 4"){if(shiftPressed){shiftPressed = 0; key = "K";} else{key = "k";}}
        if(newCord == "7 4"){if(shiftPressed){shiftPressed = 0; key = "L";} else{key = "l";}}
        if(newCord == "8 4"){if(shiftPressed){shiftPressed = 0; key = "Z";} else{key = "z";}}
        if(newCord == "9 4"){if(shiftPressed){shiftPressed = 0; key = "X";} else{key = "x";}}
        if(newCord == "10 4"){if(shiftPressed){shiftPressed = 0; key = "C";} else{key = "c";}}
        
        if(newCord == "5 5"){if(shiftPressed){shiftPressed = 0; key = "V";} else{key = "v";}}
        if(newCord == "6 5"){if(shiftPressed){shiftPressed = 0; key = "B";} else{key = "b";}}
        if(newCord == "7 5"){if(shiftPressed){shiftPressed = 0; key = "N";} else{key = "n";}}
        if(newCord == "8 5"){if(shiftPressed){shiftPressed = 0; key = "M";} else{key = "m";}}
        if(newCord == "9 5"){if(shiftPressed){shiftPressed = 0; key = "<";} else{key = ",";}}
        if(newCord == "10 5"){if(shiftPressed){shiftPressed = 0; key = ">";} else{key = ".";}}

        //Serial.println(newCord);
        //Serial.println(key);

    }
    else if(l == 0){
        key = "";
    }

    return isNewCord;
}

void beginEncoder(){
    ESP32Encoder::useInternalWeakPullResistors = puType::up;

	// use pin 19 and 18 for the first encoder
	encoder.attachHalfQuad(12, 13);
    encoder.setCount(0);
}

int lastEncoder = 0;
int state = 0;

int getEncoder(){
    state = 0;
    //encoder read logic
    if(encoder.getCount() != lastEncoder){
        if(encoder.getCount() > lastEncoder){state = 1;}
        if(encoder.getCount() < lastEncoder){state = -1;}
    }

    lastEncoder = encoder.getCount();
    return state;
}

int getEncoderSw(){
    state = 0;
    
    pinMode(14, INPUT_PULLUP);
    state = digitalRead(14);
    
    return state;
}