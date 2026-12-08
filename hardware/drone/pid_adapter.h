#pragma once
// pid_adapter.h：FixedPID 轉接層：小數增益 ×1000 轉整數 (toFixed / applyGains / setupPid / runPid)。
// 依賴：control_state.h
// ── FixedPID (PlatformIO 函式庫 citycafe578/FixedPID) 轉接 ─────────────
// 函式庫全部用整數：增益 = 實際值 × PID_SCALE (1.5 → 1500)，P、I、D 內部已除回比例，
// 所以輸出單位和誤差單位相同。這裡把角度與輸出都用「千分之一單位」進出以保留解析度，
// 包成「用 double 實際單位進出」的函式，其餘飛控程式碼不用管縮放。
static inline int32_t toFixed(double v) {
    double x = v * PID_SCALE;
    if (x > 2147483000.0) x = 2147483000.0;
    if (x < -2147483000.0) x = -2147483000.0;
    return (int32_t) lround(x);
}

static void applyGains(FixedPID &pid, const AxisPID &g) {
    pid.setTunings(toFixed(g.p), toFixed(g.i), toFixed(g.d));
}

static void setupPid(FixedPID &pid, const AxisPID &g, double limit) {
    applyGains(pid, g);
    int32_t lim = toFixed(limit);
    pid.setOutputLimits(-lim, lim);
    pid.setIntegralLimits(-lim, lim);
    pid.setDerivativeOnMeasurement(true);      // D 只看量測值變化，設定值跳動 (含第一次) 不會產生突跳
}

static double runPid(FixedPID &pid, double target, double input, uint32_t dt_us) {
    return (double) pid.update(toFixed(target), toFixed(input), dt_us) / PID_SCALE;
}

