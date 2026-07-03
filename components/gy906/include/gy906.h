#pragma once

#include "i2c_bus.h"
#include "esp_err.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Melexis MLX90614 / GY906 红外测温传感器驱动（SMBus 协议）
 *
 * 出厂固定 I2C 地址 0x5A（datasheet §8.4.1，存于 EEPROM 0x2E 低 7 位）。
 * 本项目挂在 I2C0（GPIO8/9），J9 silkscreen 顺序 = +3V3/GND/SCL/SDA
 *   （注意 SCL/SDA 与 J6/J7 SHT30 相反，模块板直插不交叉）。
 *
 * 关键差异 vs SHT30：
 *   - SMBus Read Word 复合事务（写 cmd → repeated start → 读 3B = DataL+DataH+PEC）
 *   - PEC = CRC8 多项式 0x07, init 0x00（与 SHT30 的 0x31/0xFF 不同）
 *   - 数据**小端**（DataL 在前），SHT30 是大端
 *
 * 详细原理见：D:\Desktop\project\经验文档\代码导读_GY906_SMBus与PEC.md
 */

#define GY906_ADDR_DEFAULT       0x5A

// RAM 寄存器（datasheet §8.3.3）
#define GY906_RAM_TA             0x06   // 环境温（芯片本体温）
#define GY906_RAM_TOBJ1          0x07   // 红外测得的物体温（核心信号）
#define GY906_RAM_TOBJ2          0x08   // 第二视场（单视场版本无效）

// EEPROM 寄存器（暂不操作，仅做信息记录）
#define GY906_EEPROM_EMISSIVITY  0x24   // 发射率，出厂 0xFFFF (=ε=1.0)
#define GY906_EEPROM_ADDR        0x2E   // SMBus 地址

typedef struct gy906_dev_s* gy906_handle_t;

typedef struct {
    i2c_bus_id_t bus_id;     // 挂载的 I2C 总线（I2C_BUS_0 / I2C_BUS_1）
    uint8_t      addr;       // 7-bit 地址，通常 0x5A
    const char  *log_tag;    // 日志前缀，NULL 时使用 "gy906"
} gy906_config_t;

/**
 * 创建 GY906 设备实例。
 * 内部 i2c_master_bus_add_device，不发任何探测命令（避免空载 INVALID_STATE）。
 */
esp_err_t gy906_create(const gy906_config_t *cfg, gy906_handle_t *out_handle);

/**
 * 释放设备实例。
 */
esp_err_t gy906_destroy(gy906_handle_t handle);

/**
 * 读 RAM 寄存器并换算成 °C。
 * 内部做 PEC 校验：CRC8(poly=0x07, init=0x00)，失败自动重读 1 次。
 *
 * @param ram_reg  GY906_RAM_TA / GY906_RAM_TOBJ1 / GY906_RAM_TOBJ2
 * @param temp_c   摄氏度，量程 -70 ~ +382
 * @return ESP_OK / ESP_ERR_INVALID_CRC（两次都校验失败）
 *         / ESP_ERR_INVALID_RESPONSE（传感器报错位 raw&0x8000）
 */
esp_err_t gy906_read_temp(gy906_handle_t handle, uint8_t ram_reg, float *temp_c);

/**
 * 同时读 Ta（环境温）+ To1（物体温）。两次独立 SMBus 事务。
 * 任一失败立即返回，剩下那个不再读。
 */
esp_err_t gy906_read_both(gy906_handle_t handle, float *ta_c, float *to_c);

#ifdef __cplusplus
}
#endif
