# Ascend telemetry investigation

A preliminary Ascend adapter has been written from published SDK documentation.
Its current target is Atlas A2 / 910B with CANN 9.0, and it is unverified. Neither the adapter nor the independent
[DCMI probe](../../examples/telemetry/ascend_dcmi_probe.cc)
has yet been compiled with the target 910B / CANN 9.0 SDK or run on the device.
The probe makes bounded, read-only queries with DCMI card/device IDs chosen explicitly
by the operator; it does not set an ACL device, allocate device memory, launch
work, synchronize, reset a device, or change global configuration. It loads the
operator-specified real DCMI shared library at runtime and derives function
pointer types from the installed `dcmi_interface_api.h`. It is not part of the
InfiniRT build or installation and adds no dependency.

## Atlas A2 / 910B development status

The adapter implements `DeviceName` (chip name), `PciBusId` (DCMI BDF),
`ComputeUtilizationRatio` (type 13), `MemoryUsedRatio` (type 6 HBM capacity
utilization), `MemoryUtilizationRatio` (type 10 HBM bandwidth utilization),
`MemoryTotal`, `MemoryFree`, `MemoryClock`, `CoreClock`, power and temperature. Utilization values are
integer percentages normalized to 0–1, with values above 100 rejected. Type 6
is a vendor-reported, percentage-resolution capacity ratio; it need not equal
a ratio independently calculated from byte values. Type 10 is memory bandwidth
resource utilization, not memory capacity use, active-time percentage, or
measured bytes/s. Vendor sampling windows and hardware sample times are unknown.
The changes to types 6 and 10 have not been compiled with the target SDK,
executed in tests, or tested on hardware.

ACL user ID -> ACL logical ID -> DCMI card/chip -> DCMI logical ID is checked,
but a round trip does not establish whole-device versus vNPU scope. Therefore,
Ascend telemetry returns `kDeviceUnmappable` by default even when the IDs
match. Build with `-DINFINI_RT_ASCEND_WHOLE_DEVICE_CONFIRMED=ON` only after
independently confirming that every queried logical device maps to a whole
physical chip, including after changes to visibility or partitioning. This is
an operator assertion, not automatic detection.

DCMI documents type 10 as a meaningless zero in passthrough VMs and their
containers. It remains `kDeviceUnmappable` until the additional build option
`-DINFINI_RT_ASCEND_HBM_BANDWIDTH_SCOPE_CONFIRMED=ON` is set after independently
confirming the process cannot run in such an environment. This option does not
replace the whole-device gate, detect VM/container changes or guarantee that
the SDK implements type 10. Do not enable either assertion for unknown scope.

HBM total and free are obtained from `dcmi_get_device_hbm_info`: total is
`memory_size * 1024^2`, and free is `(memory_size - memory_usage) * 1024^2`
bytes. The public A2 document calls the size unit MB; this implementation
adopts a binary 1024^2 convention consistent with nvtop. The vendor document
does not explicitly define the binary multiplier. The `memory_usage` unit is
not stated there; Ascend MSPTI uses `memory_usage / memory_size`. Both the
unit interpretation and device-level scope require validation against the
actual 910B / CANN 9.0 SDK and `npu-smi`. Free is the device-level capacity
difference, not a guarantee of Runtime allocatable memory. Total zero, used
above total, and conversion overflow return `kQueryFailed`. The same HBM call
is reused for total, free, and frequency within one query; invalid capacity
values do not invalidate a successfully queried frequency.

The CANN `aclrtGetMemInfo` query is explicitly tied to the calling thread's
selected device, and is not used by this API. The stricter
`MemoryBandwidthUtilRatio` is not used because DCMI does not specify its
capacity baseline. PCIe link generation, width, throughput and capacity remain
unimplemented.

Sources: [A2 DCMI HBM](https://www.hiascend.com/doc_center/source/zh/HDK/2610/A2/A2DCMI/dcmi_050.html),
[A2 DCMI utilization](https://www.hiascend.com/doc_center/source/zh/HDK/2610/A2/A2DCMI/dcmi_055.html),
[ACL user/logical mapping](https://www.hiascend.com/document/detail/zh/canncommercial/900/API/runtimeapi/aclcppdevg_03_0051.html),
[Ascend MSPTI definitions](https://github.com/Ascend/mspti/blob/master/csrc/include/mspti_pm_sampling.h),
[nvtop Ascend implementation](https://github.com/Syllo/nvtop/blob/master/src/extract_gpuinfo_ascend.c).

## Current architecture and mapping

`WITH_ASCEND` currently links ACL and an Ascend HAL selected by
`src/CMakeLists.txt`; its Runtime initializes ACL, maps device count to
`aclrtGetDeviceCount` and currently returns unsupported from `MemGetInfo`.
Telemetry dispatch has an optional DCMI adapter. In addition to power and
temperature, it provides chip name, PCI BDF, NPU utilization, HBM capacity used
ratio, HBM total/free, HBM bandwidth utilization, HBM frequency and AI Core
frequency when SDK declarations and runtime symbols are present. Other metrics return `kNotImplemented`.
No Runtime or CRTP change is needed for this adapter.

The adapter is compiled only if the installed ACL and DCMI headers declare all
required functions. It checks the visible device count using the existing
explicit-backend Runtime call, obtains the ACL logical ID from the user ID,
resolves it to DCMI card/chip IDs, and checks the reverse DCMI logical ID before
reading metrics. It never falls back to assuming matching ordinals. Missing
mapping symbols or a mismatch report `kDeviceUnmappable`. `libdcmi.so` and
symbols are loaded at runtime and are retained for process lifetime; no DCMI
library is a new link dependency. A missing DCMI header or runtime library is
reported as `kLibraryUnavailable`; an SDK missing declarations for the mapping
reports `kNotImplemented`; a missing metric symbol reports `kNotSupported`.
Vendor query failures carry their raw return code and `kQueryFailed` because
individual error meanings have not been established for the target SDK.

The power path uses 0.1 W units and temperature uses degrees C, as described by
the published DCMI API reference for 310B/A2. **The 310P SDK and hardware have
not confirmed these units, API availability, initialization, or mapping.**
The adapter must be treated as experimental until target SDK build and device
validation. It does not infer hardware sample times or windows. The first call
can initialize ACL via the existing `GetDeviceCount(Device::Type, ...)` path;
it does not select or synchronize a device. This behavior and shared process
lifetime require confirmation on the actual CANN release.

Do not assume `Device::index()` equals DCMI card ID, chip ID, or global physical
ID. ACL documents that user, logical and physical IDs can differ with
`ASCEND_RT_VISIBLE_DEVICES` and container visibility. Newer ACL documentation
lists `aclrtGetPhyDevIdByUserDevId` and `aclrtGetLogicDevIdByUserDevId`; DCMI
also offers card/device lookup by logical or physical ID in some versions.
Check the installed headers, library symbols and 310P behavior. Mapping must
fail explicitly when it cannot be established; no ordinal fallback. See the
[ACL device ID documentation](https://www.hiascend.com/document/detail/en/CANNCommunityEdition/910/API/runtimeapi/aclcppdevg_03_2286.html)
and [DCMI mapping example](https://www.hiascend.com/doc_center/source/zh/Atlas%20200I%20A2/24.1.0/re/api/Atlas%20A2%20%E6%99%BA%E8%83%BD%E8%BE%B9%E7%BC%98%E7%A1%AC%E4%BB%B6%2024.1.0%20DCMI%20API%E5%8F%82%E8%80%83.pdf).
The cited DCMI guide is for a different product: its API is an investigation
lead, not evidence of 310P support or identical container semantics.

## Candidate SDK capabilities

| Resource | Candidate API | Status / interpretation |
| --- | --- | --- |
| Device count and identity mapping | ACL `aclrtGetDeviceCount`, ID mapping APIs; DCMI `dcmi_get_device_logic_id` | SDK/version and namespace mapping require target validation |
| Name and unique identifier | DCMI chip/board identifiers | Chip name implemented; UUID not implemented; target scope requires validation |
| Memory total/free | DCMI `dcmi_get_device_hbm_info` | Implemented with binary MB assumption; 910B SDK and hardware validation pending |
| Compute activity | DCMI `dcmi_get_device_utilization_rate`, ACL `aclrtGetDeviceUtilizationRate` | Probe requests DCMI types 2, 13 as raw values. AI Core occupancy is not automatically equivalent to NVML time with kernel execution; ACL reports separate cube/vector/AI CPU utilization |
| Memory utilization | DCMI utilization types 1 and 5 | Raw diagnostics only: capacity use and memory bandwidth are not memory read/write active time |
| PCIe throughput/capacity | DCMI `dcmi_get_pcie_link_bandwidth_info`, device PCIe information | Documented for some products, support and statistics for 310P not verified |
| Power, temperature, frequency | DCMI power/temperature/frequency | Adapter implemented; target SDK build and hardware verification outstanding |

Some ACL versions warn utilization values are meaningless under profiling or
virtualization, and memory utilization is reserved. See
[ACL utilization restrictions](https://www.hiascend.com/doc_center/source/en/canncommercial/700/inferapplicationdev/aclcppdevg/aclcppdevg_03_0036.html).
[DCMI utilization definitions](https://www.hiascend.com/document/detail/zh/Atlas%20200I%20A2/2550/re/api/topic_0000002513346503.html)
and [memory](https://www.hiascend.com/document/detail/zh/Atlas%20200I%20A2/253RC1/re/api/api_049.html)
are from other product guides and do not guarantee this 310P's behavior.

## Read-only environment checks on the Ascend host/container

Run under the account and environment intended to use the NPU; no install,
configuration change or GPU/NPU workload is required. These commands are
individual commands and do not exit the interactive shell on error.

```sh
uname -a
command -v npu-smi
npu-smi info
ls -l /dev/davinci* /dev/devmm_svm /dev/hisi_hdc 2>/dev/null
printf 'ASCEND_HOME_PATH=%s\nASCEND_RT_VISIBLE_DEVICES=%s\n' \
  "$ASCEND_HOME_PATH" "$ASCEND_RT_VISIBLE_DEVICES"
find /usr/local/Ascend /usr/include /usr/lib /opt \
  \( -name 'dcmi_interface_api.h' -o -name 'acl.h' -o -name 'libdcmi.so*' -o -name 'libascendcl.so*' \) \
  -print 2>/dev/null | head -100
ldconfig -p 2>/dev/null | grep -E 'libdcmi|libascendcl' || true
```

Record driver/CANN versions via the installed tools and their version files.
Do not infer DCMI identifiers solely from `npu-smi` output: verify the header,
tool documentation and SDK mapping. Note whether this is a host, privileged
container, normal container or virtual NPU; visibility and permission behavior
can differ. Use a **real driver library**, not a toolkit stub.

## Build and run the standalone Probe

After identifying the actual header directory and real library, from the
InfiniRT source root (replace both placeholders):

```sh
DCMI_INCLUDE_DIR=/actual/directory/containing/dcmi_interface_api.h
DCMI_LIBRARY=/actual/path/to/real/libdcmi.so
grep -nE 'dcmi_init|dcmi_get_device_logic_id|dcmi_get_device_utilization_rate|dcmi_get_device_temperature|dcmi_get_device_power_info|dcmi_get_device_memory_info_v3|dcmi_get_memory_info_stru|dcmi_get_device_chip_info|dcmi_chip_info|dcmi_get_device_frequency|dcmi_freq_type' \
  "$DCMI_INCLUDE_DIR/dcmi_interface_api.h"

g++ -std=c++17 -O2 -I"$DCMI_INCLUDE_DIR" \
  examples/telemetry/ascend_dcmi_probe.cc -ldl -o /tmp/infinirt-ascend-dcmi-probe
```

If all the V3 memory function, structure and fields are declared by this
matching SDK, add `-DINFINI_ASCEND_PROBE_MEMORY_V3` to the compile command.
Likewise, `-DINFINI_ASCEND_PROBE_CHIP_INFO` and
`-DINFINI_ASCEND_PROBE_FREQUENCY` opt into the chip and frequency queries when
their declarations and structure fields match this probe. Type numbers are
diagnostics from published SDK examples, not assumed supported on 310P.
If a declaration used by the base probe is absent or differs, capture the
compiler error and installed declaration; do not guess a prototype. Confirm
the supplied IDs through the local SDK. The example IDs below are placeholders:

```sh
/tmp/infinirt-ascend-dcmi-probe "$DCMI_LIBRARY" DCMI_CARD_ID DCMI_DEVICE_ID
```

For example, only if the local tools identify card 0 / chip 0, replace the last
two placeholders with `0 0`. The probe reports each DCMI return code separately;
values are printed only on success, and CPU observation time is not a hardware
sample time. Its `util_type` results are diagnostics, not public telemetry
values. It deliberately does not fabricate UUID, memory units, PCIe rates or
statistical windows. Run this only when the user schedules target validation;
the offline-developed adapter and probe remain unverified until then.
