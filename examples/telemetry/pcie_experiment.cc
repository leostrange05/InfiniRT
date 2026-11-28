// Opt-in, bounded PCIe calibration experiment. Never run automatically.
#include <cuda_runtime_api.h>
#include <nvml.h>
#include <dlfcn.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
constexpr std::size_t kBytes = 4 * 1024 * 1024;
constexpr int kPollMs = 20;

template <typename T> T Symbol(void* library, const char* name) {
  return reinterpret_cast<T>(dlsym(library, name));
}
struct Nvml {
  void* lib = nullptr;
  decltype(&nvmlInit_v2) init = nullptr;
  decltype(&nvmlShutdown) shutdown = nullptr;
  decltype(&nvmlDeviceGetHandleByPciBusId_v2) handle = nullptr;
  decltype(&nvmlDeviceGetUUID) uuid = nullptr;
  decltype(&nvmlDeviceGetMigMode) mig = nullptr;
  decltype(&nvmlDeviceGetPcieThroughput) throughput = nullptr;
  decltype(&nvmlSystemGetDriverVersion) driver = nullptr;
  decltype(&nvmlSystemGetNVMLVersion) version = nullptr;
  bool initialized = false;
  bool Open() {
    lib = dlopen("libnvidia-ml.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!lib) return false;
#define LOAD(member, name) member = Symbol<decltype(member)>(lib, name)
    LOAD(init, "nvmlInit_v2"); LOAD(shutdown, "nvmlShutdown");
    LOAD(handle, "nvmlDeviceGetHandleByPciBusId_v2"); LOAD(uuid, "nvmlDeviceGetUUID");
    LOAD(mig, "nvmlDeviceGetMigMode"); LOAD(throughput, "nvmlDeviceGetPcieThroughput");
    LOAD(driver, "nvmlSystemGetDriverVersion"); LOAD(version, "nvmlSystemGetNVMLVersion");
#undef LOAD
    if (!init || !shutdown || !handle || !uuid || !mig || !throughput) return false;
    initialized = init() == NVML_SUCCESS;
    return initialized;
  }
  ~Nvml() { if (initialized) shutdown(); if (lib) dlclose(lib); }
};
struct Buffers {
  void* host = nullptr;
  void* device = nullptr;
  ~Buffers() { if (device) cudaFree(device); if (host) cudaFreeHost(host); }
};
struct Sample {
  double seconds;
  std::uint64_t bytes;
  nvmlReturn_t tx_status, rx_status;
  unsigned int tx, rx;
};

bool RunPhase(const char* label, int ordinal, int duration_ms, bool host_to_device,
              Buffers& buffers, Nvml& nvml, nvmlDevice_t device) {
  std::atomic<bool> stop{false};
  std::atomic<std::uint64_t> completed{0};
  std::atomic<int> cuda_error{0};
  std::thread worker([&] {
    auto status = cudaSetDevice(ordinal);
    if (status != cudaSuccess) { cuda_error = static_cast<int>(status); return; }
    while (!stop.load(std::memory_order_relaxed)) {
      status = host_to_device
          ? cudaMemcpy(buffers.device, buffers.host, kBytes, cudaMemcpyHostToDevice)
          : cudaMemcpy(buffers.host, buffers.device, kBytes, cudaMemcpyDeviceToHost);
      if (status != cudaSuccess) { cuda_error = static_cast<int>(status); break; }
      completed.fetch_add(kBytes, std::memory_order_relaxed);
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  });
  std::vector<Sample> samples;
  auto previous = Clock::now();
  auto previous_bytes = completed.load(std::memory_order_relaxed);
  const auto deadline = previous + std::chrono::milliseconds(duration_ms);
  while (Clock::now() < deadline && cuda_error.load() == 0) {
    std::this_thread::sleep_for(std::chrono::milliseconds(kPollMs));
    Sample s{};
    s.tx_status = nvml.throughput(device, NVML_PCIE_UTIL_TX_BYTES, &s.tx);
    s.rx_status = nvml.throughput(device, NVML_PCIE_UTIL_RX_BYTES, &s.rx);
    const auto now = Clock::now();
    const auto bytes = completed.load(std::memory_order_relaxed);
    s.seconds = std::chrono::duration<double>(now - previous).count();
    s.bytes = bytes - previous_bytes;
    samples.push_back(s); previous = now; previous_bytes = bytes;
  }
  stop = true;
  worker.join();
  if (cuda_error.load() != 0) {
    std::cerr << label << " CUDA error=" << cuda_error.load() << '\n'; return false;
  }
  double duration = 0, tx_weighted = 0, rx_weighted = 0;
  std::uint64_t bytes = 0;
  for (std::size_t i = 0; i < samples.size(); ++i) {
    const auto& s = samples[i];
    std::cout << label << " sample=" << i << " interval_s=" << s.seconds
              << " completed_bytes=" << s.bytes << " tx_raw=" << s.tx
              << " tx_status=" << static_cast<int>(s.tx_status)
              << " rx_raw=" << s.rx << " rx_status=" << static_cast<int>(s.rx_status) << '\n';
    if (s.tx_status != NVML_SUCCESS || s.rx_status != NVML_SUCCESS) return false;
    duration += s.seconds; bytes += s.bytes;
    tx_weighted += s.tx * s.seconds; rx_weighted += s.rx * s.seconds;
  }
  if (duration <= 0 || bytes == 0) return false;
  std::cout << label << " measured_completed_B_per_s=" << bytes / duration
            << " nvml_tx_raw_KB_per_s_mean=" << tx_weighted / duration
            << " nvml_rx_raw_KB_per_s_mean=" << rx_weighted / duration << '\n';
  const double relevant = host_to_device ? rx_weighted : tx_weighted;
  if (relevant > 0)
    std::cout << label << " observed_bytes_per_raw_unit=" << bytes / relevant << '\n';
  std::cout << "Compare measured B/s against the relevant raw GPU-centric "
            << (host_to_device ? "RX" : "TX")
            << " value only after accounting for background traffic and window skew.\n";
  return true;
}
}  // namespace

int main(int argc, char** argv) {
  // No CUDA or NVML calls and no allocations without the explicit flag.
  if (argc < 2 || std::strcmp(argv[1], "--run") != 0) {
    std::cout << "Usage: telemetry_pcie_experiment --run [CUDA ordinal=0] [duration_ms=400]\n"
                 "Opt-in only: uses 4 MiB pinned host + GPU memory and H2D/D2H copies.\n";
    return argc == 1 ? 0 : 2;
  }
  if (argc > 4) return 2;
  char* end = nullptr;
  long ordinal = argc > 2 ? std::strtol(argv[2], &end, 10) : 0;
  if ((argc > 2 && (!argv[2][0] || !end || *end)) || ordinal < 0 || ordinal > 100000) return 2;
  long duration = argc > 3 ? std::strtol(argv[3], &end, 10) : 400;
  if ((argc > 3 && (!argv[3][0] || !end || *end)) || duration < 100 || duration > 5000) return 2;

  int count = 0;
  if (cudaGetDeviceCount(&count) != cudaSuccess || ordinal >= count ||
      cudaSetDevice(static_cast<int>(ordinal)) != cudaSuccess) {
    std::cerr << "CUDA device unavailable\n"; return 1;
  }
  cudaDeviceProp properties{};
  char bus[32]{};
  if (cudaGetDeviceProperties(&properties, static_cast<int>(ordinal)) != cudaSuccess ||
      cudaDeviceGetPCIBusId(bus, sizeof(bus), static_cast<int>(ordinal)) != cudaSuccess) return 1;
  Nvml nvml;
  if (!nvml.Open()) { std::cerr << "NVML load/init failed\n"; return 1; }
  nvmlDevice_t device = nullptr;
  auto status = nvml.handle(bus, &device);
  if (status != NVML_SUCCESS) { std::cerr << "NVML PCI mapping error=" << status << '\n'; return 1; }
  unsigned int current = 0, pending = 0;
  status = nvml.mig(device, &current, &pending);
  if (status != NVML_SUCCESS || current != 0) {
    std::cerr << "MIG state is enabled or unavailable; refusing experiment\n"; return 1;
  }
  char uuid[128]{};
  if (nvml.uuid(device, uuid, sizeof(uuid)) != NVML_SUCCESS) return 1;
  const auto* b = reinterpret_cast<const unsigned char*>(properties.uuid.bytes);
  char expected[64];
  std::snprintf(expected, sizeof(expected),
      "GPU-%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
      b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11],b[12],b[13],b[14],b[15]);
  if (std::strcmp(expected, uuid) != 0) { std::cerr << "UUID mismatch\n"; return 1; }
  char driver[128] = "unavailable", version[128] = "unavailable";
  if (nvml.driver) nvml.driver(driver, sizeof(driver));
  if (nvml.version) nvml.version(version, sizeof(version));
  int cuda_runtime = 0, cuda_driver = 0;
  cudaRuntimeGetVersion(&cuda_runtime); cudaDriverGetVersion(&cuda_driver);
  std::cout << "logical_device=" << ordinal << " bus=" << bus << " uuid=" << uuid
            << " driver=" << driver << " nvml=" << version
            << " cuda_runtime=" << cuda_runtime << " cuda_driver=" << cuda_driver << '\n';
  std::cout << "NVML raw values are documented as KB/s; no byte multiplier is assumed.\n";
  std::cout << "Capture baseline before/after; unrelated GPU/PCIe traffic contaminates the results.\n";
  auto baseline = [&](const char* name) {
    for (int i = 0; i < 10; ++i) {
      std::this_thread::sleep_for(std::chrono::milliseconds(kPollMs));
      unsigned int tx = 0, rx = 0;
      const auto ts = nvml.throughput(device, NVML_PCIE_UTIL_TX_BYTES, &tx);
      const auto rs = nvml.throughput(device, NVML_PCIE_UTIL_RX_BYTES, &rx);
      std::cout << name << " sample=" << i << " tx_raw=" << tx << " tx_status=" << ts
                << " rx_raw=" << rx << " rx_status=" << rs << '\n';
      if (ts != NVML_SUCCESS || rs != NVML_SUCCESS) return false;
    }
    return true;
  };
  if (!baseline("baseline_before")) return 1;
  Buffers buffers;
  if (cudaMallocHost(&buffers.host, kBytes) != cudaSuccess ||
      cudaMalloc(&buffers.device, kBytes) != cudaSuccess) {
    std::cerr << "CUDA allocation failed\n"; return 1;
  }
  std::memset(buffers.host, 0, kBytes);
  if (!RunPhase("H2D", static_cast<int>(ordinal), static_cast<int>(duration), true, buffers, nvml, device) ||
      !RunPhase("D2H", static_cast<int>(ordinal), static_cast<int>(duration), false, buffers, nvml, device) ||
      !baseline("baseline_after")) return 1;
  std::cout << "Sampling windows and completed-copy counts are not exactly aligned. "
               "Repeat under controlled, low-background conditions; no automatic unit conclusion is made.\n";
  return 0;
}
