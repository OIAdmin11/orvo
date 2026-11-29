# Orvo screen modes (face / photos / calendar / now playing): portable C, also built by tools/screen_sim.
idf_component_register(
    SRCS "sui_gfx.c" "sui_fonts.c" "sui_views.c" "sui_mode.c" "sui_cal.c" "sui_show.c" "sui_compose.c" "sui_music.c"
    INCLUDE_DIRS "include"
    REQUIRES json
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffast-math)
