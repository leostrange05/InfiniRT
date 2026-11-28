#include <infini/rt/telemetry.h>
#include "test_helper.h"
#include <cuda_runtime_api.h>
#include <nvml.h>
#include <cstring>
#include <string>
#include <atomic>
#include <thread>
#include <vector>

using namespace infini::rt;
using namespace infini::rt::telemetry;
namespace {
bool missing_library = false;
bool fail_init = false;
bool mismatch_uuid = false;
std::atomic<int> memory_calls{0}, utilization_calls{0}, name_calls{0}, init_calls{0};
bool mig_enabled = false;
}
cudaError_t cudaGetDeviceCount(int* n) { *n = 2; return 0; }
cudaError_t cudaGetDeviceProperties(cudaDeviceProp* p, int i) {
  *p = {}; p->uuid.bytes[15] = static_cast<char>(i); return 0;
}
cudaError_t cudaDeviceGetPCIBusId(char* bus, int size, int i) {
  std::snprintf(bus, size, "0000:0%d:00.0", i); return 0;
}
nvmlReturn_t nvmlInit_v2() { ++init_calls; return fail_init ? NVML_ERROR_NO_PERMISSION : NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetHandleByPciBusId_v2(const char* b, nvmlDevice_t* p) {
  *p = reinterpret_cast<void*>(static_cast<std::size_t>(b[6] - '0' + 1)); return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetUUID(nvmlDevice_t p, char* out, unsigned int n) {
  std::snprintf(out, n, "GPU-00000000-0000-0000-0000-00000000000%zu", mismatch_uuid ? 9 : reinterpret_cast<std::size_t>(p)-1); return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetMigMode(nvmlDevice_t, unsigned int* current, unsigned int* pending) {
  *current = mig_enabled ? 1 : 0; *pending = *current; return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetName(nvmlDevice_t, char* out, unsigned int n) { ++name_calls; std::snprintf(out, n, "fake GPU"); return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetMemoryInfo(nvmlDevice_t, nvmlMemory_t* m) { ++memory_calls; *m = {1000, 1000, 0}; return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetUtilizationRates(nvmlDevice_t, nvmlUtilization_t* u) { ++utilization_calls; *u = {0, 75}; return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetClockInfo(nvmlDevice_t, nvmlClockType_t, unsigned int*) { return NVML_ERROR_NO_PERMISSION; }
nvmlReturn_t nvmlDeviceGetPcieThroughput(nvmlDevice_t, nvmlPcieUtilCounter_t, unsigned int* v) { *v = 42; return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetPowerUsage(nvmlDevice_t, unsigned int* v) { *v = 123456; return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetTemperature(nvmlDevice_t, nvmlTemperatureSensors_t, unsigned int*) { return NVML_ERROR_UNKNOWN; }
nvmlReturn_t nvmlDeviceGetPowerManagementLimit(nvmlDevice_t, unsigned int* v) { *v = 250000; return NVML_SUCCESS; }
void* dlopen(const char*, int) { return missing_library ? nullptr : reinterpret_cast<void*>(1); }
void* dlsym(void*, const char* name) {
  // Deliberately omit the power-limit symbol to test optional-symbol handling.
#define SYMBOL(n) if (std::strcmp(name, #n) == 0) return reinterpret_cast<void*>(&n)
  SYMBOL(nvmlInit_v2); SYMBOL(nvmlDeviceGetHandleByPciBusId_v2); SYMBOL(nvmlDeviceGetUUID);
  SYMBOL(nvmlDeviceGetMigMode);
  SYMBOL(nvmlDeviceGetName); SYMBOL(nvmlDeviceGetMemoryInfo); SYMBOL(nvmlDeviceGetUtilizationRates);
  SYMBOL(nvmlDeviceGetClockInfo); SYMBOL(nvmlDeviceGetPcieThroughput); SYMBOL(nvmlDeviceGetPowerUsage);
  SYMBOL(nvmlDeviceGetTemperature);
#undef SYMBOL
  return nullptr;
}
int main(int argc, char** argv) {
  test::TestContext t;
  missing_library = argc > 1 && std::string(argv[1]) == "missing";
  fail_init = argc > 1 && std::string(argv[1]) == "init-failure";
  mismatch_uuid = argc > 1 && std::string(argv[1]) == "mismatch";
  const Device gpu{Device::Type::kNvidia, 0};
  MetricRequest req[] = {{MetricId::kMemoryTotal}, {MetricId::kMemoryFree}, {MetricId::kMemoryUsedRatio},
      {MetricId::kComputeActiveRatio}, {MetricId::kMemoryActiveRatio}, {MetricId::kMemoryFree},
      {MetricId::kCoreClock}, {MetricId::kChipTemperature}, {MetricId::kPowerLimit},
      {MetricId::kPowerUsage}, {MetricId::kPcieTxThroughput}, {static_cast<MetricId>(999)}};
  MetricResult out[12];
  auto q = Query(gpu, req, 12, out);
  t.Expect(q == QueryStatus::kSuccess, "query status");
  t.Expect(out[11].status == MetricStatus::kNotSupported, "unknown metric");
  if (missing_library) {
    t.Expect(out[0].status == MetricStatus::kLibraryUnavailable, "missing library");
    return t.ExitCode();
  }
  if (fail_init) {
    t.Expect(out[0].status == MetricStatus::kPermissionDenied && out[0].backend_error == NVML_ERROR_NO_PERMISSION, "init failure");
    return t.ExitCode();
  }
  if (mismatch_uuid) {
    t.Expect(out[0].status == MetricStatus::kDeviceUnmappable && memory_calls == 0, "uuid mismatch");
    return t.ExitCode();
  }
  t.Expect(init_calls == 1 && memory_calls == 1 && utilization_calls == 1 && name_calls == 0, "batch call reuse");
  t.Expect(out[0].uint64_value == 1000 && out[1].uint64_value == 1000, "memory");
  t.Expect(out[2].status == MetricStatus::kSuccess && out[2].double_value == 0, "zero used ratio");
  t.Expect(out[3].status == MetricStatus::kSuccess && out[3].double_value == 0, "zero activity");
  t.Expect(out[4].double_value == 0.75, "activity conversion");
  t.Expect(out[0].observation_time_ns == out[1].observation_time_ns && out[0].observation_time_ns != 0, "shared timestamp");
  t.Expect(out[0].hardware_sample_time_ns == 0 && out[0].sampling_window_ns == 0, "unknown sample time");
  t.Expect(out[6].status == MetricStatus::kPermissionDenied && out[7].status == MetricStatus::kQueryFailed, "partial failure");
  t.Expect(out[8].status == MetricStatus::kNotSupported, "missing optional symbol");
  t.Expect(out[9].double_value == 123.456, "power conversion");
  t.Expect(out[10].status == MetricStatus::kNotSupported && out[10].type == ValueType::kNone,
           "pcie units not yet verified");
  t.Expect(Query(Device{Device::Type::kNvidia, 5}, req, 1, out) == QueryStatus::kInvalidDevice, "invalid gpu");
  mig_enabled = true;
  t.Expect(Query(Device{Device::Type::kNvidia, 1}, req, 1, out) == QueryStatus::kSuccess && out[0].status == MetricStatus::kDeviceUnmappable, "MIG refused");
  mig_enabled = false;
  t.Expect(Query(Device{Device::Type::kNvidia, 1}, req, 1, out) == QueryStatus::kSuccess && out[0].status == MetricStatus::kSuccess, "second gpu mapping");
  t.Expect(init_calls == 1, "single init");
  std::atomic<bool> ok{true};
  std::vector<std::thread> threads;
  for (int i = 0; i < 4; ++i) threads.emplace_back([&] {
    for (int j = 0; j < 20; ++j) {
      MetricResult local{};
      if (Query(gpu, req, 1, &local) != QueryStatus::kSuccess ||
          local.status != MetricStatus::kSuccess || local.uint64_value != 1000) ok = false;
    }
  });
  for (auto& thread : threads) thread.join();
  t.Expect(ok, "concurrent queries");
  return t.ExitCode();
}
