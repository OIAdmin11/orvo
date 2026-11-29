# Orvo screen modes (face / photos / calendar / now playing): portable C, also built by tools/screen_sim.
idf_component_register(
    SRC_DIRS "."   # every sui_*.c here (the view modules are split by topic, max 400 lines each)
    INCLUDE_DIRS "include"
    REQUIRES json
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O2 -ffast-math)

# Render / voice tasks have 4-8 KB stacks: a big local array must fail the build, not overflow at runtime
# (fw 1.5.1 crashed in Settings that way). Keep big buffers static or on the heap.
target_compile_options(${COMPONENT_LIB} PRIVATE -Werror=frame-larger-than=3072)
