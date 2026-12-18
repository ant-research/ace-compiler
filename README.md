# Introduction

<b>ANT-ACE</b> is a Fully Homomorphic Encryption (FHE) Compiler Framework designed for automating Neural Network (NN) Inference. ANT-ACE accepts a pre-trained ONNX model as input and directly generates C/C++ programs to perform NN inference on encrypted data.

FHE represents a revolutionary cryptographic technology that enables direct computations on encrypted data without the need for decryption. This powerful technique allows for the manipulation of sensitive data while ensuring that the computing party remains unaware of the actual information, yet still produces valuable encrypted output.

<div align="center"><i>Decrypt(Homo_Add(Encrypt(a), Encrypt(b))) == Add(a, b)</i></div>
<div align="center"><i>Decrypt(Homo_Mult(Encrypt(a), Encrypt(b))) == Mult(a, b)</i></div>

ANT-ACE is tailored for Privacy-Preserving Machine Learning (PPML) Inference Applications. In this setup, ML inference operates in the cloud, enabling clients to upload their data and receive inference results. Typically, ML inference services transfer both data and results in plaintext, risking exposure to privacy breaches. Although traditional symmetric encryption secures data during transmission, it does not prevent privacy leaks within the cloud infrastructure. There is a risk that service providers might access the data, either inadvertently or with malicious intent. However, using homomorphic encryption allows ML inference to be performed directly on encrypted user data. This method ensures that sensitive user data is shielded from unauthorized access at all stages of the cloud-based inference process.

<p align="center"><img src="doc/images/ace-ppml.png" width="40%"></p>

ANT-ACE takes a pre-trained ML model as input and compiles it into an FHE program directly for both the server side and client side. This makes ANT-ACE easily integrable into any existing ML framework, such as ONNX, PyTorch, TensorFlow, and others. In this way, the development of FHE applications is greatly simplified. As a result, developers won't need to understand the sophisticated mathematical foundations behind FHE, grasp the intricacies of effectively using FHE libraries, or manually manage trade-offs between correctness, security, and performance involving security parameter selection and complex optimizations regarding homomorphic operations such as noise and scale management. This significantly simplifies the development process for FHE applications.

<p align="center"><img src="doc/images/ace-ml-integ.png" width="80%"></p>

Currently, ANT-ACE is designed with a compiler infrastructure that supports five levels of abstraction (i.e., five IRs) to compile pre-trained ML models operating on multi-dimensional tensors into low-level polynomial operations. These five phases successively translate pre-trained models into C/C++ programs by automatically performing various analyses and optimizations to make trade-offs between correctness, security, and performance.

<p align="center"><img src="doc/images/ace-arch.png" width="90%"></p>

The ANT-ACE compiler framework marks an initial step in our FHE compiler technology research. We have developed fundamental capabilities for an FHE compiler focused on privacy-preserving machine learning inference, showcased through multiple abstraction levels that automate ONNX model inference using CKKS-encrypted data on CPUs. Future extensions of ANT-ACE will support various input formats and FHE schemes across different computing architectures, including GPUs, enhanced by contributions from open-source communities.

## Repository overview

ANT-ACE is a unified FHE compiler repository containing the AIR compiler infrastructure, NN front-end, FHE compiler, and runtime library (`rtlib`).

- `include/` — public headers, split by layer: `include/air`, `include/nn`, `include/fhe`, `include/rt`
- `src/` — sources and component build files:
  - `src/air` — AIR infrastructure (base/core/driver/opt/cg/plugin/util + irgen)
  - `src/nn` — NN front-end (onnx/onnx2air/vector/llama/opt/driver)
  - `src/fhe` — FHE compiler (ckks/poly/sihe/opt/cg/driver)
  - `src/rtlib` — standalone runtime sub-build (common/ant/seal/openfhe/phantom/ace)
- `tests/` — tests organized as `tests/<layer>/{unit,integration,e2e}`; FHE additionally has `accuracy/perf`
- `benchmark/` — rtlib benchmarks
- `cmake/` — build helpers and modules
- `devtools/` — formatting/checking tools and hooks
- `doc/` — design documents per layer
- `bindings/` — Python bindings (`dsl_pybind11`)
- [`Dockerfile`](Dockerfile) — development image, built from the repository root
- [`CODING_STYLE.md`](CODING_STYLE.md) — coding-style rules and how to check them

## Development environment

Build the supplied Ubuntu development image from the repository root, then mount the source tree in a container:

```bash
docker build -t ace-compiler:dev .
docker run --rm -it -v "$PWD:/app" -w /app ace-compiler:dev bash
```

The `Dockerfile` lists the required Linux and Python packages for a non-containerized setup.

## Build and test

Run the following commands from the repository root in the development environment:

```bash
cmake -S . -B build -GNinja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Build order is fixed: `air → nn → fhe`; `rtlib` is built as a standalone `ExternalProject` sub-build triggered from the FHE stage.

Common options:

- `BUILD_STATIC`, `BUILD_SHARED`, `BUILD_UNITTEST`, `BUILD_BENCH`
- `AIR_BUILD_TEST`, `NN_BUILD_TEST`, `FHE_BUILD_TEST` — build tests
- `FHE_ENABLE_SEAL`, `FHE_ENABLE_SEAL_BTS`, `FHE_ENABLE_OPENFHE`, `FHE_ENABLE_PHANTOM`, `FHE_ENABLE_ACE` — runtime backends
- `BUILD_WITH_OPENMP` — enable OpenMP
- `ACE_ENABLE_ACCURACY_TESTS` — register FHE accuracy/performance scripts with CTest

CTest labels are `<layer>` x `<kind>`, for example `-L air` or `-L "unit;fhe"`.

The optional ACE backend has no default source repository. To enable it, provide an accessible repository explicitly with `-DFHE_ENABLE_ACE=ON -DACE_LIBRARY_URL=<repository-url>`.

## Include-layout note

The compiler layers share many header basenames (`config.h`, `handler.h`, `pass.h`, and others). They are domain-specific: do not flatten the layer/component subdirectories under `include/`.
