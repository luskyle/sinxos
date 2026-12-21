# GPIO LED

`gpio_led.c` 提供与控制器无关的 active-high/active-low LED 描述和读写
接口，由板级代码从 `gpio-leds` 节点解析 GPIO 线号与极性，并提供
GPIO 回调。`CONFIG_GPIO_LED` 默认关闭。它不自动设置默认状态或触发
器，避免在验证阶段改变状态灯；板级诊断仅读取物理状态。

主机测试：`./tests/firmware/run_tests.sh`（通过 `test_led_regulator.c`）。
Pi 4B 当前已验证 ACT（BCM GPIO42）和 PWR（firmware expgpio 2，低有效）
的 DTB 解析与真机只读状态。默认关闭的 `RASPI4B_LED_CONTROL` 新增显式
控制会话：只接纳当前已是 GPIO 输出的两灯，打开时快照原状态，每次写入
后回读核对，关闭时两灯都恢复；恢复失败保留会话供重试。它没有 boot
写灯入口、方向/极性改写或真实 LED 写入验收。配套默认关闭的
`RASPI4B_LED_CLI` 注册 `leds status|open|restore|act on|off|pwr on|off`，
只在用户调用命令时操作硬件。
