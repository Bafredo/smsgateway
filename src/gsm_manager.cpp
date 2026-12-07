#include "gsm_manager.h"
#include "mqtt_manager.h"
#include "display_manager.h"

GSMManager gsmManager;

GSMManager::GSMManager() {
    _modem = NULL;
    _gsmMutex = NULL;
    _isInitialized = false;
    metrics.sentToday = 0;
    metrics.receivedToday = 0;
    metrics.failedToday = 0;
    metrics.lastResetTime = 0;
}

bool GSMManager::initHardware() {
    _gsmMutex = xSemaphoreCreateMutex();
    
    // Configure Pin Modes
    if (MODEM_PWKEY >= 0) {
        pinMode(MODEM_PWKEY, OUTPUT);
        digitalWrite(MODEM_PWKEY, HIGH);
        delay(100);
        digitalWrite(MODEM_PWKEY, LOW);
        delay(1000);
        digitalWrite(MODEM_PWKEY, HIGH);
    }

    if (MODEM_RST >= 0) {
        pinMode(MODEM_RST, OUTPUT);
        digitalWrite(MODEM_RST, HIGH);
    }

    #if defined(MODEM_POWER_ON) && (MODEM_POWER_ON >= 0)
    pinMode(MODEM_POWER_ON, OUTPUT);
    digitalWrite(MODEM_POWER_ON, HIGH);
    #endif

    // Initialize UART
    SerialAT.begin(MODEM_BAUD, SERIAL_8N1, MODEM_RX, MODEM_TX);
    delay(1000);

    _modem = new TinyGsm(SerialAT);
    return true;
}

bool GSMManager::initModem() {
    if (_gsmMutex == NULL || xSemaphoreTake(_gsmMutex, pdMS_TO_TICKS(5000)) != pdTRUE) {
        return false;
    }

    Serial.println("[GSM] Restarting SIM800C modem...");
    if (!_modem->restart()) {
        Serial.println("[GSM] Modem restart failed, trying init...");
        if (!_modem->init()) {
            Serial.println("[GSM] Modem init failed!");
            xSemaphoreGive(_gsmMutex);
            return false;
        }
    }

    // Set Text Mode for SMS
    _modem->sendAT("+CMGF=1");
    _modem->waitResponse(2000);

    // Configure SMS new message indication: direct buffer notify (+CMTI)
    _modem->sendAT("+CNMI=2,1,0,0,0");
    _modem->waitResponse(2000);

    // Select SMS storage location as SIM card ("SM")
    _modem->sendAT("+CPMS=\"SM\",\"SM\",\"SM\"");
    _modem->waitResponse(2000);

    // Initial clear of any old stored messages on boot
    _modem->sendAT("+CMGD=1,4");
    _modem->waitResponse(2000);

    _isInitialized = true;
    xSemaphoreGive(_gsmMutex);
    Serial.println("[GSM] SIM800C initialized successfully.");
    return true;
}

bool GSMManager::waitForNetwork(uint32_t timeoutMs) {
    if (!_isInitialized) return false;
    
    uint32_t start = millis();
    Serial.println("[GSM] Waiting for cellular network registration...");
    
    while (millis() - start < timeoutMs) {
        if (xSemaphoreTake(_gsmMutex, pdMS_TO_TICKS(2000)) == pdTRUE) {
            bool isReg = _modem->isNetworkConnected();
            xSemaphoreGive(_gsmMutex);
            if (isReg) {
                Serial.println("[GSM] Network registered!");
                return true;
            }
        }
        delay(2000);
    }
    
    Serial.println("[GSM] Cellular network registration timed out!");
    return false;
}

int GSMManager::getSignalQuality() {
    if (!_isInitialized) return 0;
    int csq = 0;
    if (xSemaphoreTake(_gsmMutex, pdMS_TO_TICKS(2000)) == pdTRUE) {
        csq = _modem->getSignalQuality();
        xSemaphoreGive(_gsmMutex);
    }
    return csq;
}

String GSMManager::getOperator() {
    if (!_isInitialized) return "Unknown";
    String op = "Unknown";
    if (xSemaphoreTake(_gsmMutex, pdMS_TO_TICKS(2000)) == pdTRUE) {
        op = _modem->getOperator();
        xSemaphoreGive(_gsmMutex);
    }
    return op;
}

bool GSMManager::sendSMS(const char* phone, const char* message) {
    if (!_isInitialized) return false;
    
    bool result = false;
    if (xSemaphoreTake(_gsmMutex, pdMS_TO_TICKS(15000)) == pdTRUE) {
        Serial.printf("[GSM] Sending SMS to %s...\n", phone);

        char actBuf[64];
        snprintf(actBuf, sizeof(actBuf), "TX->%.12s", phone);
        displayManager.setLastActivity(actBuf);

        result = _modem->sendSMS(String(phone), String(message));
        
        if (result) {
            metrics.sentToday++;
            Serial.println("[GSM] SMS sent successfully!");
            displayManager.setLastActivity("TX OK");
        } else {
            metrics.failedToday++;
            Serial.println("[GSM] Failed to send SMS.");
            displayManager.setLastActivity("TX FAIL");
        }
        xSemaphoreGive(_gsmMutex);
    }
    return result;
}

void GSMManager::checkIncomingSMS() {
    if (!_isInitialized) return;

    if (xSemaphoreTake(_gsmMutex, pdMS_TO_TICKS(200)) == pdTRUE) {
        // Read lines from SerialAT looking for +CMTI: "SM", <index>
        while (SerialAT.available()) {
            String line = SerialAT.readStringUntil('\n');
            line.trim();
            
            if (line.startsWith("+CMTI:")) {
                int commaIndex = line.indexOf(',');
                if (commaIndex != -1) {
                    int smsIndex = line.substring(commaIndex + 1).toInt();
                    Serial.printf("[GSM] Incoming SMS detected at index %d\n", smsIndex);
                    
                    // Fetch SMS details using AT+CMGR=<index>
                    SerialAT.printf("AT+CMGR=%d\r\n", smsIndex);
                    String header = SerialAT.readStringUntil('\n'); // header 1 e.g. AT+CMGR=1
                    header = SerialAT.readStringUntil('\n');       // header 2 e.g. +CMGR: ...
                    String content = SerialAT.readStringUntil('\n'); // message body
                    
                    // Parse sender phone number from header e.g. +CMGR: "REC UNREAD","+254700000000",...
                    String sender = "Unknown";
                    int firstQuote = header.indexOf("\",\"");
                    if (firstQuote != -1) {
                        int secondQuote = header.indexOf("\"", firstQuote + 3);
                        if (secondQuote != -1) {
                            sender = header.substring(firstQuote + 3, secondQuote);
                        }
                    }

                    content.trim();
                    if (content.length() > 0) {
                        char rxId[32];
                        snprintf(rxId, sizeof(rxId), "rx-%lu", millis());

                        char actBuf[64];
                        snprintf(actBuf, sizeof(actBuf), "RX:%.12s", sender.c_str());
                        displayManager.setLastActivity(actBuf);

                        // Publish to MQTT
                        mqttManager.publishIncomingSMS(rxId, sender.c_str(), content.c_str(), "now");
                        metrics.receivedToday++;
                    }

                    // Delete SMS from SIM storage immediately
                    SerialAT.printf("AT+CMGD=%d\r\n", smsIndex);
                    SerialAT.readStringUntil('\n');
                }
            }
        }
        xSemaphoreGive(_gsmMutex);
    }
}

String GSMManager::executeRawAT(const String& cmd, uint32_t timeoutMs) {
    String response = "";
    if (xSemaphoreTake(_gsmMutex, pdMS_TO_TICKS(timeoutMs + 500)) == pdTRUE) {
        SerialAT.println(cmd);
        uint32_t start = millis();
        while (millis() - start < timeoutMs) {
            while (SerialAT.available()) {
                char c = (char)SerialAT.read();
                response += c;
            }
        }
        xSemaphoreGive(_gsmMutex);
    } else {
        response = "ERROR: GSM Mutex Busy";
    }
    return response;
}
