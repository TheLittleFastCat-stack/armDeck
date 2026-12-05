#include <RTClib.h>

#include "API/gpsAPI.h"

RTC_DS3231 rtc;

 
String beginRTC(){
    if(!rtc.begin()) {
        Serial.println("Couldn't find RTC!");
        Serial.flush();
        return "failed";
    }

    if(rtc.lostPower()) {
        // this will adjust to the date and time at compilation
        rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
    }

    //we don't need the 32K Pin, so disable it
    rtc.disable32K();
    return "ok";
}

String getTime(String type){
    DateTime now = rtc.now();

    if(type != "epoch"){
        Serial.print(now.year(), DEC);
        Serial.print('/');
        Serial.print(now.month(), DEC);
        Serial.print('/');
        Serial.print(now.day(), DEC);
        Serial.print(" ");
        Serial.print(now.hour(), DEC);
        Serial.print(':');
        Serial.print(now.minute(), DEC);
        Serial.print(':');
        Serial.print(now.second(), DEC);
        Serial.println();
        if(type == "year"){return (String)now.year();}
        else if(type == "month"){return (String)now.month();}
        else if(type == "day"){return (String)now.day();}
        else if(type == "hour"){return (String)now.hour();}
        else if(type == "minute"){return (String)now.minute();}
        else if(type == "second"){return (String)now.second();}
    }
    else if(type == "epoch"){
        uint32_t epochSec = now.unixtime();
        return (String)epochSec;
    }
    return "";
}

String setTime(String year, String month, String day, String hour, String minute, String second){
    DateTime now(year.toInt(), month.toInt(), day.toInt(), hour.toInt(), minute.toInt(), second.toInt()); // YYYY, MM, DD, HH, MM, SS
    rtc.adjust(now);

    now = rtc.now();
    return (String)now.year() + (String)now.month() + (String)now.day() + (String)now.hour()  + (String)now.minute()  + (String)now.second();
}   

String setTimeGps(){

    uint32_t epochSec = gps_to_epoch();
    if(epochSec != 0){rtc.adjust(DateTime(epochSec)); return (String)epochSec;}
    else{return "time not available";}
}