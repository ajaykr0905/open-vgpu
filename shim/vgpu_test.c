/* vgpu_test: the shim's checks and costs against the real driver, with or without LD_PRELOAD=libnvgpu.so.
 *
 *     vgpu_test <door> caps <stop_mib>      fill the GPU with each allocation API in 256 MiB steps until refused or
 *                                           stop_mib, then free; the error code and what cuMemGetInfo says around it
 *     vgpu_test <door> bench                kernel launch, allocation, cuMemGetInfo and cuGetProcAddress latency
 *
 * door: how the program reaches the driver, one of the shim's three doors.
 *     handle   dlopen("libcuda.so.1") and dlsym on its handle (ctypes, pynvml, Triton)
 *     global   dlsym(RTLD_DEFAULT), the binding a program linked with -lcuda gets
 *     getproc  cuGetProcAddress_v2 for every entry point, fetched through itself (cudart, so PyTorch; NCCL)
 *
 * One JSON object per line on stdout. No CUDA headers: the few types it needs are declared here.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef int CUresult;
typedef unsigned long long CUdeviceptr, CUmemHandle;
typedef void *CUctx, *CUstream, *CUpool, *CUmodule, *CUfunction;
typedef struct { int type, handleTypes, locType, locId; void *win32; unsigned char comp, rdma; unsigned short usage;
                 unsigned char reserved[4]; } Prop;                       /* CUmemAllocationProp */
typedef struct { int locType, locId, flags; } Access;                     /* CUmemAccessDesc */

#define MIB (1ULL << 20)
#define STEP (256 * MIB)
#define MAXA 1024

static void *lib;
static const char *door;
typedef CUresult (*gp2_t)(const char *, void **, int, unsigned long long, int *);
static gp2_t gp2;

static CUresult (*cuInit)(unsigned), (*cuDeviceGet)(int *, int), (*cuDevicePrimaryCtxRetain)(CUctx *, int),
    (*cuCtxSetCurrent)(CUctx), (*cuCtxSynchronize)(void), (*cuMemAlloc)(CUdeviceptr *, size_t),
    (*cuMemFree)(CUdeviceptr), (*cuMemAllocPitch)(CUdeviceptr *, size_t *, size_t, size_t, unsigned),
    (*cuMemAllocManaged)(CUdeviceptr *, size_t, unsigned), (*cuMemAllocAsync)(CUdeviceptr *, size_t, CUstream),
    (*cuMemAllocAsync_ptsz)(CUdeviceptr *, size_t, CUstream), (*cuMemFreeAsync)(CUdeviceptr, CUstream),
    (*cuMemAllocFromPoolAsync)(CUdeviceptr *, size_t, CUpool, CUstream), (*cuDeviceGetDefaultMemPool)(CUpool *, int),
    (*cuStreamSynchronize)(CUstream), (*cuMemCreate)(CUmemHandle *, size_t, const Prop *, unsigned long long),
    (*cuMemRelease)(CUmemHandle), (*cuMemMap)(CUdeviceptr, size_t, size_t, CUmemHandle, unsigned long long),
    (*cuMemUnmap)(CUdeviceptr, size_t), (*cuMemSetAccess)(CUdeviceptr, size_t, const Access *, size_t),
    (*cuMemAddressReserve)(CUdeviceptr *, size_t, size_t, CUdeviceptr, unsigned long long),
    (*cuMemAddressFree)(CUdeviceptr, size_t), (*cuMemGetAllocationGranularity)(size_t *, const Prop *, int),
    (*cuMemGetInfo)(size_t *, size_t *), (*cuDeviceTotalMem)(size_t *, int),
    (*cuModuleLoadData)(CUmodule *, const void *), (*cuModuleGetFunction)(CUfunction *, CUmodule, const char *),
    (*cuLaunchKernel)(CUfunction, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, CUstream,
                      void **, void **),
    (*cuMemsetD8)(CUdeviceptr, unsigned char, size_t);

static void *get(const char *name, const char *base, unsigned long long flags) {
    void *f = NULL;
    if (!strcmp(door, "getproc")) {
        int st = 0;
        if (gp2(base, &f, 12000, flags, &st) != 0) f = NULL;
    } else if (!strcmp(door, "global")) f = dlsym(RTLD_DEFAULT, name);
    else f = dlsym(lib, name);
    if (!f) { printf("{\"error\": \"no %s through %s\"}\n", name, door); exit(3); }
    return f;
}

#define GET(var, name, base) *(void **)&var = get(name, base, 0)

static void load(void) {
    lib = dlopen("libcuda.so.1", RTLD_NOW | (!strcmp(door, "global") ? RTLD_GLOBAL : RTLD_LOCAL));
    if (!lib) { printf("{\"error\": \"dlopen libcuda: %s\"}\n", dlerror()); exit(3); }
    if (!strcmp(door, "getproc")) {              /* cuGetProcAddress_v2 from the handle, then through itself */
        gp2 = (gp2_t)dlsym(lib, "cuGetProcAddress_v2");
        void *self = NULL;
        int st = 0;
        if (!gp2 || gp2("cuGetProcAddress", &self, 12000, 0, &st) != 0 || !self) { puts("{\"error\": \"getproc\"}"); exit(3); }
        gp2 = (gp2_t)self;
    }
    GET(cuInit, "cuInit", "cuInit");
    GET(cuDeviceGet, "cuDeviceGet", "cuDeviceGet");
    GET(cuDevicePrimaryCtxRetain, "cuDevicePrimaryCtxRetain", "cuDevicePrimaryCtxRetain");
    GET(cuCtxSetCurrent, "cuCtxSetCurrent", "cuCtxSetCurrent");
    GET(cuCtxSynchronize, "cuCtxSynchronize", "cuCtxSynchronize");
    GET(cuMemAlloc, "cuMemAlloc_v2", "cuMemAlloc");
    GET(cuMemFree, "cuMemFree_v2", "cuMemFree");
    GET(cuMemAllocPitch, "cuMemAllocPitch_v2", "cuMemAllocPitch");
    GET(cuMemAllocManaged, "cuMemAllocManaged", "cuMemAllocManaged");
    GET(cuMemAllocAsync, "cuMemAllocAsync", "cuMemAllocAsync");
    *(void **)&cuMemAllocAsync_ptsz = !strcmp(door, "getproc") ? get("", "cuMemAllocAsync", 1ULL << 1)
                                                                : get("cuMemAllocAsync_ptsz", "", 0);
    GET(cuMemFreeAsync, "cuMemFreeAsync", "cuMemFreeAsync");
    GET(cuMemAllocFromPoolAsync, "cuMemAllocFromPoolAsync", "cuMemAllocFromPoolAsync");
    GET(cuDeviceGetDefaultMemPool, "cuDeviceGetDefaultMemPool", "cuDeviceGetDefaultMemPool");
    GET(cuStreamSynchronize, "cuStreamSynchronize", "cuStreamSynchronize");
    GET(cuMemCreate, "cuMemCreate", "cuMemCreate");
    GET(cuMemRelease, "cuMemRelease", "cuMemRelease");
    GET(cuMemMap, "cuMemMap", "cuMemMap");
    GET(cuMemUnmap, "cuMemUnmap", "cuMemUnmap");
    GET(cuMemSetAccess, "cuMemSetAccess", "cuMemSetAccess");
    GET(cuMemAddressReserve, "cuMemAddressReserve", "cuMemAddressReserve");
    GET(cuMemAddressFree, "cuMemAddressFree", "cuMemAddressFree");
    GET(cuMemGetAllocationGranularity, "cuMemGetAllocationGranularity", "cuMemGetAllocationGranularity");
    GET(cuMemGetInfo, "cuMemGetInfo_v2", "cuMemGetInfo");
    GET(cuDeviceTotalMem, "cuDeviceTotalMem_v2", "cuDeviceTotalMem");
    GET(cuModuleLoadData, "cuModuleLoadData", "cuModuleLoadData");
    GET(cuModuleGetFunction, "cuModuleGetFunction", "cuModuleGetFunction");
    GET(cuLaunchKernel, "cuLaunchKernel", "cuLaunchKernel");
    GET(cuMemsetD8, "cuMemsetD8_v2", "cuMemsetD8");
}

static int dev;
static CUpool pool;
static Prop prop;
static Access acc;

/* one allocation of n bytes through api; *h and *va for the VMM kinds */
static CUresult alloc(const char *api, size_t n, CUdeviceptr *p, CUmemHandle *h) {
    size_t pitch;
    if (!strcmp(api, "cuMemAlloc")) return cuMemAlloc(p, n);
    if (!strcmp(api, "cuMemAllocPitch")) return cuMemAllocPitch(p, &pitch, MIB, n / MIB, 4);
    if (!strcmp(api, "cuMemAllocManaged")) return cuMemAllocManaged(p, n, 1);
    if (!strcmp(api, "cuMemAllocAsync")) return cuMemAllocAsync(p, n, NULL);
    if (!strcmp(api, "cuMemAllocAsync_ptsz")) return cuMemAllocAsync_ptsz(p, n, NULL);
    if (!strcmp(api, "cuMemAllocFromPoolAsync")) return cuMemAllocFromPoolAsync(p, n, pool, NULL);
    /* cuMemCreate, mapped and made accessible; vmm_release_early lets go of the handle once it is mapped */
    CUresult r = cuMemCreate(h, n, &prop, 0);
    if (r) return r;
    if ((r = cuMemAddressReserve(p, n, 0, 0, 0)) || (r = cuMemMap(*p, n, 0, *h, 0)) ||
        (r = cuMemSetAccess(*p, n, &acc, 1))) return 900 + r;
    if (!strcmp(api, "vmm_release_early")) { r = cuMemRelease(*h); *h = 0; }
    return r;
}

static void release(const char *api, size_t n, CUdeviceptr p, CUmemHandle h) {
    if (!strcmp(api, "cuMemAllocAsync") || !strcmp(api, "cuMemAllocAsync_ptsz") ||
        !strcmp(api, "cuMemAllocFromPoolAsync")) { cuMemFreeAsync(p, NULL); return; }
    if (strncmp(api, "vmm", 3)) { cuMemFree(p); return; }
    cuMemUnmap(p, n);
    if (h) cuMemRelease(h);
    cuMemAddressFree(p, n);
}

static void meminfo(const char *tag) {
    size_t f = 0, t = 0;
    cuMemGetInfo(&f, &t);
    printf("\"%s_free_mib\": %llu, \"%s_total_mib\": %llu", tag, (unsigned long long)(f / MIB), tag,
           (unsigned long long)(t / MIB));
}

static void caps(unsigned long long stop_mib) {
    static const char *apis[] = {"cuMemAlloc", "cuMemAllocPitch", "cuMemAllocManaged", "cuMemAllocAsync",
                                 "cuMemAllocAsync_ptsz", "cuMemAllocFromPoolAsync", "vmm", "vmm_release_early"};
    size_t tm = 0;
    cuDeviceTotalMem(&tm, dev);
    printf("{\"door\": \"%s\", \"test\": \"report\", \"device_total_mib\": %llu, ", door, (unsigned long long)(tm / MIB));
    meminfo("meminfo");
    puts("}");
    for (unsigned a = 0; a < sizeof apis / sizeof *apis; a++) {
        static CUdeviceptr ps[MAXA];
        static CUmemHandle hs[MAXA];
        int k = 0;
        CUresult err = 0;
        while (k < MAXA && (unsigned long long)k * (STEP / MIB) < stop_mib) {
            err = alloc(apis[a], STEP, &ps[k], &hs[k]);
            if (err) break;
            if (!strcmp(apis[a], "cuMemAllocManaged")) cuMemsetD8(ps[k], 1, STEP);   /* make it resident */
            k++;
        }
        cuCtxSynchronize();
        printf("{\"door\": \"%s\", \"test\": \"cap\", \"api\": \"%s\", \"filled_mib\": %llu, \"err\": %d, ", door,
               apis[a], (unsigned long long)k * (STEP / MIB), err);
        meminfo("full");
        CUdeviceptr big = 0;
        CUmemHandle bh = 0;
        CUresult over = alloc(apis[a], STEP, &big, &bh);            /* one more step past the point it stopped */
        if (!over) release(apis[a], STEP, big, bh);
        for (int i = 0; i < k; i++) release(apis[a], STEP, ps[i], hs[i]);
        cuCtxSynchronize();
        printf(", \"one_more_err\": %d, ", over);
        meminfo("after_free");
        puts("}");
        fflush(stdout);
    }
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec * 1e-9;
}

static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return (x > y) - (x < y); }

static void stat_line(const char *what, double *v, int n, double scale) {
    qsort(v, n, sizeof *v, cmpd);
    printf("{\"door\": \"%s\", \"test\": \"bench\", \"what\": \"%s\", \"n\": %d, \"p50_us\": %.3f, \"p99_us\": %.3f, "
           "\"min_us\": %.3f}\n", door, what, n, v[n / 2] * scale, v[(int)(n * 0.99)] * scale, v[0] * scale);
    fflush(stdout);
}

static const char PTX[] = ".version 7.0\n.target sm_80\n.address_size 64\n.visible .entry noop()\n{\n\tret;\n}\n";

static void bench(void) {
    CUmodule m;
    CUfunction fn;
    if (cuModuleLoadData(&m, PTX) || cuModuleGetFunction(&fn, m, "noop")) { puts("{\"error\": \"module\"}"); return; }
    static double v[20000];
    for (int i = 0; i < 2000; i++) cuLaunchKernel(fn, 1, 1, 1, 1, 1, 1, 0, NULL, NULL, NULL);
    cuCtxSynchronize();
    for (int rep = 0; rep < 9; rep++) {                         /* async submission: 50k launches back to back */
        double t = now();
        for (int i = 0; i < 50000; i++) cuLaunchKernel(fn, 1, 1, 1, 1, 1, 1, 0, NULL, NULL, NULL);
        v[rep] = (now() - t) / 50000;
        cuCtxSynchronize();
    }
    stat_line("launch_async", v, 9, 1e6);
    for (int i = 0; i < 10000; i++) {                           /* launch and wait */
        double t = now();
        cuLaunchKernel(fn, 1, 1, 1, 1, 1, 1, 0, NULL, NULL, NULL);
        cuCtxSynchronize();
        v[i] = now() - t;
    }
    stat_line("launch_sync", v, 10000, 1e6);
    size_t sizes[] = {2 * MIB, 64 * MIB};
    int reps[] = {5000, 1000};
    for (int s = 0; s < 2; s++) {
        for (int i = 0; i < reps[s]; i++) {
            CUdeviceptr p;
            double t = now();
            if (cuMemAlloc(&p, sizes[s])) { puts("{\"error\": \"alloc\"}"); return; }
            cuMemFree(p);
            v[i] = now() - t;
        }
        stat_line(s ? "alloc_free_64mib" : "alloc_free_2mib", v, reps[s], 1e6);
    }
    size_t g = 0;
    cuMemGetAllocationGranularity(&g, &prop, 0);
    for (int i = 0; i < 2000; i++) {
        CUmemHandle h;
        double t = now();
        if (cuMemCreate(&h, g, &prop, 0)) { puts("{\"error\": \"create\"}"); return; }
        cuMemRelease(h);
        v[i] = now() - t;
    }
    stat_line("vmm_create_release_2mib", v, 2000, 1e6);
    for (int rep = 0; rep < 9; rep++) {
        size_t f, t;
        double t0 = now();
        for (int i = 0; i < 20000; i++) cuMemGetInfo(&f, &t);
        v[rep] = (now() - t0) / 20000;
    }
    stat_line("meminfo", v, 9, 1e6);
    if (gp2)
        for (int rep = 0; rep < 9; rep++) {
            void *f;
            int st;
            double t0 = now();
            for (int i = 0; i < 20000; i++) gp2("cuMemAlloc", &f, 12000, 0, &st);
            v[rep] = (now() - t0) / 20000;
        }
    if (gp2) stat_line("getproc", v, 9, 1e6);
}

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "usage: vgpu_test handle|global|getproc caps <stop_mib> | bench\n"); return 2; }
    door = argv[1];
    load();
    CUctx ctx;
    if (cuInit(0) || cuDeviceGet(&dev, 0) || cuDevicePrimaryCtxRetain(&ctx, dev) || cuCtxSetCurrent(ctx)) {
        puts("{\"error\": \"init\"}");
        return 3;
    }
    cuDeviceGetDefaultMemPool(&pool, dev);
    prop.type = 1, prop.locType = 1, prop.locId = dev;          /* pinned device memory on this GPU */
    acc.locType = 1, acc.locId = dev, acc.flags = 3;            /* read-write */
    if (!strcmp(argv[2], "caps")) caps(argc > 3 ? strtoull(argv[3], NULL, 10) : 16384);
    else bench();
    return 0;
}
