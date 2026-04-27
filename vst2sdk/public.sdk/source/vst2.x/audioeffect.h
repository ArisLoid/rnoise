#ifndef __audioeffect__
#define __audioeffect__

#include "aeffect.h"
#include <cstring>
#include <cmath>

class AudioEffect {
public:
    AudioEffect(audioMasterCallback audioMaster, int32_t numPrograms, int32_t numParams)
        : audioMaster(audioMaster) {
        effect = new AEffect();
        memset(effect, 0, sizeof(AEffect));
        
        effect->magic = kEffectMagic;
        effect->dispatcher = dispatcher;
        effect->setParameter = setParameter;
        effect->getParameter = getParameter;
        effect->numPrograms = numPrograms;
        effect->numParams = numParams;
        effect->numInputs = 2;
        effect->numOutputs = 2;
        effect->flags = effFlagsCanReplacing;
        effect->uniqueID = CCONST('R','N','O','I');
        effect->version = 2400;
        effect->object = this;
    }
    
    virtual ~AudioEffect() {
        delete effect;
    }
    
    AEffect* getAeffect() { return effect; }
    
    virtual intptr_t dispatcherProc(int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt) {
        switch (opcode) {
            case effOpen:
                return 0;
            case effClose:
                return 0;
            case effGetVstVersion:
                return 2400;
            default:
                return 0;
        }
    }
    
    virtual void processReplacing(float** inputs, float** outputs, int32_t sampleFrames) {
        for (int32_t i = 0; i < sampleFrames; i++) {
            outputs[0][i] = inputs[0][i];
            outputs[1][i] = inputs[1][i];
        }
    }
    
    virtual void setNumInputs(int32_t numInputs) { effect->numInputs = numInputs; }
    virtual void setNumOutputs(int32_t numOutputs) { effect->numOutputs = numOutputs; }
    virtual void setEffectName(const char* name) {
        if (name) strncpy(effectName, name, kVstMaxEffectNameLen);
    }
    virtual void canProcessReplacing() { effect->flags |= effFlagsCanReplacing; }
    
    virtual void setParameter(int32_t index, float value) {}
    virtual float getParameter(int32_t index) { return 0.0f; }
    
protected:
    AEffect* effect;
    audioMasterCallback audioMaster;
    char effectName[kVstMaxEffectNameLen];
    
    static intptr_t dispatcher(AEffect* effect, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt) {
        if (effect && effect->object) {
            AudioEffect* obj = static_cast<AudioEffect*>(effect->object);
            return obj->dispatcherProc(opcode, index, value, ptr, opt);
        }
        return 0;
    }
    
    static void setParameter(AEffect* effect, int32_t index, float value) {
        if (effect && effect->object) {
            AudioEffect* obj = static_cast<AudioEffect*>(effect->object);
            obj->setParameter(index, value);
        }
    }
    
    static float getParameter(AEffect* effect, int32_t index) {
        if (effect && effect->object) {
            AudioEffect* obj = static_cast<AudioEffect*>(effect->object);
            return obj->getParameter(index);
        }
        return 0.0f;
    }
};

#endif
