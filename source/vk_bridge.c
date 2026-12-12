/* vk_bridge.c -- Vulkan-to-Switch-NVK bridge for MiSide (libvulkan.so shim).
 *
 * Bridges Android Vulkan calls from Unity 6000.6.4f1 (libunity.so) onto
 * Horizon OS using Mesa 26.2.4 NVK (libvulkan.a + vkCreateViSurfaceNN).
 *
 * Key responsibilities:
 *   1. vkEnumerateInstanceExtensionProperties: advertise VK_KHR_android_surface
 *      whenever VK_NN_vi_surface is available.
 *   2. vkCreateInstance: rewrite "VK_KHR_android_surface" -> "VK_NN_vi_surface",
 *      strip unsupported Android/validation layers, log enabled extensions.
 *   3. vkCreateAndroidSurfaceKHR: translate to vkCreateViSurfaceNN using
 *      libnx's NWindow* (configured with screen_width x screen_height).
 *   4. vkCreateDevice: filter requested device extensions against what NVK
 *      actually supports (e.g. strip Android-only AHardwareBuffer / Google
 *      display timing extensions), logging any stripped extensions.
 *   5. vkCreateSwapchainKHR / vkQueuePresentKHR: clamp minImageCount / extent /
 *      presentMode cleanly and log first frames & errors.
 *
 * MIT.
 */
#define VK_USE_PLATFORM_VI_NN 1
#define VK_USE_PLATFORM_ANDROID_KHR 1
#define VK_NO_PROTOTYPES 1

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <stdio.h>
#include <pthread.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_vi.h>
#include <vulkan/vulkan_android.h>

#include "vk_bridge.h"
#include "config.h"
#include "util.h"
#include "android_native_unity.h"

/* Real Mesa NVK loaderless/exported functions inside libvulkan.a */
extern VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(
    VkInstance instance, const char *pName);
extern VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL vkGetDeviceProcAddr(
    VkDevice device, const char *pName);

static PFN_vkEnumerateInstanceExtensionProperties pfn_real_EnumInstExt = NULL;
static PFN_vkEnumerateInstanceLayerProperties     pfn_real_EnumInstLay = NULL;
static PFN_vkEnumerateInstanceVersion             pfn_real_EnumInstVer = NULL;
static PFN_vkCreateInstance                       pfn_real_CreateInst  = NULL;
static PFN_vkDestroyInstance                      pfn_real_DestroyInst = NULL;
static PFN_vkCreateViSurfaceNN                    pfn_real_CreateViSfc = NULL;
static PFN_vkEnumeratePhysicalDevices             pfn_real_EnumPhys    = NULL;
static PFN_vkGetPhysicalDeviceProperties          pfn_real_GetPhysProps= NULL;
static PFN_vkEnumerateDeviceExtensionProperties   pfn_real_EnumDevExt  = NULL;
static PFN_vkCreateDevice                         pfn_real_CreateDev   = NULL;
static PFN_vkCreateSwapchainKHR                   pfn_real_CreateSwap  = NULL;
static PFN_vkDestroySwapchainKHR                  pfn_real_DestroySwap = NULL;
static PFN_vkDestroySurfaceKHR                    pfn_real_DestroySfc  = NULL;
static PFN_vkQueuePresentKHR                      pfn_real_QueuePres   = NULL;
static PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR pfn_real_GetSfcCaps = NULL;
static PFN_vkGetPhysicalDeviceSurfaceFormatsKHR   pfn_real_GetSfcFmts  = NULL;
static PFN_vkGetPhysicalDeviceSurfacePresentModesKHR pfn_real_GetSfcModes = NULL;
static int g_post_swap_log = 0;

extern void nx_window_report(const char *when);

static void ensure_global_pfns(void) {
  if (!pfn_real_EnumInstExt)
    pfn_real_EnumInstExt = (PFN_vkEnumerateInstanceExtensionProperties)
        vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties");
  if (!pfn_real_EnumInstLay)
    pfn_real_EnumInstLay = (PFN_vkEnumerateInstanceLayerProperties)
        vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceLayerProperties");
  if (!pfn_real_EnumInstVer)
    pfn_real_EnumInstVer = (PFN_vkEnumerateInstanceVersion)
        vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkEnumerateInstanceVersion");
  if (!pfn_real_CreateInst)
    pfn_real_CreateInst = (PFN_vkCreateInstance)
        vkGetInstanceProcAddr(VK_NULL_HANDLE, "vkCreateInstance");
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_EnumerateInstanceVersion(uint32_t *pApiVersion) {
  ensure_global_pfns();
  if (pfn_real_EnumInstVer) {
    VkResult r = pfn_real_EnumInstVer(pApiVersion);
    debugPrintf("[vk] EnumerateInstanceVersion -> r=%d ver=%u.%u.%u\n",
                (int)r,
                pApiVersion ? VK_VERSION_MAJOR(*pApiVersion) : 0,
                pApiVersion ? VK_VERSION_MINOR(*pApiVersion) : 0,
                pApiVersion ? VK_VERSION_PATCH(*pApiVersion) : 0);
    return r;
  }
  if (pApiVersion) *pApiVersion = VK_API_VERSION_1_0;
  return VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_EnumerateInstanceLayerProperties(
    uint32_t *pPropertyCount, VkLayerProperties *pProperties) {
  ensure_global_pfns();
  if (pfn_real_EnumInstLay)
    return pfn_real_EnumInstLay(pPropertyCount, pProperties);
  if (pPropertyCount) *pPropertyCount = 0;
  return VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_EnumerateInstanceExtensionProperties(
    const char *pLayerName, uint32_t *pPropertyCount, VkExtensionProperties *pProperties) {
  ensure_global_pfns();
  if (!pfn_real_EnumInstExt) {
    if (pPropertyCount) *pPropertyCount = 0;
    return VK_ERROR_INITIALIZATION_FAILED;
  }

  uint32_t real_cnt = 0;
  VkResult rc = pfn_real_EnumInstExt(pLayerName, &real_cnt, NULL);
  if (rc != VK_SUCCESS) return rc;

  VkExtensionProperties *tmp = NULL;
  if (real_cnt > 0) {
    tmp = (VkExtensionProperties *)calloc(real_cnt, sizeof(VkExtensionProperties));
    if (!tmp) return VK_ERROR_OUT_OF_HOST_MEMORY;
    rc = pfn_real_EnumInstExt(pLayerName, &real_cnt, tmp);
    if (rc != VK_SUCCESS && rc != VK_INCOMPLETE) { free(tmp); return rc; }
  }

  int has_vi = 0, has_android = 0;
  for (uint32_t i = 0; i < real_cnt; i++) {
    if (strcmp(tmp[i].extensionName, VK_NN_VI_SURFACE_EXTENSION_NAME) == 0) has_vi = 1;
    if (strcmp(tmp[i].extensionName, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME) == 0) has_android = 1;
  }

  uint32_t total = real_cnt + ((has_vi && !has_android) ? 1u : 0u);
  if (!pProperties) {
    *pPropertyCount = total;
    free(tmp);
    return VK_SUCCESS;
  }

  static int logged_ext = 0;
  if (!logged_ext && !pLayerName) {
    logged_ext = 1;
    debugPrintf("[vk] Instance extensions (%u real, synth_android=%d):\n", real_cnt, (has_vi && !has_android));
    for (uint32_t i = 0; i < real_cnt; i++)
      debugPrintf("[vk]   inst_ext: %s (v%u)\n", tmp[i].extensionName, tmp[i].specVersion);
  }

  uint32_t cap = *pPropertyCount;
  uint32_t out_n = (cap < total) ? cap : total;
  for (uint32_t i = 0; i < out_n; i++) {
    if (i < real_cnt) {
      pProperties[i] = tmp[i];
    } else {
      memset(&pProperties[i], 0, sizeof(VkExtensionProperties));
      strncpy(pProperties[i].extensionName, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME,
              VK_MAX_EXTENSION_NAME_SIZE - 1);
      pProperties[i].specVersion = VK_KHR_ANDROID_SURFACE_SPEC_VERSION;
    }
  }
  *pPropertyCount = out_n;
  free(tmp);
  return (out_n < total) ? VK_INCOMPLETE : VK_SUCCESS;
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_CreateInstance(
    const VkInstanceCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator,
    VkInstance *pInstance) {
  ensure_global_pfns();
  if (!pfn_real_CreateInst) return VK_ERROR_INITIALIZATION_FAILED;

  /* Query real instance extensions to filter unsupported ones cleanly. */
  uint32_t real_cnt = 0;
  VkExtensionProperties *real_exts = NULL;
  if (pfn_real_EnumInstExt && pfn_real_EnumInstExt(NULL, &real_cnt, NULL) == VK_SUCCESS && real_cnt > 0) {
    real_exts = (VkExtensionProperties *)calloc(real_cnt, sizeof(VkExtensionProperties));
    if (real_exts) pfn_real_EnumInstExt(NULL, &real_cnt, real_exts);
  }

  VkInstanceCreateInfo ci = *pCreateInfo;
  const char **new_exts = NULL;
  if (pCreateInfo->enabledExtensionCount > 0 && pCreateInfo->ppEnabledExtensionNames) {
    new_exts = (const char **)calloc(pCreateInfo->enabledExtensionCount + 1, sizeof(const char *));
    uint32_t n_out = 0;
    for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; i++) {
      const char *req = pCreateInfo->ppEnabledExtensionNames[i];
      const char *mapped = req;
      if (strcmp(req, VK_KHR_ANDROID_SURFACE_EXTENSION_NAME) == 0)
        mapped = VK_NN_VI_SURFACE_EXTENSION_NAME;

      int supported = (real_exts == NULL);
      for (uint32_t j = 0; j < real_cnt; j++) {
        if (strcmp(real_exts[j].extensionName, mapped) == 0) { supported = 1; break; }
      }
      if (supported) {
        int dup = 0;
        for (uint32_t k = 0; k < n_out; k++) {
          if (strcmp(new_exts[k], mapped) == 0) { dup = 1; break; }
        }
        if (!dup) {
          new_exts[n_out++] = mapped;
          debugPrintf("[vk] CreateInstance ext[%u]: %s%s\n", i, mapped,
                      (mapped != req) ? " (mapped from VK_KHR_android_surface)" : "");
        }
      } else {
        debugPrintf("[vk] CreateInstance STRIP unsupported ext: %s\n", req);
      }
    }
    ci.enabledExtensionCount = n_out;
    ci.ppEnabledExtensionNames = new_exts;
  }

  /* Strip validation layers on Switch if Unity requested any */
  if (ci.enabledLayerCount > 0) {
    debugPrintf("[vk] CreateInstance stripping %u requested layer(s)\n", ci.enabledLayerCount);
    ci.enabledLayerCount = 0;
    ci.ppEnabledLayerNames = NULL;
  }

  uint32_t api = ci.pApplicationInfo ? ci.pApplicationInfo->apiVersion : 0;
  debugPrintf("[vk] vkCreateInstance(app=%s, api=%u.%u.%u, exts=%u)...\n",
              (ci.pApplicationInfo && ci.pApplicationInfo->pApplicationName)
                  ? ci.pApplicationInfo->pApplicationName : "(null)",
              VK_VERSION_MAJOR(api), VK_VERSION_MINOR(api), VK_VERSION_PATCH(api),
              ci.enabledExtensionCount);

  VkResult res = pfn_real_CreateInst(&ci, pAllocator, pInstance);
  debugPrintf("[vk] vkCreateInstance -> %d (inst=%p)\n",
              (int)res, pInstance ? (void *)*pInstance : NULL);

  free(new_exts);
  free(real_exts);

  if (res == VK_SUCCESS && pInstance && *pInstance) {
    pfn_real_CreateViSfc = (PFN_vkCreateViSurfaceNN)
        vkGetInstanceProcAddr(*pInstance, "vkCreateViSurfaceNN");
    pfn_real_DestroyInst = (PFN_vkDestroyInstance)
        vkGetInstanceProcAddr(*pInstance, "vkDestroyInstance");
    pfn_real_EnumPhys = (PFN_vkEnumeratePhysicalDevices)
        vkGetInstanceProcAddr(*pInstance, "vkEnumeratePhysicalDevices");
    pfn_real_GetPhysProps = (PFN_vkGetPhysicalDeviceProperties)
        vkGetInstanceProcAddr(*pInstance, "vkGetPhysicalDeviceProperties");
    pfn_real_EnumDevExt = (PFN_vkEnumerateDeviceExtensionProperties)
        vkGetInstanceProcAddr(*pInstance, "vkEnumerateDeviceExtensionProperties");
    pfn_real_CreateDev = (PFN_vkCreateDevice)
        vkGetInstanceProcAddr(*pInstance, "vkCreateDevice");
    pfn_real_GetSfcCaps = (PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)
        vkGetInstanceProcAddr(*pInstance, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    pfn_real_GetSfcFmts = (PFN_vkGetPhysicalDeviceSurfaceFormatsKHR)
        vkGetInstanceProcAddr(*pInstance, "vkGetPhysicalDeviceSurfaceFormatsKHR");
    pfn_real_GetSfcModes = (PFN_vkGetPhysicalDeviceSurfacePresentModesKHR)
        vkGetInstanceProcAddr(*pInstance, "vkGetPhysicalDeviceSurfacePresentModesKHR");
    pfn_real_DestroySfc = (PFN_vkDestroySurfaceKHR)
        vkGetInstanceProcAddr(*pInstance, "vkDestroySurfaceKHR");
    debugPrintf("[vk] instance PFNs: CreateViSfc=%p EnumPhys=%p CreateDev=%p\n",
                (void *)pfn_real_CreateViSfc, (void *)pfn_real_EnumPhys, (void *)pfn_real_CreateDev);
  }
  return res;
}

static VKAPI_ATTR void VKAPI_CALL shim_DestroyInstance(
    VkInstance instance, const VkAllocationCallbacks *pAllocator) {
  debugPrintf("[vk] vkDestroyInstance(inst=%p)\n", (void *)instance);
  if (pfn_real_DestroyInst) pfn_real_DestroyInst(instance, pAllocator);
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_CreateAndroidSurfaceKHR(
    VkInstance instance,
    const VkAndroidSurfaceCreateInfoKHR *pCreateInfo,
    const VkAllocationCallbacks *pAllocator,
    VkSurfaceKHR *pSurface) {
  (void)pCreateInfo;
  debugPrintf("[vk] vkCreateAndroidSurfaceKHR ENTER\n");
  if (!pfn_real_CreateViSfc)
    pfn_real_CreateViSfc = (PFN_vkCreateViSurfaceNN)
        vkGetInstanceProcAddr(instance, "vkCreateViSurfaceNN");
  if (!pfn_real_CreateViSfc) {
    debugPrintf("[vk] FATAL: vkCreateViSurfaceNN unavailable!\n");
    return VK_ERROR_EXTENSION_NOT_PRESENT;
  }

  /* Obtain libnx NWindow and configure its dimensions for Switch display. */
  NWindow *win = (NWindow *)android_native_window();
  VkViSurfaceCreateInfoNN vi;
  memset(&vi, 0, sizeof vi);
  vi.sType  = VK_STRUCTURE_TYPE_VI_SURFACE_CREATE_INFO_NN;
  vi.pNext  = NULL;
  vi.flags  = 0;
  vi.window = (void *)win;

  VkResult res = pfn_real_CreateViSfc(instance, &vi, pAllocator, pSurface);
  debugPrintf("[vk] vkCreateAndroidSurfaceKHR -> vkCreateViSurfaceNN(win=%p %ux%u) = %d (sfc=%p)\n",
              (void *)win, android_native_width(), android_native_height(),
              (int)res, pSurface ? (void *)(uintptr_t)*pSurface : NULL);
  return res;
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_EnumeratePhysicalDevices(
    VkInstance instance, uint32_t *pPhysicalDeviceCount, VkPhysicalDevice *pPhysicalDevices) {
  if (!pfn_real_EnumPhys) return VK_ERROR_INITIALIZATION_FAILED;
  VkResult res = pfn_real_EnumPhys(instance, pPhysicalDeviceCount, pPhysicalDevices);
  static int logged = 0;
  if (!logged && pPhysicalDevices && pPhysicalDeviceCount && *pPhysicalDeviceCount > 0) {
    logged = 1;
    debugPrintf("[vk] EnumeratePhysicalDevices -> %u device(s)\n", *pPhysicalDeviceCount);
    if (pfn_real_GetPhysProps) {
      VkPhysicalDeviceProperties props;
      pfn_real_GetPhysProps(pPhysicalDevices[0], &props);
      debugPrintf("[vk] GPU: %s (vendor=0x%x dev=0x%x api=%u.%u.%u drv=0x%x)\n",
                  props.deviceName, props.vendorID, props.deviceID,
                  VK_VERSION_MAJOR(props.apiVersion),
                  VK_VERSION_MINOR(props.apiVersion),
                  VK_VERSION_PATCH(props.apiVersion),
                  props.driverVersion);
    }
  }
  return res;
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_CreateDevice(
    VkPhysicalDevice physicalDevice,
    const VkDeviceCreateInfo *pCreateInfo,
    const VkAllocationCallbacks *pAllocator,
    VkDevice *pDevice) {
  if (!pfn_real_CreateDev) return VK_ERROR_INITIALIZATION_FAILED;
  debugPrintf("[vk] vkCreateDevice ENTER (reqExts=%u)\n",
              pCreateInfo ? pCreateInfo->enabledExtensionCount : 0);

  uint32_t real_cnt = 0;
  VkExtensionProperties *real_exts = NULL;
  if (pfn_real_EnumDevExt &&
      pfn_real_EnumDevExt(physicalDevice, NULL, &real_cnt, NULL) == VK_SUCCESS && real_cnt > 0) {
    real_exts = (VkExtensionProperties *)calloc(real_cnt, sizeof(VkExtensionProperties));
    if (real_exts) pfn_real_EnumDevExt(physicalDevice, NULL, &real_cnt, real_exts);
  }

  VkDeviceCreateInfo ci = *pCreateInfo;
  const char **kept = NULL;
  if (pCreateInfo->enabledExtensionCount > 0 && pCreateInfo->ppEnabledExtensionNames) {
    kept = (const char **)calloc(pCreateInfo->enabledExtensionCount, sizeof(const char *));
    uint32_t n_kept = 0;
    for (uint32_t i = 0; i < pCreateInfo->enabledExtensionCount; i++) {
      const char *req = pCreateInfo->ppEnabledExtensionNames[i];
      int ok = (real_exts == NULL);
      for (uint32_t j = 0; j < real_cnt; j++) {
        if (strcmp(real_exts[j].extensionName, req) == 0) { ok = 1; break; }
      }
      if (ok) {
        kept[n_kept++] = req;
        debugPrintf("[vk] CreateDevice keep ext: %s\n", req);
      } else {
        debugPrintf("[vk] CreateDevice STRIP unsupported ext: %s\n", req);
      }
    }
    ci.enabledExtensionCount = n_kept;
    ci.ppEnabledExtensionNames = kept;
  }

  VkResult res = pfn_real_CreateDev(physicalDevice, &ci, pAllocator, pDevice);
  debugPrintf("[vk] vkCreateDevice(exts=%u) -> %d (dev=%p)\n",
              ci.enabledExtensionCount, (int)res, pDevice ? (void *)*pDevice : NULL);
  free(kept);
  free(real_exts);
  return res;
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_GetPhysicalDeviceSurfaceCapabilitiesKHR(
    VkPhysicalDevice physicalDevice, VkSurfaceKHR surface, VkSurfaceCapabilitiesKHR *pCaps) {
  VkResult res = pfn_real_GetSfcCaps(physicalDevice, surface, pCaps);
  if (res == VK_SUCCESS && pCaps) {
    /* Ensure extent is valid for Switch NWindow if driver reports 0xFFFFFFFF */
    if (pCaps->currentExtent.width == 0xFFFFFFFFu || pCaps->currentExtent.width == 0) {
      pCaps->currentExtent.width  = android_native_width();
      pCaps->currentExtent.height = android_native_height();
    }
    static int logged = 0;
    if (!logged) {
      logged = 1;
      debugPrintf("[vk] SurfaceCaps: minImg=%u maxImg=%u cur=%ux%u min=%ux%u max=%ux%u\n",
                  pCaps->minImageCount, pCaps->maxImageCount,
                  pCaps->currentExtent.width, pCaps->currentExtent.height,
                  pCaps->minImageExtent.width, pCaps->minImageExtent.height,
                  pCaps->maxImageExtent.width, pCaps->maxImageExtent.height);
    }
  }
  return res;
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_GetPhysicalDeviceSurfacePresentModesKHR(
    VkPhysicalDevice physicalDevice, VkSurfaceKHR surface,
    uint32_t *pPresentModeCount, VkPresentModeKHR *pPresentModes) {
  (void)physicalDevice; (void)surface;
  if (!pPresentModeCount) return VK_ERROR_INITIALIZATION_FAILED;
  if (!pPresentModes) {
    *pPresentModeCount = 1;
    return VK_SUCCESS;
  }
  uint32_t cap = *pPresentModeCount;
  if (cap >= 1) {
    pPresentModes[0] = VK_PRESENT_MODE_FIFO_KHR;
    *pPresentModeCount = 1;
    return VK_SUCCESS;
  }
  *pPresentModeCount = 0;
  return VK_INCOMPLETE;
}

static VKAPI_ATTR void VKAPI_CALL shim_DestroySurfaceKHR(
    VkInstance instance, VkSurfaceKHR surface, const VkAllocationCallbacks *pAllocator) {
  debugPrintf("[vk] DestroySurfaceKHR(sfc=%p)\n", (void *)(uintptr_t)surface);
  if (!pfn_real_DestroySfc)
    pfn_real_DestroySfc = (PFN_vkDestroySurfaceKHR)
        vkGetInstanceProcAddr(instance, "vkDestroySurfaceKHR");
  if (pfn_real_DestroySfc)
    pfn_real_DestroySfc(instance, surface, pAllocator);
}

static VKAPI_ATTR void VKAPI_CALL shim_DestroySwapchainKHR(
    VkDevice device, VkSwapchainKHR swapchain, const VkAllocationCallbacks *pAllocator) {
  debugPrintf("[vk] DestroySwapchainKHR(swap=%p)\n", (void *)(uintptr_t)swapchain);
  if (!pfn_real_DestroySwap)
    pfn_real_DestroySwap = (PFN_vkDestroySwapchainKHR)
        vkGetDeviceProcAddr(device, "vkDestroySwapchainKHR");
  if (pfn_real_DestroySwap)
    pfn_real_DestroySwap(device, swapchain, pAllocator);
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_CreateSwapchainKHR(
    VkDevice device, const VkSwapchainCreateInfoKHR *pCreateInfo,
    const VkAllocationCallbacks *pAllocator, VkSwapchainKHR *pSwapchain) {
  if (!pfn_real_CreateSwap)
    pfn_real_CreateSwap = (PFN_vkCreateSwapchainKHR)
        vkGetDeviceProcAddr(device, "vkCreateSwapchainKHR");
  if (!pfn_real_CreateSwap) return VK_ERROR_EXTENSION_NOT_PRESENT;

  VkSwapchainCreateInfoKHR ci = *pCreateInfo;
  if (ci.presentMode != VK_PRESENT_MODE_FIFO_KHR) {
    debugPrintf("[vk] CreateSwapchainKHR clamping presentMode %d -> %d (FIFO)\n",
                (int)ci.presentMode, (int)VK_PRESENT_MODE_FIFO_KHR);
    ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
  }

  debugPrintf("[vk] CreateSwapchainKHR: %ux%u minImgs=%u fmt=%d colorSpace=%d presentMode=%d oldSwap=%p\n",
              ci.imageExtent.width, ci.imageExtent.height,
              ci.minImageCount, (int)ci.imageFormat,
              (int)ci.imageColorSpace, (int)ci.presentMode,
              (void *)(uintptr_t)ci.oldSwapchain);

  VkResult res = pfn_real_CreateSwap(device, &ci, pAllocator, pSwapchain);
  debugPrintf("[vk] CreateSwapchainKHR -> %d (swap=%p)\n",
              (int)res, pSwapchain ? (void *)(uintptr_t)*pSwapchain : NULL);
  nx_window_reassert();
  nx_window_report("post-swap");
  g_post_swap_log = 3;
  return res;
}

static VKAPI_ATTR VkResult VKAPI_CALL shim_QueuePresentKHR(
    VkQueue queue, const VkPresentInfoKHR *pPresentInfo) {
  if (!pfn_real_QueuePres)
    return VK_ERROR_EXTENSION_NOT_PRESENT;
  static uint64_t pres_n = 0;
  uint64_t n = ++pres_n;
  int post_report = (g_post_swap_log == 3);
  int verbose = (n <= 10) || (n % 300 == 0) || (g_post_swap_log > 0);
  if (g_post_swap_log > 0) g_post_swap_log--;
  if (verbose) debugPrintf("[vk] QueuePresentKHR #%llu enter\n", (unsigned long long)n);
  VkResult res = pfn_real_QueuePres(queue, pPresentInfo);
  if (verbose || res != VK_SUCCESS)
    debugPrintf("[vk] QueuePresentKHR #%llu -> %d\n", (unsigned long long)n, (int)res);
  if (post_report)
    nx_window_report("post-present");
  return res;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL shim_GetDeviceProcAddr(
    VkDevice device, const char *pName) {
  if (!pName) return NULL;
  if (strcmp(pName, "vkCreateSwapchainKHR") == 0) {
    PFN_vkVoidFunction real = vkGetDeviceProcAddr(device, pName);
    if (real) pfn_real_CreateSwap = (PFN_vkCreateSwapchainKHR)real;
    return real ? (PFN_vkVoidFunction)shim_CreateSwapchainKHR : NULL;
  }
  if (strcmp(pName, "vkDestroySwapchainKHR") == 0) {
    PFN_vkVoidFunction real = vkGetDeviceProcAddr(device, pName);
    if (real) pfn_real_DestroySwap = (PFN_vkDestroySwapchainKHR)real;
    return real ? (PFN_vkVoidFunction)shim_DestroySwapchainKHR : NULL;
  }
  if (strcmp(pName, "vkQueuePresentKHR") == 0) {
    PFN_vkVoidFunction real = vkGetDeviceProcAddr(device, pName);
    if (real) pfn_real_QueuePres = (PFN_vkQueuePresentKHR)real;
    return real ? (PFN_vkVoidFunction)shim_QueuePresentKHR : NULL;
  }
  PFN_vkVoidFunction fn = vkGetDeviceProcAddr(device, pName);
  if (!fn) debugPrintf("[vk] GetDeviceProcAddr(%s) -> NULL\n", pName);
  return fn;
}

static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL shim_GetInstanceProcAddr(
    VkInstance instance, const char *pName) {
  if (!pName) return NULL;
  if (strcmp(pName, "vkGetInstanceProcAddr") == 0) return (PFN_vkVoidFunction)shim_GetInstanceProcAddr;
  if (strcmp(pName, "vkGetDeviceProcAddr") == 0)   return (PFN_vkVoidFunction)shim_GetDeviceProcAddr;
  if (strcmp(pName, "vkEnumerateInstanceVersion") == 0) return (PFN_vkVoidFunction)shim_EnumerateInstanceVersion;
  if (strcmp(pName, "vkEnumerateInstanceLayerProperties") == 0) return (PFN_vkVoidFunction)shim_EnumerateInstanceLayerProperties;
  if (strcmp(pName, "vkEnumerateInstanceExtensionProperties") == 0) return (PFN_vkVoidFunction)shim_EnumerateInstanceExtensionProperties;
  if (strcmp(pName, "vkCreateInstance") == 0) return (PFN_vkVoidFunction)shim_CreateInstance;
  if (strcmp(pName, "vkDestroyInstance") == 0) return (PFN_vkVoidFunction)shim_DestroyInstance;
  if (strcmp(pName, "vkCreateAndroidSurfaceKHR") == 0) return (PFN_vkVoidFunction)shim_CreateAndroidSurfaceKHR;
  if (strcmp(pName, "vkDestroySurfaceKHR") == 0 && instance)
    return (PFN_vkVoidFunction)shim_DestroySurfaceKHR;
  if (strcmp(pName, "vkEnumeratePhysicalDevices") == 0) return (PFN_vkVoidFunction)shim_EnumeratePhysicalDevices;
  if (strcmp(pName, "vkCreateDevice") == 0) return (PFN_vkVoidFunction)shim_CreateDevice;
  if (strcmp(pName, "vkGetPhysicalDeviceSurfaceCapabilitiesKHR") == 0 && instance)
    return (PFN_vkVoidFunction)shim_GetPhysicalDeviceSurfaceCapabilitiesKHR;
  if (strcmp(pName, "vkGetPhysicalDeviceSurfacePresentModesKHR") == 0 && instance)
    return (PFN_vkVoidFunction)shim_GetPhysicalDeviceSurfacePresentModesKHR;
  if (strcmp(pName, "vkCreateSwapchainKHR") == 0 && instance) {
    PFN_vkVoidFunction real = vkGetInstanceProcAddr(instance, pName);
    if (real) pfn_real_CreateSwap = (PFN_vkCreateSwapchainKHR)real;
    return real ? (PFN_vkVoidFunction)shim_CreateSwapchainKHR : NULL;
  }
  if (strcmp(pName, "vkDestroySwapchainKHR") == 0 && instance) {
    PFN_vkVoidFunction real = vkGetInstanceProcAddr(instance, pName);
    if (real) pfn_real_DestroySwap = (PFN_vkDestroySwapchainKHR)real;
    return real ? (PFN_vkVoidFunction)shim_DestroySwapchainKHR : NULL;
  }
  if (strcmp(pName, "vkQueuePresentKHR") == 0 && instance) {
    PFN_vkVoidFunction real = vkGetInstanceProcAddr(instance, pName);
    if (real) pfn_real_QueuePres = (PFN_vkQueuePresentKHR)real;
    return real ? (PFN_vkVoidFunction)shim_QueuePresentKHR : NULL;
  }

  PFN_vkVoidFunction fn = vkGetInstanceProcAddr(instance, pName);
  if (!fn)
    debugPrintf("[vk] GetInstanceProcAddr(%p, %s) -> NULL\n", (void *)instance, pName);
  return fn;
}

void *vk_bridge_dlsym(const char *symbol) {
  if (!symbol) return NULL;
  void *p = (void *)shim_GetInstanceProcAddr(VK_NULL_HANDLE, symbol);
  if (p) debugPrintf("[vk] dlsym(%s) -> %p [vk_bridge]\n", symbol, p);
  else   debugPrintf("[vk] dlsym(%s) -> NULL\n", symbol);
  return p;
}

/* Mesa fossilize_db.c calls POSIX flockfile/funlockfile which newlib omits
 * unless _POSIX_THREADS stdio locking is built in. Provide a clean recursive
 * mutex lock for Mesa's shader-cache DB file operations. */
static pthread_mutex_t g_stdio_flock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;

void flockfile(FILE *f) {
  (void)f;
  pthread_mutex_lock(&g_stdio_flock);
}

void funlockfile(FILE *f) {
  (void)f;
  pthread_mutex_unlock(&g_stdio_flock);
}

int ftrylockfile(FILE *f) {
  (void)f;
  return pthread_mutex_trylock(&g_stdio_flock);
}
