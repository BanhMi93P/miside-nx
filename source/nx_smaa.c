#include "nx_smaa.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "so_util.h"

extern so_module il2cpp_mod;
extern void debugPrintf(const char *fmt, ...);

/* UnityEngine.Rendering.PostProcessing.PostProcessLayer.Antialiasing */
#define PPL_AA_NONE 0
#define PPL_AA_FXAA 1
#define PPL_AA_SMAA 2

/* SubpixelMorphologicalAntialiasing.Quality */
#define SMAA_QUALITY_LOW 0

typedef void *(*fn_domain_get_t)(void);
typedef void **(*fn_domain_get_assemblies_t)(void *domain, size_t *size);
typedef void *(*fn_assembly_get_image_t)(void *assembly);
typedef void *(*fn_class_from_name_t)(void *image, const char *ns, const char *name);
typedef void *(*fn_class_get_type_t)(void *klass);
typedef void *(*fn_type_get_object_t)(void *type);
typedef void *(*fn_class_get_field_t)(void *klass, const char *name);
typedef size_t (*fn_field_get_offset_t)(void *field);
typedef void *(*fn_class_get_method_t)(void *klass, const char *name, int args);
typedef void *(*fn_runtime_invoke_t)(void *method, void *obj, void **params, void **exc);
typedef uint32_t (*fn_array_length_t)(void *array);
typedef void *(*fn_thread_current_t)(void);
typedef void *(*fn_thread_attach_t)(void *domain);

static int     g_smaa_init_state = 0; /* 0=pending, 1=ready, -1=unavailable */
static uint64_t g_last_check_frame = 0;

static fn_domain_get_t            fn_domain_get            = NULL;
static fn_domain_get_assemblies_t fn_domain_get_assemblies = NULL;
static fn_assembly_get_image_t    fn_assembly_get_image    = NULL;
static fn_class_from_name_t       fn_class_from_name       = NULL;
static fn_class_get_type_t        fn_class_get_type        = NULL;
static fn_type_get_object_t       fn_type_get_object       = NULL;
static fn_class_get_field_t       fn_class_get_field       = NULL;
static fn_field_get_offset_t      fn_field_get_offset      = NULL;
static fn_class_get_method_t      fn_class_get_method      = NULL;
static fn_runtime_invoke_t        fn_runtime_invoke        = NULL;
static fn_array_length_t          fn_array_length          = NULL;
static fn_thread_current_t        fn_thread_current        = NULL;
static fn_thread_attach_t         fn_thread_attach         = NULL;

static void  *g_ppl_type_obj  = NULL;
static void  *g_find_method   = NULL;
static size_t g_off_aa_mode   = (size_t)-1;
static size_t g_off_smaa_obj  = (size_t)-1;
static size_t g_off_resources = (size_t)-1;
static size_t g_off_quality   = (size_t)-1;

static int resolve_smaa_api(void) {
    if (g_smaa_init_state != 0)
        return g_smaa_init_state == 1;

    fn_domain_get            = (fn_domain_get_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_domain_get");
    fn_domain_get_assemblies = (fn_domain_get_assemblies_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_domain_get_assemblies");
    fn_assembly_get_image    = (fn_assembly_get_image_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_assembly_get_image");
    fn_class_from_name       = (fn_class_from_name_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_class_from_name");
    fn_class_get_type        = (fn_class_get_type_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_class_get_type");
    fn_type_get_object       = (fn_type_get_object_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_type_get_object");
    fn_class_get_field       = (fn_class_get_field_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_class_get_field_from_name");
    fn_field_get_offset      = (fn_field_get_offset_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_field_get_offset");
    fn_class_get_method      = (fn_class_get_method_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_class_get_method_from_name");
    fn_runtime_invoke        = (fn_runtime_invoke_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_runtime_invoke");
    fn_array_length          = (fn_array_length_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_array_length");
    fn_thread_current        = (fn_thread_current_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_thread_current");
    fn_thread_attach         = (fn_thread_attach_t)so_try_find_addr_rx(&il2cpp_mod, "il2cpp_thread_attach");

    if (!fn_domain_get || !fn_domain_get_assemblies || !fn_assembly_get_image ||
        !fn_class_from_name || !fn_class_get_type || !fn_type_get_object ||
        !fn_class_get_field || !fn_field_get_offset || !fn_class_get_method ||
        !fn_runtime_invoke || !fn_array_length || !fn_thread_current || !fn_thread_attach) {
        debugPrintf("[smaa] missing required il2cpp reflection symbols\n");
        g_smaa_init_state = -1;
        return 0;
    }

    void *domain = fn_domain_get();
    if (!domain)
        return 0; /* runtime not initialized yet */

    if (!fn_thread_current()) {
        if (!fn_thread_attach(domain))
            return 0;
    }

    size_t asm_count = 0;
    void **assemblies = fn_domain_get_assemblies(domain, &asm_count);
    if (!assemblies || asm_count == 0)
        return 0;

    void *k_obj  = NULL;
    void *k_ppl  = NULL;
    void *k_smaa = NULL;

    for (size_t i = 0; i < asm_count; i++) {
        void *img = fn_assembly_get_image(assemblies[i]);
        if (!img)
            continue;
        if (!k_obj)
            k_obj = fn_class_from_name(img, "UnityEngine", "Object");
        if (!k_ppl)
            k_ppl = fn_class_from_name(img, "UnityEngine.Rendering.PostProcessing", "PostProcessLayer");
        if (!k_smaa)
            k_smaa = fn_class_from_name(img, "UnityEngine.Rendering.PostProcessing", "SubpixelMorphologicalAntialiasing");
        if (k_obj && k_ppl && k_smaa)
            break;
    }

    if (!k_obj || !k_ppl) {
        debugPrintf("[smaa] PostProcessLayer/Object classes not found (obj=%p ppl=%p)\n", k_obj, k_ppl);
        g_smaa_init_state = -1;
        return 0;
    }

    g_find_method = fn_class_get_method(k_obj, "FindObjectsOfType", 1);
    void *ppl_type = fn_class_get_type(k_ppl);
    g_ppl_type_obj = ppl_type ? fn_type_get_object(ppl_type) : NULL;

    void *f_aa  = fn_class_get_field(k_ppl, "antialiasingMode");
    void *f_sm  = fn_class_get_field(k_ppl, "subpixelMorphologicalAntialiasing");
    void *f_res = fn_class_get_field(k_ppl, "m_Resources");

    if (!g_find_method || !g_ppl_type_obj || !f_aa || !f_res) {
        debugPrintf("[smaa] missing FindObjectsOfType or PostProcessLayer fields\n");
        g_smaa_init_state = -1;
        return 0;
    }

    g_off_aa_mode   = fn_field_get_offset(f_aa);
    g_off_resources = fn_field_get_offset(f_res);
    if (f_sm)
        g_off_smaa_obj = fn_field_get_offset(f_sm);

    if (k_smaa) {
        void *f_q = fn_class_get_field(k_smaa, "quality");
        if (f_q)
            g_off_quality = fn_field_get_offset(f_q);
    }

    if (g_off_aa_mode < 0x10 || g_off_aa_mode > 0x1000 ||
        g_off_resources < 0x10 || g_off_resources > 0x1000) {
        debugPrintf("[smaa] unexpected field offsets (aa=%zu res=%zu)\n",
                    g_off_aa_mode, g_off_resources);
        g_smaa_init_state = -1;
        return 0;
    }

    g_smaa_init_state = 1;
    debugPrintf("[smaa] initialized (aa=%zu smaa=%zu res=%zu q=%zu)\n",
                g_off_aa_mode, g_off_smaa_obj, g_off_resources, g_off_quality);
    return 1;
}

void nx_smaa_tick(uint64_t frame_no) {
    if (g_smaa_init_state < 0)
        return;

    /* Run shortly after managed init, then re-scan periodically for scene transitions. */
    if (frame_no < 20u)
        return;
    if (g_last_check_frame != 0u && (frame_no - g_last_check_frame) < 90u)
        return;
    g_last_check_frame = frame_no;

    if (!resolve_smaa_api())
        return;

    void *domain = fn_domain_get();
    if (!domain)
        return;
    if (!fn_thread_current() && !fn_thread_attach(domain))
        return;

    void *params[1] = { g_ppl_type_obj };
    void *exc = NULL;
    void *arr = fn_runtime_invoke(g_find_method, NULL, params, &exc);
    if (exc || !arr)
        return;

    uint32_t count = fn_array_length(arr);
    if (count == 0u || count > 128u)
        return;

    /* ARM64 Il2CppArray header is 0x20 bytes (klass, monitor, bounds, max_length). */
    void **items = (void **)((uint8_t *)arr + 0x20);
    for (uint32_t i = 0; i < count; i++) {
        void *layer = items[i];
        if (!layer)
            continue;

        void *resources = *(void **)((uint8_t *)layer + g_off_resources);
        if (!resources)
            continue;

        int32_t *aa_ptr = (int32_t *)((uint8_t *)layer + g_off_aa_mode);
        if (*aa_ptr == PPL_AA_SMAA)
            continue;

        if (g_off_smaa_obj != (size_t)-1 && g_off_quality != (size_t)-1) {
            void *smaa_obj = *(void **)((uint8_t *)layer + g_off_smaa_obj);
            if (smaa_obj) {
                int32_t *q_ptr = (int32_t *)((uint8_t *)smaa_obj + g_off_quality);
                *q_ptr = SMAA_QUALITY_LOW;
            }
        }

        *aa_ptr = PPL_AA_SMAA;
        debugPrintf("[smaa] enabled SMAA (Low) on PostProcessLayer %p (frame %llu)\n",
                    layer, (unsigned long long)frame_no);
    }
}
