# 固定和 GPIO 稳压器

`regulator_gpio.c` 提供只读的 `regulator-fixed`/`regulator-gpio` 状态
描述：读取固定电压或通过 GPIO 逻辑电平映射 `states` 中的电压。
`CONFIG_REGULATOR_GPIO` 默认关闭；板级代码负责校验 DTB 属性、GPIO
控制器、极性和状态表，并提供底层 GPIO 读取回调。驱动当前不修改
稳压器输出，也不实现 Linux regulator framework 的供电请求、禁用或
电压切换。

主机测试：`./tests/firmware/run_tests.sh`（`test_led_regulator.c`）。
Pi 4B 真机只读验证了 SD IO 1.8/3.3 V 选择（firmware expgpio 4）和
SD VCC 3.3 V（firmware expgpio 6）以及 5 个调节器节点的发现；未验证
动态电压切换或断电保护。
