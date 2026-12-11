set_property(GLOBAL PROPERTY LD_SCRIPT
             "${CMAKE_CURRENT_LIST_DIR}/scripts/raspi4b.ld")

sinxos_add_library(board)
target_sources(board PRIVATE src/raspi4b_boardinit.c)
target_sources(board PRIVATE src/raspi4b_console.c)
target_sources(board PRIVATE src/raspi4b_shell.c)
target_sources(board PRIVATE src/raspi4b_reset.c)
if(CONFIG_RASPI4B_TIMER_SELFTEST)
  target_sources(board PRIVATE src/raspi4b_timer_test.c)
endif()
target_include_directories(board
                           PRIVATE "${CMAKE_CURRENT_LIST_DIR}/include")
target_link_libraries(board PRIVATE c mm)
