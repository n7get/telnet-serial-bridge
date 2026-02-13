#include "ota_handler.h"
#include "esp_ota_ops.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstring>
#include <inttypes.h>

static const char *TAG = "ota_handler";
static int s_ota_progress = 0;

static const char *ota_upload_page = R"html(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>OTA Update</title>
    <style>
        body { font-family: Arial, sans-serif; max-width: 600px; margin: 50px auto; padding: 20px; }
        h1 { color: #333; }
        .upload-form { margin: 20px 0; }
        input[type="file"] { margin: 10px 0; }
        button { background-color: #4CAF50; color: white; padding: 10px 20px; border: none;
                 border-radius: 4px; cursor: pointer; font-size: 16px; }
        button:hover { background-color: #45a049; }
        .progress { width: 100%%; height: 30px; background-color: #f0f0f0; border-radius: 5px;
                    margin: 20px 0; display: none; }
        .progress-bar { height: 100%%; background-color: #4CAF50; border-radius: 5px;
                        text-align: center; line-height: 30px; color: white; width: 0%%; }
        .info { background-color: #e7f3fe; padding: 10px; border-left: 4px solid #2196F3; margin-bottom: 20px; }
        .warning { background-color: #fff3cd; padding: 10px; border-left: 4px solid #ffc107; margin-top: 20px; }
        .status { margin-top: 20px; font-weight: bold; }
        #backLink { display: none; margin-top: 20px; }
    </style>
    <script>
        function uploadFirmware() {
            var fileInput = document.getElementById('firmwareFile');
            var file = fileInput.files[0];
            
            if (!file) {
                alert('Please select a firmware file');
                return;
            }

            if (!file.name.endsWith('.bin')) {
                alert('Please select a .bin file');
                return;
            }

            var progressDiv = document.getElementById('progress');
            var progressBar = document.getElementById('progressBar');
            var statusDiv = document.getElementById('status');
            var uploadBtn = document.getElementById('uploadBtn');
            var backLink = document.getElementById('backLink');

            progressDiv.style.display = 'block';
            uploadBtn.disabled = true;
            statusDiv.textContent = 'Uploading firmware...';

            var xhr = new XMLHttpRequest();

            xhr.upload.addEventListener('progress', function(e) {
                if (e.lengthComputable) {
                    var percentComplete = (e.loaded / e.total) * 100;
                    progressBar.style.width = percentComplete + '%%';
                    progressBar.textContent = Math.round(percentComplete) + '%%';
                }
            });

            xhr.addEventListener('load', function() {
                if (xhr.status === 200) {
                    progressBar.style.width = '100%%';
                    progressBar.textContent = '100%%';
                    statusDiv.textContent = 'Update successful! Device will reboot in 3 seconds...';
                    statusDiv.style.color = 'green';
                } else {
                    statusDiv.textContent = 'Update failed: ' + xhr.responseText;
                    statusDiv.style.color = 'red';
                    uploadBtn.disabled = false;
                    backLink.style.display = 'block';
                }
            });

            xhr.addEventListener('error', function() {
                statusDiv.textContent = 'Upload error occurred';
                statusDiv.style.color = 'red';
                uploadBtn.disabled = false;
                backLink.style.display = 'block';
            });

            xhr.open('POST', '/ota/update', true);
            xhr.send(file);
        }
    </script>
</head>
<body>
    <h1>OTA Firmware Update</h1>

    <div class="info">
        Upload a new firmware binary (.bin file) to update your device over-the-air.
    </div>

    <div class="upload-form">
        <input type="file" id="firmwareFile" accept=".bin" />
        <br>
        <button id="uploadBtn" onclick="uploadFirmware()">Upload Firmware</button>
    </div>

    <div id="progress" class="progress">
        <div id="progressBar" class="progress-bar">0%%</div>
    </div>

    <div id="status" class="status"></div>

    <div id="backLink">
        <a href="/">Back to Configuration</a>
    </div>

    <div class="warning">
        <strong>Warning:</strong> Do not power off the device during the update process!
    </div>
</body>
</html>
)html";

esp_err_t ota_handler_init() {
    ESP_LOGI(TAG, "OTA handler initialized");
    s_ota_progress = 0;
    return ESP_OK;
}

static esp_err_t ota_upload_handler(httpd_req_t *req) {
    esp_ota_handle_t ota_handle;
    const esp_partition_t *update_partition = NULL;
    esp_err_t err;
    char buf[1024];
    int remaining = req->content_len;
    int received = 0;

    ESP_LOGI(TAG, "Starting OTA update, content length: %d", remaining);

    // Get the next update partition
    update_partition = esp_ota_get_next_update_partition(NULL);
    if (update_partition == NULL) {
        ESP_LOGE(TAG, "No OTA partition found");
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No OTA partition");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Writing to partition subtype %d at offset 0x%" PRIx32,
             update_partition->subtype, update_partition->address);

    // Begin OTA
    err = esp_ota_begin(update_partition, OTA_SIZE_UNKNOWN, &ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA begin failed");
        return ESP_FAIL;
    }

    s_ota_progress = 0;

    // Receive and write firmware data
    while (remaining > 0) {
        int recv_len = httpd_req_recv(req, buf, (remaining > sizeof(buf)) ? sizeof(buf) : remaining);
        if (recv_len < 0) {
            if (recv_len == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            ESP_LOGE(TAG, "Error receiving OTA data");
            esp_ota_abort(ota_handle);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Receive error");
            return ESP_FAIL;
        }

        err = esp_ota_write(ota_handle, (const void *)buf, recv_len);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "esp_ota_write failed: %s", esp_err_to_name(err));
            esp_ota_abort(ota_handle);
            httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Write error");
            return ESP_FAIL;
        }

        received += recv_len;
        remaining -= recv_len;
        s_ota_progress = (received * 100) / req->content_len;

        if (s_ota_progress % 10 == 0) {
            ESP_LOGI(TAG, "OTA progress: %d%%", s_ota_progress);
        }
    }

    ESP_LOGI(TAG, "OTA write completed");

    // End OTA
    err = esp_ota_end(ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_end failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA end failed");
        return ESP_FAIL;
    }

    // Set boot partition
    err = esp_ota_set_boot_partition(update_partition);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_set_boot_partition failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Set boot partition failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "OTA update successful, preparing to restart...");

    httpd_resp_sendstr(req, "OTA Update successful! Rebooting...");

    // Reboot after a short delay
    vTaskDelay(pdMS_TO_TICKS(3000));
    esp_restart();

    return ESP_OK;
}

static esp_err_t ota_page_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html");
    httpd_resp_send(req, ota_upload_page, strlen(ota_upload_page));
    return ESP_OK;
}

esp_err_t ota_handler_register(httpd_handle_t server) {
    if (server == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // Register OTA page
    httpd_uri_t ota_page_uri = {
        .uri       = "/ota",
        .method    = HTTP_GET,
        .handler   = ota_page_handler,
        .user_ctx  = NULL
    };
    httpd_register_uri_handler(server, &ota_page_uri);

    // Register OTA upload handler
    httpd_uri_t ota_upload_uri = {
        .uri       = "/ota/update",
        .method    = HTTP_POST,
        .handler   = ota_upload_handler,
        .user_ctx  = NULL
    };
    httpd_register_uri_handler(server, &ota_upload_uri);

    ESP_LOGI(TAG, "OTA handlers registered");
    return ESP_OK;
}

int ota_handler_get_progress() {
    return s_ota_progress;
}
