# TM Dynamic EQ

A zero-latency dynamic EQ plugin (VST3 / AU) with up to 8 bands, built with JUCE 8.
Version 0.2.2. The band DSP is a C++ port of the `TM_DynamicEQ.jsfx` (v0.3.1) REAPER JSFX prototype, with a new UI.

![screenshot](screenshot.png)

## فارسی (خلاصه)

**TM Dynamic EQ** یک اکولایزر داینامیک با تأخیر صفر و حداکثر ۸ باند است (فرمت VST3 و AU) که با JUCE 8 ساخته شده و DSP آن نسخهٔ C++ همان JSFX نسخهٔ 0.3.1 است.

- **تازه در 0.2.2:** پنجرهٔ پلاگین حالا با اندازهٔ کوچک‌تر (حدود ۷۰٪ قبلی، 770×434) باز می‌شود. تغییر اندازه از **قاب پنجرهٔ ریپر** (FX window) هم درست کار می‌کند: هر اندازه‌ای که ریپر بدهد، کل رابط بدون بیرون‌زدگی داخل پنجره جا می‌گیرد و فضای اضافه به نمودار داده می‌شود. گوشهٔ پایین‌راستِ خود پلاگین مثل قبل با نسبت ثابت بزرگ/کوچک می‌کند (۵۰٪ تا ۲۰۰٪). آخرین اندازه همراه پروژه ذخیره می‌شود و دفعهٔ بعد با همان اندازه باز می‌شود (پروژه‌های قدیمی با اندازهٔ پیش‌فرض جدید). چند برچسب کوچک کمی درشت‌تر شده‌اند تا در اندازهٔ کوچک خوانا بمانند. صدا و پارامترها تغییری نکرده‌اند.
- **تازه در 0.2.1:** آنالایزر، منحنی زنده (نارنجی)، نقطهٔ نارنجی گین زنده روی هر باند و متِرهای IN / GR / OUTPUT حالا **هم‌زمان با صدایی که می‌شنوید** حرکت می‌کنند، حتی وقتی در REAPER گزینهٔ Anticipative FX روشن است (دیگر لازم نیست «Prevent anticipative FX» را روشن کنید).
  ریپر صدا را تا چند صد میلی‌ثانیه زودتر از پخش پردازش می‌کند؛ پلاگین حالا هر تکه صدا را با شمارهٔ نمونه علامت می‌زند و نمایش را با زمان واقعی پخش جلو می‌برد. در REAPER (VST3) موقعیت دقیق «آنچه شنیده می‌شود» مستقیم از خود ریپر خوانده می‌شود. هیچ تأخیری به صدا اضافه نمی‌شود (Latency همچنان صفر).
- **تازه در 0.2.1:** آنالایزر سریع‌تر، شبیه SPAN: ۶۰ فریم در ثانیه، پنجرهٔ FFT کوتاه‌تر (2048 نمونه در 44.1/48 کیلوهرتز، 4096 در نرخ‌های بالاتر)، افت ۷۰ dB بر ثانیه مستقل از نرخ فریم، و بالا رفتن فوری.
- **تازه در 0.2.0:** پلاگین فقط با **یک باند** شروع می‌شود. با دکمهٔ **+** کنار شماره‌ها (یا دابل‌کلیک روی جای خالی نمودار) باند جدید اضافه کنید، تا ۸ باند.
  حذف باند: دکمهٔ **×** کنار دکمهٔ پاور، یا راست‌کلیک روی نقطه ← Remove. همهٔ این کارها با Undo برمی‌گردند.
- **تازه در 0.2.0:** هنگام کشیدن نقطه (یا نگه‌داشتن موس روی آن) فرکانس دقیق (مثلاً 315 Hz یا 1.25 kHz) و گین کنار نقطه نشان داده می‌شود، به‌همراه یک خط عمودی تا محور فرکانس. با نگه‌داشتن **Shift** هنگام کشیدن، تنظیم ظریف‌تر می‌شود.
- پروژه‌های ساخته‌شده با نسخهٔ 0.1.0 همان ۴ باند قبلی را دارند و صدایشان تغییری نمی‌کند.
- هر باند: نوع فیلتر (Bell / Low Shelf / High Shelf)، فرکانس، گین، Q، و بخش داینامیک (Threshold، Ratio، Attack، Release، Range) با حالت Cut یا Boost.
- روی نمودار: کشیدن نقطه = فرکانس/گین (Shift = ظریف)، چرخ موس = Q، دابل‌کلیک روی نقطه = روشن/خاموش کردن باند، کلیک = انتخاب باند، دابل‌کلیک روی جای خالی = باند جدید، راست‌کلیک روی نقطه = منو (Bypass / Remove).
- منحنی سفید = EQ ثابت، منحنی نارنجی = EQ زنده (همراه با تغییرات داینامیک). آنالایزر طیف: Off / Post / Pre.
- دانلود: از بخش **Releases** در گیت‌هاب (فایل zip برای ویندوز و مک). فایل `.vst3` را در پوشهٔ VST3 سیستم کپی کنید
  (ویندوز: `C:\Program Files\Common Files\VST3`، مک: `~/Library/Audio/Plug-Ins/VST3`؛ AU در `~/Library/Audio/Plug-Ins/Components`).
- نسخهٔ مک امضای رسمی (notarize) ندارد؛ اگر macOS اجازه نداد: `xattr -dr com.apple.quarantine "TM Dynamic EQ.vst3"`.

## Features

- Starts with a single band; add bands with the **+** pill (or double-click an empty spot on
  the graph) up to 8, remove with the **×** button or right-click a node → Remove. Adding and removing
  are undoable and saved with the session.
- While dragging (or hovering) a node, a label next to it shows the exact frequency and gain,
  with a guide line down to the frequency axis. Shift-drag = fine adjust.
- Each band has Enable (bypass), Type (Bell / Low Shelf / High Shelf), Freq, Gain, Q,
  Threshold, Ratio, Attack, Release, Range and Mode (Cut = compress, Boost = expand).
- TPT state-variable filters (zero latency, reports 0 samples).
- Sidechain: mono (L+R)/2 through each band's detector filter (band-pass for bell,
  low-pass for low shelf, high-pass for high shelf) → envelope follower → gain computer
  limited by Range.
- Output gain, spectrum analyzer Off / Post / Pre (UI only: Hann window of 2048 samples
  (4096 above 50 kHz) zero-padded ×2, 60 fps, instant rise, 70 dB/s fall, 0 to −90 dBFS).
- Playback-aligned visuals: the analyzer, live curve, live-gain markers and all meters show the
  audio when it is heard, also with REAPER's anticipative FX processing (see below).
- Smoothed Freq / Gain / Q / Output parameters, full state save/restore, undo/redo.
- Resizable UI: opens at 770 × 434 (70 % of the 1100 × 620 design); the corner resizer keeps the
  aspect ratio (50 %–200 %). The host window (e.g. REAPER's FX window frame) may set any size: the
  UI is scaled uniformly by min(w / 1100, h / 620) and the graph, bottom panel and output strip
  absorb the extra width / height, so nothing is ever clipped. The last size is saved with the
  session (state properties `uiWidth` / `uiHeight`, not parameters).

### Playback-aligned visuals (anticipative FX)

REAPER's anticipative FX processing renders audio up to a few hundred ms ahead of playback, in
bursts. Plug-ins that draw what they just processed (v0.2.0 included) therefore run ahead of the sound.
Since 0.2.1 the audio thread tags every analyzer sample and every ~256-sample chunk of meter /
dynamic-gain data with a running sample position (lock-free ring buffers), and the UI shows the
position that is audible now:

- **REAPER, VST3:** REAPER's own audible play position (`GetPlayPositionEx`, latency compensated)
  is mapped onto the rendered stream via the host timeline position of each chunk — exact.
- **Everywhere else** (or while the transport is stopped): the display position advances at
  wall-clock speed, so ahead-rendered bursts are shown when played; it never runs ahead of what was
  rendered, resyncs when the transport stops (ahead-rendered audio is discarded by the host), and
  slowly catches up if the backlog stays larger than any plausible render-ahead.

With live input / armed tracks (no anticipation) the backlog is about one block, so the display is
immediate. The audio path is untouched: latency stays 0 samples.

### Mouse

| Where | Action |
|---|---|
| Graph node | drag = Freq / Gain (Shift = fine), wheel = Q, double-click = bypass on/off, click = select, right-click = menu (Bypass / Remove) |
| Empty graph area | double-click = add a band there |
| Band pills | click = select band, **+** = add band (hidden when all 8 are used) |
| × button | remove the selected band |
| Knobs | drag up/down, double-click = reset to default |
| Output fader | drag, double-click = 0 dB |

## Parameter IDs

Stable IDs (used for automation and saved state): `b1_used, b1_enable, b1_type, b1_freq, b1_gain, b1_q,
b1_threshold, b1_ratio, b1_attack, b1_release, b1_range, b1_mode` … `b8_*`, `out_gain`, `analyzer`.

`bN_used` (new in 0.2.0) says whether a band slot is active; unused slots are not processed or drawn.
`bN_enable` is the bypass switch of a used band. Sessions saved with 0.1.0 (no `bN_used`) load with
bands 1-4 used, so they sound the same.

## Building

Requirements: CMake ≥ 3.22, a C++20 compiler (Visual Studio 2022, Xcode 14+, GCC 11+/Clang 14+).
JUCE 8.0.9 is downloaded automatically by CMake (FetchContent).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target TMDynamicEQ_All
```

macOS universal binary: add `-G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.
Plugins end up in `build/TMDynamicEQ_artefacts/Release/{VST3,AU}` (they are not copied to the system folders).

To use an existing JUCE checkout instead of downloading: `-DFETCHCONTENT_SOURCE_DIR_JUCE=/path/to/JUCE`.

Linux needs: `libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libfreetype-dev libfontconfig1-dev`
(web browser and curl support are disabled, so no webkit/curl needed).

### Offscreen screenshot / self-test

```bash
cmake -B build -DTMDEQ_BUILD_SNAPSHOT=ON
cmake --build build --target TMDEQ_Snapshot
./build/TMDEQ_Snapshot_artefacts/Release/TMDEQ_Snapshot screenshot.png
./build/TMDEQ_Snapshot_artefacts/Release/TMDEQ_Snapshot --selftest   # DSP, add/remove/undo, state + 0.1.0 compatibility, visual sync (FIFOs, simulated anticipative host), editor sizing
./build/TMDEQ_Snapshot_artefacts/Release/TMDEQ_Snapshot wide.png 1700x700   # render at any editor size
./build/TMDEQ_Snapshot_artefacts/Release/TMDEQ_Snapshot all8.png 1 full   # layout check with all 8 bands
```

## CI / releases

`.github/workflows/build.yml` builds on every push / PR:
Windows (VST3, x64) and macOS (universal VST3 + AU, ad-hoc signed), and uploads zipped artifacts.
Pushing a tag `v*` (e.g. `git tag v0.2.0 && git push origin v0.2.0`) also creates a GitHub Release with the zips.

## Changelog

- **0.2.2** — Opens at 770 × 434 (70 %). Host-driven resizing fixed: the editor accepts any size the
  host sets (REAPER's FX window frame, DPI changes) — uniform scale by min(w/1100, h/620), extra space
  goes to the graph / panels, never clipped. Host negotiation (VST3 `checkSizeConstraint`) clamps to
  550 × 310 … 2200 × 1240 with any aspect ratio; the corner resizer keeps the aspect ratio. Editor size
  saved in the state (`uiWidth` / `uiHeight`); older sessions open at the default size. Slightly larger
  small labels for readability at 70 %. No DSP or parameter changes.

- **0.2.1** — Visuals in sync with playback with REAPER anticipative FX on (analyzer, live curve,
  live-gain markers, IN / GR / output meters); exact audible position from REAPER for VST3.
  Faster analyzer: 60 fps (display vblank), 2048-sample window at ≤ 48 kHz (4096 above) zero-padded ×2,
  70 dB/s fall independent of frame rate. Meter ballistics now time-based. No DSP, parameter or state changes.
- **0.2.0** — Start with one band, add / remove bands (up to 8), frequency / gain readout while dragging.
- **0.1.0** — First JUCE release (4 bands).

## License

MIT for this project's source code (see `LICENSE`).
JUCE is licensed separately (AGPLv3 or a commercial/Starter JUCE licence) and applies to distributed binaries.
The embedded Inter font is under the SIL Open Font License 1.1 (`Resources/fonts/OFL.txt`).
