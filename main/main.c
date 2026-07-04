#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "nvs.h"

#include "i2c_bus.h"
#include "sht30.h"
#include "gy906.h"
#include "max30102.h"
#include "spo2_algorithm.h"
#include "nextion.h"
#include "glucose_predict.h"

static const char *TAG = "GLUCOSE";

static sht30_handle_t   s_sht30_finger   = NULL;   // J6, I2C0, 指温/手腕
static sht30_handle_t   s_sht30_env      = NULL;   // J7, I2C1, 环境
static gy906_handle_t   s_gy906          = NULL;   // J9, I2C0, 红外指温
static max30102_handle_t s_max30102      = NULL;   // J8, I2C1, 心率/血氧（INT GPIO12）
static SemaphoreHandle_t s_max30102_sem  = NULL;   // ISR → task 唤醒
static nextion_handle_t  s_nextion       = NULL;   // J10, UART1, TJC4832T135 屏

// 最近一次有效传感器读数（demo task → 屏）
static volatile float    g_hr_last     = 0;
static volatile float    g_spo2_last   = 0;
static volatile float    g_to_last     = 0;
static volatile float    g_ta_last     = 0;
static volatile float    g_t_finger    = 0;       // SHT30#1 指温
static volatile float    g_t_env       = 0;       // SHT30#2 环温
static volatile float    g_rh_finger   = 0;
static volatile float    g_rh_env      = 0;

// Maxim 算法工作 buffer：100 sample = 4 秒窗口 @ 25Hz
// 滑动窗口模式：满 100 后每秒 memmove 左移腾位，新数据追到末尾
static uint32_t s_red_buf[BUFFER_SIZE];
static uint32_t s_ir_buf[BUFFER_SIZE];
static size_t   s_buf_filled = 0;                 // 已填充 sample 数 (0~100)

static void print_chip_info(void)
{
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);

    ESP_LOGI(TAG, "==============================================");
    ESP_LOGI(TAG, "  ESP32-S3 Non-Invasive Glucose Monitor");
    ESP_LOGI(TAG, "  Week 3 Preview: MAX30102 INT+FIFO + Maxim SpO2");
    ESP_LOGI(TAG, "==============================================");

    ESP_LOGI(TAG, "Chip: %s, cores=%d, rev=v%d.%d",
             CONFIG_IDF_TARGET, chip_info.cores,
             chip_info.revision / 100, chip_info.revision % 100);

    ESP_LOGI(TAG, "Features: %s%s%s%s",
             (chip_info.features & CHIP_FEATURE_WIFI_BGN) ? "WiFi " : "",
             (chip_info.features & CHIP_FEATURE_BT)       ? "BT "   : "",
             (chip_info.features & CHIP_FEATURE_BLE)      ? "BLE "  : "",
             (chip_info.features & CHIP_FEATURE_IEEE802154) ? "802.15.4 " : "");

    uint32_t flash_size = 0;
    if (esp_flash_get_size(NULL, &flash_size) == ESP_OK) {
        ESP_LOGI(TAG, "Flash: %" PRIu32 " MB %s",
                 flash_size / (1024 * 1024),
                 (chip_info.features & CHIP_FEATURE_EMB_FLASH) ? "(embedded)" : "(external)");
    }

#if CONFIG_SPIRAM
    size_t psram_size = esp_psram_get_size();
    ESP_LOGI(TAG, "PSRAM: %u MB", (unsigned)(psram_size / (1024 * 1024)));
#else
    ESP_LOGI(TAG, "PSRAM: not enabled in sdkconfig");
#endif

    ESP_LOGI(TAG, "Free heap: %" PRIu32 " bytes", esp_get_free_heap_size());
    ESP_LOGI(TAG, "IDF version: %s", esp_get_idf_version());
    ESP_LOGI(TAG, "==============================================");
}

static void heartbeat_task(void *arg)
{
    uint32_t tick = 0;
    while (1) {
        ESP_LOGI(TAG, "[HB] tick=%" PRIu32 ", free_heap=%" PRIu32 " B",
                 tick++, esp_get_free_heap_size());
        vTaskDelay(pdMS_TO_TICKS(10000));   // 10s 一次，给传感器任务腾位
    }
}

static void sensor_task(void *arg)
{
    while (1) {
        float t1 = 0, h1 = 0, t2 = 0, h2 = 0;

        if (s_sht30_finger) {
            esp_err_t e = sht30_measure_single_shot(s_sht30_finger, &t1, &h1);
            if (e == ESP_OK) {
                ESP_LOGI(TAG, "[SHT30 #1 finger ] T=%6.2f °C  RH=%6.2f %%", t1, h1);
                g_t_finger  = t1;
                g_rh_finger = h1;
            } else {
                ESP_LOGW(TAG, "[SHT30 #1 finger ] read fail: %s", esp_err_to_name(e));
            }
        }

        if (s_sht30_env) {
            esp_err_t e = sht30_measure_single_shot(s_sht30_env, &t2, &h2);
            if (e == ESP_OK) {
                ESP_LOGI(TAG, "[SHT30 #2 ambient] T=%6.2f °C  RH=%6.2f %%", t2, h2);
                g_t_env  = t2;
                g_rh_env = h2;
            } else {
                ESP_LOGW(TAG, "[SHT30 #2 ambient] read fail: %s", esp_err_to_name(e));
            }
        }

        if (s_gy906) {
            float ta = 0, to = 0;
            esp_err_t e = gy906_read_both(s_gy906, &ta, &to);
            if (e == ESP_OK) {
                ESP_LOGI(TAG, "[GY906   IR     ] Ta=%6.2f °C  To=%6.2f °C", ta, to);
                g_ta_last = ta;
                g_to_last = to;
            } else {
                ESP_LOGW(TAG, "[GY906   IR     ] read fail: %s", esp_err_to_name(e));
            }
        }

        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

// 把新 sample 写入算法工作 buffer。
// 未满时直接追加；满 100 后启用滑动窗口（左移 1 + 末尾追加），保持"最近 100 个"
static inline void max30102_push_sample(uint32_t red, uint32_t ir)
{
    if (s_buf_filled < BUFFER_SIZE) {
        s_red_buf[s_buf_filled] = red;
        s_ir_buf[s_buf_filled]  = ir;
        s_buf_filled++;
    } else {
        memmove(s_red_buf, s_red_buf + 1, (BUFFER_SIZE - 1) * sizeof(uint32_t));
        memmove(s_ir_buf,  s_ir_buf + 1,  (BUFFER_SIZE - 1) * sizeof(uint32_t));
        s_red_buf[BUFFER_SIZE - 1] = red;
        s_ir_buf[BUFFER_SIZE - 1]  = ir;
    }
}

// MAX30102 任务：阻塞等 ISR 信号量 → 读 FIFO → 推入 100-sample 滑窗 →
// 每 1 秒：打印 Red/IR mean + 调 Maxim 算法 → HR/SpO2
static void max30102_task(void *arg)
{
    max30102_sample_t samples[32];
    uint64_t   sum_red = 0, sum_ir = 0;
    uint32_t   cnt = 0;
    TickType_t t_print = xTaskGetTickCount();

    while (1) {
        // 200ms 超时兜底，正常 25Hz 每 40ms 来一次 INT 不会超时
        if (xSemaphoreTake(s_max30102_sem, pdMS_TO_TICKS(200)) == pdTRUE && s_max30102) {
            size_t n = 0;
            esp_err_t e = max30102_read_fifo_samples(s_max30102, samples, 32, &n);
            if (e != ESP_OK) {
                ESP_LOGW(TAG, "[MAX30102] read fail: %s", esp_err_to_name(e));
            } else {
                for (size_t i = 0; i < n; i++) {
                    sum_red += samples[i].red_raw;
                    sum_ir  += samples[i].ir_raw;
                    cnt++;
                    max30102_push_sample(samples[i].red_raw, samples[i].ir_raw);
                }
            }
        }

        // 每 1s 汇总一次
        TickType_t now = xTaskGetTickCount();
        if ((now - t_print) >= pdMS_TO_TICKS(1000)) {
            if (cnt > 0 && s_buf_filled == BUFFER_SIZE) {
                // buffer 已满 100，可以调算法
                int32_t hr   = 0, spo2   = 0;
                int8_t  hr_v = 0, spo2_v = 0;
                maxim_heart_rate_and_oxygen_saturation(
                    s_ir_buf, BUFFER_SIZE, s_red_buf,
                    &spo2, &spo2_v, &hr, &hr_v);

                uint32_t mean_red = (uint32_t)(sum_red / cnt);
                uint32_t mean_ir  = (uint32_t)(sum_ir  / cnt);
                ESP_LOGI(TAG, "[MAX30102 PPG] n=%2u Red=%6u IR=%6u  HR=%s%-4d SpO2=%s%-3d",
                         (unsigned)cnt, (unsigned)mean_red, (unsigned)mean_ir,
                         hr_v   ? " " : "?", (int)hr,
                         spo2_v ? " " : "?", (int)spo2);

                // 缓存最新有效读数（hr_v/spo2_v=1 才更新，避免无效值污染屏显示）
                if (hr_v)   g_hr_last   = (float)hr;
                if (spo2_v) g_spo2_last = (float)spo2;
            } else if (cnt > 0) {
                // 还在填窗口，仅打印 mean + 进度
                uint32_t mean_red = (uint32_t)(sum_red / cnt);
                uint32_t mean_ir  = (uint32_t)(sum_ir  / cnt);
                ESP_LOGI(TAG, "[MAX30102 PPG] n=%2u Red=%6u IR=%6u  filling=%u/%u",
                         (unsigned)cnt, (unsigned)mean_red, (unsigned)mean_ir,
                         (unsigned)s_buf_filled, (unsigned)BUFFER_SIZE);
            } else if (s_max30102) {
                ESP_LOGW(TAG, "[MAX30102 PPG] no sample / no INT (check J8 wiring + GPIO12)");
            }
            sum_red = 0; sum_ir = 0; cnt = 0;
            t_print = now;
        }
    }
}

// 检测状态（page1 业务）
// 7/03 重构：训练数据已封板，page1 不再分场景采集，改成纯"检测"入口——
// 按开始后 30s 采集窗口结束，4 个场景（空腹/餐后1h/餐后2h/随机）一次性全算，不写 NVS。
static bool  s_collecting = false; // 是否处于 30s 检测窗口
static int   s_col_sec    = 0;     // 已检测秒数（0~30）

// 最近一次检测结果：4 场景预测值(mg/dL) + 原始 6 传感器快照
// 数组下标与 glucose_predict.h 的 GP_SCENE_* 常量同序：0=空腹 1=餐后1h 2=餐后2h 3=随机
// 供 page2 bRetest（同一份传感器快照重算）和 page3 波形（进页时清空重画）复用
static float s_scene_mgdl[4];
static bool  s_scene_result_valid = false;
static float s_snap_hr, s_snap_spo2, s_snap_to, s_snap_ta, s_snap_rh1, s_snap_rh2;

// page3 波形重画标志：touch cb 里只置位（cb 在 nextion 内部 RX task 上下文，禁阻塞），
// 真正的"切页等渲染再画"放到 1Hz 的 nextion_refresh_task 里做
static bool s_p3_redraw_pending = false;

// 前向声明：push_scene_trend_to_screen 定义在文件靠后，nextion_refresh_task 里要调用
static void push_scene_trend_to_screen(void);

// page0 compID（7/03 实测：去采集/去预测二选一删掉后合并成一个"检测"按钮）
#define CID_P0_B_DETECT  7
#define CID_P0_B_DEBUG   8

// page1 compID（7/03 实测：场景 Radio 已删，页面只剩检测相关 3 个按钮）
#define CID_P1_B_START     3
#define CID_P1_B_CANCEL    4
#define CID_P1_B_BACK       5

// page2 compID（7/03 实测：sTrend 剪切去 page3 + 删 tGlucose/tClarke 后，bRetest/bBack 各自再前移一位）
#define CID_P2_B_RETEST     1
#define CID_P2_B_BACK       2

// page3 compID（7/03 实测：调试控件已删，只剩返回按钮 + sTrend 波形）
#define CID_P3_B_BACK       1

// 屏触摸事件回调（在 nextion 内部 RX task 上下文运行，禁阻塞）
// 处理跳页 + 检测开始/取消/重测 + 调试页返回；30s 检测窗口的实际工作在 collect_task 里做
static void on_nextion_touch(uint8_t page, uint8_t comp, uint8_t event, void *user)
{
    (void)user;
    ESP_LOGI(TAG, "[NXT TOUCH] page=%u comp=%u event=%u", page, comp, event);

    // 仅处理弹起事件（event=0），避免按下/弹起双触发
    if (event != 0) return;

    if (page == 0) {
        switch (comp) {
        case CID_P0_B_DETECT:
            nextion_set_page(s_nextion, 1);
            break;
        case CID_P0_B_DEBUG:
            // 7/03：debug 调试数据已删，这页现在只放场景对比波形；训练数据已封板，不再导出 CSV
            nextion_set_page(s_nextion, 3);
            s_p3_redraw_pending = true;
            break;
        default: break;
        }
        return;
    }

    if (page == 1) {
        switch (comp) {
        case CID_P1_B_START:
            s_collecting = true;
            s_col_sec    = 0;
            ESP_LOGI(TAG, "[DETECT] START (30s window, 4 场景自动全算)");
            break;

        case CID_P1_B_CANCEL:
            s_collecting = false;
            s_col_sec    = 0;
            nextion_set_text(s_nextion, "tTimer", "00:00/00:30");
            nextion_set_val (s_nextion, "jProg",  0);
            ESP_LOGI(TAG, "[DETECT] CANCEL");
            break;

        case CID_P1_B_BACK:
            nextion_set_page(s_nextion, 0);
            break;

        default: break;
        }
        return;
    }

    if (page == 2) {
        switch (comp) {
        case CID_P2_B_RETEST:
            if (!s_scene_result_valid) {
                ESP_LOGW(TAG, "[RETEST] 还没有检测结果，先去 page1 按开始检测");
                break;
            }
            // 用最近一次检测的同一份传感器快照重算 4 场景（不重新测 30s，方便人工对拍）
            // 前 3 项走场景条件模型；"随机"栏走场景无关模型 glucose_predict_general（7/03 决策）
            {
                predict_result_t pout4[4];
                char tbuf[4][32];
                predict_input_t pin_base = {
                    .hr = s_snap_hr, .spo2 = s_snap_spo2,
                    .to = s_snap_to, .ta = s_snap_ta, .rh1 = s_snap_rh1, .rh2 = s_snap_rh2,
                };
                for (uint8_t sc = GP_SCENE_FASTING; sc <= GP_SCENE_PP2H; sc++) {
                    predict_input_t pin = pin_base;
                    pin.scene = sc;
                    glucose_predict(&pin, &pout4[sc]);
                    s_scene_mgdl[sc] = pout4[sc].glucose_mgdl;
                    snprintf(tbuf[sc], sizeof(tbuf[sc]), "%.2f mmol/L", pout4[sc].glucose_mmol);
                }
                glucose_predict_general(&pin_base, &pout4[GP_SCENE_RANDOM]);
                s_scene_mgdl[GP_SCENE_RANDOM] = pout4[GP_SCENE_RANDOM].glucose_mgdl;
                snprintf(tbuf[GP_SCENE_RANDOM], sizeof(tbuf[GP_SCENE_RANDOM]), "%.2f mmol/L",
                         pout4[GP_SCENE_RANDOM].glucose_mmol);
                nextion_set_text(s_nextion, "tGFast", tbuf[GP_SCENE_FASTING]);
                nextion_set_text(s_nextion, "tGPp1h", tbuf[GP_SCENE_PP1H]);
                nextion_set_text(s_nextion, "tGPp2h", tbuf[GP_SCENE_PP2H]);
                nextion_set_text(s_nextion, "tGRand", tbuf[GP_SCENE_RANDOM]);

                ESP_LOGI(TAG, "[RETEST] fasting=%.1f pp1h=%.1f pp2h=%.1f random=%.1f mg/dL (同一份传感器快照重算)",
                         pout4[0].glucose_mgdl, pout4[1].glucose_mgdl,
                         pout4[2].glucose_mgdl, pout4[3].glucose_mgdl);
            }
            break;
        case CID_P2_B_BACK:
            nextion_set_page(s_nextion, 0);
            break;
        default: break;
        }
        return;
    }

    if (page == 3) {
        switch (comp) {
        case CID_P3_B_BACK:
            nextion_set_page(s_nextion, 0);
            break;
        default: break;
        }
        return;
    }
}

// 屏显示刷新任务：每秒把缓存的最近读数推到 page0；顺便处理 page3 波形的"进页重画"请求
// 即使屏未接，UART TX 也只是空发字节，无任何副作用
static void nextion_refresh_task(void *arg)
{
    char buf[32];
    while (1) {
        if (s_nextion) {
            // page3 波形重画：touch cb 里只置了 flag（cb 内禁阻塞），这里 1Hz tick 里真正去画，
            // 保证已经过了至少一次"切页等渲染"的时间窗口（6/21 踩过的坑：切页前写会被刷回默认值）
            if (s_p3_redraw_pending) {
                s_p3_redraw_pending = false;
                push_scene_trend_to_screen();
            }

            // 心率
            if (g_hr_last > 0) {
                snprintf(buf, sizeof(buf), "%d", (int)g_hr_last);
                nextion_set_text(s_nextion, "tHr", buf);
            } else {
                nextion_set_text(s_nextion, "tHr", "--");
            }
            // 血氧
            if (g_spo2_last > 0) {
                snprintf(buf, sizeof(buf), "%d", (int)g_spo2_last);
                nextion_set_text(s_nextion, "tSpo2", buf);
            } else {
                nextion_set_text(s_nextion, "tSpo2", "--");
            }
            // 指温（GY906 To）
            snprintf(buf, sizeof(buf), "%.1f", g_to_last);
            nextion_set_text(s_nextion, "tTo", buf);
            // 环温（SHT30#2）
            snprintf(buf, sizeof(buf), "%.1f", g_t_env);
            nextion_set_text(s_nextion, "tTa", buf);
            // 指端 RH（SHT30#1）
            snprintf(buf, sizeof(buf), "%.0f", g_rh_finger);
            nextion_set_text(s_nextion, "tRh1", buf);
            // 环境 RH（SHT30#2）
            snprintf(buf, sizeof(buf), "%.0f", g_rh_env);
            nextion_set_text(s_nextion, "tRh2", buf);
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// page1 30s 检测任务（常驻，1Hz tick）
// 仅在 s_collecting=true 时推进；到 30s 自动停 + 4 场景一次性全算 + 跳 page2 显示
static void collect_task(void *arg)
{
    (void)arg;
    char buf[32];
    while (1) {
        if (s_nextion && s_collecting) {
            s_col_sec++;

            int mm = s_col_sec / 60;
            int ss = s_col_sec % 60;
            snprintf(buf, sizeof(buf), "%02d:%02d/00:30", mm, ss);
            nextion_set_text(s_nextion, "tTimer", buf);
            nextion_set_val (s_nextion, "jProg", s_col_sec * 100 / 30);

            if (s_col_sec >= 30) {
                s_collecting = false;

                // 窗口结束时刻的 6 传感器快照，缓存供 bRetest / page3 波形重画复用
                s_snap_hr   = g_hr_last;   s_snap_spo2 = g_spo2_last;
                s_snap_to   = g_to_last;   s_snap_ta   = g_t_env;
                s_snap_rh1  = g_rh_finger; s_snap_rh2  = g_rh_env;

                // 前 3 个场景（空腹/餐后1h/餐后2h）走场景条件模型；
                // "随机"栏改走场景无关模型 glucose_predict_general（7/03 决策：
                // 不再语义上蒙混成"某个具体场景"，而是用不含 scene 特征、全部数据训练的独立模型）
                // 不存 NVS：训练数据已封板，检测数据不留痕
                predict_result_t pout4[4];
                char tbuf[4][32];
                predict_input_t pin_base = {
                    .hr = s_snap_hr, .spo2 = s_snap_spo2,
                    .to = s_snap_to, .ta = s_snap_ta, .rh1 = s_snap_rh1, .rh2 = s_snap_rh2,
                };
                for (uint8_t sc = GP_SCENE_FASTING; sc <= GP_SCENE_PP2H; sc++) {
                    predict_input_t pin = pin_base;
                    pin.scene = sc;
                    glucose_predict(&pin, &pout4[sc]);
                    s_scene_mgdl[sc] = pout4[sc].glucose_mgdl;
                    snprintf(tbuf[sc], sizeof(tbuf[sc]), "%.2f mmol/L", pout4[sc].glucose_mmol);
                }
                glucose_predict_general(&pin_base, &pout4[GP_SCENE_RANDOM]);
                s_scene_mgdl[GP_SCENE_RANDOM] = pout4[GP_SCENE_RANDOM].glucose_mgdl;
                snprintf(tbuf[GP_SCENE_RANDOM], sizeof(tbuf[GP_SCENE_RANDOM]), "%.2f mmol/L",
                         pout4[GP_SCENE_RANDOM].glucose_mmol);
                s_scene_result_valid = true;

                ESP_LOGI(TAG, "[DETECT] DONE hr=%.0f spo2=%.0f to=%.1f ta=%.1f rh1=%.0f rh2=%.0f "
                              "-> fasting=%.1f pp1h=%.1f pp2h=%.1f random=%.1f mg/dL",
                         s_snap_hr, s_snap_spo2, s_snap_to, s_snap_ta, s_snap_rh1, s_snap_rh2,
                         pout4[0].glucose_mgdl, pout4[1].glucose_mgdl,
                         pout4[2].glucose_mgdl, pout4[3].glucose_mgdl);

                // 自动跳到 page2 展示结果
                // ⚠ 顺序很关键：page2 的控件在切页前写会被 page 重载刷成设计器默认值（6/21 实测）。
                //   必须先 set_page 让 page2 成为当前页、留时间渲染，再写所有 page2 控件。
                nextion_set_page(s_nextion, 2);
                vTaskDelay(pdMS_TO_TICKS(150));

                nextion_set_text(s_nextion, "tGFast", tbuf[GP_SCENE_FASTING]);
                nextion_set_text(s_nextion, "tGPp1h", tbuf[GP_SCENE_PP1H]);
                nextion_set_text(s_nextion, "tGPp2h", tbuf[GP_SCENE_PP2H]);
                nextion_set_text(s_nextion, "tGRand", tbuf[GP_SCENE_RANDOM]);
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// page3 波形：进页时(s_p3_redraw_pending)清空重画，只画"最近一次检测"的 4 个场景点
// 横轴 4 个点 = 空腹/餐后1h/餐后2h/随机，不是历史时序——每次检测/重测都会整体覆盖
// USART HMI 的 add/cle 指令用 sTrend 的对象 objid（与 [[UI草图_v1.md]] page3 对齐）
#define SCREEN_TREND_ID  2   // 7/03 实测：sTrend 挪到 page3 后 objid=2（bBack=1）

static void push_scene_trend_to_screen(void)
{
    if (!s_nextion || !s_scene_result_valid) return;

    // 先清波形（cle 波形id,通道）—— add 指令是追加，不清会跟上一次检测的点叠在一起
    char clear_cmd[32];
    snprintf(clear_cmd, sizeof(clear_cmd), "cle %d,0", SCREEN_TREND_ID);
    nextion_send_cmd(s_nextion, clear_cmd);

    // 这张图现在看的是"这一次检测里 4 个场景谁高谁低"，不是绝对值（绝对值 page2 文本已经有了）。
    // 4 个场景本来就是同一次采集，差距通常不大，按固定 60~250 mg/dL 量程画会被压成几乎一条直线，
    // 所以改成按本次的 min~max 自动拉伸满 0~255，差异看得明显。
    float mn = s_scene_mgdl[0], mx = s_scene_mgdl[0];
    for (int i = 1; i < 4; i++) {
        if (s_scene_mgdl[i] < mn) mn = s_scene_mgdl[i];
        if (s_scene_mgdl[i] > mx) mx = s_scene_mgdl[i];
    }
    float span = mx - mn;

    // 4 个场景值之间线性插值、铺满整段横轴，连成一条平滑曲线（而不是台阶/竖线）。
    // 只 add 4 个点的话横向只占 4 像素，纵向却可能是满量程跳变，连线会看着像竖线（6/17 记录过的坑）。
    const int seg_points = 25;   // 相邻两个场景之间插值的点数，决定这条曲线横向铺多宽
    for (int seg = 0; seg < 3; seg++) {
        float v0 = s_scene_mgdl[seg];
        float v1 = s_scene_mgdl[seg + 1];
        for (int i = 0; i < seg_points; i++) {
            float t = (float)i / (float)seg_points;
            float v = v0 + (v1 - v0) * t;
            uint8_t y = (span < 1.0f) ? 128
                                       : (uint8_t)(((v - mn) / span) * 255.0f);
            nextion_wave_add(s_nextion, SCREEN_TREND_ID, 0, y);
        }
    }
    // 补最后一个点（随机场景），前面循环每段只画到起点、没画到终点
    {
        uint8_t y = (span < 1.0f) ? 128
                                   : (uint8_t)(((s_scene_mgdl[3] - mn) / span) * 255.0f);
        nextion_wave_add(s_nextion, SCREEN_TREND_ID, 0, y);
    }

    ESP_LOGI(TAG, "[TREND] page3 画出最近一次检测的场景对比曲线（空腹→餐后1h→餐后2h→随机），"
                  "本次量程 %.1f~%.1f mg/dL 自动拉满", mn, mx);
}

// NVS 命名空间（历史采集数据仍在 flash 里，这里只做启动时的只读汇总，不再写入）
#define NVS_NS_GLUCOSE   "glucose"   // namespace（≤15 字符）
#define NVS_KEY_NEXT_ID  "next_id"   // u32 自增计数

// 启动时打印已存样本数（让用户知道历史积累；训练数据已封板，此后不再新增）
static void nvs_print_summary(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS_GLUCOSE, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "[NVS] namespace '" NVS_NS_GLUCOSE "' not yet created (0 records)");
        return;
    }
    uint32_t next_id = 0;
    nvs_get_u32(h, NVS_KEY_NEXT_ID, &next_id);
    nvs_close(h);
    ESP_LOGI(TAG, "[NVS] %u records persisted so far", (unsigned)next_id);
}

void app_main(void)
{
    print_chip_info();

    // ---------------------------- NVS 持久化层 ----------------------------
    // 首次烧录或分区表变更时 NVS 可能损坏，erase + retry 一次
    esp_err_t nvs_err = nvs_flash_init();
    if (nvs_err == ESP_ERR_NVS_NO_FREE_PAGES || nvs_err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition needs erase, retrying");
        ESP_ERROR_CHECK(nvs_flash_erase());
        nvs_err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(nvs_err);
    nvs_print_summary();
    // ----------------------------------------------------------------------

    ESP_ERROR_CHECK(i2c_bus_init());

    // 上电后等一下，让传感器电源稳定
    vTaskDelay(pdMS_TO_TICKS(200));

    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, ">>> Initial I2C bus scan <<<");
    i2c_bus_scan_all();
    ESP_LOGI(TAG, "");

    sht30_config_t cfg_finger = {
        .bus_id  = I2C_BUS_0,
        .addr    = SHT30_ADDR_DEFAULT,
        .log_tag = "SHT30#1",
    };
    sht30_config_t cfg_env = {
        .bus_id  = I2C_BUS_1,
        .addr    = SHT30_ADDR_DEFAULT,
        .log_tag = "SHT30#2",
    };

    if (sht30_create(&cfg_finger, &s_sht30_finger) != ESP_OK) {
        ESP_LOGE(TAG, "SHT30 #1 (finger) create failed");
    }
    if (sht30_create(&cfg_env, &s_sht30_env) != ESP_OK) {
        ESP_LOGE(TAG, "SHT30 #2 (ambient) create failed");
    }

    gy906_config_t cfg_gy906 = {
        .bus_id  = I2C_BUS_0,             // J9 挂 I2C0，与 SHT30#1 共总线
        .addr    = GY906_ADDR_DEFAULT,    // 0x5A
        .log_tag = "GY906",
    };
    if (gy906_create(&cfg_gy906, &s_gy906) != ESP_OK) {
        ESP_LOGE(TAG, "GY906 create failed");
    }

    // ---------------------------- MAX30102 ----------------------------
    // 第 3 周（5/18~）骨架：default_config 已设好 I2C1/0x57/GPIO12，
    // PPG_RDY INT 使能，SR=100Hz, SMP_AVE=4 → 25Hz 有效输出。
    // 即使传感器未接线，create() 也会因为 PART_ID 失败警告但不阻塞，
    // 中断永不触发，task 静默 —— 链路安全。
    s_max30102_sem = xSemaphoreCreateBinary();
    if (s_max30102_sem == NULL) {
        ESP_LOGE(TAG, "max30102 semaphore alloc failed");
    }

    max30102_config_t cfg_max;
    max30102_default_config(&cfg_max);
    cfg_max.log_tag = "MAX30102";
    // bus_id=I2C_BUS_1, addr=0x57, int_gpio=GPIO12 由 default_config 提供

    if (max30102_create(&cfg_max, &s_max30102) != ESP_OK) {
        ESP_LOGE(TAG, "MAX30102 create failed");
    } else if (s_max30102_sem) {
        if (max30102_install_isr(s_max30102, s_max30102_sem) != ESP_OK) {
            ESP_LOGW(TAG, "MAX30102 ISR install failed (sensor may not be wired)");
        }
    }
    // ------------------------------------------------------------------

    // ---------------------------- Nextion 屏 ----------------------------
    // UART1, TX=GPIO17 → J10 pin3 (屏 RX), RX=GPIO18 ← J10 pin2 (屏 TX)
    // 屏未接时 UART 仍能 init 成功，TX 空发不报错；RX task 阻塞读超时即可
    nextion_config_t cfg_nxt;
    nextion_default_config(&cfg_nxt);
    cfg_nxt.log_tag = "NEXTION";
    if (nextion_create(&cfg_nxt, &s_nextion) != ESP_OK) {
        ESP_LOGE(TAG, "Nextion create failed");
    } else {
        nextion_set_touch_cb(s_nextion, on_nextion_touch, NULL);
        // 上电默认跳 page0 主页（屏 .tft 烧好后才能生效）
        nextion_set_page(s_nextion, 0);
    }
    // ------------------------------------------------------------------

    BaseType_t ret = xTaskCreate(heartbeat_task, "heartbeat",
                                 4096, NULL, 5, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create heartbeat task");
    }

    ret = xTaskCreate(sensor_task, "sensor", 4096, NULL, 5, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create sensor task");
    }

    // MAX30102 任务优先级稍高（6），保证 25Hz 数据流不被低优先级任务挤压
    ret = xTaskCreate(max30102_task, "max30102", 4096, NULL, 6, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create max30102 task");
    }

    // 屏刷新任务：优先级 4（< 传感器），1Hz 推 6 个文本字段到 page0 + page3 波形重画
    ret = xTaskCreate(nextion_refresh_task, "nxt_refresh", 4096, NULL, 4, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create nextion refresh task");
    }

    // page1 检测任务：常驻 1Hz，仅 s_collecting=true 时推进 tTimer/jProg
    ret = xTaskCreate(collect_task, "collect", 3072, NULL, 4, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create collect task");
    }
}
