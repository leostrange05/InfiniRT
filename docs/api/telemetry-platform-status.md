# Telemetry platform status

`I` means implemented but not yet verified on the target SDK/device. `M` means
implementation exercised with test substitutes, not real SDK or hardware.
`H` means the original basic metrics were verified on A100; later additions
still require hardware regression. `—` means not implemented. Any vendor
metric can report unsupported on a particular device or SDK version.

| Capability | NVIDIA | Moore Threads | MetaX | Iluvatar | Ascend | Cambricon |
| --- | --- | --- | --- | --- | --- | --- |
| Device name / PCI ID | H | I | M | I | M (chip name / BDF) | — |
| Memory total / free | H | M | M | M | — | — |
| Memory used ratio | H | M | M | M | M (HBM ratio) | — |
| Generic compute utilization | H* | M | M | M | M (NPU overall) | — |
| Generic memory-access utilization | H* | — | — | M | — | — |
| Power / temperature / clocks | H | I | I | I | M | — |
| PCIe generation / width / capacity | H | M | M | M | — | — |
| PCIe TX/RX / ratios | I | — | M | M | — | — |
| Real vendor SDK build for current code | pending | pending | pending | pending | pending | pending |
| Hardware verification for current additions | pending | none | none | none | none | none |

`H*` is based on the earlier A100 NVML utilization call; the later generic IDs
and current changes still need regression. Ascend whole-device / vNPU scope
has not been proven; the adapter cannot reject every virtual partition.
Iluvatar remains guarded by explicit whole-device confirmation.

## Cambricon CNDev blockers

The [official mlu-exporter](https://github.com/Cambricon/mlu-exporter/tree/d87439d)
uses CNDev for device information, average core utilization, and PCIe; it
requires a separately obtained official `cndev.h` (6.5.24 for that exporter).
Its published mtp_592 driver/CNDev requirements are exporter requirements,
not InfiniRT minimums. The header was not available in this development
workspace. No ABI definitions have been inferred from the Go wrapper.
`INFINI_RT_CNDEV_INCLUDE_DIR` now detects an installed header but does not
activate an adapter or link CNDev. Runtime-to-CNDev identity mapping and MIM,
SMLU and VF scope checks are not established. Do not map by matching ordinal.
The exporter describes PCIe read/write as bytes over 20 ms while registering
metrics as counters; the real SDK contract and device direction must be resolved
before conversion. Consequently Cambricon metrics remain `kNotImplemented`.

See [Ascend details](telemetry-ascend-probe.md) and
[other vendor details](telemetry-three-vendor-validation.md).
