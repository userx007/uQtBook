# 73. Cross-Compilation for Embedded (Yocto / Buildroot)

- **Concepts** — host/build/target machine roles, sysroot purpose, with an ASCII architecture diagram showing how the ARM binary flows from host compiler to target device
- **CMake toolchain files** — complete, annotated examples for both AArch64 and ARMv7 hard-float, including the critical `CMAKE_FIND_ROOT_PATH_MODE_*` settings that prevent host libraries from polluting the target build
- **Qt's `qt.toolchain.cmake`** — what it does (wraps your base toolchain, sets `QT_HOST_PATH` for host `moc`/`rcc`/`uic`, points `Qt6_DIR` at the ARM Qt install), how it's generated, and a full annotated example of its contents
- **Sysroot setup** — rsync-from-device script, Python symlink fixer for absolute-to-relative symlink conversion, and verification commands
- **Yocto integration** — `bblayers.conf`, `local.conf`, SDK build commands, and a sample `.bb` recipe for your own application
- **Buildroot integration** — menuconfig options, `.config` entries, and a matching toolchain file pointing at `output/staging` as the sysroot
- **Application code** — full CMakeLists.txt, `main.cpp`, `MainWindow.h/.cpp` with embedded-appropriate patterns
- **Deployment** — shell script, systemd service file, QPA plugin selection diagram
- **Debugging** — remote GDB over `gdbserver`, log file redirection
- **Pitfalls table** — 6 common problems with cause and solution, plus CMake find debugging tips


## CMake Toolchain Files for ARM, Configuring Qt's cmake/qt.toolchain.cmake, Sysroot Setup, and Deploying to Embedded Linux Targets

---

## Table of Contents

1. [Introduction](#introduction)
2. [Cross-Compilation Concepts](#cross-compilation-concepts)
3. [Toolchain Setup](#toolchain-setup)
4. [CMake Toolchain Files for ARM](#cmake-toolchain-files-for-arm)
5. [Qt's qt.toolchain.cmake](#qts-qttoolchaincmake)
6. [Sysroot Configuration](#sysroot-configuration)
7. [Yocto Integration](#yocto-integration)
8. [Buildroot Integration](#buildroot-integration)
9. [Building a Qt Application for ARM](#building-a-qt-application-for-arm)
10. [Deploying to Embedded Linux Targets](#deploying-to-embedded-linux-targets)
11. [Debugging Cross-Compiled Applications](#debugging-cross-compiled-applications)
12. [Common Pitfalls and Solutions](#common-pitfalls-and-solutions)
13. [Summary](#summary)

---

## Introduction

Cross-compilation is the process of building software on one platform (the **host**) that is intended to run on a different platform (the **target**). In embedded Linux development, the host is typically an x86_64 Linux or Windows workstation, and the target is an ARM-based device such as a Raspberry Pi, an i.MX8 board, or a custom SBC.

Qt's cross-compilation workflow integrates with CMake's toolchain file mechanism, extended by Qt's own `qt.toolchain.cmake`. Whether you use Yocto (a full embedded Linux build system) or Buildroot (a simpler, faster alternative), the principles are the same: you must provide CMake with knowledge of the target architecture, the cross-compiler binaries, and the sysroot containing target libraries and headers.

```
  HOST MACHINE (x86_64)                TARGET DEVICE (ARM)
  ┌─────────────────────────────┐      ┌──────────────────────┐
  │                             │      │                      │
  │  ┌─────────────────────┐    │      │  ┌────────────────┐  │
  │  │  Qt Source Code     │    │      │  │  Qt Runtime    │  │
  │  │  Your App Source    │    │      │  │  Your App Bin  │  │
  │  └────────┬────────────┘    │      │  └───────▲────────┘  │
  │           │                 │      │          │           │
  │  ┌────────▼────────────┐    │      │          │ deploy    │
  │  │  ARM Cross-Compiler │    │ ─────┼──────────┘           │
  │  │  (aarch64-linux-    │    │      │                      │
  │  │   gnueabihf-g++)    │    │      │  Linux Kernel (ARM)  │
  │  └────────┬────────────┘    │      │  Root Filesystem     │
  │           │                 │      └──────────────────────┘
  │  ┌────────▼────────────┐    │
  │  │  ARM Binary Output  │    │
  │  └─────────────────────┘    │
  └─────────────────────────────┘
```

---

## Cross-Compilation Concepts

Before diving into configuration files, it helps to understand the three machines in a cross-build:

- **Build machine**: Where the compiler itself is compiled (usually same as host for our purposes).
- **Host machine**: Where the compiler runs (your development workstation).
- **Target machine**: Where the compiled binary will run (your ARM embedded device).

The **sysroot** is a directory on the host machine that mirrors the root filesystem of the target. It contains the target's libraries, headers, and other files that the cross-compiler needs to resolve symbols when linking.

```
  SYSROOT DIRECTORY STRUCTURE
  ───────────────────────────
  /opt/sysroots/aarch64-linux-gnu/
  │
  ├── usr/
  │   ├── include/          ← Target headers (Qt, glibc, etc.)
  │   │   ├── qt6/
  │   │   └── ...
  │   ├── lib/              ← Target shared libraries
  │   │   ├── libQt6Core.so
  │   │   ├── libQt6Widgets.so
  │   │   └── ...
  │   └── bin/              ← Target-side tools (if any)
  │
  ├── lib/                  ← Target C runtime libraries
  │   ├── libc.so.6
  │   └── ld-linux-aarch64.so.1
  │
  └── etc/                  ← Target configuration
```

---

## Toolchain Setup

### Installing the ARM Cross-Compiler

On Ubuntu/Debian, install the standard GNU cross-toolchain:

```bash
# For 64-bit ARM (AArch64 / aarch64)
sudo apt-get install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu

# For 32-bit ARM (armhf, hard-float)
sudo apt-get install gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf

# Verify installation
aarch64-linux-gnu-gcc --version
# Output: aarch64-linux-gnu-gcc (Ubuntu 11.4.0-1ubuntu1~22.04) 11.4.0

# Check the cross-compiler's default sysroot
aarch64-linux-gnu-gcc -print-sysroot
# Typically: /usr/aarch64-linux-gnu
```

### Obtaining a Sysroot

You can obtain a sysroot in several ways:

**Method 1: Extract from Yocto build**
```bash
# After a Yocto build, the SDK contains the sysroot
source /opt/poky/3.4/environment-setup-cortexa72-poky-linux
# This sets SDKTARGETSYSROOT, CC, CXX, etc.
echo $SDKTARGETSYSROOT
# /opt/poky/3.4/sysroots/cortexa72-poky-linux
```

**Method 2: Use rsync from a running target**
```bash
# Sync the target's filesystem to your host (creates a local sysroot)
rsync -avz --rsync-path="rsync" \
    root@192.168.1.100:/{lib,usr/lib,usr/include} \
    /opt/sysroots/my-target/
```

**Method 3: Buildroot SDK**
```bash
# Buildroot generates a staging directory usable as sysroot
ls buildroot/output/staging/
# usr/ lib/ etc/ ...
```

---

## CMake Toolchain Files for ARM

A CMake toolchain file is a plain CMake script (`.cmake`) that tells CMake everything about the cross-compilation environment. It is passed via `-DCMAKE_TOOLCHAIN_FILE=`.

### Basic ARM Toolchain File

```cmake
# toolchain-aarch64-linux-gnu.cmake
# Basic CMake toolchain file for 64-bit ARM Linux targets

# ─── System Info ──────────────────────────────────────────────────────────────
# Tell CMake this is a cross-build for Linux on ARM64
set(CMAKE_SYSTEM_NAME      Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

# ─── Sysroot ──────────────────────────────────────────────────────────────────
# The sysroot mirrors the target's root filesystem on the host
set(CMAKE_SYSROOT /opt/sysroots/aarch64-linux-gnu)

# ─── Cross-Compiler Binaries ──────────────────────────────────────────────────
set(CROSS_COMPILE aarch64-linux-gnu-)

set(CMAKE_C_COMPILER   ${CROSS_COMPILE}gcc)
set(CMAKE_CXX_COMPILER ${CROSS_COMPILE}g++)
set(CMAKE_AR           ${CROSS_COMPILE}ar   CACHE FILEPATH "Archiver")
set(CMAKE_RANLIB       ${CROSS_COMPILE}ranlib CACHE FILEPATH "Ranlib")
set(CMAKE_STRIP        ${CROSS_COMPILE}strip CACHE FILEPATH "Strip")
set(CMAKE_LINKER       ${CROSS_COMPILE}ld    CACHE FILEPATH "Linker")

# ─── Compiler Flags ───────────────────────────────────────────────────────────
# Target CPU tuning — adjust for your specific SoC
set(CMAKE_C_FLAGS_INIT
    "--sysroot=${CMAKE_SYSROOT} -march=armv8-a -mtune=cortex-a72")
set(CMAKE_CXX_FLAGS_INIT
    "--sysroot=${CMAKE_SYSROOT} -march=armv8-a -mtune=cortex-a72")
set(CMAKE_EXE_LINKER_FLAGS_INIT
    "--sysroot=${CMAKE_SYSROOT} -Wl,-rpath-link,${CMAKE_SYSROOT}/usr/lib/aarch64-linux-gnu")

# ─── Search Path Control ──────────────────────────────────────────────────────
# Prevent CMake from searching host paths for target libraries
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)  # Use host tools (moc, rcc, etc.)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)   # Only search sysroot for libs
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)   # Only search sysroot for headers
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)   # Only search sysroot for packages

# ─── pkg-config ───────────────────────────────────────────────────────────────
# Point pkg-config at the sysroot's .pc files (not the host's)
set(ENV{PKG_CONFIG_SYSROOT_DIR} ${CMAKE_SYSROOT})
set(ENV{PKG_CONFIG_PATH}
    "${CMAKE_SYSROOT}/usr/lib/aarch64-linux-gnu/pkgconfig:${CMAKE_SYSROOT}/usr/share/pkgconfig")
```

### Armv7 Hard-Float Toolchain File (32-bit)

```cmake
# toolchain-armv7-linux-gnueabihf.cmake
# For 32-bit ARM targets with hard-float ABI (Raspberry Pi 2/3 in 32-bit mode, etc.)

set(CMAKE_SYSTEM_NAME      Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)

set(CMAKE_SYSROOT /opt/sysroots/arm-linux-gnueabihf)

set(CROSS_COMPILE arm-linux-gnueabihf-)
set(CMAKE_C_COMPILER   ${CROSS_COMPILE}gcc)
set(CMAKE_CXX_COMPILER ${CROSS_COMPILE}g++)

# Hard-float ABI flags for Cortex-A class processors
set(CMAKE_C_FLAGS_INIT
    "--sysroot=${CMAKE_SYSROOT} -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard")
set(CMAKE_CXX_FLAGS_INIT
    "--sysroot=${CMAKE_SYSROOT} -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
```

---

## Qt's qt.toolchain.cmake

Qt 6 ships a special toolchain file wrapper — `qt.toolchain.cmake` — that wraps your base toolchain file and adds Qt-specific knowledge: where Qt host tools live, target Qt installation, and cross-compilation overrides.

It is generated by Qt's CMake infrastructure when you configure Qt for a device. Its location after building Qt for a device is typically:

```
<qt-host-install>/lib/cmake/Qt6/qt.toolchain.cmake
```

### What qt.toolchain.cmake Does

```
  qt.toolchain.cmake wraps your base toolchain
  ─────────────────────────────────────────────

  ┌─────────────────────────────────────────────┐
  │            qt.toolchain.cmake               │
  │                                             │
  │  1. Includes your base toolchain file       │
  │     (toolchain-aarch64-linux-gnu.cmake)     │
  │                                             │
  │  2. Sets QT_HOST_PATH                       │
  │     (where host moc/rcc/uic live)           │
  │                                             │
  │  3. Sets Qt6_DIR to target Qt install       │
  │     (ARM Qt libraries in sysroot)           │
  │                                             │
  │  4. Configures QT_QMAKE_TARGET_MKSPEC       │
  │                                             │
  │  5. Provides QT_TOOLCHAIN_RELOCATABLE_      │
  │     INSTALL_PREFIX support                  │
  └─────────────────────────────────────────────┘
```

### Configuring Qt for a Device (Generating qt.toolchain.cmake)

When you build Qt from source for a cross-compilation target, the configure step generates `qt.toolchain.cmake`:

```bash
# Step 1: Configure Qt for the ARM target
# Run from a build directory (never in-source)
mkdir qt6-build-aarch64 && cd qt6-build-aarch64

cmake /path/to/qt6-src \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/opt/qt6-aarch64 \
    \
    # ── Cross-compilation toolchain ──────────────────────
    -DCMAKE_TOOLCHAIN_FILE=/path/to/toolchain-aarch64-linux-gnu.cmake \
    \
    # ── Host Qt (contains moc, rcc, uic for the host) ────
    -DQT_HOST_PATH=/opt/qt6-host \
    \
    # ── Target sysroot ───────────────────────────────────
    -DCMAKE_SYSROOT=/opt/sysroots/aarch64-linux-gnu \
    \
    # ── Qt module selection ──────────────────────────────
    -DQT_BUILD_EXAMPLES=OFF \
    -DQT_BUILD_TESTS=OFF \
    -DFEATURE_dbus=OFF \
    -DFEATURE_opengl=ON \

# Step 2: Build Qt
ninja -j$(nproc)

# Step 3: Install Qt to prefix
ninja install

# qt.toolchain.cmake is now at:
# /opt/qt6-aarch64/lib/cmake/Qt6/qt.toolchain.cmake
```

### Anatomy of a Generated qt.toolchain.cmake

```cmake
# Example of what Qt generates — simplified for clarity
# /opt/qt6-aarch64/lib/cmake/Qt6/qt.toolchain.cmake

# Guard against re-inclusion
if(DEFINED QT_TOOLCHAIN_INCLUDED)
    return()
endif()
set(QT_TOOLCHAIN_INCLUDED TRUE)

# ── 1. Include the base toolchain file ────────────────────────────────────────
# This was recorded at Qt configure time
set(QT_CHAINLOAD_TOOLCHAIN_FILE
    "/path/to/toolchain-aarch64-linux-gnu.cmake"
    CACHE STRING "" FORCE)

if(QT_CHAINLOAD_TOOLCHAIN_FILE)
    include("${QT_CHAINLOAD_TOOLCHAIN_FILE}")
endif()

# ── 2. Host tools path ────────────────────────────────────────────────────────
# moc, rcc, uic must run on the BUILD host — not the ARM target
set(QT_HOST_PATH "/opt/qt6-host"
    CACHE PATH "Path to the Qt installation for the host machine")

# ── 3. Tell find_package where ARM Qt lives ──────────────────────────────────
# Applications building with this toolchain will find Qt here automatically
list(PREPEND CMAKE_PREFIX_PATH "/opt/qt6-aarch64")

# ── 4. mkspec for the target ─────────────────────────────────────────────────
set(QT_QMAKE_TARGET_MKSPEC "linux-aarch64-gnu-g++")

# ── 5. Relocatable install prefix support ─────────────────────────────────────
# Allows the Qt install to be moved to a different path on the target
get_filename_component(QT_TOOLCHAIN_RELOCATABLE_INSTALL_PREFIX
    "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
```

### Using qt.toolchain.cmake in Your Application

Once Qt is built and installed for the target, using it in your application's CMakeLists.txt is straightforward:

```bash
# Configure your Qt application for ARM
mkdir build-arm && cd build-arm

cmake /path/to/my-qt-app \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE=/opt/qt6-aarch64/lib/cmake/Qt6/qt.toolchain.cmake

ninja -j$(nproc)
```

---

## Sysroot Configuration

The sysroot is the most critical piece of a cross-compilation setup. Misconfigured sysroots are the most common source of errors.

### Creating a Sysroot from a Debian/Raspbian Target

```bash
#!/bin/bash
# create-sysroot.sh — Build a sysroot by syncing from a live ARM target

TARGET_HOST="192.168.1.100"    # IP of your ARM target
TARGET_USER="root"
SYSROOT_DIR="/opt/sysroots/my-raspi"

mkdir -p "${SYSROOT_DIR}"

# ── Sync essential directories ────────────────────────────────────────────────
rsync -avz --delete \
    "${TARGET_USER}@${TARGET_HOST}:/lib"          "${SYSROOT_DIR}/"
rsync -avz --delete \
    "${TARGET_USER}@${TARGET_HOST}:/usr/lib"      "${SYSROOT_DIR}/usr/"
rsync -avz --delete \
    "${TARGET_USER}@${TARGET_HOST}:/usr/include"  "${SYSROOT_DIR}/usr/"

# ── Fix absolute symlinks ─────────────────────────────────────────────────────
# Many .so symlinks point to absolute paths like /usr/lib/... which
# break on the host. This Python script fixes them to be relative.
python3 << 'EOF'
import os, sys

sysroot = "/opt/sysroots/my-raspi"

for root, dirs, files in os.walk(sysroot):
    for fname in files:
        fpath = os.path.join(root, fname)
        if os.path.islink(fpath):
            target = os.readlink(fpath)
            if target.startswith("/"):
                # Convert absolute link to relative
                new_target = sysroot + target
                if os.path.exists(new_target):
                    rel_target = os.path.relpath(
                        new_target, os.path.dirname(fpath))
                    os.remove(fpath)
                    os.symlink(rel_target, fpath)
                    print(f"Fixed: {fpath} -> {rel_target}")
EOF

echo "Sysroot ready at ${SYSROOT_DIR}"
```

### Verifying the Sysroot

```bash
# Check that key libraries are present and correct architecture
file /opt/sysroots/my-raspi/usr/lib/libQt6Core.so.6
# Should output: ELF 64-bit LSB shared object, ARM aarch64

# Check that headers exist
ls /opt/sysroots/my-raspi/usr/include/qt6/QtCore/

# Verify pkg-config files
PKG_CONFIG_SYSROOT_DIR=/opt/sysroots/my-raspi \
PKG_CONFIG_PATH=/opt/sysroots/my-raspi/usr/lib/aarch64-linux-gnu/pkgconfig \
    pkg-config --modversion Qt6Core
# Expected: 6.x.x
```

---

## Yocto Integration

Yocto is a powerful build system that can generate a full cross-SDK including Qt. The SDK includes a sysroot and an environment setup script.

### Building Qt with Yocto (meta-qt6)

```
  YOCTO LAYER STRUCTURE FOR QT
  ────────────────────────────
  poky/                         (core Yocto distribution)
  ├── meta/                     (OpenEmbedded core)
  ├── meta-poky/
  ├── meta-openembedded/
  │   ├── meta-oe/
  │   └── meta-python/
  └── meta-qt6/                 ← Qt6 layer (add to bblayers.conf)
      ├── conf/
      │   └── layer.conf
      └── recipes-qt/
          └── qt6/
              ├── qtbase_6.x.bb
              ├── qtdeclarative_6.x.bb
              └── ...
```

**conf/bblayers.conf**:

```bitbake
# bblayers.conf — Add meta-qt6 to your Yocto build
BBLAYERS ?= " \
  /path/to/poky/meta \
  /path/to/poky/meta-poky \
  /path/to/meta-openembedded/meta-oe \
  /path/to/meta-openembedded/meta-python \
  /path/to/meta-qt6 \
  /path/to/meta-raspberrypi \
"
```

**conf/local.conf additions**:

```bitbake
# local.conf — Qt6 configuration for Yocto
MACHINE = "raspberrypi4-64"
DISTRO  = "poky"

# Include Qt6 packages in the image
IMAGE_INSTALL:append = " \
    qt6-qtbase \
    qt6-qtdeclarative \
    qt6-qtquick3d \
    qt6-qtbase-plugins \
    qt6-qtvirtualkeyboard \
"

# Build an SDK that includes Qt cross-compilation tools
TOOLCHAIN_HOST_TASK:append = " \
    nativesdk-cmake \
    nativesdk-qt6-qtbase \
"

# Enable eglfs or xcb platform depending on your display subsystem
PACKAGECONFIG:append:pn-qtbase = " eglfs"
# or:
# PACKAGECONFIG:append:pn-qtbase = " xcb"
```

**Building the SDK**:

```bash
# Initialize the Yocto build environment
source poky/oe-init-build-env build-rpi4

# Build the image
bitbake core-image-minimal

# Build the SDK (includes cross-compiler + sysroot + qt.toolchain.cmake)
bitbake core-image-minimal -c populate_sdk

# Install the SDK
./tmp/deploy/sdk/poky-glibc-x86_64-core-image-minimal-cortexa72-raspberrypi4-64-toolchain-3.4.sh
```

### Using the Yocto SDK

```bash
# Source the environment script — this sets CC, CXX, SYSROOT, etc.
source /opt/poky/3.4/environment-setup-cortexa72-poky-linux

# Now build your Qt app using the Yocto-provided qt.toolchain.cmake
mkdir build-yocto && cd build-yocto

cmake /path/to/my-qt-app \
    -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="${OECORE_NATIVE_SYSROOT}/usr/share/cmake/OEToolchainConfig.cmake" \
    -DQT_HOST_PATH=/opt/poky/3.4/sysroots/x86_64-pokysdk-linux/usr \
    -DCMAKE_SYSROOT="${SDKTARGETSYSROOT}"

ninja
```

### Sample Yocto Recipe for a Qt Application

```bitbake
# my-qt-app_1.0.bb — Yocto recipe for your Qt application

SUMMARY = "My Qt6 Application for Embedded Linux"
LICENSE  = "MIT"
LIC_FILES_CHKSUM = "file://LICENSE;md5=..."

SRC_URI = "git://github.com/yourorg/my-qt-app.git;protocol=https;branch=main"
SRCREV  = "${AUTOREV}"

S = "${WORKDIR}/git"

# Inherit cmake and Qt6 classes
inherit cmake qt6-cmake

# Qt module dependencies
DEPENDS += "qtbase qtdeclarative"
RDEPENDS:${PN} += "qtbase qtdeclarative-qmlplugins"

# cmake configure flags
EXTRA_OECMAKE += "-DCMAKE_BUILD_TYPE=Release"
```

---

## Buildroot Integration

Buildroot is a simpler, faster alternative to Yocto. It generates a minimal root filesystem and a cross-toolchain in a single `make` invocation.

### Configuring Qt6 in Buildroot

```bash
# Start with a default configuration for your board
make raspberrypi4_64_defconfig

# Open menuconfig and navigate to Qt6 options
make menuconfig

# Navigate:
# Target packages →
#   Graphic libraries and applications (graphic/text) →
#     Qt6 →
#       [*] qt6base
#           [*] widgets
#           [*] gui
#           [*] network
#       [*] qt6declarative
```

**Relevant .config entries**:

```makefile
# Buildroot .config — Qt6 related settings
BR2_PACKAGE_QT6=y
BR2_PACKAGE_QT6BASE=y
BR2_PACKAGE_QT6BASE_GUI=y
BR2_PACKAGE_QT6BASE_WIDGETS=y
BR2_PACKAGE_QT6BASE_NETWORK=y
BR2_PACKAGE_QT6BASE_CONCURRENT=y
BR2_PACKAGE_QT6DECLARATIVE=y

# Platform plugin: eglfs for bare-metal GL, linuxfb for framebuffer
BR2_PACKAGE_QT6BASE_DEFAULT_QPA=eglfs
# or:
# BR2_PACKAGE_QT6BASE_DEFAULT_QPA=linuxfb
```

### Building with Buildroot

```bash
# Build everything (toolchain + rootfs + Qt)
make -j$(nproc)

# The output staging directory IS your sysroot:
ls output/staging/usr/include/qt6/
ls output/staging/usr/lib/libQt6Core.so

# The cross-compiler is in:
ls output/host/bin/aarch64-linux-gnu-g++
```

### CMake Toolchain File for Buildroot

```cmake
# toolchain-buildroot.cmake
# Auto-generated style toolchain for a Buildroot environment

set(CMAKE_SYSTEM_NAME      Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

# Buildroot puts staging dir here (your sysroot)
set(BUILDROOT_OUTPUT   "/path/to/buildroot/output")
set(CMAKE_SYSROOT      "${BUILDROOT_OUTPUT}/staging")

# Buildroot host tools prefix
set(CROSS_COMPILE "${BUILDROOT_OUTPUT}/host/bin/aarch64-linux-gnu-")
set(CMAKE_C_COMPILER   "${CROSS_COMPILE}gcc")
set(CMAKE_CXX_COMPILER "${CROSS_COMPILE}g++")
set(CMAKE_AR           "${CROSS_COMPILE}ar"     CACHE FILEPATH "")
set(CMAKE_STRIP        "${CROSS_COMPILE}strip"  CACHE FILEPATH "")

set(CMAKE_C_FLAGS_INIT   "--sysroot=${CMAKE_SYSROOT}")
set(CMAKE_CXX_FLAGS_INIT "--sysroot=${CMAKE_SYSROOT}")

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Tell Qt6 CMake modules where to find Qt on the target
set(Qt6_DIR "${CMAKE_SYSROOT}/usr/lib/cmake/Qt6")
set(QT_HOST_PATH "${BUILDROOT_OUTPUT}/host/usr")
```

---

## Building a Qt Application for ARM

### Project Structure

```
  my-qt-app/
  ├── CMakeLists.txt
  ├── main.cpp
  ├── MainWindow.h
  ├── MainWindow.cpp
  ├── MainWindow.ui
  └── resources.qrc
```

### CMakeLists.txt for Cross-Compilation

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyEmbeddedApp VERSION 1.0 LANGUAGES CXX)

# ── C++ standard ───────────────────────────────────────────────────────────────
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Qt automations ────────────────────────────────────────────────────────────
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ── Find Qt6 ─────────────────────────────────────────────────────────────────
# When cross-compiling, Qt6_DIR should point to the target Qt install.
# This is handled by qt.toolchain.cmake — no need to set it manually here.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

# ── Sources ──────────────────────────────────────────────────────────────────
qt_add_executable(MyEmbeddedApp
    main.cpp
    MainWindow.cpp
    MainWindow.h
    MainWindow.ui
    resources.qrc
)

# ── Link Qt libraries ────────────────────────────────────────────────────────
target_link_libraries(MyEmbeddedApp
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network
)

# ── Install rules ─────────────────────────────────────────────────────────────
install(TARGETS MyEmbeddedApp
    RUNTIME DESTINATION bin
)
```

### main.cpp — Embedded-Friendly Qt Application

```cpp
// main.cpp
// Entry point for an embedded Qt application
// Handles eglfs / linuxfb / xcb platform selection at runtime

#include <QApplication>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include "MainWindow.h"

int main(int argc, char *argv[])
{
    // ── Optional: force a QPA platform plugin for headless testing ────────────
    // In production on embedded, QT_QPA_PLATFORM is usually set in the
    // init script or systemd service, not in code.
    // qputenv("QT_QPA_PLATFORM", "eglfs");          // OpenGL ES framebuffer
    // qputenv("QT_QPA_PLATFORM", "linuxfb");        // Bare Linux framebuffer
    // qputenv("QT_QPA_PLATFORM", "offscreen");      // For headless unit tests

    QApplication app(argc, argv);
    app.setApplicationName("MyEmbeddedApp");
    app.setApplicationVersion("1.0");
    app.setOrganizationName("MyOrg");

    // ── Command-line parsing ──────────────────────────────────────────────────
    QCommandLineParser parser;
    parser.setApplicationDescription("Qt Embedded Demo Application");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({{"f", "fullscreen"}, "Start in fullscreen mode"});
    parser.process(app);

    // ── Create main window ────────────────────────────────────────────────────
    MainWindow window;
    if (parser.isSet("fullscreen"))
        window.showFullScreen();
    else
        window.show();

    qDebug() << "Running on platform:" << QGuiApplication::platformName();
    qDebug() << "Screen size:" << QGuiApplication::primaryScreen()->size();

    return app.exec();
}
```

### MainWindow.h and MainWindow.cpp

```cpp
// MainWindow.h
#pragma once
#include <QMainWindow>
#include <QTimer>
#include <QLabel>
#include <QPushButton>

namespace Ui { class MainWindow; }

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onUpdateTimer();
    void onButtonClicked();

private:
    Ui::MainWindow *ui;
    QTimer   *m_updateTimer;
    QLabel   *m_statusLabel;
    QPushButton *m_actionButton;
    int       m_tickCount = 0;
};
```

```cpp
// MainWindow.cpp
#include "MainWindow.h"
#include "ui_MainWindow.h"
#include <QVBoxLayout>
#include <QDateTime>
#include <QSysInfo>
#include <QDebug>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    setWindowTitle("Qt Embedded Demo");
    resize(800, 480);  // Common embedded display resolution

    // ── Status label ─────────────────────────────────────────────────────────
    m_statusLabel = new QLabel("Initialising...", this);
    m_statusLabel->setAlignment(Qt::AlignCenter);

    // ── Action button ─────────────────────────────────────────────────────────
    m_actionButton = new QPushButton("Press Me", this);
    connect(m_actionButton, &QPushButton::clicked,
            this, &MainWindow::onButtonClicked);

    // ── Layout ────────────────────────────────────────────────────────────────
    auto *centralWidget = new QWidget(this);
    auto *layout = new QVBoxLayout(centralWidget);
    layout->addWidget(m_statusLabel);
    layout->addWidget(m_actionButton);
    setCentralWidget(centralWidget);

    // ── Update timer ──────────────────────────────────────────────────────────
    m_updateTimer = new QTimer(this);
    connect(m_updateTimer, &QTimer::timeout,
            this, &MainWindow::onUpdateTimer);
    m_updateTimer->start(1000);  // 1 second interval

    qDebug() << "Running on:" << QSysInfo::prettyProductName();
    qDebug() << "CPU arch:"   << QSysInfo::currentCpuArchitecture();
}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::onUpdateTimer()
{
    ++m_tickCount;
    QString timestamp = QDateTime::currentDateTime()
                            .toString("yyyy-MM-dd HH:mm:ss");
    m_statusLabel->setText(
        QString("Time: %1 | Ticks: %2").arg(timestamp).arg(m_tickCount));
}

void MainWindow::onButtonClicked()
{
    qDebug() << "Button clicked at tick" << m_tickCount;
    m_statusLabel->setText(
        QString("Button clicked! Count: %1").arg(m_tickCount));
}
```

### Building the Application

```bash
# ── Using Yocto SDK ───────────────────────────────────────────────────────────
source /opt/poky/3.4/environment-setup-cortexa72-poky-linux
mkdir build-yocto && cd build-yocto
cmake .. -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=/opt/qt6-aarch64/lib/cmake/Qt6/qt.toolchain.cmake \
    -DCMAKE_BUILD_TYPE=Release
ninja

# ── Using Buildroot ───────────────────────────────────────────────────────────
mkdir build-buildroot && cd build-buildroot
cmake .. -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE=../toolchain-buildroot.cmake \
    -DCMAKE_BUILD_TYPE=Release
ninja

# ── Verify the binary is for ARM ─────────────────────────────────────────────
file MyEmbeddedApp
# MyEmbeddedApp: ELF 64-bit LSB executable, ARM aarch64, version 1 (SYSV),
#                dynamically linked, interpreter /lib/ld-linux-aarch64.so.1

# ── Check linked libraries ────────────────────────────────────────────────────
aarch64-linux-gnu-readelf -d MyEmbeddedApp | grep NEEDED
# 0x0000000000000001 (NEEDED) Shared library: [libQt6Widgets.so.6]
# 0x0000000000000001 (NEEDED) Shared library: [libQt6Gui.so.6]
# 0x0000000000000001 (NEEDED) Shared library: [libQt6Core.so.6]
# 0x0000000000000001 (NEEDED) Shared library: [libc.so.6]
```

---

## Deploying to Embedded Linux Targets

### Deployment Script

```bash
#!/bin/bash
# deploy.sh — Copy the application and Qt runtime to the target device

TARGET_HOST="192.168.1.100"
TARGET_USER="root"
TARGET_APP_DIR="/opt/my-qt-app"
APP_BINARY="./build-buildroot/MyEmbeddedApp"
SYSROOT="/opt/sysroots/my-raspi"
QT_LIBS_DIR="${SYSROOT}/usr/lib"
QT_PLUGINS_DIR="${SYSROOT}/usr/lib/qt6/plugins"

echo "─── Deploying to ${TARGET_HOST} ───────────────────────────────"

# ── Create target directory ───────────────────────────────────────────────────
ssh "${TARGET_USER}@${TARGET_HOST}" "mkdir -p ${TARGET_APP_DIR}/{bin,lib,plugins}"

# ── Copy application binary ───────────────────────────────────────────────────
scp "${APP_BINARY}" "${TARGET_USER}@${TARGET_HOST}:${TARGET_APP_DIR}/bin/"

# ── Copy Qt runtime libraries (if not already in rootfs) ─────────────────────
for lib in libQt6Core libQt6Gui libQt6Widgets libQt6Network; do
    scp "${QT_LIBS_DIR}/${lib}.so.6" \
        "${TARGET_USER}@${TARGET_HOST}:${TARGET_APP_DIR}/lib/"
done

# ── Copy Qt platform plugins ──────────────────────────────────────────────────
scp -r "${QT_PLUGINS_DIR}/platforms" \
    "${TARGET_USER}@${TARGET_HOST}:${TARGET_APP_DIR}/plugins/"
scp -r "${QT_PLUGINS_DIR}/imageformats" \
    "${TARGET_USER}@${TARGET_HOST}:${TARGET_APP_DIR}/plugins/"

# ── Create launch script on target ────────────────────────────────────────────
ssh "${TARGET_USER}@${TARGET_HOST}" cat > "${TARGET_APP_DIR}/run.sh" << 'EOF'
#!/bin/sh
export QT_QPA_PLATFORM=eglfs
export QT_QPA_EGLFS_INTEGRATION=eglfs_kms
export LD_LIBRARY_PATH=/opt/my-qt-app/lib:$LD_LIBRARY_PATH
export QT_PLUGIN_PATH=/opt/my-qt-app/plugins
exec /opt/my-qt-app/bin/MyEmbeddedApp "$@"
EOF
ssh "${TARGET_USER}@${TARGET_HOST}" chmod +x "${TARGET_APP_DIR}/run.sh"

echo "─── Deployment complete ────────────────────────────────────────"
echo "Run on target: ${TARGET_APP_DIR}/run.sh"
```

### systemd Service for Auto-Start

```ini
# /etc/systemd/system/my-qt-app.service
# Deploy this file to the target for automatic startup

[Unit]
Description=My Qt Embedded Application
After=network.target graphical.target
Wants=graphical.target

[Service]
Type=simple
User=root
WorkingDirectory=/opt/my-qt-app

# ── Environment ───────────────────────────────────────────────────────────────
Environment="QT_QPA_PLATFORM=eglfs"
Environment="QT_QPA_EGLFS_INTEGRATION=eglfs_kms"
Environment="LD_LIBRARY_PATH=/opt/my-qt-app/lib"
Environment="QT_PLUGIN_PATH=/opt/my-qt-app/plugins"
Environment="QT_LOGGING_RULES=*.debug=false"

# ── Execution ─────────────────────────────────────────────────────────────────
ExecStart=/opt/my-qt-app/bin/MyEmbeddedApp --fullscreen
Restart=on-failure
RestartSec=5

# ── Logging ───────────────────────────────────────────────────────────────────
StandardOutput=journal
StandardError=journal

[Install]
WantedBy=multi-user.target
```

```bash
# Deploy and enable the service
scp my-qt-app.service root@192.168.1.100:/etc/systemd/system/
ssh root@192.168.1.100 systemctl daemon-reload
ssh root@192.168.1.100 systemctl enable my-qt-app.service
ssh root@192.168.1.100 systemctl start  my-qt-app.service
```

### QPA Platform Plugins for Embedded

```
  QT PLATFORM PLUGIN SELECTION FLOW
  ──────────────────────────────────

  QT_QPA_PLATFORM env var
           │
     ┌─────▼─────────────────────────────┐
     │  eglfs  ──► OpenGL ES + KMS/DRM   │  (Modern, GPU-accelerated)
     │                                   │
     │  linuxfb ──► Linux framebuffer    │  (Simple, no GPU needed)
     │                                   │
     │  xcb     ──► X11 / Wayland        │  (Desktop-style, needs Xorg)
     │                                   │
     │  wayland ──► Native Wayland       │  (Modern compositor)
     │                                   │
     │  offscreen ──► No display          │  (Headless / testing)
     └───────────────────────────────────┘
```

---

## Debugging Cross-Compiled Applications

### Remote Debugging with GDB

```bash
# ── On target: start gdbserver ────────────────────────────────────────────────
# Install gdbserver on target (from rootfs package or Yocto/Buildroot)
gdbserver :1234 /opt/my-qt-app/bin/MyEmbeddedApp

# ── On host: connect with cross-GDB ───────────────────────────────────────────
aarch64-linux-gnu-gdb \
    --se=./build-buildroot/MyEmbeddedApp \
    --symbols=./build-buildroot/MyEmbeddedApp

# Inside GDB:
(gdb) set sysroot /opt/sysroots/my-raspi
(gdb) set solib-search-path /opt/sysroots/my-raspi/usr/lib
(gdb) target remote 192.168.1.100:1234
(gdb) break main
(gdb) continue
```

### Qt Debug Output on Target

```cpp
// Redirect Qt debug output to a file on resource-constrained devices
// Add to main() before QApplication:

#include <QFile>
#include <QTextStream>

void qtMessageHandler(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    static QFile logFile("/var/log/my-qt-app.log");
    static bool opened = logFile.open(QIODevice::Append | QIODevice::Text);

    if (!opened) return;

    QTextStream out(&logFile);
    switch (type) {
    case QtDebugMsg:    out << "[D] "; break;
    case QtInfoMsg:     out << "[I] "; break;
    case QtWarningMsg:  out << "[W] "; break;
    case QtCriticalMsg: out << "[C] "; break;
    case QtFatalMsg:    out << "[F] "; break;
    }
    out << QDateTime::currentDateTime().toString("hh:mm:ss.zzz")
        << " " << msg << "\n";
    out.flush();
}

// In main():
// qInstallMessageHandler(qtMessageHandler);
```

---

## Common Pitfalls and Solutions

### Pitfall Reference

```
  COMMON CROSS-COMPILATION PROBLEMS
  ───────────────────────────────────────────────────────────────────────

  PROBLEM                        CAUSE                    SOLUTION
  ─────────────────────────────  ───────────────────────  ──────────────────────────────────────
  "moc not found"                CMAKE_FIND_ROOT_PATH_    Set PROGRAM mode to NEVER so host
                                 MODE_PROGRAM set to       moc/rcc/uic are found
                                 ONLY

  "cannot find -lQt6Core"        Sysroot symlinks are      Run fix-symlinks script; use
                                 absolute, not relative    rsync with --copy-links flag

  Binary runs on host, not       Host Qt found instead     Verify Qt6_DIR points to target Qt;
  on target                      of target Qt              check qt.toolchain.cmake content

  "GLIBC_2.34 not found"        Target has older glibc    Match compiler version to target
                                 than what host GCC uses   rootfs; use Yocto SDK that matches

  Segfault on startup            QPA plugin not found      Set QT_PLUGIN_PATH; ensure
                                                           platform plugin is deployed

  Black screen (eglfs)           No GPU / KMS support      Try linuxfb platform; check DRM
                                                           device permissions

  EGL initialization fails       Wrong EGL implementation  Set QT_QPA_EGLFS_INTEGRATION or
                                                           use correct platform plugin variant
  ─────────────────────────────  ───────────────────────  ──────────────────────────────────────
```

### Diagnosing Missing Libraries

```bash
# ── Check what libraries the binary needs vs what's on the target ─────────────

# On HOST — list needed shared libraries
aarch64-linux-gnu-readelf -d MyEmbeddedApp | grep NEEDED

# On TARGET — check what's installed
ldconfig -p | grep Qt6

# If libraries are missing on target, you can check what provides them:
# (on a Yocto target)
opkg search libQt6Core.so.6
# qt6base - 6.x.x

# Deploy missing library manually:
scp /opt/sysroots/my-raspi/usr/lib/libQt6Core.so.6 \
    root@192.168.1.100:/usr/lib/
```

### CMake Find Debugging

```cmake
# Add to CMakeLists.txt temporarily to debug find_package issues

# Print all CMAKE variables related to Qt
get_cmake_property(_vars VARIABLES)
foreach(_var ${_vars})
    if(_var MATCHES "^Qt|^CMAKE_PREFIX|^CMAKE_SYSROOT|^CMAKE_TOOLCHAIN")
        message(STATUS "${_var} = ${${_var}}")
    endif()
endforeach()

# Or run CMake with verbose output:
# cmake --debug-find -DCMAKE_VERBOSE_MAKEFILE=ON ...
```

---

## Summary

Cross-compilation for embedded Linux with Qt involves a carefully orchestrated set of tools and configuration files:

**The host machine** runs the cross-compiler (e.g., `aarch64-linux-gnu-g++`) against a **sysroot** — a directory mirroring the target's root filesystem, containing ARM-architecture libraries and headers.

**CMake toolchain files** tell CMake the system name, processor, cross-compiler binaries, sysroot path, and how to restrict library and header searches to the sysroot. The critical `CMAKE_FIND_ROOT_PATH_MODE_*` settings prevent host libraries from leaking into the target build.

**Qt's `qt.toolchain.cmake`** wraps the base toolchain file and additionally sets `QT_HOST_PATH` (pointing to host-side `moc`, `rcc`, and `uic` tools), the target Qt6 CMake module path, and the target mkspec. It is generated when you configure and install Qt for the target architecture.

**Yocto** provides a mature, production-grade solution via `meta-qt6`, generating complete SDKs with matching sysroots, compilers, and `qt.toolchain.cmake`. The SDK environment script (`environment-setup-*`) sets up all required variables automatically.

**Buildroot** offers a simpler, faster approach: its `output/staging` directory serves directly as a sysroot, and its `output/host/bin` holds the cross-compiler. A handwritten CMake toolchain file wires the two together.

**Deployment** requires copying the application binary and, if not present in the target rootfs, the Qt shared libraries and platform plugins. Setting `QT_QPA_PLATFORM` correctly for the target's display subsystem (`eglfs` for GPU, `linuxfb` for bare framebuffer) is essential for the application to start. A `systemd` service enables auto-start on boot.

The most common pitfalls — broken sysroot symlinks, glibc version mismatches, wrong platform plugins, and host Qt being found instead of target Qt — are all avoidable with careful toolchain configuration and systematic verification of binaries with `file` and `readelf`.

```
  COMPLETE WORKFLOW OVERVIEW
  ──────────────────────────

  [1] Obtain sysroot         [2] Write toolchain file      [3] Build Qt for target
      (Yocto SDK /               (toolchain-aarch64.cmake)     (generates
       Buildroot staging /        sets compiler, sysroot,       qt.toolchain.cmake)
       rsync from device)         find path modes

          │                            │                              │
          └──────────────┬─────────────┘                              │
                         │                                            │
                         ▼                                            ▼
              [4] Build your app                           [5] Deploy to device
                  cmake -DCMAKE_TOOLCHAIN_FILE=                scp binary + libs
                    qt.toolchain.cmake                          set QT_QPA_PLATFORM
                  ninja                                         systemd service
                                                                run on ARM target
```

---

*Document covers Qt 6.x cross-compilation workflow. Tested configurations: Ubuntu 22.04 host, AArch64 and ARMv7-A targets, Qt 6.5/6.6, Yocto Kirkstone, Buildroot 2023.x.*