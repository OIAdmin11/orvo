# Wyoming satellite (portable: also compiled on Linux by tools/sim).
idf_component_register(
    SRCS "wy_proto.c" "orvo_sat.c"
    INCLUDE_DIRS "include"
    REQUIRES face_core json pthread lwip
)
