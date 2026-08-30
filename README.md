# stm32-fitness-watch

fitness tracker I build from scratch using STM32G031 microcontroller, from breadboard prototype to custom 2 layered PCB design in KiCAD, and assembled by JLCPCB.
It counts steps via accelerometer, tracks distance and calories, it also displays the exact time on OLED and logs humidity and temperature through a DHT11 sensor and the user can set the step goal using build in pot on the PCB.
All the firmware is bare metal C, no HAL was used and no STM32 CubeMX generated code was used, with custom written libraries for I2C, GPIO, USART, Timers, ADC/DMA, and Clock configs, plus device drivers written from scratch for the DHT11, DS3231, MPU6050, and SSD1306, all built directly against the register maps.  The RTC (DS3231 + CR2032) basically holds on to the real time clock even when the board is unplugged, the OLED and DHt11 are connected through hand soldered headers, and the whole power and regulator stage were designed and build from the groud up.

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

![Open Drain Problem](Screenshots/opendrain_problem.png) 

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

## Issue 3: Button reset triggering randomly during movement (false EXTI interrupts)

I wired a button to PB4 using an EXTI interrupt that triggers on the rising edge to reset the step counter. It worked fine when the board was sitting still, but the moment I started walking with it, step_count would randomly drop to 0 then backs up to 1 , and it kept of doing that even though I never touched the button.

I checked the wiring first. DMM showed a clean 0V at rest and 3.3V when pressed, so the connection itself was fine. My next guess was electrical noise getting picked up on the PB4 wire, probably from the I2C lines or the MPU6050 sitting right next to it, since the false resets seemed to happen mostly during movement.

I bumped the debounce capacitor from 97nF to 10µF thinking a bigger cap would filter it out. It made zero difference, still firing constantly. That ruled out simple capacitive coupling.

The real fix was adding a print inside the interrupt(even though I'm not supposed to do it) that read the raw GPIO pin state the instant it fired:

```c
printf("exti fired at %lu, PB4=%lu\r\n", msTimer, (GPIOB->IDR >> 4) & 1);
```

Almost every time it fired, PB4 read back as 0, even though the interrupt had genuinely triggered. EXTI is edge triggered hardware, so it catches a transition instantly, even one that only lasts a fraction of a microsecond. By the time my code ran inside the interrupt to check the pin, the glitch had already decayed back to low. That's also why the multimeter never caught anything, it's way too slow to register something that brief.

So the root cause was short electrical glitches landing on PB4, likely tied to the I2C bus activity happening every loop, tripping the edge detector even though the line is clean almost all the time.

The fix was to drop the interrupt entirely and poll the pin instead. Every loop I check the pin state and require it to read high for 3 loops in a row, roughly half a second, before I trust it as a real press:

```c
if(GPIO_GetIState(GPIOB, 4))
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
}
```
A glitch lasting microseconds can't survive three checks spread over half a second, only an actual press can. The button takes a moment longer to register now, but for a manual reset button that doesn't matter.

## Issue 4: ADC reading froze after the first conversion

I wired a potentiometer to PA0 so I could adjust the step goal live on the device, and wrote my own ADC + DMA driver to read it. It read a value once at boot but never updated again no matter how much I turned the knob, even though continuous mode looked correctly set in the register view. Turned out I was missing DMACFG, a separate bit next to DMAEN that tells the ADC to keep sending data through DMA instead of just once, adding that one line fixed it and the pot value started updating live.

## Distance and Calories
To guess distance, I multiply the step count by an average stride length of 0.75 meters, which is about how far a normal adult moves with each step.
For calories, I multiply steps by a small fixed number, 0.04 calories per step. This is just an estimate, not a precise measurement. Real fitness trackers like Fitbit do basically the same thing,they guess too so did I.

## Issue 5: I2C bus completely dead on two separately assembled PCBs the SDA stuck low while SCL was high.

Once the boards arrived and were assembled, the whole I2C bus was dead. SDA read close to 0V no matter what powered the board, while SCL looked fine. I checked resistance from SDA to GND on every chip (STM32, MPU6050, DS3231, EEPROM) and the pull up resistor itself, everything came back around 4.7k like it should, no short. This happened the exact same way on two boards, so it wasn't a one off soldering mistake.

After a lot of scope work with a AD2, I found the real cause. On the STM32G031K8U's UFQFPN32 package, PA9 doesn't get its own physical pin. Pin 22 defaults to carrying PA11 instead, and PA9 only shows up there if you turn on a remap using the PA11_RMP bit in SYSCFG_CFGR1. My code never set that bit, so I2C1_SCL was never actually reaching the pin I had wired, which broke the whole bus.

Fixed it by adding this before any GPIO or I2C setup:

```c
RCC->APBENR2 |= RCC_APBENR2_SYSCFGEN;
SYSCFG->CFGR1 |= SYSCFG_CFGR1_PA11_RMP;
```
Right after flashing this, SDA and SCL both settled at a clean 3.3V, the bus started toggling, and the OLED lit up for the first time on the PCB.

Lesson learned: on smaller STM32 packages, watch for bracketed pin names like PA11 [PA9] in the datasheet pinout. That bracket means the pin is shared and needs a manual remap, it won't just work by default even if the schematic and code both call it PA9.

## Issue 6: I2C1 Clock defaulting to PCLK instead of the HSI16.
Even after fixing the pin remap, SCL line was still not toggling it was just flat, I loaded I2C1 peripheral's TIMINGR register with 0x00503D58 the 100KHz, that value
is calculated assuming  a 16Mhz clock HSI16, but I never configured which actually feeds the I2C1, and the default to my chip for I2C1 is PCLK which at the time was running 
at 64MHz that's 4 times mismatch.
Fixed by selecting HSI16 as I2C1's clock source in the RCC_CCIPR register by doing the normal clear then set pattern, implemented that in my I2C_init()

```c
RCC->CCIPR &= ~RCC_CCIPR_I2C1SEL;
RCC->CCIPR |= RCC_CCIPR_I2C1SEL_0;
```
Lesson learned: TIMINGR values are valid only for specific clock freq,so when datasheet or cubeMX give TIMINGR value check what clock it assumes and select that clock,
the default isn't always the correct one.
![SDA & SCL toggling ](Screenshots/sda_scl_toggle.png) 

## Breadboard Prototype
Started on NUCLEO-G031K8 dev board, before moving to bare chips on a custom PCB.
<img src="Screenshots/finalbreadboard.jpg" width="500">
## Hardware
These are the components I used for this project:
- STM32G031K8U6 microcontroller (started on a NUCLEO-G031K8 dev board, moved to the bare chip on the final PCB)
- MPU6050 accelerometer for step counting
- SSD1306 128x64 OLED display to show the time and stats
- DS3231M real time clock with CR2032 battery backup so it keeps time when unplugged
- AT24C32 EEPROM for storing data
- DHT11 temperature/humidity sensor
- Push button for manual step counter reset
- Potentiometer for live adjustable step goal (read by ADC + DMA)
- Buzzer (driven through a 2N3904 transistor) for step goal alerts
- 3.7V LiPo battery with a TP4056 charging module

All four I2C devices share the same bus on PB9 (SDA) and PA9 (SCL), 
both pins configured as open-drain with alternate function 6.

## PCB Design
Moved from breadboard to a real PCB in KiCad, using bare chips instead of breakout modules (STM32G031K8U, MPU-6050, DS3231M, 24LC32), so this can actually live inside a wearable instead of sitting on a breadboard.

Schematic's done, ERC passes clean. Biggest thing I learned here: breakout boards hide a ton of work. Stuff like the MPU6050's CPOUT/REGOUT filter caps, the EEPROM's address pins, even the STM32's own decoupling caps, all of that is already handled for you on a module. Going bare chip means pulling every one of those straight from the datasheet, nothing's default anymore.

Also had to add parts that never existed on the breadboard version:
- SWD header for programming Nucleo used to handle this
- I2C pull-up resistors built into the breakout boards before
- A transistor to drive the buzzer, since it pulls more current than the STM32 GPIO can safely source on its own

All footprints assigned and checked against JLCPCB's stock before moving to layout.

![Schematic](Screenshots/schematics.png)

## PCB Layout
Placed everything on a ~40x45mm board and routed it. Used copper pours for VCC and GND instead of tracing every single one by hand, top layer VCC, bottom layer GND, then manually routed the rest (I2C bus, GPIO, SWD) on top of that.

Learned the hard way that pours don't always reach every pad automatically, a few connections like the battery connector's GND needed a manual trace even with the pour in place.

DRC passes with 0 errors, just two harmless footprint warnings left.

![PCB Layout](Screenshots/pcbeditor.png)

![3D Viewer](Screenshots/3DViewer.png)
## PCB Ordering
Ordered from JLCPCB: 5 bare boards , 2 of them assembled. J1 (OLED connector) and J2 (DHT11 connector) were left off the PCBA order since JLCPCB doesn't stock matching female sockets, those get hand soldered separately once the board arrives. Flashing/debugging will be done through the J3 SWD header using an ST-Link V2.

![JLCPCB Order](Screenshots/jlppcb_fabricated.png)

## The PCB Board
Finally arrived, this is before any hand soldering
![The PCB Board](Screenshots/theboard.png)

## Final Result
The following shows final PCB look and a video demo of how it works

![Final Result ](Screenshots/working_pcb_board.png)

[Watch the demo video here](https://drive.google.com/file/d/1-UUB220Etsmz94f5EeDq-6f0Nq-yqpex/view?usp=sharing)


## Progress
Here is where the project is at right now:
- [x] I2C bus working with all 4 devices responding
- [x] DS3231 driver written from scratch, reads and sets time
- [x] Battery backup working, time survives power cycle
- [x] Time displaying live on the OLED (SSD1306) screen
- [x] MPU6050 step counting
- [x] Button reset working reliably (switched from EXTI interrupt to polled debounce after noise issues)
- [x] Calorie and distance tracking
- [x] Buzzer for step goal alert
- [x] ADC + DMA with potentiometer, live adjustable step goal
- [x] Schematic design in KiCad all components wired and ERC clean
- [x] PCB layout placement + routing
- [x] Order from JLCPCB
- [x] Board assembled, J1/J2 hand soldered
- [x] Fixed AMS1117 regulator issue
- [x] Fixed dead I2C bus on PCB caused by PA9/PA11 pin remap
- [x] Full firmware running on final PCB 
