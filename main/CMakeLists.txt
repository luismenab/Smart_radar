idf_component_register(SRCS "Smart_radar.c"
                    INCLUDE_DIRS "."
                    REQUIRES nvs_flash esp_wifi esp_event esp_http_server esp_netif driver esp_timer)
