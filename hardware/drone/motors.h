#pragma once
int servo_pins[4] = {4, 0, 3, 1};
#define MOTOR_PWM_HZ 400
#define MOTOR_PWM_BITS 14
#define MPU_BANDWIDTH MPU6050_BAND_94_HZ
void writeMotorUS(int channel, int us){
    us = constrain(us, 1000, 2000);
    // 脈寬 us 對應的計數 = us / 週期 * 2^bits = us * 2^bits * Hz / 1e6
    uint32_t duty = (uint32_t) (((uint64_t) us * (1u << MOTOR_PWM_BITS) * MOTOR_PWM_HZ) / 1000000ULL);
    ledcWrite(channel, duty);
}

