cmake_minimum_required(VERSION 3.15)
project(wqxsim LANGUAGES C CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

set(CMAKE_CXX_FLAGS "-O3 -g3 -pthread -DHANDYPSP -Wno-deprecated-declarations")
set(CMAKE_C_FLAGS ${CMAKE_CXX_FLAGS})

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

set(WQXSIM_SOURCES
    main.cpp
    nc2000.cpp
    misc/disassembler.cpp
    cpu_loop.cpp
    comm.cpp
    mem.cpp
    rom.cpp
    nor.cpp
    nand.cpp
    ram.cpp
    dsp_new/dsp_core.cpp
    dsp_new/dsp_cmd.cpp
    spce061a/spce061a_core.c
    spce061a/spce061a.cpp
    sound.cpp
    cmd.cpp
    misc/udp_server.cpp
    ansi/w65c02cpu.cpp
    ansi/w65c02op.cpp
    NekoDriverIO.cpp
    key_new.cpp
    compare/c6502.cpp
    cpu_loop_new.cpp
    settings.cpp
    display.cpp
    io_new.cpp
    lcdstripe/json.cpp
    lcdstripe/lcdpainter.cpp
    cpu.cpp
    console.cpp
    misc/disassembler_new.cpp
    iv_uart.cpp
    misc/convert.cpp
    misc/experiment.cpp
    rtc.cpp
    timer_ab.cpp
    tc800/tc800_cpu.cpp
    tc800/tc800_hw.cpp
    tc800/tc800_machine.cpp
    tc800/tc800_bridge.cpp
)

if(EMSCRIPTEN)
    message(STATUS "Building for WebAssembly via Emscripten")
    string(REPLACE "-pthread" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    set(CMAKE_C_FLAGS "${CMAKE_CXX_FLAGS}")

    add_executable(wqxsim ${WQXSIM_SOURCES})
    set_target_properties(wqxsim PROPERTIES SUFFIX ".js")
    target_compile_options(wqxsim PRIVATE -sUSE_SDL=2)
    target_link_options(wqxsim PRIVATE
        -sUSE_SDL=2
        -sMODULARIZE=1
        -sEXPORT_ES6=1
        -sEXPORT_NAME=WqxsimModule
        "-sEXPORTED_RUNTIME_METHODS=['FS','cwrap','ccall','callMain']"
        -sNO_EXIT_RUNTIME=1
        -sINVOKE_RUN=0
        -sUSE_WEBGL2=1
        -sFULL_ES3=1
        -sINITIAL_MEMORY=128MB
        -sALLOW_MEMORY_GROWTH=1
        -sASYNCIFY
        -sENVIRONMENT=web
        -sWASM=1
        --bind
    )
else()
    find_package(SDL2 REQUIRED)
    message(STATUS "sdl includes: ${SDL2_INCLUDE_DIRS}")
    message(STATUS "sdl libs:   ${SDL2_LIBRARIES}")
    include_directories(${SDL2_INCLUDE_DIRS})

    if(ENABLE_SERIAL_PORT)
        message(STATUS "serial port support enabled!")
        add_definitions(-DENABLE_SERIAL_PORT)
        find_package(PkgConfig REQUIRED)
        pkg_check_modules(LIBSERIALPORT REQUIRED libserialport)
        include_directories(${LIBSERIALPORT_INCLUDE_DIRS})
        link_directories(${LIBSERIALPORT_LIBDIR})
    endif()

    if(ENABLE_UDP_SERVER)
        message(STATUS "udp server support enabled!")
        add_definitions(-DENABLE_UDP_SERVER)
    endif()

    add_executable(a.out ${WQXSIM_SOURCES})
    target_link_libraries(a.out ${SDL2_LIBRARIES})

    if(ENABLE_UDP_SERVER AND WIN32)
        target_link_libraries(a.out wsock32 ws2_32)
    endif()

    if(ENABLE_SERIAL_PORT)
        target_compile_options(a.out PRIVATE ${LIBSERIALPORT_CFLAGS})
        target_link_libraries(a.out ${LIBSERIALPORT_LIBRARIES})
    endif()
endif()
