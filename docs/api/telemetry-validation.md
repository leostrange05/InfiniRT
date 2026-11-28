# Telemetry validation and performance tools

The V1 API and its current support status are described in
[telemetry.md](telemetry.md). The read-only NVIDIA validation and performance
tool have been run on the A100 environment recorded below. The active PCIe
experiment has only been exercised with test stubs, not with real CUDA/NVML
headers or hardware. All paths are examples. Never install into an existing
InfiniCore environment.

## Recorded validation

### NVIDIA + CPU follow-up

On November 28, 2026, the user supplied a follow-up NVIDIA + CPU build and
test log for the requested `c5986df` revision on the same A100 container. The
log does not include a Git revision command; the requested revision is therefore
context, not independently established by the log. CMake configured with NVML,
the telemetry example, tests and performance tests enabled; the build succeeded.
The selected telemetry/install tests passed **25/25**, including the current
device test, mock cases and install consumer. The separate `perf_telemetry`
test also passed. This was a selected test set, not the entire InfiniRT suite.

Both GPUs' example queries and short concurrent checks succeeded. Each reported
PCIe Gen4 x16 and the expected encoding-adjusted capacity of 31,507,692,307 B/s
per direction. The log does not contain a separate `nvidia-smi -q` link-state
comparison. Both PCIe throughput metrics returned `not-implemented` as
expected; no communication throughput or bandwidth ratio was measured. The
same GPU A100 setup previously verified device mapping under filtering and
reordering; the follow-up output only covers `CUDA_VISIBLE_DEVICES=0,1`.

One read-only benchmark run with 30 samples reported: first GPU 0 query
64,580.22 µs; first GPU 1 query in an initialized process 7,186.20 µs;
single-metric P50/P95/P99 7.20/7.32/7.50 µs; nine-metric batch
12.44/12.55/12.69 µs; sequential dual-GPU batches 25.91/26.02/42.22 µs.
With 30 samples P99 is the largest sample. These results describe this shared
server and benchmark's existing NVML metrics, not new PCIe throughput or a
long-term latency guarantee. CPU-only and NVML-disabled builds were not rerun
in this follow-up; the earlier results below apply to the earlier revision.

### Earlier validation

On November 28, 2026, revision `6e46a33` was tested in a Linux Docker
environment with two NVIDIA A100 80GB PCIe GPUs, MIG disabled, NVIDIA driver
575.57.08, CUDA Toolkit 12.9.86, GCC 11.4, CMake 3.27.6, Ninja 1.13.0 and
Python 3.10.12. The selected telemetry and install-consumer tests produced:

| Configuration | Result | Scope |
| --- | --- | --- |
| NVIDIA + CPU, NVML enabled | 14 passed | Selected telemetry tests, test install and install consumer; real-device current-device test passed |
| CPU-only | 12 passed | Selected telemetry tests, test install and install consumer |
| NVIDIA + CPU, NVML disabled | 13 passed, 1 skipped | Real-library NVML-disabled integration passed; current-device test skipped because the adapter was disabled |

The real-device test set the current device to logical index 1, queried index 0
and verified that index 1 remained current. With `CUDA_DEVICE_ORDER=PCI_BUS_ID`,
the example also matched UUID and PCI address under `CUDA_VISIBLE_DEVICES=0,1`,
`1,0` and `1`; the short four-thread checks passed on both GPUs. The build's
ELF `NEEDED` entries did not include `libnvidia-ml.so.1`.

These results cover the selected tests, not the complete InfiniRT test suite.
The missing-runtime-library and missing-symbol paths were exercised using test
stubs, and the NVML-disabled integration tested an explicitly disabled adapter.
An environment actually missing NVML headers or the runtime library was not
tested. MIG-enabled hardware, other NVIDIA models and drivers, and long-running
stability remain unverified. The active PCIe experiment was not run on hardware.

### Observed read-only latency

Two fresh-process runs of `perf_telemetry 30` on the same shared A100 server
gave the following values. Times are microseconds; the first two rows are one
observation per process, not percentiles.

| Measurement | Run 1 | Run 2 |
| --- | ---: | ---: |
| GPU 0 first query, process cold | 82797.68 | 95332.99 |
| GPU 1 first query, process already initialized | 9267.63 | 9108.12 |
| GPU 0 single metric P50 / P95 / P99 | 6.60 / 6.73 / 6.83 | 6.60 / 6.70 / 6.86 |
| GPU 0 nine-metric batch P50 / P95 / P99 | 11.40 / 11.48 / 11.48 | 11.37 / 11.43 / 11.45 |
| Two GPUs, sequential batches P50 / P95 / P99 | 23.68 / 23.81 / 23.91 | 23.26 / 23.42 / 23.43 |

The benchmark uses `steady_clock`, three warmups, and nearest-rank percentiles;
with 30 samples P99 is the largest sample. The two-GPU measurement is the
duration of two sequential queries, including measurement overhead. These are
observations on a shared server, not latency guarantees or evidence about
long-term tail latency. CUDA/NVML driver state may already be warm outside the
measured process. Applications with latency-sensitive paths should choose when
to initialize and query telemetry accordingly.

## Read-only validation

Configure an NVIDIA + CPU build with `INFINI_RT_BUILD_TESTING=ON` and
`INFINI_RT_BUILD_PERFORMANCE_TESTING=ON`; compile and run:

```sh
cmake --build /tmp/infinirt-telemetry-build -j4
ctest --test-dir /tmp/infinirt-telemetry-build --output-on-failure \
  -R '^(test_telemetry.*|test_install_consumer)$'
ctest --test-dir /tmp/infinirt-telemetry-build -V \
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

For a container whose repository has a different owner, create the archive on
the host instead of changing Git's global `safe.directory` configuration or
running Git in the container. For example, on the host, set the repository and
container identifiers, confirm `git status` and `git rev-parse --short HEAD`,
then create and copy an archive:

```sh
TELEMETRY_REPO="$HOME/path/to/InfiniRT"
TELEMETRY_CONTAINER="YOUR_CONTAINER_ID"
TELEMETRY_ARCHIVE=$(mktemp /tmp/infinirt-source.XXXXXX)

git -C "$TELEMETRY_REPO" archive --format=tar \
  --output="$TELEMETRY_ARCHIVE" HEAD
ls -lh "$TELEMETRY_ARCHIVE"
sudo docker cp "$TELEMETRY_ARCHIVE" "$TELEMETRY_CONTAINER:/tmp/"
sudo docker exec -it "$TELEMETRY_CONTAINER" \
  env "TELEMETRY_ARCHIVE_PATH=/tmp/$(basename "$TELEMETRY_ARCHIVE")" bash
```

Only continue after confirming the archive was created and copied. In the
container shell, unpack it into separate directories:

```sh
TELEMETRY_CPU_SRC=$(mktemp -d /tmp/infinirt-cpu-src.XXXXXX)
TELEMETRY_NO_NVML_SRC=$(mktemp -d /tmp/infinirt-no-nvml-src.XXXXXX)
tar -xf "$TELEMETRY_ARCHIVE_PATH" -C "$TELEMETRY_CPU_SRC"
tar -xf "$TELEMETRY_ARCHIVE_PATH" -C "$TELEMETRY_NO_NVML_SRC"
ls -l "$TELEMETRY_CPU_SRC/CMakeLists.txt" \
      "$TELEMETRY_NO_NVML_SRC/CMakeLists.txt"
```

`git archive HEAD` includes committed files only, not local edits or untracked
files. The source copies do not modify the existing container checkout.

For CPU-only, configure and test one of the copies with a fresh build directory:

```sh
TELEMETRY_CPU_BUILD=$(mktemp -d /tmp/infinirt-cpu-build.XXXXXX)
cmake -S "$TELEMETRY_CPU_SRC" -B "$TELEMETRY_CPU_BUILD" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DWITH_CPU=ON -DWITH_NVIDIA=OFF \
  -DAUTO_DETECT_DEVICES=OFF -DINFINI_RT_BUILD_TESTING=ON \
  -DINFINI_RT_BUILD_PERFORMANCE_TESTING=OFF \
  -DINFINI_RT_BUILD_TELEMETRY_EXPERIMENTS=OFF \
  -DCMAKE_INSTALL_PREFIX=/tmp/infinirt-telemetry-cpu-install
cmake --build "$TELEMETRY_CPU_BUILD" -j4
ctest --test-dir "$TELEMETRY_CPU_BUILD" --output-on-failure \
  -R '^(test_telemetry.*|test_install_consumer)$'
```

For an NVIDIA + CPU build with the NVML adapter disabled, use the other copy.
Set the CUDA paths and architecture for the target system; for the recorded
A100 environment they were:

```sh
TELEMETRY_NO_NVML_BUILD=$(mktemp -d /tmp/infinirt-no-nvml-build.XXXXXX)
cmake -S "$TELEMETRY_NO_NVML_SRC" -B "$TELEMETRY_NO_NVML_BUILD" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CUDA_COMPILER=/usr/local/cuda-12.9/bin/nvcc \
  -DCUDAToolkit_ROOT=/usr/local/cuda-12.9 -DCMAKE_CUDA_ARCHITECTURES=80 \
  -DWITH_CPU=ON -DWITH_NVIDIA=ON -DAUTO_DETECT_DEVICES=OFF \
  -DINFINI_RT_ENABLE_NVML=OFF -DINFINI_RT_BUILD_TESTING=ON \
  -DINFINI_RT_BUILD_PERFORMANCE_TESTING=OFF \
  -DINFINI_RT_BUILD_TELEMETRY_EXPERIMENTS=OFF \
  -DCMAKE_INSTALL_PREFIX=/tmp/infinirt-telemetry-no-nvml-install
cmake --build "$TELEMETRY_NO_NVML_BUILD" -j4
CUDA_DEVICE_ORDER=PCI_BUS_ID ctest --test-dir "$TELEMETRY_NO_NVML_BUILD" \
  --output-on-failure -R '^(test_telemetry.*|test_install_consumer)$'
```

Check that configuration and build succeed before running CTest. `No tests were
found` is not a successful validation. The test installer uses a temporary
prefix under the build tree.

## Second-stage additions

The follow-up above covers PCIe link-generation, width and capacity on two
A100 GPUs and exercises the non-MIG path in a mock. A device that reports MIG
as unsupported has not been tested on hardware. The DCGM probe and reserved
performance metrics have not been compiled or tested against the target SDK.
See [resource metrics](telemetry-resource-metrics.md) for further details.

## Opt-in active PCIe consistency experiment

The public V1 PCIe metrics now return `kNotImplemented` on NVIDIA: NVML exposes a raw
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
  | tee /tmp/infinirt-pcie-consistency.txt
```

The output includes CUDA/NVML/driver versions, PCI ID and UUID, ten raw baseline
samples before and after, and 20 ms-spaced raw NVML TX/RX samples during each
copy phase. `measured_completed_B_per_s` is completed CUDA payload bytes divided
by host steady-clock time. `observed_bytes_per_raw_unit` divides that measured
rate by the time-weighted raw NVML RX value for H2D or TX value for D2H; no
conversion or pass/fail conclusion is imposed.

Use this experiment only to check whether independently documented semantics
and direction appear consistent with measured activity. Keep raw output and
compare both directions and baseline. NVML counters can include other users,
protocol effects and other traffic; 20 ms windows do not align exactly with
completed-copy counts. Do not fit a conversion multiplier or assume that a
result on this A100 applies to other GPUs or drivers. A discrepancy prompts
further investigation; it does not establish a universal correction factor.
