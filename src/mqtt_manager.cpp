#include "mqtt_manager.h"
#include "sms_queue.h"
#include "gsm_manager.h"
#include "display_manager.h"
#include "wifi_config_portal.h"

MQTTManager mqttManager;

MQTTManager::MQTTManager() {
    _mqttClient.setClient(_wifiClient);
}

bool MQTTManager::init() {
    SystemConfig cfg = configPortal.getConfig();
    _mqttClient.setServer(cfg.mqttHost, cfg.mqttPort);
    _mqttClient.setCallback(MQTTManager::mqttCallback);
    _mqttClient.setBufferSize(1024); // Expand buffer for larger JSON payloads
    return true;
}

bool MQTTManager::ensureWiFiConnected() {
    if (WiFi.status() == WL_CONNECTED) {
        displayManager.setConnectivity(true, _mqttClient.connected());
        return true;
    }

    SystemConfig cfg = configPortal.getConfig();

    Serial.printf("[WiFi] Connecting to SSID: '%s'...", cfg.wifiSSID);
    displayManager.setSystemState("WIFI CONNECT");

    WiFi.disconnect(true);
    delay(100);
    WiFi.mode(WIFI_STA);
    WiFi.begin(cfg.wifiSSID, cfg.wifiPass);

    uint8_t retries = 0;
    while (WiFi.status() != WL_CONNECTED && retries < 20) {
        delay(500);
        Serial.print(".");
        retries++;
    }

    if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("\n[WiFi] Connected! IP: %s\n", WiFi.localIP().toString().c_str());
        displayManager.setConnectivity(true, _mqttClient.connected());
        return true;
    } else {
        Serial.println("\n[WiFi] Connection Failed!");
        displayManager.setConnectivity(false, false);
        return false;
    }
}

bool MQTTManager::ensureMQTTConnected() {
    if (_mqttClient.connected()) {
        displayManager.setConnectivity(WiFi.status() == WL_CONNECTED, true);
        return true;
    }

    if (!ensureWiFiConnected()) return false;

    SystemConfig cfg = configPortal.getConfig();

    Serial.printf("[MQTT] Connecting to broker %s:%d...\n", cfg.mqttHost, cfg.mqttPort);
    displayManager.setSystemState("MQTT CONNECT");

    // Update broker host/port dynamically in case it changed
    _mqttClient.setServer(cfg.mqttHost, cfg.mqttPort);

    // Will message for Last Will and Testament (LWT)
    StaticJsonDocument<128> lwtDoc;
    lwtDoc["deviceId"] = DEVICE_ID;
    lwtDoc["online"] = false;
    lwtDoc["reason"] = "unexpected_disconnect";
    char lwtPayload[128];
    serializeJson(lwtDoc, lwtPayload);

    bool connected = false;
    if (strlen(cfg.mqttUser) > 0) {
        connected = _mqttClient.connect(DEVICE_ID, cfg.mqttUser, cfg.mqttPass, TOPIC_GW_STATUS, 1, true, lwtPayload);
    } else {
        connected = _mqttClient.connect(DEVICE_ID, TOPIC_GW_STATUS, 1, true, lwtPayload);
    }

    if (connected) {
        Serial.println("[MQTT] Connected to broker!");
        displayManager.setConnectivity(true, true);
        displayManager.setSystemState("READY");
        
        // Subscribe to topics
        _mqttClient.subscribe(TOPIC_SMS_SEND);
        _mqttClient.subscribe(TOPIC_GW_CONFIG);
        _mqttClient.subscribe(TOPIC_GW_COMMANDS);

        // Publish birth message / initial status
        publishStatus("online", gsmManager.getSignalQuality(), gsmManager.getOperator().c_str(), millis() / 1000);
        return true;
    } else {
        Serial.printf("[MQTT] Connect failed, rc=%d\n", _mqttClient.state());
        displayManager.setConnectivity(WiFi.status() == WL_CONNECTED, false);
        return false;
    }
}

void MQTTManager::loop() {
    if (!_mqttClient.connected()) {
        ensureMQTTConnected();
    }
    _mqttClient.loop();
}

bool MQTTManager::isConnected() {
    return _mqttClient.connected();
}

void MQTTManager::mqttCallback(char* topic, byte* payload, unsigned int length) {
    char messageBuffer[1024];
    if (length >= sizeof(messageBuffer)) length = sizeof(messageBuffer) - 1;
    memcpy(messageBuffer, payload, length);
    messageBuffer[length] = '\0';

    Serial.printf("[MQTT] Received on [%s]: %s\n", topic, messageBuffer);

    StaticJsonDocument<1024> doc;
    DeserializationError err = deserializeJson(doc, messageBuffer);
    if (err) {
        Serial.printf("[MQTT] JSON parse failed: %s\n", err.c_str());
        return;
    }

    // 1. Handle Outbound SMS request on TOPIC_SMS_SEND ("sms/send")
    if (strcmp(topic, TOPIC_SMS_SEND) == 0) {
        OutboundSMS sms;
        memset(&sms, 0, sizeof(sms));

        const char* id = doc["id"] | "";
        const char* phone = doc["phone"] | "";
        const char* message = doc["message"] | "";
        const char* priority = doc["priority"] | "normal";

        if (strlen(id) == 0 || strlen(phone) == 0 || strlen(message) == 0) {
            Serial.println("[MQTT] Invalid sms/send payload: missing fields");
            return;
        }

        strncpy(sms.id, id, sizeof(sms.id) - 1);
        strncpy(sms.phone, phone, sizeof(sms.phone) - 1);
        strncpy(sms.message, message, sizeof(sms.message) - 1);
        strncpy(sms.priority, priority, sizeof(sms.priority) - 1);
        sms.retries = 0;
        sms.createdAt = millis();

        if (smsQueue.enqueue(sms)) {
            Serial.printf("[MQTT] Enqueued SMS [%s] for %s\n", sms.id, sms.phone);
            mqttManager.publishSMSStatus(sms.id, "queued");
        } else {
            Serial.printf("[MQTT] SMS Queue Full! Dropped SMS [%s]\n", sms.id);
            mqttManager.publishSMSStatus(sms.id, "failed", "queue_full");
        }
    }
    // 2. Handle Remote Gateway Commands on TOPIC_GW_COMMANDS ("gateway/commands")
    else if (strcmp(topic, TOPIC_GW_COMMANDS) == 0) {
        const char* cmd = doc["command"] | "";

        if (strcmp(cmd, "reboot") == 0) {
            Serial.println("[MQTT Command] Rebooting ESP32...");
            mqttManager.publishEvent("reboot", "Gateway rebooting via MQTT command");
            delay(500);
            ESP.restart();
        } 
        else if (strcmp(cmd, "clear_queue") == 0) {
            smsQueue.clear();
            Serial.println("[MQTT Command] SMS Queue cleared.");
            mqttManager.publishEvent("clear_queue", "SMS Queue cleared");
        }
        else if (strcmp(cmd, "send_at") == 0) {
            const char* atCmd = doc["at"] | "";
            if (strlen(atCmd) > 0) {
                String atRes = gsmManager.executeRawAT(atCmd);
                mqttManager.publishEvent("at_response", atRes.c_str());
            }
        }
    }
}

bool MQTTManager::publishStatus(const char* statusStr, int signal, const char* op, uint32_t uptimeSec) {
    if (!_mqttClient.connected()) return false;

    StaticJsonDocument<256> doc;
    doc["deviceId"] = DEVICE_ID;
    doc["online"] = (strcmp(statusStr, "online") == 0);
    doc["signal"] = signal;
    doc["operator"] = op;
    doc["uptime"] = uptimeSec;
    doc["queueLength"] = smsQueue.count();

    char buffer[256];
    size_t n = serializeJson(doc, buffer);
    return _mqttClient.publish(TOPIC_GW_STATUS, (const uint8_t*)buffer, n, true);
}

bool MQTTManager::publishMetrics(uint32_t sent, uint32_t received, uint32_t failed) {
    if (!_mqttClient.connected()) return false;

    StaticJsonDocument<256> doc;
    doc["deviceId"] = DEVICE_ID;
    doc["sentToday"] = sent;
    doc["receivedToday"] = received;
    doc["failedToday"] = failed;

    char buffer[256];
    size_t n = serializeJson(doc, buffer);
    return _mqttClient.publish(TOPIC_GW_METRICS, (const uint8_t*)buffer, n, false);
}

bool MQTTManager::publishSMSStatus(const char* smsId, const char* statusStr, const char* detail) {
    if (!_mqttClient.connected()) return false;

    StaticJsonDocument<256> doc;
    doc["id"] = smsId;
    doc["status"] = statusStr;
    if (strlen(detail) > 0) {
        doc["detail"] = detail;
    }
    doc["timestamp"] = millis() / 1000;

    char buffer[256];
    size_t n = serializeJson(doc, buffer);
    return _mqttClient.publish(TOPIC_SMS_STATUS, (const uint8_t*)buffer, n, false);
}

bool MQTTManager::publishIncomingSMS(const char* messageId, const char* from, const char* message, const char* timestamp) {
    if (!_mqttClient.connected()) return false;

    StaticJsonDocument<512> doc;
    doc["messageId"] = messageId;
    doc["from"] = from;
    doc["message"] = message;
    doc["timestamp"] = timestamp;

    char buffer[512];
    size_t n = serializeJson(doc, buffer);
    return _mqttClient.publish(TOPIC_SMS_INCOMING, (const uint8_t*)buffer, n, false);
}

bool MQTTManager::publishEvent(const char* eventType, const char* details) {
    if (!_mqttClient.connected()) return false;

    StaticJsonDocument<256> doc;
    doc["deviceId"] = DEVICE_ID;
    doc["event"] = eventType;
    doc["details"] = details;
    doc["timestamp"] = millis() / 1000;

    char buffer[256];
    size_t n = serializeJson(doc, buffer);
    return _mqttClient.publish(TOPIC_GW_EVENTS, (const uint8_t*)buffer, n, false);
}
