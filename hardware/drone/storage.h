#pragma once
// storage.h：NVS 存取：PID 與 MPU 校正資料的儲存與載入。
// 依賴：control_state.h
void save_PID_config(){
    prefs.begin("PIDs", false);
    prefs.putBytes("rate_rollPID", &rate_rollPID, sizeof(rate_rollPID));
    prefs.putBytes("rate_pitchPID", &rate_pitchPID, sizeof(rate_pitchPID));
    prefs.putBytes("rollPID", &rollPID, sizeof(rollPID));
    prefs.putBytes("pitchPID", &pitchPID, sizeof(pitchPID));
    prefs.putBytes("yawPID", &yawPID, sizeof(yawPID));
    prefs.end();
}

void save_Mpu_config(){ prefs.begin("Mpu", false); prefs.putBytes("mpuData", &mpuData, sizeof(mpuData)); prefs.end(); }

void load_PID_config(){
    prefs.begin("PIDs", true);
    if (prefs.isKey("rollPID")) {
        prefs.getBytes("rate_rollPID", &rate_rollPID, sizeof(rate_rollPID));
        prefs.getBytes("rate_pitchPID", &rate_pitchPID, sizeof(rate_pitchPID));
        prefs.getBytes("rollPID", &rollPID, sizeof(rollPID));
        prefs.getBytes("pitchPID", &pitchPID, sizeof(pitchPID));
        prefs.getBytes("yawPID", &yawPID, sizeof(yawPID));
    }
    prefs.end();
}

void load_Mpu_config(){
    prefs.begin("Mpu", true);
    if (prefs.isKey("mpuData")) { prefs.getBytes("mpuData", &mpuData, sizeof(mpuData)); mpuCalibrated = true; }
    prefs.end();
}

