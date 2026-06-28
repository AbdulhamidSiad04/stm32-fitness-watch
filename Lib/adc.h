// ADC Library
//
// Functions perform very basic A/D reading (in development)
//
// Simon Walker
// Created October 2024, initial build, demonstration version only
//
// Version 1.0
// 
///////////////////////////////////////////////////////////////////////

#include <stdint.h>
#include "stm32g031xx.h"

void _ADC_Init (void);
uint16_t _ADC_Sample (int chan);