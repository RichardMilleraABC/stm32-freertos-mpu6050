#include "key.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"


extern QueueHandle_t xKeyQueue;


void KeyInit(void)
{
	GPIO_InitTypeDef GPIO_InitStructure;
	EXTI_InitTypeDef EXTI_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;
	
	
	// enable clock
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_AFIO, ENABLE);
	
	

	
	
	// Setting push-pull output
	GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
	// Pin settings
	GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 
								| GPIO_Pin_2 | GPIO_Pin_3;
	// Output speed
	GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
	// Initialization
	GPIO_Init(GPIOA, &GPIO_InitStructure);
	
	
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource0);
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource1);
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource2);
	GPIO_EXTILineConfig(GPIO_PortSourceGPIOA, GPIO_PinSource3);
	
	/* 下降沿触发 */
	EXTI_InitStructure.EXTI_Mode = EXTI_Mode_Interrupt;
	EXTI_InitStructure.EXTI_Trigger = EXTI_Trigger_Falling;
	EXTI_InitStructure.EXTI_LineCmd = ENABLE;
	
	EXTI_InitStructure.EXTI_Line = EXTI_Line0;
	EXTI_Init(&EXTI_InitStructure);
	
	EXTI_InitStructure.EXTI_Line = EXTI_Line1;
	EXTI_Init(&EXTI_InitStructure);
	
	EXTI_InitStructure.EXTI_Line = EXTI_Line2;
	EXTI_Init(&EXTI_InitStructure);
	
	EXTI_InitStructure.EXTI_Line = EXTI_Line3;
	EXTI_Init(&EXTI_InitStructure);

    /* NVIC：抢占优先级 5，允许调用 FromISR */
	/* EXTI0 */
	NVIC_InitStructure.NVIC_IRQChannel = EXTI0_IRQn;
	NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 5;
	NVIC_InitStructure.NVIC_IRQChannelSubPriority = 0;
	NVIC_InitStructure.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&NVIC_InitStructure);
	
	/* EXTI1 */
	NVIC_InitStructure.NVIC_IRQChannel = EXTI1_IRQn;
	NVIC_Init(&NVIC_InitStructure);
	
	/* EXTI2 */
	NVIC_InitStructure.NVIC_IRQChannel = EXTI2_IRQn;
	NVIC_Init(&NVIC_InitStructure);
	
	/* EXTI3 */
	NVIC_InitStructure.NVIC_IRQChannel = EXTI3_IRQn;
	NVIC_Init(&NVIC_InitStructure);
}




void EXTI0_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
	uint8_t key = KEY_OK;

    if (EXTI_GetITStatus(EXTI_Line0) != RESET)
    {
        EXTI_ClearITPendingBit(EXTI_Line0);   // 清中断标志

        /* 中断里只能用 FromISR 版本 */
        xQueueSendFromISR(xKeyQueue, &key, &xHigherPriorityTaskWoken);

        /* 如果唤醒了更高优先级任务，退出中断时切换 */
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}


void EXTI1_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    uint8_t key = KEY_UP;

    if (EXTI_GetITStatus(EXTI_Line1) != RESET)
    {
        EXTI_ClearITPendingBit(EXTI_Line1);

        xQueueSendFromISR(
            xKeyQueue,
            &key,
            &xHigherPriorityTaskWoken
        );

        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}


void EXTI2_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    uint8_t key = KEY_DOWN;

    if (EXTI_GetITStatus(EXTI_Line2) != RESET)
    {
        EXTI_ClearITPendingBit(EXTI_Line2);

        xQueueSendFromISR(
            xKeyQueue,
            &key,
            &xHigherPriorityTaskWoken
        );

        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}


void EXTI3_IRQHandler(void)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    uint8_t key = KEY_BACK;

    if (EXTI_GetITStatus(EXTI_Line3) != RESET)
    {
        EXTI_ClearITPendingBit(EXTI_Line3);

        xQueueSendFromISR(
            xKeyQueue,
            &key,
            &xHigherPriorityTaskWoken
        );

        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}


uint8_t Key_IsPressed(uint8_t key)
{
    GPIO_TypeDef *GPIOx = GPIOA;
    uint16_t GPIO_Pin;

    switch (key)
    {
        case KEY_OK:
            GPIO_Pin = GPIO_Pin_0;
            break;

        case KEY_UP:
            GPIO_Pin = GPIO_Pin_1;
            break;

        case KEY_DOWN:
            GPIO_Pin = GPIO_Pin_2;
            break;

        case KEY_BACK:
            GPIO_Pin = GPIO_Pin_3;
            break;

        default:
            return 0;
    }

    // 第一次消抖：等待20ms
    vTaskDelay(pdMS_TO_TICKS(20));

    // 确认按键是否按下
    if (GPIO_ReadInputDataBit(GPIOx, GPIO_Pin) == 0)
    {
        // 等待按键松开
        while (GPIO_ReadInputDataBit(GPIOx, GPIO_Pin) == 0)
        {
            vTaskDelay(pdMS_TO_TICKS(10));
        }

        // 松开后再次消抖
        vTaskDelay(pdMS_TO_TICKS(20));

        return 1;
    }

    return 0;
}
