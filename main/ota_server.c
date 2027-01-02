#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "ota_server.h"
#include "ui.h"
#include "web_presets.h"
#include "wifi.h"

static const char *TAG = "ota";

#define OTA_BUF_SIZE    4096
#define MAX_RECV_RETRY  5

static const char PAGE_HEAD[] =
    "<!DOCTYPE html><html><head><meta name=viewport content='width=device-width'>"
    "<title>T-Display-S3 OTA</title></head>"
    "<body style='font-family:sans-serif;max-width:480px;margin:2em auto'>"
    "<h2>T-Display-S3 firmware update</h2><p>Running version: <b>";

static const char PAGE_TAIL[] =
    "</b></p>"
    "<p><input type=file id=f accept='.bin'></p>"
    "<p><input type=password id=p placeholder='OTA password'></p>"
    "<p><button onclick='up()'>Upload</button></p>"
    "<progress id=g max=100 value=0 style='width:100%'></progress><p id=s></p>"
    "<script>"
    "function up(){var f=document.getElementById('f').files[0];"
    "if(!f){alert('Choose a .bin file');return;}"
    "var s=document.getElementById('s'),x=new XMLHttpRequest();"
    "x.open('POST','/update');"
    "x.setRequestHeader('X-OTA-Password',document.getElementById('p').value);"
    "x.setRequestHeader('Content-Type','application/octet-stream');"
    "x.upload.onprogress=function(e){if(e.lengthComputable)"
    "document.getElementById('g').value=e.loaded*100/e.total;};"
    "x.onload=function(){s.textContent=x.status+': '+x.responseText;};"
    "x.onerror=function(){s.textContent='Upload failed';};"
    "s.textContent='Uploading...';x.send(f);}"
    "</script><p><a href='/presets'>Edit MIDI presets</a></p></body></html>";

static esp_err_t index_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send_chunk(req, PAGE_HEAD, HTTPD_RESP_USE_STRLEN);
    httpd_resp_send_chunk(req, esp_app_get_description()->version, HTTPD_RESP_USE_STRLEN);
    httpd_resp_send_chunk(req, PAGE_TAIL, HTTPD_RESP_USE_STRLEN);
    return httpd_resp_send_chunk(req, NULL, 0);
}

bool ota_server_password_ok(httpd_req_t *req)
{
    const char *expected = wifi_ota_password();   /* setup screen, else menuconfig */
    if (expected[0] == '\0') {
        return true; /* no password configured */
    }
    char given[65] = {0};
    if (httpd_req_get_hdr_value_str(req, "X-OTA-Password", given, sizeof(given)) != ESP_OK) {
        return false;
    }
    return strcmp(given, expected) == 0;
}

static esp_err_t send_error(httpd_req_t *req, const char *status, const char *msg)
{
    ESP_LOGE(TAG, "%s", msg);
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, msg);
}

static esp_err_t update_post(httpd_req_t *req)
{
    if (!ota_server_password_ok(req)) {
        return send_error(req, "401 Unauthorized", "Wrong or missing OTA password\n");
    }

    const esp_partition_t *part = esp_ota_get_next_update_partition(NULL);
    if (!part) {
        return send_error(req, "500 Internal Server Error", "No OTA partition available\n");
    }
    if (req->content_len == 0 || req->content_len > part->size) {
        return send_error(req, "400 Bad Request", "Missing or oversized firmware image\n");
    }

    ESP_LOGI(TAG, "Receiving %u bytes into partition '%s'", (unsigned)req->content_len, part->label);
    esp_ota_handle_t ota = 0;
    esp_err_t err = esp_ota_begin(part, OTA_WITH_SEQUENTIAL_WRITES, &ota);
    if (err != ESP_OK) {
        return send_error(req, "500 Internal Server Error", "esp_ota_begin failed\n");
    }

    char *buf = malloc(OTA_BUF_SIZE);
    if (!buf) {
        esp_ota_abort(ota);
        return send_error(req, "500 Internal Server Error", "Out of memory\n");
    }

    ui_set_status("Updating 0%%");
    ui_set_progress(0);

    size_t remaining = req->content_len;
    int retries = 0, last_pct = 0;
    const char *fail = NULL;

    while (remaining > 0) {
        int n = httpd_req_recv(req, buf, remaining < OTA_BUF_SIZE ? remaining : OTA_BUF_SIZE);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++retries <= MAX_RECV_RETRY) {
            continue;
        }
        if (n <= 0) {
            fail = "Connection error while receiving firmware\n";
            break;
        }
        retries = 0;
        if (esp_ota_write(ota, buf, n) != ESP_OK) {
            fail = "Flash write failed (is this a valid ESP32-S3 app image?)\n";
            break;
        }
        remaining -= n;

        int pct = (int)((req->content_len - remaining) * 100 / req->content_len);
        if (pct >= last_pct + 5) {
            last_pct = pct;
            ui_set_status("Updating %d%%", pct);
            ui_set_progress(pct);
        }
    }
    free(buf);

    if (!fail) {
        err = esp_ota_end(ota);
        if (err == ESP_ERR_OTA_VALIDATE_FAILED) {
            fail = "Image validation failed - file is corrupt or not an app image\n";
        } else if (err != ESP_OK) {
            fail = "esp_ota_end failed\n";
        } else if (esp_ota_set_boot_partition(part) != ESP_OK) {
            fail = "Could not set boot partition\n";
        }
    } else {
        esp_ota_abort(ota);
    }

    if (fail) {
        ui_set_progress(-1);
        ui_set_status("Update failed");
        return send_error(req, "500 Internal Server Error", fail);
    }

    ESP_LOGI(TAG, "Update written, rebooting");
    ui_set_status("Rebooting...");
    httpd_resp_sendstr(req, "Update OK - rebooting\n");
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
    return ESP_OK;
}

void ota_server_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.stack_size = 8192;
    cfg.recv_wait_timeout = 10;
    cfg.max_uri_handlers = 8;
    cfg.uri_match_fn = httpd_uri_match_wildcard;      /* for /presets/slotNN.txt */

    httpd_handle_t server = NULL;
    ESP_ERROR_CHECK(httpd_start(&server, &cfg));

    const httpd_uri_t index_uri = {.uri = "/", .method = HTTP_GET, .handler = index_get};
    const httpd_uri_t update_uri = {.uri = "/update", .method = HTTP_POST, .handler = update_post};
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &index_uri));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &update_uri));
    web_presets_register(server);
    ESP_LOGI(TAG, "OTA server started on port %d", cfg.server_port);
}
