#ifndef SMS_QUEUE_H
#define SMS_QUEUE_H

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include "types.h"
#include "config.h"

class SMSQueueManager {
public:
    SMSQueueManager();
    bool init();
    bool enqueue(const OutboundSMS& sms);
    bool dequeue(OutboundSMS& sms);
    size_t count();
    void clear();

private:
    QueueHandle_t _queueHandle;
    SemaphoreHandle_t _mutex;
};

extern SMSQueueManager smsQueue;

#endif // SMS_QUEUE_H
