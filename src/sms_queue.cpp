#include "sms_queue.h"

SMSQueueManager smsQueue;

SMSQueueManager::SMSQueueManager() {
    _queueHandle = NULL;
    _mutex = NULL;
}

bool SMSQueueManager::init() {
    _queueHandle = xQueueCreate(SMS_QUEUE_CAPACITY, sizeof(OutboundSMS));
    _mutex = xSemaphoreCreateMutex();
    return (_queueHandle != NULL && _mutex != NULL);
}

bool SMSQueueManager::enqueue(const OutboundSMS& sms) {
    if (_queueHandle == NULL) return false;
    // Send to FreeRTOS queue without blocking indefinitely
    BaseType_t res = xQueueSend(_queueHandle, &sms, pdMS_TO_TICKS(500));
    return (res == pdPASS);
}

bool SMSQueueManager::dequeue(OutboundSMS& sms) {
    if (_queueHandle == NULL) return false;
    BaseType_t res = xQueueReceive(_queueHandle, &sms, pdMS_TO_TICKS(100));
    return (res == pdPASS);
}

size_t SMSQueueManager::count() {
    if (_queueHandle == NULL) return 0;
    return (size_t)uxQueueMessagesWaiting(_queueHandle);
}

void SMSQueueManager::clear() {
    if (_queueHandle == NULL) return;
    xQueueReset(_queueHandle);
}
