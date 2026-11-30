# Hardware Telemetry API (V1)

## Overview

The telemetry API queries an explicit `infini::rt::Device` independently of
Runtime's current backend and device. It is synchronous, read-only, and does
not select a device, synchronize it, or allocate device memory. It is exported
from `infinirt` and requires no vendor management SDK in consumer headers.
Support varies by device, driver, SDK, permissions and configuration.

## Usage

```cpp
#include <infini/rt/telemetry.h>
#include <iostream>

namespace rt = infini::rt;
namespace tel = infini::rt::telemetry;

int main() {
  tel::MetricRequest requests[] = {
      {tel::MetricId::kMemoryFree},
      {tel::MetricId::kComputeUtilizationRatio},
  };
  tel::MetricResult results[2]{};
  auto status = tel::Query(rt::Device{rt::Device::Type::kNvidia, 0},
                           requests, 2, results);
  if (status != tel::QueryStatus::kSuccess) return 1;
  if (results[0].status == tel::MetricStatus::kSuccess)
    std::cout << "Free memory (B): " << results[0].uint64_value << '\n';
  if (results[1].status == tel::MetricStatus::kSuccess)
    std::cout << "Compute utilization: " << results[1].double_value << '\n';
  return 0;
}
```

For an optional example, configure `INFINI_RT_BUILD_TELEMETRY_EXAMPLE=ON`
and run `infinirt_telemetry_example 0 --backend=nvidia`. Other supported
backend arguments are `moore`, `metax`, `iluvatar`, `ascend` and `hygon`.

## API Reference

`Query(device, requests, count, results)` accepts arrays of `count` nonoverlapping
`MetricRequest` and `MetricResult` elements. Both may be null when `count` is
zero; otherwise both must be non-null. Results are initialized and correspond
positionally to requests. When `requests` is null and `results` is not, output
elements are initialized even though the overall status is invalid argument.
Unknown IDs are reported per metric. A nonnegative out-of-range index is
validated only when the corresponding backend path can query a device count.

`QueryStatus::kSuccess` means processing completed; check each `MetricStatus`
before reading the indicated `ValueType` field. A measured zero is valid.
`backend_error` carries a raw vendor error where available, not a portable code.
Strings are NUL-terminated in the fixed 128-byte field.

## Metric Definitions

IDs and layout are frozen. `uint64` values use `uint64_value`, ratios and power
use `double_value`, and strings use `string_value`. Ratios are fractions,
except that PCIe throughput/capacity ratios can exceed one.

| Metric ID (`k` prefix) | Type / unit | Meaning |
| --- | --- | --- |
| DeviceName, DeviceUuid, PciBusId | string | Device name, vendor UUID, and PCI address; Ascend name is the DCMI chip name |
| MemoryTotal, MemoryFree | uint64, B | Device memory total and free capacity; free does not guarantee allocatable memory |
| MemoryUsedRatio | double, ratio | Capacity used / total; reservations and rounding depend on backend |
| ComputeActiveRatio | double, ratio | Fraction of NVML's sample interval with at least one GPU kernel executing |
| MemoryActiveRatio | double, ratio | Fraction of NVML's sample interval with global memory read/write activity, not bytes/s |
| ComputeUtilizationRatio | double, ratio | Vendor-reported device or principal compute-engine utilization; not occupancy, FLOPS or remaining compute capacity |
| MemoryUtilizationRatio | double, ratio | Vendor-reported memory-access activity or resource utilization, not capacity consumption or measured bytes/s |
| CoreClock, MemoryClock | uint64, MHz | Current compute core and memory clock; Ascend CoreClock is AI Core |
| PowerUsage, PowerLimit | double, W | Current power and configured power limit |
| ChipTemperature | uint64, °C | Chip temperature |
| PcieTxThroughput, PcieRxThroughput | uint64, B/s | Device-relative transmitted and received PCIe throughput |
| PcieLinkGeneration, PcieLinkWidth | uint64 | Current negotiated generation and lane count |
| PcieLinkPayloadCapacity | uint64, B/s | One-direction theoretical line capacity after physical encoding and before protocol overhead, Gen 1–5 |
| PcieTxBandwidthRatio, PcieRxBandwidthRatio | double, ratio | Throughput divided by the theoretical one-direction encoded capacity |
| ComputeUnitActiveRatio, ComputeUnitOccupancyRatio, TensorActiveRatio | double, ratio | Reserved for separately defined measured compute activity and occupancy; not implemented |
| MemoryControllerActiveRatio, MemoryBandwidthUtilRatio | double, ratio | Reserved for measured controller activity and throughput against a defined capacity baseline; not implemented |
| MemoryReadThroughput, MemoryWriteThroughput | uint64, B/s | Reserved for measured device-memory bytes/s by direction; not implemented |
| NvlinkTxThroughput, NvlinkRxThroughput | uint64, B/s | Reserved for NVLink traffic by direction; not implemented |

PCIe Gen 1–2 uses 8b/10b, Gen 3–5 uses 128b/130b; Gen 6+ is not
converted. Capacity and throughput are not guaranteed available bandwidth.
Ratios are not bus busy-time measurements and are not clamped. Different SDK
calls in a batch do not form an atomic snapshot.

## Backend Support

`Yes` means implemented, conditional on the SDK, device and permissions;
it does not imply hardware validation. `—` means not implemented.

| Metric group | NVIDIA | Moore Threads | MetaX | Iluvatar | Ascend | Hygon |
| --- | --- | --- | --- | --- | --- | --- |
| Name / UUID / PCI ID | Yes | Yes | Yes | Yes | Name / PCI ID only | Name / PCI ID only |
| Memory total / free / used ratio | Yes | Yes | Yes | Yes | Yes, HBM | Yes, VRAM |
| Compute utilization | Yes | Yes | Yes | Yes | Yes, NPU | Yes, device busy |
| Memory utilization | Yes | — | — | Yes | Yes, HBM bandwidth | Yes, memory busy |
| Compute / memory active-time ratios | Yes | — | — | — | — | — |
| Core / memory clock, power, temperature | Yes | Yes | Yes | Yes | Yes | Yes |
| Power limit | Yes | — | — | — | — | Yes |
| PCIe generation / width / capacity | Yes | Yes | Yes | Yes | — | Yes |
| PCIe TX/RX throughput / ratios | Yes | — | Yes | Yes | — | — |

NVIDIA uses NVML utilization for both the generic and NVML active-time
metrics. MTML compute utilization represents the graphics core, which can
include compute workloads. MetaX's GPU utilization has an undocumented
sampling method. Iluvatar uses its IXML utilization fields. Ascend's generic
memory metric uses DCMI HBM bandwidth utilization, not HBM capacity or
active-time utilization.

Hygon RSMI reports device busy time when any sub-block is working; this is a
coarse device-level proxy, not necessarily compute-only utilization. Its memory
busy percentage is documented as time during which device memory is in use;
it is not capacity occupancy or measured bandwidth. VRAM free is total minus
used. RSMI system and memory clocks are converted from Hz, average power and
power cap from microwatts, and edge temperature from millidegrees Celsius.
PCIe generation comes from the current transfer rate, not the frequency-array
index. RSMI's PCIe throughput header describes bytes over one second, but the
official HCU DCGM code multiplies those values by maximum packet size. Until
the discrepancy is resolved, PCIe throughput and ratios are not implemented.
RSMI's integer unique ID is not exposed as a UUID.

NVIDIA PCIe throughput uses the NVML KB/s contract, interpreted as 1000 B/s
per KB/s, with a documented 20 ms interval. Iluvatar IXML KB/s and MetaX
MXSML KBytes/s use the same decimal convention; their direction, traffic scope,
window and unit behavior still require target SDK and hardware verification.
For MetaX, TX/RX direction is inferred from the device-scoped counter names.
Ascend HBM total/free uses DCMI `memory_size` and `memory_usage`, interpreted
as units of 1024² bytes. That convention and device scope require validation
against the target SDK and `npu-smi`. Its capacity ratio uses the separately
reported, percentage-resolution DCMI type 6 value.

CPU telemetry metrics are unsupported. Cambricon, T-Head and Mars
telemetry adapters are not implemented. Basic NVIDIA metrics and PCIe link
capacity were previously checked on A100; the current code and newer PCIe
throughput implementation require regression. The other adapters have not
been validated against complete target SDKs and devices.

## Status Codes

Overall `QueryStatus` is `kSuccess`, `kInvalidArgument`, `kInvalidDevice` or
`kError`. Metric statuses are `kSuccess`, `kNotSupported` (unknown metric,
missing optional symbol or vendor unsupported), `kBackendNotEnabled`,
`kLibraryUnavailable`, `kNotImplemented`, `kPermissionDenied`, `kQueryFailed`
and `kDeviceUnmappable`. These statuses apply independently to each requested
metric, so one failed metric does not prevent others from succeeding. Missing
or incompatible SDK declarations, runtime libraries, or optional symbols can
produce different statuses depending on the backend and failure stage. For
example, an Ascend build that finds DCMI headers but lacks required adapter
declarations reports `kNotImplemented` for its candidate metrics; absent DCMI
headers report `kLibraryUnavailable`. `backend_error` is diagnostic and may be
zero when no backend error code is available.

## Sampling and Concurrency

`observation_time_ns` is software UTC Unix nanoseconds after observation, or
zero when unknown; a cached PCI ID keeps its original observation time.
`hardware_sample_time_ns` and `sampling_window_ns` are zero when unknown.
NVIDIA PCIe throughput reports the documented 20 ms window. NVML utilization
has a device-dependent window; exact sample time and freshness are unavailable.
Query frequency is not the hardware refresh frequency. The official HCU
exporter reports approximately one second per RSMI device busy query on its
measured environment; real overhead and sampling behavior vary by driver and
device. Request only required metrics on latency-sensitive paths.

Calls with independent output arrays may run concurrently. The NVIDIA handle
cache uses a mutex only for mapping; Moore, MetaX, Iluvatar and Hygon serialize queries
on the same mapped device. Ascend does not add per-device serialization;
concurrent DCMI behavior requires target SDK validation. Vendor libraries and
successful mappings are retained for process lifetime to avoid teardown races;
initialization failures may require process restart. Restart after device
visibility, topology, partition, or device-reset changes. Lazy mapping can
allocate host memory; there is no background sampling thread.

## Build and Dependencies

Telemetry is part of `infinirt` for every build. Management headers are private
and management libraries are loaded dynamically; they are not required by an
installed consumer. `INFINI_RT_ENABLE_NVML=OFF` disables the NVIDIA adapter.
Optional MTML, MXSML, IXML, DCMI and RSMI headers are detected at configuration time;
a missing adapter does not disable the existing Runtime. Their per-metric
symbols are resolved at runtime. Some SDK compatibility checks require a set
of declarations before compiling the adapter, even if an individual metric
would not be queried. No DCGM or CUPTI dependency is added.

When automatic header discovery does not find an installed management SDK,
pass the applicable CMake cache variables as directories containing the named
headers (the two MetaX headers may be in the same directory):

| CMake variable | Header |
| --- | --- |
| `INFINI_RT_NVML_INCLUDE_DIR` | `nvml.h` |
| `INFINI_RT_MTML_INCLUDE_DIR` | `mtml.h` or `mtml_2.2.0.h` |
| `INFINI_RT_MXSML_INCLUDE_DIR` | `MxSml.h` |
| `INFINI_RT_MXSML_EX_INCLUDE_DIR` | `MxSmlExtension.h` |
| `INFINI_RT_IXML_INCLUDE_DIR` | `ixml.h`, or `api.h` when the directory is explicitly supplied |
| `INFINI_RT_DCMI_INCLUDE_DIR` | `dcmi_interface_api.h` |
| `INFINI_RT_RSMI_INCLUDE_DIR` | `rocm_smi.h` and its SDK dependencies |

For example, add `-DINFINI_RT_DCMI_INCLUDE_DIR=/path/to/dcmi/include` to the
Ascend CMake configuration. Runtime SDK paths and libraries still follow the
existing backend configuration; these variables only locate management headers.

The NVIDIA adapter maps the CUDA-visible device by PCI address and UUID, and
rejects MIG-enabled or unverifiable devices. Moore checks UUID, PCI identity,
active virtual devices and MPC state. MetaX checks Runtime UUID against exactly
one non-virtual MXSML device and validates the management handle UUID. These
identity rules must be checked with the deployed SDK.

Hygon matches CUDA-visible PCI identities to exactly one RSMI PCI identity and
rejects duplicate BDFs and nonzero partition IDs. Neither check proves physical
device scope across virtual-device mechanisms. Hygon therefore returns
`kDeviceUnmappable` by default; set `INFINI_RT_HYGON_WHOLE_DEVICE_CONFIRMED=ON`
only after independently confirming every queried device is an unpartitioned
whole physical device. Recheck after topology or visibility changes. The SDK
headers are private, and `librocm_smi64.so` is dynamically loaded; it must be
in the loader search path, for example via an existing DTK environment.
The reference [RSMI declarations](https://github.com/HYGON-AI/hcu-dcgm/blob/02824fe989092bea7ce37dc48135b18fe2a1250d/pkg/dcgm/include/rocm_smi.h)
come from HCU DCGM commit `02824fe989092bea7ce37dc48135b18fe2a1250d`.
Target DTK build and hardware validation remain necessary.

Iluvatar cannot reliably detect partitions and returns `kDeviceUnmappable` by
default. Set `INFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED=ON` only after confirming
all queried devices are whole devices. Ascend validates the ACL/DCMI ID round
trip but cannot detect all vNPUs. It likewise fails closed unless
`INFINI_RT_ASCEND_WHOLE_DEVICE_CONFIRMED=ON` is set after independent
whole-device confirmation. DCMI type 10 returns a meaningless zero in PCIe
passthrough VMs and their containers, so Ascend memory utilization also requires
`INFINI_RT_ASCEND_HBM_BANDWIDTH_SCOPE_CONFIRMED=ON`, only after independently
excluding those environments. These build settings are assertions, not
runtime detection; re-evaluate them after deployment changes.

## Compatibility

V1 C++ enum values, structures and array element layouts are ABI-frozen. New
IDs can be appended; changing a structure, stride, existing value or meaning
requires a versioned type and query entry point. The C++ ABI and toolchain
requirements are the same as for the existing InfiniRT library. The public
header can be included independently and does not include management SDKs.
