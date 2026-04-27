#ifndef __RNOISEPLUGIN_H__
#define __RNOISEPLUGIN_H__

#include "audioeffectx.h"
#include "NoiseGate.h"

extern "C" {
#include "rnnoise.h"
}

#define kNumParameters 10
#define kFrameSize 480

enum Parameters {
    kParamNoiseReduction = 0,
    kParamMaxAttenuation,
    kParamNoiseGateEnable,
    kParamNoiseGateThreshold,
    kParamNoiseGateAttack,
    kParamNoiseGateRelease,
    kParamNoiseGateHold,
    kParamNoiseGateRatio,
    kParamVADThreshold,
    kParamDryWet
};

class RNoisePlugin : public AudioEffectX {
public:
    RNoisePlugin(audioMasterCallback audioMaster);
    ~RNoisePlugin();
    
    void processReplacing(float** inputs, float** outputs, VstInt32 sampleFrames) override;
    
    void setParameter(VstInt32 index, float value) override;
    float getParameter(VstInt32 index) override;
    
    void getParameterName(VstInt32 index, char* label) override;
    void getParameterDisplay(VstInt32 index, char* text) override;
    void getParameterLabel(VstInt32 index, char* label) override;
    
    VstInt32 getPlugCategory() override;
    bool getEffectName(char* name) override;
    bool getVendorString(char* text) override;
    bool getProductString(char* text) override;
    VstInt32 getVendorVersion() override;
    
    VstInt32 canDo(char* text) override;
    
private:
    float m_params[kNumParameters];
    
    DenoiseState* m_rnnoiseLeft;
    DenoiseState* m_rnnoiseRight;
    
    NoiseGate m_noiseGate;
    
    float m_sampleRate;
    VstInt32 m_blockSize;
    
    float* m_resampleBufferLeft;
    float* m_resampleBufferRight;
    int m_resampleBufferSize;
    
    float* m_inputAccumulatorLeft;
    float* m_inputAccumulatorRight;
    int m_inputAccumulatorPos;
    int m_inputAccumulatorSize;
    
    float* m_outputAccumulatorLeft;
    float* m_outputAccumulatorRight;
    int m_outputAccumulatorPos;
    int m_outputAccumulatorSize;
    
    float m_resampleRatio;
    
    void initRNNoise();
    void cleanupRNNoise();
    
    void resampleTo48k(const float* input, float* output, int inputSamples, float ratio);
    void resampleFrom48k(const float* input, float* output, int inputSamples, int outputSamples, float ratio);
    
    void processRNNoiseFrame(float* left, float* right, int frameSize);
};

#endif
