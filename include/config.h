#ifndef CONFIG_H
#define CONFIG_H

// ==========================================
// Device & Identity Configuration
// ==========================================
#define DEVICE_ID           "gateway-001"

// ==========================================
// WiFi Settings
// ==========================================
#define WIFI_SSID           "YOUR_WIFI_SSID"
#define WIFI_PASSWORD       "YOUR_WIFI_PASSWORD"

// ==========================================
// MQTT Broker Configuration
// ==========================================
#define MQTT_BROKER_HOST    "192.168.0.101"   // IP or hostname of Mosquitto broker
#define MQTT_BROKER_PORT    1883
#define MQTT_USERNAME       ""    // Leave empty "" if anonymous
#define MQTT_PASSWORD       ""    // Leave empty "" if anonymous

// ==========================================
// MQTT Topics
// ==========================================
#define TOPIC_SMS_SEND      "sms/send"
#define TOPIC_SMS_STATUS    "sms/status"
#define TOPIC_SMS_INCOMING  "sms/incoming"
#define TOPIC_GW_STATUS     "gateway/status"
#define TOPIC_GW_METRICS    "gateway/metrics"
#define TOPIC_GW_CONFIG     "gateway/config"
#define TOPIC_GW_COMMANDS   "gateway/commands"
#define TOPIC_GW_EVENTS     "gateway/events"

// ==========================================
// SIM800C Hardware Pin Mapping (ESP32)
// ==========================================
#define MODEM_RST           -1    // Set to -1 if Reset pin is not connected
#define MODEM_PWKEY         4     // GPIO 4 for SIM800 Power Key
// #define MODEM_POWER_ON   23    // Disabled (Unused)
#define MODEM_TX            17    // ESP32 TX2 -> SIM800 RXD
#define MODEM_RX            16    // ESP32 RX2 -> SIM800 TXD
#define SerialAT            Serial2
#define MODEM_BAUD          9600

// ==========================================
// 0.96" SSD1306 OLED Display Configuration (I2C)
// ==========================================
#define OLED_SDA            21
#define OLED_SCL            22
#define SCREEN_WIDTH        128
#define SCREEN_HEIGHT       64
#define OLED_RESET          -1
#define OLED_I2C_ADDRESS    0x3C

// ==========================================
// Config Push Button (ESP32 Onboard BOOT Button) & AP Web Portal
// ==========================================
#define CONFIG_BUTTON_PIN   0              // GPIO 0 (Built-in BOOT button on ESP32 DevKit)
#define AP_SSID             "SMS_Gateway_AP"
#define AP_PASSWORD         "12345678"



// ==========================================
// Task Intervals & Retries
// ==========================================
#define HEARTBEAT_INTERVAL_MS   30000   // 30 Seconds
#define METRICS_INTERVAL_MS     300000  // 5 Minutes
#define MAX_SMS_RETRIES         3
#define SMS_QUEUE_CAPACITY      20

#endif // CONFIG_H
