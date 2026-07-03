#include "nextion.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define NXT_UART_BUF_RX     512   // 屏只发 7B 触摸帧，512B 余量足够
#define NXT_UART_BUF_TX     512   // 单条 cmd 通常 < 32B
#define NXT_CMD_MAX_LEN     255   // 含结束符前最大长度，足以覆盖 "tXxx.txt=\"...\""
#define NXT_RX_READ_TIMEOUT_MS  100

static const uint8_t NXT_END[3] = {0xFF, 0xFF, 0xFF};

// 屏 → ESP32 触摸事件状态机
typedef enum {
    NXT_RX_IDLE,        // 等 0x65 头
    NXT_RX_PAGE,        // 已读头，等 pageID
    NXT_RX_COMP,        // 等 compID
    NXT_RX_EVENT,       // 等 event
    NXT_RX_END0,        // 等 0xFF #1
    NXT_RX_END1,        // 等 0xFF #2
    NXT_RX_END2,        // 等 0xFF #3 → 触发回调
} nxt_rx_state_t;

struct nextion_dev_s {
    uart_port_t         uart_num;
    nextion_touch_cb_t  cb;
    void               *cb_user;
    TaskHandle_t        rx_task;
    volatile bool       rx_task_run;
    char                tag[24];
};

// 共享前向声明
static void nextion_rx_task(void *arg);

void nextion_default_config(nextion_config_t *cfg)
{
    if (!cfg) return;
    cfg->uart_num      = UART_NUM_1;
    cfg->tx_gpio       = 17;          // GPIO17 = UART1_TX → J10 pin3 (屏 RX)
    cfg->rx_gpio       = 18;          // GPIO18 = UART1_RX ← J10 pin2 (屏 TX)
    cfg->baud          = 9600;        // 屏默认；升级 115200 时屏端要发 baud=115200 落 Flash
    cfg->rx_task_stack = 4096;
    cfg->rx_task_prio  = 5;
    cfg->log_tag       = "nextion";
}

esp_err_t nextion_create(const nextion_config_t *cfg, nextion_handle_t *out_handle)
{
    if (!cfg || !out_handle) return ESP_ERR_INVALID_ARG;
    if (cfg->baud < 2400 || cfg->baud > 921600) return ESP_ERR_INVALID_ARG;

    nextion_handle_t h = (nextion_handle_t)calloc(1, sizeof(struct nextion_dev_s));
    if (!h) return ESP_ERR_NO_MEM;

    h->uart_num = cfg->uart_num;
    strncpy(h->tag, cfg->log_tag ? cfg->log_tag : "nextion", sizeof(h->tag) - 1);

    uart_config_t uart_cfg = {
        .baud_rate  = cfg->baud,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_driver_install(h->uart_num,
                                        NXT_UART_BUF_RX, NXT_UART_BUF_TX,
                                        0, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGE(h->tag, "uart_driver_install failed: %s", esp_err_to_name(err));
        free(h);
        return err;
    }

    err = uart_param_config(h->uart_num, &uart_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(h->tag, "uart_param_config failed: %s", esp_err_to_name(err));
        uart_driver_delete(h->uart_num);
        free(h);
        return err;
    }

    err = uart_set_pin(h->uart_num, cfg->tx_gpio, cfg->rx_gpio,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        ESP_LOGE(h->tag, "uart_set_pin failed: %s", esp_err_to_name(err));
        uart_driver_delete(h->uart_num);
        free(h);
        return err;
    }

    h->rx_task_run = true;
    BaseType_t ok = xTaskCreate(nextion_rx_task, "nxt_rx",
                                cfg->rx_task_stack, h,
                                cfg->rx_task_prio, &h->rx_task);
    if (ok != pdPASS) {
        ESP_LOGE(h->tag, "rx task create failed");
        uart_driver_delete(h->uart_num);
        free(h);
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(h->tag, "init OK: UART%d TX=GPIO%d RX=GPIO%d @ %d bps",
             (int)h->uart_num, cfg->tx_gpio, cfg->rx_gpio, cfg->baud);

    *out_handle = h;
    return ESP_OK;
}

esp_err_t nextion_destroy(nextion_handle_t h)
{
    if (!h) return ESP_ERR_INVALID_ARG;
    h->rx_task_run = false;
    // 等 task 自然退出：最长一个 read timeout 周期
    vTaskDelay(pdMS_TO_TICKS(NXT_RX_READ_TIMEOUT_MS + 20));
    uart_driver_delete(h->uart_num);
    free(h);
    return ESP_OK;
}

esp_err_t nextion_set_touch_cb(nextion_handle_t h, nextion_touch_cb_t cb, void *user)
{
    if (!h) return ESP_ERR_INVALID_ARG;
    h->cb      = cb;
    h->cb_user = user;
    return ESP_OK;
}

// 内部：把 buf 字节流 + 3 字节 0xFF 一次写出去。
static esp_err_t nextion_write_raw(nextion_handle_t h, const uint8_t *buf, size_t len)
{
    int n1 = uart_write_bytes(h->uart_num, (const char *)buf, len);
    if (n1 < 0 || (size_t)n1 != len) {
        return ESP_FAIL;
    }
    int n2 = uart_write_bytes(h->uart_num, (const char *)NXT_END, 3);
    if (n2 != 3) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t nextion_send_cmd(nextion_handle_t h, const char *cmd)
{
    if (!h || !cmd) return ESP_ERR_INVALID_ARG;
    size_t len = strlen(cmd);
    if (len == 0 || len > NXT_CMD_MAX_LEN) return ESP_ERR_INVALID_SIZE;
    return nextion_write_raw(h, (const uint8_t *)cmd, len);
}

esp_err_t nextion_set_text(nextion_handle_t h, const char *comp, const char *val)
{
    if (!h || !comp) return ESP_ERR_INVALID_ARG;
    if (val == NULL) val = "";
    char buf[NXT_CMD_MAX_LEN + 1];
    int n = snprintf(buf, sizeof(buf), "%s.txt=\"%s\"", comp, val);
    if (n < 0 || n >= (int)sizeof(buf)) return ESP_ERR_INVALID_SIZE;
    return nextion_write_raw(h, (const uint8_t *)buf, (size_t)n);
}

esp_err_t nextion_set_val(nextion_handle_t h, const char *comp, int val)
{
    if (!h || !comp) return ESP_ERR_INVALID_ARG;
    char buf[64];
    int n = snprintf(buf, sizeof(buf), "%s.val=%d", comp, val);
    if (n < 0 || n >= (int)sizeof(buf)) return ESP_ERR_INVALID_SIZE;
    return nextion_write_raw(h, (const uint8_t *)buf, (size_t)n);
}

esp_err_t nextion_set_page(nextion_handle_t h, uint8_t page_id)
{
    if (!h) return ESP_ERR_INVALID_ARG;
    char buf[16];
    int n = snprintf(buf, sizeof(buf), "page %u", (unsigned)page_id);
    if (n < 0) return ESP_FAIL;
    return nextion_write_raw(h, (const uint8_t *)buf, (size_t)n);
}

esp_err_t nextion_wave_add(nextion_handle_t h, uint8_t wave_id, uint8_t ch, uint8_t y)
{
    if (!h) return ESP_ERR_INVALID_ARG;
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "add %u,%u,%u",
                     (unsigned)wave_id, (unsigned)ch, (unsigned)y);
    if (n < 0) return ESP_FAIL;
    return nextion_write_raw(h, (const uint8_t *)buf, (size_t)n);
}

/* ===================== RX 状态机 ===================== */

static void nextion_rx_task(void *arg)
{
    nextion_handle_t h = (nextion_handle_t)arg;
    nxt_rx_state_t state = NXT_RX_IDLE;
    uint8_t        f_page = 0, f_comp = 0, f_event = 0;
    uint8_t        rx_chunk[32];

    ESP_LOGI(h->tag, "rx task started");

    while (h->rx_task_run) {
        int n = uart_read_bytes(h->uart_num, rx_chunk, sizeof(rx_chunk),
                                pdMS_TO_TICKS(NXT_RX_READ_TIMEOUT_MS));
        if (n <= 0) continue;

        for (int i = 0; i < n; i++) {
            uint8_t b = rx_chunk[i];
            switch (state) {
            case NXT_RX_IDLE:
                if (b == 0x65) state = NXT_RX_PAGE;
                // 其他头（0x66 当前页 / 0x67 触摸坐标 / 0x70 字符串等）暂不解析
                // 收到非已知头字节就丢弃，state 不变
                break;
            case NXT_RX_PAGE:
                f_page = b;
                state = NXT_RX_COMP;
                break;
            case NXT_RX_COMP:
                f_comp = b;
                state = NXT_RX_EVENT;
                break;
            case NXT_RX_EVENT:
                f_event = b;
                state = NXT_RX_END0;
                break;
            case NXT_RX_END0:
                state = (b == 0xFF) ? NXT_RX_END1 : NXT_RX_IDLE;
                break;
            case NXT_RX_END1:
                state = (b == 0xFF) ? NXT_RX_END2 : NXT_RX_IDLE;
                break;
            case NXT_RX_END2:
                if (b == 0xFF) {
                    ESP_LOGD(h->tag, "touch page=%u comp=%u event=%u",
                             f_page, f_comp, f_event);
                    if (h->cb) {
                        h->cb(f_page, f_comp, f_event, h->cb_user);
                    }
                }
                state = NXT_RX_IDLE;
                break;
            default:
                state = NXT_RX_IDLE;
                break;
            }
        }
    }

    ESP_LOGI(h->tag, "rx task stopped");
    vTaskDelete(NULL);
}
