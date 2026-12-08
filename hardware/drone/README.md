# 飛機韌體 (ESP32-C3)

`main.cpp` 只剩函式庫 include、`setup()` 與 `loop()`；其餘依序載入 (順序有依賴，不要打亂)。
每個檔案開頭都有一行說明與依賴。

| 檔案 | 內容 | 除錯時看這裡 |
|---|---|---|
| `globals.h` | 解鎖旗標、油門、目標值、`Flight` 常數 (油門上限、傾角、Yaw 混控方向) | 油門上限、Yaw 方向 |
| `config.h` | 電池分壓與保護門檻、解鎖前檢查、開發者模式 (`devMode` / `thrCap`)、GPS 腳位、診斷計數 | 電池、解鎖被拒絕 |
| `flight_log.h` / `log_dump.h` | 板上高速記錄與序列埠 `d` 傾印 | 記錄格式 |
| `hw_state.h` | GPS 物件、校正 / PID 回報旗標 | |
| `packets.h` | ESP-NOW 封包結構 (需與地面站一致) | 封包欄位 |
| `control_state.h` | PID 增益、MPU 校正資料、姿態與各 PID 的 setpoint / input / output | |
| `imu_mahony.h` | Mahony 姿態濾波 (`IMU_USE_MAHONY` 可切回互補濾波、`IMU_KP` / `IMU_KI` 調參、`IMU_DEBUG_PRINT` 印出姿態) | 姿態不準、正負號 |
| `pid_adapter.h` | FixedPID 轉接 (小數 ×1000 轉整數) | PID 精度 |
| `motors.h` | 馬達腳位、PWM 頻率、MPU 低通、`writeMotorUS()` | ESC 不動、抖動 |
| `storage.h` / `mpu_cal.h` | NVS 存取、MPU 初始化與校正 | 校正、開機載入 |
| `espnow_link.h` | 收發封包：認證、ARM / KILL 與各指令、解鎖前檢查、調參 | 連線、解鎖、指令 |
| `flight_task.h` | 200 Hz 飛控迴圈：姿態、串級 PID、混控、電壓補償、馬達輸出、失聯保護 | 飛行手感、混控 |
| `geohash.h` / `telemetry_task.h` | 遙測 (GPS、電池、PID 回報、狀態旗標) | 電腦端看到的數值 |
| `system_monitor.h` | 序列埠每秒的 `[System]` / `[Link]` 狀態 | 效能、連線統計 |

PlatformIO 專案要把 `main.cpp` 和所有 `.h` 一起放進 `src/`；`link_auth.h` / `link_key.h` 來自 `../common`。
