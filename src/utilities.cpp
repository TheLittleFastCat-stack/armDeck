#include "utils.h"

#include <LittleFS.h>
#include <SPI.h>
#include <Wire.h>
#include <Arduino.h>
#include <PCF8574.h>

class PCF8574 pcf20(0x27);


int freq = 0;
int dur = 0;
int sTime = 0;
bool audioPlaying = false;
int playAudio = 0;

std::vector<String> splitString(const String &input, char delimiter) {
  std::vector<String> result;
  int start = 0;
  int idx;

  while ((idx = input.indexOf(delimiter, start)) != -1) {
    if (idx > start) { // skip empty tokens from consecutive spaces
      result.push_back(input.substring(start, idx));
    }
    start = idx + 1;
  }
  if (start < (int)input.length()) {
    result.push_back(input.substring(start));
  }

  return result;
}

String writeFile(const char* fileName, const String& text){
  File existing = LittleFS.open(fileName, "r");
  if (existing && existing.isDirectory()){
    existing.close();
    if (!LittleFS.rmdir(fileName)){
      Serial.printf("[fs] stale directory removal failed: %s\n", fileName);
      return "File write error";
    }
  } else if (existing){
    existing.close();
  }

  File myFile = LittleFS.open(fileName, "a");
  if (!myFile){
    Serial.printf("[fs] open for write failed: %s\n", fileName);
    return "File write error";
  }

  size_t written = myFile.print(text);
  myFile.close();
  if (written != text.length()){
    Serial.printf("[fs] short write: %s (%u/%u)\n", fileName,
                  (unsigned)written, (unsigned)text.length());
    return "File write error";
  }

  Serial.printf("[fs] wrote %u bytes to %s\n", (unsigned)written, fileName);
  return "Done";
}


String readPath(String selectedFile){
  while (selectedFile.startsWith("/")) {
    selectedFile.remove(0, 1);
  }
  File dataFile = LittleFS.open("/" + selectedFile);
  if (dataFile) {
    Serial.println("Reading file:");
    String content = "";
    while (dataFile.available()) {
      content += (char)dataFile.read();
    }
    dataFile.close();
    return content;
  }
  return "File reading error";
}


String startAudio(String frequency, String duration){

  if(frequency.toInt() == 0){
    noTone(6);
    audioPlaying = false;
    playAudio = 0;
    return "";
  }
  freq = frequency.toInt();
  int d = duration.toInt();
  dur = (d > 0) ? d : 200;
  sTime = 0;
  playAudio = 1;

  return "";
}

void updateAudio(){

  
  if(sTime < dur){
    if(freq > 0){
      if(playAudio == 1){
        tone(6, freq);
        audioPlaying = true;
        playAudio = 0;
      }
    }
    sTime ++;
  }
  else if(audioPlaying){
    noTone(6);
    audioPlaying = false;
  }
}

void PCF8574begin(){
  pcf20.begin();
}

void PCF8574write(int pin, int state){
  pcf20.write(pin, state);
}

int PCF8574read(int pin){
  return pcf20.read(pin);
}






