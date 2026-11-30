#ifndef INFINI_RT_TELEMETRY_CAPABILITIES_H_
#define INFINI_RT_TELEMETRY_CAPABILITIES_H_
#include <infini/rt/telemetry.h>
namespace infini::rt::telemetry::detail {
inline bool Known(MetricId id) {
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
inline bool Deferred(MetricId id) {
  switch (id) {
    case MetricId::kComputeUnitActiveRatio: case MetricId::kComputeUnitOccupancyRatio:
    case MetricId::kTensorActiveRatio: case MetricId::kMemoryControllerActiveRatio:
    case MetricId::kMemoryBandwidthUtilRatio: case MetricId::kMemoryReadThroughput:
    case MetricId::kMemoryWriteThroughput: case MetricId::kNvlinkTxThroughput:
    case MetricId::kNvlinkRxThroughput: return true;
    default: return false;
  }
}
inline bool VendorCandidate(Device::Type type, MetricId id) {
  if (type == Device::Type::kHygon) {
    switch (id) {
      case MetricId::kDeviceName: case MetricId::kPciBusId:
      case MetricId::kMemoryTotal: case MetricId::kMemoryFree: case MetricId::kMemoryUsedRatio:
      case MetricId::kComputeUtilizationRatio: case MetricId::kMemoryUtilizationRatio:
      case MetricId::kCoreClock: case MetricId::kMemoryClock: case MetricId::kPowerUsage:
      case MetricId::kPowerLimit: case MetricId::kChipTemperature:
      case MetricId::kPcieLinkGeneration: case MetricId::kPcieLinkWidth:
      case MetricId::kPcieLinkPayloadCapacity: return true;
      default: return false;
    }
  }
  if (type == Device::Type::kAscend) {
    switch (id) {
      case MetricId::kPowerUsage: case MetricId::kChipTemperature:
      case MetricId::kComputeUtilizationRatio: case MetricId::kMemoryUsedRatio:
      case MetricId::kMemoryTotal: case MetricId::kMemoryFree:
      case MetricId::kMemoryUtilizationRatio: case MetricId::kMemoryClock:
      case MetricId::kCoreClock: case MetricId::kDeviceName: case MetricId::kPciBusId: return true;
      default: return false;
    }
  }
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
}  // namespace infini::rt::telemetry::detail
#endif
