# ##############################################################################
# sched/CMakeLists.txt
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

sinxos_add_library(kernel)
target_compile_definitions(kernel PRIVATE __KERNEL__)
sinxos_add_subdirectory_recursive_for_target(kernel ../kernel)
target_include_directories(kernel INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

# Only enable explicit arch static library wiring in true-kernel debug mode.
if(SINXOS_TRUE_KERNEL_DEBUG)
	sinxos_add_library(arch STATIC)
	target_include_directories(arch PRIVATE ${CMAKE_SOURCE_DIR}/sinxos)
	target_compile_definitions(arch PRIVATE __KERNEL__
		$<$<COMPILE_LANGUAGE:ASM>:__ASSEMBLY__>)
	add_subdirectory(arch/${CONFIG_ARCH})
	target_link_libraries(kernel PUBLIC arch)
endif()

if(TARGET board)
	target_link_libraries(kernel PUBLIC board)
endif()
