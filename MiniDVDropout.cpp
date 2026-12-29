// MiniDV Tape Dropout - OFX filter that shows what a camcorder shows when it cannot read parts of a DV tape.
//
// NTSC DV splits a 720x480 frame into 10 bands x 5 superblocks x 27 macroblocks (32x8 pixels each) and shuffles them over
// 10 tape tracks. Two heads read the tracks in turn, so a dirty head loses every other band. A block that cannot be read keeps
// its picture from the last frame that could be read. Everything here is a pure function of time, so scrubbing, multi-threaded
// rendering and re-rendering always give the same picture.
#include "ofx_min.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

// ---------------------------------------------------------------- the tape

const int COLS = 23, ROWS = 60, TRACKS = 10;   // the 23rd column is half as wide, its blocks are 16x16
const int MAX_AGE = 120;                       // shortcut: a block is stuck for at most 120 frames, raise it for longer freezes

struct Settings { double amount, stray, perMinute, length; int seed; };

static uint32_t mix(uint32_t h) { h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u; return h ^ (h >> 16); }
static double rnd(int seed, int a, int b, int c = 0, int d = 0) {
    uint32_t h = mix(0x9e3779b9u + (uint32_t)seed);
    for (int v : {a, b, c, d}) h = mix(h * 31u + (uint32_t)v + 0x7f4a7c15u);
    return h / 4294967296.0;
}

struct Block { int track, order; };            // where a macroblock sits on the tape
struct Layout {
    Block at[ROWS][COLS];
    Layout() {
        const int shift[5] = {0, 6, 2, 8, 4}, slot[5] = {3, 1, 0, 2, 4};   // DV's shuffling for 525 lines
        int inSuper[6][COLS], super[6][COLS], n[5] = {};
        for (int c = 0; c < COLS; c++) for (int i = 0; i < 6; i++) {       // superblocks are read in vertical zigzags
            int r = c % 2 ? 5 - i : i, s;
            if (c == 4 || c == 13) s = c / 9 * 2 + (r > 2); else s = c < 4 ? 0 : c < 9 ? 1 : c < 13 ? 2 : c < 18 ? 3 : 4;
            super[r][c] = s;
            inSuper[r][c] = c == 22 ? 24 + r / 2 : n[s]++;
        }
        for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) {
            int s = super[r % 6][c];
            at[r][c] = {(r / 6 - shift[s] + TRACKS) % TRACKS, inSuper[r % 6][c] * 5 + slot[s]};
        }
    }
};
static const Layout layout;

// Share of the blocks that each of the two heads cannot read in frame f; 1 = nothing at all.
static void headLoss(int f, double fps, const Settings &s, double loss[2]) {
    loss[0] = loss[1] = 0.05 * s.stray * s.stray;
    if (s.amount <= 0 || s.perMinute <= 0) return;
    double slotLen = 60 * fps / s.perMinute;
    int slot = (int)std::floor(f / slotLen);
    double len = std::min(slotLen, s.length * fps * (0.6 + 0.8 * rnd(s.seed, slot, 1)));
    double in = f - slot * slotLen - rnd(s.seed, slot, 2) * (slotLen - len);
    if (in < 0 || in >= len) return;
    int phase = (int)(in / (0.4 * fps)), dirty = rnd(s.seed, slot, 3) < 0.5;
    for (int h = 0; h < 2; h++) {
        double r = rnd(s.seed, slot, 4, phase, h);
        double p = h == dirty ? s.amount * (0.6 + 1.2 * r) : s.amount * s.amount * (1.5 * r - 0.35);
        p = std::min(1.0, std::max(loss[h], p));
        if (p > 0.15 && rnd(s.seed, f, 5, h) < 0.7 * p) p = 1;             // the picture updates in jerks
        loss[h] = p;
    }
}

static bool unreadable(int f, Block b, double p, int seed) {
    if (p >= 1) return true;
    int run = b.order / 8;                                                 // half of the damage comes in runs along the track
    return (rnd(seed, f, 6, b.track, run) < 0.5 ? rnd(seed, f, 7, b.track, run) : rnd(seed, f, 8, b.track, b.order)) < p;
}

// How many frames old each block of frame f is. `get(f)` returns the settings at frame f. Returns the highest age.
template <class Get> static int blockAges(int f, int first, double fps, Get get, int ages[ROWS][COLS]) {
    std::fill(&ages[0][0], &ages[0][0] + ROWS * COLS, 0);
    std::vector<std::pair<int, int>> stuck;
    for (int r = 0; r < ROWS; r++) for (int c = 0; c < COLS; c++) stuck.push_back({r, c});
    int age = 0;
    for (; f - age > first && age < MAX_AGE && !stuck.empty(); age++) {
        Settings s = get(f - age);
        double loss[2];
        headLoss(f - age, fps, s, loss);
        std::vector<std::pair<int, int>> still;
        for (auto &rc : stuck) {
            Block b = layout.at[rc.first][rc.second];
            if (unreadable(f - age, b, loss[b.track % 2], s.seed)) { ages[rc.first][rc.second] = age + 1; still.push_back(rc); }
        }
        stuck.swap(still);
    }
    return *std::max_element(&ages[0][0], &ages[0][0] + ROWS * COLS);
}

// ---------------------------------------------------------------- the OFX side

static OfxHost *host;
static const OfxPropertySuiteV1 *P;
static const OfxImageEffectSuiteV1 *E;
static const OfxParameterSuiteV1 *A;

struct Knob { const char *name, *label, *hint; double def, min, max; bool whole, animates; };
static const Knob knobs[] = {
    {"amount", "Damage", "How much of the picture breaks up during a glitch. Keyframe it to choose where glitches happen.", 0.7, 0, 1, false, true},
    {"stray", "Stray blocks", "Single stuck blocks between the glitches.", 0.2, 0, 1, false, true},
    {"perMinute", "Glitches per minute", "How often the tape glitches. 60 with a length of 2 seconds glitches all the time.", 10, 0, 60, false, false},
    {"length", "Glitch length (seconds)", "Average length of a glitch.", 1.5, 0.1, 10, false, false},
    {"seed", "Seed", "Another number gives other glitches.", 1, 0, 9999, true, false},
};

static Settings settingsAt(OfxParamSetHandle set, double t) {
    double v[5]; int seed = 1;
    for (int i = 0; i < 5; i++) {
        OfxParamHandle h; v[i] = knobs[i].def;
        if (A->paramGetHandle(set, knobs[i].name, &h, nullptr) != kOfxStatOK) continue;
        if (knobs[i].whole) A->paramGetValueAtTime(h, t, &seed); else A->paramGetValueAtTime(h, t, &v[i]);
    }
    return {v[0], v[1], v[2], v[3], seed};
}

struct Glitch { double time; int highest; int ages[ROWS][COLS]; OfxImageClipHandle source; };

static OfxStatus glitchFor(OfxImageEffectHandle fx, OfxPropertySetHandle inArgs, Glitch &g) {
    OfxPropertySetHandle clip; OfxParamSetHandle params;
    if (P->propGetDouble(inArgs, kOfxPropTime, 0, &g.time) || E->getParamSet(fx, &params)
        || E->clipGetHandle(fx, "Source", &g.source, nullptr) || E->clipGetPropertySet(g.source, &clip)) return kOfxStatFailed;
    double fps = 0, start = 0;
    if (P->propGetDouble(clip, "OfxImageEffectPropFrameRate", 0, &fps) || !(fps > 0)) fps = 30000 / 1001.0;
    if (P->propGetDouble(clip, "OfxImageEffectPropFrameRange", 0, &start) || !(start > -1e9 && start < 1e9)) start = 0;
    int f = (int)std::floor(g.time + 1e-4);
    double part = g.time - f;
    g.highest = blockAges(f, (int)std::ceil(start), fps, [&](int k) { return settingsAt(params, k + part); }, g.ages);
    return kOfxStatOK;
}

struct Picture {
    OfxPropertySetHandle h = nullptr; char *data = nullptr; int b[4] = {}, rowBytes = 0, pixel = 0;
    bool open(OfxImageClipHandle clip, double t) {
        if (E->clipGetImage(clip, t, nullptr, &h) != kOfxStatOK) { h = nullptr; return false; }
        void *d = nullptr; char *depth = nullptr, *comp = nullptr;
        if (P->propGetPointer(h, "OfxImagePropData", 0, &d) || !d || P->propGetIntN(h, "OfxImagePropBounds", 4, b)
            || P->propGetInt(h, "OfxImagePropRowBytes", 0, &rowBytes) || P->propGetString(h, "OfxImageEffectPropPixelDepth", 0, &depth)
            || P->propGetString(h, "OfxImageEffectPropComponents", 0, &comp)) return false;
        data = (char *)d;
        pixel = (!strcmp(comp, "OfxImageComponentRGBA") ? 4 : 0)
              * (!strcmp(depth, "OfxBitDepthByte") ? 1 : !strcmp(depth, "OfxBitDepthShort") ? 2 : !strcmp(depth, "OfxBitDepthFloat") ? 4 : 0);
        return pixel > 0;
    }
    char *at(int x, int y) const { return data + (ptrdiff_t)(y - b[1]) * rowBytes + (ptrdiff_t)(x - b[0]) * pixel; }
    bool holds(int x1, int x2, int y) const { return data && x1 >= b[0] && x2 <= b[2] && y >= b[1] && y < b[3]; }
    ~Picture() { if (h) E->clipReleaseImage(h); }
};

static OfxStatus render(OfxImageEffectHandle fx, OfxPropertySetHandle inArgs) {
    Glitch g; int win[4]; OfxImageClipHandle outClip;
    if (glitchFor(fx, inArgs, g) || P->propGetIntN(inArgs, "OfxImageEffectPropRenderWindow", 4, win)
        || E->clipGetHandle(fx, "Output", &outClip, nullptr)) return kOfxStatFailed;
    Picture out, now;
    if (!out.open(outClip, g.time) || !now.open(g.source, g.time)) return kOfxStatFailed;
    if (out.pixel != now.pixel) return kOfxStatErrFormat;
    int full[4];
    if (P->propGetIntN(out.h, "OfxImagePropRegionOfDefinition", 4, full) || full[2] <= full[0] || full[3] <= full[1]) memcpy(full, out.b, sizeof full);
    int w = full[2] - full[0], h = full[3] - full[1];
    std::map<int, Picture> old;                                            // only the older frames this picture really uses
    for (int y = std::max(win[1], out.b[1]); y < std::min(win[3], out.b[3]); y++) {
        if (E->abort(fx)) return kOfxStatOK;
        int row = std::min(ROWS - 1, std::max(0, (int)((int64_t)(full[3] - 1 - y) * ROWS / h)));   // OFX counts rows from the bottom
        for (int c = 0; c < COLS; c++) {
            int x1 = std::max({win[0], out.b[0], full[0] + (int)((int64_t)c * 2 * w / 45)});
            int x2 = std::min({win[2], out.b[2], full[0] + (int)std::min<int64_t>(w, (int64_t)(c + 1) * 2 * w / 45)});
            if (x1 >= x2) continue;
            const Picture *src = &now;
            if (int age = g.ages[row][c]) {
                auto it = old.find(age);
                if (it == old.end()) { it = old.try_emplace(age).first; it->second.open(g.source, g.time - age); }
                if (it->second.pixel == now.pixel && it->second.holds(x1, x2, y)) src = &it->second;
            }
            if (src->holds(x1, x2, y)) memcpy(out.at(x1, y), src->at(x1, y), (size_t)(x2 - x1) * out.pixel);
            else memset(out.at(x1, y), 0, (size_t)(x2 - x1) * out.pixel);
        }
    }
    return kOfxStatOK;
}

static OfxStatus describe(OfxImageEffectHandle fx) {
    OfxPropertySetHandle p;
    if (E->getPropertySet(fx, &p)) return kOfxStatFailed;
    P->propSetString(p, "OfxPropLabel", 0, "MiniDV Tape Dropout");
    P->propSetString(p, "OfxImageEffectPluginPropGrouping", 0, "MiniDV");
    P->propSetString(p, "OfxPropPluginDescription", 0, "Stuck bands and blocks like a MiniDV tape that cannot be read properly.");
    P->propSetString(p, "OfxImageEffectPropSupportedContexts", 0, "OfxImageEffectContextFilter");
    P->propSetString(p, "OfxImageEffectPropSupportedContexts", 1, "OfxImageEffectContextGeneral");
    int i = 0;
    for (const char *d : {"OfxBitDepthByte", "OfxBitDepthShort", "OfxBitDepthFloat"}) P->propSetString(p, "OfxImageEffectPropSupportedPixelDepths", i++, d);
    P->propSetInt(p, "OfxImageEffectPropTemporalClipAccess", 0, 1);
    P->propSetInt(p, "OfxImageEffectPropSupportsTiles", 0, 0);
    P->propSetInt(p, "OfxImageEffectPropSupportsMultiResolution", 0, 1);
    P->propSetString(p, "OfxImageEffectPluginRenderThreadSafety", 0, "OfxImageEffectRenderFullySafe");
    P->propSetInt(p, "OfxImageEffectPluginPropHostFrameThreading", 0, 0);
    return kOfxStatOK;
}

static OfxStatus describeInContext(OfxImageEffectHandle fx) {
    OfxPropertySetHandle p; OfxParamSetHandle params;
    for (const char *name : {"Source", "Output"}) {
        if (E->clipDefine(fx, name, &p)) return kOfxStatFailed;
        P->propSetString(p, "OfxImageEffectPropSupportedComponents", 0, "OfxImageComponentRGBA");
        P->propSetInt(p, "OfxImageEffectPropTemporalClipAccess", 0, name[0] == 'S');
    }
    if (E->getParamSet(fx, &params)) return kOfxStatFailed;
    for (const Knob &k : knobs) {
        if (A->paramDefine(params, k.whole ? "OfxParamTypeInteger" : "OfxParamTypeDouble", k.name, &p)) return kOfxStatFailed;
        P->propSetString(p, "OfxPropLabel", 0, k.label);
        P->propSetString(p, "OfxParamPropHint", 0, k.hint);
        P->propSetInt(p, "OfxParamPropAnimates", 0, k.animates);
        const char *names[] = {"OfxParamPropDefault", "OfxParamPropMin", "OfxParamPropMax", "OfxParamPropDisplayMin", "OfxParamPropDisplayMax"};
        double values[] = {k.def, k.min, k.max, k.min, k.max};
        for (int i = 0; i < 5; i++) if (k.whole) P->propSetInt(p, names[i], 0, (int)values[i]); else P->propSetDouble(p, names[i], 0, values[i]);
    }
    return kOfxStatOK;
}

static OfxStatus run(const char *action, const void *handle, OfxPropertySetHandle in, OfxPropertySetHandle out) {
    OfxImageEffectHandle fx = (OfxImageEffectHandle)handle;
    if (!strcmp(action, "OfxActionLoad")) {
        P = (const OfxPropertySuiteV1 *)host->fetchSuite(host->host, "OfxPropertySuite", 1);
        E = (const OfxImageEffectSuiteV1 *)host->fetchSuite(host->host, "OfxImageEffectSuite", 1);
        A = (const OfxParameterSuiteV1 *)host->fetchSuite(host->host, "OfxParameterSuite", 1);
        return P && E && A ? kOfxStatOK : kOfxStatErrMissingHostFeature;
    }
    if (!strcmp(action, "OfxActionDescribe")) return describe(fx);
    if (!strcmp(action, "OfxImageEffectActionDescribeInContext")) return describeInContext(fx);
    if (!strcmp(action, "OfxActionCreateInstance") || !strcmp(action, "OfxActionDestroyInstance")) return kOfxStatOK;
    if (!strcmp(action, "OfxImageEffectActionRender")) return render(fx, in);
    if (!strcmp(action, "OfxImageEffectActionGetFramesNeeded")) {
        Glitch g;
        if (glitchFor(fx, in, g)) return kOfxStatFailed;
        double range[2] = {g.time - g.highest, g.time};
        return P->propSetDoubleN(out, "OfxImageClipPropFrameRange_Source", 2, range);
    }
    if (!strcmp(action, "OfxImageEffectActionIsIdentity")) {               // nothing broken: the host can use the source as it is
        Glitch g;
        if (glitchFor(fx, in, g) || g.highest) return kOfxStatReplyDefault;
        P->propSetString(out, kOfxPropName, 0, "Source");
        P->propSetDouble(out, kOfxPropTime, 0, g.time);
        return kOfxStatOK;
    }
    return kOfxStatReplyDefault;
}

static OfxStatus entry(const char *action, const void *handle, OfxPropertySetHandle in, OfxPropertySetHandle out) {
    try { return run(action, handle, in, out); } catch (...) { return kOfxStatErrUnknown; }   // never throw into the editor
}

static OfxPlugin plugin = {"OfxImageEffectPluginAPI", 1, "local.minidv.TapeDropout", 1, 0, [](OfxHost *h) { host = h; }, entry};
extern "C" __declspec(dllexport) int OfxGetNumberOfPlugins(void) { return 1; }
extern "C" __declspec(dllexport) OfxPlugin *OfxGetPlugin(int n) { return n == 0 ? &plugin : nullptr; }
