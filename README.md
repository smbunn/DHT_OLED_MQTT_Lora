# DHT OLED MQTT LoRa

Arduino sketch for the **Heltec WiFi LoRa 32 V3 (ESP32-S3)** that reads temperature and humidity from a DHT22 sensor and publishes the data over both **MQTT** (local network) and **LoRaWAN** (TTN, AU915).

## Features

- DHT22 temperature & humidity sensing
- MQTT publish to a local broker (e.g. Home Assistant Mosquitto)
- LoRaWAN OTAA uplink via The Things Network (AU915, sub-band 2)
- OLED status display via Heltec native library
- Non-blocking MQTT reconnect logic

## Hardware

| Component | Detail |
|-----------|--------|
| Board | Heltec WiFi LoRa 32 V3 (ESP32-S3) |
| Sensor | DHT22 on pin 5 |

## Dependencies

Install these via the Arduino Library Manager:

- [Heltec ESP32 Dev-Boards](https://github.com/HelTecAutomation/Heltec_ESP32) (includes LoRaWAN_APP)
- [DHT sensor library](https://github.com/adafruit/DHT-sensor-library) by Adafruit
- [PubSubClient](https://github.com/knolleary/pubsubclient) by Nick O'Leary

## Setup

1. Copy `secrets.h.example` to `secrets.h`:
   ```
   cp secrets.h.example secrets.h
   ```
2. Edit `secrets.h` with your credentials:
   - WiFi SSID and password
   - MQTT broker address, port, username, and password
   - LoRaWAN DevEUI, AppEUI, and AppKey (from the TTN console)
3. Open `DHT_OLED_MQTT_Lora.ino` in the Arduino IDE and flash to your board.

## LoRaWAN Payload Format

4-byte big-endian payload on port 2:

| Bytes | Value | Scale |
|-------|-------|-------|
| 0–1 | Temperature (int16) | × 100 (e.g. 2350 = 23.50 °C) |
| 2–3 | Humidity (uint16) | × 100 (e.g. 5500 = 55.00 %) |

## MQTT

Messages are published as JSON to the configured topic (default `sensors/heltec`):

```json
{"temperature":23.50,"humidity":55.00}
```

## Configuration

All sensitive values live in `secrets.h` (gitignored). Non-sensitive LoRaWAN settings are defined at the top of the sketch:

| Constant | Default | Description |
|----------|---------|-------------|
| `appTxDutyCycle` | 120000 ms | Uplink interval |
| `loraWanRegion` | AU915 | LoRaWAN region |
| `loraWanClass` | Class A | Device class |
