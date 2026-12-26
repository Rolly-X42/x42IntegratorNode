// Decodes the packet sent by the X42-Nodes LBT build.
// Plain C++ with no Arduino code, so it can be reused in other projects.
//
//   Header (packed)                      Payload 
//                                        uint8   isValid
//   uint8   msg        0x08              uint8   battery      %
//   uint8   dev_Type   0x01              float   level        %
//   uint8   databytes  14                float   temperature  degrees C
//   uint32  dev_UID                      uint32  TX counter
//
// All values are little-endian. 
//
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string.h>

constexpr size_t   NODE_PAYLOAD_SIZE = 14;
constexpr uint32_t NODE_MSG_TYPE = 0x08;    // The only message that is decoded
constexpr uint32_t NODE_DEV_TYPE = 0x01;    // The only device type that is accepted

struct NodePacket {
  uint32_t msgType;
  uint32_t devType;
  uint32_t devUid;
  bool     sensorValid;
  uint8_t  battery;
  float    level;
  float    temperature;
  uint32_t counter;
};

enum class ParseResult { Ok, WrongLength, WrongMsgType, WrongDevType, WrongDataBytes };

inline uint32_t readLE(const uint8_t *p, size_t size) {
  uint32_t value = 0;
  for (size_t i = 0; i < size; i++) value |= (uint32_t)p[i] << (8 * i);
  return value;
}

inline float readFloatLE(const uint8_t *p) {
  uint32_t raw = readLE(p, 4);
  float value;
  memcpy(&value, &raw, sizeof(value));
  return value;
}

inline ParseResult parseNodePacket(const uint8_t *data, size_t length, NodePacket &out) {
  if (length != 7 + NODE_PAYLOAD_SIZE) 
    return ParseResult::WrongLength;

  const uint8_t *p = data;
  out.msgType = readLE(p, 1);  p += 1;
  out.devType = readLE(p, 1);  p += 1;
  if (out.msgType != NODE_MSG_TYPE) return ParseResult::WrongMsgType;
  if (out.devType != NODE_DEV_TYPE) return ParseResult::WrongDevType;
  if (*p++ != NODE_PAYLOAD_SIZE) return ParseResult::WrongDataBytes;
  out.devUid = readLE(p, 4);          p += 4;

  out.sensorValid = p[0] != 0;
  out.battery     = p[1];
  out.level       = readFloatLE(p + 2);
  out.temperature = readFloatLE(p + 6);
  out.counter     = readLE(p + 10, 4);
  return ParseResult::Ok;
}
