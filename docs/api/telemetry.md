# Hardware telemetry API (V1)

Include `<infini/rt/telemetry.h>` and link `InfiniRT::infinirt`.
The API is independent of the thread-local Runtime selection and queries an
explicit `Device`. It does not set the current device or synchronize the GPU.

```cpp
#include <infini/rt/telemetry.h>

namespace rt = infini::rt;
namespace tel = infini::rt::telemetry;

tel::MetricRequest requests[] = {
    {tel::MetricId::kMemoryFree}, {tel::MetricId::kComputeActiveRatio}};
tel::MetricResult results[2];
auto status = tel::Query(rt::Device{rt::Device::Type::kNvidia, 0},
                         requests, 2, results);
if (status == tel::QueryStatus::kSuccess &&
    results[0].status == tel::MetricStatus::kSuccess) {
  auto bytes = results[0].uint64_value;
  (void)bytes;
}
```

`Query` returns overall status, and writes one initialized result per request,
including for unknown IDs and overall device errors. For a non-empty request
both array pointers must be non-null and point to `count` valid elements; the
arrays must not overlap. A zero-length request allows null pointers. Invalid
arguments return `kInvalidArgument`, a negative index, an invalid type, an
invalid CPU index, or, for a non-empty NVIDIA query, a CUDA ordinal outside the
visible device count returns `kInvalidDevice`; CUDA-wide failures return `kError`.
An unavailable, disabled,
or unimplemented backend is reported per metric. Implemented adapters validate
positive indices when they run; a build without an adapter cannot do so.

Per-metric statuses are `kSuccess`, `kNotSupported`, `kBackendNotEnabled`,
`kLibraryUnavailable`, `kNotImplemented`, `kPermissionDenied`, `kQueryFailed`
and `kDeviceUnmappable`. Values are valid only for `kSuccess`; a valid zero is
not a failure. `backend_error` is a raw CUDA or NVML status if available; it is
for diagnostics and is not a portable error code. Strings are NUL-terminated
in a fixed 128-byte buffer. The supported NVML name and UUID fit this buffer.

## Metrics and NVIDIA implementation

| Metric ID (prefix `k`) | Value | Meaning |
| --- | --- | --- |
| DeviceName | string | Device model |
| DeviceUuid | string | Physical GPU UUID |
| PciBusId | string | CUDA device PCI bus ID |
| MemoryTotal, MemoryFree | uint64, B | Total and free device memory |
| MemoryUsedRatio | double, ratio | Memory capacity used / total; NVIDIA derives `(total - free) / total`, which may include driver reservations. Ascend uses the vendor-reported HBM capacity percentage |
| ComputeActiveRatio | double, ratio | Fraction of the NVML sample period with at least one kernel executing; not SM occupancy or remaining FLOPS |
| MemoryActiveRatio | double, ratio | Fraction of the NVML sample period with global memory read/write activity; not memory bandwidth utilization |
| ComputeUtilizationRatio | double, ratio | Vendor-reported device or primary compute-engine utilization. Backends need not use identical sampling; not occupancy, FLOPS utilization, or guaranteed remaining capacity |
| MemoryUtilizationRatio | double, ratio | Vendor-reported memory-access activity/resource utilization, not memory capacity use or bytes/s |
| CoreClock, MemoryClock | uint64, MHz | SM and memory clock frequency |
| PowerUsage, PowerLimit | double, W | NVML GPU power usage and power management limit |
| ChipTemperature | uint64, degrees C | GPU temperature |
| PcieTxThroughput, PcieRxThroughput | uint64, B/s | GPU-centric NVML TX/RX traffic over its documented 20 ms interval |
| PcieTxBandwidthRatio, PcieRxBandwidthRatio | double, ratio | TX/RX throughput divided by the current theoretical one-direction encoded capacity |
| PcieLinkGeneration, PcieLinkWidth | uint64 | Current negotiated PCIe generation and number of lanes, via NVML |
| PcieLinkPayloadCapacity | uint64, B/s | Calculated one-direction line capacity after physical encoding, before protocol overhead; Gen 1–5 only |

On November 28, 2026, the NVIDIA adapter was built with CUDA 12.9/NVML headers
and tested on two A100 80GB PCIe GPUs with driver 575.57.08, with MIG disabled.
The original 13 metrics (IDs 1–10 and 13–15) returned success on both devices.
UUID and PCI address mapping matched `nvidia-smi` for both GPUs under
`CUDA_VISIBLE_DEVICES=0,1`, `1,0`, and `1`, using `CUDA_DEVICE_ORDER=PCI_BUS_ID`.
The example's short four-thread query check passed for both devices. A separate
test set the current device to index 1, queried device 0 and verified that the
current device stayed at index 1. CPU-only and NVML-disabled configurations also
passed their selected tests, with the current-device test skipped in the latter.
Other GPU models, driver versions, MIG devices, and long-running workloads remain
unverified. See [recorded validation](telemetry-validation.md#recorded-validation)
for environment details, test scope and observed latency.
In a follow-up, both A100 example queries also reported PCIe Gen4 x16 and the
corresponding theoretical capacity; the supplied output did not include an
independent `nvidia-smi -q` link-state comparison.

CPU telemetry is unsupported. The preliminary Ascend DCMI adapter supports
power, temperature, chip name, PCI ID, NPU utilization, HBM total/free, used
ratio, HBM bandwidth utilization and frequencies, subject to SDK declarations and explicit scope gates; it has not been built with the target
SDK or tested on hardware. See [Ascend investigation](telemetry-ascend-probe.md).
Cambricon, Hygon, T-Head and Mars telemetry adapters are unimplemented. Preliminary MTML, MXSML and IXML adapters are present, but have
not been built against their full vendor runtime SDKs or tested on hardware.
Their exact per-metric status, mapping limitations, and lab procedures are in
[three-vendor validation](telemetry-three-vendor-validation.md). An enabled unimplemented backend returns
`kNotImplemented`; a disabled backend returns
`kBackendNotEnabled`.

`PowerLimit` uses `nvmlDeviceGetPowerManagementLimit`. It is not the effective
limit after all limiters, which NVML exposes separately through
`nvmlDeviceGetEnforcedPowerLimit`; the two can differ.

NVML specifies throughput in KB/s over 20 ms. NVIDIA's official monitoring
example divides that value by 1000 for MB/s; applying decimal SI prefixes gives
1000 B per reported KB. The adapter follows that contract, not a coefficient
fitted from an A100 experiment. The v565-to-v570 change log records a reverted
fix for a 1000x issue; affected devices/versions are not fully specified, so
the adapter does not apply a guessed version correction. Driver-reported values
may be affected by driver defects. TX is GPU-to-host and RX host-to-GPU.
PCIe rates represent measured traffic, not peak or remaining bandwidth.
See [NVML device queries](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html)
and its [change log](https://docs.nvidia.com/deploy/nvml-api/620/change-log.html),
and [NVIDIA's monitoring example](https://github.com/NVIDIA/gpu-monitoring-tools/blob/master/bindings/go/nvml/nvml.go).
The throughput and ratios are implemented but not yet built or tested on A100.
On NVIDIA, the two new utilization metrics reuse the same NVML call and sample as
`ComputeActiveRatio` and `MemoryActiveRatio`. Raw percentages above 100 fail
independently; zero remains valid. For other backends, see the
[per-vendor metric matrix](telemetry-three-vendor-validation.md).
No HBM bandwidth, occupancy, Tensor Core or NVLink throughput is implemented.
See [validation and performance tools](telemetry-validation.md) for the opt-in
PCIe consistency experiment and low-overhead telemetry latency benchmark.
The appended IDs for SM activity, occupancy, tensor activity, memory controller
activity, memory throughput/bandwidth and NVLink throughput
are reserved and return `kNotImplemented` on NVIDIA. Their definitions and
the evidence required for implementation are in [resource metrics](telemetry-resource-metrics.md).

For PCIe generations 1 and 2 the capacity calculation uses 8b/10b; generations
3–5 use 128b/130b. For example Gen4 x16 is 31,507,692,307 B/s per direction.
This is a theoretical encoding-adjusted ceiling, not usable application
bandwidth, and does not subtract packet, flow-control or other protocol overhead.
Generation and width are separate observations and may change between calls;
their later software observation time is used for the derived result. Unknown
generations, including Gen6, are not converted. Neither this capacity nor its
difference with traffic is a promise of remaining bandwidth.
Ratios use separately queried throughput, generation and width; the readings
are not an atomic snapshot, and protocol overhead/traffic scope are not the same
as the theoretical line capacity. Ratios may exceed one and are not clamped.

## Timing

`observation_time_ns` is UTC Unix nanoseconds recorded by software after a
vendor call, or zero if no observation was made. It is not a hardware sample
time. For a cached `PciBusId`, it is the time of the original CUDA PCI lookup,
not the time of the latest query. `hardware_sample_time_ns` and
`sampling_window_ns` are zero (unknown)
in this version except the documented 20 ms window for NVIDIA PCIe throughput
and ratios. NVML utilization values summarize a hardware-dependent window;
the API used does not supply the exact window. NVML power can be instantaneous
or averaged depending on the GPU. Batch results are not an atomic snapshot.
Metrics obtained by one memory or utilization call share the result and
observation time. Duplicate metric requests reuse the first result in that call.
There is no background sampler or cross-query sample cache.

## Optional dependency and mapping

On Linux NVIDIA builds, CMake looks for `nvml.h` when
`INFINI_RT_ENABLE_NVML=ON` (default). If it is absent, the public API still
builds and NVIDIA metrics report `kLibraryUnavailable`. Set the option to OFF
to explicitly build the same fallback. The adapter resolves
`libnvidia-ml.so.1` and symbols at runtime; it is not a linked dependency and
consumers do not need NVML headers. Missing essential symbols or library report
unavailable; missing optional metric symbols report unsupported. Initialization
is performed once. The initialized NVML library and successful device handles
are retained until process exit, deliberately without `nvmlShutdown`/`dlclose`
to avoid racing active callers during static destruction. The OS reclaims them.
An initialization failure is retained for the process lifetime; retry requires
restarting the process. The per-device handle and PCI bus ID are cached after
successful UUID/MIG validation. Cache lookups take a short mutex; metric calls
do not hold it. Concurrent first queries may perform duplicate lookups, but only
successful mappings are cached. CUDA/NVML configuration and device topology are assumed
stable for the process lifetime; restart after device reset or reconfiguration.

CUDA's visible logical index is resolved to a PCI bus ID. The adapter looks up
the NVML physical handle by PCI ID, checks MIG mode is disabled or the GPU does
not support MIG,
and checks its UUID against the CUDA device UUID before caching the handle.
Missing MIG-mode verification, enabled MIG mode, or UUID mismatch returns
`kDeviceUnmappable`. This deliberately rejects all MIG-enabled GPUs; MIG support
is not implemented. No NVML ordinal fallback is used. CUDA_VISIBLE_DEVICES
filtering and reordering were verified on the A100 setup described above and
should also be validated on other target environments.

On Linux, an existing `LD_LIBRARY_PATH` may select an older `libinfinirt.so`
before the new build's RUNPATH. When running the example directly, prepend the
build library directory for that command, preserving the existing paths:

```sh
LD_LIBRARY_PATH="/tmp/infinirt-telemetry-build/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  /tmp/infinirt-telemetry-build/infinirt_telemetry_example 0 --threads
```

CTest prepends the appropriate build or test-install library directory for each
test process. This does not change the shell environment or any existing install.

## ABI

`MetricRequest`, `MetricResult`, enum representations and numeric values are V1
and must not change. New metric IDs may be appended using unused numeric values.
A future change to either structure, array stride, or existing type/meaning
requires new versioned types and a new query entry point. This API uses C++17
and follows the same compiler/C++ ABI requirements as the existing library; it
is not a C ABI.
