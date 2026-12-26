#include "config.h"  // Device header
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include <stdio.h>
#include <string.h>

/* 置 1：每 5 秒通过串口打印一次各任务栈剩余量（调试用，发布时可置 0） */
#define DEBUG_STACK_MONITOR     1

SemaphoreHandle_t xPrintMutex;
QueueHandle_t xKeyQueue;
QueueHandle_t xAngleQueue;
QueueHandle_t xTempQueue;

/* 任务句柄：栈水位监测任务需要用到 */
static TaskHandle_t hLedTask     = NULL;
static TaskHandle_t hMpuTask     = NULL;
static TaskHandle_t hUiTask      = NULL;
static TaskHandle_t hKeyTask     = NULL;
static TaskHandle_t hMonitorTask = NULL;

/* 角度显示模式（枚举定义与 extern 声明在 OLED.h，UI_Render 也要读它） */
AngleMode_t g_angleMode = ANGLE_MODE_ABSOLUTE;

float g_pitchZero = 0.0f;
float g_rollZero  = 0.0f;


/* ---------------- LED 任务 ---------------- */
static void vLedTask(void *pvParameters)
{
    (void)pvParameters;
    for (;;)
    {
        GPIO_WriteBit(GPIOC, GPIO_Pin_13, Bit_RESET);  // 亮
        vTaskDelay(pdMS_TO_TICKS(200));

        GPIO_WriteBit(GPIOC, GPIO_Pin_13, Bit_SET);    // 灭
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}


/* ---------------- OLED / 按键任务 ---------------- */
static void vUITask(void *p)
{
    uint8_t key;
    uint8_t angleReady = 0;          /* 收到过至少一帧姿态后置 1，标志 latestAngle 有效 */
    Angle latestAngle = {0};
    int32_t integerPart;
    float latestTemperature = 0.0f;

    (void)p;

    OLED_Init();
    UI_Render(g_uiState);

    for (;;)
    {
        /* 等待按键，最多等待200ms（超时返回也会去刷新显示数据） */
        if (xQueueReceive(xKeyQueue, &key, pdMS_TO_TICKS(200)) == pdTRUE)
        {
            if (g_uiState == UI_HOME && key == KEY_BACK)
            {
                /* 主界面按 BACK：在 绝对/相对 角度模式之间切换 */
                if (g_angleMode == ANGLE_MODE_ABSOLUTE)
                {
                    /*
                     * 真实模式切换到相对模式：以"最近收到的一帧"作为零点。
                     * 不能用 xQueuePeek：队列长度 1，循环末尾的 xQueueReceive 已经把
                     * 唯一一项取走了，MPU 任务下一次 overwrite 之前队列都是空的，
                     * 那时按 BACK 会随机误报 Sensor not ready。
                     * 直接用本任务手里最新的 latestAngle + angleReady 标志即可。
                     */
                    if (angleReady)
                    {
                        g_pitchZero = latestAngle.Pitch;
                        g_rollZero  = latestAngle.Roll;
                        g_angleMode = ANGLE_MODE_RELATIVE;
                        UI_Render(g_uiState);   /* 刷新主界面第 4 行的模式文字 */
                    }
                    else
                    {
                        /* 传感器还没出第一帧（上电校准期间）：不切换，给提示。
                           必须再刷一次屏，否则文字只写进显存、永远显示不出来 */
                        UI_Render(g_uiState);
                        OLED_ShowString(4, 1, "Sensor not ready");
                        OLED_Refresh();
                    }
                }
                else
                {
                    /* 相对模式切换回真实模式 */
                    g_angleMode = ANGLE_MODE_ABSOLUTE;
                    UI_Render(g_uiState);
                }
            }
            else
            {
                UI_HandleKey(&g_uiState, key);
            }
        }


        /* 接收最新姿态数据，不等待 */
        if (xQueueReceive(xAngleQueue, &latestAngle, 0) == pdTRUE)
        {
            angleReady = 1;      /* 从这一帧起 latestAngle 可当零点用 */

            if (g_uiState == UI_ATTITUDE)
            {
                float pitchDisplay;
                float rollDisplay;

                if (g_angleMode == ANGLE_MODE_RELATIVE)
                {
                    pitchDisplay = latestAngle.Pitch - g_pitchZero;
                    rollDisplay  = latestAngle.Roll  - g_rollZero;
                }
                else
                {
                    pitchDisplay = latestAngle.Pitch;
                    rollDisplay  = latestAngle.Roll;
                }

                /* Pitch */
                integerPart = (int32_t)pitchDisplay;
                OLED_ShowSignedNum(1, 8, integerPart, 3);

                /* Roll */
                integerPart = (int32_t)rollDisplay;
                OLED_ShowSignedNum(2, 8, integerPart, 3);

                /* Yaw */
                integerPart = (int32_t)latestAngle.Yaw;
                OLED_ShowSignedNum(3, 8, integerPart, 3);

                /* 显示当前角度模式 */
                if (g_angleMode == ANGLE_MODE_ABSOLUTE)
                {
                    OLED_ShowString(4, 1, "Mode: ABSOLUTE");
                }
                else
                {
                    OLED_ShowString(4, 1, "Mode: RELATIVE");
                }

                OLED_Refresh();     /* 只改了显存，这里刷到屏幕 */
            }
        }

        /* 接收最新温度数据，不等待 */
        if (xQueueReceive(xTempQueue, &latestTemperature, 0) == pdTRUE)
        {
            if (g_uiState == UI_TEMPERATURE)
            {
                /*
                 * 先四舍五入到 0.1℃，再拆成「符号 + 整数 + 小数」分别显示。
                 */
                float t = latestTemperature;
                int32_t temp10 = (int32_t)(t >= 0.0f ? t * 10.0f + 0.5f : t * 10.0f - 0.5f);
                uint8_t negative = (temp10 < 0) ? 1 : 0;
                uint32_t abs10 = negative ? (uint32_t)(-temp10) : (uint32_t)temp10;
                uint32_t intPart = abs10 / 10;
                uint32_t decPart = abs10 % 10;

                OLED_ShowChar(2, 7, negative ? '-' : '+');
                OLED_ShowNum(2, 8, intPart, 2);
                OLED_ShowChar(2, 10, '.');
                OLED_ShowNum(2, 11, decPart, 1);
                OLED_ShowChar(2, 12, 'C');

                OLED_Refresh();
            }
        }
    }
}


/* ---------------- MPU6050 任务 ---------------- */
static void vMPU6050Task(void *pvParameters)
{
    MPU6050 mpuData;
    Angle angle = {0};
    TickType_t xLastTick;

    (void)pvParameters;

    // 上电后自动校准陀螺仪零偏（约 1 秒，期间请保持模块静止）
    IMU_Calibrate(&mpuData);

    xLastTick = xTaskGetTickCount();   // 校准耗时不参与 dt 计算

    for (;;)
    {
        /* 用系统节拍算本轮真实时间间隔，代替原来写死的 0.2s */
        TickType_t now = xTaskGetTickCount();
        float dt = (float)(now - xLastTick) * (1.0f / (float)configTICK_RATE_HZ);
        xLastTick = now;
        if (dt <= 0.0f || dt > 1.0f)
        {
            dt = 0.2f;                 // 异常值保护
        }

        MPU6050_GetData(&mpuData);
        IMUupdate(&mpuData, &angle, dt);
        xQueueOverwrite(xAngleQueue, &angle);

        /* 读取并发送最新温度 */
        float temperature = MPU6050_GetTemperature();
        xQueueOverwrite(xTempQueue, &temperature);

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}


#if DEBUG_STACK_MONITOR
/* ---------------- 调试任务：打印各任务栈剩余量 ---------------- */
static void vStackMonitorTask(void *pvParameters)
{
    (void)pvParameters;
    for (;;)
    {
        vTaskDelay(pdMS_TO_TICKS(5000));

        safe_printf("[stack] led=%u mpu=%u ui=%u key=%u mon=%u (words) evts=%lu\r\n",
                    (unsigned)uxTaskGetStackHighWaterMark(hLedTask),
                    (unsigned)uxTaskGetStackHighWaterMark(hMpuTask),
                    (unsigned)uxTaskGetStackHighWaterMark(hUiTask),
                    (unsigned)uxTaskGetStackHighWaterMark(hKeyTask),
                    (unsigned)uxTaskGetStackHighWaterMark(hMonitorTask),
                    (unsigned long)g_keyEventCount);
    }
}
#endif


/* ---------------- main ---------------- */
int main(void)
{
    DWT_Init();  // 初始化 DWT 计数器
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    led_init();
    serial_init();
    MPU6050_Init();

    printf("[boot] Freertos_test opt-v2.3 (final)\r\n");
    printf("MPU6050 ID = 0x%02X\r\n", MPU6050_GetID());

    /* 创建通信对象：按键队列 FIFO；角度/温度队列长度 1，配合 xQueueOverwrite 使用 */
    xKeyQueue   = xQueueCreate(5, sizeof(uint8_t));
    xAngleQueue = xQueueCreate(1, sizeof(Angle));
    xTempQueue  = xQueueCreate(1, sizeof(float));
    xPrintMutex = xSemaphoreCreateMutex();

    if (xKeyQueue == NULL || xAngleQueue == NULL ||
        xTempQueue == NULL || xPrintMutex == NULL)
    {
        /* 创建失败，通常是 FreeRTOS 堆不够 */
        printf("Queue/Mutex create failed!\r\n");
        while (1);
    }

    KeyInit();

    /*
     * 按键采样任务优先级给 4（最高）：Key_Scan 要求每 5ms 采一次，如果被
     * OLED 刷屏这类长活（ui 优先级 3，忙等约 40ms）挡住，采样间隔就乱了、
     * 8 位窗口的 40ms 去抖时间也会走样。它每轮只跑几微秒，不会挤到别人。
     */
    if (xTaskCreate(vLedTask, "led", 128, NULL, 2, &hLedTask) != pdPASS ||
        xTaskCreate(vMPU6050Task, "mpu", 256, NULL, 2, &hMpuTask) != pdPASS ||
        xTaskCreate(vUITask, "ui", 256, NULL, 3, &hUiTask) != pdPASS ||
        xTaskCreate(vKeyTask, "key", 128, NULL, 4, &hKeyTask) != pdPASS)
    {
        printf("Task create failed!\r\n");
        while (1);
    }

#if DEBUG_STACK_MONITOR
    xTaskCreate(vStackMonitorTask, "mon", 256, NULL, 1, &hMonitorTask);
#endif

    vTaskStartScheduler();
    while (1);
}


/* ---------------- 钩子 ---------------- */
void vApplicationMallocFailedHook(void)
{
    taskDISABLE_INTERRUPTS();
    for (;;);
}

void vApplicationStackOverflowHook(TaskHandle_t t, char *n)
{
    (void)t; (void)n;
    taskDISABLE_INTERRUPTS();
    for (;;);
}
