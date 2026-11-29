# Orvo as a music player for the home music server (Sendspin protocol via sendspin-cpp).
# orvo_music_dsp.c is portable C (also built by tools/screen_sim for its tests).
idf_component_register(
    SRCS "orvo_music.cpp" "orvo_music_dsp.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES sendspin__sendspin-cpp espressif__mdns nvs_flash esp_timer freertos log
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2)
