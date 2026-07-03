#pragma once

#include "i2c_bus.h"
#include "esp_err.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Sensirion SHT30 温湿度传感器驱动
 *
 * 默认 I2C 地址 0x44；ADDR pin 接 VDD 时为 0x45。
 * 本项目两片 SHT30 模块板地址都是 0x44，靠挂在不同 I2C 总线区分：
 *   - SHT30 #1 (J6, I2C0, GPIO8/9)  : 指温/手腕温湿度
 *   - SHT30 #2 (J7, I2C1, GPIO10/11): 环境温湿度
 *
 * 命令字详见 datasheet v6 §4。
 */

#define SHT30_ADDR_DEFAULT  0x44
#define SHT30_ADDR_ALT      0x45

typedef struct sht30_dev_s* sht30_handle_t;

typedef struct {
    i2c_bus_id_t bus_id;     // 挂载的 I2C 总线（I2C_BUS_0 / I2C_BUS_1）
    uint8_t      addr;       // 7-bit 地址，0x44 或 0x45
    const char  *log_tag;    // 日志前缀，NULL 时使用 "sht30"
} sht30_config_t;

/**
 * 创建 SHT30 设备实例。
 * 内部调用 i2c_master_bus_add_device + 软复位（失败仅警告，不阻塞 init）。
 */
esp_err_t sht30_create(const sht30_config_t *cfg, sht30_handle_t *out_handle);

/**
 * 释放设备实例（i2c_master_bus_rm_device + free）。
 */
esp_err_t sht30_destroy(sht30_handle_t handle);

/**
 * 软复位（0x30A2），数据手册要求复位后等 ≥1ms。
 */
esp_err_t sht30_soft_reset(sht30_handle_t handle);

/**
 * 读状态寄存器（0xF32D），返回 16-bit raw status。
 */
esp_err_t sht30_read_status(sht30_handle_t handle, uint16_t *status);

/**
 * 单次高精度测量（0x2C06，clock stretching 启用）。
 * 阻塞 ~16ms。CRC 校验失败返回 ESP_ERR_INVALID_CRC。
 *
 * @param temp_c 单位 °C，量程 -40 ~ +125
 * @param rh     单位 %，量程 0 ~ 100
 */
esp_err_t sht30_measure_single_shot(sht30_handle_t handle,
                                    float *temp_c, float *rh);

#ifdef __cplusplus
}
#endif
