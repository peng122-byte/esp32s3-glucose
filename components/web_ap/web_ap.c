/**
 * web_ap.c —— WiFi SoftAP + 内置网页上位机（7/03）
 *
 * 手机连 ESP32 开的热点，浏览器打开首页看实时传感器数据 + 最近一次 4 场景预测值
 * + 历史检测记录（内存环形缓冲区，容量 20，断电即丢）。
 */

#include "web_ap.h"

#include <string.h>
#include <stdlib.h>
#include <inttypes.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "cJSON.h"

static const char *TAG = "WEB_AP";

#define WIFI_SSID       "GlucoseMonitor"
#define WIFI_PASS       "12345678"
#define WIFI_CHANNEL    6
#define WIFI_MAX_CONN   4

// ---------------------------- 实时快照（1Hz 更新） ----------------------------
typedef struct {
    float hr, spo2, to, ta, rh1, rh2;
    bool  collecting;
    int   col_sec;
} live_snapshot_t;

static live_snapshot_t   s_live;
static SemaphoreHandle_t s_live_mutex;

// ---------------------------- 历史记录环形缓冲（每完成一轮检测追加一条） ----------------------------
#define HIST_CAP 20

typedef struct {
    uint32_t seq;
    uint32_t uptime_s;
    float hr, spo2, to, ta, rh1, rh2;
    float g_fast, g_pp1h, g_pp2h, g_rand;
} web_record_t;

static web_record_t      s_hist[HIST_CAP];
static uint32_t          s_hist_count = 0;   // 累计推入次数（环形覆盖，不是当前条数）
static SemaphoreHandle_t s_hist_mutex;

// ---------------------------- 对时（设备没有 RTC，也没接互联网，没法 NTP） ----------------------------
// 网页加载时把手机本地时间的 epoch 秒数发过来，device 记一个 offset：
// epoch_of(uptime_s) = uptime_s + s_time_offset_s。用于历史记录图表的横轴显示真实时刻。
static volatile int64_t s_time_offset_s = 0;
static volatile bool    s_time_synced   = false;

void web_ap_update_live(float hr, float spo2, float to, float ta, float rh1, float rh2,
                        bool collecting, int col_sec)
{
    if (!s_live_mutex) return;
    xSemaphoreTake(s_live_mutex, portMAX_DELAY);
    s_live.hr = hr;  s_live.spo2 = spo2; s_live.to = to;
    s_live.ta = ta;  s_live.rh1 = rh1;   s_live.rh2 = rh2;
    s_live.collecting = collecting;
    s_live.col_sec = col_sec;
    xSemaphoreGive(s_live_mutex);
}

void web_ap_push_record(float hr, float spo2, float to, float ta, float rh1, float rh2,
                         float g_fast_mmol, float g_pp1h_mmol, float g_pp2h_mmol, float g_rand_mmol)
{
    if (!s_hist_mutex) return;
    xSemaphoreTake(s_hist_mutex, portMAX_DELAY);
    web_record_t *r = &s_hist[s_hist_count % HIST_CAP];
    r->seq      = s_hist_count + 1;
    r->uptime_s = (uint32_t)(esp_timer_get_time() / 1000000ULL);
    r->hr = hr; r->spo2 = spo2; r->to = to; r->ta = ta; r->rh1 = rh1; r->rh2 = rh2;
    r->g_fast = g_fast_mmol; r->g_pp1h = g_pp1h_mmol; r->g_pp2h = g_pp2h_mmol; r->g_rand = g_rand_mmol;
    s_hist_count++;
    xSemaphoreGive(s_hist_mutex);
    ESP_LOGI(TAG, "[HIST] push seq=%" PRIu32 " fast=%.2f pp1h=%.2f pp2h=%.2f rand=%.2f mmol/L",
             r->seq, r->g_fast, r->g_pp1h, r->g_pp2h, r->g_rand);
}

// ---------------------------- 网页 ----------------------------
// 配色/排版遵循 dataviz 技能的暗色主题参数（palette.md）：
// surface #1a1a19 / page #0d0d0d / primary ink #ffffff / secondary #c3c2b7 /
// muted #898781 / hairline border rgba(255,255,255,.10) / accent(蓝,series-1) #3987e5
static const char INDEX_HTML[] =
"<!DOCTYPE html><html lang='zh-CN'><head><meta charset='utf-8'>"
"<meta name='viewport' content='width=device-width, initial-scale=1'>"
"<title>血糖监测系统 · 网页上位机</title>"
"<style>"
":root{--page:#0d0d0d;--surface:#1a1a19;--ink:#ffffff;--ink2:#c3c2b7;--muted:#898781;"
"--grid:#2c2c2a;--border:rgba(255,255,255,.10);--accent:#3987e5;--accent-tint:rgba(57,135,229,.14);"
"--accent-border:rgba(57,135,229,.30);}"
"*{box-sizing:border-box;}"
"body{background:var(--page);color:var(--ink);margin:0;padding:20px 16px 40px;"
"font-family:system-ui,-apple-system,'Segoe UI','PingFang SC','Microsoft YaHei',sans-serif;}"
"h1{font-size:21px;font-weight:600;margin:0 0 2px;}"
".subtitle{color:var(--muted);font-size:12px;margin:0 0 14px;}"
".status-pill{display:inline-flex;align-items:center;gap:8px;background:var(--surface);"
"border:1px solid var(--border);border-radius:999px;padding:6px 8px 6px 14px;font-size:13px;"
"color:var(--ink2);margin-bottom:26px;}"
".dot{width:8px;height:8px;border-radius:50%;background:var(--muted);flex:none;}"
".dot.active{background:var(--accent);box-shadow:0 0 0 3px var(--accent-tint);}"
".btn{background:var(--accent);color:#fff;border:none;border-radius:999px;"
"padding:5px 12px;font-size:12px;font-weight:500;}"
".sync-note{color:var(--muted);font-size:11px;}"
"#chart svg{width:100%;height:170px;display:block;}"
"section{margin-bottom:26px;}"
"h2{font-size:12px;font-weight:600;color:var(--muted);letter-spacing:.02em;margin:0 0 10px;}"
"h2 .unit{font-weight:400;color:var(--muted);}"
".tiles{display:grid;grid-template-columns:repeat(auto-fit,minmax(92px,1fr));gap:10px;}"
".tile{background:var(--surface);border:1px solid var(--border);border-radius:12px;"
"padding:14px 8px;text-align:center;}"
".tile.accent{background:var(--accent-tint);border-color:var(--accent-border);}"
".tile-v{font-size:22px;font-weight:600;line-height:1.2;color:var(--ink);}"
".tile-l{font-size:11px;color:var(--muted);margin-top:6px;}"
".table-wrap{background:var(--surface);border:1px solid var(--border);border-radius:12px;"
"overflow:hidden;}"
"table{width:100%;border-collapse:collapse;font-size:12px;font-variant-numeric:tabular-nums;}"
"th{color:var(--muted);font-weight:500;text-align:center;padding:9px 6px;"
"border-bottom:1px solid var(--grid);}"
"td{text-align:center;padding:8px 6px;border-bottom:1px solid var(--grid);color:var(--ink2);}"
"tr:last-child td{border-bottom:none;}"
"tr:nth-child(even) td{background:rgba(255,255,255,.025);}"
".empty{color:var(--muted);text-align:center;padding:18px 6px;font-size:12px;}"
"</style></head><body>"
"<h1>血糖监测系统</h1>"
"<div class='subtitle'>网页上位机 · 实时数据看板</div>"
"<div class='status-pill'><span class='dot' id='statusDot'></span><span id='statusText'>连接中…</span>"
"<span class='sync-note' id='syncNote'>未对时</span><button class='btn' id='syncBtn'>对时</button></div>"
"<section><h2>实时传感器读数</h2><div class='tiles'>"
"<div class='tile'><div class='tile-v' id='hr'>--</div><div class='tile-l'>心率 bpm</div></div>"
"<div class='tile'><div class='tile-v' id='spo2'>--</div><div class='tile-l'>血氧 %</div></div>"
"<div class='tile'><div class='tile-v' id='to'>--</div><div class='tile-l'>指温 &#8451;</div></div>"
"<div class='tile'><div class='tile-v' id='ta'>--</div><div class='tile-l'>环温 &#8451;</div></div>"
"<div class='tile'><div class='tile-v' id='rh1'>--</div><div class='tile-l'>指端湿度 %</div></div>"
"<div class='tile'><div class='tile-v' id='rh2'>--</div><div class='tile-l'>环境湿度 %</div></div>"
"</div></section>"
"<section><h2>最近一次检测 <span class='unit'>mmol/L</span></h2><div class='tiles'>"
"<div class='tile accent'><div class='tile-v' id='gfast'>--</div><div class='tile-l'>空腹</div></div>"
"<div class='tile accent'><div class='tile-v' id='gpp1h'>--</div><div class='tile-l'>餐后1h</div></div>"
"<div class='tile accent'><div class='tile-v' id='gpp2h'>--</div><div class='tile-l'>餐后2h</div></div>"
"<div class='tile accent'><div class='tile-v' id='grand'>--</div><div class='tile-l'>随机</div></div>"
"</div></section>"
"<section><h2>随机场景血糖趋势</h2><div id='chart'><div class='empty'>还没有检测记录</div></div></section>"
"<section><h2>历史记录</h2><div class='table-wrap'>"
"<table><thead><tr><th>#</th><th>t(s)</th><th>HR</th><th>SpO2</th><th>空腹</th>"
"<th>餐1h</th><th>餐2h</th><th>随机</th></tr></thead>"
"<tbody id='hist'><tr><td class='empty' colspan='8'>还没有检测记录</td></tr></tbody></table>"
"</div></section>"
"<script>"
"function fmt(v){return (v===undefined||v===null)?'--':Number(v).toFixed(2);}"
"async function pollLatest(){"
"try{const r=await fetch('/api/latest');const d=await r.json();"
"document.getElementById('hr').textContent=fmt(d.hr);"
"document.getElementById('spo2').textContent=fmt(d.spo2);"
"document.getElementById('to').textContent=fmt(d.to);"
"document.getElementById('ta').textContent=fmt(d.ta);"
"document.getElementById('rh1').textContent=fmt(d.rh1);"
"document.getElementById('rh2').textContent=fmt(d.rh2);"
"document.getElementById('statusDot').classList.toggle('active',!!d.collecting);"
"document.getElementById('statusText').textContent=d.collecting?('检测中 '+d.col_sec+'/30s'):'空闲';"
"if(d.has_result){"
"document.getElementById('gfast').textContent=fmt(d.g_fast);"
"document.getElementById('gpp1h').textContent=fmt(d.g_pp1h);"
"document.getElementById('gpp2h').textContent=fmt(d.g_pp2h);"
"document.getElementById('grand').textContent=fmt(d.g_rand);"
"}}catch(e){document.getElementById('statusText').textContent='连接失败';}}"
"async function doSync(){"
"try{const epoch=Math.floor(Date.now()/1000);"
"const r=await fetch('/api/settime?epoch='+epoch);const d=await r.json();"
"document.getElementById('syncNote').textContent=d.ok?'已对时':'对时失败';"
"}catch(e){document.getElementById('syncNote').textContent='对时失败';}}"
"function fmtClock(epochS){const d=new Date(epochS*1000);"
"return String(d.getHours()).padStart(2,'0')+':'+String(d.getMinutes()).padStart(2,'0');}"
"function fmtElapsed(uptimeS){const h=Math.floor(uptimeS/3600),m=Math.floor((uptimeS%3600)/60);"
"return (h>0?h+'h':'')+m+'m';}"
"function renderChart(records,synced){"
"const el=document.getElementById('chart');"
"if(!records.length){el.innerHTML=\"<div class='empty'>还没有检测记录</div>\";return;}"
"const pts=records.map(r=>({x:synced?r.epoch_s:r.uptime_s,y:r.g_rand}));"
"let minY=Math.min(...pts.map(p=>p.y)),maxY=Math.max(...pts.map(p=>p.y));"
"if(minY===maxY){minY-=1;maxY+=1;}"
"const padY=(maxY-minY)*0.15;minY-=padY;maxY+=padY;"
"const minX=pts[0].x,maxX=pts[pts.length-1].x;const spanX=Math.max(maxX-minX,1);"
"const W=320,H=170,padL=32,padR=10,padT=10,padB=22;"
"const X=v=>padL+(pts.length>1?(v-minX)/spanX*(W-padL-padR):(W-padL-padR)/2);"
"const Y=v=>padT+(1-(v-minY)/(maxY-minY))*(H-padT-padB);"
"let svg=`<svg viewBox='0 0 ${W} ${H}' preserveAspectRatio='none'>`;"
"for(let i=0;i<=3;i++){const v=minY+(maxY-minY)*i/3,y=Y(v);"
"svg+=`<line x1='${padL}' y1='${y}' x2='${W-padR}' y2='${y}' stroke='#2c2c2a' stroke-width='1'/>`;"
"svg+=`<text x='${padL-4}' y='${y+3}' font-size='9' fill='#898781' text-anchor='end'>${v.toFixed(1)}</text>`;}"
"const d=pts.map((p,i)=>(i===0?'M':'L')+X(p.x).toFixed(1)+','+Y(p.y).toFixed(1)).join(' ');"
"svg+=`<path d='${d}' fill='none' stroke='#3987e5' stroke-width='2'/>`;"
"pts.forEach((p,i)=>{const last=i===pts.length-1,r=last?5:3;"
"svg+=`<circle cx='${X(p.x).toFixed(1)}' cy='${Y(p.y).toFixed(1)}' r='${r}' `+"
"`fill='${last?'#3987e5':'#0d0d0d'}' stroke='#3987e5' stroke-width='2'/>`;});"
"const idxs=pts.length>1?[0,Math.floor((pts.length-1)/2),pts.length-1]:[0];"
"idxs.forEach(i=>{const p=pts[i],lbl=synced?fmtClock(p.x):fmtElapsed(p.x);"
"svg+=`<text x='${X(p.x).toFixed(1)}' y='${H-6}' font-size='9' fill='#898781' text-anchor='middle'>${lbl}</text>`;});"
"svg+='</svg>';el.innerHTML=svg;}"
"async function pollHistory(){"
"try{const r=await fetch('/api/history');const data=await r.json();"
"const arr=data.records||[];"
"const tb=document.getElementById('hist');"
"if(!arr.length){tb.innerHTML=\"<tr><td class='empty' colspan='8'>还没有检测记录</td></tr>\";renderChart([],false);return;}"
"tb.innerHTML='';"
"for(const it of arr.slice().reverse()){"
"const tr=document.createElement('tr');"
"tr.innerHTML='<td>'+it.seq+'</td><td>'+it.uptime_s+'</td><td>'+fmt(it.hr)+'</td><td>'+fmt(it.spo2)+'</td>'"
"+'<td>'+fmt(it.g_fast)+'</td><td>'+fmt(it.g_pp1h)+'</td><td>'+fmt(it.g_pp2h)+'</td><td>'+fmt(it.g_rand)+'</td>';"
"tb.appendChild(tr);}"
"renderChart(arr,data.time_synced);"
"}catch(e){}}"
"document.getElementById('syncBtn').addEventListener('click',doSync);"
"doSync();pollLatest();pollHistory();"
"setInterval(pollLatest,1000);setInterval(pollHistory,3000);"
"</script></body></html>";

static esp_err_t root_get_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t latest_get_handler(httpd_req_t *req)
{
    live_snapshot_t live;
    xSemaphoreTake(s_live_mutex, portMAX_DELAY);
    live = s_live;
    xSemaphoreGive(s_live_mutex);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "hr", live.hr);
    cJSON_AddNumberToObject(root, "spo2", live.spo2);
    cJSON_AddNumberToObject(root, "to", live.to);
    cJSON_AddNumberToObject(root, "ta", live.ta);
    cJSON_AddNumberToObject(root, "rh1", live.rh1);
    cJSON_AddNumberToObject(root, "rh2", live.rh2);
    cJSON_AddBoolToObject(root, "collecting", live.collecting);
    cJSON_AddNumberToObject(root, "col_sec", live.col_sec);
    cJSON_AddBoolToObject(root, "time_synced", s_time_synced);

    xSemaphoreTake(s_hist_mutex, portMAX_DELAY);
    bool has_result = s_hist_count > 0;
    web_record_t last = {0};
    if (has_result) last = s_hist[(s_hist_count - 1) % HIST_CAP];
    xSemaphoreGive(s_hist_mutex);

    cJSON_AddBoolToObject(root, "has_result", has_result);
    if (has_result) {
        cJSON_AddNumberToObject(root, "g_fast", last.g_fast);
        cJSON_AddNumberToObject(root, "g_pp1h", last.g_pp1h);
        cJSON_AddNumberToObject(root, "g_pp2h", last.g_pp2h);
        cJSON_AddNumberToObject(root, "g_rand", last.g_rand);
    }

    char *json_str = cJSON_PrintUnformatted(root);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json_str, strlen(json_str));
    free(json_str);
    cJSON_Delete(root);
    return ESP_OK;
}

static esp_err_t history_get_handler(httpd_req_t *req)
{
    xSemaphoreTake(s_hist_mutex, portMAX_DELAY);
    uint32_t count = s_hist_count < HIST_CAP ? s_hist_count : HIST_CAP;
    web_record_t snapshot[HIST_CAP];
    uint32_t total = s_hist_count;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t idx = (total - count + i) % HIST_CAP;
        snapshot[i] = s_hist[idx];
    }
    xSemaphoreGive(s_hist_mutex);

    bool    synced = s_time_synced;
    int64_t offset = s_time_offset_s;

    cJSON *arr = cJSON_CreateArray();
    for (uint32_t i = 0; i < count; i++) {
        web_record_t *r = &snapshot[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddNumberToObject(item, "seq", r->seq);
        cJSON_AddNumberToObject(item, "uptime_s", r->uptime_s);
        if (synced) {
            cJSON_AddNumberToObject(item, "epoch_s", (double)((int64_t)r->uptime_s + offset));
        }
        cJSON_AddNumberToObject(item, "hr", r->hr);
        cJSON_AddNumberToObject(item, "spo2", r->spo2);
        cJSON_AddNumberToObject(item, "to", r->to);
        cJSON_AddNumberToObject(item, "ta", r->ta);
        cJSON_AddNumberToObject(item, "rh1", r->rh1);
        cJSON_AddNumberToObject(item, "rh2", r->rh2);
        cJSON_AddNumberToObject(item, "g_fast", r->g_fast);
        cJSON_AddNumberToObject(item, "g_pp1h", r->g_pp1h);
        cJSON_AddNumberToObject(item, "g_pp2h", r->g_pp2h);
        cJSON_AddNumberToObject(item, "g_rand", r->g_rand);
        cJSON_AddItemToArray(arr, item);
    }

    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "time_synced", synced);
    cJSON_AddItemToObject(root, "records", arr);

    char *json_str = cJSON_PrintUnformatted(root);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json_str, strlen(json_str));
    free(json_str);
    cJSON_Delete(root);
    return ESP_OK;
}

static esp_err_t settime_get_handler(httpd_req_t *req)
{
    bool ok = false;
    char query[64];
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) == ESP_OK) {
        char param[32];
        if (httpd_query_key_value(query, "epoch", param, sizeof(param)) == ESP_OK) {
            int64_t epoch = atoll(param);
            if (epoch > 0) {
                int64_t uptime_s = esp_timer_get_time() / 1000000LL;
                s_time_offset_s = epoch - uptime_s;
                s_time_synced   = true;
                ok = true;
                ESP_LOGI(TAG, "[TIME] 对时成功 epoch=%lld offset=%lld",
                         (long long)epoch, (long long)s_time_offset_s);
            }
        }
    }

    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "ok", ok);
    char *json_str = cJSON_PrintUnformatted(root);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json_str, strlen(json_str));
    free(json_str);
    cJSON_Delete(root);
    return ESP_OK;
}

static void start_httpd(void)
{
    httpd_handle_t server = NULL;
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.max_uri_handlers = 5;

    if (httpd_start(&server, &config) != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start 失败");
        return;
    }

    httpd_uri_t root_uri    = { .uri = "/",             .method = HTTP_GET, .handler = root_get_handler };
    httpd_uri_t latest_uri  = { .uri = "/api/latest",   .method = HTTP_GET, .handler = latest_get_handler };
    httpd_uri_t history_uri = { .uri = "/api/history",  .method = HTTP_GET, .handler = history_get_handler };
    httpd_uri_t settime_uri = { .uri = "/api/settime",  .method = HTTP_GET, .handler = settime_get_handler };
    httpd_register_uri_handler(server, &root_uri);
    httpd_register_uri_handler(server, &latest_uri);
    httpd_register_uri_handler(server, &history_uri);
    httpd_register_uri_handler(server, &settime_uri);

    ESP_LOGI(TAG, "HTTP 服务器已启动");
}

void web_ap_start(void)
{
    s_live_mutex = xSemaphoreCreateMutex();
    s_hist_mutex = xSemaphoreCreateMutex();

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = {
        .ap = {
            .ssid           = WIFI_SSID,
            .ssid_len       = strlen(WIFI_SSID),
            .password       = WIFI_PASS,
            .channel        = WIFI_CHANNEL,
            .max_connection = WIFI_MAX_CONN,
            .authmode       = WIFI_AUTH_WPA2_PSK,
        },
    };

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());

    ESP_LOGI(TAG, "SoftAP 已启动：SSID=%s PASS=%s，手机连上后浏览器访问 http://192.168.4.1/",
             WIFI_SSID, WIFI_PASS);

    start_httpd();
}
