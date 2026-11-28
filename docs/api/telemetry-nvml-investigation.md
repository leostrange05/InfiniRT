# Native NVML resource investigation

This investigation adds three **standalone, read-only probes**, not an NVML
telemetry backend change. They select an explicitly supplied NVML physical GPU
UUID; they do not use CUDA ordinals, initialize CUDA, launch work, synchronize a
device, or require DCGM/CUPTI. They dynamically load `libnvidia-ml.so.1` and
resolve functions using declarations from the installed `nvml.h`. They are not
installed or added to CTest. Device support and errors are reported at runtime.

## PCIe byte fields

The [NVML change log](https://docs.nvidia.com/deploy/nvml-api/latest/change-log.html)
introduces `NVML_FI_DEV_PCIE_COUNT_TX_BYTES` and `_RX_BYTES` with driver 555.
This is an API introduction, not a guarantee that all 555+ devices, vGPU, MIG
configurations or fields support them. Query each field's `nvmlReturn`; an
overall `NVML_SUCCESS` is insufficient. NVIDIA calls them transmit/receive
bytes and says they may wrap, but the cited field descriptions do not specify
the actual counter modulus, reset conditions, packet/payload scope, device
support matrix, counter refresh period or timestamp relationship to the
underlying hardware refresh. Determine actual `valueType` from each result;
the union type is not proof of the hardware counter's effective width.
[Field definitions](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlFieldValueEnums.html),
[field query](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlFieldValueQueries.html).

`nvmlFieldValue_t.timestamp` is a **CPU timestamp** in microseconds since the
Unix epoch; `latencyUsec` is time spent updating the field within NVML, not a
hardware measurement window. A new CPU timestamp does not prove a new hardware
sample. [Field structure](https://docs.nvidia.com/deploy/nvml-api/latest/api/structnvmlFieldValue__t.html).

A prospective rate is `(bytes2 - bytes1) / elapsed_seconds`. It is valid only
when documented counter scope, continuity, wrap modulus, reset detection,
sample times and freshness are sufficient. An increase does not prove no
reset or intervening wraps, and a decrease cannot distinguish reset from wrap.
An undocumented maximum interval cannot eliminate multiple wraps. Thus this
revision deliberately does **not** implement a generic B/s rate or PCIe ratio
from the counters. A probe prints unsigned raw values and *candidate* deltas;
it does not interpret the latter as measured throughput. A zero increment is
legitimate and does not establish that the counter refreshes continuously.

If sufficient official guarantees become available, an adapter would need a
baseline per device and direction, explicit first-sample/unavailable states,
error and timestamp validation, reset/wrap handling based on the documented
modulus, and a short per-device lock or equivalent to serialize updates.
Duplicate requests within one batch should share a read; concurrent calls must
not reorder a baseline. Snapshot timestamps and elapsed interval must be
represented accurately; an on-demand Query must not wait for the next sample.
Capacity ratios would divide a valid B/s rate by the explicitly documented
one-direction encoding-adjusted capacity, with protocol/scope differences and
non-atomic link changes called out. Neither a ratio nor capacity minus traffic
guarantees remaining bandwidth. The existing V1 result structure cannot express
all first-sample/staleness conditions precisely; use a versioned extension if
needed rather than altering V1 layout or interpreting failure as zero.

The older `nvmlDeviceGetPcieThroughput` reports KB/s from a 20 ms interval for
fully supported Maxwell or newer devices and is documented as unsupported in
vGPU VMs. The API page does not explicitly define the KB multiplier. The NVML
change log also records a reverted fix for a previously reported 1000x issue;
it does not provide a complete universal device/driver correction table.
[NVIDIA's monitoring example](https://github.com/NVIDIA/gpu-monitoring-tools/blob/master/bindings/go/nvml/nvml.go)
converts the reported KB/s to MB/s by dividing by 1000. Under decimal SI
prefixes this implies 1000 B per KB; the adapter follows that contract without
a driver-specific workaround. This inference has not yet been validated with
the new adapter on A100. An A100 transfer experiment is an optional
consistency check, never a source of universal coefficients.
[Device queries](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html).

## GPM

The [GPM API](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlGpmFunctions.html)
documents fully supported Hopper or newer devices. `nvmlGpmQueryDeviceSupport`
returns device capability; success with `isSupportedDevice=0` is different
from an API error or missing symbol. It does not prove every metric works.
The A100 is not assumed to support GPM. The probe only queries support and does
not allocate sample buffers or enable/change streaming.

| GPM metric | Official meaning | Possible public mapping; not implemented |
| --- | --- | --- |
| `SM_UTIL` | Percentage of SMs busy | Compute-unit activity, after scope/averaging compatibility review |
| `SM_OCCUPANCY` | Active warps versus theoretical maximum, percent | Occupancy; not FLOPS |
| `ANY_TENSOR_UTIL` | Percentage of time SMs perform any tensor operations | Tensor active, subject to semantic review |
| `DRAM_BW_UTIL` | Percentage of DRAM bandwidth used versus theoretical maximum | Bandwidth ratio only after clarifying baseline/scope; not read/write byte rates |
| `PCIE_TX_PER_SEC`, `PCIE_RX_PER_SEC` | From/to GPU in MiB/s | Potential B/s after documented MiB conversion; device support and field scope still need validation |
| `NVLINK_*` | Aggregate/per-link metrics; definitions differ by ID | No generic mapping until each field's units and scope are checked |

See the [GPM metric definitions](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlGpmEnums.html).
The actual calculation function is `nvmlGpmMetricsGet` (plural), despite some
prose referring to `nvmlGpmMetricGet`. Allocate two `nvmlGpmSample_t` buffers
using `nvmlGpmSampleAlloc`, populate them using `nvmlGpmSampleGet`, specify
requested metric IDs and structure version, then call `nvmlGpmMetricsGet`;
inspect each metric's status, and free both buffers. The documentation says
the sample calls should be more than 100 ms apart due to internal refresh.
This is not a guarantee of a particular refresh period or exact hardware
window. Per-device lifecycle, concurrent callers, resource conflicts, timestamps,
MIG scope and overhead require further SDK and hardware validation before any
formal adapter. Do not change streaming state as a side effect of a capability
probe.

## Driver-maintained samples

`nvmlDeviceGetSamples` retrieves driver-buffered GPU utilization, memory
utilization, power or clock samples on supported Kepler-and-newer devices.
It accepts the previous sample's CPU timestamp as a cursor; zero requests the
buffer, and no newer entries may return `NVML_ERROR_NOT_FOUND`. The API's
two-call size/read sequence can race newly arriving samples; the probe reports
errors instead of claiming a complete sequence. Its first query can include
historical buffered samples. Sample timestamp differences can describe observed
sample spacing, but do not prove a hardware-origin timestamp, exact statistics
window, or a guaranteed future update period. The public documentation calls
`nvmlSample_t.timeStamp` a CPU microsecond timestamp without specifying its
epoch there, so the probe does not calculate absolute age using a guessed clock
origin. Poll frequency, sample frequency and utilization window are distinct.
GPU/memory utilization samples are documented as unavailable on MIG-enabled
GPUs. Unlike current `nvmlDeviceGetUtilizationRates`, sample reads can return
multiple timestamped recent samples; neither is SM occupancy. The sample probe
prints power as the raw unsigned value until the applicable unit is established
from an official per-sample specification. [Device queries](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html),
[sample structure](https://docs.nvidia.com/deploy/nvml-api/latest/api/structnvmlSample__t.html).

## Build and read-only run

No NVML runtime or headers are added as InfiniRT dependencies. In a Linux
container with an NVML header, compile these standalone programs manually:

```sh
cd /workspace/InfiniRT-telemetry/InfiniRT
NVML_INC=/usr/local/cuda-12.9/targets/x86_64-linux/include
g++ -std=c++17 -O2 -I"$NVML_INC" examples/telemetry/nvml_pcie_counter_probe.cc -ldl -pthread -o /tmp/infinirt-nvml-pcie-probe
g++ -std=c++17 -O2 -I"$NVML_INC" examples/telemetry/nvml_gpm_probe.cc -ldl -o /tmp/infinirt-nvml-gpm-probe
g++ -std=c++17 -O2 -I"$NVML_INC" examples/telemetry/nvml_samples_probe.cc -ldl -pthread -o /tmp/infinirt-nvml-samples-probe
```

Select an actual **physical** GPU UUID from `nvidia-smi`; NVML UUID selection
is independent of `CUDA_VISIBLE_DEVICES` and is not a CUDA logical ordinal.
Confirm the GPU is suitable for read-only observation on the shared server:

```sh
nvidia-smi --query-gpu=index,uuid,pci.bus_id,name --format=csv
GPU_UUID=GPU-REPLACE-WITH-ACTUAL-UUID
/tmp/infinirt-nvml-pcie-probe "$GPU_UUID"
/tmp/infinirt-nvml-gpm-probe "$GPU_UUID"
/tmp/infinirt-nvml-samples-probe "$GPU_UUID"
```

Repeat with the second UUID. The counter and samples probes each make six
bounded observations, separated by 500 ms; actual runtime can be longer due
to NVML calls. They do not generate transfers or kernels. Inspect API status,
individual field status, type and timestamps. `NOT_SUPPORTED`, `NOT_FOUND`,
missing symbols and partial results are evidence, not zero values. The two
probes use process-local temporary baselines only and do not claim the printed
candidate differences are portable rates. Results depend on all activity on
the physical GPU, including other users.

## A100 probe observations, November 28, 2026

The user supplied outputs from the above probes on two physical A100 80GB PCIe
GPUs, driver 575.57.08 and NVML 12.575.57.08. The outputs are consistent with
the probes introduced in `b45805b`; the pasted log does not itself include a
Git revision check or the compiler invocation. These short, read-only
observations do not validate other devices, driver versions or long-term
stability. The test did not inject traffic or launch a workload; observed
GPU-wide activity can include other users.

| Physical GPU, nvidia-smi index | PCIe fields 197/198 | GPM device query | GPU and memory sample interval, median | Power sample interval, median |
| --- | --- | --- | --- | --- |
| `e6c1d11c-4b89-2b5f-5f76-af2a970c76a7`, 0 | Both success, `type=1` unsigned int | Success, `isSupportedDevice=0` | 200.781 ms | 20.0705 ms |
| `1afeb16a-93de-e2f4-ad1d-d1667d5db370`, 1 | Both success, `type=1` unsigned int | Success, `isSupportedDevice=0` | 201.301 ms | 20.132 ms |

PCIe fields increased on all six 500 ms-spaced observations for both devices.
Their returned NVML type indicates a 32-bit unsigned *representation*, not a
documented counter modulus or reset guarantee. No counter decrease was seen.
The probe's candidate delta is not a verified throughput: these observations do
not identify wrap, missed wraps, reset behavior, counter freshness, traffic
scope, or an exact hardware interval. Do not use them to calibrate a conversion
or infer support on other GPUs. The two-field query `call_us` was 274–413 µs on
GPU 0 and 474–772 µs on GPU 1 over six calls each; these are end-to-end probe
observations on a shared machine, not latency guarantees.

Each GPU's first GPU/memory sample read returned 71 existing buffered samples;
subsequent 500 ms polls returned 2–3 samples. On GPU 0, 83 observed GPU sample
timestamp gaps ranged from 200.521 to 201.205 ms; GPU 1's 83 ranged from
200.808 to 202.030 ms. Memory samples had the same timestamps in this run.
Power returned 119 historical samples initially, followed by 25–26 per poll;
244 observed gaps on GPU 0 ranged 18.510–21.834 ms, and 243 gaps on GPU 1
ranged 19.318–20.849 ms. These are CPU sample timestamp spacings, not proven
hardware statistical windows or guaranteed sampling periods. Power is retained
as a raw unsigned value here; the per-sample unit remains to be established
from an applicable official definition. GPU/memory two-call probe latencies
were approximately 1.6–4.0 ms, power approximately 0.24–0.71 ms; the first
read may include historical data and logging was performed on a shared system.
These are not the existing NVML `Query` benchmark or DCGM performance results.

GPM was conclusively reported unsupported by the capability query for these
two devices in this environment. No GPM metrics were queried, and this result
does not rule out a different native interface on other GPU architectures.
