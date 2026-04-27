#ifndef __aeffect__
#define __aeffect__

#ifdef __cplusplus
extern "C" {
#endif

#ifndef CCONST
#define CCONST(a,b,c,d) \
    ((int32_t)(((unsigned char)a)<<24) | \
    ((int32_t)(((unsigned char)b)<<16)) | \
    ((int32_t)(((unsigned char)c)<<8)) | \
    ((int32_t)((unsigned char)d)))
#endif

#ifndef kVstMaxProgNameLen
#define kVstMaxProgNameLen 24
#endif

#ifndef kVstMaxParamStrLen
#define kVstMaxParamStrLen 8
#endif

#ifndef kVstMaxVendorStrLen
#define kVstMaxVendorStrLen 64
#endif

#ifndef kVstMaxProductStrLen
#define kVstMaxProductStrLen 64
#endif

#ifndef kVstMaxEffectNameLen
#define kVstMaxEffectNameLen 32
#endif

typedef intptr_t (*audioMasterCallback)(void* effect, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt);
typedef intptr_t (*AEffectDispatcherProc)(void* effect, int32_t opcode, int32_t index, intptr_t value, void* ptr, float opt);
typedef void (*AEffectProcessProc)(void* effect, float** inputs, float** outputs, int32_t sampleFrames);
typedef void (*AEffectSetParameterProc)(void* effect, int32_t index, float parameter);
typedef float (*AEffectGetParameterProc)(void* effect, int32_t index);

typedef struct AEffect {
    int32_t magic;
    int32_t numPrograms;
    int32_t numParams;
    int32_t numInputs;
    int32_t numOutputs;
    int32_t flags;
    void* resvd1;
    void* resvd2;
    int32_t initialDelay;
    int32_t _32bit_extension;
    float _fptr;
    int32_t version;
    AEffectDispatcherProc dispatcher;
    AEffectProcessProc process;
    AEffectSetParameterProc setParameter;
    AEffectGetParameterProc getParameter;
    int32_t future[56];
    void* object;
    void* user;
    int32_t uniqueID;
    int32_t version_2;
    char* processName;
} AEffect;

typedef float** AudioEffectX;

#define kEffectMagic CCONST('V','s','t','P')

#define effFlagsHasEditor 1
#define effFlagsHasClip 2
#define effFlagsCanReplacing 4
#define effFlagsProgramChunks 5
#define effFlagsIsSynth 8
#define effFlagsNoSoundInStop 16
#define effFlagsExtIsAsync 64
#define effFlagsExtHasBuffer 128

#define effOpen 0
#define effClose 1
#define effSetProgram 2
#define effGetProgram 3
#define effSetProgramName 4
#define effGetProgramName 5
#define effGetParamLabel 6
#define effGetParamDisplay 7
#define effGetParamName 8
#define effSetSampleRate 10
#define effSetBlockSize 11
#define effMainsChanged 12
#define effEditGetRect 13
#define effEditOpen 14
#define effEditClose 15
#define effEditIdle 19
#define effGetChunk 23
#define effSetChunk 24

#define audioMasterAutomate 0
#define audioMasterVersion 1
#define audioMasterCurrentId 2
#define audioMasterIdle 3

#ifdef __cplusplus
}
#endif

#endif
