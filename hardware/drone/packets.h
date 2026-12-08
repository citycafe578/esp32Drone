#pragma once
// packets.h：ESP-NOW 封包結構 (控制、PID 請求/回報、調參、遙測)。定義需與地面站一致。
// 依賴：—
#pragma pack(1)
struct ESPNowControlPacket{ // 飛行控制
    uint8_t type;
    uint16_t throttle;
    int16_t roll;
    int16_t pitch;
    int16_t yaw;
    int16_t cmd;       // 0:正常, 1:ARM, 2:KILL, 3:校正MPU, 4:清除MPU
};

struct ESPNowRequestPacket { // 地面站 -> 飛機：type 3 = 請回報目前 PID
    uint8_t type;
};

struct ESPNowPidReportPacket { // 飛機 -> 地面站：type 4 = 單一軸的 PID
    uint8_t type;
    char axis[16];
    float p;
    float i;
    float d;
};

struct ESPNowTunePacket { // turning
    uint8_t type;
    char axis[16];
    float p;
    float i;
    float d;
};

struct ESPNowTelemetryPacket{ // 飛機 -> 地面站 (type = 2)；欄位定義見 docs/telemetry-protocol.md
    uint8_t type;          // 固定 2
    char geohash[12];      // 沒有定位時整個為 0
    int16_t heading;       // 度 (0=北, 順時針)
    int16_t alt_cm;        // 公分
    uint16_t speed_cms;    // 公分/秒
    uint16_t battery_mv;   // 毫伏 (0 = 未量測)
    uint8_t sats;
    int16_t roll_cd;       // 百分之一度
    int16_t pitch_cd;
    uint8_t flags;         // bit0 = 飛機已解鎖, bit1 = MPU 校正中, bit2 = MPU 已校正
};
#pragma pack()

