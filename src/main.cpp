#include "Arduino.h"
#include <LittleFS.h>
#include <DigitalRainAnimation.hpp>
#include <Arduino_GFX_Library.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH1106.h>
#include "Wire.h"
#include <Preferences.h>


String processCommand(String cmd);
String readPath(String selectedFile);

#define TFT_MISO 8   
#define TFT_MOSI 17
#define TFT_SCLK 18
#define TFT_CS   11
#define TFT_DC   10
#define TFT_RST  -1
#define TFT_BL   9

// Arduino_HWSPI (not Arduino_ESP32SPI) so the display shares the global
// SPI instance with the CC1101 radio (see cc1101API.cpp) instead of each
// owning its own hardware SPI peripheral on the same SCK/MOSI/MISO pins.
Arduino_DataBus *bus = new Arduino_HWSPI(
    TFT_DC, TFT_CS, TFT_SCLK, TFT_MOSI, TFT_MISO, &SPI
);

Arduino_GFX *gfx = new Arduino_ILI9341(bus, TFT_RST, 3 /* rotation */, false /* IPS */);

DigitalRainAnimation<Arduino_GFX> matrix_effect = DigitalRainAnimation<Arduino_GFX>();

#define OLED_W 128
#define OLED_H 64
Adafruit_SH1106 oled(-1);

void drawTextAtAngle(String text, int cx, int cy, int radius, float angleDeg) {
  // Convert degrees to radians (0 deg = 3 o'clock, -90 deg = 12 o'clock)
  float rad = angleDeg * PI / 180.0;

  // Get text bounding box to center the text on the calculated point
  int16_t x1, y1;
  uint16_t w, h;
  oled.getTextBounds(text, 0, 0, &x1, &y1, &w, &h);

  int x = cx + cos(rad) * radius - (w / 2);
  int y = cy + sin(rad) * radius - (h / 2);

  oled.setCursor(x, y);
  oled.print(text);
}

int quickPage = 1;


#include "keyboard.h"
#include "API/wifiAPI.h"
#include "API/gpsAPI.h"
#include "API/batteryAPI.h"
#include "utilities.h"
#include "API/rtcAPI.h"
#include "API/lightAPI.h"
#include "API/compassAPI.h"
#include "meshcore_app/meshcore_app.h"

String text = "";

String terminal = "";
String command = "";
String input = "";
bool newInput = 0;
String directory = "/";
int directories = 0;

int cursorY = 0;

#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

BLEServer *pServer = NULL;
BLECharacteristic *pTxCharacteristic;
bool deviceConnected = false;

#define SERVICE_UUID           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E" 
#define CHARACTERISTIC_UUID_RX "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define CHARACTERISTIC_UUID_TX "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

class MyServerCallbacks: public BLEServerCallbacks {
    void onConnect(BLEServer* pServer) {
      deviceConnected = true;
      Serial.println("Device connected");
    };

    void onDisconnect(BLEServer* pServer) {
      deviceConnected = false;
      Serial.println("Device disconnected");
      // Restart advertising so it can reconnect
      pServer->getAdvertising()->start();
    }
};

class MyCallbacks: public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic *pCharacteristic) {
      String rxValue = pCharacteristic->getValue();

      if (rxValue.length() > 0) {
        Serial.print("Received Text: ");
        String command = "";
        for (int i = 0; i < rxValue.length(); i++) {
          Serial.print(rxValue[i]);
          command += rxValue[i];
        }
        pTxCharacteristic->setValue(processCommand(command));
        pTxCharacteristic->notify();
      }
    }
};

String remoteTerminalGetStatus(){
  if(deviceConnected == 1){return "connected";}
  else{return "disconnected";}
}

String beginRemoteTerminal(){
  BLEDevice::init("Signal_Master");

  // Create the BLE Server
  pServer = BLEDevice::createServer();
  pServer->setCallbacks(new MyServerCallbacks());

  // Create the BLE Service
  BLEService *pService = pServer->createService(SERVICE_UUID);

  // Create a BLE Characteristic for TX (Sending data to Phone)
  pTxCharacteristic = pService->createCharacteristic(
                        CHARACTERISTIC_UUID_TX,
                        BLECharacteristic::PROPERTY_NOTIFY
                      );
  pTxCharacteristic->addDescriptor(new BLE2902());

  // Create a BLE Characteristic for RX (Receiving data from Phone)
  BLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
                                           CHARACTERISTIC_UUID_RX,
                                           BLECharacteristic::PROPERTY_WRITE
                                         );
  pRxCharacteristic->setCallbacks(new MyCallbacks());

  // Start the service
  pService->start();

  // Start advertising
  pServer->getAdvertising()->start();

  return "";
}

//meshcore veci
int newMessageMesh = 0;
String meshAudio = "0";

String pingStatus = "";

int newmsg = 0;
int newadv = 0;

void on_mesh_message(const char* sender_name, const char* text, uint32_t timestamp) {

  Serial.println("New message: ");
  Serial.println(sender_name);
  Serial.println(text);

  if (!LittleFS.exists("/data")) {
    LittleFS.mkdir("/data");
  }
  String result = writeFile("/data/meshMsg.txt", String(sender_name)  + " " + String(timestamp) + "\n" + String(text) + "\n");
  Serial.printf("[mesh] message save: %s\n", result.c_str());

  startAudio(meshAudio, "400");

  newmsg ++;
}

void on_mesh_advert(const char* sender_name, bool is_new) {
  if(is_new){
    String result = writeFile("/data/meshAdv.txt", String(sender_name) + "\n");
    Serial.printf("[mesh] advert save: %s\n", result.c_str());
    meshcore_handle_command("advert");

    Serial.println("New advert: ");
    Serial.println(sender_name);
  }

  startAudio(meshAudio, "200");

  newadv ++;
}

void onChannelMessageRecv(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t timestamp, const char *text) {
  const char* group_name = meshcore_group_name(channel);
  if (group_name[0] == 0) {
    group_name = "unknown";
  }

  if (!LittleFS.exists("/data")) {
    LittleFS.mkdir("/data");
  }
  String result = writeFile("/data/meshGrp.txt", String(group_name) + " " + String(timestamp) + "\n" + String(text) + "\n");
  Serial.printf("[mesh] group '%s' save: %s\n", group_name, result.c_str());

  startAudio(meshAudio, "400");
}

void on_mesh_ping_response(const char* name, uint32_t round_trip_ms){
  pingStatus = "Ping success: " + (String)name + " Delay: " + (String)round_trip_ms;

}

void on_mesh_ping_timeout(const char* name){
  pingStatus = "Ping failed!";
}

String getPingResult(){
  String retur = pingStatus;
  pingStatus = "No new ping request";
  return retur;
}

String meshReadMsg(String name){
  newmsg = 0;

  name.trim();

  String chat = "";

  String data = readPath("/data/meshMsg.txt");
  if(name == "all"){
    return data;
  }

  std::vector<String> tokens = splitString(data, '\n');
  for (size_t i = 0; i + 1 < tokens.size(); i += 2) {
    tokens[i].trim();
    if(tokens[i] == name){
      chat += tokens[i + 1];
    }
  }
  return chat;

  return "Invalid name";
}

String meshReadAdv(){
  newadv = 0;

  return readPath("/data/meshAdv.txt");
}

String meshReadGrp(String group){
  group.trim();

  String reply = "";
  String data = readPath("/data/meshGrp.txt");
  if (group == "all") {
    return data;
  }
  else if(group == "reply"){
    std::vector<String> tokens = splitString(data, '\n');
    for (size_t i = 0; i + 1 < tokens.size(); i += 2) {
      tokens[i + 1].trim();
      if(tokens[i + 1].indexOf("@" + (String)meshcore_node_name()) > 0){
        reply += tokens[i] + tokens[i + 1];
      }
    }
    return reply;
  }

  std::vector<String> tokens = splitString(data, '\n');
  String result;
  for (size_t i = 0; i + 1 < tokens.size(); i += 2) {
    tokens[i].trim();
    if (tokens[i] == group) {
      result += tokens[i] + "\n" + tokens[i + 1] + "\n";
    }
  }
  return result.length() ? result : "Invalid group";
}


String setupString = "brightness 255\ntextsize 1\nmeshAudio 200\ndefaultSSID ssid\ndefaultPASS pass";

//int brightness = 255;
int textsize = 1;
String updateSSID = "";
String updatePASS = "";

void processSetup(){

  if(!LittleFS.exists("/data")){
    LittleFS.mkdir("/data");
  }

  if(LittleFS.exists("/data") == 1){
    // These are files, not directories. LittleFS creates them on first write.
    
    if(LittleFS.exists("/User_Setup.txt") == 0){
      writeFile("/User_Setup.txt", setupString);
    }
  }
  else{
    LittleFS.mkdir("/data");

    writeFile("/User_Setup.txt", setupString);
  }


  String splitSetup[100] = {};

  std::vector<String> tokens = splitString(readPath("User_Setup.txt"), '\n');
  for (size_t i = 0; i < tokens.size(); i++) {
    Serial.print(i);
    Serial.print(": ");
    Serial.println(tokens[i]);

    //splitSetup[i] = tokens[i];
    std::vector<String> tokens2 = splitString(tokens[i], ' ');
    for (size_t i = 0; i < tokens2.size(); i++) {
      
      splitSetup[i] = tokens2[i];

      if(splitSetup[i] == "brightness"){
        //brightness = splitSetup[i + 1].toInt();
      }
      else if(splitSetup[i] == "textsize"){
        textsize = splitSetup[i + 1].toInt();
      }
      else if(splitSetup[i] == "meshAudio"){
        meshAudio = splitSetup[i + 1];
      }
      else if(splitSetup[i] == "defaultSSID"){
        updateSSID = splitSetup[i + 1];
      }
      else if(splitSetup[i] == "defaultPASS"){
        updatePASS = splitSetup[i + 1];
      }
    }
    
  }

  //Serial.println(brightness);
  Serial.println(textsize);
  Serial.println(meshAudio);
  Serial.println(updateSSID);
  Serial.println(updatePASS);

  String timeCommand = "time " + getTime("epoch");
  meshcore_handle_command(timeCommand.c_str());
}

String dir(){
  File root = LittleFS.open("/" + directory);
  File entry = root.openNextFile();
  String DIR = "";
  while(entry){
    directories ++;

    if(entry.isDirectory()){DIR = DIR + "/";}

    DIR = DIR + entry.name() + "\n";
   
    entry.close();
    entry = root.openNextFile();
  }
  return DIR;
}

String cd(String selectedDirectory){
  String target = directory + "/" + selectedDirectory;
  if (LittleFS.exists(target) == 1) {
    directory = target;
    return directory;
  }
  return "directory does not exist";
}

String sd(String selectedDirectory){
  String target = "/" + selectedDirectory;
  if (LittleFS.exists(target) == 1) {
    directory = target;
    return directory;
  }
  return "directory does not exist";
}

String mkdir(String newDirectory){
  return String(LittleFS.mkdir(directory + "/" + newDirectory));
}

String rmf(String selectedDirectory){
  return String(LittleFS.remove(directory + "/" + selectedDirectory));
}

String rmdir(String selectedDirectory){
  return String(LittleFS.rmdir(directory + "/" + selectedDirectory));
}

String read(String selectedFile){
  File dataFile = LittleFS.open(directory + "/" + selectedFile);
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

void clear(){
  terminal = "";
}

String help(String category = "all"){
  if(category == "all"){
    return R"(categories (help <category>):
    files   - storage, files, scripts
    system  - buzzer, OTA update, remote terminal
    wifi    gps     key
    battery ir      fm      gpio
    mesh    rf      nfc     rtc
    sdr     ssh)";
  }
  else if(category == "files"){
    return R"(dir                   list current folder
    cd <folder>           enter subfolder
    sd <folder>           go to folder from root
    mkdir <name>          create folder
    rmdir <name>          remove folder
    rmf <file>            remove file
    read <file>           print file
    readPath <path>       print file by full path
    write <file> <text>   write file
    run <path>            run script
    clear                 clear screen)";
  }
  else if(category == "system"){
    return R"(help [category]        this list
    audio <Hz> <ms>       buzzer tone
    update <ssid> <pass>  OTA update over wifi
    remote begin          start remote terminal
    remote status         remote terminal status
    screensave            starts the matrix screensaver)";
  }
  else if(category == "wifi"){
    return R"(wifi mode <sta|ap|staap|off>
    wifi connect <ssid> <pass> <timeout s>
    wifi disconnect
    wifi startAP <name> <pass>
    wifi https <url>      HTTPS GET
    wifi ssid             scan networks
    wifi rssid <network>  signal strength
    wifi bssid <network>  MAC of network
    wifi mac              MAC of device
    wifi channel <network>)";
  }
  else if(category == "gps"){
    return R"(gps read <lat|lon|sat|prec>
    gps stats <chars|sent|fix|error>)";
  }
  else if(category == "key"){
    return R"(key nextInput         wait for key
    key untilEnter        read typed line
    key nextEncoder       wait for encoder/key)";
  }
  else if(category == "battery"){
    return R"(battery read          battery status)";
  }
  else if(category == "ir"){
    return R"(ir read               capture codes, key = stop
    ir relay <index>      resend saved code
    ir send <addr> <cmd>  send NEC code)";
  }
  else if(category == "fm"){
    return R"(fm freq <MHz>
    fm volume <0-15>
    fm seek <up|down> <wrap|stop>)";
  }
  else if(category == "gpio"){
    return R"(gpio digitalWrite <duty 0-255> <Hz>  PWM out
    gpio inputAnalog      read voltage
    gpio monitorAnalog <total ms> <every ms>)";
  }
  else if(category == "mesh"){
    return R"(mesh readMsg <name>   messages from contact
    mesh readAdv          received adverts
    mesh readGrp <group|all>
    mesh ping <name>
    mesh pingResult
    mesh join <#channel>
    mesh send <#channel> <text>
    mesh send <text>      to current recipient
    mesh to [name]        set/show recipient
    mesh public <text>
    mesh list [n]         contacts
    mesh advert [flood]
    mesh set <name|lat|lon|freq|tx|af> <value>
    mesh card | import <card>
    mesh clock | time <epoch>
    mesh reset path | ver)";
  }
  else if(category == "rf"){
    return R"(rf read               capture signal
    rf relay [index]      replay capture (default last)
    rf write <us> <us>... send pulse timings)";
  }
  else if(category == "nfc"){
    return R"(nfc read
    nfc write <data>
    nfc url <url>         write URL tag)";
  }
  else if(category == "rtc"){
    return R"(rtc read <year|month|day|hour|minute|second|epoch>
    rtc write <Y> <M> <D> <h> <m> <s>
    rtc gps               set time from GPS)";
  }
  else if(category == "sdr"){
    return R"(sdr probe             check dongle
    sdr begin             start receiver
    sdr freq <kHz>        tune
    sdr spectrum          draw spectrum)";
  }
  else if(category == "ssh"){
    return R"(ssh connect <host> <user> <pass>
    ssh send <command>    run command on host
    ssh kill              close session)";
  }

  return "unknown category, type help";
}

String screenSaver(){
  //gfx->fillScreen(RGB565_BLACK);
  
  while(true){

    if(readKeyboard() != ""){return "";}
    matrix_effect.loop();

  }

  //gfx->setTextSize(textsize);
}


String processCommand(String cmd){
  String splitCmd[100] = {};

  std::vector<String> tokens = splitString(cmd, ' ');
  if (tokens.empty()) {
    return "";
  }

  for (size_t i = 0; i < tokens.size(); i++) {
    Serial.print(i);
    Serial.print(": ");
    Serial.println(tokens[i]);

    splitCmd[i] = tokens[i];
  }

  if(splitCmd[0] == "dir"){
    return dir();
  }
  else if(splitCmd[0] == "cd"){
    return cd(splitCmd[1]);
  }
  else if(splitCmd[0] == "sd"){
    return sd(splitCmd[1]);
  }
  else if(splitCmd[0] == "mkdir"){
    return mkdir(splitCmd[1]);
  }
  else if(splitCmd[0] == "rmf"){
    return rmf(splitCmd[1]);
  }
  else if(splitCmd[0] == "rmdir"){
    return rmdir(splitCmd[1]);
  }
  else if(splitCmd[0] == "read"){
    return read(splitCmd[1]);
  }
  else if(splitCmd[0] == "write"){
    String filePath = directory + "/" + splitCmd[1];
    int firstSpace = cmd.indexOf(' ');
    String text = (firstSpace == -1) ? "" : cmd.substring(firstSpace + 1);
    return writeFile(filePath.c_str(), text);
  }
  else if(splitCmd[0] == "readPath"){
    return readPath(splitCmd[1]);
  }
  else if(splitCmd[0] == "clear"){
    clear();
    return "";
  }
  else if(splitCmd[0] == "help"){
    if(splitCmd[1] != ""){return help(splitCmd[1]);}
    else{return help();}
  }
  else if(splitCmd[0] == "audio"){
    return startAudio(splitCmd[1], splitCmd[2]);
  }
  else if(splitCmd[0] == "screensave"){
    return screenSaver();
  }
  else{
    if(splitCmd[0] == "wifi"){
      if(splitCmd[1] == "mode"){
        return modeWiFi(splitCmd[2]);
      }
      if(splitCmd[1] == "connect"){
        return connectWiFI(splitCmd[2], splitCmd[3], splitCmd[4]);
      }
      if(splitCmd[1] == "disconnect"){
        disconnectWiFI();
      }
      if(splitCmd[1] == "startAP"){
        startAccessPoint(splitCmd[2], splitCmd[3]);
      }
      if(splitCmd[1] == "https"){
        return httpsConnect(splitCmd[2]);
      }
      if(splitCmd[1] == "ssid"){
        return scanSSID();
      }
      if(splitCmd[1] == "rssid"){
        return getRSSID(splitCmd[2]);
      }
      if(splitCmd[1] == "bssid"){
        return getBSSID(splitCmd[2]);
      }
      if(splitCmd[1] == "channel"){
        return getChannel(splitCmd[2]);
      }
      if(splitCmd[1] == "mac"){
        return getMac();
      }
    }

    if(splitCmd[0] == "ssh"){
      if(splitCmd[1] == "connect"){
        return connectSsh(splitCmd[2], splitCmd[3], splitCmd[4]);
      }
      if(splitCmd[1] == "send"){
        // everything after "ssh send", so commands with arguments (ls -la) work
        int cmdStart = cmd.indexOf(' ', cmd.indexOf(splitCmd[1]) + splitCmd[1].length());
        String sshCmd = (cmdStart == -1) ? "" : cmd.substring(cmdStart + 1);
        return commandSsh(sshCmd);
      }
      if(splitCmd[1] == "kill"){
        return quitSessionSsh();
      }
    }

    /*if(splitCmd[0] == "now"){
      if(splitCmd[1] == "init"){
        return nowBegin();
      }
      if(splitCmd[1] == "send"){
        return nowSend(splitCmd[2], splitCmd[3]);
      }
      if(splitCmd[1] == "read"){
        nowRead();
      }
    }*/
    

    if(splitCmd[0] == "gps"){
      if(splitCmd[1] == "read"){
        return readGPS(splitCmd[2]);
      }
      if(splitCmd[1] == "stats"){
        return statsGPS(splitCmd[2]);
      }
    }

    if(splitCmd[0] == "battery"){
      if(splitCmd[1] == "read"){
        return readB();
      }
    }

    if(splitCmd[0] == "rtc"){
      if(splitCmd[1] == "read"){
        return getTime(splitCmd[2]);
      }
      if(splitCmd[1] == "write"){
        return setTime(splitCmd[2], splitCmd[3], splitCmd[4], splitCmd[5], splitCmd[6], splitCmd[7]);
      }
      if(splitCmd[1] == "gps"){
        return setTimeGps();
      }
    }

    if(splitCmd[0] == "light"){
      if(splitCmd[1] == "laser"){
        return setLaser(splitCmd[2]);
      }
      if(splitCmd[1] == "uv"){
        return setUv(splitCmd[2]);
      }
      if(splitCmd[1] == "color"){
        return ledSetColor(splitCmd[2]);
      }
      if(splitCmd[1] == "bright"){
        return ledSetBright(splitCmd[2]);
      }
      if(splitCmd[1] == "raw"){
        return ledSetColorRaw(splitCmd[2], splitCmd[3], splitCmd[4]);
      }
    }
  }

  if(splitCmd[0] == "mesh"){
    if(splitCmd[1] == "readMsg"){
      cmd.trim();
      int firstSpace = cmd.indexOf(' ');
      int nameStart = firstSpace;
      while (nameStart >= 0 && nameStart < cmd.length() && cmd[nameStart] == ' ') {
        nameStart++;
      }
      int secondSpace = cmd.indexOf(' ', nameStart);
      if (secondSpace < 0) {
        return "Invalid name";
      }
      nameStart = secondSpace;
      while (nameStart < cmd.length() && cmd[nameStart] == ' ') {
        nameStart++;
      }
      return meshReadMsg(cmd.substring(nameStart));
    }
    if(splitCmd[1] == "readAdv"){
      return meshReadAdv();
    }
    if(splitCmd[1] == "readGrp"){
      if (tokens.size() < 3) {
        return "Usage: mesh readGrp <group|all>";
      }
      return meshReadGrp(splitCmd[2]);
    }
    if(splitCmd[1] == "ping"){
      cmd.trim();
      int firstSpace = cmd.indexOf(' ');
      int nameStart = firstSpace;
      while (nameStart >= 0 && nameStart < cmd.length() && cmd[nameStart] == ' ') {
        nameStart++;
      }
      int secondSpace = cmd.indexOf(' ', nameStart);
      if (secondSpace < 0) {
        return "Invalid name";
      }
      nameStart = secondSpace;
      while (nameStart < cmd.length() && cmd[nameStart] == ' ') {
        nameStart++;
      }
      meshcore_ping(cmd.substring(nameStart).c_str());
      return " ";
    }
    if(splitCmd[1] == "pingResult"){
      return getPingResult();
    }
    if(splitCmd[1] == "join"){
      bool ok = meshcore_join_hashtag(splitCmd[2].c_str());
      return ok ? ("joined " + splitCmd[2]) : "channel table full";
    }
    if(splitCmd[1] == "send" && splitCmd[2].startsWith("#")){
      String text = cmd.substring(cmd.indexOf(splitCmd[2]) + splitCmd[2].length() + 1);
      bool ok = meshcore_send_channel_msg(splitCmd[2].c_str(), text.c_str());
      return ok ? "sent" : "not joined to that channel";
    }
    else{
      int firstSpace = cmd.indexOf(' ');
      String meshCmd = (firstSpace == -1) ? "" : cmd.substring(firstSpace + 1);
      return meshcore_handle_command(meshCmd.c_str());
    }
  }

  return "invalid command";
}

Preferences prefs;

void setup(){
  Serial.begin(115200);


  pinMode(TFT_CS, OUTPUT);      digitalWrite(TFT_CS, HIGH);
  pinMode(P_LORA_NSS, OUTPUT);  digitalWrite(P_LORA_NSS, HIGH);
  SPI.begin(18, 8, 17);         // SCLK, MISO, MOSI
  
  delay(1000);

  Wire.begin(20, 21);  
  Wire.setClock(100000);

  prefs.begin("deck", false);

  beginEncoder();
  beginRTC();
  lightBegin();
  PCF8574begin();
  beginCompass();
  //autoCalibrateCompass(); 
  meshcore_setup();
  initGPS();

  processSetup();
  
  gfx->begin(10000000);
  gfx->setTextColor(RGB565_GREEN);
  gfx->fillScreen(RGB565_BLACK);
  Serial.println("[chk] gfx init");
  pinMode(TFT_BL, OUTPUT);


  oled.begin(SH1106_SWITCHCAPVCC, 0x3C);
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(WHITE);
  oled.setCursor(0, 0);
  oled.print("hello world");
  oled.display();
  Serial.println("[chk] oled init");
  

  while(LittleFS.begin(true) == 0){
    Serial.println("LittleFS error");

    gfx->setTextSize(3);
    gfx->setCursor(0, 11 * 3);
    gfx->println("LittleFS error");
  }


  gfx->fillScreen(RGB565_BLACK);
  gfx->setTextSize(1);
  gfx->setCursor(0, cursorY + 11);

  terminal = "Welcome to weakShell, current device: armDeck\n";
  terminal = terminal + R"(type "help" for categories and "help <category>" for commands)";
  terminal = terminal + "\n";
  gfx->print(terminal);
}

bool laser = 0;
bool uv = 0;
int led = 0;

bool lastSw = 1;   
bool lastEn = 0;

bool quickAccess = 1;
bool term = 0;

unsigned long sleepTimeout = 35000;
unsigned long lastSleep = 0;

void loop(){
 
  updateCompass();

  if(quickAccess){
    int encoder = getEncoder();
    bool sw = getEncoderSw();
    bool pressed = (lastSw == 1 && sw == 0);  // falling edge
    lastSw = sw;
    if(pressed || lastEn != encoder){lastSleep = millis();}
    lastEn = encoder;

    if((millis() - lastSleep) < sleepTimeout){

      digitalWrite(TFT_BL, 0);
      oled.clearDisplay();
      quickPage += encoder;
      quickPage = constrain(quickPage, 1, 10);

      if(quickPage == 1){
        
        oled.setCursor(10, 10);
        oled.setTextSize(2);
        oled.print((String)getTime("hour") + ":" + (String)getTime("minute")  + ":" + (String)getTime("second"));
        oled.setCursor(10, 31);
        oled.setTextSize(1);
        oled.print((String)getTime("day") + "/" + (String)getTime("month")  + "/" + (String)getTime("year"));
      }
      if(quickPage == 2){
        
        oled.setCursor(10, 10);
        oled.setTextSize(1);
        oled.print("Lat: ");
        oled.print(readGPS("lat"));
        oled.setCursor(10, 31);
        oled.setTextSize(1);
        oled.print("Lon: ");
        oled.print(readGPS("lon"));
        oled.setCursor(10, 41);
        oled.setTextSize(1);
        oled.print("Sat: ");
        oled.print(readGPS("sat"));
      }
      if(quickPage == 3){

        float heading = getHeading().toInt();
        
        oled.setCursor(0, 0);
        oled.setTextSize(1);
        oled.print("Heading: ");
        oled.print(getHeading());
        oled.drawCircle(64, 42, 25, WHITE);

        drawTextAtAngle("W", 64, 42, 25, heading - 180); // Top
        drawTextAtAngle("S", 64, 42, 25, heading - 90);   // Right
        drawTextAtAngle("E", 64, 42, 25, heading);  // Bottom
        drawTextAtAngle("N", 64, 42, 25, heading + 90); // Left

      }
      if(quickPage == 4){
        
        oled.setCursor(10, 10);
        oled.setTextSize(1);
        oled.print("Laser: ");
        oled.print(laser);
        oled.print(" >");
        oled.setCursor(10, 31);
        oled.setTextSize(1);
        oled.print("Uv: ");
        oled.print(uv);
        oled.setCursor(10, 41);
        oled.setTextSize(1);
        oled.print("Led: ");
        oled.print(led);

        if(pressed){laser = !laser; setLaser((String)laser);}
      }
      if(quickPage == 5){
        
        oled.setCursor(10, 10);
        oled.setTextSize(1);
        oled.print("Laser: ");
        oled.print(laser);
        oled.setCursor(10, 31);
        oled.setTextSize(1);
        oled.print("Uv: ");
        oled.print(uv);
        oled.print(" >");
        oled.setCursor(10, 41);
        oled.setTextSize(1);
        oled.print("Led: ");
        oled.print(led);

        if(pressed){uv = !uv; setUv((String)uv);}
      }
      if(quickPage == 6){
        
        oled.setCursor(10, 10);
        oled.setTextSize(1);
        oled.print("Laser: ");
        oled.print(laser);
        oled.setCursor(10, 31);
        oled.setTextSize(1);
        oled.print("Uv: ");
        oled.print(uv);
        oled.setCursor(10, 41);
        oled.setTextSize(1);
        oled.print("Led: ");
        oled.print(led);
        oled.print(" >");

        if(pressed){
          led ++;
          if(led >= 4){led = 0;}

          if(led == 1){ledSetAnim("static");}
          if(led == 2){ledSetAnim("blink");}
          if(led == 3){ledSetAnim("shift");}
          
          if(led > 0){ledSetBright((String)255);}
          else{ledSetBright((String)0);} 
        }
      }
      if(quickPage == 7){
        
        oled.setCursor(10, 10);
        oled.setTextSize(1);
        oled.print("Send flood");
        oled.print(" >");
        oled.setCursor(10, 31);
        oled.setTextSize(1);
        oled.print("Send adv");
        oled.setCursor(10, 41);
        oled.setTextSize(1);
        oled.print("New messages: ");
        oled.print(newmsg);
        oled.setCursor(10, 51);
        oled.setTextSize(1);
        oled.print("New adverts: ");
        oled.print(newadv);
        

        if(pressed){
          processCommand("mesh advert flood");
        }
      }
      if(quickPage == 8){
        
        oled.setCursor(10, 10);
        oled.setTextSize(1);
        oled.print("Send flood");
        oled.setCursor(10, 31);
        oled.setTextSize(1);
        oled.print("Send adv");
        oled.setCursor(10, 41);
        oled.print(" >");
        oled.print("New messages: ");
        oled.print(newmsg);
        oled.setCursor(10, 51);
        oled.setTextSize(1);
        oled.print("New adverts: ");
        oled.print(newadv);
        

        if(pressed){
          
          processCommand("mesh advert");
        }
      }

      oled.display();
    }
    else{oled.clearDisplay(); oled.display();}

    if(updateKeyboard() == 1){term = 1; quickAccess = 0; oled.clearDisplay(); oled.display(); lastSleep = millis();}
  }

  if(term){  
    if(getEncoderSw() == 0){term = 0; quickAccess = 1; lastSleep = millis(); while(getEncoderSw() == 0){}}

    if((millis() - lastSleep) < sleepTimeout){digitalWrite(TFT_BL, 1);}
    else{digitalWrite(TFT_BL, 0);}

    if(updateKeyboard() == 1){input = readKeyboard(); newInput = 1;}
      
    if(newInput == 1 && input != "\n" && input != "\r" && input != "\b"){
      newInput = 0; 
      terminal = terminal + input; 
      command = command + input; 
      gfx->setCursor(0, cursorY + 11);
      gfx->fillScreen(RGB565_BLACK); 
      gfx->print(terminal);

      Serial.print(terminal);
    }
    else if(newInput == 1 && (input == "\n" || input == "\r")){
        
      terminal = terminal + input;
      newInput = 0;
      terminal = terminal + "\n" + processCommand(command) + "\n" + directory + " ";
      command = "";
      gfx->setCursor(0, cursorY + 11);
      gfx->fillScreen(RGB565_BLACK); 
      gfx->print(terminal);

      Serial.print(terminal);
    }
    else if(newInput == 1 && input == "\b"){
      newInput = 0;
      if (terminal.length() > 0) {
        terminal.remove(terminal.length() - 1);
      }
      if (command.length() > 0) {
        command.remove(command.length() - 1);
      }
      gfx->setCursor(0, cursorY + 11);
      gfx->fillScreen(RGB565_BLACK); 
      gfx->print(terminal);
    }

      
    int encoderDelta = getEncoder();
    if(encoderDelta != 0){
      cursorY += encoderDelta * 13;
      gfx->setCursor(0, cursorY + 11);
      gfx->fillScreen(RGB565_BLACK);
      gfx->print(terminal);
    }

    
  }

  meshcore_loop();
  updateAudio();
  ledAnimUpdate();
  updateGPS();

  delay(1);
}