/* PROJETO FINAL: SISTEMAS OPERACIONAIS
   TEMA: Radar de Ré Web com FreeRTOS (ESP32-S3)
   CONCEITOS: Tasks, Queues, Mutexes, Networking (TCP/IP), Web Server
*/

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "nvs_flash.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_http_server.h"

// --- PINOUT (Heltec V3) ---
#define TRIG_PIN 34
#define ECHO_PIN 33
#define LED_PIN  35
#define BUTTON_PIN 0

static const char *TAG = "WEB_RADAR";

// --- OBJETOS DO SO ---
QueueHandle_t xQueueDistance;
SemaphoreHandle_t xSemButton;
SemaphoreHandle_t xMutexData; 

// --- ESTADO DO SISTEMA (MEMÓRIA COMPARTILHADA) ---
float web_distancia = 0.0;
bool web_sistema_ativo = true;

// --- HTML DA PÁGINA (Interface Gráfica Embutida) ---
const char *html_page = "<!DOCTYPE html><html><head>"
"<meta charset='utf-8'><meta name='viewport' content='width=device-width, initial-scale=1'>"
"<title>Heltec RTOS Monitor</title>"
"<style>"
  "body { background-color: #0d1117; color: #c9d1d9; font-family: 'Consolas', 'Courier New', monospace; margin: 0; padding: 20px; display: flex; flex-direction: column; align-items: center; }"
  
  /* CARTÃO PRINCIPAL (RADAR) */
  ".radar-card { background-color: #161b22; width: 100%; max-width: 400px; padding: 30px; border-radius: 12px; border: 1px solid #30363d; text-align: center; margin-bottom: 20px; box-shadow: 0 4px 12px rgba(0,0,0,0.5); }"
  ".radar-title { color: #8b949e; font-size: 0.9rem; text-transform: uppercase; letter-spacing: 2px; margin-bottom: 10px; }"
  ".value-box { font-size: 3.5rem; font-weight: bold; margin: 10px 0; color: #58a6ff; }"
  ".unit { font-size: 1.2rem; color: #8b949e; }"
  
  /* Barra de Progresso */
  ".bar-bg { width: 100%; height: 12px; background-color: #21262d; border-radius: 6px; overflow: hidden; margin: 20px 0; border: 1px solid #30363d; }"
  ".bar-fill { height: 100%; width: 0%; background-color: #238636; transition: width 0.2s, background-color 0.2s; }"
  
  /* Status do Sistema */
  ".sys-status { font-weight: bold; padding: 8px; border-radius: 6px; display: inline-block; width: 100%; box-sizing: border-box; }"
  
  /* GRID DE REQUISITOS (O PULO DO GATO) */
  ".req-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; width: 100%; max-width: 460px; }"
  ".req-card { background-color: #161b22; padding: 15px; border-radius: 8px; border: 1px solid #30363d; font-size: 0.8rem; display: flex; align-items: center; }"
  ".led { height: 10px; width: 10px; background-color: #3fb950; border-radius: 50%; display: inline-block; margin-right: 10px; box-shadow: 0 0 5px #3fb950; animation: blink 2s infinite; }"
  ".req-label { color: #c9d1d9; font-weight: bold; }"
  ".req-detail { display: block; color: #8b949e; font-size: 0.7rem; margin-top: 4px; }"

  /* Classes Dinâmicas */
  ".alert .value-box { color: #ff7b72; }"
  ".alert .bar-fill { background-color: #ff7b72; }"
  ".alert .sys-status { background-color: rgba(255, 123, 114, 0.15); color: #ff7b72; border: 1px solid #ff7b72; }"
  
  ".safe .value-box { color: #3fb950; }"
  ".safe .bar-fill { background-color: #3fb950; }"
  ".safe .sys-status { background-color: rgba(63, 185, 80, 0.15); color: #3fb950; border: 1px solid #3fb950; }"

  ".mute .value-box { color: #8b949e; }"
  ".mute .bar-fill { background-color: #8b949e; }"
  ".mute .sys-status { background-color: #21262d; color: #8b949e; border: 1px solid #8b949e; }"

  "@keyframes blink { 0% { opacity: 0.5; } 50% { opacity: 1; } 100% { opacity: 0.5; } }"
"</style></head>"
"<body>"

  ""
  "<div id='card' class='radar-card safe'>"
    "<div class='radar-title'>Sensor Ultrassônico</div>"
    "<div class='value-box'><span id='dist'>--</span><span class='unit'>cm</span></div>"
    "<div class='bar-bg'><div id='bar' class='bar-fill'></div></div>"
    "<div id='status' class='sys-status'>INICIALIZANDO...</div>"
  "</div>"

  ""
  "<div class='radar-title' style='margin-top: 10px; margin-bottom: 10px;'>Kernel Diagnostics (FreeRTOS)</div>"
  "<div class='req-grid'>"
    "<div class='req-card'>"
      "<span class='led'></span>"
      "<div><div class='req-label'>Concorrência</div><span class='req-detail'>3 Tasks Ativas (Sensor, Ctrl, GUI)</span></div>"
    "</div>"
    "<div class='req-card'>"
      "<span class='led'></span>"
      "<div><div class='req-label'>IPC (Queues)</div><span class='req-detail'>Fluxo Sensor -> Display OK</span></div>"
    "</div>"
    "<div class='req-card'>"
      "<span class='led'></span>"
      "<div><div class='req-label'>Sincronização</div><span class='req-detail'>Semáforo Binário (ISR Botão)</span></div>"
    "</div>"
    "<div class='req-card'>"
      "<span class='led'></span>"
      "<div><div class='req-label'>Exclusão Mútua</div><span class='req-detail'>Mutex Protegendo Serial/Mem</span></div>"
    "</div>"
  "</div>"

  "<script>"
  "setInterval(function(){"
    "fetch('/data').then(r => r.json()).then(json => {"
      "// Atualiza Valores\n"
      "document.getElementById('dist').innerHTML = json.d.toFixed(1);"
      "var card = document.getElementById('card');"
      "var statusDiv = document.getElementById('status');"
      "var bar = document.getElementById('bar');"
      
      "// Barra Lógica\n"
      "var pct = Math.max(0, Math.min(100, (1 - (json.d / 150)) * 100));"
      "bar.style.width = pct + '%';"

      "if(!json.s) {"
        "card.className = 'radar-card mute';"
        "statusDiv.innerHTML = 'INTERRUPÇÃO: MUDO';"
      "} else if(json.d < 15) {"
        "card.className = 'radar-card alert';"
        "statusDiv.innerHTML = '⚠️ ALERTA DE PROXIMIDADE';"
      "} else {"
        "card.className = 'radar-card safe';"
        "statusDiv.innerHTML = 'MONITORAMENTO ATIVO';"
      "}"
    "});"
  "}, 200);"
  "</script>"
"</body></html>";


// --- FUNÇÕES DE HARDWARE (SENSOR) ---
float ler_ultrassonico() {
    gpio_set_level(TRIG_PIN, 0); esp_rom_delay_us(2);
    gpio_set_level(TRIG_PIN, 1); esp_rom_delay_us(10);
    gpio_set_level(TRIG_PIN, 0);
    
    int64_t start = esp_timer_get_time();
    while (gpio_get_level(ECHO_PIN) == 0) if (esp_timer_get_time() - start > 20000) return -1;
    start = esp_timer_get_time();
    while (gpio_get_level(ECHO_PIN) == 1) if (esp_timer_get_time() - start > 20000) return -1;
    return (float)(esp_timer_get_time() - start) * 0.034 / 2.0;
}

void IRAM_ATTR gpio_isr_handler(void* arg) {
    BaseType_t x = pdFALSE;
    xSemaphoreGiveFromISR(xSemButton, &x);
    portYIELD_FROM_ISR(x);
}

// --- HANDLERS DO SERVIDOR WEB ---

// 1. Entrega a página HTML (GET /)
esp_err_t root_get_handler(httpd_req_t *req) {
    httpd_resp_send(req, html_page, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

// 2. Entrega os dados em JSON (GET /data)
esp_err_t data_get_handler(httpd_req_t *req) {
    char json_response[64];
    float d;
    bool s;

    // LEITURA PROTEGIDA (Mutex)
    // O WebServer roda numa task do IDF. Precisamos proteger a leitura.
    if (xSemaphoreTake(xMutexData, pdMS_TO_TICKS(100))) {
        d = web_distancia;
        s = web_sistema_ativo;
        xSemaphoreGive(xMutexData);
    } else {
        d = 0; s = false; 
    }

    snprintf(json_response, sizeof(json_response), "{\"d\":%.2f,\"s\":%d}", d, s);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_send(req, json_response, HTTPD_RESP_USE_STRLEN);
    return ESP_OK;
}

// Inicializa o WebServer
void start_webserver() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    httpd_handle_t server = NULL;
    if (httpd_start(&server, &config) == ESP_OK) {
        httpd_uri_t uri_root = { .uri = "/", .method = HTTP_GET, .handler = root_get_handler };
        httpd_uri_t uri_data = { .uri = "/data", .method = HTTP_GET, .handler = data_get_handler };
        httpd_register_uri_handler(server, &uri_root);
        httpd_register_uri_handler(server, &uri_data);
    }
}

// --- TASKS DO SO ---

void task_sensor(void *pvParameters) {
    float dist;
    gpio_set_direction(TRIG_PIN, GPIO_MODE_OUTPUT);
    gpio_set_direction(ECHO_PIN, GPIO_MODE_INPUT);
    
    while (1) {
        dist = ler_ultrassonico();
        if (dist > 0) xQueueSend(xQueueDistance, &dist, 0);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void task_botao(void *pvParameters) {
    while(1) {
        if (xSemaphoreTake(xSemButton, portMAX_DELAY)) {
            vTaskDelay(pdMS_TO_TICKS(50));
            if (gpio_get_level(BUTTON_PIN) == 0) {
                
                // ESCRITA PROTEGIDA
                if (xSemaphoreTake(xMutexData, portMAX_DELAY)) {
                    web_sistema_ativo = !web_sistema_ativo; 
                    xSemaphoreGive(xMutexData);
                }
            }
        }
    }
}

void task_controlador(void *pvParameters) {
    float dist;
    gpio_reset_pin(LED_PIN); 
    gpio_set_direction(LED_PIN, GPIO_MODE_OUTPUT);

    while (1) {
        if (xQueueReceive(xQueueDistance, &dist, portMAX_DELAY)) {
            
            if (xSemaphoreTake(xMutexData, portMAX_DELAY)) {
                web_distancia = dist;
                xSemaphoreGive(xMutexData); 
            }

            bool ativo = false; 
            
            // Tenta ler o valor real do sistema
            if (xSemaphoreTake(xMutexData, portMAX_DELAY)) {
                ativo = web_sistema_ativo;
                xSemaphoreGive(xMutexData);
            }

            // Agora o 'ativo' é seguro de usar
            if (ativo && dist < 15.0) {
                gpio_set_level(LED_PIN, 1);
            } else {
                gpio_set_level(LED_PIN, 0);
            }
        }
    }
}

// --- SETUP DO WI-FI (Access Point) ---
void wifi_init_softap() {
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    wifi_config_t wifi_config = {
        .ap = {
            .ssid = "RADAR_SO_LUIS",
            .ssid_len = strlen("RADAR_SO_LUIS"),
            .password = "12345678",
            .max_connection = 4,
            .authmode = WIFI_AUTH_WPA_WPA2_PSK
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGI(TAG, "Wi-Fi Iniciado. SSID: RADAR_SO_LUIS Pass: 12345678");
}

void app_main(void) {
    // Inicializa NVS (Necessário para Wi-Fi)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES) { nvs_flash_erase(); nvs_flash_init(); }

    // Cria Objetos SO
    xQueueDistance = xQueueCreate(10, sizeof(float));
    xSemButton = xSemaphoreCreateBinary();
    xMutexData = xSemaphoreCreateMutex();

    // Hardware e Interrupção
    gpio_config_t io_conf = { .intr_type = GPIO_INTR_NEGEDGE, .pin_bit_mask = (1ULL << BUTTON_PIN), .mode = GPIO_MODE_INPUT, .pull_up_en = 1 };
    gpio_config(&io_conf);
    gpio_install_isr_service(0);
    gpio_isr_handler_add(BUTTON_PIN, gpio_isr_handler, NULL);

    // Inicia Rede e Servidor
    wifi_init_softap();
    start_webserver();

    // Inicia Tasks
    xTaskCreate(task_sensor, "Sensor", 2048, NULL, 5, NULL);
    xTaskCreate(task_controlador, "Ctrl", 2048, NULL, 4, NULL);
    xTaskCreate(task_botao, "Botao", 2048, NULL, 6, NULL);
}