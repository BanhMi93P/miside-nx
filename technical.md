# Technical Specification — MiSide Nintendo Switch Port (`miside_nx`)

> Tài liệu kỹ thuật chính thức của dự án port **MiSide (Android `arm64-v8a`)** lên **Nintendo Switch (Horizon OS / Atmosphère `.nro`)**.
> Mọi thông số dưới đây đều được kiểm chứng trực tiếp từ binary APK và toolchain cục bộ, **không phỏng đoán**.

---

## 1. Metadata & Quy ước dự án

| Hạng mục | Giá trị |
|---|---|
| Tên dự án / Target NRO | `miside_nx.nro` |
| App Title (NACP) | `MiSide` |
| Author / Dev (NACP) | `Bánh Mì` |
| Version (NACP) | `1.0` |
| Icon gốc | `icon.png` (240×240 RGBA PNG) → convert sang `temp/icon.jpg` (256×256 baseline RGB JPEG) để nhúng qua `elf2nro --icon` |
| Thư mục dự án | `g:\!Project\!port\misede` |
| Thư mục tạm (bắt buộc) | `g:\!Project\!port\misede\temp` (KHÔNG ghi temp lên ổ `C:`) |
| Shell thực thi | PowerShell (KHÔNG dùng `cmd`) |
| Thư mục cài trên SD Switch | `sdmc:/switch/miside_nx/` |
| Chế độ chạy Switch | **Title Override (Full RAM ~3.2 GB)** — KHÔNG hỗ trợ Applet Mode (Album) |

---

## 2. Kết quả Reverse / Recon APK (`miside_1.3-apkvision.apk`)

### 2.1. Thông tin chung & Kiến trúc
- **Dung lượng APK**: `1,786.15 MB` (`111` entries).
- **Package Name**: `com.miside.localbeta` (`MiSide Local Beta` / `MiSide Android Beta`, `1.3 Android`).
- **ABI**: Chỉ có `arm64-v8a`.
- **Engine**: **Unity `6000.6.4f1`** (Unity 6.6) + **IL2CPP** + **Burst**.
- **IL2CPP Metadata (`global-metadata.dat`)**: `17.15 MB`, magic `0xFAB11BAF` (không mã hóa/obfuscate header), **version `108`** (Unity 6.6 metadata format mới; Il2CppDumper cũ v6.7.46 chỉ hỗ trợ đến v31, cần parser/dumper hỗ trợ v108 hoặc phân tích trực tiếp).
- **Render Pipeline**: **Built-in Render Pipeline** + `Unity.Postprocessing.Runtime.dll` + `Unity.RenderPipelines.Core.Runtime.dll` (KHÔNG có URP `Universal.Runtime.dll` hay HDRP).
- **Input**: Có cả `UnityEngine.InputLegacyModule.dll` lẫn `Unity.InputSystem.dll` (New Input System).
- **Physics / Cloth / ECS**: `UnityEngine.PhysicsBackendPhysXModule.dll`, `MagicaCloth.dll`, `Unity.Entities.dll`, `Unity.Physics.dll`, `Unity.Burst.dll`.
- **Các plugin/class Java đặc thù phát hiện trong DEX**:
  - `com.miside.androidport.MiSideLogShare` (chia sẻ log) → stub no-op.
  - `com.miside.androidport.MiSideSkinBrowser` (trình duyệt skin/mod trên Android) → stub/chuyển sang local folder trên SD nếu cần.
  - `com.unity.androidnotifications.UnityNotificationManager` → stub no-op.
  - `com.android.unityengine.UnityPIayerNativeActivity` / `com.unity3d.player.appui.AppUIActivity`.
  - `apkvision/*` (trong `classes2.dex`): chỉ là lớp Java launcher/watermark của APKVision — hoàn toàn bị bỏ qua khi chạy native `so-loader`.

### 2.2. Danh sách thư viện Native (`lib/arm64-v8a/`)
| File `.so` | Size | `DT_NEEDED` | UND Symbols | TLS / RELR | Ghi chú |
|---|---:|---|---:|---|---|
| `libil2cpp.so` | 96.95 MB | `liblog`, `libm`, `libdl`, `libc` | 259 | Không PT_TLS, không DT_RELR (chỉ `RELA`) | Game logic + Managed assemblies |
| `libunity.so` | 28.30 MB | `libandroid`, `liblog`, `libz`, `libEGL`, `libmediandk`, `libm`, `libdl`, `libc` | 430 | Không PT_TLS, không DT_RELR | Engine Unity `6000.6.4f1`, có FMOD tích hợp (`198` chuỗi FMOD), `libOpenSLES.so`, `libaaudio.so`, `libvulkan.so` |
| `lib_burst_generated.so` | 3.32 MB | `libm`, `libdl`, `libc` | 4 | Không PT_TLS, không DT_RELR | Burst AOT jobs (chỉ cần load & `dlopen` giải quyết) |
| `libc++_shared.so` | 1.23 MB | `libm`, `libdl`, `libc` | 161 | Không PT_TLS, không DT_RELR | Cần cho `libswappywrapper.so` (nếu nạp) |
| `libswappywrapper.so` | 0.22 MB | `libandroid`, `liblog`, `libc++_shared`, ... | 104 | Không PT_TLS, không DT_RELR | Android Frame Pacing — có thể stub/bỏ qua trên Switch |
| `libmain.so` | 0.01 MB | `liblog`, `libm`, `libdl`, `libc` | 12 | Không PT_TLS, không DT_RELR | Bootstrap `JNI_OnLoad` |
| `libAdaptivePerformance*.so` | 0.02 MB | — | — | — | Android thermal/hint — stub/bỏ qua |

### 2.3. Kiểm tra Tập lệnh CPU (ARMv8.0-A Cortex-A57 vs ARMv8.1+)
- **Kết quả quét `.text` toàn bộ các `.so`**:
  - `DOTPROD`: `0` trên tất cả `.so`.
  - `LSE / CAS` (`cas`, `casb`, `ldadd`, ...): xuất hiện rất ít (`27` trong `libunity.so`, `14` trong `libil2cpp.so`, `6` trong `libc++_shared.so`, `0` trong `lib_burst_generated.so`).
  - **Disassembly xác nhận 100% nằm trong compiler-rt outline atomics**, được bảo vệ bởi nhánh `ldrb w16, [__aarch64_have_lse_atomics]; cbz w16, <ldxr/stxr fallback>`.
  - `bti c` nằm trong vùng HINT của ARMv8.0-A nên chạy như `NOP` trên Cortex-A57.
- **Yêu cầu bắt buộc trong loader**: `getauxval(AT_HWCAP)` **PHẢI trả về 0 cho cờ `HWCAP_ATOMICS` (bit 8)** và các cờ ARMv8.1+ khác để tất cả atomic tự động đi đường `ldxr/stxr` an toàn.

### 2.4. Phát hiện CỰC KỲ QUAN TRỌNG: Graphics API & Shaders (VULKAN-ONLY!)
Kiểm tra trực tiếp `assets/bin/Data/data.unity3d` (UnityFS v8, `703.42 MB`, lưu uncompressed `STORE` trong APK, `15428` LZ4HC blocks, `77` nodes, `24` scenes):
1. **`globalgamemanagers` → `BuildSettings` (ClassID 141)**:
   - Tail bytes cuối cấu trúc: `01 00 00 00 15 00 00 00` → `m_GraphicsAPIs = [21]` (**`GraphicsDeviceType.Vulkan` DUY NHẤT**, KHÔNG có `11` / `OpenGLES3`).
2. **Toàn bộ `Shader` objects (ClassID 48)**:
   - `Resources/unity_builtin_extra`: `48/48` shader chỉ có `platform = 18` (**Vulkan**).
   - `sharedassets0.assets`: `28/28` shader chỉ có `platform = 18` (**Vulkan**).
   - `sharedassets2.assets`: `6/6` shader chỉ có `platform = 18` (**Vulkan**).
   - **KHÔNG có bất kỳ shader OpenGL ES 3 (`platform = 9`) nào được biên dịch sẵn trong APK này!**
3. **Hệ quả kiến trúc**:
   - Nếu áp dụng nguyên cách của `sd2-nx` / `cwkingdom_nx` (từ chối `libvulkan.so` để ép fallback sang OpenGL ES 3), **game sẽ KHÔNG THỂ RENDER (màn hình đen / lỗi thiếu Graphics API / toàn bộ vật liệu hồng hoặc crash)** dù `libunity.so` vẫn có code `GfxDeviceGLES`.
   - **GIẢI PHÁP KHẢ THI NGAY TRÊN MÁY HIỆN TẠI**: Máy đã cài sẵn **`C:\devkitPro\mesa-switch-sdk`** (Mesa `26.2.4` cho Horizon OS) chứa:
     - `libvulkan.a` (`86.09 MB`) + `libnvk.a` + `libnak_rs.a` (driver Vulkan NVK cho Tegra X1 GM20B trên Horizon OS).
     - Xuất sẵn `vkCreateInstance`, `vkGetInstanceProcAddr`, `vkGetDeviceProcAddr`, `vkCreateSwapchainKHR`, và **`vkCreateViSurfaceNN`** (bề mặt Vulkan gốc của Nintendo Switch `NWindow`).
   - **Chiến lược đồ họa**:
     - **Phương án A (Chính — Native Vulkan qua Mesa NVK)**: Shim `dlopen("libvulkan.so")` trỏ sang `libvulkan.a` cục bộ; ánh xạ extension Android `VK_KHR_android_surface` → `VK_NN_vi_surface` và hàm `vkCreateAndroidSurfaceKHR` → `vkCreateViSurfaceNN(inst, &viInfo, alloc, surf)` dùng `NWindow*` của Switch.
     - **Phương án B (Dự phòng — nếu NVK gặp lỗi tính năng/hiệu năng trên Maxwell GM20B)**: Viết tool PC offline (Python + `smol-v` + `SPIRV-Cross`) giải nén toàn bộ shader `platform=18` trong `data.unity3d` → SPIR-V → GLSL ES 3.20 → đóng gói lại `platform=9` và vá `BuildSettings.m_GraphicsAPIs = [11]` để chạy qua Mesa GLES 3.2.

### 2.5. Assets, Video & `boot.config`
- `boot.config` có sẵn `gfx-disable-mt-rendering=1`, `gfx-threading-mode=4`, `hdr-display-enabled=0`, `android-preferred-data-location=1`.
- **Video `.mp4`**: Có **38 file `.mp4`** trong `assets/SoSide/` (`Backgrounds/`, `Intros/`, `PCm/`, tổng ~300+ MB). `libunity.so` import 40 hàm `AMediaCodec_*`, `AMediaExtractor_*`, `AMediaFormat_*`, `AMediaDataSource_*` từ `libmediandk.so`.
  - Giai đoạn boot ban đầu: stub `AMedia*` an toàn (báo không mở được/kết thúc nhanh, không treo game).
  - Giai đoạn hoàn thiện: nối decode FFmpeg (`switch-ffmpeg` hoặc libavcodec) vào lớp `AMediaExtractor`/`AMediaCodec` hoặc hook `VideoPlayer`.
- **Tài nguyên lớn**:
  - `data.unity3d`: `703.42 MB`
  - `resources.resource`: `661.80 MB`
  - `sharedassets*.resource`: ~25 MB
  - `global-metadata.dat`: `17.15 MB`
  - Tổng toàn bộ `assets/` + `.so`: ~1.78 GB (vừa vặn trong giới hạn <4 GiB của virtual APK `vapk.c` hoặc đọc trực tiếp từ `sdmc:/switch/miside_nx/assets/`).

---

## 3. Phân tích 2 dự án tham khảo & Chiến lược kế thừa

### 3.1. `LaLemniscata/sd2-nx` (kế thừa từ `ChanseyIsTheBest/cloverpit_nx`)
- **Điểm mạnh sẽ kế thừa làm NỀN TẢNG CHÍNH**:
  - Đã hỗ trợ **Unity 6 (`6000.0.73f1` / `6000.2.6f2`) + IL2CPP**:
    - Vòng đời boot Unity 6 (`initJni` 4 tham số, `nativeUnityPlayerSetRunning(true)`, `nativeRecreateGfxState`, `nativeRender`).
    - Cơ chế patch engine theo **fingerprint + guard** (`TimeManager::Update` clock thread, `ChoreographerBase::Get -> NULL`, `WaitVSync` counter bump, `AndroidAudio::GetAndroidAudioOutputType -> 2` ép FMOD sang OpenSL ES → SDL2/audout, FMOD buffer geometry).
    - **Cầu nối Boehm GC** (`libc_shim.c` + `nx_signals`) cho Unity 6 IL2CPP.
    - **`sd2_gpuarena.c`**: Quản lý vùng nhớ liên tục cho buffer GPU, tránh phân mảnh heap newlib gây đóng băng sau N frame.
    - **`nx_crash_handler.c`**: User-mode exception handler lock-free, tự giải mã `libunity.so+0x...` / `libil2cpp.so+0x...`, dump 29 thanh ghi, FAR/ESR, backtrace, stack hex.
    - **`so_util.c`**: Đã hỗ trợ `svcMapProcessCodeMemory` phân quyền RX/RW chuẩn Horizon OS + `so_patch_code` qua writable alias + `hook_arm64`.
- **Điểm cần nâng cấp/thay đổi cho MiSide**:
  - Mở rộng vùng nạp `.so` (`LOAD_ADDRESS` / reserved zone) để đủ chỗ cho ~140 MB `.so` của MiSide (`libil2cpp.so` 97 MB + `libunity.so` 28 MB + `lib_burst_generated.so` 3.3 MB + `libc++_shared.so` 1.2 MB).
  - Bổ sung **Vulkan Shim (`vk_bridge.c`)** liên kết `mesa-switch-sdk/libvulkan.a` (vì `sd2-nx` chỉ dùng GLES3 và từ chối Vulkan).
  - Tìm lại toàn bộ RVA/fingerprint engine cho **Unity `6000.6.4f1`** (khác 6000.0/6000.2).
  - Thêm nạp `lib_burst_generated.so` (`dlopen` trả handle hợp lệ khi Burst/IL2CPP gọi).

### 3.2. `simplePsyduck/cwkingdom_nx`
- **Điểm mạnh sẽ chọn lọc tích hợp**:
  - **`vapk.c`**: Giả lập `base.apk` ảo ngay trên các file đã giải nén trong `sdmc:/switch/miside_nx/assets/`, giúp Unity mở `jar:file://.../base.apk!/assets/bin/Data/data.unity3d` không cần chép file APK 1.8 GB nguyên khối lẫn không tốn thời gian giải nén trên Switch.
  - **`nx_signals.c`**: Cơ chế tín hiệu hợp tác (cooperative signals) sạch cho Boehm GC stop-the-world.
  - **`dl_emu.c` & `android_fs.c`**: Thiết kế ánh xạ đường dẫn Android gọn gàng (`/data/user/0/com.miside.localbeta/...` → `sdmc:/switch/miside_nx/save/`).

---

## 4. Cơ chế Debug & Logging chi tiết (Yêu cầu bắt buộc)

Mọi bản build `.nro` sẽ tích hợp hệ thống log 3 tầng:
1. **Runtime Log File (`sdmc:/switch/miside_nx/logs/miside_nx.log`)**:
   - Ghi có timestamp (`[+00012.345s]`), phân nhóm rõ ràng: `[boot]`, `[so]`, `[vk]`, `[egl]`, `[jni]`, `[unity]`, `[il2cpp]`, `[gc]`, `[audio]`, `[media]`, `[input]`, `[fs]`, `[mem]`, `[perf]`.
   - Flush định kỳ và flush ngay lập tức tại các mốc khởi tạo quan trọng (để nếu treo/crash trước frame 1 vẫn còn đầy đủ dòng log cuối cùng).
   - Luân phiên giữ log lần chạy trước (`logs/miside_nx.log.prev`) để không mất dấu khi test lại.
2. **Lock-free Crash Dumper (`sdmc:/switch/miside_nx/logs/miside_crash.log` + nối vào `logs/miside_nx.log`)**:
   - Cài `__libnx_exception_handler` dùng đường ghi lock-free (`stallPrintf`), KHÔNG đi qua mutex của `debugPrintf` để tránh deadlock khi chính luồng đang giữ lock bị crash.
   - Ghi đầy đủ: loại ngoại lệ, `PC`, `LR`, `SP`, `FP`, `FAR`, `ESR`, tự động phân giải địa chỉ thành `<libunity.so|libil2cpp.so|lib_burst_generated.so|nro>+0xOFFSET`, toàn bộ `X0..X28`, backtrace 24 frame có tên module+offset, stack hex dump 512 byte, frame hiện tại, RAM còn trống.
   - Đồng thời nối thêm `svcOutputDebugString` và tùy chọn `nxlink` (nếu có mạng) để xem log trực tiếp trên PC.
3. **Zero Silent Stubs Policy**:
   - Mọi hàm stub (JNI chưa hỗ trợ, NDK stub, AMedia stub, Vulkan extension chưa hỗ trợ) đều **bắt buộc ghi log lần gọi đầu tiên** kèm tên đầy đủ và chữ ký (`[jni] UNHANDLED ...`, `[vk] UNSUPPORTED ...`, `[stub] ...`).
   - Có **Watchdog thread** phát hiện đứng hình >5 giây ở luồng chính và dump trạng thái (`frame`, `TimeManager`, `GC state`, `RAM/GPU arena`) ra log.

---

## 5. Môi trường Toolchain cục bộ đã xác nhận

- `C:\devkitPro\devkitA64\bin\aarch64-none-elf-gcc.exe` (có sẵn)
- `C:\devkitPro\tools\bin\elf2nro.exe` & `nacptool.exe` (có sẵn)
- `C:\devkitPro\libnx\include\switch.h` (có sẵn)
- `C:\devkitPro\portlibs\switch\lib`: `libEGL.a`, `libGLESv2.a`, `libSDL2.a`, `libdrm_nouveau.a`, `libpng.a`, `libz.a`, `libzstd.a`, `libcurl.a`, `libmbedtls.a` (có sẵn)
- `C:\devkitPro\mesa-switch-sdk\opt\devkitpro\portlibs\switch\lib`: **`libvulkan.a` (Mesa 26.2.4 NVK cho Horizon OS)**, `libnvk.a`, `libnak_rs.a`, `libEGL.a`, `libGLESv2.a` (có sẵn!)
- Lưu ý dung lượng ổ đĩa: `G:` còn ~`9.28 GB`, `C:` còn ~`13.03 GB` → quản lý dung lượng cẩn thận, chỉ giải nén tài sản lớn khi đóng gói ra thẻ SD hoặc mount đọc trực tiếp từ APK trong các script PC.

---

## 6. Kết quả Reverse & Cấu hình Build Phase 1–3 (Đã kiểm chứng 100% trên binary)

### 6.1. Unity `6000.6.4f1` Entrypoints (`source/sd2_entrypoints.h`)
- **Phát hiện ABI Unity 6.6**: `initJni` trong `libunity.so` (`0x16a3750`) nhận **5 tham số** `(JNIEnv*, jobject thiz, Context, int32_t mode, jstring)` — khác với 4 tham số của Unity 6.0/6.2 (`sd2-nx`). `sd2_boot.c` truyền `NULL` cho tham số thứ 5 (đã kiểm chứng `cbz x19` an toàn tại `0x165db5c`).
- Một số RVA chính từ `RegisterNatives`:
  - `initJni`: `0x016a3750`
  - `nativeRecreateGfxState`: `0x016a3874`
  - `nativeSendSurfaceChangedEvent`: `0x016a3888`
  - `nativeUnityPlayerSetRunning`: `0x016a4078`
  - `nativeRender`: `0x016a397c`
  - `nativeInjectEvent`: `0x016a3980`
  - `fmodGetInfo` / `fmodProcess` / `fmodProcessMicData`: `0x00e58988` / `0x00e58a50` / `0x00e58adc`

### 6.2. Engine Patches & Guards (`source/sd2_offsets.h`, `source/sd2_region_patch.h`, `source/libc_shim.c`)
- **`ChoreographerBase::Get`**: RVA `0x016871ec`, guard `0xd101c3ff`.
- **`WaitVSync` + `VSYNC_COUNTER`**: `0x0168701c` (`0xb00035d4`) / `0x01687034` (`0xf94472d5`) → counter `.bss` tại `libunity+0x01d408e0`.
- **`AndroidAudio::GetAndroidAudioOutputType`**: RVA `0x016a002c`, guard `0xd10203ff` (khớp 16/16 fingerprint).
- **`FMOD OpenSL buffer geometry`**: RVA `0x00e4aa18` (`0x5100068a`); trường `framesPerBuffer` dịch sang `[x19, #0x410]` (`0xb9441269` / `0xb9041269`) thay vì `#0x3f8` ở Unity 6.0.
- **`TimeManager::Update`**: tạm đặt `0u` (skip an toàn ở Test #1, dùng `WaitVSync` + `Choreographer -> NULL`).
- **256 MB → 64 MB Allocator Region Patch (`sd2_region_patch.h`)**: xác minh `23/23` word khớp từ `0x1b0e71c` đến `0x1b19a34` trong `libunity.so`.
- **Boehm GC Bridge (`libc_shim.c`)**:
  - `GC_START_ACK_OFF = 0x60ffa70`, `GC_SUSPEND_SIG_OFF = 0x60ffa74`, `GC_RESTART_SIG_OFF = 0x60ffa78`, `GC_ACK_SEM_OFF = 0x63284b8`.
  - Xác minh `8/8` guard words tại `0x25dab38..0x25dac2c` trong `libil2cpp.so`.
- **3 symbol UND mới bổ sung**: `AHardwareBuffer_acquire` (`sd2_imports.c`), `fseeko64`, `ftello64` (`imports.c`).

### 6.3. Vulkan-to-NVK Bridge (`source/vk_bridge.c` & `source/vk_bridge.h`)
- `dlopen("libvulkan.so")` trả `VK_BRIDGE_HANDLE` (`0x564B0001`), `dlsym("vk*")` định tuyến qua `vk_bridge_dlsym()`.
- Dịch `VK_KHR_android_surface` → `VK_NN_vi_surface`, `vkCreateAndroidSurfaceKHR` → `vkCreateViSurfaceNN` dùng `NWindow*` của Switch, lọc extension/layer không hỗ trợ ở cả `vkCreateInstance` và `vkCreateDevice`, log `SurfaceCaps`, `vkCreateSwapchainKHR`, `vkQueuePresentKHR`.
- Bổ sung `flockfile` / `funlockfile` / `ftrylockfile` (recursive `pthread_mutex`) vì `fossilize_db.c.o` trong `libvulkan.a` của Mesa 26.2.4 gọi các hàm này.

### 6.4. Kết quả Build & Cấu trúc Thư mục Sạch
- Build command: PowerShell `.\tools\build.ps1` (toàn bộ `.o`/`.d`/`.elf`/`.nacp`/`.map` nằm gọn trong `temp\`, không rác thư mục gốc, không đụng ổ `C:`).
- Thư mục deploy Switch hoàn chỉnh tại `g:\!Project\!port\misede\miside_nx\`:
  - `miside_nx.nro` (`23.28 MB`) — NACP verified: `Title="MiSide"`, `Author="Bánh Mì"` (UTF-8), `Version="1.0"`, JPEG icon (`34,450` bytes từ `icon.png`).
  - 5 thư viện `.so`: `libmain.so`, `libunity.so`, `libil2cpp.so`, `lib_burst_generated.so`, `libc++_shared.so`.
  - `assets/` đầy đủ (`data.unity3d`, `global-metadata.dat`, `boot.config`, `resources.resource`, `SoSide/*.mp4`, ...).
- Script staging `.\tools\stage_sd.ps1` mặc định xuất vào `miside_nx\` (hoặc truyền `-OutDir "X:\switch\miside_nx"` nếu muốn xuất thẳng ra thẻ).

---

## 7. Kết quả Test #1 trên Hardware & Khắc phục cho Test #2

### 7.1. Dữ kiện thu được từ Test #1 (`miside_nx\logs\`)
- Boot thành công toàn bộ chuỗi loader (`lib_burst_generated.so`, `libmain.so`, `libunity.so`, `libil2cpp.so`), áp dụng `23/23` region patches (`0x1b0e71c..0x1b19a34`), `4/5` engine patches, chạy xong `591 + 20` `init_array` ctors, `53/53` `RegisterNatives`, `5-arg initJni` thành công, `nativeRecreateGfxState` thành công với `NWindow 1280x720`, và **bước vào `[loop] --> nativeRender frame 0`**.
- **Crash tại frame 0 (`miside_crash.log`)**:
  - `pc = libunity.so+0x11e3a44`, `lr = libunity.so+0x11e398c`, `esr = 0x92000005` (Data Abort Translation Fault), `far = 0x0`, `x16 = 0`.
  - Hai dòng cuối trong `miside_nx.log`:
    - `[gpua] memalign FAILED size=4194304 KB` (4 GB!)
    - `Unity: Mimalloc is enabled and will override the Dynamic Heap and Dual Thread (Main and MainThread) allocators.`

### 7.2. Nguyên nhân gốc rễ (Đã xác minh bằng disassembly `libunity.so+0x11e3300..0x11e3a80`)
1. **Unity 6.6 `EntityId` / Sparse Virtual Table cấp phát 4 GB `PROT_NONE` (`0x100000000`)**:
   - Hàm `libunity.so+0x11e3320` gọi `mmap(NULL, 4 GB, PROT_NONE, MAP_ANONYMOUS)` để dành vùng địa chỉ ảo thưa (sparse reserve) rồi commit dần qua `mprotect(RW)`.
   - Vì cửa sổ OC (`oc_find_stack_window`) trên Switch chỉ rộng `1152 MB`, `oc_alloc_locked(4 GB)` thất bại (`NULL`), rớt xuống `mmap_arena_alloc_locked` rồi `memalign(4 GB)` -> trả `-1`, khiến con trỏ bảng EntityId bị ghi `NULL` vào `[1cbe000+#3040]` và fault tại `0x11e3a44`.
2. **Mimalloc bật mặc định trong Unity 6.6**:
   - Mimalloc bỏ qua Dynamic Heap (nơi đặt `23/23` bản vá 64 MB region granularity). `libunity.so` hỗ trợ tắt Mimalloc bằng `memorysetup-main-allocator-mimalloc-enabled=0` trong `boot.config`.

### 7.3. Các bản sửa đã áp dụng (Build Test #2)
1. **Chuyển toàn bộ file log vào `<game_root>/logs/`**:
   - `source/config.h` (`LOG_NAME`), `source/sd2_root.c` (`adopt()` tự `mkdir("<root>/logs")`), `source/sd2_config.c`, `source/util.c` (`ensure_logs_dir()` cho `logs/miside_nx.log`, `logs/miside_nx.log.prev`, `logs/miside_crash.log`, `logs/stall.log`).
2. **Giới hạn an toàn cấp phát `PROT_NONE` khổng lồ trong `source/libc_shim.c`**:
   - Clamp các yêu cầu `mmap(..., PROT_NONE, MAP_ANONYMOUS)` lớn hơn `OC_GIANT_CLAMP` (`256 MB`) xuống `256 MB` trong OC stack-region window và theo dõi qua bảng `oc_clamped[16]`.
   - Trong `munmap_fake()`: bỏ qua phần tail-trim ảo vượt quá `base + actual_len` (tránh giải phóng nhầm OC slot lân cận) và chặn độ dài giải phóng không vượt quá `actual_len`.
   - Trong `mprotect_fake()`: chặn commit không vượt quá `actual_len`, ghi log `[oc] ERROR` ngay lập tức + trả `ENOMEM` nếu có truy cập vượt ngưỡng 256 MB, và bật log `[mmap] ERROR` vô điều kiện khi cấp phát thất bại.
3. **Tắt Mimalloc & chuẩn hóa `boot.config`**:
   - Thêm `memorysetup-main-allocator-mimalloc-enabled=0` và `gfx-threading-mode=0` vào `source/main.c` (patch lúc runtime), `tools/stage_sd.ps1`, và `miside_nx/assets/bin/Data/boot.config`.
4. **Sửa lỗi mã hóa UTF-8 NACP trong `tools/build.ps1`**:
   - PowerShell 5.1 đọc chuỗi UTF-8 không BOM bị lệch mã Windows-1252 (`BÃ¡nh MÃ¬`); chuyển sang mảng byte UTF-8 tường minh (`42c3a16e68204dc3ac`) → đã kiểm chứng nhị phân `miside_nx.nro` đúng chuẩn `"Bánh Mì"`.

---

## 8. Kết quả Test #2 trên Hardware & Khắc phục cho Test #3

### 8.1. Dữ kiện thu được từ Test #2 (`miside_nx\logs\`)
- Toàn bộ log đã xuất gọn vào `logs/miside_nx.log`, `logs/miside_crash.log`, `logs/stall.log`.
- **Crash tại frame 0 (`miside_crash.log`)**:
  - `pc = libunity.so+0x1b19900`, `lr = libunity.so+0x1b1a1ec`, `esr = 0x92000045` (Data Abort Write Translation Fault), `far = 0x0`, `x19 = 0`, `x21 = 0`.
  - Dấu vết trong `miside_nx.log` (lines 229–262):
    - `AssetManager.open("bin/Data/boot.config")` → `new Scanner(is, "UTF-8").useDelimiter("\\A").next()` không trả về nội dung `boot.config` → `Unity: Mimalloc is enabled...` vẫn bật dù `boot.config` trên SD đã có `memorysetup-main-allocator-mimalloc-enabled=0`.
    - `[mmap] CLAMP giant PROT_NONE 319 MB -> 0x54a0000000 (256 MB reserved in OC window)`
    - `[oc] ERROR: mprotect(0x54b0000000, 0x10000, prot=0x3) exceeds clamped OC limit 256 MB (req 319 MB)` (8 lần → trả `ENOMEM` → `BaseAllocator` nhận `NULL` và ghi NULL tại `0x1b19900`).

### 8.2. Nguyên nhân gốc rễ
1. **Ngưỡng `OC_GIANT_CLAMP` (`256 MB`) quá thấp**:
   - DynamicHeap / TLSF over-map của Unity (`256 MB + 64 MB - 1 page = 319 MB`) và over-map `511 MB` nằm vừa trong cửa sổ OC `1280 MB`, và Unity cần commit tại `base + 256 MB` (`0x54b0000000`). Chỉ các bảng ảo thưa thực sự khổng lồ (`> 512 MB`, như bảng `EntityId 4096 MB`) mới cần clamp về `256 MB`.
2. **`AssetManager.open` + `java.util.Scanner` bị trượt qua `java/lang/Object`**:
   - Trong `source/jni_fake.c`, `j_GetObjectClass()` và `Class.forName()` đều trả `java/lang/Object`, khiến `id->cls` trở thành `java/lang/Object` thay vì `AssetManager`/`Scanner` và bỏ qua `unity_owns_class()` trong `unity_jni.c`, làm `Scanner.next()` trả chuỗi rỗng `""` nên Unity bỏ qua toàn bộ `boot.config` (kể cả `gfx-threading-mode=0` và `memorysetup-main-allocator-mimalloc-enabled=0`).

### 8.3. Các bản sửa đã áp dụng (Build Test #3)
1. **Tách ngưỡng `OC_GIANT_THRESH` (`512 MB`) khỏi `OC_GIANT_CLAMP` (`256 MB`) trong `source/libc_shim.c`**:
   - Cho phép `319 MB`..`511 MB` over-map giữ nguyên kích thước thật trong OC window `1280 MB`; chỉ `length > 512 MB` mới clamp về `256 MB`.
2. **Triển khai thực `AssetManager.open` + `java.util.Scanner` trong `source/unity_jni.h`, `source/unity_jni.c`, `source/jni_fake.c`**:
   - `dispatch_object` / `j_CallObjectMethodA`: định tuyến `open(String)Ljava/io/InputStream;` → `unity_open_asset_stream()`, trả `UHandle(UJ_INPUTSTREAM)` đọc file thật trong `<data_root>/assets/...`.
   - `new_object_dispatch`: khi constructor nhận `Ljava/io/InputStream;` là `UJ_INPUTSTREAM`, chuyển giao `FILE*` sang `UHandle(UJ_SCANNER)` (`unity_scanner_new()`).
   - `dispatch_object`: trên receiver `UJ_SCANNER`, `useDelimiter()` trả chính receiver và `next()` đọc toàn bộ file qua `unity_scanner_next()`, log `[io] JNI Scanner.next() -> ... bytes`, đóng file và trả `FakeString`.
   - `dispatch_void` (`close`) và `free_ref()` (`unity_is_handle` → `unity_handle_free`) đóng và giải phóng handle sạch sẽ không rò rỉ.

---

## 9. Kết quả Test #3 trên Hardware & Khắc phục cho Test #4

### 9.1. Dữ kiện thu được từ Test #3 (`miside_nx\logs\`)
- **Bước tiến quan trọng**:
  - `[io] JNI AssetManager.open(bin/Data/boot.config) -> ok` + `[io] JNI Scanner.next() -> 265 bytes` → Unity 6.6 đã đọc thành công `boot.config` thật từ SD.
  - `Unity: MemoryManager: Using 'Dynamic Heap' Allocator.` → **Mimalloc đã tắt hoàn toàn**.
  - `mmap(4096 MB, PROT_NONE)` được clamp sang `256 MB` tại `0x2f68000000` (`[0x2f68000000..0x2f78000000)`) thành công, vượt qua điểm crash Test #1 (`EntityId`) và chạy tới `ALLOC_TEMP_AssetGarbageCollector` / `PlayableGraph`.
- **Crash tại `pc=libunity.so+0x1b17118` (`far=0x2f7800000f`, `esr=0x92000006`)**:
  - `[mmap] CLAMP giant PROT_NONE 4096 MB -> 0x2f68000000 (256 MB reserved in OC window)`
  - `[oc] ERROR: mprotect(0x2f78000000, 0x40000, prot=0x3) exceeds clamped OC limit 256 MB (req 4096 MB)`

### 9.2. Nguyên nhân gốc rễ
- Khối `4096 MB` được đặt từ đáy cửa sổ OC (`0x2f68000000`) với khoảng trống ảo `4096 MB` kéo dài qua `0x2f78000000` (nằm chồng lên các slot OC kế tiếp).
- 23 ms sau, `ALLOC_TEMP_AssetGarbageCollector` / `PlayableGraph` xin một khối OC hợp lệ ở slot tiếp theo đúng tại `0x2f78000000` (`oc_used[page] == 1`).
- Khi `LocalLowLevelAllocator` gọi `mprotect(0x2f78000000, 0x40000, PROT_RW)` cho khối mới, `oc_clamped_find_locked()` kiểm tra dải ảo `[0x2f68000000, 0x2f68000000 + 4 GB)` TRƯỚC khi kiểm tra trang OC đó đã thuộc cấp phát thực (`oc_used`) hay chưa → nhầm `0x2f78000000` là phần slack vượt hạn của khối `4096 MB` và trả `ENOMEM`, làm `TLSFAllocator` ghi vào địa chỉ chưa map `0x2f7800000f`.

### 9.3. Các bản sửa đã áp dụng (Build Test #4)
- **Tách đặt chỗ & ưu tiên kiểm tra chủ sở hữu trang OC trong `source/libc_shim.c`**:
  - Thêm `oc_alloc_top_locked()` đặt các cấp phát khổng lồ bị clamp (`> 512 MB`) từ **đỉnh** cửa sổ OC đi xuống để vùng slack ảo nhô ra phía trên cửa sổ OC thay vì đè lên các slot cấp phát từ đáy lên.
  - Tách `oc_clamped_find_owned_locked()` (nằm trong `[base, base + actual_len)`), `oc_page_used_locked()` (`oc_used[p] != 0`), và `oc_clamped_find_slack_locked()` (`[base + actual_len, base + req_len)`).
  - Trong cả `munmap_fake()` và `mprotect_fake()`, kiểm tra thứ tự `owned -> oc_page_used_locked -> slack -> oc_contains` nên các slot OC hợp lệ lân cận không bao giờ bị chặn nhầm bởi vùng slack ảo của span clamp.

---

## 10. Kết quả Test #4 trên Hardware & Khắc phục cho Test #5

### 10.1. Cột mốc đạt được từ Test #4 (`miside_nx\logs\`)
- **Unity 6.6 khởi tạo Vulkan thành công bước đầu trên phần cứng Switch thật**:
  - Qua hoàn toàn khâu bộ nhớ/allocator (cả `EntityId 4 GB` lẫn các slot OC kế tiếp).
  - Nạp `libvulkan.so` qua `vk_bridge.c`, tạo thành công `VkInstance` (Vulkan `1.4.354`), và nhận diện chính xác GPU **`NVIDIA Tegra X1 (GM20B) (NVK GM20B)`**.
- **2 hiện tượng còn lại ở Test #4**:
  1. Dừng ~53.4 giây trước khi tới Vulkan (`[+...039.779s]` → `[+...093.189s]`), `stall.log` ghi nhận `Unity Main Thread` copy/ghi file theo chunk 64 KB qua `fsdev_write` (liên quan `.split`/`.split0`), đồng thời `miside_nx.log` hiện `OS 'Android OS (null) (API 0)'`, `Device Model ' '`.
  2. Màn hình đen sau khi `EnumeratePhysicalDevices` hoàn tất; khi nhấn nút HOME thoát app thì crash tại `_ZL15eh_globals_dtorPv` (`far=0xfffff90fd12e24a4`) khi `threadExit` hủy TLS.

### 10.2. Nguyên nhân gốc rễ
1. **`Class.forName` trả `"java/lang/Object"` làm gãy toàn bộ field Android (`SDK_INT`, `MEDIA_MOUNTED`, `Build.*`, `DisplayMetrics.*`)**:
   - Trong `source/jni_fake.c`, `act_object()` có dòng `if (sig_returns(id->sig, "Ljava/lang/Class;")) return intern_class("java/lang/Object");` mà bỏ qua tên class truyền vào `Class.forName()`.
   - Hậu quả: `Build.VERSION.SDK_INT` trả `0`, `Build.BRAND`/`PRODUCT`/`MODEL`/`RELEASE` trả `NULL`, `Environment.MEDIA_MOUNTED` trả `NULL`, `DisplayMetrics` trả `0`, và `ActivityInfo.SCREEN_ORIENTATION_*` thiếu một số hằng số.
2. **`BIONIC_TLS_SIZE` (`0x400`, chỉ còn `0x200` byte sau `tp`) tràn khỏi vùng TLS `0x4d0` byte của Mesa NVK + `libnak_rs.a`**:
   - `readelf -SW temp/miside_nx.elf` xác nhận tổng kích thước ELF TLS là `0x4d0` (`0x38` `.tdata` + `0x498` `.tbss`), và Rust compiler `libnak_rs.a` (NVK shader compiler) đọc/ghi trực tiếp qua `tpidr_el0`.
   - `install_bionic_tls()` chỉ cấp `0x200` byte sau `tpidr_el0` và chưa nạp `.tdata` (`__tdata_lma..__tdata_lma_end`), gây tràn bộ nhớ TLS (và góp phần gây lỗi con trỏ TLS khi `threadExit` chạy `_ZL15eh_globals_dtorPv`).

### 10.3. Các bản sửa đã áp dụng (Build Test #5)
1. **Sửa `Class.forName` & `ActivityInfo` trong `source/jni_fake.c`**:
   - Thêm `resolve_class_for_name()` (chuyển dấu `.` → `/` trước `intern_class()`) ở cả `act_object()` và `j_CallObjectMethodA()` để `android.os.Build`, `android.os.Environment`, `android.util.DisplayMetrics`, `ActivityInfo`, v.v. định tuyến đúng vào `field_object()` / `field_int()`.
   - Bổ sung đầy đủ hằng số `SCREEN_ORIENTATION_*` trong `field_int()` cho cả `ActivityInfo` lẫn `UnityPlayer`.
2. **Mở rộng `BIONIC_TLS_SIZE` và khởi tạo `.tdata` / stack TLS**:
   - `source/util.h`: tăng `BIONIC_TLS_SIZE` từ `0x400` lên `0x2000` (`BIONIC_TLS_TP_OFFSET = 0x200` → dư `0x1e00` byte sau `tp`).
   - `source/util.c`: trong `install_bionic_tls()`, copy `__tdata_lma..__tdata_lma_end` vào `tp + 0x10` trước `armSetTlsRw(tp)`.
   - `source/imports.c`: trong `pthread_create_fake()`, `memset(..., 0, 0x2000)` phần đỉnh stack vừa cấp phát bằng `__real_memalign` để vùng TLS đỉnh stack của `libnx` sạch hoàn toàn.
3. **Bổ sung log chẩn đoán đường ghi SD & điểm vào Vulkan**:
   - `source/libc_shim.c`: log 25 lần mở file ở chế độ ghi đầu tiên (`[io] open(W): ...`) trong `open_fake()`.
   - `source/vk_bridge.c`: thêm log `ENTER` tại đầu `shim_CreateAndroidSurfaceKHR` và `shim_CreateDevice` để thấy chính xác bước chuyển giữa `EnumeratePhysicalDevices`, tạo surface `NWindow` và `vkCreateDevice`.

---

## 11. Kết quả Test #5 trên Hardware & Khắc phục cho Test #6

### 11.1. Bước tiến & dữ kiện từ Test #5 (`miside_nx\logs\`)
- **Thời gian boot rút từ `~56 giây` xuống chỉ còn `~3.9 giây`** nhờ sửa `Class.forName` (`Device Model 'Nintendo Switch', OS 'Android OS 13 (API 33)'`, `prefs.kv` PlayerPrefs hoạt động, `Screenmanager Resolution 1280x720`).
- **Crash y hệt Test #4 ngay sau `Build.PRODUCT` (`pc=_ZL15eh_globals_dtorPv`, `lr=threadExit`, `esr=0x92000004`)**:
  - Test #4: `x0 = 0xfffff90fd12e24a4`
  - Test #5: `x0 = 0xfffff90cc27afb81`

### 11.2. Nguyên nhân gốc rễ (Xung đột ABI Horizon OS 21.0.0+ với `libnx-4.9.0`)
- Giá trị bù 2's complement `~0xfffff90cc27afb81 - ~0xfffff90fd12e24a4` = `~13.13 tỷ tick` ≈ `683.9 giây × 19.2 MHz`, khớp đúng khoảng thời gian thực giữa Test #4 và Test #5 (`683 giây`) — đây là trường `thread_cpu_time` mới do kernel **Horizon OS 21.0.0+** ghi vào **`tpidrro_el0 + 0x108..0x17F`** mỗi lần chuyển ngữ cảnh.
- Toolchain cục bộ đang dùng **`libnx-4.9.0`** (trước bản 4.10.0), trong đó `tls_array[0]` lại đặt đúng tại `tpidrro_el0 + 0x108` (`264 = 0x108`). C++ runtime `_GLOBAL__sub_I_eh_globals.cc` được cấp đúng **slot 0**, nên mỗi lần context switch thì kernel ghi đè `tls_array[0]` bằng `thread_cpu_time`; ngay khi thread đầu tiên kết thúc (`threadExit` → `eh_globals_dtor`), nó deref con trỏ giả này và fault tức thì (chưa kịp thoát hay tiếp tục khởi tạo Vulkan device).

### 11.3. Các bản sửa đã áp dụng (Build Test #6)
1. **Bảo vệ vùng TLS `0x108..0x17F` khỏi xung đột HOS 21.0.0+ trong `source/main.c`**:
   - Thêm hàm `__attribute__((constructor(101), used)) hos21_reserve_tls_slots()` giữ chỗ trước **15 slot đầu (`0..14`, ứng với `0x108..0x17F`)** bằng `threadTlsAlloc(NULL)` (destructor `NULL`).
   - Đã kiểm chứng tĩnh trên `.init_array` của `temp/miside_nx.elf`: `hos21_reserve_tls_slots` nằm tại index `[3]`, chạy chắc chắn trước `_GLOBAL__sub_I_eh_globals.cc` ở index `[14]`, đẩy toàn bộ key thật (`eh_globals`, `pthread_key_create` mux, SDL2, `nak_rs`) sang vùng user TLS an toàn `slots 15..26` (`0x180..0x1DF`).
2. **Bổ sung `vkDestroyInstance` shim trong `source/vk_bridge.c`**:
   - Ghi log nếu Unity hủy và tạo lại `VkInstance` trong pha thăm dò GPU `NVIDIA Tegra X1 (GM20B)`.

---

## 12. Kết quả Test #6 trên Hardware (Mốc đồ họa Vulkan đầu tiên) & Khắc phục cho Test #7

### 12.1. Cột mốc đạt được từ Test #6 (`miside_nx\logs\`)
- **ZERO crash**: Không phát sinh `miside_crash.log`. Bản vá `hos21_reserve_tls_slots()` (`0x108..0x17F`) giải quyết triệt để lỗi `eh_globals_dtor`.
- **Vulkan NVK & FMOD OpenSL hoạt động đầy đủ trên Switch**:
  - `vkCreateDevice(exts=36) -> 0`, `vkCreateViSurfaceNN(1280x720) -> 0`, `CreateSwapchainKHR(1280x720, minImgs=3, fmt=37) -> 0`, `QueuePresentKHR -> 0` chạy liên tục tới **537 frames**.
  - FMOD OpenSL ES phát PCM bình thường (`[fmod] enq=3155 consumed=3140 cb=3139 dry=0 short=0`).
  - Boehm GC stop-the-world bridge chạy sạch (`bridge guards OK (8 words)`, `sig=30/24`).
  - Game chính thức ghi được log riêng `logs\game.log` và nạp cảnh **`SceneAihasto (2)`**, **hiển thị lên màn hình Nintendo Switch bảng thông báo "Kir Alban Team / Steam"**!
- **Hiện tượng**: Dừng vĩnh viễn ở màn hình `Kir Alban Team / Steam` (tức `MobileDisclaimer` trong `SceneAihasto`), tốc độ ~10.1 fps (`dt=0.0993s`).

### 12.2. Nguyên nhân gốc rễ (Xác minh qua disassembly `libunity.so` + `miside_nx.log` + `game.log`)
1. **`WaitVSync` chỉ tăng atomic counter (`0x1d408e0`), KHÔNG gọi `OnVSync(int64_t ts_ns)` (`libunity+0x1687070`) → Đồng hồ native `TimeManager` đóng băng tại `0.0s`**:
   - Disassembly `WaitForNextFrame` (`0x165bf74`) → `GetVSyncTime` (`0x16870c8`) cho thấy Unity `6000.6.4f1` tính `cur_time = curr_ts * 1e-9 + offset` từ **`0x1d408e8` (`curr_ts`)** và **`0x1d408f0` (`prev_ts`)**, vốn chỉ được hàm **`OnVSync(int64_t)` (`0x1687070`)** cập nhật cùng `pthread_cond_broadcast`.
   - Do chưa gọi `OnVSync`, `GetVSyncTime` trả `0.0` mãi mãi, `TimeManager::Update` (`0x139eefc`) không bước thời gian thực (`[loop] ... TimeManager not ticking`), khiến `MobileDisclaimer.ButtonDelay` không bao giờ đếm xong.
   - Đồng thời, đã đọc đúng offset struct `TimeManager` của `6000.6.4f1` tại `0x139eefc`: `frameCount = +0x168`, `renderCount = +0x170`, `pause = +0x1b0` (khác bộ `0x160/0x168/0x1a8` kế thừa từ `6000.2.6f2`).
2. **`Display.getRefreshRate()` trả `0.0f` & `Configuration.densityDpi` trả `0`**:
   - `act_float` trong `jni_fake.c` chưa xử lý `getRefreshRate()`, nên `WaitForNextFrame` chia cho tần số làm mới `0.0f` và rơi vào fallback pacing ~`100 ms` (`10.1 fps`). `game.log` cũng ghi nhận `Screen: 1280x720 @0 dpi` do thiếu `Configuration.densityDpi`.
3. **Chưa bơm `MotionEvent` / `KeyEvent` qua `nativeInjectEvent`**:
   - `sd2_input.c` mới gọi `cp_pad_set()` cho hook IL2CPP cũ (vốn đang tắt) mà chưa tạo JNI `android/view/MotionEvent` / `KeyEvent` để truyền vào `U.injectEvent` (`nativeInjectEvent` @ `libunity+0x16a3980`), nên không thể chạm/bấm nút tiếp tục trên `MobileDisclaimer`.

### 12.3. Các bản sửa đã áp dụng (Build Test #7)
1. **Cập nhật RVA `TimeManager`, `OnVSync`, `GetTimeManager` (`source/sd2_offsets.h`, `source/sd2_patches.c`, `source/sd2_boot.c`)**:
   - Sửa `TM_FIELD_FRAMECOUNT=0x168`, `TM_FIELD_RENDERCOUNT=0x170`, `TM_FIELD_PAUSE=0x1b0`.
   - Thêm guard & binding cho `OnVSync` (`0x1687070`), `GetTimeManager` (`0x139fb60`), `g_VSyncFrameTime` (`0x1c4f2e8`).
   - Thêm `cp_vsync_arm()` gọi ngay trước `nativeUnityPlayerSetRunning(true)` (sau khi `init_array` của `libunity.so` chạy xong) để đồng hồ `rel_ns` bắt đầu từ ~16.7 ms và `cp_clock_thread_fn` gọi `OnVSync(rel_ns)` đều đặn ~60 Hz (giới hạn catch-up ≤ 4 bước/lần).
   - Cập nhật heartbeat trong `sd2_boot.c` để đọc `TimeManager` thực qua `cp_engine_tm()` và in `frameCount`/`renderCount`/`paused`/`vsync_t`, cùng `[gpua]` trên cả hai nhánh log.
2. **Sửa `Display.getRefreshRate()` (`60.0f`), `Display.getPhysicalWidth/Height`, `Configuration.densityDpi`, và hỗ trợ đầy đủ `MotionEvent` / `KeyEvent` / `InputDevice` trong JNI (`source/unity_jni.c`, `source/jni_fake.h`, `source/jni_fake.c`)**:
   - Thêm ring buffer 64 slot (`TAG_MOTION_EVENT`, `TAG_KEY_EVENT`) + 2 `FakeInputDevice` (`pad id=1`, `touch id=2`), hỗ trợ cả `va_list` và `Call*MethodA` (`jvalue[]`), `GetObjectClass`, `IsInstanceOf` phân biệt rạch ròi `MotionEvent` vs `KeyEvent` vs `InputDevice`.
3. **Nối Touch & Gamepad Switch vào `nativeInjectEvent` (`source/sd2_input.c`)**:
   - Đọc trực tiếp `hidGetTouchScreenStates()` (scale `0..1280` x `0..720` → render space) phát `ACTION_DOWN` / `ACTION_POINTER_DOWN` / `ACTION_MOVE` / `ACTION_POINTER_UP` / `ACTION_UP` cho Unity `StandaloneInputModule` / `TouchInputModule`.
   - Map nút Switch (`A/B/X/Y/L/R/ZL/ZR/L3/R3/Plus/Minus/D-Pad`) → Android `KeyEvent`, và dual-stick + D-pad hat + ZL/ZR triggers → Android `MotionEvent` (`SOURCE_JOYSTICK | SOURCE_GAMEPAD`).

---

## 13. Kết quả Test #7 trên Hardware & Khắc phục cho Test #8

### 13.1. Cột mốc đạt được từ Test #7 (`miside_nx\logs\`)
- **Touch + Gamepad + `OnVSync` + `SceneLoading` ĐỀU ĐÃ CHẠY**:
  - `Screen: 1280x720 @569 dpi`.
  - Ở `[+...319.367s]`, cú chạm `(647.0, 617.0)` **đã bấm đúng vào nút tím của `MobileDisclaimer`** và **đã chuyển sang cảnh `SceneLoading (Single)`** (`game.log` dòng 41) lúc `frame 235`, đạt **29.9 fps** ổn định tới `frame 712`!
  - Tay cầm `Nintendo Switch Controller` được Unity nhận diện (`[Gamepad] connected` + `[Gamepad] button A` x2).
- **2 lỗi nhìn thấy trên màn hình ở Test #7**:
  1. Toàn bộ chữ **tiếng Nga / Cyrillic** (`ВНИМАНИЕ`, `Это неофициальный порт...`, `Продолжить`) bị mất trắng, chỉ hiện các chữ Latin (`Kir Alban Team.`, `Steam.`, `store.steampowered.com/...`) và ô nút màu tím trơn.
  2. Sau khi đã bấm nút tím chuyển sang `SceneLoading` (frame `235..712`, `29.9 fps`), màn hình Switch vẫn đứng im ở ảnh cũ của `MobileDisclaimer` — không cập nhật khung hình mới lên màn hình.

### 13.2. Nguyên nhân gốc rễ (Từ `miside_nx.log` & disassembly ELF)
1. **Thiếu hệ thống font dự phòng cho chữ Cyrillic (`libandroid.so` `ASystemFontIterator_*` / `AFont_*` trả `NULL`)**:
   - `miside_nx.log` dòng 783–790 xác nhận Unity `6000.6.4f1` `dlopen("libandroid.so")` và tìm 7 hàm NDK font (`ASystemFontIterator_open/next/close`, `AFont_getFontFilePath/getLocale/getCollectionIndex/close`) nhưng tất cả đều trả `NULL`. Font baked mặc định của màn `MobileDisclaimer` không chứa ký tự Cyrillic nên bị rỗng.
   - Disassembly tại `libunity.so+0x1672b24` cho thấy nếu `AFont_getFontFilePath()` trả về đường dẫn bắt đầu bằng `'/'`, Unity nạp trực tiếp file `.ttf` bằng FreeType.
2. **Swapchain tạo lại sau `SceneLoading` bị chuyển sang `presentMode=0` (`VK_PRESENT_MODE_IMMEDIATE_KHR`)**:
   - Dòng 1002–1006 của `miside_nx.log` cho thấy ngay khi nạp `SceneLoading` (`frame 235`), Unity hủy/tạo lại `VkSurfaceKHR` và gọi `CreateSwapchainKHR` với **`presentMode=0`** (`IMMEDIATE`), khác với swapchain trước (`presentMode=2` `FIFO` vốn hiển thị bình thường).
   - Disassembly `wsi_switch_surface_create_swapchain` (`miside_nx.elf+0x14aa94`) cho thấy Mesa NVK chuyển `nwindowSetSwapInterval(w, 0)` khi `presentMode == 0`; ngoài ra `android_native_window()` gọi lại `nwindowSetDimensions()` dù buffer đã cấu hình.

### 13.3. Các bản sửa đã áp dụng (Build Test #8)
1. **Xuất Switch Shared Font (`PlSharedFontType_Standard`) & implement 7 hàm Android NDK Font (`source/ndk_stubs.c`, `source/imports.c`, `source/main.c`)**:
   - `nx_prepare_system_font()` trong `source/ndk_stubs.c` (gọi sớm một lần ở `main.c` trước khi load `.so`) kiểm tra file cache `sdmc:/switch/miside_nx/sysfont.ttf`; nếu chưa có thì gọi `plInitialize(PlServiceType_User)` → `plGetSharedFontByType(&fd, PlSharedFontType_Standard)` ghi ra SD và truyền đường dẫn `/switch/miside_nx/sysfont.ttf` qua `ASystemFontIterator_*` / `AFont_*` (đã đăng ký trong `default_dynlib[]` ở `source/imports.c`). Switch Standard font chứa đầy đủ Latin + Cyrillic + Hy Lạp.
2. **Ép cứng `VK_PRESENT_MODE_FIFO_KHR` & log vòng đời Swapchain/Surface (`source/vk_bridge.c`, `source/android_native_unity.c`)**:
   - Thêm `shim_GetPhysicalDeviceSurfacePresentModesKHR` chỉ quảng bá duy nhất `VK_PRESENT_MODE_FIFO_KHR (2)` và clamp `ci.presentMode = VK_PRESENT_MODE_FIFO_KHR` trong `shim_CreateSwapchainKHR`.
   - Thêm shim `vkDestroySurfaceKHR` / `vkDestroySwapchainKHR`, log `oldSwap`, `nx_window_report("post-swap")` & `nx_window_report("post-present")` ngay sau khi tái tạo swapchain.
   - Sửa `nx_window_set_geom()` trong `source/android_native_unity.c`: chỉ gọi `nwindowSetDimensions()` khi `w->slots_configured == 0`.
3. **Log chạm rõ hơn trong `source/sd2_input.c`**:
   - Log 10 lần `touch DOWN` và `touch UP` đầu tiên kèm tọa độ.

---

## 14. Kết quả Test #8 trên Hardware & Khắc phục cho Test #9 (Chữ Cyrillic + Lỗi Đứng Hình 17.25s `read_fake`)

### 14.1. Quan sát từ Test #8 (`miside_nx\logs\`)
- `[font] using cached Switch shared font (2033192 bytes): /switch/miside_nx/sysfont.ttf` và `ASystemFontIterator_open -> /switch/miside_nx/sysfont.ttf` đã chạy sạch, toàn bộ 7 symbol NDK font đều resolve về `[shim]`, nhưng **chữ tiếng Nga / Cyrillic vẫn mất trắng**.
- Sau khi chạm nút tím (`touch DOWN #1 @ (624.0, 630.0)` ở `frame 62`), **`frame 64` nạp `SceneLoading (Single)` bị đơ `17.253 giây`** (`SLOW nativeRender: 17253 ms (frame 64)`). `stall.log` chốt `Unity Main Thread` đang kẹt trong `read_fake()` (`source/libc_shim.c:1932`) ← `libunity.so+0x16c95b0` (`read@plt` loop) — người dùng bấm HOME thoát app trước khi `frame 65` render `SceneLoading`, nên bản vá `FIFO` cho Swapchain #3 ở Test #8 chưa kịp chạy tới.

### 14.2. Nguyên nhân gốc rễ (Xác minh qua disassembly `libunity.so` & đọc `source/libc_shim.c`)
1. **Quy trình OS font 2 bước của Unity Android (`opendir("/system/fonts")` bị fail)**:
   - Disassembly `libunity.so` (`0x1673528` → `0x16732c8` → `0xf97fd0`) cho thấy `ASystemFontIterator` CHỈ trích `family_name` từ FreeType để đẩy vào `fallbackFontNames` rồi tìm tiếp `/etc/fonts.xml` (`0x167324c`). Bước thứ 2 (`0xf94334` `GetPathsToOSFonts` → `0x16727e4` `"/system/fonts"` → `opendir`/`readdir` → `0xf98194`) mới thực sự quét thư mục `/system/fonts` để lập bảng `g_FontMap (family_name -> path)`.
   - Vì `imports.c` trỏ `"opendir"` thẳng tới `opendir` gốc của newlib (và `"access"` chưa gọi `asset_redirect`), nên `opendir("/system/fonts")` và `open("/etc/fonts.xml")` thất bại, khiến `g_FontMap` và `GetPathsToOSFonts()` trống rỗng.
2. **Bug khiến `RaCache` (read-ahead cache) KHÔNG HỀ HOẠT ĐỘNG + ngưỡng 4 MB + 8 slot**:
   - `g_ra[RA_SLOTS]` trong `source/libc_shim.c` là biến `static` trong BSS (zero-initialized ⇒ mọi `g_ra[i].fd == 0`), trong khi `ra_attach()` chỉ nhận slot trống khi `g_ra[i].fd < 0` ⇒ **`ra_attach()` chưa từng gắn được dù chỉ 1 slot**, khiến 100% file `data.unity3d` và `sharedassets*.resource` đọc từng vài byte trực tiếp xuống SD card!
   - Ngoài ra: ngưỡng `_st.st_size >= (4 << 20)` bỏ sót 18/24 file `sharedassets*.resource` (`18 KB – 3.9 MB`), giới hạn `RA_SLOTS = 8` không có LRU eviction, còn `pread_impl` (`imports.c`) / `__pread_chk_fake` / `mmap_fake` đọc file không đi qua `RaCache` & không giữ `g_ra_lock`.

### 14.3. Các bản sửa đã áp dụng (Build Test #9)
1. **Xuất `<game_root>/fonts/sysfont.ttf` + `fonts.xml` & redirect `/system/fonts`, `/etc/fonts.xml` (`source/ndk_stubs.c`, `source/libc_shim.c`, `source/libc_shim.h`, `source/imports.c`)**:
   - `nx_prepare_system_font()` tạo thư mục `<game_root>/fonts/`, xuất `PlSharedFontType_Standard` → `fonts/sysfont.ttf`, ghi log 4 byte header (`magic=%02x %02x %02x %02x`) để xác nhận TTF hợp lệ, sinh file `fonts/fonts.xml` (`<familyset version="22"><family name="sans-serif"><font ...>sysfont.ttf</font></family></familyset>`), và đặt `g_sysfont_path = "/system/fonts/sysfont.ttf"`.
   - `asset_redirect()` redirect `/system/fonts`, `/system/fonts/*` và `/etc/fonts.xml` về `<game_root>/fonts/*`; bổ sung `opendir_fake()` và `access_fake()` qua `asset_redirect()` trong `libc_shim.c` & `imports.c`, kèm log `[font] opendir(...)` và `[font] open(...)`.
2. **Sửa triệt để `RaCache` + `pread_fake` + `mmap_fake` (`source/libc_shim.c`, `source/libc_shim.h`, `source/imports.c`)**:
   - Thêm `ra_init_locked()` khởi tạo toàn bộ `g_ra[i].fd = -1`; nâng `RA_SLOTS = 24`, `RA_WIN = 512 KB` (tối đa 12 MB lazy RAM) kèm LRU eviction theo `stamp` và log 5 lần `ra_attach`/`ra_evict` đầu tiên.
   - Hạ ngưỡng gắn cache trong `open_fake()` xuống `S_ISREG && st_size >= 4096` (bao phủ toàn bộ `sharedassets*.resource` và `data.unity3d`).
   - Bảo vệ toàn bộ `ra_find_locked` trong `g_ra_lock`; viết `pread_fake()` dùng `RaCache` (kèm `__pread_chk_fake`, `imports.c` `"pread" -> pread_fake`, và `mmap_fake` file-backed reads gọi `pread_fake`), và cảnh báo `[io] SLOW uncached read` nếu bất kỳ uncached `read_fake()` nào vượt `250 ms`.

---

## 15. Kết quả Test #9 trên Hardware & Sửa `displayId=0` + `jlong` cho Test #10

### 15.1. Cột mốc đạt được từ Test #9 (`miside_nx\logs\` & ảnh chụp màn hình)
- **Hiển thị đầy đủ 100% chữ tiếng Nga / Cyrillic** (`ВНИМАНИЕ`, nội dung disclaimer, nút `Продолжить`):
  - `[font] exported Switch Standard shared font (2033192 bytes, magic=00 01 00 00 [4]): sdmc:/switch/miside_nx/fonts/sysfont.ttf`.
  - `[font] opendir(/system/fonts -> sdmc:/switch/miside_nx/fonts)` + `open(/system/fonts/sysfont.ttf)` + `ASystemFontIterator_open -> /system/fonts/sysfont.ttf` đều chạy thành công.
- **`RaCache` đã kích hoạt** (`ra_attach fd=4 size=737590701 (slot=0)`).
- **Swapchain #3 `FIFO` (`presentMode=2`, `swap_interval=1`)** chạy liên tục tới **`frame 1605` / `QueuePresentKHR #1500 -> 0` ở `29.9 fps`** (`game.log`: `SceneLoading (Single)`, `[Gamepad] connected: Nintendo Switch Controller`).
- **Xác minh câu hỏi thư mục `"MiSide Gate1"` khi chụp screenshot**: Kiểm tra toàn bộ `source/`, `tools/`, `Makefile`, `global-metadata.dat` không chứa chuỗi `"Gate1"`; NACP nhúng trong `miside_nx.nro` là `"MiSide"`. Trên Horizon OS (Switch), tên thư mục Album của screenshot lấy từ **NACP / TitleID của NSP forwarder** dùng để mở `.nro`.

### 15.2. Nguyên nhân gốc rễ nút `Продолжить` không ăn cảm ứng (`nativeInjectEvent`)
1. **Truyền nhầm `deviceId` thay cho `displayId` vào tham số thứ 4 của `nativeInjectEvent` (`source/sd2_input.c`)**:
   - Disassembly `libunity.so` tại `nativeInjectEvent(JNIEnv*, jobject, InputEvent, jint displayId)` (`0x16a3980`) xác nhận tham số thứ 4 (`w3`) là **`displayId`** (`0` = màn hình chính), KHÔNG phải `deviceId`:
     - Đường dẫn Unity InputSystem (`0x16b33a8..0x16b33bc`): `ldr w8, [x20, #8]; strh w8, [x25, #66]` ghi thẳng vào `TouchState.displayIndex`.
     - Đường dẫn Legacy Input (`0x167d694..0x167d6cc`): `ldr w20, [x19, #8]` truyền vào `TransformTouchToDisplay(displayId, &pos)` (`0x16af048`).
   - Trước đây `sd2_input.c` truyền `CP_DEVICE_TOUCH = 2` và `CP_DEVICE_PAD = 1` vào `inject(..., id)`, khiến mọi điểm chạm bị gắn `displayIndex = 2` → Unity UI (`Canvas` mặc định `targetDisplay = 0`) bỏ qua toàn bộ cú chạm vào nút `Продолжить`.
2. **`j_CallLongMethod*` cắt 32-bit cho `getEventTime` / `getDownTime` (`source/jni_fake.c`)**:
   - `j_CallLongMethod` / `j_CallLongMethodA` dùng `juint` (32-bit) thay vì `int64_t` (`jlong`), làm sai timestamp 64-bit khi Unity InputSystem đọc `MotionEvent.getEventTime()J` (`0x16b35c4`).

### 15.3. Các bản sửa đã áp dụng (Build Test #10)
1. **`source/sd2_input.c`**: Chuyển cả 5 lời gọi `inject(env, thiz, ev, 0 /* displayId = 0 */)` (touch UP/MOVE/DOWN, key, joystick) sang `displayId = 0`, giữ `CP_DEVICE_TOUCH`/`CP_DEVICE_PAD` bên trong `jni_make_*_event(...)` cho `getDeviceId()`. Ghi thêm `-> ret=%u` trong log `touch DOWN/UP`.
2. **`source/jni_fake.c`**: Bổ sung `dispatch_long()` trả về `int64_t` chuẩn cho `getEventTime`/`getDownTime` trên `MotionEvent`/`KeyEvent` và cập nhật `j_CallLongMethod` / `j_CallLongMethodA` sang `int64_t`.

---

## 16. Kết quả Test #10 trên Hardware & Tối ưu `RaCache` cho Test #11

### 16.1. Xác nhận từ Test #10 (`miside_nx\logs\`)
- **Nút `Продолжить` đã ăn cảm ứng ngay lập tức**:
  - `touch DOWN #1 @ (623.0, 589.0) n=1 -> ret=1` và `touch UP #1 -> ret=1` lúc `1655.917s`.
  - Chỉ **9 ms sau** (`1655.926s`), `frame 51` bắt đầu nạp `SceneLoading (Single)` và GPU memory tăng từ `146 MB` lên **`205 MB`**.
  - Tuy nhiên `frame 51` mất **`25.649 giây`** (`1655.926s → 1681.575s`); người dùng bấm HOME thoát ngay ở `1681.636s` (chỉ 60 ms sau khi `frame 51` vừa xong), trước khi `frame 52` kịp `QueuePresent` cảnh mới lên màn hình.
- **Nguyên nhân `frame 51` chậm hơn cả Test #8 (`25.6s` vs `17.2s`)**:
  - `stall.log` chốt `Unity Main Thread` kẹt tại `ra_read_fd()` (`source/libc_shim.c:510`) ← `libunity.so+0x16c95b0` ← `0x1471f58` (`ArchiveStorageReader` đọc các block LZ4 nén 32–128 KB tại offset ngẫu nhiên trong `data.unity3d`).
  - Vì `RA_WIN` đặt `512 KB` nên mọi block LZ4 32–128 KB miss cache đều bị khuếch đại thành một lần đọc SD full **`512 KB`**.

### 16.2. Các bản sửa đã áp dụng (Build Test #11)
1. **Giảm khuếch đại đọc SD trong `RaCache` (`source/libc_shim.c`, `source/libc_shim.h`)**:
   - Thu gọn cửa sổ `RA_WIN` từ `512 KB` → **`64 KB`** (tối đa `1.5 MB` trên 24 slots).
   - Thêm ngưỡng đọc thẳng **`RA_DIRECT_THRESH = 16 KB`**: các block `>= 16 KB` đọc thẳng 1 lần từ SD không qua buffer 64 KB; các lần đọc nhỏ `< 16 KB` nạp vào cửa sổ `64 KB` (rút gọn qua helper dùng chung `ra_read_locked()`).
   - Bổ sung đếm thống kê `ra_stats_dump_and_reset()` (`req`, `sd`, `hits`, `fills`, `direct`).
2. **In thống kê `RaCache` khi có frame > 1 giây (`source/sd2_boot.c`)**:
   - Tự động gọi `ra_stats_dump_and_reset()` sau `SLOW nativeRender` nếu `rdt > 1000 ms` để đo chính xác hiệu suất đọc SD thực tế.

---

## 17. Kết quả Test #11 (Tăng tốc 2.6x) & Mở rộng Cửa sổ OC Xuyên 2 Hole cho Test #12

### 17.1. Kết quả từ Test #11 (`miside_nx\logs\`)
- **Tốc độ nạp `SceneLoading` giảm từ `23.1s` (Test #10) xuống còn `8.85 giây`** (`20:27:51.449 → 20:28:00.299` trong `game.log`), chứng minh bản sửa `RA_WIN = 64 KB` + đọc thẳng `>= 16 KB` đạt hiệu quả gấp **2.6 lần**.
- **Crash OOM ngay lúc `SceneLoading` vừa nạp xong (`miside_crash.log`: `pc=libil2cpp.so+0x25a3e18`, `far=0x8`)**:
  - `miside_nx.log` dòng 15–18 cho thấy ở lần chạy Test #11, ASLR đặt stack của thread chính ngay chính giữa vùng StackRegion `2,048 MB`, chia đôi thành `hole 0 = 1,006 MB` và `hole 1 = 1,040 MB`.
  - `oc_find_stack_window()` trước đây chỉ lấy hole lớn nhất (`960 MB` sau căn lề `64 MB`), bỏ phí hoàn toàn `1,006 MB` còn lại.
  - Sau khi `960 MB` OC window đầy (gồm `256 MB` clamp + các region `64 MB`), 9 lần cấp phát `127 MB PROT_NONE` kế tiếp bị tràn sang `mmap_fallback` (`memalign(127 MB)` ăn RAM thật), tiêu tốn ~1.1 GB RAM thật cho tới khi lần thứ 9 báo `[mmap] ERROR: arena FULL and newlib fallback FAILED for 127 MB ... out of RAM`.

### 17.2. Các bản sửa đã áp dụng (Build Test #12)
1. **Phủ cửa sổ OC qua cả hai Stack Hole chống ASLR (`source/main.c`)**:
   - Giữ lại **`128 MB` headroom** ở đáy StackRegion cho `virtmemFindStack()` (đảm bảo toàn bộ thread phụ của Unity & FMOD có đủ stack), rồi trải cửa sổ OC (`64 MB`-aligned) qua toàn bộ phần còn lại của StackRegion (`~1,856 MB` không phụ thuộc vị trí stack chính do ASLR).
   - Thu thập mọi dải `MemType_Unmapped` nằm trong cửa sổ và gọi `virtmemAddReservation()` riêng cho từng dải chưa map (tuyệt đối không reserve đè lên stack thread chính).
2. **Đánh dấu trước dải đã map trong cửa sổ OC (`source/libc_shim.c`)**:
   - Gọi `oc_range_occupied(0, oc_pages)` ngay cuối `oc_arena_init()` để `oc_used[]` đánh dấu trước vùng stack `1 MB` đang nằm giữa, giúp `oc_alloc_locked()` & `oc_alloc_top_locked()` dùng liền mạch cả Hole 0 lẫn Hole 1 (`~1,856 MB`, ~28 slot `64 MB`).

---

## 18. Cột mốc Test #12 (Vào tới 3D Title Menu `SceneMenu`) & Sửa lỗi OC Reclaim + Dynamic Boost cho Test #13

### 18.1. Kết quả từ Test #12 (`miside_nx\logs\`)
- **Cửa sổ OC `1,856 MB` vượt qua `SceneLoading` thành công**:
  - `[oc] reserved 2 unmapped span(s) totaling 1855 MB inside 1856 MB window @ 0x524000000`.
  - Chọn ngôn ngữ + `FirstStart=1` đã lưu được xuống `prefs.kv`, âm thanh FMOD OpenSL phát sạch (`enq=7287 dry=0`), Gamepad button `A` hoạt động (`[Gamepad] button A`), và game đã dựng hoàn chỉnh **3D Title Menu (`SceneMenu`)** trên Mesa NVK (~15.4 fps lúc vào menu, `gpua=363 MB`).
- **Crash OOM khi bấm Chơi Mới (`New Game` → `SceneLoading (Single)`)**:
  - `miside_crash.log`: `pc=libunity.so+0x17be3bc`, `far=0x0` sau lỗi `Could not allocate memory: System out of memory! Trying to allocate: 16773320B ... MemoryLabel: Serialization`.
  - **`game.log` cho thấy RAM thực tế của toàn bộ các allocator Unity lúc crash chỉ là `418 MB`** (`ALLOC_DEFAULT=162 MB`, `ALLOC_CACHEOBJECTS=251 MB`, `ALLOC_GFX=5 MB`, `ALLOC_TYPETREE=125 KB`), và `gpua` mới dùng `266 MB live / 369 MB peak`.
  - **Nguyên nhân gốc rễ rò rỉ OC dẫn đến OOM giả**:
    1. `oc_free_locked()` (`source/libc_shim.c`) **không hề gọi `svcUnmapMemory()`**: bất kỳ trang nào đã commit đều khóa chặt cả slot `64 MB` ảo lẫn RAM vật lý `oc_pool` mãi mãi khi Unity `munmap()` giữa các scene (`SceneAihasto` → `SceneLoading` → `SceneMenu` → `New Game`).
    2. `OC_GIANT_CLAMP = 256 MB` chiếm mất 4 slot `64 MB` chỉ cho bảng `EntityId`.
    3. Sau khi `1,856 MB` OC window rò rỉ đầy, 8 lần cấp phát `127 MB PROT_NONE` kế tiếp tràn sang `mmap_fallback()` (`memalign(64 MB, 127 MB)`), đốt **`~1,016 MB` RAM vật lý newlib vào các vùng `PROT_NONE` rỗng**, đẩy `newlib` cạn kiệt đúng lúc `Serialization` xin `16 MB`.
    4. `OC_POOL_BYTES = 896 MB` giữ cố định trước 896 MB từ đầu (trong khi game chỉ cần ~418 MB sống khi biết tái chế qua `svcUnmapMemory`).
- **Tốc độ nạp cảnh & câu hỏi thư mục `"MiSide Gate1"`**:
  - Đọc `293.5 MB` ở `frame 34` đạt **`28.4 MB/s`** (`99.8%` hiệu suất SD nhờ `RaCache`, gần sát trần đọc thẻ nhớ của Switch). Tuy nhiên các lần chuyển cảnh sau (`SceneMenu`, `New Game`) chạy ở xung CPU mặc định `1020 MHz` vì `FastLoad` đã tắt vĩnh viễn ở `frame 66`.
  - Thư mục screenshot `"MiSide Gate1"` do **NACP / TitleID của NSP forwarder** mà người dùng cài trên Horizon OS quy định, không lấy từ `.nro`.

### 18.2. Các bản sửa đã áp dụng (Build Test #13)
1. **Tái chế thực sự cả slot ảo lẫn RAM vật lý OC bằng `svcUnmapMemory` (`source/libc_shim.c`)**:
   - Bổ sung `oc_src_page[]` (lưu `pool_page_idx` từng trang đã map, `0xFFFFFFFFu` = chưa map) và `oc_pool_used[]` (cấp phát run liên tiếp qua `oc_pool_alloc_run_locked()` với con trỏ `oc_pool_hint`).
   - Bổ sung `oc_unmap_range_locked(first, cnt, release_virt)`: gọi `svcUnmapMemory()` theo từng dải liên tiếp cả ở địa chỉ đích `oc_base` lẫn địa chỉ nguồn `oc_pool`, giải phóng trang vật lý về `oc_pool_used[]` cho cả `munmap_fake()` (`release_virt=1`, trả thêm slot OC ảo) lẫn `mprotect_fake(..., PROT_NONE)` (`release_virt=0`). Giữ nguyên `madvise(MADV_DONTNEED)` không unmap.
   - Hạ `OC_GIANT_CLAMP` từ `256 MB` → **`64 MB`** (giải phóng thêm 3 slot `64 MB`, đủ chứa 16 triệu `EntityId` 4-byte).
   - Bổ sung thống kê `virt` / `phys` / `peak` vào cảnh báo `OC window alloc FAILED` và log mỗi lần reclaim `>= 1–4 MB`.
2. **Mở rộng cửa sổ OC & trả `+256 MB` RAM vật lý cho `newlib` (`source/config.h`, `source/main.c`)**:
   - Hạ `OC_POOL_BYTES` từ `896 MB` → **`640 MB`** (nhờ `svcUnmapMemory` tái chế liên tục giữa các scene, trả lại **`+256 MB` RAM thật** cho `Serialization` / `libil2cpp` / allocator).
   - Hạ `stack_headroom` trong `oc_find_stack_window()` từ `128 MB` → **`64 MB`**, mở rộng cửa sổ OC từ `1,856 MB` lên **`1,920 MB`** (+1 slot `64 MB`).
3. **Tự động bật lại `FastLoad` (`1785 MHz`) khi chuyển cảnh & bảo vệ xung GPU 3D (`source/sd2_boot.c`)**:
   - Khi `!boosted && rdt > 250 ms` (bắt đầu nạp scene mới), tự động bật lại `cpu_boost(1)` (`FastLoad` 1785 MHz).
   - Vì `FastLoad` hạ xung GPU xuống `76.8 MHz` khiến khung hình 3D khó tụt dưới `33 ms`, điều kiện tắt `cpu_boost(0)` được điều chỉnh thành: `15` frame liên tiếp `< 180 ms` (sau frame 45) hoặc `boost_frames >= 60` với `rdt < 250 ms`, đảm bảo load xong trả ngay xung GPU tối đa cho cảnh 3D.

---

## 19. Kết quả Test #13 (`commit-pool EXHAUSTED` tại `640 MB`) & Sửa lỗi Im Tiếng FMOD cho Test #14

### 19.1. Kết quả từ Test #13 (`miside_nx\logs\`)
- **Xác nhận `svcUnmapMemory` reclaim, cửa sổ OC `1,920 MB` và Dynamic `FastLoad` đều hoạt động đúng**:
  - `miside_nx.log.prev`: `[oc] reserved 2 unmapped span(s) totaling 1919 MB inside 1920 MB window @ 0x3ec8000000` (không còn tràn `mmap_fallback` `127 MB PROT_NONE`).
  - `mprotect(NONE)` thu hồi liên tục `2+15+11+7+4+4+4 = 47 MB` RAM vật lý ngay khi chạy.
  - Dynamic `FastLoad` tự bật lại tại `frame 352` (`CPU boost ON -- load spike (1575 ms)`) và tự tắt tại `frame 367`.
- **Nguyên nhân crash ngay lúc nạp `SceneLoading` (`miside_crash.log`: `pc=libunity.so+0x1b1334c`, `far=0x0000003f2efffff0`)**:
  - Đỉnh nạp scene vượt ngưỡng **`640 MB`** (`[oc] commit-pool EXHAUSTED: need 321 pages (1284 KB), live=640/640 MB (peak=640 MB)`), nhưng `oc_commit_locked()` trả về `void` nên `mprotect_fake` vẫn trả `0` (báo thành công giả) thay vì `ENOMEM`, khiến `libunity.so+0x1b1334c` (`str q0, [x25, #-16]!`) ghi vào trang chưa map.
- **2 nguyên nhân gốc rễ khiến toàn bộ các lần test trước đều MẤT ÂM THANH (im tiếng hoàn toàn)**:
  1. **`AudioManager.getStreamVolume(STREAM_MUSIC)` trả `0` (`miside_nx.log` dòng 796–799)**: Unity 6.6 hỏi âm lượng hệ thống Android ở `frame 2`; `act_int()` rơi xuống `return 0`, làm Unity gọi `AudioVolumeHandler.onAudioVolumeChanged(0)` (`libunity.so+0x16a05c4`) và tự kích hoạt `mute = 1` ở mức engine → FMOD chỉ đẩy PCM `0`, khiến dòng `[fmod] OpenSL: first non-silent audio ... -- SOUND IS ON` trong `opensles.c` chưa từng bật.
  2. **Thiếu `SharedPreferences.getFloat(key, def)` (`miside_nx.log` dòng 786–787)**: `dispatch_float()` trong `source/jni_fake.c` chưa nối `SharedPreferences`, nên mọi `PlayerPrefs.GetFloat(...)` (gồm âm lượng BGM/SFX/Master mặc định `1.0f`) bị trả `0.0f`.

### 19.2. Các bản sửa đã áp dụng (Build Test #14)
1. **Khôi phục `OC_POOL_BYTES = 896 MB` & trả `ENOMEM` nguyên tử khi cạn pool (`source/config.h`, `source/libc_shim.c`)**:
   - Đưa `OC_POOL_BYTES` từ `640 MB` → **`896 MB`** (giữ nguyên toàn bộ cơ chế tái chế `svcUnmapMemory`, `OC_GIANT_CLAMP = 64 MB` và cửa sổ OC `1,920 MB`).
   - Đổi `oc_commit_locked()` trả về `int`: kiểm tra trước `need_pages <= oc_pool_pages - oc_live_pages` và bắt lỗi `svcMapMemory`, buộc `mprotect_fake()` trả `-1` + `errno = ENOMEM` nếu cạn pool thay vì báo thành công giả. Nâng giới hạn log reclaim lên 60 dòng.
2. **Sửa mất tiếng (`source/unity_jni.h`, `source/unity_jni.c`, `source/jni_fake.c`)**:
   - Trong `act_int()` (`source/jni_fake.c`): thêm xử lý `android/media/AudioManager`: `getStreamVolume -> 15`, `getStreamMaxVolume -> 15`, `getRingerMode -> 2`, `requestAudioFocus -> 1`, `isStreamMute -> 0`, `isMusicActive -> 0`.
   - Thêm `unity_prefs_get_float(k, def)` & `unity_dispatch_float()` (`source/unity_jni.c`, `source/unity_jni.h`) và nối cả `dispatch_float()` lẫn `j_CallFloatMethodA()` trong `source/jni_fake.c` để `SharedPreferences.getFloat(key, def)` đọc đúng từ `prefs.kv` hoặc trả đúng giá trị mặc định `def`.

---

## 20. Cột mốc Test #14 (Vào tới `Scene 1 - RealRoom` & Có Âm Thanh) + Gỡ Bóp Xung GPU `FastLoad` cho Test #15

### 20.1. Kết quả từ Test #14 (`miside_nx\logs\`)
- **Cột mốc lớn — Đã vào tới gameplay `Scene 1 - RealRoom`, âm thanh hoạt động & không còn crash OOM**:
  - `game.log`: `SceneAihasto (2)` → `SceneLoading (Single)` → `SceneMenu (Single)` → `SceneLoading (Single)` → **`Scene 1 - RealRoom (Single)`** (chạy liên tục tới `frame 1694`, thoát sạch khi đóng app không crash).
  - Âm thanh: sau khi người dùng kéo thanh `Volume` từ `0` → `1.0` trong Settings (`prefs.kv` lưu thành công `Volume=1`), log ghi nhận **`[fmod] OpenSL: first non-silent audio to device (peak=339) -- SOUND IS ON`** (`enq=9223 dry=0`).
  - Cơ chế tái chế OC (`svcUnmapMemory`) giải phóng hàng loạt trang giữa các scene (`peak=788/896 MB`, tụt về `425 MB live`).
- **3 hiện tượng người dùng gặp & nguyên nhân chính xác từ log**:
  1. **`3.1 FPS` trong `Scene 1` (và `4.0 FPS` khi mới vào `SceneMenu`)**:
     - `ApmCpuBoostMode_FastLoad` ép xung CPU lên `1785 MHz` nhưng **hạ xung GPU Switch xuống `76.8 MHz`** (yếu đi 4× ở Handheld / 10× ở Docked).
     - Ở `SceneMenu`, lúc `FastLoad` bật (`frame 548..607`), game chỉ đạt **`4.0–4.7 FPS`**; ngay khoảnh khắc `CPU boost OFF` chạy ở `frame 608`, FPS vọt ngay lên **`22.2 FPS`**!
     - Khi vào `Scene 1` (`frame 1442`), logic cũ thấy `rdt=1083 ms > 250 ms` liền bật lại `CPU boost ON`, làm GPU rơi về `76.8 MHz` khiến mỗi frame mất ~320 ms (`> 250 ms` nên điều kiện tự tắt không bao giờ thỏa) → kẹt vĩnh viễn ở **`3.1 FPS`** kèm việc ghi `SLOW nativeRender` xuống SD mỗi frame.
  2. **Bộ đếm trong game hiện `CPU 0% / GPU 0%`**: Game đọc `/proc/stat` và sysfs GPU Adreno của Android (không tồn tại trên Switch), trong khi GPU NVK thực tế hoạt động bình thường (`gpua live=476 MB / 512 MB`).
  3. **Cảm giác phải chạm nút `Продолжить` 2 lần**: Log dòng `938–1049` cho thấy **lần chạm đầu (`touch DOWN #1` tại `(696, 605) -> ret=1`) đã ăn ngay lập tức**, kích hoạt nạp `SceneLoading` (frame 32 tốn `1.65s` đọc `79.5 MB`); lần chạm #2 sau đó `4.5s` là không cần thiết (chậm trễ ban đầu do `FastLoad` khóa khung hình đầu ở `10 FPS`).

### 20.2. Các bản sửa đã áp dụng (Build Test #15)
1. **Bỏ tự bật lại `FastLoad` giữa game & tắt sớm sau khi boot (`source/sd2_boot.c`)**:
   - Xóa hoàn toàn nhánh `cpu_boost(1)` khi `rdt > 250 ms`; nâng ngưỡng log `SLOW nativeRender` từ `250 ms` → **`1000 ms`** để tránh spam ghi SD ở các cảnh nặng.
   - Tắt `cpu_boost(0)` ngay khi qua giai đoạn nạp boot ban đầu (`(frame_no >= 10 && fast_frames >= 5) || frame_no >= 25`) để mọi màn hình từ `MobileDisclaimer` (`30 FPS`) tới `SceneMenu` và `Scene 1` luôn giữ xung GPU đầy đủ.
2. **Nâng kích thước `GPUA_BYTES` (`source/sd2_gpuarena.c`)**:
   - Tăng `GPUA_BYTES` từ `512 MB` → **`640 MB`** (vì `Scene 1` đã chạm `476 MB / 512 MB`, phòng thiếu headroom cho các chapter sau).

---

## 21. Kết quả Test #15 (`Scene 1` đạt 16.5–18.6 FPS @ 720p) & Sửa Trục Analog Joy-Con + Render `540p` cho Test #16

### 21.1. Kết quả từ Test #15 (`miside_nx\logs\`)
- **Tốc độ cải thiện 5–6× sau khi gỡ bóp xung GPU `FastLoad`**:
  - `MobileDisclaimer` chạy **29.9 FPS**, `SceneMenu` chạy **21–28.6 FPS**, và `Scene 1 - RealRoom` nhảy từ `3.1 FPS` → **`16.5–18.6 FPS`** ổn định ở độ phân giải `1280×720` xung gốc Switch (`gpua = 482/640 MB`, âm thanh FMOD `enq=12715 dry=0`, không crash).
- **Xác nhận nguyên nhân nhấn `Продолжить` 2 lần mới vào `SceneMenu`**:
  - Đối chiếu `miside_nx.log` (dòng 960–1063) với `game.log`: ở lần chạm #1 (`touch #1` tại `frame 60+`), game đã nạp `SceneLoading (Single)` và tạo lại Swapchain #3 (`DestroySwapchainKHR` → `CreateSwapchainKHR`, làm màn hình **chớp 1 cái**), nhưng `MobileDisclaimer` (`DontDestroyOnLoad`) vẫn giữ lớp phủ và khóa `Time.timeScale` cho tới khi chạm lần #2 (`touch #2`, `18.8s`) mới chuyển sang `SceneMenu`.
- **Nguyên nhân Joy-Con trái / phải chưa di chuyển / xoay camera được (`source/jni_fake.c`)**:
  1. `g_input_devs[0].sources` đặt `0x01000501` — **thiếu bit `0x10` (`SOURCE_CLASS_JOYSTICK`)** của `InputDevice.SOURCE_JOYSTICK = 0x01000010`.
  2. `InputDevice.getMotionRanges()` rơi xuống `act_object()` và `InputDevice.getMotionRange(axis)` trả `NULL`, nên Unity `InputSystem` không đăng ký bất kỳ control `leftStick` / `rightStick` / `trigger` / `hat` nào cho `AndroidGamepad` (chỉ nhận mỗi các nút bấm A/B/LT/RT).
  3. Cũng do analog stick chưa chạy và người dùng phải chạm cảm ứng, cơ chế tự ẩn HUD chạm (`GamepadInput.UsingPad` / `MobileControls.RefreshVisibility()`) trong MiSide Android 1.3 chưa tự kích hoạt.

### 21.2. Các bản sửa đã áp dụng (Build Test #16)
1. **Cài đặt đầy đủ `InputDevice$MotionRange` & sửa `SOURCE_JOYSTICK` (`source/jni_fake.c`, `source/sd2_input.c`)**:
   - Đổi `g_input_devs[0].sources` từ `0x01000501` → **`0x01000511`** (`SOURCE_JOYSTICK | SOURCE_GAMEPAD | SOURCE_KEYBOARD`).
   - Thêm bảng tĩnh `g_pad_ranges[8]` (`AXIS_X`, `AXIS_Y`, `AXIS_Z`, `AXIS_RZ`, `AXIS_HAT_X`, `AXIS_HAT_Y`, `AXIS_LTRIGGER`, `AXIS_RTRIGGER`) cùng `FakeMotionRange`, `FakeMotionRangeList`, `FakeMotionRangeIter` (`TAG_MOTION_RANGE`, `TAG_MOTION_RANGE_LIST`, `TAG_MOTION_RANGE_ITER`).
   - Cài đặt đầy đủ getter trong `dispatch_object` / `j_CallObjectMethodA` (`getMotionRanges`, `getMotionRange(axis)`, `List.iterator`, `List.get`, `Iterator.next`), `dispatch_int` trước `unity_owns_class` (`MotionRange.getAxis/getSource`, `List.size/isEmpty`, `Iterator.hasNext`), `dispatch_float` (`getMin/Max/Range/Flat/Fuzz/Resolution`), `j_GetObjectClass` và `j_IsInstanceOf`. Bổ sung thêm `axes[12..13]` (`AXIS_RX/RY` compat) và log chẩn đoán khi bơm joystick & khi Unity đọc `getAxisValue`.
2. **Giảm độ phân giải render Handheld xuống `960×540` để hướng tới `30 FPS` ở mức OC thấp `1224 CPU / 460 GPU / không OC RAM` (`source/config.h`)**:
   - Đổi `CP_FORCE_SCREEN_W/H` từ `1280×720` → **`960×540`** (16:9 `qHD`,Switch VI tự upscale phần cứng lên 720p, giảm **43.75%** số pixel render & băng thông RAM) và `CP_DOCKED_SCREEN_W/H` từ `1920×1080` → **`1280×720`**.
3. *(Lưu ý: Đã tạo `backup\backup1.zip` chỉ chứa code/tools/docs theo yêu cầu người dùng trước Test #15, giữ nguyên không đụng tới.)*

---

## 22. Bản cập nhật Test #17 (OC mặc định `1224/460/stock`, `540p`, SMAA & Phát hành GitHub v1.0)

### 22.1. Module khởi động riêng cho bản Release chính thức
- Phần boot splash của bản phát hành chính thức được bảo trì riêng (ngoài public repository) và chỉ tự động kích hoạt ở bản build Release chính thức thông qua kiểm tra `#if __has_include(...)` trong `source/main.c` / `source/sd2_boot.c`. Mã nguồn public vẫn biên dịch sạch bình thường không cần module này.

### 22.2. Ép xung mặc định `1224 CPU / 460 GPU / stock RAM` (`source/nx_clocks.{h,c}`, `main.c`, `sd2_boot.c`)
- `nx_clocks_init()` khởi tạo `clkrstInitialize()`, mở duy nhất `PcvModuleId_CpuBus` và `PcvModuleId_GPU`, và lưu xung gốc (`g_orig_cpu_hz`, `g_orig_gpu_hz`). **`PcvModuleId_EMC` (RAM) tuyệt đối không được mở hay đụng tới** (giữ RAM stock 100%).
- Trong giai đoạn nạp boot, giữ `FastLoad`; ngay khi `cpu_boost(0)` kết thúc ở `frame 10..25` (`sd2_boot.c`), gọi `nx_clocks_set_game_active(1)` + `nx_clocks_apply_game()` để đặt **CPU `1224 MHz` (`1224000000`)** và **GPU Handheld `460.8 MHz` (`460800000`)** (trong Docked nếu GPU đang `>= 460.8 MHz`, ví dụ `768 MHz`, không hạ xuống).
- Tự áp dụng lại khi focus trở lại (`nx_applet_hook`) và trả về `g_orig_cpu_hz`/`g_orig_gpu_hz` rồi `clkrstExit()` khi thoát (`nx_clocks_shutdown()`).

### 22.3. Giữ độ phân giải `540p` (GPU-bound) & bật SMAA an toàn (`source/config.h`, `source/nx_smaa.{h,c}`, `sd2_boot.c`)
- **Render `540p` (`source/config.h`)**: Đặt `CP_FORCE_SCREEN_W` / `CP_FORCE_SCREEN_H` về **`960×540`** (chuẩn 16:9 `qHD`, giảm tải fragment GPU cho cảnh 3D vốn đang GPU-bound; giữ Docked `1280×720`). Cảm ứng tự quy đổi qua `screen_width`/`screen_height`.
- **Khử răng cưa SMAA qua IL2CPP reflection (`source/nx_smaa.c`)**:
  - Tra bảng `so_try_find_addr_rx(&il2cpp_mod, ...)` trong `libil2cpp.so` để quét các assembly tìm `UnityEngine.Object::FindObjectsOfType(Type)` và `UnityEngine.Rendering.PostProcessing::PostProcessLayer` / `SubpixelMorphologicalAntialiasing`.
  - Gọi định kỳ `nx_smaa_tick(frame_no)` trong `sd2_boot.c` (bắt đầu từ `frame 20`, lặp mỗi `90` frame để bắt kịp các cảnh mới). Chỉ kích hoạt `antialiasingMode = 2` (`SMAA`) và `quality = 0` (`Low`, tối ưu FPS ở 540p) khi kiểm tra chắc chắn **`m_Resources != NULL`** để tránh `NullReferenceException` khi thiếu `PostProcessResources.smaaLuts`.

### 22.4. Tư liệu GitHub & Kiểm chứng Build Test #17
- Tạo `.gitignore` loại trừ hoàn toàn `*.apk`, `*.so`, `*.nro`, `*.elf`, `miside_nx/`, `assets/`, `temp/`, `backup/`, `logs/`.
- Tạo `README.md` hướng dẫn chi tiết cho người dùng: yêu cầu bản `MiSide 1.3 Android arm64-v8a`, danh sách 5 file `.so` + thư mục `assets/`, sơ đồ chép vào `sdmc:/switch/miside_nx/`, bảng ánh xạ đầy đủ Joy-Con / Pro Controller & cảm ứng, và cách tự build.
- Kiểm chứng build Test #17:
  - `miside_nx\miside_nx.nro` (`25,032,394` bytes ≈ `23.87 MB`), `NRO0` + `ASET` + JPEG `ffd8ff`, NACP Title=`MiSide`, Author=`Bánh Mì` (`42c3a16e68204dc3ac`), Version=`1.0`.
  - `.init_array` giữ đúng thứ tự `hos21_reserve_tls_slots` (`0x996a0` tại `0x172c018`) trước `_GLOBAL__sub_I_eh_globals.cc` (`0x9ae40` tại `0x172c070`); `backup\backup1.zip` & `backup\backup2.zip` nguyên vẹn.

---

## 23. Điều tra Log Bug Report (`v1.0` -> `v1.0.1` / Test #18)

### 23.1. Phân tích toàn bộ `miside_nx\logs\` từ người dùng
1. **Lỗi #2 — Đen màn hình khi khởi động (`stall.log` Phiên 4, frame 0, STALL #1..#17):**
   - `Unity Main Thread` bị treo vĩnh viễn tại `pthread_cond_wait_fake` (`source/imports.c:194`) bên trong `PlatformThread::Create` (`libunity.so+0x1b268b8`), không tạo được các worker thread (`Background Job.Worker 13..15` không xuất hiện).
   - Nguyên nhân: Mỗi thread được ép tối thiểu **`2 MB`** stack (`pthread_create_fake`), tổng 20+ thread chiếm > 40 MB + khoảng trống `64 MB stack_headroom` trong `StackRegion` khi ASLR dồn `StackRegion` gần đỉnh khiến `StackRegion` hết chỗ cấp phát stack cho thread mới (thất bại ngẫu nhiên theo ASLR mỗi lần mở app).
   - Cửa sổ OC `1920 MB` dùng gần hết `StackRegion` `2048 MB`.
2. **Lỗi #1 — Crash thường xuyên giữa game (`miside_crash.log`, `game.log`, `game-prev.log`, `miside_nx.log`):**
   - **Tất cả 4 bản crash đều xuất phát từ OOM / cạn arena bộ nhớ** (không phải lỗi shader hay logic GPU):
     - `miside_crash.log` Crash #2 & #4: `pc=libunity.so+0x15a25a8`, `far=0x00000000000000a8` (`x0=0` — `Vulkan - Out of memory! allocating memory for buffer` trong `game.log` khi nạp cảnh sau `Scene 6 - BasementFirst`, `gpua live=639/640 MB`).
     - `miside_crash.log` Crash #1 & #3: `pc=libunity.so+0x15c5c68` (`far=0x8`), `pc=libunity.so+0x1b2b3e4` (`far=0x18`, `System out of memory! Trying to allocate 538800B MemoryLabel: Animation` trong `game-prev.log`).
     - `miside_nx.log` dòng `1179..2207`: `[mmap] WARNING: OC window alloc FAILED for 127 MB (virt=1665/1920 MB, phys=566..694/896 MB) -> heap-backed arena`. Mặc dù vẫn còn **200–330 MB pool vật lý trống** (`phys=566/896`) và hơn **250 MB ảo rời rạc**, `oc_alloc_locked()` chỉ cho `pass 2` tràn ở slot cuối cùng nên thất bại mọi cấp phát `127 MB` (64 MB giữ lại + 63 MB over-map căn chỉnh 256 MB) ở các slot `64 MB` giữa cửa sổ, làm cấp phát rớt xuống `newlib heap` thật và làm tràn RAM tiến trình (~3.2 GB).
     - Đồng thời `__libnx_initheap()` (`source/main.c`) đang trừ `GFX_RESERVE_MB` (`192 MB`) hai lần trên một số nhánh, làm mất oan 192 MB RAM khả dụng, và `MMAP_ARENA_RESERVE` giữ `192 MB` heap tĩnh dù đã có OC window.
3. **Lỗi bonus phát hiện trong `miside_nx.log` dòng 10–12:**
   - `cpu_boost(1)` được gọi **trước** `nx_clocks_init()`, làm `[clocks] init ok` chụp nhầm xung FastLoad (`orig CPU=1785 MHz GPU=76 MHz`) thay vì xung gốc thật của máy để khôi phục khi thoát.
4. **Lỗi #3 — "Interaction freeze" (tương tác 2 lần cùng đồ vật thì đơ tương tác nhưng vẫn đi lại được):**
   - Kiểm tra `miside_nx.log` & `game.log`: `[Gamepad] button A` vẫn tiếp tục được bơm đều từ `sd2_input.c` → JNI → `UnityEngine.InputSystem` (`game.log` dòng 76–89 ghi nhận liên tiếp 10+ lần `[Gamepad] button A`), và `game-prev.log` còn vào tới `Scene 6 - BasementFirst` hoàn chỉnh.
   - Hiện tượng kẹt trạng thái `dontClick` / `canInteractive` / double-click nhiều khả năng đến từ logic gameplay của chính bản Android beta khi spam phím hoặc trùng `down_ms == event_ms` trên `KeyEvent` khi chuyển focus Home/Sleep.

### 23.2. Các bản vá đã áp dụng cho `v1.0.1` (Test #18)
1. **Khắc phục đen màn hình khi khởi động (`source/main.c`, `source/imports.c`):**
   - Nâng `stack_headroom` trong `oc_find_stack_window()` từ `64 MB` → **`128 MB`** để luôn chừa đủ không gian ảo `StackRegion` cho mọi worker thread của Unity bất kể vị trí ASLR.
   - Trong `pthread_create_fake()`: giữ `2 MB` stack floor cho main thread (`ts->is_main`), hạ floor cho các worker thread phụ xuống **`512 KB`**, và thêm fallback retry **`256 KB`** kèm log `[pthread]` nếu `pthread_create()` vẫn lỗi.
2. **Khắc phục crash OOM & phân mảnh OC window (`source/libc_shim.c`, `source/config.h`, `source/main.c`, `source/sd2_gpuarena.c`):**
   - Sửa `oc_alloc_locked()` + `munmap_fake()` (`source/libc_shim.c`): cho phép `pass 2` đặt phần giữ lại `64 MB` vào **bất kỳ slot 256MB-aligned nào còn trống** trong toàn OC window (`oc_trim_add_locked`), và chặn đúng lần `munmap()` cắt đuôi (`oc_trim_consume_locked`) để không giải phóng nhầm slot kế bên. Nâng `OC_CLAMP_MAX` lên `32`.
   - Thu hồi `192 MB` RAM bị trừ trùng trong `__libnx_initheap()` (`source/main.c`), giảm `MMAP_ARENA_RESERVE` `192 MB → 64 MB` (`source/config.h`), tăng `OC_POOL_BYTES` `896 MB → 960 MB` (`source/config.h`), và tăng `GPUA_BYTES` `640 MB → 832 MB` (`source/sd2_gpuarena.c`, kèm log `[gpua] arena full` nếu chạm trần).
3. **Sửa thứ tự chụp xung gốc (`source/main.c`):**
   - Gọi `nx_clocks_init()` **trước** `cpu_boost(1)` để lưu đúng xung gốc thật của Switch trước khi bật FastLoad.
4. **Siết chuẩn `KeyEvent` & nhả phím khi mất focus (`source/sd2_input.c`, `source/jni_fake.c`):**
   - Lưu `key_down_ms[]` riêng từng nút để `ACTION_UP` mang đúng thời điểm nhấn ban đầu (`down_time`), reset nút/stick về `0` khi `!AppletFocusState_InFocus`, và xử lý tường minh `getRepeatCount` / `getFlags` / `getScanCode` / `isCanceled` trong `key_dispatch_int()`.
5. **Kiểm chứng build Test #18 (`miside_nx\miside_nx.nro`):**
   - Build thành công (`exit code 0`, `25,032,394` bytes ≈ `23.87 MB`), `NRO0` + `ASET` + JPEG `ffd8ff`, `MiSide` / `Bánh Mì` (`42c3a16e68204dc3ac`) / `1.0`, `.init_array` giữ đúng thứ tự `hos21_reserve_tls_slots` (`0x996a0`) trước `_GLOBAL__sub_I_eh_globals.cc` (`0x9ae40`). `backup1.zip`, `backup2.zip`, `backup3.zip` nguyên vẹn.
