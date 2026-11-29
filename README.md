# TM Dynamic EQ

A zero-latency dynamic EQ plugin (VST3 / AU) with up to 8 bands, built with JUCE 8.
Version 0.2.0. The band DSP is a C++ port of the `TM_DynamicEQ.jsfx` (v0.3.1) REAPER JSFX prototype, with a new UI.

![screenshot](screenshot.png)

## فارسی (خلاصه)

**TM Dynamic EQ** یک اکولایزر داینامیک با تأخیر صفر و حداکثر ۸ باند است (فرمت VST3 و AU) که با JUCE 8 ساخته شده و DSP آن نسخهٔ C++ همان JSFX نسخهٔ 0.3.1 است.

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
- Output gain, spectrum analyzer Off / Post / Pre (UI only: FFT 4096, Hann, 0 to −90 dBFS).
- Smoothed Freq / Gain / Q / Output parameters, full state save/restore, undo/redo.
- Resizable UI with fixed aspect ratio (default 1100 × 620).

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
./build/TMDEQ_Snapshot_artefacts/Release/TMDEQ_Snapshot --selftest   # DSP, add/remove/undo, state + 0.1.0 compatibility checks
./build/TMDEQ_Snapshot_artefacts/Release/TMDEQ_Snapshot all8.png 1 full   # layout check with all 8 bands
```

## CI / releases

`.github/workflows/build.yml` builds on every push / PR:
Windows (VST3, x64) and macOS (universal VST3 + AU, ad-hoc signed), and uploads zipped artifacts.
Pushing a tag `v*` (e.g. `git tag v0.2.0 && git push origin v0.2.0`) also creates a GitHub Release with the zips.

## License

MIT for this project's source code (see `LICENSE`).
JUCE is licensed separately (AGPLv3 or a commercial/Starter JUCE licence) and applies to distributed binaries.
The embedded Inter font is under the SIL Open Font License 1.1 (`Resources/fonts/OFL.txt`).
