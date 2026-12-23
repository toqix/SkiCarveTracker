# Ski Carve Tracker

This is my project for the Embedded Systems course at ETH Zürich.

Fitness watches and chest straps are everywhere in sports, but for skiing they can't provide the most interesting data: from the wrist you can't measure what your skis are doing. So this is a small prototype wearable that sits on the ski boot instead and tracks the orientation of the boot to analyze your carving turns.

## Hardware

- STM32L476RG
- LSM6DSV16BX IMU
- BMP280 barometer
- Two buttons and two LEDs

## How it works

The main focus of the project was to cleanly measure the 3D orientation of the boot.

This data is easily converted into some interesting metrics about your skiing.

For more details read the [`Report`](Report/main.pdf).

## Repository layout

- `Application/`: application code (tasks, drivers, processing, storage)
- `Core/`, `Drivers/`: STM32CubeMX generated code and HAL
- `ThirdParty/`: FreeRTOS, FlashDB, sensor drivers
- `Visualization/`: macOS SwiftUI app to import runs from the tracker and replay the turns
- `Report/`: LaTeX report

## Building

You need the `arm-none-eabi` GCC toolchain, CMake and Ninja. Clone with submodules, then:

```sh
git submodule update --init
cmake --preset Release
cmake --build --preset Release
```

The Visualization app is a normal Xcode project. To sign it with your own team, copy `Visualization/Config/Local.xcconfig.example` to `Local.xcconfig` and put in your team ID.
