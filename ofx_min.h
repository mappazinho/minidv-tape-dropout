// The part of the OFX 1.x interface this plugin uses. Function order matches the official headers
// (github.com/AcademySoftwareFoundation/openfx, include/*.h); functions that are not used here are kept as `void *` places.
#pragma once
#include <cstddef>
typedef int OfxStatus;
typedef double OfxTime;
typedef struct OfxPropertySetStruct *OfxPropertySetHandle;
typedef struct OfxImageEffectStruct *OfxImageEffectHandle;
typedef struct OfxImageClipStruct *OfxImageClipHandle;
typedef struct OfxParamStruct *OfxParamHandle;
typedef struct OfxParamSetStruct *OfxParamSetHandle;
struct OfxRectD { double x1, y1, x2, y2; };

const OfxStatus kOfxStatOK = 0, kOfxStatFailed = 1, kOfxStatErrUnknown = 3, kOfxStatErrMissingHostFeature = 4, kOfxStatErrFormat = 7,
                kOfxStatReplyDefault = 14;
#define kOfxPropTime "OfxPropTime"
#define kOfxPropName "OfxPropName"

struct OfxHost {
    OfxPropertySetHandle host;
    const void *(*fetchSuite)(OfxPropertySetHandle host, const char *suite, int version);
};
struct OfxPlugin {
    const char *pluginApi;
    int apiVersion;
    const char *pluginIdentifier;
    unsigned int pluginVersionMajor, pluginVersionMinor;
    void (*setHost)(OfxHost *);
    OfxStatus (*mainEntry)(const char *action, const void *handle, OfxPropertySetHandle in, OfxPropertySetHandle out);
};
struct OfxPropertySuiteV1 {
    void *propSetPointer;
    OfxStatus (*propSetString)(OfxPropertySetHandle, const char *, int, const char *);
    OfxStatus (*propSetDouble)(OfxPropertySetHandle, const char *, int, double);
    OfxStatus (*propSetInt)(OfxPropertySetHandle, const char *, int, int);
    void *propSetPointerN, *propSetStringN;
    OfxStatus (*propSetDoubleN)(OfxPropertySetHandle, const char *, int, const double *);
    void *propSetIntN;
    OfxStatus (*propGetPointer)(OfxPropertySetHandle, const char *, int, void **);
    OfxStatus (*propGetString)(OfxPropertySetHandle, const char *, int, char **);
    OfxStatus (*propGetDouble)(OfxPropertySetHandle, const char *, int, double *);
    OfxStatus (*propGetInt)(OfxPropertySetHandle, const char *, int, int *);
    void *propGetPointerN, *propGetStringN, *propGetDoubleN;
    OfxStatus (*propGetIntN)(OfxPropertySetHandle, const char *, int, int *);
    void *propReset, *propGetDimension;
};
struct OfxImageEffectSuiteV1 {
    OfxStatus (*getPropertySet)(OfxImageEffectHandle, OfxPropertySetHandle *);
    OfxStatus (*getParamSet)(OfxImageEffectHandle, OfxParamSetHandle *);
    OfxStatus (*clipDefine)(OfxImageEffectHandle, const char *, OfxPropertySetHandle *);
    OfxStatus (*clipGetHandle)(OfxImageEffectHandle, const char *, OfxImageClipHandle *, OfxPropertySetHandle *);
    OfxStatus (*clipGetPropertySet)(OfxImageClipHandle, OfxPropertySetHandle *);
    OfxStatus (*clipGetImage)(OfxImageClipHandle, OfxTime, const OfxRectD *, OfxPropertySetHandle *);
    OfxStatus (*clipReleaseImage)(OfxPropertySetHandle);
    void *clipGetRegionOfDefinition;
    int (*abort)(OfxImageEffectHandle);
    void *imageMemoryAlloc, *imageMemoryFree, *imageMemoryLock, *imageMemoryUnlock;
};
struct OfxParameterSuiteV1 {
    OfxStatus (*paramDefine)(OfxParamSetHandle, const char *type, const char *name, OfxPropertySetHandle *);
    OfxStatus (*paramGetHandle)(OfxParamSetHandle, const char *, OfxParamHandle *, OfxPropertySetHandle *);
    void *paramSetGetPropertySet, *paramGetPropertySet, *paramGetValue;
    OfxStatus (*paramGetValueAtTime)(OfxParamHandle, OfxTime, ...);
    void *paramGetDerivative, *paramGetIntegral, *paramSetValue, *paramSetValueAtTime, *paramGetNumKeys, *paramGetKeyTime,
         *paramGetKeyIndex, *paramDeleteKey, *paramDeleteAllKeys, *paramCopy, *paramEditBegin, *paramEditEnd;
};
