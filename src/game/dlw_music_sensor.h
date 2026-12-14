#ifndef DLUMA_MUSIC_SENSOR_H
#define DLUMA_MUSIC_SENSOR_H

#include <stdint.h>
#include "../core/dlw_music_sensor_sample.h"
#include "../../sdk/c/dluma_api.h"

#ifdef __cplusplus
extern "C" {
#endif
void dluma_music_sensor_tick(uint64_t now, int exclusive, uint32_t map_generation);
int dluma_music_sensor_sample(uint32_t map_generation, DlumaMusicSensorSample* out);
int dluma_music_sensor_reset(void);
int dluma_music_sensor_lifecycle_enter(void);
void dluma_music_sensor_lifecycle_reset(void);
void dluma_music_sensor_lifecycle_leave(void);
int dluma_music_sensor_begin_close(void);
int dluma_music_sensor_drain_for_close(void);
int dluma_music_sensor_has_sequence(void);
int dluma_music_sensor_command(unsigned int command, unsigned int phase,
    unsigned int fade_out_ms);
void dluma_music_sensor_state(DlumaMusicSequenceStateResult* result);
#ifdef __cplusplus
}
#endif

#endif
