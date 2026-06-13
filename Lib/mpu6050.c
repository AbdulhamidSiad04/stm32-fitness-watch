#include "mpu6050.h"

void MPU6050_Init(I2C_TypeDef* i2c)
{
    // Wake up device, use PLL with X gyro as clock (more stable than internal 8MHz)
    uint8_t val = 0x01;
    I2C_Writereg(i2c, MPU6050_ADDY, MPU_PWR_MGMT_1, &val, 1);

    // Gyro: FS_SEL = 0 -> ±250°/s
    val = 0x00;
    I2C_Writereg(i2c, MPU6050_ADDY, MPU_GYRO_CFG, &val, 1);

    // Accel: AFS_SEL = 0 -> ±2g
    val = 0x00;
    I2C_Writereg(i2c, MPU6050_ADDY, MPU_ACCEL_CFG, &val, 1);
}

void MPU6050_GetData(I2C_TypeDef* i2c, MPU6050_Data* data)
{
    uint8_t buf[14];
    I2C_Readreg(i2c, MPU6050_ADDY, MPU_ACCEL_XOUT, buf, 14);

    data->accel_x = (int16_t)((buf[0]  << 8) | buf[1]);
    data->accel_y = (int16_t)((buf[2]  << 8) | buf[3]);
    data->accel_z = (int16_t)((buf[4]  << 8) | buf[5]);
    data->temp_raw = (int16_t)((buf[6] << 8) | buf[7]);
    data->gyro_x  = (int16_t)((buf[8]  << 8) | buf[9]);
    data->gyro_y  = (int16_t)((buf[10] << 8) | buf[11]);
    data->gyro_z  = (int16_t)((buf[12] << 8) | buf[13]);
}

uint8_t MPU6050_WhoAmI(I2C_TypeDef* i2c)
{
    uint8_t val;
    I2C_Readreg(i2c, MPU6050_ADDY, MPU_WHO_AM_I, &val, 1);
    return val;
}

float MPU6050_GetTempC(MPU6050_Data* data)
{
    return (data->temp_raw / 340.0f) + 36.53f;
}