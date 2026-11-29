#include "telemetry_backend.h"
#include "pcie_capacity.h"
#include <cuda_runtime_api.h>
#if __has_include(<ixml.h>)
#include <ixml.h>
#else
#include <api.h>
#endif
#include <dlfcn.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>

namespace infini::rt::telemetry::detail {
namespace {
std::uint64_t Now() {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count());
}
MetricStatus Status(nvmlReturn_t rc) {
  if (rc == NVML_SUCCESS) return MetricStatus::kSuccess;
  if (rc == NVML_ERROR_NOT_SUPPORTED || rc == NVML_ERROR_FUNCTION_NOT_FOUND) return MetricStatus::kNotSupported;
  if (rc == NVML_ERROR_NO_PERMISSION) return MetricStatus::kPermissionDenied;
  if (rc == NVML_ERROR_LIBRARY_NOT_FOUND) return MetricStatus::kLibraryUnavailable;
  return MetricStatus::kQueryFailed;
}
template <typename T> T Symbol(void* lib, const char* name) { return reinterpret_cast<T>(dlsym(lib, name)); }
struct Mapping { MetricStatus status{MetricStatus::kDeviceUnmappable}; nvmlDevice_t device{}; int error{}; char bus[32]{}; std::uint64_t bus_time{}; std::shared_ptr<std::mutex> query_mutex; };
struct Ixml {
  void* so{};
  MetricStatus status{MetricStatus::kLibraryUnavailable}; int error{};
  decltype(&nvmlInit_v2) init{};
  decltype(&nvmlDeviceGetHandleByPciBusId_v2) by_bus{};
  decltype(&nvmlDeviceGetUUID) uuid{};
  decltype(&nvmlDeviceGetName) name{};
  decltype(&nvmlDeviceGetMemoryInfo) memory{};
  decltype(&nvmlDeviceGetPowerUsage) power{};
  decltype(&nvmlDeviceGetTemperature) temperature{};
  decltype(&nvmlDeviceGetClockInfo) clock{};
  decltype(&nvmlDeviceGetCurrPcieLinkGeneration) generation{};
  decltype(&nvmlDeviceGetCurrPcieLinkWidth) width{};
  std::mutex mutex; std::map<int, Mapping> devices;
  Ixml() {
    so = dlopen("libixml.so", RTLD_NOW | RTLD_LOCAL);
    if (!so) return;
#define LOAD(x, n) x = Symbol<decltype(x)>(so, n)
    LOAD(init, "nvmlInit_v2"); LOAD(by_bus, "nvmlDeviceGetHandleByPciBusId_v2");
    LOAD(uuid, "nvmlDeviceGetUUID"); LOAD(name, "nvmlDeviceGetName");
    LOAD(memory, "nvmlDeviceGetMemoryInfo"); LOAD(power, "nvmlDeviceGetPowerUsage");
    LOAD(temperature, "nvmlDeviceGetTemperature"); LOAD(clock, "nvmlDeviceGetClockInfo");
    LOAD(generation, "nvmlDeviceGetCurrPcieLinkGeneration"); LOAD(width, "nvmlDeviceGetCurrPcieLinkWidth");
#undef LOAD
    if (!init) return;
    auto rc = init(); error = static_cast<int>(rc); status = Status(rc);
  }
};
Ixml& Library() { static Ixml* lib = new Ixml; return *lib; }
Mapping Map(Ixml& lib, int ordinal) {
  std::lock_guard<std::mutex> lock(lib.mutex);
  auto it = lib.devices.find(ordinal);
  if (it != lib.devices.end()) return it->second;
  Mapping map;
  if (!lib.by_bus || !lib.uuid) return map;
  cudaDeviceProp properties{};
  auto cuda = cudaGetDeviceProperties(&properties, ordinal);
  if (cuda == cudaSuccess) cuda = cudaDeviceGetPCIBusId(map.bus, sizeof(map.bus), ordinal);
  if (cuda != cudaSuccess) { map.error = static_cast<int>(cuda); return map; }
  map.bus_time = Now();
  auto rc = lib.by_bus(map.bus, &map.device);
  if (rc != NVML_SUCCESS) { map.status = Status(rc); map.error = static_cast<int>(rc); return map; }
  char actual[128]{};
  rc = lib.uuid(map.device, actual, sizeof(actual));
  if (rc != NVML_SUCCESS) { map.status = Status(rc); map.error = static_cast<int>(rc); return map; }
  const auto* b = reinterpret_cast<const unsigned char*>(properties.uuid.bytes);
  char expected[64]{};
  std::snprintf(expected, sizeof(expected), "GPU-%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
      b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
  if (std::strcmp(actual, expected) != 0) return map;
  map.status = MetricStatus::kSuccess;
  map.query_mutex = std::make_shared<std::mutex>();
  lib.devices.emplace(ordinal, map);
  return map;
}
bool Supported(MetricId id) {
  switch (id) {
    case MetricId::kDeviceName: case MetricId::kDeviceUuid: case MetricId::kPciBusId:
    case MetricId::kMemoryTotal: case MetricId::kMemoryFree: case MetricId::kMemoryUsedRatio:
    case MetricId::kCoreClock: case MetricId::kMemoryClock: case MetricId::kPowerUsage:
    case MetricId::kChipTemperature: case MetricId::kPcieLinkGeneration: case MetricId::kPcieLinkWidth:
    case MetricId::kPcieLinkPayloadCapacity:
      return true;
    default: return false;
  }
}
}  // namespace

QueryStatus QueryIluvatar(const Device& device, const MetricRequest* requests, std::size_t count, MetricResult* results) {
  int total = 0;
  if (cudaGetDeviceCount(&total) != cudaSuccess) return QueryStatus::kError;
  if (device.index() >= total) return QueryStatus::kInvalidDevice;
#ifndef INFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED
  // IXML's published binding does not expose a documented partition-mode
  // query. A shared device can report its parent's UUID, so fail closed until
  // the deployment has independently confirmed whole-device scope.
  for (std::size_t i = 0; i < count; ++i)
    if (Supported(requests[i].id)) results[i].status = MetricStatus::kDeviceUnmappable;
  return QueryStatus::kSuccess;
#endif
  bool wanted = false;
  for (std::size_t i = 0; i < count; ++i) wanted |= Supported(requests[i].id);
  if (!wanted) return QueryStatus::kSuccess;
  auto& lib = Library(); Mapping map;
  if (lib.status == MetricStatus::kSuccess) map = Map(lib, device.index());
  else { map.status = lib.status; map.error = lib.error; }
  if (map.status != MetricStatus::kSuccess) {
    for (std::size_t i = 0; i < count; ++i) if (Supported(requests[i].id)) {
      results[i].status = map.status; results[i].backend_error = map.error;
    }
    return QueryStatus::kSuccess;
  }
  // The binding does not establish same-handle concurrency guarantees for IXML.
  std::lock_guard<std::mutex> query_lock(*map.query_mutex);
  std::array<MetricResult, 30> cache{}; std::array<bool, 30> done{};
  bool memory_done = false; nvmlMemory_t memory{};
  nvmlReturn_t memory_status = NVML_ERROR_FUNCTION_NOT_FOUND; std::uint64_t memory_time = 0;
  bool gen_done = false, width_done = false; unsigned gen = 0, width = 0;
  nvmlReturn_t gen_status = NVML_ERROR_FUNCTION_NOT_FOUND, width_status = NVML_ERROR_FUNCTION_NOT_FOUND;
  std::uint64_t gen_time = 0, width_time = 0;
  for (std::size_t i = 0; i < count; ++i) {
    const auto id = requests[i].id;
    if (!Supported(id)) continue;
    const auto index = static_cast<unsigned>(id);
    if (index >= cache.size()) { results[i].status = MetricStatus::kNotSupported; continue; }
    auto& out = cache[index];
    if (!done[index]) {
      done[index] = true; out.id = id;
      auto rc = NVML_ERROR_FUNCTION_NOT_FOUND;
      unsigned value = 0; char text[128]{};
      if (id == MetricId::kPciBusId) { std::snprintf(text, sizeof(text), "%s", map.bus); rc = NVML_SUCCESS; }
      else if (id == MetricId::kDeviceName) rc = lib.name ? lib.name(map.device, text, sizeof(text)) : rc;
      else if (id == MetricId::kDeviceUuid) rc = lib.uuid ? lib.uuid(map.device, text, sizeof(text)) : rc;
      else if (id == MetricId::kMemoryTotal || id == MetricId::kMemoryFree || id == MetricId::kMemoryUsedRatio) {
        if (!memory_done) { memory_done = true; if (lib.memory) memory_status = lib.memory(map.device, &memory); memory_time = Now(); }
        rc = memory_status;
      }
      else if (id == MetricId::kPowerUsage) rc = lib.power ? lib.power(map.device, &value) : rc;
      else if (id == MetricId::kChipTemperature) rc = lib.temperature ? lib.temperature(map.device, NVML_TEMPERATURE_GPU, &value) : rc;
      else if (id == MetricId::kCoreClock || id == MetricId::kMemoryClock)
        rc = lib.clock ? lib.clock(map.device, id == MetricId::kCoreClock ? NVML_CLOCK_SM : NVML_CLOCK_MEM, &value) : rc;
      else if (id == MetricId::kPcieLinkGeneration || id == MetricId::kPcieLinkWidth || id == MetricId::kPcieLinkPayloadCapacity) {
        if (id != MetricId::kPcieLinkWidth && !gen_done) { gen_done = true; if (lib.generation) gen_status = lib.generation(map.device, &gen); gen_time = Now(); }
        if (id != MetricId::kPcieLinkGeneration && !width_done) { width_done = true; if (lib.width) width_status = lib.width(map.device, &width); width_time = Now(); }
        rc = id == MetricId::kPcieLinkWidth ? width_status : gen_status;
        if (id == MetricId::kPcieLinkPayloadCapacity && rc == NVML_SUCCESS) rc = width_status;
        value = id == MetricId::kPcieLinkGeneration ? gen : width;
      }
      out.status = Status(rc); out.backend_error = static_cast<int>(rc); out.observation_time_ns = Now();
      if (id == MetricId::kPciBusId) out.observation_time_ns = map.bus_time;
      if (id == MetricId::kMemoryTotal || id == MetricId::kMemoryFree || id == MetricId::kMemoryUsedRatio)
        out.observation_time_ns = memory_time;
      if (id == MetricId::kPcieLinkGeneration) out.observation_time_ns = gen_time;
      if (id == MetricId::kPcieLinkWidth) out.observation_time_ns = width_time;
      if (id == MetricId::kPcieLinkPayloadCapacity) out.observation_time_ns = gen_time > width_time ? gen_time : width_time;
      if (rc == NVML_SUCCESS) {
        if (((id == MetricId::kMemoryTotal || id == MetricId::kMemoryFree || id == MetricId::kMemoryUsedRatio) &&
             (memory.total == 0 || memory.free > memory.total)) ||
            (id == MetricId::kPcieLinkGeneration && gen == 0) ||
            (id == MetricId::kPcieLinkWidth && (width == 0 || width > 32))) {
          out.status = MetricStatus::kQueryFailed;
          results[i] = out;
          continue;
        }
        if (id == MetricId::kDeviceName || id == MetricId::kDeviceUuid || id == MetricId::kPciBusId) {
          out.type = ValueType::kString; std::snprintf(out.string_value, sizeof(out.string_value), "%s", text);
        } else if (id == MetricId::kMemoryUsedRatio) {
          if (memory.total == 0 || memory.free > memory.total) out.status = MetricStatus::kQueryFailed;
          else { out.type = ValueType::kDouble; out.double_value = double(memory.total - memory.free) / memory.total; }
        } else if (id == MetricId::kPcieLinkPayloadCapacity) {
          if (!PcieCapacity(gen, width, &out.uint64_value)) out.status = MetricStatus::kNotSupported;
          else out.type = ValueType::kUint64;
        } else if (id == MetricId::kPowerUsage) { out.type = ValueType::kDouble; out.double_value = value / 1000.0; }
        else { out.type = ValueType::kUint64; out.uint64_value = id == MetricId::kMemoryTotal ? memory.total : id == MetricId::kMemoryFree ? memory.free : value; }
      }
    }
    results[i] = out;
  }
  return QueryStatus::kSuccess;
}
}  // namespace infini::rt::telemetry::detail
