#pragma once
#include <Arduino.h>
#include <Mesh.h>

namespace mesh {
  class GroupChannel;
  class Packet;
}

void onChannelMessageRecv(const mesh::GroupChannel& channel, mesh::Packet* pkt, uint32_t timestamp, const char *text);
const char* meshcore_group_name(const mesh::GroupChannel& channel);

void meshcore_setup();
void meshcore_loop();
String meshcore_handle_command(const char* cmd);   // new

void on_mesh_message(const char* sender_name, const char* text, uint32_t timestamp);
void on_mesh_advert(const char* sender_name, bool is_new);

void meshcore_ping(const char* name);                                 // you call this to start a ping
void on_mesh_ping_response(const char* name, uint32_t round_trip_ms); // fires on reply
void on_mesh_ping_timeout(const char* name);   

bool meshcore_join_hashtag(const char* hashtag);   
bool meshcore_send_channel_msg(const char* hashtag, const char* text);

const char* meshcore_node_name();