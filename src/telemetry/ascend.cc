#include "telemetry_backend.h"

#include <acl/acl.h>
#include <dcmi_interface_api.h>
#include <dlfcn.h>

#include <chrono>
#include <cstdint>
#include <infini/rt.h>

namespace infini::rt::telemetry::detail {
namespace {
std::uint64_t Now() {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count());
}
template <typename T> T Symbol(void* library, const char* name) {
  return reinterpret_cast<T>(dlsym(library, name));
}
struct Dcmi {
  void* library = nullptr;
  decltype(&aclrtGetLogicDevIdByUserDevId) acl_logic = nullptr;
  decltype(&dcmi_get_card_id_device_id_from_logicid) by_logic = nullptr;
  decltype(&dcmi_get_device_logic_id) logic_id = nullptr;
  decltype(&dcmi_get_device_temperature) temperature = nullptr;
  decltype(&dcmi_get_device_power_info) power = nullptr;
  MetricStatus status = MetricStatus::kLibraryUnavailable;
  int error = 0;
  Dcmi() {
    acl_logic = Symbol<decltype(acl_logic)>(RTLD_DEFAULT, "aclrtGetLogicDevIdByUserDevId");
    library = dlopen("libdcmi.so", RTLD_NOW | RTLD_LOCAL);
    if (!library) return;
    auto init = Symbol<decltype(&dcmi_init)>(library, "dcmi_init");
    by_logic = Symbol<decltype(by_logic)>(library, "dcmi_get_card_id_device_id_from_logicid");
    logic_id = Symbol<decltype(logic_id)>(library, "dcmi_get_device_logic_id");
    temperature = Symbol<decltype(temperature)>(library, "dcmi_get_device_temperature");
    power = Symbol<decltype(power)>(library, "dcmi_get_device_power_info");
    if (!init) return;
    error = init();
    status = error == 0 ? MetricStatus::kSuccess : MetricStatus::kQueryFailed;
  }
};
// Match the NVIDIA adapter's process lifetime: no teardown can race a Query.
Dcmi& Library() { static Dcmi* value = new Dcmi; return *value; }
void Fail(MetricResult* results, std::size_t count, MetricStatus status, int error) {
  for (std::size_t i = 0; i < count; ++i) if (results[i].status == MetricStatus::kQueryFailed) {
    results[i].status = status;
    results[i].backend_error = error;
  }
}
}  // namespace

QueryStatus QueryAscend(const Device& device, const MetricRequest* requests,
                        std::size_t count, MetricResult* results) {
  bool requested = false;
  for (std::size_t i = 0; i < count; ++i) requested |= results[i].status == MetricStatus::kQueryFailed;
  if (!requested) return QueryStatus::kSuccess;
  int device_count = 0;
  if (runtime::GetDeviceCount(Device::Type::kAscend, &device_count) != runtime::kSuccess)
    return QueryStatus::kError;
  if (device.index() >= device_count) return QueryStatus::kInvalidDevice;
  auto& dcmi = Library();
  if (dcmi.status != MetricStatus::kSuccess) {
    Fail(results, count, dcmi.status, dcmi.error); return QueryStatus::kSuccess;
  }
  if (!dcmi.acl_logic || !dcmi.by_logic || !dcmi.logic_id) {
    Fail(results, count, MetricStatus::kDeviceUnmappable, 0); return QueryStatus::kSuccess;
  }
  std::int32_t logic = -1;
  auto acl_status = dcmi.acl_logic(device.index(), &logic);
  if (acl_status != ACL_SUCCESS || logic < 0) {
    Fail(results, count, MetricStatus::kDeviceUnmappable, static_cast<int>(acl_status)); return QueryStatus::kSuccess;
  }
  int card = -1, chip = -1, verified_logic = -1;
  auto rc = dcmi.by_logic(&card, &chip, static_cast<unsigned>(logic));
  if (rc == 0 && card >= 0 && chip >= 0) rc = dcmi.logic_id(&verified_logic, card, chip);
  if (rc != 0 || card < 0 || chip < 0 || verified_logic != logic) {
    Fail(results, count, MetricStatus::kDeviceUnmappable, rc); return QueryStatus::kSuccess;
  }
  bool done[2]{};
  MetricResult values[2]{};
  for (std::size_t i = 0; i < count; ++i) {
    if (results[i].status != MetricStatus::kQueryFailed) continue;
    const bool is_power = requests[i].id == MetricId::kPowerUsage;
    const int index = is_power ? 0 : 1;
    if (!done[index]) {
      done[index] = true;
      auto& result = values[index];
      result.id = requests[i].id;
      const auto fn = is_power ? dcmi.power : dcmi.temperature;
      if (!fn) result.status = MetricStatus::kNotSupported;
      else {
        int value = 0;
        const int status = fn(card, chip, &value);
        result.observation_time_ns = Now();
        result.backend_error = status;
        if (status != 0 || value < 0) result.status = MetricStatus::kQueryFailed;
        else {
          result.status = MetricStatus::kSuccess;
          if (is_power) { result.type = ValueType::kDouble; result.double_value = value / 10.0; }
          else { result.type = ValueType::kUint64; result.uint64_value = static_cast<std::uint64_t>(value); }
        }
      }
    }
    results[i] = values[index];
  }
  return QueryStatus::kSuccess;
}
}  // namespace infini::rt::telemetry::detail
