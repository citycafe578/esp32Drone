#pragma once
// log_dump.h：dumpLog()：把板上記錄以 CSV 傾印到序列埠。
// 依賴：flight_log.h
// 落地後在序列埠輸入 d：傾印最近一次飛行的記錄 (CSV)，貼到試算表或分析腳本即可。
// 只在未解鎖時傾印，避免拖慢飛控。
static void dumpLog() {
    if (motorArmed) { Serial.println("[LOG] armed, refuse to dump"); return; }
    logDumping = true;
    const FlightLockEvent event = readFlightLockEvent();
    uint32_t n = logCount, count = n < LOG_SAMPLES ? n : LOG_SAMPLES, first = n - count;
    Serial.printf("[LOG] %u samples\n", (unsigned) count);
    Serial.println("t_ms,roll_cd,pitch_cd,gyro_roll_d10,gyro_pitch_d10,sp_roll_d10,sp_pitch_d10,out_roll_d10,out_pitch_d10,throttle,battery_mv,control_age_ms,gyro_yaw_d10,sp_yaw_d10,out_yaw_d10");
    for (uint32_t i = 0; i < count; i++) {
        const LogSample &l = logBuf[(first + i) % LOG_SAMPLES];
        Serial.printf("%u,%d,%d,%d,%d,%d,%d,%d,%d,%u,%u,%u,%d,%d,%d\n", (unsigned) l.t_ms, l.roll_cd, l.pitch_cd,
                      l.gyro_roll_d10, l.gyro_pitch_d10, l.sp_roll_d10, l.sp_pitch_d10,
                      l.out_roll_d10, l.out_pitch_d10, l.throttle, l.battery_mv, (unsigned) l.control_age_ms,
                      l.gyro_yaw_d10, l.sp_yaw_d10, l.out_yaw_d10);
    }
    if (event.reason != FlightLockReason::None) {
        Serial.printf("[LOCK] %u,%u,%u\n", (unsigned) event.timeMs,
                      (unsigned) event.controlAgeMs, (unsigned) event.reason);
    }
    Serial.println("[LOG] end");
    logDumping = false;
}

