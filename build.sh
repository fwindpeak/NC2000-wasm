#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

OUT_DIR="${OUT_DIR:-web/src/generated}"
mkdir -p "$OUT_DIR"

echo "Building SPCE061A C11 core object ..."
emcc -std=c11 -O3 -I. -Wno-deprecated-declarations -c spce061a/spce061a_core.c -o "${OUT_DIR}/spce061a_core.o"

echo "Building WASM module with ES6 export -> ${OUT_DIR}/wqxsim.js ..."
em++ \
    main.cpp \
    nc2000.cpp \
    misc/disassembler.cpp \
    cpu_loop.cpp \
    comm.cpp \
    mem.cpp \
    rom.cpp \
    nor.cpp \
    nand.cpp \
    ram.cpp \
    dsp_new/dsp_core.cpp \
    dsp_new/dsp_cmd.cpp \
    spce061a/spce061a.cpp \
    "${OUT_DIR}/spce061a_core.o" \
    sound.cpp \
    cmd.cpp \
    misc/udp_server.cpp \
    ansi/w65c02cpu.cpp \
    ansi/w65c02op.cpp \
    NekoDriverIO.cpp \
    key_new.cpp \
    compare/c6502.cpp \
    cpu_loop_new.cpp \
    settings.cpp \
    display.cpp \
    io_new.cpp \
    lcdstripe/json.cpp \
    lcdstripe/lcdpainter.cpp \
    cpu.cpp \
    console.cpp \
    misc/disassembler_new.cpp \
    iv_uart.cpp \
    misc/convert.cpp \
    misc/experiment.cpp \
    rtc.cpp \
    timer_ab.cpp \
    tc800/tc800_cpu.cpp \
    tc800/tc800_hw.cpp \
    tc800/tc800_machine.cpp \
    tc800/tc800_bridge.cpp \
    -std=c++17 \
    -I. \
    -O3 \
    -DHANDYPSP \
    -Wno-deprecated-declarations \
    -s USE_SDL=2 \
    -s MODULARIZE=1 \
    -s EXPORT_ES6=1 \
    -s EXPORT_NAME="WqxsimModule" \
    -s EXPORTED_RUNTIME_METHODS="['FS','cwrap','ccall','callMain']" \
    -s NO_EXIT_RUNTIME=1 \
    -s INVOKE_RUN=0 \
    -s USE_WEBGL2=1 \
    -s FULL_ES3=1 \
    -s INITIAL_MEMORY=128MB \
    -s ALLOW_MEMORY_GROWTH=1 \
    -s ASYNCIFY \
    -s ENVIRONMENT=web \
    -s WASM=1 \
    --bind \
    -o "${OUT_DIR}/wqxsim.js"

echo "Build complete: ${OUT_DIR}/wqxsim.js and ${OUT_DIR}/wqxsim.wasm"
