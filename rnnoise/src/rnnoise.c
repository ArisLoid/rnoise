#include "rnnoise.h"
#include <cmath>
#include <cstring>
#include <complex>
#include <algorithm>

#ifdef _WIN32
#include <malloc.h>
#else
#include <stdlib.h>
#endif

#define PI 3.14159265358979323846f
#define FFT_SIZE 512
#define HOP_SIZE 256
#define FRAME_SIZE 480
#define NUM_BANDS 22

typedef std::complex<float> Complex;

struct DenoiseState {
    float sampleRate;
    float maxAttenuation;
    float vadThreshold;
    
    int fftSize;
    int hopSize;
    float overlapNorm;
    
    float* analysisWindow;
    float* synthesisWindow;
    Complex* fftBuffer;
    
    float* inputBuffer;
    float* outputBuffer;
    int inputBufferPos;
    int outputBufferPos;
    
    float* overlapBuffer;
    int overlapWritePos;
    
    float* mag;
    float* magPrev;
    float* magSpeech;
    float* phase;
    float* phasePrev;
    float* phaseDeriv;
    
    float* noiseEstimate;
    float* noiseMin;
    float* noiseFloor;
    float* noiseSlope;
    int* noiseHangCount;
    
    float* priorSnr;
    float* postSnr;
    float* gain;
    float* gainPrev;
    
    float* bandGains;
    float* bandPriorSnr;
    int* bandStart;
    int* bandEnd;
    float* bandCenterFreq;
    
    float vadProbability;
    float vadProbabilitySmoothed;
    float speechPresenceProb;
    
    int silenceFrames;
    int speechFrames;
    
    float attackTime;
    float releaseTime;
    float attackCoeff;
    float releaseCoeff;
    
    int frameCount;
    int initialized;
};

static const float LOG_FLOOR = -60.0f;
static const float EPS = 1e-10f;
static const float MIN_NS = 1e-10f;
static const int NOISE_HANG_FRAMES = 8;
static const float ALPHA_N = 0.9f;
static const float ALPHA_N_MIN = 0.995f;
static const float ALPHA_S = 0.98f;
static const float G_MAX = 1.0f;

static float fast_log10(float x) {
    if (x <= 0.0f) return LOG_FLOOR;
    return log10f(x);
}

static float fast_log2(float x) {
    if (x <= 0.0f) return LOG_FLOOR;
    return logf(x) / 0.69314718056f;
}

static float fast_pow10(float x) {
    return powf(10.0f, x);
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
        float ang = 2.0f * PI / len * (inverse ? -1.0f : 1.0f);
        Complex wlen(cosf(ang), sinf(ang));
        for (int i = 0; i < n; i += len) {
            Complex w(1.0f);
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
        float invN = 1.0f / size;
        for (int i = 0; i < n; i++)
            data[i] *= invN;
    }
}

static void generateHannWindow(float* window, int size) {
    for (int i = 0; i < size; i++) {
        window[i] = 0.5f * (1.0f - cosf(2.0f * PI * i / (size - 1)));
    }
}

static void initBandIndices(DenoiseState* st) {
    float barkEdges[] = {
        20.0f, 50.0f, 100.0f, 150.0f, 200.0f, 250.0f, 300.0f, 400.0f, 500.0f, 
        600.0f, 700.0f, 800.0f, 900.0f, 1000.0f, 1200.0f, 1400.0f, 1600.0f, 
        1900.0f, 2200.0f, 2500.0f, 3000.0f, 4000.0f, 8000.0f
    };
    
    int nyquistBin = st->fftSize / 2;
    float binToFreq = st->sampleRate / st->fftSize;
    
    st->bandStart[0] = 0;
    for (int b = 0; b < NUM_BANDS; b++) {
        int edgeBin = (int)(barkEdges[b + 1] / binToFreq + 0.5f);
        if (edgeBin > nyquistBin) edgeBin = nyquistBin;
        if (edgeBin < 1) edgeBin = 1;
        st->bandEnd[b] = edgeBin;
        
        if (b > 0) {
            st->bandStart[b] = st->bandEnd[b - 1] + 1;
            if (st->bandStart[b] > st->bandEnd[b]) {
                st->bandStart[b] = st->bandEnd[b];
            }
        }
        
        st->bandCenterFreq[b] = (barkEdges[b] + barkEdges[b + 1]) * 0.5f;
    }
    st->bandStart[0] = 0;
    st->bandEnd[NUM_BANDS - 1] = nyquistBin;
}

DenoiseState* rnnoise_create(void* model) {
    DenoiseState* st = (DenoiseState*)malloc(sizeof(DenoiseState));
    if (!st) return nullptr;
    
    memset(st, 0, sizeof(DenoiseState));
    
    st->sampleRate = RNNOISE_SAMPLE_RATE;
    st->maxAttenuation = 30.0f;
    st->vadThreshold = 0.5f;
    st->fftSize = FFT_SIZE;
    st->hopSize = HOP_SIZE;
    st->overlapNorm = 2.0f;
    
    st->attackTime = 0.002f;
    st->releaseTime = 0.04f;
    st->attackCoeff = expf(-1.0f / (st->sampleRate / st->hopSize * st->attackTime));
    st->releaseCoeff = expf(-1.0f / (st->sampleRate / st->hopSize * st->releaseTime));
    
    st->analysisWindow = (float*)malloc(st->fftSize * sizeof(float));
    st->synthesisWindow = (float*)malloc(st->fftSize * sizeof(float));
    st->fftBuffer = (Complex*)malloc(st->fftSize * sizeof(Complex));
    
    st->inputBuffer = (float*)malloc(st->fftSize * sizeof(float));
    st->outputBuffer = (float*)malloc(st->fftSize * 2 * sizeof(float));
    st->overlapBuffer = (float*)malloc(st->fftSize * sizeof(float));
    
    st->mag = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->magPrev = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->magSpeech = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->phase = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->phasePrev = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->phaseDeriv = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    
    st->noiseEstimate = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->noiseMin = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->noiseFloor = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->noiseSlope = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->noiseHangCount = (int*)malloc((st->fftSize / 2 + 1) * sizeof(int));
    
    st->priorSnr = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->postSnr = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->gain = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    st->gainPrev = (float*)malloc((st->fftSize / 2 + 1) * sizeof(float));
    
    st->bandStart = (int*)malloc(NUM_BANDS * sizeof(int));
    st->bandEnd = (int*)malloc(NUM_BANDS * sizeof(int));
    st->bandCenterFreq = (float*)malloc(NUM_BANDS * sizeof(float));
    st->bandGains = (float*)malloc(NUM_BANDS * sizeof(float));
    st->bandPriorSnr = (float*)malloc(NUM_BANDS * sizeof(float));
    
    if (!st->analysisWindow || !st->synthesisWindow || !st->fftBuffer ||
        !st->inputBuffer || !st->outputBuffer || !st->overlapBuffer ||
        !st->mag || !st->magPrev || !st->magSpeech ||
        !st->phase || !st->phasePrev || !st->phaseDeriv ||
        !st->noiseEstimate || !st->noiseMin || !st->noiseFloor ||
        !st->noiseSlope || !st->noiseHangCount ||
        !st->priorSnr || !st->postSnr || !st->gain || !st->gainPrev ||
        !st->bandStart || !st->bandEnd || !st->bandCenterFreq ||
        !st->bandGains || !st->bandPriorSnr) {
        rnnoise_destroy(st);
        return nullptr;
    }
    
    generateHannWindow(st->analysisWindow, st->fftSize);
    generateHannWindow(st->synthesisWindow, st->fftSize);
    
    initBandIndices(st);
    
    int nyquist = st->fftSize / 2;
    for (int i = 0; i <= nyquist; i++) {
        st->noiseEstimate[i] = 1e-5f;
        st->noiseMin[i] = 1e-5f;
        st->noiseFloor[i] = 1e-5f;
        st->noiseSlope[i] = 0.0f;
        st->noiseHangCount[i] = 0;
        
        st->priorSnr[i] = 0.0f;
        st->postSnr[i] = 0.0f;
        st->gain[i] = 1.0f;
        st->gainPrev[i] = 1.0f;
        
        st->magPrev[i] = 0.0f;
        st->magSpeech[i] = 0.0f;
        st->phase[i] = 0.0f;
        st->phasePrev[i] = 0.0f;
        st->phaseDeriv[i] = 0.0f;
    }
    
    for (int b = 0; b < NUM_BANDS; b++) {
        st->bandGains[b] = 1.0f;
        st->bandPriorSnr[b] = 0.0f;
    }
    
    memset(st->inputBuffer, 0, st->fftSize * sizeof(float));
    memset(st->outputBuffer, 0, st->fftSize * 2 * sizeof(float));
    memset(st->overlapBuffer, 0, st->fftSize * sizeof(float));
    
    st->inputBufferPos = 0;
    st->outputBufferPos = 0;
    st->overlapWritePos = 0;
    
    st->vadProbability = 0.0f;
    st->vadProbabilitySmoothed = 0.0f;
    st->speechPresenceProb = 0.5f;
    
    st->silenceFrames = 100;
    st->speechFrames = 0;
    st->frameCount = 0;
    st->initialized = 0;
    
    return st;
}

void rnnoise_destroy(DenoiseState* st) {
    if (!st) return;
    
    free(st->analysisWindow);
    free(st->synthesisWindow);
    free(st->fftBuffer);
    free(st->inputBuffer);
    free(st->outputBuffer);
    free(st->overlapBuffer);
    
    free(st->mag);
    free(st->magPrev);
    free(st->magSpeech);
    free(st->phase);
    free(st->phasePrev);
    free(st->phaseDeriv);
    
    free(st->noiseEstimate);
    free(st->noiseMin);
    free(st->noiseFloor);
    free(st->noiseSlope);
    free(st->noiseHangCount);
    
    free(st->priorSnr);
    free(st->postSnr);
    free(st->gain);
    free(st->gainPrev);
    
    free(st->bandStart);
    free(st->bandEnd);
    free(st->bandCenterFreq);
    free(st->bandGains);
    free(st->bandPriorSnr);
    
    free(st);
}

static void calculateMagnitudeAndPhase(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    
    for (int i = 0; i <= nyquist; i++) {
        float re = st->fftBuffer[i].real();
        float im = st->fftBuffer[i].imag();
        
        st->mag[i] = sqrtf(re * re + im * im);
        st->phase[i] = atan2f(im, re);
    }
}

static void estimateNoiseMCRA(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    float alphaN = ALPHA_N;
    
    for (int i = 0; i <= nyquist; i++) {
        float Y = st->mag[i] * st->mag[i];
        float Y_prev = st->magPrev[i] * st->magPrev[i];
        
        float Y_min = st->noiseMin[i];
        float Y_tmp = fminf(Y, Y_prev);
        
        Y_min = alphaN * Y_min + (1.0f - alphaN) * Y_tmp;
        
        float lambda_d = Y_min;
        float ratio = Y / (lambda_d + EPS);
        
        if (ratio < 1.5f && ratio > 0.5f) {
            st->noiseHangCount[i] = NOISE_HANG_FRAMES;
        } else if (st->noiseHangCount[i] > 0) {
            st->noiseHangCount[i]--;
        }
        
        if (st->noiseHangCount[i] > 0) {
            st->noiseEstimate[i] = ALPHA_N_MIN * st->noiseEstimate[i] + 
                                    (1.0f - ALPHA_N_MIN) * Y;
        } else if (ratio < 3.0f) {
            st->noiseEstimate[i] = 0.95f * st->noiseEstimate[i] + 0.05f * Y;
        }
        
        st->noiseMin[i] = Y_min;
    }
}

static float calculateVADFeature(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    
    float totalLogEnergy = 0.0f;
    float noiseLogEnergy = 0.0f;
    int validBins = 0;
    
    for (int i = 1; i <= nyquist; i++) {
        float freq = (float)i * st->sampleRate / st->fftSize;
        if (freq > 80.0f && freq < 8000.0f) {
            float Ypow = st->mag[i] * st->mag[i] + EPS;
            float Npow = st->noiseEstimate[i] + EPS;
            
            totalLogEnergy += fast_log10(Ypow);
            noiseLogEnergy += fast_log10(Npow);
            validBins++;
        }
    }
    
    float avgLogEnergy = validBins > 0 ? totalLogEnergy / validBins : 0.0f;
    float avgNoiseLogEnergy = validBins > 0 ? noiseLogEnergy / validBins : 0.0f;
    float snrDb = avgLogEnergy - avgNoiseLogEnergy;
    
    float spectralFlatnessMeasure = 0.0f;
    {
        float logSum = 0.0f;
        float linearSum = 0.0f;
        int count = 0;
        
        for (int i = 6; i <= nyquist && i < 200; i++) {
            float Ypow = st->mag[i] * st->mag[i];
            if (Ypow > EPS) {
                logSum += fast_log10(Ypow);
                linearSum += Ypow;
                count++;
            }
        }
        
        if (count > 0 && linearSum > EPS) {
            float logAvg = logSum / count;
            float linearAvg = linearSum / count;
            float logLinearAvg = fast_log10(linearAvg);
            spectralFlatnessMeasure = logAvg - logLinearAvg;
        }
    }
    
    float bandEnergy[NUM_BANDS] = {0.0f};
    float bandNoiseEnergy[NUM_BANDS] = {0.0f};
    float bandSnr[NUM_BANDS] = {0.0f};
    
    for (int b = 0; b < NUM_BANDS; b++) {
        int start = st->bandStart[b];
        int end = st->bandEnd[b];
        int count = 0;
        
        for (int i = start; i <= end && i <= nyquist; i++) {
            bandEnergy[b] += st->mag[i] * st->mag[i];
            bandNoiseEnergy[b] += st->noiseEstimate[i];
            count++;
        }
        
        if (count > 0 && bandNoiseEnergy[b] > EPS) {
            bandSnr[b] = 10.0f * fast_log10(bandEnergy[b] / bandNoiseEnergy[b] + 1.0f);
        }
    }
    
    float speechBandSnr = 0.0f;
    int speechBandCount = 0;
    
    for (int b = 0; b < NUM_BANDS; b++) {
        if (st->bandCenterFreq[b] > 100.0f && st->bandCenterFreq[b] < 4000.0f) {
            speechBandSnr += bandSnr[b];
            speechBandCount++;
        }
    }
    if (speechBandCount > 0) {
        speechBandSnr /= speechBandCount;
    }
    
    float vadFeature = 0.0f;
    
    if (snrDb > 3.0f) vadFeature += 0.2f;
    if (snrDb > 6.0f) vadFeature += 0.15f;
    if (snrDb > 10.0f) vadFeature += 0.15f;
    
    if (spectralFlatnessMeasure < -4.0f) vadFeature += 0.15f;
    else if (spectralFlatnessMeasure < -2.0f) vadFeature += 0.1f;
    
    if (speechBandSnr > 5.0f) vadFeature += 0.2f;
    if (speechBandSnr > 10.0f) vadFeature += 0.15f;
    
    if (vadFeature > 1.0f) vadFeature = 1.0f;
    if (vadFeature < 0.0f) vadFeature = 0.0f;
    
    return vadFeature;
}

static void calculateWienerGainDecisionDirected(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    float maxAttenLinear = fast_pow10(-st->maxAttenuation / 20.0f);
    float alpha = 0.98f;
    
    for (int i = 0; i <= nyquist; i++) {
        float Ypow = st->mag[i] * st->mag[i] + EPS;
        float Npow = st->noiseEstimate[i] + EPS;
        
        float postSnrLin = Ypow / Npow - 1.0f;
        if (postSnrLin < 0.0f) postSnrLin = 0.0f;
        st->postSnr[i] = postSnrLin;
        
        float G_prev = st->gainPrev[i] * st->gainPrev[i];
        float priorSnrLin = alpha * G_prev * st->priorSnr[i] + 
                            (1.0f - alpha) * fmaxf(postSnrLin, 0.0f);
        if (priorSnrLin < 0.0f) priorSnrLin = 0.0f;
        st->priorSnr[i] = priorSnrLin;
        
        float xi_hat = priorSnrLin;
        float gamma_hat = postSnrLin + 1.0f;
        
        float G = xi_hat / (xi_hat + 1.0f);
        
        float v = xi_hat * gamma_hat / (xi_hat + 1.0f);
        if (v > 30.0f) v = 30.0f;
        
        float gainFactor = G;
        if (v > 0.0f) {
            float exp_v = expf(-v);
            gainFactor = G * (1.0f + v * exp_v / (1.0f - exp_v));
        }
        
        if (gainFactor < maxAttenLinear) gainFactor = maxAttenLinear;
        if (gainFactor > G_MAX) gainFactor = G_MAX;
        
        if (gainFactor < st->gainPrev[i]) {
            st->gain[i] = st->attackCoeff * st->gainPrev[i] + 
                          (1.0f - st->attackCoeff) * gainFactor;
        } else {
            st->gain[i] = st->releaseCoeff * st->gainPrev[i] + 
                          (1.0f - st->releaseCoeff) * gainFactor;
        }
    }
}

static void applyBandSmoothing(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    
    for (int b = 0; b < NUM_BANDS; b++) {
        int start = st->bandStart[b];
        int end = st->bandEnd[b];
        float avgGain = 0.0f;
        int count = 0;
        
        for (int i = start; i <= end && i <= nyquist; i++) {
            avgGain += st->gain[i];
            count++;
        }
        
        if (count > 0) {
            avgGain /= count;
            st->bandGains[b] = avgGain;
            
            for (int i = start; i <= end && i <= nyquist; i++) {
                st->gain[i] = avgGain;
            }
        }
    }
}

static void applyFrequencySmoothing(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    float* smoothedGain = (float*)alloca((nyquist + 1) * sizeof(float));
    int window = 3;
    
    for (int i = 0; i <= nyquist; i++) {
        float sum = 0.0f;
        int count = 0;
        
        for (int j = -window; j <= window; j++) {
            int idx = i + j;
            if (idx >= 0 && idx <= nyquist) {
                sum += st->gain[idx];
                count++;
            }
        }
        
        smoothedGain[i] = count > 0 ? sum / count : st->gain[i];
    }
    
    for (int i = 0; i <= nyquist; i++) {
        st->gain[i] = smoothedGain[i];
    }
}

static void processPhaseContinuity(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    float binToFreq = st->sampleRate / st->fftSize;
    float frameTime = (float)st->hopSize / st->sampleRate;
    
    for (int i = 0; i <= nyquist; i++) {
        float expectedPhaseInc = 2.0f * PI * binToFreq * i * frameTime;
        
        if (st->initialized) {
            float phaseDiff = st->phase[i] - st->phasePrev[i];
            
            while (phaseDiff > PI) phaseDiff -= 2.0f * PI;
            while (phaseDiff < -PI) phaseDiff += 2.0f * PI;
            
            float phaseError = phaseDiff - st->phaseDeriv[i];
            st->phaseDeriv[i] += 0.1f * phaseError;
        }
        
        st->phaseDeriv[i] = expectedPhaseInc;
        st->phasePrev[i] = st->phase[i];
    }
}

static void applyGainAndReconstruct(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    
    for (int i = 0; i <= nyquist; i++) {
        float G = st->gain[i];
        float newMag = st->mag[i] * G;
        
        st->fftBuffer[i] = Complex(newMag * cosf(st->phase[i]),
                                   newMag * sinf(st->phase[i]));
    }
    
    for (int i = nyquist + 1; i < st->fftSize; i++) {
        int conjugateIdx = st->fftSize - i;
        st->fftBuffer[i] = std::conj(st->fftBuffer[conjugateIdx]);
    }
    
    fft(st->fftBuffer, st->fftSize, true);
    
    for (int i = 0; i < st->fftSize; i++) {
        float processed = st->fftBuffer[i].real() * st->synthesisWindow[i];
        int idx = (st->overlapWritePos + i) % st->fftSize;
        st->overlapBuffer[idx] += processed * st->overlapNorm;
    }
}

static void updateHistory(DenoiseState* st) {
    int nyquist = st->fftSize / 2;
    
    for (int i = 0; i <= nyquist; i++) {
        st->magPrev[i] = st->mag[i];
        st->gainPrev[i] = st->gain[i];
    }
    
    st->initialized = 1;
    st->frameCount++;
}

int rnnoise_process_frame(DenoiseState* st, float* out, const float* in) {
    if (!st || !out || !in) return -1;
    
    int samplesToProcess = FRAME_SIZE;
    int outIdx = 0;
    
    for (int s = 0; s < samplesToProcess; s++) {
        int inputWriteIdx = st->fftSize - st->hopSize + st->inputBufferPos;
        st->inputBuffer[inputWriteIdx] = in[s];
        st->inputBufferPos++;
        
        if (st->inputBufferPos >= st->hopSize) {
            for (int i = 0; i < st->fftSize; i++) {
                st->fftBuffer[i] = st->inputBuffer[i] * st->analysisWindow[i];
            }
            
            fft(st->fftBuffer, st->fftSize, false);
            
            calculateMagnitudeAndPhase(st);
            
            if (st->frameCount < 10) {
                int nyquist = st->fftSize / 2;
                for (int i = 0; i <= nyquist; i++) {
                    float Ypow = st->mag[i] * st->mag[i];
                    st->noiseEstimate[i] = 0.9f * st->noiseEstimate[i] + 0.1f * Ypow;
                    st->noiseMin[i] = st->noiseEstimate[i];
                }
                for (int i = 0; i <= st->fftSize / 2; i++) {
                    st->gain[i] = 1.0f;
                }
            } else {
                estimateNoiseMCRA(st);
                
                float vadProb = calculateVADFeature(st);
                st->vadProbability = vadProb;
                st->vadProbabilitySmoothed = 0.8f * st->vadProbabilitySmoothed + 0.2f * vadProb;
                
                if (vadProb < 0.3f) {
                    st->silenceFrames++;
                    st->speechFrames = 0;
                } else {
                    st->speechFrames++;
                    st->silenceFrames = 0;
                }
                
                calculateWienerGainDecisionDirected(st);
                applyBandSmoothing(st);
                applyFrequencySmoothing(st);
                processPhaseContinuity(st);
            }
            
            applyGainAndReconstruct(st);
            
            for (int i = 0; i < st->hopSize; i++) {
                int readIdx = (st->overlapWritePos + i) % st->fftSize;
                float sample = st->overlapBuffer[readIdx];
                
                if (sample > 1.0f) sample = 1.0f;
                else if (sample < -1.0f) sample = -1.0f;
                
                if (outIdx < FRAME_SIZE) {
                    out[outIdx++] = sample;
                }
                
                st->overlapBuffer[readIdx] = 0.0f;
            }
            
            st->overlapWritePos = (st->overlapWritePos + st->hopSize) % st->fftSize;
            
            for (int i = 0; i < st->fftSize - st->hopSize; i++) {
                st->inputBuffer[i] = st->inputBuffer[i + st->hopSize];
            }
            
            st->inputBufferPos = 0;
            
            updateHistory(st);
        }
    }
    
    while (outIdx < FRAME_SIZE) {
        out[outIdx++] = 0.0f;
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
            return 0.5f;
        case RNNOISE_PARAM_VAD_THRESHOLD:
            return st->vadThreshold;
    }
    return 0.0f;
}
