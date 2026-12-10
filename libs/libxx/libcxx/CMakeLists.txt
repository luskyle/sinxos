# ##############################################################################
# libs/libxx/libcxx/CMakeLists.txt
#
# SPDX-License-Identifier: Apache-2.0
#
# Licensed to the Apache Software Foundation (ASF) under one or more contributor
# license agreements.  See the NOTICE file distributed with this work for
# additional information regarding copyright ownership.  The ASF licenses this
# file to you under the Apache License, Version 2.0 (the "License"); you may not
# use this file except in compliance with the License.  You may obtain a copy of
# the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
# WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.  See the
# License for the specific language governing permissions and limitations under
# the License.
#
# ##############################################################################

if(CONFIG_LLVM_CXX)
  set(LIBCXX_VERSION 20.1.3)
  
  if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/llvmorg-${LIBCXX_VERSION}.tar.xz)
    set(NEWLIB_URL "https://github.com/llvm/llvm-project/archive/refs/tags/llvmorg-${LIBCXX_VERSION}.tar.gz")
  else()
    set(NEWLIB_URL ${CMAKE_CURRENT_LIST_DIR}/llvmorg-${LIBCXX_VERSION}.tar.xz)
  endif()


if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/llvmorg)
    FetchContent_Declare(
      llvmorg
      DOWNLOAD_NAME "llvmorg-${LIBCXX_VERSION}.tar.xz"
      DOWNLOAD_DIR ${CMAKE_CURRENT_LIST_DIR}
      URL ${NEWLIB_URL}
          SOURCE_DIR ${CMAKE_CURRENT_LIST_DIR}/llvmorg
          BINARY_DIR ${CMAKE_BINARY_DIR}/libs/libcxx
          CONFIGURE_COMMAND
          ""
          BUILD_COMMAND
          ""
          INSTALL_COMMAND
          ""
          TEST_COMMAND
          ""
      PATCH_COMMAND
        patch -p2 -d ${CMAKE_BINARY_DIR}/libs/libcxx < ${CMAKE_CURRENT_LIST_DIR}/0001_fix_stdatomic_h_miss_typedef.patch
        && patch -p4 -d ${CMAKE_BINARY_DIR}/libs/libcxx < ${CMAKE_CURRENT_LIST_DIR}/mbstate_t.patch
        && patch -p1 -d ${CMAKE_BINARY_DIR}/libs/libcxx < ${CMAKE_CURRENT_LIST_DIR}/0001-libcxx-remove-mach-time-h.patch
        && patch -p2 -d ${CMAKE_BINARY_DIR}/libs/libcxx < ${CMAKE_CURRENT_LIST_DIR}/0001-libcxx-fix-ld-errors.patch
        && patch -p1 -d ${CMAKE_BINARY_DIR}/libs/libcxx < ${CMAKE_CURRENT_LIST_DIR}/0001-Fix-build-error-about-__GLIBC__.patch
      DOWNLOAD_NO_PROGRESS true
      TIMEOUT 60)

    FetchContent_GetProperties(llvmorg)

    if(NOT libcxx_POPULATED)
      FetchContent_Populate(llvmorg)
    endif()

  endif()

  file(GLOB
      LIBCXX_INCLUDE_FILES 
      ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/include/*
    )
  
  add_custom_command(
    OUTPUT ${CMAKE_SOURCE_DIR}/sinxos/cxx/libcxx
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/sinxos/cxx/libcxx
    DEPENDS ${LIBCXX_INCLUDE_FILES}
    COMMENT "Creating directory for libcxx headers"
  )
  file(COPY ${LIBCXX_INCLUDE_FILES}
        DESTINATION ${CMAKE_SOURCE_DIR}/sinxos/cxx/libcxx
      )

  configure_file(${CMAKE_CURRENT_LIST_DIR}/../__config_site
                  ${CMAKE_SOURCE_DIR}/sinxos/cxx/libcxx/__config_site COPYONLY)

  add_compile_definitions(_LIBCPP_BUILDING_LIBRARY)
  if(CONFIG_LIBSUPCXX_TOOLCHAIN)
    add_compile_definitions(__GLIBCXX__)
  endif()

  if(CONFIG_LIBSUPCXX)
    add_compile_definitions(__GLIBCXX__)
  endif()

  if(CONFIG_LIBCXXABI)
    add_compile_definitions(LIBCXX_BUILDING_LIBCXXABI)
  endif()

  file(GLOB SRCS ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/*.cpp)
  file(GLOB SRCSTMP ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/experimental/*.cpp)
  list(APPEND SRCS ${SRCSTMP})
  file(GLOB SRCSTMP ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/filesystem/*.cpp)
  list(APPEND SRCS ${SRCSTMP})
  file(GLOB SRCSTMP ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/ryu/*.cpp)
  list(APPEND SRCS ${SRCSTMP})

  if(NOT CONFIG_CXX_LOCALIZATION)
    file(
      GLOB
      SRCSTMP
      ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/ios.cpp
      ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/ios.instantiations.cpp
      ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/iostream.cpp
      ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/locale.cpp
      ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/regex.cpp
      ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src/strstream.cpp)
    list(REMOVE_ITEM SRCS ${SRCSTMP})
  endif()

  set(FLAGS -Wno-attributes -Wno-deprecated-declarations -Wno-shadow
            -Wno-sign-compare -Wno-cpp)

  if(GCCVER GREATER_EQUAL 12)
    list(APPEND FLAGS -Wno-maybe-uninitialized -Wno-alloc-size-larger-than)
  endif()

  target_compile_definitions(cxx PRIVATE _LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST)
  # target_compile_definitions(cxx PRIVATE _LIBCPP_HARDENING_MODE_DEFAULT=_LIBCPP_HARDENING_MODE_FAST)
  # target_compile_definitions(cxx PRIVATE _LIBCPP_HAS_NO_THREADS=_LIBCPP_HARDENING_MODE_FAST)

  target_sources(cxx PRIVATE ${SRCS})
  target_compile_options(cxx PRIVATE ${FLAGS})
  target_include_directories(cxx BEFORE PRIVATE ${CMAKE_CURRENT_LIST_DIR}/llvmorg/libcxx/src)
  target_include_directories(cxx BEFORE PRIVATE ${CMAKE_SOURCE_DIR}/sinxos/cxx/libcxx)
endif()
