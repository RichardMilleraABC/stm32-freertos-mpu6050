#include "config.h"
#include "MPU6050_Reg.h"
#include "MPU6050.h"

/*
 * MPU6050 驱动（硬件 I2C1：PB6=SCL、PB7=SDA）
 * 优化点：
 *   1) I2C 速率 50 kHz -> 400 kHz
 *   2) 一次突发读 14 字节（0x3B 起：加速度 6 + 温度 2 + 陀螺 6），
 *      地址自增保证同一采样点，读取耗时从十几 ms 降到 ~1 ms
 *   3) 所有等待都带超时，超时后自动做总线恢复（9 个 SCL 脉冲 + 重初始化）
 */

#define MPU6050_ADDRESS       0xD0    /* 7 位地址 0x68 左移一位 */
#define MPU6050_I2C_TIMEOUT   20000   /* 轮询超时次数（约几 ms） */

/* 最近一次突发读到的温度原始值，供 MPU6050_GetTemperature() 换算 */
static int16_t g_TemperatureRaw = 0;


/* ---------------- 硬件 I2C 配置 / 恢复 ---------------- */

static void MPU6050_I2CConfig(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    I2C_InitTypeDef  I2C_InitStructure;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_I2C1, ENABLE);
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_OD;
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    I2C_InitStructure.I2C_Mode                = I2C_Mode_I2C;
    I2C_InitStructure.I2C_ClockSpeed          = 400000;      /* 400 kHz 快速模式 */
    I2C_InitStructure.I2C_DutyCycle           = I2C_DutyCycle_2;
    I2C_InitStructure.I2C_Ack                 = I2C_Ack_Enable;
    I2C_InitStructure.I2C_AcknowledgedAddress = I2C_AcknowledgedAddress_7bit;
    I2C_InitStructure.I2C_OwnAddress1         = 0x00;
    I2C_Init(I2C1, &I2C_InitStructure);

    I2C_Cmd(I2C1, ENABLE);
}


/*
 * 总线异常恢复：如果从机把 SDA 一直拉低或状态机卡死，
 * 直接复位外设再发 9 个 SCL 脉冲，让从机把剩余的位移完并释放总线。
 */
static void MPU6050_I2CRecover(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    uint8_t i;

    I2C_Cmd(I2C1, DISABLE);
    I2C_DeInit(I2C1);

    /* 把 SCL/SDA 临时切回普通开漏输出，手动打时钟 */
    GPIO_SetBits(GPIOB, GPIO_Pin_6 | GPIO_Pin_7);
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_OD;
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_6 | GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOB, &GPIO_InitStructure);

    for (i = 0; i < 9; i++)
    {
        GPIO_ResetBits(GPIOB, GPIO_Pin_6);
        Delay_us_DWT(5);
        GPIO_SetBits(GPIOB, GPIO_Pin_6);
        Delay_us_DWT(5);
    }

    /* 补一个 STOP 条件：SCL 高时 SDA 由低到高 */
    GPIO_ResetBits(GPIOB, GPIO_Pin_7);
    Delay_us_DWT(5);
    GPIO_SetBits(GPIOB, GPIO_Pin_6);
    Delay_us_DWT(5);
    GPIO_SetBits(GPIOB, GPIO_Pin_7);
    Delay_us_DWT(5);

    MPU6050_I2CConfig();     /* 重新切回硬件 I2C 并重新使能 */
}


/* 等事件（对应 I2C_EVENT_xxx），超时返回 0 */
static uint8_t MPU6050_WaitEvent(uint32_t I2C_EVENT)
{
    uint32_t Timeout = MPU6050_I2C_TIMEOUT;
    while (I2C_CheckEvent(I2C1, I2C_EVENT) != SUCCESS)
    {
        if (--Timeout == 0)
        {
            return 0;
        }
    }
    return 1;
}


/* 等单个标志位（如 BTF），超时返回 0 */
static uint8_t MPU6050_WaitFlag(uint32_t I2C_FLAG)
{
    uint32_t Timeout = MPU6050_I2C_TIMEOUT;
    while (I2C_GetFlagStatus(I2C1, I2C_FLAG) == RESET)
    {
        if (--Timeout == 0)
        {
            return 0;
        }
    }
    return 1;
}


/* ---------------- 寄存器读写 ---------------- */

static uint8_t MPU6050_WriteReg(uint8_t RegAddress, uint8_t Data)
{
    I2C_GenerateSTART(I2C1, ENABLE);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_MODE_SELECT)) goto fail;

    I2C_Send7bitAddress(I2C1, MPU6050_ADDRESS, I2C_Direction_Transmitter);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED)) goto fail;

    I2C_SendData(I2C1, RegAddress);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_BYTE_TRANSMITTING)) goto fail;

    I2C_SendData(I2C1, Data);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_BYTE_TRANSMITTED)) goto fail;

    I2C_GenerateSTOP(I2C1, ENABLE);
    return 1;

fail:
    MPU6050_I2CRecover();
    return 0;
}


uint8_t MPU6050_ReadReg(uint8_t RegAddress)
{
    uint8_t Data = 0;

    I2C_GenerateSTART(I2C1, ENABLE);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_MODE_SELECT)) goto fail;

    I2C_Send7bitAddress(I2C1, MPU6050_ADDRESS, I2C_Direction_Transmitter);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED)) goto fail;

    I2C_SendData(I2C1, RegAddress);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_BYTE_TRANSMITTED)) goto fail;

    I2C_GenerateSTART(I2C1, ENABLE);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_MODE_SELECT)) goto fail;

    I2C_Send7bitAddress(I2C1, MPU6050_ADDRESS, I2C_Direction_Receiver);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED)) goto fail;

    I2C_AcknowledgeConfig(I2C1, DISABLE);
    I2C_GenerateSTOP(I2C1, ENABLE);

    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_BYTE_RECEIVED)) goto fail;

    Data = I2C_ReceiveData(I2C1);
    I2C_AcknowledgeConfig(I2C1, ENABLE);
    return Data;

fail:
    I2C_AcknowledgeConfig(I2C1, ENABLE);
    MPU6050_I2CRecover();
    return 0;
}


/*
 * 从 RegAddress 起连续读 Len 字节（Len >= 3），利用寄存器地址自增。
 * 时序：START→地址+W→寄存器→ReSTART→地址+R，
 *       前 Len-3 字节逐字节读；剩 3 字节时关 ACK，靠 BTF 分两次读出
 *       （STM32F1 硬件 I2C 的标准“最后三字节”读法）。
 */
static uint8_t MPU6050_ReadBytes(uint8_t RegAddress, uint8_t *Buf, uint8_t Len)
{
    uint8_t i;

    if (Len < 3)
    {
        return 0;
    }

    I2C_GenerateSTART(I2C1, ENABLE);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_MODE_SELECT)) goto fail;

    I2C_Send7bitAddress(I2C1, MPU6050_ADDRESS, I2C_Direction_Transmitter);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_TRANSMITTER_MODE_SELECTED)) goto fail;

    I2C_SendData(I2C1, RegAddress);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_BYTE_TRANSMITTED)) goto fail;

    I2C_GenerateSTART(I2C1, ENABLE);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_MODE_SELECT)) goto fail;

    I2C_Send7bitAddress(I2C1, MPU6050_ADDRESS, I2C_Direction_Receiver);
    if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_RECEIVER_MODE_SELECTED)) goto fail;

    for (i = 0; i < (uint8_t)(Len - 3); i++)
    {
        if (!MPU6050_WaitEvent(I2C_EVENT_MASTER_BYTE_RECEIVED)) goto fail;
        Buf[i] = I2C_ReceiveData(I2C1);
    }

    /* 剩最后 3 字节：DR 里已有 1 字节、移位寄存器 1 字节，总线上还有 1 字节 */
    if (!MPU6050_WaitFlag(I2C_FLAG_BTF)) goto fail;
    I2C_AcknowledgeConfig(I2C1, DISABLE);       /* 让最后一字节收到 NACK */
    Buf[Len - 3] = I2C_ReceiveData(I2C1);

    if (!MPU6050_WaitFlag(I2C_FLAG_BTF)) goto fail;
    I2C_GenerateSTOP(I2C1, ENABLE);
    Buf[Len - 2] = I2C_ReceiveData(I2C1);
    Buf[Len - 1] = I2C_ReceiveData(I2C1);

    I2C_AcknowledgeConfig(I2C1, ENABLE);
    return 1;

fail:
    I2C_AcknowledgeConfig(I2C1, ENABLE);
    MPU6050_I2CRecover();
    return 0;
}


/* ---------------- 对外接口 ---------------- */

void MPU6050_Init(void)
{
    MPU6050_I2CConfig();

    MPU6050_WriteReg(MPU6050_PWR_MGMT_1, 0x01);     /* 退出睡眠，时钟源选 X 轴陀螺 PLL */
    Delay_us_DWT(10000);                            /* 等内部振荡器稳定 */

    MPU6050_WriteReg(MPU6050_PWR_MGMT_2, 0x00);     /* 六轴均不进待机 */
    MPU6050_WriteReg(MPU6050_SMPLRT_DIV, 0x09);     /* 采样率 1 kHz / 10 = 100 Hz */
    MPU6050_WriteReg(MPU6050_CONFIG, 0x06);         /* DLPF 带宽约 5 Hz */
    MPU6050_WriteReg(MPU6050_GYRO_CONFIG, 0x18);    /* ±2000 °/s */
    MPU6050_WriteReg(MPU6050_ACCEL_CONFIG, 0x18);   /* ±16 g */
}


uint8_t MPU6050_GetID(void)
{
    return MPU6050_ReadReg(MPU6050_WHO_AM_I);
}


/*
 * 一次突发读 14 字节并解析（含温度）。
 * 读取失败时保留上一次的数据，不更新姿态。
 */
void MPU6050_GetData(MPU6050 *MPUfilt)
{
    uint8_t buf[14];

    if (!MPU6050_ReadBytes(MPU6050_ACCEL_XOUT_H, buf, 14))
    {
        return;
    }

    MPUfilt->AccX = (int16_t)(((uint16_t)buf[0] << 8) | buf[1]);
    MPUfilt->AccY = (int16_t)(((uint16_t)buf[2] << 8) | buf[3]);
    MPUfilt->AccZ = (int16_t)(((uint16_t)buf[4] << 8) | buf[5]);

    g_TemperatureRaw = (int16_t)(((uint16_t)buf[6] << 8) | buf[7]);

    MPUfilt->GyroX = (int16_t)(((uint16_t)buf[8] << 8) | buf[9]);
    MPUfilt->GyroY = (int16_t)(((uint16_t)buf[10] << 8) | buf[11]);
    MPUfilt->GyroZ = (int16_t)(((uint16_t)buf[12] << 8) | buf[13]);
}


/*
 * 返回最近一次 MPU6050_GetData() 突发读里带回来的温度（℃）。
 * 注意：不再单独发 I2C 事务；任务里先调 GetData() 再取温度即可。
 */
float MPU6050_GetTemperature(void)
{
    return (float)g_TemperatureRaw / 340.0f + 36.53f;
}
