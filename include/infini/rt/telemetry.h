#ifndef INFINI_RT_TELEMETRY_H_
#define INFINI_RT_TELEMETRY_H_

#include <cstddef>
#include <cstdint>
#include <infini/rt/detail/device.h>

namespace infini::rt::telemetry {

// V1 enum values and structures are ABI-frozen. Add metric IDs without changing
// existing values; use new types and a new entry point for layout changes.
enum class MetricId : std::uint32_t {
  kDeviceName = 1, kDeviceUuid = 2, kPciBusId = 3,
  kMemoryTotal = 4, kMemoryFree = 5, kMemoryUsedRatio = 6,
  kComputeActiveRatio = 7, kMemoryActiveRatio = 8, kCoreClock = 9,
  kMemoryClock = 10, kPcieTxThroughput = 11, kPcieRxThroughput = 12,
  kPowerUsage = 13, kChipTemperature = 14, kPowerLimit = 15,
  kPcieLinkGeneration = 16, kPcieLinkWidth = 17,
  kPcieLinkPayloadCapacity = 18,
  kComputeUnitActiveRatio = 19, kComputeUnitOccupancyRatio = 20,
  kTensorActiveRatio = 21, kMemoryControllerActiveRatio = 22,
  kMemoryBandwidthUtilRatio = 23, kMemoryReadThroughput = 24,
  kMemoryWriteThroughput = 25, kPcieTxBandwidthRatio = 26,
  kPcieRxBandwidthRatio = 27, kNvlinkTxThroughput = 28,
  kNvlinkRxThroughput = 29,
  // Vendor-reported device or principal compute-engine utilization, 0–1.
  // The engine and sampling semantics are backend-specific; this is not
  // occupancy, achieved FLOPS, or a measure of remaining compute capacity.
  kComputeUtilizationRatio = 30,
  // Vendor-reported memory-access activity/resource utilization, 0–1.
  // Never use this for memory capacity consumption or inferred byte throughput.
  kMemoryUtilizationRatio = 31,
};
enum class QueryStatus : std::uint32_t {
  kSuccess = 0, kInvalidArgument = 1, kInvalidDevice = 2, kError = 3,
};
enum class MetricStatus : std::uint32_t {
  kSuccess = 0, kNotSupported = 1, kBackendNotEnabled = 2,
  kLibraryUnavailable = 3, kNotImplemented = 4, kPermissionDenied = 5,
  kQueryFailed = 6, kDeviceUnmappable = 7,
};
enum class ValueType : std::uint32_t { kNone = 0, kUint64 = 1, kDouble = 2, kString = 3 };

struct MetricRequest { MetricId id; };
struct MetricResult {
  MetricId id{};
  MetricStatus status{MetricStatus::kQueryFailed};
  ValueType type{ValueType::kNone};
  std::uint64_t uint64_value{};
  double double_value{};
  char string_value[128]{};
  // UTC Unix nanoseconds, recorded by software after the underlying call.
  // A zero value means unknown. Hardware sample and window are not inferred;
  // sampling_window_ns may be set when the vendor documents the window.
  std::uint64_t observation_time_ns{};
  std::uint64_t hardware_sample_time_ns{};
  std::uint64_t sampling_window_ns{};
  // Raw backend error when available, zero otherwise.
  std::int32_t backend_error{};
};

// Empty requests accept null arrays. All results are initialized if both
// arrays are non-null. A successful Query can contain failed metric results.
QueryStatus Query(const Device& device, const MetricRequest* requests,
                  std::size_t count, MetricResult* results);

}  // namespace infini::rt::telemetry
#endif
