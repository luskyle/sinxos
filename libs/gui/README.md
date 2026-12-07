# leetide-ext-gui

立潮 OS 界面扩展，对所支持的开发版进行 UI 呈现支持。

## 支持布局文件

```xml
<app target="watch" />

<window name="window" width="400" height="600" title="Watch UI">
    <image scale="1.8" width="400" height="600" src="images/cat-raining.gif" />

    <text x="80" y="100" text="11:20" color="255,255,255" fontsize="100" />
    <text x="130" y="250" text="2024 / 11 / 20" color="255,255,255" fontsize="20" />
    <text x="180" y="300" text="星期三" color="255,255,255" fontsize="20" />

    <image width="25" height="25" scale="0.15" x="70" y="500" src="images/alarm.png" />
    <button name="btn_call" width="200" height="50" x="120" y="490" text="紧急呼叫" style="danger" level="2" />
</window>
```

![1732093755883](images/1732093755883.png)

#### 安装环境依赖

```bash
sudo apt install gcc

sudo pip3 install meson==1.5.1

sudo apt install ninja-build

sudo apt install cmake

sudo apt install make
```
