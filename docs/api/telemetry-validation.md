# Telemetry validation and performance tools

The V1 API and its current support status are described in
[telemetry.md](telemetry.md). The tools below are new and **have not yet been
run against real CUDA/NVML headers or hardware**. All paths are examples.
Never install into an existing InfiniCore environment.

## Read-only validation

Configure an NVIDIA + CPU build with `INFINI_RT_BUILD_TESTING=ON` and
`INFINI_RT_BUILD_PERFORMANCE_TESTING=ON`; compile and run:

```sh
cmake --build /tmp/infinirt-telemetry-build -j4
ctest --test-dir /tmp/infinirt-telemetry-build --output-on-failure \
  -R '^(test_telemetry.*|test_install_consumer)$'
ctest --test-dir /tmp/infinirt-telemetry-build --output-on-failure \
  -R '^perf_telemetry$'
```

`test_telemetry_current_device` requires at least two visible NVIDIA devices.
It temporarily sets this test thread's current Runtime device to 1, queries
logical device 0, checks device 1 remains current, and restores the previous
selection. It skips when two devices, NVML, or an unambiguous physical mapping
are unavailable. It launches no kernels and allocates no device memory. This
changes thread-local Runtime selection only; CUDA may lazily initialize runtime
state. The CTest wrapper selects the matching build library before inherited
`LD_LIBRARY_PATH` entries. The install consumer similarly tests its isolated
installation prefix, not an existing `/root/.infini` or `/workspace/.infini`.

`perf_telemetry` is a synchronous read-only benchmark. It records the first
single-metric query of GPU 0 before any other CUDA or telemetry call in that
process, then the first query of GPU 1 in the already initialized process.
Three warmups precede measurements. It reports nearest-rank P50/P95/P99 in
microseconds for single-metric and nine-metric GPU 0 queries and for sequential
nine-metric queries of GPUs 0 and 1 together. Default 30 iterations; the
optional argument allows 1..1000. A failed metric terminates the benchmark,
so an error path is not accidentally presented as a successful measurement.
The dual-device figures include two calls and measurement overhead. Each run's
first query is cold only with respect to that fresh process; driver-level state
may already be initialized by other processes. Output is descriptive, not a
performance guarantee or isolated service latency. Use an idle system if
possible; no traffic generation is involved.

```sh
LD_LIBRARY_PATH="/tmp/infinirt-telemetry-build/src${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  /tmp/infinirt-telemetry-build/tests/performance/perf_telemetry 30
```

The mock-only `test_telemetry_perf_smoke` verifies reporting without hardware.
CPU-only and NVML-disabled build validation should be done in **separate source
copies**: this repository generates headers and dispatch source inside the
source tree, so differently configured build directories that share one source
checkout can overwrite one another's generated artifacts. The mock no-NVML test
does not replace an actual NVML-disabled build. In an NVIDIA build with NVML
explicitly disabled (or its header unavailable),
`test_telemetry_no_nvml_integration` checks the actual shared library's fallback
when an NVIDIA device is visible. Missing-device tests report `SKIP:` rather
than claiming a hardware pass.

## Opt-in active PCIe calibration experiment

The public V1 PCIe metrics still return `kNotSupported`: NVML exposes a raw
value documented as KB/s, but the supplied documentation does not disambiguate
the byte multiplier at the API. The NVIDIA
[v565-to-v570 change log](https://docs.nvidia.com/deploy/nvml-api/latest/change-log.html)
records a reverted fix for a 1000x reporting issue. Neither that entry nor a
single `nvidia-smi` comparison establishes an appropriate conversion for a
particular v575 device. The original independent probe demonstrates raw readings,
not the multiplier. No automatic conversion is made here.

This experiment is **not enabled or run by default**. Build it explicitly on a
Linux NVIDIA machine with CUDA and `nvml.h`; it dynamically loads NVML:

```sh
cmake -S . -B /tmp/infinirt-telemetry-build \
  -DINFINI_RT_BUILD_TELEMETRY_EXPERIMENTS=ON
cmake --build /tmp/infinirt-telemetry-build --target telemetry_pcie_experiment -j4
/tmp/infinirt-telemetry-build/telemetry_pcie_experiment
```

The last command only prints usage; it makes no CUDA or NVML calls. The test
`test_telemetry_pcie_gate` checks the no-argument and invalid-argument paths with
controlled stubs. Building the tool does not run it.

**Coordinate an idle testing window before the next command.** It allocates
4 MiB of pinned host memory and 4 MiB of GPU memory, then repeatedly performs
synchronous H2D and D2H copies. Each direction lasts the requested duration
(100..5000 ms, default 400 ms), with a 5 ms pause between copies. Its own
transfer synchronization is confined to this standalone active experiment;
the telemetry `Query` API still performs no global synchronization. The tool
sets its process's current CUDA device, refuses MIG-enabled or unidentifiable
mappings, and frees its resources on exit.

```sh
# Explicit opt-in: logical device 0, 400 ms in each direction.
CUDA_DEVICE_ORDER=PCI_BUS_ID \
  /tmp/infinirt-telemetry-build/telemetry_pcie_experiment --run 0 400 \
  | tee /tmp/infinirt-pcie-calibration.txt
```

The output includes CUDA/NVML/driver versions, PCI ID and UUID, ten raw baseline
samples before and after, and 20 ms-spaced raw NVML TX/RX samples during each
copy phase. `measured_completed_B_per_s` is completed CUDA payload bytes divided
by host steady-clock time. `observed_bytes_per_raw_unit` divides that measured
rate by the time-weighted raw NVML RX value for H2D or TX value for D2H; no
conversion or pass/fail conclusion is imposed.

To assess the multiplier, compare the ratio with the candidate scales 1000 and
1024, and check for larger errors such as 1000x. Keep the full per-sample output,
repeat both directions and controlled durations, and compare baseline and
opposite-direction activity. NVML's GPU-centric counters can include other
processes, protocol effects and PCIe traffic; 20 ms hardware windows do not
align perfectly with completed-copy counters or polling, and clock/copy overhead
can distort averages. The two candidate scales differ by only 2.4%; unless
independent, repeatable uncertainty bounds are materially smaller than that gap,
the experiment is inconclusive. Increase duration only with explicit permission
for the testing window; do not assume subtracting a noisy baseline removes the
error. A reliable scale must be established for each relevant driver/hardware
combination before implementing the public B/s values.
