#include "gpio.h"
#include "clock.h"
#include "usart.h"
#include "i2c.h"
#include "ds3231.h"
#include "SSD1306.h"
#include <stdio.h>
#include "mpu6050.h"
int main(void)
{   
    //buffer for the timer
    char timeStr [10]={0};

    // enables the  clocks for GPIO ports i need
    _GPIO_ClockEnable(GPIOA);
    _GPIO_ClockEnable(GPIOB);

    // sets system clock to 64MHz
    _CLOCK_PLL_To_64();

    // init USART2 for debug output to terminal
    _USART_Init_USART2(SystemCoreClock, 38400);

    // set PB9 as SDA and PA9 as SCL for I2C1 via cube mx
    // alternate function 6 is I2C1 on these pins accoring to the datasheet
    // PB9 = AF6 -> I2C1_SDA
    // PA9 = AF6 -> I2C1_SCL
    GPIO_InitAlternateF(GPIOB, 9, 6);
    GPIO_InitAlternateF(GPIOA, 9, 6);

    GPIO_SetOpenDrain(GPIOA, 9); // SCL open-drain
    GPIO_SetOpenDrain(GPIOB, 9); // SDA open-drain

    // init I2C1 at 100kHz standard mode via cube mx
    I2C_Init(I2C1, I2C_Standard);
    // 100kHz at 64MHz system clock
    // clears terminal and print header
    _USART_ClearScreen(USART2);
    _USART_TxString(USART2, "Fitness Watch : I2C Scan\r\n");
    _USART_TxString(USART2, "Scanning for devices...\r\n\r\n");

    // scans all 127 addresses and print any that respond
    I2C_ScanFirstAddr(I2C1);
    _USART_TxString(USART2, "\r\nScan complete\r\n");
    
    //Creates an instance of the DS3231_Time struct to hold the time
    DS3231_Time myTime;

    ////sets the time once
    //myTime.seconds = 40;
    //myTime.minutes = 19;
    //myTime.hours = 18;
    //myTime.day = 4;
    //myTime.date = 10;
    //myTime.month = 6;
    //myTime.year = 26;
    ////Write to it once
    //DS3231_setTime(I2C1,&myTime);
    
    //oled SSD1306 init display
    _SSD1306_DispInit(_SSD1306_OR_UP);
    //test
    // _SSD1306_StringXY(0,0,"Testing");
    //render pushes it to display
    // _SSD1306_Render();

    MPU6050_init(I2C1);                     //initialized the mpu6050 sensor
    uint8_t whoamI = MPU6050_WhoAmI(I2C1);  //verifies the device is connected and responding to the i2c
    printf("WhoAmI Addy = 0x%02X\r\n",whoamI);
    while (1)
    {
        //will keep reading the time
        DS3231_getTime(I2C1,&myTime);
        
        sprintf(timeStr,"%02d:%02d:%02d\r\n",myTime.hours,myTime.minutes,myTime.seconds);
        //clears the entire onled Display buffer
        //this makes sure the old time to not be visible behind the new time
        _SSD1306_Clear();
        _SSD1306_StringXY(0,0,timeStr);
        _SSD1306_Render();

        printf("Time now : %s\r\n",timeStr);
        
        //Creates an instance of MPU6050_Data struct to hold all the accel,gyro, temp values
        MPU6050_Data mpu_data;
        MPU6050_getData(I2C1, &mpu_data);
        float magnitude = MPU6050_getMagnitude(&mpu_data);
        float temp =MPU6050_getTempC(&mpu_data);

        printf("AX:%6d AY:%6d AZ:%6d\r\n",mpu_data.accel_x,mpu_data.accel_y,mpu_data.accel_z);
        printf("MAG :%.3f Temp :%.2fC\r\n",magnitude,temp);
        
        utiDelay(1000); //1000ms delay to only read and print once per second instead of thousand of times per second 


    }
}