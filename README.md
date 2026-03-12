# Yet another Telnet Serial Bridge

A WiFi-to-serial bridge for ESP32 that allows remote access to UART devices over Telnet with a web-based configuration interface and OTA firmware updates.

## Features

- **Telnet Server** (Port 23) - Full bidirectional serial bridge with RFC 856 binary mode support
- **Web Configuration Interface** - User-friendly web UI for all settings
- **WiFi Scanning** - Select from available networks in the web interface
- **Dual WiFi Modes**
  - Access Point (AP) mode for direct connection
  - Station (STA) mode to connect to existing WiFi networks
  - Automatic fallback to AP mode if STA connection fails
- **OTA Firmware Updates** - Upload new firmware via web interface
- **Persistent Configuration** - Settings saved to NVS flash
- **Status LEDs** - Visual indication of WiFi and connection status
- **Binary Data Support** - Proper IAC escaping for transparent 8-bit data transmission
- **Configurable UART** - Baud rate adjustable from 300 to 921,600 bps

## Hardware Requirements

- **ESP32-x** development board
- **UART Device** to bridge (e.g., serial terminal, microcontroller, sensor)
- **Two LEDs** (optional, for status indication)

### Default Pin Configuration

| Function | GPIO Pin | Description |
|----------|----------|-------------|
| UART TX | GPIO 8 | Serial transmit to device |
| UART RX | GPIO 9 | Serial receive from device |
| WiFi LED | GPIO 11 | WiFi status indicator |
| Connected LED | GPIO 3 | Telnet connection status |

*Pins can be customized via `idf.py menuconfig` under "Serial Bridge Configuration"*

## Building and Flashing

### Prerequisites

- [ESP-IDF v5.4.1](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s3/get-started/) or later
- Python 3.9+

### Build Steps

```bash
# Clone the repository
git clone <repository-url>
cd telnet-serial-bridge

# Set up ESP-IDF environment
. $HOME/esp/esp-idf/export.sh

# Configure (optional)
idf.py menuconfig

# Set target, e.g.:
idf.py set-target esp32-s3

# Build
idf.py build

# Flash and monitor
idf.py flash monitor
```

### First-Time Setup

**Important:** The first flash must include the partition table for OTA support:

```bash
# Erase flash and flash everything
idf.py erase-flash flash monitor
```

## Configuration

### Default Settings

- **Hostname:** `serial-bridge`
- **AP SSID:** `serial-bridge`
- **AP Password:** None (open network)
- **STA SSID:** Empty (AP mode only)
- **UART Baud Rate:** 9,600 bps
- **UART Port:** UART1 (GPIO 8/9)

### Web Interface Configuration

1. **Connect to the ESP32:**
   - In AP mode: Connect to WiFi network `serial-bridge`
   - In STA mode: Device will be on your network

2. **Access the web interface:**
   - Direct IP: `http://192.168.4.1/` (AP mode default)
  - STA mode: use the IP shown in serial logs or your router DHCP lease table

3. **Configure settings:**
  - **Hostname:** Device hostname used in status/configuration
   - **AP Settings:** SSID and password for access point mode
   - **STA Settings:** Connect to existing WiFi (scan available networks)
   - **UART Settings:** Baud rate (300 - 921,600 bps)

4. **Save:** Click "Save Configuration" - settings persist across reboots

### Network Scanning

The web interface includes a network scanner:
- Click "Scan Networks" to see available WiFi networks
- Select from the dropdown or manually enter an SSID
- Networks show signal strength in dBm
- Supports manual entry for hidden networks

## Usage

### Telnet Connection

Once configured and connected to WiFi:

```bash
# Connect via telnet
telnet <ip-address>
```

The telnet server operates in binary mode (RFC 856) with proper IAC byte escaping, allowing transparent transmission of 8-bit binary data including 0xFF bytes.

### Status LEDs

- **WiFi LED (GPIO 11)**
  - **Slow blink:** AP mode active
  - **Solid on:** Connected to WiFi (STA mode)
  - **Off:** WiFi disconnected

- **Connected LED (GPIO 3)**
  - **On:** Telnet client connected
  - **Off:** No active connections

## OTA Updates

Upload new firmware without physical access:

1. Build new firmware: `idf.py build`
2. Navigate to: `http://<ip-address>/ota`
3. Click "Choose File" and select `build/telnet-serial-bridge.bin`
4. Click "Upload"
5. Device automatically reboots with new firmware

### OTA Partition Table

The device uses a dual-OTA partition layout:
- **factory:** Initial boot partition (1 MB)
- **ota_0:** First OTA partition (1 MB)
- **ota_1:** Second OTA partition (1 MB)

## Telnet Protocol Details

### Binary Mode Support

The bridge implements RFC 856 Binary Transmission protocol:
- IAC bytes (0xFF) are escaped as 0xFF 0xFF when sending
- IAC escape sequences are unescaped when receiving
- Enables transparent transmission of binary protocols

### Telnet Options

The server negotiates:
- Binary mode transmission
- Suppression of go-ahead
- Echo mode

## Advanced Configuration

### Customizing via menuconfig

```bash
idf.py menuconfig
```

Navigate to **Serial Bridge Configuration** to modify:
- Default AP SSID/Password
- Default STA SSID/Password  
- Default baud rate
- UART port number (0, 1, or 2)
- GPIO pins for UART and LEDs

### Build Configuration

Key ESP-IDF settings:
- **Target:** ESP32-S3
- **Flash Size:** 4 MB
- **Partition Table:** Two OTA partitions
- **WiFi:** Enabled

## Troubleshooting

### Cannot Connect to AP
- Check SSID and password
- Ensure device is powered on
- LED should be blinking (AP mode)

### Cannot Access Web Interface
- Verify IP address: Check serial monitor for IP
- Ensure device is on same network (STA mode)

### OTA Update Failed
- Error "No OTA partition": Flash was done without partition table
  - Solution: `idf.py erase-flash flash`
- Binary too large: Reduce features or partition size

### WiFi Scan Shows No Networks
- Normal in AP-only mode (temporarily switches to APSTA for scanning)
- Wait a few seconds and try again
- Check WiFi is not congested

### Binary Data Corruption
- Ensure both ends support telnet binary mode
- Verify IAC byte handling in your client
- Test with known-good telnet client (e.g., PuTTY in RAW mode)

## Technical Details

### Software Architecture

- **FreeRTOS Tasks:**
  - WiFi event handler
  - Telnet server (accepts connections)
  - UART → Telnet bridge (per connection)
  - Telnet → UART bridge (per connection)
  
- **Components:**
  - `wifi_manager`: WiFi initialization and scan support
  - `telnet_server`: Telnet protocol and client handling
  - `uart_manager`: UART configuration and I/O
  - `web_server`: HTTP server and configuration UI
  - `ota_handler`: OTA firmware update logic
  - `nvs_manager`: Non-volatile storage for config
  - `led_controller`: Status LED control

### Memory Usage

- **Binary Size:** ~870 KB
- **Free Flash:** ~177 KB (17% free in 1 MB partition)
- **RAM:** Dynamically allocated for telnet connections

### Performance

- **Baud Rates:** 300 - 921,600 bps
- **Max Connections:** 4 simultaneous telnet clients
- **Latency:** <10ms typical (local network)

## License

This project uses ESP-IDF which is licensed under Apache License 2.0.

## Contributing

Contributions welcome! Please ensure:
- Code follows ESP-IDF style guidelines
- New features include documentation
- Testing on ESP32-S3 hardware

## References

- [ESP-IDF Documentation](https://docs.espressif.com/projects/esp-idf/en/latest/)
- [RFC 854 - Telnet Protocol](https://tools.ietf.org/html/rfc854)
- [RFC 856 - Telnet Binary Transmission](https://tools.ietf.org/html/rfc856)
