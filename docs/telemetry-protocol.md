# 遙測 / GPS 協定

橋接程式接受三種格式，每行一筆，UTF-8 文字。來源可以是地面站的 USB 序列埠、地面站 WebSocket 的文字訊框，
或任何程式對 `POST /telemetry` (JSON) 送入。

| 格式 | 範例 |
|---|---|
| JSON | `{"geohash":"wsqqqxy1k","heading":123.4,"alt":1.8,"speed":0.6,"battery":11.7,"sats":9}` |
| CSV | `GEO,wsqqqxy1k,123.4,1.8,0.6,11.7,9` (欄位依序：geohash, heading, alt, speed, battery, sats；可留空) |
| 純 Geohash | `wsqqqxy1k` |

| 欄位 | 單位 | 說明 |
|---|---|---|
| `geohash` | — | base32，1–12 字元。**建議 9 字元 (約 ±2.4 m)**。 |
| `heading` | 度 | 0 = 北，順時針。沒有提供時，橋接程式用連續兩點的位移方向推算 (位移 < 1.5 m 時沿用上一個值)。 |
| `alt` | 公尺 | 相對高度。 |
| `speed` | m/s | |
| `battery` | 伏特 | |
| `sats` | 顆 | |

也接受 `lat` / `lng` (十進位度) 取代 `geohash`。欄位別名：`gh`、`hdg`/`course`、`altitude`/`height`、`bat`/`vbat`、`lon`。

## 前端收到的 `telemetry` 事件

```json
{
  "ts": 1760000000.1, "geohash": "wsqqqxy1k",
  "lat": 25.0477, "lng": 121.5831, "accuracy_m": 2.39,
  "heading": 45.0, "heading_source": "sensor",
  "alt": 2.5, "speed": 1.0, "battery": 11.1, "sats": 8,
  "home": {"lat": 25.0477, "lng": 121.5831}, "distance_home": 0.0
}
```

* 第一筆定位自動成為起飛點；可用地圖上的 **H** 按鈕或 `POST /home` 重設。
* 3 秒沒有新資料，前端把圖示變灰並顯示 `GPS LOST`。
* 有定位資料時會自動錄成飛行紀錄，10 秒沒有資料就存成 `data/flights/flight_YYYYmmdd_HHMMSS.json`。

## 飛機 ↔ 地面站 ESP-NOW 封包

| type | 方向 | 內容 |
|------|------|------|
| 0 | 地面站 → 飛機 | 控制：throttle, roll, pitch, yaw, cmd (0 一般 / 1 ARM / 2 KILL / 3 MPU 校正 / 4 清除校正) |
| 1 | 地面站 → 飛機 | 調參：axis[16], p, i, d |
| 2 | 飛機 → 地面站 | 遙測 (每 0.2 秒)，欄位見下表 |
| 3 | 地面站 → 飛機 | 要求回報目前 PID |
| 4 | 飛機 → 地面站 | 單一軸的 PID：axis[16], p, i, d (收到 type 3 後逐軸回覆 5 筆) |

遙測封包 (type 2)：

| 欄位 | 型別 | 說明 |
|------|------|------|
| type | uint8 | 固定 2 |
| geohash | char[12] | 無定位時全 0 |
| heading | int16 | 度，0=北 |
| alt_cm | int16 | 公分 |
| speed_cms | uint16 | 公分/秒 |
| battery_mv | uint16 | 毫伏，0 = 未量測 |
| sats | uint8 | 衛星數 |
| roll_cd / pitch_cd | int16 | 百分之一度，水平為 0 |
| flags | uint8 | bit0 已解鎖、bit1 MPU 校正中、bit2 MPU 已校正、bit3 電池低電量、bit4 電池嚴重不足、bit5~7 最近一次拒絕解鎖的原因 (見下) |

飛機端 (`hardware/drone/main.cpp`) 的 `TelemetryTask` 負責送出。GPS 與電池是選配，在檔案開頭的設定區改腳位：

* GPS：`GPS_RX_PIN` / `GPS_TX_PIN` / `GPS_BAUD`，預設 20 / 21 / 9600；設 -1 停用。沒有定位時 geohash 為空，地面站不會送 `GEO` 行，只送 `STATUS`。
* 電池：`BATTERY_ADC_PIN` (預設 -1 停用) 與 `BATTERY_DIVIDER` (電阻分壓倍數)。
* 電壓補償：有接電池腳位時自動啟用。以解鎖當下的電壓為基準，電壓下降時把馬達指令 (相對 1000 us 的部分) 等比放大，上限 `BATTERY_COMP_MAX` (1.25)。電壓濾波時間約 1 秒。
* 板上記錄：解鎖後以 200 Hz 記錄最近約 10 秒 (2048 筆：角度、角速度、內環目標與輸出、油門、電壓)。落地 (未解鎖) 後在飛機的 USB 序列埠輸入 `d` 會傾印成 CSV，供離線分析 PID。

MPU 校正不會卡在 ESP-NOW 回呼裡：回呼只設旗標，由 FlightTask 在未解鎖時執行 (約 1.5 秒)，期間 `flags` 的 bit1 為 1。

## 連線認證 (地面站 → 飛機)

ESP-NOW 是廣播，沒有任何認證的話，附近任何裝置都能送出控制封包甚至解鎖馬達。所以地面站送給飛機的每個封包 (控制、調參、PID 查詢) 都在尾端加上 12 bytes：

```
[ 原本的封包 ][ counter: u32 LE ][ tag: u64 LE ]     tag = SipHash-2-4(key, 原封包 || counter)
```

* 金鑰：`hardware/common/link_key.h`，兩支韌體共用同一個檔案 (`platformio.ini` 的 `-I../common`)。**實際使用前請換成自己的 16 bytes 隨機金鑰**，換完兩邊都要重新燒錄，也不要把金鑰公開出去。
* 飛機驗證失敗 (沒有標籤、標籤錯誤、計數器沒有遞增) 的封包一律丟棄，**也不會更新失控保護計時器**；序列埠的 `[Link] auth_rejected` 會顯示被丟掉的數量。
* 計數器：地面站每次開機從隨機值開始，每個封包加 1。飛機要求嚴格遞增 (允許 32 位元迴繞、允許跳號)。飛機超過 1 秒沒收到合法封包 (開機、地面站重開機) 就視為新階段，這時**只**接受「一般控制、cmd = 0」的封包來重新建立基準，所以地面站在沒解鎖時每 100 ms 送一包這樣的保活封包。
* 已知限制：(1) 飛機回傳的遙測沒有認證 (影響較小，最多讓畫面顯示錯誤資料)；(2) 失聯 1 秒以上後的重新同步，理論上能被錄下來的舊保活封包重放，但這種封包不帶任何指令，之後的解鎖指令仍要通過標籤與遞增檢查；(3) 地面站 Wi‑Fi 熱點的密碼寫在 `hardware/ground/main.cpp`，要自己改。
* 測試：`apps/bridge/tests/test_link_auth.py` 用 g++ 編譯標頭，和 Python 參考實作 (含官方測試向量) 互相比對，並測試防重放規則。

## 解鎖前檢查與電池保護 (飛機端)

收到 ARM 指令時，飛機自己再檢查一次，任何一項不通過就拒絕解鎖，原因放在 `flags` 的 bit5~7 (持續 5 秒)：

| 值 | 原因 |
|----|------|
| 1 | MPU 尚未校正 (`PREARM_REQUIRE_MPU_CAL`) |
| 2 | MPU 校正中 |
| 3 | 電池電壓過低 (`BATTERY_ARM_MIN_CELL_MV` × 電池串數) |
| 4 | 機身沒放平 (傾角超過 `PREARM_MAX_TILT_DEG`，預設 15 度) |
| 5 | MPU 沒有回應 (開機時 MPU6050 初始化失敗，飛控沒有啟動) |

GPS 不是解鎖條件。電腦端發現飛機沒有解鎖 (超過 2 秒) 就會把自己也鎖定並顯示原因。

電池保護要先在 `hardware/drone/main.cpp` 設定 `BATTERY_CELLS` (電池串數，0 = 停用) 與 `BATTERY_ADC_PIN`。啟用後，濾波後的每電芯電壓低於 `BATTERY_LOW_CELL_MV` (預設 3400) 時 bit3 為 1，低於 `BATTERY_CRIT_CELL_MV` (預設 3200) 時 bit4 為 1，電腦端會顯示警告 (每 10 秒一次)。門檻是飛行中、含負載壓降的電壓，請依你的電池調整。

## 地面站 → 電腦的文字行

新版 `STATUS` 在訊號品質後附加 `arm_pending`（1 表示飛機確認中）。地面站收到解鎖請求後，會等待該請求之後的飛機解鎖遙測，確認前只送中立保活。逾時會送鎖定。USB 或 Wi-Fi 中提出請求的一方取得該次操控權，直到鎖定為止。兩個介面的緊急停止都可使用。手機頁面透過 `GET /arm_state` 取得實際狀態。

桌面 USB 模式收到有效 `STATUS` 後，每 400 ms 送一個 type `0x04`、無 payload 的序列幀。地面站只在未解鎖、開發者模式關閉時嘗試 LR。飛機在收到通過既有驗證的 type 5 探測後，才切換 ESP-NOW 發送速率，回傳帶同一個亂數的已認證 type 6 回覆。探測不更新飛行控制的失聯計時器。切換逾時後回到一般 ESP-NOW，解鎖時維持已選的速率。

USB 狀態列 `RADIO,checking`、`RADIO,lr`、`RADIO,normal` 分別表示切換中、雙向 LR 已確認、一般 ESP-NOW。手機熱點維持一般 Wi-Fi，桌面握有 LR 鏈路時地面站拒絕手機控制與調參請求。

不論 USB 序列或 Wi‑Fi (WebSocket 文字訊框)，內容相同：

* `GEO,<geohash>,<heading>,<alt m>,<speed m/s>,<battery V>,<sats>`
* `STATUS,<地面站解鎖>,<飛機回報距今 ms，-1 為從未收到>,<飛機解鎖，-1 未知>,<roll>,<pitch>,<電池 V>,<飛機旗標>,<訊號品質 %>`，每 0.5 秒。訊號品質是最近 2 秒收到的遙測封包數 / 預期的 10 個，-1 = 還沒收過；前兩個欄位之後的欄位是選填，舊版韌體只有 7 或 8 欄，電腦端都能解析
* `PID,<軸>,<p>,<i>,<d>`：收到 GET_PID 後，地面站向飛機要實際的值再轉出；飛機 0.6 秒內沒回的軸用地面站快取補上。Wi‑Fi 模式用 `GET /pid` 取得同樣的文字行。

## 測試

```bash
npm run dev:sim                                   # 內建模擬器 (繞圈飛行)
curl -X POST localhost:5000/telemetry -H 'Content-Type: application/json' \
     -d '{"geohash":"wsqqqxy1k","heading":90,"alt":1.5}'
```
