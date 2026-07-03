#pragma once

#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * I2C bus identifiers
 *
 * I2C0 (port 0): SDA=GPIO8,  SCL=GPIO9
 *                Devices: SHT30 #1 (0x44, 指温/手腕温湿度), GY906 (0x5A, 红外测温)
 *
 * I2C1 (port 1): SDA=GPIO10, SCL=GPIO11
 *                Devices: SHT30 #2 (0x44 或 0x45, 环境温湿度),
 *                         MAX30102 (0x57, 心率血氧 - 第3周接入)
 *
 * 注: SHT30 默认地址 0x44, ADDR pin 接 VDD 时为 0x45。
 *     若两片 SHT30 模块板均不暴露 ADDR pin, 必须用双总线方案。
 */
typedef enum {
    I2C_BUS_0 = 0,
    I2C_BUS_1 = 1,
    I2C_BUS_MAX
} i2c_bus_id_t;

/**
 * 初始化所有 I2C 总线（I2C0 + I2C1）
 * 内部为每条总线创建一个 i2c_master_bus_handle_t
 */
esp_err_t i2c_bus_init(void);

/**
 * 获取指定总线的 handle，用于后续 i2c_master_bus_add_device()
 * @return bus handle, NULL if not initialized or invalid bus_id
 */
i2c_master_bus_handle_t i2c_bus_get_handle(i2c_bus_id_t bus_id);

/**
 * 扫描指定总线（0x03 ~ 0x77 范围），打印所有响应的 7-bit 地址
 * 阻塞调用，约 100~300ms 完成
 */
void i2c_bus_scan(i2c_bus_id_t bus_id);

/**
 * 扫描所有总线（顺次调用 i2c_bus_scan(0) + i2c_bus_scan(1)）
 */
void i2c_bus_scan_all(void);

#ifdef __cplusplus
}
#endif
