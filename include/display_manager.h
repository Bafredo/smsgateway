#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "config.h"

struct DisplayState {
    bool wifiConnected;
    bool mqttConnected;
    int csq;
    char operatorName[32];
    char systemState[32];
    char lastActivity[64];
    size_t queueCount;
    uint32_t sentCount;
    uint32_t recvCount;
    uint32_t failCount;
};

class DisplayManager {
public:
    DisplayManager();
    bool init();
    void render();

    // Thread-safe update setters
    void setConnectivity(bool wifi, bool mqtt);
    void setGsmInfo(int csq, const char* op);
    void setSystemState(const char* stateStr);
    void setLastActivity(const char* activityStr);
    void setStats(size_t queue, uint32_t sent, uint32_t recv, uint32_t fail);

private:
    Adafruit_SSD1306 _display;
    SemaphoreHandle_t _mutex;
    DisplayState _state;
    bool _isInitialized;
};

extern DisplayManager displayManager;

#endif // DISPLAY_MANAGER_H
