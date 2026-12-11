/**
 ******************************************************************************
 * @file    stm32g4xx_it.c
 * @brief   Interrupt handlers (STKEY bring-up)
 ******************************************************************************
 */

#include "stm32g4xx_it.h"

#include "main.h"
#include "tusb.h"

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

/* USB FS: TinyUSB (stm32_fsdev) enables USB_HP and USB_LP in dcd_int_enable(). */
void USB_HP_IRQHandler(void)
{
    tud_int_handler(0);
}

void USB_LP_IRQHandler(void)
{
    tud_int_handler(0);
}
