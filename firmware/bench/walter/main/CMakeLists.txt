idf_component_register(SRCS "main.c" "swd.c" "lte.c" "router.c" "cloud.c" INCLUDE_DIRS "../../common"
    PRIV_REQUIRES esp_driver_uart esp_driver_gpio esp_driver_usb_serial_jtag esp_timer lwip esp_netif nvs_flash json tcp_transport mbedtls)
