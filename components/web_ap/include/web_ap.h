/**
 * web_ap —— WiFi 热点 + 网页上位机（7/03，答辩加分项）
 *
 * 设计哲学：
 *   - 纯增量旁挂功能：不改现有 Nextion/I2C/NVS 逻辑，只读现有全局传感器读数
 *   - 手机连 ESP32 开的 WiFi 热点，浏览器打开网页看实时数据 + 历史检测记录
 *   - 不用 BLE（保持关闭）、不用 SPIFFS（HTML 直接内嵌在 .c 里）、不做鉴权
 *   - 历史记录只在内存环形缓冲区，断电即丢，跟"检测数据不留痕"的既定设计一致
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * 启动 WiFi SoftAP + HTTP 服务器。
 *
 * 必须在 nvs_flash_init() 成功之后调用（WiFi 驱动需要 NVS 存校准数据）。
 * SSID/密码固定：GlucoseMonitor / 12345678，手机连上后浏览器访问 192.168.4.1
 */
void web_ap_start(void);

/**
 * 每秒调用一次（main.c 的 nextion_refresh_task 1Hz 循环里，跟刷屏用的是同一份读数），
 * 更新 /api/latest 用的"实时快照"。main.c 的传感器全局变量是 static，
 * web_ap 这边没法直接 extern 读，所以用这个函数把值推过来。
 *
 * @param collecting  是否正在 30s 检测窗口内
 * @param col_sec     窗口内已过秒数（0~30）
 */
void web_ap_update_live(float hr, float spo2, float to, float ta, float rh1, float rh2,
                        bool collecting, int col_sec);

/**
 * 每完成一轮 30s 检测后调用一次，把这条记录塞进内存环形缓冲区（容量 20，满了覆盖最旧的）。
 * 供网页 /api/history 展示。
 *
 * @param hr/spo2/to/ta/rh1/rh2   6 维传感器快照（同一次检测用的那份）
 * @param g_fast_mmol ... g_rand_mmol   4 场景预测值，mmol/L
 */
void web_ap_push_record(float hr, float spo2, float to, float ta, float rh1, float rh2,
                         float g_fast_mmol, float g_pp1h_mmol, float g_pp2h_mmol, float g_rand_mmol);

#ifdef __cplusplus
}
#endif
