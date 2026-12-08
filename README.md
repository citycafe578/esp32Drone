# ESP32 Drone

ESP32-C3 四軸飛控、ESP32 地面站，以及以 React 和 Python 組成的桌面控制系統。支援搖桿操控、姿態與電池遙測、GPS 地圖與相機畫面。

```text
搖桿 → React → Socket.IO → Python 橋接
                             ↕ USB 序列埠或 Wi-Fi WebSocket
                        ESP32 地面站 ↔ ESP-NOW ↔ ESP32-C3 飛控
```

## 快速開始

需要 Node.js 20+ 與 Python 3.10+。在專案根目錄執行：

```sh
npm install
npm run setup:bridge
npm run dev
```

前端預設使用 `localhost:5173`，橋接程式使用 5000 埠。用 `npm run dev:sim` 可在沒有飛行端的情況下查看模擬 GPS 地圖。

## 地面站連線

| 模式 | 使用方式 |
| --- | --- |
| USB 序列埠（預設） | 將地面站接到電腦，在 **Other Settings** 選擇對應序列埠。地面站使用 115200 baud |
| Wi-Fi WebSocket | 連上地面站 AP `Drone_GCS_Relay`，切換連線模式為 Wi-Fi。地面站預設位址為 `192.168.4.1`，WebSocket 使用 81 埠 |

## 韌體與台架驗證

- 用 PlatformIO 分別開啟 [飛行端](hardware/drone/platformio.ini) 與 [地面站](hardware/ground/platformio.ini)。預設環境為 `super_mini` 與 `denky32`。
- 兩端使用相同的自訂連線金鑰，更新後重新燒錄。電池串數、ADC、分壓倍數與解鎖檢查可由飛行端設定核對。[連線認證](docs/telemetry-protocol.md) · [飛行端設定](hardware/drone/config.h)
- 先拆槳，確認 IMU 安裝方向、水平讀數、解鎖狀態、緊急停機及失聯反應。桌面輸入逾 0.5 秒未更新會觸發橋接程式的鎖定條件；飛行端已解鎖且逾 1000 ms 未收到有效控制封包會自行鎖定。
- 現行預設使用 Mahony 姿態估測。橫滾與俯仰採角度外環及角速度內環，偏航控制角速度。飛行端鎖定後，可從飛行端 USB 序列埠輸入 `d` 匯出板上 CSV 記錄。
- GPS 為選配，取得有效定位後可透過 Geohash 回傳地圖。自動返航與自動降落仍待實作。

## 專案結構與驗證

| 目錄 | 內容 |
| --- | --- |
| `hardware/drone`、`hardware/ground` | 飛控與地面站韌體 |
| `hardware/common` | 連線認證共用程式 |
| `apps/web` | React、Vite、TypeScript 控制介面 |
| `apps/bridge` | Flask、Socket.IO、連線、遙測、相機與記錄 |
| `docs` | 入門指南、架構與協定 |
| `data` | 執行期設定與飛行紀錄 |

前端可執行 `npm run typecheck`、`npm run lint` 與 `npm run build`。橋接程式測試先安裝 `python -m pip install -r apps/bridge/requirements-dev.txt`，再執行 `npm test`。

## 文件

- [無人機完全入門指南](docs/無人機完全入門指南：硬體、軟體、傳輸與整合.md)涵蓋硬體選型算例、PID 逐步計算、濾波器比較與整合驗證。
- [系統架構](docs/architecture.md)記錄程式分層與接口。
- [遙測與連線協定](docs/telemetry-protocol.md)記錄資料格式與認證方式。
