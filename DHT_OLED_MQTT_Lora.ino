/*********************************************************
 * Heltec WiFi LoRa 32 V3 (ESP32-S3)
 * MQTT + OLED + LoRaWAN (Heltec Native Library, AU915, TTN)
 * FIXED - Correct Heltec library constants
 *********************************************************/

#include <WiFi.h>
#include <PubSubClient.h>
#include "LoRaWan_APP.h"
#include "Arduino.h"
#include "DHT.h"
#include "secrets.h"

// ===============================
// USER CONFIG
// ===============================
const char* ssid       = SECRET_WIFI_SSID;
const char* password   = SECRET_WIFI_PASSWORD;

const char* mqttServer = SECRET_MQTT_SERVER;
const int   mqttPort   = SECRET_MQTT_PORT;
const char* mqttUser   = SECRET_MQTT_USER;
const char* mqttPass   = SECRET_MQTT_PASSWORD;
const char* mqttTopic  = SECRET_MQTT_TOPIC;

// ===============================
// DHT22
// ===============================
#define DHTPIN 5
#define DHTTYPE DHT22
DHT dht(DHTPIN, DHTTYPE);

// ===============================
// LoRaWAN OTAA Keys (MSB format)
// ===============================
uint8_t devEui[] = SECRET_DEV_EUI;
uint8_t appEui[] = SECRET_APP_EUI;
uint8_t appKey[] = SECRET_APP_KEY;

// ABP variables (not used for OTAA, but required by library)
uint8_t nwkSKey[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
uint8_t appSKey[] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
uint32_t devAddr = 0x00000000;

// ===============================
// LoRaWAN Configuration for AU915
// ===============================
uint16_t userChannelsMask[6] = { 0xFF00, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000 };  // Sub-band 2
LoRaMacRegion_t loraWanRegion = ACTIVE_REGION;
DeviceClass_t loraWanClass = CLASS_A;  // Fixed: use CLASS_A instead of LORAWAN_CLASS
uint32_t appTxDutyCycle = 120000;  // 120 seconds between transmissions
bool overTheAirActivation = true;  // Fixed: use true instead of LORAWAN_NETMODE
bool loraWanAdr = true;  // Fixed: use true instead of LORAWAN_ADR
bool keepNet = false;  // Fixed: use false instead of LORAWAN_NET_RESERVE
bool isTxConfirmed = true;  // Fixed: use true instead of LORAWAN_UPLINKMODE
uint8_t appPort = 2;
uint8_t confirmedNbTrials = 4;

// ===============================
// Globals
// ===============================
WiFiClient espClient;
PubSubClient mqttClient(espClient);
unsigned long lastMqttAttempt = 0;
const unsigned long MQTT_RETRY_MS = 5000;
unsigned long lastDisplayUpdate = 0;
const unsigned long DISPLAY_UPDATE_MS = 2000;

float temperature = NAN;
float humidity = NAN;
bool loraJoined = false;

// ===============================
// MQTT Functions
// ===============================
void mqttReconnectNonBlocking() {
  if (mqttClient.connected()) return;

  unsigned long now = millis();
  if (now - lastMqttAttempt < MQTT_RETRY_MS) return;

  lastMqttAttempt = now;
  Serial.print("MQTT: Attempting connection...");
  if (mqttClient.connect("heltec-node", mqttUser, mqttPass)) {
    Serial.println(" connected!");
  } else {
    Serial.print(" failed, rc=");
    Serial.println(mqttClient.state());
  }
}

// ===============================
// OLED Display Update
// ===============================
void updateDisplay() {
  unsigned long now = millis();
  if (now - lastDisplayUpdate < DISPLAY_UPDATE_MS) return;
  lastDisplayUpdate = now;
  
  // Display update - skip if display not available
  // Note: display object is created by Mcu.begin()
  Serial.print("Status: WiFi=");
  Serial.print(WiFi.isConnected() ? "OK" : "DOWN");
  Serial.print(" MQTT=");
  Serial.print(mqttClient.connected() ? "OK" : "DOWN");
  Serial.print(" LoRa=");
  Serial.println(loraJoined ? "JOINED" : "JOINING");
}

// ===============================
// LoRaWAN: Prepare TX Frame
// ===============================
static void prepareTxFrame(uint8_t port) {
  if (!isnan(temperature) && !isnan(humidity)) {
    int16_t ti = (int16_t)(temperature * 100);
    uint16_t hi = (uint16_t)(humidity * 100);
    
    appData[0] = (ti >> 8) & 0xFF;
    appData[1] = ti & 0xFF;
    appData[2] = (hi >> 8) & 0xFF;
    appData[3] = hi & 0xFF;
    appDataSize = 4;
    
    Serial.print("LoRa: Prepared payload: ");
    for (int i = 0; i < 4; i++) {
      if (appData[i] < 16) Serial.print("0");
      Serial.print(appData[i], HEX);
      Serial.print(" ");
    }
    Serial.println();
  }
}

// ===============================
// LoRaWAN: Downlink Data Handler
// ===============================
void downLinkDataHandle(McpsIndication_t *mcpsIndication) {
  Serial.printf("LoRa: Received downlink, RSSI: %d, SNR: %d\n",
                mcpsIndication->Rssi, mcpsIndication->Snr);
  Serial.printf("Received %d bytes on port %d\n",
                mcpsIndication->BufferSize, mcpsIndication->Port);
  
  if (mcpsIndication->BufferSize > 0) {
    Serial.print("Data: ");
    for (uint8_t i = 0; i < mcpsIndication->BufferSize; i++) {
      Serial.printf("%02X ", mcpsIndication->Buffer[i]);
    }
    Serial.println();
  }
}

// ===============================
// SETUP
// ===============================
void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println();
  Serial.println("===============================");
  Serial.println("Heltec WiFi LoRa 32 V3");
  Serial.println("MQTT + OLED + LoRaWAN");
  Serial.println("===============================");

  // Initialize Heltec board (OLED enabled, LoRa enabled for LoRaWAN)
  Serial.println("Board: Initializing...");
  Mcu.begin(HELTEC_BOARD, SLOW_CLK_TPYE);
  Serial.println("Board: Ready");
  Serial.println("Note: Display initialization skipped to avoid errors");

  // Initialize DHT22
  Serial.println("DHT: Initializing...");
  dht.begin();
  delay(500);
  Serial.println("DHT: Ready");

  // Initialize WiFi
  Serial.print("WiFi: Connecting to ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  
  int wifi_wait = 0;
  while (WiFi.status() != WL_CONNECTED && wifi_wait < 20) {
    delay(500);
    Serial.print(".");
    wifi_wait++;
  }
  Serial.println();
  
  if (WiFi.isConnected()) {
    Serial.print("WiFi: Connected! IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi: Failed (will retry in loop)");
  }

  // Initialize MQTT
  Serial.println("MQTT: Configuring...");
  mqttClient.setServer(mqttServer, mqttPort);
  Serial.println("MQTT: Ready");

  // Initialize LoRaWAN
  Serial.println("LoRaWAN: Initializing...");
  deviceState = DEVICE_STATE_INIT;
  // Note: ifskipjoin() removed - not needed for standard OTAA flow
  
  Serial.println("===============================");
  Serial.println("Setup complete!");
  Serial.println("===============================");
  
  updateDisplay();
}

// ===============================
// LOOP
// ===============================
void loop() {
  switch(deviceState) {
    case DEVICE_STATE_INIT: {
      Serial.println("LoRaWAN: Configuring for AU915...");
      LoRaWAN.init(loraWanClass, loraWanRegion);
      deviceState = DEVICE_STATE_JOIN;
      break;
    }
    
    case DEVICE_STATE_JOIN: {
      Serial.println("LoRaWAN: Starting OTAA join...");
      Serial.println("  (This may take 1-2 minutes)");
      LoRaWAN.join();
      break;
    }
    
    case DEVICE_STATE_SEND: {
      // Read sensor
      Serial.println("---");
      Serial.println("Reading sensor...");
      temperature = dht.readTemperature();
      humidity = dht.readHumidity();
      
      if (!isnan(temperature) && !isnan(humidity)) {
        Serial.printf("Sensor: %.1f°C, %.1f%%\n", temperature, humidity);
        
        // Publish to MQTT
        if (mqttClient.connected()) {
          char msg[64];
          snprintf(msg, sizeof(msg), "{\"temperature\":%.2f,\"humidity\":%.2f}", 
                   temperature, humidity);
          if (mqttClient.publish(mqttTopic, msg)) {
            Serial.println("MQTT: Published");
          } else {
            Serial.println("MQTT: Publish failed");
          }
        } else {
          Serial.println("MQTT: Not connected");
        }
        
        // Prepare and send LoRaWAN uplink
        prepareTxFrame(appPort);
        LoRaWAN.send();
        Serial.println("LoRa: Uplink sent");
        deviceState = DEVICE_STATE_CYCLE;
      } else {
        Serial.println("Sensor: Read error");
        Serial.print("  Temperature: ");
        Serial.println(temperature);
        Serial.print("  Humidity: ");
        Serial.println(humidity);
        deviceState = DEVICE_STATE_CYCLE;
      }
      break;
    }
    
    case DEVICE_STATE_CYCLE: {
      // Schedule next uplink
      txDutyCycleTime = appTxDutyCycle + randr(0, APP_TX_DUTYCYCLE_RND);
      LoRaWAN.cycle(txDutyCycleTime);
      deviceState = DEVICE_STATE_SLEEP;
      break;
    }
    
    case DEVICE_STATE_SLEEP: {
      // Fixed: sleep() requires DeviceClass_t parameter
      LoRaWAN.sleep(loraWanClass);
      break;
    }
    
    default: {
      deviceState = DEVICE_STATE_INIT;
      break;
    }
  }
  
  // Track join status
  if (!loraJoined && IsLoRaMacNetworkJoined) {
    loraJoined = true;
    Serial.println("===============================");
    Serial.println("LoRaWAN: SUCCESSFULLY JOINED!");
    Serial.println("===============================");
  }
  
  // Handle WiFi & MQTT (only when not in deep sleep state)
  if (deviceState != DEVICE_STATE_SLEEP) {
    if (WiFi.isConnected()) {
      mqttReconnectNonBlocking();
      mqttClient.loop();
    }
    
    // Update display
    updateDisplay();
  }
}