#include "wifi_config_portal.h"
#include "display_manager.h"

WiFiConfigPortal configPortal;

WiFiConfigPortal::WiFiConfigPortal() : _server(80) {
    _apActive = false;
    memset(&_config, 0, sizeof(_config));
}

void WiFiConfigPortal::initStorage() {
    _prefs.begin("smsgw", false);
    
    String sSSID = _prefs.getString("ssid", WIFI_SSID);
    String sPass = _prefs.getString("wpass", WIFI_PASSWORD);
    String sMHost = _prefs.getString("mhost", MQTT_BROKER_HOST);
    uint16_t mPort = _prefs.getUShort("mport", MQTT_BROKER_PORT);
    String sMUser = _prefs.getString("muser", MQTT_USERNAME);
    String sMPass = _prefs.getString("mpass", MQTT_PASSWORD);

    strncpy(_config.wifiSSID, sSSID.c_str(), sizeof(_config.wifiSSID) - 1);
    strncpy(_config.wifiPass, sPass.c_str(), sizeof(_config.wifiPass) - 1);
    strncpy(_config.mqttHost, sMHost.c_str(), sizeof(_config.mqttHost) - 1);
    _config.mqttPort = mPort;
    strncpy(_config.mqttUser, sMUser.c_str(), sizeof(_config.mqttUser) - 1);
    strncpy(_config.mqttPass, sMPass.c_str(), sizeof(_config.mqttPass) - 1);

    _prefs.end();
}

SystemConfig WiFiConfigPortal::getConfig() {
    return _config;
}

void WiFiConfigPortal::saveConfig(const SystemConfig& config) {
    _prefs.begin("smsgw", false);
    _prefs.putString("ssid", config.wifiSSID);
    _prefs.putString("wpass", config.wifiPass);
    _prefs.putString("mhost", config.mqttHost);
    _prefs.putUShort("mport", config.mqttPort);
    _prefs.putString("muser", config.mqttUser);
    _prefs.putString("mpass", config.mqttPass);
    _prefs.end();

    _config = config;
    Serial.println("[ConfigPortal] New credentials saved to NVS!");
}

void WiFiConfigPortal::startAP() {
    _apActive = true;

    WiFi.disconnect(true);
    WiFi.mode(WIFI_AP);
    IPAddress apIP(192, 168, 4, 1);
    WiFi.softAPConfig(apIP, apIP, IPAddress(255, 255, 255, 0));
    WiFi.softAP(AP_SSID, AP_PASSWORD);

    // Captive Portal DNS setup
    _dnsServer.start(53, "*", apIP);

    setupRoutes();
    _server.begin();

    Serial.printf("[ConfigPortal] AP Started! SSID: %s | IP: 192.168.4.1\n", AP_SSID);

    // Update OLED Display
    displayManager.setSystemState("AP CONFIG");
    displayManager.setLastActivity("AP:192.168.4.1");
}

void WiFiConfigPortal::setupRoutes() {
    _server.on("/", HTTP_GET, std::bind(&WiFiConfigPortal::handleRoot, this));
    _server.on("/save", HTTP_POST, std::bind(&WiFiConfigPortal::handleSave, this));
    _server.onNotFound(std::bind(&WiFiConfigPortal::handleNotFound, this));
}

void WiFiConfigPortal::handleRoot() {
    String html = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width, initial-scale=1'>";
    html += "<style>";
    html += "body { font-family: -apple-system, sans-serif; background: #0f172a; color: #f8fafc; margin: 0; padding: 20px; }";
    html += ".card { max-width: 400px; margin: 0 auto; background: #1e293b; padding: 24px; border-radius: 12px; box-shadow: 0 4px 12px rgba(0,0,0,0.3); }";
    html += "h2 { color: #38bdf8; text-align: center; margin-top: 0; }";
    html += "label { font-size: 13px; font-weight: 600; color: #94a3b8; display: block; margin-top: 12px; }";
    html += "input { width: 100%; padding: 10px; margin-top: 4px; border-radius: 6px; border: 1px solid #334155; background: #0f172a; color: #fff; box-sizing: border-box; }";
    html += "button { width: 100%; padding: 12px; margin-top: 20px; border: none; border-radius: 6px; background: #0284c7; color: #fff; font-weight: bold; font-size: 15px; cursor: pointer; }";
    html += "button:hover { background: #0369a1; }";
    html += "</style></head><body>";
    html += "<div class='card'>";
    html += "<h2>SMS Gateway Setup</h2>";
    html += "<form action='/save' method='POST'>";
    
    html += "<label>WiFi SSID</label>";
    html += "<input type='text' name='ssid' value='" + String(_config.wifiSSID) + "' required>";
    
    html += "<label>WiFi Password</label>";
    html += "<input type='password' name='wpass' value='" + String(_config.wifiPass) + "'>";
    
    html += "<label>MQTT Broker Host / IP</label>";
    html += "<input type='text' name='mhost' value='" + String(_config.mqttHost) + "' required>";
    
    html += "<label>MQTT Port</label>";
    html += "<input type='number' name='mport' value='" + String(_config.mqttPort) + "' required>";
    
    html += "<label>MQTT Username (Optional)</label>";
    html += "<input type='text' name='muser' value='" + String(_config.mqttUser) + "'>";
    
    html += "<label>MQTT Password (Optional)</label>";
    html += "<input type='password' name='mpass' value='" + String(_config.mqttPass) + "'>";
    
    html += "<button type='submit'>Save & Restart</button>";
    html += "</form></div></body></html>";

    _server.send(200, "text/html", html);
}

void WiFiConfigPortal::handleSave() {
    SystemConfig newCfg;
    memset(&newCfg, 0, sizeof(newCfg));

    strncpy(newCfg.wifiSSID, _server.arg("ssid").c_str(), sizeof(newCfg.wifiSSID) - 1);
    strncpy(newCfg.wifiPass, _server.arg("wpass").c_str(), sizeof(newCfg.wifiPass) - 1);
    strncpy(newCfg.mqttHost, _server.arg("mhost").c_str(), sizeof(newCfg.mqttHost) - 1);
    newCfg.mqttPort = (uint16_t)_server.arg("mport").toInt();
    strncpy(newCfg.mqttUser, _server.arg("muser").c_str(), sizeof(newCfg.mqttUser) - 1);
    strncpy(newCfg.mqttPass, _server.arg("mpass").c_str(), sizeof(newCfg.mqttPass) - 1);

    saveConfig(newCfg);

    String resp = "<!DOCTYPE html><html><head><meta name='viewport' content='width=device-width, initial-scale=1'>";
    resp += "<style>body{font-family:sans-serif;background:#0f172a;color:#f8fafc;text-align:center;padding:50px;}</style></head><body>";
    resp += "<h2 style='color:#4ade80;'>Configuration Saved!</h2>";
    resp += "<p>Rebooting gateway to connect to <b>" + String(newCfg.wifiSSID) + "</b>...</p>";
    resp += "</body></html>";

    _server.send(200, "text/html", resp);

    displayManager.setSystemState("SAVED! REBOOT");
    delay(2000);
    ESP.restart();
}

void WiFiConfigPortal::handleNotFound() {
    // Redirect captive portal requests to root
    _server.sendHeader("Location", "http://192.168.4.1/", true);
    _server.send(302, "text/plain", "");
}

void WiFiConfigPortal::handleClient() {
    if (_apActive) {
        _dnsServer.processNextRequest();
        _server.handleClient();
    }
}
