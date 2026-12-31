#include "gpsAPI.h"

#include <TinyGPSPlus.h>
#include <time.h>
#include <Preferences.h>
#include "utilities.h"


TinyGPSPlus gps;
HardwareSerial ss(1);

float targetLat = 0;
float targetLon = 0;

Preferences prefs;

int initGPS(){
  ss.setRxBufferSize(1024); // must be set before begin()
  ss.begin(9600, SERIAL_8N1, 15, 16);

  delay(1000);
  if(ss.available() == 0){return 0;}

  targetLat = prefs.getFloat("targetLat");
  targetLon = prefs.getFloat("targetLon");

  return 1;
}

String readGPS(String type){

  if(type == "lat"){return String(gps.location.lat(), 6);}
  if(type == "lon"){return String(gps.location.lng(), 6);}
  if(type == "sat"){return String(gps.satellites.value());}
  if(type == "prec"){return String(gps.hdop.hdop(), 1);}

  return "Failed to get data";
}

String statsGPS(String type){

  if(type == "chars"){return String(gps.charsProcessed());}
  if(type == "sent"){return String(gps.passedChecksum());}
  if(type == "fix"){return String(gps.sentencesWithFix());}
  if(type == "error"){return String(gps.failedChecksum());}

  return "Failed to get stats";
}

String updateGPS(){
  bool newData = false;
  while(ss.available()){
    char c = ss.read();
    // Serial.write(c); // uncomment this line if you want to see the GPS data flowing
    if(gps.encode(c)){newData = true;}
  }
  return newData ? "new data" : "no new data";
}


uint32_t gps_to_epoch(){
  if (!gps.date.isValid() || !gps.time.isValid()) return 0;  // no valid fix yet

  struct tm t = {0};
  t.tm_year = gps.date.year() - 1900;   // struct tm wants years since 1900
  t.tm_mon  = gps.date.month() - 1;     // struct tm wants 0-11
  t.tm_mday = gps.date.day();
  t.tm_hour = gps.time.hour();
  t.tm_min  = gps.time.minute();
  t.tm_sec  = gps.time.second();

  return (uint32_t)mktime(&t);
}

String setTarget(String lat, String lon){
  if(lon == ""){
    std::vector<String> tokens = splitString(readPath("/data/savedLocations.txt"), '\n');
    for (size_t i = 0; i + 1 < tokens.size(); i += 3) {
      tokens[i + 1].trim();
      if(tokens[i + 1] == lat){
        tokens[i + 2] = lat.toFloat();
        tokens[i + 3] = lon.toFloat();

        prefs.putFloat("targetLat", targetLat);
        prefs.putFloat("targetLon", targetLon);

        return "loaded saved location";
      }
    }
  }
  else{
    targetLat = lat.toFloat();
    targetLon = lon.toFloat();

    prefs.putFloat("targetLat", targetLat);
    prefs.putFloat("targetLon", targetLon);
  }

  return;
}

String getDirection(){
  return (String)gps.courseTo(gps.location.lat(), gps.location.lng(), targetLat, targetLon);
}

String saveLocation(String name, String lat, String lon){
  if(lat || lon == ""){writeFile("/data/savedLocations.txt", name + "\n" + String(gps.location.lat(), 6) + "\n" + String(gps.location.lng(), 6)); return "saved current location as " + name;}
  else{writeFile("/data/savedLocations.txt", name + "\n" + lat + "\n" + lon); return "saved location as " + name;}
}
