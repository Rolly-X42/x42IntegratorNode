// WiFi, MQTT and Home Assistant discovery.
//
// Topics:
//   <MQTT_TOPIC>/<receiver id>/status            online / offline (retained)
//   <MQTT_TOPIC>/<receiver id>/<node id>/state   latest values as JSON
#pragma once
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <esp_mac.h>
#include "config.h"
#include "NodeTable.h"

#ifndef RECEIVER_ID
#define RECEIVER_ID ""        // For a config.h from before this setting
#endif

class MqttPublisher {
public:
  void begin() {
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_STA);    // From the chip, WiFi.macAddress() can still be zero here
    snprintf(boardId, sizeof(boardId), "%02x%02x%02x", mac[3], mac[4], mac[5]);
    receiverId = strlen(RECEIVER_ID) ? cleanId(RECEIVER_ID) : String(boardId);
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    mqtt.setServer(MQTT_HOST, MQTT_PORT);
    mqtt.setBufferSize(4096);       // The discovery message of one node is about 3 kB
    mqtt.setSocketTimeout(20);      // A busy public broker can take many seconds to answer
    mqtt.setKeepAlive(60);
  }

  bool wifiConnected() { return WiFi.status() == WL_CONNECTED; }
  bool mqttConnected() { return mqtt.connected(); }

  // Call from loop(). Sends one message at most, to keep the button and display responsive.
  template <size_t SIZE>
  void run(NodeTable<SIZE> &nodes) {
    if (wifiConnected() != wifiWasConnected) {
      wifiWasConnected = !wifiWasConnected;
      if (wifiWasConnected) Serial.printf("WiFi: connected, address %s\n", WiFi.localIP().toString().c_str());
      else Serial.println("WiFi: connection lost");
    }
    if (!wifiConnected()) return;
    if (!mqtt.connected()) {
      if (triedBefore && millis() - lastTryMs < 10000) return;
      bool ok = connect();
      triedBefore = true;
      lastTryMs = millis();
      if (!ok) return;
      for (size_t i = 0; i < nodes.count(); i++) nodes[i].needsDiscovery = true;
    }
    mqtt.loop();

    for (size_t i = 0; i < nodes.count(); i++) {
      Node &node = nodes[i];
#if HA_DISCOVERY
      if (node.needsDiscovery) {
        if (publishDiscovery(node)) {
          node.needsDiscovery = false;
          node.discoveryMs = millis();
        }
        return;
      }
      // Home Assistant only reads the values after it has set up the node
      if (node.needsPublish && millis() - node.discoveryMs < 2000) continue;
#endif
      if (node.needsPublish) {
        if (publishState(node)) node.needsPublish = false;
        return;
      }
    }
  }

private:
  WiFiClient wifi;
  PubSubClient mqtt{wifi};
  char boardId[7] = "";       // Last 3 bytes of the MAC address
  String receiverId;          // RECEIVER_ID, or the board ID if that is empty
  bool wifiWasConnected = false;
  bool triedBefore = false;
  uint32_t lastTryMs = 0;

  String baseTopic() { return String(MQTT_TOPIC "/") + receiverId; }
  String stateTopic(const Node &node) { return baseTopic() + "/" + nodeId(node) + "/state"; }

  // Topics and Home Assistant IDs may only hold letters, digits, - and _
  static String cleanId(const char *text) {
    String id;
    for (; *text; text++) id += (isalnum((unsigned char)*text) || *text == '-') ? *text : '_';
    return id;
  }

  static String nodeId(const Node &node) {
    char id[9];
    snprintf(id, sizeof(id), "%08lx", (unsigned long)node.packet.devUid);
    return id;
  }

  // Connects in separate steps, so that the Serial Monitor shows which one fails
  bool connect() {
    IPAddress address;
    if (WiFi.hostByName(MQTT_HOST, address) != 1) {
      Serial.println("MQTT: failed, could not find the address of " MQTT_HOST " (DNS)");
      return false;
    }
    Serial.printf("MQTT: connecting to %s (%s) port %d\n", MQTT_HOST, address.toString().c_str(), MQTT_PORT);
    uint32_t startMs = millis();
    wifi.stop();
    if (!wifi.connect(address, MQTT_PORT, 10000)) {
      Serial.printf("MQTT: failed, no connection to the broker after %lu ms\n", (unsigned long)(millis() - startMs));
      return false;
    }
    Serial.printf("MQTT: broker reached after %lu ms, logging in\n", (unsigned long)(millis() - startMs));

    // Always from the MAC address: two clients with the same ID would disconnect each other
    String clientId = String("loranode-") + boardId;
    String status = baseTopic() + "/status";
    const char *user = strlen(MQTT_USER) ? MQTT_USER : nullptr;
    const char *password = strlen(MQTT_USER) ? MQTT_PASSWORD : nullptr;
    // The broker sends "offline" for us if the connection is lost
    if (!mqtt.connect(clientId.c_str(), user, password, status.c_str(), 0, true, "offline")) {
      Serial.printf("MQTT: failed after %lu ms, code %d%s\n", (unsigned long)(millis() - startMs), mqtt.state(),
                    mqtt.state() == MQTT_CONNECTION_TIMEOUT ? ", the broker did not answer" : "");
      return false;
    }
    mqtt.publish(status.c_str(), "online", true);
    Serial.printf("MQTT: connected, topics start with %s\n", baseTopic().c_str());
    return true;
  }

  bool send(const String &topic, JsonDocument &doc, bool retained) {
    String json;
    serializeJson(doc, json);
    bool ok = mqtt.publish(topic.c_str(), (const uint8_t *)json.c_str(), json.length(), retained);
    if (!ok) Serial.printf("MQTT: could not send %u bytes to %s\n", (unsigned)json.length(), topic.c_str());
    return ok;
  }

  static void addDecimal(JsonDocument &doc, const char *key, float value, bool valid, int decimals) {
    if (valid && isfinite(value)) doc[key] = serialized(String(value, decimals));
    else doc[key] = nullptr;    // Shown as "unknown" in Home Assistant
  }

  bool publishState(const Node &node) {
    const NodePacket &p = node.packet;
    JsonDocument doc;
    doc["node"]    = nodeId(node);
    doc["type"]    = p.devType;
    doc["valid"]   = p.sensorValid;
    addDecimal(doc, "level", p.level, p.sensorValid, 2);
    addDecimal(doc, "temperature", p.temperature, p.sensorValid, 2);
    doc["battery"] = p.battery;
    doc["counter"] = p.counter;
    doc["missed"]  = node.missed;
    addDecimal(doc, "rssi", node.rssi, true, 0);
    addDecimal(doc, "snr", node.snr, true, 1);
    doc["channel"] = node.channel;
    return send(stateTopic(node), doc, false);
  }

#if HA_DISCOVERY
  void addEntity(JsonObject all, const Node &node, const char *key, const char *name, const char *unit,
                 const char *deviceClass, const char *stateClass, bool diagnostic) {
    JsonObject e = all[key].to<JsonObject>();
    e["p"]            = "sensor";
    e["name"]         = name;
    e["unique_id"]    = String("loranode_") + receiverId + "_" + nodeId(node) + "_" + key;
    e["state_topic"]  = stateTopic(node);
    e["value_template"] = String("{{ value_json.") + key + " }}";
    e["availability_topic"] = baseTopic() + "/status";
    e["expire_after"] = NODE_INTERVAL_S * 7 / 2;
    if (unit)        e["unit_of_measurement"] = unit;
    if (deviceClass) e["device_class"] = deviceClass;
    if (stateClass)  e["state_class"] = stateClass;
    if (diagnostic)  e["entity_category"] = "diagnostic";
  }

  // Tells Home Assistant to create a device with these entities. Retained, so that it is
  // still there after Home Assistant restarts.
  bool publishDiscovery(const Node &node) {
    String id = String("loranode_") + receiverId + "_" + nodeId(node);
    JsonDocument doc;
    doc["dev"]["ids"]  = id;
    doc["dev"]["name"] = "LoRa node " + nodeId(node);
    doc["o"]["name"]   = "LoraNodeReceiver";
    JsonObject all = doc["cmps"].to<JsonObject>();
    addEntity(all, node, "level",       "Level",           "%",   nullptr,           "measurement",      false);
    addEntity(all, node, "temperature", "Temperature",     "°C",  "temperature",     "measurement",      false);
    addEntity(all, node, "battery",     "Battery",         "%",   "battery",         "measurement",      false);
    addEntity(all, node, "rssi",        "Signal strength", "dBm", "signal_strength", "measurement",      true);
    addEntity(all, node, "snr",         "Signal to noise", "dB",  nullptr,           "measurement",      true);
    addEntity(all, node, "missed",      "Missed packets",  nullptr, nullptr,         "total_increasing", true);
    addEntity(all, node, "valid",       "Sensor problem",  nullptr, "problem",       nullptr,            true);
    all["valid"]["p"] = "binary_sensor";
    all["valid"]["value_template"] = "{{ 'OFF' if value_json.valid else 'ON' }}";
    return send(String(HA_DISCOVERY_PREFIX "/device/") + id + "/config", doc, true);
  }
#endif
};
