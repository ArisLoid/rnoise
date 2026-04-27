#ifndef __audioeffectx__
#define __audioeffectx__

#include "audioeffect.h"
#include "aeffectx.h"
#include <cstdio>

class AudioEffectX : public AudioEffect {
public:
    AudioEffectX(audioMasterCallback audioMaster, int32_t numPrograms, int32_t numParams)
        : AudioEffect(audioMaster, numPrograms, numParams) {
        effect->flags |= effFlagsHasEditor;
    }
    
    virtual ~AudioEffectX() {}
    
    intptr_t dispatcherProc(int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt) override {
        switch (opcode) {
            case effCanDo:
                return canDo((const char*)ptr);
            case effGetPlugCategory:
                return getPlugCategory();
            case effGetVendorString:
                strcpy((char*)ptr, vendorString);
                return 1;
            case effGetProductString:
                strcpy((char*)ptr, productString);
                return 1;
            case effGetVendorVersion:
                return vendorVersion;
            case effGetParamName:
                getParameterName(index, (char*)ptr);
                return 1;
            case effGetParamDisplay:
                getParameterDisplay(index, (char*)ptr);
                return 1;
            case effGetParamLabel:
                getParameterLabel(index, (char*)ptr);
                return 1;
            case effGetProgramName:
                getProgramName((char*)ptr);
                return 1;
            case effCanBeAutomated:
                return canParameterBeAutomated(index);
            default:
                return AudioEffect::dispatcherProc(opcode, index, value, ptr, opt);
        }
    }
    
    virtual int32_t canDo(const char* text) { return 0; }
    virtual int32_t getPlugCategory() { return kPlugCategEffect; }
    virtual void getParameterName(int32_t index, char* label) { label[0] = 0; }
    virtual void getParameterDisplay(int32_t index, char* text) {
        sprintf(text, "%.2f", getParameter(index));
    }
    virtual void getParameterLabel(int32_t index, char* label) { label[0] = 0; }
    virtual void getProgramName(char* name) { name[0] = 0; }
    virtual bool canParameterBeAutomated(int32_t index) { return true; }
    
protected:
    char vendorString[kVstMaxVendorStrLen];
    char productString[kVstMaxProductStrLen];
    int32_t vendorVersion;
};

#endif
