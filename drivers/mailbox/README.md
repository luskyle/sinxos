# BCM2835 mailbox

参考 Apache-2.0 [NuttX BCM2711 mailbox](https://github.com/apache/nuttx/blob/5f6ac1eac1b062e39b8a1ac3855ceef975f5fa38/arch/arm64/src/bcm2711/bcm2711_mailbox.c)
的寄存器与 property 协议；当前支持查询固件版本、SoC 温度及配置的
时钟频率。时钟频率不是实测值，关闭的时钟也可能返回其配置频率。

调用方必须独占控制器，验证寄存器映射和固定请求缓冲区的物理与设备
总线地址。请求串行化并维护缓存；提交后超时或收到不匹配的响应时
隔离缓冲区，不能重试或回收；固件可能仍在访问时，热重启也不能安全
复用该内存，需要完整断电。该接口不能与其他 mailbox 客户端并存，
也不支持多通道或异步操作。
