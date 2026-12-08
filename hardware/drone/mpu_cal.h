#pragma once
// mpu_cal.h：MPU6050 初始化與校正 (init_mpu)。
// 依賴：storage.h, motors.h (MPU_BANDWIDTH)
void init_mpu(){
    motorArmed = false; throttle = 1000;
    if (!mpu.begin()) return;
    mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
    mpu.setGyroRange(MPU6050_RANGE_250_DEG);
    mpu.setFilterBandwidth(MPU_BANDWIDTH);   // 與 setup() 一致
    
    float sum_roll = 0, sum_pitch = 0, sum_gx = 0, sum_gy = 0, sum_gz = 0;
    for (int i = 0; i < 1500; i++) {
        sensors_event_t a, g, temp;
        mpu.getEvent(&a, &g, &temp);
        sum_roll += atan2(a.acceleration.z, a.acceleration.x) * 57.296;
        sum_pitch += atan2(-a.acceleration.y, sqrt(a.acceleration.x * a.acceleration.x + a.acceleration.z * a.acceleration.z)) * 57.296;
        sum_gx += g.gyro.x; sum_gy += g.gyro.y; sum_gz += g.gyro.z;
        vTaskDelay(1 / portTICK_PERIOD_MS);
    }
    mpuData.roll_off = (sum_roll / 1500) - 90;
    mpuData.pitch_off = (sum_pitch / 1500);
    mpuData.gyro_x_off = sum_gx / 1500;
    mpuData.gyro_y_off = sum_gy / 1500;
    mpuData.gyro_z_off = sum_gz / 1500;
    save_Mpu_config();
    mpuCalibrated = true;
}

