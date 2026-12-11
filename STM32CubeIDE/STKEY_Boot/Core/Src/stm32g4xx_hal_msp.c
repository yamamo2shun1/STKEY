/**
 ******************************************************************************
 * @file    stm32g4xx_hal_msp.c
 * @brief   MSP initialization (STKEY UF2 bootloader)
 ******************************************************************************
 */

#include "main.h"

void HAL_MspInit(void)
{
    __HAL_RCC_SYSCFG_CLK_ENABLE();
    __HAL_RCC_PWR_CLK_ENABLE();

    /*
     * Release the UCPD dead-battery pull-downs on PB4 / PB6.
     * On STKEY these pins are ENC1_B / ENC2_B (rotary encoder inputs).
     */
    HAL_PWREx_DisableUCPDDeadBattery();
}
