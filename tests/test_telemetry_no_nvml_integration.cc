#include <infini/rt.h>
#include <infini/rt/telemetry.h>

#include <cstdio>

int main() {
  namespace rt = infini::rt;
  namespace telemetry = infini::rt::telemetry;
  int count = 0;
  if (rt::runtime::GetDeviceCount(rt::Device::Type::kNvidia, &count) !=
          rt::runtime::kSuccess ||
      count == 0) {
    std::puts("SKIP: no accessible NVIDIA device");
    return 0;
  }
  const telemetry::MetricRequest request{telemetry::MetricId::kDeviceName};
  telemetry::MetricResult result{};
  if (telemetry::Query(rt::Device{rt::Device::Type::kNvidia, 0}, &request, 1,
                       &result) != telemetry::QueryStatus::kSuccess ||
      result.status != telemetry::MetricStatus::kLibraryUnavailable) {
    std::fputs("Disabled NVML backend did not report library unavailable\n", stderr);
    return 1;
  }
  return 0;
}
