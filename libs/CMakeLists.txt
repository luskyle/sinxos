

# sinxos_add_library(rt.buitlins)
# sinxos_add_subdirectory_recursive_for_target(rt.buitlins libbuitin)

# sinxos_add_library(nx)
# sinxos_add_subdirectory_recursive_for_target(nx libnx)


# sinxos_add_library(m)
# sinxos_add_subdirectory_for_target(m libm/libm)
# sinxos_add_subdirectory_for_target(m libm/libmcs)
# sinxos_add_subdirectory_for_target(m libm/newlib)
# sinxos_add_subdirectory_for_target(m libm/openlibm)

sinxos_add_library(c)
sinxos_add_subdirectory_recursive_for_target(c libc)

# sinxos_add_library(mulsc)
# sinxos_add_subdirectory_for_target(mulsc musl-libc)

# sinxos_add_library(cxx)

# if(CONFIG_UCLIBCXX)
#     sinxos_add_subdirectory_for_target(cxx libxx/uClibc++)
# elseif(CONFIG_LLVM_CXX)
#     sinxos_add_subdirectory_for_target(cxx libxx/libcxx)
# endif()


# sinxos_add_library(dsp)
# sinxos_add_subdirectory_for_target(dsp libdsp)

# sinxos_add_specific_subdirectory_recursive(libxx)

sinxos_add_library(mm)
sinxos_add_subdirectory_for_target(mm mm/iob)
sinxos_add_subdirectory_for_target(mm mm/kasan)
sinxos_add_subdirectory_for_target(mm mm/kmap)
sinxos_add_subdirectory_for_target(mm mm/kmm_heap)
sinxos_add_subdirectory_for_target(mm mm/map)
sinxos_add_subdirectory_for_target(mm mm/mempool)
sinxos_add_subdirectory_for_target(mm mm/mm_gran)
sinxos_add_subdirectory_for_target(mm mm/mm_heap)
sinxos_add_subdirectory_for_target(mm mm/shm)
sinxos_add_subdirectory_for_target(mm mm/tlsf)
sinxos_add_subdirectory_for_target(mm mm/ubsan)
sinxos_add_subdirectory_for_target(mm mm/umm_heap)

sinxos_add_library(fs)
add_subdirectory(fs)
target_include_directories(fs PUBLIC ${CMAKE_CURRENT_LIST_DIR}/fs)

# sinxos_add_library(ft2)
# sinxos_add_subdirectory_for_target(ft2 ft2)

# sinxos_add_subdirectory(libjpeg)

# sinxos_add_subdirectory(rlottie)

# sinxos_add_library(gui)
# sinxos_add_subdirectory_for_target(gui gui)
