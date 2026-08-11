# MY-WATCH — 基于 ESP32-S3 的智能手表系统

基于 ESP32-S3 与 ESP-IDF v6.0 开发的智能手表，集成 GUI 显示、电容触摸、WiFi 联网、HTTP 远程控制与电源管理。从底层驱动到多任务应用层完整自研，在 240×280 分辨率 ILI9341 屏上流畅运行 LVGL 图形界面。

## 硬件平台

| 模块 | 型号 | 接口 |
|------|------|------|
| 主控 | ESP32-S3 | — |
| 屏幕 | ILI9341 (240×280, p169h002 模组) | SPI @40MHz |
| 触摸 | CST816S | I2C |
| 背光 | GPIO8 | 高电平点亮 |

### 引脚定义

```
LCD:  DC=9  CS=10  SCLK=11  MOSI=12  RST=13  BL=8
Touch: SDA=5  SCL=4  RST=6  INT=7  (I2C @0x15)
```

## 技术栈

- **框架**：ESP-IDF v6.0、FreeRTOS、lwIP
- **GUI**：LVGL v8.3（GUI Guider 设计界面）
- **驱动**：SPI DMA 异步刷新、I2C 触摸状态机
- **网络**：WiFi STA（WPA3-SAE）、HTTP Server
- **语言**：C

## 功能特性

### 显示驱动
- ILI9341 SPI 驱动，包含厂商初始化序列（Porch/Gamma/INVON 等）
- **DMA 异步刷新**：`on_color_trans_done` 回调在 DMA 传输完成后通知 LVGL 渲染下一帧，避免撕裂
- **双缓冲**：50 行 × 2 块 DMA 内存，LVGL 渲染与 SPI 传输并行
- 字节序配置：`LV_COLOR_16_SWAP=1` + ILI9341 大端匹配

### 触摸驱动
- CST816S 边沿触发状态机：INT 下降沿置位 → 读取 I2C → `num_touch=0` 清除
- 无触摸时不做 I2C 读取，避免卡顿；滑动检测不丢失坐标

### FreeRTOS 多任务架构
| 任务 | 优先级 | 职责 |
|------|--------|------|
| WiFi | 5 | 连接管理 + 自动重连 |
| power | 3 | 休眠/唤醒监控 |
| LVGL | 2 | UI 渲染（持互斥锁跑 `lv_timer_handler`）|
| HTTP | (httpd) | 响应网页请求 |

通过 `xSemaphoreCreateMutex` 保护所有 LVGL API 调用，支持业务任务安全更新 UI。

### WiFi 与 HTTP 服务
- WiFi STA 模式，支持 WPA3-SAE
- HTTP Server 提供 RESTful 接口：

| 路由 | 方法 | 功能 |
|------|------|------|
| `/` | GET | HTML 控制页面 |
| `/wake` | POST | 唤醒手表 |
| `/state` | GET | 查询电源状态 JSON |

### 电源管理
- 10 秒无操作自动休眠（关背光 + LVGL 黑色覆盖层双保险）
- 双唤醒源：触摸 INT 中断 / HTTP `/wake` 接口
- 休眠态 50ms 轮询，唤醒响应不可察觉

## 目录结构

```
MY-WATCH/
├── main/                   # 主程序入口
│   └── main.c              # app_main: 初始化 + 启动各任务
├── system/                 # 自研驱动与功能模块
│   ├── lcd.c/.h            # ILI9341 LCD 驱动 + 背光控制
│   ├── touch.c/.h          # CST816S 触摸驱动（状态机）
│   ├── wifi.c/.h           # WiFi STA 连接管理
│   ├── power.c/.h          # 电源/休眠管理
│   └── http_server.c/.h    # HTTP 服务器
├── component/
│   ├── lv-porting/         # LVGL 移植层（disp/indev/tick + FreeRTOS 锁）
│   ├── lvgl/               # LVGL v8.3 核心源码
│   └── guider/             # GUI Guider 生成的界面代码
├── CMakeLists.txt          # 顶层 CMake（EXTRA_COMPONENT_DIRS=system）
└── partitions.csv          # 分区表
```

## 编译烧录

### 环境要求
- ESP-IDF v6.0.2
- 目标芯片：ESP32-S3

### 步骤

```bash
# 1. 配置 WiFi（修改 main/main.c）
#define WIFI_SSID       "your_ssid"
#define WIFI_PASSWORD   "your_password"

# 2. 首次构建需 reconfigure 下载 esp_lcd_ili9341 组件
idf.py reconfigure

# 3. 编译
idf.py build

# 4. 烧录
idf.py flash monitor
```

启动后串口会打印 WiFi 连接日志与获取的 IP 地址。

## 使用方法

### 触摸交互
- 左右滑动切换 TabView 页面
- 10 秒不操作自动熄屏休眠，触摸屏幕即可唤醒

### 网页远程控制
1. 手表连上 WiFi 后，串口打印 IP 地址（屏幕也会显示）
2. 手机/电脑浏览器访问 `http://<手表IP>/`
3. 点击"唤醒手表"按钮即可远程点亮屏幕
4. 页面每 2 秒自动刷新电源状态

## 关键技术点

- **SPI DMA 异步刷新**：传输完成回调驱动 LVGL 渲染，解决同步刷新撕裂
- **CST816S 边沿触发状态机**：解决 INT 电平检测丢触摸、残留坐标误判
- **`esp_netif_init` 初始化顺序**：必须在 `esp_event_loop_create_default` 之前，否则 `tcpip_inpkt (Invalid mbox)` 断言
- **ILI9341 与 ST7789V 差异**：ILI9341 需 0x21 INVON 反相命令，无 `data_endian` 字段
- **`extern` 打破循环依赖**：system 组件用 extern 声明 `lvgl_lock/unlock`，避免与 lv-porting 循环依赖

## License

MIT
