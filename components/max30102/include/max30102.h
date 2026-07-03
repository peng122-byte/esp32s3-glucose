#pragma once

#include "i2c_bus.h"
#include "esp_err.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Maxim MAX30102 心率 + 血氧传感器驱动（普通 I2C，含 FIFO + GPIO INT 中断）
 *
 * I2C 7-bit 地址固定 0x57（pg.5 fSCL 最大 400kHz）。
 * 本项目挂 I2C1（GPIO10 SDA, GPIO11 SCL），INT 接 GPIO12。
 *
 * ⚠️ 安全红线：MAX30102 IC 的 VDD 工作 1.7~2.0V，绝对最大 2.2V。
 *           +3.3V 直接进 IC 会烧毁。
 *           本项目通过紫板 7pin 模块板上的 LDO 把 +3V3 降到 1.8V 给 IC。
 *           接线前用万用表确认 VIN 焊盘 -> IC pin11(VDD) 之间有降压。
 *
 * 关键差异 vs SHT30 / GY906：
 *   - 普通 I2C（不是 SMBus，没有 PEC）
 *   - 多寄存器配置（init 写 ~10 个寄存器）
 *   - FIFO burst read：一次事务读 N × 6 字节（FIFO_DATA 地址不自增）
 *   - GPIO INT 中断驱动数据收集（Open-Drain Active-Low，模块板自带上拉）
 *
 * 详细原理见：D:\Desktop\project\经验文档\MAX30102_寄存器笔记.md
 *           D:\Desktop\project\经验文档\MAX30102_算法选型决策.md
 */

#define MAX30102_ADDR_DEFAULT       0x57

#define MAX30102_PART_ID_EXPECTED   0x15   // datasheet pg.10/11，读 0xFF 应得此值

// ============================================================
// 寄存器地址（datasheet pg.10）
// ============================================================
// Status / Interrupt
#define MAX30102_REG_INT_STATUS_1   0x00
#define MAX30102_REG_INT_STATUS_2   0x01
#define MAX30102_REG_INT_ENABLE_1   0x02
#define MAX30102_REG_INT_ENABLE_2   0x03
// FIFO
#define MAX30102_REG_FIFO_WR_PTR    0x04
#define MAX30102_REG_OVF_COUNTER    0x05
#define MAX30102_REG_FIFO_RD_PTR    0x06
#define MAX30102_REG_FIFO_DATA      0x07
// Configuration
#define MAX30102_REG_FIFO_CONFIG    0x08
#define MAX30102_REG_MODE_CONFIG    0x09
#define MAX30102_REG_SPO2_CONFIG    0x0A
#define MAX30102_REG_LED1_PA        0x0C   // Red LED 电流
#define MAX30102_REG_LED2_PA        0x0D   // IR LED 电流
#define MAX30102_REG_MULTI_LED_1    0x11
#define MAX30102_REG_MULTI_LED_2    0x12
// Die Temperature
#define MAX30102_REG_DIE_TEMP_INT   0x1F
#define MAX30102_REG_DIE_TEMP_FRAC  0x20
#define MAX30102_REG_DIE_TEMP_CFG   0x21
// Part ID
#define MAX30102_REG_REV_ID         0xFE
#define MAX30102_REG_PART_ID        0xFF

// ============================================================
// INT_STATUS_1 / INT_ENABLE_1 位（datasheet pg.12~13）
// 注意：MAX30102 没有 PROX_INT 位（仅 MAX30105 有）
// ============================================================
#define MAX30102_INT_A_FULL         (1u << 7)
#define MAX30102_INT_PPG_RDY        (1u << 6)
#define MAX30102_INT_ALC_OVF        (1u << 5)
#define MAX30102_INT_PWR_RDY        (1u << 0)   // 仅 STATUS 1 bit0，ENABLE 不可控

// INT_STATUS_2 / INT_ENABLE_2 位
#define MAX30102_INT_DIE_TEMP_RDY   (1u << 1)

// ============================================================
// MODE_CONFIG (0x09) 位（datasheet pg.18）
// ============================================================
#define MAX30102_MODE_SHDN          (1u << 7)
#define MAX30102_MODE_RESET         (1u << 6)
// Table 4: MODE[2:0]
#define MAX30102_MODE_HR_ONLY       0x02   // Red only
#define MAX30102_MODE_SPO2          0x03   // Red + IR（本项目用）
#define MAX30102_MODE_MULTI         0x07   // Multi-LED

// ============================================================
// SPO2_CONFIG (0x0A) 位组合（datasheet pg.18~19）
// ============================================================
// SPO2_ADC_RGE[6:5]: Full Scale
#define MAX30102_ADC_RGE_2048NA     (0x00 << 5)   // LSB = 7.81 pA
#define MAX30102_ADC_RGE_4096NA     (0x01 << 5)   // LSB = 15.63 pA
#define MAX30102_ADC_RGE_8192NA     (0x02 << 5)   // LSB = 31.25 pA
#define MAX30102_ADC_RGE_16384NA    (0x03 << 5)   // LSB = 62.5 pA

// SPO2_SR[4:2]: Sample Rate (Table 6, pg.19)
#define MAX30102_SR_50HZ            (0x00 << 2)
#define MAX30102_SR_100HZ           (0x01 << 2)
#define MAX30102_SR_200HZ           (0x02 << 2)
#define MAX30102_SR_400HZ           (0x03 << 2)
#define MAX30102_SR_800HZ           (0x04 << 2)
#define MAX30102_SR_1000HZ          (0x05 << 2)
#define MAX30102_SR_1600HZ          (0x06 << 2)
#define MAX30102_SR_3200HZ          (0x07 << 2)

// LED_PW[1:0]: 脉宽 → ADC 分辨率（Table 7, pg.19）
#define MAX30102_PW_69US_15BIT      0x00
#define MAX30102_PW_118US_16BIT     0x01
#define MAX30102_PW_215US_17BIT     0x02
#define MAX30102_PW_411US_18BIT     0x03

// ============================================================
// FIFO_CONFIG (0x08) 位组合（datasheet pg.17）
// ============================================================
// SMP_AVE[7:5]: Sample averaging
#define MAX30102_SMP_AVE_1          (0x00 << 5)
#define MAX30102_SMP_AVE_2          (0x01 << 5)
#define MAX30102_SMP_AVE_4          (0x02 << 5)   // 本项目用
#define MAX30102_SMP_AVE_8          (0x03 << 5)
#define MAX30102_SMP_AVE_16         (0x04 << 5)
#define MAX30102_SMP_AVE_32         (0x05 << 5)

#define MAX30102_FIFO_ROLLOVER_EN   (1u << 4)
// FIFO_A_FULL[3:0]: 触发 A_FULL 中断时 FIFO 剩余空位数（0=满 32 个时触发，0x0F=17 sample 时触发）

// ============================================================
// 公共类型
// ============================================================
typedef struct max30102_dev_s* max30102_handle_t;

typedef struct {
    i2c_bus_id_t bus_id;            // I2C_BUS_1（本项目固定）
    uint8_t      addr;              // 0x57
    gpio_num_t   int_gpio;          // GPIO12，传 GPIO_NUM_NC 表示纯轮询不接 INT
    const char  *log_tag;           // 日志前缀

    // 传感器配置参数（默认 SpO2 + 100Hz/4avg + 411μs + 7.2mA）
    uint8_t      mode;              // MAX30102_MODE_SPO2 等
    uint8_t      adc_range;         // MAX30102_ADC_RGE_*
    uint8_t      sample_rate;       // MAX30102_SR_*
    uint8_t      pulse_width;       // MAX30102_PW_*
    uint8_t      smp_average;       // MAX30102_SMP_AVE_*
    bool         fifo_rollover;     // true = 满了覆盖最老
    uint8_t      a_full_threshold;  // 0~0x0F，配 A_FULL 中断时用
    uint8_t      led_red_pa;        // 0x00~0xFF，每 step ≈ 0.2mA。0x24 ≈ 7.2mA
    uint8_t      led_ir_pa;
    bool         enable_ppg_rdy_int;
    bool         enable_a_full_int;
} max30102_config_t;

/**
 * 创建 + 配置 MAX30102。
 * 流程：i2c_master_bus_add_device → 软复位 → 验 PART_ID → 写 init 序列。
 * PART_ID 校验失败立即返回错误（最常见：模块未供电 / I2C 接错总线 / 模块板 LDO 故障）。
 */
esp_err_t max30102_create(const max30102_config_t *cfg, max30102_handle_t *out_handle);

/**
 * 释放设备实例（停采样 + 释放 I2C device handle）。
 */
esp_err_t max30102_destroy(max30102_handle_t handle);

/**
 * 提供"默认 SpO2 配置"模板，用户拿到后只需填 bus_id/addr/int_gpio/log_tag。
 *   mode=SPO2, ADC=8192nA, SR=100Hz, PW=411μs(18bit), SMP_AVE=4,
 *   rollover=true, a_full=0x0F (17 samples remaining),
 *   LED 红/IR 都 0x24 (≈7.2mA), PPG_RDY INT 使能, A_FULL INT 不使能
 */
void max30102_default_config(max30102_config_t *cfg);

/**
 * 底层寄存器读写（公开供测试 / 调试）。
 */
esp_err_t max30102_read_reg(max30102_handle_t h, uint8_t reg, uint8_t *value);
esp_err_t max30102_write_reg(max30102_handle_t h, uint8_t reg, uint8_t value);
esp_err_t max30102_read_burst(max30102_handle_t h, uint8_t reg, uint8_t *buf, size_t len);

/**
 * 软复位（写 MODE_CONFIG.RESET=1 并 poll 直到自清，超时 100ms）。
 */
esp_err_t max30102_soft_reset(max30102_handle_t handle);

/**
 * 读 PART_ID（0xFF），期望 0x15。用来验证芯片在线。
 */
esp_err_t max30102_read_part_id(max30102_handle_t handle, uint8_t *part_id);

/**
 * 清 FIFO 指针（WR_PTR / OVF_COUNTER / RD_PTR 全写 0）。
 * 推荐在 init 完成后调用一次，丢掉上电过渡数据。
 */
esp_err_t max30102_clear_fifo(max30102_handle_t handle);

// ============================================================
// FIFO 采样 + 中断 API
// ============================================================

/**
 * 单个 PPG 采样。SpO2 模式下 Red + IR 各 18-bit（datasheet pg.14~15）。
 * raw 已经 mask 到 18-bit 范围（0~0x3FFFF），可直接作为 ADC count。
 */
typedef struct {
    uint32_t red_raw;
    uint32_t ir_raw;
} max30102_sample_t;

/**
 * 安装 ISR：把 cfg.int_gpio（GPIO12）配成下降沿中断，
 * 中断里 xSemaphoreGiveFromISR 给传入的二值信号量。
 *
 * 调用方负责：
 *   1) xSemaphoreCreateBinary() 创建信号量
 *   2) 在任务里 xSemaphoreTake(sem, portMAX_DELAY) 阻塞等中断
 *   3) 收到信号量后调 max30102_read_fifo_samples()
 *
 * ISR 服务全局注册一次即可（gpio_install_isr_service 内部带计数）。
 * cfg.int_gpio = GPIO_NUM_NC 时此函数直接返回 ESP_ERR_INVALID_STATE。
 */
esp_err_t max30102_install_isr(max30102_handle_t handle, SemaphoreHandle_t sem);

/**
 * 卸载 ISR（gpio_isr_handler_remove）。destroy 时会自动调用。
 */
esp_err_t max30102_uninstall_isr(max30102_handle_t handle);

/**
 * 从 FIFO 读出当前累积的所有 sample（每 sample = 6 字节 = Red 3B + IR 3B 大端）。
 *
 * 实现：
 *   1) 读 INT_STATUS_1 清中断标志（datasheet pg.12 "clear on read"）
 *   2) 读 WR_PTR / RD_PTR，按 mod 32 算 available = (WR - RD + 32) % 32
 *   3) burst read FIFO_DATA len = available * 6
 *   4) 大端解析 + 18-bit mask 填进 samples[]
 *   5) 不需要显式写 RD_PTR —— FIFO_DATA 被读走后芯片内部 RD_PTR 自动追上 WR_PTR
 *
 * 参数：
 *   samples    输出 buffer（建议至少 32 个，FIFO 最大 32 sample）
 *   max_count  buffer 容量
 *   out_count  实际读到几个 sample（可能 0）
 */
esp_err_t max30102_read_fifo_samples(max30102_handle_t handle,
                                     max30102_sample_t *samples,
                                     size_t             max_count,
                                     size_t            *out_count);

#ifdef __cplusplus
}
#endif
