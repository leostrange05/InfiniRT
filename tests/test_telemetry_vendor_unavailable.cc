#include <infini/rt/telemetry.h>
#include "test_helper.h"
using namespace infini::rt;
using namespace infini::rt::telemetry;
int main() {
  test::TestContext t;
  MetricRequest requests[] = {{MetricId::kDeviceName}, {MetricId::kComputeActiveRatio},
                              {MetricId::kPcieTxThroughput}, {static_cast<MetricId>(999)}};
  MetricResult results[4]{};
  for (auto type : {Device::Type::kMoore, Device::Type::kMetax, Device::Type::kIluvatar}) {
    t.Expect(Query(Device{type, 0}, requests, 4, results) == QueryStatus::kSuccess, "fallback query");
    t.Expect(results[0].status == MetricStatus::kLibraryUnavailable, "SDK not available");
    t.Expect(results[1].status == MetricStatus::kNotImplemented, "unimplemented compute");
    t.Expect(results[2].status == MetricStatus::kNotImplemented, "unimplemented throughput");
    t.Expect(results[3].status == MetricStatus::kNotSupported, "unknown metric");
  }
  return t.ExitCode();
}
