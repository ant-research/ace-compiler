# Building the NN Front-End

The NN front-end is built from the unified repository root; the former standalone `nn-addon` build and split-repository options are no longer used. Prepare the development environment as described in [SETUP.md](./SETUP.md), then run:

```bash
cmake -S . -B build -GNinja \
  -DCMAKE_BUILD_TYPE=Release \
  -DNN_BUILD_TEST=ON
cmake --build build
ctest --test-dir build -L nn --output-on-failure
```

Relevant options include `NN_BUILD_TEST`, `NN_INSTALL_APP`, `BUILD_STATIC`, `BUILD_SHARED`, `BUILD_UNITTEST`, and `BUILD_BENCH`. See the [root README](../../README.md) for the complete build sequence and common options.

Install the configured tree with:

```bash
cmake --install build
```
