#include "key.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"


extern QueueHandle_t xKeyQueue;

/*
 * 按键消抖：周期采样 + 8 位移位寄存器
 *
 * 思路：
 *   每 5ms 采一次引脚电平（上拉输入：按下接地是 0，松开是 1），
 *   把电平从右边移进一个字节的移位寄存器：
 *       s_keyHist[i] = (s_keyHist[i] << 1) | level;
 *   于是这个字节里装着的就是「最近 8 次采样的电平」：
 *       0xFF → 最近 8 次全是 1，稳定松开
 *       0x00 → 最近 8 次全是 0，稳定按下
 *   只有连续 8 次（5ms × 8 = 40ms）都读到 0 才算真的按下；
 *   连续 8 次都读到 1 才算真的松开。抖动期间 0/1 混着进来，字节停在
 *   0x01~0xFE 的中间态，不满足全 0，所以不会误触发。
 */

#define KEY_SCAN_MS      5        /* 采样周期（ms） */
#define KEY_COUNT        4        /* 按键个数 */

static const uint16_t s_keyPin[KEY_COUNT]  = { GPIO_Pin_0, GPIO_Pin_1, GPIO_Pin_2, GPIO_Pin_3 };
static const uint8_t  s_keyCode[KEY_COUNT] = { KEY_OK, KEY_UP, KEY_DOWN, KEY_BACK };

/* 每个键一个字节的移位寄存器：初值 0xFF = 上电时视作「已松开」 */
static uint8_t s_keyHist[KEY_COUNT] = { 0xFF, 0xFF, 0xFF, 0xFF };

/* 每个键当前是否处于「已确认按下」状态：保证按住不放时只触发一次 */
static uint8_t s_keyDown[KEY_COUNT] = { 0, 0, 0, 0 };

/* 调试用：被采纳的按键事件总数（串口每 5 秒打印一次） */
volatile uint32_t g_keyEventCount = 0;


void KeyInit(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 只用 GPIO：按键不再走 EXTI 中断，所以 AFIO 时钟也不需要了 */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);

    /* 上拉输入：松开被内部上拉成高电平 1，按下接地变成低电平 0 */
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_2 | GPIO_Pin_3;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);
}


/*
 * 采样一次，返回本次确认的键码（0 = 没有新按键）。
 * 必须按 KEY_SCAN_MS 的节拍调用，由 vKeyTask 负责。
 */
uint8_t Key_Scan(void)
{
    uint8_t i;
    uint8_t key = 0;

    for (i = 0; i < KEY_COUNT; i++)
    {
        uint8_t level = (GPIO_ReadInputDataBit(GPIOA, s_keyPin[i]) == 0) ? 0 : 1;

        /* 移入本次采样：8 次之后，字节里就是最近 8 次的电平 */
        s_keyHist[i] = (uint8_t)((s_keyHist[i] << 1) | level);

        if (s_keyHist[i] == 0x00)
        {
            /* 最近 8 次全 0 → 确认按下；同一段按住只报一次 */
            if (!s_keyDown[i])
            {
                s_keyDown[i] = 1;
                g_keyEventCount++;
                if (key == 0)
                {
                    key = s_keyCode[i];      /* 多键同时按下时只取第一个 */
                }
            }
        }
        else if (s_keyHist[i] == 0xFF)
        {
            /* 最近 8 次全 1 → 确认松开，允许下一次按下再触发 */
            s_keyDown[i] = 0;
        }
        /* 其余值都是过渡态（正在抖动 / 还没稳定），保持原状态不动 */
    }

    return key;
}


/*
 * 按键任务：每 5ms 采样一次；确认到新按键就丢进 xKeyQueue，
 * UI 任务那边照旧 xQueueReceive(xKeyQueue, ...)，中间逻辑不用改。
 */
void vKeyTask(void *pvParameters)
{
    TickType_t xLastWake;
    uint8_t key;

    (void)pvParameters;

    xLastWake = xTaskGetTickCount();

    for (;;)
    {
        /* vTaskDelayUntil：固定 5ms 网格采样，不受本轮执行时间影响 */
        vTaskDelayUntil(&xLastWake, pdMS_TO_TICKS(KEY_SCAN_MS));

        key = Key_Scan();
        if (key != 0)
        {
            /* 任务里用普通版 xQueueSend（不再有中断，不需要 FromISR） */
            xQueueSend(xKeyQueue, &key, 0);
        }
    }
}
