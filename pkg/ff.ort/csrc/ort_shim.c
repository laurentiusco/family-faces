#include <dlfcn.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ORT_API_MANUAL_INIT
#include "onnxruntime_c_api.h"

typedef const OrtApiBase* (*OrtGetApiBaseFn)(void);
typedef OrtStatus* (*OrtAppendCoreMLFn)(OrtSessionOptions* options, uint32_t coreml_flags);

static pthread_mutex_t g_init_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_init_done = 0;
static void* g_dl_handle = NULL;
static const OrtApi* g_api = NULL;
static OrtEnv* g_env = NULL;
static OrtAppendCoreMLFn g_append_coreml = NULL;

static _Thread_local char g_last_err[512] = {0};

static void set_err(const char* msg) {
    if (!msg) {
        g_last_err[0] = '\0';
        return;
    }
    snprintf(g_last_err, sizeof(g_last_err), "%s", msg);
}

static void check_status(OrtStatus* st) {
    if (!st) return;
    if (g_api) {
        set_err(g_api->GetErrorMessage(st));
        g_api->ReleaseStatus(st);
    } else {
        set_err("ONNX Runtime error");
    }
}

static int ensure_ort_init(void) {
    pthread_mutex_lock(&g_init_mu);
    if (g_init_done) {
        int ok = (g_api != NULL && g_env != NULL);
        pthread_mutex_unlock(&g_init_mu);
        return ok;
    }
    g_init_done = 1;

    const char* env_lib = getenv("ONNXRUNTIME_LIB");
    const char* candidates[8];
    int ncand = 0;
    if (env_lib && env_lib[0] != '\0') candidates[ncand++] = env_lib;
#if defined(__APPLE__)
    candidates[ncand++] = "/opt/homebrew/lib/libonnxruntime.dylib";
    candidates[ncand++] = "/opt/homebrew/opt/onnxruntime/lib/libonnxruntime.dylib";
    candidates[ncand++] = "/usr/local/lib/libonnxruntime.dylib";
    candidates[ncand++] = "libonnxruntime.dylib";
#else
    candidates[ncand++] = "/usr/local/lib/libonnxruntime.so";
    candidates[ncand++] = "/usr/lib/libonnxruntime.so";
    candidates[ncand++] = "libonnxruntime.so";
#endif

    for (int i = 0; i < ncand; i++) {
        void* h = dlopen(candidates[i], RTLD_NOW | RTLD_LOCAL);
        if (h) {
            g_dl_handle = h;
            break;
        }
    }
    if (!g_dl_handle) {
        set_err("libonnxruntime not found (install via `brew install onnxruntime` or set ONNXRUNTIME_LIB)");
        pthread_mutex_unlock(&g_init_mu);
        return 0;
    }

    OrtGetApiBaseFn get_base = (OrtGetApiBaseFn)dlsym(g_dl_handle, "OrtGetApiBase");
    if (!get_base) {
        set_err("OrtGetApiBase symbol missing in libonnxruntime");
        pthread_mutex_unlock(&g_init_mu);
        return 0;
    }
    const OrtApiBase* base = get_base();
    if (!base || !base->GetApi) {
        set_err("OrtGetApiBase returned NULL");
        pthread_mutex_unlock(&g_init_mu);
        return 0;
    }

    static const uint32_t versions[] = { ORT_API_VERSION, 19, 18, 17, 16, 15, 14 };
    for (size_t i = 0; i < sizeof(versions) / sizeof(versions[0]); i++) {
        g_api = base->GetApi(versions[i]);
        if (g_api) break;
    }
    if (!g_api) {
        set_err("Unsupported ONNX Runtime C API version");
        pthread_mutex_unlock(&g_init_mu);
        return 0;
    }

    g_append_coreml = (OrtAppendCoreMLFn)dlsym(g_dl_handle, "OrtSessionOptionsAppendExecutionProvider_CoreML");

    OrtStatus* st = g_api->CreateEnv(ORT_LOGGING_LEVEL_ERROR, "family-faces", &g_env);
    if (st) {
        check_status(st);
        g_api = NULL;
        g_env = NULL;
        pthread_mutex_unlock(&g_init_mu);
        return 0;
    }

    pthread_mutex_unlock(&g_init_mu);
    return 1;
}

typedef struct {
    OrtSession* session;
    OrtAllocator* allocator;
    size_t num_inputs;
    size_t num_outputs;
    char** input_names;
    char** output_names;
} FfOrtSession;

typedef struct {
    size_t count;
    float** data;
    size_t* lengths;
} FfOrtRunResult;

int32_t ff_ort_available(void) {
    return ensure_ort_init() ? 1 : 0;
}

uint64_t ff_ort_last_error(uint8_t* buf, size_t len) {
    if (!buf || len == 0) return 0;
    size_t n = strlen(g_last_err);
    if (n > len) n = len;
    memcpy(buf, g_last_err, n);
    return (uint64_t)n;
}

static char* copy_cstr(const uint8_t* ptr, size_t len) {
    char* s = (char*)malloc(len + 1);
    if (!s) return NULL;
    if (len > 0) memcpy(s, ptr, len);
    s[len] = '\0';
    return s;
}

uint64_t ff_ort_session_open(const uint8_t* path_ptr, size_t path_len, int32_t use_coreml, int32_t intra_threads) {
    if (!ensure_ort_init()) return 0;
    char* cpath = copy_cstr(path_ptr, path_len);
    if (!cpath) {
        set_err("out of memory");
        return 0;
    }

    OrtSessionOptions* opts = NULL;
    OrtStatus* st = g_api->CreateSessionOptions(&opts);
    if (st) {
        check_status(st);
        free(cpath);
        return 0;
    }
    if (intra_threads > 0) {
        st = g_api->SetIntraOpNumThreads(opts, intra_threads);
        if (st) g_api->ReleaseStatus(st);
        st = g_api->SetInterOpNumThreads(opts, 1);
        if (st) g_api->ReleaseStatus(st);
    }
    st = g_api->SetSessionGraphOptimizationLevel(opts, ORT_ENABLE_EXTENDED);
    if (st) g_api->ReleaseStatus(st);

    if (use_coreml && g_append_coreml) {
        // CoreML EP is best-effort; fallback cleanly to CPU if unsupported for this graph
        st = g_append_coreml(opts, 0);
        if (st) g_api->ReleaseStatus(st);
    }

    OrtSession* sess = NULL;
    st = g_api->CreateSession(g_env, cpath, opts, &sess);
    g_api->ReleaseSessionOptions(opts);
    free(cpath);
    if (st) {
        check_status(st);
        return 0;
    }

    OrtAllocator* alloc = NULL;
    st = g_api->GetAllocatorWithDefaultOptions(&alloc);
    if (st) {
        check_status(st);
        g_api->ReleaseSession(sess);
        return 0;
    }

    FfOrtSession* wrap = (FfOrtSession*)calloc(1, sizeof(FfOrtSession));
    if (!wrap) {
        g_api->ReleaseSession(sess);
        set_err("out of memory");
        return 0;
    }
    wrap->session = sess;
    wrap->allocator = alloc;

    st = g_api->SessionGetInputCount(sess, &wrap->num_inputs);
    if (st) { check_status(st); goto fail; }
    st = g_api->SessionGetOutputCount(sess, &wrap->num_outputs);
    if (st) { check_status(st); goto fail; }

    wrap->input_names = (char**)calloc(wrap->num_inputs > 0 ? wrap->num_inputs : 1, sizeof(char*));
    wrap->output_names = (char**)calloc(wrap->num_outputs > 0 ? wrap->num_outputs : 1, sizeof(char*));
    if (!wrap->input_names || !wrap->output_names) {
        set_err("out of memory");
        goto fail;
    }

    for (size_t i = 0; i < wrap->num_inputs; i++) {
        st = g_api->SessionGetInputName(sess, i, alloc, &wrap->input_names[i]);
        if (st) { check_status(st); goto fail; }
    }
    for (size_t i = 0; i < wrap->num_outputs; i++) {
        st = g_api->SessionGetOutputName(sess, i, alloc, &wrap->output_names[i]);
        if (st) { check_status(st); goto fail; }
    }
    return (uint64_t)(uintptr_t)wrap;

fail:
    if (wrap->input_names) {
        for (size_t i = 0; i < wrap->num_inputs; i++) {
            if (wrap->input_names[i]) g_api->AllocatorFree(alloc, wrap->input_names[i]);
        }
        free(wrap->input_names);
    }
    if (wrap->output_names) {
        for (size_t i = 0; i < wrap->num_outputs; i++) {
            if (wrap->output_names[i]) g_api->AllocatorFree(alloc, wrap->output_names[i]);
        }
        free(wrap->output_names);
    }
    g_api->ReleaseSession(sess);
    free(wrap);
    return 0;
}

void ff_ort_session_close(uint64_t handle) {
    if (!handle || !g_api) return;
    FfOrtSession* wrap = (FfOrtSession*)(uintptr_t)handle;
    if (wrap->input_names) {
        for (size_t i = 0; i < wrap->num_inputs; i++) {
            if (wrap->input_names[i]) g_api->AllocatorFree(wrap->allocator, wrap->input_names[i]);
        }
        free(wrap->input_names);
    }
    if (wrap->output_names) {
        for (size_t i = 0; i < wrap->num_outputs; i++) {
            if (wrap->output_names[i]) g_api->AllocatorFree(wrap->allocator, wrap->output_names[i]);
        }
        free(wrap->output_names);
    }
    if (wrap->session) g_api->ReleaseSession(wrap->session);
    free(wrap);
}

uint64_t ff_ort_session_output_count(uint64_t handle) {
    if (!handle) return 0;
    FfOrtSession* wrap = (FfOrtSession*)(uintptr_t)handle;
    return (uint64_t)wrap->num_outputs;
}

static uint64_t pack_outputs(OrtValue** out_vals, size_t n_out) {
    FfOrtRunResult* res = (FfOrtRunResult*)calloc(1, sizeof(FfOrtRunResult));
    if (!res) {
        for (size_t i = 0; i < n_out; i++) if (out_vals[i]) g_api->ReleaseValue(out_vals[i]);
        set_err("out of memory");
        return 0;
    }
    res->count = n_out;
    res->data = (float**)calloc(n_out > 0 ? n_out : 1, sizeof(float*));
    res->lengths = (size_t*)calloc(n_out > 0 ? n_out : 1, sizeof(size_t));
    if (!res->data || !res->lengths) {
        for (size_t i = 0; i < n_out; i++) if (out_vals[i]) g_api->ReleaseValue(out_vals[i]);
        free(res->data);
        free(res->lengths);
        free(res);
        set_err("out of memory");
        return 0;
    }

    for (size_t i = 0; i < n_out; i++) {
        OrtTensorTypeAndShapeInfo* info = NULL;
        OrtStatus* st = g_api->GetTensorTypeAndShape(out_vals[i], &info);
        if (st) {
            check_status(st);
            g_api->ReleaseValue(out_vals[i]);
            continue;
        }
        size_t elem_cnt = 0;
        st = g_api->GetTensorShapeElementCount(info, &elem_cnt);
        g_api->ReleaseTensorTypeAndShapeInfo(info);
        if (st) {
            check_status(st);
            g_api->ReleaseValue(out_vals[i]);
            continue;
        }
        float* src = NULL;
        st = g_api->GetTensorMutableData(out_vals[i], (void**)&src);
        if (!st && src && elem_cnt > 0) {
            float* dst = (float*)malloc(elem_cnt * sizeof(float));
            if (dst) {
                memcpy(dst, src, elem_cnt * sizeof(float));
                res->data[i] = dst;
                res->lengths[i] = elem_cnt;
            }
        } else if (st) {
            check_status(st);
        }
        g_api->ReleaseValue(out_vals[i]);
    }
    return (uint64_t)(uintptr_t)res;
}

uint64_t ff_ort_run_1in(
    uint64_t handle,
    const float* in_ptr,
    size_t in_len,
    const int64_t* dims_ptr,
    size_t dims_len
) {
    if (!handle || !g_api) { set_err("invalid session"); return 0; }
    FfOrtSession* wrap = (FfOrtSession*)(uintptr_t)handle;
    if (wrap->num_inputs < 1 || wrap->num_outputs < 1) { set_err("unexpected IO count"); return 0; }

    OrtMemoryInfo* mem = NULL;
    OrtStatus* st = g_api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &mem);
    if (st) { check_status(st); return 0; }

    OrtValue* in_val = NULL;
    st = g_api->CreateTensorWithDataAsOrtValue(
        mem, (void*)in_ptr, in_len * sizeof(float), dims_ptr, dims_len, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &in_val
    );
    g_api->ReleaseMemoryInfo(mem);
    if (st) { check_status(st); return 0; }

    OrtValue** out_vals = (OrtValue**)calloc(wrap->num_outputs, sizeof(OrtValue*));
    if (!out_vals) {
        g_api->ReleaseValue(in_val);
        set_err("out of memory");
        return 0;
    }

    const char* in_names[1] = { wrap->input_names[0] };
    const OrtValue* in_arr[1] = { in_val };
    st = g_api->Run(
        wrap->session,
        NULL,
        in_names,
        in_arr,
        1,
        (const char* const*)wrap->output_names,
        wrap->num_outputs,
        out_vals
    );
    g_api->ReleaseValue(in_val);
    if (st) {
        check_status(st);
        for (size_t i = 0; i < wrap->num_outputs; i++) if (out_vals[i]) g_api->ReleaseValue(out_vals[i]);
        free(out_vals);
        return 0;
    }
    uint64_t r = pack_outputs(out_vals, wrap->num_outputs);
    free(out_vals);
    return r;
}

uint64_t ff_ort_run_2in(
    uint64_t handle,
    const float* in0_ptr,
    size_t in0_len,
    const int64_t* dims0_ptr,
    size_t dims0_len,
    const float* in1_ptr,
    size_t in1_len,
    const int64_t* dims1_ptr,
    size_t dims1_len
) {
    if (!handle || !g_api) { set_err("invalid session"); return 0; }
    FfOrtSession* wrap = (FfOrtSession*)(uintptr_t)handle;
    if (wrap->num_inputs < 2 || wrap->num_outputs < 1) { set_err("expected >=2 inputs"); return 0; }

    OrtMemoryInfo* mem = NULL;
    OrtStatus* st = g_api->CreateCpuMemoryInfo(OrtArenaAllocator, OrtMemTypeDefault, &mem);
    if (st) { check_status(st); return 0; }

    OrtValue* v0 = NULL;
    OrtValue* v1 = NULL;
    st = g_api->CreateTensorWithDataAsOrtValue(
        mem, (void*)in0_ptr, in0_len * sizeof(float), dims0_ptr, dims0_len, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &v0
    );
    if (!st) {
        st = g_api->CreateTensorWithDataAsOrtValue(
            mem, (void*)in1_ptr, in1_len * sizeof(float), dims1_ptr, dims1_len, ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT, &v1
        );
    }
    g_api->ReleaseMemoryInfo(mem);
    if (st) {
        check_status(st);
        if (v0) g_api->ReleaseValue(v0);
        if (v1) g_api->ReleaseValue(v1);
        return 0;
    }

    OrtValue** out_vals = (OrtValue**)calloc(wrap->num_outputs, sizeof(OrtValue*));
    if (!out_vals) {
        g_api->ReleaseValue(v0);
        g_api->ReleaseValue(v1);
        set_err("out of memory");
        return 0;
    }

    const char* in_names[2] = { wrap->input_names[0], wrap->input_names[1] };
    const OrtValue* in_arr[2] = { v0, v1 };
    st = g_api->Run(
        wrap->session,
        NULL,
        in_names,
        in_arr,
        2,
        (const char* const*)wrap->output_names,
        wrap->num_outputs,
        out_vals
    );
    g_api->ReleaseValue(v0);
    g_api->ReleaseValue(v1);
    if (st) {
        check_status(st);
        for (size_t i = 0; i < wrap->num_outputs; i++) if (out_vals[i]) g_api->ReleaseValue(out_vals[i]);
        free(out_vals);
        return 0;
    }
    uint64_t r = pack_outputs(out_vals, wrap->num_outputs);
    free(out_vals);
    return r;
}

uint64_t ff_ort_result_tensor_count(uint64_t res_handle) {
    if (!res_handle) return 0;
    FfOrtRunResult* res = (FfOrtRunResult*)(uintptr_t)res_handle;
    return (uint64_t)res->count;
}

uint64_t ff_ort_result_tensor_len(uint64_t res_handle, uint64_t idx) {
    if (!res_handle) return 0;
    FfOrtRunResult* res = (FfOrtRunResult*)(uintptr_t)res_handle;
    if (idx >= res->count) return 0;
    return (uint64_t)res->lengths[idx];
}

uint64_t ff_ort_result_copy_f32(uint64_t res_handle, uint64_t idx, float* dst, size_t dst_len) {
    if (!res_handle || !dst) return 0;
    FfOrtRunResult* res = (FfOrtRunResult*)(uintptr_t)res_handle;
    if (idx >= res->count || !res->data[idx]) return 0;
    size_t n = res->lengths[idx];
    if (n > dst_len) n = dst_len;
    memcpy(dst, res->data[idx], n * sizeof(float));
    return (uint64_t)n;
}

void ff_ort_result_free(uint64_t res_handle) {
    if (!res_handle) return;
    FfOrtRunResult* res = (FfOrtRunResult*)(uintptr_t)res_handle;
    for (size_t i = 0; i < res->count; i++) {
        free(res->data[i]);
    }
    free(res->data);
    free(res->lengths);
    free(res);
}
