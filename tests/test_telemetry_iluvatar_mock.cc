#include <infini/rt/telemetry.h>
#include <cuda_runtime_api.h>
#if __has_include(<ixml.h>)
#include <ixml.h>
#else
#include <api.h>
#endif
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
using namespace infini::rt;
using namespace infini::rt::telemetry;
namespace {
bool mismatch=false, missing=false, bad_memory=false, bad_link=false; int calls=0;
const char* uuid="GPU-00010203-0405-0607-0809-0a0b0c0d0e0f";
nvmlReturn_t Init() { return NVML_SUCCESS; }
nvmlReturn_t Bus(const char* bus, nvmlDevice_t* p) { assert(std::strcmp(bus,"0000:41:00.0")==0); *p={}; return NVML_SUCCESS; }
nvmlReturn_t Uuid(nvmlDevice_t, char* p, unsigned n) { std::snprintf(p,n,"%s",mismatch?"other":uuid); return NVML_SUCCESS; }
nvmlReturn_t Memory(nvmlDevice_t, nvmlMemory_t* p) { ++calls; p->total=bad_memory ? 0 : 1000; p->free=1000; return NVML_SUCCESS; }
nvmlReturn_t Power(nvmlDevice_t, unsigned* p) { *p=2500; return NVML_SUCCESS; }
nvmlReturn_t Gen(nvmlDevice_t, unsigned* p) { *p=4; return NVML_SUCCESS; }
nvmlReturn_t Width(nvmlDevice_t, unsigned* p) { *p=bad_link ? 0 : 16; return NVML_SUCCESS; }
}
cudaError_t cudaGetDeviceCount(int* p) { *p=1; return cudaSuccess; }
cudaError_t cudaGetDeviceProperties(cudaDeviceProp* p,int) { for(int i=0;i<16;++i) p->uuid.bytes[i]=static_cast<char>(i); return cudaSuccess; }
cudaError_t cudaDeviceGetPCIBusId(char* p,int n,int) { std::snprintf(p,n,"0000:41:00.0"); return cudaSuccess; }
void* dlopen(const char*,int) { return missing ? nullptr : reinterpret_cast<void*>(1); }
void* dlsym(void*,const char* s) {
#define S(name, fn) if(std::strcmp(s,name)==0) return reinterpret_cast<void*>(&fn)
  S("nvmlInit_v2",Init); S("nvmlDeviceGetHandleByPciBusId_v2",Bus); S("nvmlDeviceGetUUID",Uuid);
  S("nvmlDeviceGetMemoryInfo",Memory); S("nvmlDeviceGetPowerUsage",Power);
  S("nvmlDeviceGetCurrPcieLinkGeneration",Gen); S("nvmlDeviceGetCurrPcieLinkWidth",Width);
#undef S
  return nullptr;
}
int main(int argc,char** argv) {
  mismatch=argc>1 && std::strcmp(argv[1], "mismatch")==0;
  missing=argc>1 && std::strcmp(argv[1], "missing")==0;
  bad_memory=argc>1 && std::strcmp(argv[1], "bad-memory")==0;
  bad_link=argc>1 && std::strcmp(argv[1], "bad-link")==0;
  MetricRequest req[]={{MetricId::kMemoryTotal},{MetricId::kMemoryFree},{MetricId::kMemoryUsedRatio},{MetricId::kPowerUsage},{MetricId::kDeviceName},{MetricId::kPcieLinkPayloadCapacity}};
  MetricResult out[6]{};
  assert(Query(Device{Device::Type::kIluvatar,0},req,6,out)==QueryStatus::kSuccess);
#ifndef INFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED
  assert(out[0].status==MetricStatus::kDeviceUnmappable);
  return 0;
#endif
  if(missing) { assert(out[0].status==MetricStatus::kLibraryUnavailable); return 0; }
  if(mismatch) { assert(out[0].status==MetricStatus::kDeviceUnmappable); return 0; }
  if(bad_memory) { assert(out[0].status==MetricStatus::kQueryFailed && out[1].status==MetricStatus::kQueryFailed); return 0; }
  if(bad_link) { assert(out[5].status==MetricStatus::kNotSupported); return 0; }
  assert(out[0].uint64_value==1000 && out[1].uint64_value==1000 && out[2].double_value==0 && calls==1);
  assert(out[3].status==MetricStatus::kSuccess && out[3].double_value==2.5);
  assert(out[4].status==MetricStatus::kNotSupported);
  assert(out[5].status==MetricStatus::kSuccess && out[5].uint64_value==31507692307ULL);
  assert(out[0].observation_time_ns==out[1].observation_time_ns);
  std::vector<std::thread> threads;
  for (int n=0; n<4; ++n) threads.emplace_back([&] {
    for (int i=0; i<20; ++i) {
      MetricResult local[6]{};
      assert(Query(Device{Device::Type::kIluvatar,0},req,6,local)==QueryStatus::kSuccess);
      assert(local[0].status==MetricStatus::kSuccess && local[0].uint64_value==1000);
    }
  });
  for (auto& thread : threads) thread.join();
}
