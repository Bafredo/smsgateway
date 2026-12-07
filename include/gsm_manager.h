#ifndef GSM_MANAGER_H
#define GSM_MANAGER_H

#include <Arduino.h>
#define TINY_GSM_MODEM_SIM800
#include <TinyGsmClient.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "config.h"
#include "types.h"

class GSMManager {
public:
    GSMManager();
    bool initHardware();
    bool initModem();
    bool waitForNetwork(uint32_t timeoutMs = 60000);
    
    int getSignalQuality();
    String getOperator();
    bool sendSMS(const char* phone, const char* message);
    
    // Incoming SMS polling / notification check
    void checkIncomingSMS();
    
    // Command execution helper
    String executeRawAT(const String& cmd, uint32_t timeoutMs = 2000);

    SemaphoreHandle_t getMutex() { return _gsmMutex; }

    // Metrics counters
    GatewayMetrics metrics;

private:
    TinyGsm* _modem;
    SemaphoreHandle_t _gsmMutex;
    bool _isInitialized;
};

extern GSMManager gsmManager;

#endif // GSM_MANAGER_H
