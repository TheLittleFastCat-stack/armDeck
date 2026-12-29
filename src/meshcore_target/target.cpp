// src/meshcore_target/target.cpp
#include <Arduino.h>
#include <SPI.h>
#include "target.h"

SignalMasterBoard board;

// Uses the global SPI instance (shared with the TFT display and CC1101 radio - see
// main.cpp/cc1101API.cpp) instead of its own SPIClass, since a second hardware SPI
// peripheral wired to the same SCK/MOSI/MISO pins would electrically contend with it.
RADIO_CLASS radio = new Module(P_LORA_NSS, P_LORA_DIO_0, P_LORA_RESET, P_LORA_DIO_1, SPI);

WRAPPER_CLASS radio_driver(radio, board);

ESP32RTCClock fallback_clock;
AutoDiscoverRTCClock rtc_clock(fallback_clock);
SensorManager sensors;



bool radio_init() {
  Serial.printf("[mesh] radio pins NSS=%d DIO0=%d DIO1=%d RESET=%d SPI=%d/%d/%d\n",
                P_LORA_NSS, P_LORA_DIO_0, P_LORA_DIO_1, P_LORA_RESET,
                P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  Serial.flush();
  fallback_clock.begin();
  rtc_clock.begin(Wire);
  // Pass NULL, not &SPI: std_init(spi) calls spi->begin(sck,miso,mosi) again when given
  // a non-null pointer, and gfx->begin() in main.cpp's setup() already did that for this
  // same bus. A second SPIClass::begin() re-attaches the GPIO matrix routing for those
  // pins, glitching the bus and corrupting the TFT's displayed image (screen goes white)
  // even though CS stays deasserted throughout. The Module already has its SPI reference
  // bound at construction above, so the radio still uses the shared bus for transfers.
  bool initialized = radio.std_init(NULL);
  Serial.printf("[mesh] radio.std_init=%s\n", initialized ? "OK" : "FAILED");
  Serial.flush();
  return initialized;
}

mesh::LocalIdentity radio_new_identity() {
  RadioNoiseListener rng(radio);
  return mesh::LocalIdentity(&rng);
}