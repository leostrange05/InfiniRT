#define main PcieExperimentMain
#include "../examples/telemetry/pcie_experiment.cc"
#undef main

#include "test_helper.h"

namespace {
std::atomic<int> calls{0};
std::atomic<int> copies{0};
std::atomic<int> frees{0};
bool fake_run = false;
nvmlReturn_t Init() { return NVML_SUCCESS; }
nvmlReturn_t Shutdown() { return NVML_SUCCESS; }
nvmlReturn_t Handle(const char*, nvmlDevice_t* device) { *device = reinterpret_cast<void*>(1); return NVML_SUCCESS; }
nvmlReturn_t Uuid(nvmlDevice_t, char* value, unsigned int size) {
  std::snprintf(value, size, "GPU-00000000-0000-0000-0000-000000000000");
  return NVML_SUCCESS;
}
nvmlReturn_t Mig(nvmlDevice_t, unsigned int* current, unsigned int* pending) {
  *current = *pending = 0; return NVML_SUCCESS;
}
nvmlReturn_t Throughput(nvmlDevice_t, nvmlPcieUtilCounter_t, unsigned int* value) {
  *value = 1000; return NVML_SUCCESS;
}
}
cudaError_t cudaGetDeviceCount(int* n) { ++calls; *n = 1; return fake_run ? 0 : 1; }
cudaError_t cudaGetDeviceProperties(cudaDeviceProp* prop, int) { ++calls; *prop = {}; return fake_run ? 0 : 1; }
cudaError_t cudaDeviceGetPCIBusId(char* bus, int size, int) {
  ++calls; std::snprintf(bus, size, "0000:00:00.0"); return fake_run ? 0 : 1;
}
cudaError_t cudaSetDevice(int) { ++calls; return fake_run ? 0 : 1; }
cudaError_t cudaMemcpy(void*, const void*, unsigned long long, cudaMemcpyKind) { ++calls; ++copies; return fake_run ? 0 : 1; }
cudaError_t cudaMallocHost(void** ptr, unsigned long long n) { ++calls; *ptr = std::malloc(n); return *ptr ? 0 : 1; }
cudaError_t cudaMalloc(void** ptr, unsigned long long n) { ++calls; *ptr = std::malloc(n); return *ptr ? 0 : 1; }
cudaError_t cudaFree(void* ptr) { ++calls; ++frees; std::free(ptr); return 0; }
cudaError_t cudaFreeHost(void* ptr) { ++calls; ++frees; std::free(ptr); return 0; }
cudaError_t cudaRuntimeGetVersion(int* version) { ++calls; *version = 0; return 0; }
cudaError_t cudaDriverGetVersion(int* version) { ++calls; *version = 0; return 0; }
void* dlopen(const char*, int) { ++calls; return fake_run ? reinterpret_cast<void*>(1) : nullptr; }
void* dlsym(void*, const char* name) {
  ++calls;
#define SYMBOL(symbol, function) if (std::strcmp(name, symbol) == 0) return reinterpret_cast<void*>(&function)
  SYMBOL("nvmlInit_v2", Init);
  SYMBOL("nvmlShutdown", Shutdown);
  SYMBOL("nvmlDeviceGetHandleByPciBusId_v2", Handle);
  SYMBOL("nvmlDeviceGetUUID", Uuid);
  SYMBOL("nvmlDeviceGetMigMode", Mig);
  SYMBOL("nvmlDeviceGetPcieThroughput", Throughput);
#undef SYMBOL
  return nullptr;
}
int dlclose(void*) { ++calls; return 0; }

int main() {
  infini::rt::test::TestContext test;
  char program[] = "telemetry_pcie_experiment";
  char run[] = "--run";
  char invalid[] = "invalid";
  char too_long[] = "5001";
  char duration[] = "100";
  char device[] = "0";
  char* no_args[] = {program};
  char* invalid_option[] = {program, invalid};
  char* invalid_device[] = {program, run, invalid};
  char* invalid_duration[] = {program, run, device, too_long};
  char* active[] = {program, run, device, duration};
  test.Expect(PcieExperimentMain(1, no_args) == 0, "default must only print usage");
  test.Expect(PcieExperimentMain(2, invalid_option) == 2, "invalid option");
  test.Expect(PcieExperimentMain(3, invalid_device) == 2, "invalid device argument");
  test.Expect(PcieExperimentMain(4, invalid_duration) == 2, "invalid duration");
  test.Expect(calls == 0, "default and invalid arguments must not call CUDA or NVML");
  fake_run = true;
  test.Expect(PcieExperimentMain(4, active) == 0, "mock active experiment");
  test.Expect(copies > 0 && frees == 2, "mock copies and cleanup");
  return test.ExitCode();
}
