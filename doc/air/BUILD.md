# Building AIR

AIR is built from the unified repository root; the former standalone `air-infra` build is no longer used. Prepare the development environment as described in [SETUP.md](./SETUP.md), then run:

```bash
cmake -S . -B build -GNinja \
  -DCMAKE_BUILD_TYPE=Release \
  -DAIR_BUILD_TEST=ON
cmake --build build
ctest --test-dir build -L air --output-on-failure
```

Relevant options include `BUILD_STATIC`, `BUILD_SHARED`, `BUILD_UNITTEST`, `BUILD_BENCH`, `AIR_BUILD_TEST`, and `AIR_INSTALL_APP`. See the [root README](../../README.md) for the complete build sequence and common options.

Install the configured tree with:

```bash
cmake --install build
```
