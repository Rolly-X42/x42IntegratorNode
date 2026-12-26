// Decides which nodes are accepted: all of them (promiscuous), or only the ones that are
// in ALLOWED_NODES (config.h) or were learned.
//
// Learned nodes are kept in flash and survive a power cycle. The flash is written only when
// a node is learned that is not in either table yet, never for each packet, so wear is not a concern.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "config.h"

// Defaults for a config.h from before the node filter
#ifndef PROMISCUOUS
#define PROMISCUOUS   true
const uint32_t ALLOWED_NODES[] = {};
#endif
#ifndef LEARN_MINUTES
#define LEARN_MINUTES 10
#endif
#ifndef MAX_LEARNED
#define MAX_LEARNED   32
#endif

enum class LearnResult { Learned, AlreadyKnown, TableFull, FlashError };

class NodeFilter {
public:
  void begin(Preferences &store) {
    preferences = &store;
    // A longer table, from a build with a larger MAX_LEARNED, is not read
    count = preferences->getBytes("nodes", learned, sizeof(learned)) / sizeof(learned[0]);
  }

  size_t learnedCount() const { return count; }

  bool accepts(uint32_t devUid) const { return PROMISCUOUS || isKnown(devUid); }

  LearnResult learn(uint32_t devUid) {
    if (isKnown(devUid)) return LearnResult::AlreadyKnown;
    if (count >= MAX_LEARNED) return LearnResult::TableFull;
    learned[count] = devUid;
    size_t size = (count + 1) * sizeof(learned[0]);
    if (preferences->putBytes("nodes", learned, size) != size) return LearnResult::FlashError;
    count++;
    return LearnResult::Learned;
  }

  void forgetLearned() {
    if (count > 0) preferences->remove("nodes");
    count = 0;
  }

  void startLearning() { learning = true; startedMs = millis(); }
  void stopLearning()  { learning = false; }

  bool isLearning() {
    if (learning && millis() - startedMs >= LEARN_MINUTES * 60000UL) learning = false;
    return learning;
  }

  uint32_t minutesLeft() const { return LEARN_MINUTES - (millis() - startedMs) / 60000UL; }

private:
  Preferences *preferences = nullptr;
  uint32_t learned[MAX_LEARNED] = {};
  size_t   count = 0;
  bool     learning = false;
  uint32_t startedMs = 0;

  bool isKnown(uint32_t devUid) const {
    for (uint32_t id : ALLOWED_NODES)
      if (id == devUid) return true;
    for (size_t i = 0; i < count; i++)
      if (learned[i] == devUid) return true;
    return false;
  }
};
