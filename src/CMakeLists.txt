idf_component_register(SRCS main.c kst_rmt.c panel.c
                       INCLUDE_DIRS .
                       REQUIRES app kst esp_lcd esp_driver_rmt esp_driver_i2c esp_driver_gpio
                                esp_driver_pcnt esp_driver_spi esp_driver_sdspi sdmmc fatfs wear_levelling
                                esp_timer esp_psram hal)
