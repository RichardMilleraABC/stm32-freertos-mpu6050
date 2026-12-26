# STM32 + FreeRTOS 姿态监测系统

基于 **STM32F103C8T6 + FreeRTOS** 的姿态监测小系统：MPU6050 采集六轴数据，Mahony 互补滤波解算 Pitch / Roll / Yaw，OLED 显示姿态与温度，四个按键由独立采样任务消抖后切换界面，串口输出调试信息。

> 逐模块的详细说明见 [docs/代码详解.md](docs/代码详解.md)，包括启动流程、任务与队列设计、姿态解算推导、改动对照表和排障清单。

## 功能

- **姿态解算**：上电自动校准陀螺仪零偏（约 0.6~0.8 s，期间保持静止），之后每 200 ms 采样一次，用实测时间间隔 `dt` 做四元数积分，避免周期漂移带来的 Yaw 系统误差
- **绝对 / 相对角度模式**：主界面按 BACK 以最近一帧姿态为零点切换（用 UI 任务保存的最新帧，不再 Peek 队列，避免随机误报 Sensor not ready），相对模式下 Pitch / Roll 从 0 开始显示
- **温度显示**：一次 I2C 突发读 14 字节同时拿到六轴和温度，不再单独读温度寄存器；负温度按 0.1 ℃ 四舍五入后拆分显示，`-0.5 ℃` 不会被写成 `+0.5 ℃`
- **按键界面**：OK / UP / DOWN / BACK 四个按键，独立的 `vKeyTask` 每 5 ms 采样一次，用 8 位移位寄存器做 40 ms 消抖（连续 8 次低电平才确认按下，按住只触发一次），确认后把键码发到队列，UI 任务只管业务处理、不再阻塞等松手
- **栈水位监测**：调试任务每 5 s 通过串口打印各任务历史最小剩余栈和已采纳的按键事件总数（`DEBUG_STACK_MONITOR` 可关）
- **健壮性**：MPU6050 硬件 I2C 带超时和总线恢复；队列 / 任务创建失败、malloc 失败、栈溢出都有钩子兜底

## 任务设计

| 任务 | 优先级 | 栈（字） | 周期 / 触发 | 职责 |
|---|---|---|---|---|
| `vKeyTask` | 4（最高） | 128 | 5 ms 固定采样 | 按键采样消抖，确认后发键码到队列 |
| `vUITask` | 3 | 256 | 等按键最多 200 ms | 按键处理、界面状态机、OLED 刷新 |
| `vMPU6050Task` | 2 | 256 | 200 ms | 校准、采样、姿态解算、发布数据 |
| `vLedTask` | 2 | 128 | 400 ms | PC13 心跳灯 |
| `vStackMonitorTask` | 1 | 256 | 5 s | 调试：打印各任务栈水位 |

任务间通信全部走队列和互斥量，没有跨任务共享的裸全局变量：

- **按键事件**：长度 5 的 FIFO 队列，按键任务确认消抖后 `xQueueSend`，事件不丢、按顺序处理
- **姿态 / 温度**：长度 1 的队列 + `xQueueOverwrite`，只保留最新值，写者永不阻塞
- **串口打印**：互斥量保护的 `safe_printf`，避免多任务打印交错（互斥量带优先级继承）

## 硬件连接

| 外设 | 引脚 | 说明 |
|---|---|---|
| LED | PC13 | 低电平点亮 |
| 按键 OK / UP / DOWN / BACK | PA0 / PA1 / PA2 / PA3 | 内部上拉，按下接地，5 ms 周期采样消抖 |
| OLED（SSD1306，128×64） | PB12 = SCL，PB13 = SDA | 软件 I2C，地址 0x78，显存缓冲整屏刷新 |
| MPU6050 | PB6 = SCL，PB7 = SDA | 硬件 I2C1，400 kHz |
| 串口 | PB10 = TX，PB11 = RX | USART3，115200 8N1 |

## 目录结构

```text
.
├── testt.uvprojx        # Keil 工程文件
├── user/                # main.c、FreeRTOSConfig.h、中断服务函数
├── peripheral/          # LED、按键、OLED 驱动与 UI 状态机
├── MPU6050/             # MPU6050 驱动、IMU 姿态解算（DMP 库保留但不参与编译）
├── system/              # DWT 微秒延时、USART3 与 printf 重定向
├── start/               # 启动文件、CMSIS 与系统时钟配置
├── library/             # STM32F10x 标准外设库
├── freertoss/           # FreeRTOS V9.0.0 源码（heap_4，ARM_CM3 移植层）
└── docs/代码详解.md      # 详细代码说明
```

## 编译与运行

1. 用 Keil MDK 打开 `testt.uvprojx`
2. 确认：Device 为 STM32F103C8，ARM Compiler 5，勾选 MicroLIB，Define 含 `STM32F10X_MD, USE_STDPERIPH_DRIVER`，C99 Mode 开启
3. 编译后用 ST-Link 等下载器烧录
4. 上电后串口（115200）应打印：

   ```text
   [boot] Freertos_test opt-v2.3 (final)
   MPU6050 ID = 0x68
   ```

5. OLED 主界面用 UP / DOWN 选菜单、OK 进入姿态或温度界面、BACK 返回；主界面按 BACK 切换绝对 / 相对角度模式

验收清单和常见故障排查见 [代码详解 §14](docs/代码详解.md)。

## 说明

- `library/`、`freertoss/`、`start/` 以及 `MPU6050/` 中的 InvenSense DMP 文件为第三方库，版权归各自原作者；其余为本项目代码
- Keil 编译产物（`Objects/`、`Listings/` 等）已通过 `.gitignore` 排除，不随仓库保存
