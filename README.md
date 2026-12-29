# libhal-mac

[![✅ Checks](https://github.com/libhal/libhal-mac/actions/workflows/ci.yml/badge.svg)](https://github.com/libhal/libhal-mac/actions/workflows/ci.yml)
[![GitHub stars](https://img.shields.io/github/stars/libhal/libhal-mac.svg)](https://github.com/libhal/libhal-mac/stargazers)
[![GitHub forks](https://img.shields.io/github/forks/libhal/libhal-mac.svg)](https://github.com/libhal/libhal-mac/network)
[![GitHub issues](https://img.shields.io/github/issues/libhal/libhal-mac.svg)](https://github.com/libhal/libhal-mac/issues)

User space driver libraries for the Mac OSX operating system.

| Directory | Package version  | Requires |
| --------- | ---------------- | -------- |
| `v1/`     | `1.x.y`          | libhal 4 |
| `v2/`     | `2.0.0-alpha.N`  | libhal 5 |

Each directory is built, tested and released on its own. `v2/` is being ported
from `v1/` one driver at a time and is released as alphas until every driver
is ported. The commands below are for `v1/`, except for
[the v2 demos](#-running-the-v2-demos).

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

## 🧪 Running the v2 demos

Create the package, then build the demos:

```bash
conan create v2 -pr:a hal/tc/llvm-23 --version=latest --build=missing
conan build v2/demos -pr:a hal/tc/llvm-23 --build=missing
```

List the serial ports with `ls /dev/cu.*`, then run a demo with one of them:

```bash
./v2/demos/build/clang-23/Release/serial /dev/cu.usbserial-0001
```

| Demo     | What it does                                                    |
| -------- | --------------------------------------------------------------- |
| `serial` | Sends a line every second and prints what comes back            |
| `can`    | Sends and prints CAN messages, through a [CanOpener][canopener] |

[canopener]: https://github.com/libhal/can-opener

## Contributing

See [`CONTRIBUTING.md`](https://github.com/libhal/.github/blob/main/CONTRIBUTING.md) for details.

## License

Apache 2.0; see [`LICENSE`](LICENSE) for details.
