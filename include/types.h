#ifndef TYPES_H
#define TYPES_H

#include <Arduino.h>

// Gateway Execution State Machine
enum GatewayState {
    STATE_BOOT,
    STATE_INIT_SIM,
    STATE_REGISTER_NETWORK,
    STATE_CONNECT_WIFI,
    STATE_CONNECT_MQTT,
    STATE_READY,
    STATE_RECOVERY
};

// Outbound SMS message structure
struct OutboundSMS {
    char id[64];
    char phone[32];
    char message[512];
    char priority[16];
    uint8_t retries;
    uint32_t createdAt;
};

// Gateway Metrics Tracking
struct GatewayMetrics {
    uint32_t sentToday;
    uint32_t receivedToday;
    uint32_t failedToday;
    uint32_t lastResetTime;
};

#endif // TYPES_H
