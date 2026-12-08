#pragma once
// hw_state.h：GPS 物件，與 MPU 校正 / PID 回報請求的旗標。

TinyGPSPlus gps;
HardwareSerial gpsSerial(1);
volatile bool calibrateReq = false;
volatile bool calibrating = false;
bool mpuCalibrated = false;
volatile bool pidReportReq = false;

