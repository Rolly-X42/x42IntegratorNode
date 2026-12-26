// Settings for the X42 LoRa node receiver. This is the only file you normally need to edit.
#pragma once

// ---- WiFi ----
#define WIFI_SSID           "your-wifi"
#define WIFI_PASSWORD       "your-password"

// ---- MQTT ----
// test.mosquitto.org or broker.hivemq.com are public test brokers: anyone can read, and fake, what is sent there.
// Use it for testing only, then put the address of your own broker here.
#define MQTT_HOST           "broker.hivemq.com"
#define MQTT_PORT           1883
#define MQTT_USER           ""          // Leave empty if the broker needs no login
#define MQTT_PASSWORD       ""
#define MQTT_TOPIC          "x42loranode"  // Topics are <MQTT_TOPIC>/<receiver id>/...
#define RECEIVER_ID         ""

// Home Assistant discovery: 1 = nodes appear in Home Assistant by themselves.
// Keep this at 0 on a public broker, and set it to 1 with your own broker.
#define HA_DISCOVERY        0
#define HA_DISCOVERY_PREFIX "homeassistant"

// ---- Nodes ----
// How often a node sends, in seconds. 
// Home Assistant shows a node as unavailable after about 3.5 missed intervals.
#define NODE_INTERVAL_S     3600UL
#define MAX_NODES           32          // When full, the node not heard for longest is replaced

// ---- LoRa: ----
#define LORA_CHANNEL        15          // Default channel
#define LORA_CHANNEL_ALT    45          // Selected by holding the USER (PRG) button
#define LORA_BASE_HZ        915000000UL
#define LORA_STEP_HZ        200000UL
#define LORA_BANDWIDTH_HZ   125000UL
#define LORA_SPREADING      8
#define LORA_CODING_RATE    8           // 4/8
#define LORA_PREAMBLE       8
#define LORA_SYNC_WORD      0x12        // SX1276 power-on default ("private network")

// ---- Display ----
#define DISPLAY_OFF_MIN     10          // Switch off after this many minutes without a packet or button press, 0 = never

// ---- Node Filter ----
#define PROMISCUOUS         true

const uint32_t ALLOWED_NODES[] = {
  0x0000ABCD,    // Backup tank
  0x0000ABCE,    // House tank
};