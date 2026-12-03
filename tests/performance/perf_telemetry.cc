#include <infini/rt/telemetry.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <vector>

namespace rt = infini::rt;
namespace tel = infini::rt::telemetry;
using Clock = std::chrono::steady_clock;

struct Measurement {
  tel::QueryStatus query;
  tel::MetricStatus metric;
  double microseconds;
};

Measurement Measure(int device, const tel::MetricRequest* requests, std::size_t count) {
  std::array<tel::MetricResult, 9> results{};
  const auto start = Clock::now();
  auto status = tel::Query(rt::Device{rt::Device::Type::kNvidia, device},
                           requests, count, results.data());
  const auto end = Clock::now();
  auto metric = tel::MetricStatus::kSuccess;
  for (std::size_t i = 0; i < count; ++i)
    if (results[i].status != tel::MetricStatus::kSuccess) { metric = results[i].status; break; }
  return {status, metric, std::chrono::duration<double, std::micro>(end - start).count()};
}

bool Ok(const Measurement& m) {
  return m.query == tel::QueryStatus::kSuccess && m.metric == tel::MetricStatus::kSuccess;
}
void Error(const char* name, const Measurement& m) {
  std::cerr << name << ": query_status=" << static_cast<int>(m.query)
            << " metric_status=" << static_cast<int>(m.metric) << '\n';
}
void Report(const char* name, std::vector<double> times) {
  std::sort(times.begin(), times.end());
  auto percentile = [&](double p) { return times[static_cast<std::size_t>(std::ceil(p * times.size())) - 1]; };
  std::cout << name << " count=" << times.size() << " p50_us=" << percentile(.50)
            << " p95_us=" << percentile(.95) << " p99_us=" << percentile(.99) << '\n';
}
int main(int argc, char** argv) {
  char* end = nullptr;
  long iterations = argc > 1 ? std::strtol(argv[1], &end, 10) : 30;
  if ((argc > 1 && (!argv[1][0] || !end || *end)) ||
      iterations < 1 || iterations > 1000 || argc > 2) {
    std::cerr << "Usage: perf_telemetry [iterations 1..1000; default 30]\n"; return 2;
  }
  const tel::MetricRequest single[] = {{tel::MetricId::kMemoryFree}};
  const tel::MetricRequest batch[] = {
      {tel::MetricId::kMemoryTotal}, {tel::MetricId::kMemoryFree},
      {tel::MetricId::kMemoryUsedRatio}, {tel::MetricId::kComputeUtilizationRatio},
      {tel::MetricId::kMemoryUtilizationRatio}, {tel::MetricId::kCoreClock},
      {tel::MetricId::kMemoryClock}, {tel::MetricId::kPowerUsage},
      {tel::MetricId::kChipTemperature}};
  std::cout << std::fixed << std::setprecision(2);
  auto first = Measure(0, single, 1);  // No CUDA or telemetry calls precede this.
  if (!Ok(first)) { Error("first_query_device_0", first); return 1; }
  std::cout << "first_query_device_0_us=" << first.microseconds << '\n';
  auto first1 = Measure(1, single, 1);
  bool has_second = Ok(first1);
  if (has_second)
    std::cout << "first_query_device_1_warm_process_us=" << first1.microseconds << '\n';
  else if (first1.query == tel::QueryStatus::kInvalidDevice)
    std::cout << "dual_device=skipped (fewer than two visible devices)\n";
  else { Error("first_query_device_1", first1); return 1; }

  for (int i = 0; i < 3; ++i) {
    auto warm = Measure(0, batch, std::size(batch));
    if (!Ok(warm)) { Error("warmup", warm); return 1; }
    if (has_second) {
      auto warm_second = Measure(1, batch, std::size(batch));
      if (!Ok(warm_second)) { Error("warmup_device_1", warm_second); return 1; }
    }
  }
  std::vector<double> singles, batches, dual;
  singles.reserve(iterations); batches.reserve(iterations); dual.reserve(iterations);
  for (long i = 0; i < iterations; ++i) {
    auto s = Measure(0, single, 1); auto b = Measure(0, batch, std::size(batch));
    if (!Ok(s)) { Error("single", s); return 1; }
    if (!Ok(b)) { Error("batch", b); return 1; }
    singles.push_back(s.microseconds); batches.push_back(b.microseconds);
    if (has_second) {
      const auto start = Clock::now();
      auto a = Measure(0, batch, std::size(batch));
      auto c = Measure(1, batch, std::size(batch));
      const auto end = Clock::now();
      if (!Ok(a)) { Error("dual_device_0", a); return 1; }
      if (!Ok(c)) { Error("dual_device_1", c); return 1; }
      dual.push_back(std::chrono::duration<double, std::micro>(end - start).count());
    }
  }
  Report("single_device_0", singles); Report("batch_device_0", batches);
  if (has_second) Report("dual_device_sequential_batch", dual);
}
