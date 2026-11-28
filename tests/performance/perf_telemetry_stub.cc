#include <infini/rt/telemetry.h>

namespace infini::rt::telemetry {
QueryStatus Query(const Device& device, const MetricRequest* requests,
                  std::size_t count, MetricResult* results) {
  if (device.index() < 0 || device.index() > 1) return QueryStatus::kInvalidDevice;
  for (std::size_t i = 0; i < count; ++i) {
    results[i] = MetricResult{};
    results[i].id = requests[i].id;
    results[i].status = MetricStatus::kSuccess;
  }
  return QueryStatus::kSuccess;
}
}  // namespace infini::rt::telemetry
