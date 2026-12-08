#pragma once
// espnow_link.h：ESP-NOW 收發：OnDataSent / OnDataRecv (認證、解鎖與各指令、解鎖前檢查、開發者模式、調參、PID 請求)。
// 依賴：config.h, packets.h, storage.h, pid_adapter.h
static std::atomic<uint32_t> lrRequest{0};
static bool lrActive = false;
static uint32_t lastLrProbe = 0;

static void serviceLr() {
    uint32_t nonce = lrRequest.exchange(0);
    if (nonce && (lrActive || (!motorArmed && !devMode))) {
        if (!lrActive) {
            lrActive = esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_LORA_250K) == ESP_OK;
        }
        if (lrActive) {
            lastLrProbe = millis();
            uint8_t reply[1 + linkauth::kTrailer] = {6};
            esp_now_send(broadcastAddress, reply, linkauth::seal(reply, 1, nonce));
        }
    }
    if (lrActive && !motorArmed && millis() - lastLrProbe >= 1500) {
        if (esp_wifi_config_espnow_rate(WIFI_IF_STA, WIFI_PHY_RATE_1M_L) == ESP_OK) lrActive = false;
    }
}

void OnDataSent(const uint8_t *mac, esp_now_send_status_t status) {
    if (status == ESP_NOW_SEND_SUCCESS) txOk++; else txFail++;
}

// ==========================================
// ESP-NOW 接收回呼函數
// ==========================================
void OnDataRecv(const uint8_t * mac, const uint8_t *rawData, int rawLen) {
    rxAny++;
    size_t len = 0; uint32_t counter = 0;
    if (rawLen <= 0 || !linkauth::open(rawData, (size_t) rawLen, &len, &counter) || len == 0) { authRejected++; return; }
    const uint8_t *incomingData = rawData;
    uint32_t nowMs = millis();
    bool keepalive = false;
    if (incomingData[0] == 0 && len == sizeof(ESPNowControlPacket)) {
        ESPNowControlPacket kp; memcpy(&kp, incomingData, sizeof(kp));
        keepalive = (kp.cmd == 0);
    }

    if (replay.silent(nowMs) ? !keepalive : !replay.fresh(counter)) { authRejected++; return; }
    replay.accept(counter, nowMs);
    rxOk++;
    uint8_t packetType = incomingData[0];

    if (packetType == 5 && len == 5) {
        uint32_t nonce;
        memcpy(&nonce, incomingData + 1, sizeof(nonce));
        lrRequest.store(nonce);
        return;
    }

    // 飛行控制
    if (packetType == 0 && len == sizeof(ESPNowControlPacket)) {
        ESPNowControlPacket packet;
        memcpy(&packet, incomingData, sizeof(packet));

        lastRecvTime = millis(); // 更新失控保護計時器

        // 處理特殊指令
        if (packet.cmd == 1) {
            uint8_t why = 0;
            if (!imuOk) why = 5;
            else if (calibrating) why = 2;
            else if (PREARM_REQUIRE_MPU_CAL && !mpuCalibrated) why = 1;
#if BATTERY_CELLS > 0
            else if (batteryMv > 0 && batteryMv / BATTERY_CELLS < BATTERY_ARM_MIN_CELL_MV) why = 3;
#endif
            else if (fabsf(roll - 90.0f) > PREARM_MAX_TILT_DEG || fabsf(pitch) > PREARM_MAX_TILT_DEG) why = 4;
            if (why) { armRefuse = why; armRefuseAt = millis(); Serial.printf("[Arm] refused, reason=%d (1=MPU未校正 2=校正中 3=電池 4=沒放平 5=MPU沒回應)\n", why); }
            else { armForFlightLog(); armRefuse = 0; Serial.println("[Arm] armed"); }
        }
        else if (packet.cmd == 2) {
            recordFlightLock(FlightLockReason::GroundCommand, nowMs, nowMs);
            throttle = 1000; devMode = false;
        }
        else if (packet.cmd == 7) { if (!motorArmed) devMode = true; }
        else if (packet.cmd == 8) { devMode = false; }
        else if (packet.cmd == 3) { if (!motorArmed) calibrateReq = true; }
        else if (packet.cmd == 4) { if (!motorArmed) { mpuData = {0,0,0,0,0}; save_Mpu_config(); mpuCalibrated = false; } }

        // 更新飛行目標值
        throttle = constrain(packet.throttle, 1000, thrCap());
        target_roll = constrain(packet.roll, 1000, 2000);
        target_pitch = constrain(packet.pitch, 1000, 2000);
        target_yaw = constrain(packet.yaw, 1000, 2000);
    } 
    // 地面站要求回報 PID (由 TelemetryTask 送出，不在回呼裡送)
    else if (packetType == 3 && len == sizeof(ESPNowRequestPacket)) {
        pidReportReq = true;
    }
    // turning
    else if (packetType == 1 && len == sizeof(ESPNowTunePacket)) {
        ESPNowTunePacket packet;
        memcpy(&packet, incomingData, sizeof(packet));
        String axis = String(packet.axis);

        if (axis == "roll") { rollPID.p = packet.p; rollPID.i = packet.i; rollPID.d = packet.d; applyGains(pid_roll, rollPID); }
        else if (axis == "pitch") { pitchPID.p = packet.p; pitchPID.i = packet.i; pitchPID.d = packet.d; applyGains(pid_pitch, pitchPID); }
        else if (axis == "yaw") { yawPID.p = packet.p; yawPID.i = packet.i; yawPID.d = packet.d; applyGains(pid_yaw, yawPID); }
        else if (axis == "rate_roll") { rate_rollPID.p = packet.p; rate_rollPID.i = packet.i; rate_rollPID.d = packet.d; applyGains(pid_rate_roll, rate_rollPID); }
        else if (axis == "rate_pitch") { rate_pitchPID.p = packet.p; rate_pitchPID.i = packet.i; rate_pitchPID.d = packet.d; applyGains(pid_rate_pitch, rate_pitchPID); }
        
        save_PID_config();
        Serial.printf("Updated %s PID: %.2f %.2f %.2f\n", axis.c_str(), packet.p, packet.i, packet.d);
    }
}

