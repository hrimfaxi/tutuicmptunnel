add_executable(test_addr_to_str test_addr_to_str.c ${CMAKE_SOURCE_DIR}/tuserver/common.c)
target_include_directories(test_addr_to_str PRIVATE ${CMAKE_SOURCE_DIR}/tuserver ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/tucrypto)
target_link_libraries(test_addr_to_str PRIVATE common pthread)
if(USE_TUCRYPTO)
  target_link_libraries(test_addr_to_str PRIVATE tucrypto)
endif()
if(USE_SODIUM)
  target_link_libraries(test_addr_to_str PRIVATE sodium_dep)
endif()
add_test(NAME addr_to_str COMMAND test_addr_to_str)

add_test(NAME sync_comment
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_sync_comment.sh ${CMAKE_SOURCE_DIR})

find_program(LUA_EXECUTABLE NAMES lua lua5.4 lua5.3 lua5.1 luajit)
if(LUA_EXECUTABLE)
  add_test(NAME sync_lua
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_sync_lua.sh ${LUA_EXECUTABLE} ${CMAKE_SOURCE_DIR}/contrib/scripts/sync_tutu_ip_smart.lua)
endif()

add_test(NAME no_default_secrets
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_no_default_secrets.sh ${CMAKE_SOURCE_DIR})

add_test(NAME systemd_units
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_systemd_units.sh ${CMAKE_SOURCE_DIR})

add_test(NAME find_sodium
  COMMAND ${CMAKE_COMMAND} -DREPO_ROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/tests/test_find_sodium.cmake)

add_test(NAME bpf_flag_stamp
  COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_bpf_flag_stamp.sh ${CMAKE_SOURCE_DIR})

add_test(NAME cmake_xdp_flag
  COMMAND ${CMAKE_COMMAND} -DREPO_ROOT=${CMAKE_SOURCE_DIR} -P ${CMAKE_SOURCE_DIR}/tests/test_cmake_xdp_flag.cmake)

if(TARGET tuctl_client)
  add_test(NAME client_script_too_large
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_client_script_limit.sh $<TARGET_FILE:tuctl_client>)
endif()

if(TARGET tuctl_server)
  add_test(NAME server_rl_options
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_server_rl_options.sh $<TARGET_FILE:tuctl_server>)
endif()

if(TARGET tuctl)
  add_test(NAME script_nested
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_script_nested.sh $<TARGET_FILE:tuctl>)
  add_test(NAME tuctl_ui
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_tuctl_ui.sh $<TARGET_FILE:tuctl>)
  add_test(NAME script_parser
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_script_parser.sh $<TARGET_FILE:tuctl>)

  set(uid_map_lexer_c  ${CMAKE_BINARY_DIR}/tuctl/uid_map_lexer.c)
  set(uid_map_parser_c ${CMAKE_BINARY_DIR}/tuctl/uid_map_parser.c)
  set_source_files_properties(${uid_map_lexer_c} ${uid_map_parser_c} PROPERTIES GENERATED TRUE)
  add_executable(test_uid_map test_uid_map.c
    ${CMAKE_SOURCE_DIR}/tuctl/uid_map.c
    ${uid_map_lexer_c}
    ${uid_map_parser_c})
  target_include_directories(test_uid_map PRIVATE
    ${CMAKE_SOURCE_DIR}/tuctl ${CMAKE_SOURCE_DIR}/common ${CMAKE_BINARY_DIR}/tuctl
    ${CMAKE_SOURCE_DIR}/bpf ${CMAKE_BINARY_DIR})
  target_link_libraries(test_uid_map PRIVATE common)
  add_dependencies(test_uid_map tuctl)
  add_test(NAME uid_map COMMAND test_uid_map)

  add_executable(test_dump_timestamp test_dump_timestamp.c)
  target_include_directories(test_dump_timestamp PRIVATE
    ${CMAKE_SOURCE_DIR}/tuctl ${CMAKE_SOURCE_DIR}/bpf ${CMAKE_BINARY_DIR})
  target_link_options(test_dump_timestamp PRIVATE -Wl,--wrap=localtime_r)
  add_dependencies(test_dump_timestamp build_bpf)
  add_test(NAME dump_timestamp COMMAND test_dump_timestamp)

  add_executable(test_client_del_result test_client_del_result.c)
  target_include_directories(test_client_del_result PRIVATE
    ${CMAKE_SOURCE_DIR}/tuctl ${CMAKE_SOURCE_DIR}/bpf ${CMAKE_BINARY_DIR})
  add_dependencies(test_client_del_result build_bpf)
  add_test(NAME client_del_result COMMAND test_client_del_result)

  add_test(NAME client_del_args
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_client_del_args.sh $<TARGET_FILE:tuctl>)

  add_test(NAME unload_unpins
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_unload_unpins.sh $<TARGET_FILE:tuctl>)

  add_executable(test_config_counters test_config_counters.c)
  target_include_directories(test_config_counters PRIVATE ${CMAKE_SOURCE_DIR}/common)
  add_test(NAME config_counters COMMAND test_config_counters)

  if(NOT USE_SYSTEM_LIBBPF_BPFTOOL)
    foreach(tuctl_test test_uid_map test_dump_timestamp test_client_del_result)
      target_include_directories(${tuctl_test} PRIVATE
        ${CMAKE_SOURCE_DIR}/libbpf/src/root/usr/include)
    endforeach()
  endif()
endif()

if(USE_TUCRYPTO AND NOT WIN32)
  add_executable(test_tucrypto_argon2 test_tucrypto_argon2.c)
  target_include_directories(test_tucrypto_argon2 PRIVATE ${CMAKE_SOURCE_DIR}/tucrypto)
  target_link_libraries(test_tucrypto_argon2 PRIVATE tucrypto)
  add_test(NAME tucrypto_argon2 COMMAND test_tucrypto_argon2)

  add_executable(test_tucrypto_random test_tucrypto_random.c)
  target_include_directories(test_tucrypto_random PRIVATE ${CMAKE_SOURCE_DIR}/tucrypto)
  target_link_libraries(test_tucrypto_random PRIVATE tucrypto)
  target_link_options(test_tucrypto_random PRIVATE -Wl,--wrap=get_random_bytes)
  add_test(NAME tucrypto_random COMMAND test_tucrypto_random)

  add_executable(test_tucrypto_memcmp test_tucrypto_memcmp.c)
  target_include_directories(test_tucrypto_memcmp PRIVATE ${CMAKE_SOURCE_DIR}/tucrypto)
  target_link_libraries(test_tucrypto_memcmp PRIVATE tucrypto)
  add_test(NAME tucrypto_memcmp COMMAND test_tucrypto_memcmp)

  add_executable(test_tucrypto_memzero test_tucrypto_memzero.c)
  target_include_directories(test_tucrypto_memzero PRIVATE ${CMAKE_SOURCE_DIR}/tucrypto)
  target_link_libraries(test_tucrypto_memzero PRIVATE tucrypto)
  add_test(NAME tucrypto_memzero COMMAND test_tucrypto_memzero)

  add_test(NAME tucrypto_no_main
    COMMAND bash ${CMAKE_SOURCE_DIR}/tests/test_tucrypto_no_main.sh $<TARGET_FILE:tucrypto>)
endif()

add_executable(test_tuparser test_tuparser.c)
target_include_directories(test_tuparser PRIVATE ${CMAKE_SOURCE_DIR}/common)
target_link_libraries(test_tuparser PRIVATE common)
add_test(NAME tuparser COMMAND test_tuparser)

add_executable(test_sudo_policy test_sudo_policy.c)
target_include_directories(test_sudo_policy PRIVATE ${CMAKE_SOURCE_DIR}/tuserver)
add_test(NAME sudo_policy COMMAND test_sudo_policy)

if(NOT WIN32)
  add_executable(test_command_runner test_command_runner.c ${CMAKE_SOURCE_DIR}/tuserver/command_runner.c)
  target_include_directories(test_command_runner PRIVATE ${CMAKE_SOURCE_DIR}/tuserver ${CMAKE_SOURCE_DIR}/common)
  target_link_libraries(test_command_runner PRIVATE common)
  add_test(NAME command_runner COMMAND test_command_runner)

  add_executable(test_read_script test_read_script.c)
  target_include_directories(test_read_script PRIVATE ${CMAKE_SOURCE_DIR}/common)
  target_link_libraries(test_read_script PRIVATE common)
  target_link_options(test_read_script PRIVATE -Wl,--wrap=fread)
  add_test(NAME read_script COMMAND test_read_script)
endif()

add_executable(test_token_bucket test_token_bucket.c ${CMAKE_SOURCE_DIR}/tuserver/ratelimiter.c)
target_include_directories(test_token_bucket PRIVATE
  ${CMAKE_SOURCE_DIR}/tuserver ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/tucrypto)
add_test(NAME token_bucket COMMAND test_token_bucket)

add_executable(test_replay_window test_replay_window.c ${CMAKE_SOURCE_DIR}/tuserver/common.c)
target_include_directories(test_replay_window PRIVATE ${CMAKE_SOURCE_DIR}/tuserver ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/tucrypto)
target_link_libraries(test_replay_window PRIVATE common pthread)
if(USE_TUCRYPTO)
  target_link_libraries(test_replay_window PRIVATE tucrypto)
endif()
if(USE_SODIUM)
  target_link_libraries(test_replay_window PRIVATE sodium_dep)
endif()
add_test(NAME replay_window COMMAND test_replay_window)

if(NOT WIN32)
  add_executable(test_pwhash_memlimit test_pwhash_memlimit.c ${CMAKE_SOURCE_DIR}/tuserver/common.c)
  target_include_directories(test_pwhash_memlimit PRIVATE ${CMAKE_SOURCE_DIR}/tuserver ${CMAKE_SOURCE_DIR}/common ${CMAKE_SOURCE_DIR}/tucrypto)
  target_link_libraries(test_pwhash_memlimit PRIVATE common pthread)
  if(USE_TUCRYPTO)
    target_link_libraries(test_pwhash_memlimit PRIVATE tucrypto)
  endif()
  if(USE_SODIUM)
    target_link_libraries(test_pwhash_memlimit PRIVATE sodium_dep)
  endif()
  add_test(NAME pwhash_memlimit COMMAND test_pwhash_memlimit)
endif()

# vim: set sw=2 ts=2 expandtab:
