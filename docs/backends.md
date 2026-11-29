# Backends

InfiniRT can be built with CPU and one accelerator backend. The public runtime
API remains the same, while support for optional operations can differ by
backend.

## Backend Options

| Backend | CMake option | Notes |
| --- | --- | --- |
| CPU | `WITH_CPU` | Enabled by default when no backend option is set. |
| NVIDIA | `WITH_NVIDIA` | Requires CUDA toolkit. |
| Iluvatar | `WITH_ILUVATAR` | CUDA-compatible backend using clang with ivcore flags. |
| MetaX | `WITH_METAX` | Requires `MACA_PATH`. |
| Mars | `WITH_MARS` | Requires `HPCC_PATH`. |
| Moore | `WITH_MOORE` | Requires `MUSA_ROOT`, `MUSA_HOME`, or `MUSA_PATH`. |
| Hygon | `WITH_HYGON` | Requires DTK and a DTK CUDA toolkit. |
| Cambricon | `WITH_CAMBRICON` | Requires `NEUWARE_HOME`. |
| Ascend | `WITH_ASCEND` | Requires Ascend toolkit. |
| T-Head | `WITH_THEAD` | Requires T-Head toolkit. |

Only one accelerator backend can be enabled at a time. CPU can be enabled
together with the selected accelerator backend.

## Runtime API Support

All enabled runtime backends provide the core device and memory entry points
needed by the dispatching runtime API. Optional operations may return an error
status on backends that do not support them.

Current backend capabilities are:

| Backend | Async memcpy | Host memory | Async memory | Memory info | Async memset | Events | Graph capture |
| --- | --- | --- | --- | --- | --- | --- | --- |
| CPU | No | Yes | No | Yes | No | Yes | No |
| NVIDIA | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Iluvatar | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| MetaX | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Mars | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Moore | Yes | Yes | No | Yes | Yes | Yes | Yes |
| Hygon | Yes | Yes | Yes | Yes | Yes | Yes | Yes |
| Cambricon | Yes | No | No | No | Yes | No | Yes |
| Ascend | Yes | No | No | No | Yes | No | Yes* |
| T-Head | Yes | Yes | Yes | Yes | Yes | Yes | Yes |

Treat a non-`kSuccess` status as the portable way to detect unsupported
operations.

\* Ascend Graph capture and replay require the runtime `aclmdlRI*` symbols
(`aclmdlRICaptureBegin`, `aclmdlRICaptureGetInfo`, `aclmdlRICaptureEnd`,
`aclmdlRIExecuteAsync`, and `aclmdlRIDestroy`). The Graph replay test is
registered for Ascend builds and passes on CANN 9.0 with 910B hardware. On a
CANN installation without these symbols, the runtime reports Graph capture as
unsupported.

## Header Dependencies

Backend public wrappers may include vendor headers. For example, an NVIDIA
build may require CUDA headers to be available when compiling a downstream
consumer that includes `<infini/rt.h>`.

## Hardware telemetry

The independent [telemetry API](api/telemetry.md) is available for every build.
The NVIDIA adapter was built and tested on two A100 80GB PCIe GPUs with CUDA
12.9 and driver 575.57.08. CPU-only and NVIDIA builds with NVML disabled also
passed selected telemetry and install-consumer tests. PCIe throughput and
bandwidth ratios have since been implemented using NVML but require a fresh
Linux build and A100 validation; MIG and other NVIDIA devices and driver versions remain
unverified. CPU telemetry is unsupported. A preliminary Ascend DCMI adapter
covers selected identity, utilization, frequency, power and temperature metrics;
it has not been built against the target SDK or tested on Ascend hardware. Preliminary Moore Threads, MetaX and Iluvatar adapters exist;
their SDK and hardware compatibility is unverified. See the
[metric and verification matrix](api/telemetry-three-vendor-validation.md).
Other vendor telemetry adapters are not implemented. Runtime
support in the table above does not imply telemetry
support. See [validation details](api/telemetry-validation.md#recorded-validation).
Current PCIe generation, width and a Gen1–5 theoretical capacity were later
built and queried on both A100 GPUs; see the follow-up validation record. Fine-grained
DCGM metrics are reserved, not implemented; see the
[resource metrics investigation](api/telemetry-resource-metrics.md).
