<p align="center">
  <a href="https://ko-fi.com/banhmi93p"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Support me on Ko-fi"></a>
</p>

# MiSide — Nintendo Switch Port (`miside_nx`)

> Compatibility loader / wrapper for running **MiSide** (from the **Android `arm64-v8a`** Unity `6000.6.4f1` Vulkan build via Mesa NVK) on **Nintendo Switch** (Atmosphère CFW).
>
> - **Author / Maintainer:** [Bánh Mì (BanhMi93P)](https://github.com/BanhMi93P)
> - **Release Version:** `1.0.1`
> - **Download:** [GitHub Releases (`miside_nx-v1.0.1.zip` / `miside_nx.nro`)](https://github.com/BanhMi93P/miside-nx/releases)
> - **Current Status:** `v1.0.1` — Boots directly into gameplay (`SceneMenu`, `Scene 1 - RealRoom`, `Scene 4..6+`), FMOD audio enabled, dual-stick Joy-Con / Pro Controller & 10-point touchscreen support, `540p` (`960×540`) Handheld / `720p` (`1280×720`) Docked rendering, runtime SMAA (Low), automatic safe clocks (`CPU 1224 MHz / Handheld GPU 460.8 MHz / Stock RAM`), and startup/OOM stability fixes.

---

## ⚠️ Copyright & Legal Notice

This repository **ONLY contains the open-source loader/wrapper code** — it contains **NO** copyrighted APKs, game binaries (`.so`), assets, audio, videos, or proprietary data from *MiSide*.
To play on your Nintendo Switch, you **must supply your own legally obtained Android APK** of *MiSide* and extract the required files as instructed below.

---

## 1. Preparing Required Game Files

### Supported APK Version
- **Game:** *MiSide* (unofficial Android port)
- **Verified Compatible Version:** **`1.3` (from APKVision)**
- **CPU Architecture:** **`arm64-v8a`** (64-bit ARMv8)
- **Package Format:** `.apk` (or extracted from `.apks` / `.xapk` if it contains `lib/arm64-v8a/` and `assets/`)

> Versions other than `1.3` (APKVision) or 32-bit `armeabi-v7a` builds have different `libunity.so` / `libil2cpp.so` offsets and are **not supported**.

### Files to Extract from the APK
Open the `.apk` with any archive tool (7-Zip, WinRAR, `unzip`, etc.) and extract the following **two groups**:

1. **From `lib/arm64-v8a/` inside the APK (copy all 5 `.so` files to `miside_nx/`):**
   - `libc++_shared.so`
   - `libil2cpp.so`
   - `libmain.so`
   - `libunity.so`
   - `lib_burst_generated.so`

2. **The entire `assets/` directory inside the APK (copy preserving folder structure into `miside_nx/assets/`):**
   - `assets/bin/Data/...` (including `boot.config`, `data.unity3d`, `Managed/Metadata/global-metadata.dat`, `level*`, `sharedassets*`, etc.)
   - `assets/EntityScenes/...`
   - `assets/SoSide/...`
   - `assets/AVConfig.json`
   - `assets/UnityServicesProjectConfiguration.json`

---

## 2. Nintendo Switch SD Card Directory Structure

Download `miside_nx-v1.0.1.zip` (extract directly to `sdmc:/`) or `miside_nx.nro` from [Releases](https://github.com/BanhMi93P/miside-nx/releases), then place the extracted APK files so your SD card looks like this:

```text
sdmc:/
└── switch/
    └── miside_nx/
        ├── miside_nx.nro          <-- Switch homebrew executable (from Release)
        ├── libc++_shared.so       <-- From APK: lib/arm64-v8a/libc++_shared.so
        ├── libil2cpp.so           <-- From APK: lib/arm64-v8a/libil2cpp.so
        ├── libmain.so             <-- From APK: lib/arm64-v8a/libmain.so
        ├── libunity.so            <-- From APK: lib/arm64-v8a/libunity.so
        ├── lib_burst_generated.so <-- From APK: lib/arm64-v8a/lib_burst_generated.so
        ├── logs/                  <-- Created automatically at runtime (miside_nx.log, miside_crash.log...)
        └── assets/                <-- Full assets/ directory extracted from APK
            ├── bin/
            │   └── Data/
            │       ├── boot.config
            │       ├── data.unity3d
            │       ├── Managed/Metadata/global-metadata.dat
            │       └── ...
            ├── EntityScenes/
            ├── SoSide/
            ├── AVConfig.json
            └── UnityServicesProjectConfiguration.json
```

> **Important Runtime Notes:**
> - **Full RAM Required:** Launch via **Title Override** (hold `R` while opening a retail title on the Home Menu) or an NSP Forwarder. Applet Mode does not provide enough memory and will crash.
> - **`boot.config`:** On first launch, the wrapper automatically checks `assets/bin/Data/boot.config` and sets `memorysetup-main-allocator-mimalloc-enabled=0` for Switch memory compatibility. Make sure the SD card is writable.
> - **Automatic Safe Clocks:** Once past initial boot loading, the loader applies **CPU `1224 MHz` / Handheld GPU `460.8 MHz` / Stock RAM (`EMC` untouched)** via `clkrst` (keeping Docked `768 MHz` GPU untouched), and restores stock clocks on exit or sleep.

---

## 3. Controls (Joy-Con / Pro Controller & Touchscreen)

`miside_nx` emulates a full **`AndroidGamepad`** (`SOURCE_JOYSTICK | SOURCE_GAMEPAD | SOURCE_KEYBOARD`) with 8 analog axes (`InputDevice$MotionRange`) alongside simultaneous 10-point multi-touch input:

### Nintendo Switch Controllers (Joy-Con / Pro Controller)

| Switch Input | Android Input Mapping | In-Game Action |
|---|---|---|
| **Left Stick** | `AXIS_X`, `AXIS_Y` | Character Movement |
| **Right Stick** | `AXIS_Z`, `AXIS_RZ` | Camera Look (FPS) |
| **L3 / R3** (Stick Click) | `BUTTON_THUMBL` / `BUTTON_THUMBR` | Sprint / Crouch (context-sensitive) |
| **A** | `BUTTON_A` | Interact / Confirm |
| **B** | `BUTTON_B` | Back / Cancel |
| **X** | `BUTTON_X` | Secondary Action / Quick Menu |
| **Y** | `BUTTON_Y` | Secondary Action / Flashlight / Inspect |
| **L / R** | `BUTTON_L1` / `BUTTON_R1` | Tab Navigation / Action |
| **ZL / ZR** | `BUTTON_L2` / `BUTTON_R2` (+ Analog Trigger) | Hold / Use / Zoom |
| **D-Pad** (`↑ ↓ ← →`) | `DPAD_*` + `AXIS_HAT_X/Y` | Menu Navigation / Inventory |
| **+** (Plus) | `BUTTON_START` | Pause / Settings |
| **-** (Minus) | `BUTTON_SELECT` | Sub-menu / Info |

> Pressing controller buttons or moving the **Left/Right Stick** activates `AndroidGamepad` in Unity InputSystem and automatically hides the on-screen virtual touch buttons where supported by the game (`UsingPad`).

### Touchscreen
- **Direct 10-point Multi-Touch:** Screen coordinates (`1280×720`) are automatically scaled to the active render resolution (`960×540` Handheld / `1280×720` Docked).
- **Touchscreen** (for menus, the initial disclaimer button, and mini-games) and **Joy-Con / Pro Controller** can be used seamlessly together at any time without switching modes.

---

## 4. Building from Source (Developers)

### Requirements (Windows)
- **devkitPro / devkitA64** (`C:\devkitPro`) with `libnx`, `mesa-switch-sdk` (`switch-mesa`), `switch-zlib`, `switch-sdl2`, and `elf2nro`.
- **Windows PowerShell 5.1+**.
- Place a custom `icon.png` (`256×256` recommended) in the repository root before building.

### Build Command (PowerShell)
```powershell
$env:TMP  = "$PWD\temp"
$env:TEMP = "$PWD\temp"
.\tools\build.ps1
```

`tools\build.ps1` automatically:
1. Converts `icon.png` → `temp/icon.jpg`.
2. Compiles all C sources in `source/` using `make -j4`.
3. Patches UTF-8 NACP metadata (`MiSide` / `Bánh Mì` / `1.0.1`) and packages `miside_nx\miside_nx.nro`.

---

## 5. Troubleshooting & Logs

- Every session writes diagnostic logs to `sdmc:/switch/miside_nx/logs/`:
  - `miside_nx.log` (and `miside_nx.log.prev` from the previous run)
  - `miside_crash.log` (crash dump with resolved `.so` RVA backtrace)
  - `stall.log` (frame stall diagnostics)
- **No sound on first launch?** Open **Settings** in-game and check the master **Volume** slider — some APK builds default it to `0`.
- **Save Data:** Settings (`PlayerPrefs`) are saved to `sdmc:/switch/miside_nx/prefs.kv`, and story auto-saves write to `sdmc:/switch/miside_nx/Save/`.

---

## Credits & License
- Built upon the Switch `so-loader` architecture from [sd2-nx](https://github.com/LaLemniscata/sd2-nx) and [cwkingdom_nx](https://github.com/simplePsyduck/cwkingdom_nx), and upstream `so-loader` by Andy Nguyen (TheFloW), fgsfds, and Rinnegatamante (MIT License — see [LICENSE](LICENSE)).
- Powered by `libnx` (devkitPro) and `Mesa NVK` (`mesa-switch-sdk`).
