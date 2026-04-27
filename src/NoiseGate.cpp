#include "NoiseGate.h"
#include <cstring>
#include <algorithm>

NoiseGate::NoiseGate()
    : m_sampleRate(48000.0f)
    , m_threshold(-40.0f)
    , m_ratio(10.0f)
    , m_attackMs(5.0f)
    , m_releaseMs(150.0f)
    , m_holdMs(100.0f)
    , m_enabled(false)
    , m_attackCoeff(0.0f)
    , m_releaseCoeff(0.0f)
    , m_holdSamples(0.0f)
    , m_holdCounter(0.0f)
    , m_envelope(0.0f)
    , m_gain(1.0f)
    , m_targetGain(1.0f)
    , m_gainReduction(0.0f)
    , m_gateState(GateClosed) {
    updateCoefficients();
}

NoiseGate::~NoiseGate() {
}

void NoiseGate::setSampleRate(float sampleRate) {
    m_sampleRate = sampleRate;
    updateCoefficients();
}

void NoiseGate::setThreshold(float threshold) {
    m_threshold = threshold;
}

void NoiseGate::setRatio(float ratio) {
    if (ratio < 1.0f) ratio = 1.0f;
    m_ratio = ratio;
}

void NoiseGate::setAttack(float attackMs) {
    m_attackMs = attackMs;
    updateCoefficients();
}

void NoiseGate::setRelease(float releaseMs) {
    m_releaseMs = releaseMs;
    updateCoefficients();
}

void NoiseGate::setHold(float holdMs) {
    m_holdMs = holdMs;
    updateCoefficients();
}

void NoiseGate::setEnabled(bool enabled) {
    m_enabled = enabled;
}

void NoiseGate::updateCoefficients() {
    m_attackCoeff = expf(-1.0f / (m_sampleRate * m_attackMs / 1000.0f));
    m_releaseCoeff = expf(-1.0f / (m_sampleRate * m_releaseMs / 1000.0f));
    m_holdSamples = m_sampleRate * m_holdMs / 1000.0f;
}

float NoiseGate::calculateEnvelope(const float* input, int sampleFrames) {
    float peak = 0.0f;
    
    for (int i = 0; i < sampleFrames; i++) {
        float absSample = fabsf(input[i]);
        if (absSample > peak) {
            peak = absSample;
        }
        
        if (absSample > m_envelope) {
            m_envelope = absSample;
        } else {
            m_envelope = m_envelope * m_releaseCoeff + absSample * (1.0f - m_releaseCoeff);
        }
    }
    
    return peak;
}

void NoiseGate::process(float** inputs, float** outputs, int sampleFrames, int numChannels) {
    if (!m_enabled) {
        for (int ch = 0; ch < numChannels; ch++) {
            if (inputs[ch] != outputs[ch]) {
                memcpy(outputs[ch], inputs[ch], sampleFrames * sizeof(float));
            }
        }
        m_gainReduction = 0.0f;
        return;
    }
    
    float thresholdLinear = powf(10.0f, m_threshold / 20.0f);
    
    float peak = 0.0f;
    for (int ch = 0; ch < numChannels; ch++) {
        for (int i = 0; i < sampleFrames; i++) {
            float absSample = fabsf(inputs[ch][i]);
            if (absSample > peak) peak = absSample;
        }
    }
    
    bool signalAboveThreshold = peak > thresholdLinear;
    
    switch (m_gateState) {
        case GateClosed:
            if (signalAboveThreshold) {
                m_gateState = GateOpening;
                m_holdCounter = 0.0f;
            }
            m_targetGain = 0.0f;
            break;
            
        case GateOpening:
            m_targetGain = 1.0f;
            if (m_gain >= 0.95f) {
                m_gateState = GateOpen;
            }
            m_holdCounter = 0.0f;
            break;
            
        case GateOpen:
            m_targetGain = 1.0f;
            if (!signalAboveThreshold) {
                m_holdCounter = 0.0f;
                m_gateState = GateHolding;
            }
            break;
            
        case GateHolding:
            m_targetGain = 1.0f;
            m_holdCounter += (float)sampleFrames;
            if (signalAboveThreshold) {
                m_holdCounter = 0.0f;
                m_gateState = GateOpen;
            } else if (m_holdCounter >= m_holdSamples) {
                m_gateState = GateClosing;
            }
            break;
            
        case GateClosing:
            m_targetGain = 0.0f;
            if (signalAboveThreshold) {
                m_gateState = GateOpening;
                m_holdCounter = 0.0f;
            }
            if (m_gain <= 0.05f) {
                m_gainState = GateClosed;
            }
            break;
    }
    
    float coeff = (m_targetGain > m_gain) ? m_attackCoeff : m_releaseCoeff;
    
    for (int i = 0; i < sampleFrames; i++) {
        m_gain = coeff * m_gain + (1.0f - coeff) * m_targetGain;
        
        for (int ch = 0; ch < numChannels; ch++) {
            outputs[ch][i] = inputs[ch][i] * m_gain;
        }
    }
    
    if (m_gain < 0.001f) {
        m_gainReduction = -60.0f;
    } else {
        m_gainReduction = 20.0f * log10f(m_gain);
    }
}

void NoiseGate::processMono(const float* input, float* output, int sampleFrames) {
    float* inputs[1] = { const_cast<float*>(input) };
    float* outputs[1] = { output };
    process(inputs, outputs, sampleFrames, 1);
}
