# MQTT Topics & Payload Specification

This document provides complete technical specifications for all MQTT topics, message schemas, data flows, and sample payloads supported by the **ESP32 + SIM800C SMS Gateway**.

---

## Architecture Flow Overview

```text
 ┌───────────────────────────┐                      ┌───────────────────────────┐
 │   Backend / Go / Apps     │                      │      ESP32 Gateway        │
 └─────────────┬─────────────┘                      └─────────────┬─────────────┘
               │                                                  │
               │ ── Publish: sms/send ──────────────────────────► │ (Queues & sends SMS)
               │ ◄── Publish: sms/status ───────────────────────  │ (Reports status)
               │                                                  │
               │ ◄── Publish: sms/incoming ─────────────────────  │ (Emits received SMS)
               │                                                  │
               │ ◄── Publish: gateway/status ───────────────────  │ (30s Heartbeat)
               │ ◄── Publish: gateway/metrics ──────────────────  │ (5m Aggregates)
               │                                                  │
               │ ── Publish: gateway/commands ─────────────────► │ (Executes remote commands)
               │ ◄── Publish: gateway/events ───────────────────  │ (Returns event logs / AT responses)
```

---

## 1. Outbound SMS Channel (`sms/send`)

* **Topic**: `sms/send`
* **Direction**: Application/Backend $\rightarrow$ Gateway
* **Description**: Submits an SMS message to be placed into the gateway's outbound queue for transmission via the SIM800C modem.
* **QoS**: `1` (or `0`)
* **Retain**: `false`

### Schema Fields

| Field | Type | Required | Description |
|---|---|---|---|
| `id` | `String` | **Yes** | Unique client-generated tracking ID for the message (e.g. `sms-1001`) |
| `phone` | `String` | **Yes** | Recipient's phone number (National or International `+` format) |
| `message` | `String` | **Yes** | Text body of the SMS message |
| `priority` | `String` | No | Message priority tag (`normal` or `high`) |

### Example Payload
```json
{
  "id": "msg-94812",
  "phone": "+254712345678",
  "message": "Your verification code is 482910.",
  "priority": "normal"
}
```

---

## 2. SMS Status Tracking (`sms/status`)

* **Topic**: `sms/status`
* **Direction**: Gateway $\rightarrow$ Application/Backend
* **Description**: Real-time state transitions for outbound SMS messages as they move through the gateway queue.
* **QoS**: `0`
* **Retain**: `false`

### Status Lifecycle States

```text
 [queued]  ──►  [sending]  ──►  [sent] (Success)
                                  │
                                  └──►  [failed] (Max retries / Network Error)
```

### Schema Fields

| Field | Type | Description |
|---|---|---|
| `id` | `String` | Unique SMS ID corresponding to the `sms/send` request |
| `status` | `String` | Current status: `queued`, `sending`, `sent`, or `failed` |
| `detail` | `String` | *(Optional)* Reason string present only when status is `failed` |
| `timestamp` | `Number` | Unix timestamp (seconds) when status changed |

### Example Payloads

#### Status: Queued
```json
{
  "id": "msg-94812",
  "status": "queued",
  "timestamp": 1776341200
}
```

#### Status: Sent Successfully
```json
{
  "id": "msg-94812",
  "status": "sent",
  "timestamp": 1776341204
}
```

#### Status: Failed
```json
{
  "id": "msg-94812",
  "status": "failed",
  "detail": "max_retries_exceeded",
  "timestamp": 1776341215
}
```

---

## 3. Incoming SMS Channel (`sms/incoming`)

* **Topic**: `sms/incoming`
* **Direction**: Gateway $\rightarrow$ Application/Backend
* **Description**: Emitted immediately whenever a new SMS is received on the SIM card.
* **QoS**: `0`
* **Retain**: `false`

### Schema Fields

| Field | Type | Description |
|---|---|---|
| `messageId` | `String` | Gateway-generated unique ID for the incoming message |
| `from` | `String` | Sender phone number or alphanumeric Sender ID |
| `message` | `String` | Text content of received SMS |
| `timestamp` | `String` | Reception timestamp tag |

### Example Payload
```json
{
  "messageId": "rx-1776341250",
  "from": "MPESA",
  "message": "UHH8O3GFSG Confirmed. You received Ksh 500.00 from JOHN DOE.",
  "timestamp": "now"
}
```

---

## 4. Gateway Health Status (`gateway/status`)

* **Topic**: `gateway/status`
* **Direction**: Gateway $\rightarrow$ Broker/Backend
* **Description**: Periodic heartbeat (every 30 seconds) containing cellular signal, carrier info, uptime, and last-will status.
* **QoS**: `1`
* **Retain**: `true` *(Retained on broker)*

### Schema Fields

| Field | Type | Description |
|---|---|---|
| `deviceId` | `String` | Gateway hardware identifier (e.g. `gateway-001`) |
| `online` | `Boolean` | `true` when gateway is operational; `false` on unexpected disconnect (LWT) |
| `signal` | `Number` | Cellular CSQ signal strength (`0` to `31`, `99` = Unknown) |
| `operator` | `String` | Registered cellular network operator name (e.g. `Safaricom`) |
| `uptime` | `Number` | System uptime in seconds since last boot |
| `queueLength` | `Number` | Number of outbound SMS messages currently queued in memory |

### Example Payload
```json
{
  "deviceId": "gateway-001",
  "online": true,
  "signal": 24,
  "operator": "Safaricom",
  "uptime": 86420,
  "queueLength": 0
}
```

---

## 5. Gateway Aggregate Metrics (`gateway/metrics`)

* **Topic**: `gateway/metrics`
* **Direction**: Gateway $\rightarrow$ Broker/Backend
* **Description**: Published every 5 minutes to report daily throughput statistics.
* **QoS**: `0`
* **Retain**: `false`

### Schema Fields

| Field | Type | Description |
|---|---|---|
| `deviceId` | `String` | Gateway hardware identifier |
| `sentToday` | `Number` | Total outbound SMS sent successfully since midnight/boot |
| `receivedToday` | `Number` | Total inbound SMS received since midnight/boot |
| `failedToday` | `Number` | Total outbound SMS failures since midnight/boot |

### Example Payload
```json
{
  "deviceId": "gateway-001",
  "sentToday": 142,
  "receivedToday": 38,
  "failedToday": 2
}
```

---

## 6. Remote Gateway Commands (`gateway/commands`)

* **Topic**: `gateway/commands`
* **Direction**: Application/Backend $\rightarrow$ Gateway
* **Description**: Remote control topic for executing administrative tasks or raw AT commands on the gateway over the internet.
* **QoS**: `0`
* **Retain**: `false`

### Supported Commands

#### A. Remote Reboot
Restarts the ESP32 microcontroller.
```json
{
  "command": "reboot"
}
```

#### B. Clear Outbound Queue
Flushes all pending messages from the FreeRTOS outbound queue.
```json
{
  "command": "clear_queue"
}
```

#### C. Execute Raw AT Command
Sends an arbitrary AT command directly to the SIM800C modem. Response is published back on `gateway/events`.
```json
{
  "command": "send_at",
  "at": "AT+CSQ"
}
```

---

## 7. Gateway Events & Command Responses (`gateway/events`)

* **Topic**: `gateway/events`
* **Direction**: Gateway $\rightarrow$ Application/Backend
* **Description**: Diagnostic log events and AT command execution outputs.
* **QoS**: `0`
* **Retain**: `false`

### Schema Fields

| Field | Type | Description |
|---|---|---|
| `deviceId` | `String` | Gateway hardware identifier |
| `event` | `String` | Event name (`at_response`, `reboot`, `clear_queue`) |
| `details` | `String` | Execution result or AT command output |
| `timestamp` | `Number` | Event timestamp in seconds |

### Example Payload (AT Command Output)
```json
{
  "deviceId": "gateway-001",
  "event": "at_response",
  "details": "+CSQ: 24,0\r\nOK\r\n",
  "timestamp": 1776341300
}
```

---

## Summary Reference Table

| Topic | Direction | Retain | Purpose |
|---|---|---|---|
| `sms/send` | App $\rightarrow$ Gateway | No | Submit outbound SMS request |
| `sms/status` | Gateway $\rightarrow$ App | No | Track SMS state (`queued`, `sending`, `sent`, `failed`) |
| `sms/incoming` | Gateway $\rightarrow$ App | No | Receive incoming SMS payload |
| `gateway/status` | Gateway $\rightarrow$ App | **Yes** | 30-second heartbeat & LWT status |
| `gateway/metrics` | Gateway $\rightarrow$ App | No | 5-minute SMS count aggregates |
| `gateway/commands` | App $\rightarrow$ Gateway | No | Send reboot, clear_queue, or AT commands |
| `gateway/events` | Gateway $\rightarrow$ App | No | Command outputs & hardware event logs |
