#include "gy906.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdlib.h>

#define GY906_I2C_TIMEOUT_MS    100
#define GY906_DEV_CLK_HZ        100000   // SMBus 上限即 100kHz，与 i2c_bus 默认一致

struct gy906_dev_s {
    i2c_master_dev_handle_t dev;
    uint8_t                 addr_7bit;   // 缓存一份，PEC 计算要 8-bit 形式
    char                    tag[24];
};

// SMBus PEC: CRC-8 poly 0x07, init 0x00, no reflect, no XOR-out
static uint8_t crc8_smbus(const uint8_t *data, size_t len)
{
    uint8_t crc = 0x00;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07)
                               : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

// 一次 SMBus Read Word：写 cmd → repeated start → 读 3B（DataL DataH PEC）。
// PEC 校验输入 = {ADDR<<1|W, cmd, ADDR<<1|R, DataL, DataH}（5 字节）。
static esp_err_t gy906_smbus_read_word(gy906_handle_t h, uint8_t cmd, uint16_t *raw_out)
{
    uint8_t tx = cmd;
    uint8_t rx[3] = {0};

    esp_err_t err = i2c_master_transmit_receive(
        h->dev, &tx, 1, rx, 3, GY906_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t pec_input[5] = {
        (uint8_t)((h->addr_7bit << 1) | 0),
        cmd,
        (uint8_t)((h->addr_7bit << 1) | 1),
        rx[0],
        rx[1],
    };
    uint8_t pec_calc = crc8_smbus(pec_input, sizeof(pec_input));
    if (pec_calc != rx[2]) {
        ESP_LOGW(h->tag, "PEC mismatch on reg 0x%02X (got 0x%02X expect 0x%02X)",
                 cmd, rx[2], pec_calc);
        return ESP_ERR_INVALID_CRC;
    }

    *raw_out = ((uint16_t)rx[1] << 8) | rx[0];   // 小端：DataL 在前
    return ESP_OK;
}

esp_err_t gy906_create(const gy906_config_t *cfg, gy906_handle_t *out)
{
    if (!cfg || !out) {
        return ESP_ERR_INVALID_ARG;
    }
    if (cfg->bus_id >= I2C_BUS_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    const char *tag = cfg->log_tag ? cfg->log_tag : "gy906";

    i2c_master_bus_handle_t bus = i2c_bus_get_handle(cfg->bus_id);
    if (!bus) {
        ESP_LOGE(tag, "bus %d not initialized (call i2c_bus_init first)",
                 (int)cfg->bus_id);
        return ESP_ERR_INVALID_STATE;
    }

    gy906_handle_t h = calloc(1, sizeof(struct gy906_dev_s));
    if (!h) {
        return ESP_ERR_NO_MEM;
    }
    h->addr_7bit = cfg->addr;
    strncpy(h->tag, tag, sizeof(h->tag) - 1);

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = cfg->addr,
        .scl_speed_hz    = GY906_DEV_CLK_HZ,
    };
    esp_err_t err = i2c_master_bus_add_device(bus, &dev_cfg, &h->dev);
    if (err != ESP_OK) {
        ESP_LOGE(h->tag, "add device failed: %s", esp_err_to_name(err));
        free(h);
        return err;
    }

    *out = h;
    ESP_LOGI(h->tag, "ready: I2C%d addr=0x%02X clk=%dHz",
             (int)cfg->bus_id, cfg->addr, GY906_DEV_CLK_HZ);
    return ESP_OK;
}

esp_err_t gy906_destroy(gy906_handle_t h)
{
    if (!h) {
        return ESP_OK;
    }
    if (h->dev) {
        i2c_master_bus_rm_device(h->dev);
    }
    free(h);
    return ESP_OK;
}

esp_err_t gy906_read_temp(gy906_handle_t h, uint8_t ram_reg, float *temp_c)
{
    if (!h || !temp_c) {
        return ESP_ERR_INVALID_ARG;
    }
    if (ram_reg != GY906_RAM_TA &&
        ram_reg != GY906_RAM_TOBJ1 &&
        ram_reg != GY906_RAM_TOBJ2) {
        return ESP_ERR_INVALID_ARG;
    }

    uint16_t raw = 0;
    esp_err_t err = gy906_smbus_read_word(h, ram_reg, &raw);

    // PEC 失败重试 1 次（红外抖动 / 指尖压力变化常见）
    if (err == ESP_ERR_INVALID_CRC) {
        vTaskDelay(pdMS_TO_TICKS(2));
        err = gy906_smbus_read_word(h, ram_reg, &raw);
    }
    if (err != ESP_OK) {
        return err;
    }

    // 错误位：raw 最高 bit = 1 表示传感器报错（视场无物体 / 超量程 / 未初始化）
    if (raw & 0x8000) {
        ESP_LOGW(h->tag, "sensor error flag on reg 0x%02X (raw=0x%04X)", ram_reg, raw);
        return ESP_ERR_INVALID_RESPONSE;
    }

    // 14-bit ADC × 0.02 K/LSB - 273.15 = °C
    *temp_c = (float)raw * 0.02f - 273.15f;
    return ESP_OK;
}

esp_err_t gy906_read_both(gy906_handle_t h, float *ta_c, float *to_c)
{
    if (!h || !ta_c || !to_c) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = gy906_read_temp(h, GY906_RAM_TA, ta_c);
    if (err != ESP_OK) {
        return err;
    }
    return gy906_read_temp(h, GY906_RAM_TOBJ1, to_c);
}
