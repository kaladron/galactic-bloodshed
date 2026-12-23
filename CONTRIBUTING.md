# Contributing to Galactic Bloodshed

Thank you for contributing to Galactic Bloodshed!

## First-time Setup

**⚠️ Important:** After cloning the repository, please install git hooks:

```bash
./tools/install-hooks.sh
```

This installs a pre-commit hook that checks code formatting before commits.

## Code Formatting

We use clang-format to maintain consistent code style.

**Check if your code is formatted correctly:**
```bash
ninja -C build format
```

**Fix formatting issues:**
```bash
ninja -C build format-fix
```

**Note:** The pre-commit hook will check this automatically if you've run `install-hooks.sh`.

## Development Workflow

1. Install hooks: `./tools/install-hooks.sh` (first time only)
2. Make your changes
3. Check formatting: `ninja -C build format-fix`
4. Commit your changes (hook will verify formatting)
5. Push and open a PR

## Building and Testing

```bash
# Configure
cmake -S . -B build

# Build
cmake --build build

# Run tests
(cd build && ctest)
```

## Fuzzing

Opt-in libFuzzer targets (`dispatch_fuzz`, `session_stream_fuzz`, `parsers_fuzz`)
cover untrusted command dispatch, session byte-stream decoding, and scalar/path
parsers when `libclang_rt.fuzzer` is installed:

```bash
cmake -S . -G Ninja -B /tmp/gb-build-fuzz -DCMAKE_BUILD_TYPE=RelWithDebInfo -DENABLE_FUZZING=ON
ninja -C /tmp/gb-build-fuzz dispatch_fuzz session_stream_fuzz parsers_fuzz
GB_HELPDIR="$PWD/help" GB_DATADIR="$PWD/data" GB_STATEDIR=/tmp/gb-fuzz-state \
  /tmp/gb-build-fuzz/gb/dispatch_fuzz -max_total_time=30
```

## Questions?

See [AGENTS.md](AGENTS.md) for detailed architecture and coding guidelines.
