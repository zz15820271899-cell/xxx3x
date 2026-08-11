#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/i2c_master.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"               /* esp_rom_delay_us */
#include "esp_err.h"
#include "esp_log.h"
#include "lcd.h"                       /* 复用 EXAMPLE_LCD_H_RES / V_RES 做边界裁剪 */
#include "touch.h"

static const char *TAG = "touch";

/* CST816S 寄存器地址（参考 Espressif 官方 esp_lcd_touch_cst816s 驱动）：
 *   0x00 gesture_id
 *   0x01 status
 *   0x02 num_touch  ← 数据起始寄存器
 *   0x03 X_H (高4位事件标志, 低4位 X[11:8])
 *   0x04 X_L (X[7:0])
 *   0x05 Y_H (高4位 touch id, 低4位 Y[11:8])
 *   0x06 Y_L (Y[7:0])
 * 备注: 之前误把 0x01 当 num_touch、0x02 当 X_H，地址偏移导致 X 坐标错误
 */
#define CST816S_REG_GESTURE     0x00
#define CST816S_REG_DATA_START  0x02   /* num_touch 起始，连续读 5 字节 */
#define CST816S_REG_NUM_TOUCH   0x02
#define CST816S_REG_X_H         0x03
#define CST816S_REG_X_L         0x04
#define CST816S_REG_Y_H         0x05
#define CST816S_REG_Y_L         0x06

/* 静态句柄 */
static SemaphoreHandle_t        touch_mux   = NULL;   /* ISR Give / 主循环 Take */
static i2c_master_bus_handle_t  s_i2c_bus   = NULL;
static i2c_master_dev_handle_t  s_touch_dev = NULL;

/* 备注: 触摸状态机标志
 *   - INT 下降沿触发时 ISR 置位 s_touch_active=true，并 give 信号量
 *   - touch_read_point 检查 s_touch_active：true 才读 I2C，false 直接返回
 *   - 读 I2C 发现 num_touch=0（手指离开）→ 清除 s_touch_active
 *   这样无触摸时不做 I2C 读取（不卡顿），有触摸时持续读取（支持滑动）*/
static volatile bool s_touch_active = false;

/* 最后一次触摸活动的 tick（ISR 更新），供 power 模块做休眠计时
 * 备注: 用 xTaskGetTickCountFromISR() 在 ISR 中获取当前 tick，开销小 */
static volatile uint32_t s_last_activity_tick = 0;


/* ============================================================
 * touch_isr_handler() —— GPIO7 下降沿中断回调
 * 备注: ISR 内严禁 I2C / LOG / printf / malloc，只置位标志 + 释放信号量
 * ============================================================ */
static void IRAM_ATTR touch_isr_handler(void *arg)
{
    BaseType_t higher_task_woken = pdFALSE;
    s_touch_active = true;                        /* 标记触摸中，允许 touch_read_point 读 I2C */
    s_last_activity_tick = xTaskGetTickCountFromISR();  /* 记录活动时间，供休眠计时 */
    xSemaphoreGiveFromISR(touch_mux, &higher_task_woken);
    portYIELD_FROM_ISR(higher_task_woken);
}


/* ============================================================
 * touch_init() —— 阶段 B 主入口
 * 步骤：信号量 → I2C 总线 → 添加设备 → RST 复位 → INT 配置 → 挂 ISR
 * ============================================================ */
esp_err_t touch_init(void)
{
    /* 步骤 0：创建二值信号量 */
    touch_mux = xSemaphoreCreateBinary();
    if (touch_mux == NULL) {
        ESP_LOGE(TAG, "create touch_mux failed");
        return ESP_ERR_NO_MEM;
    }

    /* 步骤 1：创建 I2C master 总线 */
    i2c_master_bus_config_t bus_config = {
        .i2c_port           = I2C_MASTER_NUM,
        .sda_io_num         = I2C_MASTER_SDA_IO,
        .scl_io_num         = I2C_MASTER_SCL_IO,
        .clk_source         = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt  = 7,
        .flags              = { .enable_internal_pullup = true },
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &s_i2c_bus));

    /* 步骤 2：在总线上添加 CST816S 设备 */
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = CST816S_I2C_ADDR,
        .scl_speed_hz    = I2C_MASTER_FREQ_HZ,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(s_i2c_bus, &dev_cfg, &s_touch_dev));

    /* 步骤 3：RST 引脚（GPIO6）配置 + 硬复位时序 */
    gpio_config_t rst_conf = {
        .pin_bit_mask = 1ULL << EXAMPLE_LCD_TOUCH_RST,
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&rst_conf));
    gpio_set_level(EXAMPLE_LCD_TOUCH_RST, 0);
    esp_rom_delay_us(10 * 1000);                 /* 拉低 ≥10ms */
    gpio_set_level(EXAMPLE_LCD_TOUCH_RST, 1);
    esp_rom_delay_us(50 * 1000);                 /* 拉高后等 ≥50ms */

    /* 步骤 4：INT 引脚（GPIO7）配置 —— 下降沿中断 */
    gpio_config_t int_conf = {
        .pin_bit_mask = 1ULL << EXAMPLE_LCD_TOUCH_INT,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,       /* CST816S INT 开漏，必须上拉 */
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&int_conf));

    /* 步骤 5：安装 GPIO ISR 服务并挂载回调
     * 备注: gpio_install_isr_service 全局只装一次，若别处已装可去掉这行 */
    esp_err_t ret = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "install isr service failed: %s", esp_err_to_name(ret));
        return ret;
    }
    ESP_ERROR_CHECK(gpio_isr_handler_add(EXAMPLE_LCD_TOUCH_INT, touch_isr_handler, NULL));

    ESP_LOGI(TAG, "touch init OK (CST816S @0x%02X)", CST816S_I2C_ADDR);
    return ESP_OK;
}


/* ============================================================
 * touch_read_point() —— I2C 读 CST816S 解析当前触点
 * 返回 true=有按下且 x/y 有效；false=无按下
 * 备注: 用 s_touch_active 标志做闸门——
 *   - INT 下降沿 ISR 置位 s_touch_active=true
 *   - 只有 s_touch_active=true 时才读 I2C（无触摸时不读，不卡顿）
 *   - 读到 num_touch=0（手指离开）→ 清除 s_touch_active，下次不读
 *   - 读到 num_touch>0 → 持续返回坐标，让 LVGL 能识别滑动
 * ============================================================ */
bool touch_read_point(uint16_t *x, uint16_t *y)
{
    if (x == NULL || y == NULL) return false;

    /* 闸门：s_touch_active=false 时直接返回，不读 I2C */
    if (!s_touch_active) {
        return false;
    }

    /* 步骤 6：I2C 从 0x02 连续读 5 字节（num_touch, X_H, X_L, Y_H, Y_L）
     * 备注: 官方 esp_lcd_touch_cst816s 驱动从 0x02 开始读
     *       v6.0 用 i2c_master_transmit_receive 一次完成"写寄存器地址 + 读数据" */
    uint8_t reg = CST816S_REG_DATA_START;
    uint8_t buf[5] = {0};

    if (i2c_master_transmit_receive(s_touch_dev, &reg, 1, buf, sizeof(buf), -1) != ESP_OK) {
        return false;
    }

    /* 步骤 7：解析触点数（buf[0] = num_touch）
     * 备注: CST816S 手指离开后 num_touch 自动归零 */
    uint8_t num = buf[0] & 0x0F;
    if (num == 0) {
        /* 手指已离开，清除触摸状态，下次不再读 I2C */
        s_touch_active = false;
        return false;
    }

    /* 步骤 8：解析坐标（X_H/Y_H 高 4 位是标志，& 0x0F 取坐标高 4 位）
     * buf[1]=X_H, buf[2]=X_L, buf[3]=Y_H, buf[4]=Y_L */
    uint16_t raw_x = ((uint16_t)(buf[1] & 0x0F) << 8) | buf[2];
    uint16_t raw_y = ((uint16_t)(buf[3] & 0x0F) << 8) | buf[4];

    /* 步骤 9：边界裁剪（防脏值越界）*/
    if (raw_x >= EXAMPLE_LCD_H_RES) raw_x = EXAMPLE_LCD_H_RES - 1;
    if (raw_y >= EXAMPLE_LCD_V_RES) raw_y = EXAMPLE_LCD_V_RES - 1;

    /* 步骤 10：方向校正（与 LCD 的 swap_xy/mirror 对齐，按需启用）*/
    //if (lcd_swap_xy)  { uint16_t t = raw_x; raw_x = raw_y; raw_y = t; } 
    //if (lcd_mirror_x) { raw_x = EXAMPLE_LCD_H_RES - 1 - raw_x; } 
    //if (lcd_mirror_y) { raw_y = EXAMPLE_LCD_V_RES - 1 - raw_y; } 

    *x = raw_x;
    *y = raw_y;
    return true;
}


/* ============================================================
 * touch_wait_event() —— 阻塞等待触摸事件
 * ============================================================ */
BaseType_t touch_wait_event(TickType_t ticks_to_wait)
{
    return xSemaphoreTake(touch_mux, ticks_to_wait);
}


/* ============================================================
 * touch_get_semaphore() —— 暴露信号量给外部
 * ============================================================ */
SemaphoreHandle_t  touch_get_semaphore(void)
{
    return touch_mux;
}


/* ============================================================
 * touch_get_last_activity_tick() —— 返回最后一次触摸的 tick
 * 备注: 供 power 模块计算无操作时长，判断是否进入休眠
 *       ISR 里用 xTaskGetTickCountFromISR() 更新，单位为 FreeRTOS tick
 * ============================================================ */
uint32_t touch_get_last_activity_tick(void)
{
    return s_last_activity_tick;
}
