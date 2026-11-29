# Orvo as a music player for the home music server (Sendspin protocol via sendspin-cpp).
# orvo_music_dsp.c is portable C (also built by tools/screen_sim for its tests).
idf_component_register(
    SRCS "orvo_music.cpp" "music_listeners.cpp" "music_task.cpp" "orvo_music_dsp.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES sendspin__sendspin-cpp espressif__mdns nvs_flash esp_timer freertos log
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2)

# Render / voice tasks have 4-8 KB stacks: a big local array must fail the build, not overflow at runtime
# (fw 1.5.1 crashed in Settings that way). Keep big buffers static or on the heap.
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror=frame-larger-than=3072)
