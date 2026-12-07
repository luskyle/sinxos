option(DEBUG "是否保留调试信息以便调试")
set(DEBUG ON)
message(DEBUG=${DEBUG})

if(DEBUG)
    
    if(MSVC)
        message(${YELLOW} "debug on windows" ${RESET})
        set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} /Zi")
    elseif(UNIX)
        message(${YELLOW} "debug on unix" ${RESET})
        set(CMAKE_BUILD_TYPE Debug)
        set(CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG} -g")
    endif()

endif()