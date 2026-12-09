#pragma once
// flight_task.h：FlightTask：200 Hz 飛控迴圈 (姿態估計、串級 PID、混控、電壓補償、記錄、馬達輸出、失聯保護)。
// 依賴：以上全部
void FlightTask(void *pvParameters) {
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = 2 / portTICK_PERIOD_MS;

    while (true) {
        uint32_t workStart = micros();
        // MPU 校正 (飛機必須靜置、未解鎖)
        if (calibrateReq) {
            calibrateReq = false;
            if (!motorArmed) {
                calibrating = true;
                init_mpu();
                calibrating = false;
                prev_time = 0;
            }
        }
        // 開發者模式，沒解鎖時直接輸出油門，0.5 秒沒收到地面站封包就關閉並回到最低油門
        if (devMode && !motorArmed && (millis() - lastRecvTime > 500)) { devMode = false; throttle = 1000; }
        // 掉包一秒強制斷電
        if (motorArmed && (millis() - lastRecvTime > 1000)) {
            motorArmed = false;
            throttle = 1000;
            target_roll = 1500; target_pitch = 1500; target_yaw = 1500;
        }

        sensors_event_t a, g, temp;
        mpu.getEvent(&a, &g, &temp);

        unsigned long current_time = micros();
        if (prev_time == 0) prev_time = current_time;
        dt = (current_time - prev_time) / 1000000.0;
        prev_time = current_time;

        float gyro_roll_rate = (g.gyro.y - mpuData.gyro_y_off) * 57.296;
        float gyro_pitch_rate = (g.gyro.x - mpuData.gyro_x_off) * 57.296;
        float gyro_yaw_rate = (g.gyro.z - mpuData.gyro_z_off) * 57.296;

#if IMU_USE_MAHONY
        // Mahony 姿態濾波 (見 imu_mahony.h)。開機前 1.5 秒 (500 Hz 下 750 次) 用較大的 kp 讓姿態快速收斂。
        // 水平時 roll ≈ 90、pitch ≈ 0
        static Mahony imu;
        static uint16_t imuWarm = 0;
        imu.kp = (imuWarm < 750) ? 5.0f : IMU_KP;
        if (imuWarm < 750) imuWarm++;
        imu.update(g.gyro.x - mpuData.gyro_x_off, g.gyro.y - mpuData.gyro_y_off, g.gyro.z - mpuData.gyro_z_off,
                   a.acceleration.x, a.acceleration.y, a.acceleration.z, dt);
        roll  = 90.0f + imu.pitchRad() * 57.296f - mpuData.roll_off;
        pitch = -imu.rollRad() * 57.296f - mpuData.pitch_off;
#else
        float raw_roll_angle = atan2(a.acceleration.z, a.acceleration.x) * 57.296;
        float raw_pitch_angle = atan2(-a.acceleration.y, sqrt(a.acceleration.x * a.acceleration.x + a.acceleration.z * a.acceleration.z)) * 57.296;
        float final_acc_roll = raw_roll_angle - mpuData.roll_off;
        float final_acc_pitch = raw_pitch_angle - mpuData.pitch_off;

        static bool first_run = true;
        if (first_run) { roll = final_acc_roll; pitch = final_acc_pitch; first_run = false; }

        roll = 0.98 * (roll + gyro_roll_rate * dt) + 0.02 * final_acc_roll;
        pitch = 0.98 * (pitch + gyro_pitch_rate * dt) + 0.02 * final_acc_pitch;
#endif
#if IMU_DEBUG_PRINT
        {
            static uint32_t lastImuPrint = 0;
            if (!motorArmed && !logDumping && millis() - lastImuPrint >= 100) {
                lastImuPrint = millis();
                Serial.printf("[IMU] roll=%.1f pitch=%.1f gyro_roll=%.1f gyro_pitch=%.1f\n", roll, pitch, gyro_roll_rate, gyro_pitch_rate);
            }
        }
#endif
        yaw += gyro_yaw_rate * dt;   // 航向角積分 (會漂移)

        throttle = constrain(throttle, 1000, thrCap());

        // 電壓補償基準：解鎖瞬間記下電壓並開始新的記錄
        static bool wasArmed = false;
        if (motorArmed && !wasArmed) { batteryRefMv = batteryMv; logCount = 0; }
        if (wasArmed && !motorArmed) devMode = false;
        wasArmed = motorArmed;
        if (batteryRefMv > 0 && batteryMv > 0) battScale = constrain(batteryRefMv / (float) batteryMv, 1.0f, BATTERY_COMP_MAX);
        else battScale = 1.0f;

        if (throttle < 1050 || !motorArmed) {
            // FixedPID 重置
            pid_roll.reset(); output_roll = 0;
            pid_pitch.reset(); output_pitch = 0;
            pid_yaw.reset(); output_yaw = 0;
            yaw = 0;   // 未解鎖或怠速時把航向歸零，起飛後以當下機頭為目標，避免開機後陀螺儀漂移造成起飛瞬間猛轉
            pid_rate_roll.reset(); output_rate_roll = 0;
            pid_rate_pitch.reset(); output_rate_pitch = 0;
        } else {
            if (abs(roll - 90) > 45 || abs(pitch) > 45) motorArmed = false;

            setpoint_roll = constrain((target_roll - 1500) * 0.03, -Flight::MaxTilt, Flight::MaxTilt) + 90;
            setpoint_pitch = constrain((target_pitch - 1500) * 0.03, -Flight::MaxTilt, Flight::MaxTilt);
            // Yaw 角速度控制：搖桿決定想要的偏航角速度 (deg/s)，PID 直接比較陀螺儀 Z 軸角速度。
            // 搖桿放開 = 目標 0 deg/s：機頭停止旋轉，但不會轉回起飛時的方向。
            // Yaw 增益單位：馬達 us / (deg/s)。
            setpoint_yaw = constrain((target_yaw - 1500) * 0.12, -Flight::MaxYawRate, Flight::MaxYawRate);

            input_roll = roll; input_pitch = pitch; input_yaw = gyro_yaw_rate;
            uint32_t dt_us = (uint32_t) (dt * 1000000.0f);
            output_roll = runPid(pid_roll, setpoint_roll, input_roll, dt_us);
            output_pitch = runPid(pid_pitch, setpoint_pitch, input_pitch, dt_us);
            output_yaw = runPid(pid_yaw, setpoint_yaw, input_yaw, dt_us);

            setpoint_rate_roll = output_roll;
            setpoint_rate_pitch = output_pitch;
            input_rate_roll = gyro_roll_rate;
            input_rate_pitch = -gyro_pitch_rate;

            output_rate_roll = runPid(pid_rate_roll, setpoint_rate_roll, input_rate_roll, dt_us);
            output_rate_pitch = runPid(pid_rate_pitch, setpoint_rate_pitch, input_rate_pitch, dt_us);
        }

        double m[4] = {
            throttle + output_rate_roll - output_rate_pitch + Flight::YawMix[0] * output_yaw,
            throttle - output_rate_roll - output_rate_pitch + Flight::YawMix[1] * output_yaw,
            throttle + output_rate_roll + output_rate_pitch + Flight::YawMix[2] * output_yaw,
            throttle - output_rate_roll + output_rate_pitch + Flight::YawMix[3] * output_yaw };
        for (int i = 0; i < 4; i++) m[i] = 1000 + (m[i] - 1000) * battScale;   // 電壓補償

        const double top = thrCap(), bottom = 1000;
        double hi = fmax(fmax(m[0], m[1]), fmax(m[2], m[3]));
        double lo = fmin(fmin(m[0], m[1]), fmin(m[2], m[3]));
        if(hi - lo > top - bottom){
            double k = (top - bottom) / (hi - lo), mid = (hi + lo) / 2;
            for (int i = 0; i < 4; i++) m[i] = mid + (m[i] - mid) * k;
            hi = mid + (hi - mid) * k;  lo = mid + (lo - mid) * k;
        }
        double shift = 0;
        if (hi > top) shift = top - hi;
        else if (lo < bottom && throttle >= 1100) shift = bottom - lo;
        for (int i = 0; i < 4; i++) m[i] += shift;
        int fl = constrain((int) m[0], 1000, thrCap());
        int fr = constrain((int) m[1], 1000, thrCap());
        int bl = constrain((int) m[2], 1000, thrCap());
        int br = constrain((int) m[3], 1000, thrCap());
        static uint8_t logTick = 0;
        if (motorArmed && (++logTick % LOG_DIV == 0)){
            LogSample &ls = logBuf[logCount % LOG_SAMPLES];
            const uint32_t lastControlMs = lastRecvTime.load();
            ls.t_ms = millis();
            ls.control_age_ms = ls.t_ms - lastControlMs;
            ls.roll_cd = (int16_t) ((roll - 90.0f) * 100.0f);
            ls.pitch_cd = (int16_t) (pitch * 100.0f);
            ls.gyro_roll_d10 = (int16_t) constrain(gyro_roll_rate * 10.0f, -32000, 32000);
            ls.gyro_pitch_d10 = (int16_t) constrain(gyro_pitch_rate * 10.0f, -32000, 32000);
            ls.sp_roll_d10 = (int16_t) constrain(setpoint_rate_roll * 10.0, -32000, 32000);
            ls.sp_pitch_d10 = (int16_t) constrain(setpoint_rate_pitch * 10.0, -32000, 32000);
            ls.out_roll_d10 = (int16_t) constrain(output_rate_roll * 10.0, -32000, 32000);
            ls.out_pitch_d10 = (int16_t) constrain(output_rate_pitch * 10.0, -32000, 32000);
            ls.throttle = (uint16_t) throttle;
            ls.battery_mv = batteryMv;
            ls.gyro_yaw_d10 = (int16_t) constrain(gyro_yaw_rate * 10.0f, -32000, 32000);
            ls.sp_yaw_d10 = (int16_t) constrain(setpoint_yaw * 10.0, -32000, 32000);
            ls.out_yaw_d10 = (int16_t) constrain(output_yaw * 10.0, -32000, 32000);
            logCount = logCount + 1;
        }

        if (devMode && !motorArmed) { for (int m = 0; m < 4; m++) writeMotorUS(m, throttle); }   // 開發者模式：沒解鎖時直接輸出手機油門 (可用來做 ESC 校正)
        else if (motorArmed) { writeMotorUS(0, fl); writeMotorUS(1, fr); writeMotorUS(2, bl); writeMotorUS(3, br); } 
        else { writeMotorUS(0, 1000); writeMotorUS(1, 1000); writeMotorUS(2, 1000); writeMotorUS(3, 1000); }

        uint32_t workTime = micros() - workStart;
        flightCoreWorkPercent = min<uint32_t>(100, workTime * 100 / 2000);
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

