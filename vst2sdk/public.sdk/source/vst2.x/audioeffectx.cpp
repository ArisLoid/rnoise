#include "audioeffectx.h"

AudioEffectX::AudioEffectX(audioMasterCallback audioMaster, int32_t numPrograms, int32_t numParams)
    : AudioEffect(audioMaster, numPrograms, numParams) {
    effect->flags |= effFlagsHasEditor;
}

intptr_t AudioEffectX::dispatcherProc(int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt) {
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

int32_t AudioEffectX::canDo(const char* text) { return 0; }
int32_t AudioEffectX::getPlugCategory() { return kPlugCategEffect; }
void AudioEffectX::getParameterName(int32_t index, char* label) { label[0] = 0; }
void AudioEffectX::getParameterDisplay(int32_t index, char* text) {
    sprintf(text, "%.2f", getParameter(index));
}
void AudioEffectX::getParameterLabel(int32_t index, char* label) { label[0] = 0; }
void AudioEffectX::getProgramName(char* name) { name[0] = 0; }
bool AudioEffectX::canParameterBeAutomated(int32_t index) { return true; }
