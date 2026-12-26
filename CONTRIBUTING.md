# Contributing

Bug reports, ideas and pull requests are welcome.

## Before you write code

ReadMD is meant to stay a small, pure reader. Please open an issue first for anything bigger than a fix. It does not take on editing, web engines, frameworks or runtime dependencies. The decisions are in [docs/PROJECT.md](docs/PROJECT.md).

## Build and test

Build steps are in the [README](README.md#build).

Core tests:

```powershell
cmake -S core -B build/core -DREADMD_BUILD_TESTS=ON
cmake --build build/core --config Debug
ctest --test-dir build/core -C Debug --output-on-failure
```

Windows smoke test, after building:

```powershell
windows/tests/smoke.ps1 -Exe build/windows/Release/ReadMD.exe
```

## Pull requests

- Work on a branch and open a pull request. The maintainer reviews every change before it is merged.
- The checks on GitHub must pass.
- A fixed bug gets a test.
- Follow the C++ rules in [docs/core.md](docs/core.md): C++17, no exceptions, no RTTI, RAII.

## License

Contributions come in under the same terms as ReadMD: GPL-3.0 with the [App Store exception](LICENSE-EXCEPTION.md). By opening a pull request you agree to that and confirm the work is yours to give.
