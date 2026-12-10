# README

* 闪存/磁盘：FAT、LittleFS、SPIFFS、SmartFS、NXFFS、Mnemofs（未来接 SD 卡可保留 FAT）。
* 只读/打包：ROMFS、CROMFS、ZIPFS、BINFS。
* 网络/主机：NFS、V9FS、RPMsgFS、HostFS、UserFS。
* 特殊挂载：PROCFS、UnionFS（分别在需要 `/proc` 诊断或叠加挂载时再启用）。

VFS、inode、mount 是 TMPFS 挂载和 shell 文件操作所需的基础；driver/partition 虽非当前 TMPFS 所需，但为将来块设备/SD 卡保留更合理。
