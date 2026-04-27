#ifndef __aeffectx__
#define __aeffectx__

#include "aeffect.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef kVstMaxVendorStrLen
#define kVstMaxVendorStrLen 64
#endif

#ifndef kVstMaxProductStrLen
#define kVstMaxProductStrLen 64
#endif

#define effGetVstVersion 8
#define effProcessEvents 9
#define effCanBeAutomated 26
#define effString2Parameter 27
#define effGetNumProgramCategories 28
#define effGetProgramNameIndexed 29
#define effGetPlugCategory 35
#define effGetVendorString 47
#define effGetProductString 48
#define effGetVendorVersion 49
#define effVendorSpecific 50
#define effCanDo 51
#define effGetTailSize 52
#define effGetInputProperties 33
#define effGetOutputProperties 34
#define effSetSpeakerArrangement 37

#define kPlugCategUnknown 0
#define kPlugCategEffect 1
#define kPlugCategSynth 2
#define kPlugCategAnalysis 3
#define kPlugCategMastering 4
#define kPlugCategSpacializer 5
#define kPlugCategRoomFx 6
#define kPlugSurroundFx 7
#define kPlugCategRestoration 8
#define kPlugCategOffLine 9
#define kPlugCategShell 10
#define kPlugCategGenerator 11

#define audioMasterGetTime 14
#define audioMasterProcessEvents 15
#define audioMasterTempoAt 16
#define audioMasterGetNumAutomatableParameters 17
#define audioMasterGetParameterQuantization 18
#define audioMasterIOChanged 19
#define audioMasterNeedIdle 20
#define audioMasterSizeWindow 21
#define audioMasterGetSampleRate 22
#define audioMasterGetBlockSize 23
#define audioMasterGetInputLatency 24
#define audioMasterGetOutputLatency 25
#define audioMasterGetCurrentProcessLevel 26
#define audioMasterGetAutomationState 27
#define audioMasterOfflineStart 28
#define audioMasterOfflineRead 29
#define audioMasterOfflineWrite 30
#define audioMasterOfflineGetCurrentPass 31
#define audioMasterOfflineGetCurrentMetaPass 32
#define audioMasterSetOutputSampleRate 33
#define audioMasterGetOutputSpeakerArrangement 34
#define audioMasterGetVendorString 35
#define audioMasterGetProductString 36
#define audioMasterGetVendorVersion 37
#define audioMasterVendorSpecific 38
#define audioMasterSetIcon 39
#define audioMasterCanDo 40
#define audioMasterGetLanguage 41
#define audioMasterOpenWindow 42
#define audioMasterCloseWindow 43
#define audioMasterGetDirectory 44
#define audioMasterUpdateDisplay 45
#define audioMasterBeginEdit 46
#define audioMasterEndEdit 47
#define audioMasterOpenFileSelector 48
#define audioMasterCloseFileSelector 49

#ifdef __cplusplus
}
#endif

#endif
