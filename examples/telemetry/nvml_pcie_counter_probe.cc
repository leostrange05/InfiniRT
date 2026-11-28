#include "nvml_probe_common.h"
#include <cstdint>
#include <thread>

int main(int argc, char** argv) {
  if (argc != 2) { std::fprintf(stderr, "Usage: %s GPU-UUID\n", argv[0]); return 2; }
#if defined(NVML_FI_DEV_PCIE_COUNT_TX_BYTES) && defined(NVML_FI_DEV_PCIE_COUNT_RX_BYTES)
  NvmlProbe nvml;
  if (!nvml.open(argv[1])) return 1;
  auto query = nvml.symbol<decltype(&nvmlDeviceGetFieldValues)>("nvmlDeviceGetFieldValues");
  if (!query) { std::fprintf(stderr, "nvmlDeviceGetFieldValues symbol missing\n"); return 1; }
  unsigned long long previous[2]{};
  long long previous_timestamp[2]{};
  nvmlValueType_t previous_type[2]{};
  bool valid[2]{};
  const unsigned int ids[2] = {NVML_FI_DEV_PCIE_COUNT_TX_BYTES, NVML_FI_DEV_PCIE_COUNT_RX_BYTES};
  const char* names[2] = {"TX", "RX"};
  for (int round = 0; round < 6; ++round) {
    nvmlFieldValue_t fields[2]{};
    for (int i = 0; i < 2; ++i) fields[i].fieldId = ids[i];
    const auto before = std::chrono::steady_clock::now();
    auto status = query(nvml.device, 2, fields);
    const auto after = std::chrono::steady_clock::now();
    std::printf("round=%d query_status=%d(%s) observed_unix_us=%lld call_us=%lld\n", round, int(status), nvml.describe(status), ProbeUnixUs(),
        static_cast<long long>(std::chrono::duration_cast<std::chrono::microseconds>(after - before).count()));
    for (int i = 0; i < 2; ++i) {
      auto& f = fields[i];
      if (status != NVML_SUCCESS) { valid[i] = false; continue; }
      std::printf("  %s field=%u field_status=%d(%s)",
                  names[i], f.fieldId, int(f.nvmlReturn), nvml.describe(f.nvmlReturn));
      if (f.nvmlReturn != NVML_SUCCESS) {
        std::printf(" value=unavailable\n"); valid[i] = false; continue;
      }
      std::printf(" type=%d cpu_timestamp_us=%lld latency_us=%lld", int(f.valueType), f.timestamp, f.latencyUsec);
      unsigned long long value = 0;
      bool integer = true;
      if (integer) {
        switch (f.valueType) {
          case NVML_VALUE_TYPE_UNSIGNED_INT: value = f.value.uiVal; break;
          case NVML_VALUE_TYPE_UNSIGNED_LONG: value = f.value.ulVal; break;
          case NVML_VALUE_TYPE_UNSIGNED_LONG_LONG: value = f.value.ullVal; break;
          default: integer = false; break;
        }
      }
      if (integer) {
        std::printf(" counter_bytes=%llu", value);
        if (valid[i] && previous_type[i] == f.valueType && f.timestamp > previous_timestamp[i] && value >= previous[i])
          std::printf(" candidate_delta_bytes=%llu candidate_cpu_interval_us=%lld", value - previous[i], f.timestamp - previous_timestamp[i]);
        else if (valid[i] && value < previous[i]) std::printf(" decrease=wrap_or_reset");
        else std::printf(" candidate_delta=unavailable");
        valid[i] = f.timestamp > 0; previous[i] = value; previous_timestamp[i] = f.timestamp; previous_type[i] = f.valueType;
      } else {
        if (f.valueType == NVML_VALUE_TYPE_SIGNED_LONG_LONG) std::printf(" raw_signed=%lld", f.value.sllVal);
        else if (f.valueType == NVML_VALUE_TYPE_DOUBLE) std::printf(" raw_double=%g", f.value.dVal);
        else std::printf(" value=unexpected_type");
        valid[i] = false;
      }
      std::printf("\n");
    }
    if (round != 5) std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  std::puts("Candidate deltas are diagnostic only: wrap width, resets, source refresh and timestamp semantics require documentation.");
  return 0;
#else
  std::fprintf(stderr, "Installed NVML headers do not define the PCIe byte counter fields.\n");
  return 1;
#endif
}
