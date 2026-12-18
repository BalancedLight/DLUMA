#ifndef DLUMA_ENCOUNTER_CLOSE_H
#define DLUMA_ENCOUNTER_CLOSE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Called from the serialized gameplay frame after the final image. The
 * modal dialog keeps gameplay paused until the orderly close is posted. */
int dluma_encounter_close(unsigned int generation);

#ifdef __cplusplus
}
#endif
#endif
