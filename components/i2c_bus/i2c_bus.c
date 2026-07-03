#include "i2c_bus.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "i2c_bus";

#define I2C0_SDA_GPIO     8
#define I2C0_SCL_GPIO     9
#define I2C1_SDA_GPIO    10
#define I2C1_SCL_GPIO    11

#define I2C_CLK_HZ       100000   // 100kHz 标准模式，兼容大多数传感器；后续可单设备提速

static i2c_master_bus_handle_t s_bus_handles[I2C_BUS_MAX] = { NULL, NULL };

esp_err_t i2c_bus_init(void)
{
    if (s_bus_handles[I2C_BUS_0] != NULL) {
        ESP_LOGW(TAG, "i2c_bus_init() already called, skipping");
        return ESP_OK;
    }

    i2c_master_bus_config_t bus0_cfg = {
        .clk_source                   = I2C_CLK_SRC_DEFAULT,
        .i2c_port                     = I2C_NUM_0,
        .scl_io_num                   = I2C0_SCL_GPIO,
        .sda_io_num                   = I2C0_SDA_GPIO,
        .glitch_ignore_cnt            = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&bus0_cfg, &s_bus_handles[I2C_BUS_0]);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C0 init failed: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "I2C0 ready: SDA=GPIO%d, SCL=GPIO%d, clk=%dHz",
             I2C0_SDA_GPIO, I2C0_SCL_GPIO, I2C_CLK_HZ);

    i2c_master_bus_config_t bus1_cfg = {
        .clk_source                   = I2C_CLK_SRC_DEFAULT,
        .i2c_port                     = I2C_NUM_1,
        .scl_io_num                   = I2C1_SCL_GPIO,
        .sda_io_num                   = I2C1_SDA_GPIO,
        .glitch_ignore_cnt            = 7,
        .flags.enable_internal_pullup = true,
    };
    err = i2c_new_master_bus(&bus1_cfg, &s_bus_handles[I2C_BUS_1]);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C1 init failed: %s", esp_err_to_name(err));
        return err;
    }
    ESP_LOGI(TAG, "I2C1 ready: SDA=GPIO%d, SCL=GPIO%d, clk=%dHz",
             I2C1_SDA_GPIO, I2C1_SCL_GPIO, I2C_CLK_HZ);

    return ESP_OK;
}

i2c_master_bus_handle_t i2c_bus_get_handle(i2c_bus_id_t bus_id)
{
    if (bus_id >= I2C_BUS_MAX) {
        return NULL;
    }
    return s_bus_handles[bus_id];
}

void i2c_bus_scan(i2c_bus_id_t bus_id)
{
    i2c_master_bus_handle_t bus = i2c_bus_get_handle(bus_id);
    if (bus == NULL) {
        ESP_LOGE(TAG, "scan: bus %d not initialized", bus_id);
        return;
    }

    ESP_LOGI(TAG, "Scanning I2C%d ...", bus_id);
    printf("     ");
    for (int col = 0; col < 16; col++) {
        printf("%3x", col);
    }
    printf("\n");

    int found = 0;
    for (int row = 0; row < 8; row++) {
        printf("%02x: ", row * 16);
        for (int col = 0; col < 16; col++) {
            uint8_t addr = row * 16 + col;
            if (addr < 0x03 || addr > 0x77) {
                printf(" --");
                continue;
            }
            esp_err_t err = i2c_master_probe(bus, addr, 50 /* timeout_ms */);
            if (err == ESP_OK) {
                printf(" %02x", addr);
                found++;
            } else if (err == ESP_ERR_NOT_FOUND || err == ESP_ERR_TIMEOUT) {
                printf(" --");
            } else {
                printf(" ??");   // 其他错误
            }
        }
        printf("\n");
    }
    ESP_LOGI(TAG, "I2C%d scan done: %d device(s) found", bus_id, found);
}

void i2c_bus_scan_all(void)
{
    for (i2c_bus_id_t b = I2C_BUS_0; b < I2C_BUS_MAX; b++) {
        i2c_bus_scan(b);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
