# Project Status — MiSide Nintendo Switch Port (`miside_nx`)

> Cập nhật lần cuối: `2026-12-17`
> Trạng thái tổng quan: **v1.0.1 / Test #18 READY! Đã tìm & vá 2 lỗi lớn từ report người dùng trong `miside_nx\logs\`: (1) đen màn hình lúc mở do cạn `StackRegion` khi tạo worker thread (`stack_headroom` 64→128 MB, worker stack 2 MB→512 KB + retry 256 KB); (2) crash OOM khi chuyển cảnh (`pass 2` cho mọi slot 256MB-aligned + bảo vệ tail-trim, thu hồi 192 MB trừ trùng ở `__libnx_initheap`, `MMAP_ARENA_RESERVE` 192→64 MB, `OC_POOL_BYTES` 896→960 MB, `GPUA_BYTES` 640→832 MB), đồng thời sửa chụp xung gốc `nx_clocks_init()` trước FastLoad và chuẩn hóa `KeyEvent`/`focus-release`.**

---

## Tiến độ theo từng Phase

| Phase | Nội dung | Trạng thái | Ghi chú |
|---|---|---|---|
| **Phase 0** | Recon APK, phân tích ELF/Shaders/CPU ISA, tham khảo `sd2-nx` & `cwkingdom_nx`, kiểm tra toolchain cục bộ, lập Plan | **DONE** | MiSide 1.3 APK là Unity `6000.6.4f1` **Vulkan-only**; dùng Mesa 26.2.4 NVK (`libvulkan.a` + `vkCreateViSurfaceNN`) |
| **Phase 1** | Dựng khung dự án `miside_nx`, convert `icon.png` → `temp/icon.jpg`, cấu hình `Makefile` (`MiSide` / `Bánh Mì` / `1.0`) + Mesa NVK + Hệ thống Log/Crash Dumper | **DONE** | Đã build `miside_nx.nro` (`23.28 MB`), verify UTF-8 NACP & JPEG icon |
| **Phase 2** | Reverse `libunity.so` (`6000.6.4f1`) & `libil2cpp.so`: tìm RVA/fingerprint engine patches, 23-site 64MB region patch, Boehm GC hooks, bảng `RegisterNatives` (5-arg `initJni`), kiểm kê toàn bộ UND symbols | **DONE** | Đã kiểm chứng tĩnh 100%: 9/9 engine RVAs, 23/23 region sites, 8/8 GC guards, 0 symbol thiếu |
| **Phase 3** | Xây dựng Vulkan Bridge (`vk_bridge.c`) + JNI stubs MiSide + `tools/stage_sd.ps1` → **First Boot lên Logo / Menu trên hardware** | **DONE (Test #12!)** | **Đã vượt qua `SceneLoading`, lưu `prefs.kv`, vào tới 3D Title Menu (`SceneMenu`) với đầy đủ chữ Cyrillic, FMOD audio sạch (`dry=0`) và nhận Gamepad A!** |
| **Phase 4** | Gameplay & Ổn định: Audio (FMOD/OpenSL), Save game local, Memory/RAM tuning (tránh OOM 3.2 GB), sửa lỗi đồ họa/shader NVK, chạy qua `Scene 4`/`5`/`6` | **IN PROGRESS (v1.0.1 / Test #18 ready)** | Đã vá lỗi đen màn hình lúc khởi động (`StackRegion` + `pthread_create_fake`) và 4/4 crash OOM sau `Scene 6 - BasementFirst` (`oc_alloc_locked` pass 2 + `__libnx_initheap` + `OC_POOL` 960 MB + `GPUA` 832 MB), sẵn sàng test xác nhận |
| **Phase 5** | Điều khiển Switch chuẩn FPS (Dual-Stick Joy-Con / Pro Controller, nút tương tác, camera mượt, touch phụ) + Video `.mp4` (FFmpeg / `AMediaCodec` bridge) + Dock/Handheld + HOME/Sleep | **IN PROGRESS (Test #17 ready)** | Đã bật `SOURCE_CLASS_JOYSTICK` + 8 trục `InputDevice$MotionRange` (trái di chuyển, phải xoay camera, tự ẩn HUD ảo), thêm màn hình khởi động mã hóa `4s` nhúng `.nro` và trả xung an toàn khi sleep/thoát |
| **Phase 6** | QA dài hạn, tinh chỉnh FPS/nhiệt/RAM, hoàn thiện bản v1.0 & tài liệu GitHub | **IN PROGRESS** | Đã tạo `.gitignore` sạch bản quyền & `README.md` hướng dẫn chi tiết cho người dùng; sẵn sàng QA Test #17 trên Switch thật |

---

## Những gì đã hoàn thành trong phiên này
1. Phân tích toàn diện `miside_1.3-apkvision.apk` (`1.79 GB`, `arm64-v8a`, Unity `6000.6.4f1`, IL2CPP metadata v108, Built-in RP + PostProcessing, 24 scenes, 38 video `.mp4`, Vulkan-only).
2. Reverse & kiểm chứng tĩnh 100% các RVA/guard cho Unity `6000.6.4f1` (`5-arg initJni`, `ChoreographerBase::Get`, `WaitVSync`/`VSYNC_COUNTER`, `GetAndroidAudioOutputType`, `FMOD OpenSL #0x410`, `23/23` allocator 64MB sites, `8/8` Boehm GC globals + 3 symbol thiếu `AHardwareBuffer_acquire`, `fseeko64`, `ftello64`).
3. Dựng mã nguồn tại `source/`, tích hợp log chi tiết (`miside_nx.log` + xoay vòng `.prev`, `miside_crash.log` lock-free 24-frame backtrace giải mã cả 5 `.so`, `stall.log`), và vô hiệu hóa toàn bộ IL2CPP hook cũ của SD2/CloverPit.
4. Viết `source/vk_bridge.c` / `vk_bridge.h` bắc cầu `libvulkan.so` sang Mesa 26.2.4 NVK (`vkCreateAndroidSurfaceKHR` → `vkCreateViSurfaceNN`, lọc extension/layer, `flockfile`/`funlockfile` shim).
5. Tạo `Makefile`, `tools/build.ps1`, `tools/stage_sd.ps1`, build thành công **`miside_nx.nro` (`23.28 MB`)** với NACP chuẩn (`MiSide`, `Bánh Mì`, `1.0`) và icon nhúng từ `icon.png`.
6. **Điều tra & vá lỗi Test #1**:
   - Đọc `miside_nx\logs\miside_crash.log` & `miside_nx.log` → game đã chạy qua relocation, 23/23 region patches, `initJni`, `NWindow 1280x720`, tới `nativeRender frame 0`.
   - Phát hiện Unity 6.6 `EntityId` `mmap(4 GB, PROT_NONE)` vượt cửa sổ OC `1152 MB` + `Mimalloc` bật mặc định.
   - Đã vá `source/libc_shim.c` (clamp `PROT_NONE` > 256 MB trong OC window + bảo vệ `munmap`/`mprotect`), tắt Mimalloc (`memorysetup-main-allocator-mimalloc-enabled=0` ở `boot.config`, `main.c`, `stage_sd.ps1`), chuyển toàn bộ logs vào `logs/`, và sửa byte UTF-8 author `"Bánh Mì"` trong `tools/build.ps1`.
7. **Điều tra & vá lỗi Test #2**:
   - Đọc `miside_nx\logs\` Test #2 → xác định 2 nguyên nhân:
     1. `OC_GIANT_CLAMP` 256 MB cắt nhầm allocation `319 MB` (`256 MB + 64 MB - 1 page`) của TLSF/DynamicHeap → `mprotect(base + 256 MB)` trả `ENOMEM` gây NULL deref tại `libunity.so+0x1b19900`. Đã tách ngưỡng `OC_GIANT_THRESH = 512 MB` để chỉ clamp cấp phát > 512 MB.
     2. Unity đọc `boot.config` qua `AssetManager.open("bin/Data/boot.config")` → `new Scanner(is, "UTF-8").useDelimiter("\\A").next()`, nhưng `j_GetObjectClass()`/`Class.forName()` trả `java/lang/Object` làm `unity_jni.c` không nhận được → `Scanner.next()` trả `""` và Mimalloc vẫn chạy. Đã nối thực `open` + `Scanner` qua `UJ_INPUTSTREAM`/`UJ_SCANNER` trong `unity_jni.c` & `jni_fake.c`.
8. **Điều tra & vá lỗi Test #3**:
   - Xác nhận `boot.config` đọc thành công (`265 bytes`), Mimalloc đã tắt (`Dynamic Heap`), `EntityId 4GB` vượt qua.
   - Sửa lỗi trong `source/libc_shim.c`: cấp phát clamp `4096 MB` từ đỉnh cửa sổ OC (`oc_alloc_top_locked`) và ưu tiên kiểm tra `oc_page_used_locked` trước `oc_clamped_find_slack_locked` trong `munmap_fake` / `mprotect_fake` để không chặn nhầm `mprotect` của slot OC bình thường ở `0x2f78000000`.
9. **Điều tra & vá lỗi Test #4**:
   - Test #4 vượt qua toàn bộ bộ nhớ + JNI khởi tạo và đã gọi tới `vkCreateInstance` (`1.4.354`) + nhận `GPU: NVIDIA Tegra X1 (GM20B) (NVK GM20B)`.
   - Sửa 2 lỗi gốc trong `source/jni_fake.c` (`Class.forName()` trả `"java/lang/Object"` làm `SDK_INT=0`, `MEDIA_MOUNTED=NULL`, `DisplayMetrics=0`) và `source/util.h` + `util.c` + `imports.c` (`BIONIC_TLS_SIZE` `0x400` nhỏ hơn ELF TLS `0x4d0` của NVK/`libnak_rs.a` + chưa nạp `.tdata`, gây tràn TLS & crash `_ZL15eh_globals_dtorPv` lúc thoát app).
   - Bổ sung log `[io] open(W)` (`libc_shim.c`) và log `ENTER` cho `vkCreateAndroidSurfaceKHR` / `vkCreateDevice` (`vk_bridge.c`).
10. **Điều tra & vá lỗi Test #5**:
   - Thời gian tới Vulkan rút xuống **3.9s**; `Class.forName` mở khóa đúng `Android OS 13 (API 33)` và PlayerPrefs `prefs.kv` (`1280x720`).
   - Phát hiện nguyên nhân crash tức thì `eh_globals_dtor` trên `x0=0xfffff90cc27afb81`: kernel Horizon OS 21.0.0+ ghi `thread_cpu_time` vào `tpidrro_el0+0x108` (`tls_array[0]` của `libnx-4.9.0`), trùng đúng slot `0` của `_GLOBAL__sub_I_eh_globals.cc`.
   - Đã thêm `__attribute__((constructor(101), used)) hos21_reserve_tls_slots()` trong `source/main.c` giữ chỗ trước slot `0..14` (xác minh `.init_array[3]` < `[14]`) và thêm `vkDestroyInstance` log trong `source/vk_bridge.c`.
11. **Mốc Test #6 & Vá lỗi cho Test #7**:
   - **Test #6 chạy sạch không crash** tới `frame 537`: Vulkan NVK (`1280x720`, swapchain 3 ảnh) + FMOD OpenSL (`3139` mixer callbacks, `dry=0`) hoạt động đầy đủ và **hiển thị màn hình đầu tiên `SceneAihasto (2)` (`Kir Alban Team / Steam`)**.
   - Xác định 3 nguyên nhân đứng ở màn hình này (và tốc độ 10.1 fps): (a) thiếu gọi `OnVSync(rel_ns)` (`libunity+0x1687070`) làm `TimeManager` đứng `0.0s`; (b) `Display.getRefreshRate()` trả `0.0f` và `Configuration.densityDpi` trả `0`; (c) chưa bơm `MotionEvent`/`KeyEvent`/`InputDevice` qua `nativeInjectEvent`.
   - Đã sửa đồng bộ trong `sd2_offsets.h`, `sd2_patches.c`, `sd2_boot.c`, `unity_jni.c`, `jni_fake.{h,c}` và `sd2_input.c`, build lại `miside_nx\miside_nx.nro` (`23.29 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).
12. **Mốc Test #7 & Vá lỗi cho Test #8**:
   - **Test #7 xác nhận đồng hồ `OnVSync` + `TimeManager` + Touch + Gamepad hoạt động**: chạm tại `(647, 617)` đã bấm trúng nút `MobileDisclaimer` và chuyển cảnh vào `SceneLoading (Single)` ở **29.9 fps**, tay cầm Switch (`button A`) đã nhận.
   - Phát hiện 2 nguyên nhân giao diện thiếu chữ Cyrillic & màn hình không cập nhật sau khi đổi cảnh: (a) 7 hàm NDK `ASystemFontIterator_*`/`AFont_*` chưa cài đặt (`dlsym` trả `NULL`); (b) Unity tạo lại swapchain ở `SceneLoading` với `presentMode=0` (`IMMEDIATE`), khiến Mesa WSI đặt `swap_interval=0`.
   - Đã cài đặt xuất `PlSharedFontType_Standard` → `sysfont.ttf` (`ndk_stubs.c`, `imports.c`, `main.c`), ép `VK_PRESENT_MODE_FIFO_KHR` & bảo vệ `nwindowSetDimensions` (`vk_bridge.c`, `android_native_unity.c`), và build lại `miside_nx\miside_nx.nro` (`23.29 MB`).
13. **Điều tra Test #8 & Vá lỗi cho Test #9**:
   - Disassembly `libunity.so` cho thấy Unity nạp font hệ thống theo **2 bước**: sau `ASystemFontIterator` + `/etc/fonts.xml`, engine gọi `opendir("/system/fonts")` (`GetPathsToOSFonts` `0xf94334`) để lập `g_FontMap` — trước đó `opendir`/`access` chưa redirect nên bảng này rỗng.
   - `stall.log` & `miside_nx.log` chỉ ra `frame 64` kẹt **`17.253 giây`** trong `read_fake()` uncached (`libc_shim.c:1932`) vì `g_ra[i].fd` khởi tạo `0` trong BSS làm `ra_attach()` (`fd < 0`) không bao giờ chạy; đồng thời ngưỡng 4 MB bỏ sót 18/24 `sharedassets*.resource`.
   - Đã sửa `<game_root>/fonts/sysfont.ttf` + `fonts.xml`, `opendir_fake`/`access_fake`/`asset_redirect` (`ndk_stubs.c`, `libc_shim.c`, `imports.c`), và sửa `RaCache` (`ra_init_locked`, `24x512KB` LRU, ngưỡng `4KB`, `pread_fake`, `mmap_fake`); build lại `miside_nx\miside_nx.nro` (`23.30 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).
14. **Mốc Test #9 & Vá lỗi cho Test #10**:
   - **Test #9 xác nhận chữ tiếng Nga / Cyrillic hiển thị 100%** trên màn hình `MobileDisclaimer` (`ВНИМАНИЕ`, `Продолжить`) và `FIFO` Swapchain #3 chạy tới `frame 1605` (`29.9 fps`).
   - Disassembly `nativeInjectEvent` (`libunity.so+0x16a3980` → `0x16b33bc` / `0x167d694`) chỉ ra tham số thứ 4 là **`displayId`** (`0` = màn hình chính), nhưng `sd2_input.c` đang truyền `CP_DEVICE_TOUCH = 2` nên Unity UI gán mọi touch cho màn hình số `2` và bỏ qua nút bấm; đồng thời `j_CallLongMethod*` đang cắt 32-bit cho `getEventTime` (`jlong`).
   - Đã sửa `displayId = 0` trong `source/sd2_input.c` (kèm log `-> ret=%u`) và `dispatch_long()` 64-bit trong `source/jni_fake.c`; build lại `miside_nx\miside_nx.nro` (`23.30 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).
15. **Điều tra Test #10 & Tối ưu `RaCache` cho Test #11**:
   - Test #10 xác nhận `touch #1 -> ret=1` kích hoạt `SceneLoading (Single)` chỉ sau 9 ms (`GPU 146 -> 205 MB`), nhưng `frame 51` mất `25.649s` vì `RA_WIN=512KB` đọc dư trên mỗi block LZ4 32–128 KB ngẫu nhiên của `data.unity3d`, khiến người dùng thoát app trước khi `frame 52` kịp hiện cảnh mới.
   - Đã sửa `RA_WIN = 64 KB`, `RA_DIRECT_THRESH = 16 KB` (`ra_read_locked()` dùng chung) và thêm `ra_stats_dump_and_reset()` khi `SLOW nativeRender > 1000 ms` (`libc_shim.c`, `libc_shim.h`, `sd2_boot.c`); build lại `miside_nx\miside_nx.nro` (`23.30 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).
16. **Mốc Test #11 & Mở rộng Cửa sổ OC (~1.8 GB) cho Test #12**:
   - **Test #11 giảm thời gian nạp `SceneLoading` xuống còn `8.85 giây`** (từ `23.1s`), nhưng crash OOM (`libil2cpp.so+0x25a3e18`, `far=0x8`) do ASLR đặt stack chính giữa vùng `2,048 MB` nên `oc_find_stack_window()` chỉ dùng 1 hole (`960 MB`), làm 9 lần `127 MB PROT_NONE` tràn sang RAM thật.
   - Đã cập nhật `oc_find_stack_window()` (`source/main.c`) giữ `128 MB` headroom và `virtmemAddReservation()` riêng từng dải unmapped trên cả 2 hole, đồng thời gọi `oc_range_occupied(0, oc_pages)` trong `oc_arena_init()` (`source/libc_shim.c`) để đánh dấu trước stack giữa cửa sổ; build lại `miside_nx\miside_nx.nro` (`23.30 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).
17. **Mốc Test #12 (Vào tới 3D Title Menu) & Vá lỗi OC Reclaim + Dynamic Boost cho Test #13**:
   - **Test #12 đạt cột mốc lớn**: Game qua `SceneLoading`, lưu `prefs.kv`, phát âm thanh FMOD sạch (`enq=7287 dry=0`), nhận Gamepad button `A` và **hiển thị đầy đủ 3D Title Menu (`SceneMenu`)** trên Mesa NVK.
   - Bấm **New Game** bị crash OOM (`libunity.so+0x17be3bc`) dù toàn bộ Unity chỉ dùng `418 MB`, vì `oc_free_locked()` chưa gọi `svcUnmapMemory()` trả lại slot & RAM vật lý khi chuyển scene khiến OC window `1,856 MB` tràn và 8 lần `127 MB PROT_NONE` ăn sạch `~1 GB` RAM newlib.
   - Đã thêm tái chế `svcUnmapMemory()` trong `source/libc_shim.c` (`munmap` & `mprotect(PROT_NONE)`), hạ `OC_GIANT_CLAMP` 256→64 MB, `OC_POOL_BYTES` 896→640 MB (`source/config.h`), `stack_headroom` 128→64 MB (`source/main.c`, OC window `1,920 MB`), và tự động bật lại `FastLoad` 1785 MHz mỗi lần chuyển scene (`source/sd2_boot.c`); build lại `miside_nx\miside_nx.nro` (`23.30 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).
18. **Điều tra Test #13 (`640 MB` cạn pool) & Sửa mất âm thanh cho Test #14**:
   - Test #13 xác nhận `svcUnmapMemory` tái chế tốt (`47 MB` được trả lại), hết tràn OC window (`1,920 MB`), Dynamic `FastLoad` tự bật khi load, nhưng `640 MB` bị chạm trần đúng đỉnh nạp `SceneLoading` (`live=640/640 MB` → `libunity+0x1b1334c`).
   - Đồng thời phát hiện 2 lỗi làm mất tiếng hoàn toàn ở các lần test trước: `AudioManager.getStreamVolume` trả `0` (khiến Unity tự mute FMOD qua `onAudioVolumeChanged(0)`) và `SharedPreferences.getFloat` chưa nối (làm `PlayerPrefs.GetFloat` âm lượng luôn trả `0.0f`).
   - Đã nâng `OC_POOL_BYTES` lên **`896 MB`** (`source/config.h`), cho `oc_commit_locked`/`mprotect_fake` trả `ENOMEM` nguyên tử (`source/libc_shim.c`), thêm `AudioManager` volume/focus (`source/jni_fake.c`) và `SharedPreferences.getFloat` (`source/unity_jni.{h,c}`, `source/jni_fake.c`); build lại `miside_nx\miside_nx.nro` (`23.30 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).
19. **Mốc Test #14 (Vào `Scene 1 - RealRoom` & Có Âm Thanh) + Gỡ Bóp Xung GPU `FastLoad` cho Test #15**:
   - **Test #14 đạt cột mốc lớn**: Vào thẳng gameplay **`Scene 1 - RealRoom (Single)`**, chạy tới `frame 1694` không crash, `svcUnmapMemory` tái chế tốt (`peak=788/896 MB` → `425 MB`), và âm thanh FMOD chạy chuẩn sau khi kéo volume lên `1.0` (`SOUND IS ON`, `enq=9223 dry=0`).
   - Phân tích log phát hiện `SceneMenu` bị kẹt `4.0 FPS` rồi vọt lên `22.2 FPS` ngay khi `CPU boost OFF` chạy ở `frame 608`, còn `Scene 1` bị kẹt vĩnh viễn ở `3.1 FPS` do `FastLoad` bật lại ở `frame 1442` hạ xung GPU xuống `76.8 MHz` (`> 250 ms`/frame nên không tự tắt).
   - Đã bỏ tự bật lại `FastLoad` giữa game, tắt `FastLoad` sớm ở `frame 10–25` và nâng ngưỡng log `SLOW nativeRender` lên `1000 ms` (`source/sd2_boot.c`), đồng thời mở rộng `GPUA_BYTES` 512→**`640 MB`** (`source/sd2_gpuarena.c`); build lại `miside_nx\miside_nx.nro` (`23.30 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).
20. **Kết quả Test #15 (`16.5–18.6 FPS` @ `720p`) & Mở Khóa 2 Cần Analog Joy-Con + `540p` cho Test #16**:
   - **Test #15**: `SceneMenu` đạt `21–28.6 FPS`, `Scene 1 - RealRoom` đạt `16.5–18.6 FPS` ổn định (`gpua 482/640 MB`, không crash). Đồng thời tạo bản sao lưu code thuần tại `backup\backup1.zip` (86 files).
   - **Sửa 2 cần analog Joy-Con (`source/jni_fake.c`, `source/sd2_input.c`)**: Bổ sung bit `SOURCE_CLASS_JOYSTICK` (`0x01000501` → `0x01000511`) và cài đặt đầy đủ `InputDevice.getMotionRanges()`/`getMotionRange()`/`InputDevice$MotionRange` (8 trục X/Y/Z/RZ/HAT/Trigger) để Unity InputSystem nhận cần trái/phải và tự kích hoạt cơ chế ẩn HUD ảo (`GamepadInput.UsingPad`).
   - **Tối ưu hướng tới `30 FPS` ở `1224/460/stock RAM` (`source/config.h`)**: Đặt độ phân giải render Handheld `960×540` (Docked `1280×720`) giúp giảm 43.75% tải pixel & băng thông RAM; build lại `miside_nx\miside_nx.nro` (`23.30 MB`, UTF-8 `Bánh Mì` `42c3a16e68204dc3ac`, `.init_array[3] < [14]`).

21. **Bản cập nhật Test #17 / v1.0 (OC `1224/460/stock`, `540p`, SMAA & Tài liệu GitHub)**:
   - Bảo trì riêng module boot splash cho bản phát hành `.nro` chính thức (tách khỏi repo công khai qua `.gitignore` và `#if __has_include` để mã nguồn public vẫn build sạch).
   - Tạo `source/nx_clocks.{h,c}`: tự động áp dụng **CPU `1224 MHz` / Handheld GPU `460.8 MHz` / RAM giữ nguyên mặc định (`EMC` không đụng tới)** ngay sau `FastLoad` boot, áp dụng lại khi focus và trả xung gốc khi thoát.
   - Tạo `source/nx_smaa.{h,c}`: dùng IL2CPP reflection tìm `PostProcessLayer`, kiểm tra `m_Resources != NULL` rồi bật **`SMAA` (`Low`)** theo từng scene.
   - Giữ `CP_FORCE_SCREEN_W/H` (`source/config.h`) ở **`960×540`** (`1280×720` Docked) cho kịch bản GPU-bound và build thành công `miside_nx\miside_nx.nro` (`NRO0/ASET/JPEG/MiSide/Bánh Mì/1.0`, `.init_array` hợp lệ).
   - Tạo `.gitignore` (loại trừ hoàn toàn APK/`.so`/`.nro`/`assets/` bản quyền) và `README.md` (hướng dẫn `MiSide 1.3 arm64-v8a`, các file giải nén, cấu trúc `sdmc:/switch/miside_nx/`, điều khiển Joy-Con/Pro Controller & cảm ứng).

22. **Bản vá lỗi từ báo cáo người dùng `v1.0` → `v1.0.1` (Test #18)**:
   - Sửa lỗi **đen màn hình ngẫu nhiên khi khởi động** (`stall.log` Phiên 4 treo ở `PlatformThread::Create`): nâng `stack_headroom` `64→128 MB` (`source/main.c`), hạ floor worker stack `2 MB→512 KB` và thêm retry `256 KB` (`source/imports.c`).
   - Sửa lỗi **crash thường xuyên (OOM)** (`miside_crash.log` 4/4 dump, `game.log` / `game-prev.log` OOM, `miside_nx.log` `OC window alloc FAILED for 127 MB`): nâng cấp `oc_alloc_locked()` pass 2 + `oc_trim_consume_locked()` (`source/libc_shim.c`), bỏ trừ trùng `GFX_RESERVE_MB` (`source/main.c`), chỉnh `MMAP_ARENA_RESERVE` `192→64 MB` & `OC_POOL_BYTES` `896→960 MB` (`source/config.h`), và tăng `GPUA_BYTES` `640→832 MB` (`source/sd2_gpuarena.c`).
   - Sửa thứ tự gọi `nx_clocks_init()` trước `cpu_boost(1)` (`source/main.c`) để chụp đúng xung gốc thật của máy trước FastLoad.
   - Siết chuẩn `KeyEvent` (`key_down_ms[]`, `getRepeatCount/Flags/ScanCode/isCanceled`) và reset phím/stick khi mất focus (`source/sd2_input.c`, `source/jni_fake.c`), build lại [miside_nx.nro](file:///g:/!Project/!port/misede/miside_nx/miside_nx.nro) (`23.87 MB`, NRO0/ASET/`MiSide`/`Bánh Mì`/`1.0`).

---

## Rủi ro & Câu hỏi mở cần lưu ý cho bước tiếp theo
- **Rủi ro #1 (Cao nhất)**: Tính tương thích của `Mesa NVK (GM20B Maxwell)` trong `mesa-switch-sdk` với các tính năng Vulkan mà Unity `6000.6.4f1` yêu cầu (extensions, descriptor indexing, dynamic rendering, format textures ASTC/ETC2/BCn, shader compiler NAK). Cần kiểm chứng ngay ở Phase 3 — nếu NVK thiếu tính năng không vá được, kích hoạt Phương án B (convert SMOL-V → SPIR-V → GLSL ES 3.20 offline để chạy trên Mesa GLES 3.2).
- **Rủi ro #2 (Cao)**: Giới hạn RAM thực dụng ~3.2 GB trên Switch (Title Override) so với MiSide PC/Android (97 MB `libil2cpp.so` + 28 MB `libunity.so` + ~1.4 GB assets + VRAM texture + NVK shader cache). Cần kiểm soát chặt chẽ texture quality / `QualitySettings` mặc định (`Very Low` / `Medium`) và GPU memory arena.
- **Rủi ro #3 (Trung bình)**: Unity `6000.6.4f1` mới hơn `sd2-nx` (`6000.0.73f1`) và `cloverpit_nx` (`6000.2.6f2`), nên toàn bộ RVA engine patch & GC bridge phải tự reverse lại chính xác từ `libunity.so` và `libil2cpp.so` của MiSide.
- **Rủi ro #4 (Trung bình)**: `switch-ffmpeg` chưa có sẵn trong `C:\devkitPro\portlibs\switch\lib` — khi đến Phase 5 (phát 38 video `.mp4` trong `assets/SoSide/`), sẽ cần cài `switch-ffmpeg` qua devkitPro pacman (hoặc giữ stub skip video ở Phase 3–4 trước).

---

## Bước tiếp theo (Next Step — Test #18 / `v1.0.1` trên Switch thật)
1. Copy đè [miside_nx.nro](file:///g:/!Project/!port/misede/miside_nx/miside_nx.nro) mới vào `sdmc:/switch/miside_nx/miside_nx.nro`.
2. Kiểm tra lại cả 3 lỗi người dùng báo cáo:
   - Mở/tắt game liên tiếp nhiều lần để xác nhận hết kẹt màn hình đen khi khởi động.
   - Chơi qua `Scene 4 - StartSecret` → `Scene 5 - StartHorror` → `Scene 6 - BasementFirst` và các cảnh sau để kiểm tra độ ổn định OOM / GPU arena.
   - Nếu vẫn gặp lỗi tương tác 2 lần bị đơ ở đồ vật cụ thể, ghi lại tên cảnh + vật thể + cách thao tác (nhấn `A` hay chạm màn hình) kèm `miside_nx\logs\` để tìm & vá thẳng script IL2CPP tương ứng.

---

## Tư liệu phát hành GitHub đã chuẩn bị xong
- [`.gitignore`](.gitignore) — chặn toàn bộ file bản quyền (`*.apk`, `*.so`, `*.nro`, `assets/`, `miside_nx/`, `temp/`, `backup/`, `logs/`).
- [`README.md`](README.md) — hướng dẫn đầy đủ cho người dùng cuối & developer (`MiSide 1.3 arm64-v8a`, file cần giải nén, cây thư mục SD, bảng nút Joy-Con/cảm ứng, cách build).
