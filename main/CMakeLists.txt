idf_component_register(SRCS "main.c"
                    INCLUDE_DIRS "."
                    REQUIRES esp_psram spi_flash esp_hw_support nvs_flash esp_timer i2c_bus sht30 gy906 max30102 nextion glucose_predict web_ap)