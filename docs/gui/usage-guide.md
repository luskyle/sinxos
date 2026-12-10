# sinxos-os GUI 模块使用说明（详细版）

本文档面向在 sinxos-os 中开发图形界面的工程师，覆盖 GUI 模块的架构、初始化流程、XML 布局加载、页面切换、事件处理、输入/显示设备接入与常见排障。

## 1. 模块定位

`libs/gui` 与 `sinxos/gui` 共同构成 GUI 子系统：

- `sinxos/gui`：对外头文件与核心类型/API（display、obj、event、input、controls、xml binding 等）。
- `libs/gui`：实现层（初始化、主题、解码器、demo、平台适配等）。
- `docs/gui`：安装与使用文档。

核心入口 API：

- `void sinxos_gui_init(void);`
- `void sinxos_gui_deinit(void);`
- `bool sinxos_is_gui_initialized(void);`

定义位置见：

- `sinxos/gui/sinxos-gui.h`

## 2. 相关目录与关键文件

- GUI 初始化实现：`libs/gui/sinxos-gui-init.c`
- GUI 对外总头：`sinxos/gui/sinxos-gui.h`
- XML 布局绑定：`sinxos/gui/sinxos-gui-xml-binding.h`
- 页面控制：`sinxos/gui/controls/sinxos-page.h`
- 窗口展示：`sinxos/gui/controls/sinxos-window.h`
- 显示设备接口：`sinxos/gui/core/sinxos-display.h`
- 事件系统：`sinxos/gui/events/sinxos-base-event.h`、`sinxos/gui/events/sinxos-obj-event.h`
- SDL 屏幕接口：`sinxos/gui/input/screen/sinxos-sdl-screen.h`
- SDL 键盘/鼠标接口：
  - `sinxos/gui/input/keyboard/sinxos-sdl-keyboard.h`
  - `sinxos/gui/input/mouse/sinxos-sdl-mouse.h`
- 参考示例：`libs/gui/main/main.c`
- Linux 依赖安装：`docs/gui/install-linux.md`

## 3. 依赖与构建

### 3.1 Linux 依赖

请优先参考：`docs/gui/install-linux.md`

该文档包含如下第三方组件编译方式：

- SDL2
- freetype2
- zlib
- ffmpeg
- libpng
- libjpeg-turbo
- rlottie

如果你只需要最小 GUI 跑通，至少应确保图形后端与字体链路可用（例如 SDL + freetype）。

## 4. 生命周期与初始化流程

`sinxos_gui_init()` 在 `libs/gui/sinxos-gui-init.c` 中完成完整初始化链路，大致步骤如下：

1. 初始化全局状态与链表容器（display、indev 管理）。
2. 初始化 draw buffer 处理器。
3. 初始化 timer、layout、animation、group 子系统。
4. 初始化 draw 子系统与可选后端：
   - `CONFIG_USE_SW`
   - `CONFIG_USE_SDL_DRAW`
   - `CONFIG_USE_OPENCL`
5. 初始化刷新系统、对象样式系统。
6. 初始化图片解码器与可选编解码模块：
   - lodepng/libpng/libjpeg/bmp/ffmpeg
7. 初始化字体模块（可选 freetype / tiny_ttf）。
8. 标记 GUI 初始化完成。

`sinxos_gui_deinit()` 则执行反向资源释放，包括 display/indev 回收、decoder/theme/font/draw/timer 等模块反初始化。

建议遵循：

- 进程内只做一次全局 init/deinit。
- 在创建控件或加载 UI 前确保 `sinxos_is_gui_initialized() == true`。
- 退出前执行 `sinxos_gui_deinit()`，避免后端资源泄漏。

## 5. 最小可运行示例

以下流程与 `libs/gui/main/main.c` 一致：

```c
#include "sinxos/gui/sinxos-gui.h"
#include "sinxos/gui/sinxos-gui-xml-binding.h"
#include "sinxos/gui/controls/sinxos-window.h"

int main(void)
{
    sinxos_gui_init();

    /* 加载 XML 布局 */
    sinxos_load_ui_layout("ui/button.xml");

    /* 进入窗口显示/事件驱动 */
    sinxos_empty_window_show();

    /* 视具体运行模型决定是否执行 deinit */
    /* sinxos_gui_deinit(); */
    return 0;
}
```

如果是多页面切换场景，可使用：

```c
#include "sinxos/gui/controls/sinxos-page.h"

ui_tree* page = sinxos_page_load("ui/main_page.xml", "fade in", 0);
(void)page;
```

## 6. XML 布局系统

GUI 提供 XML 到对象树的绑定能力，核心接口位于 `sinxos/gui/sinxos-gui-xml-binding.h`：

- `ui_tree* sinxos_load_ui_layout(char* xmlpath);`
- `ui_tree_node* sinxos_find_node_by_name(ui_tree* tree, char* name);`
- `char* sinxos_ui_node_get_attribute(ui_tree_node* node, char* attribute);`

`ui_tree_node` 结构中包含：

- 标签名 `tag`
- 属性列表 `attributes`
- 父子兄弟节点关系
- 实例化后的对象指针 `object`

这意味着你可以：

1. 先通过 XML 声明 UI 结构。
2. 再通过节点名查询对象。
3. 读取属性或绑定业务事件。

## 7. 页面与窗口管理

页面 API（`sinxos/gui/controls/sinxos-page.h`）：

- `sinxos_obj_t* sinxos_page_create(sinxos_obj_t* parent, int width, int height);`
- `ui_tree* sinxos_page_load(char* uifile, char* animation_type, int period_ms);`
- `void sinxos_page_clean_active(void);`

窗口 API（`sinxos/gui/controls/sinxos-window.h`）：

- `sinxos_obj_t* sinxos_empty_window_create(int width, int height);`
- `void sinxos_empty_window_set_title(sinxos_display_t* disp, char* title);`
- `sinxos_display_t* sinxos_empty_window_get_diaplay(void);`
- `void sinxos_empty_window_show(void);`

建议：

- 使用 `sinxos_page_load` 管理页面级布局和动画。
- 调试阶段先用 `sinxos_empty_window_show()` 快速拉起运行环境。

## 8. 事件系统

事件枚举定义见 `sinxos/gui/events/sinxos-base-event.h`，常用事件包括：

- 输入事件：`GUI_EVENT_PRESSED`、`GUI_EVENT_CLICKED`、`GUI_EVENT_KEY`
- 绘制事件：`GUI_EVENT_DRAW_MAIN`、`GUI_EVENT_DRAW_POST`
- 生命周期事件：`GUI_EVENT_CREATE`、`GUI_EVENT_DELETE`
- 页面事件：`GUI_EVENT_SCREEN_LOAD_START`、`GUI_EVENT_SCREEN_LOADED`

对象事件注册（`sinxos/gui/events/sinxos-obj-event.h`）：

- `void sinxos_obj_add_event_cb(sinxos_obj_t* obj, sinxos_event_cb_t event_cb, sinxos_gui_event_code_t filter, void* user_data);`
- `bool sinxos_obj_send_event(sinxos_obj_t* obj, sinxos_gui_event_code_t event_code, void* param);`

典型回调模式：

```c
static void on_click(sinxos_event_t* e)
{
    if(sinxos_event_get_code(e) == GUI_EVENT_CLICKED) {
        /* 处理点击逻辑 */
    }
}

/* 绑定 */
/* sinxos_obj_add_event_cb(btn, on_click, GUI_EVENT_CLICKED, NULL); */
```

## 9. 显示与输入设备接入

### 9.1 Display 接口

`sinxos/gui/core/sinxos-display.h` 提供 display 生命周期与配置：

- 创建/销毁：`sinxos_display_create`、`sinxos_display_delete`
- 默认 display：`sinxos_display_set_default`、`sinxos_display_get_default`
- 分辨率与旋转：`sinxos_display_set_resolution`、`sinxos_display_set_rotation`
- 缓冲区与渲染模式：`sinxos_display_set_buffers`、`sinxos_display_set_render_mode`
- display 事件：`sinxos_display_add_event_cb`、`sinxos_display_send_event`

### 9.2 SDL 屏幕

当启用 `CONFIG_USE_SDL` 时，可用 `sinxos/gui/input/screen/sinxos-sdl-screen.h`：

- `sinxos_display_t* sinxos_sdl_screen_create(int32_t hor_res, int32_t ver_res);`
- `void sinxos_sdl_screen_show(sinxos_display_t* disp);`
- `void sinxos_sdl_screen_set_title(sinxos_display_t* disp, const char* title);`
- `void sinxos_sdl_screen_set_zoom(sinxos_display_t* disp, uint8_t zoom);`

### 9.3 键盘与鼠标

- 键盘：`sinxos_indev_t* sinxos_sdl_keyboard_create(void);`
- 鼠标：`sinxos_indev_t* sinxos_sdl_mouse_create(void);`
- 滚轮：`sinxos_indev_t* sinxos_sdl_mousewheel_create(void);`

可用于在 PC 环境模拟触控/按键交互链路。

## 10. 资源与解码器

从初始化逻辑可见，GUI 支持多种图片/媒体解码器（受编译开关控制）：

- bin decoder（基础）
- lodepng / libpng
- libjpeg
- bmp
- ffmpeg

字体方面支持：

- FreeType（`CONFIG_USE_FREETYPE`）
- tiny_ttf（`CONFIG_USE_TINY_TTF`）

建议：

- 先按业务最小集合开启开关，降低体积与初始化耗时。
- 字体与图片解码器按资源格式逐步启用，不要一次性全开。

## 11. 常见问题与排查

### 11.1 界面不显示

检查顺序：

1. 是否先执行了 `sinxos_gui_init()`。
2. 是否创建并显示了窗口（例如 `sinxos_empty_window_show()`）。
3. XML 路径是否正确（相对路径通常基于运行目录）。
4. SDL/字体依赖是否已安装并被正确链接。

### 11.2 中文或非 ASCII 文本显示异常

`sinxos_gui_init()` 中会检查 UTF-8 编码环境。若告警编码不正确，请确认：

- 源文件保存为 UTF-8。
- 字体支持目标字符集。

### 11.3 页面切换无效果

- 检查 `sinxos_page_load` 的动画类型字符串与周期参数。
- 确认页面 XML 中控件命名无冲突。

### 11.4 回调不触发

- 确认对象事件通过 `sinxos_obj_add_event_cb` 正确注册。
- 过滤事件码不要过窄（调试可先用 `GUI_EVENT_ALL`）。

## 12. 推荐开发流程

1. 先准备最小 XML 页面并跑通 `sinxos_load_ui_layout + sinxos_empty_window_show`。
2. 再引入 `sinxos_page_load` 做页面化切换与动画。
3. 逐步绑定对象事件与业务逻辑。
4. 最后按资源格式开启解码器与字体高级特性。

## 13. 参考

- 模块说明：`libs/gui/README.md`
- Linux 安装：`docs/gui/install-linux.md`
- Demo 入口：`libs/gui/main/main.c`
- 核心头：`sinxos/gui/sinxos-gui.h`
- XML 绑定：`sinxos/gui/sinxos-gui-xml-binding.h`
- 事件定义：`sinxos/gui/events/sinxos-base-event.h`
