#ifndef DLUMA_MUSIC_SENSOR_SAMPLE_H
#define DLUMA_MUSIC_SENSOR_SAMPLE_H

#include <stdint.h>

typedef enum DlumaMusicSensorReason {
    DLUMA_SENSOR_NONE, DLUMA_SENSOR_IDLE, DLUMA_SENSOR_ACTIVE,
    DLUMA_SENSOR_API_OWNER, DLUMA_SENSOR_SELECTOR_PENDING, DLUMA_SENSOR_STOCK_BLOCKED,
    DLUMA_SENSOR_AMBIENT_PENDING, DLUMA_SENSOR_MAIN_UNAVAILABLE,
    DLUMA_SENSOR_MANAGER_UNAVAILABLE, DLUMA_SENSOR_TRANSITION_PENDING,
    DLUMA_SENSOR_SEQUENCE_FAILED, DLUMA_SENSOR_REASON_COUNT
} DlumaMusicSensorReason;

typedef struct DlumaMusicSensorSample {
    uint32_t struct_size, map_generation, reason, phase, playback, main_probe_attempts;
    char selected_preset[128], sequence_preset[128], cue[128];
} DlumaMusicSensorSample;

#endif
