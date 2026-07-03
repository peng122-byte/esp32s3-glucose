#pragma once

#include "driver/uart.h"
#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * TJC4832T135_011R 串口屏驱动（与 Nextion 协议兼容）
 *
 * 屏物理：
 *   - 3.5" 480×320，电阻触摸，5V 供电（4.65~6.5V）
 *   - 运行内存仅 3584 B / 串口缓存 1 KB / 主控 64 MHz
 *   - 开发软件 USART HMI（.tft 文件，非 Nextion Editor）
 *
 * 协议核心规则：
 *   1. 所有指令必须追加 3 字节结束符 0xFF 0xFF 0xFF（缺一个屏不认）
 *   2. 默认串口 9600 bps，可在屏端 baud=115200 指令永久升级
 *   3. ESP32 → 屏：ASCII 指令文本 + 结束符
 *   4. 屏 → ESP32：7 字节事件帧 0x65 [page] [comp] [event] 0xFF 0xFF 0xFF
 *      触摸控件需在 USART HMI 勾选「发送按键值」才会发
 *
 * 本项目接口：
 *   - UART1，TX=GPIO17 → J10 pin 3（屏 RX）
 *           RX=GPIO18 ← J10 pin 2（屏 TX）
 *   - J10 pin 1 = +5V，pin 4 = GND
 *
 * UI 控件 name / compID 见：D:\Desktop\project\经验文档\UI草图_v1.md
 * 协议踩坑详解见：D:\Desktop\project\经验文档\代码导读_Nextion串口协议.md（待写）
 */

typedef struct nextion_dev_s* nextion_handle_t;

/**
 * 触摸事件回调。
 * @param page    页面 ID（0~3 本项目）
 * @param comp    控件 ID（由 USART HMI 自动分配，以最终 .tft 为准）
 * @param event   0x01 = 按下，0x00 = 抬起
 * @param user    create 时传入的 user_arg
 *
 * 警告：回调在 nextion 内部 RX task 上下文运行，禁止阻塞调用 / 长操作。
 *      把事件丢进队列由其他 task 处理。
 */
typedef void (*nextion_touch_cb_t)(uint8_t page, uint8_t comp, uint8_t event, void *user);

typedef struct {
    uart_port_t uart_num;       // 默认 UART_NUM_1
    int         tx_gpio;        // 默认 GPIO17
    int         rx_gpio;        // 默认 GPIO18
    int         baud;           // 默认 9600；屏端永久升级后改 115200
    size_t      rx_task_stack;  // 默认 4096
    int         rx_task_prio;   // 默认 5
    const char *log_tag;        // 日志前缀，NULL → "nextion"
} nextion_config_t;

/**
 * 填充默认配置：UART1 / GPIO17/18 / 9600 / 4096 / prio=5
 */
void nextion_default_config(nextion_config_t *cfg);

/**
 * 创建实例：装 UART 驱动 + 启动 RX task。
 * 返回 ESP_OK 后即可调用 set_text / set_val 等。
 */
esp_err_t nextion_create(const nextion_config_t *cfg, nextion_handle_t *out_handle);

/**
 * 释放：停 RX task + 卸 UART 驱动。
 */
esp_err_t nextion_destroy(nextion_handle_t handle);

/**
 * 注册触摸事件回调。可在任何时刻调用（含 create 之后）。
 * cb=NULL 取消注册。
 */
esp_err_t nextion_set_touch_cb(nextion_handle_t handle,
                               nextion_touch_cb_t cb, void *user);

/* ===================== ESP32 → 屏 指令封装 ===================== */

/**
 * 更新文字属性：发送 `comp.txt="val"\xFF\xFF\xFF`
 * @param comp 控件 name，例如 "tHr"
 * @param val  字符串值，**禁止包含双引号**（屏解析会断）；NULL → 空串
 */
esp_err_t nextion_set_text(nextion_handle_t handle,
                           const char *comp, const char *val);

/**
 * 更新数字属性：发送 `comp.val=val\xFF\xFF\xFF`
 * 适用 Number / Progress / 等带 .val 控件。范围 -32768 ~ 32767。
 */
esp_err_t nextion_set_val(nextion_handle_t handle,
                          const char *comp, int val);

/**
 * 跳页：发送 `page <page_id>\xFF\xFF\xFF`
 */
esp_err_t nextion_set_page(nextion_handle_t handle, uint8_t page_id);

/**
 * 波形追加一个采样点：发送 `add <wave_id>,<ch>,<y>\xFF\xFF\xFF`
 * @param wave_id 波形控件 ID（USART HMI 编辑器里查，**不是** name）
 * @param ch      通道号，0~3
 * @param y       0~255
 */
esp_err_t nextion_wave_add(nextion_handle_t handle,
                           uint8_t wave_id, uint8_t ch, uint8_t y);

/**
 * 通用：发送一条裸指令（不要自带 0xFF*3，驱动会追加）。
 * 长度 ≤ 255 字节。
 */
esp_err_t nextion_send_cmd(nextion_handle_t handle, const char *cmd);

#ifdef __cplusplus
}
#endif
