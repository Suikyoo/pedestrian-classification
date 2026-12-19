#include "provision.h"

#include <string.h>

#include "cJSON.h"
#include "core/netcfg.h"
#include "core/setup_ap.h"
#include "dns_catchall.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "led.h"
#include "netcfg_store.h"
#include "sdkconfig.h"

static const char *TAG = "provision";

#define IDLE_TIMEOUT_US (10LL * 60 * 1000 * 1000)
#define TEST_TIMEOUT_US (20LL * 1000 * 1000)
#define RESTART_DELAY_US (6LL * 1000 * 1000)
#define BODY_MAX 640
#define SCAN_MAX 20

extern const char portal_html_start[] asm("_binary_portal_html_start");

typedef enum { ST_IDLE, ST_TESTING, ST_OK, ST_FAIL } state_t;

/* s_state, s_msg and s_pending are used by the httpd task, the event loop and the esp_timer task:
 * every access goes through s_lock. */
static SemaphoreHandle_t s_lock;
static state_t s_state = ST_IDLE;
static char s_msg[112];
static netcfg_t s_pending;
static char s_ap_ssid[SETUP_AP_SSID_SIZE];
static volatile int64_t s_last_activity_us;
static esp_timer_handle_t s_test_timer, s_restart_timer, s_idle_timer;

/* Scan results. A scan takes the radio off the setup network's channel for a few seconds, which can drop the
 * phone, so it runs in its own task and /scan only ever reads this cache. Guarded by s_lock. */
typedef struct {
    char ssid[33];
    int8_t rssi;
    bool secure;
} scan_net_t;
static scan_net_t s_nets[SCAN_MAX];
static int s_net_count;
static bool s_scanning;
static bool s_scan_failed;

static void touch(void)
{
    s_last_activity_us = esp_timer_get_time();
}

static void restart_cb(void *arg)
{
    esp_restart();
}

static void restart_in(int64_t us)
{
    esp_timer_stop(s_restart_timer);
    esp_timer_start_once(s_restart_timer, (uint64_t)us);
}

static state_t get_state(char *msg, size_t cap)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    state_t st = s_state;
    if (msg != NULL) {
        strlcpy(msg, s_msg, cap);
    }
    xSemaphoreGive(s_lock);
    return st;
}

/* Ends a running test with `to`. Only a test in progress can end, so a late event cannot overwrite a result. */
static bool finish_test(state_t to, const char *msg)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool moved = s_state == ST_TESTING;
    if (moved) {
        s_state = to;
        strlcpy(s_msg, msg, sizeof s_msg);
    }
    xSemaphoreGive(s_lock);
    if (moved) {
        esp_timer_stop(s_test_timer);
    }
    return moved;
}

static void fail(const char *msg)
{
    finish_test(ST_FAIL, msg);
}

static const char *reason_text(int reason, char *buf, size_t n)
{
    switch (reason) {
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_MIC_FAILURE:
        return "Wrong password for this network.";
    case WIFI_REASON_NO_AP_FOUND:
        return "Network not found. It must be 2.4 GHz and in range of the device.";
    case WIFI_REASON_ASSOC_FAIL:
    case WIFI_REASON_AUTH_EXPIRE:
        return "The network refused the connection.";
    default:
        snprintf(buf, n, "Could not connect to the network (reason %d).", reason);
        return buf;
    }
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED && get_state(NULL, 0) == ST_TESTING) {
        const wifi_event_sta_disconnected_t *e = data;
        if (e->reason == WIFI_REASON_ASSOC_LEAVE) {
            return; /* from our own esp_wifi_disconnect() before the test */
        }
        char buf[64];
        ESP_LOGW(TAG, "test connection failed, reason %d", e->reason);
        fail(reason_text(e->reason, buf, sizeof buf));
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP && get_state(NULL, 0) == ST_TESTING) {
        netcfg_t pending;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        pending = s_pending;
        xSemaphoreGive(s_lock);
        if (netcfg_store_save(&pending) != ESP_OK) {
            fail("Connected, but saving the settings failed.");
            return;
        }
        if (finish_test(ST_OK, "Connected and saved.")) {
            ESP_LOGI(TAG, "credentials for \"%s\" saved; restarting", pending.wifi_ssid);
            restart_in(RESTART_DELAY_US);
        }
    }
}

static void test_timeout_cb(void *arg)
{
    if (get_state(NULL, 0) == ST_TESTING) {
        esp_wifi_disconnect();
        fail("No response from the network (timed out).");
    }
}

static void idle_cb(void *arg)
{
    state_t st = get_state(NULL, 0);
    if (st != ST_OK && st != ST_TESTING && esp_timer_get_time() - s_last_activity_us > IDLE_TIMEOUT_US) {
        ESP_LOGW(TAG, "no activity for 10 minutes: restarting");
        esp_restart();
    }
}

/* ---- HTTP ---- */

static esp_err_t send_json(httpd_req_t *req, const char *status, cJSON *obj)
{
    char *txt = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (txt == NULL) {
        return httpd_resp_send_500(req);
    }
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send(req, txt, HTTPD_RESP_USE_STRLEN);
    cJSON_free(txt);
    return err;
}

static esp_err_t send_error(httpd_req_t *req, const char *status, const char *msg)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "error", msg);
    return send_json(req, status, o);
}

static esp_err_t h_root(httpd_req_t *req)
{
    touch();
    httpd_resp_set_type(req, "text/html");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, portal_html_start, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t h_info(httpd_req_t *req)
{
    touch();
    netcfg_t cur;
    netcfg_store_get(&cur);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "name", s_ap_ssid);
    cJSON_AddStringToObject(o, "saved_ssid", netcfg_store_has_credentials() ? cur.wifi_ssid : "");
    cJSON_AddStringToObject(o, "mqtt_uri", cur.mqtt_uri); /* never the Wi-Fi password */
    return send_json(req, "200 OK", o);
}

/* /status is not "activity": the page polls it only while a test is running, which has its own
 * timeout. The 404 redirect below is likewise not activity, because phones probe it on their own. */
static esp_err_t h_status(httpd_req_t *req)
{
    static const char *const NAMES[] = {[ST_IDLE] = "idle", [ST_TESTING] = "testing", [ST_OK] = "ok", [ST_FAIL] = "fail"};
    char msg[sizeof s_msg];
    state_t st = get_state(msg, sizeof msg);
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "state", NAMES[st]);
    cJSON_AddStringToObject(o, "message", msg);
    return send_json(req, "200 OK", o);
}

static void scan_task(void *arg)
{
    wifi_scan_config_t sc = {0};
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    scan_net_t found[SCAN_MAX];
    int count = 0;
    if (err == ESP_OK) {
        uint16_t n = 0;
        esp_wifi_scan_get_ap_num(&n);
        if (n > 40) {
            n = 40;
        }
        wifi_ap_record_t *recs = calloc(n ? n : 1, sizeof *recs);
        if (recs != NULL && esp_wifi_scan_get_ap_records(&n, recs) == ESP_OK) {
            for (uint16_t i = 0; i < n && count < SCAN_MAX; i++) { /* sorted by signal, strongest first */
                const char *ssid = (const char *)recs[i].ssid;
                bool dup = ssid[0] == '\0';
                for (int j = 0; j < count && !dup; j++) {
                    dup = strcmp(found[j].ssid, ssid) == 0;
                }
                if (!dup) {
                    strlcpy(found[count].ssid, ssid, sizeof found[count].ssid);
                    found[count].rssi = recs[i].rssi;
                    found[count].secure = recs[i].authmode != WIFI_AUTH_OPEN;
                    count++;
                }
            }
        } else {
            err = ESP_FAIL;
        }
        free(recs);
    } else {
        ESP_LOGW(TAG, "scan failed: %s", esp_err_to_name(err));
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (err == ESP_OK) {
        memcpy(s_nets, found, sizeof found);
        s_net_count = count;
    }
    s_scan_failed = err != ESP_OK;
    s_scanning = false;
    xSemaphoreGive(s_lock);
    vTaskDelete(NULL);
}

/* Starts a background scan unless one is running or a connection test owns the radio. */
static void scan_kick(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool start = !s_scanning && s_state != ST_TESTING;
    if (start) {
        s_scanning = true;
    }
    xSemaphoreGive(s_lock);
    if (start && xTaskCreate(scan_task, "prov_scan", 6144, NULL, 4, NULL) != pdPASS) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_scanning = false;
        s_scan_failed = true;
        xSemaphoreGive(s_lock);
    }
}

/* Never waits for the radio: returns the cached list and whether a scan is still running. */
static esp_err_t h_scan(httpd_req_t *req)
{
    touch();
    cJSON *o = cJSON_CreateObject();
    cJSON *arr = cJSON_AddArrayToObject(o, "networks");
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < s_net_count; i++) {
        cJSON *e = cJSON_CreateObject();
        cJSON_AddStringToObject(e, "ssid", s_nets[i].ssid);
        cJSON_AddNumberToObject(e, "rssi", s_nets[i].rssi);
        cJSON_AddBoolToObject(e, "secure", s_nets[i].secure);
        cJSON_AddItemToArray(arr, e);
    }
    cJSON_AddBoolToObject(o, "scanning", s_scanning);
    cJSON_AddBoolToObject(o, "failed", s_scan_failed);
    xSemaphoreGive(s_lock);
    return send_json(req, "200 OK", o);
}

static esp_err_t h_rescan(httpd_req_t *req)
{
    touch();
    scan_kick();
    return h_scan(req);
}

static int read_body(httpd_req_t *req, char *buf, size_t cap)
{
    if (req->content_len == 0 || req->content_len >= cap) {
        return -1;
    }
    size_t got = 0;
    while (got < req->content_len) {
        int r = httpd_req_recv(req, buf + got, req->content_len - got);
        if (r <= 0) {
            return -1;
        }
        got += (size_t)r;
    }
    buf[got] = '\0';
    return (int)got;
}

static void copy_field(const cJSON *j, const char *key, char *dst, size_t cap)
{
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(j, key);
    if (cJSON_IsString(v) && v->valuestring != NULL && strlen(v->valuestring) < cap) {
        strlcpy(dst, v->valuestring, cap);
    } else {
        dst[0] = '\0';
    }
}

static esp_err_t h_connect(httpd_req_t *req)
{
    touch();
    char body[BODY_MAX];
    if (read_body(req, body, sizeof body) < 0) {
        return send_error(req, "400 Bad Request", "Request body missing or too large.");
    }
    cJSON *j = cJSON_Parse(body);
    if (j == NULL) {
        return send_error(req, "400 Bad Request", "Request is not valid JSON.");
    }
    netcfg_t n;
    memset(&n, 0, sizeof n);
    copy_field(j, "ssid", n.wifi_ssid, sizeof n.wifi_ssid);
    copy_field(j, "password", n.wifi_pass, sizeof n.wifi_pass);
    copy_field(j, "mqtt_uri", n.mqtt_uri, sizeof n.mqtt_uri);
    cJSON_Delete(j);
    netcfg_status_t st = netcfg_check(&n);
    if (st != NETCFG_OK) {
        return send_error(req, "400 Bad Request", netcfg_err_str(st));
    }

    /* Check and claim in one step so two requests cannot both start a test. */
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool busy = s_state == ST_TESTING || s_state == ST_OK;
    if (!busy) {
        s_pending = n;
        s_msg[0] = '\0';
        s_state = ST_TESTING;
    }
    xSemaphoreGive(s_lock);
    if (busy) {
        return send_error(req, "409 Conflict", "Already connecting.");
    }
    esp_wifi_scan_stop(); /* a scan in progress would block the connection */
    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(150));
    wifi_config_t wc = {0};
    strlcpy((char *)wc.sta.ssid, n.wifi_ssid, sizeof wc.sta.ssid);
    strlcpy((char *)wc.sta.password, n.wifi_pass, sizeof wc.sta.password);
    wc.sta.threshold.authmode = n.wifi_pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_timer_stop(s_test_timer);
    esp_timer_start_once(s_test_timer, TEST_TIMEOUT_US);
    ESP_LOGI(TAG, "testing connection to \"%s\"", n.wifi_ssid);
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        fail("The Wi-Fi radio could not start the test.");
    }
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "state", "testing");
    return send_json(req, "202 Accepted", o);
}

static esp_err_t h_forget(httpd_req_t *req)
{
    touch();
    if (netcfg_store_clear() != ESP_OK) {
        return send_error(req, "500 Internal Server Error", "Could not erase the saved network.");
    }
    ESP_LOGI(TAG, "saved network forgotten; restarting");
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "state", "forgotten");
    esp_err_t err = send_json(req, "200 OK", o);
    restart_in(1500 * 1000);
    return err;
}

/* Anything else (captive-portal probes such as /generate_204 or /hotspot-detect.html) goes to the portal. */
static esp_err_t h_redirect(httpd_req_t *req, httpd_err_code_t err)
{
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
    return httpd_resp_send(req, "", 0);
}

static void start_http(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.max_uri_handlers = 8;
    cfg.lru_purge_enable = true;
    httpd_handle_t srv;
    ESP_ERROR_CHECK(httpd_start(&srv, &cfg));
    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = h_root},
        {.uri = "/info", .method = HTTP_GET, .handler = h_info},
        {.uri = "/scan", .method = HTTP_GET, .handler = h_scan},
        {.uri = "/rescan", .method = HTTP_POST, .handler = h_rescan},
        {.uri = "/status", .method = HTTP_GET, .handler = h_status},
        {.uri = "/connect", .method = HTTP_POST, .handler = h_connect},
        {.uri = "/forget", .method = HTTP_POST, .handler = h_forget},
    };
    for (size_t i = 0; i < sizeof uris / sizeof uris[0]; i++) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(srv, &uris[i]));
    }
    ESP_ERROR_CHECK(httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, h_redirect));
}

void provision_run(void)
{
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_efuse_mac_get_default(mac));
    char pw[SETUP_AP_PASSWORD_SIZE];
    setup_ap_ssid(mac, s_ap_ssid);
    setup_ap_password(mac, CONFIG_SETUP_AP_SALT, pw);

    const esp_timer_create_args_t t1 = {.callback = test_timeout_cb, .name = "prov_test"};
    const esp_timer_create_args_t t2 = {.callback = restart_cb, .name = "prov_restart"};
    const esp_timer_create_args_t t3 = {.callback = idle_cb, .name = "prov_idle"};
    s_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(esp_timer_create(&t1, &s_test_timer));
    ESP_ERROR_CHECK(esp_timer_create(&t2, &s_restart_timer));
    ESP_ERROR_CHECK(esp_timer_create(&t3, &s_idle_timer));

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));

    wifi_config_t ap = {0};
    strlcpy((char *)ap.ap.ssid, s_ap_ssid, sizeof ap.ap.ssid);
    ap.ap.ssid_len = (uint8_t)strlen(s_ap_ssid);
    strlcpy((char *)ap.ap.password, pw, sizeof ap.ap.password);
    ap.ap.authmode = WIFI_AUTH_WPA2_PSK;
    ap.ap.max_connection = 4;
    ap.ap.channel = 1;
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap));
    ESP_ERROR_CHECK(esp_wifi_start());

    scan_kick(); /* first list is ready by the time someone has joined and opened the page */
    ESP_ERROR_CHECK(dns_catchall_start());
    start_http();
    touch();
    ESP_ERROR_CHECK(esp_timer_start_periodic(s_idle_timer, 5 * 1000 * 1000));
    led_setup_on(LED_SETUP_PROVISIONING);

    ESP_LOGI(TAG, "Provisioning Mode: join Wi-Fi \"%s\", open http://192.168.4.1/ (device MAC "
                  "%02x%02x%02x%02x%02x%02x; password label: tools/setup_password.py)",
             s_ap_ssid, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    for (;;) {
        vTaskDelay(portMAX_DELAY);
    }
}
