# Wyoming satellite (portable: also compiled on Linux by tools/sim).
idf_component_register(
    SRCS "wy_proto.c" "orvo_sat.c" "sat_send.c" "sat_audio.c" "sat_vad.c" "sat_events.c" "sat_timer.c" "sat_server.c"
    INCLUDE_DIRS "include"
    REQUIRES face_core json pthread lwip
)

# Render / voice tasks have 4-8 KB stacks: a big local array must fail the build, not overflow at runtime
# (fw 1.5.1 crashed in Settings that way). Keep big buffers static or on the heap.
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror=frame-larger-than=3072)
