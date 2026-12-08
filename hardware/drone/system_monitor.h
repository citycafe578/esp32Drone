#pragma once
// system_monitor.h：SystemMonitorTask：序列埠每秒印出堆疊、CPU 使用率與連線統計。
// 依賴：flight_task.h, telemetry_task.h
void SystemMonitorTask(void *pvParameters) {
    while (true) {
        if (logDumping) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
        Serial.printf(
            "\n[System] HEAP free=%u min=%u | PSRAM free=%u total=%u | Core work=%u%%\n",
            ESP.getFreeHeap(),
            ESP.getMinFreeHeap(),
            heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
            heap_caps_get_total_size(MALLOC_CAP_SPIRAM),
            flightCoreWorkPercent);
        Serial.printf("[Task] FlightTask      stack_left=%u bytes\n",
                      uxTaskGetStackHighWaterMark(flightTaskHandle) * sizeof(StackType_t));
        const uint32_t lastControlMs = lastRecvTime.load();
        const uint32_t controlAgeMs = (uint32_t) millis() - lastControlMs;
        char controlAge[11] = "n/a";
        if (lastControlMs != 0) {
            snprintf(controlAge, sizeof(controlAge), "%u", (unsigned) controlAgeMs);
        }
        Serial.printf("[Link] rx_any=%u rx_ok=%u auth_rejected=%u tx_ok=%u tx_fail=%u control_age_ms=%s\n",
                      (unsigned) rxAny, (unsigned) rxOk, (unsigned) authRejected,
                      (unsigned) txOk, (unsigned) txFail, controlAge);
        Serial.printf("[Task] SystemMonitor   stack_left=%u bytes\n",
                      uxTaskGetStackHighWaterMark(systemMonitorTaskHandle) * sizeof(StackType_t));
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

