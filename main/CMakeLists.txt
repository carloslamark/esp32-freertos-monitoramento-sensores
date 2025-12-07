idf_component_register(SRCS "station_example_main.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_adc log freertos esp_http_client esp_wifi nvs_flash ds18x20 dht onewire esp_idf_lib_helpers)