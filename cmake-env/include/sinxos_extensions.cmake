# ##############################################################################
# cmake/sinxos_extensions.cmake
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

# This is sinxos's enhancement of various native CMake operations.


# "sinxos_apps_interface" is a source-less target that encapsulates all the apps
# compiler options and include path needed by all apps libraries.
add_custom_target(sinxos_apps_interface)

# Macro: sinxos_library
#
# Creates a library target with the given name and mode.
#
# Usage: sinxos_library(mylib) sinxos_library(mylib MODE "KERNEL")
macro(sinxos_library name)
  cmake_parse_arguments(ARGS "" MODE "" ${ARGN})

  set(NX_CURRENT_LIBRARY ${name})

  if(NOT ARGS_MODE)
    sinxos_add_library(${name} STATIC)
  endif()
endmacro()

# Macro: sinxos_library_ifdef
#
# Conditionally creates a library target if the given condition is true.
#
# Usage: sinxos_library_ifdef(MY_CONDITION mylib)
macro(sinxos_library_ifdef cond name)
  if(${cond})
    sinxos_library(${name} ${ARGN})
  endif()
endmacro()

# Macro: sinxos_library_ifndef
#
# Conditionally creates a library target if the given condition is false.
#
# Usage: sinxos_library_ifndef(MY_CONDITION mylib)
macro(sinxos_library_ifndef cond name)
  if(NOT ${cond})
    sinxos_library(${name} ${ARGN})
  endif()
endmacro()

# Function: sinxos_sources
#
# Adds source files to the current library target.
#
# Usage: sinxos_sources(source1.cpp source2.cpp)
function(sinxos_sources)
  if(TARGET ${NX_CURRENT_LIBRARY})
    target_sources(${NX_CURRENT_LIBRARY} PRIVATE ${ARGN})
  endif()
endfunction()

# Function: sinxos_sources_ifdef
#
# Conditionally adds source files to the current library target if the given
# condition is true.
#
# Usage: sinxos_sources_ifdef(MY_CONDITION source1.cpp source2.cpp)
function(sinxos_sources_ifdef cond)
  if(${cond})
    sinxos_sources(${ARGN})
  endif()
endfunction()

# Function: sinxos_sources_ifndef
#
# Conditionally adds source files to the current library target if the given
# condition is false.
#
# Usage: sinxos_sources_ifndef(MY_CONDITION source1.cpp source2.cpp)
function(sinxos_sources_ifndef cond)
  if(NOT ${cond})
    sinxos_sources(${ARGN})
  endif()
endfunction()

# Function: sinxos_wildcard_sources
#
# Adds source files matching a wildcard pattern to the current library target,
# excluding those matching the exclude pattern.
#
# Usage: sinxos_wildcard_sources("*.c" EXCLUDE "exclude_me.c")
function(sinxos_wildcard_sources)
  cmake_parse_arguments(ARGS "" "" EXCLUDE ${ARGN})

  file(GLOB SRCS ${ARGN})
  if(ARGS_EXCLUDE)
    file(GLOB RM_SRCS ${ARGS_EXCLUDE})
    list(REMOVE_ITEM SRCS ${RM_SRCS})
  endif()
  sinxos_sources(${SRCS})
endfunction()

# Function: sinxos_include_directories
#
# Adds include directories to the current library target.
#
# Usage: sinxos_include_directories("include/path1" "include/path2")
function(sinxos_include_directories)
  if(TARGET ${NX_CURRENT_LIBRARY})
    target_include_directories(${NX_CURRENT_LIBRARY} PRIVATE ${ARGN})
  endif()
endfunction()

# Function: sinxos_include_directories_ifdef
#
# Conditionally adds include directories to the current library target if the
# given condition is true.
#
# Usage: sinxos_include_directories_ifdef(MY_CONDITION "include/path1"
# "include/path2")
function(sinxos_include_directories_ifdef cond)
  if(${cond})
    sinxos_include_directories(${ARGN})
  endif()
endfunction()

# Function: sinxos_include_directories_ifndef
#
# Conditionally adds include directories to the current library target if the
# given condition is false.
#
# Usage: sinxos_include_directories_ifndef(MY_CONDITION "include/path1"
# "include/path2")
function(sinxos_include_directories_ifndef cond)
  if(NOT ${cond})
    sinxos_include_directories(${ARGN})
  endif()
endfunction()

# Function: sinxos_compile_definitions
#
# Adds compile definitions to the current library target.
#
# Usage: sinxos_compile_definitions("DEF1" "DEF2")
function(sinxos_compile_definitions)
  if(TARGET ${NX_CURRENT_LIBRARY})
    target_compile_definitions(${NX_CURRENT_LIBRARY} PRIVATE ${ARGN})
  endif()
endfunction()

# Function: sinxos_compile_definitions_ifdef
#
# Conditionally adds compile definitions to the current library target if the
# given condition is true.
#
# Usage: sinxos_compile_definitions_ifdef(MY_CONDITION "DEF1" "DEF2")
function(sinxos_compile_definitions_ifdef cond)
  if(${cond})
    sinxos_compile_definitions(${ARGN})
  endif()
endfunction()

# Function: sinxos_compile_definitions_ifndef
#
# Conditionally adds compile definitions to the current library target if the
# given condition is false.
#
# Usage: sinxos_compile_definitions_ifndef(MY_CONDITION "DEF1" "DEF2")
function(sinxos_compile_definitions_ifndef cond)
  if(NOT ${cond})
    sinxos_compile_definitions(${ARGN})
  endif()
endfunction()

# Function: sinxos_compile_options
#
# Adds compile options to the current library target.
#
# Usage: sinxos_compile_options("-O2" "-Wall")
function(sinxos_compile_options)
  if(TARGET ${NX_CURRENT_LIBRARY})
    target_compile_options(${NX_CURRENT_LIBRARY} PRIVATE ${ARGN})
  endif()
endfunction()

# Function: sinxos_compile_options_ifdef
#
# Conditionally adds compile options to the current library target if the given
# condition is true.
#
# Usage: sinxos_compile_options_ifdef(MY_CONDITION "-O2" "-Wall")
function(sinxos_compile_options_ifdef cond)
  if(${cond})
    sinxos_compile_options(${ARGN})
  endif()
endfunction()

# Function: sinxos_compile_options_ifndef
#
# Conditionally adds compile options to the current library target if the given
# condition is false.
#
# Usage: sinxos_compile_options_ifndef(MY_CONDITION "-O2" "-Wall")
function(sinxos_compile_options_ifndef cond)
  if(NOT ${cond})
    sinxos_compile_options(${ARGN})
  endif()
endfunction()

# the visible scope is all the APPS include search path
function(sinxos_include_directories_for_all_apps)
  set_property(
    TARGET sinxos_apps_interface
    APPEND
    PROPERTY APPS_INCLUDE_DIRECTORIES ${ARGN})
endfunction()

# all apps compile_options
function(sinxos_compile_options_for_all_apps)
  set_property(
    TARGET sinxos_apps_interface
    APPEND
    PROPERTY APPS_COMPILE_OPTIONS ${ARGN})
endfunction()

# all apps compile_definitions
function(sinxos_compile_definitions_for_all_apps)
  set_property(
    TARGET sinxos_apps_interface
    APPEND
    PROPERTY APPS_COMPILE_DEFINITIONS ${ARGN})
endfunction()

# since we dont call `target_link_libraries` directly, we only inherit their
# compilation configuration
function(sinxos_link_libraries)
  set(TARGET ${ARGV0})
  if(TARGET ${TARGET})
    foreach(dep ${ARGN})
      target_compile_options(
        ${TARGET}
        PRIVATE
          $<GENEX_EVAL:$<TARGET_PROPERTY:${dep},INTERFACE_COMPILE_OPTIONS>>)
      target_compile_definitions(
        ${TARGET}
        PRIVATE
          $<GENEX_EVAL:$<TARGET_PROPERTY:${dep},INTERFACE_COMPILE_DEFINITIONS>>)
      target_include_directories(
        ${TARGET}
        PRIVATE
          $<GENEX_EVAL:$<TARGET_PROPERTY:${dep},INTERFACE_INCLUDE_DIRECTORIES>>)
    endforeach()
  endif()
endfunction()
