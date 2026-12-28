# X42 Integrator Node LoRa receiver for the Heltec WiFi LoRa 32 V3

Battery-powered LoRa water tank level sensor for integration into proprietary systems, Home Assistant projects, Node-RED and MQTT, by X42 Monitoring (Australia).
Details about the node can be found at x42monitoring.com
This project is about the decoder `NodePacket.h`. A working example is given targeting MQTT and Home Assistant applications.
The example receives the packets of the X42-Nodes operating in LBT mode (listen-before-talk), shows them on the display and serial output, filters against node UIDs, then sends them to an MQTT broker, for example for Home Assistant.

## Setup

1. In the Arduino IDE, install **esp32 by Espressif Systems** in the Boards Manager, and select the board **Heltec WiFi LoRa 32(V3)**.
2. In the Library Manager, install **RadioLib** (8.0.0 or later), **U8g2**, **PubSubClient** and **ArduinoJson** (version 7).
3. Open `X42LoraNodeReceiver.ino`, and set your WiFi and broker in `config.h`.
4. Fit the antenna, upload, and open the Serial Monitor at 115200 baud.

Every packet is printed as hex before it is decoded, including packets that are ignored, with the reason.

## Button

The USER (PRG) button acts when it is released. While it is held, the display shows what releasing it will do.

| Held for | Action |
|---|---|
| Short press | Show the next node |
| 2 s | Switch between LoRa channels 15 and 45 (remembered) |
| 6 s | Start or stop learning nodes |
| 12 s | Forget all learned nodes |

The board listens to one channel at a time, so nodes on the other channel are not heard.

## Node filter

With `PROMISCUOUS` set to `true` in `config.h`, every node is accepted. Set it to `false` to accept only the nodes listed in `ALLOWED_NODES`:
Ignored nodes are not shown on the display or sent to MQTT. Their ID is still printed on the Serial Monitor, ready to copy into the table.

### Learning

Instead of typing in the IDs, you can let the receiver learn them. Hold the button for 6 seconds, then make each node send. Every node heard in the next 10 minutes (`LEARN_MINUTES`) is accepted from then on, also after a power cycle. Any node in range that sends during that time is learned, including ones that are not yours.

Learned nodes add to `ALLOWED_NODES`, up to `MAX_LEARNED`. They only make a difference with `PROMISCUOUS` set to `false`, but you can also learn them while it is `true`. The flash is written only when a new node is learned, never for each packet.

## MQTT

| Topic | Content |
|---|---|
| `x42loranode/<receiver id>/status` | `online` or `offline`, retained |
| `x42loranode/<receiver id>/<node id>/state` | Latest values as JSON |

```json
{"node":"0000abcd","type":1,"valid":true,"level":63.25,"temperature":-4.50,"battery":87,"counter":10,"missed":0,"rssi":-92,"snr":7.5,"channel":15}
```

`level` and `temperature` are `null` when the node reports that its sensor is not valid. The receiver id is `RECEIVER_ID` from `config.h`, or the last 6 digits of the board's MAC address if that is empty. It is printed on the Serial Monitor. To watch everything it sends:
```
mosquitto_sub -h test.mosquitto.org -t "x42loranode/<receiver id>/#" -v
```

`test.mosquitto.org` is public: anyone can read, and fake, these messages.
`broker.hivemq.com` is public: anyone can read, and fake, these messages.

## Home Assistant

1. Run your own broker, such as the Mosquitto broker add-on, and add the MQTT integration in Home Assistant.
2. In `config.h`, set `MQTT_HOST`, `MQTT_USER` and `MQTT_PASSWORD`, and set `HA_DISCOVERY` to 1.
3. Set `NODE_INTERVAL_S` to the interval of your nodes. A node is shown as unavailable after 3.5 intervals without a packet.

Each node then appears as a device after its first packet.

## Using the packets in another project

`NodePacket.h` decodes a packet and needs no Arduino code or library. Its first lines describe the packet layout.
