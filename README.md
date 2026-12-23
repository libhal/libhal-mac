# libhal-mac

[![✅ Checks](https://github.com/libhal/libhal-mac/actions/workflows/ci.yml/badge.svg)](https://github.com/libhal/libhal-mac/actions/workflows/ci.yml)
[![GitHub stars](https://img.shields.io/github/stars/libhal/libhal-mac.svg)](https://github.com/libhal/libhal-mac/stargazers)
[![GitHub forks](https://img.shields.io/github/forks/libhal/libhal-mac.svg)](https://github.com/libhal/libhal-mac/network)
[![GitHub issues](https://img.shields.io/github/issues/libhal/libhal-mac.svg)](https://github.com/libhal/libhal-mac/issues)

User space driver libraries for the Mac OSX operating system.

## 📚 Software APIs & Usage

To learn about available kernel APIs, documentation will be be made available soon.

To see some example code on how various APIs are used, see the programs inside the `v1/demos` folder.

## 🧰 Setup

Following the
[🚀 Getting Started](https://libhal.github.io/latest/getting_started/)
instructions.

## 🏗️ Building Demos

All applications must be built on a mac to get a suitable binary.

The demos use the `latest` version of the `libhal-mac` package to work. Before you can build the demos you need to create the `latest` package:

```bash
conan create v1 -pr:a hal/tc/llvm
```

> [!NOTE]
> By not specifying a `--version`, the version `latest` is chosen.

Now you can build demos by running the following command:

```bash
conan build v1/demos -pr:a hal/tc/llvm
```

> [!NOTE]
> GCC is not currently supported.

If you'd like to make a minimum sized binary or a debug binary use the following commands:

```bash
# For minimum sized binaries (optimized for small code size)
conan build v1/demos -pr:a hal/tc/llvm -s build_type=MinSizeRel
```

```bash
# For debug binaries (low optimization)
conan build v1/demos -pr:a hal/tc/llvm -s build_type=Debug
```

We default to `Release` builds when building for Mac OSX.
By default the binaries will be built in the `./v1/demos/build/mac/Release`
directory. There you can find your executables and build artifacts.
For `MinSizeRel` the binaries will be in `./v1/demos/build/mac/MinSizeRel`.
For `Debug` the binaries will be in `./v1/demos/build/mac/Debug`.

## 💾 Executing Programs

To execute the program simply run the following:

For `Release` builds:

```bash
./v1/demos/build/mac/Release/mac_demos_serial
```

For `MinSizeRel` builds:

```bash
./v1/demos/build/mac/MinSizeRel/mac_demos_serial
```

For `Debug` builds:

```bash
./v1/demos/build/mac/Debug/mac_demos_serial
```

## Contributing

See [`CONTRIBUTING.md`](CONTRIBUTING.md) for details.

## License

Apache 2.0; see [`LICENSE`](LICENSE) for details.
