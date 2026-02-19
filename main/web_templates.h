#pragma once

// Common CSS styles for all pages
static const char *common_styles = R"css(
body {
    font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', Roboto, Oxygen, Ubuntu, Cantarell, sans-serif;
    margin: 0;
    padding: 0;
    background-color: #f5f5f5;
}
.header {
    background-color: #2196F3;
    color: white;
    box-shadow: 0 2px 4px rgba(0,0,0,0.1);
}
.header-inner {
    max-width: 600px;
    margin: 0 auto;
    padding: 16px 20px;
    display: flex;
    align-items: center;
    gap: 20px;
}
.header-btn {
    background: none;
    border: none;
    color: white;
    font-size: 24px;
    cursor: pointer;
    padding: 8px;
    width: 40px;
    height: 40px;
    flex-shrink: 0;
}
.header-title {
    flex: 1;
    text-align: center;
    font-size: 18px;
    font-weight: 500;
}
.content {
    padding: 20px;
    max-width: 600px;
    margin: 0 auto;
}
.card {
    background: white;
    border-radius: 8px;
    padding: 20px;
    margin-bottom: 16px;
    box-shadow: 0 1px 3px rgba(0,0,0,0.1);
}
.form-group {
    margin-bottom: 16px;
}
label {
    display: block;
    margin-bottom: 6px;
    font-weight: 500;
    color: #333;
}
input[type="text"], input[type="password"], input[type="number"], select {
    width: 100%;
    padding: 10px;
    box-sizing: border-box;
    border: 1px solid #ddd;
    border-radius: 4px;
    font-size: 16px;
}
.password-wrapper {
    position: relative;
    display: flex;
    align-items: center;
}
.password-wrapper input {
    flex: 1;
    padding-right: 40px;
}
.toggle-password {
    position: absolute;
    right: 10px;
    cursor: pointer;
    user-select: none;
    font-size: 20px;
    color: #666;
}
button {
    background-color: #2196F3;
    color: white;
    padding: 12px 24px;
    border: none;
    border-radius: 4px;
    cursor: pointer;
    font-size: 16px;
    width: 100%;
    font-weight: 500;
}
button:hover {
    background-color: #0b7dda;
}
button:disabled {
    background-color: #ccc;
    cursor: not-allowed;
}
button.success {
    background-color: #4CAF50;
}
button.success:hover {
    background-color: #45a049;
}
button.danger {
    background-color: #f44336;
}
button.danger:hover {
    background-color: #da190b;
}
button.secondary {
    background-color: #757575;
}
button.secondary:hover {
    background-color: #616161;
}
.status-badge {
    display: inline-block;
    padding: 4px 12px;
    border-radius: 12px;
    font-size: 14px;
    font-weight: 500;
}
.status-connected {
    background-color: #c8e6c9;
    color: #2e7d32;
}
.status-disconnected {
    background-color: #ffcdd2;
    color: #c62828;
}
.info-row {
    display: flex;
    justify-content: space-between;
    padding: 10px 0;
    border-bottom: 1px solid #eee;
}
.info-row:last-child {
    border-bottom: none;
}
.info-label {
    color: #666;
    font-weight: 500;
}
.info-value {
    color: #333;
}
small {
    color: #666;
    font-size: 12px;
}
)css";

static const char *home_page_template = R"html(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>%s</title>
    <style>%s</style>
</head>
<body>
    <div class="header">
        <div class="header-inner">
            <button class="header-btn" onclick="location.href='/config'">⚙&#xFE0F;</button>
            <div class="header-title">%s</div>
            <button class="header-btn" onclick="location.href='/ota'">📦</button>
        </div>
    </div>
    <div class="content">
        <div class="card">
            <h2 style="margin-top: 0;">Telnet Connection</h2>
            <div id="connection-status"></div>
            <button id="disconnect-btn" class="danger" onclick="disconnectClient()" style="margin-top: 16px;">Disconnect Client</button>
        </div>
    </div>
    <script>
        function updateStatus() {
            fetch('/api/status')
                .then(response => response.json())
                .then(data => {
                    const statusDiv = document.getElementById('connection-status');
                    const disconnectBtn = document.getElementById('disconnect-btn');
                    
                    if (data.telnet_connected) {
                        statusDiv.innerHTML = '<div class="info-row"><div class="info-label">Status:</div><div><span class="status-badge status-connected">Connected</span></div></div>' +
                                            '<div class="info-row"><div class="info-label">Client IP:</div><div class="info-value">' + data.client_ip + '</div></div>';
                        disconnectBtn.disabled = false;
                    } else {
                        statusDiv.innerHTML = '<div class="info-row"><div class="info-label">Status:</div><div><span class="status-badge status-disconnected">Disconnected</span></div></div>' +
                                            '<div class="info-row"><div class="info-label">Client IP:</div><div class="info-value">—</div></div>';
                        disconnectBtn.disabled = true;
                    }
                })
                .catch(error => {
                    console.error('Error fetching status:', error);
                });
        }
        
        function disconnectClient() {
            if (confirm('Disconnect telnet client?')) {
                fetch('/api/disconnect', { method: 'POST' })
                    .then(() => {
                        setTimeout(updateStatus, 500);
                    });
            }
        }
        
        // Update status every 2 seconds
        updateStatus();
        setInterval(updateStatus, 2000);
    </script>
</body>
</html>
)html";

static const char *config_page_template = R"html(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Configuration - %s</title>
    <style>%s</style>
</head>
<body>
    <div class="header">
        <div class="header-inner">
            <button class="header-btn" onclick="location.href='/'">&larr;</button>
            <div class="header-title">Configuration</div>
            <div style="width: 40px;"></div>
        </div>
    </div>
    <div class="content">
        <form action="/api/config" method="POST">
            <div class="card">
                <h3 style="margin-top: 0;">Network Settings</h3>
                <div class="form-group">
                    <label for="hostname">Hostname:</label>
                    <input type="text" id="hostname" name="hostname" value="%s" maxlength="31" pattern="[a-zA-Z0-9-]+" required>
                    <small>Device hostname used in status and configuration</small>
                </div>
            </div>
            
            <div class="card">
                <h3 style="margin-top: 0;">Access Point</h3>
                <div class="form-group">
                    <label for="ap_ssid">AP SSID:</label>
                    <input type="text" id="ap_ssid" name="ap_ssid" value="%s" maxlength="31" required>
                </div>
                <div class="form-group">
                    <label for="ap_pass">AP Password:</label>
                    <div class="password-wrapper">
                        <input type="password" id="ap_pass" name="ap_pass" value="%s" maxlength="63">
                        <span class="toggle-password" onclick="togglePassword('ap_pass', this)">👁</span>
                    </div>
                    <small>Leave empty for open network</small>
                </div>
            </div>
            
            <div class="card">
                <h3 style="margin-top: 0;">Station Mode</h3>
                <div class="form-group">
                    <label for="sta_ssid">STA SSID:</label>
                    <input type="text" id="sta_ssid" name="sta_ssid" value="%s" maxlength="31" list="networks">
                    <datalist id="networks"></datalist>
                    <small>Leave empty for AP-only mode</small>
                </div>
                <button type="button" class="secondary" onclick="scanNetworks()" style="margin-bottom: 16px;">Scan Networks</button>
                <div id="scan-status" style="font-size: 14px; color: #666;"></div>
                <div class="form-group">
                    <label for="sta_pass">STA Password:</label>
                    <div class="password-wrapper">
                        <input type="password" id="sta_pass" name="sta_pass" value="%s" maxlength="63">
                        <span class="toggle-password" onclick="togglePassword('sta_pass', this)">👁</span>
                    </div>
                </div>
            </div>
            
            <div class="card">
                <h3 style="margin-top: 0;">UART Settings</h3>
                <div class="form-group">
                    <label for="baud_rate">Baud Rate:</label>
                    <input type="number" id="baud_rate" name="baud_rate" value="%u" min="300" max="921600" required>
                </div>
            </div>
            
            <button type="submit" class="success">Save Configuration</button>
        </form>
    </div>
    <script>
        function togglePassword(inputId, icon) {
            const input = document.getElementById(inputId);
            if (input.type === 'password') {
                input.type = 'text';
                icon.textContent = '🔒';
            } else {
                input.type = 'password';
                icon.textContent = '👁';
            }
        }
        
        function scanNetworks() {
            const status = document.getElementById('scan-status');
            const datalist = document.getElementById('networks');
            
            status.textContent = 'Scanning networks...';
            datalist.innerHTML = '';
            
            fetch('/scan')
                .then(response => response.json())
                .then(data => {
                    if (data.networks && data.networks.length > 0) {
                        data.networks.forEach(network => {
                            const option = document.createElement('option');
                            option.value = network.ssid;
                            datalist.appendChild(option);
                        });
                        status.textContent = 'Found ' + data.networks.length + ' network(s)';
                    } else {
                        status.textContent = 'No networks found';
                    }
                })
                .catch(error => {
                    status.textContent = 'Scan failed';
                });
        }
        
        // Auto-scan on load
        window.addEventListener('load', scanNetworks);
    </script>
</body>
</html>
)html";

static const char *ota_page_template = R"html(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>OTA Update - %s</title>
    <style>%s
.progress-container {
    width: 100%%;
    height: 30px;
    background-color: #f0f0f0;
    border-radius: 15px;
    overflow: hidden;
    margin: 16px 0;
}
.progress-bar {
    height: 100%%;
    background-color: #2196F3;
    width: 0%%;
    transition: width 0.3s;
    display: flex;
    align-items: center;
    justify-content: center;
    color: white;
    font-weight: bold;
}
    </style>
</head>
<body>
    <div class="header">
        <div class="header-inner">
            <button class="header-btn" onclick="location.href='/'">&larr;</button>
            <div class="header-title">Firmware Update</div>
            <div style="width: 40px;"></div>
        </div>
    </div>
    <div class="content">
        <div class="card">
            <h3 style="margin-top: 0;">Current Firmware</h3>
            <div class="info-row">
                <div class="info-label">Version:</div>
                <div class="info-value">%s</div>
            </div>
            <div class="info-row">
                <div class="info-label">Git Hash:</div>
                <div class="info-value"><code>%s</code></div>
            </div>
            <div class="info-row">
                <div class="info-label">Build Date:</div>
                <div class="info-value">%s</div>
            </div>
            <div class="info-row">
                <div class="info-label">Build Time:</div>
                <div class="info-value">%s</div>
            </div>
        </div>
        
        <div class="card">
            <h3 style="margin-top: 0;">Upload New Firmware</h3>
            <form id="ota-form" action="/ota/update" method="POST" enctype="multipart/form-data">
                <div class="form-group">
                    <label for="firmware">Select .bin file:</label>
                    <input type="file" id="firmware" name="firmware" accept=".bin" required style="padding: 8px; background: white;">
                </div>
                <div class="progress-container" id="progress-container" style="display: none;">
                    <div class="progress-bar" id="progress-bar">0%%</div>
                </div>
                <div id="status-message" style="margin: 16px 0; font-weight: 500;"></div>
                <button type="submit" class="success">Upload Firmware</button>
            </form>
        </div>
        
        <div class="card">
            <button class="danger" onclick="rebootDevice()">🔄 Reboot Device</button>
        </div>
    </div>
    <script>
        document.getElementById('ota-form').addEventListener('submit', function(e) {
            e.preventDefault();
            
            const formData = new FormData(this);
            const progressContainer = document.getElementById('progress-container');
            const progressBar = document.getElementById('progress-bar');
            const statusMessage = document.getElementById('status-message');
            const submitBtn = this.querySelector('button[type="submit"]');
            
            progressContainer.style.display = 'block';
            submitBtn.disabled = true;
            statusMessage.textContent = 'Uploading firmware...';
            statusMessage.style.color = '#2196F3';
            
            const xhr = new XMLHttpRequest();
            
            xhr.upload.addEventListener('progress', function(e) {
                if (e.lengthComputable) {
                    const percentComplete = Math.round((e.loaded / e.total) * 100);
                    progressBar.style.width = percentComplete + '%%';
                    progressBar.textContent = percentComplete + '%%';
                }
            });
            
            xhr.addEventListener('load', function() {
                if (xhr.status === 200) {
                    progressBar.style.backgroundColor = '#4CAF50';
                    statusMessage.textContent = '✓ Upload successful! Device is rebooting...';
                    statusMessage.style.color = '#4CAF50';
                    setTimeout(function() {
                        alert('Device rebooted. Reconnect to continue.');
                        location.href = '/';
                    }, 3000);
                } else {
                    progressBar.style.backgroundColor = '#f44336';
                    statusMessage.textContent = '✗ Upload failed!';
                    statusMessage.style.color = '#f44336';
                    submitBtn.disabled = false;
                }
            });
            
            xhr.addEventListener('error', function() {
                progressBar.style.backgroundColor = '#f44336';
                statusMessage.textContent = '✗ Upload error!';
                statusMessage.style.color = '#f44336';
                submitBtn.disabled = false;
            });
            
            xhr.open('POST', '/ota/update');
            xhr.send(formData);
        });
        
        function rebootDevice() {
            if (confirm('Reboot the device now?')) {
                fetch('/reboot', { method: 'POST' })
                    .then(() => {
                        alert('Device is rebooting. Wait 10-15 seconds before reconnecting.');
                        location.href = '/';
                    });
            }
        }
    </script>
</body>
</html>
)html";

static const char *success_page = R"html(
<!DOCTYPE html>
<html>
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0">
    <title>Configuration Saved</title>
    <style>
        body { font-family: Arial, sans-serif; margin: 0; padding: 20px; text-align: center; background-color: #f5f5f5; }
        .message { background: white; max-width: 400px; margin: 50px auto; padding: 40px; border-radius: 8px; box-shadow: 0 2px 8px rgba(0,0,0,0.1); }
        .success { color: #4CAF50; font-size: 48px; }
        a { color: #2196F3; text-decoration: none; font-weight: 500; }
    </style>
    <script>
        setTimeout(function() { window.location.href = '/'; }, 2000);
    </script>
</head>
<body>
    <div class="message">
        <div class="success">✓</div>
        <h2>Configuration Saved</h2>
        <p>Redirecting...</p>
        <p><a href="/">Go to Home</a></p>
    </div>
</body>
</html>
)html";
