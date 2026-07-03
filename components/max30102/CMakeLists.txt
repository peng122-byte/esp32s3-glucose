idf_component_register(SRCS "max30102.c" "spo2_algorithm.c"
                       INCLUDE_DIRS "include"
                       REQUIRES i2c_bus esp_driver_i2c esp_driver_gpio freertos)
