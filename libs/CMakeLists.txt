

# ltd_add_library(rt.buitlins)
# ltd_add_subdirectory_recursive_for_target(rt.buitlins libbuitin)

# ltd_add_library(nx)
# ltd_add_subdirectory_recursive_for_target(nx libnx)


# ltd_add_library(m)
# ltd_add_subdirectory_for_target(m libm/libm)
# ltd_add_subdirectory_for_target(m libm/libmcs)
# ltd_add_subdirectory_for_target(m libm/newlib)
# ltd_add_subdirectory_for_target(m libm/openlibm)

ltd_add_library(c)
ltd_add_subdirectory_recursive_for_target(c libc)

# ltd_add_library(mulsc)
# ltd_add_subdirectory_for_target(mulsc musl-libc)

# ltd_add_library(cxx)

# if(CONFIG_UCLIBCXX)
#     ltd_add_subdirectory_for_target(cxx libxx/uClibc++)
# elseif(CONFIG_LLVM_CXX)
#     ltd_add_subdirectory_for_target(cxx libxx/libcxx)
# endif()


# ltd_add_library(dsp)
# ltd_add_subdirectory_for_target(dsp libdsp)

# ltd_add_specific_subdirectory_recursive(libxx)

ltd_add_library(mm)
ltd_add_subdirectory_for_target(mm mm/iob)
ltd_add_subdirectory_for_target(mm mm/kasan)
ltd_add_subdirectory_for_target(mm mm/kmap)
ltd_add_subdirectory_for_target(mm mm/kmm_heap)
ltd_add_subdirectory_for_target(mm mm/map)
ltd_add_subdirectory_for_target(mm mm/mempool)
ltd_add_subdirectory_for_target(mm mm/mm_gran)
ltd_add_subdirectory_for_target(mm mm/mm_heap)
ltd_add_subdirectory_for_target(mm mm/shm)
ltd_add_subdirectory_for_target(mm mm/tlsf)
ltd_add_subdirectory_for_target(mm mm/ubsan)
ltd_add_subdirectory_for_target(mm mm/umm_heap)

ltd_add_library(fs)
add_subdirectory(fs)
target_include_directories(fs PUBLIC ${CMAKE_CURRENT_LIST_DIR}/fs)

# ltd_add_library(ft2)
# ltd_add_subdirectory_for_target(ft2 ft2)

# ltd_add_subdirectory(libjpeg)

# ltd_add_subdirectory(rlottie)

# ltd_add_library(gui)
# ltd_add_subdirectory_for_target(gui gui)
