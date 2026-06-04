#include "gpio.h"
#include "clock.h"
#include "usart.h"
#include "i2c.h"
#include <stdio.h>

int main(void)
{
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
    // Set PA9 and PB9 as open-drain
    GPIOA->OTYPER |= (1 << 9);  // SCL open-drain
    GPIOB->OTYPER |= (1 << 9);  // SDA open-drain

    // enable I2C1 peripheral clock
    RCC->APBENR1 |= RCC_APBENR1_I2C1EN;

    // init I2C1 at 100kHz standard mode via cube mx
    I2C_Init(I2C1, I2C_Standard);
    // 100kHz at 64MHz system clock
    // clears terminal and print header
    _USART_ClearScreen(USART2);
    _USART_TxString(USART2, "Fitness Watch : I2C Scan\r\n");
    _USART_TxString(USART2, "Scanning for devices...\r\n\r\n");

    // scans all 127 addresses and print any that respond
    //I2C_ScanFirstAddr(I2C1);

    _USART_TxString(USART2, "\r\nScan complete\r\n");
    _USART_TxString(USART2, "Expected: 0x3c (OLED), 0x57 (AT24C32 EEPROM), 0x68 (DS3231), 0x69 (MPU6050)\r\n");

    while(1)
    {
     I2C_ScanFirstAddr(I2C1);
    }
}