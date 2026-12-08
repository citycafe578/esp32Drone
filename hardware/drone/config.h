#pragma once
// config.h：可調設定：GPS 腳位、電池 ADC 與保護門檻、解鎖前檢查、開發者模式 (devMode / thrCap)、診斷計數。
// 依賴：globals.h (用到 Flight::SafeThrottle)
// ── 選配感測器 (沒接就維持預設，回傳欄位填 0) ───────────────────
// GPS 模組接 UART1：模組的 TX 接 GPS_RX_PIN，模組的 RX 接 GPS_TX_PIN。設成 -1 就停用。
#define GPS_RX_PIN 20
#define GPS_TX_PIN 21
#define GPS_BAUD 9600
// 電池電壓：ADC 腳位 (設 -1 停用)，電阻分壓倍數 = (R1+R2)/R2。
// 3S 預設：GPIO2 (ADC1) 接分壓，上電阻 51k / 下電阻 10k → 倍數 6.1，12.6V 滿電時腳位約 2.07V。
// 注意 GPIO2 是 ESP32-C3 的 strapping 腳：只接電池供電時沒問題，但只插 USB、電池沒接時分壓會把它拉低；
// 若因此無法開機，請換接其他 ADC 腳，或下電阻改成 22k 以上並重算倍數。換腳位/電阻後，用三用電表量電池電壓，
// 對照遙測回報的電壓，再微調 BATTERY_DIVIDER。
#define BATTERY_ADC_PIN 2
#define BATTERY_DIVIDER 6.1f
// 電壓補償：解鎖當下的電壓當基準，電壓下降時把馬達指令 (相對 1000us 的部分) 等比放大，
// 讓同一組 PID 在滿電與快沒電時手感接近。放大倍率上限如下；沒接電池腳位就不啟用。
#define BATTERY_COMP_MAX 1.25f
volatile uint16_t batteryMv = 0;      // 濾波後的電池電壓 (mV)，0 = 未量測
float batteryRefMv = 0;               // 解鎖當下的基準電壓
volatile float battScale = 1.0f;      // 目前的補償倍率 (>= 1)

// 電池保護：設定電池串數 (0 = 停用)。每顆電芯電壓低於門檻就在遙測旗標回報 (電腦端會警告)，
// 並且電壓過低時拒絕解鎖。門檻是飛行中濾波後的電壓，已含負載壓降，請依你的電池調整。
#define BATTERY_CELLS 3
#define BATTERY_LOW_CELL_MV 3400       // 低電量警告
#define BATTERY_CRIT_CELL_MV 3200      // 嚴重不足：請立刻降落
#define BATTERY_ARM_MIN_CELL_MV 3700   // 解鎖時 (無負載) 至少要有的電壓
volatile uint8_t battLevel = 0;        // 0 正常, 1 低電量, 2 嚴重不足

// 解鎖前檢查：任何一項不通過就拒絕解鎖，原因由遙測旗標 bit5~7 回報給電腦 (持續 5 秒)。
// 1 MPU 尚未校正　2 校正中　3 電池電壓過低　4 機身沒放平　5 MPU 沒有回應 (飛控沒啟動) (傾角超過下面的限制)
#define PREARM_REQUIRE_MPU_CAL 0   // 1 = 沒校正過陀螺儀就拒絕解鎖；0 = 不強制 (校正中仍會拒絕)
#define PREARM_MAX_TILT_DEG 15.0f
volatile uint8_t armRefuse = 0;

// 開發者模式 (滿油門)：手機頁面在未解鎖時開啟 (cmd 7)：油門上限從 1400 放寬到 2000；沒解鎖時油門也會直接輸出給馬達，
// 可在接上電池時送 2000 做 ESC 校正。地面站每 0.1 秒送一包 (其中每 0.5 秒夾一包 cmd 7)，飛機重開機也會自己重新進入。
// 只存在 RAM：關閉 (cmd 8)、KILL、任何一次鎖定、0.5 秒沒收到封包或重新開機都會回到 1400。
volatile bool devMode = false;
static inline int thrCap() { return devMode ? 2000 : Flight::SafeThrottle; }

volatile bool imuOk = false;          // MPU6050 初始化成功才會啟動飛控任務
volatile uint32_t armRefuseAt = 0;

// 連線認證 (共用金鑰 + 防重放，見 hardware/common/link_auth.h)
linkauth::ReplayGuard replay;
volatile uint32_t authRejected = 0;
// 診斷計數 (序列埠 [Link] 行)：收到的所有封包 / 通過認證的 / 遙測送出成功 / 送出失敗
volatile uint32_t rxAny = 0, rxOk = 0, txOk = 0, txFail = 0;

