#include "max30102.h"
#include "esp_log.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdlib.h>

#define MAX30102_I2C_TIMEOUT_MS     100
#define MAX30102_DEV_CLK_HZ         100000   // 与 I2C1 默认 100kHz 一致；datasheet 上限 400k

#define MAX30102_RESET_POLL_MS      2
#define MAX30102_RESET_TIMEOUT_MS   100

struct max30102_dev_s {
    i2c_master_dev_handle_t dev;
    gpio_num_t              int_gpio;
    char                    tag[24];
    max30102_config_t       cfg;             // 缓存配置，便于 reinit 或调试
    SemaphoreHandle_t       isr_sem;         // ISR 唤醒任务用，外部传入，仅引用
    bool                    isr_installed;   // gpio_isr_handler_add 是否成功
};

// --------------------------------------------------------------
// 底层寄存器读写
// --------------------------------------------------------------

esp_err_t max30102_write_reg(max30102_handle_t h, uint8_t reg, uint8_t value)
{
    if (!h) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t buf[2] = { reg, value };
    return i2c_master_transmit(h->dev, buf, 2, MAX30102_I2C_TIMEOUT_MS);
}

esp_err_t max30102_read_reg(max30102_handle_t h, uint8_t reg, uint8_t *value)
{
    if (!h || !value) {
        return ESP_ERR_INVALID_ARG;
    }
    return i2c_master_transmit_receive(h->dev, &reg, 1, value, 1, MAX30102_I2C_TIMEOUT_MS);
}

esp_err_t max30102_read_burst(max30102_handle_t h, uint8_t reg, uint8_t *buf, size_t len)
{
    if (!h || !buf || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    // FIFO_DATA (0x07) 地址不自增，连续读多字节直接从 FIFO 弹出（datasheet pg.14）
    return i2c_master_transmit_receive(h->dev, &reg, 1, buf, len, MAX30102_I2C_TIMEOUT_MS);
}

// --------------------------------------------------------------
// 高层操作
// --------------------------------------------------------------

esp_err_t max30102_read_part_id(max30102_handle_t h, uint8_t *part_id)
{
    return max30102_read_reg(h, MAX30102_REG_PART_ID, part_id);
}

esp_err_t max30102_soft_reset(max30102_handle_t h)
{
    if (!h) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = max30102_write_reg(h, MAX30102_REG_MODE_CONFIG, MAX30102_MODE_RESET);
    if (err != ESP_OK) {
        return err;
    }

    // poll MODE_CONFIG.bit6 直到自清（datasheet pg.18：复位完成后 RESET 位自动归零）
    uint32_t elapsed = 0;
    while (elapsed < MAX30102_RESET_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(MAX30102_RESET_POLL_MS));
        elapsed += MAX30102_RESET_POLL_MS;

        uint8_t mode = 0;
        err = max30102_read_reg(h, MAX30102_REG_MODE_CONFIG, &mode);
        if (err == ESP_OK && (mode & MAX30102_MODE_RESET) == 0) {
            return ESP_OK;
        }
    }
    ESP_LOGW(h->tag, "soft reset timeout (>%dms)", MAX30102_RESET_TIMEOUT_MS);
    return ESP_ERR_TIMEOUT;
}

esp_err_t max30102_clear_fifo(max30102_handle_t h)
{
    if (!h) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err;
    err = max30102_write_reg(h, MAX30102_REG_FIFO_WR_PTR, 0x00);
    if (err != ESP_OK) return err;
    err = max30102_write_reg(h, MAX30102_REG_OVF_COUNTER, 0x00);
    if (err != ESP_OK) return err;
    return max30102_write_reg(h, MAX30102_REG_FIFO_RD_PTR, 0x00);
}

void max30102_default_config(max30102_config_t *cfg)
{
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));

    cfg->bus_id            = I2C_BUS_1;
    cfg->addr              = MAX30102_ADDR_DEFAULT;
    cfg->int_gpio          = GPIO_NUM_12;
    cfg->log_tag           = "MAX30102";

    cfg->mode              = MAX30102_MODE_SPO2;
    cfg->adc_range         = MAX30102_ADC_RGE_8192NA;     // 中等增益，皮肤典型范围
    cfg->sample_rate       = MAX30102_SR_100HZ;
    cfg->pulse_width       = MAX30102_PW_411US_18BIT;     // 最高分辨率
    cfg->smp_average       = MAX30102_SMP_AVE_4;          // 100Hz / 4 = 25Hz 有效输出
    cfg->fifo_rollover     = true;
    cfg->a_full_threshold  = 0x0F;                        // FIFO 17 sample 时触发 A_FULL
    cfg->led_red_pa        = 0x5F;                        // ≈ 19mA（5/15 实测：0x24→0x3F 改善但 IR/Red 仍 1.16，继续加大）
    cfg->led_ir_pa         = 0x5F;
    cfg->enable_ppg_rdy_int = true;
    cfg->enable_a_full_int  = false;
}

// --------------------------------------------------------------
// init / destroy
// --------------------------------------------------------------

// 内部：按 cfg 写所有寄存器（不含 reset / fifo clear）
static esp_err_t max30102_apply_config(max30102_handle_t h, const max30102_config_t *cfg)
{
    esp_err_t err;

    // FIFO_CONFIG: SMP_AVE | ROLLOVER_EN | A_FULL_THRESHOLD
    uint8_t fifo_cfg = cfg->smp_average
                     | (cfg->fifo_rollover ? MAX30102_FIFO_ROLLOVER_EN : 0)
                     | (cfg->a_full_threshold & 0x0F);
    err = max30102_write_reg(h, MAX30102_REG_FIFO_CONFIG, fifo_cfg);
    if (err != ESP_OK) return err;

    // MODE_CONFIG: 直接写 MODE 位（SHDN=0, RESET=0）
    err = max30102_write_reg(h, MAX30102_REG_MODE_CONFIG, cfg->mode);
    if (err != ESP_OK) return err;

    // SPO2_CONFIG: ADC_RGE | SR | LED_PW
    uint8_t spo2_cfg = cfg->adc_range | cfg->sample_rate | cfg->pulse_width;
    err = max30102_write_reg(h, MAX30102_REG_SPO2_CONFIG, spo2_cfg);
    if (err != ESP_OK) return err;

    // LED 电流
    err = max30102_write_reg(h, MAX30102_REG_LED1_PA, cfg->led_red_pa);
    if (err != ESP_OK) return err;
    err = max30102_write_reg(h, MAX30102_REG_LED2_PA, cfg->led_ir_pa);
    if (err != ESP_OK) return err;

    // INT_ENABLE_1: A_FULL_EN | PPG_RDY_EN
    uint8_t int_en1 = 0;
    if (cfg->enable_a_full_int)  int_en1 |= MAX30102_INT_A_FULL;
    if (cfg->enable_ppg_rdy_int) int_en1 |= MAX30102_INT_PPG_RDY;
    err = max30102_write_reg(h, MAX30102_REG_INT_ENABLE_1, int_en1);
    if (err != ESP_OK) return err;

    // INT_ENABLE_2: 本项目不用 DIE_TEMP 中断
    err = max30102_write_reg(h, MAX30102_REG_INT_ENABLE_2, 0x00);
    if (err != ESP_OK) return err;

    return ESP_OK;
}

esp_err_t max30102_create(const max30102_config_t *cfg, max30102_handle_t *out)
{
    if (!cfg || !out) {
        return ESP_ERR_INVALID_ARG;
    }
    if (cfg->bus_id >= I2C_BUS_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    const char *tag = cfg->log_tag ? cfg->log_tag : "max30102";

    i2c_master_bus_handle_t bus = i2c_bus_get_handle(cfg->bus_id);
    if (!bus) {
        ESP_LOGE(tag, "bus %d not initialized (call i2c_bus_init first)",
                 (int)cfg->bus_id);
        return ESP_ERR_INVALID_STATE;
    }

    max30102_handle_t h = calloc(1, sizeof(struct max30102_dev_s));
    if (!h) {
        return ESP_ERR_NO_MEM;
    }
    strncpy(h->tag, tag, sizeof(h->tag) - 1);
    h->int_gpio = cfg->int_gpio;
    memcpy(&h->cfg, cfg, sizeof(*cfg));

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = cfg->addr,
        .scl_speed_hz    = MAX30102_DEV_CLK_HZ,
    };
    esp_err_t err = i2c_master_bus_add_device(bus, &dev_cfg, &h->dev);
    if (err != ESP_OK) {
        ESP_LOGE(h->tag, "add device failed: %s", esp_err_to_name(err));
        free(h);
        return err;
    }

    // 验芯片在线（PART_ID 应得 0x15）
    uint8_t part_id = 0;
    err = max30102_read_part_id(h, &part_id);
    if (err != ESP_OK) {
        ESP_LOGW(h->tag, "read PART_ID failed: %s (sensor may be absent)",
                 esp_err_to_name(err));
        // 失败不阻塞 —— 允许无传感器场景下编译验证（与 SHT30/GY906 行为一致）
    } else if (part_id != MAX30102_PART_ID_EXPECTED) {
        ESP_LOGW(h->tag, "PART_ID mismatch: got 0x%02X expect 0x%02X",
                 part_id, MAX30102_PART_ID_EXPECTED);
    } else {
        ESP_LOGI(h->tag, "PART_ID = 0x%02X (OK)", part_id);
    }

    // 软复位（如果传感器不在线会失败，但不阻塞）
    err = max30102_soft_reset(h);
    if (err != ESP_OK) {
        ESP_LOGW(h->tag, "soft_reset failed: %s", esp_err_to_name(err));
    }

    // 应用 cfg
    err = max30102_apply_config(h, cfg);
    if (err != ESP_OK) {
        ESP_LOGW(h->tag, "apply_config failed: %s", esp_err_to_name(err));
    }

    // 清 FIFO 指针，确保第一笔数据是新的
    max30102_clear_fifo(h);

    *out = h;
    ESP_LOGI(h->tag, "ready: I2C%d addr=0x%02X clk=%dHz INT_GPIO=%d",
             (int)cfg->bus_id, cfg->addr, MAX30102_DEV_CLK_HZ, (int)cfg->int_gpio);
    return ESP_OK;
}

esp_err_t max30102_destroy(max30102_handle_t h)
{
    if (!h) {
        return ESP_OK;
    }
    // 卸载 ISR（如果装过）
    if (h->isr_installed) {
        gpio_isr_handler_remove(h->int_gpio);
        h->isr_installed = false;
    }
    // 进入低功耗：写 MODE_CONFIG.SHDN=1（仅当 dev 还有效时尝试，失败忽略）
    if (h->dev) {
        max30102_write_reg(h, MAX30102_REG_MODE_CONFIG, MAX30102_MODE_SHDN);
        i2c_master_bus_rm_device(h->dev);
    }
    free(h);
    return ESP_OK;
}

// --------------------------------------------------------------
// ISR + FIFO sample 读取
// --------------------------------------------------------------

// ISR handler 必须 IRAM_ATTR：cache disable 期间也要能执行（datasheet 与 FreeRTOS 通用约束）
static void IRAM_ATTR max30102_isr_handler(void *arg)
{
    max30102_handle_t h = (max30102_handle_t)arg;
    if (h && h->isr_sem) {
        BaseType_t hp_task_woken = pdFALSE;
        xSemaphoreGiveFromISR(h->isr_sem, &hp_task_woken);
        if (hp_task_woken == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

esp_err_t max30102_install_isr(max30102_handle_t h, SemaphoreHandle_t sem)
{
    if (!h || !sem) {
        return ESP_ERR_INVALID_ARG;
    }
    if (h->int_gpio == GPIO_NUM_NC) {
        ESP_LOGW(h->tag, "int_gpio = NC, ISR not installed");
        return ESP_ERR_INVALID_STATE;
    }
    if (h->isr_installed) {
        ESP_LOGW(h->tag, "ISR already installed");
        return ESP_ERR_INVALID_STATE;
    }

    h->isr_sem = sem;

    // GPIO 配置：输入 + 内部上拉 + 下降沿
    // MAX30102 INT 是 Open-Drain Active-Low（datasheet pg.13），紫板模块自带 4.7k 上拉到 +1.8V/+3V3。
    // 这里再启用 ESP32 内部上拉做冗余，提高抗噪。
    gpio_config_t io_cfg = {
        .pin_bit_mask = 1ULL << (uint32_t)h->int_gpio,
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_NEGEDGE,
    };
    esp_err_t err = gpio_config(&io_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(h->tag, "gpio_config failed: %s", esp_err_to_name(err));
        return err;
    }

    // ISR 服务全局唯一。如已被其他 component 注册，返回 INVALID_STATE 视为正常。
    err = gpio_install_isr_service(ESP_INTR_FLAG_LEVEL1);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(h->tag, "gpio_install_isr_service failed: %s", esp_err_to_name(err));
        return err;
    }

    err = gpio_isr_handler_add(h->int_gpio, max30102_isr_handler, h);
    if (err != ESP_OK) {
        ESP_LOGE(h->tag, "gpio_isr_handler_add failed: %s", esp_err_to_name(err));
        return err;
    }

    // 关键修复（5/15 J8 实测发现的死锁 bug）：
    // create() 写完 INT_ENABLE_1 后，PPG_RDY 立刻开始触发，INT 引脚被拉低；
    // 之后任何调 install_isr 都已经错过了第一次"高→低"下降沿。
    // 必须在装好 ISR 之后主动读 INT_STATUS 清挂起，让 INT 回高，
    // 下一个 PPG_RDY 才会重新产生干净的下降沿。
    uint8_t st1 = 0, st2 = 0;
    max30102_read_reg(h, MAX30102_REG_INT_STATUS_1, &st1);
    max30102_read_reg(h, MAX30102_REG_INT_STATUS_2, &st2);

    h->isr_installed = true;
    ESP_LOGI(h->tag, "ISR installed on GPIO%d (falling edge), INT pre-cleared (S1=0x%02X S2=0x%02X)",
             (int)h->int_gpio, st1, st2);
    return ESP_OK;
}

esp_err_t max30102_uninstall_isr(max30102_handle_t h)
{
    if (!h) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!h->isr_installed) {
        return ESP_OK;
    }
    esp_err_t err = gpio_isr_handler_remove(h->int_gpio);
    h->isr_installed = false;
    h->isr_sem = NULL;
    return err;
}

esp_err_t max30102_read_fifo_samples(max30102_handle_t h,
                                     max30102_sample_t *samples,
                                     size_t             max_count,
                                     size_t            *out_count)
{
    if (!h || !samples || !out_count) {
        return ESP_ERR_INVALID_ARG;
    }
    *out_count = 0;

    // 1) 读 INT_STATUS_1 清中断（datasheet pg.12：read-to-clear）
    //    必须读，否则下次 PPG_RDY 上升沿不会再触发 INT 引脚翻转
    uint8_t int_status_1 = 0;
    esp_err_t err = max30102_read_reg(h, MAX30102_REG_INT_STATUS_1, &int_status_1);
    if (err != ESP_OK) {
        return err;
    }

    // 2) 读 WR_PTR / RD_PTR 算可用 sample 数（mod 32）
    uint8_t wr_ptr = 0, rd_ptr = 0;
    err = max30102_read_reg(h, MAX30102_REG_FIFO_WR_PTR, &wr_ptr);
    if (err != ESP_OK) return err;
    err = max30102_read_reg(h, MAX30102_REG_FIFO_RD_PTR, &rd_ptr);
    if (err != ESP_OK) return err;

    int avail = (int)wr_ptr - (int)rd_ptr;
    if (avail < 0) {
        avail += 32;             // wrap
    } else if (avail == 0) {
        // 中断可能是 PWR_RDY 这类与 FIFO 无关的事件，安全返回
        return ESP_OK;
    }

    size_t n = (size_t)avail;
    if (n > max_count) {
        n = max_count;
    }

    // 3) burst read：FIFO_DATA 地址不自增，连读 n*6 字节直接弹出 n 个 sample
    //    最坏 32 * 6 = 192 字节，栈上分配安全（FreeRTOS 任务栈默认 ≥4KB）
    uint8_t buf[32 * 6];
    err = max30102_read_burst(h, MAX30102_REG_FIFO_DATA, buf, n * 6);
    if (err != ESP_OK) {
        return err;
    }

    // 4) 解析大端 18-bit（每 sample 6 字节 = Red 3B + IR 3B）
    //    datasheet pg.14：bit23~18 为零，bit17~0 为 ADC count
    for (size_t i = 0; i < n; i++) {
        const uint8_t *p = &buf[i * 6];
        uint32_t red = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | (uint32_t)p[2];
        uint32_t ir  = ((uint32_t)p[3] << 16) | ((uint32_t)p[4] << 8) | (uint32_t)p[5];
        samples[i].red_raw = red & 0x3FFFF;
        samples[i].ir_raw  = ir  & 0x3FFFF;
    }

    // 5) 不必显式回写 RD_PTR：FIFO_DATA 被读 n*6 字节后，芯片内部
    //    RD_PTR 自动 += n（datasheet pg.14 "the read pointer is automatically advanced"）

    *out_count = n;
    return ESP_OK;
}
