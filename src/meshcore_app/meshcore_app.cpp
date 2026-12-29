#include <Arduino.h>   // needed for PlatformIO
#include <Mesh.h>
#include "meshcore_app.h"


#if defined(NRF52_PLATFORM)
  #include <InternalFileSystem.h>
#elif defined(RP2040_PLATFORM)
  #include <LittleFS.h>
#elif defined(ESP32)
  #include <LittleFS.h>
#endif

#include <helpers/ArduinoHelpers.h>
#include <helpers/StaticPoolPacketManager.h>
#include <helpers/SimpleMeshTables.h>
#include <helpers/IdentityStore.h>
#include <RTClib.h>
#include <target.h>

/* ---------------------------------- CONFIGURATION ------------------------------------- */

#define FIRMWARE_VER_TEXT   "v2 (build: 4 Feb 2025)"

#ifndef LORA_FREQ
  #define LORA_FREQ   915.0
#endif
#ifndef LORA_BW
  #define LORA_BW     250
#endif
#ifndef LORA_SF
  #define LORA_SF     10
#endif
#ifndef LORA_CR
  #define LORA_CR      5
#endif
#ifndef LORA_TX_POWER
  #define LORA_TX_POWER  20
#endif

#ifndef MAX_CONTACTS
  #define MAX_CONTACTS         100
#endif

#include <helpers/BaseChatMesh.h>

#define SEND_TIMEOUT_BASE_MILLIS          500
#define FLOOD_SEND_TIMEOUT_FACTOR         16.0f
#define DIRECT_SEND_PERHOP_FACTOR         6.0f
#define DIRECT_SEND_PERHOP_EXTRA_MILLIS   250

#define  PUBLIC_GROUP_PSK  "izOH6cXN6mrJ5e26oRXNcg=="

// Believe it or not, this std C function is busted on some platforms!
static uint32_t _atoi(const char* sp) {
  uint32_t n = 0;
  while (*sp && *sp >= '0' && *sp <= '9') {
    n *= 10;
    n += (*sp++ - '0');
  }
  return n;
}
/* -------------------------------------------------------------------------------------- */

struct NodePrefs {  // persisted to file
  float airtime_factor;
  char node_name[32];
  double node_lat, node_lon;
  float freq;
  int8_t tx_power_dbm;
  uint8_t unused[3];
};

class MyMesh : public BaseChatMesh, ContactVisitor {
  public:
    String cmd_output;   // captured output for your terminal
    uint32_t ping_tag = 0;
    uint32_t ping_sent_at = 0;
    uint32_t ping_timeout_millis = 0;
    char ping_target_name[32] = "";
    const char* getNodeName() const { return _prefs.node_name; }
  private:
    #define CLI_PRINT(x)   { Serial.print(x);   cmd_output += x; }
    #define CLI_PRINTLN(x) { Serial.println(x); cmd_output += x; cmd_output += '\n'; }
  
  FILESYSTEM* _fs;
  NodePrefs _prefs;
  uint32_t expected_ack_crc;
  ChannelDetails* _public;
  unsigned long last_msg_sent;
  ContactInfo* curr_recipient;
  char command[512+10];
  uint8_t tmp_buf[256];
  char hex_buf[512];

  const char* getTypeName(uint8_t type) const {
    if (type == ADV_TYPE_CHAT) return "Chat";
    if (type == ADV_TYPE_REPEATER) return "Repeater";
    if (type == ADV_TYPE_ROOM) return "Room";
    return "??";  // unknown
  }

  

  void loadContacts() {
    if (_fs->exists("/contacts")) {
    #if defined(RP2040_PLATFORM)
      File file = _fs->open("/contacts", "r");
    #else
      File file = _fs->open("/contacts");
    #endif
      if (file) {
        bool full = false;
        while (!full) {
          ContactInfo c;
          uint8_t pub_key[32];
          uint8_t unused;
          uint32_t reserved;

          bool success = (file.read(pub_key, 32) == 32);
          success = success && (file.read((uint8_t *) &c.name, 32) == 32);
          success = success && (file.read(&c.type, 1) == 1);
          success = success && (file.read(&c.flags, 1) == 1);
          success = success && (file.read(&unused, 1) == 1);
          success = success && (file.read((uint8_t *) &reserved, 4) == 4);
          success = success && (file.read((uint8_t *) &c.out_path_len, 1) == 1);
          success = success && (file.read((uint8_t *) &c.last_advert_timestamp, 4) == 4);
          success = success && (file.read(c.out_path, 64) == 64);
          c.gps_lat = c.gps_lon = 0;   // not yet supported

          if (!success) break;  // EOF

          c.id = mesh::Identity(pub_key);
          c.lastmod = 0;
          if (!addContact(c)) full = true;
        }
        file.close();
      }
    }
  }

  void saveContacts() {
#if defined(NRF52_PLATFORM)
    _fs->remove("/contacts");
    File file = _fs->open("/contacts", FILE_O_WRITE);
#elif defined(RP2040_PLATFORM)
    File file = _fs->open("/contacts", "w");
#else
    File file = _fs->open("/contacts", "w", true);
#endif
    if (file) {
      ContactsIterator iter = startContactsIterator();
      ContactInfo c;
      uint8_t unused = 0;
      uint32_t reserved = 0;

      while (iter.hasNext(this, c)) {
        bool success = (file.write(c.id.pub_key, 32) == 32);
        success = success && (file.write((uint8_t *) &c.name, 32) == 32);
        success = success && (file.write(&c.type, 1) == 1);
        success = success && (file.write(&c.flags, 1) == 1);
        success = success && (file.write(&unused, 1) == 1);
        success = success && (file.write((uint8_t *) &reserved, 4) == 4);
        success = success && (file.write((uint8_t *) &c.out_path_len, 1) == 1);
        success = success && (file.write((uint8_t *) &c.last_advert_timestamp, 4) == 4);
        success = success && (file.write(c.out_path, 64) == 64);

        if (!success) break;  // write failed
      }
      file.close();
    }
  }

  void setClock(uint32_t timestamp) {
    uint32_t curr = getRTCClock()->getCurrentTime();
    if (timestamp > curr) {
      getRTCClock()->setCurrentTime(timestamp);
      Serial.println("   (OK - clock set!)");
    } else {
      Serial.println("   (ERR: clock cannot go backwards)");
    }
  }

  void importCard(const char* command) {
    while (*command == ' ') command++;   // skip leading spaces
    if (memcmp(command, "meshcore://", 11) == 0) {
      command += 11;  // skip the prefix
      char *ep = strchr(command, 0);  // find end of string
      while (ep > command) {
        ep--;
        if (mesh::Utils::isHexChar(*ep)) break;  // found tail end of card
        *ep = 0;  // remove trailing spaces and other junk
      }
      int len = strlen(command);
      if (len % 2 == 0) {
        len >>= 1;  // halve, for num bytes
        if (mesh::Utils::fromHex(tmp_buf, len, command)) {
          importContact(tmp_buf, len);
          return;
        }
      }
    }
    CLI_PRINTLN("   error: invalid format");
  }

protected:
  float getAirtimeBudgetFactor() const override {
    return _prefs.airtime_factor;
  }

  int calcRxDelay(float score, uint32_t air_time) const override {
    return 0;  // disable rxdelay
  }

  bool allowPacketForward(const mesh::Packet* packet) override {
    return true;
  }

  void onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len, const uint8_t* path) override {
    // TODO: if not in favs,  prompt to add as fav(?)

    Serial.printf("ADVERT from -> %s\n", contact.name);
    Serial.printf("  type: %s\n", getTypeName(contact.type));
    Serial.print("   public key: "); mesh::Utils::printHex(Serial, contact.id.pub_key, PUB_KEY_SIZE); Serial.println();

    saveContacts();
    on_mesh_advert(contact.name, is_new);
  }

  void onContactPathUpdated(const ContactInfo& contact) override {
    Serial.printf("PATH to: %s, path_len=%d\n", contact.name, (uint32_t) contact.out_path_len);
    saveContacts();
  }

  ContactInfo* processAck(const uint8_t *data) override {
    if (memcmp(data, &expected_ack_crc, 4) == 0) {     // got an ACK from recipient
      Serial.printf("   Got ACK! (round trip: %d millis)\n", _ms->getMillis() - last_msg_sent);
      // NOTE: the same ACK can be received multiple times!
      expected_ack_crc = 0;  // reset our expected hash, now that we have received ACK
      return NULL;  // TODO: really should return ContactInfo pointer 
    }

    //uint32_t crc;
    //memcpy(&crc, data, 4);
    //MESH_DEBUG_PRINTLN("unknown ACK received: %08X (expected: %08X)", crc, expected_ack_crc);
    return NULL;
  }

  void onMessageRecv(const ContactInfo& from, mesh::Packet* pkt, uint32_t sender_timestamp, const char *text) override {
    Serial.printf("(%s) MSG -> from %s\n", pkt->isRouteDirect() ? "DIRECT" : "FLOOD", from.name);
    Serial.printf("   %s\n", text);

    if (strcmp(text, "clock sync") == 0) {  // special text command
      setClock(sender_timestamp + 1);
    }
    on_mesh_message(from.name, text, sender_timestamp);
  }

  void onCommandDataRecv(const ContactInfo& from, mesh::Packet* pkt, uint32_t sender_timestamp, const char *text) override {
  }
  void onSignedMessageRecv(const ContactInfo& from, mesh::Packet* pkt, uint32_t sender_timestamp, const uint8_t *sender_prefix, const char *text) override {
  }

  void onChannelMessageRecv(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t timestamp, const char *text) override {
    if (pkt->isRouteDirect()) {
      Serial.printf("PUBLIC CHANNEL MSG -> (Direct!)\n");
    } else {
      Serial.printf("PUBLIC CHANNEL MSG -> (Flood) hops %d\n", pkt->path_len);
    }
    Serial.printf("   %s\n", text);
    ::onChannelMessageRecv(channel, pkt, timestamp, text);
  }

  uint8_t onContactRequest(const ContactInfo& contact, uint32_t sender_timestamp, const uint8_t* data, uint8_t len, uint8_t* reply) override {
    return 0;  // unknown
  }

  void onContactResponse(const ContactInfo& contact, const uint8_t* data, uint8_t len) override {
    if (ping_tag != 0 && len >= 4) {
      uint32_t tag;
      memcpy(&tag, data, 4);
      if (tag == ping_tag) {  // reply to our pending ping
        ping_tag = 0;
        on_mesh_ping_response(ping_target_name, _ms->getMillis() - ping_sent_at);
      }
    }
  }

  uint32_t calcFloodTimeoutMillisFor(uint32_t pkt_airtime_millis) const override {
    return SEND_TIMEOUT_BASE_MILLIS + (FLOOD_SEND_TIMEOUT_FACTOR * pkt_airtime_millis);
  }
  uint32_t calcDirectTimeoutMillisFor(uint32_t pkt_airtime_millis, uint8_t path_len) const override {
    uint8_t path_hash_count = path_len & 63;
    return SEND_TIMEOUT_BASE_MILLIS + 
         ( (pkt_airtime_millis*DIRECT_SEND_PERHOP_FACTOR + DIRECT_SEND_PERHOP_EXTRA_MILLIS) * (path_hash_count + 1));
  }

  void onSendTimeout() override {
    Serial.println("   ERROR: timed out, no ACK.");
  }

  void logTx(mesh::Packet* packet, int len) override {
    Serial.printf("[mesh] TX complete len=%d route=%s\n", len,
                  packet->isRouteDirect() ? "DIRECT" : "FLOOD");
  }

  void logTxFail(mesh::Packet* packet, int len) override {
    Serial.printf("[mesh] TX failed len=%d route=%s\n", len,
                  packet->isRouteDirect() ? "DIRECT" : "FLOOD");
  }

public:
  MyMesh(mesh::Radio& radio, StdRNG& rng, mesh::RTCClock& rtc, SimpleMeshTables& tables)
     : BaseChatMesh(radio, *new ArduinoMillis(), rng, rtc, *new StaticPoolPacketManager(16), tables)
  {
    // defaults
    memset(&_prefs, 0, sizeof(_prefs));
    _prefs.airtime_factor = 1.0;
    strcpy(_prefs.node_name, "NONAME");
    _prefs.freq = LORA_FREQ;
    _prefs.tx_power_dbm = LORA_TX_POWER;

    command[0] = 0;
    curr_recipient = NULL;
  }

  float getFreqPref() const { return _prefs.freq; }
  int8_t getTxPowerPref() const { return _prefs.tx_power_dbm; }

  void begin(FILESYSTEM& fs) {
    _fs = &fs;

    BaseChatMesh::begin();

  #if defined(NRF52_PLATFORM)
    IdentityStore store(fs, "");
  #elif defined(RP2040_PLATFORM)
    IdentityStore store(fs, "/identity");
    store.begin();
  #else
    IdentityStore store(fs, "/identity");
  #endif
    if (!store.load("_main", self_id, _prefs.node_name, sizeof(_prefs.node_name))) {  // legacy: node_name was from identity file
      // Need way to get some entropy to seed RNG
      Serial.println("Press ENTER to generate key:");
      char c = 0;
      while (c != '\n') {   // wait for ENTER to be pressed
        if (Serial.available()) c = Serial.read();
      }
      ((StdRNG *)getRNG())->begin(millis());

      self_id = mesh::LocalIdentity(getRNG());  // create new random identity
      int count = 0;
      while (count < 10 && (self_id.pub_key[0] == 0x00 || self_id.pub_key[0] == 0xFF)) {  // reserved id hashes
        self_id = mesh::LocalIdentity(getRNG()); count++;
      }
      store.save("_main", self_id);
    }

    // load persisted prefs
    if (_fs->exists("/node_prefs")) {
    #if defined(RP2040_PLATFORM)
      File file = _fs->open("/node_prefs", "r");
    #else
      File file = _fs->open("/node_prefs");
    #endif
      if (file) {
        file.read((uint8_t *) &_prefs, sizeof(_prefs));
        file.close();
      }
    }

    loadContacts();
    _public = addChannel("Public", PUBLIC_GROUP_PSK); // pre-configure Andy's public channel
  }

  void savePrefs() {
    if (!_fs) {
      Serial.println("   ERROR: filesystem not mounted, prefs not saved.");
      return;
    }
    Serial.printf("[dbg] savePrefs: _fs=%p sizeof(_prefs)=%u before open\n", (void*)_fs, (unsigned)sizeof(_prefs));
    Serial.flush();
#if defined(NRF52_PLATFORM)
    _fs->remove("/node_prefs");
    File file = _fs->open("/node_prefs", FILE_O_WRITE);
#elif defined(RP2040_PLATFORM)
    File file = _fs->open("/node_prefs", "w");
#else
    File file = _fs->open("/node_prefs", "w", true);
#endif
    Serial.println("[dbg] savePrefs: after open");
    Serial.flush();
    if (file) {
      Serial.println("[dbg] savePrefs: file valid, writing");
      Serial.flush();
      file.write((const uint8_t *)&_prefs, sizeof(_prefs));
      Serial.println("[dbg] savePrefs: write done, closing");
      Serial.flush();
      file.close();
      Serial.println("[dbg] savePrefs: closed");
    } else {
      Serial.println("[dbg] savePrefs: file invalid, skip write");
    }
  }

  void showWelcome() {
    Serial.println("===== MeshCore Chat Terminal =====");
    Serial.println();
    Serial.printf("WELCOME  %s\n", _prefs.node_name);
    mesh::Utils::printHex(Serial, self_id.pub_key, PUB_KEY_SIZE);
    Serial.println();
    Serial.println("   (enter 'help' for basic commands)");
    Serial.println();
  }

  void sendSelfAdvert(int delay_millis) {
    auto pkt = createSelfAdvert(_prefs.node_name, _prefs.node_lat, _prefs.node_lon);
    if (pkt) {
      sendFlood(pkt, delay_millis);
    }
  }

  // ContactVisitor
  void onContactVisit(const ContactInfo& contact) override {
    char tmp[40];
    int32_t secs = contact.last_advert_timestamp - getRTCClock()->getCurrentTime();
    AdvertTimeHelper::formatRelativeTimeDiff(tmp, secs, false);
    char line[80];
    snprintf(line, sizeof(line), "   %s - %s", contact.name, tmp);
    CLI_PRINTLN(line);
  }

  void handleCommand(const char* command) {
    while (*command == ' ') command++;  // skip leading spaces

    if (memcmp(command, "send ", 5) == 0) {
      if (curr_recipient) {
        const char *text = &command[5];
        uint32_t est_timeout;

        int result = sendMessage(*curr_recipient, getRTCClock()->getCurrentTime(), 0, text, expected_ack_crc, est_timeout);
        if (result == MSG_SEND_FAILED) {
          CLI_PRINTLN("   ERROR: unable to send.");
        } else {
          last_msg_sent = _ms->getMillis();
          char line[48];
          snprintf(line, sizeof(line), "   (message sent - %s)", result == MSG_SEND_SENT_FLOOD ? "FLOOD" : "DIRECT");
          CLI_PRINTLN(line);
        }
      } else {
        CLI_PRINTLN("   ERROR: no recipient selected (use 'to' cmd).");
      }
    } else if (memcmp(command, "public ", 7) == 0) {  // send GroupChannel msg
      uint8_t temp[5+MAX_TEXT_LEN+32];
      uint32_t timestamp = getRTCClock()->getCurrentTime();
      memcpy(temp, &timestamp, 4);   // mostly an extra blob to help make packet_hash unique
      temp[4] = 0;  // attempt and flags

      sprintf((char *) &temp[5], "%s: %s", _prefs.node_name, &command[7]);  // <sender>: <msg>
      temp[5 + MAX_TEXT_LEN] = 0;  // truncate if too long

      int len = strlen((char *) &temp[5]);
      auto pkt = createGroupDatagram(PAYLOAD_TYPE_GRP_TXT, _public->channel, temp, 5 + len);
      if (pkt) {
        sendFlood(pkt);
        CLI_PRINTLN("   Sent.");
      } else {
        CLI_PRINTLN("   ERROR: unable to send");
      }
    } else if (memcmp(command, "list", 4) == 0) {  // show Contact list, by most recent
      int n = 0;
      if (command[4] == ' ') {  // optional param, last 'N'
        n = atoi(&command[5]);
      }
      scanRecentContacts(n, this);
    } else if (strcmp(command, "clock") == 0) {    // show current time
      uint32_t now = getRTCClock()->getCurrentTime();
      DateTime dt = DateTime(now);
      char line[48];
      snprintf(line, sizeof(line), "%02d:%02d - %d/%d/%d UTC", dt.hour(), dt.minute(), dt.day(), dt.month(), dt.year());
      CLI_PRINTLN(line);
    } else if (memcmp(command, "time ", 5) == 0) {  // set time (to epoch seconds)
      uint32_t secs = _atoi(&command[5]);
      setClock(secs);
    } else if (memcmp(command, "to ", 3) == 0) {  // set current recipient
      curr_recipient = searchContactsByPrefix(&command[3]);
      if (curr_recipient) {
        char line[48];
        snprintf(line, sizeof(line), "   Recipient %s now selected.", curr_recipient->name);
        CLI_PRINTLN(line);
      } else {
        CLI_PRINTLN("   Error: Name prefix not found.");
      }
    } else if (strcmp(command, "to") == 0) {    // show current recipient
      if (curr_recipient) {
        char line[48];
        snprintf(line, sizeof(line), "   Current: %s", curr_recipient->name);
        CLI_PRINTLN(line);
      } else {
         CLI_PRINTLN("   Err: no recipient selected");
      }
    } else if (strcmp(command, "advert flood") == 0) {
      auto pkt = createSelfAdvert(_prefs.node_name, _prefs.node_lat, _prefs.node_lon);
      if (pkt) {
        sendFlood(pkt);
        CLI_PRINTLN("   (advert sent, flood). ");
      } else {
        CLI_PRINTLN("   ERR: unable to send");
      }
    } else if (strcmp(command, "advert") == 0) {
      auto pkt = createSelfAdvert(_prefs.node_name, _prefs.node_lat, _prefs.node_lon);
      if (pkt) {
        sendZeroHop(pkt);
        CLI_PRINTLN("   (advert sent, zero hop).");
      } else {
        CLI_PRINTLN("   ERR: unable to send");
      }
    } else if (strcmp(command, "reset path") == 0) {
      if (curr_recipient) {
        resetPathTo(*curr_recipient);
        saveContacts();
        CLI_PRINTLN("   Done.");
      }
    } else if (memcmp(command, "card", 4) == 0) {
      char line[48];
      snprintf(line, sizeof(line), "Hello %s", _prefs.node_name);
      CLI_PRINTLN(line);
      auto pkt = createSelfAdvert(_prefs.node_name, _prefs.node_lat, _prefs.node_lon);
      if (pkt) {
        uint8_t len =  pkt->writeTo(tmp_buf);
        releasePacket(pkt);  // undo the obtainNewPacket()

        mesh::Utils::toHex(hex_buf, tmp_buf, len);
        CLI_PRINTLN("Your MeshCore biz card:");
        String card = String("meshcore://") + hex_buf;
        CLI_PRINTLN(card);
      } else {
        CLI_PRINTLN("  Error");
      }
    } else if (memcmp(command, "import ", 7) == 0) {
      importCard(&command[7]);
    } else if (memcmp(command, "set ", 4) == 0) {
      const char* config = &command[4];
      if (memcmp(config, "af ", 3) == 0) {
        _prefs.airtime_factor = atof(&config[3]);
        savePrefs();
        CLI_PRINTLN("  OK");
      } else if (memcmp(config, "name ", 5) == 0) {
        StrHelper::strncpy(_prefs.node_name, &config[5], sizeof(_prefs.node_name));
        savePrefs();
        CLI_PRINTLN("  OK");
      } else if (memcmp(config, "lat ", 4) == 0) {
        _prefs.node_lat = atof(&config[4]);
        savePrefs();
        CLI_PRINTLN("  OK");
      } else if (memcmp(config, "lon ", 4) == 0) {
        _prefs.node_lon = atof(&config[4]);
        savePrefs();
        CLI_PRINTLN("  OK");
      } else if (memcmp(config, "tx ", 3) == 0) {
        _prefs.tx_power_dbm = atoi(&config[3]);
        savePrefs();
        CLI_PRINTLN("  OK - reboot to apply");
      } else if (memcmp(config, "freq ", 5) == 0) {
        _prefs.freq = atof(&config[5]);
        savePrefs();
        CLI_PRINTLN("  OK - reboot to apply");
      } else {
        char line[64];
        snprintf(line, sizeof(line), "  ERROR: unknown config: %s", config);
        CLI_PRINTLN(line);
      }
    } else if (memcmp(command, "ver", 3) == 0) {
      CLI_PRINTLN(FIRMWARE_VER_TEXT);
    } else if (memcmp(command, "help", 4) == 0) {
      CLI_PRINTLN("Commands:");
      CLI_PRINTLN("   set {name|lat|lon|freq|tx|af} {value}");
      CLI_PRINTLN("   card");
      CLI_PRINTLN("   import {biz card}");
      CLI_PRINTLN("   clock");
      CLI_PRINTLN("   time <epoch-seconds>");
      CLI_PRINTLN("   list {n}");
      CLI_PRINTLN("   to <recipient name or prefix>");
      CLI_PRINTLN("   to");
      CLI_PRINTLN("   send <text>");
      CLI_PRINTLN("   advert [flood]");
      CLI_PRINTLN("   mesh readGrp <group|all>");
      CLI_PRINTLN("   reset path");
      CLI_PRINTLN("   public <text>");
    } else {
      String line = String("   ERROR: unknown command: ") + command;
      CLI_PRINTLN(line);
    }
  }

  void meshcore_loop() {
    BaseChatMesh::loop();

    int len = strlen(command);
    while (Serial.available() && len < sizeof(command)-1) {
      char c = Serial.read();
      if (c != '\n') { 
        command[len++] = c;
        command[len] = 0;
      }
      Serial.print(c);
    }
    if (len == sizeof(command)-1) {  // command buffer full
      command[sizeof(command)-1] = '\r';
    }

    if (len > 0 && command[len - 1] == '\r') {  // received complete line
      command[len - 1] = 0;  // replace newline with C string null terminator

      handleCommand(command);
      command[0] = 0;  // reset command buffer
    }
  }
};

StdRNG fast_rng;
SimpleMeshTables tables;
MyMesh the_mesh(radio_driver, fast_rng, rtc_clock, tables);

String meshcore_handle_command(const char* cmd) {
  the_mesh.cmd_output = "";
  the_mesh.handleCommand((char*)cmd);   // handleCommand expects non-const char*
  return the_mesh.cmd_output;
}

void halt() {
  while (1) ;
}

void meshcore_ping(const char* name) {
  ContactInfo* c = the_mesh.searchContactsByPrefix(name);
  if (!c) { on_mesh_ping_timeout(name); return; }
  uint32_t tag, est_timeout;
  the_mesh.sendRequest(*c, REQ_TYPE_GET_STATUS, tag, est_timeout);
  the_mesh.ping_tag = tag;
  the_mesh.ping_sent_at = millis();
  the_mesh.ping_timeout_millis = est_timeout;
  strncpy(the_mesh.ping_target_name, name, sizeof(the_mesh.ping_target_name) - 1);
  the_mesh.ping_target_name[sizeof(the_mesh.ping_target_name) - 1] = 0;
}

#include <Crypto.h>
#include <SHA256.h>
// Declared (not re-included) to avoid a duplicate-definition link error: MeshCore's
// own helpers/BaseChatMesh.cpp already includes base64.hpp and compiles its functions.
unsigned int encode_base64(const unsigned char input[], unsigned int input_length, unsigned char output[]);

ChannelDetails* join_hashtag_channel(const char* hashtag) {
  // hashtag should include the leading '#', e.g. "#test"
  SHA256 sha;
  sha.reset();
  sha.update((const uint8_t*)hashtag, strlen(hashtag));
  uint8_t digest[32];
  sha.finalize(digest, sizeof(digest));

  // first 16 bytes of the hash = the PSK, then base64-encode it since addChannel wants base64
  char psk_b64[32];
  encode_base64(digest, 16, (unsigned char*)psk_b64);  // adjust to whatever base64 lib you use
  return the_mesh.addChannel(hashtag, psk_b64);
}

#define MAX_JOINED_CHANNELS 8
ChannelDetails* joined_channels[MAX_JOINED_CHANNELS] = {0};
char joined_names[MAX_JOINED_CHANNELS][32];
int num_joined = 0;

bool meshcore_join_hashtag(const char* hashtag) {
  SHA256 sha;
  sha.reset();
  sha.update((const uint8_t*)hashtag, strlen(hashtag));
  uint8_t digest[32];
  sha.finalize(digest, sizeof(digest));

  char psk_b64[32];
  encode_base64(digest, 16, (unsigned char*)psk_b64);

  ChannelDetails* ch = the_mesh.addChannel(hashtag, psk_b64);
  if (!ch || num_joined >= MAX_JOINED_CHANNELS) return false;

  joined_channels[num_joined] = ch;
  strncpy(joined_names[num_joined], hashtag, sizeof(joined_names[0]));
  num_joined++;
  return true;
}

ChannelDetails* find_joined_channel(const char* hashtag) {
  for (int i = 0; i < num_joined; i++) {
    if (strcmp(joined_names[i], hashtag) == 0) return joined_channels[i];
  }
  return nullptr;
}

const char* meshcore_group_name(const mesh::GroupChannel& channel) {
  for (int i = 0; i < num_joined; i++) {
    if (memcmp(joined_channels[i]->channel.hash, channel.hash, sizeof(channel.hash)) == 0) {
      return joined_names[i];
    }
  }
  return "";
}

bool meshcore_send_channel_msg(const char* hashtag, const char* text) {
  ChannelDetails* ch = find_joined_channel(hashtag);
  if (!ch) return false;

  uint32_t now = the_mesh.getRTCClock()->getCurrentTime();
  return the_mesh.sendGroupMessage(now, ch->channel, the_mesh.getNodeName(), text, strlen(text));
} 

const char* meshcore_node_name() {return the_mesh.getNodeName();}

void meshcore_setup() {
  Serial.begin(115200);
  Serial.println("[mesh] setup begin");
  Serial.flush();

  board.begin();

#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.begin();
#endif

  if (!radio_init()) { halt(); }

  fast_rng.begin(radio_driver.getRngSeed());

#if defined(NRF52_PLATFORM)
  InternalFS.begin();
  the_mesh.begin(InternalFS);
#elif defined(RP2040_PLATFORM)
  LittleFS.begin();
  the_mesh.begin(LittleFS);
#elif defined(ESP32)
  bool fsMounted = LittleFS.begin(true);
  Serial.printf("[dbg] LittleFS.begin: mounted=%d total=%u used=%u\n", fsMounted, (unsigned)LittleFS.totalBytes(), (unsigned)LittleFS.usedBytes());
  Serial.println("[mesh] starting MeshCore dispatcher");
  Serial.flush();
  the_mesh.begin(LittleFS);
  Serial.println("[mesh] MeshCore dispatcher started");
#else
  #error "need to define filesystem"
#endif

  radio_driver.setParams(the_mesh.getFreqPref(), LORA_BW, LORA_SF, LORA_CR);
  radio_driver.setTxPower(the_mesh.getTxPowerPref());
  Serial.printf("[mesh] applied freq=%.3f MHz bw=%.1f kHz sf=%d cr=4/%d tx=%d dBm\n",
                (double)the_mesh.getFreqPref(), (double)LORA_BW, LORA_SF, LORA_CR,
                the_mesh.getTxPowerPref());
  Serial.flush();

  the_mesh.showWelcome();

  // send out initial Advertisement to the mesh
#if ENABLE_ADVERT_ON_BOOT == 1
  the_mesh.sendSelfAdvert(1200);   // add slight delay
#endif
}

void meshcore_loop() {
  static bool last_rx_mode = false;
  static uint32_t last_rx_count = 0;
  static uint32_t last_rx_error_count = 0;
  static uint32_t last_status = 0;

  the_mesh.loop();
  rtc_clock.tick();

  bool rx_mode = radio_driver.isInRecvMode();
  uint32_t rx_count = radio_driver.getPacketsRecv();
  uint32_t rx_error_count = radio_driver.getPacketsRecvErrors();
  uint32_t now = millis();
  if (rx_mode != last_rx_mode || rx_count != last_rx_count || rx_error_count != last_rx_error_count || now - last_status >= 10000) {
    Serial.printf("[mesh] radio state rx=%d packets=%lu errors=%lu\n",
                  rx_mode ? 1 : 0, (unsigned long)rx_count, (unsigned long)rx_error_count);
    last_rx_mode = rx_mode;
    last_rx_count = rx_count;
    last_rx_error_count = rx_error_count;
    last_status = now;
  }

  if (the_mesh.ping_tag != 0 && now - the_mesh.ping_sent_at >= the_mesh.ping_timeout_millis) {
    the_mesh.ping_tag = 0;
    on_mesh_ping_timeout(the_mesh.ping_target_name);
  }
#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.loop();
#endif
}

