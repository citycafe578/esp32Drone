#pragma once
// imu_mahony.h：Mahony 姿態濾波 (四元數 + PI 回饋，會自己學陀螺儀偏差)，取代原本固定 0.98/0.02 的互補濾波。
#include <math.h>

#define IMU_USE_MAHONY 1      // 1 = Mahony；0 = 退回原本的互補濾波 (方便 A/B 比較)
#define IMU_KP 0.25f           // 越大越相信加速度計 (收斂快但越容易被震動帶走)
#define IMU_KI 0.0f           // 陀螺儀偏差的學習速度；太大會讓姿態慢速擺動
#define IMU_DEBUG_PRINT 1     // 1 = 沒解鎖時每 0.1 秒印出 [IMU] roll/pitch 與陀螺儀角速度，用來確認正負號；確認完請改成 0

struct Mahony {
    float q0 = 1, q1 = 0, q2 = 0, q3 = 0;   // 姿態四元數
    float ix = 0, iy = 0, iz = 0; 
    float kp = IMU_KP;
    float ki = IMU_KI;

    // gx,gy,gz：rad/s (已扣零點)；ax,ay,az：任意單位 (只用方向)；dt：秒
    void update(float gx, float gy, float gz, float ax, float ay, float az, float dt) {
        float n = ax*ax + ay*ay + az*az;
        if (n > 0.0f) {
            float dev = fabsf(sqrtf(n) - 9.80665f);
            float w = 1.0f - (dev - 1.0f) / 2.0f;          // 偏離 ≤1 m/s² 全信，≥3 m/s² 完全不信
            w = w > 1.0f ? 1.0f : (w < 0.0f ? 0.0f : w);
            n = 1.0f / sqrtf(n);
            ax *= n; ay *= n; az *= n;
            // 目前姿態推算出的重力方向 (機身座標)
            float vx = 2.0f * (q1*q3 - q0*q2);
            float vy = 2.0f * (q0*q1 + q2*q3);
            float vz = q0*q0 - q1*q1 - q2*q2 + q3*q3;
            // 誤差 = 量到的重力 × 推算的重力 (叉積)，軸向就是該轉的方向
            float ex = ay*vz - az*vy;
            float ey = az*vx - ax*vz;
            float ez = ax*vy - ay*vx;
            ex *= w; ey *= w; ez *= w;                     // 不可信時整個修正量縮小 (含積分項，避免學到錯的偏差)
            ix += ki * ex * dt;  iy += ki * ey * dt;  iz += ki * ez * dt;
            gx += kp * ex + ix;  gy += kp * ey + iy;  gz += kp * ez + iz;
        }
        // 用角速度更新四元數
        float h = 0.5f * dt;
        gx *= h; gy *= h; gz *= h;
        float qa = q0, qb = q1, qc = q2;
        q0 += -qb*gx - qc*gy - q3*gz;
        q1 +=  qa*gx + qc*gz - q3*gy;
        q2 +=  qa*gy - qb*gz + q3*gx;
        q3 +=  qa*gz + qb*gy - qc*gx;
        float m = 1.0f / sqrtf(q0*q0 + q1*q1 + q2*q2 + q3*q3);
        q0 *= m; q1 *= m; q2 *= m; q3 *= m;
    }
    float rollRad()  const { return atan2f(2.0f*(q0*q1 + q2*q3), q0*q0 - q1*q1 - q2*q2 + q3*q3); }   // 繞 X 軸
    float pitchRad() const { float s = 2.0f*(q0*q2 - q3*q1); s = s > 1 ? 1 : (s < -1 ? -1 : s); return asinf(s); }   // 繞 Y 軸
};
