
function(sinxos_read_config)
    # 读取文件内容
    file(STRINGS .config lines NEWLINE_CONSUME)
    # message(kconfig=${lines})


    message("==========================读取配置文件==========================")

    string(REGEX MATCHALL "(CONFIG[a-zA-Z_0-9]+)=([a-zA-Z_0-9\"/~!@#$%^&*(){}+-><?|\\]+)" result ${lines})
    # message(${YELLOW} ${result} ${RESET})

    # message("==========================读取完毕,解析...==========================")

    set(MATCHED_LINES "")

    # 迭代处理每一行
    foreach(line ${result})
        list(APPEND MATCHED_LINES ${line})
        # add_compile_definitions(${line})
        # string(REGEX MATCH "([a-zA-Z_0-9\"]+)" p ${line})
        string(REPLACE "\n" ";" pv ${line})
        string(REPLACE "=" ";" pv ${line})

        list(GET pv 0 p)
        list(GET pv 1 v)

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




