#include <infini/rt/telemetry.h>
#include <cuda_runtime_api.h>
#include <rocm_smi.h>
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace infini::rt;
using namespace infini::rt::telemetry;
namespace {
const char* mode = "";
int total_calls = 0, used_calls = 0, pcie_calls = 0;
bool Is(const char* s) { return std::strcmp(mode, s) == 0; }
rsmi_status_t Init(uint64_t) { return RSMI_STATUS_SUCCESS; }
rsmi_status_t Count(uint32_t* n) { *n = 2; return RSMI_STATUS_SUCCESS; }
rsmi_status_t PciId(uint32_t i, uint64_t* id) {
  *id = static_cast<uint64_t>(i ? 0x41 : 0x42) << 8;
  if (Is("partition") && i == 1) *id |= 0x10000000ULL;
  if (Is("duplicate") && i == 0) *id = 0x4100;
  if (Is("unmapped")) *id += 0x1000;
  return RSMI_STATUS_SUCCESS;
}
#ifdef INFINI_RT_RSMI_HAS_MEMORY_TOTAL
rsmi_status_t Total(uint32_t i, rsmi_memory_type_t, uint64_t* v) { ++total_calls; assert(i == 1); *v = 1000; return RSMI_STATUS_SUCCESS; }
#endif
#ifdef INFINI_RT_RSMI_HAS_MEMORY_USAGE
rsmi_status_t Used(uint32_t, rsmi_memory_type_t, uint64_t* v) { ++used_calls; *v = Is("bad-memory") ? 1001 : 0; return RSMI_STATUS_SUCCESS; }
#endif
#ifdef INFINI_RT_RSMI_HAS_COMPUTE
rsmi_status_t Compute(uint32_t, uint32_t* v) { *v = Is("bad-util") ? 101 : 0; return RSMI_STATUS_SUCCESS; }
#endif
#ifdef INFINI_RT_RSMI_HAS_MEMORY_BUSY
rsmi_status_t MemoryBusy(uint32_t, uint32_t* v) { *v = 75; return RSMI_STATUS_SUCCESS; }
#endif
#ifdef INFINI_RT_RSMI_HAS_POWER
rsmi_status_t Power(uint32_t, uint32_t, uint64_t* v) { *v = 2500000; return Is("denied") ? RSMI_STATUS_PERMISSION : RSMI_STATUS_SUCCESS; }
#endif
#ifdef INFINI_RT_RSMI_HAS_POWER_CAP
rsmi_status_t PowerCap(uint32_t, uint32_t, uint64_t* v) { *v = 300000000; return RSMI_STATUS_SUCCESS; }
#endif
#ifdef INFINI_RT_RSMI_HAS_TEMPERATURE
rsmi_status_t Temperature(uint32_t, uint32_t, rsmi_temperature_metric_t, int64_t* v) {
  *v = Is("bad-temperature") ? -1000 : 42000; return RSMI_STATUS_SUCCESS;
}
#endif
#ifdef INFINI_RT_RSMI_HAS_CLOCK
rsmi_status_t Clock(uint32_t, rsmi_clk_type_t type, rsmi_frequencies_t* f) {
  f->num_supported = 1; f->current = Is("bad-clock") ? 1 : 0;
  f->frequency[0] = type == RSMI_CLK_TYPE_SYS ? 1500000000 : 1000000000; return RSMI_STATUS_SUCCESS;
}
#endif
#ifdef INFINI_RT_RSMI_HAS_PCIE
rsmi_status_t Pcie(uint32_t, rsmi_pcie_bandwidth_t* p) {
  ++pcie_calls; p->transfer_rate.num_supported = 2; p->transfer_rate.current = Is("bad-pcie") ? 2 : 1;
  p->transfer_rate.frequency[1] = 16000000000ULL; p->lanes[1] = 16; return RSMI_STATUS_SUCCESS;
}
#endif
}
cudaError_t cudaGetDeviceCount(int* p) { *p = 2; return cudaSuccess; }
cudaError_t cudaDeviceGetPCIBusId(char* p, int n, int i) { std::snprintf(p, n, "0000:%02x:00.0", i == 0 || Is("duplicate-runtime") ? 0x41 : 0x42); return cudaSuccess; }
void* dlopen(const char*, int) { return Is("missing-library") ? nullptr : reinterpret_cast<void*>(1); }
void* dlsym(void*, const char* name) {
#define S(symbol, fn) if (std::strcmp(name, symbol) == 0) return reinterpret_cast<void*>(&fn)
  S("rsmi_init", Init); S("rsmi_num_monitor_devices", Count); S("rsmi_dev_pci_id_get", PciId);
#ifdef INFINI_RT_RSMI_HAS_MEMORY_TOTAL
  S("rsmi_dev_memory_total_get", Total);
#endif
#ifdef INFINI_RT_RSMI_HAS_MEMORY_USAGE
  S("rsmi_dev_memory_usage_get", Used);
#endif
#ifdef INFINI_RT_RSMI_HAS_COMPUTE
  if (!Is("missing-compute")) { S("rsmi_dev_busy_percent_get", Compute); }
#endif
#ifdef INFINI_RT_RSMI_HAS_MEMORY_BUSY
  S("rsmi_dev_memory_busy_percent_get", MemoryBusy);
#endif
#ifdef INFINI_RT_RSMI_HAS_POWER
  S("rsmi_dev_power_ave_get", Power);
#endif
#ifdef INFINI_RT_RSMI_HAS_POWER_CAP
  S("rsmi_dev_power_cap_get", PowerCap);
#endif
#ifdef INFINI_RT_RSMI_HAS_TEMPERATURE
  S("rsmi_dev_temp_metric_get", Temperature);
#endif
#ifdef INFINI_RT_RSMI_HAS_CLOCK
  S("rsmi_dev_gpu_clk_freq_get", Clock);
#endif
#ifdef INFINI_RT_RSMI_HAS_PCIE
  S("rsmi_dev_pci_bandwidth_get", Pcie);
#endif
#undef S
  return nullptr;
}
int main(int argc, char** argv) {
  if (argc > 1) mode = argv[1];
  MetricRequest req[] = {{MetricId::kMemoryTotal}, {MetricId::kMemoryFree}, {MetricId::kMemoryUsedRatio},
      {MetricId::kComputeUtilizationRatio}, {MetricId::kMemoryUtilizationRatio}, {MetricId::kPowerUsage},
      {MetricId::kPcieLinkGeneration}, {MetricId::kPcieLinkWidth}, {MetricId::kPcieLinkPayloadCapacity},
      {MetricId::kMemoryTotal}, {MetricId::kCoreClock}, {MetricId::kMemoryClock},
      {MetricId::kChipTemperature}, {MetricId::kPowerLimit}};
  MetricResult out[14]{};
  assert(Query(Device{Device::Type::kHygon, 2}, req, 14, out) == QueryStatus::kInvalidDevice);
  assert(Query(Device{Device::Type::kHygon, 0}, req, 14, out) == QueryStatus::kSuccess);
#ifndef INFINI_RT_HYGON_WHOLE_DEVICE_CONFIRMED
  assert(out[0].status == MetricStatus::kDeviceUnmappable); return 0;
#endif
  if (Is("missing-library")) { assert(out[0].status == MetricStatus::kLibraryUnavailable); return 0; }
  if (Is("partition") || Is("duplicate") || Is("duplicate-runtime") || Is("unmapped")) { assert(out[0].status == MetricStatus::kDeviceUnmappable); return 0; }
#ifdef INFINI_RT_RSMI_HAS_MEMORY_TOTAL
  assert(total_calls == 1 && out[0].status == MetricStatus::kSuccess && out[0].uint64_value == 1000);
  assert(out[9].observation_time_ns == out[0].observation_time_ns);
#ifdef INFINI_RT_RSMI_HAS_MEMORY_USAGE
  assert(used_calls == 1);
  if (Is("bad-memory")) assert(out[1].status == MetricStatus::kQueryFailed && out[2].status == MetricStatus::kQueryFailed);
  else assert(out[1].uint64_value == 1000 && out[2].status == MetricStatus::kSuccess && out[2].double_value == 0);
#endif
#endif
#ifdef INFINI_RT_RSMI_HAS_COMPUTE
  if (Is("missing-compute")) assert(out[3].status == MetricStatus::kNotSupported);
  else if (Is("bad-util")) assert(out[3].status == MetricStatus::kQueryFailed);
  else assert(out[3].status == MetricStatus::kSuccess && out[3].double_value == 0);
#endif
#ifdef INFINI_RT_RSMI_HAS_MEMORY_BUSY
  assert(out[4].status == MetricStatus::kSuccess && out[4].double_value == 0.75);
#endif
#ifdef INFINI_RT_RSMI_HAS_POWER
  if (Is("denied")) assert(out[5].status == MetricStatus::kPermissionDenied);
  else assert(out[5].status == MetricStatus::kSuccess && out[5].double_value == 2.5);
#endif
#ifdef INFINI_RT_RSMI_HAS_PCIE
  assert(pcie_calls == 1);
  if (Is("bad-pcie")) assert(out[6].status == MetricStatus::kQueryFailed);
  else assert(out[6].uint64_value == 4 && out[7].uint64_value == 16 && out[8].uint64_value == 31507692307ULL);
#endif
#ifdef INFINI_RT_RSMI_HAS_CLOCK
  if (Is("bad-clock")) assert(out[10].status == MetricStatus::kQueryFailed && out[11].status == MetricStatus::kQueryFailed);
  else assert(out[10].status == MetricStatus::kSuccess && out[10].uint64_value == 1500 && out[11].uint64_value == 1000);
#endif
#ifdef INFINI_RT_RSMI_HAS_TEMPERATURE
  if (Is("bad-temperature")) assert(out[12].status == MetricStatus::kQueryFailed);
  else assert(out[12].status == MetricStatus::kSuccess && out[12].uint64_value == 42);
#endif
#ifdef INFINI_RT_RSMI_HAS_POWER_CAP
  assert(out[13].status == MetricStatus::kSuccess && out[13].double_value == 300.0);
#endif
  return 0;
}
