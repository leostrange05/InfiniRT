#include "nvml_probe_common.h"
#include <algorithm>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
  if (argc != 2) { std::fprintf(stderr, "Usage: %s GPU-UUID\n", argv[0]); return 2; }
  NvmlProbe nvml;
  if (!nvml.open(argv[1])) return 1;
  auto query = nvml.symbol<decltype(&nvmlDeviceGetSamples)>("nvmlDeviceGetSamples");
  if (!query) { std::fprintf(stderr, "nvmlDeviceGetSamples symbol missing\n"); return 1; }
  const nvmlSamplingType_t types[] = {NVML_GPU_UTILIZATION_SAMPLES, NVML_MEMORY_UTILIZATION_SAMPLES, NVML_TOTAL_POWER_SAMPLES};
  const char* names[] = {"gpu_util", "memory_util", "total_power"};
  unsigned long long last[3]{};
  for (int round = 0; round < 6; ++round) {
    for (int i = 0; i < 3; ++i) {
      nvmlValueType_t value_type{};
      unsigned int count = 0;
      auto before = std::chrono::steady_clock::now();
      auto status = query(nvml.device, types[i], last[i], &value_type, &count, nullptr);
      // Avoid large allocations and avoid silently discarding samples.
      if (status != NVML_SUCCESS || count == 0 || count > 4096) {
        std::printf("round=%d metric=%s count_query_status=%d(%s) available=%u previous_ts_us=%llu observed_unix_us=%lld\n",
                    round, names[i], int(status), nvml.describe(status), count, last[i], ProbeUnixUs());
        continue;
      }
      std::vector<nvmlSample_t> samples(count);
      status = query(nvml.device, types[i], last[i], &value_type, &count, samples.data());
      auto after = std::chrono::steady_clock::now();
      std::printf("round=%d metric=%s status=%d(%s) count=%u type=%d observed_unix_us=%lld call_us=%lld\n",
          round, names[i], int(status), nvml.describe(status), count, int(value_type), ProbeUnixUs(),
          static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(after - before).count()));
      if (status != NVML_SUCCESS || count > samples.size()) continue;
      std::sort(samples.begin(), samples.begin() + count, [](const auto& a, const auto& b) { return a.timeStamp < b.timeStamp; });
      for (unsigned int j = 0; j < count; ++j) {
        const auto& sample = samples[j];
        std::printf("  cpu_sample_timestamp_us=%llu", sample.timeStamp);
        if (last[i] && sample.timeStamp > last[i]) std::printf(" previous_delta_us=%llu", sample.timeStamp - last[i]);
        if (value_type == NVML_VALUE_TYPE_UNSIGNED_INT) std::printf(" raw_unsigned_int=%u", sample.sampleValue.uiVal);
        else std::printf(" value=unexpected_type");
        std::printf("\n");
        if (sample.timeStamp > last[i]) last[i] = sample.timeStamp;
      }
    }
    if (round != 5) std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  std::puts("NVML sample timestamps are CPU timestamps; time origin and hardware window are not assumed.");
  return 0;
}
