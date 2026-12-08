#pragma once
// control_state.h：控制用資料：Preferences、各軸 PID 增益、MPU 校正資料、姿態與各 PID 的 setpoint/input/output、FixedPID 物件。
// 依賴：packets.h
Preferences prefs;
struct AxisPID{ double p, i, d; };
AxisPID rate_rollPID = {0,0,0}, rate_pitchPID = {0,0,0}, rate_yawPID = {0,0,0};
AxisPID rollPID = {0,0,0}, pitchPID = {0,0,0}, yawPID = {0,0,0};

struct MpuData{ float roll_off, pitch_off, gyro_x_off, gyro_y_off, gyro_z_off; };
MpuData mpuData = {0,0,0,0,0};

Adafruit_MPU6050 mpu;
float roll = 0, pitch = 0, yaw = 0, dt = 0;
unsigned long prev_time = 0;


double setpoint_roll = 0, input_roll, output_roll;
double setpoint_pitch = 0, input_pitch, output_pitch;
double setpoint_yaw = 0, input_yaw, output_yaw;
double setpoint_rate_roll = 0, input_rate_roll, output_rate_roll;
double setpoint_rate_pitch = 0, input_rate_pitch, output_rate_pitch;

FixedPID pid_rate_roll, pid_rate_pitch, pid_roll, pid_pitch, pid_yaw;

