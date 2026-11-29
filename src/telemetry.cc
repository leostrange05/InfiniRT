#include <infini/rt/telemetry.h>
#include "telemetry/telemetry_backend.h"
#ifdef WITH_NVIDIA
#include <cuda_runtime_api.h>
#endif

namespace infini::rt::telemetry {
namespace {
bool Enabled(Device::Type type) {
  switch (type) {
#ifdef WITH_CPU
    case Device::Type::kCpu: return true;
#endif
#ifdef WITH_NVIDIA
    case Device::Type::kNvidia: return true;
#endif
#ifdef WITH_ASCEND
    case Device::Type::kAscend: return true;
#endif
#ifdef WITH_CAMBRICON
    case Device::Type::kCambricon: return true;
#endif
#ifdef WITH_METAX
    case Device::Type::kMetax: return true;
#endif
#ifdef WITH_MOORE
    case Device::Type::kMoore: return true;
#endif
#ifdef WITH_ILUVATAR
    case Device::Type::kIluvatar: return true;
#endif
#ifdef WITH_HYGON
    case Device::Type::kHygon: return true;
#endif
#ifdef WITH_THEAD
    case Device::Type::kThead: return true;
#endif
#ifdef WITH_MARS
    case Device::Type::kMars: return true;
#endif
    default: return false;
  }
}
bool Known(MetricId id) {
  switch (id) {
    case MetricId::kDeviceName: case MetricId::kDeviceUuid: case MetricId::kPciBusId:
    case MetricId::kMemoryTotal: case MetricId::kMemoryFree: case MetricId::kMemoryUsedRatio:
    case MetricId::kComputeActiveRatio: case MetricId::kMemoryActiveRatio:
    case MetricId::kCoreClock: case MetricId::kMemoryClock:
    case MetricId::kPcieTxThroughput: case MetricId::kPcieRxThroughput:
    case MetricId::kPowerUsage: case MetricId::kChipTemperature: case MetricId::kPowerLimit:
    case MetricId::kPcieLinkGeneration: case MetricId::kPcieLinkWidth:
    case MetricId::kPcieLinkPayloadCapacity:
    case MetricId::kComputeUnitActiveRatio: case MetricId::kComputeUnitOccupancyRatio:
    case MetricId::kTensorActiveRatio: case MetricId::kMemoryControllerActiveRatio:
    case MetricId::kMemoryBandwidthUtilRatio: case MetricId::kMemoryReadThroughput:
    case MetricId::kMemoryWriteThroughput: case MetricId::kPcieTxBandwidthRatio:
    case MetricId::kPcieRxBandwidthRatio: case MetricId::kNvlinkTxThroughput:
    case MetricId::kNvlinkRxThroughput: case MetricId::kComputeUtilizationRatio:
    case MetricId::kMemoryUtilizationRatio: return true;
  }
  return false;
}
bool Deferred(MetricId id) {
  switch (id) {
    case MetricId::kComputeUnitActiveRatio: case MetricId::kComputeUnitOccupancyRatio:
    case MetricId::kTensorActiveRatio: case MetricId::kMemoryControllerActiveRatio:
    case MetricId::kMemoryBandwidthUtilRatio: case MetricId::kMemoryReadThroughput:
    case MetricId::kMemoryWriteThroughput: case MetricId::kNvlinkTxThroughput:
    case MetricId::kNvlinkRxThroughput: return true;
    default: return false;
  }
}
bool VendorCandidate(Device::Type type, MetricId id) {
  switch (id) {
    case MetricId::kDeviceName: case MetricId::kDeviceUuid: case MetricId::kPciBusId:
    case MetricId::kMemoryTotal: case MetricId::kMemoryFree: case MetricId::kMemoryUsedRatio:
    case MetricId::kCoreClock: case MetricId::kMemoryClock: case MetricId::kPowerUsage:
    case MetricId::kChipTemperature: case MetricId::kPcieLinkGeneration:
    case MetricId::kPcieLinkWidth: case MetricId::kPcieLinkPayloadCapacity:
    case MetricId::kComputeUtilizationRatio:
      return type == Device::Type::kMoore || type == Device::Type::kMetax || type == Device::Type::kIluvatar;
    case MetricId::kMemoryUtilizationRatio: return type == Device::Type::kIluvatar;
    case MetricId::kPcieTxThroughput: case MetricId::kPcieRxThroughput:
    case MetricId::kPcieTxBandwidthRatio: case MetricId::kPcieRxBandwidthRatio:
      return type == Device::Type::kIluvatar || type == Device::Type::kMetax;
    default: return false;
  }
}
}  // namespace

QueryStatus Query(const Device& device, const MetricRequest* requests,
                  std::size_t count, MetricResult* results) {
  if (count && (!requests || !results)) {
    if (results && !requests)
      for (std::size_t i = 0; i < count; ++i) results[i] = MetricResult{};
    return QueryStatus::kInvalidArgument;
  }
  for (std::size_t i = 0; i < count; ++i) {
    results[i] = MetricResult{};
    results[i].id = requests[i].id;
    if (!Known(requests[i].id)) results[i].status = MetricStatus::kNotSupported;
  }
  const auto type = static_cast<int>(device.type());
  if (type < 0 || type >= static_cast<int>(Device::Type::kCount) || device.index() < 0 ||
      (device.type() == Device::Type::kCpu && device.index() != 0))
    return QueryStatus::kInvalidDevice;
  if (!count) return QueryStatus::kSuccess;
  if (!Enabled(device.type())) {
    for (std::size_t i = 0; i < count; ++i)
      if (Known(requests[i].id)) results[i].status = MetricStatus::kBackendNotEnabled;
    return QueryStatus::kSuccess;
  }
  if (device.type() == Device::Type::kCpu) {
    for (std::size_t i = 0; i < count; ++i)
      if (Known(requests[i].id)) results[i].status = MetricStatus::kNotSupported;
    return QueryStatus::kSuccess;
  }
#ifdef WITH_ASCEND
  if (device.type() == Device::Type::kAscend) {
    for (std::size_t i = 0; i < count; ++i) {
      if (!Known(requests[i].id)) continue;
      if (requests[i].id == MetricId::kPowerUsage || requests[i].id == MetricId::kChipTemperature ||
          requests[i].id == MetricId::kComputeUtilizationRatio || requests[i].id == MetricId::kMemoryUsedRatio ||
          requests[i].id == MetricId::kMemoryTotal || requests[i].id == MetricId::kMemoryFree ||
          requests[i].id == MetricId::kMemoryUtilizationRatio ||
          requests[i].id == MetricId::kMemoryClock || requests[i].id == MetricId::kCoreClock || requests[i].id == MetricId::kDeviceName ||
          requests[i].id == MetricId::kPciBusId) {
#if defined(INFINI_RT_HAS_ASCEND_DCMI)
        results[i].status = MetricStatus::kQueryFailed;
#elif defined(INFINI_RT_HAS_ASCEND_DCMI_HEADER)
        results[i].status = MetricStatus::kNotImplemented;
#else
        results[i].status = MetricStatus::kLibraryUnavailable;
#endif
      } else results[i].status = MetricStatus::kNotImplemented;
    }
#ifdef INFINI_RT_HAS_ASCEND_DCMI
    return detail::QueryAscend(device, requests, count, results);
#else
    return QueryStatus::kSuccess;
#endif
  }
#endif
  if (device.type() == Device::Type::kMoore) {
    for (std::size_t i = 0; i < count; ++i)
      if (Known(requests[i].id)) results[i].status = MetricStatus::kNotImplemented;
#ifdef INFINI_RT_HAS_MTML
    return detail::QueryMoore(device, requests, count, results);
#else
    for (std::size_t i = 0; i < count; ++i)
      if (VendorCandidate(device.type(), requests[i].id))
        results[i].status = MetricStatus::kLibraryUnavailable;
    return QueryStatus::kSuccess;
#endif
  }
  if (device.type() == Device::Type::kIluvatar) {
    for (std::size_t i = 0; i < count; ++i)
      if (Known(requests[i].id)) results[i].status = MetricStatus::kNotImplemented;
#ifdef INFINI_RT_HAS_IXML
    return detail::QueryIluvatar(device, requests, count, results);
#else
    for (std::size_t i = 0; i < count; ++i)
      if (VendorCandidate(device.type(), requests[i].id))
        results[i].status = MetricStatus::kLibraryUnavailable;
    return QueryStatus::kSuccess;
#endif
  }
  if (device.type() == Device::Type::kMetax) {
    for (std::size_t i = 0; i < count; ++i)
      if (Known(requests[i].id)) results[i].status = MetricStatus::kNotImplemented;
#ifdef INFINI_RT_HAS_MXSML
    return detail::QueryMetax(device, requests, count, results);
#else
    for (std::size_t i = 0; i < count; ++i)
      if (VendorCandidate(device.type(), requests[i].id))
        results[i].status = MetricStatus::kLibraryUnavailable;
    return QueryStatus::kSuccess;
#endif
  }
  if (device.type() == Device::Type::kNvidia) {
#ifdef WITH_NVIDIA
    int device_count = 0;
    if (cudaGetDeviceCount(&device_count) != cudaSuccess) return QueryStatus::kError;
    if (device.index() >= device_count) return QueryStatus::kInvalidDevice;
#endif
    for (std::size_t i = 0; i < count; ++i)
      if (Deferred(requests[i].id)) results[i].status = MetricStatus::kNotImplemented;
#ifdef INFINI_RT_HAS_NVML
    return detail::QueryNvidia(device, requests, count, results);
#else
    for (std::size_t i = 0; i < count; ++i)
      if (Known(requests[i].id) && !Deferred(requests[i].id))
        results[i].status = MetricStatus::kLibraryUnavailable;
    return QueryStatus::kSuccess;
#endif
  }
  for (std::size_t i = 0; i < count; ++i)
    if (Known(requests[i].id)) results[i].status = MetricStatus::kNotImplemented;
  return QueryStatus::kSuccess;
}
}  // namespace infini::rt::telemetry
