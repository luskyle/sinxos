target_sources(
  shell
  PRIVATE
    shell.c
    shell_history.c
    shell_line_edit.c
    shell_io.c
    shell_parse.c
    shell_cmd_system.c
    shell_cmd_fs.c
    shell_cmd_tree.c
    shell_cmd_file.c
    shell_cmd_path.c)

if(CONFIG_ARCH_ARM64 AND CONFIG_DEVICE_TREE AND CONFIG_LIBC_FDT)
  target_sources(shell PRIVATE shell_cmd_dtinfo.c)
endif()
