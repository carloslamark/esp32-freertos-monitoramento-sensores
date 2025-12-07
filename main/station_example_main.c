#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_http_client.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

// Bibliotecas dos sensores Digitais
#include <ds18x20.h> 
#include <dht.h> 

/* --- IMPORTANTE: Incluir o arquivo gerado pelo menuconfig --- */
#include "sdkconfig.h" 

/* --- Configurações --- */
#define WIFI_SSID           CONFIG_WIFI_SSID
#define WIFI_PASS           CONFIG_WIFI_PASSWORD
#define API_URL             CONFIG_API_URL

// DEFINIÇÃO DOS PINOS (HARDWARE)
#define PIN_DS18B20         4   // Digital (OneWire)
#define PIN_DHT22           5   // Digital (Single Wire)
#define PIN_MAXBOTIX        ADC_CHANNEL_4 // GPIO 32
#define PIN_LM35            ADC_CHANNEL_5 // GPIO 33
#define PIN_LDR             ADC_CHANNEL_6 // GPIO 34

#define READ_INTERMS    5000 
#define MAX_SENSORS         8
#define QUEUE_SIZE          5

static const char *TAG = "SUPER_SENSOR";

// Estrutura para guardar TODOS os dados
typedef struct {
    float ldr;      // Atributo 1
    float lm35;     // Atributo 2
    float dht_temp; // Atributo 3
    float ds18b20;  // Atributo 4
    float maxbotix; // Atributo 5
    float dht_hum;  // Atributo 6
} SensorData;

static QueueHandle_t sensor_queue;
static bool wifi_connected = false;

// Variáveis Globais ADC
adc_oneshot_unit_handle_t adc_handle;
adc_cali_handle_t adc_cali_handle = NULL;

// ================= 1. HAL (HARDWARE ABSTRACTION) =================

// Inicializa ADC com Calibração Line Fitting (ESP32 Original)
void init_adc() {
    adc_oneshot_unit_init_cfg_t init_config = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config, &adc_handle));

    // Configura canais com atenuação 11dB (leitura até ~3.1V)
    adc_oneshot_chan_cfg_t config = {
        .bitwidth = ADC_BITWIDTH_DEFAULT,
        .atten = ADC_ATTEN_DB_12,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, PIN_MAXBOTIX, &config));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, PIN_LM35, &config));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, PIN_LDR, &config));

    // Calibração
    adc_cali_line_fitting_config_t cali_config = {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    adc_cali_create_scheme_line_fitting(&cali_config, &adc_cali_handle);
}

// Função auxiliar para ler milivolts
int read_adc_mv(adc_channel_t channel) {
    int raw, voltage;
    ESP_ERROR_CHECK(adc_oneshot_read(adc_handle, channel, &raw));
    
    // Correção de zona cega (Se raw for 0, voltagem é 0)
    if (raw == 0) return 0;

    if (adc_cali_handle) {
        ESP_ERROR_CHECK(adc_cali_raw_to_voltage(adc_cali_handle, raw, &voltage));
        return voltage;
    }
    return raw * 3300 / 4095;
}

// ================= 2. NETWORK LAYER (HTTP) =================

void send_to_server(SensorData data) {
    char json_payload[512]; // Buffer grande para caber tudo

    // Formato solicitado: atributos de 1 a 6 como strings
    // Atrib1: LDR (mV)
    // Atrib2: LM35 (ºC)
    // Atrib3: DHT22 Temp (ºC)
    // Atrib4: DS18B20 Temp (ºC)
    // Atrib5: MaxBotix (cm)
    // Atrib6: DHT22 Humidade (%)
    
    sprintf(json_payload, 
            "{\"ldr\":\"%.0f mV\",\"lm35\":\"%.2f ºC\",\"dht_temp\":\"%.2f ºC\",\"ds18b20\":\"%.2f ºC\",\"maxbotix\":\"%.2f cm\",\"dht_hum\":\"%.2f %%\"}",
            data.ldr, 
            data.lm35, 
            data.dht_temp, 
            data.ds18b20, 
            data.maxbotix,
            data.dht_hum);

    esp_http_client_config_t config = {
        .url = API_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 5000,
    };

    esp_http_client_handle_t client = esp_http_client_init(&config);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_post_field(client, json_payload, strlen(json_payload));

    esp_err_t err = esp_http_client_perform(client);

    if (err == ESP_OK) {
        ESP_LOGI("HTTP", "Enviado! Status: %d | Payload: %s", 
                 esp_http_client_get_status_code(client), json_payload);
    } else {
        ESP_LOGE("HTTP", "Erro de envio: %s", esp_err_to_name(err));
    }
    esp_http_client_cleanup(client);
}

void http_sender_task(void *arg) {
    SensorData received_data;
    while (true) {
        if (xQueueReceive(sensor_queue, &received_data, portMAX_DELAY)) {
            if (wifi_connected) {
                send_to_server(received_data);
            } else {
                ESP_LOGW("NET", "Sem WiFi. Dados ignorados.");
            }
        }
    }
}

// ================= 3. SENSOR LAYER (LEITURA) =================

void sensor_reading_task(void *pvParameter) {
    // 1. Inicia Hardware
    init_adc();
    
    // Config DS18B20
    gpio_set_pull_mode(PIN_DS18B20, GPIO_PULLUP_ONLY);
    onewire_addr_t ds_addr[1];
    size_t ds_count = 0;

    // Config DHT22 (AM2302) - Desliga pullup interno pois vc tem o externo de 10k
    gpio_set_pull_mode(PIN_DHT22, GPIO_FLOATING);

    // Espera sensores estabilizarem
    vTaskDelay(pdMS_TO_TICKS(2000));

    SensorData data;
    float dht_t, dht_h;

    // Scan inicial do DS18B20
    ds18x20_scan_devices(PIN_DS18B20, ds_addr, 1, &ds_count);
    if(ds_count > 0) ESP_LOGI("SENSOR", "DS18B20 encontrado!");

    while (true) {
        // --- A. ANALÓGICOS ---
        // LDR
        data.ldr = (float)read_adc_mv(PIN_LDR);

        // LM35 (10mV por grau)
        data.lm35 = read_adc_mv(PIN_LM35) / 10.0;

        // MaxBotix (6.44mV por polegada -> cm)
        int max_mv = read_adc_mv(PIN_MAXBOTIX);
        if (max_mv > 0) {
            data.maxbotix = (max_mv / 6.44) * 2.54;
        } else {
            data.maxbotix = 0.0;
        }

        // --- B. DIGITAIS ---
        
        // DS18B20
        if (ds_count == 0) ds18x20_scan_devices(PIN_DS18B20, ds_addr, 1, &ds_count);
        if (ds_count > 0) {
            ds18x20_measure(PIN_DS18B20, DS18X20_ANY, true);
            vTaskDelay(pdMS_TO_TICKS(800)); // Delay de conversão
            ds18x20_read_temperature(PIN_DS18B20, ds_addr[0], &data.ds18b20);
        } else {
            data.ds18b20 = 0.0;
        }

        // DHT22 (AM2302)
        // Usamos AM2301 pois é o driver compatível na lib
        if (dht_read_float_data(DHT_TYPE_AM2301, PIN_DHT22, &dht_h, &dht_t) == ESP_OK) {
            data.dht_temp = dht_t;
            data.dht_hum  = dht_h;
        } else {
            // Em caso de erro, mantém o último valor ou zera (optei por zerar para debug)
            data.dht_temp = 0.0;
            data.dht_hum  = 0.0;
            ESP_LOGW("SENSOR", "Falha leitura DHT22");
        }

        // --- LOG E ENVIO ---
        ESP_LOGI("LEITURA", "\nLDR: %.0fmV\nLM35: %.2fC\nDHT: %.2fC / %.1f%%\nDS18: %.2fC\nMax: %.1fcm",
                 data.ldr, data.lm35, data.dht_temp, data.dht_hum, data.ds18b20, data.maxbotix);

        xQueueSend(sensor_queue, &data, pdMS_TO_TICKS(100));
        vTaskDelay(pdMS_TO_TICKS(READ_INTERMS));
    }
}

// ================= 4. INFRAESTRUTURA =================

static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                               int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_connected = false;
        esp_wifi_connect();
        ESP_LOGI("WIFI", "Tentando reconectar...");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        wifi_connected = true;
        ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
        ESP_LOGI("WIFI", "Conectado! IP: " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

void wifi_init(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
      ESP_ERROR_CHECK(nvs_flash_erase());
      ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL);
    esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL);

    wifi_config_t wifi_config = {
        .sta = {
            .ssid = WIFI_SSID,
            .password = WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    esp_wifi_start();
}

void app_main(void) {
    wifi_init();
    
    // Cria a fila do tamanho da STRUCT
    sensor_queue = xQueueCreate(QUEUE_SIZE, sizeof(SensorData));

    // Aumentei a pilha (Stack) para garantir que caiba toda a lógica dos sensores
    xTaskCreate(sensor_reading_task, "SensorTask", 4096, NULL, 5, NULL);
    xTaskCreate(http_sender_task, "HttpTask", 8192, NULL, 4, NULL);
}