#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "ota_server.h"
#include "presets.h"
#include "web_presets.h"

static const char *TAG = "web_presets";

static const char PAGE[] =
    "<!DOCTYPE html><html><head><meta name=viewport content='width=device-width'>"
    "<title>MIDI presets</title></head>"
    "<body style='font-family:sans-serif;max-width:640px;margin:2em auto'>"
    "<h2>MIDI controller presets</h2>"
    "<p>Slot <select id=n onchange='ld()'></select> "
    "<button onclick='ld()'>Reload</button> "
    "<button onclick='dl()'>Download</button></p>"
    "<textarea id=t rows=22 spellcheck=false "
    "style='width:100%;font-family:monospace;font-size:14px'></textarea>"
    "<p><input type=password id=p placeholder='OTA password'> "
    "<button onclick='sv()'>Save to device</button></p>"
    "<p id=s></p>"
    "<p><a href='/'>Firmware update page</a></p>"
    "<script>"
    "var n=document.getElementById('n'),t=document.getElementById('t'),"
    "p=document.getElementById('p'),s=document.getElementById('s');"
    "for(var i=1;i<=32;i++){var o=document.createElement('option');o.value=i;o.text=i;n.add(o);}"
    "p.value=localStorage.getItem('otapw')||'';"
    "function u(){return '/presets/slot'+('0'+n.value).slice(-2)+'.txt';}"
    "function ld(){s.textContent='Loading...';fetch(u()).then(function(r){return r.text().then("
    "function(x){if(!r.ok)throw x;t.value=x;s.textContent='Loaded slot '+n.value;});})"
    ".catch(function(e){s.textContent='Error: '+e;});}"
    "function sv(){localStorage.setItem('otapw',p.value);s.textContent='Saving...';"
    "fetch(u(),{method:'PUT',headers:{'X-OTA-Password':p.value,'Content-Type':'text/plain'},body:t.value})"
    ".then(function(r){return r.text().then(function(x){s.textContent=(r.ok?'':'Error: ')+x;});})"
    ".catch(function(e){s.textContent='Error: '+e;});}"
    "function dl(){var a=document.createElement('a');a.href=URL.createObjectURL("
    "new Blob([t.value],{type:'text/plain'}));a.download=u().split('/').pop();a.click();}"
    "ld();"
    "</script></body></html>";

static esp_err_t send_text(httpd_req_t *req, const char *status, const char *msg)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/plain");
    return httpd_resp_sendstr(req, msg);
}

/* "/presets/slot07.txt" -> 6, or -1 */
static int slot_from_uri(const char *uri)
{
    int n;
    char tail[8] = {0};
    if (sscanf(uri, "/presets/slot%2d%7s", &n, tail) != 2 || strcmp(tail, ".txt") != 0 ||
        n < 1 || n > NUM_SLOTS) {
        return -1;
    }
    return n - 1;
}

static esp_err_t page_get(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, PAGE, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t slot_get(httpd_req_t *req)
{
    int slot = slot_from_uri(req->uri);
    if (slot < 0) {
        return send_text(req, "404 Not Found", "No such slot file (use slot01.txt - slot32.txt)\n");
    }
    char *buf = malloc(PRESETS_TEXT_MAX);
    if (!buf) {
        return send_text(req, "500 Internal Server Error", "Out of memory\n");
    }
    int n = presets_read_text(slot, buf, PRESETS_TEXT_MAX);
    esp_err_t r;
    if (n < 0) {
        r = send_text(req, "404 Not Found", "Slot file not found\n");
    } else {
        httpd_resp_set_type(req, "text/plain");
        r = httpd_resp_send(req, buf, n);
    }
    free(buf);
    return r;
}

static esp_err_t slot_put(httpd_req_t *req)
{
    int slot = slot_from_uri(req->uri);
    if (slot < 0) {
        return send_text(req, "404 Not Found", "No such slot file (use slot01.txt - slot32.txt)\n");
    }
    if (!ota_server_password_ok(req)) {
        return send_text(req, "403 Forbidden", "Wrong or missing password\n");
    }
    if (req->content_len == 0 || req->content_len >= PRESETS_TEXT_MAX) {
        return send_text(req, "400 Bad Request", "File is empty or too large\n");
    }
    char *buf = malloc(req->content_len + 1);
    if (!buf) {
        return send_text(req, "500 Internal Server Error", "Out of memory\n");
    }
    size_t got = 0;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, buf + got, req->content_len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (n <= 0) {
            free(buf);
            return ESP_FAIL;
        }
        got += n;
    }
    buf[got] = 0;

    char err[96], msg[128];
    esp_err_t r;
    if (presets_write_text(slot, buf, err, sizeof(err))) {
        snprintf(msg, sizeof(msg), "Saved slot %d\n", slot + 1);
        r = send_text(req, "200 OK", msg);
    } else {
        snprintf(msg, sizeof(msg), "Not saved - %s\n", err);
        ESP_LOGW(TAG, "Slot %d upload rejected: %s", slot + 1, err);
        r = send_text(req, "400 Bad Request", msg);
    }
    free(buf);
    return r;
}

void web_presets_register(httpd_handle_t server)
{
    const httpd_uri_t page = {.uri = "/presets", .method = HTTP_GET, .handler = page_get};
    const httpd_uri_t get = {.uri = "/presets/*", .method = HTTP_GET, .handler = slot_get};
    const httpd_uri_t put = {.uri = "/presets/*", .method = HTTP_PUT, .handler = slot_put};
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &page));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &get));
    ESP_ERROR_CHECK(httpd_register_uri_handler(server, &put));
}
