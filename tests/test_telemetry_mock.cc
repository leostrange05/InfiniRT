#include <infini/rt/telemetry.h>
#include "test_helper.h"
#include <cuda_runtime_api.h>
#include <nvml.h>
#include <cstring>
#include <string>
#include <atomic>
#include <limits>
#include <thread>
#include <vector>

using namespace infini::rt;
using namespace infini::rt::telemetry;
namespace {
bool missing_library = false;
bool fail_init = false;
bool mismatch_uuid = false;
bool power_limit_available = false;
bool mig_unsupported = false;
bool mig_permission = false;
bool link_symbols_missing = false;
bool link_permission = false;
bool pcie_missing = false;
bool pcie_permission = false;
bool pcie_zero = false;
bool bad_utilization = false;
bool bad_memory = false;
unsigned int link_generation = 4;
unsigned int link_width = 16;
std::atomic<int> memory_calls{0}, utilization_calls{0}, name_calls{0}, init_calls{0};
std::atomic<int> properties_calls{0}, bus_calls{0}, handle_calls{0};
std::atomic<int> link_gen_calls{0}, link_width_calls{0};
std::atomic<int> pcie_tx_calls{0}, pcie_rx_calls{0};
bool mig_enabled = false;
}
cudaError_t cudaGetDeviceCount(int* n) { *n = 2; return 0; }
cudaError_t cudaGetDeviceProperties(cudaDeviceProp* p, int i) {
  ++properties_calls;
  *p = {}; p->uuid.bytes[15] = static_cast<char>(i); return 0;
}
cudaError_t cudaDeviceGetPCIBusId(char* bus, int size, int i) {
  ++bus_calls;
  std::snprintf(bus, size, "0000:0%d:00.0", i); return 0;
}
nvmlReturn_t nvmlInit_v2() { ++init_calls; return fail_init ? NVML_ERROR_NO_PERMISSION : NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetHandleByPciBusId_v2(const char* b, nvmlDevice_t* p) {
  ++handle_calls;
  *p = reinterpret_cast<void*>(static_cast<std::size_t>(b[6] - '0' + 1)); return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetUUID(nvmlDevice_t p, char* out, unsigned int n) {
  std::snprintf(out, n, "GPU-00000000-0000-0000-0000-00000000000%zu", mismatch_uuid ? 9 : reinterpret_cast<std::size_t>(p)-1); return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetMigMode(nvmlDevice_t, unsigned int* current, unsigned int* pending) {
  if (mig_unsupported) return NVML_ERROR_NOT_SUPPORTED;
  if (mig_permission) return NVML_ERROR_NO_PERMISSION;
  *current = mig_enabled ? 1 : 0; *pending = *current; return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetName(nvmlDevice_t, char* out, unsigned int n) { ++name_calls; std::snprintf(out, n, "fake GPU"); return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetMemoryInfo(nvmlDevice_t, nvmlMemory_t* m) { ++memory_calls; *m = {1000, bad_memory ? 1001ULL : 1000ULL, 0}; return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetUtilizationRates(nvmlDevice_t, nvmlUtilization_t* u) { ++utilization_calls; *u = {bad_utilization ? 101u : 0u, 75}; return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetClockInfo(nvmlDevice_t, nvmlClockType_t, unsigned int*) { return NVML_ERROR_NO_PERMISSION; }
nvmlReturn_t nvmlDeviceGetCurrPcieLinkGeneration(nvmlDevice_t, unsigned int* value) {
  ++link_gen_calls; *value = link_generation;
  return link_permission ? NVML_ERROR_NO_PERMISSION : NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetCurrPcieLinkWidth(nvmlDevice_t, unsigned int* value) {
  ++link_width_calls; *value = link_width; return NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetPcieThroughput(nvmlDevice_t, nvmlPcieUtilCounter_t direction, unsigned int* v) {
  if (direction == NVML_PCIE_UTIL_TX_BYTES) ++pcie_tx_calls; else ++pcie_rx_calls;
  *v = pcie_zero ? 0 : (direction == NVML_PCIE_UTIL_TX_BYTES ? 42 : 84);
  return pcie_permission && direction == NVML_PCIE_UTIL_TX_BYTES ? NVML_ERROR_NO_PERMISSION : NVML_SUCCESS;
}
nvmlReturn_t nvmlDeviceGetPowerUsage(nvmlDevice_t, unsigned int* v) { *v = 123456; return NVML_SUCCESS; }
nvmlReturn_t nvmlDeviceGetTemperature(nvmlDevice_t, nvmlTemperatureSensors_t, unsigned int*) { return NVML_ERROR_UNKNOWN; }
nvmlReturn_t nvmlDeviceGetPowerManagementLimit(nvmlDevice_t, unsigned int* v) { *v = 250000; return NVML_SUCCESS; }
void* dlopen(const char*, int) { return missing_library ? nullptr : reinterpret_cast<void*>(1); }
void* dlsym(void*, const char* name) {
  // Deliberately omit the power-limit symbol to test optional-symbol handling.
  if (power_limit_available && std::strcmp(name, "nvmlDeviceGetPowerManagementLimit") == 0)
    return reinterpret_cast<void*>(&nvmlDeviceGetPowerManagementLimit);
  if (!link_symbols_missing && std::strcmp(name, "nvmlDeviceGetCurrPcieLinkGeneration") == 0)
    return reinterpret_cast<void*>(&nvmlDeviceGetCurrPcieLinkGeneration);
  if (!link_symbols_missing && std::strcmp(name, "nvmlDeviceGetCurrPcieLinkWidth") == 0)
    return reinterpret_cast<void*>(&nvmlDeviceGetCurrPcieLinkWidth);
  if (!pcie_missing && std::strcmp(name, "nvmlDeviceGetPcieThroughput") == 0)
    return reinterpret_cast<void*>(&nvmlDeviceGetPcieThroughput);
#define SYMBOL(n) if (std::strcmp(name, #n) == 0) return reinterpret_cast<void*>(&n)
  SYMBOL(nvmlInit_v2); SYMBOL(nvmlDeviceGetHandleByPciBusId_v2); SYMBOL(nvmlDeviceGetUUID);
  SYMBOL(nvmlDeviceGetMigMode);
  SYMBOL(nvmlDeviceGetName); SYMBOL(nvmlDeviceGetMemoryInfo); SYMBOL(nvmlDeviceGetUtilizationRates);
  SYMBOL(nvmlDeviceGetClockInfo); SYMBOL(nvmlDeviceGetPowerUsage);
  SYMBOL(nvmlDeviceGetTemperature);
#undef SYMBOL
  return nullptr;
}
int main(int argc, char** argv) {
  test::TestContext t;
  missing_library = argc > 1 && std::string(argv[1]) == "missing";
  fail_init = argc > 1 && std::string(argv[1]) == "init-failure";
  mismatch_uuid = argc > 1 && std::string(argv[1]) == "mismatch";
  power_limit_available = argc > 1 && std::string(argv[1]) == "power-limit";
  const std::string mode = argc > 1 ? argv[1] : "";
  mig_unsupported = mode == "non-mig" || mode == "non-mig-mismatch";
  mig_permission = mode == "mig-permission";
  mismatch_uuid |= mode == "non-mig-mismatch";
  link_symbols_missing = mode == "link-missing";
  link_permission = mode == "link-permission";
  pcie_missing = mode == "pcie-missing";
  pcie_permission = mode == "pcie-permission";
  pcie_zero = mode == "pcie-zero";
  bad_utilization = mode == "bad-util";
  bad_memory = mode == "bad-memory";
  if (mode == "link-gen1") link_generation = 1;
  if (mode == "link-gen2") link_generation = 2;
  if (mode == "link-gen3") link_generation = 3;
  if (mode == "link-gen5") link_generation = 5;
  if (mode == "link-gen6") link_generation = 6;
  if (mode == "link-zero") link_width = 0;
  const Device gpu{Device::Type::kNvidia, 0};
  if (argc > 1 && std::string(argv[1]) == "concurrent-first") {
    std::atomic<bool> ok{true};
    std::atomic<std::uint64_t> observed_time{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) threads.emplace_back([&] {
      MetricRequest request{MetricId::kPciBusId};
      MetricResult result{};
      if (Query(gpu, &request, 1, &result) != QueryStatus::kSuccess ||
          result.status != MetricStatus::kSuccess ||
          std::strcmp(result.string_value, "0000:00:00.0") != 0 ||
          result.observation_time_ns == 0) {
        ok = false;
        return;
      }
      std::uint64_t expected = 0;
      observed_time.compare_exchange_strong(expected, result.observation_time_ns);
      if (observed_time.load() != result.observation_time_ns) ok = false;
    });
    for (auto& thread : threads) thread.join();
    t.Expect(ok && init_calls == 1, "concurrent first mapping");
    return t.ExitCode();
  }
  MetricRequest req[] = {{MetricId::kMemoryTotal}, {MetricId::kMemoryFree}, {MetricId::kMemoryUsedRatio},
      {MetricId::kComputeActiveRatio}, {MetricId::kMemoryActiveRatio}, {MetricId::kMemoryFree},
      {MetricId::kCoreClock}, {MetricId::kChipTemperature}, {MetricId::kPowerLimit},
      {MetricId::kPowerUsage}, {MetricId::kPcieTxThroughput}, {static_cast<MetricId>(999)},
      {MetricId::kComputeUtilizationRatio}, {MetricId::kMemoryUtilizationRatio}};
  MetricResult out[14];
  auto q = Query(gpu, req, 14, out);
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
  if (mig_permission) {
    t.Expect(out[0].status == MetricStatus::kPermissionDenied && memory_calls == 0,
             "MIG query permission denied");
    return t.ExitCode();
  }
  if (mig_unsupported) {
    t.Expect(out[0].status == MetricStatus::kSuccess, "non-MIG physical device");
    return t.ExitCode();
  }
  t.Expect(init_calls == 1 && memory_calls == 1 && utilization_calls == 1 && name_calls == 0, "batch call reuse");
  if (bad_memory) {
    t.Expect(out[0].status == MetricStatus::kQueryFailed && out[1].status == MetricStatus::kQueryFailed &&
             out[2].status == MetricStatus::kQueryFailed && out[3].status == MetricStatus::kSuccess,
             "invalid memory values fail independently of other metrics");
    return t.ExitCode();
  }
  if (bad_utilization) {
    t.Expect(out[3].status == MetricStatus::kQueryFailed && out[12].status == MetricStatus::kQueryFailed,
             "invalid compute utilization");
    t.Expect(out[13].status == MetricStatus::kSuccess && out[13].double_value == 0.75,
             "memory utilization remains available");
    return t.ExitCode();
  }
  t.Expect(out[0].uint64_value == 1000 && out[1].uint64_value == 1000, "memory");
  t.Expect(out[2].status == MetricStatus::kSuccess && out[2].double_value == 0, "zero used ratio");
  t.Expect(out[3].status == MetricStatus::kSuccess && out[3].double_value == 0, "zero activity");
  t.Expect(out[4].double_value == 0.75, "activity conversion");
  t.Expect(out[12].status == MetricStatus::kSuccess && out[12].double_value == 0.0 &&
           out[13].status == MetricStatus::kSuccess && out[13].double_value == 0.75 &&
           out[12].observation_time_ns == out[13].observation_time_ns, "generic utilization and shared sample");
  t.Expect(out[0].observation_time_ns == out[1].observation_time_ns && out[0].observation_time_ns != 0, "shared timestamp");
  t.Expect(out[0].hardware_sample_time_ns == 0 && out[0].sampling_window_ns == 0, "unknown sample time");
  t.Expect(out[6].status == MetricStatus::kPermissionDenied && out[7].status == MetricStatus::kQueryFailed, "partial failure");
  if (power_limit_available)
    t.Expect(out[8].status == MetricStatus::kSuccess && out[8].double_value == 250.0,
             "power management limit in watts");
  else
    t.Expect(out[8].status == MetricStatus::kNotSupported, "missing optional symbol");
  t.Expect(out[9].double_value == 123.456, "power conversion");
  if (pcie_missing) t.Expect(out[10].status == MetricStatus::kNotSupported, "missing PCIe symbol");
  else if (pcie_permission) t.Expect(out[10].status == MetricStatus::kPermissionDenied, "PCIe permission");
  else t.Expect(out[10].status == MetricStatus::kSuccess && out[10].uint64_value == (pcie_zero ? 0 : 42000) &&
                out[10].sampling_window_ns == 20000000, "PCIe unit, zero and window");
  MetricRequest bus_request{MetricId::kPciBusId};
  MetricResult bus_result{};
  t.Expect(Query(gpu, &bus_request, 1, &bus_result) == QueryStatus::kSuccess &&
           bus_result.status == MetricStatus::kSuccess &&
           std::strcmp(bus_result.string_value, "0000:00:00.0") == 0,
           "cached PCI bus ID");
  auto bus_time = bus_result.observation_time_ns;
  t.Expect(Query(gpu, &bus_request, 1, &bus_result) == QueryStatus::kSuccess &&
           bus_result.observation_time_ns == bus_time && bus_time != 0,
           "cached PCI observation time");
  t.Expect(properties_calls == 1 && bus_calls == 1 && handle_calls == 1,
           "cached mapping avoids repeated CUDA and NVML lookups");
  MetricRequest unknown[] = {{static_cast<MetricId>(0)}, {static_cast<MetricId>(32)},
                             {static_cast<MetricId>(std::numeric_limits<std::uint32_t>::max())}};
  MetricResult unknown_results[3]{};
  t.Expect(Query(gpu, unknown, 3, unknown_results) == QueryStatus::kSuccess &&
           unknown_results[0].status == MetricStatus::kNotSupported &&
           unknown_results[1].status == MetricStatus::kNotSupported &&
           unknown_results[2].status == MetricStatus::kNotSupported,
           "metric ID boundaries");
  MetricRequest planned[] = {{MetricId::kComputeUnitActiveRatio},
      {MetricId::kMemoryControllerActiveRatio}};
  MetricResult planned_results[2]{};
  t.Expect(Query(gpu, planned, 2, planned_results) == QueryStatus::kSuccess &&
           planned_results[0].status == MetricStatus::kNotImplemented &&
           planned_results[1].status == MetricStatus::kNotImplemented,
           "unimplemented metrics have explicit status");
  MetricRequest rates[] = {{MetricId::kPcieRxThroughput}, {MetricId::kPcieRxBandwidthRatio},
                           {MetricId::kPcieRxThroughput}, {MetricId::kPcieTxBandwidthRatio}};
  MetricResult rate_results[4]{};
  auto before_rx = pcie_rx_calls.load(), before_tx = pcie_tx_calls.load();
  t.Expect(Query(gpu, rates, 4, rate_results) == QueryStatus::kSuccess, "PCIe batch query");
  if (pcie_missing) {
    t.Expect(rate_results[0].status == MetricStatus::kNotSupported && rate_results[1].status == MetricStatus::kNotSupported, "PCIe missing symbol");
  } else {
    t.Expect(rate_results[0].status == MetricStatus::kSuccess && rate_results[0].uint64_value == (pcie_zero ? 0 : 84000) &&
             pcie_rx_calls == before_rx + 1 && pcie_tx_calls == before_tx + 1, "PCIe RX and TX call reuse");
    if (pcie_permission) t.Expect(rate_results[3].status == MetricStatus::kPermissionDenied, "TX permission independent of RX");
    if (link_symbols_missing || link_generation > 5)
      t.Expect(rate_results[1].status == MetricStatus::kNotSupported, "PCIe ratio requires known capacity");
    else if (link_permission)
      t.Expect(rate_results[1].status == MetricStatus::kPermissionDenied, "PCIe ratio capacity permission");
    else if (link_width == 0)
      t.Expect(rate_results[1].status == MetricStatus::kQueryFailed, "PCIe ratio invalid capacity");
    if (!link_symbols_missing && !link_permission && link_generation <= 5 && link_width != 0)
      t.Expect(rate_results[1].status == MetricStatus::kSuccess &&
               rate_results[1].double_value == (pcie_zero ? 0.0 : 84000.0 /
                   (link_generation == 1 ? 4000000000.0 : link_generation == 2 ? 8000000000.0 :
                    link_generation == 3 ? 15753846153.0 : link_generation == 4 ? 31507692307.0 : 63015384615.0)),
               "PCIe ratio and valid zero");
  }
  link_gen_calls = 0;
  link_width_calls = 0;
  MetricRequest links[] = {{MetricId::kPcieLinkGeneration}, {MetricId::kPcieLinkWidth},
                           {MetricId::kPcieLinkPayloadCapacity}, {MetricId::kPcieLinkGeneration}};
  MetricResult link_results[4]{};
  t.Expect(Query(gpu, links, 4, link_results) == QueryStatus::kSuccess, "PCIe link query");
  if (link_symbols_missing) {
    t.Expect(link_results[0].status == MetricStatus::kNotSupported &&
             link_results[1].status == MetricStatus::kNotSupported &&
             link_results[2].status == MetricStatus::kNotSupported,
             "missing PCIe link symbols");
  } else if (link_permission) {
    t.Expect(link_results[0].status == MetricStatus::kPermissionDenied &&
             link_results[1].status == MetricStatus::kSuccess &&
             link_results[2].status == MetricStatus::kPermissionDenied,
             "PCIe generation failure is independent");
  } else {
    t.Expect(link_results[0].status == MetricStatus::kSuccess &&
             link_results[0].uint64_value == link_generation &&
             link_results[1].uint64_value == link_width &&
             link_gen_calls == 1 && link_width_calls == 1,
             "PCIe link values and batch reuse");
    if (mode == "link-gen6")
      t.Expect(link_results[2].status == MetricStatus::kNotSupported, "unsupported PCIe encoding");
    else if (mode == "link-zero")
      t.Expect(link_results[2].status == MetricStatus::kQueryFailed, "zero PCIe width");
    else if (link_generation >= 1 && link_generation <= 5) {
      constexpr std::uint64_t expected[] = {0, 4000000000ULL, 8000000000ULL,
          15753846153ULL, 31507692307ULL, 63015384615ULL};
      t.Expect(link_results[2].status == MetricStatus::kSuccess &&
               link_results[2].uint64_value == expected[link_generation],
               "PCIe encoded capacity");
    }
  }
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
