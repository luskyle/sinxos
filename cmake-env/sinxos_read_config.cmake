
function(sinxos_read_config)
    # 读取文件内容
    if(NOT EXISTS "${SINXOS_CONFIG_FILE}")
        message(FATAL_ERROR "SinxOS configuration not found: ${SINXOS_CONFIG_FILE}")
    endif()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
                 "${SINXOS_CONFIG_FILE}")
    file(STRINGS "${SINXOS_CONFIG_FILE}" lines)
    # message(kconfig=${lines})


    message("==========================读取配置文件==========================")

    set(MATCHED_KEYS "")

    # 迭代处理每一行
    foreach(config_line IN LISTS lines)
        string(REGEX MATCH "^(CONFIG[a-zA-Z_0-9]+)=([a-zA-Z_0-9\"/~!@#$%^&*(){}+-><?|\\]+)" line "${config_line}")
        if(NOT line)
            continue()
        endif()
        string(REPLACE "\n" ";" pv ${line})
        string(REPLACE "=" ";" pv ${line})

        list(GET pv 0 p)
        list(GET pv 1 v)

        if(p IN_LIST MATCHED_KEYS)
            message(FATAL_ERROR "Duplicate configuration entry: ${p}")
        endif()
        list(APPEND MATCHED_KEYS "${p}")

        if("${v}" STREQUAL "n")
            unset(${p} PARENT_SCOPE)
            continue()
        endif()

        string(COMPARE EQUAL ${v} y equal)
        if(${equal})
            message(${YELLOW} ${p} \t\t ==> \t [选项是 y] \t ==> -D${p} ${RESET})
            add_compile_definitions(${p})
            set(${p} 1 PARENT_SCOPE)
        else()
            string(REPLACE "\"" "" vv ${v})
            if("${p}" STREQUAL "CONFIG_INIT_ENTRYPOINT")
                message(${YELLOW} ${p} \t\t ==> \t [选项是 ${vv}] \t ==> -D${p}=${vv} ${RESET})
                add_compile_definitions(${p}=${vv})
            else()
                message(${YELLOW} ${p} \t\t ==> \t [选项是 ${vv}] \t ==> -D${line} ${RESET})
                add_compile_definitions(${line})
            endif()
            set(${p} ${vv} PARENT_SCOPE)
        endif()
    endforeach()

    message("==========================配置文件解析完毕==========================")
endfunction()




