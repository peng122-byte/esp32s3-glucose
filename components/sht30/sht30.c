#include "sht30.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
#include <stdlib.h>

// SHT30 命令字（datasheet v6 §4）
#define SHT30_CMD_SOFT_RESET        0x30A2
#define SHT30_CMD_READ_STATUS       0xF32D
#define SHT30_CMD_CLEAR_STATUS      0x3041
#define SHT30_CMD_SINGLE_HIGH_CS    0x2C06   // 高精度 + clock stretching

#define SHT30_I2C_TIMEOUT_MS        100
#define SHT30_MEAS_DURATION_MS      20       // 高精度典型 12.5ms，留 7.5ms 余量
#define SHT30_DEV_CLK_HZ            100000

struct sht30_dev_s {
    i2c_master_dev_handle_t dev;
    char                    tag[24];
};

// CRC-8: poly 0x31 (x^8 + x^5 + x^4 + 1), init 0xFF (datasheet §4.12)
static uint8_t sht30_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31)
                               : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

static esp_err_t sht30_send_cmd(sht30_handle_t h, uint16_t cmd)
{
    uint8_t buf[2] = { (uint8_t)(cmd >> 8), (uint8_t)(cmd & 0xFF) };
    return i2c_master_transmit(h->dev, buf, 2, SHT30_I2C_TIMEOUT_MS);
}

esp_err_t sht30_create(const sht30_config_t *cfg, sht30_handle_t *out)
{
    if (!cfg || !out) {
        return ESP_ERR_INVALID_ARG;
    }
    if (cfg->bus_id >= I2C_BUS_MAX) {
        return ESP_ERR_INVALID_ARG;
    }

    const char *tag = cfg->log_tag ? cfg->log_tag : "sht30";

    i2c_master_bus_handle_t bus = i2c_bus_get_handle(cfg->bus_id);
    if (!bus) {
        ESP_LOGE(tag, "bus %d not initialized (call i2c_bus_init first)",
                 (int)cfg->bus_id);
        return ESP_ERR_INVALID_STATE;
    }

    sht30_handle_t h = calloc(1, sizeof(struct sht30_dev_s));
    if (!h) {
        return ESP_ERR_NO_MEM;
    }
    strncpy(h->tag, tag, sizeof(h->tag) - 1);

    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address  = cfg->addr,
        .scl_speed_hz    = SHT30_DEV_CLK_HZ,
    };
    esp_err_t err = i2c_master_bus_add_device(bus, &dev_cfg, &h->dev);
    if (err != ESP_OK) {
        ESP_LOGE(h->tag, "add device failed: %s", esp_err_to_name(err));
        free(h);
        return err;
    }

    // 软复位失败不视为致命：等板期没插传感器也允许 init 通过，方便编译验证链路
    esp_err_t rst = sht30_soft_reset(h);
    if (rst != ESP_OK) {
        ESP_LOGW(h->tag, "soft_reset failed: %s (sensor may be absent)",
                 esp_err_to_name(rst));
    }

    *out = h;
    ESP_LOGI(h->tag, "ready: I2C%d addr=0x%02X clk=%dHz",
             (int)cfg->bus_id, cfg->addr, SHT30_DEV_CLK_HZ);
    return ESP_OK;
}

esp_err_t sht30_destroy(sht30_handle_t h)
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

esp_err_t sht30_soft_reset(sht30_handle_t h)
{
    if (!h) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = sht30_send_cmd(h, SHT30_CMD_SOFT_RESET);
    if (err == ESP_OK) {
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    return err;
}

esp_err_t sht30_read_status(sht30_handle_t h, uint16_t *status)
{
    if (!h || !status) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = sht30_send_cmd(h, SHT30_CMD_READ_STATUS);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t buf[3];
    err = i2c_master_receive(h->dev, buf, sizeof(buf), SHT30_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }

    if (sht30_crc8(buf, 2) != buf[2]) {
        ESP_LOGW(h->tag, "status CRC mismatch");
        return ESP_ERR_INVALID_CRC;
    }
    *status = ((uint16_t)buf[0] << 8) | buf[1];
    return ESP_OK;
}

esp_err_t sht30_measure_single_shot(sht30_handle_t h, float *temp_c, float *rh)
{
    if (!h || !temp_c || !rh) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = sht30_send_cmd(h, SHT30_CMD_SINGLE_HIGH_CS);
    if (err != ESP_OK) {
        ESP_LOGW(h->tag, "send measure cmd failed: %s", esp_err_to_name(err));
        return err;
    }

    vTaskDelay(pdMS_TO_TICKS(SHT30_MEAS_DURATION_MS));

    uint8_t buf[6];
    err = i2c_master_receive(h->dev, buf, sizeof(buf), SHT30_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        ESP_LOGW(h->tag, "read data failed: %s", esp_err_to_name(err));
        return err;
    }

    if (sht30_crc8(&buf[0], 2) != buf[2]) {
        ESP_LOGW(h->tag, "T CRC mismatch (got 0x%02X, expect 0x%02X)",
                 buf[2], sht30_crc8(&buf[0], 2));
        return ESP_ERR_INVALID_CRC;
    }
    if (sht30_crc8(&buf[3], 2) != buf[5]) {
        ESP_LOGW(h->tag, "RH CRC mismatch (got 0x%02X, expect 0x%02X)",
                 buf[5], sht30_crc8(&buf[3], 2));
        return ESP_ERR_INVALID_CRC;
    }

    uint16_t raw_t  = ((uint16_t)buf[0] << 8) | buf[1];
    uint16_t raw_rh = ((uint16_t)buf[3] << 8) | buf[4];

    // datasheet §4.13 转换公式
    *temp_c = -45.0f + 175.0f * ((float)raw_t  / 65535.0f);
    *rh     =  100.0f * ((float)raw_rh / 65535.0f);

    return ESP_OK;
}
