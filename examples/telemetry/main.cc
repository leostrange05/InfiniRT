#include <infini/rt/telemetry.h>
#ifdef WITH_NVIDIA
#include <cuda_runtime_api.h>
#endif
#include <array>
#include <atomic>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

using namespace infini::rt;
using namespace infini::rt::telemetry;
struct Description { MetricId id; const char* name; const char* unit; };
constexpr Description metrics[] = {
  {MetricId::kDeviceName,"DeviceName",""}, {MetricId::kDeviceUuid,"DeviceUuid",""},
  {MetricId::kPciBusId,"PciBusId",""}, {MetricId::kMemoryTotal,"MemoryTotal","B"},
  {MetricId::kMemoryFree,"MemoryFree","B"}, {MetricId::kMemoryUsedRatio,"MemoryUsedRatio","ratio"},
  {MetricId::kComputeActiveRatio,"ComputeActiveRatio","ratio"}, {MetricId::kMemoryActiveRatio,"MemoryActiveRatio","ratio"},
  {MetricId::kComputeUtilizationRatio,"ComputeUtilizationRatio","ratio"},
  {MetricId::kMemoryUtilizationRatio,"MemoryUtilizationRatio","ratio"},
  {MetricId::kCoreClock,"CoreClock","MHz"}, {MetricId::kMemoryClock,"MemoryClock","MHz"},
  {MetricId::kPcieTxThroughput,"PcieTxThroughput","B/s"}, {MetricId::kPcieRxThroughput,"PcieRxThroughput","B/s"},
  {MetricId::kPcieTxBandwidthRatio,"PcieTxBandwidthRatio","ratio"},
  {MetricId::kPcieRxBandwidthRatio,"PcieRxBandwidthRatio","ratio"},
  {MetricId::kPcieLinkGeneration,"PcieLinkGeneration","generation"},
  {MetricId::kPcieLinkWidth,"PcieLinkWidth","lanes"},
  {MetricId::kPcieLinkPayloadCapacity,"PcieLinkPayloadCapacity","B/s"},
  {MetricId::kPowerUsage,"PowerUsage","W"}, {MetricId::kChipTemperature,"ChipTemperature","C"},
  {MetricId::kPowerLimit,"PowerLimit","W"}
};
const char* StatusName(MetricStatus s) {
  switch (s) {
    case MetricStatus::kSuccess: return "success";
    case MetricStatus::kNotSupported: return "not-supported";
    case MetricStatus::kBackendNotEnabled: return "backend-not-enabled";
    case MetricStatus::kLibraryUnavailable: return "library-unavailable";
    case MetricStatus::kNotImplemented: return "not-implemented";
    case MetricStatus::kPermissionDenied: return "permission-denied";
    case MetricStatus::kQueryFailed: return "query-failed";
    case MetricStatus::kDeviceUnmappable: return "device-unmappable";
  }
  return "unknown";
}
int main(int argc, char** argv) {
  const int index = argc > 1 ? std::atoi(argv[1]) : 0;
  bool threaded = false;
  Device::Type type = Device::Type::kNvidia;
  std::string backend = "nvidia";
  for (int i = 2; i < argc; ++i) {
    const std::string arg(argv[i]);
    if (arg == "--threads") threaded = true;
    else if (arg == "--backend=moore") { type = Device::Type::kMoore; backend = "moore"; }
    else if (arg == "--backend=metax") { type = Device::Type::kMetax; backend = "metax"; }
    else if (arg == "--backend=iluvatar") { type = Device::Type::kIluvatar; backend = "iluvatar"; }
    else if (arg == "--backend=ascend") { type = Device::Type::kAscend; backend = "ascend"; }
    else if (arg != "--backend=nvidia") { std::cerr << "Unknown option: " << arg << '\n'; return 1; }
  }
  std::array<MetricRequest, std::size(metrics)> requests{};
  std::array<MetricResult, std::size(metrics)> results{};
  for (std::size_t i = 0; i < requests.size(); ++i) requests[i].id = metrics[i].id;
#ifdef WITH_NVIDIA
  int before = -1, after = -1;
  const auto before_status = cudaGetDevice(&before);
#endif
  const Device device{type, index};
  const auto status = Query(device, requests.data(), requests.size(), results.data());
#ifdef WITH_NVIDIA
  const auto after_status = cudaGetDevice(&after);
  std::cout << "CUDA current device before=" << before << " after=" << after << '\n';
  if (before_status != cudaSuccess || after_status != cudaSuccess || before != after) return 2;
#endif
  std::cout << backend << " logical device " << index << " query-status=" << static_cast<int>(status) << '\n';
  if (status != QueryStatus::kSuccess) return 1;
  for (std::size_t i = 0; i < results.size(); ++i) {
    const auto& r = results[i];
    std::cout << metrics[i].name << ": " << StatusName(r.status);
    if (r.status == MetricStatus::kSuccess) {
      if (r.type == ValueType::kUint64) std::cout << " " << r.uint64_value;
      else if (r.type == ValueType::kDouble) std::cout << " " << r.double_value;
      else if (r.type == ValueType::kString) std::cout << " " << r.string_value;
      std::cout << " " << metrics[i].unit;
    }
    std::cout << " observation_ns=" << r.observation_time_ns
              << " hardware_ns=" << r.hardware_sample_time_ns
              << " window_ns=" << r.sampling_window_ns
              << " backend_error=" << r.backend_error << '\n';
  }
  if (threaded) {
    std::atomic<bool> ok{true};
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; ++i) threads.emplace_back([&] {
      std::array<MetricResult, std::size(metrics)> local{};
#ifdef WITH_NVIDIA
      int thread_before = -1, thread_after = -1;
      const auto thread_before_status = cudaGetDevice(&thread_before);
#endif
      for (int n = 0; n < 20; ++n)
        if (Query(device, requests.data(), requests.size(), local.data()) != QueryStatus::kSuccess ||
            local[0].status != MetricStatus::kSuccess) ok = false;
#ifdef WITH_NVIDIA
      const auto thread_after_status = cudaGetDevice(&thread_after);
      if (thread_before_status != cudaSuccess || thread_after_status != cudaSuccess ||
          thread_before != thread_after) ok = false;
#endif
    });
    for (auto& thread : threads) thread.join();
    std::cout << "concurrent queries: " << (ok ? "ok" : "failed") << '\n';
    if (!ok) return 3;
  }
}
