#include "config.h"


void DWT_Init(void)
{
    DEMCR |= TRCENA;          
    DWT_CYCCNT = 0;           
    DWT_CTRL |= CYCCNTENA;    
}

void Delay_us_DWT(uint32_t us)
{
    uint32_t start = DWT_CYCCNT;
    uint32_t ticks = us * (SystemCoreClock / 1000000U);
    while ((DWT_CYCCNT - start) < ticks) { }
}
