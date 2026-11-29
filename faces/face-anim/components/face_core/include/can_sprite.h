#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
extern const int CAN_SPRITE_W, CAN_SPRITE_H;
extern const float CAN_SPRITE_ANCHOR_X, CAN_SPRITE_ANCHOR_Y;   // rotation pivot (can centre)
extern const float CAN_SPRITE_HOLE_X, CAN_SPRITE_HOLE_Y;       // straw hole, sprite coords
extern const uint16_t CAN_SPRITE_RGB565[];
extern const uint8_t CAN_SPRITE_A8[];
#ifdef __cplusplus
}
#endif
