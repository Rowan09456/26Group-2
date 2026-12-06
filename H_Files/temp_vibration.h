#ifndef TEMP_VIBRATION_H
#define TEMP_VIBRATION_H

#include <stdbool.h>
#include "hardware/i2c.h"
#include "motor_types.h"

bool TempVib_Init(i2c_inst_t *i2c);
bool TempVib_ReadPhysicalXYZ(i2c_inst_t *i2c, float *dx, float *dy, float *dz, float *mag);
void TempVib_UpdateMotor(Motor *m, float dx, float dy, float dz, float mag, bool sensorOk);

#endif