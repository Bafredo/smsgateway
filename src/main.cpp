#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "config.h"
#include "types.h"
#include "sms_queue.h"
#include "gsm_manager.h"
#include "mqtt_manager.h"
#include "display_manager.h"
#include "wifi_config_portal.h"

// Task handles
TaskHandle_t xTaskMQTTHandle = NULL;
TaskHandle_t xTaskGSMHandle = NULL;
TaskHandle_t xTaskSMSQueueHandle = NULL;
TaskHandle_t xTaskHeartbeatHandle = NULL;
TaskHandle_t xTaskMetricsHandle = NULL;
TaskHandle_t xTaskDisplayHandle = NULL;

// -------------------------------------------------------------
// Task 1: MQTT Task
// Subscribes, receives messages, maintains client loop
// -------------------------------------------------------------
void vTaskMQTT(void *pvParameters) {
    Serial.println("[Task MQTT] Started.");
    mqttManager.init();

    for (;;) {
        if (!configPortal.isAPModeActive()) {
            mqttManager.loop();
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// -------------------------------------------------------------
// Task 2: GSM Task
// Monitors UART notifications (+CMTI), network status
// -------------------------------------------------------------
void vTaskGSM(void *pvParameters) {
    Serial.println("[Task GSM] Started.");
    
    for (;;) {
        gsmManager.checkIncomingSMS();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

// -------------------------------------------------------------
// Task 3: SMS Queue Task
// Dequeues pending outbound SMS and triggers modem send
// -------------------------------------------------------------
void vTaskSMSQueue(void *pvParameters) {
    Serial.println("[Task SMS Queue] Started.");
    OutboundSMS currentSMS;

    for (;;) {
        displayManager.setStats(
            smsQueue.count(),
            gsmManager.metrics.sentToday,
            gsmManager.metrics.receivedToday,
            gsmManager.metrics.failedToday
        );

        if (!configPortal.isAPModeActive() && smsQueue.dequeue(currentSMS)) {
            Serial.printf("[Task SMS Queue] Processing SMS ID: %s to %s\n", currentSMS.id, currentSMS.phone);
            
            displayManager.setSystemState("SENDING SMS");

            // Notify broker that message is being processed
            mqttManager.publishSMSStatus(currentSMS.id, "sending");

            // Attempt to send SMS
            bool success = gsmManager.sendSMS(currentSMS.phone, currentSMS.message);

            if (success) {
                mqttManager.publishSMSStatus(currentSMS.id, "sent");
            } else {
                currentSMS.retries++;
                if (currentSMS.retries < MAX_SMS_RETRIES) {
                    Serial.printf("[Task SMS Queue] Retrying SMS ID %s (Attempt %d/%d)\n", currentSMS.id, currentSMS.retries, MAX_SMS_RETRIES);
                    vTaskDelay(pdMS_TO_TICKS(3000)); // Cool-off before re-queueing
                    smsQueue.enqueue(currentSMS);
                } else {
                    Serial.printf("[Task SMS Queue] Max retries reached for SMS ID %s. Marking failed.\n", currentSMS.id);
                    mqttManager.publishSMSStatus(currentSMS.id, "failed", "max_retries_exceeded");
                }
            }

            displayManager.setSystemState("READY");
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

// -------------------------------------------------------------
// Task 4: Heartbeat Task
// Periodically publishes gateway health and signal metrics
// -------------------------------------------------------------
void vTaskHeartbeat(void *pvParameters) {
    Serial.println("[Task Heartbeat] Started.");

    for (;;) {
        int signal = gsmManager.getSignalQuality();
        String op = gsmManager.getOperator();
        uint32_t uptimeSec = millis() / 1000;

        displayManager.setGsmInfo(signal, op.c_str());

        if (!configPortal.isAPModeActive()) {
            mqttManager.publishStatus("online", signal, op.c_str(), uptimeSec);
        }

        vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_INTERVAL_MS));
    }
}

// -------------------------------------------------------------
// Task 5: Metrics Task
// Periodically publishes aggregate SMS metrics (sent, received, failed)
// -------------------------------------------------------------
void vTaskMetrics(void *pvParameters) {
    Serial.println("[Task Metrics] Started.");

    for (;;) {
        if (!configPortal.isAPModeActive()) {
            mqttManager.publishMetrics(
                gsmManager.metrics.sentToday,
                gsmManager.metrics.receivedToday,
                gsmManager.metrics.failedToday
            );
        }

        displayManager.setStats(
            smsQueue.count(),
            gsmManager.metrics.sentToday,
            gsmManager.metrics.receivedToday,
            gsmManager.metrics.failedToday
        );

        vTaskDelay(pdMS_TO_TICKS(METRICS_INTERVAL_MS));
    }
}

// -------------------------------------------------------------
// Task 6: Display Task
// Periodically renders OLED screen at 5 Hz (200ms)
// -------------------------------------------------------------
void vTaskDisplay(void *pvParameters) {
    Serial.println("[Task Display] Started.");

    for (;;) {
        displayManager.render();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

// -------------------------------------------------------------
// Arduino Setup & Main Routine
// -------------------------------------------------------------
void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("\n==========================================");
    Serial.println(" ESP32 + SIM800C MQTT SMS Gateway Startup ");
    Serial.println("==========================================");

    // Initialize Config Push Button Pin
    pinMode(CONFIG_BUTTON_PIN, INPUT_PULLUP);

    // Initialize NVS Storage
    configPortal.initStorage();

    // Initialize OLED Display First
    displayManager.init();

    // Start Display Task immediately so OLED screen updates in real time during boot
    xTaskCreatePinnedToCore(vTaskDisplay, "TaskDisplay", 4096, NULL, 1, &xTaskDisplayHandle, 1);

    // Initialize SMS Queue
    if (!smsQueue.init()) {
        Serial.println("[BOOT FATAL] Failed to initialize SMS Queue!");
        displayManager.setSystemState("QUEUE FATAL");
        return;
    }

    displayManager.setSystemState("INIT GSM");
    displayManager.setLastActivity("Init SIM800C...");

    // Initialize GSM Modem Hardware
    if (!gsmManager.initHardware()) {
        Serial.println("[BOOT FATAL] GSM Hardware init failed!");
        displayManager.setSystemState("GSM HW FAIL");
        displayManager.setLastActivity("HW Check Fail");
        return;
    }

    if (!gsmManager.initModem()) {
        Serial.println("[BOOT ERROR] SIM800C init failed. Continuing startup sequence...");
        displayManager.setSystemState("SIM ERR");
        displayManager.setLastActivity("SIM800 Not Resp");
    } else {
        displayManager.setSystemState("REG NETWORK");
        displayManager.setLastActivity("Searching GSM...");
        gsmManager.waitForNetwork(15000);
    }

    // Helper lambda to check if config button is firmly pressed (Hold for timeoutMs)
    auto isButtonPressed = [](uint32_t holdMs) -> bool {
        if (digitalRead(CONFIG_BUTTON_PIN) == LOW) {
            uint32_t start = millis();
            while (digitalRead(CONFIG_BUTTON_PIN) == LOW) {
                if (millis() - start >= holdMs) {
                    return true;
                }
                delay(10);
            }
        }
        return false;
    };

    // Check if Config Push Button is firmly held down at startup (1.5 seconds hold)
    if (isButtonPressed(1500)) {
        Serial.println("[BOOT] Config Push Button HELD! Entering AP Configuration Web Portal...");
        configPortal.startAP();
    } else {
        // Connect WiFi & MQTT initial check using saved NVS credentials
        SystemConfig cfg = configPortal.getConfig();
        Serial.printf("[BOOT] Using Saved Config - WiFi SSID: '%s', MQTT Host: '%s'\n", cfg.wifiSSID, cfg.mqttHost);

        displayManager.setSystemState("CONNECTING");
        char wifiBuf[64];
        snprintf(wifiBuf, sizeof(wifiBuf), "WiFi: %.12s", cfg.wifiSSID);
        displayManager.setLastActivity(wifiBuf);
        
        bool wifiOk = mqttManager.ensureWiFiConnected();
        if (!wifiOk) {
            Serial.println("[BOOT] Initial WiFi connection pending... Will continue retrying in background.");
            displayManager.setSystemState("WIFI RETRY");
            displayManager.setLastActivity("Retrying WiFi..");
        } else {
            displayManager.setLastActivity("Connecting MQTT..");
            mqttManager.ensureMQTTConnected();
            displayManager.setSystemState("READY");
            displayManager.setLastActivity("Gateway Ready");
        }
    }

    // Create remaining FreeRTOS Tasks pinned to ESP32 cores
    xTaskCreatePinnedToCore(vTaskMQTT, "TaskMQTT", 8192, NULL, 2, &xTaskMQTTHandle, 0);
    xTaskCreatePinnedToCore(vTaskGSM, "TaskGSM", 4096, NULL, 2, &xTaskGSMHandle, 1);
    xTaskCreatePinnedToCore(vTaskSMSQueue, "TaskSMSQueue", 4096, NULL, 3, &xTaskSMSQueueHandle, 1);
    xTaskCreatePinnedToCore(vTaskHeartbeat, "TaskHeartbeat", 3072, NULL, 1, &xTaskHeartbeatHandle, 1);
    xTaskCreatePinnedToCore(vTaskMetrics, "TaskMetrics", 3072, NULL, 1, &xTaskMetricsHandle, 1);

    Serial.println("[BOOT] System initialization complete. FreeRTOS scheduler running.");
}

void loop() {
    // Check if push button is held for 2 seconds during runtime
    if (!configPortal.isAPModeActive() && digitalRead(CONFIG_BUTTON_PIN) == LOW) {
        uint32_t start = millis();
        bool held = false;
        while (digitalRead(CONFIG_BUTTON_PIN) == LOW) {
            if (millis() - start >= 2000) {
                held = true;
                break;
            }
            delay(20);
        }
        if (held) {
            Serial.println("[RUNTIME] Config Push Button held for 2s! Starting AP Portal...");
            configPortal.startAP();
        }
    }

    // Process Captive Web Portal clients if AP is active
    if (configPortal.isAPModeActive()) {
        configPortal.handleClient();
    }

    vTaskDelay(pdMS_TO_TICKS(50));
}
