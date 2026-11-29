#include <infini/rt.h>
#include <infini/rt/telemetry.h>
#include <acl/acl.h>
#include <dcmi_interface_api.h>

#include <cstring>
#include <limits>
#include <string>

using namespace infini::rt;
using namespace infini::rt::telemetry;
namespace infini::rt::runtime {
Error GetDeviceCount(Device::Type, int* count) { *count = 2; return kSuccess; }
}
namespace {
std::string mode;
int init_count = 0, temperature_count = 0, power_count = 0, hbm_count = 0;
int Init() { ++init_count; return 0; }
int Logic(std::int32_t user, std::int32_t* logic) { *logic = user + 10; return 0; }
int Card(int* card, int* chip, unsigned int logic) {
  *card = 3; *chip = static_cast<int>(logic) - 10; return 0;
}
int Reverse(int* logic, int, int chip) { *logic = chip + (mode == "mismatch" ? 11 : 10); return 0; }
int Temperature(int, int, int* value) {
  ++temperature_count; *value = 55; return mode == "tempfail" ? -7 : 0;
}
int Power(int, int, int* value) { ++power_count; *value = 1234; return 0; }
int Utilization(int, int, int type, unsigned* value) {
  if (type == 13) *value = mode == "bad_util" ? 101 : 0;
  else if (type == 6) *value = 25;
  else if (type == 10) *value = 50;
  else return -1;
  return 0;
}
int Frequency(int, int, dcmi_freq_type type, unsigned* value) { if (type != TEST_FREQ_AICORE) return -1; *value = 900; return 0; }
int Hbm(int, int, dcmi_hbm_info* info) {
  ++hbm_count; info->memory_size = 100; info->memory_usage = 97; info->freq = 800;
  if (mode == "hbm_zero") info->memory_size = 0;
  if (mode == "hbm_overused") info->memory_usage = 101;
  if (mode == "hbm_overflow") { info->memory_size = std::numeric_limits<std::uint64_t>::max(); info->memory_usage = 0; }
  if (mode == "hbm_full") info->memory_usage = info->memory_size;
  return mode == "hbm_failure" ? -7 : 0;
}
int Chip(int, int, dcmi_chip_info* info) { std::memcpy(info->chip_name, "Ascend", 7); return 0; }
int Pcie(int, int, dcmi_pcie_info_all* info) { info->domain = 0; info->bdf_busid = 0x41; return 0; }
}
void* dlopen(const char*, int) { return mode == "missing" ? nullptr : reinterpret_cast<void*>(1); }
int dlclose(void*) { return 0; }
void* dlsym(void*, const char* name) {
#define SYMBOL(symbol, function) if (std::strcmp(name, symbol) == 0) return reinterpret_cast<void*>(&function)
  SYMBOL("aclrtGetLogicDevIdByUserDevId", Logic);
  SYMBOL("dcmi_init", Init);
  SYMBOL("dcmi_get_card_id_device_id_from_logicid", Card);
  SYMBOL("dcmi_get_device_logic_id", Reverse);
  SYMBOL("dcmi_get_device_temperature", Temperature);
  if (mode != "missing_power") { SYMBOL("dcmi_get_device_power_info", Power); }
  SYMBOL("dcmi_get_device_utilization_rate", Utilization);
  SYMBOL("dcmi_get_device_frequency", Frequency);
  if (mode != "missing_hbm") { SYMBOL("dcmi_get_device_hbm_info", Hbm); }
  SYMBOL("dcmi_get_device_chip_info", Chip);
  SYMBOL("dcmi_get_device_pcie_info_v2", Pcie);
#undef SYMBOL
  return nullptr;
}
int main(int argc, char** argv) {
  if (argc > 1) mode = argv[1];
  MetricRequest requests[] = {{MetricId::kPowerUsage}, {MetricId::kChipTemperature},
                              {MetricId::kPowerUsage}, {MetricId::kMemoryReadThroughput}};
  MetricResult results[4]{};
  if (Query(Device{Device::Type::kAscend, 1}, requests, 4, results) != QueryStatus::kSuccess) return 1;
  if (mode == "scope") return results[0].status == MetricStatus::kDeviceUnmappable && power_count == 0 ? 0 : 13;
  if (results[3].status != MetricStatus::kNotImplemented) return 2;
  if (mode == "missing") return results[0].status == MetricStatus::kLibraryUnavailable ? 0 : 3;
  if (mode == "mismatch")
    return results[0].status == MetricStatus::kDeviceUnmappable && temperature_count == 0 ? 0 : 4;
  if (mode == "missing_power")
    return results[0].status == MetricStatus::kNotSupported && results[1].status == MetricStatus::kSuccess ? 0 : 5;
  if (mode == "tempfail")
    return results[1].status == MetricStatus::kQueryFailed && results[1].backend_error == -7 &&
           results[0].status == MetricStatus::kSuccess ? 0 : 6;
  if (results[0].status != MetricStatus::kSuccess || results[0].double_value != 123.4 ||
      results[1].uint64_value != 55 || power_count != 1 || temperature_count != 1 || init_count != 1 ||
      !results[0].observation_time_ns || results[0].hardware_sample_time_ns || results[0].sampling_window_ns)
    return 7;
  MetricRequest extra[] = {{MetricId::kComputeUtilizationRatio}, {MetricId::kMemoryUsedRatio},
      {MetricId::kMemoryClock}, {MetricId::kDeviceName}, {MetricId::kPciBusId}, {MetricId::kCoreClock},
      {MetricId::kMemoryUtilizationRatio}, {MetricId::kMemoryTotal}, {MetricId::kMemoryFree},
      {MetricId::kMemoryFree}};
  MetricResult extra_results[10]{};
  if (Query(Device{Device::Type::kAscend, 1}, extra, 10, extra_results) != QueryStatus::kSuccess) return 9;
  if (mode == "bandwidth_scope") return extra_results[6].status == MetricStatus::kDeviceUnmappable &&
      extra_results[1].status == MetricStatus::kSuccess ? 0 : 14;
  if (mode == "bad_util") return extra_results[0].status == MetricStatus::kQueryFailed && extra_results[1].status == MetricStatus::kSuccess ? 0 : 10;
  if (mode == "missing_hbm") return extra_results[2].status == MetricStatus::kNotSupported &&
      extra_results[7].status == MetricStatus::kNotSupported && extra_results[1].status == MetricStatus::kSuccess ? 0 : 11;
  if (mode == "hbm_zero" || mode == "hbm_overused" || mode == "hbm_overflow")
    return extra_results[7].status == MetricStatus::kQueryFailed && extra_results[8].status == MetricStatus::kQueryFailed &&
           extra_results[2].status == MetricStatus::kSuccess && hbm_count == 1 ? 0 : 15;
  if (mode == "hbm_failure") return extra_results[7].status == MetricStatus::kQueryFailed &&
      extra_results[8].backend_error == -7 && extra_results[0].status == MetricStatus::kSuccess && hbm_count == 1 ? 0 : 16;
  if (mode == "hbm_full") return extra_results[8].status == MetricStatus::kSuccess && extra_results[8].uint64_value == 0 && hbm_count == 1 ? 0 : 17;
  if (extra_results[7].status != MetricStatus::kSuccess || extra_results[7].uint64_value != 100ULL * 1024 * 1024 ||
      extra_results[8].status != MetricStatus::kSuccess || extra_results[8].uint64_value != 3ULL * 1024 * 1024 ||
      extra_results[9].uint64_value != extra_results[8].uint64_value ||
      extra_results[2].observation_time_ns != extra_results[7].observation_time_ns ||
      extra_results[7].observation_time_ns != extra_results[8].observation_time_ns) return 18;
  if (extra_results[0].status != MetricStatus::kSuccess || extra_results[0].double_value != 0 ||
      extra_results[1].double_value != 0.25 || extra_results[2].uint64_value != 800 || hbm_count != 1 ||
      std::strcmp(extra_results[3].string_value, "Ascend") || std::strcmp(extra_results[4].string_value, "0000:41:00.0") ||
      extra_results[5].status != MetricStatus::kSuccess || extra_results[5].uint64_value != 900 ||
      extra_results[6].status != MetricStatus::kSuccess || extra_results[6].double_value != 0.5) return 12;
  if (Query(Device{Device::Type::kAscend, 2}, requests, 4, results) != QueryStatus::kInvalidDevice) return 8;
  return 0;
}
