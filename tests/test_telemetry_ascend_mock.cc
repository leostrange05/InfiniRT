#include <infini/rt.h>
#include <infini/rt/telemetry.h>
#include <acl/acl.h>
#include <dcmi_interface_api.h>

#include <cstring>
#include <string>

using namespace infini::rt;
using namespace infini::rt::telemetry;
namespace infini::rt::runtime {
Error GetDeviceCount(Device::Type, int* count) { *count = 2; return kSuccess; }
}
namespace {
std::string mode;
int init_count = 0, temperature_count = 0, power_count = 0;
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
#undef SYMBOL
  return nullptr;
}
int main(int argc, char** argv) {
  if (argc > 1) mode = argv[1];
  MetricRequest requests[] = {{MetricId::kPowerUsage}, {MetricId::kChipTemperature},
                              {MetricId::kPowerUsage}, {MetricId::kMemoryFree}};
  MetricResult results[4]{};
  if (Query(Device{Device::Type::kAscend, 1}, requests, 4, results) != QueryStatus::kSuccess) return 1;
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
  if (Query(Device{Device::Type::kAscend, 2}, requests, 4, results) != QueryStatus::kInvalidDevice) return 8;
  return 0;
}
