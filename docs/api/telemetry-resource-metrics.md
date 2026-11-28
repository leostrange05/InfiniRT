# Resource occupancy investigation

## Implementation and evidence

This change adds NVIDIA PCIe link generation, width, and theoretical
encoding-adjusted capacity. The user supplied a follow-up Linux build and
example output showing these metrics on two A100 GPUs; see
[validation](telemetry-validation.md). The non-MIG mapping correction has mock
coverage, but no hardware test on a GPU that reports MIG unsupported. CUDA logical ordinals are still mapped
through PCI ID and UUID, never assumed to be NVML or DCGM ordinals.

The following new enum IDs reserve semantics only. NVIDIA returns
`kNotImplemented`, including when NVML is unavailable, except for the PCIe
bandwidth ratio IDs implemented with NVML; no DCGM backend,
watch, sampler, or DCGM runtime dependency has been added. Older libraries see
these IDs as unknown. Enum additions do not change the V1 struct layout or the
stride of arrays. If freshness, stale/not-yet-sampled/counter-busy states or
source metadata cannot be accurately expressed in V1, use new versioned
structures and entry points; never reinterpret a V1 value or its zero timestamp.

| Public ID | Intended definition | Candidate source | State |
| --- | --- | --- | --- |
| ComputeActiveRatio | Time with at least one GPU kernel | NVML GPU utilization | Existing, A100 tested; not SM utilization |
| ComputeUnitActiveRatio | Average fraction of SM cycles with at least one assigned active warp; waiting warps count | DCGM profiling 1002 | Reserved; not implemented |
| ComputeUnitOccupancyRatio | Resident warps divided by maximum resident warps, averaged over SMs/time | DCGM profiling 1003 | Reserved; not implemented; not FLOPS utilization |
| TensorActiveRatio | Fraction of tensor pipe active cycles against the documented sustained-cycle basis | DCGM profiling 1004 | Reserved; not implemented |
| MemoryActiveRatio | Time with global memory reads or writes | NVML memory utilization | Existing, A100 tested; not bandwidth utilization |
| MemoryControllerActiveRatio | Fraction of cycles the device memory interface sends or receives | DCGM profiling 1005 | Reserved; not implemented; not byte bandwidth / peak |
| MemoryReadThroughput, MemoryWriteThroughput | Measured device-memory bytes/s by direction | No verified source yet | Reserved; not implemented |
| MemoryBandwidthUtilRatio | Measured bytes/s against an explicitly documented capacity baseline | No verified compatible source yet | Reserved; not implemented |
| PcieTxThroughput, PcieRxThroughput | GPU to host, host to GPU bytes/s | NVML 20 ms throughput | Implemented using the documented NVML contract; not yet A100 tested |
| PcieTxBandwidthRatio, PcieRxBandwidthRatio | Measured traffic divided by theoretical per-direction capacity | NVML throughput and current PCIe link | Implemented; not yet A100 tested |
| NvlinkTxThroughput, NvlinkRxThroughput | Real interconnect traffic by direction | DCGM profiling or NVML counters, semantics to verify | Reserved; not implemented; current A100 pair has no direct NVLink |

[NVIDIA's field definitions](https://docs.nvidia.com/datacenter/dcgm/latest/dcgm-api/dcgm-api-field-ids.html)
document 1002–1005. In DCGM 3.x these are called `PROF_SM_ACTIVE`,
`PROF_SM_OCCUPANCY`, `PROF_PIPE_TENSOR_ACTIVE`, `PROF_DRAM_ACTIVE`; newer
releases rename these (IDs remain the identification used here). Verify the
actual SDK version and definitions. DCGM PCIe fields 1009/1010 count GPU TX/RX
traffic including headers, while NVML defines TX/RX from the GPU perspective;
verify whether each SDK version reports counters, interval bytes, or rates
before comparing or converting. NVLink fields 1011/1012 similarly require
scope and unit verification. NVML reports PCIe throughput as KB/s over a
20 ms window but does not specify the KB multiplier in its API description;
its [change log](https://docs.nvidia.com/deploy/nvml-api/latest/change-log.html)
also records an earlier 1000x regression and revert. The original A100 probe
does not establish a multiplier. NVIDIA's own monitoring example uses decimal
1000 KB per MB, so the adapter uses 1000 B per KB following SI units; this is
an inference from that example and the public contract, not an experimental
coefficient. No driver-specific workaround is applied. Experiments check
consistency and cannot establish a universal coefficient. See the native probes in
[NVML investigation](telemetry-nvml-investigation.md).

## DCGM investigation and lifecycle

The supplied container inspection found neither `dcgmi`, `nv-hostengine`, a
`libdcgm.so*` under `/usr` or `/opt`, nor a running engine; it found DCGM
headers vendored by PyTorch/dynolog. That is not proof of a matching runtime or
an accessible host engine. It also does not prove there is no library or remote
engine elsewhere. Driver 575/A100 compatibility must be checked against the
specific installed DCGM release, runtime and host-engine versions; the headers
alone cannot establish this. Container device mounts, management capability,
permissions, endpoint accessibility, and version compatibility also need
validation. Do not install packages, start or stop a service, change permissions
or take over counters on the shared machine without authorization.

DCGM can connect to an existing standalone host engine or start an embedded
one. Embedded mode creates monitoring resources and has lifecycle and sharing
implications; this project does neither automatically. A future adapter needs
an explicit owner for connection, field groups, watches, last-sample cache,
cleanup and reference sharing. Profiling counters may conflict with Nsight,
CUPTI or other clients, and some combinations can be multiplexed or unavailable.
Do not pause another client's profiling or unwatch its resources. Handle
per-field status and DCGM blank sentinels, not just API return status. Watch
creation and counter contention must be reported, not converted to zero.
DCGM 3.1 documentation describes a 100 ms minimum and 1 s default for its
profiling sampling; these are version/device dependent, not a guarantee for
this installation. Record actual timestamp changes, query time, first valid
sample delay, age, sampling interval and monitoring overhead separately.
The DCGM field `ts` is its sample timestamp in Unix microseconds; it is not
proof that a hardware-origin timestamp or exact measurement window is known.
The existing V1 zero `hardware_sample_time_ns` and `sampling_window_ns`
continue to mean unknown.

Sources: [DCGM profiling](https://docs.nvidia.com/datacenter/dcgm/latest/learn/modules/profiling.html),
[3.1 profiling and sampling](https://docs.nvidia.com/datacenter/dcgm/3.1/user-guide/feature-overview.html),
[cached field API](https://docs.nvidia.com/datacenter/dcgm/latest/dcgm-api/dcgm-api-field-apis.html),
[field structure](https://docs.nvidia.com/datacenter/dcgm/3.1/dcgm-api/dcgm-api-data-structs.html),
[PCI-SIG encoding/rates](https://pcisig.com/sites/default/files/files/PCI-SIG-Seamless_Transition_to_PCIe_5.0_in_System_Implementations_FINAL.pdf).

## Non-invasive environment inspection

Inside the container, run individually:

```sh
command -v dcgmi
command -v nv-hostengine
find /usr /opt \( -name dcgm_agent.h -o -name dcgm_structs.h -o -name dcgmvalue.h -o -name 'libdcgm.so*' \) 2>/dev/null | head -80
ldconfig -p 2>/dev/null | grep 'libdcgm' || true
ps -ef | grep '[n]v-hostengine' || true
nvidia-smi --query-gpu=index,uuid,pci.bus_id --format=csv
```

The following standalone probe is built only by an explicit compiler command;
it is not linked into InfiniRT and is not registered in CTest. It requires
matching installed SDK headers and shared library. Compile after setting the
directory to the SDK's actual header directory (the vendored headers may be
incomplete or incompatible):

```sh
DCGM_INCLUDE_DIR=/path/to/matching/dcgm/include
g++ -std=c++17 -O2 -I"$DCGM_INCLUDE_DIR" \
  examples/telemetry/dcgm_cached_probe.cc -ldl -pthread \
  -o /tmp/infinirt-dcgm-cached-probe
```

The probe defaults to usage only. The following is **optional**, and requires
an already running, authorized compatible host engine and its library path.
It connects as a client and reads only existing cached fields 1002–1005 five
times; it does not watch, update, unwatch, pause profiling or start an engine.
This means data may all be missing unless an existing client watches the
fields. DCGM GPU ID is not a CUDA logical ordinal: independently verify its
UUID mapping first. This probe has not been compiled against the target SDK or
executed on hardware.

```sh
/tmp/infinirt-dcgm-cached-probe /actual/path/to/libdcgm.so 127.0.0.1:5555 0
```

It prints API and per-field status, type, DCGM timestamp, approximate sample
age if clocks agree, repeated timestamps, and a value only if nonblank. A
successful API call is not proof that any sample exists or is fresh. Different
host/client clocks can invalidate age. A changed timestamp does not alone
establish the hardware measurement window or isolate other clients' traffic.

## Validation plan after permission and SDK availability

1. Run the low-overhead existing telemetry and install-consumer tests, example,
   and latency benchmark. Compare PCIe negotiated generation/width with
   `nvidia-smi -q`; compare mapping and other metrics on both GPUs. New link
   capacity is a theoretical calculation, not a throughput measurement.
2. With an approved idle window, run the separately gated H2D/D2H consistency
   experiment in [validation](telemetry-validation.md#opt-in-active-pcie-consistency-experiment).
   Repeat across directions, rates and durations; retain raw samples, versions,
   timings and uncertainty. Observed directional changes cannot establish a
   conversion rule for other devices and drivers.
3. Once a compatible DCGM runtime is available and counter ownership agreed,
   test an independent watch lifecycle before implementing any adapter. Measure
   first valid sample delay, sample timestamp changes, age and missing/blank
   cases; check counter conflicts and compare monitoring on/off performance.
4. In a separately approved active window, test idle, low-SM and high-SM
   kernels, varied occupancy, Tensor Core GEMM, low- versus high-memory
   traffic and H2D/D2H. Use tools appropriate to the installed SDK; neither
   these workloads nor `dcgmproftester` run by default. Confirm GPU Active can
   remain high while SM active changes, occupancy changes with resident warps,
   tensor activity tracks GEMM, and DRAM activity differs from memory active.
   Repeat observations with controlled duration and record other users' traffic.

For a DCGM release that provides the documented `dcgmproftester12`, and only
after an idle GPU and monitoring ownership have been agreed, the following
are separate opt-in examples; check that release's `--help` first. Select a
verified **physical DCGM GPU ID**, not a CUDA logical index. Even with
`--no-dcgm-validation` the tool initializes embedded DCGM for enumeration,
uses GPU resources and writes result files. It suppresses its own profiling
watch, but does not provide a measurement unless an authorized existing
watcher collects the fields. Do not run this on the current shared server
without coordination. The commands are not tests registered in CTest:

```sh
dcgmproftester12 --help
mkdir -p /tmp/infinirt-dcgm-experiments
cd /tmp/infinirt-dcgm-experiments
dcgmproftester12 -i 0 -t 1002 -d 5 --no-dcgm-validation
dcgmproftester12 -i 0 -t 1003 -d 5 --no-dcgm-validation
dcgmproftester12 -i 0 -t 1004 -d 5 --no-dcgm-validation
dcgmproftester12 -i 0 -t 1005 -d 5 --no-dcgm-validation
```

These are vendor workloads, not yet executed or validated here; choose the
binary version as directed by the installed tool and driver, and verify each
field actually ran rather than relying on process exit code. Each command may
write or overwrite files in its current directory. For stepped versus maximal
SM activity and occupancy, inspect the installed version's `--target-max-value`
behavior. See the [tool reference](https://docs.nvidia.com/datacenter/dcgm/latest/reference/command-line-reference/dcgmproftester.html).

Until the new metrics, freshness semantics and overhead are tested on the
target platform, this API supplies useful base signals but is not sufficient
alone as a validated real-time compute/memory/communication occupancy source.
