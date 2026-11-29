# Moore Threads, MetaX and Iluvatar telemetry: development and lab validation

These adapters are **preliminary**. No MUSA, MACA or CoreX runtime SDK, vendor
management library, or target hardware was available to the developer. The
public management headers below were compiled with small Runtime and loader
substitutes on Windows/MinGW; this is not a Linux SDK build, ABI compatibility
test, or hardware validation. No production deployment should rely on the
values until the exact lab SDK, driver, device and virtualization scope have
been validated. The normal Runtime remains usable without management headers or
libraries. All three adapters are Linux-only and load management libraries at
runtime; no management SDK is exposed in public headers or linked by consumers.

## Evidence and implementation matrix

`P` = implemented provisionally; `P*` = that result also has a passing mock
assertion; `—` = not implemented. Every `P` below is untested on a real SDK
runtime and real GPU. Mock coverage does not prove SDK or device compatibility.

| Metric | Moore / MTML | MetaX / MXSML extension | Iluvatar / IXML |
| --- | --- | --- | --- |
| Name, UUID, PCI bus ID | P | P | P |
| Memory total, free, used ratio | P*: total and used; free = total − used | P*: byte-valued memory structure | P*: byte-valued memory structure |
| Device compute active ratio | —: MTML describes graphics-core utilization, but not its statistical meaning | —: extension does not document measurement semantics | —: binding header contains NVIDIA-specific text; actual semantics not established |
| Memory access active ratio | —: MTML memory utilization is ambiguous | —: extension does not specify time vs. capacity | —: actual statistics not established |
| Generic compute utilization | P*: `mtmlGpuGetUtilization`, graphics core including compute workloads | P*: `mxSmlExDeviceGetUtilization.gpu` | P*: `nvmlDeviceGetUtilizationRates.gpu` |
| Generic memory access utilization | —: cannot exclude capacity occupancy | —: cannot distinguish capacity usage from access activity | P*: `nvmlDeviceGetUtilizationRates.memory`, vendor binding describes read/write activity |
| Power usage | P*, mW / 1000 | P*, mW / 1000 | P*, according to IXML binding's mW declaration |
| Chip temperature | P, nonnegative integer °C | P, °C | P, °C according to binding |
| Core and memory clocks | P, MHz | P, MHz | P, MHz according to binding |
| Current PCIe generation and width | P / P | P / P, from documented GT/s and lanes | P / P |
| PCIe encoded link capacity | P*, Gen 1–5 | P*, Gen 1–5 | P*, Gen 1–5 |
| PCIe TX/RX and ratios | —: no documented MTML throughput API found | P*: extension KBytes/s × 1000; direction and unit require real SDK/device confirmation | P*: IXML KB/s × 1000; direction and unit require real SDK/device confirmation |
| Other metrics | — | — | — |
| Public management header used offline | MTML 2.2.0 | MXSML 2.3.1 and extension in `go-mxsml` | `go-ixml/pkg/ixml/api.h` |
| Mock coverage | identity mismatch, virtual/MPC rejection, memory/zero ratio, compute utilization, missing symbol/library, invalid data, power, concurrency | identity, virtual-mode rejection, memory reuse, compute utilization, PCIe throughput/ratio, missing symbol/library, invalid data, power, concurrency | identity mismatch, scope gate, compute/memory utilization, PCIe throughput/ratio, memory reuse, missing symbol/library, invalid data, power, concurrency |
| Full vendor SDK build / hardware | no / no | no / no | no / no |

The provisional Moore memory ratio is `used / total`; this equals
`(total - derived_free) / total` but MTML does not establish whether used
includes all reservations. Total and used are separate calls, not an atomic
snapshot. A used value greater than total is rejected. The observed software
timestamp is set; actual hardware sample time and window remain unknown.

The IXML public binding declares `nvmlDeviceGetPcieThroughput` in KB/s. The
implementation applies decimal SI kilo (1000 B/KB), as for the existing NVIDIA
path. The official ix-exporter describes TX/RX in KB/s including packet header
and payload, but obtains those values via ixDCGM rather than that IXML call;
it does not prove the runtime IXML implementation uses identical counting or
direction semantics. The hardware sample time and IXML aggregation window remain
unknown and are recorded as zero, not inferred from NVIDIA's documentation.
The ratio divides the reported throughput by encoded theoretical link capacity;
it is not measured bus busy time or guaranteed remaining bandwidth. Actual
SDK/device behavior requires verification.

The MetaX extension documents device-handle TX/RX throughput in KBytes/s; this
adapter interprets kilo as decimal (1000 B), as in the SI convention. The
device-relative TX/RX direction is inferred from the counter names and must be
checked on real devices: the header does not spell it out. The header does not
specify the aggregation window, hardware sample time, traffic scope, or
decimal versus binary interpretation. Runtime behavior and model support are
unverified. The ratio uses the independently read current link's encoded
capacity, excludes protocol overhead from that capacity, and is not measured
bus busy time or a guarantee of remaining bandwidth. The MTML 2.4 public API
does not document a PCIe throughput query.

## MetaX HBM and MetaXLink investigation

The public [MXSML header](https://github.com/MetaX-MACA/go-mxsml/blob/a68fdda/pkg/mxsml/MxSml.h)
declares `mxSmlGetHbmBandWidth` as a device-index query returning two signed
fields, `hbmBandwidthReqTotal` and `hbmBandwidthRespTotal`, in MBytes/s.
The [official exporter](https://github.com/MetaX-MACA/mxExporter/blob/99fc48a/mx_exporter/gpu_monitor.py)
publishes `hbmBandwidthRespTotal` from the **die-level**
`mxSmlGetDieHbmBandWidth` as HBM throughput; its
[metric definition](https://github.com/MetaX-MACA/mxExporter/blob/99fc48a/mx_exporter/default-counters.csv)
uses MB/s and a die label. These sources do not define which field is HBM read
or write, nor prove the device-index result's aggregation across dies. The
available public metrics require separate device-level read and write bytes/s,
so neither field is mapped to them. The reported rates appear to be throughput,
but sample window, accounting scope, and device coverage remain unspecified.

`mxSmlGetMetaXLinkBandwidth` reports per-link signed request and response
bandwidth in MBytes/s, selected by `Input` or `Target` and an in/out array
length. The exporter labels **requestBandwidth** for Input as RX and Target as
TX, per link; it does not export responseBandwidth as part of these values.
The header and exporter do not establish whether the request field alone
represents all bytes in each direction, the meaning of the response field, or
the correct device-wide aggregation across links. `mxSmlGetMetaXLinkTrafficStat`
returns request/response DNOC performance counts in bytes per link, and the
exporter labels the request counts as RX/TX totals; reset, wrap and timing
semantics are not specified. `mxSmlGetMetaXLinkRemoteInfo` reports a link's
remote device ID and BDF, not traffic. These interfaces and model support have
not been verified on hardware. In particular, the existing `kNvlink*` IDs name
NVIDIA NVLink and must not be repurposed for MetaXLink. No generic interconnect
metric currently exists; these SDK calls remain unimplemented in InfiniRT.

## Identity and constraints

* Moore: obtain the Runtime UUID and PCI bus ID without selecting a device;
  look up the MTML UUID, verify it and match PCI IDs. Active virtual devices or
  enabled MPC are rejected; missing mode-query symbols or an unknown MPC mode
  also fail mapping. This conservative rule may reject some older devices.
  Runtime/MTML UUID equivalence and device visibility need validation with the installed SDK. The
  adapter assumes MTML UUID and MUSA UUID use the same bytes: mismatch is
  rejected rather than falling back to an index.
* MetaX: compare Runtime UUID bytes with MXSML's UUID, require exactly one
  matching base-library device in `MXSML_Virtualization_Mode_None`, and verify
  the extension handle UUID. If the installed Runtime header lacks
  `mcDeviceProp_t::uuid.bytes`, CMake leaves the adapter disabled. Validate that
  this SDK's Runtime UUID and MXSML UUID represent the same device.
* Iluvatar: map by CoreX Runtime PCI ID and require the IXML UUID to equal the
  formatted Runtime UUID. **Partition/vGPU detection is not implemented**. A
  UUID match alone cannot rule out a virtual share exposing its parent's UUID;
  by default the adapter returns `kDeviceUnmappable`. Only after independently
  confirming whole-device scope may a laboratory build set
  `-DINFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED=ON`. Do not set this flag in
  virtualized or shared-device environments.
  Its multi-die and management-handle scope must be validated with the vendor.

Each successful map and management handle is retained for process lifetime;
restart after a device reset, topology change or repartitioning. Unknown
logical indices are checked only when the adapter is compiled. An enabled
backend without usable headers returns `kLibraryUnavailable` for implemented
metrics; an unimplemented metric returns `kNotImplemented`. Missing metric
symbols return `kNotSupported`, and failures carry the
raw backend error where available. No background thread or GPU-wide
synchronization is used. No management library is unloaded during teardown.
Calls using the same mapped management handle are serialized. Whether the
management libraries permit concurrent calls on different handles still needs
confirmation on the target SDK and driver.

For `ComputeUtilizationRatio`, MTML describes graphic-core utilization; its
opaque GPU type serves graphics and compute, so mixed workloads can contribute.
MXSML exposes a GPU field but does not specify its sampling method or window.
IXML's published binding documents a GPU utilization field but contains copied
NVIDIA-specific language; exact Iluvatar behavior remains unverified. None of
these is occupancy, achieved FLOPS, or a promise of remaining capacity. IXML
documents its memory field as activity while device memory is read or written;
the exact hardware sampling method and window are not confirmed. Do not equate
it with measured byte bandwidth or memory capacity use. MXSML and MTML memory
utilization are intentionally not mapped to the generic access metric until
their meanings are distinguishable from memory capacity consumption.

Primary sources: [MTML bindings and header](https://github.com/MooreThreads/mthreads-ml-py),
[MUSA Runtime reference](https://docs.mthreads.com/musa-sdk/version-5.1.0/libraries/core_api/runtime_api_reference/),
[MetaX management bindings](https://github.com/MetaX-MACA/go-mxsml),
[MetaX Runtime guide](https://developer.metax-tech.com/api/client/document/preview/463/C500_RuntimeAPIProgrammingGuide_CN.html),
[Iluvatar IXML bindings](https://github.com/Deep-Spark/go-ixml), and
[Iluvatar exporter metrics](https://github.com/Deep-Spark/ix-exporter/blob/master/etc/metrics.yaml),
[InfiniCore platform overview](https://github.com/InfiniTensor/InfiniCore) and
[InfiniRT backend requirements](https://github.com/InfiniTensor/InfiniRT/blob/master/docs/backends.md).
The referenced InfiniRT backend page identifies the toolchains and build
options but does not state validated SDK versions for these three platforms.
The offline source review used MooreThreads/mthreads-ml-py `6c248cc`,
MetaX-MACA/go-mxsml `a68fdda`, Deep-Spark/go-ixml `aad19e4`, and
Deep-Spark/ix-exporter `7f169d7`; these revisions are evidence, not required
versions of the vendor runtime.
The public IXML binding reports compatibility with IX driver 4.2.0; this is
not a claim that the laboratory system uses that version. Runtime backend
availability does not establish telemetry compatibility.

## Lab environment inspection (read-only)

Run on the host or in the designated development container; record which.
Do not install drivers, change services or modify the shared environment.

```sh
uname -a
cmake --version
c++ --version
printf 'MUSA_ROOT=%s MUSA_HOME=%s MUSA_PATH=%s MACA_PATH=%s\n' "$MUSA_ROOT" "$MUSA_HOME" "$MUSA_PATH" "$MACA_PATH"
command -v mcc; command -v mxcc; command -v clang++
command -v mthreads-gmi; command -v mx-smi; command -v ixsmi
find /usr/local/musa /opt/maca /opt/mxdriver /usr/local/corex /usr/local/iluvatar \
  \( -name 'musa_runtime.h' -o -name 'mtml.h' -o -name 'mtml_2.2.0.h' \
  -o -name 'mc_runtime.h' -o -name 'MxSml.h' -o -name 'MxSmlExtension.h' \
  -o -name 'ixml.h' -o -name 'libmtml.so*' -o -name 'libmxsml.so*' -o -name 'libixml.so*' \) -print 2>/dev/null
ldconfig -p 2>/dev/null | grep -E 'libmtml|libmxsml|libixml'
```

Run the installed vendor tool's `--help` and read-only device listing (`ixsmi`
for Iluvatar; the other tools' installed names and supported flags vary). Record
GPU model, driver, SDK versions, UUID, bus ID, memory, power, temperature,
frequency, utilization and link status where the tool exposes them. Ask the lab
whether virtual GPUs, GPU sharing, MPC or multi-die devices are in use. Do not
assume runtime ordinal is the management tool ordinal.

## Build: baseline and telemetry

Use two already prepared source directories: `BASE_SRC` is a clean known
pre-telemetry baseline, `TEL_SRC` is this working revision. Make source updates
on the **host**, not via Git inside a root-owned container. Set `BACKEND` to
exactly one of `MOORE`, `METAX`, or `ILUVATAR`, then run the following on the
corresponding system, with the SDK environment prepared by the lab. Adjust
source paths and architecture to the actual environment. Independent `/tmp`
build and install-prefix paths do not touch `/root/.infini` or
`/workspace/.infini`. This configures but does not install anything.

```sh
BASE_SRC=/path/to/known-baseline/InfiniRT
TEL_SRC=/path/to/telemetry/InfiniRT
BACKEND=MOORE             # or METAX or ILUVATAR
BASE_BUILD="/tmp/infinirt-${BACKEND}-baseline"
TEL_BUILD="/tmp/infinirt-${BACKEND}-telemetry"

cmake -S "$BASE_SRC" -B "$BASE_BUILD" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DWITH_CPU=ON -D"WITH_${BACKEND}"=ON \
  -DAUTO_DETECT_DEVICES=OFF -DINFINI_RT_BUILD_TESTING=OFF \
  -DINFINI_RT_BUILD_PERFORMANCE_TESTING=OFF -DINFINI_RT_BUILD_DOCS=OFF \
  -DCMAKE_INSTALL_PREFIX="/tmp/infinirt-${BACKEND}-baseline-install"
cmake --build "$BASE_BUILD" -j4

cmake -S "$TEL_SRC" -B "$TEL_BUILD" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DWITH_CPU=ON -D"WITH_${BACKEND}"=ON \
  -DAUTO_DETECT_DEVICES=OFF -DINFINI_RT_BUILD_TESTING=ON \
  -DINFINI_RT_BUILD_TELEMETRY_EXAMPLE=ON \
  -DINFINI_RT_BUILD_PERFORMANCE_TESTING=OFF -DINFINI_RT_BUILD_DOCS=OFF \
  -DCMAKE_INSTALL_PREFIX="/tmp/infinirt-${BACKEND}-telemetry-install"
cmake --build "$TEL_BUILD" -j4
ctest --test-dir "$TEL_BUILD" --output-on-failure -R '^(test_telemetry.*|test_install_consumer)$'
```

The actual paths of MTML, MXSML and IXML headers may need explicit CMake cache
arguments. Re-run the telemetry configuration command with these **additional**
arguments (not all platforms at once), then build and run CTest again:

```sh
# Moore: the directory containing mtml.h or the official mtml_2.2.0.h
-DINFINI_RT_MTML_INCLUDE_DIR=/path/to/mtml/include
# MetaX: these may be the same directory
-DINFINI_RT_MXSML_INCLUDE_DIR=/path/to/mxsml/include
-DINFINI_RT_MXSML_EX_INCLUDE_DIR=/path/to/mxsml-extension/include
# Iluvatar: directory containing ixml.h, or the official go-ixml pkg/ixml/api.h
-DINFINI_RT_IXML_INCLUDE_DIR=/path/to/ixml/include
# Iluvatar: only after the lab has confirmed whole-device scope
-DINFINI_RT_IXML_WHOLE_DEVICE_CONFIRMED=ON
```

These are CMake arguments, not standalone shell commands. Check the configure
message says the intended adapter is enabled; if SDK declaration checks fail,
the fallback is intentional. `MACA_PATH` is read from the environment; MUSA
uses `MUSA_ROOT`, `MUSA_HOME` or `MUSA_PATH`; CoreX uses the repository's
existing CUDA-compatible toolchain configuration. On Iluvatar, explicitly
pass the lab-confirmed `-DILUVATAR_ARCH=...` and toolkit/compiler settings if
the repository defaults do not match the device. No SDK or target model version
is inferred here.

## Query and compare

After building, replace `moore` by `metax` or `iluvatar` as appropriate:

```sh
LD_LIBRARY_PATH="$TEL_BUILD/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  "$TEL_BUILD/infinirt_telemetry_example" 0 --backend=moore
LD_LIBRARY_PATH="$TEL_BUILD/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  "$TEL_BUILD/infinirt_telemetry_example" 0 --backend=moore --threads
```

Read-only inventory commands for each installed tool are, respectively:

```sh
mthreads-gmi
mx-smi
ixsmi
```

Run only the command for the platform being examined. For at least two visible
Moore devices, the following uses the documented MUSA visibility variable in
individual processes; inspect both logical devices in the first two cases:

```sh
MUSA_VISIBLE_DEVICES=0,1 LD_LIBRARY_PATH="$TEL_BUILD/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$TEL_BUILD/infinirt_telemetry_example" 0 --backend=moore
MUSA_VISIBLE_DEVICES=0,1 LD_LIBRARY_PATH="$TEL_BUILD/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$TEL_BUILD/infinirt_telemetry_example" 1 --backend=moore
MUSA_VISIBLE_DEVICES=1,0 LD_LIBRARY_PATH="$TEL_BUILD/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$TEL_BUILD/infinirt_telemetry_example" 0 --backend=moore
MUSA_VISIBLE_DEVICES=1,0 LD_LIBRARY_PATH="$TEL_BUILD/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$TEL_BUILD/infinirt_telemetry_example" 1 --backend=moore
MUSA_VISIBLE_DEVICES=1 LD_LIBRARY_PATH="$TEL_BUILD/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$TEL_BUILD/infinirt_telemetry_example" 0 --backend=moore
```

For MetaX, the same pattern applies with `MACA_VISIBLE_DEVICES` and
`--backend=metax`. Before using integer values, confirm their relationship to
the installed driver device-node IDs; prefer the documented UUID filter if
there is any ambiguity. Check the installed CoreX documentation for its
visibility-variable syntax before applying an equivalent Iluvatar test.

For each visible logical index, compare UUID and PCI ID with the management
tool first, then compare supported metric values and units. If two devices are
available, repeat in separate processes using the vendor-documented visibility
filter with original order, reversed order and one device. For MetaX, the
official Runtime guide documents `MACA_VISIBLE_DEVICES` and
`MACA_DEVICE_ORDER`; use only syntax supported by the installed version. Check
both the values and whether the current Runtime device remains unchanged. The
`test_telemetry_<backend>_current_device` CTest selects logical device 1 on its
own thread, queries device 0 and restores the previous current device; it skips
if fewer than two devices or the mapping/library are unavailable. A mismatch, virtualized device, non-success
status or unclear unit is a finding, not a reason to force an ordinal mapping.

All commands above are read-only and low overhead. Any allocation of large
buffers, H2D/D2H transfer, compute kernel, memory stress or communication
benchmark requires explicit laboratory permission and a separate opt-in run;
none is automatically started here. Capture versions, commands, raw output,
observed scopes and failures in the validation record before extending support.
