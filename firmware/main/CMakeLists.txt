idf_component_register(
    SRCS "main.c" "console.c" "diag.c" "display_p4.c" "input.c" "audio_p4.c" "audio_dsp.c" "net.c" "net_wifi.c" "net_link.c" "net_eth.c" "portal.c" "portal_screen.c" "screen_app.c" "scr_cfg.c" "scr_work.c" "scr_api.c" "scr_input.c" "scr_ramble.c" "scr_quiet.c" "scr_timer.c" "scr_weather.c" "photos.c" "music_app.c"
    INCLUDE_DIRS "."
    REQUIRES face_core orvo_sat esp_driver_gpio esp_driver_uart esp_driver_ppa esp_driver_i2s esp_lcd
             esp_timer esp_mm vfs nvs_flash esp_netif esp_event esp_eth esp_wifi pthread esp_http_server esp_app_format json
             screen_ui esp_driver_jpeg fatfs sdmmc esp_driver_sdmmc wear_levelling orvo_music
)

# The setup page / dashboard is stored gzip-compressed and served with Content-Encoding: gzip.
idf_build_get_property(python PYTHON)
set(PORTAL_GZ "${CMAKE_CURRENT_BINARY_DIR}/portal.html.gz")
add_custom_command(OUTPUT "${PORTAL_GZ}"
    COMMAND "${python}" -c "import gzip,sys; d=open(sys.argv[1],'rb').read(); open(sys.argv[2],'wb').write(gzip.compress(d,9,mtime=0))"
            "${CMAKE_CURRENT_SOURCE_DIR}/portal.html" "${PORTAL_GZ}"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/portal.html"
    VERBATIM)
add_custom_target(orvo_portal_gz DEPENDS "${PORTAL_GZ}")
target_add_binary_data(${COMPONENT_LIB} "${PORTAL_GZ}" BINARY DEPENDS orvo_portal_gz)

# Render / voice tasks have 4-8 KB stacks: a big local array must fail the build, not overflow at runtime
# (fw 1.5.1 crashed in Settings that way). Keep big buffers static or on the heap.
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror=frame-larger-than=3072)
