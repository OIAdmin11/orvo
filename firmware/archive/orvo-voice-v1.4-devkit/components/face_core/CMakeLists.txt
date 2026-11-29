# Portable face renderer/animator + voice face director; also compiled on the desktop
# by tools/preview and tools/sim.
idf_component_register(
    SRCS "face_render.c" "face_anim.c" "face_sched.c" "can_sprite.c" "face_voice.c" "face_intent_map.c"
    INCLUDE_DIRS "include"
    REQUIRES pthread
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffast-math)
