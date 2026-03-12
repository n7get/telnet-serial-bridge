#include "telnet_server.h"
#include "uart_manager.h"
#include "esp_log.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstring>

static const char *TAG = "telnet_server";
static const int TELNET_PORT = 23;
static const int BUFFER_SIZE = 1024;

// Telnet protocol commands
#define TELNET_SE   240  // Subnegotiation End
#define TELNET_NOP  241  // No Operation
#define TELNET_DM   242  // Data Mark
#define TELNET_BRK  243  // Break
#define TELNET_IP   244  // Interrupt Process
#define TELNET_AO   245  // Abort Output
#define TELNET_AYT  246  // Are You There
#define TELNET_EC   247  // Erase Character
#define TELNET_EL   248  // Erase Line
#define TELNET_GA   249  // Go Ahead
#define TELNET_SB   250  // Subnegotiation Begin
#define TELNET_WILL 251  // WILL
#define TELNET_WONT 252  // WON'T
#define TELNET_DO   253  // DO
#define TELNET_DONT 254  // DON'T
#define TELNET_IAC  255  // Interpret As Command

// Telnet options (RFC 854 and extensions)
#define TELNET_BINARY       0   // Binary Transmission
#define TELNET_ECHO         1   // Echo
#define TELNET_RECONNECT    2   // Reconnection
#define TELNET_SGA          3   // Suppress Go Ahead
#define TELNET_AMSN         4   // Approx Message Size Negotiation
#define TELNET_STATUS       5   // Status
#define TELNET_TIMING_MARK  6   // Timing Mark
#define TELNET_RCTE         7   // Remote Controlled Trans and Echo
#define TELNET_OLW          8   // Output Line Width
#define TELNET_OPS          9   // Output Page Size
#define TELNET_OCRD         10  // Output CR Disposition
#define TELNET_OHTS         11  // Output Horizontal Tab Stops
#define TELNET_OHTD         12  // Output Horizontal Tab Disposition
#define TELNET_OFD          13  // Output Formfeed Disposition
#define TELNET_OVT          14  // Output Vertical Tabstops
#define TELNET_OVTD         15  // Output Vertical Tab Disposition
#define TELNET_OLFD         16  // Output Linefeed Disposition
#define TELNET_XASCII       17  // Extended ASCII
#define TELNET_LOGOUT       18  // Logout
#define TELNET_BM           19  // Byte Macro
#define TELNET_DET          20  // Data Entry Terminal
#define TELNET_SUPDUP       21  // SUPDUP
#define TELNET_SUPDUP_OUTPUT 22 // SUPDUP Output
#define TELNET_SEND_LOC     23  // Send Location
#define TELNET_TTYPE        24  // Terminal Type
#define TELNET_EOR          25  // End of Record
#define TELNET_TACACS_UID   26  // TACACS User Identification
#define TELNET_OUTPUT_MARK  27  // Output Marking
#define TELNET_TTYLOC       28  // Terminal Location Number
#define TELNET_3270_REGIME  29  // Telnet 3270 Regime
#define TELNET_X3_PAD       30  // X.3 PAD
#define TELNET_WINDOW_SIZE  31  // Window Size (NAWS)
#define TELNET_SPEED        32  // Terminal Speed
#define TELNET_FLOW         33  // Remote Flow Control
#define TELNET_LINEMODE     34  // Linemode
#define TELNET_XDISPLOC     35  // X Display Location
#define TELNET_ENV          36  // Environment Variables
#define TELNET_AUTH         37  // Authentication
#define TELNET_ENCRYPT      38  // Encryption
#define TELNET_NEW_ENV      39  // New Environment
#define TELNET_TN3270E      40  // TN3270E
#define TELNET_CHARSET      42  // CHARSET
#define TELNET_RSP          43  // Telnet Remote Serial Port
#define TELNET_COM_PORT     44  // Com Port Control Option
#define TELNET_KERMIT       47  // KERMIT

static connection_status_callback_t s_connection_callback = nullptr;
static TaskHandle_t s_uart_to_telnet_task_handle = NULL;
static TaskHandle_t s_telnet_to_uart_task_handle = NULL;
static int s_client_sock = -1;
static volatile bool s_should_stop_tasks = false;
static char s_client_ip[16] = {0};
static bool s_is_connected = false;

static void log_buffer(const char *prefix, const uint8_t *data, int length) {
    char *buffer = (char *)malloc(1024);
    if (buffer == nullptr) {
        ESP_LOGW(TAG, "%s: (%d bytes)", prefix, length);
        return;
    }

    int offset = 0;
    offset += snprintf(buffer + offset, 1024 - offset, "%s, (%d bytes): [", prefix, length);

    for (int i = 0; i < length && offset < 1024 - 4; i++) {
        int written = snprintf(buffer + offset, 1024 - offset, "%02X ", data[i]);
        if (written <= 0) {
            break;
        }
        offset += written;
    }

    if (offset < 1024 - 1) {
        snprintf(buffer + offset, 1024 - offset, "]");
    } else {
        buffer[1023] = '\0';
    }

    ESP_LOGI(TAG, "%s", buffer);
    free(buffer);
}

static void uart_to_telnet_task(void *pvParameters) {
    int sock = (int)(intptr_t)pvParameters;
    uint8_t buffer[BUFFER_SIZE];
    uint8_t escaped_buffer[BUFFER_SIZE * 2]; // Worst case: all bytes are 0xFF
    int len;

    ESP_LOGI(TAG, "UART to Telnet task started");

    while (!s_should_stop_tasks) {
        len = uart_manager_read(buffer, BUFFER_SIZE, 20);
        if (len > 0) {
            log_buffer("UART to Telnet", buffer, len);

            // Escape IAC bytes (0xFF) for telnet binary mode
            // In binary mode, 0xFF must be sent as 0xFF 0xFF
            int escaped_len = 0;
            for (int i = 0; i < len; i++) {
                if (buffer[i] == TELNET_IAC) {
                    escaped_buffer[escaped_len++] = TELNET_IAC;
                    escaped_buffer[escaped_len++] = TELNET_IAC;
                } else {
                    escaped_buffer[escaped_len++] = buffer[i];
                }
            }

            int to_write = escaped_len;
            while (to_write > 0 && !s_should_stop_tasks) {
                int written = send(sock, escaped_buffer + (escaped_len - to_write), to_write, 0);
                if (written < 0) {
                    ESP_LOGE(TAG, "Error sending to telnet client: errno %d", errno);
                    goto cleanup;
                }
                to_write -= written;
            }
        }
    }

cleanup:
    ESP_LOGI(TAG, "UART to Telnet task ending");
    s_uart_to_telnet_task_handle = NULL;
    vTaskDelete(NULL);
}

static void log_telnet_option(uint8_t cmd, uint8_t option) {
    const char *cmd_str;
    switch (cmd) {
        case TELNET_SE: cmd_str = "SE"; break;
        case TELNET_NOP: cmd_str = "NOP"; break;
        case TELNET_DM: cmd_str = "DATA-MARK"; break;
        case TELNET_BRK: cmd_str = "BREAK"; break;
        case TELNET_IP: cmd_str = "INTERRUPT-PROCESS"; break;
        case TELNET_AO: cmd_str = "ABORT-OUTPUT"; break;
        case TELNET_AYT: cmd_str = "ARE-YOU-THERE"; break;
        case TELNET_EC: cmd_str = "ERASE-CHAR"; break;
        case TELNET_EL: cmd_str = "ERASE-LINE"; break;
        case TELNET_GA: cmd_str = "GO-AHEAD"; break;
        case TELNET_SB: cmd_str = "SB"; break;
        case TELNET_WILL: cmd_str = "WILL"; break;
        case TELNET_WONT: cmd_str = "WONT"; break;
        case TELNET_DO: cmd_str = "DO"; break;
        case TELNET_DONT: cmd_str = "DONT"; break;
        case TELNET_IAC: cmd_str = "IAC"; break;
        default: cmd_str = "UNKNOWN"; break;
    }

    const char *opt_str;
    switch (option) {
        case TELNET_BINARY: opt_str = "BINARY"; break;
        case TELNET_ECHO: opt_str = "ECHO"; break;
        case TELNET_RECONNECT: opt_str = "RECONNECTION"; break;
        case TELNET_SGA: opt_str = "SUPPRESS-GO-AHEAD"; break;
        case TELNET_AMSN: opt_str = "AMSN"; break;
        case TELNET_STATUS: opt_str = "STATUS"; break;
        case TELNET_TIMING_MARK: opt_str = "TIMING-MARK"; break;
        case TELNET_RCTE: opt_str = "RCTE"; break;
        case TELNET_OLW: opt_str = "OUTPUT-LINE-WIDTH"; break;
        case TELNET_OPS: opt_str = "OUTPUT-PAGE-SIZE"; break;
        case TELNET_OCRD: opt_str = "OUTPUT-CR-DISP"; break;
        case TELNET_OHTS: opt_str = "OUTPUT-HTAB-STOPS"; break;
        case TELNET_OHTD: opt_str = "OUTPUT-HTAB-DISP"; break;
        case TELNET_OFD: opt_str = "OUTPUT-FF-DISP"; break;
        case TELNET_OVT: opt_str = "OUTPUT-VTAB-STOPS"; break;
        case TELNET_OVTD: opt_str = "OUTPUT-VTAB-DISP"; break;
        case TELNET_OLFD: opt_str = "OUTPUT-LF-DISP"; break;
        case TELNET_XASCII: opt_str = "EXTENDED-ASCII"; break;
        case TELNET_LOGOUT: opt_str = "LOGOUT"; break;
        case TELNET_BM: opt_str = "BYTE-MACRO"; break;
        case TELNET_DET: opt_str = "DATA-ENTRY-TERM"; break;
        case TELNET_SUPDUP: opt_str = "SUPDUP"; break;
        case TELNET_SUPDUP_OUTPUT: opt_str = "SUPDUP-OUTPUT"; break;
        case TELNET_SEND_LOC: opt_str = "SEND-LOCATION"; break;
        case TELNET_TTYPE: opt_str = "TERMINAL-TYPE"; break;
        case TELNET_EOR: opt_str = "END-OF-RECORD"; break;
        case TELNET_TACACS_UID: opt_str = "TACACS-UID"; break;
        case TELNET_OUTPUT_MARK: opt_str = "OUTPUT-MARKING"; break;
        case TELNET_TTYLOC: opt_str = "TTY-LOCATION"; break;
        case TELNET_3270_REGIME: opt_str = "3270-REGIME"; break;
        case TELNET_X3_PAD: opt_str = "X3-PAD"; break;
        case TELNET_WINDOW_SIZE: opt_str = "WINDOW-SIZE"; break;
        case TELNET_SPEED: opt_str = "TERMINAL-SPEED"; break;
        case TELNET_FLOW: opt_str = "REMOTE-FLOW-CONTROL"; break;
        case TELNET_LINEMODE: opt_str = "LINEMODE"; break;
        case TELNET_XDISPLOC: opt_str = "X-DISPLAY-LOC"; break;
        case TELNET_ENV: opt_str = "ENVIRONMENT"; break;
        case TELNET_AUTH: opt_str = "AUTHENTICATION"; break;
        case TELNET_ENCRYPT: opt_str = "ENCRYPTION"; break;
        case TELNET_NEW_ENV: opt_str = "NEW-ENVIRONMENT"; break;
        case TELNET_TN3270E: opt_str = "TN3270E"; break;
        case TELNET_CHARSET: opt_str = "CHARSET"; break;
        case TELNET_RSP: opt_str = "REMOTE-SERIAL-PORT"; break;
        case TELNET_COM_PORT: opt_str = "COM-PORT-CONTROL"; break;
        case TELNET_KERMIT: opt_str = "KERMIT"; break;
        default: opt_str = "UNKNOWN"; break;
    }

    ESP_LOGD(TAG, "Telnet: IAC %s %s (%x)", cmd_str, opt_str, option);
}

static void send_telnet_options(int sock) {
    // Batch all telnet options into one buffer for faster negotiation
    uint8_t options[] = {
        // Tell client: Server WILL suppress go-ahead (enables character mode)
        TELNET_IAC, TELNET_WILL, TELNET_SGA,
        
        // Tell client: Server WILL echo - this disables client local echo
        // The server will only echo what comes back from UART
        TELNET_IAC, TELNET_WILL, TELNET_ECHO,
        
        // Tell client: Server WON'T use linemode (enforces character mode)
        TELNET_IAC, TELNET_WONT, TELNET_LINEMODE,
        
        // Request that client suppress go-ahead (character mode)
        TELNET_IAC, TELNET_DO, TELNET_SGA,
        
        // Request that client DON'T use linemode (character mode)
        TELNET_IAC, TELNET_DONT, TELNET_LINEMODE,
        
        // Request binary mode for clean character transmission
        TELNET_IAC, TELNET_DO, TELNET_BINARY,
        
        // Server will use binary mode
        TELNET_IAC, TELNET_WILL, TELNET_BINARY
    };
    
    send(sock, options, sizeof(options), 0);

    ESP_LOGI(TAG, "Negotiated telnet options (character mode, echo disabled)");
}

static void telnet_to_uart_task(void *pvParameters) {
    int sock = (int)(intptr_t)pvParameters;
    uint8_t buffer[BUFFER_SIZE];
    int len;

    ESP_LOGI(TAG, "Telnet to UART task started");

    while (!s_should_stop_tasks) {
        len = recv(sock, buffer, BUFFER_SIZE, 0);
        if (len < 0) {
            ESP_LOGE(TAG, "Error receiving from telnet client: errno %d", errno);
            break;
        } else if (len == 0) {
            ESP_LOGI(TAG, "Telnet client disconnected");
            break;
        } else {
            // Log raw bytes received for debugging
            log_buffer("Telnet to UART", buffer, len);

            // Process telnet protocol and unescape IAC bytes
            int uart_data_len = 0;
            for (int i = 0; i < len; i++) {
                if (buffer[i] == TELNET_IAC) {
                    if (i + 1 < len) {
                        uint8_t next = buffer[i + 1];
                        if (next == TELNET_IAC) {
                            // IAC IAC = escaped data byte 0xFF
                            buffer[uart_data_len++] = TELNET_IAC;
                            i++; // Skip the second IAC
                        } else if (next == TELNET_SB) {
                            // Subnegotiation - skip until IAC SE
                            i++; // Skip SB
                            while (i + 1 < len) {
                                if (buffer[i] == TELNET_IAC && buffer[i + 1] == TELNET_SE) {
                                    i++; // Skip SE
                                    break;
                                }
                                i++;
                            }
                        } else if (next >= TELNET_WILL && next <= TELNET_DONT) {
                            // 3-byte command: IAC WILL/WONT/DO/DONT <option>
                            if (i + 2 < len) {
                                log_telnet_option(next, buffer[i + 2]);
                                i += 2; // Skip command and option
                            } else {
                                // Incomplete command at end of buffer
                                i++; // Skip to end
                            }
                        } else {
                            // 2-byte command: IAC <command>
                            log_telnet_option(next, 0);
                            i++; // Skip command
                        }
                    }
                    // Else: IAC at end of buffer, ignore
                } else {
                    // Regular data byte
                    buffer[uart_data_len++] = buffer[i];
                }
            }

            if (uart_data_len > 0) {
                ESP_LOGD(TAG, "Forwarding %d bytes to UART (processed from %d)", uart_data_len, len);
                int written = uart_manager_write(buffer, uart_data_len);
                if (written != uart_data_len) {
                    ESP_LOGE(TAG, "UART write incomplete: %d/%d bytes", written, uart_data_len);
                }
            } else {
                ESP_LOGD(TAG, "Filtered %d bytes of telnet protocol commands", len);
            }
        }
    }

    ESP_LOGI(TAG, "Telnet to UART task ending");
    s_telnet_to_uart_task_handle = NULL;
    vTaskDelete(NULL);
}

static void handle_client(int client_sock, const char *client_ip) {
    s_client_sock = client_sock;
    s_should_stop_tasks = false;
    s_is_connected = true;
    strncpy(s_client_ip, client_ip, sizeof(s_client_ip) - 1);
    s_client_ip[sizeof(s_client_ip) - 1] = '\0';

    ESP_LOGI(TAG, "Client connected from %s", s_client_ip);

    // Enable TCP keepalive to detect dead connections
    int keepalive = 1;
    int keepidle = 10;   // Start probing after 10 seconds of idle
    int keepintvl = 5;   // Probe every 5 seconds
    int keepcnt = 3;     // Close connection after 3 failed probes

    setsockopt(client_sock, SOL_SOCKET, SO_KEEPALIVE, &keepalive, sizeof(keepalive));
    setsockopt(client_sock, IPPROTO_TCP, TCP_KEEPIDLE, &keepidle, sizeof(keepidle));
    setsockopt(client_sock, IPPROTO_TCP, TCP_KEEPINTVL, &keepintvl, sizeof(keepintvl));
    setsockopt(client_sock, IPPROTO_TCP, TCP_KEEPCNT, &keepcnt, sizeof(keepcnt));

    // Disable Nagle's algorithm for lower latency
    int nodelay = 1;
    setsockopt(client_sock, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));

    ESP_LOGI(TAG, "TCP keepalive enabled (idle=%ds, interval=%ds, count=%d)", keepidle, keepintvl, keepcnt);

    // Send telnet protocol options to disable echo
    send_telnet_options(client_sock);

    if (s_connection_callback) {
        s_connection_callback(true);
    }

    // Create bridge tasks
    xTaskCreate(uart_to_telnet_task, "uart_to_telnet", 8192, (void*)(intptr_t)client_sock, 5, &s_uart_to_telnet_task_handle);
    xTaskCreate(telnet_to_uart_task, "telnet_to_uart", 8192, (void*)(intptr_t)client_sock, 5, &s_telnet_to_uart_task_handle);

    // Wait for one of the tasks to exit (indicating disconnect or error)
    // Then signal both tasks to stop
    while (s_uart_to_telnet_task_handle != NULL && s_telnet_to_uart_task_handle != NULL) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    ESP_LOGI(TAG, "Client disconnected, cleaning up");

    // Signal tasks to stop
    s_should_stop_tasks = true;

    // Wait for both tasks to complete
    while (s_uart_to_telnet_task_handle != NULL || s_telnet_to_uart_task_handle != NULL) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    close(client_sock);
    s_client_sock = -1;
    s_is_connected = false;
    s_client_ip[0] = '\0';

    if (s_connection_callback) {
        s_connection_callback(false);
    }
}

void telnet_server_task(void *pvParameters) {
    int listen_sock = -1;
    int client_sock = -1;
    struct sockaddr_in server_addr;
    struct sockaddr_in client_addr;
    socklen_t client_addr_len = sizeof(client_addr);

    ESP_LOGI(TAG, "Starting telnet server on port %d", TELNET_PORT);

    // Create socket
    listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (listen_sock < 0) {
        ESP_LOGE(TAG, "Unable to create socket: errno %d", errno);
        vTaskDelete(NULL);
        return;
    }

    // Set socket options
    int opt = 1;
    setsockopt(listen_sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    // Bind socket
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    server_addr.sin_port = htons(TELNET_PORT);

    int err = bind(listen_sock, (struct sockaddr *)&server_addr, sizeof(server_addr));
    if (err != 0) {
        ESP_LOGE(TAG, "Socket unable to bind: errno %d", errno);
        close(listen_sock);
        vTaskDelete(NULL);
        return;
    }

    // Listen
    err = listen(listen_sock, 1);
    if (err != 0) {
        ESP_LOGE(TAG, "Error occurred during listen: errno %d", errno);
        close(listen_sock);
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "Telnet server listening on port %d", TELNET_PORT);

    while (1) {
        ESP_LOGI(TAG, "Waiting for telnet client connection...");

        client_sock = accept(listen_sock, (struct sockaddr *)&client_addr, &client_addr_len);
        if (client_sock < 0) {
            ESP_LOGE(TAG, "Unable to accept connection: errno %d", errno);
            continue;
        }

        char client_ip_str[16];
        strncpy(client_ip_str, inet_ntoa(client_addr.sin_addr), sizeof(client_ip_str) - 1);
        client_ip_str[sizeof(client_ip_str) - 1] = '\0';

        ESP_LOGI(TAG, "Accepted connection from %s:%d",
                 client_ip_str, ntohs(client_addr.sin_port));

        // Handle client (blocking until client disconnects)
        handle_client(client_sock, client_ip_str);
    }

    close(listen_sock);
    vTaskDelete(NULL);
}

esp_err_t telnet_server_init(connection_status_callback_t callback) {
    s_connection_callback = callback;

    xTaskCreate(telnet_server_task, "telnet_server", 8192, NULL, 5, NULL);

    ESP_LOGI(TAG, "Telnet server initialized");
    return ESP_OK;
}

bool telnet_server_is_connected(void) {
    return s_is_connected;
}

const char* telnet_server_get_client_ip(void) {
    return s_is_connected ? s_client_ip : "";
}

void telnet_server_disconnect_client(void) {
    if (s_is_connected && s_client_sock >= 0) {
        ESP_LOGI(TAG, "Disconnecting client...");
        s_should_stop_tasks = true;
        shutdown(s_client_sock, SHUT_RDWR);
    }
}
