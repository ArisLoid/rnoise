#include "RNoisePlugin.h"
#include <cstring>
#include <cstdio>
#include <cmath>

#define TARGET_SAMPLE_RATE 48000.0f
#define MAX_ACCUMULATOR_SIZE 8192

RNoisePlugin::RNoisePlugin(audioMasterCallback audioMaster)
    : AudioEffectX(audioMaster, 1, kNumParameters)
    , m_rnnoiseLeft(nullptr)
    , m_rnnoiseRight(nullptr)
    , m_sampleRate(48000.0f)
    , m_blockSize(512)
    , m_resampleBufferLeft(nullptr)
    , m_resampleBufferRight(nullptr)
    , m_resampleBufferSize(0)
    , m_inputAccumulatorLeft(nullptr)
    , m_inputAccumulatorRight(nullptr)
    , m_inputAccumulatorPos(0)
    , m_inputAccumulatorSize(0)
    , m_outputAccumulatorLeft(nullptr)
    , m_outputAccumulatorRight(nullptr)
    , m_outputAccumulatorPos(0)
    , m_outputAccumulatorSize(0)
    , m_resampleRatio(1.0f) {
    
    setNumInputs(2);
    setNumOutputs(2);
    setEffectName("RNoise AI Noise Reduction");
    canProcessReplacing();
    
    strcpy(vendorString, "Open Source");
    strcpy(productString, "RNoise VST");
    vendorVersion = 1000;
    
    m_params[kParamNoiseReduction] = 0.7f;
    m_params[kParamMaxAttenuation] = 0.5f;
    m_params[kParamNoiseGateEnable] = 0.0f;
    m_params[kParamNoiseGateThreshold] = 0.6f;
    m_params[kParamNoiseGateAttack] = 0.1f;
    m_params[kParamNoiseGateRelease] = 0.5f;
    m_params[kParamNoiseGateHold] = 0.3f;
    m_params[kParamNoiseGateRatio] = 0.5f;
    m_params[kParamVADThreshold] = 0.5f;
    m_params[kParamDryWet] = 1.0f;
    
    initRNNoise();
}

RNoisePlugin::~RNoisePlugin() {
    cleanupRNNoise();
    
    delete[] m_resampleBufferLeft;
    delete[] m_resampleBufferRight;
    delete[] m_inputAccumulatorLeft;
    delete[] m_inputAccumulatorRight;
    delete[] m_outputAccumulatorLeft;
    delete[] m_outputAccumulatorRight;
}

void RNoisePlugin::initRNNoise() {
    cleanupRNNoise();
    
    m_rnnoiseLeft = rnnoise_create(nullptr);
    m_rnnoiseRight = rnnoise_create(nullptr);
    
    float maxAtten = 10.0f + m_params[kParamMaxAttenuation] * 40.0f;
    float vadThresh = 0.2f + m_params[kParamVADThreshold] * 0.6f;
    
    if (m_rnnoiseLeft) {
        rnnoise_set_param(m_rnnoiseLeft, RNNOISE_PARAM_MAX_ATTENUATION, maxAtten);
        rnnoise_set_param(m_rnnoiseLeft, RNNOISE_PARAM_VAD_THRESHOLD, vadThresh);
    }
    if (m_rnnoiseRight) {
        rnnoise_set_param(m_rnnoiseRight, RNNOISE_PARAM_MAX_ATTENUATION, maxAtten);
        rnnoise_set_param(m_rnnoiseRight, RNNOISE_PARAM_VAD_THRESHOLD, vadThresh);
    }
    
    m_noiseGate.setThreshold(-60.0f + m_params[kParamNoiseGateThreshold] * 50.0f);
    m_noiseGate.setAttack(1.0f + m_params[kParamNoiseGateAttack] * 49.0f);
    m_noiseGate.setRelease(50.0f + m_params[kParamNoiseGateRelease] * 950.0f);
    m_noiseGate.setHold(50.0f + m_params[kParamNoiseGateHold] * 450.0f);
    m_noiseGate.setRatio(1.0f + m_params[kParamNoiseGateRatio] * 49.0f);
    m_noiseGate.setEnabled(m_params[kParamNoiseGateEnable] > 0.5f);
}

void RNoisePlugin::cleanupRNNoise() {
    if (m_rnnoiseLeft) {
        rnnoise_destroy(m_rnnoiseLeft);
        m_rnnoiseLeft = nullptr;
    }
    if (m_rnnoiseRight) {
        rnnoise_destroy(m_rnnoiseRight);
        m_rnnoiseRight = nullptr;
    }
}

void RNoisePlugin::setParameter(VstInt32 index, float value) {
    if (index < 0 || index >= kNumParameters) return;
    
    m_params[index] = value;
    
    if (m_rnnoiseLeft && m_rnnoiseRight) {
        switch (index) {
            case kParamMaxAttenuation: {
                float maxAtten = 10.0f + m_params[kParamMaxAttenuation] * 40.0f;
                rnnoise_set_param(m_rnnoiseLeft, RNNOISE_PARAM_MAX_ATTENUATION, maxAtten);
                rnnoise_set_param(m_rnnoiseRight, RNNOISE_PARAM_MAX_ATTENUATION, maxAtten);
                break;
            }
            case kParamVADThreshold: {
                float vadThresh = 0.2f + m_params[kParamVADThreshold] * 0.6f;
                rnnoise_set_param(m_rnnoiseLeft, RNNOISE_PARAM_VAD_THRESHOLD, vadThresh);
                rnnoise_set_param(m_rnnoiseRight, RNNOISE_PARAM_VAD_THRESHOLD, vadThresh);
                break;
            }
            case kParamNoiseGateEnable:
                m_noiseGate.setEnabled(m_params[kParamNoiseGateEnable] > 0.5f);
                break;
            case kParamNoiseGateThreshold:
                m_noiseGate.setThreshold(-60.0f + m_params[kParamNoiseGateThreshold] * 50.0f);
                break;
            case kParamNoiseGateAttack:
                m_noiseGate.setAttack(1.0f + m_params[kParamNoiseGateAttack] * 49.0f);
                break;
            case kParamNoiseGateRelease:
                m_noiseGate.setRelease(50.0f + m_params[kParamNoiseGateRelease] * 950.0f);
                break;
            case kParamNoiseGateHold:
                m_noiseGate.setHold(50.0f + m_params[kParamNoiseGateHold] * 450.0f);
                break;
            case kParamNoiseGateRatio:
                m_noiseGate.setRatio(1.0f + m_params[kParamNoiseGateRatio] * 49.0f);
                break;
        }
    }
}

float RNoisePlugin::getParameter(VstInt32 index) {
    if (index < 0 || index >= kNumParameters) return 0.0f;
    return m_params[index];
}

void RNoisePlugin::getParameterName(VstInt32 index, char* label) {
    switch (index) {
        case kParamNoiseReduction:
            strcpy(label, "NoiseReduct");
            break;
        case kParamMaxAttenuation:
            strcpy(label, "MaxAtten");
            break;
        case kParamNoiseGateEnable:
            strcpy(label, "GateEnable");
            break;
        case kParamNoiseGateThreshold:
            strcpy(label, "Thresh");
            break;
        case kParamNoiseGateAttack:
            strcpy(label, "Attack");
            break;
        case kParamNoiseGateRelease:
            strcpy(label, "Release");
            break;
        case kParamNoiseGateHold:
            strcpy(label, "Hold");
            break;
        case kParamNoiseGateRatio:
            strcpy(label, "Ratio");
            break;
        case kParamVADThreshold:
            strcpy(label, "VADThresh");
            break;
        case kParamDryWet:
            strcpy(label, "DryWet");
            break;
        default:
            strcpy(label, "");
            break;
    }
}

void RNoisePlugin::getParameterDisplay(VstInt32 index, char* text) {
    switch (index) {
        case kParamNoiseReduction:
            sprintf(text, "%.0f%%", m_params[index] * 100.0f);
            break;
        case kParamMaxAttenuation: {
            float val = 10.0f + m_params[index] * 40.0f;
            sprintf(text, "%.1f dB", val);
            break;
        }
        case kParamNoiseGateEnable:
            strcpy(text, m_params[index] > 0.5f ? "On" : "Off");
            break;
        case kParamNoiseGateThreshold: {
            float val = -60.0f + m_params[index] * 50.0f;
            sprintf(text, "%.1f dB", val);
            break;
        }
        case kParamNoiseGateAttack: {
            float val = 1.0f + m_params[index] * 49.0f;
            sprintf(text, "%.1f ms", val);
            break;
        }
        case kParamNoiseGateRelease: {
            float val = 50.0f + m_params[index] * 950.0f;
            sprintf(text, "%.0f ms", val);
            break;
        }
        case kParamNoiseGateHold: {
            float val = 50.0f + m_params[index] * 450.0f;
            sprintf(text, "%.0f ms", val);
            break;
        }
        case kParamNoiseGateRatio: {
            float val = 1.0f + m_params[index] * 49.0f;
            sprintf(text, "%.1f:1", val);
            break;
        }
        case kParamVADThreshold: {
            float val = 0.2f + m_params[index] * 0.6f;
            sprintf(text, "%.2f", val);
            break;
        }
        case kParamDryWet:
            sprintf(text, "%.0f%%", m_params[index] * 100.0f);
            break;
        default:
            strcpy(text, "");
            break;
    }
}

void RNoisePlugin::getParameterLabel(VstInt32 index, char* label) {
    switch (index) {
        case kParamNoiseReduction:
            strcpy(label, "%");
            break;
        case kParamMaxAttenuation:
            strcpy(label, "dB");
            break;
        case kParamNoiseGateEnable:
            strcpy(label, "");
            break;
        case kParamNoiseGateThreshold:
            strcpy(label, "dB");
            break;
        case kParamNoiseGateAttack:
        case kParamNoiseGateRelease:
        case kParamNoiseGateHold:
            strcpy(label, "ms");
            break;
        case kParamNoiseGateRatio:
            strcpy(label, ":1");
            break;
        case kParamVADThreshold:
            strcpy(label, "");
            break;
        case kParamDryWet:
            strcpy(label, "%");
            break;
        default:
            strcpy(label, "");
            break;
    }
}

VstInt32 RNoisePlugin::getPlugCategory() {
    return kPlugCategRestoration;
}

bool RNoisePlugin::getEffectName(char* name) {
    strcpy(name, "RNoise AI Noise Reduction");
    return true;
}

bool RNoisePlugin::getVendorString(char* text) {
    strcpy(text, "Open Source");
    return true;
}

bool RNoisePlugin::getProductString(char* text) {
    strcpy(text, "RNoise VST");
    return true;
}

VstInt32 RNoisePlugin::getVendorVersion() {
    return 1000;
}

VstInt32 RNoisePlugin::canDo(char* text) {
    if (strcmp(text, "receiveVstEvents") == 0) return 0;
    if (strcmp(text, "receiveVstMidiEvent") == 0) return 0;
    if (strcmp(text, "plugAsChannelInsert") == 0) return 1;
    if (strcmp(text, "plugAsSend") == 0) return 1;
    if (strcmp(text, "inPlace") == 0) return 1;
    return 0;
}

void RNoisePlugin::resampleTo48k(const float* input, float* output, int inputSamples, float ratio) {
    for (int i = 0; i < inputSamples; i++) {
        float outputIdx = i * ratio;
        int idx0 = (int)floorf(outputIdx);
        int idx1 = idx0 + 1;
        float frac = outputIdx - idx0;
        
        if (idx0 < 0) idx0 = 0;
        if (idx1 >= inputSamples) idx1 = inputSamples - 1;
        
        float sample = input[idx0] * (1.0f - frac) + input[idx1] * frac;
        output[i] = sample;
    }
}

void RNoisePlugin::resampleFrom48k(const float* input, float* output, int inputSamples, int outputSamples, float ratio) {
    for (int i = 0; i < outputSamples; i++) {
        float inputIdx = i / ratio;
        int idx0 = (int)floorf(inputIdx);
        int idx1 = idx0 + 1;
        float frac = inputIdx - idx0;
        
        if (idx0 < 0) idx0 = 0;
        if (idx1 >= inputSamples) idx1 = inputSamples - 1;
        
        float sample = input[idx0] * (1.0f - frac) + input[idx1] * frac;
        output[i] = sample;
    }
}

void RNoisePlugin::processRNNoiseFrame(float* left, float* right, int frameSize) {
    if (!m_rnnoiseLeft && !m_rnnoiseRight) return;
    
    float noiseReductionAmount = m_params[kParamNoiseReduction];
    
    float tempLeft[kFrameSize];
    float tempRight[kFrameSize];
    
    memcpy(tempLeft, left, frameSize * sizeof(float));
    memcpy(tempRight, right, frameSize * sizeof(float));
    
    for (int i = 0; i < frameSize; i++) {
        tempLeft[i] *= 32768.0f;
        tempRight[i] *= 32768.0f;
    }
    
    if (m_rnnoiseLeft) {
        rnnoise_process_frame(m_rnnoiseLeft, tempLeft, tempLeft);
    }
    if (m_rnnoiseRight) {
        rnnoise_process_frame(m_rnnoiseRight, tempRight, tempRight);
    }
    
    for (int i = 0; i < frameSize; i++) {
        tempLeft[i] /= 32768.0f;
        tempRight[i] /= 32768.0f;
    }
    
    for (int i = 0; i < frameSize; i++) {
        float dryLeft = left[i];
        float dryRight = right[i];
        float wetLeft = tempLeft[i];
        float wetRight = tempRight[i];
        
        left[i] = dryLeft * (1.0f - noiseReductionAmount) + wetLeft * noiseReductionAmount;
        right[i] = dryRight * (1.0f - noiseReductionAmount) + wetRight * noiseReductionAmount;
    }
}

void RNoisePlugin::processReplacing(float** inputs, float** outputs, VstInt32 sampleFrames) {
    float* inLeft = inputs[0];
    float* inRight = inputs[1];
    float* outLeft = outputs[0];
    float* outRight = outputs[1];
    
    float dryWet = m_params[kParamDryWet];
    bool useNoiseGate = m_params[kParamNoiseGateEnable] > 0.5f;
    
    if (!m_rnnoiseLeft && !m_rnnoiseRight) {
        if (inLeft != outLeft) memcpy(outLeft, inLeft, sampleFrames * sizeof(float));
        if (inRight != outRight) memcpy(outRight, inRight, sampleFrames * sizeof(float));
        return;
    }
    
    if (useNoiseGate && m_noiseGate.isEnabled()) {
        m_noiseGate.process(inputs, outputs, sampleFrames, 2);
        inLeft = outLeft;
        inRight = outRight;
    }
    
    for (int i = 0; i < sampleFrames; i++) {
        float dryL = inLeft[i];
        float dryR = inRight[i];
        float wetL = dryL;
        float wetR = dryR;
        
        outLeft[i] = dryL * (1.0f - dryWet) + wetL * dryWet;
        outRight[i] = dryR * (1.0f - dryWet) + wetR * dryWet;
    }
    
    const int chunkSize = kFrameSize;
    int numChunks = sampleFrames / chunkSize;
    int remaining = sampleFrames % chunkSize;
    
    for (int c = 0; c < numChunks; c++) {
        int startIdx = c * chunkSize;
        
        float chunkLeft[kFrameSize];
        float chunkRight[kFrameSize];
        
        for (int i = 0; i < chunkSize; i++) {
            chunkLeft[i] = inLeft[startIdx + i];
            chunkRight[i] = inRight[startIdx + i];
        }
        
        processRNNoiseFrame(chunkLeft, chunkRight, chunkSize);
        
        for (int i = 0; i < chunkSize; i++) {
            float dryL = inLeft[startIdx + i];
            float dryR = inRight[startIdx + i];
            float wetL = chunkLeft[i];
            float wetR = chunkRight[i];
            
            outLeft[startIdx + i] = dryL * (1.0f - dryWet) + wetL * dryWet;
            outRight[startIdx + i] = dryR * (1.0f - dryWet) + wetR * dryWet;
        }
    }
    
    if (remaining > 0) {
        int startIdx = numChunks * chunkSize;
        
        float chunkLeft[kFrameSize];
        float chunkRight[kFrameSize];
        
        for (int i = 0; i < kFrameSize; i++) {
            if (i < remaining) {
                chunkLeft[i] = inLeft[startIdx + i];
                chunkRight[i] = inRight[startIdx + i];
            } else {
                chunkLeft[i] = 0.0f;
                chunkRight[i] = 0.0f;
            }
        }
        
        processRNNoiseFrame(chunkLeft, chunkRight, kFrameSize);
        
        for (int i = 0; i < remaining; i++) {
            float dryL = inLeft[startIdx + i];
            float dryR = inRight[startIdx + i];
            float wetL = chunkLeft[i];
            float wetR = chunkRight[i];
            
            outLeft[startIdx + i] = dryL * (1.0f - dryWet) + wetL * dryWet;
            outRight[startIdx + i] = dryR * (1.0f - dryWet) + wetR * dryWet;
        }
    }
    
    for (int i = 0; i < sampleFrames; i++) {
        if (outLeft[i] > 1.0f) outLeft[i] = 1.0f;
        else if (outLeft[i] < -1.0f) outLeft[i] = -1.0f;
        
        if (outRight[i] > 1.0f) outRight[i] = 1.0f;
        else if (outRight[i] < -1.0f) outRight[i] = -1.0f;
    }
}

extern "C" {
    AEffect* VSTPluginMain(audioMasterCallback audioMaster) {
        if (!audioMaster) return nullptr;
        
        RNoisePlugin* effect = new RNoisePlugin(audioMaster);
        if (!effect) return nullptr;
        
        return effect->getAeffect();
    }
}
