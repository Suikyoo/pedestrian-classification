#include "dns_catchall.h"

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

static const char *TAG = "dns";
#define PORTAL_IP 0xC0A80401u /* 192.168.4.1 */

/* Builds the reply in place and returns its length, or 0 if the packet is not a query we can answer. */
static size_t make_reply(uint8_t *buf, size_t len, size_t cap)
{
    if (len < 12 || (buf[2] & 0x80) != 0) { /* too short, or already a response */
        return 0;
    }
    if (buf[4] != 0 || buf[5] != 1) { /* exactly one question */
        return 0;
    }
    size_t i = 12;
    while (i < len && buf[i] != 0) {
        i += (size_t)buf[i] + 1;
    }
    if (i + 5 > len) {
        return 0;
    }
    size_t qend = i + 5; /* NUL + QTYPE + QCLASS */
    uint16_t qtype = (uint16_t)(buf[i + 1] << 8 | buf[i + 2]);

    buf[2] = 0x81; /* QR, RD */
    buf[3] = 0x80; /* RA, NOERROR */
    buf[6] = buf[7] = buf[8] = buf[9] = buf[10] = buf[11] = 0;
    if (qtype != 1 || qend + 16 > cap) { /* only A records get an answer; others get an empty NOERROR */
        return qend;
    }
    buf[7] = 1; /* one answer */
    uint8_t *a = buf + qend;
    a[0] = 0xC0; a[1] = 0x0C;       /* name: pointer to the question */
    a[2] = 0; a[3] = 1;             /* type A */
    a[4] = 0; a[5] = 1;             /* class IN */
    a[6] = a[7] = a[8] = 0;
    a[9] = 60; /* TTL */
    a[10] = 0; a[11] = 4;
    a[12] = (uint8_t)(PORTAL_IP >> 24);
    a[13] = (uint8_t)(PORTAL_IP >> 16);
    a[14] = (uint8_t)(PORTAL_IP >> 8);
    a[15] = (uint8_t)PORTAL_IP;
    return qend + 16;
}

static void dns_task(void *arg)
{
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(53), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (sock < 0 || bind(sock, (struct sockaddr *)&addr, sizeof addr) != 0) {
        ESP_LOGE(TAG, "cannot bind UDP port 53");
        if (sock >= 0) {
            close(sock);
        }
        vTaskDelete(NULL);
        return;
    }
    uint8_t buf[300];
    for (;;) {
        struct sockaddr_in from;
        socklen_t flen = sizeof from;
        int n = recvfrom(sock, buf, sizeof buf - 16, 0, (struct sockaddr *)&from, &flen);
        if (n <= 0) {
            vTaskDelay(pdMS_TO_TICKS(100)); /* do not spin if the socket keeps failing */
            continue;
        }
        size_t out = make_reply(buf, (size_t)n, sizeof buf);
        if (out > 0) {
            sendto(sock, buf, out, 0, (struct sockaddr *)&from, flen);
        }
    }
}

esp_err_t dns_catchall_start(void)
{
    return xTaskCreate(dns_task, "dns", 3072, NULL, 4, NULL) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
