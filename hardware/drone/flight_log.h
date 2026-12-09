#pragma once
// flight_log.h：板上高速記錄緩衝：解鎖後以 250 Hz 記錄，落地後在序列埠輸入 d 傾印。
// 依賴：config.h
// ── 板上高速記錄：解鎖後以 250 Hz 記錄最近約 10 秒，落地後從序列埠輸入 d 傾印成 CSV ──
struct LogSample {
    uint32_t t_ms;
    uint32_t control_age_ms;
    int16_t roll_cd, pitch_cd;            // 角度 (百分之一度，roll 已扣掉 90)
    int16_t gyro_roll_d10, gyro_pitch_d10;// 實際角速度 (0.1 度/秒)
    int16_t sp_roll_d10, sp_pitch_d10;    // 內環目標角速度
    int16_t out_roll_d10, out_pitch_d10;  // 內環輸出 (us x10)
    uint16_t throttle, battery_mv;
    int16_t gyro_yaw_d10, sp_yaw_d10, out_yaw_d10;
};
#define LOG_DIV 2                 // 迴圈 500 Hz，每 2 次記 1 筆 = 250 Hz，約可存 8 秒
constexpr int LOG_SAMPLES = 2048;
static LogSample logBuf[LOG_SAMPLES];
static volatile uint32_t logCount = 0;
static volatile bool logDumping = false;  // 超過 LOG_SAMPLES 就覆蓋最舊的

enum class FlightLockReason : uint8_t { None, GroundCommand, ControlTimeout, TiltLimit };

struct FlightLockEvent {
    uint32_t timeMs = 0;
    uint32_t controlAgeMs = 0;
    FlightLockReason reason = FlightLockReason::None;
};

static portMUX_TYPE flightLockMux = portMUX_INITIALIZER_UNLOCKED;
static FlightLockEvent flightLockEvent;

static void armForFlightLog() {
    portENTER_CRITICAL(&flightLockMux);
    if (!motorArmed) flightLockEvent = {};
    motorArmed = true;
    portEXIT_CRITICAL(&flightLockMux);
}

static void recordFlightLock(FlightLockReason reason, uint32_t now, uint32_t lastControl) {
    portENTER_CRITICAL(&flightLockMux);
    if (motorArmed) {
        flightLockEvent.timeMs = now;
        flightLockEvent.controlAgeMs = now - lastControl;
        flightLockEvent.reason = reason;
    }
    motorArmed = false;
    portEXIT_CRITICAL(&flightLockMux);
}

static FlightLockEvent readFlightLockEvent() {
    portENTER_CRITICAL(&flightLockMux);
    const FlightLockEvent event = flightLockEvent;
    portEXIT_CRITICAL(&flightLockMux);
    return event;
}

