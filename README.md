# MiniDV Tape Dropout

An OFX video effect that breaks your picture the way a dirty or worn MiniDV tape does: frozen bands, stuck blocks, and pieces of the last shot hanging over the new one.

![A home video with MiniDV tape dropout](docs/demo.gif)

![The same frame without and with the effect](docs/before-after.jpg)

It isn't a glitch overlay and it doesn't scatter random squares. It copies how DV puts a frame on tape, so the damage lands where a real camcorder would put it. All the wrong pieces come from your own footage.

## Install

You need 64-bit Windows and a video editor that supports OFX plugins.

1. Download **[MiniDVDropoutSetup.exe](https://github.com/mappazinho/minidv-tape-dropout/releases/latest/download/MiniDVDropoutSetup.exe)**.
2. Close your video editor, run the setup and click **Install**.
3. Open your editor and look for **MiniDV Tape Dropout** in the video effects.

Windows may warn you because the setup isn't signed. If it does, click **More info**, then **Run anyway**. The code for it is in [`setup.cpp`](setup.cpp).

To update or remove the plugin, run the setup again.

If you'd rather not run a setup, copy the `MiniDVDropout.ofx.bundle` folder to `C:\Program Files\Common Files\OFX\Plugins` yourself.

It works in VEGAS Pro 2026. Other OFX editors haven't been tried. The editor has to let effects read earlier frames ("temporal clip access").

## Settings

| Setting | What it does | Default |
|---|---|---|
| **Damage** | How much of the picture breaks up during a glitch. Can be keyframed. | 0.7 |
| **Stray blocks** | Single stuck blocks between the glitches. Can be keyframed. | 0.2 |
| **Glitches per minute** | How often the tape glitches. | 10 |
| **Glitch length** | Average length of a glitch, in seconds. | 1.5 |
| **Seed** | Another number gives different glitches. | 1 |

![Damage at 0.4, 0.7 and 1](docs/damage.jpg)

**To choose where it glitches:** set *Glitches per minute* to 60 and *Glitch length* to 2, so it glitches all the time. Then keyframe *Damage* between 0 and whatever you like.

**It shows best when something moves.** A stuck block keeps its old picture, so you won't see it in a still shot. Pans and cuts look the worst, in a good way. To let a glitch carry one shot over into the next, put the effect on something that contains the cut, such as a rendered clip or a nested timeline.

**Preview can be slow during a glitch**, because one picture may need more than a dozen earlier frames.

## How it works

- NTSC DV cuts a 720×480 frame into blocks of 32×8 pixels, and groups them into 10 bands of 5 "superblocks". The plugin scales that grid to your video's size.
- Those blocks are shuffled over 10 tracks on the tape, and two heads take turns reading them. When one head is dirty, every other band goes missing.
- A camcorder hides a block it can't read by leaving the previous one on screen. So for every block, the plugin looks back to the last frame where that block could be read, and shows that.

The result depends only on the frame number and the settings. The same project always renders the same way.

It only does the NTSC layout (no PAL), and it doesn't touch the sound.

## Build it yourself

With Visual Studio and its C++ tools installed, run `build.cmd`. It makes the plugin and the setup, and there is nothing else to download.

`ofx_host.py` runs the plugin without a video editor. It needs Python with `numpy` and `opencv-python`:

```
python ofx_host.py --test
python ofx_host.py my_frames 1 120 glitched_frames fps=30 amount=0.8 seed=3
```

The second line reads `my_frames/0001.png` to `0120.png` and writes the damaged frames to `glitched_frames`.

## License

[MIT](LICENSE). The demo footage was made for this project in Blender. `ofx_min.h` describes a small part of the [OpenFX](https://github.com/AcademySoftwareFoundation/openfx) interface.
