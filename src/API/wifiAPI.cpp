#include "wifiAPI.h"

#include "utils/utils.h"

#include <Network.h>
#include <WiFi.h>
#include <HTTPClient.h>
//#include <esp_now.h>
#include <LittleFS.h>
#include <esp_wifi.h>
#include <vector>
#include <libssh_esp32.h>

extern "C" {
    #include <libssh/libssh.h>
}

#define newLed 5

esp_err_t result;

const char* ssid = "";
const char* pass = "";

int networks = 0;

String sendStatus = "";

String modeWiFi(String mode){

  if(mode == "sta"){WiFi.mode(WIFI_STA);}
  else if(mode == "ap"){WiFi.mode(WIFI_AP);}
  else if(mode == "staap"){WiFi.mode(WIFI_AP_STA);}
  else if(mode == "off"){WiFi.mode(WIFI_OFF);}
  else {return "invalid";}

  return mode;
}

extern String updateSSID;
extern String updatePASS;

String connectWiFI(String ssid = updateSSID, String pass = updatePASS, String timeout = "20000"){

  WiFi.begin(ssid, pass);
  int c = 0;
  int maxWait = timeout.toInt();
  while (WiFi.status() != WL_CONNECTED) {
    delay(1);
    c++;
    if(c >= maxWait){return "timeout";}
  }

  return ssid;

}

void disconnectWiFI(){
  
  WiFi.disconnect(); 

}

void startAccessPoint(String name, String pass){
  WiFi.softAP(name, pass);
}

String httpsConnect(String address){
  HTTPClient http;

  http.begin(address);
  int code = http.GET();

  String response = "";
  if (code > 0) {
    response += "1\n";
    response += String(code) + "\n";
    response += http.getString() + "\n";
  } else {
    return "0";
  }

  http.end();
  return response;
}


// Scan through ESP-IDF directly: Arduino's scanNetworks() hides the
// esp_wifi_scan_get_ap_records() error and just reports 0 networks.
static std::vector<wifi_ap_record_t> scanRecords;

String scanSSID(){

  WiFi.mode(WIFI_STA);

  String ssids = "";

  networks = WiFi.scanNetworks();

  for(int i = 0; i < networks; i++){
    ssids += "\n" + WiFi.SSID(i) + "\n";
    
  }
  return ssids;
}

String getRSSID(String network){

  for(int i = 0; i < networks; i ++){
    if(WiFi.SSID(i) == network){return (String)WiFi.RSSI(i);}
  }

  return "network not found";
}

String getBSSID(String network){

  for(int i = 0; i < networks; i ++){
    if(WiFi.SSID(i) == network){return WiFi.BSSIDstr(i);}
  }

  return "network not found";
}

String getChannel(String network){

  for(int i = 0; i < networks; i ++){
    if(WiFi.SSID(i) == network){return (String)WiFi.channel(i);}
  }

  return "network not found";
}

String getMac(){
  return WiFi.macAddress();
}


// Callback when data is sent
/*void onSent(const esp_now_send_info_t *tx_info, esp_now_send_status_t status) {

  Serial.print("Send Status: ");
  Serial.println(status == ESP_NOW_SEND_SUCCESS ? "Success" : "Fail");
  sendStatus = (ESP_NOW_SEND_SUCCESS ? "Success" : "Fail");
}

// Callback when data is received
void onReceive(const esp_now_recv_info_t *esp_now_info, const uint8_t *incomingData, int len) {
  String incomingMessage = String((char*)incomingData);

  PCF8574write(newLed, 1);

  writeFile("/data/nowLogs", String(incomingMessage) + "\n");
}

String nowBegin(){
  WiFi.mode(WIFI_STA);

  // Initialize ESP-NOW
  if(esp_now_init() != ESP_OK){
    Serial.println("ESP-NOW init failed!");
    return "ESP-NOW init failed";
  }

  // Register callbacks
  esp_now_register_send_cb(onSent);
  esp_now_register_recv_cb(onReceive);

  // Register the peer (the other ESP32)


  String macAddress = " ";
  macAddress = WiFi.macAddress();
  return (String)macAddress;
}

String nowSend(String contact, String msg){

  int contactIndex = contact.toInt();
  String content = "";
  File dataFile = LittleFS.open("/data/contacts.txt");
  if(!dataFile){
    return "contacts file error";
  }

  while(dataFile.available()){
    content += (char)dataFile.read();
  }
  dataFile.close();

  std::vector<String> tokens = splitString(content, '\n');
  if(contactIndex < 0 || contactIndex >= (int)tokens.size()){
    return "invalid contact index";
  }

  tokens[contactIndex].trim();
  uint8_t mac[6];

  if(sscanf(tokens[contactIndex].c_str(),
             "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
             &mac[0], &mac[1], &mac[2],
             &mac[3], &mac[4], &mac[5]) != 6){
    return "invalid contact MAC";
  }

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, mac, sizeof(mac));
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if(esp_now_is_peer_exist(mac)){
    esp_now_del_peer(mac);
  }
  if(esp_now_add_peer(&peerInfo) != ESP_OK){
    return "failed to add contact";
  }

  esp_now_send(peerInfo.peer_addr, (uint8_t *)msg.c_str(), msg.length() + 1);

  return sendStatus;
}

String nowRead(){
  PCF8574write(newLed, 0);

  String content = "";
  File dataFile = LittleFS.open("/data/nowLogs");
  if(!dataFile){
    return "contacts file error";
  }

  while(dataFile.available()){
    content += (char)dataFile.read();
  }
  dataFile.close();

  return content;

}
*/

void sshBgin(){
  libssh_begin(); 
}

const char* ssh_host = ""; // IP adresa vašeho PC
int ssh_port = 22;
const char* ssh_user = ""; // Vaše přihlašovací jméno na PC
const char* ssh_pass = "";      // Vaše heslo na PC

int rc;
ssh_session my_ssh_session = NULL;  // NULL = not connected


String connectSsh(String host, String user, String pass){

  if(my_ssh_session != NULL){return "already connected, use ssh kill first";}

  ssh_host = host.c_str(); // IP adresa vašeho PC
  ssh_port = 22;
  ssh_user = user.c_str(); // Vaše přihlašovací jméno na PC
  ssh_pass = pass.c_str();      // Vaše heslo na PC

  Serial.println("Inicializace SSH relace...");

  my_ssh_session = ssh_new();
    
  if (my_ssh_session == NULL) {
    Serial.println("Chyba: Nelze vytvořit SSH relaci.");
    return "Error cannot create session";
  }

  // Nastavení parametrů spojení
  ssh_options_set(my_ssh_session, SSH_OPTIONS_HOST, ssh_host);
  ssh_options_set(my_ssh_session, SSH_OPTIONS_PORT, &ssh_port);
  ssh_options_set(my_ssh_session, SSH_OPTIONS_USER, ssh_user);

    // Pokus o připojení k PC
  Serial.print("Připojování k serveru ");   Serial.println(ssh_host);
  rc = ssh_connect(my_ssh_session);
  if (rc != SSH_OK) {
    // read the error before ssh_free(), the session is gone afterwards
    String err = ssh_get_error(my_ssh_session);
    Serial.print("Chyba připojení: ");
    Serial.println(err);
    ssh_free(my_ssh_session);
    my_ssh_session = NULL;
    return "Error connecting: " + err;
  }
  Serial.println("SSH Spojení navázáno.");

    // Autentizace heslem
  rc = ssh_userauth_password(my_ssh_session, NULL, ssh_pass);
  if (rc != SSH_AUTH_SUCCESS) {
    Serial.print("Chyba autentizace: ");
    Serial.println(ssh_get_error(my_ssh_session));
    ssh_disconnect(my_ssh_session);
    ssh_free(my_ssh_session);
    my_ssh_session = NULL;
    return "Wrong password";
  }
  Serial.println("Uživatel úspěšně ověřen.");

  return "connected to " + host;
}

String commandSsh(String cmd){
  if(my_ssh_session == NULL){return "not connected, use ssh connect";}

  // libssh allows only one command per channel, so every command gets a new one
  ssh_channel channel = ssh_channel_new(my_ssh_session);
  if (channel == NULL) {
    return "Error opening channel";
  }

  rc = ssh_channel_open_session(channel);
  if (rc != SSH_OK) {
    ssh_channel_free(channel);
    return "Error opening session";
  }

  // Spuštění příkazu na PC (Upravte dle OS vašeho PC)
  // Pro Windows např: "echo Ahoj z ESP32" | Pro Linux např: "whoami" alebo "uname -a"
  const char* command = cmd.c_str();
  Serial.print("Spouštím příkaz: "); Serial.println(command);
    
  String response = "";
  rc = ssh_channel_request_exec(channel, command);
  if(rc != SSH_OK){
    Serial.println("Chyba při provádění příkazu.");
    response = "Error executing command";
  } 
  else{
    // Přečtení odpovědi z PC
    char buffer[256];
    int nbytes = ssh_channel_read(channel, buffer, sizeof(buffer) - 1, 0);
    while(nbytes > 0){
      buffer[nbytes] = '\0';
      Serial.print("Odpověď z PC: ");
      Serial.println(buffer);
      response += buffer;
      nbytes = ssh_channel_read(channel, buffer, sizeof(buffer) - 1, 0);
    }
  }

  // Uzavření kanálu, relace zůstává otevřená pro další příkazy
  ssh_channel_send_eof(channel);
  ssh_channel_close(channel);
  ssh_channel_free(channel);

  return response;
}

String quitSessionSsh(){
  if(my_ssh_session == NULL){return "not connected";}

  // Vyčištění a uzavření spojení
  ssh_disconnect(my_ssh_session);
  ssh_free(my_ssh_session);
  my_ssh_session = NULL;
  Serial.println("SSH relace ukončena.");
  return "Session ended";
}