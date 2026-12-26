// X42 LoRa node receiver for the Heltec WiFi LoRa 32 V3
//
// Receives the packets of the listen-before-talk nodes, shows them on the display
// and sends them to an MQTT broker, for example for Home Assistant.
// Change the settings in config.h. See README.md for the setup.
//
// USER (PRG) button, acts when it is released:
//   short press     next node
//   held for  2 s   switch LoRa channel
//   held for  6 s   start or stop learning nodes
//   held for 12 s   forget all learned nodes
//
// Libraries: RadioLib 8, U8g2, PubSubClient, ArduinoJson 7

#include <Preferences.h>
#include <U8g2lib.h>
#include <Wire.h>
#include "config.h"
#include "Button.h"
#include "LoRaReceiver.h"
#include "MqttPublisher.h"
#include "NodeFilter.h"
#include "NodePacket.h"
#include "NodeTable.h"

const uint8_t  BUTTON_PIN = 0;
const uint32_t HOLD_CHANNEL_MS = 2000;
const uint32_t HOLD_LEARN_MS   = 6000;
const uint32_t HOLD_FORGET_MS  = 12000;

U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(U8G2_R0, RST_OLED, SCL_OLED, SDA_OLED);
LoRaReceiver receiver;
MqttPublisher publisher;
NodeTable<MAX_NODES> nodes;
Preferences preferences;
NodeFilter filter;
Button button;

uint8_t  channel;
size_t   shownNode = 0;
uint32_t lastActivityMs = 0;
bool     displayOn = true;

void wakeDisplay() {
  lastActivityMs = millis();
  if (!displayOn) {
    display.setPowerSave(0);
    displayOn = true;
  }
}

void learnNode(uint32_t devUid) {
  switch (filter.learn(devUid)) {
    case LearnResult::Learned:
      Serial.printf("Learned node 0x%08lX, %u of %u\n", (unsigned long)devUid, (unsigned)filter.learnedCount(), MAX_LEARNED);
      break;
    case LearnResult::TableFull:
      Serial.printf("Node 0x%08lX not learned: the table is full\n", (unsigned long)devUid);
      break;
    case LearnResult::FlashError:
      Serial.printf("Node 0x%08lX not learned: could not write to flash\n", (unsigned long)devUid);
      break;
    case LearnResult::AlreadyKnown:
      break;
  }
}

void printPacket(const RawPacket &raw) {
  Serial.printf("\nReceived %u bytes on channel %u, RSSI %.0f dBm, SNR %.1f dB%s\n", (unsigned)raw.length,
                raw.channel, raw.rssi, raw.snr, raw.crcOk ? "" : ", CRC ERROR");
  for (size_t i = 0; i < min(raw.length, sizeof(raw.data)); i++) Serial.printf("%02X ", raw.data[i]);
  Serial.println();
}

void handlePacket(const RawPacket &raw) {
  printPacket(raw);
  if (!raw.crcOk) return;

  NodePacket p;
  switch (parseNodePacket(raw.data, raw.length, p)) {
    case ParseResult::WrongLength:
      Serial.println("Ignored: not the length of an X42-node packet");
      return;
    case ParseResult::WrongMsgType:
      Serial.printf("Ignored: msg is 0x%02lx, not 0x%02lx\n", (unsigned long)p.msgType, (unsigned long)NODE_MSG_TYPE);
      return;
    case ParseResult::WrongDevType:
      Serial.printf("Ignored: dev_Type is 0x%02lx, not 0x%02lx\n", (unsigned long)p.devType, (unsigned long)NODE_DEV_TYPE);
      return;
    case ParseResult::WrongDataBytes:
      Serial.println("Ignored: databytes is not 14");
      return;
    case ParseResult::Ok:
      break;
  }

  Serial.printf("Node %08lx  type %lu  msg %lu\n", (unsigned long)p.devUid, (unsigned long)p.devType,
                (unsigned long)p.msgType);
  Serial.printf("Level %.2f %%  temperature %.2f C  battery %u %%  counter %lu  sensor %s\n", p.level, p.temperature,
                p.battery, (unsigned long)p.counter, p.sensorValid ? "ok" : "NOT VALID");

  if (filter.isLearning()) learnNode(p.devUid);
  if (!filter.accepts(p.devUid)) {
    Serial.printf("Ignored: node 0x%08lX is not in the node table\n", (unsigned long)p.devUid);
    return;
  }

  shownNode = nodes.update(p, raw.rssi, raw.snr, raw.channel, raw.heardMs);
  wakeDisplay();
}

uint8_t otherChannel() { return (channel == LORA_CHANNEL) ? LORA_CHANNEL_ALT : LORA_CHANNEL; }

void handleButton() {
  uint32_t heldMs;
  if (button.heldMs() >= HOLD_CHANNEL_MS) wakeDisplay();    // To show what releasing it will do
  if (!button.released(heldMs)) return;

  if (heldMs >= HOLD_FORGET_MS) {
    filter.stopLearning();
    filter.forgetLearned();
    Serial.println("Forgot all learned nodes");
  } else if (heldMs >= HOLD_LEARN_MS) {
    if (filter.isLearning()) {
      filter.stopLearning();
      Serial.println("Learning stopped");
    } else {
      filter.startLearning();
      Serial.printf("Learning every node heard in the next %u minutes\n", LEARN_MINUTES);
    }
  } else if (heldMs >= HOLD_CHANNEL_MS) {
    channel = otherChannel();
    preferences.putUChar("channel", channel);
    receiver.setChannel(channel);
    Serial.printf("Listening on channel %u\n", channel);
  } else if (displayOn && nodes.count() > 0) {              // The first press only switches the display on
    shownNode = (shownNode + 1) % nodes.count();
  }
  wakeDisplay();
}

void drawHoldHint(uint32_t heldMs) {
  display.clearBuffer();
  display.setFont(u8g2_font_6x10_tf);
  display.drawStr(0, 20, "Release button to:");
  display.setCursor(0, 40);
  if (heldMs >= HOLD_FORGET_MS)     display.print("FORGET learned nodes");
  else if (heldMs >= HOLD_LEARN_MS) display.print(filter.isLearning() ? "Stop learning" : "Learn nodes");
  else                              display.printf("Switch to channel %u", otherChannel());
  display.sendBuffer();
}

void drawDisplay() {
  static uint32_t lastDrawMs = 0;
  if (!displayOn) return;
  if (DISPLAY_OFF_MIN > 0 && millis() - lastActivityMs > DISPLAY_OFF_MIN * 60000UL) {
    display.setPowerSave(1);
    displayOn = false;
    return;
  }
  if (millis() - lastDrawMs < 250) return;
  lastDrawMs = millis();

  uint32_t heldMs = button.heldMs();
  if (heldMs >= HOLD_CHANNEL_MS) {
    drawHoldHint(heldMs);
    return;
  }

  display.clearBuffer();
  display.setFont(u8g2_font_6x10_tf);
  display.setCursor(0, 8);
  if (filter.isLearning()) display.printf("CH%u LEARN %lum", channel, (unsigned long)filter.minutesLeft());
  else display.printf("CH%u  %s %s", channel, publisher.wifiConnected() ? "WiFi" : "----",
                      publisher.mqttConnected() ? "MQTT" : "----");
  if (nodes.count() > 0) {
    char page[24];
    snprintf(page, sizeof(page), "%u/%u", (unsigned)shownNode + 1, (unsigned)nodes.count());
    display.drawStr(128 - display.getStrWidth(page), 8, page);
  }
  display.drawHLine(0, 10, 128);

  if (nodes.count() == 0) {
    display.drawStr(0, 36, "Waiting for a node...");
  } else {
    const Node &node = nodes[shownNode];
    const NodePacket &p = node.packet;
    display.setCursor(0, 21);
    display.printf("Node %08lx", (unsigned long)p.devUid);
    if (p.sensorValid) {
      display.setFont(u8g2_font_7x13B_tf);
      display.setCursor(0, 36);
      display.printf("%.1f%%  %.1f\xb0" "C", p.level, p.temperature);
      display.setFont(u8g2_font_6x10_tf);
    } else {
      display.drawStr(0, 35, "Sensor not valid");
    }
    display.setCursor(0, 49);
    display.printf("Bat %u%% Missed %lu", p.battery, (unsigned long)node.missed);
    uint32_t age = (millis() - node.heardMs) / 1000;
    display.setCursor(0, 62);
    display.printf("%.0fdBm %.0fdB ", node.rssi, node.snr);
    if (age < 120)       display.printf("%lus", (unsigned long)age);
    else if (age < 7200) display.printf("%lum", (unsigned long)(age / 60));
    else                 display.printf("%luh", (unsigned long)(age / 3600));
  }
  display.sendBuffer();
}

void setup() {
  Serial.begin(115200);
  button.begin(BUTTON_PIN);
  pinMode(Vext, OUTPUT);
  digitalWrite(Vext, LOW);      // Switches the display supply on
  delay(50);
  display.begin();

  preferences.begin("loranode");
  channel = preferences.getUChar("channel", LORA_CHANNEL);
  if (channel != LORA_CHANNEL && channel != LORA_CHANNEL_ALT) channel = LORA_CHANNEL;
  filter.begin(preferences);

  int16_t error;
  while ((error = receiver.begin(channel)) != 0) {
    Serial.printf("LoRa radio failed, code %d\n", error);
    display.clearBuffer();
    display.setFont(u8g2_font_6x10_tf);
    display.setCursor(0, 36);
    display.printf("Radio error %d", error);
    display.sendBuffer();
    delay(5000);
  }
  Serial.printf("\nListening on channel %u, accepting %s, %u learned\n", channel,
                PROMISCUOUS ? "all nodes" : "only nodes in the table", (unsigned)filter.learnedCount());
  publisher.begin();
  lastActivityMs = millis();
}

void loop() {
  RawPacket raw;
  while (receiver.receive(raw)) handlePacket(raw);
  handleButton();
  drawDisplay();
  publisher.run(nodes);
  delay(5);
}
