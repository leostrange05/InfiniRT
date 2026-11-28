#include <infini/rt/telemetry.h>
#include "test_helper.h"
#include <cuda_runtime_api.h>
cudaError_t cudaGetDeviceCount(int* count) { *count = 2; return cudaSuccess; }
using namespace infini::rt;
using namespace infini::rt::telemetry;
int main() {
  test::TestContext t;
  MetricRequest request{MetricId::kDeviceName};
  MetricResult result{};
  t.Expect(Query(Device{Device::Type::kNvidia}, &request, 1, &result) == QueryStatus::kSuccess &&
      result.status == MetricStatus::kLibraryUnavailable, "missing NVML headers");
  t.Expect(Query(Device{Device::Type::kNvidia, 2}, &request, 1, &result) == QueryStatus::kInvalidDevice,
      "invalid device without NVML headers");
  request.id = MetricId::kComputeUnitActiveRatio;
  t.Expect(Query(Device{Device::Type::kNvidia}, &request, 1, &result) == QueryStatus::kSuccess &&
      result.status == MetricStatus::kNotImplemented, "deferred metric without NVML");
  request.id = MetricId::kPcieTxThroughput;
  t.Expect(Query(Device{Device::Type::kNvidia}, &request, 1, &result) == QueryStatus::kSuccess &&
      result.status == MetricStatus::kLibraryUnavailable, "PCIe unavailable without NVML");
  return t.ExitCode();
}
