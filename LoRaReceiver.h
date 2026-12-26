// Receives LoRa packets in a task of its own, so that a slow WiFi or MQTT connection
// can not make the receiver miss a packet. Packets are handed over through a queue.
#pragma once
#include <Arduino.h>
#include <RadioLib.h>
#include "config.h"

#if !defined(WIFI_LoRa_32_V3)
#error "Select the board 'Heltec WiFi LoRa 32(V3)' in the Arduino IDE."
#endif
#if RADIOLIB_VERSION_MAJOR < 8
#error "This sketch needs RadioLib 8.0.0 or later."
#endif

struct RawPacket {
  uint8_t  data[64];        // LORA_RX_BUFFER_SIZE of the node
  size_t   length;          // Length on air, may be more than was stored
  bool     crcOk;
  float    rssi;
  float    snr;
  uint8_t  channel;
  uint32_t heardMs;
};

// The interrupt handler has to be a plain function outside the class: the ESP32 linker
// rejects IRAM_ATTR on a member function that is defined in a header.
static TaskHandle_t loraTask = nullptr;
static volatile bool loraPacketReady = false;

static void IRAM_ATTR onLoRaInterrupt() {
  BaseType_t wake = pdFALSE;
  loraPacketReady = true;
  vTaskNotifyGiveFromISR(loraTask, &wake);
  portYIELD_FROM_ISR(wake);
}

class LoRaReceiver {
public:
  // Returns the RadioLib error code, 0 = ok
  int16_t begin(uint8_t startChannel) {
    ConfigLoRa_t config;
    config.frequency       = frequencyOf(startChannel);
    config.bandwidth       = LORA_BANDWIDTH_HZ;
    config.spreadingFactor = LORA_SPREADING;
    config.codingRate      = LORA_CODING_RATE;
    config.syncWord        = LORA_SYNC_WORD;
    config.preambleLength  = LORA_PREAMBLE;

    // Header, CRC and IQ stay at RadioLib's defaults, which match the node: explicit, on, not inverted
    radio.tcxoVoltage = RadioLibTCXOVoltage_t::Voltage1V8;
    int16_t state = radio.begin(config);
    if (state != RADIOLIB_ERR_NONE) return state;
    state = radio.setRxBoostedGainMode(true);
    if (state != RADIOLIB_ERR_NONE) return state;

    wantedChannel = startChannel;
    queue = xQueueCreate(16, sizeof(RawPacket));
    if (queue == nullptr || xTaskCreate(taskEntry, "lora", 4096, this, 5, &loraTask) != pdPASS)
      return RADIOLIB_ERR_UNKNOWN;
    return RADIOLIB_ERR_NONE;
  }

  void setChannel(uint8_t channel) {
    wantedChannel = channel;
    xTaskNotifyGive(loraTask);
  }

  bool receive(RawPacket &packet) { return xQueueReceive(queue, &packet, 0) == pdTRUE; }

private:
  SX1262 radio = new Module(SS, DIO0, RST_LoRa, BUSY_LoRa);   // DIO0 is the board's name for the DIO1 pin
  QueueHandle_t queue = nullptr;
  volatile uint8_t wantedChannel = 0;

  static uint32_t frequencyOf(uint8_t channel) { return LORA_BASE_HZ + channel * LORA_STEP_HZ; }

  static void taskEntry(void *self) { static_cast<LoRaReceiver *>(self)->run(); }

  void run() {
    uint8_t channel = wantedChannel;
    loraTask = xTaskGetCurrentTaskHandle();
    radio.setIrqAction(onLoRaInterrupt);
    bool listening = radio.startReceive() == RADIOLIB_ERR_NONE;

    for (;;) {
      ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));

      if (loraPacketReady) {
        loraPacketReady = false;
        readPacket(channel);
        listening = false;
      }
      if (channel != wantedChannel) {
        channel = wantedChannel;
        radio.standby();
        listening = false;
      }
      if (!listening) {       // Also tries again every second if the radio did not start
        listening = radio.setFrequency(frequencyOf(channel)) == RADIOLIB_ERR_NONE
                 && radio.startReceive() == RADIOLIB_ERR_NONE;
      }
    }
  }

  void readPacket(uint8_t channel) {
    RawPacket packet = {};
    packet.length  = radio.getPacketLength();
    int16_t state  = radio.readData(packet.data, sizeof(packet.data));
    if (state != RADIOLIB_ERR_NONE && state != RADIOLIB_ERR_CRC_MISMATCH) return;
    packet.crcOk   = state == RADIOLIB_ERR_NONE;
    packet.rssi    = radio.getRSSI();
    packet.snr     = radio.getSNR();
    packet.channel = channel;
    packet.heardMs = millis();
    xQueueSend(queue, &packet, 0);
  }
};
