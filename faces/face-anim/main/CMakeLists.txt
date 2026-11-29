idf_component_register(
    SRCS "main.c" "display_p4.c" "input.c"
    INCLUDE_DIRS "."
    REQUIRES face_core esp_driver_gpio esp_driver_uart esp_driver_ppa esp_lcd esp_timer esp_mm vfs
)
