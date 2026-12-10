
if(CONFIG_MUSL_LIBC OR CONFIG_MUSL)
  set(MUSL_LIBC_VERSION 1.2.6)
  set(MUSL_SRC_DIR ${CMAKE_CURRENT_LIST_DIR}/musllibc)

  message(STATUS "Configuring musl libc version ${MUSL_LIBC_VERSION}")

  if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/musl-${MUSL_LIBC_VERSION}.tar.xz)
    set(MUSL_URL "https://git.musl-libc.org/cgit/musl/snapshot/musl-${MUSL_LIBC_VERSION}.tar.gz")
  else()
    set(MUSL_URL ${CMAKE_CURRENT_LIST_DIR}/musl-${MUSL_LIBC_VERSION}.tar.xz)
  endif()

  if(NOT EXISTS ${MUSL_SRC_DIR})
    FetchContent_Declare(
      musl_fetch
      DOWNLOAD_NAME "musl-${MUSL_LIBC_VERSION}.tar.xz"
      DOWNLOAD_DIR ${CMAKE_CURRENT_LIST_DIR}
      URL ${MUSL_URL}
      SOURCE_DIR ${MUSL_SRC_DIR}
      BINARY_DIR ${CMAKE_BINARY_DIR}/libs/musllibc
      CONFIGURE_COMMAND ""
      BUILD_COMMAND ""
      INSTALL_COMMAND ""
      TEST_COMMAND ""
      DOWNLOAD_NO_PROGRESS true
      DOWNLOAD_EXTRACT_TIMESTAMP true
      TIMEOUT 60)

    FetchContent_GetProperties(musl_fetch)
    if(NOT musl_fetch_POPULATED)
      FetchContent_Populate(musl_fetch)
    endif()
  endif()

  if(CONFIG_ARCH_ARM64)
    set(MUSL_ARCH aarch64)
  elseif(CONFIG_ARCH_X86)
    set(MUSL_ARCH i386)
  elseif(CONFIG_ARCH_RISCV)
    set(MUSL_ARCH riscv64)
  else()
    set(MUSL_ARCH ${CONFIG_ARCH})
  endif()

  if(NOT EXISTS ${MUSL_SRC_DIR}/arch/${MUSL_ARCH})
    message(FATAL_ERROR "musl arch directory not found: ${MUSL_SRC_DIR}/arch/${MUSL_ARCH}")
  endif()

  # Generate musl headers required by internal source files.
  set(MUSL_GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/musllibc-generated)
  set(MUSL_GEN_BITS_DIR ${MUSL_GEN_DIR}/include/bits)
  set(MUSL_GEN_INTERNAL_DIR ${MUSL_GEN_DIR}/src/internal)
  set(MUSL_ALLTYPES_H ${MUSL_GEN_BITS_DIR}/alltypes.h)
  set(MUSL_SYSCALL_H ${MUSL_GEN_BITS_DIR}/syscall.h)
  set(MUSL_VERSION_H ${MUSL_GEN_INTERNAL_DIR}/version.h)

  add_custom_command(
    OUTPUT ${MUSL_ALLTYPES_H}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${MUSL_GEN_BITS_DIR}
    COMMAND sed -f ${MUSL_SRC_DIR}/tools/mkalltypes.sed
            ${MUSL_SRC_DIR}/arch/${MUSL_ARCH}/bits/alltypes.h.in
            ${MUSL_SRC_DIR}/include/alltypes.h.in
            > ${MUSL_ALLTYPES_H}
    DEPENDS
      ${MUSL_SRC_DIR}/tools/mkalltypes.sed
      ${MUSL_SRC_DIR}/arch/${MUSL_ARCH}/bits/alltypes.h.in
      ${MUSL_SRC_DIR}/include/alltypes.h.in)

  add_custom_command(
    OUTPUT ${MUSL_SYSCALL_H}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${MUSL_GEN_BITS_DIR}
    COMMAND ${CMAKE_COMMAND} -E copy
            ${MUSL_SRC_DIR}/arch/${MUSL_ARCH}/bits/syscall.h.in
            ${MUSL_SYSCALL_H}
    COMMAND sed -n -e s/__NR_/SYS_/p
            < ${MUSL_SRC_DIR}/arch/${MUSL_ARCH}/bits/syscall.h.in
            >> ${MUSL_SYSCALL_H}
    DEPENDS ${MUSL_SRC_DIR}/arch/${MUSL_ARCH}/bits/syscall.h.in)

  add_custom_command(
    OUTPUT ${MUSL_VERSION_H}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${MUSL_GEN_INTERNAL_DIR}
    COMMAND sh tools/version.sh > ${MUSL_GEN_INTERNAL_DIR}/version.txt
    COMMAND ${CMAKE_COMMAND} -DVERSION_FILE=${MUSL_GEN_INTERNAL_DIR}/version.txt
                             -DOUT_FILE=${MUSL_VERSION_H}
                             -P ${CMAKE_CURRENT_LIST_DIR}/write_musl_version_header.cmake
    DEPENDS ${MUSL_SRC_DIR}/tools/version.sh
    WORKING_DIRECTORY ${MUSL_SRC_DIR})

  add_custom_target(
    musl_generated_headers
    DEPENDS ${MUSL_ALLTYPES_H} ${MUSL_SYSCALL_H} ${MUSL_VERSION_H})
  add_dependencies(mulsc musl_generated_headers)

  # Keep header mirror behavior used by this repository.
  file(GLOB MUSL_INCLUDE_FILES ${MUSL_SRC_DIR}/include/*)
  file(COPY ${MUSL_INCLUDE_FILES} DESTINATION ${CMAKE_SOURCE_DIR}/sinxos/musl)

  # Follow musl Makefile layout: base sources + arch sources, and when arch
  # overrides exist remove the corresponding generic source.
  file(
    GLOB
    MUSL_BASE_SRCS
    ${MUSL_SRC_DIR}/src/*/*.c
    ${MUSL_SRC_DIR}/src/*/*.s
    ${MUSL_SRC_DIR}/src/*/*.S
    ${MUSL_SRC_DIR}/src/malloc/mallocng/*.c
    ${MUSL_SRC_DIR}/src/malloc/mallocng/*.s
    ${MUSL_SRC_DIR}/src/malloc/mallocng/*.S
    ${MUSL_SRC_DIR}/crt/*.c
    ${MUSL_SRC_DIR}/crt/*.s
    ${MUSL_SRC_DIR}/crt/*.S
    ${MUSL_SRC_DIR}/ldso/*.c
    ${MUSL_SRC_DIR}/ldso/*.s
    ${MUSL_SRC_DIR}/ldso/*.S
    ${MUSL_SRC_DIR}/compat/*/*.c
    ${MUSL_SRC_DIR}/compat/*/*.s
    ${MUSL_SRC_DIR}/compat/*/*.S)

  file(
    GLOB
    MUSL_ARCH_SRCS
    ${MUSL_SRC_DIR}/src/*/${MUSL_ARCH}/*.c
    ${MUSL_SRC_DIR}/src/*/${MUSL_ARCH}/*.s
    ${MUSL_SRC_DIR}/src/*/${MUSL_ARCH}/*.S
    ${MUSL_SRC_DIR}/src/malloc/mallocng/${MUSL_ARCH}/*.c
    ${MUSL_SRC_DIR}/src/malloc/mallocng/${MUSL_ARCH}/*.s
    ${MUSL_SRC_DIR}/src/malloc/mallocng/${MUSL_ARCH}/*.S
    ${MUSL_SRC_DIR}/crt/${MUSL_ARCH}/*.c
    ${MUSL_SRC_DIR}/crt/${MUSL_ARCH}/*.s
    ${MUSL_SRC_DIR}/crt/${MUSL_ARCH}/*.S
    ${MUSL_SRC_DIR}/ldso/${MUSL_ARCH}/*.c
    ${MUSL_SRC_DIR}/ldso/${MUSL_ARCH}/*.s
    ${MUSL_SRC_DIR}/ldso/${MUSL_ARCH}/*.S
    ${MUSL_SRC_DIR}/compat/*/${MUSL_ARCH}/*.c
    ${MUSL_SRC_DIR}/compat/*/${MUSL_ARCH}/*.s
    ${MUSL_SRC_DIR}/compat/*/${MUSL_ARCH}/*.S)

  set(MUSL_REPLACED_BASE_SRCS)
  foreach(MUSL_ARCH_SRC ${MUSL_ARCH_SRCS})
    get_filename_component(MUSL_ARCH_PARENT ${MUSL_ARCH_SRC} DIRECTORY)
    get_filename_component(MUSL_BASE_PARENT ${MUSL_ARCH_PARENT} DIRECTORY)
    get_filename_component(MUSL_SRC_WE ${MUSL_ARCH_SRC} NAME_WE)

    foreach(MUSL_EXT .c .s .S)
      set(MUSL_BASE_CANDIDATE ${MUSL_BASE_PARENT}/${MUSL_SRC_WE}${MUSL_EXT})
      if(EXISTS ${MUSL_BASE_CANDIDATE})
        list(APPEND MUSL_REPLACED_BASE_SRCS ${MUSL_BASE_CANDIDATE})
      endif()
    endforeach()
  endforeach()

  if(MUSL_REPLACED_BASE_SRCS)
    list(REMOVE_DUPLICATES MUSL_REPLACED_BASE_SRCS)
    list(REMOVE_ITEM MUSL_BASE_SRCS ${MUSL_REPLACED_BASE_SRCS})
  endif()

  set(MUSL_SRCS ${MUSL_BASE_SRCS} ${MUSL_ARCH_SRCS})
  list(REMOVE_DUPLICATES MUSL_SRCS)

  target_sources(mulsc PRIVATE ${MUSL_SRCS})
  target_include_directories(
    mulsc
    PRIVATE
      ${MUSL_SRC_DIR}/arch/${MUSL_ARCH}
      ${MUSL_SRC_DIR}/arch/generic
      ${MUSL_SRC_DIR}/src/include
      ${MUSL_SRC_DIR}/src/internal
      ${MUSL_GEN_DIR}/include
      ${MUSL_GEN_DIR}/src/internal
      ${MUSL_SRC_DIR}/include)
  target_compile_definitions(mulsc PRIVATE _XOPEN_SOURCE=700)
  target_compile_options(mulsc PRIVATE -std=c99 -ffreestanding -nostdinc)

endif()
