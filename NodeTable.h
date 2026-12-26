// Keeps the latest values of every node that has been heard.
#pragma once
#include "NodePacket.h"

struct Node {
  NodePacket packet;
  float    rssi;
  float    snr;
  uint8_t  channel;
  uint32_t heardMs;         // millis() when the last packet arrived
  uint32_t missed;          // Packets lost since this receiver started, from gaps in the TX counter
  bool     needsDiscovery;  // Home Assistant has not been told about this node yet
  bool     needsPublish;    // The latest values have not been sent yet
  uint32_t discoveryMs;     // millis() when discovery was sent
};

template <size_t SIZE>
class NodeTable {
public:
  size_t count() const { return used; }
  Node &operator[](size_t i) { return nodes[i]; }

  // Stores the packet and returns the index of its node.
  size_t update(const NodePacket &packet, float rssi, float snr, uint8_t channel, uint32_t nowMs) {
    size_t i = 0;
    while (i < used && nodes[i].packet.devUid != packet.devUid) i++;

    if (i == used) {
      if (used < SIZE) used++;
      else i = longestUnheard(nowMs);
      nodes[i] = Node();
      nodes[i].needsDiscovery = true;
    } else if (packet.counter > nodes[i].packet.counter) {
      nodes[i].missed += packet.counter - nodes[i].packet.counter - 1;
    }   // A counter that did not go up means that the node restarted or sent again: nothing is counted

    Node &node = nodes[i];
    node.packet = packet;
    node.rssi = rssi;
    node.snr = snr;
    node.channel = channel;
    node.heardMs = nowMs;
    node.needsPublish = true;
    return i;
  }

private:
  Node nodes[SIZE] = {};
  size_t used = 0;

  size_t longestUnheard(uint32_t nowMs) const {
    size_t oldest = 0;
    for (size_t i = 1; i < used; i++)
      if (nowMs - nodes[i].heardMs > nowMs - nodes[oldest].heardMs) oldest = i;
    return oldest;
  }
};
