/* sd2_entrypoints.h -- UnityPlayer native methods recovered from
 * libunity.so's RegisterNatives tables (Soda Dungeon 2, Unity 6000.0.73f1, arm64).
 *
 * Derived mechanically by tools/extract_entrypoints.py: every R_AARCH64_RELATIVE
 * relocation is walked in 24-byte strides looking for the JNINativeMethod shape
 * { const char *name; const char *sig; void *fn; }. No guessing, no hand-typed
 * offsets -- if the game updates, re-run the tool.
 *
 * libunity.so links at vaddr 0, so these ARE RVAs:
 *     runtime_addr = unity_mod.load_virtbase + OFF_xxx
 *
 * PREFER resolving by NAME from the RegisterNatives capture in jni_fake.c and
 * using these only as a cross-check -- that is what the reference ports do and
 * it survives a game update. */
#ifndef CLOVERPIT_ENTRYPOINTS_H
#define CLOVERPIT_ENTRYPOINTS_H

#include <stdint.h>
#include "so_util.h"

#define OFF_JNI_OnLoad                        0x16a40b8 /* exported; resolve by name */


/* ---- drive-critical lifecycle ---------------------------------- */
#define OFF_initJni                           0x016a3750 /* (Landroid/content/Context;ILjava/lang/String;)V */
#define OFF_nativeRecreateGfxState            0x016a3874 /* (ILandroid/view/Surface;)V */
#define OFF_nativeSendSurfaceChangedEvent     0x016a3888 /* ()V */
#define OFF_nativeUnityPlayerSetRunning       0x016a4078 /* (Z)V */
#define OFF_nativeRender                      0x016a397c /* ()Z */
#define OFF_nativeResume                      0x016a3828 /* ()V */
#define OFF_nativePause                       0x016a3820 /* ()Z */
#define OFF_nativeFocusChanged                0x016a386c /* (Z)V */
#define OFF_nativeInjectEvent                 0x016a3980 /* (Landroid/view/InputEvent;I)Z */
#define OFF_nativeDone                        0x016a37d4 /* ()Z */
#define OFF_nativeApplicationUnload           0x016a3854 /* ()V */
/* MISSING FROM THIS BUILD: nativeLowMemory */
#define OFF_nativeOrientationChanged          0x016a406c /* (II)V */
#define OFF_nativeConfigurationChanged        0x016a38fc /* (Landroid/content/res/Configuration;)V */
#define OFF_nativeOnApplyWindowInsets         0x016a38a0 /* (Landroid/view/WindowInsets;)V */
#define OFF_nativeViewPaddingChanged          0x016a405c /* (IIIII)V */
#define OFF_nativeMemoryUsageChanged          0x016a3814 /* (I)V */

/* ---- native audio pump (FMOD output -> you supply the ByteBuffer)  */
#define OFF_fmodGetInfo                       0x00e58988 /* (I)I */
#define OFF_fmodProcess                       0x00e58a50 /* (Ljava/nio/ByteBuffer;)I */
#define OFF_fmodProcessMicData                0x00e58adc /* (Ljava/nio/ByteBuffer;I)I */

/* ---- secondary ------------------------------------------------- */
#define OFF_nativeUnitySendMessage            0x016a3d1c /* (Ljava/lang/String;Ljava/lang/String;[B)V */
#define OFF_nativeMuteMasterAudio             0x016a3eb8 /* (Z)V */
#define OFF_nativeGetNoWindowMode             0x016a4088 /* ()Z */
#define OFF_nativeIsAutorotationOn            0x016a3e9c /* ()Z */
#define OFF_nativeSetLaunchURL                0x016a3ed4 /* (Ljava/lang/String;)V */
#define OFF_nativeHidePreservedContent        0x016a404c /* ()V */
#define OFF_permissionResponseToNative        0x016a3fc4 /* (JZ)V */
#define OFF_onAudioVolumeChanged              0x016a05c4 /* (I)V */

/* ---- soft keyboard / IME --------------------------------------- */
#define OFF_nativeGetSoftInputType            0x016af934 /* ()I */
#define OFF_nativeReportKeyboardConfigChanged 0x016a3d00 /* ()V */
#define OFF_nativeSetInputFieldHeight         0x016a3bd8 /* (I)V */
#define OFF_nativeSetInputSelection           0x016a3cb0 /* (II)V */
#define OFF_nativeSetInputString              0x016a3c48 /* (Ljava/lang/String;)V */
#define OFF_nativeSetKeyboardIsVisible        0x016a3c2c /* (Z)V */
#define OFF_nativeSoftInputCanceled           0x016a3cd0 /* ()V */
#define OFF_nativeSoftInputClosed             0x016a3d04 /* ()V */
#define OFF_nativeSoftInputLostFocus          0x016a3ce8 /* ()V */

/* ---- signatures: ret (*)(JNIEnv*, jobject thiz, args...) ---------------- */
typedef void     (*fn_initJni_u6)(void*, void*, void*, int32_t, void*); /* 5-ARG in Unity 6.6 */
typedef void     (*fn_gfxstate)(void*, void*, int32_t, void*);
typedef void     (*fn_v)(void*, void*);
typedef uint8_t  (*fn_z)(void*, void*);
typedef void     (*fn_vz)(void*, void*, int32_t);
typedef uint8_t  (*fn_inject)(void*, void*, void*, int32_t);
typedef void     (*fn_orient)(void*, void*, int32_t, int32_t);
typedef void     (*fn_vobj)(void*, void*, void*);
typedef void     (*fn_pad5)(void*, void*, int32_t, int32_t, int32_t, int32_t, int32_t);
typedef int32_t  (*fn_fmodGetInfo)(void*, void*, int32_t);
typedef int32_t  (*fn_fmodProcess)(void*, void*, void* /*java.nio.ByteBuffer*/);

#define UNITY_RESOLVE(mod, off) ((void *)((uintptr_t)(mod).load_virtbase + (off)))

/* ===========================================================================
 * UNITY 6 DRIVE SEQUENCE -- differs from the 2020.3/2022.3 reference ports:
 *
 *   initJni(env, thiz, ctx, 0);              // <-- 4 ARGS. 3-arg call = crash.
 *   nativeRecreateGfxState(env, thiz, 0, surface);
 *   nativeSendSurfaceChangedEvent(env, thiz);
 *   nativeUnityPlayerSetRunning(env, thiz, 1);   // <-- U6 ONLY, before render
 *   nativeResume(env, thiz);
 *   nativeFocusChanged(env, thiz, 1);
 *   for (;;) {
 *       pump_input();                         // -> nativeInjectEvent
 *       if (!nativeRender(env, thiz)) break;
 *   }
 *   nativeApplicationUnload(env, thiz);
 *   nativeDone(env, thiz);
 *
 * AUDIO: this build has NO AndroidAudio::GetAndroidAudioOutputType force-patch
 * target the way 2020.3 did. Unity 6 registers fmodGetInfo/fmodProcess as
 * RegisterNatives callbacks for the Java AudioTrack thread. The port drives
 * them DIRECTLY: run your own SDL2 audio thread, wrap your PCM staging buffer
 * in a fake java.nio.ByteBuffer (jni_fake.c NewDirectByteBuffer), and call
 * fmodProcess(env, thiz, buf) each callback to pull mixed PCM out of the
 * engine. fmodGetInfo(env, thiz, i) returns rate/channels/format -- query it
 * once at startup rather than hardcoding 24000/256.
 * =========================================================================== */

#endif /* CLOVERPIT_ENTRYPOINTS_H */
