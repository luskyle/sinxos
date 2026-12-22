cmake_minimum_required(VERSION 3.22.1)


# fixed the problem 'the target platform does not support dynamic linking'
# https://stackoverflow.com/questions/12264299/cmake-on-linux-target-platform-does-not-support-dynamic-linking
set(SINXOS_NAME sinxos)


if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.13.0")
    cmake_policy(SET CMP0076 NEW)
endif()

if(POLICY CMP0115)
    # do not auto-guess extension in target_sources()
    cmake_policy(SET CMP0115 NEW)
endif()

if(POLICY CMP0169)
    # allow to call FetchContent_Populate directly
    cmake_policy(SET CMP0169 OLD)
endif()


# 将 FETCHCONTENT_QUIET 设置为 OFF 可以使 FetchContent 输出更多详细信息，便于调试和跟踪。
set(FETCHCONTENT_QUIET OFF)
include(FetchContent)

option(SINXOS_DEBUG_LIBS "Enable debug compile flags (-O0 -g3) for sinxos targets" ON)
option(SINXOS_DEBUG_KERNEL "Keep kernel symbols and enter via main for gdb kernel stepping" ON)
option(SINXOS_TRUE_KERNEL_DEBUG "Use real kernel entry (__pmode_entry) with strict symbol resolution" OFF)
option(SINXOS_LINK_EVIDENCE "Generate a linker map for migration analysis" OFF)
set(SINXOS_PERIODIC_TICKS "batched" CACHE STRING "Periodic tick path: batched or legacy")
set_property(CACHE SINXOS_PERIODIC_TICKS PROPERTY STRINGS batched legacy)
if(NOT SINXOS_PERIODIC_TICKS STREQUAL "batched" AND
   NOT SINXOS_PERIODIC_TICKS STREQUAL "legacy")
    message(FATAL_ERROR "SINXOS_PERIODIC_TICKS must be batched or legacy")
endif()
set(SINXOS_IRQ_STATE "legacy" CACHE STRING "ARM64 local IRQ state path: legacy or sinxos")
set_property(CACHE SINXOS_IRQ_STATE PROPERTY STRINGS legacy sinxos)
if(NOT SINXOS_IRQ_STATE STREQUAL "legacy" AND
   NOT SINXOS_IRQ_STATE STREQUAL "sinxos")
    message(FATAL_ERROR "SINXOS_IRQ_STATE must be legacy or sinxos")
endif()
set(SINXOS_IRQ_DISPATCH "legacy" CACHE STRING "IRQ dispatch path: legacy or sinxos")
set_property(CACHE SINXOS_IRQ_DISPATCH PROPERTY STRINGS legacy sinxos)
if(NOT SINXOS_IRQ_DISPATCH STREQUAL "legacy" AND
   NOT SINXOS_IRQ_DISPATCH STREQUAL "sinxos")
    message(FATAL_ERROR "SINXOS_IRQ_DISPATCH must be legacy or sinxos")
endif()

add_compile_options(-fno-builtin)
add_compile_options(-Wno-unused-variable)
add_compile_options(-Wno-unused-label)


# set(CMAKE_C_COMPILER "/usr/bin/gcc")
# message(${YELLOW} CMAKE_C_COMPILER=${CMAKE_C_COMPILER} ${RESET})

include(${CMAKE_SOURCE_DIR}/cmake-env/sinxos_set_console_color.cmake)

# 先 read config
set(SINXOS_CONFIG_FILE "${CMAKE_SOURCE_DIR}/.config" CACHE FILEPATH
    "SinxOS configuration file")
include(${CMAKE_SOURCE_DIR}/cmake-env/sinxos_read_config.cmake)
sinxos_read_config()

if(SINXOS_IRQ_STATE STREQUAL "sinxos")
    if(NOT CONFIG_ARCH_BOARD_QEMU_RASPI4B OR CONFIG_SMP)
        message(FATAL_ERROR "SinxOS local IRQ state requires single-core Raspberry Pi 4B")
    endif()
    add_compile_definitions(SINXOS_ARM64_LOCAL_IRQ=1)
endif()

if(SINXOS_IRQ_DISPATCH STREQUAL "sinxos")
    if(NOT CONFIG_ARCH_ARM64 OR NOT CONFIG_ARCH_BOARD_QEMU_RASPI4B OR
       CONFIG_SMP OR CONFIG_ARCH_MINIMAL_VECTORTABLE OR
       CONFIG_ARCH_MINIMAL_VECTORTABLE_DYNAMIC OR CONFIG_IRQCHAIN OR
       CONFIG_SCHED_IRQMONITOR OR CONFIG_SCHED_INSTRUMENTATION_IRQHANDLER OR
       CONFIG_CRYPTO_RANDOM_POOL_COLLECT_IRQ_RANDOMNESS OR CONFIG_DEBUG_MM)
        message(FATAL_ERROR "SinxOS IRQ dispatch requires the supported single-core Pi 4B configuration without IRQ extensions")
    endif()
endif()

if(CONFIG_ARCH_ARM64)
    add_compile_definitions(CONFIG_ARCH_X86=0 CONFIG_ARCH_X86_64=0)
endif()


# 添加指定 toolchain 的配置
set(ARCH_CMAKE_DIR "${CMAKE_SOURCE_DIR}/kernel/arch/${CONFIG_ARCH}/cmake")
set(ARCH_SRC_CMAKE_DIR "${CMAKE_SOURCE_DIR}/kernel/arch/${CONFIG_ARCH}/src/cmake")

if(EXISTS "${ARCH_CMAKE_DIR}/Toolchain.cmake")
    list(APPEND CMAKE_MODULE_PATH ${ARCH_CMAKE_DIR})
    set(CMAKE_TOOLCHAIN_FILE "${ARCH_CMAKE_DIR}/Toolchain.cmake")
elseif(EXISTS "${ARCH_SRC_CMAKE_DIR}/Toolchain.cmake")
    list(APPEND CMAKE_MODULE_PATH ${ARCH_SRC_CMAKE_DIR})
    set(CMAKE_TOOLCHAIN_FILE "${ARCH_SRC_CMAKE_DIR}/Toolchain.cmake")
else()
    message(FATAL_ERROR "Toolchain.cmake not found for CONFIG_ARCH=${CONFIG_ARCH}")
endif()

message(${GREEN} CMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE} ${RESET})
include(${CMAKE_TOOLCHAIN_FILE})


project(${SINXOS_NAME} LANGUAGES C CXX ASM)



file(GLOB_RECURSE CMAKE_FILES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/cmake-env/*.cmake)

file(GLOB_RECURSE GLOBAL_CMAKE_FILES
    ${CMAKE_SOURCE_DIR}/cmake-env/sinxos_read_config.cmake
    ${CMAKE_SOURCE_DIR}/cmake-env/sinxos_set_console_color.cmake
)

# 再加载其他 cmake，以使 config 生效
list(REMOVE_ITEM CMAKE_FILES ${GLOBAL_CMAKE_FILES})
# message(CMAKE_FILES=${CMAKE_FILES})

if(CMAKE_FILES)
    foreach(CMAKE_FILE ${CMAKE_FILES})
        include(${CMAKE_FILE})
    endforeach()
endif()
# message(${CMAKE_FILES})
# message(${YELLOW} ${CMAKE_FILES} ${RESET})


find_program(KCONFIGLIB menuconfig)
message(KCONFIGLIB=${KCONFIGLIB})
if(NOT KCONFIGLIB AND NOT EXISTS "${SINXOS_CONFIG_FILE}")
    message(FATAL_ERROR "menuconfig 依赖于 python kconfiglib 库，请使用如下命令安装: apt install python3-kconfiglib")
endif()

# set(LIB_VERSION 1.0.0)
# set(LIB_SOVERSION 1)


add_custom_target(${SINXOS_NAME} ALL
    COMMENT ${YELLOW}"Build ${SINXOS_NAME}..."${RESET}
    # COMMAND cp -r ${CMAKE_SOURCE_DIR}/sinxos ${CMAKE_BINARY_DIR}
    COMMAND ${CMAKE_COMMAND} -E echo "Build ${SINXOS_NAME} done!"
    # WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
)


################################################################
#   编译 libs
################################################################

if(CONFIG_ARCH_BOARD_QEMU_RASPI4B)
    if(NOT SINXOS_TRUE_KERNEL_DEBUG)
        message(FATAL_ERROR "The Raspberry Pi 4B target requires SINXOS_TRUE_KERNEL_DEBUG=ON")
    endif()

    set(SINXOS_CHIP_ABS_DIR "${CMAKE_SOURCE_DIR}/kernel/arch/arm64/qemu")
    set(SINXOS_ARCH_INCLUDE_ROOT "${CMAKE_BINARY_DIR}/sinxos-arch-include")
    file(MAKE_DIRECTORY "${SINXOS_ARCH_INCLUDE_ROOT}/arch")
    file(MAKE_DIRECTORY "${SINXOS_ARCH_INCLUDE_ROOT}/sinxos")
    if(NOT EXISTS "${SINXOS_ARCH_INCLUDE_ROOT}/arch/chip")
        sinxos_create_symlink(
            "${CMAKE_SOURCE_DIR}/sinxos/arch/arm64/qemu"
            "${SINXOS_ARCH_INCLUDE_ROOT}/arch/chip"
        )
    endif()
    if(NOT EXISTS "${SINXOS_ARCH_INCLUDE_ROOT}/arch/syscall.h")
        sinxos_create_symlink(
            "${CMAKE_SOURCE_DIR}/sinxos/arch/arm64/syscall.h"
            "${SINXOS_ARCH_INCLUDE_ROOT}/arch/syscall.h"
        )
    endif()
    if(CONFIG_SPINLOCK)
        if(NOT EXISTS "${SINXOS_ARCH_INCLUDE_ROOT}/arch/spinlock.h")
            if(IS_SYMLINK "${SINXOS_ARCH_INCLUDE_ROOT}/arch/spinlock.h")
                file(REMOVE "${SINXOS_ARCH_INCLUDE_ROOT}/arch/spinlock.h")
            endif()
            sinxos_create_symlink(
                "${CMAKE_SOURCE_DIR}/sinxos/arch/arm64/spinlock.h"
                "${SINXOS_ARCH_INCLUDE_ROOT}/arch/spinlock.h"
            )
        endif()
    endif()
    if(NOT EXISTS "${SINXOS_ARCH_INCLUDE_ROOT}/sinxos/board.h")
        sinxos_create_symlink(
            "${CMAKE_SOURCE_DIR}/sinxos/libs/board.h"
            "${SINXOS_ARCH_INCLUDE_ROOT}/sinxos/board.h"
        )
    endif()
    include_directories(BEFORE "${SINXOS_ARCH_INCLUDE_ROOT}")
    add_subdirectory("${CMAKE_SOURCE_DIR}/bsp/arm64/raspi4b"
                     "${CMAKE_BINARY_DIR}/bsp/raspi4b")
endif()

add_subdirectory(${CMAKE_SOURCE_DIR}/kernel)
add_subdirectory(${CMAKE_SOURCE_DIR}/libs)
add_subdirectory(${CMAKE_SOURCE_DIR}/drivers)

if(CONFIG_ARCH_BOARD_QEMU_RASPI4B AND CONFIG_SMP)
    if(NOT CONFIG_ARCH_HAVE_MULTICPU OR NOT CONFIG_ARCH_HAVE_TESTSET OR
       NOT CONFIG_SPINLOCK OR NOT CONFIG_IRQCOUNT OR
       CONFIG_SMP_NCPUS LESS 2 OR CONFIG_SMP_NCPUS GREATER 4 OR
       CONFIG_ARM64_PSCI OR NOT DEFINED CONFIG_SMP_DEFAULT_CPUSET OR
       NOT DEFINED CONFIG_ASSERT_PAUSE_CPU_TIMEOUT)
        message(FATAL_ERROR "Pi 4B SMP requires spin-table, ARCH_HAVE_MULTICPU, ARCH_HAVE_TESTSET, SPINLOCK, IRQCOUNT, scheduler defaults and two to four CPUs")
    endif()
endif()

if(SINXOS_PERIODIC_TICKS STREQUAL "legacy")
    if(NOT CONFIG_ARCH_BOARD_QEMU_RASPI4B)
        message(FATAL_ERROR "The legacy periodic tick selection is only supported on Raspberry Pi 4B")
    endif()
    target_compile_definitions(arch PRIVATE SINXOS_LEGACY_PERIODIC_TICKS=1)
endif()

################################################################
#   生成可调试初始化可执行程序
################################################################

set(SINXOS_INIT_EXECUTABLE ${SINXOS_NAME}-init)

add_executable(${SINXOS_INIT_EXECUTABLE}
    ${CMAKE_SOURCE_DIR}/sinxos-init.c
)

target_include_directories(${SINXOS_INIT_EXECUTABLE}
    PRIVATE
        ${CMAKE_SOURCE_DIR}
        ${CMAKE_BINARY_DIR}
        $<GENEX_EVAL:$<TARGET_PROPERTY:${SINXOS_NAME},SINXOS_INCLUDE_DIRECTORIES>>
)

target_compile_options(${SINXOS_INIT_EXECUTABLE}
    PRIVATE
        $<GENEX_EVAL:$<TARGET_PROPERTY:${SINXOS_NAME},SINXOS_COMPILE_OPTIONS>>
        $<$<BOOL:${SINXOS_DEBUG_LIBS}>:-O0>
        $<$<BOOL:${SINXOS_DEBUG_LIBS}>:-g3>
)

target_compile_definitions(${SINXOS_INIT_EXECUTABLE}
    PRIVATE
        $<GENEX_EVAL:$<TARGET_PROPERTY:${SINXOS_NAME},SINXOS_DEFINITIONS>>
)

set(SINXOS_INIT_LIBRARIES kernel fs mm c)
if(SINXOS_TRUE_KERNEL_DEBUG)
    list(APPEND SINXOS_INIT_LIBRARIES arch)
endif()
if(TARGET board)
    list(APPEND SINXOS_INIT_LIBRARIES board)
endif()
if(TARGET shell)
    list(APPEND SINXOS_INIT_LIBRARIES shell)
endif()
if(TARGET drivers)
    list(APPEND SINXOS_INIT_LIBRARIES drivers)
endif()
if(TARGET net)
    list(APPEND SINXOS_INIT_LIBRARIES net)
endif()

target_link_libraries(${SINXOS_INIT_EXECUTABLE}
    PRIVATE
        -Wl,--start-group
        ${SINXOS_INIT_LIBRARIES}
        -Wl,--end-group
        gcc
)

target_link_options(${SINXOS_INIT_EXECUTABLE}
    PRIVATE
    $<$<BOOL:${SINXOS_TRUE_KERNEL_DEBUG}>:-Wl,--entry=sinxos_start>
    $<$<BOOL:${SINXOS_TRUE_KERNEL_DEBUG}>:-Wl,--undefined=sinxos_start>
    $<$<BOOL:${SINXOS_TRUE_KERNEL_DEBUG}>:-Wl,--no-gc-sections>
    $<$<NOT:$<BOOL:${SINXOS_TRUE_KERNEL_DEBUG}>>:-Wl,-e,main>
    $<$<NOT:$<BOOL:${SINXOS_TRUE_KERNEL_DEBUG}>>:-Wl,--undefined=sinxos_start>
    $<$<NOT:$<BOOL:${SINXOS_TRUE_KERNEL_DEBUG}>>:-Wl,--no-gc-sections>
    $<$<NOT:$<BOOL:${SINXOS_TRUE_KERNEL_DEBUG}>>:-Wl,--unresolved-symbols=ignore-all>
)

if(SINXOS_LINK_EVIDENCE)
    target_link_options(${SINXOS_INIT_EXECUTABLE}
                        PRIVATE "-Wl,-Map=${CMAKE_BINARY_DIR}/sinxos-init.map")
endif()

if(CONFIG_ARCH_BOARD_QEMU_RASPI4B)
    get_property(SINXOS_LINKER_SCRIPT GLOBAL PROPERTY LD_SCRIPT)
    target_link_options(${SINXOS_INIT_EXECUTABLE}
                        PRIVATE "-Wl,-e,__start" "-T${SINXOS_LINKER_SCRIPT}")
    set_property(TARGET ${SINXOS_INIT_EXECUTABLE} APPEND PROPERTY
                 LINK_DEPENDS "${SINXOS_LINKER_SCRIPT}")
endif()

add_custom_command(TARGET ${SINXOS_INIT_EXECUTABLE} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:${SINXOS_INIT_EXECUTABLE}> ${CMAKE_BINARY_DIR}/sinxos-init
    COMMENT "Create compatibility binary sinxos-init"
)

add_dependencies(${SINXOS_NAME} ${SINXOS_INIT_EXECUTABLE})
