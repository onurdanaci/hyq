# Install & Setup Guide — `hyq` and Sibling `qising`

> **For LLM Agents Reading This**
> - **Context & Scope:** Onboarding install guide for `hyq` (`HYQ_ABI = 3`) and sibling `qising` (`QISING_ABI = 1`).
> - **Zero-Dependency Core:** Both Python packages (`py/hyq`, `py/qising`) use stdlib `ctypes` only; no `pip` packages are needed to pass core tests.
> - **Hard Invariants:** Never touch `snellius` (`laptop-02` is `surf-macbookpro`, so do not ban `surf`). Never cross-import `hyq` and `qising`. Do not fabricate Windows outputs.

Welcome! Grab a warm drink and take your time. Setting up `hyq` is much gentler than most quantum toolkits.

Nothing here assumes you are a systems programmer. We will walk one calm step at a time, with plain-English explanations along the way.

---

## Chapter 0 — Welcome! What Are We Actually Building? (`~2 min read`)

Think of `hyq` like a sports car with a friendly dashboard. The fast engine sits in C99 and C++17 underneath.

The Python side is a cozy steering wheel built on Python's built-in `ctypes` library. That brings three nice surprises for newcomers:

1. **Two tiny shared libraries:** `build/libhyq.{dylib,so}` runs gate-model quantum circuits. Sibling `build/libqising.{dylib,so}` runs Ising, QUBO, HUBO, and D-Wave spin solvers.
2. **Zero `pip install` needed for core work:** Bare system `python3` loads both libraries directly. You can run `make test-py` and `make test-qising-py` before touching `pip`.
3. **Optional extras only when you want them:** Packages like `numpy`, `scipy`, `matplotlib`, `jupyterlab`, `nbconvert`, `ffsim`, and `qiskit` add plots, notebooks, and cloud hardware helpers.

> **Wait — why does the word `ctypes` exist?**
> `ctypes` is Python's built-in bridge to C code. Instead of compiling a special Python extension for every version, Python reads our compiled `.dylib`, `.so`, or `.dll` directly.

> **Wait — why does the word `ABI` exist?**
> *ABI* stands for *Application Binary Interface*. Think of it as the exact plug shape between C and Python so both sides agree on struct sizes and function arguments.

The two sibling tracks stay completely separate by design. `make all` builds `libhyq`, and `make qising` builds `libqising`.

### Quick-Jump Environment Table

| Environment | Verification Badge | Jump To |
|---|---|---|
| macOS (`arm64` M1–M4 & Intel `x86_64`) | `[VERIFIED LIVE — macOS arm64]` | [Chapter 1 — macOS](#chapter-1--macos-apple-silicon-arm64-m1m2m3m4--intel-x86_64) |
| Linux (CPU & NVIDIA CUDA FP64) | `[VERIFIED LIVE — Linux Ubuntu 22.04 x86_64 + CUDA 12.4 sm_86]` | [Chapter 2 — Linux](#chapter-2--linux-ubuntudebian-fedorarhel-arch--cpu--nvidia-cuda) |
| Windows (WSL2 primary + native notes) | `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]` | [Chapter 3 — Windows](#chapter-3--windows-wsl2-recommended-primary-path--honest-native-specs) |
| Unix HPC Cluster (no `sudo`) | `[VERIFIED LIVE — DelftBlue]` / `[FLEET SPEC — ALICE]` | [Chapter 4 — HPC Cluster](#chapter-4--unix-hpc-cluster-with-no-sudo-access) |
| FAQ, Checks & Optional Pages Hosting | Cross-platform reference | [Chapter 5 — Troubleshooting & Checks](#chapter-5--troubleshooting-faq-verification-matrix--opt-in-pages) |

When your setup is green, head over to [manual/TOC.md](manual/TOC.md) or [README.md](README.md) to run your first quantum circuits.

---

## Chapter 1 — macOS (Apple Silicon `arm64` M1/M2/M3/M4 + Intel `x86_64`)

**Verification Badge:** `[VERIFIED LIVE — macOS arm64 (Apple Silicon Air/Pro, Clang + dylib, HYQ_CUDA=0 stub)]`

Good news: macOS already has almost everything you need. You do not need Homebrew to compile and pass the core tests.

### Step 1: Install Xcode Command Line Tools

Open Terminal and ask Apple for its C/C++ compiler and `make`:

```sh
xcode-select --install
```

Confirm both tools answer nicely:

```sh
clang --version
make --version
python3 --version
```

Apple's Command Line Tools ship `clang`, `clang++`, `make`, and `python3`. That trio is already enough to build `libhyq.dylib` and `libqising.dylib`.

### Step 2: Optional Homebrew Packages (`python`, `cmake`)

If you want a newer Python or CMake later, Homebrew makes it easy:

```sh
brew install python@3.12 cmake
```

Installing `libomp` alone does not enable OpenMP under Apple clang's `-fopenmp` probe. Only the Homebrew LLVM or GCC route below enables OpenMP on macOS.

> **Wait — why does the word `OpenMP` exist?**
> *OpenMP* is a compiler switch that lets a C++ loop share work across several CPU cores at once. Like opening extra checkout lanes at a grocery store, it speeds up big simulations.

Apple's stock `/usr/bin/clang++` disables `-fopenmp`. Our [Makefile](Makefile) probes whether `$(CXX) -fopenmp` compiles cleanly and falls back to single-threaded mode with zero errors.

If you want multi-core OpenMP on macOS, install Homebrew LLVM (`brew install llvm`) and pass its compiler:

```sh
CC="$(brew --prefix llvm)/bin/clang" CXX="$(brew --prefix llvm)/bin/clang++" make all
```

Homebrew GCC (`CC=gcc-14 CXX=g++-14`) works the same way if you already use it.

### Step 3: Compile `libhyq.dylib` and Sibling `libqising.dylib`

From the repository root, build both libraries:

```sh
make all
make qising
```

`make all` creates `build/libhyq_core.a`, `build/libhyq_core.dylib`, and `build/libhyq.dylib`. `make qising` creates `build/libqising.dylib` as a separate step so the two tracks stay decoupled.

Apple Silicon GPUs use Metal rather than NVIDIA CUDA. [Makefile](Makefile) sets `HYQ_CUDA ?= auto` on every OS. On macOS, no `nvcc` is found, so `Makefile` automatically links the pure-C99 CPU stub (`sim/src/gpu_stub.c`). Calling `hyq.gpu_available()` politely returns `False` instead of crashing.

### Step 4: Create a Cozy Python Virtual Environment (`.venv`)

> **Wait — why does the word `venv` exist?**
> A *virtual environment* (`venv`) is a clean little jar for one project's Python packages. Installing plots or notebooks inside it keeps your main system Python spotless.

Follow [_shared/fleet/CONTEXT.md](_shared/fleet/CONTEXT.md): if this repo sits in Dropbox or iCloud, put your `.venv` **outside** the repo folder. That stops cloud sync from uploading thousands of tiny files.

```sh
python3 -m venv ~/venvs/hyq
source ~/venvs/hyq/bin/activate
pip install --upgrade pip
pip install numpy scipy matplotlib jupyterlab nbconvert
```

For extra reference helpers, you can also run `pip install ffsim qiskit` later. Remember: none of those packages are needed for `make test-py` or `make test-qising-py`.

### Step 5: Common macOS Pitfalls & 1-Line Fixes

- **Apple SIP strips `DYLD_LIBRARY_PATH`:** System Integrity Protection (*SIP*) protects system binaries like `/usr/bin/python3` by clearing `DYLD_*` variables. `hyq` avoids this entirely by auto-discovering `<repo>/build/libhyq.dylib` or reading `HYQ_LIB=/abs/path/to/build/libhyq.dylib`.
- **Gatekeeper quarantine on copied `.dylib` files:** If someone sent you prebuilt binaries over AirDrop or a browser, macOS may block them. Clear the flag with `xattr -dr com.apple.quarantine build/*.dylib`.
- **Missing `<math.h>` or `<stdlib.h>` after a macOS update:** OS upgrades can unlink Command Line Tools headers. Reset with `sudo xcode-select --reset` (or rerun `xcode-select --install`).

---

## Chapter 2 — Linux (Ubuntu/Debian, Fedora/RHEL, Arch — CPU & NVIDIA CUDA)

**Verification Badge:** `[VERIFIED LIVE — Linux Ubuntu 22.04 x86_64 + CUDA 12.4 sm_86 (laptop-01, GCC 11.4 + OpenMP + RTX 3050 Ti)]`

Linux gives you the full experience: OpenMP multi-threading, AddressSanitizer, and optional NVIDIA CUDA FP64 acceleration. See [_shared/fleet/laptop-01.md](_shared/fleet/laptop-01.md) for the live-verified fleet profile.

### Step 1: Install System Packages for Your Distribution

Pick the command that matches your distro:

```sh
# Ubuntu / Debian
sudo apt-get update && sudo apt-get install -y \
  build-essential gcc g++ clang cmake libomp-dev python3 python3-venv python3-dev

# Fedora / RHEL / Rocky
sudo dnf install -y gcc gcc-c++ clang make cmake libomp-devel python3 python3-devel

# Arch Linux
sudo pacman -S --needed base-devel clang cmake openmp python
```

GNU `make` predefines `CC=cc` and `CXX=g++` (`origin = default`), so `CC ?= clang` and `CXX ?= clang++` in [Makefile](Makefile) are no-ops. Plain `make` already picks the system `cc` and `g++` (GCC on most Linux hosts, Apple clang on macOS). Pass `CC=clang CXX=clang++` to select clang explicitly. Both toolchains pass `-std=c99` / `-std=c++17 -pedantic -Wall -Wextra -Werror` cleanly.

### Step 2: Pure-CPU Linux Build (`HYQ_CUDA=0`)

If your Linux machine has no NVIDIA GPU, build the fast CPU libraries:

```sh
CC=gcc CXX=g++ make -j$(nproc) all HYQ_CUDA=0
CC=gcc CXX=g++ make -j$(nproc) qising USE_CUDA=0
```

That produces `build/libhyq.so` and `build/libqising.so`. Add a Python virtualenv outside synced folders if you want Jupyter notebooks:

```sh
python3 -m venv ~/venvs/hyq
source ~/venvs/hyq/bin/activate
pip install --upgrade pip
pip install numpy scipy matplotlib jupyterlab nbconvert
```

### Step 3: NVIDIA CUDA FP64 GPU Build (`HYQ_CUDA=auto|1`)

> **Wait — why does the word `CUDA_ARCH` exist?**
> Every NVIDIA GPU family speaks a slightly different hardware dialect, like `sm_75` or `sm_86`. Passing `CUDA_ARCH` tells `nvcc` which dialect to bake into your compiled kernels.

First, check your GPU driver and toolkit:

```sh
nvidia-smi
nvcc --version || /usr/local/cuda/bin/nvcc --version
```

Non-login SSH shells sometimes omit `/usr/local/cuda/bin` from `$PATH`. [Makefile](Makefile) handles this by probing `/usr/local/cuda/bin/nvcc` automatically and embedding `-Wl,-rpath,$(CUDA_LIBDIR)`.

> **Wait — why does the word `rpath` exist?**
> *rpath* stands for *runtime library search path*. It writes a sticky note inside `libhyq.so` reminding Linux where `libcudart.so` lives so Python finds it later.

Pick your GPU's compute capability from this table (`Makefile` and [ising/Makefile](ising/Makefile) default to `-arch=sm_86`):

| GPU Family | Example Cards | `CUDA_ARCH` Flag |
|---|---|---|
| Volta | V100 | `CUDA_ARCH=-arch=sm_70` |
| Turing | RTX 20xx, T4 | `CUDA_ARCH=-arch=sm_75` |
| Ampere (datacenter) | A100 | `CUDA_ARCH=-arch=sm_80` |
| Ampere (consumer / workstation) | RTX 30xx, A40, RTX A6000 | `CUDA_ARCH=-arch=sm_86` *(default)* |
| Ada Lovelace | RTX 40xx, L4, L40S | `CUDA_ARCH=-arch=sm_89` |
| Hopper | H100, H200 | `CUDA_ARCH=-arch=sm_90` |

Now compile both CUDA-enabled libraries (zero cuQuantum required — `ising` links `-lcusparse -lcublas -lcudart`):

```sh
CC=gcc CXX=g++ make -j$(nproc) all HYQ_CUDA=1 CUDA_ARCH=-arch=sm_86
CC=gcc CXX=g++ make -j$(nproc) qising USE_CUDA=1 CUDA_ARCH=-arch=sm_86
```

Test Python on your GPU with [examples/py_gpu_quickstart.py](examples/py_gpu_quickstart.py):

```sh
HYQ_USE_GPU=1 PYTHONPATH=py python3 examples/py_gpu_quickstart.py
```

Inside Python, `hyq.gpu_info()` reports your card and VRAM. Both simulators keep a `128 MiB` VRAM safety reserve and raise `HYQ_E_MEMORY` (`-6`) cleanly instead of crashing the driver.

### Step 4: Linux Troubleshooting

- **`error while loading shared libraries: libcudart.so.12`:** Export `LD_LIBRARY_PATH=/usr/local/cuda/lib64:${LD_LIBRARY_PATH:-}`. Better yet, rebuild passing `CUDA_LIBDIR=/usr/local/cuda/lib64` so `-Wl,-rpath` bakes it in.
- **`nvcc fatal: unsupported GNU version!`:** Newer GCC versions sometimes outpace older `nvcc` releases. Install `g++-12` and pass `NVCC="nvcc -ccbin g++-12"`.
- **AddressSanitizer + CUDA shadow-gap collision:** NVIDIA UVA `cuInit()` clashes with GCC ASan's shadow gap (live-verified on `laptop-01`). `sim/Makefile`'s `test-asan` links `src/gpu_stub.c` for clean ASan+LSan, while GPU kernels are checked with `make test-gpu-memcheck` (`compute-sanitizer --tool memcheck`). Custom ASan binaries linked against CUDA `libhyq.so` need `ASAN_OPTIONS=protect_shadow_gap=0:detect_leaks=0`.

---

## Chapter 3 — Windows (WSL2 Recommended Primary Path + Honest Native Specs)

**Verification Badge:** `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]`

> **Honesty Banner — `[BUILD-SPEC ONLY — UNTESTED ON REAL WINDOWS]`**
> Our live Polemos fleet runs macOS `arm64` and Linux `x86_64` (laptops and Slurm clusters). None of the fleet machines run native Windows, so we never invent fake Windows terminal logs or timings here. Path 3A gives you a real Ubuntu Linux environment inside Windows via WSL2. Paths 3B and 3C document source-verified ABI details if you specifically need a native `.dll`.

### Path 3A (Recommended Primary Path): WSL2 + Ubuntu

> **Wait — why does the word `WSL2` exist?**
> *WSL2* (*Windows Subsystem for Linux*) runs a genuine Linux kernel inside Windows. You get fast builds, real POSIX tools, and direct access to your Windows NVIDIA GPU.

1. Open PowerShell **as Administrator** and install Ubuntu:
   ```powershell
   wsl --install -d Ubuntu-24.04
   ```
   Reboot once if Windows asks you to.
2. **Put the repo inside Linux home (`~`), NOT `/mnt/c`!**
   ```sh
   cd ~
   git clone <repo-url> qiskit_scaluq_c
   cd qiskit_scaluq_c
   ```
   Cross-OS `/mnt/c/Users/...` mounts slow `make` down dramatically and lose POSIX file permissions. Keeping files inside `~` makes everything snappy.
3. Follow **Chapter 2 (Linux)** from top to bottom inside your Ubuntu terminal.
4. **CUDA on WSL2 rule (very important!):** Install the normal **NVIDIA Game Ready or Studio Driver on Windows**. Inside WSL2 Ubuntu, install **only** `cuda-toolkit` (`nvcc`, `libcudart`, `libcublas`, `libcusparse`). Never install `cuda-drivers` or a Linux `.run` display driver inside WSL2, because it overwrites Microsoft's `/usr/lib/wsl/lib/libcuda.so` bridge.
5. **Browser access:** When you run the local portal or Jupyter on `127.0.0.1:8765` inside WSL2, Windows forwards it automatically. Open `http://127.0.0.1:8765/` in Edge, Chrome, or Firefox.

### Path 3B (`[BUILD-SPEC ONLY]`): Native Windows via MSYS2 / MinGW-w64 (`UCRT64`)

If you must load a native `.dll` directly from Windows Python without WSL2, read these exact repository constraints first. `[BUILD-SPEC ONLY]` marks compiler behavior that depends on your local toolchain rather than repo source.

- **Makefile extension & linker flags (source-verified):** [Makefile](Makefile) checks `UNAME_S := $(shell uname -s)` and maps `Darwin` to `.dylib` and every non-`Darwin` OS to `.so` with `-shared -fPIC`. Because MSYS2 reports non-`Darwin` `uname -s`, `make all` writes `build/libhyq.so` and `make qising` writes `build/libqising.so` (PE DLL contents despite the `.so` filename). `[BUILD-SPEC ONLY]` On some MinGW GCC versions, `-fPIC` emits a warning under `-Werror` because PE-COFF x64 code is already position-independent. [ising/Makefile](ising/Makefile) also passes ELF-only `-Wl,-soname,libqising.so -Wl,--version-script=src/qising.map`.
- **Auto-search vs. optional `.dll` rename (source-verified):** `py/hyq/_abi.py` (line 264) and `py/qising/_abi.py` (line 104) already search `.so` first on non-`darwin` platforms. An unmodified MSYS2 build at `build/libhyq.so` and `build/libqising.so` is found automatically. As an **optional** `[BUILD-SPEC ONLY]` step, if you rename those files to `.dll` (or override `SHLIB_EXT=dll`), point `HYQ_LIB` and `QISING_LIB` to the renamed `.dll` paths:
  ```bat
  set HYQ_LIB=C:\path\to\repo\build\libhyq.dll
  set QISING_LIB=C:\path\to\repo\build\libqising.dll
  ```
- **Python `3.8+` `ctypes.CDLL(full_path)` DLL-search rule (`[BUILD-SPEC ONLY]`):** Since Python `3.8`, Windows `ctypes.CDLL(full_path)` searches the target `.dll`'s own folder, `System32`, and folders registered with `os.add_dll_directory(...)`. It **does NOT search `PATH`**. Use either of these two remedies without editing `py/`:
  1. Copy the MinGW-w64 `UCRT64` runtime DLLs (`libgomp-1.dll`, `libwinpthread-1.dll`, `libstdc++-6.dll`, `libgcc_s_seh-1.dll`) and `cudart64_*.dll` (if CUDA-linked) right next to `libhyq.dll` and `libqising.dll`.
  2. Call `os.add_dll_directory(r"C:\msys64\ucrt64\bin")` at the top of your Python script **before** `import hyq` or `import qising`.

> **Wait — why do the words `LP64` and `LLP64` exist?**
> On 64-bit Linux and macOS (`LP64`), C's `long` is `64` bits. On 64-bit Windows (`LLP64`), C's `long` is only `32` bits. Using explicit sizes like `int32_t` and `uint64_t` guarantees both systems draw identical struct layouts.

- **LLP64 struct safety (source-verified):** Public headers in `include/hyq/*.h` and `include/qising/*.h` contain **zero** bare `long` or `unsigned long` fields. `py/` uses **zero** `ctypes.c_long`. Every struct uses fixed-width C99 types (`int32_t`, `uint32_t`, `uint64_t`, `size_t`, `double`, pointers), matching the 30 struct-size assertions in `py/hyq/_abi.py` whenever 64-bit Python pairs with a 64-bit `UCRT64` build.

### Path 3C (`[BUILD-SPEC ONLY]`): Native MSVC (`cl.exe`) + `CMakeLists.txt`

The current [CMakeLists.txt](CMakeLists.txt) targets GCC and Clang on POSIX systems. Specifically, line 16 sets `add_compile_options(-Wall -Wextra -Werror -pedantic)` and links POSIX `m` (`target_link_libraries(... PUBLIC m)`).

In addition, [ising/CMakeLists.txt](ising/CMakeLists.txt) (line 48) passes GNU `ld`'s `--version-script` on non-Apple Unix targets. `[BUILD-SPEC ONLY]` Stock MSVC `cl.exe` rejects those GCC/GNU flags, so use WSL2 (Path 3A) unless you are actively porting a Windows C++ host application.

---

## Chapter 4 — Unix HPC Cluster with NO `sudo` Access

**Verification Badges:**
- `[VERIFIED LIVE — TU Delft DelftBlue Linux x86_64 Slurm (no-sudo HPC, GCC + 3900M/CPU limit)]`
- `[FLEET SPEC — Leiden ALICE Linux x86_64 Slurm (alice3/alice4, configure-via-questionnaire)]`

Clusters look scary at first, yet they are wonderfully polite. You never need administrator (`sudo`) rights to build or run `hyq`.

> **HARD FLEET LAW — NEVER USE `snellius`**
> Never run builds, tests, or Slurm jobs on any host containing `snellius` (those SBUs belong to a separate allocation). Our tools reject the exact `snellius` substring. Do **not** block `surf` — fleet machine `laptop-02` is `surf-macbookpro`.

### Step 1: Load Compiler, Python & CUDA Modules

Shared clusters keep several versions of GCC and Python side by side. Environment Modules (`module avail` / `module load`) pick the set you want for your current shell.

On **TU Delft DelftBlue** ([_shared/fleet/delftblue.md](_shared/fleet/delftblue.md)), load the verified stack:

```sh
module load 2024r1 gcc cmake openblas python
# On GPU partitions, also load CUDA:
# module load cuda
```

On **Leiden ALICE** (`alice3` / `alice4`, [_shared/fleet/alice.md](_shared/fleet/alice.md)), load `GCC`, `CMake`, `OpenBLAS`, and Python `>= 3.11` matching your `setup/questionnaire.md` versions.

### Step 2: Prefix-Free Build in `$HOME` or `$SCRATCH`

Because `hyq` and `qising` write self-contained libraries directly into `./build/` with no `make install` step, zero root privileges are needed:

```sh
CC=gcc CXX=g++ make -j8 all
CC=gcc CXX=g++ make -j8 qising
```

### Step 3: Non-Root Python Environments (`$SCRATCH` `.venv` + Offline Wheelhouse)

Put your virtual environment in scratch storage instead of `$HOME` quotas or `pip install --user`. That prevents collisions when cluster Python modules upgrade.

```sh
python3 -m venv /scratch/$USER/venvs/hyq-hpc
/scratch/$USER/venvs/hyq-hpc/bin/pip install --upgrade pip
/scratch/$USER/venvs/hyq-hpc/bin/pip install numpy scipy matplotlib jupyter nbconvert
```

If a minimal cluster image strips `ensurepip`, fall back to `PYTHONUSERBASE=/scratch/$USER/pyuser pip install --user ...`.

> **Wait — why does the word `wheelhouse` exist?**
> Many HPC nodes have no internet access. A *wheelhouse* is a local folder full of pre-downloaded Python installer files (`.whl`) that you copy over once and install offline.

For **air-gapped nodes**, download wheels on your laptop first. Match `--python-version` to the cluster's `python3 --version` output (example below uses `3.11`), or offline install fails with "no matching distribution":

```sh
pip download --only-binary=:all: --platform manylinux2014_x86_64 --python-version 3.11 \
  -d ./wheelhouse numpy scipy matplotlib
```

Copy `./wheelhouse` to `/scratch/$USER/wheelhouse` with `scp` or `rsync`, then install completely offline:

```sh
/scratch/$USER/venvs/hyq-hpc/bin/pip install --no-index --find-links=/scratch/$USER/wheelhouse \
  numpy scipy matplotlib
```

### Step 4: Environment Variable Reference Card

| Variable | Value | What It Does |
|---|---|---|
| `PYTHONPATH` | `/abs/path/to/repo/py` | Lets Python `import hyq` and `import qising` without `pip install -e`. |
| `HYQ_LIB` | `/abs/path/to/repo/build/libhyq.so` | Points `py/hyq` to `libhyq` (`.dylib` on macOS, `.dll` on Windows). |
| `QISING_LIB` | `/abs/path/to/repo/build/libqising.so` | Points `py/qising` to `libqising` (`.dylib` on macOS, `.dll` on Windows). |
| `HYQ_USE_GPU` | `""`, `"0"`, or `"1"` | Per-script / notebook convention in `examples/` and tutorials requesting CUDA. `py/hyq/` itself does **not** read `HYQ_USE_GPU`. |
| `OMP_NUM_THREADS` | Match `--cpus-per-task` | Caps OpenMP threads (e.g., `24` on DelftBlue, `16` on ALICE). Pair with `OMP_PROC_BIND=close`. |
| `LD_LIBRARY_PATH` | Add `$CUDA_HOME/lib64` | Helps Linux locate `libcudart.so` when a CUDA module does not set `rpath`. |

### Step 5: Slurm `sbatch` Templates

> **Wait — why does the word `Slurm` exist?**
> *Slurm* is the cluster's queue manager. You write a short recipe script describing how many CPUs, memory, and minutes you need, then hand it to `sbatch`.

#### Template A — TU Delft DelftBlue (`[VERIFIED LIVE]`)

Notice the memory line! Slurm on DelftBlue rejects `--mem-per-cpu=4G` because its cap is `3996 MB/CPU`. Always use `3900M` or lower.

Create the log folder before submitting (`mkdir -p /scratch/$USER/hyq_runs`), because Slurm does not create `--output` directories. The script uses the `/scratch/$USER/venvs/hyq-hpc` venv from Step 3 (stdlib-only `_tools/hyq_doctor.py` also works with `python3` from `module load python`).

```sh
#!/bin/bash
#SBATCH --job-name=hyq-verify
#SBATCH --partition=compute
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=24
#SBATCH --mem-per-cpu=3900M   # DelftBlue enforces <= 3996 MB/CPU (4G is rejected!)
#SBATCH --time=00:30:00
#SBATCH --output=/scratch/%u/hyq_runs/slurm-%j.out

set -euo pipefail
module load 2024r1 gcc cmake openblas python
export OMP_NUM_THREADS=${SLURM_CPUS_PER_TASK}
export OMP_PROC_BIND=close
export PYTHONPATH="$PWD/py"
export HYQ_LIB="$PWD/build/libhyq.so"
export QISING_LIB="$PWD/build/libqising.so"

/scratch/$USER/venvs/hyq-hpc/bin/python _tools/hyq_doctor.py --skip-gpu
make test && make test-py && make test-qising-py
```

#### Template B — Leiden ALICE (`[FLEET SPEC]`)

Use `--partition=cpu-short` for quick smoke checks (`12Q`) or `--partition=cpu-medium` for `14Q` PTM sweeps. Create `/data1/$USER/hyq_runs` before running `sbatch` (`mkdir -p /data1/$USER/hyq_runs`) so raw Slurm logs land outside git.

```sh
#!/bin/bash
#SBATCH --job-name=hyq-alice
#SBATCH --partition=cpu-short
#SBATCH --nodes=1
#SBATCH --ntasks=1
#SBATCH --cpus-per-task=16
#SBATCH --time=00:30:00
#SBATCH --output=/data1/%u/hyq_runs/slurm-%j.out

set -euo pipefail
# Load exact GCC, CMake, OpenBLAS, and Python >= 3.11 module versions from setup/questionnaire.md
export OMP_NUM_THREADS=${SLURM_CPUS_PER_TASK}
export OMP_PROC_BIND=close
export PYTHONPATH="$PWD/py"
export HYQ_LIB="$PWD/build/libhyq.so"
export QISING_LIB="$PWD/build/libqising.so"

~/venvs/hyq-alice/bin/python _tools/hyq_doctor.py --skip-gpu
make test && make test-py && make test-qising-py
```

**Viewing the local docs portal over SSH:** Keep the portal bound to loopback (`127.0.0.1:8765`) and tunnel from your laptop:

```sh
ssh -L 8765:127.0.0.1:8765 <cluster-alias>
# On the cluster:
make docs-serve
# On your laptop browser: open http://127.0.0.1:8765/
```

---

## Chapter 5 — Troubleshooting FAQ, Verification Matrix & Opt-In Pages

Everyone hits a small bump sooner or later. Here are the ten fastest rescues, our full check table, and an opt-in static-site snippet.

### Table 2.1 — The 10 Most Common "Oh No!" Moments

| # | Symptom / Error Message | Why It Happened | Cozy 1-Line Fix |
|---|---|---|---|
| 1 | `ModuleNotFoundError: No module named 'hyq'` (or `'qising'`) | Python does not know to look inside `./py` yet. | Prefix your command with `PYTHONPATH=py` (or run `export PYTHONPATH="$PWD/py"`). |
| 2 | `OSError / ImportError: cannot locate libhyq.{dylib,so}` | The C/C++ shared library is not built yet, or lives elsewhere. | Run `make all` from repo root (and export `HYQ_LIB="$PWD/build/libhyq.so"` if needed). |
| 3 | `OSError / ImportError: cannot locate libqising.{dylib,so}` | `make all` builds `libhyq` only; sibling `qising` has its own target. | Run `make qising` from repo root to build `build/libqising.{dylib,so}`. |
| 4 | `sim/tests/run_polemos_sim.sh: 11: clang: not found` (GCC-only Linux) | Plain `make` uses system `cc`/`g++`, while shell scripts like `run_polemos_sim.sh` default to `CC=${CC:-clang}`. | Pass `CC=gcc CXX=g++` explicitly (e.g., `CC=gcc CXX=g++ sh sim/tests/run_polemos_sim.sh`). |
| 5 | `clang: error: unsupported option '-fopenmp'` on macOS | `-fopenmp` was forced onto Apple's stock `/usr/bin/clang++`. | Let `Makefile` auto-probe `OMP`, or use Homebrew LLVM (`CC=$(brew --prefix llvm)/bin/clang CXX=$(brew --prefix llvm)/bin/clang++ make all`). |
| 6 | `CUDA error: no kernel image is available for execution on the device` | `CUDA_ARCH` defaulted to `-arch=sm_86`, mismatching your GPU family. | Rebuild with your card's arch: `make clean && make all HYQ_CUDA=1 CUDA_ARCH=-arch=sm_89`. |
| 7 | `error while loading shared libraries: libcudart.so.12` | Linux could not locate the CUDA runtime library. | Run `export LD_LIBRARY_PATH=/usr/local/cuda/lib64:${LD_LIBRARY_PATH:-}` (or pass `CUDA_LIBDIR`). |
| 8 | `sbatch: error: Memory specification can not be satisfied` on DelftBlue | `--mem-per-cpu=4G` exceeds DelftBlue's `3996 MB/CPU` limit. | Change `--mem-per-cpu=4G` to `--mem-per-cpu=3900M`. |
| 9 | `HyqError: HYQ_E_UNSUPPORTED (-2)` when calling `GpuNoiselessSim` | Current build linked the CPU stub (`HYQ_CUDA=0`), or no GPU is visible. | Guard with `sim = hyq.GpuNoiselessSim() if hyq.gpu_available() else hyq.NoiselessSim()`. |
| 10 | `OSError: [Errno 98]` (Linux) / `[Errno 48]` (macOS) `Address already in use` | Port `8765` is busy and `--strict-port` was passed (`hyq_portal.py serve` normally falls back to `8766`–`8795`). | Drop `--strict-port`, or pass `--port 8800`. |

### Table 2.2 — Post-Install Verification Matrix

| Command | Requires | Typical Time | What It Proves |
|---|---|---|---|
| `python3 _tools/hyq_doctor.py` | Python stdlib (`>= 3.9`) | `< 2 s` | Toolchain, `libhyq` (`LIB_ABI == 3`) 2Q Bell check, isolated `libqising` (`QISING_ABI = 1`), `hardware_configs/`, optional deps & GPU |
| `make test` | C99/C++17 compiler + Python stdlib | `< 10 s` | `libhyq` build, 18 headers clean under `-std=c99` & `-std=c++17`, `test_core` + UBSan, `ctypes` parity, `check_boundaries.py` |
| `make test-py` | Built `libhyq` + Python stdlib | `< 8 s` | Core Python bindings, borrow-counted handles, wrappers, optimizers, and algorithms |
| `make qising && make test-qising-py` | C99/C++17 compiler + Python stdlib | `< 8 s` | Sibling `libqising` (`QISING_ABI = 1`, `43/43` `qising_*` exports) + `py/qising` with zero `hyq` coupling |
| `make docs-check && make docs-build` | Python stdlib (`>= 3.9`) | `< 10 s` | `check-icm` + manual/wiki/glossary links resolve, offline portal built inside gitignored `build/portal/` |
| `make test-gpu && make test-qising-cuda` | *(Optional)* Linux NVIDIA CUDA host | `~60 s` (RTX 3050 Ti, warm; `71.6 s` first run after `make all`) | Live FP64 CUDA `hyq` engines and stream-isolated `qising` GPU solvers |

*Table 2.2 timings measured live on `laptop-01` / `laptop-02`: `doctor` `0.11 s` / `0.30 s`, `make test` `0.25 s` / `0.32 s`, `make test-py` `0.24 s` / `0.40 s`, `qising` + `test-qising-py` `4.09 s` / `2.8 s`, `docs-build` `1.03 s` / `1.56 s`, and GPU (`runs/20261229T001032Z-laptop-01-polemos-table22-timing-gcc-gpu`) `57.8 s` warm (`37.54 s` `test-gpu` + `20.31 s` `test-qising-cuda`) or `71.6 s` first run after `make all` (`50.21 s` + `21.43 s`).*

### Opt-In GitHub Pages Workflow Snippet

> [!WARNING]
> **`onurdanaci/hyq` is a `PRIVATE` repository.**
> On personal GitHub accounts, enabling GitHub Pages from a private repository publishes the built HTML portal to the **public internet**. This repo intentionally ships **no** `.github/workflows/pages.yml` file. Only add the snippet below if you consciously choose to make the portal public (or use GitHub Enterprise Cloud with private Pages enabled).

```yaml
name: Build & Deploy Optional hyq Docs Portal
on:
  workflow_dispatch:
permissions:
  contents: read
  pages: write
  id-token: write
jobs:
  deploy-portal:
    runs-on: ubuntu-latest
    environment:
      name: github-pages
      url: ${{ steps.deployment.outputs.page_url }}
    steps:
      - uses: actions/checkout@v4
      - uses: actions/setup-python@v5
        with:
          python-version: "3.12"
      - run: python3 -I _tools/hyq_portal.py build --out build/portal --reproducible
      - uses: actions/upload-pages-artifact@v3
        with:
          path: build/portal
      - id: deployment
        uses: actions/deploy-pages@v4
```

You made it! Once your checks turn green, continue to [manual/TOC.md](manual/TOC.md) for the hands-on guided tour, or browse [README.md](README.md) and [CONTEXT.md](CONTEXT.md).
