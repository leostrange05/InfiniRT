#include <infini/rt/telemetry.h>
#include <mcr/mc_runtime.h>
#include <MxSml.h>
#include <MxSmlExtension.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
using namespace infini::rt;
using namespace infini::rt::telemetry;
namespace {
bool virtual_device = false, missing = false, bad_memory = false, bad_link = false, bad_util = false, missing_util = false; int calls = 0;
bool missing_pcie = false, denied_pcie = false; int traffic_calls[2]{};
const char* uuid = "GPU-00010203-0405-0607-0809-0a0b0c0d0e0f";
mxSmlReturn_t Init() { return MXSML_Success; }
unsigned Count() { return 1; }
mxSmlReturn_t Info(unsigned, mxSmlDeviceInfo_t* p) {
  std::snprintf(p->uuid, sizeof(p->uuid), "%s", uuid);
  std::snprintf(p->bdfId, sizeof(p->bdfId), "0000:41:00.0");
  p->mode = virtual_device ? MXSML_Virtualization_Mode_Vf : MXSML_Virtualization_Mode_None;
  return MXSML_Success;
}
mxSmlReturn_t Pcie(unsigned, mxSmlPcieInfo_t* p) { p->speed=16.0f; p->width=bad_link ? 0 : 16; return MXSML_Success; }
mxSmlExReturn_t ExInit() { return MXSMLEX_SUCCESS; }
mxSmlExReturn_t ByUuid(char* s, mxSmlExDevice_t* p) { assert(std::strcmp(s, uuid) == 0); p->handle = reinterpret_cast<MxSmlExDevice*>(1); return MXSMLEX_SUCCESS; }
mxSmlExReturn_t Uuid(mxSmlExDevice_t, char* p, unsigned n) { std::snprintf(p, n, "%s", uuid); return MXSMLEX_SUCCESS; }
mxSmlExReturn_t Memory(mxSmlExDevice_t, mxSmlExMemory_t* p) { ++calls; p->total=bad_memory ? 0 : 1000; p->free=1000; return MXSMLEX_SUCCESS; }
mxSmlExReturn_t Power(mxSmlExDevice_t, unsigned* p) { *p=2500; return MXSMLEX_SUCCESS; }
#ifdef INFINI_RT_MXSML_HAS_UTILIZATION
mxSmlExReturn_t Util(mxSmlExDevice_t, mxSmlExUtilization_t* p) { p->gpu=bad_util ? 101 : 25; p->memory=99; return MXSMLEX_SUCCESS; }
#endif
#ifdef INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT
mxSmlExReturn_t Traffic(mxSmlExDevice_t, mxSmlExPcieUtilCounter_t direction, unsigned* p) {
  const unsigned i = direction == MXSMLEX_PCIE_UTIL_TX_BYTES ? 0 : 1;
  ++traffic_calls[i];
  if (denied_pcie && i == 0) return MXSMLEX_ERROR_NO_PERMISSION;
  *p = i == 0 ? 0 : 2000;
  return MXSMLEX_SUCCESS;
}
#endif
}
mcError_t mcGetDeviceCount(int* p) { *p=1; return mcSuccess; }
mcError_t mcGetDeviceProperties(mcDeviceProp_t* p, int) { for (int i=0;i<16;++i) p->uuid.bytes[i]=static_cast<char>(i); return mcSuccess; }
void* dlopen(const char*, int) { return missing ? nullptr : reinterpret_cast<void*>(1); }
void* dlsym(void*, const char* s) {
#define S(name, fn) if (std::strcmp(s, name)==0) return reinterpret_cast<void*>(&fn)
  S("mxSmlInit", Init); S("mxSmlGetDeviceCount", Count); S("mxSmlGetDeviceInfo", Info); S("mxSmlGetPcieInfo", Pcie);
  S("mxSmlExInit", ExInit); S("mxSmlExDeviceGetHandleByUUID", ByUuid); S("mxSmlExDeviceGetUUID", Uuid);
  S("mxSmlExDeviceGetMemoryInfo", Memory); S("mxSmlExGetPowerUsage", Power);
#ifdef INFINI_RT_MXSML_HAS_UTILIZATION
  if (!missing_util) { S("mxSmlExDeviceGetUtilization", Util); }
#endif
#ifdef INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT
  if (!missing_pcie) { S("mxSmlExGetPcieThroughput", Traffic); }
#endif
#undef S
  return nullptr;
}
int main(int argc, char** argv) {
  virtual_device = argc > 1 && std::strcmp(argv[1], "virtual") == 0;
  missing = argc > 1 && std::strcmp(argv[1], "missing") == 0;
  bad_memory = argc > 1 && std::strcmp(argv[1], "bad-memory") == 0;
  bad_link = argc > 1 && std::strcmp(argv[1], "bad-link") == 0;
  bad_util = argc > 1 && std::strcmp(argv[1], "bad-util") == 0;
  missing_util = argc > 1 && std::strcmp(argv[1], "missing-util") == 0;
  missing_pcie = argc > 1 && std::strcmp(argv[1], "missing-pcie") == 0;
  denied_pcie = argc > 1 && std::strcmp(argv[1], "denied-pcie") == 0;
  MetricRequest req[]={{MetricId::kMemoryTotal},{MetricId::kMemoryFree},{MetricId::kMemoryUsedRatio},{MetricId::kPowerUsage},{MetricId::kDeviceName},{MetricId::kPcieLinkPayloadCapacity},{MetricId::kComputeUtilizationRatio}};
  MetricResult out[7]{};
  assert(Query(Device{Device::Type::kMetax,0},req,7,out)==QueryStatus::kSuccess);
  if (missing) { assert(out[0].status==MetricStatus::kLibraryUnavailable); return 0; }
  if (virtual_device) { assert(out[0].status==MetricStatus::kDeviceUnmappable); return 0; }
  if (bad_memory) { assert(out[0].status==MetricStatus::kQueryFailed && out[1].status==MetricStatus::kQueryFailed); return 0; }
  if (bad_link) { assert(out[5].status==MetricStatus::kNotSupported); return 0; }
  const auto& util_out=out[6];
#ifdef INFINI_RT_MXSML_HAS_UTILIZATION
  if (bad_util) { assert(util_out.status==MetricStatus::kQueryFailed && out[0].status==MetricStatus::kSuccess); return 0; }
  if (missing_util) { assert(util_out.status==MetricStatus::kNotSupported && out[0].status==MetricStatus::kSuccess); return 0; }
  assert(util_out.status==MetricStatus::kSuccess && util_out.double_value==0.25);
#else
  assert(util_out.status==MetricStatus::kNotSupported);
#endif
  assert(out[0].uint64_value==1000 && out[1].uint64_value==1000 && out[2].double_value==0 && calls==1);
  assert(out[3].status==MetricStatus::kSuccess && out[3].double_value==2.5);
  assert(out[4].status==MetricStatus::kNotSupported);
  assert(out[5].status==MetricStatus::kSuccess && out[5].uint64_value==31507692307ULL);
  assert(out[0].observation_time_ns==out[1].observation_time_ns);
  MetricRequest pcie_req[]={{MetricId::kPcieTxThroughput},{MetricId::kPcieTxBandwidthRatio},
                            {MetricId::kPcieRxThroughput},{MetricId::kPcieRxBandwidthRatio},
                            {MetricId::kPcieRxThroughput}};
  MetricResult pcie_out[5]{};
  assert(Query(Device{Device::Type::kMetax,0},pcie_req,5,pcie_out)==QueryStatus::kSuccess);
#ifdef INFINI_RT_MXSML_HAS_PCIE_THROUGHPUT
  if (missing_pcie) { assert(pcie_out[0].status==MetricStatus::kNotSupported && pcie_out[2].status==MetricStatus::kNotSupported); return 0; }
  if (denied_pcie) { assert(pcie_out[0].status==MetricStatus::kPermissionDenied && pcie_out[2].status==MetricStatus::kSuccess); return 0; }
  assert(traffic_calls[0]==1 && traffic_calls[1]==1);
  assert(pcie_out[0].status==MetricStatus::kSuccess && pcie_out[0].uint64_value==0);
  assert(pcie_out[1].status==MetricStatus::kSuccess && pcie_out[1].double_value==0);
  assert(pcie_out[2].status==MetricStatus::kSuccess && pcie_out[2].uint64_value==2000000);
  assert(pcie_out[3].status==MetricStatus::kSuccess && pcie_out[3].double_value==2000000.0/31507692307ULL);
  assert(pcie_out[2].observation_time_ns==pcie_out[4].observation_time_ns);
  assert(pcie_out[0].hardware_sample_time_ns==0 && pcie_out[0].sampling_window_ns==0);
#else
  assert(pcie_out[0].status==MetricStatus::kNotSupported && pcie_out[2].status==MetricStatus::kNotSupported);
#endif
  MetricRequest unknown{static_cast<MetricId>(32)}; MetricResult unknown_out{};
  assert(Query(Device{Device::Type::kMetax,0},&unknown,1,&unknown_out)==QueryStatus::kSuccess && unknown_out.status==MetricStatus::kNotSupported);
  std::vector<std::thread> threads;
  for (int n=0; n<4; ++n) threads.emplace_back([&] {
    for (int i=0; i<20; ++i) {
      MetricResult local[7]{};
      assert(Query(Device{Device::Type::kMetax,0},req,7,local)==QueryStatus::kSuccess);
      assert(local[0].status==MetricStatus::kSuccess && local[0].uint64_value==1000);
    }
  });
  for (auto& thread : threads) thread.join();
}
