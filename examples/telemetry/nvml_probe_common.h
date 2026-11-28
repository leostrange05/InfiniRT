#pragma once

// Standalone Linux probes only: no CUDA runtime, libinfinirt, or link-time NVML dependency.
#include <nvml.h>
#include <dlfcn.h>
#include <chrono>
#include <cstdio>

struct NvmlProbe {
  void* lib = nullptr;
  nvmlDevice_t device{};
  decltype(&nvmlShutdown) shutdown = nullptr;
  decltype(&nvmlErrorString) error_string = nullptr;
  bool initialized = false;

  template <typename T> T symbol(const char* name) const {
    return reinterpret_cast<T>(dlsym(lib, name));
  }
  bool open(const char* uuid) {
    lib = dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!lib) { std::fprintf(stderr, "NVML library unavailable: %s\n", dlerror()); return false; }
    auto init = symbol<decltype(&nvmlInit_v2)>("nvmlInit_v2");
    shutdown = symbol<decltype(&nvmlShutdown)>("nvmlShutdown");
    error_string = symbol<decltype(&nvmlErrorString)>("nvmlErrorString");
    auto by_uuid = symbol<decltype(&nvmlDeviceGetHandleByUUID)>("nvmlDeviceGetHandleByUUID");
    if (!init || !shutdown || !by_uuid) { std::fprintf(stderr, "Required NVML symbol missing\n"); return false; }
    auto status = init();
    if (status != NVML_SUCCESS) { std::fprintf(stderr, "nvmlInit_v2 status=%d\n", int(status)); return false; }
    initialized = true;
    status = by_uuid(uuid, &device);
    if (status != NVML_SUCCESS) { std::fprintf(stderr, "NVML UUID lookup status=%d\n", int(status)); return false; }
    std::printf("NVML UUID=%s (physical selection; not a CUDA ordinal)\n", uuid);
    auto version = symbol<decltype(&nvmlSystemGetDriverVersion)>("nvmlSystemGetDriverVersion");
    char driver[128]{};
    if (version && version(driver, sizeof(driver)) == NVML_SUCCESS)
      std::printf("driver=%s\n", driver);
    auto nvml_version = symbol<decltype(&nvmlSystemGetNVMLVersion)>("nvmlSystemGetNVMLVersion");
    char library_version[128]{};
    if (nvml_version && nvml_version(library_version, sizeof(library_version)) == NVML_SUCCESS)
      std::printf("nvml=%s\n", library_version);
    return true;
  }
  const char* describe(nvmlReturn_t status) const {
    return error_string ? error_string(status) : "description unavailable";
  }
  ~NvmlProbe() {
    if (initialized) shutdown();
    if (lib) dlclose(lib);
  }
};

inline long long ProbeUnixUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
}
