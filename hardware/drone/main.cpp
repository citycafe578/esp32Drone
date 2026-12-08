#include <Wire.h>
#include <atomic>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include "FixedPID.h"
#include "link_auth.h"
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <esp_heap_caps.h>
#include <Preferences.h>
#include <TinyGPSPlus.h>

#include "globals.h"
#include "config.h"
#include "flight_log.h"
#include "hw_state.h"
#include "packets.h"
#include "control_state.h"
#include "imu_mahony.h"
#include "pid_adapter.h"
#include "motors.h"
#include "storage.h"
#include "mpu_cal.h"
#include "espnow_link.h"
#include "flight_task.h"
#include "geohash.h"
#include "telemetry_task.h"
#include "system_monitor.h"
#include "log_dump.h"

void setup() {
    Serial.begin(115200);
    delay(5000);
    Serial.println("\n=== DRONE BOOT (ESP-NOW + FixedPID) ===");

    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    WiFi.setTxPower(WIFI_POWER_8_5dBm);
    
    // 強制頻道鎖定 Channel 1
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_protocol(WIFI_IF_STA, WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N | WIFI_PROTOCOL_LR);

    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW Init Failed!");
        return;
    }
    esp_now_register_recv_cb(OnDataRecv);
    esp_now_register_send_cb(OnDataSent);
    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, broadcastAddress, 6);
    peer.channel = 1;
    peer.encrypt = false;
    esp_now_add_peer(&peer);
    Serial.println("ESP-NOW Ready. Listening for Ground Station...");

    for (int i = 0; i < 4; i++) {
        ledcSetup(i, MOTOR_PWM_HZ, MOTOR_PWM_BITS);
        ledcAttachPin(servo_pins[i], i);
        writeMotorUS(i, 1000);
    }
    Wire.begin(8, 9);
    Wire.setClock(400000); 
    imuOk = mpu.begin();
    if (!imuOk) {
        Serial.println("MPU Init Failed! 飛控不會啟動，請檢查 MPU6050 接線 (SDA=8, SCL=9)");
    } else {
        mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
        mpu.setGyroRange(MPU6050_RANGE_250_DEG);
        mpu.setFilterBandwidth(MPU_BANDWIDTH);
    }

    load_Mpu_config(); load_PID_config();

    setupPid(pid_rate_roll, rate_rollPID, 400);
    setupPid(pid_rate_pitch, rate_pitchPID, 400);
    setupPid(pid_roll, rollPID, 90);
    setupPid(pid_pitch, pitchPID, 90);
    setupPid(pid_yaw, yawPID, 100);

    if (GPS_RX_PIN >= 0) gpsSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
    xTaskCreate(TelemetryTask, "Telemetry", 4096, NULL, 1, NULL);
    xTaskCreate(SystemMonitorTask, "SystemMonitor", 4096, NULL, 1, &systemMonitorTaskHandle);
    if (imuOk) xTaskCreate(FlightTask, "Flight", 8192, NULL, 5, &flightTaskHandle);
    else Serial.println("[System] FlightTask NOT started (MPU missing)");
}

void loop() {
    serviceLr();
    if (Serial.available() && Serial.read() == 'd') dumpLog();
    delay(20);
}
