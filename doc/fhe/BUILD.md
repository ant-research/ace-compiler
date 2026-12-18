# Building the FHE Compiler

The FHE compiler and `rtlib` are built from the unified repository root; the former standalone `fhe-cmplr` build and split-repository options are no longer used. Prepare the development environment as described in [SETUP.md](./SETUP.md), then run:

```bash
cmake -S . -B build -GNinja \
  -DCMAKE_BUILD_TYPE=Release \
  -DFHE_BUILD_TEST=ON
cmake --build build
ctest --test-dir build -L fhe --output-on-failure
ctest --test-dir build -L rtlib --output-on-failure
```

Relevant options include `FHE_BUILD_TEST`, `FHE_INSTALL_APP`, `BUILD_WITH_OPENMP`, and the runtime backend switches `FHE_ENABLE_SEAL`, `FHE_ENABLE_SEAL_BTS`, `FHE_ENABLE_OPENFHE`, `FHE_ENABLE_PHANTOM`, and `FHE_ENABLE_ACE`.

The ACE backend is disabled by default and has no default source repository. Enabling it requires an explicit `-DACE_LIBRARY_URL=<repository-url>`. See the [root README](../../README.md) for the complete build sequence and common options.

Install the configured tree with:

```bash
cmake --install build
```
