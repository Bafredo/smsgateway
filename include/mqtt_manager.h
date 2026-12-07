#ifndef MQTT_MANAGER_H
#define MQTT_MANAGER_H

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "config.h"
#include "types.h"

class MQTTManager {
public:
    MQTTManager();
    bool init();
    void loop();
    bool isConnected();

    // WiFi & MQTT reconnection logic
    bool ensureWiFiConnected();
    bool ensureMQTTConnected();

    // Publisher methods
    bool publishStatus(const char* statusStr, int signal, const char* op, uint32_t uptimeSec);
    bool publishMetrics(uint32_t sent, uint32_t received, uint32_t failed);
    bool publishSMSStatus(const char* smsId, const char* statusStr, const char* detail = "");
    bool publishIncomingSMS(const char* messageId, const char* from, const char* message, const char* timestamp);
    bool publishEvent(const char* eventType, const char* details);

private:
    WiFiClient _wifiClient;
    PubSubClient _mqttClient;
    static void mqttCallback(char* topic, byte* payload, unsigned int length);
};

extern MQTTManager mqttManager;

#endif // MQTT_MANAGER_H
