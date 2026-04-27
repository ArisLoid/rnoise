#ifndef __RNNOISE_H__
#define __RNNOISE_H__

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define RNNOISE_SAMPLE_RATE 48000
#define RNNOISE_FRAME_SIZE 480

typedef struct DenoiseState DenoiseState;

DenoiseState* rnnoise_create(void* model);
void rnnoise_destroy(DenoiseState* st);
int rnnoise_process_frame(DenoiseState* st, float* out, const float* in);
void rnnoise_set_param(DenoiseState* st, int param, float value);
float rnnoise_get_param(DenoiseState* st, int param);

#define RNNOISE_PARAM_MAX_ATTENUATION 0
#define RNNOISE_PARAM_NOISE_THRESHOLD 1
#define RNNOISE_PARAM_VAD_THRESHOLD 2

#ifdef __cplusplus
}
#endif

#endif
