/**
 * @file    system_stm32f4xx.c
 * @brief   Minimal CMSIS system file. Called from the startup code before main().
 *
 * Only enables the FPU and leaves the MCU on HSI 16 MHz.
 * The real clock tree is configured in board_clock_init().
 */
#include "stm32f4xx.h"

#ifndef HSE_VALUE
#define HSE_VALUE 25000000U     /* JZ-F407VET6: 25 MHz crystal */
#endif
#ifndef HSI_VALUE
#define HSI_VALUE 16000000U
#endif

uint32_t SystemCoreClock = 16000000UL;

const uint8_t AHBPrescTable[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6, 7, 8, 9 };
const uint8_t APBPrescTable[8]  = { 0, 0, 0, 0, 1, 2, 3, 4 };

void SystemInit(void)
{
#if (__FPU_PRESENT == 1) && (__FPU_USED == 1)
    SCB->CPACR |= (3UL << (10U * 2U)) | (3UL << (11U * 2U));   /* CP10, CP11 full access */
#endif
}

void SystemCoreClockUpdate(void)
{
    uint32_t sysclk;
    const uint32_t sws = RCC->CFGR & RCC_CFGR_SWS;

    if (sws == RCC_CFGR_SWS_HSE) {
        sysclk = HSE_VALUE;
    } else if (sws == RCC_CFGR_SWS_PLL) {
        const uint32_t pllm = RCC->PLLCFGR & RCC_PLLCFGR_PLLM;
        const uint32_t plln = (RCC->PLLCFGR & RCC_PLLCFGR_PLLN) >> RCC_PLLCFGR_PLLN_Pos;
        const uint32_t pllp = ((((RCC->PLLCFGR & RCC_PLLCFGR_PLLP) >> RCC_PLLCFGR_PLLP_Pos) + 1U) * 2U);
        const uint32_t src  = ((RCC->PLLCFGR & RCC_PLLCFGR_PLLSRC) != 0U) ? HSE_VALUE : HSI_VALUE;
        sysclk = ((src / pllm) * plln) / pllp;
    } else {
        sysclk = HSI_VALUE;
    }
    SystemCoreClock = sysclk >> AHBPrescTable[(RCC->CFGR & RCC_CFGR_HPRE) >> RCC_CFGR_HPRE_Pos];
}
