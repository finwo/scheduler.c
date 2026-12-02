#!/bin/sh
# Build the rp2040 example. Produces build/main.uf2.
#
# Pulls its own pico-sdk into ./pico-sdk on first run. Set PICO_SDK_PATH to
# use an existing checkout instead.
#
# Prerequisites: git, cmake (>= 3.13), arm-none-eabi toolchain.

set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$SCRIPT_DIR/build"
SDK_DIR="${PICO_SDK_PATH:-$SCRIPT_DIR/pico-sdk}"

TOOLCHAIN_SEARCH="
  /Applications/ArmGNUToolchain/*/arm-none-eabi/bin/arm-none-eabi-gcc
  /usr/local/bin/arm-none-eabi-gcc
  /opt/homebrew/bin/arm-none-eabi-gcc
  /usr/bin/arm-none-eabi-gcc
"

TOOLCHAIN_PATH=""
for candidate in $TOOLCHAIN_SEARCH; do
  for match in $candidate; do
    if [ -x "$match" ]; then
      TOOLCHAIN_PATH="$(dirname "$match")"
      break 2
    fi
  done
done

if [ -z "$TOOLCHAIN_PATH" ]; then
  echo "ERROR: arm-none-eabi-gcc not found." >&2
  exit 1
fi
export PATH="$TOOLCHAIN_PATH:$PATH"

if ! command -v cmake >/dev/null 2>&1; then
  echo "ERROR: cmake not found." >&2
  exit 1
fi

if [ ! -f "$SDK_DIR/pico_sdk_init.cmake" ]; then
  if [ -n "$PICO_SDK_PATH" ]; then
    echo "ERROR: no pico-sdk at PICO_SDK_PATH=$PICO_SDK_PATH" >&2
    exit 1
  fi
  echo "==> Cloning pico-sdk into $SDK_DIR"
  git clone --depth 1 --recurse-submodules \
      https://github.com/raspberrypi/pico-sdk.git "$SDK_DIR"
fi

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"
cmake "$SCRIPT_DIR" -DPICO_SDK_PATH="$SDK_DIR"
make -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo ""
echo "UF2: $BUILD_DIR/main.uf2"
