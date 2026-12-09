# ESP32 Drone 系統架構

## 整體連線

```mermaid
flowchart LR
    Pad["USB／藍牙搖桿"] --> UI["React 桌面控制頁"]
    UI <-->|"Socket.IO + HTTP"| Bridge["Python bridge"]
    Bridge <-->|"USB Serial 或 Wi-Fi"| Ground["ESP32 地面站"]
    Phone["手機控制頁與調參頁"] <-->|"地面站 Wi-Fi AP"| Ground
    Ground <-->|"ESP-NOW 一般模式或 LR"| Drone["ESP32-C3 飛機"]
    Drone --> Motors["四路 PWM → ESC 與馬達"]
    Imu["MPU6050 · I²C"] --> Drone
    GPS["選配 GPS · UART"] --> Drone
    Battery["電池分壓 · ADC"] --> Drone
    Camera["電腦相機"] --> Bridge
```

## 地面站軟體與資料

```mermaid
flowchart TB
    subgraph Web["React 地面站"]
        UI["搖桿、HUD、地圖與設定"]
        Records["飛行紀錄與 CSV 分析"]
    end
    subgraph Backend["Python bridge"]
        Control["control.py · 控制與解鎖確認"]
        Link["link.py · USB／Wi-Fi 連線"]
        Telemetry["telemetry.py · 定位、起飛點、航跡"]
        Tuning["tuning.py · PID／MPU"]
        Camera["camera.py · OpenCV／MJPEG"]
        Sim["sim.py · 模擬 GPS"]
    end
    UI -->|"control_signal"| Control
    Control <--> Link
    Tuning <--> Link
    Link <-->|"控制、設定與狀態"| Ground["ESP32 地面站"]
    Link -->|GEO| Telemetry
    Sim --> Telemetry
    Telemetry -->|telemetry| UI
    Control -->|"control_state / alert"| UI
    Camera -->|MJPEG| UI
    UI <-->|"讀寫設定"| Settings[("data/settings.json")]
    Telemetry --> Flights[("data/flights")]
    Flights --> Records
```

## 控制封包與解鎖時序

一般控制由桌面橋接程式定時送出。速度模式在橋接程式縮小橫滾與俯仰輸入。USB 幀附 CRC，ESP-NOW 上行另外附連線認證與計數器。

```mermaid
sequenceDiagram
    participant U as 桌面或手機
    participant G as ESP32 地面站
    participant D as ESP32-C3 飛控
    U->>G: 低油門時請求解鎖
    G->>G: 檢查目前模式與飛機狀態
    G-->>U: 確認解鎖中
    G->>D: 帶認證的 ARM 指令
    D->>D: 檢查 IMU、傾角與可用的電池電壓
    alt 收到飛機確認
        D-->>G: 遙測回報已解鎖
        G-->>U: 顯示 ARMED
        U->>G: 搖桿輸入
        G->>D: 轉送操控輸入
    else 飛機拒絕或等待逾時
        G->>D: 發送鎖定
        G-->>U: 顯示未確認或拒絕原因
    end
```

## USB 與 LR 模式切換

```mermaid
stateDiagram-v2
    state "一般 ESP-NOW" as Normal
    state "確認 LR" as Checking
    state "LR 已啟用" as LR
    state "回復一般模式" as Returning
    [*] --> Normal
    Normal --> Checking: 有效 USB 心跳且兩端可安全切換
    Checking --> LR: 收到已驗證的 LR 探測回覆
    Checking --> Returning: 協商逾時或 USB 離線
    LR --> Returning: 鎖定後偵測到 USB 或 LR 失效
    Returning --> Normal: 回復一般發送介面並等待飛機回復
```

手機熱點使用一般 Wi-Fi。桌面以 USB 取得 LR 鏈路時，地面站使用 STA 介面發收 ESP-NOW，並限制手機操控和調參。解鎖期間維持目前的無線模式，控制中斷時先走失聯保護。

## 三軸飛控與混控

```mermaid
flowchart LR
    IMU["MPU6050"] --> Est["Mahony 姿態估測"]
    IMU --> Gyro["校正後的角速度"]
    StickRP["Roll／Pitch 搖桿輸入"] --> AngleTarget["Roll／Pitch 目標角度"]
    AngleTarget --> Outer["角度外環 PID"]
    Est --> Outer
    Outer --> Rate["Roll／Pitch 目標角速度"]
    Rate --> Inner["Roll／Pitch 角速度內環 PID"]
    Gyro --> Inner
    StickY["Yaw 搖桿輸入"] --> Yaw["Yaw 角速度 PID"]
    Gyro --> Yaw
    Inner --> Mix["四軸混控與輸出限幅"]
    Yaw --> Mix
    Throttle["油門與電壓補償"] --> Mix
    Guards["鎖定、控制失聯、傾角保護"] --> Output["馬達輸出條件"]
    Mix --> Output
    Output --> ESC["四路 PWM → ESC"]
```

`FlightTask` 排程設定為 2 ms，PID 與姿態估測使用量到的時間差。ESP-NOW 收包、飛控迴圈與遙測各有自己的執行入口。Yaw 控制目標是角速度。

## PID 調整、飛行紀錄與離線分析

```mermaid
flowchart LR
    Tune["桌面 PID／MPU 頁"] --> Bridge["Python bridge"]
    Phone["手機調參頁"] --> Ground["ESP32 地面站"]
    Bridge --> Ground
    Ground -->|"查詢、校正或更新"| Drone["飛機韌體"]
    Drone -->|"增益更新後寫入"| Store[("飛機 NVS")]
    Drone --> Board[("板上環形取樣緩衝")]
    Board -->|"鎖定後透過飛機 USB 輸入 d"| CSV["飛控 CSV"]
    CSV --> Browser["網頁匯入 · 三軸角速度與 PID"]
    Drone -->|"GPS／Geohash"| Ground
    Ground --> Bridge
    Bridge --> Trail[("航跡 JSON")]
    Trail --> Browser
```

CSV 透過飛機自身的 USB 匯出。記錄有 `control_age_ms` 時可繪製同時間軸的封包年齡。新版 15 欄加入 Yaw，舊版 11／12 欄仍可查看 Roll 與 Pitch。CSV 有鎖定事件時可在圖中標記，目前飛機收到地面站鎖定指令時會寫入事件。

## GPS、起飛點與告警

```mermaid
flowchart LR
    GPS["飛機 GPS 定位"] --> Parse["橋接程式：解析 Geohash 與遙測"]
    Sim["模擬器或遙測 API"] --> Parse
    Parse --> Fix["地圖位置、航跡與航跡方向"]
    Parse --> Alt["遙測高度"]
    H["地圖 H 按鈕"] --> Home["設定起飛點與可用的高度基準"]
    Fix --> Fence["比較起飛點距離與圍欄半徑"]
    Home --> Fence
    Alt --> Warn["比較相對高度與告警門檻"]
    Home --> Warn
    Fence --> HUD["地圖警戒圈與告警"]
    Warn --> HUD
```

## 目前的後端模組 (`apps/bridge`)

| 模組 | 職責 |
|---|---|
| `server.py` | Flask / Socket.IO 入口，只負責路由與接線 |
| `configs.py` | `data/settings.json` 的唯一讀寫點 (thread-safe、原子寫入、舊格式自動遷移) |
| `protocol.py` | 控制封包與遙測文字格式的定義 |
| `link.py` | 與地面站的連線：`WifiLink` (WebSocket + HTTP) / `SerialLink`，可熱切換 |
| `control.py` | 固定頻率送控制、解鎖條件 (油門最低)、緊急停止、失聯自動鎖定 |
| `tuning.py` | 透過 USB 序列幀或 Wi-Fi HTTP 查詢與更新 PID，發送 MPU 校正指令 |
| `telemetry.py` | Geohash 解碼、航向推算、起飛點、軌跡、飛行紀錄 |
| `geohash.py` / `geo.py` | 純函式工具 |
| `camera.py` | 單一擷取執行緒 + 翻轉 / 銳化 / 灰階 + MJPEG |
| `sim.py` | GPS 模擬器 |

## HTTP / Socket.IO API

| 端點 | 說明 |
|---|---|
| `GET /settings`、`POST /settings/<section>` | 讀寫設定 (`otherSettings`、`droneSettings`、`axisMapping`、`btnMapping`、`joystickIndex`、`waypoints`) |
| `GET /video_feed`、`GET /list_cameras`、`POST /set_camera`、`/pause_camera`、`/resume_camera` | 相機 |
| `GET /get_ports`、`POST /set_port`、`GET/POST /link` | 地面站連線 |
| `GET/POST /telemetry`、`POST /home`、`POST /trail/clear`、`POST /map/clear`、`POST /sim` | 遙測與地圖狀態 |
| `GET /tuning`、`POST /tuning/pid`、`POST /tuning/mpu/calibrate`、`/tuning/mpu/clear` | 透過 USB 或 Wi-Fi 進行 PID 調參與 MPU 校正 |
| `GET/POST /waypoints` | 航點 |
| `GET /flights`、`GET/DELETE /flights/<id>`、`POST /flights/stop` | 飛行紀錄 |
| Socket.IO ← `control_signal` | 搖桿訊號 (前端 20 Hz) |
| Socket.IO → `telemetry` / `control_state` / `alert` | 遙測、ARM 與連線狀態、警報 |

## 功能邊界

- 定高、定點、航點自動飛行、自動返航、自動降落和主動避障尚未接入飛控。現有航點用於規劃和儲存，現有圍欄用於顯示和告警。
- 氣壓高度、下視測距與最長有效控制封包間隔已有網頁欄位，尚待韌體與橋接程式供應。
- GPS 與電池遙測需要對應的實體連接。腳位和電池配置見 [飛機設定](../hardware/drone/config.h)。

## 序列協定 (電腦 <-> 地面站 ESP32)

幀格式：`0xA5 0x5A | type | len | payload | crc8` (CRC-8 poly 0x07，範圍 type..payload)。
實作：`hardware/ground/serial_link.h` 與 `apps/bridge/protocol.py`，兩邊以 `tests/test_firmware_protocol.py` 互相驗證。

| type | 方向 | payload |
|------|------|---------|
| `0x01` CONTROL | PC → 地面站 | `<Hhhhh` throttle, roll, pitch, yaw, cmd (0 一般 / 1 ARM / 2 KILL / 3 MPU 校正 / 4 清除校正) |
| `0x02` TUNE | PC → 地面站 | `<16sfff` 軸名, P, I, D (軸名：roll/pitch/yaw/rate_roll/rate_pitch) |
| `0x03` GET_PID | PC → 地面站 | 無 |
| `0x04` USB_HEARTBEAT | PC → 地面站 | 無，供桌面 USB 模式判斷與 LR 協商 |

地面站以文字行回傳 `GEO`、`STATUS` 與 `PID`。新版 `STATUS` 附上 `arm_pending`，USB 端另收到 `RADIO,normal`、`RADIO,checking` 或 `RADIO,lr`。完整欄位見 [遙測與連線協定](telemetry-protocol.md)。

## 責任分工

- 電腦提供手動操控、畫面與設定，並保存航點和航跡。
- 地面站轉送控制、協商 LR、管理操控介面和解鎖確認。
- 飛機執行姿態控制及解鎖前檢查，驗證上行控制封包，無線失聯或超過傾角條件時自行鎖定。飛機以 ESP-NOW type 2 回報狀態。
