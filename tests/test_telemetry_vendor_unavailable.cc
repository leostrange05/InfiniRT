#include <infini/rt/telemetry.h>
#include "test_helper.h"
using namespace infini::rt;
using namespace infini::rt::telemetry;
int main() {
  test::TestContext t;
  MetricRequest requests[] = {{MetricId::kDeviceName}, {MetricId::kComputeActiveRatio},
                              {MetricId::kPcieTxThroughput}, {static_cast<MetricId>(999)},
                              {MetricId::kComputeUtilizationRatio}, {MetricId::kMemoryUtilizationRatio}};
  MetricResult results[6]{};
  for (auto type : {Device::Type::kMoore, Device::Type::kMetax, Device::Type::kIluvatar}) {
    t.Expect(Query(Device{type, 0}, requests, 6, results) == QueryStatus::kSuccess, "fallback query");
    t.Expect(results[0].status == MetricStatus::kLibraryUnavailable, "SDK not available");
    t.Expect(results[1].status == MetricStatus::kNotImplemented, "unimplemented compute");
    t.Expect(results[2].status == (type == Device::Type::kIluvatar || type == Device::Type::kMetax ? MetricStatus::kLibraryUnavailable : MetricStatus::kNotImplemented), "throughput availability");
    t.Expect(results[3].status == MetricStatus::kNotSupported, "unknown metric");
    t.Expect(results[4].status == MetricStatus::kLibraryUnavailable, "compute SDK unavailable");
    t.Expect(results[5].status == (type == Device::Type::kIluvatar ? MetricStatus::kLibraryUnavailable : MetricStatus::kNotImplemented), "memory activity availability");
  }
  return t.ExitCode();
}
