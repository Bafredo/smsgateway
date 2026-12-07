#ifndef WIFI_CONFIG_PORTAL_H
#define WIFI_CONFIG_PORTAL_H

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include "config.h"

struct SystemConfig {
    char wifiSSID[64];
    char wifiPass[64];
    char mqttHost[64];
    uint16_t mqttPort;
    char mqttUser[32];
    char mqttPass[32];
};

class WiFiConfigPortal {
public:
    WiFiConfigPortal();
    void initStorage();
    SystemConfig getConfig();
    void saveConfig(const SystemConfig& config);
    
    // Start Access Point & Captive Web Server
    void startAP();
    void handleClient();
    bool isAPModeActive() const { return _apActive; }

private:
    Preferences _prefs;
    WebServer _server;
    DNSServer _dnsServer;
    SystemConfig _config;
    bool _apActive;

    void setupRoutes();
    void handleRoot();
    void handleSave();
    void handleNotFound();
};

extern WiFiConfigPortal configPortal;

#endif // WIFI_CONFIG_PORTAL_H
