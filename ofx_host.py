"""Runs MiniDVDropout.ofx on a folder of PNG frames, without a video editor.
python ofx_host.py <frame folder> <first> <last> <output folder> [fps=30] [setting=value ...]
Settings: amount, stray, perMinute, length, seed. Frames are named 0001.png, 0002.png, ...     python ofx_host.py --test"""
import ctypes as C, os, sys
import cv2, numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
OFX = os.path.join(HERE, "MiniDVDropout.ofx.bundle", "Contents", "Win64", "MiniDVDropout.ofx")
V, S, I, D = C.c_void_p, C.c_char_p, C.c_int, C.c_double
PV, PI, PD = C.POINTER(V), C.POINTER(I), C.POINTER(D)
F = lambda *a: C.CFUNCTYPE(I, *a)
objs, keep = {}, []


def new(**k):                              # every handle is a number that leads to a dictionary
    n = max(objs, default=0) + 1; objs[n] = k; return n


def setp(h, name, i, v):
    objs[h].setdefault(name, {})[i] = v; return 0


def getp(h, name, i, out):
    try: out[0] = objs[h][name][i]
    except KeyError: return 9
    return 0



def suite(order, **fn):                    # a table of functions in the official order, unused places stay empty
    t = (V * len(order))()
    for i, n in enumerate(order):
        if n in fn: keep.append(fn[n]); t[i] = C.cast(fn[n], V)
    keep.append(t); return C.addressof(t)


class Host:
    """`frames(t)` returns a height x width x 4 picture, top row first, or None. `values` holds the settings."""
    def __init__(self, frames, first, last, fps, values=None):
        self.frames, self.values, self.first, self.live, self.asked, self.bufs = frames, values or {}, first, 0, set(), {}
        self.params, self.clips = {}, {b"Source": new(), b"Output": new()}
        src = objs[self.clips[b"Source"]]
        src["OfxImageEffectPropFrameRate".encode()] = {0: fps}; src[b"OfxImageEffectPropFrameRange"] = {0: first, 1: last}
        self.fx = new(); self.out = None; me = self

        def fetch(_, name, ver): return {b"OfxPropertySuite": prop, b"OfxImageEffectSuite": eff, b"OfxParameterSuite": par}.get(name)
        def many(h, name, n, out): return max(getp(h, name, i, C.cast(C.addressof(out.contents) + i * C.sizeof(out._type_), C.POINTER(out._type_))) for i in range(n))
        def setmany(h, name, n, v): return max(setp(h, name, i, v[i]) for i in range(n))
        def put(out, v): out[0] = v; return 0
        def clip_handle(_, name, clip, props):
            clip[0] = self.clips[name]
            if props: props[0] = self.clips[name]
            return 0
        def get_image(clip, t, region, out):
            if clip == me.clips[b"Output"]: a = me.out
            else:
                me.asked.add(t); a = me.frames(t)
                if a is None: return 1
                a = a[::-1].copy()                                   # OFX pictures start at the bottom
            h, w = a.shape[:2]; me.live += 1
            depth = {1: b"OfxBitDepthByte", 2: b"OfxBitDepthShort", 4: b"OfxBitDepthFloat"}[a.itemsize]
            i = new(); me.bufs[i] = a; out[0] = i; q = {0: 0, 1: 0, 2: w, 3: h}
            objs[i].update({b"OfxImagePropData": {0: a.ctypes.data}, b"OfxImagePropBounds": q, b"OfxImagePropRegionOfDefinition": q,
                            b"OfxImagePropRowBytes": {0: a.strides[0]}, b"OfxImageEffectPropPixelDepth": {0: depth},
                            b"OfxImageEffectPropComponents": {0: b"OfxImageComponentRGBA"}})
            return 0
        def release(i): me.live -= 1; del objs[i], me.bufs[i]; return 0
        def define(_, kind, name, out): me.params[name] = out[0] = new(kind=kind, name=name); return 0
        def param_handle(_, name, out, props):
            if name not in me.params: return 9
            out[0] = me.params[name]; return 0
        def value(h, t, out):
            p = objs[h]; v = me.values.get(p["name"].decode(), p[b"OfxParamPropDefault"][0]); v = v(t) if callable(v) else v
            if p["kind"] == b"OfxParamTypeInteger": C.cast(out, PI)[0] = int(v)
            else: C.cast(out, PD)[0] = v
            return 0

        prop = suite("SP SS SD SI SPN SSN SDN SIN GP GS GD GI GPN GSN GDN GIN R DIM".split(),
                     SS=F(V, S, I, S)(setp), SD=F(V, S, I, D)(setp), SI=F(V, S, I, I)(setp), SDN=F(V, S, I, PD)(setmany),
                     GP=F(V, S, I, PV)(getp), GS=F(V, S, I, C.POINTER(S))(getp), GD=F(V, S, I, PD)(getp), GI=F(V, S, I, PI)(getp), GIN=F(V, S, I, PI)(many))
        eff = suite("props params define handle clipprops image release rod abort a b c d".split(),
                    props=F(V, PV)(lambda _, o: put(o, me.fx)), params=F(V, PV)(lambda _, o: put(o, me.fx)), define=F(V, S, PV)(lambda _, n, o: put(o, me.clips[n])), handle=F(V, S, PV, PV)(clip_handle),
                    clipprops=F(V, PV)(lambda c, o: put(o, c)), image=F(V, D, V, PV)(get_image), release=F(V)(release), abort=F(V)(lambda _: 0))
        par = suite("define handle setprops props get getat x1 x2 x3 x4 x5 x6 x7 x8 x9 x10 x11 x12".split(),
                    define=F(V, S, S, PV)(define), handle=F(V, S, PV, PV)(param_handle), getat=F(V, D, V)(value))

        self.dll = C.CDLL(OFX); self.dll.OfxGetPlugin.restype = V
        p = C.cast(self.dll.OfxGetPlugin(0), V).value
        rd = lambda off, t: t.from_address(p + off).value
        assert (rd(0, S), rd(8, I)) == (b"OfxImageEffectPluginAPI", 1)
        fetch = C.CFUNCTYPE(V, V, S, I)(fetch); h = (V * 2)(new(), C.cast(fetch, V)); keep.extend([fetch, h])
        C.CFUNCTYPE(None, V)(rd(32, V))(C.addressof(h))
        self.main = C.CFUNCTYPE(I, S, V, V, V)(rd(40, V))
        for a in (b"OfxActionLoad", b"OfxActionDescribe", b"OfxImageEffectActionDescribeInContext", b"OfxActionCreateInstance"):
            assert self.main(a, self.fx, new(), new()) == 0, a

    def call(self, action, t, **k):
        a, out = new(**{"x": 0}), new(); objs[a][b"OfxPropTime"] = {0: float(t)}
        if "win" in k: objs[a][b"OfxImageEffectPropRenderWindow"] = dict(enumerate(k["win"]))
        r = self.main(action, self.fx, a, out); o = objs.pop(out); del objs[a]; return r, o

    def render(self, t):
        """What an editor does: ask whether anything changes, ask which frames are needed, then render."""
        now = self.frames(t); r, o = self.call(b"OfxImageEffectActionIsIdentity", t)
        if r == 0: assert o[b"OfxPropName"][0] == b"Source" and o[b"OfxPropTime"][0] == t; return now, 0
        assert r == 14, r
        r, o = self.call(b"OfxImageEffectActionGetFramesNeeded", t); lo, hi = o[b"OfxImageClipPropFrameRange_Source"].values()
        self.asked.clear(); h, w = now.shape[:2]; self.out = np.zeros_like(now)
        r, _ = self.call(b"OfxImageEffectActionRender", t, win=(0, 0, w, h)); assert r == 0, r
        assert self.live == 0, "pictures not given back"; assert lo >= self.first and hi == t and lo <= min(self.asked) and max(self.asked) == t
        return self.out[::-1], int(hi - lo)


def test():
    H, W = 480, 720; f0, f1 = 10, 309
    def flat(t):                           # every pixel holds its frame number, position goes in the other channels
        a = np.zeros((H, W, 4), np.float32); a[..., 0] = t; a[..., 1] = np.arange(H)[:, None]; a[..., 2] = np.arange(W); return a
    def run(**v):                          # -> per frame: how old every pixel is, how far back the plugin looked
        q = Host(flat, f0, f1, 15.0, v); r = []
        for t in range(f0, f1 + 1):
            o, n = q.render(t); assert (o[..., 1:3] == flat(0)[..., 1:3]).all(), "blocks must stay in their place"
            r.append(((t - o[..., 0]).astype(np.int16), n))
        return r
    r = run(); age = np.array([x[0] for x in r]); assert (age >= 0).all()
    assert (age[0] == 0).all() and all((age[k] <= k).all() for k in range(len(age))), "nothing from before the clip starts"
    assert age.max() > 3 and (age.max((1, 2)) == 0).any(), "glitches and clean stretches"
    b = age[:, ::8, :]; assert (np.repeat(b, 8, 1) == age).all(), "blocks are 8 lines tall"
    assert (np.repeat(age[:, :, 0:704:32], 32, 2) == age[:, :, :704]).all(), "and 32 wide"
    assert all(np.array_equal(x[0], y[0]) for x, y in zip(r, run())), "same settings, same picture"
    assert not all(np.array_equal(x[0], y[0]) for x, y in zip(r, run(seed=2)))
    assert max(x[1] for x in run(amount=0, stray=0)) == 0, "no damage = untouched"
    full = run(amount=1, perMinute=60, length=10, stray=0); assert max(x[1] for x in full) <= 120
    half = run(amount=lambda t: float(t >= 150), stray=0, perMinute=60, length=2)
    assert all(half[t - f0][1] == 0 for t in range(f0, 150)) and any(x[1] for x in half[140:]), "keyframes decide where it glitches"
    for w, h in ((1920, 1080), (1440, 1080), (320, 240), (45, 61)):      # any size and pixel depth
        for ty in (np.uint8, np.uint16, np.float32):
            g = lambda t: np.full((h, w, 4), t, ty); q = Host(g, 0, 60, 30.0, dict(perMinute=60, length=2, amount=1))
            o = [q.render(t)[0] for t in (30, 45)]; assert all(x.min() >= 0 and x.max() <= t for x, t in zip(o, (30, 45)))
    q = Host(lambda t: None if t < 40 else flat(t), f0, f1, 15.0, dict(perMinute=60, length=2, amount=1))
    assert (q.render(45)[0][..., 0] >= 40).all(), "a frame the editor cannot deliver is replaced by the current one"
    print("all tests passed | share of frames with damage", round(float((age.max((1, 2)) > 0).mean()), 2), "| oldest block", int(age.max()),
          "| most frames read for one picture", max(len(np.unique(a)) for a in age))


if __name__ == "__main__":
    if sys.argv[1:] == ["--test"]: test(); sys.exit()
    src, a, b, dst = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    cache = {}
    def frames(t):
        t = int(t)
        if t not in cache:
            if len(cache) > 150: cache.pop(next(iter(cache)))
            i = cv2.imread(os.path.join(src, f"{t:04d}.png")); assert i is not None, t; cache[t] = cv2.cvtColor(i, cv2.COLOR_BGR2BGRA)
        return cache[t]
    given = {k: float(v) for k, v in (x.split("=") for x in sys.argv[5:])}; host = Host(frames, a, b, given.pop("fps", 30.0), given); os.makedirs(dst, exist_ok=True); log = []
    for t in range(a, b + 1):
        o, n = host.render(t); log.append(n); cv2.imwrite(os.path.join(dst, f"{t:04d}.png"), o[..., :3], [cv2.IMWRITE_PNG_COMPRESSION, 1])
    print(os.path.basename(src), "frames", len(log), "with damage", sum(n > 0 for n in log), "oldest", max(log))
