#include "./SYSTEM/sys/sys.h"
#include "./SYSTEM/usart/usart.h"
#include "./SYSTEM/delay/delay.h"
#include "./BSP/SDRAM/sdram.h"
#include "./BSP/LED/led.h"
#include "./BSP/KEY/key.h"
#include "./BSP/MPU/mpu.h"
#include "app_verify.h"
#include "lvgl_demo.h"

/*
 * ============================================================================
 *  外设接线速查（STM32H743IIT6 阿波罗 V2 + 当前工程）
 * ============================================================================
 *
 *  0. 总原则
 *     - 所有外接模块必须和开发板共地：模块 GND 一定要接开发板 GND。
 *     - 串口连接必须交叉：模块 TXD 接 MCU RX，模块 RXD 接 MCU TX。
 *     - STM32H743 的普通 IO 是 3.3V 逻辑。外接模块若输出 5V TTL，
 *       建议加电平转换/限流保护；严禁把 RS232 正负电平直接接到 MCU IO。
 *     - 接线、换线、插拔模块前建议先断电，先接 GND，再接 VCC 和信号线。
 *
 *  1. 调试串口 USART1（板载 USB 串口/printf 日志）
 *     - MCU_TX: PA9  -> 开发板 USB_UART_RX
 *     - MCU_RX: PA10 <- 开发板 USB_UART_TX
 *     - 波特率：115200 8N1，本文件中 usart_init(115200) 初始化。
 *     - 用途：调试日志、printf 输出，不给传感器和语音模块占用。
 *
 *  2. 指腹压力/电子皮肤传感器（当前工程使用配套 TTL 串口转接模块）
 *     传感器焊点通常标为 V / G / T / R：
 *     - V 或 VCC  -> 开发板 3.3V 或 5V（规格书支持 3.3V~5V，优先按模块实物标注）
 *     - G 或 GND  -> 开发板 GND
 *     - T 或 TXD  -> MCU USART2_RX：PA3（传感器向开发板发送 12*8 压力数据）
 *     - R 或 RXD  -> MCU USART2_TX：PA2（开发板向传感器/转接板发送命令，当前主要预留）
 *     - 通信参数：115200 baud, 8 data bits, no parity, 1 stop bit。
 *     - 当前驱动：Drivers/BSP/TACTILE/tactile_sensor.c
 *       USART2 中断接收，帧头 A5 5A，整帧 104 字节，其中 96 字节对应 12*8 压力点。
 *     - 开发板硬件资料提示：PA2/PA3 也可通过板上 RS232/RS485 选择接口使用。
 *       本项目接的是传感器 TTL 串口，请接 MCU TTL/模块接口侧，不要接 DB9 RS232 电平侧。
 *     - 资源冲突提示：PA2 同时是以太网 RMII 的 ETH_MDIO 复用脚。
 *       使用 USART2 传感器时，不要同时启用占用 PA2 的以太网功能。
 *
 *  3. SYN6288 语音合成模块（当前工程使用 USART6，已避开 ATK MODULE 的 USART3）
 *     - 模块 VDD/VCC -> 开发板 5V（前期硬件验证中 5V 供电已能播报“测试”）
 *     - 模块 GND     -> 开发板 GND
 *     - 模块 RXD     <- MCU PC10 / UART4_TX（开发板发送 GBK 文本/控制帧给模块）
 *     - 模块 TXD     -> MCU PC11 / UART4_RX（模块状态返回；若只做单向播报可不接，
 *                                            但推荐接上，便于后续忙闲/错误检测）
 *     - 通信参数：默认 9600 baud, 8N1；文本编码按 SYN6288 要求使用 GBK。
 *     - 当前驱动：Drivers/BSP/SYN6288/syn6288.c
 *       �type:"pc_rx"��格式由驱动封装，应用层通过 app_speech_post_text() 投递播报请求。
 *     - 开发板硬件资料提示：PC6/PC7 也连接到 OLED/CAMERA 扩展口的 D0/D1。
 *       当前工程未使用摄像头/该扩展口，所以可作为 USART6 语音模块接口使用。
 *     - 重要：SYN6288 不要再接 PB10/PB11。PB10/PB11 已留给 ATK MODULE/ATK-BLE04。
 *
 *  4. ATK-BLE04 蓝牙串口模块（插在开发板 ATK MODULE 接口 U18）
 *     - 模块用途：BLE 低功耗蓝牙数传/串口透传模块，默认从机模式，默认 115200 8N1。
 *     - 手机连接：安卓端不要只在系统蓝牙列表里“配对”，应使用后续自研 APP，
 *       或临时用 nRF Connect / LightBlue / BLE 调试宝扫描并连接默认名 ATK-BLE04。
 *     - BLE 通道：服务 UUID FFF0；FFF1 为模块通知手机的数据通道；
 *       FFF2 为手机写入模块的数据通道。
 *     - 开发板 ATK MODULE 接线由底板完成：
 *       GBC_RX/GBC_TX 经 P8 选择后接 USART3 PB10/PB11；
 *       GBC_LED 接 PA4，当前工程把 PA4 配成输入，用来读取 BLE04 STA 连接状态。
 *     - STA/PA4 状态：未连接为高电平，手机或 BLE 主机连接后为低电平。
 *       当前工程还会把系统设置页蓝牙开关作为“启用蓝牙连接”的预留状态一起显示。
 *     - 当前串口分配：USART3/PB10/PB11 已完整留给 BLE04；
 *       SYN6288 已迁移到 USART6/PC6/PC7，二者不要硬并联。
 *     - 两个 BLE04 互连提醒：BLE04 手册只给出从机/广播者模式。若要“传感器端 BLE04
 *       -> 开发板端蓝牙模块”做无线串口透传，开发板端需要 BLE 主机/中心角色模块
 *       （如 ATK-BLE05 或其他支持 Central 的模块），单靠两个 BLE04 不能稳定互连透传。
 *
 *  5. 板载有源蜂鸣器（无需外部接线）
 *     - 蜂鸣器由 PCF8574 扩展 IO 的 P0(BEEP_IO) 控制，不直接占用 MCU 普通 GPIO。
 *     - PCF8574 挂在板载软件 I2C 总线上：
 *       IIC_SCL = PH4，IIC_SDA = PH5，PCF8574_INT = PB12。
 *     - 当前工程在 app_runtime.c 中控制蜂鸣器，低电平有效：
 *       写 0 报警响，写 1 停止报警。
 *     - 本项目中，当 XGBoost 检测门打开并判定“疑似肺结节”时触发蜂鸣器报警。
 *
 *  6. 传感器直接 I2C 方案（仅作备用说明，当前工程未启用）
 *     - 传感器芯片本体支持 I2C：地址 0x2D，最高 400 kHz，96 字节压力数据。
 *     - 若以后绕过 TTL 转接板，改为直接 I2C：
 *       SCL 接 PH4，SDA 接 PH5，VCC 接 3.3V/5V，GND 共地。
 *     - 注意 PH4/PH5 是开发板共享 I2C 总线，已有 24C02、PCF8574、音频 Codec 等器件；
 *       新增 I2C 设备前必须确认地址不冲突、上拉电阻不过强。
 *     - 当前代码中 TACTILE_SENSOR_USE_UART_MODULE = 1，表示使用 USART2 串口方案。
 *
 *  7. 供电提醒
 *     - LCD 背光、SYN6288、传感器同时工作时电流会明显增加。
 *     - 若只靠单 USB 口供电出现复位、花屏、语音断续，优先检查 5V 供电能力和共地。
 *     - 外设 VCC 可从开发板 5V/3.3V 引出，但不要超过开发板电源接口能力。
 * ============================================================================
 */
/*
 * 2026-05-08 ATK-BLE04 -> Win11 PC validation path:
 *   1. Plug ATK-BLE04 into Apollo V2 ATK MODULE socket.
 *   2. ATK MODULE UART is USART3: PB10 = MCU_TX -> BLE04_RXD,
 *      PB11 = MCU_RX <- BLE04_TXD.
 *   3. PA4 reads BLE04 STA.  BLE04 STA is high when idle/disconnected,
 *      and low after a BLE Central, such as the Win11 Python GUI, connects.
 *   4. BLE04 default UART is 115200 8N1.  The firmware sends newline JSON
 *      telemetry through USART3 once per second for link verification.
 *   5. Win11 does not use a classic Bluetooth COM port here.  The PC tool
 *      connects as BLE Central, subscribes to FFF1 Notify, and writes to FFF2.
 *   6. SYN6288 voice module is on USART6 PC6/PC7, so it must not be connected
 *      to PB10/PB11.  PB10/PB11 are reserved for ATK MODULE / BLE04.
 */
int main(void)
{
    uint8_t touch_calibration_requested;

    sys_cache_enable();
    HAL_Init();
    sys_stm32_clock_init(192, 5, 2, 4);
    delay_init(480);
    usart_init(115200);
    mpu_memory_protection();
    led_init();
    key_init();
    sdram_init();

    LED0(0);
    delay_ms(100);
    LED0(1);

    touch_calibration_requested = (key_scan(0) == KEY0_PRES) ? 1U : 0U;

    app_verify_boot_checks(touch_calibration_requested);
    lvgl_demo();

    while (1)
    {
    }
}
