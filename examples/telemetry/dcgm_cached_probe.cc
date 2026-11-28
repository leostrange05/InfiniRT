// Standalone, opt-in inspection of samples already watched by another client.
// Compile with the headers matching the installed DCGM runtime; see the guide.
#include <dcgm_agent.h>
#include <dcgm_fields.h>
#include <dcgmvalue.h>
#include <dlfcn.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>

template <typename T> T Symbol(void* lib, const char* name) {
  return reinterpret_cast<T>(dlsym(lib, name));
}

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "Usage: %s /path/to/libdcgm.so host:port DCGM_GPU_ID\n"
                 "Reads existing cached fields only; it does not start an engine or watch.\n", argv[0]);
    return 2;
  }
  char* end = nullptr;
  long gpu = std::strtol(argv[3], &end, 10);
  if (!*argv[3] || *end || gpu < 0 || gpu > 1000000) {
    std::fprintf(stderr, "Invalid DCGM GPU ID\n"); return 2;
  }
  void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!lib) { std::fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
  auto init = Symbol<decltype(&dcgmInit)>(lib, "dcgmInit");
  auto connect = Symbol<decltype(&dcgmConnect)>(lib, "dcgmConnect");
  auto latest = Symbol<decltype(&dcgmGetLatestValuesForFields)>(lib, "dcgmGetLatestValuesForFields");
  auto disconnect = Symbol<decltype(&dcgmDisconnect)>(lib, "dcgmDisconnect");
  auto shutdown = Symbol<decltype(&dcgmShutdown)>(lib, "dcgmShutdown");
  if (!init || !connect || !latest || !disconnect || !shutdown) {
    std::fprintf(stderr, "Required DCGM symbol missing; check header/runtime versions\n");
    dlclose(lib); return 1;
  }
  auto rc = init();
  if (rc != DCGM_ST_OK) { std::fprintf(stderr, "dcgmInit status=%d\n", int(rc)); dlclose(lib); return 1; }
  dcgmHandle_t handle{};
  rc = connect(argv[2], &handle);
  if (rc != DCGM_ST_OK) {
    std::fprintf(stderr, "dcgmConnect status=%d (no engine started)\n", int(rc));
    shutdown(); dlclose(lib); return 1;
  }
  unsigned short fields[] = {1002, 1003, 1004, 1005};
  long long previous[4] = {};
  int exit_status = 0;
  std::printf("DCGM GPU ID %ld (not a CUDA logical index); existing cached samples only\n", gpu);
  for (int sample = 0; sample < 5; ++sample) {
    dcgmFieldValue_v1 values[4]{};
    for (auto& value : values) value.version = dcgmFieldValue_version1;
    auto start = std::chrono::steady_clock::now();
    rc = latest(handle, static_cast<int>(gpu), fields, 4, values);
    auto finish = std::chrono::steady_clock::now();
    auto now_us = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    std::printf("query=%d status=%d latency_us=%lld\n", sample, int(rc),
        static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(finish - start).count()));
    if (rc != DCGM_ST_OK) exit_status = 1;
    if (rc == DCGM_ST_OK) for (int i = 0; i < 4; ++i) {
      const auto& v = values[i];
      std::printf("  field=%u status=%d type=%u dcgm_ts_us=%lld", fields[i], v.status,
          v.fieldType, static_cast<long long>(v.ts));
      if (v.ts > 0 && now_us >= v.ts) std::printf(" age_us=%lld", static_cast<long long>(now_us - v.ts));
      else std::printf(" age_us=unknown");
      std::printf(" sample=%s", v.ts <= 0 ? "unknown" : previous[i] == 0 ? "first" :
          previous[i] == v.ts ? "same" : "changed");
      if (v.status == DCGM_ST_OK && v.fieldType == DCGM_FT_DOUBLE && v.ts > 0 &&
          !DCGM_FP64_IS_BLANK(v.value.dbl) && std::isfinite(v.value.dbl) &&
          v.value.dbl >= 0 && v.value.dbl <= 1)
        std::printf(" value=%g", v.value.dbl);
      else std::printf(" value=unavailable");
      std::printf("\n");
      previous[i] = v.ts;
    }
    if (sample != 4) std::this_thread::sleep_for(std::chrono::milliseconds(250));
  }
  disconnect(handle);
  shutdown();
  dlclose(lib);
  return exit_status;
}
