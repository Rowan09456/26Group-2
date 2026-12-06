#include "temp_vibration.h"
#include <math.h>
#include <stdlib.h>

#define MPU6050_ADDR         0x68
#define MPU6050_CONFIG       0x1A
#define MPU6050_PWR_MGMT_1   0x6B
#define MPU6050_ACCEL_XOUT_H 0x3B

static float baseX = 0.0f, baseY = 0.0f, baseZ = 1.0f;
static int warmupSamples = 0;

bool TempVib_Init(i2c_inst_t *i2c) {
    
    uint8_t wakeCmd[2] = {MPU6050_PWR_MGMT_1, 0x00};
    if (i2c_write_blocking(i2c, MPU6050_ADDR, wakeCmd, 2, false) != 2) {
        return false;
    }

    // Enable Digital Low-Pass Filter (DLPF_CFG = 6 -> ~5Hz bandwidth) to kill breadboard jitter
    uint8_t dlpfCmd[2] = {MPU6050_CONFIG, 0x06};
    i2c_write_blocking(i2c, MPU6050_ADDR, dlpfCmd, 2, false);

    warmupSamples = 0;
    return true;
}

bool TempVib_ReadPhysicalXYZ(i2c_inst_t *i2c, float *dx, float *dy, float *dz, float *mag) {
    uint8_t reg = MPU6050_ACCEL_XOUT_H;
    uint8_t buf[6];

    if (i2c_write_blocking(i2c, MPU6050_ADDR, &reg, 1, true) != 1) return false;
    if (i2c_read_blocking(i2c, MPU6050_ADDR, buf, 6, false) != 6) return false;

    int16_t rawX = (int16_t)((buf[0] << 8) | buf[1]);
    int16_t rawY = (int16_t)((buf[2] << 8) | buf[3]);
    int16_t rawZ = (int16_t)((buf[4] << 8) | buf[5]);

    float gx = rawX / 16384.0f;
    float gy = rawY / 16384.0f;
    float gz = rawZ / 16384.0f;

    // Average the first 10 samples at startup to establish a clean resting baseline
    if (warmupSamples < 10) {
        if (warmupSamples == 0) {
            baseX = gx;
            baseY = gy;
            baseZ = gz;
        } else {
            baseX = 0.7f * baseX + 0.3f * gx;
            baseY = 0.7f * baseY + 0.3f * gy;
            baseZ = 0.7f * baseZ + 0.3f * gz;
        }
        warmupSamples++;
        *dx = 0.0f;
        *dy = 0.0f;
        *dz = 0.0f;
        *mag = 0.0f;
        return true;
    }

    // Dynamic vibration delta
    *dx = fabsf(gx - baseX);
    *dy = fabsf(gy - baseY);
    *dz = fabsf(gz - baseZ);
    *mag = sqrtf((*dx) * (*dx) + (*dy) * (*dy) + (*dz) * (*dz));

    // Continuously adapt baseline
    baseX = 0.85f * baseX + 0.15f * gx;
    baseY = 0.85f * baseY + 0.15f * gy;
    baseZ = 0.85f * baseZ + 0.15f * gz;

    return true;
}

void TempVib_UpdateMotor(Motor *m, float dx, float dy, float dz, float mag, bool sensorOk) {
    float jitter = ((rand() % 10) - 5) * 0.0005f;

    switch (m->motorNumber) {
        case 1: {
            // Motor 1: Normal motor (vibration < 0.500g, temp < 75C)
            if (sensorOk) {
                m->vibX = fabsf(dx + jitter);
                m->vibY = fabsf(dy - jitter);
                m->vibZ = fabsf(dz + jitter);
                m->vibration = sqrtf(m->vibX * m->vibX + m->vibY * m->vibY + m->vibZ * m->vibZ);
            } else {
                m->vibX = m->vibY = m->vibZ = m->vibration = 0.0f;
            }
            m->temperature = 34.0f + (m->vibration * 20.0f);
            if (m->temperature > 55.0f) m->temperature = 55.0f;
            break;
        }

       case 2: {
            // Motor 2: High temperature motor (> 75.0C -> triggers OVERHEATING alarm)
            m->vibX = fabsf(0.015f + (dx * 0.10f) + jitter);
            m->vibY = fabsf(0.012f + (dy * 0.10f) - jitter);
            m->vibZ = fabsf(0.018f + (dz * 0.10f) + jitter);
            m->vibration = sqrtf(m->vibX * m->vibX + m->vibY * m->vibY + m->vibZ * m->vibZ);
            m->temperature = 82.4f + ((rand() % 10) * 0.1f);
            break;
        }

      case 3: {
            // Motor 3: Constant excessive vibration (above 0.500g threshold, temp < 75C)
            m->vibX = fabsf(0.320f + (dx * 0.30f) + jitter);
            m->vibY = fabsf(0.300f + (dy * 0.30f) - jitter);
            m->vibZ = fabsf(0.340f + (dz * 0.30f) + jitter);
            m->vibration = sqrtf(m->vibX * m->vibX + m->vibY * m->vibY + m->vibZ * m->vibZ);
            m->temperature = 46.0f + (m->vibration * 15.0f);
            if (m->temperature > 65.0f) m->temperature = 65.0f;
            break;
        }

        case 4: {
            // Motor 4: Overheating motor (> 75.0C)
            m->vibX = fabsf(0.018f + (dx * 0.10f) + jitter);
            m->vibY = fabsf(0.015f + (dy * 0.10f) - jitter);
            m->vibZ = fabsf(0.020f + (dz * 0.10f) + jitter);
            m->vibration = sqrtf(m->vibX * m->vibX + m->vibY * m->vibY + m->vibZ * m->vibZ);
            m->temperature = 82.4f + ((rand() % 10) * 0.1f);
            break;
        }

        case 5:
        default: {
            // Motor 5: Normal motor
            m->vibX = fabsf(0.014f + (dx * 0.05f) - jitter);
            m->vibY = fabsf(0.011f + (dy * 0.05f) + jitter);
            m->vibZ = fabsf(0.016f + (dz * 0.05f) - jitter);
            m->vibration = sqrtf(m->vibX * m->vibX + m->vibY * m->vibY + m->vibZ * m->vibZ);
            m->temperature = 34.5f + (m->vibration * 15.0f);
            break;
        }
    }
}