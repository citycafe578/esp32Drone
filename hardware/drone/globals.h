#pragma once
// globals.h：共用全域狀態：解鎖旗標、油門、目標值、任務 handle，以及 Flight 常數 (油門上限、傾角、Yaw 混控方向)。

bool motorArmed = false;
int throttle = 1000;
std::atomic<uint32_t> lastRecvTime{0};
int target_roll = 1500, target_pitch = 1500, target_yaw = 1500;
TaskHandle_t flightTaskHandle = nullptr;
TaskHandle_t systemMonitorTaskHandle = nullptr;
const uint8_t broadcastAddress[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
volatile uint32_t flightCoreWorkPercent = 0;

namespace Flight {
    constexpr int MaxThrottle = 1400;   // 油門上限，1300 左右可懸停
    constexpr int SafeThrottle = 1400;
    constexpr float MaxTilt = 15.0f;
    constexpr float MaxYawRate = 30.0f;
    // Yaw 混控方向 (順序 FL, FR, BL, BR)：同一條對角線上的兩顆馬達轉向相同。
    // 若實機機頭往錯的方向轉 (越修越偏)，把四個正負號整組反過來。
    constexpr int YawMix[4] = {+1, -1, -1, +1};
}


