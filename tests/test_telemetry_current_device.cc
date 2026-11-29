#include <infini/rt.h>
#include <infini/rt/telemetry.h>

#include <cstdio>

namespace rt = infini::rt;
namespace runtime = infini::rt::runtime;
namespace telemetry = infini::rt::telemetry;
#ifndef INFINI_RT_TELEMETRY_DEVICE_TYPE
#define INFINI_RT_TELEMETRY_DEVICE_TYPE rt::Device::Type::kNvidia
#endif

int main() {
  const auto previous_type = rt::runtime_device_type();
  rt::set_runtime_device_type(INFINI_RT_TELEMETRY_DEVICE_TYPE);
  struct Restore {
    rt::Device::Type type;
    int index = 0;
    bool have_index = false;
    ~Restore() {
      if (have_index) runtime::SetDevice(index);
      rt::set_runtime_device_type(type);
    }
  } restore{previous_type};

  int count = 0;
  if (runtime::GetDeviceCount(&count) != runtime::kSuccess || count < 2) {
    std::puts("SKIP: two accessible devices are required");
    return 0;
  }
  if (runtime::GetDevice(&restore.index) != runtime::kSuccess) {
    std::fputs("Cannot read current device\n", stderr);
    return 1;
  }
  restore.have_index = true;
  if (runtime::SetDevice(1) != runtime::kSuccess) {
    std::fputs("Cannot select current device 1\n", stderr);
    return 1;
  }
  const telemetry::MetricRequest request{telemetry::MetricId::kDeviceName};
  telemetry::MetricResult result{};
  const auto status = telemetry::Query(rt::Device{INFINI_RT_TELEMETRY_DEVICE_TYPE, 0},
                                       &request, 1, &result);
  int current = -1;
  if (runtime::GetDevice(&current) != runtime::kSuccess || current != 1 ||
      status != telemetry::QueryStatus::kSuccess) {
    std::fputs("Query changed the current device or failed\n", stderr);
    return 1;
  }
  if (result.status == telemetry::MetricStatus::kLibraryUnavailable ||
      result.status == telemetry::MetricStatus::kDeviceUnmappable) {
    std::puts("SKIP: telemetry library or device mapping unavailable");
    return 0;
  }
  if (result.status != telemetry::MetricStatus::kSuccess) {
    std::fprintf(stderr, "Device-name query failed: status=%u error=%d\n",
                 static_cast<unsigned>(result.status), result.backend_error);
    return 1;
  }
  std::puts("Current device 1 preserved while querying device 0");
  return 0;
}
