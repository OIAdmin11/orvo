# Portable face renderer/animator + voice face director; also compiled on the desktop
# by tools/preview and tools/sim.
idf_component_register(
    SRCS "face_render.c" "face_raster.c" "face_anim.c" "face_shapes.c" "face_expr.c" "face_hud.c" "face_sched.c" "can_sprite.c" "face_voice.c" "face_intent_map.c"
    INCLUDE_DIRS "include"
    REQUIRES pthread
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffast-math)

# Render / voice tasks have 4-8 KB stacks: a big local array must fail the build, not overflow at runtime
# (fw 1.5.1 crashed in Settings that way). Keep big buffers static or on the heap.
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror=frame-larger-than=3072)
