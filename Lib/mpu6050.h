#ifndef _MPU6050_H
#define _MPU6050_H

#include "stm32g031xx.h"
#include "i2c.h"

#define MPU6050_ADDY    0x69  // AD0 pulled high

// Registers
#define MPU_PWR_MGMT_1  0x6B
#define MPU_GYRO_CFG    0x1B
#define MPU_ACCEL_CFG   0x1C
#define MPU_ACCEL_XOUT  0x3B
#define MPU_WHO_AM_I    0x75

typedef struct {
    int16_t accel_x;
    int16_t accel_y;
    int16_t accel_z;
    int16_t temp_raw;
    int16_t gyro_x;
    int16_t gyro_y;
    int16_t gyro_z;
} MPU6050_Data;

void     MPU6050_Init(I2C_TypeDef* i2c);
void     MPU6050_GetData(I2C_TypeDef* i2c, MPU6050_Data* data);
uint8_t  MPU6050_WhoAmI(I2C_TypeDef* i2c);
float    MPU6050_GetTempC(MPU6050_Data* data);

#endif