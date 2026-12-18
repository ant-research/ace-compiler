# Coding style

This document is the single source of truth for the coding-style constraints of
the ACE compiler. The machine-readable rules live in [`devtools/`](devtools);
this file summarises them and explains how to run the checks.

Style checks are **not** part of the CMake build. Run them manually (or from an
external CI pipeline) before sending a change for review.

## Scope

The rules apply to all hand-written C, C++ and Python sources in `include/`,
`src/`, `tests/`, `benchmark/`, `bindings/` and `devtools/`.

Exempt from reformatting:

- `build/` output and other generated files;
- vendored third-party code (for example under `third-party/`);
- generated sources such as `*.pb.cc`, `*_type.cxx` produced by the build.

## C / C++

### Formatting

Formatting is defined by [`devtools/.clang-format`](devtools/.clang-format) and
is applied with **clang-format 16**:

- base style: Google;
- indentation: 2 spaces;
- access-modifier offset: -2;
- consecutive assignments, declarations and macros are aligned;
- arrays of structs are left-aligned;
- pointer alignment is not derived from the declaration;
- the Google default column limit of 80 columns applies.

Use the `.cxx` extension for C++ sources — **do not** use `.cpp`. C sources use
`.c`, headers use `.h`.

### Naming

Naming is checked by clang-tidy's `readability-identifier-naming` configured in
[`devtools/.clang-tidy`](devtools/.clang-tidy). The `Leading_upper_snake_case`
case style requires **clang-tidy 18 or newer**.

| Entity | Case | Example |
| --- | --- | --- |
| struct / class / union / enum / typedef | `UPPER_CASE` | `MY_STRUCT` |
| enum constant | `UPPER_CASE` | `MODE_FAST` |
| macro | `UPPER_CASE` | `MAX_SIZE` |
| `constexpr` variable | `UPPER_CASE` | `BUFFER_SIZE` |
| namespace | `lower_case` | `ace` |
| local variable | `lower_case` | `node_count` |
| data member | `lower_case`, prefix `_` | `_opcode` |
| global variable / function / method | `Leading_upper_snake_case` | `Compute_shape` |

`Leading_upper_snake_case` capitalizes only the first word; the remaining
underscore-separated words are lower case (for example `Compute_shape`,
`Foo_bar_baz`, `Cobra_case`).

## Python

Python follows [PEP 8](https://peps.python.org/pep-0008/) with a maximum line
length of **100** characters.

The toolchain, as recorded in [`devtools/README.md`](devtools/README.md):

- **autopep8 2.3.1** — automatic formatting (`--max-line-length 100`);
- **flake8 7.1.1** — linting, configured by
  [`devtools/.flake8`](devtools/.flake8) (derived from the PyTorch
  configuration, plus `pep8-naming`);
- **mypy 1.13.0** — type checking, configured by
  [`devtools/.mypy.ini`](devtools/.mypy.ini) (`python_version = 3.8`);
  run it manually for files where flake8 reports `T499`.

Per-file ignores in `.flake8` allow re-exports in `__init__.py` (`F401`) and
undefined names under the `test/**` patterns (`F821`).

## Running the checks

The all-in-one checker lives in
[`devtools/check_coding_style.py`](devtools/check_coding_style.py). It formats
Python with autopep8, lints with flake8, formats C/C++ with clang-format and
checks naming with clang-tidy.

clang-tidy needs a compilation database, so configure the build first:

```bash
cmake -S . -B build -GNinja -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

Check files changed against `origin/HEAD` (falls back to staged files, then the
last commit); add `-n` for a dry run that only reports issues:

```bash
python3 devtools/check_coding_style.py -b build -n -x third-party
```

Check the whole tree:

```bash
python3 devtools/check_coding_style.py --all -b build -n -x third-party
```

Run a single tool directly when you only need one of them:

```bash
# C/C++ formatting
clang-format -style=file:devtools/.clang-format -i path/to/file.cxx

# C/C++ naming (requires build/compile_commands.json)
clang-tidy -p build --config-file=devtools/.clang-tidy path/to/file.cxx

# Python formatting and lint
autopep8 --max-line-length 100 -i path/to/file.py
flake8 --config devtools/.flake8 --mypy-config devtools/.mypy.ini path/to/file.py
mypy --config-file devtools/.mypy.ini path/to/file.py
```
