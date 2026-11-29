# Portable face renderer/animator; also compiled on the desktop by tools/preview.
idf_component_register(
    SRCS "face_render.c" "face_anim.c" "face_sched.c" "can_sprite.c"
    INCLUDE_DIRS "include"
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffast-math)
