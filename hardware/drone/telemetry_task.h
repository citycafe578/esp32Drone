#pragma once
// telemetry_task.h：TelemetryTask：GPS 解析、電池取樣、PID 回報與遙測封包送出。
// 依賴：geohash.h, espnow_link.h
static const char *const kAxisNames[5] = {"roll", "pitch", "yaw", "rate_roll", "rate_pitch"};
static const AxisPID *const kAxisPids[5] = {&rollPID, &pitchPID, &yawPID, &rate_rollPID, &rate_pitchPID};

// 每 20 ms 讀 GPS；每 200 ms 把姿態 / 解鎖 / GPS / 電池回傳給地面站；被要求時回報 PID
void TelemetryTask(void *pvParameters) {
    int tick = 0;
    while (true) {
        while (GPS_RX_PIN >= 0 && gpsSerial.available()) gps.encode(gpsSerial.read());

        if (BATTERY_ADC_PIN >= 0) {   // 慢速濾波 (約 1 秒)，避免油門瞬間的電壓突降讓補償抖動
            float mv = analogReadMilliVolts(BATTERY_ADC_PIN) * BATTERY_DIVIDER;
            batteryMv = (batteryMv == 0) ? (uint16_t) mv : (uint16_t) (batteryMv * 0.98f + mv * 0.02f);
#if BATTERY_CELLS > 0
            uint32_t perCell = batteryMv / BATTERY_CELLS;
            battLevel = perCell < BATTERY_CRIT_CELL_MV ? 2 : (perCell < BATTERY_LOW_CELL_MV ? 1 : 0);
#endif
        }

        if (pidReportReq) {
            pidReportReq = false;
            for (int k = 0; k < 5; k++) {
                ESPNowPidReportPacket rp;
                memset(&rp, 0, sizeof(rp));
                rp.type = 4;
                strncpy(rp.axis, kAxisNames[k], sizeof(rp.axis) - 1);
                rp.p = kAxisPids[k]->p; rp.i = kAxisPids[k]->i; rp.d = kAxisPids[k]->d;
                esp_now_send(broadcastAddress, (uint8_t *) &rp, sizeof(rp));
                vTaskDelay(pdMS_TO_TICKS(8));
            }
        }

        if (++tick >= 10) {
            tick = 0;
            ESPNowTelemetryPacket pk;
            memset(&pk, 0, sizeof(pk));
            pk.type = 2;
            pk.roll_cd = (int16_t) ((roll - 90.0f) * 100.0f);   // 水平時 roll 約為 90，這裡扣掉
            pk.pitch_cd = (int16_t) (pitch * 100.0f);
            pk.flags = (motorArmed ? 1 : 0) | (calibrating ? 2 : 0) | (mpuCalibrated ? 4 : 0)
                     | (battLevel >= 1 ? 8 : 0) | (battLevel >= 2 ? 16 : 0)
                     | ((millis() - armRefuseAt < 5000 && armRefuse ? armRefuse : (devMode ? 7 : 0)) << 5);
            if (GPS_RX_PIN >= 0) {
                pk.sats = gps.satellites.isValid() ? (uint8_t) gps.satellites.value() : 0;
                if (gps.location.isValid() && gps.location.age() < 2000) {
                    geohashEncode(gps.location.lat(), gps.location.lng(), 9, pk.geohash);
                    if (gps.course.isValid()) pk.heading = (int16_t) gps.course.deg();
                    if (gps.altitude.isValid()) pk.alt_cm = (int16_t) constrain(gps.altitude.meters() * 100.0, -32000, 32000);
                    if (gps.speed.isValid()) pk.speed_cms = (uint16_t) constrain(gps.speed.mps() * 100.0, 0, 65000);
                }
            }
            pk.battery_mv = batteryMv;
            esp_now_send(broadcastAddress, (uint8_t *) &pk, sizeof(pk));
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

