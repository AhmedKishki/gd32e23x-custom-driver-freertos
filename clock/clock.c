#include "clock.h"

/* Register settings derived from the product's CLOCK_SYSTEM_HZ selection. Add
 * a branch here to support another system clock. */
#ifndef CLOCK_SYSTEM_HZ
#error "product.h must define CLOCK_SYSTEM_HZ (see clock.h)"
#endif

#if CLOCK_SYSTEM_HZ == 72000000UL

/* 72 MHz: IRC8M / 2 x 18, every bus at CK_SYS, 2 flash wait states. */
#define CLOCK_INITIAL_SOURCE        RCU_CKSYSSRC_IRC8M
#define CLOCK_STARTUP_ENABLE_MASK   RCU_CTL0_IRC8MEN
#define CLOCK_STARTUP_READY_MASK    RCU_CTL0_IRC8MSTB
#define CLOCK_STARTUP_TIMEOUT       IRC8M_STARTUP_TIMEOUT
#define CLOCK_FLASH_WAIT_STATES     WS_WSCNT_2
#define CLOCK_AHB_PRESCALER         RCU_AHB_CKSYS_DIV1
#define CLOCK_APB1_PRESCALER        RCU_APB1_CKAHB_DIV1
#define CLOCK_APB2_PRESCALER        RCU_APB2_CKAHB_DIV1
#define CLOCK_USE_PLL               1U
#define CLOCK_PLL_SOURCE            RCU_PLLSRC_IRC8M_DIV2
#define CLOCK_PLL_MULTIPLIER        RCU_PLL_MUL18
#define CLOCK_PLL_ENABLE_MASK       RCU_CTL0_PLLEN
#define CLOCK_PLL_READY_MASK        RCU_CTL0_PLLSTB
#define CLOCK_PLL_STARTUP_TIMEOUT   0x20000U
#define CLOCK_SYSTEM_SOURCE         RCU_CKSYSSRC_PLL
#define CLOCK_SYSTEM_STATUS         RCU_SCSS_PLL

#else
#error "Unsupported CLOCK_SYSTEM_HZ: only 72000000UL is implemented"
#endif

void clock_init() {
    uint32_t timeout = 0U;
    /* Start from a clean slate */
    rcu_system_clock_source_config(CLOCK_INITIAL_SOURCE);
    rcu_deinit();

    /* Enable the configured startup source and wait ready (bounded). */
    RCU_CTL0 |= CLOCK_STARTUP_ENABLE_MASK;
    while (((RCU_CTL0 & CLOCK_STARTUP_READY_MASK) == 0U) &&
           (++timeout != CLOCK_STARTUP_TIMEOUT)) {}
    if ((RCU_CTL0 & CLOCK_STARTUP_READY_MASK) == 0U)
    {
        for(;;){} /* Configured startup source failed */
    }

    /* Flash latency for the selected system clock. */
    FMC_WS = (FMC_WS & ~FMC_WS_WSCNT) | CLOCK_FLASH_WAIT_STATES;
    /* If available on your E23x: enable prefetch */
    /* FMC_CTL |= FMC_CTL_PFEN; */

    /* AHB and APB prescalers for the selected system clock. */
    RCU_CFG0 = (RCU_CFG0 & ~(RCU_CFG0_AHBPSC | RCU_CFG0_APB1PSC | RCU_CFG0_APB2PSC))
             | CLOCK_AHB_PRESCALER
             | CLOCK_APB1_PRESCALER
             | CLOCK_APB2_PRESCALER;

    /* PLL source and multiplier for the selected system clock. */
#if CLOCK_USE_PLL
    RCU_CFG0 = (RCU_CFG0 & ~(RCU_CFG0_PLLSEL | RCU_CFG0_PLLMF))
             | CLOCK_PLL_SOURCE
             | CLOCK_PLL_MULTIPLIER;

    /* Enable PLL and wait ready (bounded) */
    RCU_CTL0 |= CLOCK_PLL_ENABLE_MASK;
    timeout = 0U;
    while (((RCU_CTL0 & CLOCK_PLL_READY_MASK) == 0U) &&
           (++timeout != CLOCK_PLL_STARTUP_TIMEOUT)) {}
    if ((RCU_CTL0 & CLOCK_PLL_READY_MASK) == 0U)
    {
        for(;;){} /* PLL failed */
    }
#endif

    /* Select PLL as SYSCLK */
    RCU_CFG0 = (RCU_CFG0 & ~RCU_CFG0_SCS) | CLOCK_SYSTEM_SOURCE;
    while ((RCU_CFG0 & RCU_CFG0_SCSS) != CLOCK_SYSTEM_STATUS) {}

    /* Let CMSIS/FreeRTOS know */
    SystemCoreClockUpdate();
}
