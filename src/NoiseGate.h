#ifndef __NOISEGATE_H__
#define __NOISEGATE_H__

#include <cmath>

class NoiseGate {
public:
    NoiseGate();
    ~NoiseGate();
    
    void setSampleRate(float sampleRate);
    void setThreshold(float threshold);
    void setRatio(float ratio);
    void setAttack(float attackMs);
    void setRelease(float releaseMs);
    void setHold(float holdMs);
    void setEnabled(bool enabled);
    
    void process(float** inputs, float** outputs, int sampleFrames, int numChannels);
    void processMono(const float* input, float* output, int sampleFrames);
    
    float getThreshold() const { return m_threshold; }
    float getRatio() const { return m_ratio; }
    float getAttack() const { return m_attackMs; }
    float getRelease() const { return m_releaseMs; }
    float getHold() const { return m_holdMs; }
    bool isEnabled() const { return m_enabled; }
    
    float getCurrentGainReduction() const { return m_gainReduction; }
    bool isGateOpen() const { return m_gateState == GateOpen || m_gateState == GateOpening; }
    
private:
    enum GateState {
        GateClosed = 0,
        GateOpening,
        GateOpen,
        GateHolding,
        GateClosing
    };
    
    float m_sampleRate;
    float m_threshold;
    float m_ratio;
    float m_attackMs;
    float m_releaseMs;
    float m_holdMs;
    bool m_enabled;
    
    float m_attackCoeff;
    float m_releaseCoeff;
    float m_holdSamples;
    float m_holdCounter;
    
    float m_envelope;
    float m_gain;
    float m_targetGain;
    float m_gainReduction;
    
    GateState m_gateState;
    
    float calculateEnvelope(const float* input, int sampleFrames);
    void updateCoefficients();
};

#endif
