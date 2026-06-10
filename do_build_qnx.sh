#!/bin/bash
# Build chrony for QNX Neutrino aarch64 inside 8155build_server Docker container
# Called by build_qnx.bat
#
# Usage: do_build_qnx.sh [clean|build|rebuild]
#
# Requires:
#   - QNX SDP 7.0/7.1 environment (qnxsdp-env.sh or setenv_64.sh)
#   - ntoaarch64-gcc cross-compiler in PATH

set -e

CHRONY_ROOT_DIR="$(cd "$(dirname "$0")" && pwd)"
BUILD_DIR="$CHRONY_ROOT_DIR/build-qnx"
TOOLCHAIN_FILE="$CHRONY_ROOT_DIR/cmake/toolchain_qnx_aarch64.cmake"

MODE="${1:-build}"

# ============================================================================
# Step 1: Find and source QNX environment
# ============================================================================
echo "=== Step 1: Find QNX environment ==="
SETENV=""

# Check explicit env var first
if [ -n "$QNX_BUILD_PATH" ] && [ -f "$QNX_BUILD_PATH/qnxsdp-env.sh" ]; then
    SETENV="$QNX_BUILD_PATH/qnxsdp-env.sh"
elif [ -n "$QNX_BUILD_PATH" ] && [ -f "$QNX_BUILD_PATH/qnx700/qnxsdp-env.sh" ]; then
    SETENV="$QNX_BUILD_PATH/qnx700/qnxsdp-env.sh"
fi

# Search common locations
for candidate in \
    "/home/walker/shared/sa8155p-hqx-1-1-1_hlos_dev_qnx-r00002.1-ed80ba8138a2590f529a8653dcccd9840ea09de2/apps/qnx_ap/setenv_64.sh" \
    "/home/walker/ros2_galactic/yf_libs/qnx_ap/setenv_64.sh" \
    "/home/walker/qnx700/qnxsdp-env.sh" \
    "/home/walker/qnx710/qnxsdp-env.sh" \
    "/opt/qnx700/qnxsdp-env.sh" \
    "/opt/qnx710/qnxsdp-env.sh" \
    "/root/qnx700/qnxsdp-env.sh" \
    "/root/qnx710/qnxsdp-env.sh"; do
    if [ -z "$SETENV" ] && [ -f "$candidate" ]; then
        SETENV="$candidate"
        echo "Found: $SETENV"
        break
    fi
done

# Fallback: search dynamically
if [ -z "$SETENV" ]; then
    SETENV=$(find /home/walker /opt /root -maxdepth 4 -name "setenv_64.sh" 2>/dev/null | head -1)
    if [ -z "$SETENV" ]; then
        SETENV=$(find /home/walker /opt /root -maxdepth 4 -name "qnxsdp-env.sh" 2>/dev/null | head -1)
    fi
fi

if [ -z "$SETENV" ]; then
    echo "ERROR: QNX environment script not found"
    echo "Searched for qnxsdp-env.sh / setenv_64.sh"
    exit 1
fi

echo "Sourcing: $SETENV"
source "$SETENV"

# Determine QNX_BUILD_PATH from setenv location
if [ -z "$QNX_BUILD_PATH" ]; then
    QNX_BUILD_PATH="$(cd "$(dirname "$SETENV")" && pwd)"
    if [ "$(basename "$SETENV")" = "setenv_64.sh" ]; then
        QNX_BUILD_PATH="$(cd "$(dirname "$SETENV")/.." && pwd)"
    fi
    export QNX_BUILD_PATH
fi

echo "QNX_BUILD_PATH: $QNX_BUILD_PATH"

# ============================================================================
# Step 2: Ensure compiler is available
# ============================================================================
echo "=== Step 2: Check compiler ==="

# Some qnxsdp-env.sh scripts change working directory
cd "$CHRONY_ROOT_DIR"

if ! command -v ntoaarch64-gcc >/dev/null 2>&1; then
    GCC=$(find /opt /root /home -name "ntoaarch64-gcc" 2>/dev/null | head -1)
    if [ -n "$GCC" ]; then
        export PATH="$(dirname "$GCC"):$PATH"
        echo "Added to PATH: $(dirname "$GCC")"
    else
        echo "ERROR: ntoaarch64-gcc not found"
        exit 1
    fi
fi

echo "Compiler: $(which ntoaarch64-gcc)"
ntoaarch64-gcc --version 2>&1 | head -1 || true

# ============================================================================
# Step 3: Clean (if requested)
# ============================================================================
if [ "$MODE" = "clean" ] || [ "$MODE" = "rebuild" ]; then
    echo ""
    echo "=== Cleaning build directory ==="
    rm -rf "$BUILD_DIR"
    echo "Cleaned: $BUILD_DIR"
fi

if [ "$MODE" = "clean" ]; then
    echo "Clean complete."
    exit 0
fi

# ============================================================================
# Step 4: Configure
# ============================================================================
echo ""
echo "=== Step 3: CMake Configure ==="
mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

cmake "$CHRONY_ROOT_DIR" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN_FILE" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SKIP_RPATH=TRUE \
    2>&1

echo ""
echo "=== Step 4: Build ==="
cmake --build . --parallel $(nproc 2>/dev/null || echo 4) 2>&1

# ============================================================================
# Step 5: Strip and verify
# ============================================================================
echo ""
echo "=== Step 5: Verify build ==="

if [ -f "$BUILD_DIR/chronyd" ]; then
    echo "SUCCESS: chronyd built"
    ntoaarch64-strip -o "$CHRONY_ROOT_DIR/chronyd" "$BUILD_DIR/chronyd"
    echo "Stripped binary: $CHRONY_ROOT_DIR/chronyd"
    ls -la "$CHRONY_ROOT_DIR/chronyd"
else
    echo "ERROR: chronyd binary not found"
    exit 1
fi

if [ -f "$BUILD_DIR/chronyc" ]; then
    echo "SUCCESS: chronyc built"
    ntoaarch64-strip -o "$CHRONY_ROOT_DIR/chronyc" "$BUILD_DIR/chronyc"
    echo "Stripped binary: $CHRONY_ROOT_DIR/chronyc"
    ls -la "$CHRONY_ROOT_DIR/chronyc"
else
    echo "WARNING: chronyc binary not found"
fi

if [ -f "$BUILD_DIR/sys2phc" ]; then
    echo "SUCCESS: sys2phc built"
    ntoaarch64-strip -o "$CHRONY_ROOT_DIR/sys2phc" "$BUILD_DIR/sys2phc"
    echo "Stripped binary: $CHRONY_ROOT_DIR/sys2phc"
    ls -la "$CHRONY_ROOT_DIR/sys2phc"
else
    echo "WARNING: sys2phc binary not found"
fi

if [ -f "$BUILD_DIR/chronyw" ]; then
    echo "SUCCESS: chronyw built"
    ntoaarch64-strip -o "$CHRONY_ROOT_DIR/chronyw" "$BUILD_DIR/chronyw"
    echo "Stripped binary: $CHRONY_ROOT_DIR/chronyw"
    ls -la "$CHRONY_ROOT_DIR/chronyw"
else
    echo "WARNING: chronyw binary not found"
fi

echo ""
echo "=== Build Complete ==="
