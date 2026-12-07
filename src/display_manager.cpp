#include "display_manager.h"

DisplayManager displayManager;

DisplayManager::DisplayManager() : _display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET) {
    _mutex = NULL;
    _isInitialized = false;

    memset(&_state, 0, sizeof(_state));
    strncpy(_state.operatorName, "Unknown", sizeof(_state.operatorName) - 1);
    strncpy(_state.systemState, "BOOTING", sizeof(_state.systemState) - 1);
    strncpy(_state.lastActivity, "System starting...", sizeof(_state.lastActivity) - 1);
}

bool DisplayManager::init() {
    _mutex = xSemaphoreCreateMutex();
    if (_mutex == NULL) return false;

    Wire.begin(OLED_SDA, OLED_SCL);

    if (!_display.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDRESS)) {
        Serial.println("[OLED] SSD1306 allocation failed!");
        return false;
    }

    _display.clearDisplay();
    _display.setTextSize(1);
    _display.setTextColor(SSD1306_WHITE);
    _display.setCursor(10, 20);
    _display.println("SMS GATEWAY");
    _display.setCursor(10, 35);
    _display.println("Starting up...");
    _display.display();

    _isInitialized = true;
    Serial.println("[OLED] 0.96\" SSD1306 Display initialized successfully.");
    return true;
}

void DisplayManager::render() {
    if (!_isInitialized) return;

    if (xSemaphoreTake(_mutex, pdMS_TO_TICKS(100)) == pdTRUE) {
        _display.clearDisplay();

        // ----------------------------------------------------
        // Zone A: Top Header Bar (0 to 14px)
        // ----------------------------------------------------
        _display.setTextSize(1);
        _display.setCursor(0, 0);

        // Signal CSQ & Short Operator Name
        char opShort[8];
        strncpy(opShort, _state.operatorName, 7);
        opShort[7] = '\0';
        _display.printf("CSQ:%d[%s]", _state.csq, opShort);

        // WiFi & MQTT Indicators on top right
        _display.setCursor(80, 0);
        _display.printf("W:%s M:%s", 
            _state.wifiConnected ? "OK" : "X",
            _state.mqttConnected ? "OK" : "X"
        );

        _display.drawFastHLine(0, 12, 128, SSD1306_WHITE);

        // ----------------------------------------------------
        // Zone B: Main Activity Region (14 to 48px)
        // ----------------------------------------------------
        _display.setCursor(0, 16);
        _display.printf("ST: %s", _state.systemState);

        _display.setCursor(0, 28);
        _display.printf("ACT: %s", _state.lastActivity);

        _display.setCursor(0, 40);
        _display.printf("Q: %u pending", (unsigned int)_state.queueCount);

        _display.drawFastHLine(0, 50, 128, SSD1306_WHITE);

        // ----------------------------------------------------
        // Zone C: Bottom Footer Bar (52 to 64px)
        // ----------------------------------------------------
        _display.setCursor(0, 54);
        _display.printf("S:%u | R:%u | F:%u", 
            _state.sentCount, 
            _state.recvCount, 
            _state.failCount
        );

        _display.display();
        xSemaphoreGive(_mutex);
    }
}

void DisplayManager::setConnectivity(bool wifi, bool mqtt) {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        _state.wifiConnected = wifi;
        _state.mqttConnected = mqtt;
        xSemaphoreGive(_mutex);
    }
}

void DisplayManager::setGsmInfo(int csq, const char* op) {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        _state.csq = csq;
        if (op && strlen(op) > 0) {
            strncpy(_state.operatorName, op, sizeof(_state.operatorName) - 1);
        }
        xSemaphoreGive(_mutex);
    }
}

void DisplayManager::setSystemState(const char* stateStr) {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        strncpy(_state.systemState, stateStr, sizeof(_state.systemState) - 1);
        xSemaphoreGive(_mutex);
    }
}

void DisplayManager::setLastActivity(const char* activityStr) {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        strncpy(_state.lastActivity, activityStr, sizeof(_state.lastActivity) - 1);
        xSemaphoreGive(_mutex);
    }
}

void DisplayManager::setStats(size_t queue, uint32_t sent, uint32_t recv, uint32_t fail) {
    if (_mutex && xSemaphoreTake(_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        _state.queueCount = queue;
        _state.sentCount = sent;
        _state.recvCount = recv;
        _state.failCount = fail;
        xSemaphoreGive(_mutex);
    }
}
