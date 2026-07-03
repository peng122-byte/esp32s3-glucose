#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/queue.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_psram.h"
#include "esp_system.h"
#include "esp_timer.h"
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

// 采集会话状态（page1 业务）
typedef enum {
    SCENE_FASTING = 0,
    SCENE_PP1H    = 1,
    SCENE_PP2H    = 2,
    SCENE_RANDOM  = 3,
} scene_t;

static scene_t  s_scene       = SCENE_FASTING;
static int      s_truth_mgdl  = 120;   // 占位常量（真值改走 Excel，truth_mgdl 存此占位、不训练）
static bool     s_collecting  = false; // 是否处于 30s 采集窗口
static int      s_col_sec     = 0;     // 已采集秒数（0~30）
static bool     s_detect_mode = false; // true=page0直接检测(4场景自动全算,不存NVS); false=page1训练采集(原逻辑)

// 一条 30s 采集记录（30s 窗口结束时填充，bSave 时入 NVS）
typedef struct {
    uint32_t ts_sec;        // 启动后秒数（无 RTC，断电重置）
    uint8_t  scene;         // 0~3 对应 SCENE_*
    int16_t  truth_mgdl;    // 真值标签
    float    hr, spo2;      // MAX30102
    float    to, ta;        // GY906 / SHT30#2
    float    rh1, rh2;      // SHT30#1 / SHT30#2
} collect_record_t;

static collect_record_t g_last_record;
static bool             g_has_record = false;   // 30s 窗口完成才置 true

// M3：最近一次预测结果（30s DONE 后填充，bRetest 重算）
static predict_result_t g_last_predict;
static bool             g_has_predict = false;

// 趋势波形缓存：最近 N 条【预测值】(mg/dL)，仅本次开机内累积。
// 6/21 重构：原 sTrend 画历史 truth，但真值改走 Excel、端上 truth 占位 → 平线。
// 改画预测值，且用 RAM 而非 NVS，避免为存预测值改记录结构而 erase 掉正在采的真实数据。
#define PRED_HIST_N 7
static int16_t s_pred_hist[PRED_HIST_N];
static int     s_pred_n = 0;

// NVS 持久化
#define NVS_NS_GLUCOSE   "glucose"   // namespace（≤15 字符）
#define NVS_KEY_NEXT_ID  "next_id"   // u32 自增计数

static QueueHandle_t s_save_queue = NULL;       // cb → save_task 单向消息

// 前向声明：导出 NVS 采集记录为 CSV（定义在文件末尾，进 Debug 页时调用）
static void nvs_dump_csv(void);

// page0 compID（与 [[UI草图_v1.md]] §1 同步）
#define CID_P0_B_GOCOL   7
#define CID_P0_B_GOPRED  8
#define CID_P0_B_DEBUG   9

// page1 compID（与 [[UI草图_v1.md]] §2 同步，5/26 实测）
#define CID_P1_R_FASTING    1
#define CID_P1_R_PP1H       3
#define CID_P1_R_PP2H       5
#define CID_P1_R_RAND       7
// 6/21：HMI 删真值控件(nTruth/±, 原 id 9/10/11) + 冗余的 bSave 后，page1 按钮 id 重排。
// radio(1/3/5/7) 在被删控件之前 → 不变；START/CANCEL 不变；BACK 因 bSave 删除再 -1 → 13。
#define CID_P1_B_START     11
#define CID_P1_B_CANCEL    12
#define CID_P1_B_BACK      13

// page2 compID（5/26 实测）
#define CID_P2_B_RETEST     4
#define CID_P2_B_BACK       5

// page3 compID（5/26 实测）
#define CID_P3_B_LEDUP      5
#define CID_P3_B_LEDDOWN    6
#define CID_P3_B_REBOOT     7
#define CID_P3_B_BACK       8

// page1 4 Radio 互斥（设当前 val=1，其他 val=0）
static void page1_select_scene(scene_t s)
{
    if (!s_nextion) return;
    s_scene = s;
    nextion_set_val(s_nextion, "rFasting", s == SCENE_FASTING ? 1 : 0);
    nextion_set_val(s_nextion, "rPp1h",    s == SCENE_PP1H    ? 1 : 0);
    nextion_set_val(s_nextion, "rPp2h",    s == SCENE_PP2H    ? 1 : 0);
    nextion_set_val(s_nextion, "rRand",    s == SCENE_RANDOM  ? 1 : 0);
    ESP_LOGI(TAG, "[SCENE] -> %d", (int)s);
}

// 屏触摸事件回调（在 nextion 内部 RX task 上下文运行，禁阻塞）
// 当前为骨架：跳页 + Radio 互斥 + 真值步进 + 启停日志，30s 采集窗口走 collect_task（待写）
static void on_nextion_touch(uint8_t page, uint8_t comp, uint8_t event, void *user)
{
    (void)user;
    ESP_LOGI(TAG, "[NXT TOUCH] page=%u comp=%u event=%u", page, comp, event);

    // 仅处理弹起事件（event=0），避免按下/弹起双触发
    if (event != 0) return;

    if (page == 0) {
        switch (comp) {
        case CID_P0_B_GOCOL:  nextion_set_page(s_nextion, 1); break;
        case CID_P0_B_GOPRED:
            // 检测模式：不需要手选场景，直接起 30s 采集窗口，完成后 4 场景一起算
            // 复用 page1 现成的倒计时/进度条 UI（page1 的场景 Radio 在此模式下是摆设，不影响结果）
            s_detect_mode = true;
            s_collecting  = true;
            s_col_sec     = 0;
            nextion_set_page(s_nextion, 1);
            ESP_LOGI(TAG, "[DETECT] START (30s window, 场景由算法侧4选枚举，无需手选)");
            break;
        case CID_P0_B_DEBUG:
            nextion_set_page(s_nextion, 3);
            nvs_dump_csv();   // 进 Debug 页顺便把全部采集记录 dump 成 CSV 到串口
            break;
        default: break;
        }
        return;
    }

    if (page == 1) {
        switch (comp) {
        case CID_P1_R_FASTING: page1_select_scene(SCENE_FASTING); break;
        case CID_P1_R_PP1H:    page1_select_scene(SCENE_PP1H);    break;
        case CID_P1_R_PP2H:    page1_select_scene(SCENE_PP2H);    break;
        case CID_P1_R_RAND:    page1_select_scene(SCENE_RANDOM);  break;

        // 6/21 重构：真值改走 Excel 事后录入，page1 nTruth/±按钮已废弃（HMI 端删控件）。
        // CID_P1_B_TRUTHDOWN/UP 不再处理；s_truth_mgdl 保留为占位常量（truth_mgdl 存占位、不训练）。

        case CID_P1_B_START:
            s_detect_mode = false;  // 训练采集：确保不是从 page0 检测按钮串过来的状态
            s_collecting  = true;
            s_col_sec     = 0;
            ESP_LOGI(TAG, "[COLLECT] START scene=%d (30s window)",
                     (int)s_scene);
            // TODO: xTaskCreate collect_task (30s 采集窗口 + 1Hz 推 tTimer/jProg)
            break;

        case CID_P1_B_CANCEL:
            s_detect_mode = false;
            s_collecting  = false;
            s_col_sec     = 0;
            nextion_set_text(s_nextion, "tTimer", "00:00/00:30");
            nextion_set_val (s_nextion, "jProg",  0);
            ESP_LOGI(TAG, "[COLLECT] CANCEL");
            break;

        // bSave 已删（采集完自动存 NVS，手动保存按钮冗余）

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
            if (!g_has_record) {
                ESP_LOGW(TAG, "[RETEST] no record yet (go to page1 → START 30s first)");
                break;
            }
            // 用最近一次 30s 快照重新跑预测（同一条数据，方便人工对比公式）
            {
                predict_input_t pin = {
                    .scene = g_last_record.scene,
                    .hr    = g_last_record.hr,
                    .spo2  = g_last_record.spo2,
                    .to    = g_last_record.to,
                    .ta    = g_last_record.ta,
                    .rh1   = g_last_record.rh1,
                    .rh2   = g_last_record.rh2,
                };
                glucose_predict(&pin, &g_last_predict);
                // 真值走 Excel，端上无真值 → 不算 Clarke（zone 保持 CLARKE_ZONE_NONE）

                char tbuf[32];
                snprintf(tbuf, sizeof(tbuf), "%.2f mmol/L", g_last_predict.glucose_mmol);
                nextion_set_text(s_nextion, "tGlucose", tbuf);
                nextion_set_text(s_nextion, "tClarke", "--");

                ESP_LOGI(TAG, "[RETEST] predict=%.1f mg/dL (truth via Excel)",
                         g_last_predict.glucose_mgdl);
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
        case CID_P3_B_LEDUP:
            ESP_LOGI(TAG, "[DEBUG] LED+ (TODO: max30102_set_led_pa API)");
            break;
        case CID_P3_B_LEDDOWN:
            ESP_LOGI(TAG, "[DEBUG] LED- (TODO: max30102_set_led_pa API)");
            break;
        case CID_P3_B_REBOOT:
            ESP_LOGW(TAG, "[DEBUG] REBOOT requested by UI");
            vTaskDelay(pdMS_TO_TICKS(100));  // 让 log 出去 + 屏指令发完
            esp_restart();
            break;
        case CID_P3_B_BACK:
            nextion_set_page(s_nextion, 0);
            break;
        default: break;
        }
        return;
    }
}

// 屏显示刷新任务：每秒把缓存的最近读数推到 page0
// 即使屏未接，UART TX 也只是空发字节，无任何副作用
static void nextion_refresh_task(void *arg)
{
    char buf[32];
    while (1) {
        if (s_nextion) {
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

// 前向声明：push_trend_to_screen 定义在文件靠后，但 collect_task 30s DONE 时要调用
static void push_trend_to_screen(void);

// page1 30s 采集任务（常驻，1Hz tick）
// 仅在 s_collecting=true 时推进；到 30s 自动停 + log 一次完整快照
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

                // 两条路径共用同一份窗口结束时刻的 6 传感器快照
                float hr = g_hr_last, spo2 = g_spo2_last;
                float to = g_to_last, ta = g_t_env;
                float rh1 = g_rh_finger, rh2 = g_rh_env;

                if (s_detect_mode) {
                    // 检测路径：不写 g_last_record、不入队 NVS（没有真实场景标签，不能混进训练集）
                    // 4 个场景各算一遍，一次性全展示，让用户自己看不同场景假设下的预测差异
                    predict_result_t pout4[4];
                    for (uint8_t sc = 0; sc < 4; sc++) {
                        predict_input_t pin = {
                            .scene = sc, .hr = hr, .spo2 = spo2,
                            .to = to, .ta = ta, .rh1 = rh1, .rh2 = rh2,
                        };
                        glucose_predict(&pin, &pout4[sc]);
                    }

                    ESP_LOGI(TAG, "[DETECT] DONE hr=%.0f spo2=%.0f to=%.1f ta=%.1f rh1=%.0f rh2=%.0f",
                             hr, spo2, to, ta, rh1, rh2);

                    char tbuf[4][32];
                    for (int i = 0; i < 4; i++) {
                        snprintf(tbuf[i], sizeof(tbuf[i]), "%.2f mmol/L", pout4[i].glucose_mmol);
                    }

                    // 同样先切页等渲染，再写 page2 控件（6/21 踩过的坑，见训练路径注释）
                    nextion_set_page(s_nextion, 2);
                    vTaskDelay(pdMS_TO_TICKS(150));

                    nextion_set_text(s_nextion, "tGFast", tbuf[0]);
                    nextion_set_text(s_nextion, "tGPp1h", tbuf[1]);
                    nextion_set_text(s_nextion, "tGPp2h", tbuf[2]);
                    nextion_set_text(s_nextion, "tGRand", tbuf[3]);
                    nextion_set_text(s_nextion, "tClarke", "--");
                    // 趋势图只反映训练路径的真实历史，检测模式的假设性多值不推 push_trend_to_screen()

                    ESP_LOGI(TAG, "[DETECT] fasting=%.1f pp1h=%.1f pp2h=%.1f random=%.1f mg/dL",
                             pout4[0].glucose_mgdl, pout4[1].glucose_mgdl,
                             pout4[2].glucose_mgdl, pout4[3].glucose_mgdl);

                    s_detect_mode = false;  // 一次性；下次检测再按一次 page0 检测按钮
                } else {
                    // 训练采集路径（原逻辑不变）：把窗口结束时刻的传感器快照固化到 g_last_record
                    g_last_record.ts_sec     = (uint32_t)(esp_timer_get_time() / 1000000ULL);
                    g_last_record.scene      = (uint8_t)s_scene;
                    g_last_record.truth_mgdl = (int16_t)s_truth_mgdl;
                    g_last_record.hr         = hr;
                    g_last_record.spo2       = spo2;
                    g_last_record.to         = to;
                    g_last_record.ta         = ta;
                    g_last_record.rh1        = rh1;
                    g_last_record.rh2        = rh2;
                    g_has_record = true;

                    // 采集完成即自动存 NVS（免去"绕回 page1 按保存"）。
                    // 6/21：真值改走 Excel 事后按 id 录入，truth_mgdl 此处存占位、不参与训练。
                    if (s_save_queue &&
                        xQueueSend(s_save_queue, &g_last_record, 0) == pdTRUE) {
                        // bSave 已删，无需再防手动重复入队；保留 g_has_record=true 让 page2「重测」可用
                        ESP_LOGI(TAG, "[SAVE] auto-enqueued (采集完成自动保存)");
                    }

                    ESP_LOGI(TAG, "[COLLECT] DONE scene=%d "
                                  "hr=%.0f spo2=%.0f to=%.1f ta=%.1f rh1=%.0f rh2=%.0f",
                             (int)s_scene, hr, spo2, to, ta, rh1, rh2);

                    // M3：30s 结束立即跑预测 + 跳 page2 显示
                    predict_input_t pin = {
                        .scene = (uint8_t)s_scene,
                        .hr    = hr,
                        .spo2  = spo2,
                        .to    = to,
                        .ta    = ta,
                        .rh1   = rh1,
                        .rh2   = rh2,
                    };
                    predict_result_t pout;
                    glucose_predict(&pin, &pout);
                    // 真值改走 Excel 事后录入，端上无真值 → 不算 Clarke（zone 保持 CLARKE_ZONE_NONE）

                    // 缓存预测结果（bRetest 重算用 + page2 切换刷新用）
                    g_last_predict = pout;
                    g_has_predict  = true;

                    // 把本次预测值压入趋势缓存（满 N 条左移，保留最近 N 条；仅本次开机内）
                    if (s_pred_n < PRED_HIST_N) {
                        s_pred_hist[s_pred_n++] = (int16_t)pout.glucose_mgdl;
                    } else {
                        memmove(s_pred_hist, s_pred_hist + 1, (PRED_HIST_N - 1) * sizeof(int16_t));
                        s_pred_hist[PRED_HIST_N - 1] = (int16_t)pout.glucose_mgdl;
                    }

                    // 先备好显示文字，等切到 page2 后再写（见下方顺序说明）
                    char tbuf[32];
                    snprintf(tbuf, sizeof(tbuf), "%.2f mmol/L", pout.glucose_mmol);

                    // 自动跳到 page2 展示结果
                    // ⚠ 顺序很关键：tGlucose / tClarke / sTrend 都是 page2 控件。
                    //   在 page1 时对它们赋值，屏会收到但切页后 page2 重载会刷成设计器默认值
                    //   → tGlucose 跳页后变空、sTrend 的 add 全丢（6/21 实测）。
                    //   必须先 set_page 让 page2 成为当前页、留时间渲染，再写所有 page2 控件。
                    nextion_set_page(s_nextion, 2);

                    // 给屏幕约 150ms 渲染新 page，确保 page2 控件就绪
                    vTaskDelay(pdMS_TO_TICKS(150));

                    // 切页完成后再写 page2 控件：文字 + 波形
                    nextion_set_text(s_nextion, "tGlucose", tbuf);
                    // 无真值 → Clarke 区显示 "--"（演示日如需真值评估再临时启用）
                    nextion_set_text(s_nextion, "tClarke", "--");
                    push_trend_to_screen();

                    ESP_LOGI(TAG, "[M3] predict=%.1f mg/dL (%.2f mmol/L) zone=%c "
                                  "(press SAVE to persist, or RETEST to recompute)",
                             pout.glucose_mgdl, pout.glucose_mmol, (char)pout.zone);
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

// NVS 持久化任务：阻塞等 queue，把一条采集记录写入 flash
// 单独任务的原因：nvs_commit 最坏 200ms+，绝不能在 RX cb 上下文调用
static void save_task(void *arg)
{
    (void)arg;
    collect_record_t rec;
    while (1) {
        if (xQueueReceive(s_save_queue, &rec, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        nvs_handle_t h;
        esp_err_t err = nvs_open(NVS_NS_GLUCOSE, NVS_READWRITE, &h);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "[NVS] open failed: %s", esp_err_to_name(err));
            continue;
        }

        uint32_t next_id = 0;
        nvs_get_u32(h, NVS_KEY_NEXT_ID, &next_id);   // key 不存在视为 0，不算错

        char key[16];
        snprintf(key, sizeof(key), "r%04u", (unsigned)next_id);

        err = nvs_set_blob(h, key, &rec, sizeof(rec));
        if (err == ESP_OK) {
            err = nvs_set_u32(h, NVS_KEY_NEXT_ID, next_id + 1);
        }
        if (err == ESP_OK) {
            err = nvs_commit(h);
        }
        nvs_close(h);

        if (err == ESP_OK) {
            ESP_LOGI(TAG, "[NVS] saved id=%u key=%s scene=%u truth=%d "
                          "hr=%.0f spo2=%.0f to=%.1f ta=%.1f rh1=%.0f rh2=%.0f",
                     (unsigned)next_id, key, rec.scene, (int)rec.truth_mgdl,
                     rec.hr, rec.spo2, rec.to, rec.ta, rec.rh1, rec.rh2);
        } else {
            ESP_LOGE(TAG, "[NVS] save failed: %s", esp_err_to_name(err));
        }
    }
}

// M4（6/21 重构）：把最近 N 条【预测值】推到 page2.sTrend 波形（趋势演示主卖点）
// 原画历史 truth_mgdl，但真值改走 Excel、端上 truth 为占位 → 波形是平线。
// 改画 RAM 缓存 s_pred_hist 的预测值：有真实起伏，且不读 NVS、不碰已采数据。
// 映射：60 mg/dL → 0；250 mg/dL → 255（线性 clip）
// USART HMI 的 add/cle 指令用 sTrend 的 compID（与 [[UI草图_v1.md]] §3 page2 表对齐）
#define SCREEN_TREND_ID  3   // 5/26 实测：sTrend 在 page2 是第 3 个对象

static uint8_t mgdl_to_byte(float g)
{
    float y = (g - 60.0f) / 190.0f * 255.0f;
    if (y < 0.0f)   y = 0.0f;
    if (y > 255.0f) y = 255.0f;
    return (uint8_t)y;
}

static void push_trend_to_screen(void)
{
    if (!s_nextion) return;

    // 先清波形（cle 波形id,通道）—— add 指令是追加，多次跳 page2 会累积
    char clear_cmd[32];
    snprintf(clear_cmd, sizeof(clear_cmd), "cle %d,0", SCREEN_TREND_ID);
    nextion_send_cmd(s_nextion, clear_cmd);

    // 画本次开机内累积的最近 N 条预测值（按采集先后正序）
    for (int i = 0; i < s_pred_n; i++) {
        uint8_t y = mgdl_to_byte((float)s_pred_hist[i]);
        nextion_wave_add(s_nextion, SCREEN_TREND_ID, 0, y);
    }

    ESP_LOGI(TAG, "[TREND] pushed %d predicted points to sTrend (range 60~250 mg/dL → 0~255)", s_pred_n);
}

// 启动时打印已存样本数（让用户知道历史积累）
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

// 导出全部 NVS 采集记录为 CSV 到串口（进 page3 Debug 页时触发）
// 6/21 重构：真值改走 Excel 事后按 id 录入 → 只导出 id + 6 维特征，不再导占位真值。
//   id = NVS 持久自增序号（断电不丢），是和 Excel 对齐的锚（见 tools/merge_excel_truth.py）。
// 6 维顺序严格对齐 tools/train_glucose.py FEATURE_COLS：scene,hr,spo2,to,ta,rh1,rh2
// PC 端抓取：grep "\[CSV\]" 串口日志 | sed "s/\[CSV\] //" > device_<date>.csv
static void nvs_dump_csv(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS_GLUCOSE, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "[CSV] no records yet");
        return;
    }
    uint32_t next_id = 0;
    nvs_get_u32(h, NVS_KEY_NEXT_ID, &next_id);

    printf("[CSV] id,scene,hr,spo2,to,ta,rh1,rh2\n");
    int n = 0;
    for (uint32_t id = 0; id < next_id; id++) {
        char key[16];
        snprintf(key, sizeof(key), "r%04u", (unsigned)id);
        collect_record_t r;
        size_t sz = sizeof(r);
        if (nvs_get_blob(h, key, &r, &sz) != ESP_OK) continue;
        printf("[CSV] %u,%u,%.1f,%.1f,%.2f,%.2f,%.1f,%.1f\n",
               (unsigned)id, (unsigned)r.scene,
               r.hr, r.spo2, r.to, r.ta, r.rh1, r.rh2);
        n++;
    }
    nvs_close(h);
    ESP_LOGI(TAG, "[CSV] dumped %d records to UART", n);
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

    // 采集记录队列：cb → save_task 单向，深度 8 条够 30s 间隔下连按
    s_save_queue = xQueueCreate(8, sizeof(collect_record_t));
    if (!s_save_queue) {
        ESP_LOGE(TAG, "save_queue alloc failed");
    }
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

    // 屏刷新任务：优先级 4（< 传感器），1Hz 推 6 个文本字段到 page0
    ret = xTaskCreate(nextion_refresh_task, "nxt_refresh", 4096, NULL, 4, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create nextion refresh task");
    }

    // page1 采集任务：常驻 1Hz，仅 s_collecting=true 时推进 tTimer/jProg
    ret = xTaskCreate(collect_task, "collect", 3072, NULL, 4, NULL);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create collect task");
    }

    // NVS 落盘任务：阻塞等 queue，把一条记录写 flash
    // 优先级 3（< collect_task，保证采集 UI 推送优先）
    if (s_save_queue) {
        ret = xTaskCreate(save_task, "save", 4096, NULL, 3, NULL);
        if (ret != pdPASS) {
            ESP_LOGE(TAG, "Failed to create save task");
        }
    }
}
