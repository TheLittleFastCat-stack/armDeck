#ifndef WIFIAPI_H
#define WIFIAPI_H

#include <Arduino.h>

String modeWiFi(String mode);
String connectWiFI(String ssid, String pass, String timeout);
void disconnectWiFI();
void startAccessPoint(String name, String pass);
String httpsConnect(String address);
String scanSSID();
String getRSSID(String network);
String getBSSID(String network);
String getChannel(String network);
String nowBegin();
String nowSend(String contact, String msg);
String nowRead();
String getMac();
void sshBgin();
String connectSsh(String host, String user, String pass);
String commandSsh(String cmd);
String quitSessionSsh();

#endif