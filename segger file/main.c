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
#include"adc.h"


#define stepThreshold  1.3f              // magnitude muse exceed this to count a step
#define min_reads_between 5              //each loop iteration is 1 read since delay is 100ms so each loop takes 100ms 
#define BUTTON_CONFIRM_READS 3           //will needs 3 consecutive 100ms loops reading high = ~300ms held high   
                                         //so read 1=0ms read 2 =200ms and so on 3 reads * 100ms = 300ms minimum between steps
//  #define STEP_GOAL 5                    

uint8_t buttonHighCount = 0;
uint8_t buttonHandled = 0;
uint8_t goalAlertSounded = 0;             //stops the buzzer from blaring every single loop
volatile uint32_t step_count = 0;          //variable for the steps counted

float strideLength = 0.75f;                      //meters, rough average,avg stride length of adult walking is about 0.7-0.8m I will use 0.75 (am special)

int main(void)
 {   
    //buffer for the timer
    char timeStr [20]={0};
    float prevMagnitude = 0.0f;          //variable to detect the moment it crosses from below to above of 1.2 ex prev =0.9 current = 0.9 then
                                         //that will be below threshold so no step, but prev =0.9 current 1.35 then count step now prev=1.35 and so on
    uint32_t reads_since_last_step = 0;  //counts how many loops have passed since last step and will only count as step if there is 300ms
                                         //between steps,300ms because it prevents double counting one step,also filters out random arm movements
    float distanceMeters =0.0f; 
    float caloriesBurned = 0.0f;

    char stepsStr[20] = {0};
    char tempStr[20] = {0};

    
    char distStr[20] = {0};
    char calStr[20] = {0};
   
    DHT11_Data dht = {0};
    char humStr[20] = {0};
    uint32_t dht_counter = 0;
    char goalStr[20] = {0};

    // enables the  clocks for GPIO ports i need
    _GPIO_ClockEnable(GPIOA);
    _GPIO_ClockEnable(GPIOB);

    RCC->APBENR2 |= RCC_APBENR2_SYSCFGEN;
    SYSCFG->CFGR1 |= SYSCFG_CFGR1_PA11_RMP;

     FLASH->ACR |= FLASH_ACR_PRFTEN_Msk;     //Enable instruction prefetch  
     FLASH->ACR |= FLASH_ACR_LATENCY_Msk;    //One wait state is used to read a word in the NVM.

    // sets system clock to 64MHz
    _CLOCK_PLL_To_64();
   
    SysTick_Config(SystemCoreClock / 1000);       //Makes systick to tick at 1[ms]
    
    /*The EXTI Part*/
    _GPIO_SetPinMode(GPIOB,4,_GPIO_PinMode_Input);
    GPIO_SetPull(GPIOB, 4, 2);                    // 2 = pull-down
   
    /*buzzer pin as output*/
    _GPIO_SetPinMode(GPIOB, 8, _GPIO_PinMode_Output); 
   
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

    // force SDA/SCL as plain GPIO output temporarily
    _GPIO_SetPinMode(GPIOA, 9, _GPIO_PinMode_Output);  // SCL
    _GPIO_SetPinMode(GPIOB, 9, _GPIO_PinMode_Output);  // SDA
    for(int i = 0; i < 16; i++) {
        _GPIO_PinClear(GPIOA, 9);  // SCL low
        utiDelay(1);
        _GPIO_PinSet(GPIOA, 9);    // SCL high
        utiDelay(1);
    }
    // manual stop condition: SDA low->high while SCL high
    _GPIO_PinClear(GPIOB, 9);
    utiDelay(1);
    _GPIO_PinSet(GPIOA, 9);
    utiDelay(1);
    _GPIO_PinSet(GPIOB, 9);

    // NEW: switch pins back to I2C alternate function before I2C_Init
    GPIO_InitAlternateF(GPIOB, 9, 6);  // back to I2C1_SDA
    GPIO_InitAlternateF(GPIOA, 9, 6);  // back to I2C1_SCL
    GPIO_SetOpenDrain(GPIOA, 9);
    GPIO_SetOpenDrain(GPIOB, 9);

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
    //myTime.seconds = 00;
    //myTime.minutes = 00;
    //myTime.hours = 11;
    //myTime.day = 3;
    //myTime.date = 12;
    //myTime.month = 8;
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

    ADC_Init_DMA();
    while (1)
    {

        uint16_t potRaw = ADC_GetLatest();             // 0 to 4095
        static uint16_t potSmoothed = 0;
        potSmoothed = (potSmoothed * 7 + potRaw) / 8;  // simple exponential smoothing
        uint32_t stepGoal = 10 + (potSmoothed * 9900) / 4095;   // range: 100 to 10000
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
        
        _SSD1306_StringXY(0,1,stepsStr);
        _SSD1306_StringXY(0,2,tempStr);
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
        _SSD1306_StringXY(0, 3, humStr);

        distanceMeters = step_count * strideLength;
        caloriesBurned = step_count * 0.04f;       //calories are always estimate even fitbit are guessing,common contant used is 0.04kcal per step for an avg adult walking pace.

        sprintf(distStr, "Distance: %.1fm", distanceMeters);
        sprintf(calStr, "Calories: %.1f", caloriesBurned);
        _SSD1306_StringXY(0, 4, distStr);  
        _SSD1306_StringXY(0, 5, calStr);
       
        sprintf(goalStr, "Goal: %lu", stepGoal);
        _SSD1306_StringXY(0, 6, goalStr);   
        _SSD1306_Render();

        utiDelay(100);

        if(_GPIO_GetPinIState(GPIOB, 4))  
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
        if(step_count >= stepGoal && !goalAlertSounded)
        {
            _GPIO_PinSet(GPIOB,8);          //buzzer on
            utiDelay(2000);                  //buzz for 2 seconds
            _GPIO_PinClear(GPIOB,8);        //buzzer off
            goalAlertSounded = 1;           //so it doesn't keep re-triggeromg every loop after goal reached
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