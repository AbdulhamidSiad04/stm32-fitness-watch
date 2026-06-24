#include "gpio.h"
#include "clock.h"
#include "usart.h"
#include "i2c.h"
#include "ds3231.h"
#include "SSD1306.h"
#include <stdio.h>
#include "mpu6050.h"
#include "dht11.h"
#include "timer.h"


#define stepThreshold  1.3f              // magnitude muse exceed this to count a step
#define min_reads_between 5              //each loop iteration is 1 read since delay is 100ms so each loop takes 100ms 
#define BUTTON_CONFIRM_READS 3           //will needs 3 consecutive 100ms loops reading high = ~300ms held high   
                                         //so read 1=0ms read 2 =200ms and so on 3 reads * 100ms = 300ms minimum between steps
uint8_t buttonHighCount = 0;
uint8_t buttonHandled = 0;

volatile uint32_t step_count = 0;              //variable for the steps counted
int main(void)
{   
    //buffer for the timer
    char timeStr [20]={0};
    float prevMagnitude = 0.0f;          //variable to detect the moment it crosses from below to above of 1.2 ex prev =0.9 current = 0.9 then
                                         //that will be below threshold so no step, but prev =0.9 current 1.35 then count step now prev=1.35 and so on
    uint32_t reads_since_last_step = 0;  //counts how many loops have passed since last step and will only count as step if there is 300ms
                                         //between steps,300ms because it prevents double counting one step,also filters out random arm movements

    char stepsStr[20] = {0};
    char tempStr[20] = {0};
   
    DHT11_Data dht = {0};
    char humStr[20] = {0};
    uint32_t dht_counter = 0;

    // enables the  clocks for GPIO ports i need
    _GPIO_ClockEnable(GPIOA);
    _GPIO_ClockEnable(GPIOB);
     FLASH->ACR |= FLASH_ACR_PRFTEN_Msk;     //Enable instruction prefetch  
     FLASH->ACR |= FLASH_ACR_LATENCY_Msk;    //One wait state is used to read a word in the NVM.

    // sets system clock to 64MHz
    _CLOCK_PLL_To_64();
   
    SysTick_Config(SystemCoreClock / 1000);       //Makes systick to tick at 1[ms]
    
    /*The EXTI Part*/
    _GPIO_SetPinMode(GPIOB,4,_GPIO_PinMode_Input);
    GPIO_SetPull(GPIOB, 4, 2);                    // 2 = pull-down

    EXTI->EXTICR[1] &= ~EXTI_EXTICR2_EXTI4;       //Clears EXTI4 settings
    EXTI->EXTICR[1] |= EXTI_EXTICR2_EXTI4_0;      //select Port B for EXTI line 4

    EXTI ->FTSR1 &= ~EXTI_FTSR1_FT4;              //Disables the Falling trigger just incase by default they are dsiabled anyways
    EXTI ->RTSR1 |= EXTI_RTSR1_RT4;               //Enables Rising trigger by writing 1 to pin 4

    EXTI-> IMR1 |= EXTI_IMR1_IM4;                 //Enables interrupt -> 1: wakeup with interrupt umasked
    
    NVIC_EnableIRQ(EXTI4_15_IRQn); 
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
    
    //Creates an instance of MPU6050_Data struct to hold all the accel,gyro, temp values
    MPU6050_Data mpu_data;
    Timer_SetDelay_us(TIM3);  // sets TIM3 to 1MHz free running
    while (1)
    {
        //will keep reading the time
        DS3231_getTime(I2C1,&myTime);
        
        sprintf(timeStr,"Time: %02d:%02d:%02d",myTime.hours,myTime.minutes,myTime.seconds);
        //clears the entire onled Display buffer
        //this makes sure the old time to not be visible behind the new time
        _SSD1306_Clear();
        _SSD1306_StringXY(0,0,timeStr);
       
        printf("Time now : %s\r\n",timeStr);
        
        MPU6050_getData(I2C1, &mpu_data);
        float magnitude = MPU6050_getMagnitude(&mpu_data);
        float temp =MPU6050_getTempC(&mpu_data);

        printf("AX:%6d AY:%6d AZ:%6d\r\n",mpu_data.accel_x,mpu_data.accel_y,mpu_data.accel_z);
        printf("MAG :%.3f Temp :%.2fC\r\n",magnitude,temp);
        
        // utiDelay(1000); //1000ms delay to only read and print once per second instead of thousand of times per second 
         
        reads_since_last_step++;            //increments counter every read 3 is the goal
        //step detection rules : 1. magnitude must cross above the threshold 2. enough time has passed since last step
        if(magnitude > stepThreshold && prevMagnitude <= stepThreshold && reads_since_last_step >= min_reads_between)
        {
            step_count++;
            reads_since_last_step = 0; //resets the timer of the reads
            printf("Step! Total = %lu\r\n",step_count);
        }
        //saves the current magnitude for the next iteration 
        prevMagnitude = magnitude;
       
        sprintf(stepsStr,"Steps: %lu",step_count);
        sprintf(tempStr,"Temp :%dC", dht.temperature);
        
        _SSD1306_StringXY(0,2,stepsStr);
        _SSD1306_StringXY(0,4,tempStr);
         printf("MAG:%.3f PREV:%.3f READS:%lu STEPS:%lu\r\n", magnitude, prevMagnitude, reads_since_last_step, step_count);
        static uint32_t last_seen_steps = 0;
        if(step_count != last_seen_steps)
          {
              printf("STEP_COUNT CHANGED: %lu -> %lu\r\n", last_seen_steps, step_count);
              last_seen_steps = step_count;
          }
        // DHT11 cant be read faster than once every 2 seconds
        // so will count 20 loops of 100ms each = 2 seconds
        dht_counter++;
        if(dht_counter >= 20)
        {
            dht_counter = 0;
            uint8_t result = DHT11_Read(GPIOA, 8, &dht);
            printf("DHT result: %d Hum: %d Temp: %d\r\n", result, dht.humidity, dht.temperature);
        }
        sprintf(humStr, "Hum: %d%%", dht.humidity);
        _SSD1306_StringXY(0, 6, humStr);
        _SSD1306_Render();
        utiDelay(100);

        if(_GPIO_GetPinIState(GPIOB, 4))   // use whatever your gpio.h function is for reading a pin state, check the name in gpio.h
        {
            buttonHighCount++;
        }
        else
        {
            buttonHighCount = 0;
            buttonHandled = 0;
        }

        if(buttonHighCount >= BUTTON_CONFIRM_READS && !buttonHandled)
        {
            step_count = 0;
            buttonHandled = 1;
            printf("Button reset confirmed\r\n");
        }
  }
}

/********************************************************************
  Functions
********************************************************************/

/********************************************************************
  ISRs
********************************************************************/
void SysTick_Handler(void)
{
    // this runs every 1[ms]
}

void EXTI4_15_IRQHandler(void)
{
    if(EXTI->RPR1 & EXTI_RPR1_RPIF4)
    {
        //Rising edge detected
        EXTI->RPR1 &= ~EXTI_RPR1_RPIF4;             // Clear pending flag
        step_count = 0;
    }
   
    NVIC_ClearPendingIRQ(EXTI4_15_IRQn);            //Clears IRQ 
    NVIC_DisableIRQ(EXTI4_15_IRQn);
}