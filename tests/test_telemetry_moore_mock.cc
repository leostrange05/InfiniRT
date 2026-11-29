#include <infini/rt/telemetry.h>
#include <musa_runtime.h>
#if __has_include(<mtml.h>)
#include <mtml.h>
#else
#include <mtml_2.2.0.h>
#endif
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

using namespace infini::rt;
using namespace infini::rt::telemetry;
namespace {
bool mismatch = false, missing = false, virtual_device = false, mpc_enabled = false, mpc_unknown = false, bad_memory = false, bad_link = false, bad_util = false, missing_util = false;
int memory_inits = 0;
const char* kUuid = "00010203-0405-0607-0809-0a0b0c0d0e0f";
MtmlReturn Init(MtmlLibrary** p) { *p = reinterpret_cast<MtmlLibrary*>(1); return MTML_SUCCESS; }
MtmlReturn ByUuid(const MtmlLibrary*, const char* s, MtmlDevice** p) {
  assert(std::strcmp(s, kUuid) == 0); *p = reinterpret_cast<MtmlDevice*>(1); return MTML_SUCCESS;
}
MtmlReturn Uuid(const MtmlDevice*, char* p, unsigned n) { std::snprintf(p, n, "%s", kUuid); return MTML_SUCCESS; }
MtmlReturn Active(const MtmlDevice*, unsigned* p) { *p = virtual_device ? 1 : 0; return MTML_SUCCESS; }
MtmlReturn Mpc(const MtmlDevice*, MtmlMpcMode* p) {
  if (mpc_unknown) return MTML_ERROR_NOT_SUPPORTED;
  *p = mpc_enabled ? MTML_DEVICE_MPC_ENABLE : MTML_DEVICE_MPC_DISABLE; return MTML_SUCCESS;
}
MtmlReturn Pci(const MtmlDevice*, MtmlPciInfo* p) {
  std::snprintf(p->sbdf, sizeof(p->sbdf), "%s", mismatch ? "0000:42:00.0" : "0000:41:00.0");
  p->pciCurGen = 4; p->pciCurWidth = bad_link ? 0 : 16; return MTML_SUCCESS;
}
MtmlReturn MemInit(const MtmlDevice*, MtmlMemory** p) {
  ++memory_inits; *p = reinterpret_cast<MtmlMemory*>(1); return MTML_SUCCESS;
}
MtmlReturn GpuInit(const MtmlDevice*, MtmlGpu** p) { *p = reinterpret_cast<MtmlGpu*>(1); return MTML_SUCCESS; }
MtmlReturn Util(const MtmlGpu*, unsigned* p) { *p = bad_util ? 101 : 0; return MTML_SUCCESS; }
MtmlReturn Total(const MtmlMemory*, unsigned long long* p) { *p = bad_memory ? 0 : 1024; return MTML_SUCCESS; }
MtmlReturn Used(const MtmlMemory*, unsigned long long* p) { *p = 0; return MTML_SUCCESS; }
MtmlReturn Power(const MtmlDevice*, unsigned* p) { *p = 1500; return MTML_SUCCESS; }
}  // namespace
musaError_t musaGetDeviceCount(int* p) { *p = 2; return musaSuccess; }
musaError_t musaDeviceGetUuid(musaUuid_t* p, int) { for (int i = 0; i < 16; ++i) p->bytes[i] = static_cast<char>(i); return musaSuccess; }
musaError_t musaDeviceGetPCIBusId(char* p, int n, int) { std::snprintf(p, n, "0000:41:00.0"); return musaSuccess; }
void* dlopen(const char*, int) { return missing ? nullptr : reinterpret_cast<void*>(1); }
void* dlsym(void*, const char* s) {
#define SYMBOL(name, fn) if (std::strcmp(s, name) == 0) return reinterpret_cast<void*>(&fn)
  SYMBOL("mtmlLibraryInit", Init); SYMBOL("mtmlLibraryInitDeviceByUuid", ByUuid);
  SYMBOL("mtmlDeviceGetUUID", Uuid); SYMBOL("mtmlDeviceGetPciInfo", Pci);
  SYMBOL("mtmlDeviceCountActiveVirtDevices", Active); SYMBOL("mtmlDeviceGetMpcMode", Mpc);
  SYMBOL("mtmlDeviceInitGpu", GpuInit);
  if (!missing_util) { SYMBOL("mtmlGpuGetUtilization", Util); }
  SYMBOL("mtmlDeviceInitMemory", MemInit); SYMBOL("mtmlMemoryGetTotal", Total);
  SYMBOL("mtmlMemoryGetUsed", Used); SYMBOL("mtmlDeviceGetPowerUsage", Power);
#undef SYMBOL
  return nullptr;
}
int main(int argc, char** argv) {
  mismatch = argc > 1 && std::strcmp(argv[1], "mismatch") == 0;
  missing = argc > 1 && std::strcmp(argv[1], "missing") == 0;
  virtual_device = argc > 1 && std::strcmp(argv[1], "virtual") == 0;
  mpc_enabled = argc > 1 && std::strcmp(argv[1], "mpc") == 0;
  mpc_unknown = argc > 1 && std::strcmp(argv[1], "mpc-unknown") == 0;
  bad_memory = argc > 1 && std::strcmp(argv[1], "bad-memory") == 0;
  bad_link = argc > 1 && std::strcmp(argv[1], "bad-link") == 0;
  bad_util = argc > 1 && std::strcmp(argv[1], "bad-util") == 0;
  missing_util = argc > 1 && std::strcmp(argv[1], "missing-util") == 0;
  MetricRequest req[] = {{MetricId::kMemoryTotal}, {MetricId::kMemoryFree},
      {MetricId::kMemoryUsedRatio}, {MetricId::kPowerUsage}, {MetricId::kDeviceName},
      {MetricId::kPcieLinkPayloadCapacity}, {MetricId::kComputeUtilizationRatio}};
  MetricResult out[7]{};
  Device d{Device::Type::kMoore, 0};
  assert(Query(d, req, 7, out) == QueryStatus::kSuccess);
  if (missing) { assert(out[0].status == MetricStatus::kLibraryUnavailable); return 0; }
  if (mismatch || virtual_device || mpc_enabled || mpc_unknown) { assert(out[0].status == MetricStatus::kDeviceUnmappable); return 0; }
  if (bad_memory) { assert(out[0].status == MetricStatus::kQueryFailed && out[1].status == MetricStatus::kQueryFailed); return 0; }
  if (bad_link) { assert(out[5].status == MetricStatus::kNotSupported); return 0; }
  const auto& util_out = out[6];
#ifdef INFINI_RT_MTML_HAS_UTILIZATION
  if (bad_util) { assert(util_out.status == MetricStatus::kQueryFailed && out[0].status == MetricStatus::kSuccess); return 0; }
  if (missing_util) { assert(util_out.status == MetricStatus::kNotSupported && out[0].status == MetricStatus::kSuccess); return 0; }
  assert(util_out.status == MetricStatus::kSuccess && util_out.double_value == 0.0);
#else
  assert(util_out.status == MetricStatus::kNotSupported);
#endif
  assert(out[0].status == MetricStatus::kSuccess && out[0].uint64_value == 1024);
  assert(out[1].status == MetricStatus::kSuccess && out[1].uint64_value == 1024);
  assert(out[2].status == MetricStatus::kSuccess && out[2].double_value == 0.0);
  assert(out[3].status == MetricStatus::kSuccess && out[3].double_value == 1.5);
  assert(out[4].status == MetricStatus::kNotSupported);
  assert(out[5].status == MetricStatus::kSuccess && out[5].uint64_value == 31507692307ULL);
  assert(Query(d, req, 7, out) == QueryStatus::kSuccess && memory_inits == 1);
  MetricRequest unknown{static_cast<MetricId>(32)}; MetricResult unknown_out{};
  assert(Query(d, &unknown, 1, &unknown_out) == QueryStatus::kSuccess && unknown_out.status == MetricStatus::kNotSupported);
  std::vector<std::thread> threads;
  for (int n = 0; n < 4; ++n) threads.emplace_back([&] {
    for (int i = 0; i < 20; ++i) {
      MetricResult local[7]{};
      assert(Query(d, req, 7, local) == QueryStatus::kSuccess);
      assert(local[0].status == MetricStatus::kSuccess && local[0].uint64_value == 1024);
    }
  });
  for (auto& thread : threads) thread.join();
  assert(memory_inits == 1);
  assert(Query(Device{Device::Type::kMoore, 2}, req, 7, out) == QueryStatus::kInvalidDevice);
}
