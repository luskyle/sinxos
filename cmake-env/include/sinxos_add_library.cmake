# ##############################################################################
# cmake/sinxos_add_library.cmake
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

# Internal utility function
#
# Used by functions below, not to be used directly

function(sinxos_add_library_internal target)
  # ensure sinxos_context is created before this
  # add_dependencies(${target} sinxos_context)

  # add specified search directories for CXX targets
  target_include_directories(
    ${target}
    PRIVATE
      $<$<COMPILE_LANGUAGE:CXX>:$<GENEX_EVAL:$<TARGET_PROPERTY:sinxos,SINXOS_CXX_INCLUDE_DIRECTORIES>>>
  )

  # add main include directories
  target_include_directories(
    ${target} PRIVATE  ${CMAKE_SOURCE_DIR}
                              # ${CMAKE_SOURCE_DIR}/sinxos
                              ${CMAKE_BINARY_DIR}
                              # ${CMAKE_BINARY_DIR}/sinxos
                              )

  # Set global compile options & definitions We use the "sinxos" target to hold
  # these properties so that libraries added after this property is set can read
  # the final value at build time. The GENEX_EVAL allows the property to hold
  # generator expression itself
  target_compile_options(
    ${target}
    PRIVATE $<GENEX_EVAL:$<TARGET_PROPERTY:${SINXOS_NAME},SINXOS_COMPILE_OPTIONS>>)

  # Ensure static libraries keep rich debug info and avoid optimizer folding
  # that makes stepping/variable inspection difficult.
  if(SINXOS_DEBUG_LIBS)
    target_compile_options(${target} PRIVATE -O0 -g3)
  endif()

  target_compile_definitions(
    ${target} PRIVATE $<GENEX_EVAL:$<TARGET_PROPERTY:${SINXOS_NAME},SINXOS_DEFINITIONS>>)
  target_include_directories(
    ${target}
    PRIVATE $<GENEX_EVAL:$<TARGET_PROPERTY:${SINXOS_NAME},SINXOS_INCLUDE_DIRECTORIES>>)

  # Set install config for all library
  install(TARGETS ${target})
endfunction()

# Auxiliary libraries
#
# The whole purpose of this is to overcome the limitation of CMake 3.16 to set
# source file properties from directories different from the one defining the
# target where the source file is used. This auxiliary library acts as an
# intermediate target that is usually linked to the system/kernel library
# defined at a higher level.

# function(sinxos_add_aux_library target)
#   # declare target
#   add_library(${target} OBJECT ${ARGN})

#   sinxos_add_library_internal(${target} ${ARGN})
# endfunction()

# User (application) libraries
#
# An user library is a target which is defined as a collection of object files
# which is ultimately archived into the apps library

function(sinxos_add_user_library target)
  # declare target
  add_library(${target} OBJECT ${ARGN})
  add_dependencies(${target} apps_context)
  sinxos_add_library_internal(${target} ${ARGN})

  # link to final libapps
  target_link_libraries(apps PRIVATE ${target})

  # add apps/include to include path
  target_include_directories(${target} PRIVATE ${SINXOS_APPS_DIR}/include)
endfunction()

# System Libraries
#
# A system library is a library which is built into the OS but does not receive
# kernel-level flags (such as __KERNEL__). This is will be part of the userspace
# blob in kernel builds

function(sinxos_add_system_library target)
  # declare target
  add_library(${target} ${ARGN})

  # add library to build
  sinxos_add_library_internal(${target} ${ARGN})

  # add to list of libraries to link to final sinxos binary
  set_property(GLOBAL APPEND PROPERTY SINXOS_SYSTEM_LIBRARIES ${target})
endfunction()

define_property(
  GLOBAL
  PROPERTY SINXOS_LIBRARIES
  BRIEF_DOCS "sinxos libs"
  FULL_DOCS "List of all sinxos libraries")

# =============================================================================
#
# sinxos_add_library
#
# Wrapper of cmake add_library but with sinxos platform dependencies
#
function(sinxos_add_library target)
  add_library(${target} ${ARGN})
  # add_dependencies(${target} apps_context)
  set_property(GLOBAL APPEND PROPERTY SINXOS_SYSTEM_LIBRARIES ${target})
  sinxos_add_library_internal(${target})
endfunction()

# =============================================================================
#
# sinxos_add_extra_library
#
# Add extra library to extra attribute, extra library will be treated as an
# import target and have a complete full path this will be used to avoid adding
# the -l prefix to the link target between different cmake versions and
# platformss
#
function(sinxos_add_extra_library)
  foreach(extra_lib ${ARGN})
    # define the target name of the extra library
    string(REGEX REPLACE "[^a-zA-Z0-9]" "_" extra_target "${extra_lib}")
    # set the absolute path of the library for the import target
    if(NOT TARGET ${extra_target})
      sinxos_library_import(${extra_target} ${extra_lib})
      set_property(GLOBAL APPEND PROPERTY SINXOS_EXTRA_LIBRARIES ${extra_target})
      if(CONFIG_BUILD_PROTECTED)
        set_property(GLOBAL APPEND PROPERTY SINXOS_USER_EXTRA_LIBRARIES
                                            ${extra_target})
      endif()
    endif()
  endforeach()
endfunction()

# Import static library
#
function(sinxos_library_import library_name library_path)
  add_library(${library_name} STATIC IMPORTED GLOBAL)
  set_target_properties(${library_name} PROPERTIES IMPORTED_LOCATION ${library_path})
endfunction()

# sinxos_add_external_library
#
# the target library of add_library has been called in external CMakeLists.txt
# so that they can be added to the final link
#
# Usually used with sinxos to include an external system that already supports
# CMake compilation
function(sinxos_add_external_library target)
  cmake_parse_arguments(ARGS "" MODE "" ${ARGN})
  if(NOT ARGS_MODE)
    set_property(GLOBAL APPEND PROPERTY SINXOS_SYSTEM_LIBRARIES ${target})
  elseif("${ARGS_MODE}" STREQUAL "APPS")
    set_property(GLOBAL APPEND PROPERTY SINXOS_APPS_LIBRARIES ${target})
  endif()
  sinxos_add_library_internal(${target})
endfunction()
