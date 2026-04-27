#include "audioeffect.h"

AudioEffect::AudioEffect(audioMasterCallback audioMaster, int32_t numPrograms, int32_t numParams)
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

AudioEffect::~AudioEffect() {
    delete effect;
}

intptr_t AudioEffect::dispatcherProc(int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt) {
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

void AudioEffect::processReplacing(float** inputs, float** outputs, int32_t sampleFrames) {
    for (int32_t i = 0; i < sampleFrames; i++) {
        outputs[0][i] = inputs[0][i];
        outputs[1][i] = inputs[1][i];
    }
}
