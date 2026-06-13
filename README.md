# stm32-fitness-watch
A wearable fitness tracker I built from scratch using an STM32 microcontroller. Counts steps, tracks distance and calories, and shows the time on a small OLED display. Firmware written in bare metal C using my own custom drivers for I2C, GPIO, timers, and UART

## Issue 1: DS3231 not responding on I2C

I kept getting NACKs on address 0x68 and the scanner couldn't find 
the DS3231 at all. I checked the wiring multiple times, power was 
fine, pull-ups were there, but nothing worked. Even went through 
three modules thinking they were all dead.

Turns out the GPIO pins were configured as push-pull instead of 
open-drain. I2C needs open-drain because all devices share the same 
two wires. With push-pull the STM32 was aggressively driving the lines 
high AND low, fighting with the devices on the bus.

Fixed it by setting the OTYPER register after the GPIO alternate function setup:

GPIOA->OTYPER |= (1 << 9);  // SCL open-drain and just shifts 1 to 9 postions left

GPIOB->OTYPER |= (1 << 9);  // SDA open-drain

![Open Drain Problem](Screenshots/opendrain_problem.png) all_addresses_show

Immediately all three DS3231 modules came back to life and the scanner 
found 0x68. 

Lesson learned: always configure I2C pins as open-drain, 
push-pull will silently damage devices and waste a lot of debugging time.

---

## Issue 2: MPU6050 address conflict with DS3231

The MPU6050 and DS3231 both default to I2C address 0x68. Having two 
devices on the same address causes a bus conflict, they both try to 
respond at the same time and nothing works properly.

Fixed it by connecting the AD0 pin on the MPU6050 to 3.3V, which 
changes its address from 0x68 to 0x69. Now each device has its own 
unique address and everything shows up cleanly on the scanner.

![Final Addresses](Screenshots/all_addresses_show.png) 

## Hardware
These are the components I used for this project:
- STM32 NUCLEO-G031K8 microcontroller
- MPU6050 accelerometer for step counting
- SSD1306 128x64 OLED display to show the time and stats
- DS3231 real time clock with CR2032 battery backup so it keeps time when unplugged
- AT24C32 EEPROM for storing data

All four devices share the same I2C bus on PB9 (SDA) and PA9 (SCL), 
both pins configured as open-drain with alternate function 6.

## Progress
Here is where the project is at right now:

- [x] I2C bus working with all 4 devices responding
- [x] DS3231 driver written from scratch, reads and sets time
- [x] Battery backup working, time survives power cycle
- [x] Time displaying live on the OLED (SSD1306) screen
- [ ] MPU6050 step counting
- [ ] Calorie and distance tracking
- [ ] Final watch assembly
