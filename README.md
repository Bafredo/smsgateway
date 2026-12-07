# MQTT-Based SMS Gateway (ESP32 + SIM800C)

A production-ready, self-hosted SMS Gateway connecting cellular GSM networks with modern backend infrastructure via standard MQTT protocols.

---

## 1. System Architecture Overview

```text
  [Backend / App]  ◄─── MQTT ───►  [ Mosquitto Broker ]
                                           ▲
                                           │ MQTT (WiFi)
                                           ▼
                                    [ ESP32 Gateway ]
                                           ▲
                                           │ UART (AT Commands)
                                           ▼
                                   [ SIM800C GSM Modem ]
                                           │
                                     Cellular Net
                                           │
                                       [ Phone ]
```

> 📖 **Full Specification**: Detailed topic JSON schemas and payload examples are available in [`docs/MQTT_TOPICS.md`](file:///Users/fred/Desktop/personal/smsgateway/docs/MQTT_TOPICS.md).

---

## 2. Hardware Wiring Diagram

Connect the ESP32 DevKit to the SIM800C GSM Modem module as follows:

| ESP32 Pin | Connected Module / Pin | Description |
|---|---|---|
| **GPIO 16** (RX2) | **SIM800C TXD** | SIM800 Serial Transmit |
| **GPIO 17** (TX2) | **SIM800C RXD** | SIM800 Serial Receive |
| **GPIO 4** | **SIM800C PWRKEY** | Power Key (Pulse to Power On) |
| **GPIO 0** | **Built-in BOOT Button** | AP Config Trigger (Hold **BOOT button** for 1.5s) |
| **GPIO 21** | **OLED SDA** | I2C Data Line (0.96" SSD1306 Display) |
| **GPIO 22** | **OLED SCL** | I2C Clock Line (0.96" SSD1306 Display) |
| **3.3V / 5V** | **OLED VCC** | OLED Power Supply |
| **GND** | **GND** | Common Ground (**Mandatory**) |
| **External 5V 2A+** | **SIM800C VCC** | External Power Supply (**2A+ Peak**) |

---

## 2.1 WiFi & MQTT Access Point Setup Web Portal

You can configure WiFi SSID/Password and MQTT Broker details dynamically over the air without re-flashing code:

1. **Trigger Configuration Portal**: Press the **External Push Button (GPIO 13)** at startup or anytime during operation.
2. **Connect to WiFi AP**:
   - **SSID**: `SMS_Gateway_AP`
   - **Password**: `12345678`
3. **Open Setup Web Page**:
   - Navigate to `http://192.168.4.1` (or allow the Captive Portal popup on your phone/PC).
4. **Save Credentials**: Enter your local WiFi name/password and MQTT Broker IP address, then click **Save & Restart**. Credentials are stored permanently in non-volatile flash memory (NVS).

---

## 3. Starting the Mosquitto MQTT Broker

1. Make sure **Docker** and **Docker Compose** are installed.
2. Launch the broker:
   ```bash
   docker-compose up -d
   ```
3. Verify the broker is running:
   ```bash
   docker-compose ps
   ```
   * MQTT Port: `1883`
   * WebSocket Port: `9001`

---

## 4. Firmware Build & Flashing Instructions

1. Install **VS Code** with the **PlatformIO** extension (or PlatformIO CLI).
2. Update WiFi & MQTT Broker credentials in `include/config.h`:
   ```cpp
   #define WIFI_SSID           "YOUR_WIFI_NAME"
   #define WIFI_PASSWORD       "YOUR_WIFI_PASSWORD"
   #define MQTT_BROKER_HOST    "192.168.1.100" // IP of machine running Docker broker
   ```
3. Connect your ESP32 board via USB.
4. Build and upload firmware:
   ```bash
   pio run --target upload
   ```
5. Open Serial Monitor (115200 baud):
   ```bash
   pio device monitor
   ```

---

## 5. MQTT Topic & Interaction Specifications

### 5.1 Outbound SMS

To send an SMS, publish a JSON payload to `sms/send`.

* **Topic**: `sms/send`
* **Payload**:
  ```json
  {
    "id": "msg-1001",
    "phone": "+254712345678",
    "message": "Hello World from MQTT Gateway!",
    "priority": "normal"
  }
  ```

#### Example using CLI (`mosquitto_pub`):
```bash
mosquitto_pub -h localhost -p 1883 -t "sms/send" -m '{
  "id": "msg-1001",
  "phone": "+254712345678",
  "message": "Hello from CLI!",
  "priority": "normal"
}'
```

---

### 5.2 SMS Status Tracking

The gateway reports real-time state changes for each outbound message on `sms/status`.

* **Topic**: `sms/status`
* **Payload**:
  ```json
  {
    "id": "msg-1001",
    "status": "sent",
    "timestamp": 1776340800
  }
  ```

Possible `status` values:
* `queued`: Placed in gateway's local memory buffer.
* `sending`: Currently issuing AT commands to SIM800C.
* `sent`: Successfully delivered to cellular network (+CMGS confirmation).
* `failed`: Delivery failed after maximum retry attempts.

#### Monitor statuses CLI (`mosquitto_sub`):
```bash
mosquitto_sub -h localhost -p 1883 -t "sms/status" -v
```

---

### 5.3 Incoming SMS

When an SMS arrives at the SIM card, the gateway parses it, publishes it to MQTT, and purges it from SIM memory.

* **Topic**: `sms/incoming`
* **Payload**:
  ```json
  {
    "messageId": "rx-1776340912",
    "from": "+254700000000",
    "message": "BALANCE",
    "timestamp": "now"
  }
  ```

#### Listen for incoming messages CLI:
```bash
mosquitto_sub -h localhost -p 1883 -t "sms/incoming" -v
```

---

### 5.4 Gateway Health & Status Reporting

The gateway publishes heartbeats every 30 seconds to `gateway/status`.

* **Topic**: `gateway/status`
* **Payload**:
  ```json
  {
    "deviceId": "gateway-001",
    "online": true,
    "signal": 24,
    "operator": "Safaricom",
    "uptime": 10234,
    "queueLength": 0
  }
  ```
* **Signal Quality (CSQ)**: `0` (No Signal) to `31` (Excellent). `99` indicates unknown.

---

### 5.5 Gateway Metrics Reporting

Every 5 minutes, aggregate counter metrics are published to `gateway/metrics`.

* **Topic**: `gateway/metrics`
* **Payload**:
  ```json
  {
    "deviceId": "gateway-001",
    "sentToday": 42,
    "receivedToday": 15,
    "failedToday": 1
  }
  ```

---

### 5.6 Remote Hardware Control & AT Commands Over MQTT

You can execute control functions or send raw AT commands to the SIM800C modem over the internet/MQTT.

* **Topic**: `gateway/commands`

#### 1. Remote Reboot ESP32:
```bash
mosquitto_pub -h localhost -t "gateway/commands" -m '{"command": "reboot"}'
```

#### 2. Clear Outbound SMS Queue:
```bash
mosquitto_pub -h localhost -t "gateway/commands" -m '{"command": "clear_queue"}'
```

#### 3. Execute Raw AT Command on SIM800C:
```bash
mosquitto_pub -h localhost -t "gateway/commands" -m '{
  "command": "send_at",
  "at": "AT+CSQ"
}'
```

#### Response for AT Command (`gateway/events`):
```json
{
  "deviceId": "gateway-001",
  "event": "at_response",
  "details": "+CSQ: 24,0\r\nOK\r\n",
  "timestamp": 1776341200
}
```

---

## 6. Verification & End-to-End Test Workflow

1. Start Mosquitto broker:
   `docker-compose up -d`
2. Flash ESP32 and ensure connection to WiFi & Mosquitto.
3. Open a terminal to monitor all gateway topics:
   ```bash
   mosquitto_sub -h localhost -t "#" -v
   ```
4. Send an SMS through the Gateway:
   ```bash
   mosquitto_pub -h localhost -t "sms/send" -m '{"id":"test-1","phone":"+254712345678","message":"Hello from Gateway"}'
   ```
5. Check terminal output for status progression: `queued` -> `sending` -> `sent`.
