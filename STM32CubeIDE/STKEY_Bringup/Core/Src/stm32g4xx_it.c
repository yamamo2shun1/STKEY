/**
 ******************************************************************************
 * @file    stm32g4xx_it.c
 * @brief   Interrupt handlers (STKEY bring-up)
 ******************************************************************************
 */

#include "stm32g4xx_it.h"

#include "main.h"

/* Clock security system: HSE failure is reported through NMI. */
void NMI_Handler(void)
{
    HAL_RCC_NMI_IRQHandler();
}

void HardFault_Handler(void)
{
    while (1)
    {
    }
}

void MemManage_Handler(void)
{
    while (1)
    {
    }
}

void BusFault_Handler(void)
{
    while (1)
    {
    }
}

void UsageFault_Handler(void)
{
    while (1)
    {
    }
}

void SVC_Handler(void)
{
}

void DebugMon_Handler(void)
{
}

void PendSV_Handler(void)
{
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}
