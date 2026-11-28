// Standalone SDK probe. Build only with the installed, matching DCMI header.
// card/device are DCMI identifiers; they are not InfiniRT/ACL ordinals.
#include <dcmi_interface_api.h>
#include <dlfcn.h>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>

template <typename T> T Symbol(void* library, const char* name) {
  return reinterpret_cast<T>(dlsym(library, name));
}
bool ParseId(const char* text, int* result) {
  char* end = nullptr;
  errno = 0;
  const long value = std::strtol(text, &end, 10);
  if (errno == ERANGE || !*text || *end || value < 0 || value > std::numeric_limits<int>::max()) return false;
  *result = static_cast<int>(value);
  return true;
}
long long NowUs() {
  return std::chrono::duration_cast<std::chrono::microseconds>(
      std::chrono::system_clock::now().time_since_epoch()).count();
}
int main(int argc, char** argv) {
  int card = 0, device = 0;
  if (argc != 4 || !ParseId(argv[2], &card) || !ParseId(argv[3], &device)) {
    std::fprintf(stderr, "Usage: %s /absolute/path/to/libdcmi.so DCMI_CARD_ID DCMI_DEVICE_ID\n", argv[0]); return 2;
  }
  void* lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
  if (!lib) { std::fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }
  auto init = Symbol<decltype(&dcmi_init)>(lib, "dcmi_init");
  if (!init) { std::fprintf(stderr, "dcmi_init symbol unavailable\n"); dlclose(lib); return 1; }
  int rc = init();
  std::printf("dcmi_init status=%d\n", rc);
  if (rc != 0) { dlclose(lib); return 1; }
  std::printf("card=%d device=%d (DCMI IDs; not necessarily ACL user ordinal)\n", card, device);
#define GET_FN(name) Symbol<decltype(&name)>(lib, #name)
  auto logic = GET_FN(dcmi_get_device_logic_id);
  int logic_id = -1;
  if (logic) {
    rc = logic(&logic_id, card, device);
    std::printf("dcmi_logic_id status=%d", rc);
    if (rc == 0) std::printf(" value=%d", logic_id);
    std::printf(" observation_unix_us=%lld\n", NowUs());
  } else std::puts("dcmi_logic_id symbol_unavailable");
  auto util = GET_FN(dcmi_get_device_utilization_rate);
  for (const int type : {1, 2, 5, 13}) {
    unsigned int value = 0;
    if (!util) { std::printf("util_type=%d symbol_unavailable\n", type); continue; }
    rc = util(card, device, type, &value);
    std::printf("util_type=%d status=%d", type, rc);
    if (rc == 0) std::printf(" raw_percent=%u", value);
    std::printf(" observation_unix_us=%lld\n", NowUs());
  }
  auto temp = GET_FN(dcmi_get_device_temperature);
  int temperature = 0;
  if (temp) {
    rc = temp(card, device, &temperature);
    std::printf("temperature status=%d", rc);
    if (rc == 0) std::printf(" raw=%d", temperature);
    std::printf(" observation_unix_us=%lld\n", NowUs());
  } else std::puts("temperature symbol_unavailable");
  auto power = GET_FN(dcmi_get_device_power_info);
  int power_raw = 0;
  if (power) {
    rc = power(card, device, &power_raw);
    std::printf("power status=%d", rc);
    if (rc == 0) std::printf(" raw=%d", power_raw);
    std::printf(" observation_unix_us=%lld\n", NowUs());
  } else std::puts("power symbol_unavailable");
#ifdef INFINI_ASCEND_PROBE_CHIP_INFO
  auto chip = GET_FN(dcmi_get_device_chip_info);
  struct dcmi_chip_info chip_info{};
  if (chip) {
    rc = chip(card, device, &chip_info);
    std::printf("chip_info status=%d", rc);
    if (rc == 0) std::printf(" type=%.*s name=%.*s version=%.*s",
        static_cast<int>(sizeof(chip_info.chip_type)), reinterpret_cast<const char*>(chip_info.chip_type),
        static_cast<int>(sizeof(chip_info.chip_name)), reinterpret_cast<const char*>(chip_info.chip_name),
        static_cast<int>(sizeof(chip_info.chip_ver)), reinterpret_cast<const char*>(chip_info.chip_ver));
    std::printf(" observation_unix_us=%lld\n", NowUs());
  } else std::puts("chip_info symbol_unavailable");
#else
  std::puts("chip_info not_compiled (inspect installed header, see guide)");
#endif
#ifdef INFINI_ASCEND_PROBE_FREQUENCY
  auto freq = GET_FN(dcmi_get_device_frequency);
  for (const int kind : {1, 7}) {
    unsigned int value = 0;
    if (!freq) { std::printf("frequency_type=%d symbol_unavailable\n", kind); continue; }
    rc = freq(card, device, static_cast<enum dcmi_freq_type>(kind), &value);
    std::printf("frequency_type=%d status=%d", kind, rc);
    if (rc == 0) std::printf(" raw=%u", value);
    std::printf(" observation_unix_us=%lld\n", NowUs());
  }
#else
  std::puts("frequency not_compiled (inspect installed header, see guide)");
#endif
#ifdef INFINI_ASCEND_PROBE_MEMORY_V3
  auto memory = GET_FN(dcmi_get_device_memory_info_v3);
  struct dcmi_get_memory_info_stru info{};
  if (memory) {
    rc = memory(card, device, &info);
    std::printf("memory_v3 status=%d", rc);
    if (rc == 0) std::printf(" size_raw=%llu available_raw=%llu freq_raw=%u utilization_raw=%u",
        info.memory_size, info.memory_available, info.freq, info.utiliza);
    std::printf(" observation_unix_us=%lld\n", NowUs());
  } else std::puts("memory_v3 symbol_unavailable");
#else
  std::puts("memory_v3 not_compiled (inspect installed header, see guide)");
#endif
#undef GET_FN
  // DCMI sample process only; no device reset or synchronization.
  dlclose(lib);
  return 0;
}
