#include "rnnoise.h"
#include <cmath>
#include <cstring>
#include <complex>

#ifdef _WIN32
#include <malloc.h>
#else
#include <stdlib.h>
#endif

#define FFT_SIZE 512
#define HOP_SIZE 120
#define FRAME_SIZE 480
#define NUM_BANDS 22

typedef std::complex<float> Complex;

struct DenoiseState {
    float sampleRate;
    float maxAttenuation;
    float noiseThreshold;
    float vadThreshold;
    
    int fftSize;
    int hopSize;
    
    float* analysisWindow;
    float* synthesisWindow;
    Complex* fftBuffer;
    float* lastPhase;
    float* magPrev;
    float* noiseEstimate;
    float* noiseFloor;
    float* noiseSlope;
    float* priorSnr;
    float* postSnr;
    float* gain;
    float* inputBuffer;
    float* outputBuffer;
    float* overlapBuffer;
    
    int inputBufferPos;
    int outputBufferPos;
    int overlapBufferPos;
    
    float vadProbability;
    float lastVadProbability;
    int silenceFrames;
    
    float* bandGains;
    int* bandStart;
    int* bandEnd;
    float* bandCenterFreq;
    
    float* noiseProfile;
    int noiseProfileFrames;
    bool isLearningNoise;
    
    float attackTime;
    float releaseTime;
    float attackCoeff;
    float releaseCoeff;
};

static void generateHannWindow(float* window, int size) {
    for (int i = 0; i < size; i++) {
        window[i] = 0.5f * (1.0f - cosf(2.0f * 3.14159265359f * i / (size - 1)));
    }
}

static void generateSineWindow(float* window, int size) {
    for (int i = 0; i < size; i++) {
        window[i] = sinf(3.14159265359f * (i + 0.5f) / size);
    }
}

static void fft(Complex* data, int size, bool inverse) {
    int n = size;
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(data[i], data[j]);
    }
    
    for (int len = 2; len <= n; len <<= 1) {
        float ang = 2 * 3.14159265359f / len * (inverse ? -1 : 1);
        Complex wlen(cosf(ang), sinf(ang));
        for (int i = 0; i < n; i += len) {
            Complex w(1);
            for (int j = 0; j < len / 2; j++) {
                Complex u = data[i + j];
                Complex v = data[i + j + len/2] * w;
                data[i + j] = u + v;
                data[i + j + len/2] = u - v;
                w *= wlen;
            }
        }
    }
    
    if (inverse) {
        for (int i = 0; i < n; i++)
            data[i] /= n;
    }
}

static void initBandIndices(DenoiseState* st) {
    float barkBands[] = {
        20, 50, 100, 150, 200, 250, 300, 400, 500, 600, 700,
        800, 900, 1000, 1200, 1400, 1600, 1900, 2200, 2500,
        3000, 4000
    };
    
    st->bandStart[0] = 0;
    for (int i = 0; i < NUM_BANDS; i++) {
        float freq = barkBands[i];
        int bin = (int)(freq * st->fftSize / st->sampleRate);
        if (bin < 1) bin = 1;
        if (bin > st->fftSize / 2 - 1) bin = st->fftSize / 2 - 1;
        st->bandEnd[i] = bin;
        if (i > 0) st->bandStart[i] = st->bandEnd[i-1] + 1;
        st->bandCenterFreq[i] = freq;
    }
    st->bandStart[0] = 0;
    st->bandEnd[NUM_BANDS-1] = st->fftSize / 2;
}

DenoiseState* rnnoise_create(void* model) {
    DenoiseState* st = (DenoiseState*)malloc(sizeof(DenoiseState));
    if (!st) return nullptr;
    
    memset(st, 0, sizeof(DenoiseState));
    
    st->sampleRate = RNNOISE_SAMPLE_RATE;
    st->maxAttenuation = 20.0f;
    st->noiseThreshold = 0.5f;
    st->vadThreshold = 0.5f;
    st->fftSize = FFT_SIZE;
    st->hopSize = HOP_SIZE;
    
    st->attackTime = 0.005f;
    st->releaseTime = 0.05f;
    st->attackCoeff = expf(-1.0f / (st->sampleRate / st->hopSize * st->attackTime));
    st->releaseCoeff = expf(-1.0f / (st->sampleRate / st->hopSize * st->releaseTime));
    
    st->analysisWindow = (float*)malloc(st->fftSize * sizeof(float));
    st->synthesisWindow = (float*)malloc(st->fftSize * sizeof(float));
    st->fftBuffer = (Complex*)malloc(st->fftSize * sizeof(Complex));
    st->lastPhase = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->magPrev = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->noiseEstimate = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->noiseFloor = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->noiseSlope = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->priorSnr = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->postSnr = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->gain = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->inputBuffer = (float*)malloc(st->fftSize * sizeof(float));
    st->outputBuffer = (float*)malloc(st->fftSize * sizeof(float));
    st->overlapBuffer = (float*)malloc(st->fftSize * sizeof(float));
    
    st->bandStart = (int*)malloc(NUM_BANDS * sizeof(int));
    st->bandEnd = (int*)malloc(NUM_BANDS * sizeof(int));
    st->bandCenterFreq = (float*)malloc(NUM_BANDS * sizeof(float));
    st->bandGains = (float*)malloc(NUM_BANDS * sizeof(float));
    
    st->noiseProfile = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    
    if (!st->analysisWindow || !st->synthesisWindow || !st->fftBuffer ||
        !st->lastPhase || !st->magPrev || !st->noiseEstimate ||
        !st->noiseFloor || !st->noiseSlope || !st->priorSnr ||
        !st->postSnr || !st->gain || !st->inputBuffer ||
        !st->outputBuffer || !st->overlapBuffer ||
        !st->bandStart || !st->bandEnd || !st->bandCenterFreq ||
        !st->bandGains || !st->noiseProfile) {
        rnnoise_destroy(st);
        return nullptr;
    }
    
    generateHannWindow(st->analysisWindow, st->fftSize);
    generateHannWindow(st->synthesisWindow, st->fftSize);
    
    initBandIndices(st);
    
    for (int i = 0; i <= st->fftSize / 2; i++) {
        st->noiseEstimate[i] = 0.0001f;
        st->noiseFloor[i] = 0.0001f;
        st->noiseSlope[i] = 0.0f;
        st->priorSnr[i] = 0.0f;
        st->postSnr[i] = 0.0f;
        st->gain[i] = 1.0f;
        st->lastPhase[i] = 0.0f;
        st->magPrev[i] = 0.0f;
        st->noiseProfile[i] = 0.0001f;
    }
    
    for (int i = 0; i < NUM_BANDS; i++) {
        st->bandGains[i] = 1.0f;
    }
    
    memset(st->inputBuffer, 0, st->fftSize * sizeof(float));
    memset(st->outputBuffer, 0, st->fftSize * sizeof(float));
    memset(st->overlapBuffer, 0, st->fftSize * sizeof(float));
    
    st->inputBufferPos = 0;
    st->outputBufferPos = 0;
    st->overlapBufferPos = 0;
    st->vadProbability = 1.0f;
    st->lastVadProbability = 1.0f;
    st->silenceFrames = 100;
    st->noiseProfileFrames = 0;
    st->isLearningNoise = false;
    
    return st;
}

void rnnoise_destroy(DenoiseState* st) {
    if (!st) return;
    
    free(st->analysisWindow);
    free(st->synthesisWindow);
    free(st->fftBuffer);
    free(st->lastPhase);
    free(st->magPrev);
    free(st->noiseEstimate);
    free(st->noiseFloor);
    free(st->noiseSlope);
    free(st->priorSnr);
    free(st->postSnr);
    free(st->gain);
    free(st->inputBuffer);
    free(st->outputBuffer);
    free(st->overlapBuffer);
    free(st->bandStart);
    free(st->bandEnd);
    free(st->bandCenterFreq);
    free(st->bandGains);
    free(st->noiseProfile);
    free(st);
}

static float estimateNoiseFloor(float* noiseEstimate, int fftSize) {
    float noisePower = 0.0f;
    for (int i = 0; i <= fftSize / 2; i++) {
        noisePower += noiseEstimate[i];
    }
    return noisePower / (fftSize / 2 + 1);
}

static float calculateVAD(DenoiseState* st, float* magnitude, int fftSize) {
    float totalEnergy = 0.0f;
    float noiseEnergy = 0.0f;
    float speechLikeEnergy = 0.0f;
    
    for (int i = 0; i <= fftSize / 2; i++) {
        totalEnergy += magnitude[i] * magnitude[i];
        noiseEnergy += st->noiseEstimate[i] * st->noiseEstimate[i];
    }
    
    for (int b = 0; b < NUM_BANDS; b++) {
        int start = st->bandStart[b];
        int end = st->bandEnd[b];
        float bandEnergy = 0.0f;
        float bandNoise = 0.0f;
        
        for (int i = start; i <= end && i <= fftSize / 2; i++) {
            bandEnergy += magnitude[i] * magnitude[i];
            bandNoise += st->noiseEstimate[i] * st->noiseEstimate[i];
        }
        
        if (bandNoise > 0.00001f) {
            float snr = bandEnergy / bandNoise;
            if (st->bandCenterFreq[b] > 100.0f && st->bandCenterFreq[b] < 4000.0f) {
                speechLikeEnergy += snr * (1.0f / (1.0f + powf((st->bandCenterFreq[b] - 1500.0f) / 2000.0f, 2)));
            }
        }
    }
    
    float snrRatio = 1.0f;
    if (noiseEnergy > 0.00001f) {
        snrRatio = totalEnergy / noiseEnergy;
    }
    
    float vadFeature = 0.0f;
    
    if (snrRatio > 1.5f) {
        vadFeature += 0.3f;
    }
    if (snrRatio > 2.0f) {
        vadFeature += 0.2f;
    }
    if (snrRatio > 3.0f) {
        vadFeature += 0.2f;
    }
    
    if (speechLikeEnergy > 10.0f) {
        vadFeature += 0.3f;
    }
    
    float spectralFlatness = 1.0f;
    {
        float geometricMean = 1.0f;
        float arithmeticMean = 0.0f;
        int count = 0;
        for (int i = 1; i <= fftSize / 2; i++) {
            if (magnitude[i] > 0.00001f) {
                geometricMean *= magnitude[i];
                arithmeticMean += magnitude[i];
                count++;
            }
        }
        if (count > 0 && arithmeticMean > 0.00001f) {
            geometricMean = powf(geometricMean, 1.0f / count);
            arithmeticMean /= count;
            spectralFlatness = geometricMean / arithmeticMean;
        }
    }
    
    if (spectralFlatness < 0.5f) {
        vadFeature += 0.2f;
    }
    
    vadFeature = vadFeature * st->vadThreshold + (1.0f - st->vadThreshold) * 0.5f;
    
    if (vadFeature > 1.0f) vadFeature = 1.0f;
    if (vadFeature < 0.0f) vadFeature = 0.0f;
    
    return vadFeature;
}

static void updateNoiseEstimate(DenoiseState* st, float* magnitude, int fftSize, float vadProb) {
    const float alphaSpeech = 0.98f;
    const float alphaNoise = 0.8f;
    const float alphaNoiseLearn = 0.9f;
    
    for (int i = 0; i <= fftSize / 2; i++) {
        float mag = magnitude[i];
        float prevEst = st->noiseEstimate[i];
        
        if (vadProb < 0.3f || st->isLearningNoise) {
            float alpha = st->isLearningNoise ? alphaNoiseLearn : alphaNoise;
            st->noiseEstimate[i] = alpha * prevEst + (1.0f - alpha) * mag;
            
            if (st->isLearningNoise) {
                st->noiseProfile[i] = st->noiseEstimate[i];
            }
        } else {
            if (mag < prevEst * 1.5f) {
                st->noiseEstimate[i] = alphaSpeech * prevEst + (1.0f - alphaSpeech) * mag;
            }
        }
        
        if (st->noiseEstimate[i] < 0.00001f) {
            st->noiseEstimate[i] = 0.00001f;
        }
    }
    
    if (st->isLearningNoise) {
        st->noiseProfileFrames++;
    }
}

static void calculateWienerGain(DenoiseState* st, float* magnitude, int fftSize, float vadProb) {
    const float priorSnrFactor = 0.98f;
    const float snrFloor = 0.01f;
    float maxAttenLinear = powf(10.0f, -st->maxAttenuation / 20.0f);
    
    for (int b = 0; b < NUM_BANDS; b++) {
        int start = st->bandStart[b];
        int end = st->bandEnd[b];
        float bandSignal = 0.0f;
        float bandNoise = 0.0f;
        
        for (int i = start; i <= end && i <= fftSize / 2; i++) {
            bandSignal += magnitude[i] * magnitude[i];
            bandNoise += st->noiseEstimate[i] * st->noiseEstimate[i];
        }
        
        if (bandNoise < 0.00001f) bandNoise = 0.00001f;
        
        float postSnrBand = bandSignal / bandNoise - 1.0f;
        if (postSnrBand < snrFloor) postSnrBand = snrFloor;
        
        float priorSnrBand = priorSnrFactor * st->priorSnr[b] + (1.0f - priorSnrFactor) * postSnrBand;
        
        float gainBand = priorSnrBand / (priorSnrBand + 1.0f);
        
        float vadMod = 0.5f + 0.5f * vadProb;
        gainBand = gainBand * vadMod + (1.0f - vadMod) * maxAttenLinear;
        
        if (st->bandCenterFreq[b] < 100.0f) {
            gainBand *= 0.7f;
        }
        if (st->bandCenterFreq[b] > 6000.0f) {
            float highFreqFactor = 1.0f - (st->bandCenterFreq[b] - 6000.0f) / 18000.0f;
            if (highFreqFactor < 0.3f) highFreqFactor = 0.3f;
            gainBand *= highFreqFactor;
        }
        
        if (gainBand < maxAttenLinear) gainBand = maxAttenLinear;
        if (gainBand > 1.0f) gainBand = 1.0f;
        
        float targetGain = gainBand;
        if (targetGain < st->bandGains[b]) {
            st->bandGains[b] = st->attackCoeff * st->bandGains[b] + (1.0f - st->attackCoeff) * targetGain;
        } else {
            st->bandGains[b] = st->releaseCoeff * st->bandGains[b] + (1.0f - st->releaseCoeff) * targetGain;
        }
        
        st->priorSnr[b] = priorSnrBand;
    }
    
    for (int b = 0; b < NUM_BANDS; b++) {
        int start = st->bandStart[b];
        int end = st->bandEnd[b];
        float bandGain = st->bandGains[b];
        
        for (int i = start; i <= end && i <= fftSize / 2; i++) {
            st->gain[i] = bandGain;
        }
    }
    
    st->gain[0] = st->gain[1];
    st->gain[fftSize / 2] = st->gain[fftSize / 2 - 1];
}

static void applyGainSmoothing(DenoiseState* st, float* gain, int fftSize) {
    float smoothedGain[513];
    int smoothWindow = 3;
    
    for (int i = 0; i <= fftSize / 2; i++) {
        float sum = 0.0f;
        int count = 0;
        for (int j = -smoothWindow; j <= smoothWindow; j++) {
            int idx = i + j;
            if (idx >= 0 && idx <= fftSize / 2) {
                sum += gain[idx];
                count++;
            }
        }
        smoothedGain[i] = sum / count;
    }
    
    for (int i = 0; i <= fftSize / 2; i++) {
        gain[i] = smoothedGain[i];
    }
}

int rnnoise_process_frame(DenoiseState* st, float* out, const float* in) {
    if (!st || !out || !in) return -1;
    
    int samplesToProcess = FRAME_SIZE;
    int outputSamples = 0;
    
    for (int s = 0; s < samplesToProcess; s++) {
        st->inputBuffer[st->inputBufferPos++] = in[s];
        
        if (st->inputBufferPos >= st->hopSize) {
            int shift = st->inputBufferPos;
            for (int i = 0; i < st->fftSize - shift; i++) {
                st->inputBuffer[i] = st->inputBuffer[i + shift];
            }
            
            for (int i = 0; i < st->fftSize; i++) {
                st->fftBuffer[i] = st->inputBuffer[i] * st->analysisWindow[i];
            }
            
            fft(st->fftBuffer, st->fftSize, false);
            
            float magnitude[513];
            float phase[513];
            
            for (int i = 0; i <= st->fftSize / 2; i++) {
                magnitude[i] = std::abs(st->fftBuffer[i]);
                phase[i] = std::arg(st->fftBuffer[i]);
            }
            
            float vadProb = calculateVAD(st, magnitude, st->fftSize);
            
            if (vadProb < 0.3f) {
                st->silenceFrames++;
            } else {
                st->silenceFrames = 0;
            }
            
            st->lastVadProbability = st->vadProbability;
            st->vadProbability = 0.8f * st->vadProbability + 0.2f * vadProb;
            
            if (st->silenceFrames > 10) {
                updateNoiseEstimate(st, magnitude, st->fftSize, 0.0f);
            } else {
                updateNoiseEstimate(st, magnitude, st->fftSize, st->vadProbability);
            }
            
            calculateWienerGain(st, magnitude, st->fftSize, st->vadProbability);
            applyGainSmoothing(st, st->gain, st->fftSize);
            
            for (int i = 0; i <= st->fftSize / 2; i++) {
                float g = st->gain[i];
                st->fftBuffer[i] = Complex(magnitude[i] * g * cosf(phase[i]),
                                           magnitude[i] * g * sinf(phase[i]));
            }
            
            for (int i = st->fftSize / 2 + 1; i < st->fftSize; i++) {
                int conjugateIdx = st->fftSize - i;
                st->fftBuffer[i] = std::conj(st->fftBuffer[conjugateIdx]);
            }
            
            fft(st->fftBuffer, st->fftSize, true);
            
            for (int i = 0; i < st->fftSize; i++) {
                float processed = st->fftBuffer[i].real() * st->synthesisWindow[i];
                st->overlapBuffer[(st->overlapBufferPos + i) % st->fftSize] += processed;
            }
            
            for (int i = 0; i < st->hopSize; i++) {
                int idx = (st->overlapBufferPos + i) % st->fftSize;
                if (st->outputBufferPos < st->fftSize) {
                    st->outputBuffer[st->outputBufferPos++] = st->overlapBuffer[idx];
                }
                st->overlapBuffer[idx] = 0.0f;
            }
            
            st->overlapBufferPos = (st->overlapBufferPos + st->hopSize) % st->fftSize;
            st->inputBufferPos = st->fftSize - st->hopSize;
        }
    }
    
    int samplesToCopy = (outputSamples < st->outputBufferPos) ? outputSamples : st->outputBufferPos;
    if (samplesToCopy > FRAME_SIZE) samplesToCopy = FRAME_SIZE;
    
    for (int i = 0; i < FRAME_SIZE; i++) {
        if (i < st->outputBufferPos) {
            out[i] = st->outputBuffer[i];
        } else {
            out[i] = 0.0f;
        }
    }
    
    int remaining = st->outputBufferPos - FRAME_SIZE;
    if (remaining > 0) {
        for (int i = 0; i < remaining; i++) {
            st->outputBuffer[i] = st->outputBuffer[i + FRAME_SIZE];
        }
        st->outputBufferPos = remaining;
    } else {
        st->outputBufferPos = 0;
    }
    
    return 0;
}

void rnnoise_set_param(DenoiseState* st, int param, float value) {
    if (!st) return;
    
    switch (param) {
        case RNNOISE_PARAM_MAX_ATTENUATION:
            st->maxAttenuation = value;
            break;
        case RNNOISE_PARAM_NOISE_THRESHOLD:
            st->noiseThreshold = value;
            break;
        case RNNOISE_PARAM_VAD_THRESHOLD:
            st->vadThreshold = value;
            break;
    }
}

float rnnoise_get_param(DenoiseState* st, int param) {
    if (!st) return 0.0f;
    
    switch (param) {
        case RNNOISE_PARAM_MAX_ATTENUATION:
            return st->maxAttenuation;
        case RNNOISE_PARAM_NOISE_THRESHOLD:
            return st->noiseThreshold;
        case RNNOISE_PARAM_VAD_THRESHOLD:
            return st->vadThreshold;
    }
    return 0.0f;
}
