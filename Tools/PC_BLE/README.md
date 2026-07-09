# ATK-BLE04 Win11 PC 蓝牙看板

这个目录里的脚本用于验证：

STM32H743 Apollo V2 -> ATK MODULE / ATK-BLE04 -> Win11 PC BLE -> Python GUI

## 硬件连接

- ATK-BLE04 直接插在 Apollo V2 的 `ATK MODULE` 接口上。
- 模块串口使用 `USART3`。
- `PB10` = `USART3_TX`，STM32 发到 BLE04 的 `RXD`。
- `PB11` = `USART3_RX`，STM32 接收 BLE04 的 `TXD`。
- `PA4` 读取 BLE04 的 `STA`，高电平表示未连接，低电平表示已连接。
- `SYN6288` 已改用其他串口，不再和 `ATK MODULE` 冲突。

## BLE UUID

- Service: `FFF0`
- STM32/BLE04 -> PC Notify: `FFF1`
- PC -> STM32/BLE04 Write: `FFF2`

## 运行

```powershell
cd "D:\Study\ResearchProject\26_04_28\项目工程模板"
D:\Anaconda3\envs\monai_5070\python.exe -m pip install -r Tools\PC_BLE\requirements.txt
D:\Anaconda3\envs\monai_5070\python.exe Tools\PC_BLE\ble04_pc_gui.py
```

## GUI 操作

1. 点击 `扫描设备`。
2. 选中 `ATK-BLE04`。
3. 点击 `连接选中`。
4. 等待右侧看板刷新图表和日志。
5. 在下方输入框输入内容，再点 `发送文本`，STM32 会收到 `pc_rx` 回包。

## 说明

- 这个工具是 BLE Central，不依赖经典串口配对。
- 右侧的饼图、环形图和趋势图是为了后续统计指标预留的。
