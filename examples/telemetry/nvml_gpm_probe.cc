#include "nvml_probe_common.h"

int main(int argc, char** argv) {
  if (argc != 2) { std::fprintf(stderr, "Usage: %s GPU-UUID\n", argv[0]); return 2; }
#ifdef NVML_GPM_SUPPORT_VERSION
  NvmlProbe nvml;
  if (!nvml.open(argv[1])) return 1;
  auto query = nvml.symbol<decltype(&nvmlGpmQueryDeviceSupport)>("nvmlGpmQueryDeviceSupport");
  if (!query) { std::fprintf(stderr, "nvmlGpmQueryDeviceSupport symbol missing\n"); return 1; }
  nvmlGpmSupport_t support{};
  support.version = NVML_GPM_SUPPORT_VERSION;
  auto status = query(nvml.device, &support);
  std::printf("gpm_query_status=%d(%s)", int(status), nvml.describe(status));
  if (status == NVML_SUCCESS) std::printf(" supported_device=%u", support.isSupportedDevice);
  std::printf("\n");
  return status == NVML_SUCCESS ? 0 : 1;
#else
  std::fprintf(stderr, "Installed NVML headers do not define NVML GPM support.\n");
  return 1;
#endif
}
