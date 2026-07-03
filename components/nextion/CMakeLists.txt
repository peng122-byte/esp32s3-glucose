idf_component_register(SRCS "nextion.c"
                       INCLUDE_DIRS "include"
                       REQUIRES driver esp_driver_uart freertos)
