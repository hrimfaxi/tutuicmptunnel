if(NOT DEFINED REPO_ROOT)
  message(FATAL_ERROR "REPO_ROOT must be set")
endif()

string(RANDOM LENGTH 8 _rand)
set(_tmp_root "/tmp/test_cmake_xdp_flag_${_rand}")
file(MAKE_DIRECTORY "${_tmp_root}")

# 测试各种 CMake 合法布尔写法：传给 build_bpf 的 make 参数必须是归一后的 1/0，
# 且与 userspace (tuctl) 编译宏 -DENABLE_XDP_INGRESS 的开关保持一致。
function(check_case value expected_make expected_user)
  set(_bin "${_tmp_root}/${value}")
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${REPO_ROOT}" -B "${_bin}"
            -DCMAKE_BUILD_TYPE=Release -DUSE_SYSTEM_LIBBPF_BPFTOOL=ON
            -DENABLE_XDP_INGRESS=${value}
    RESULT_VARIABLE _rc
    OUTPUT_QUIET
    ERROR_VARIABLE _err
  )
  if(NOT _rc EQUAL 0)
    file(REMOVE_RECURSE "${_tmp_root}")
    message(FATAL_ERROR "cmake configure failed for ENABLE_XDP_INGRESS=${value}: ${_err}")
  endif()

  file(READ "${_bin}/CMakeFiles/build_bpf.dir/build.make" _build_mk)
  string(REGEX MATCH "ENABLE_XDP_INGRESS=([01]) BPF_CPU_VERSION" _m "${_build_mk}")
  if(NOT CMAKE_MATCH_1 STREQUAL "${expected_make}")
    file(REMOVE_RECURSE "${_tmp_root}")
    message(FATAL_ERROR "ENABLE_XDP_INGRESS=${value}: expected make var ${expected_make}, got '${CMAKE_MATCH_1}'")
  endif()

  file(READ "${_bin}/tuctl/CMakeFiles/tuctl.dir/flags.make" _flags_mk)
  if(_flags_mk MATCHES "-DENABLE_XDP_INGRESS=1")
    set(_user_on 1)
  else()
    set(_user_on 0)
  endif()
  if(NOT "${_user_on}" STREQUAL "${expected_user}")
    file(REMOVE_RECURSE "${_tmp_root}")
    message(FATAL_ERROR "ENABLE_XDP_INGRESS=${value}: expected userspace macro ${expected_user}, got ${_user_on}")
  endif()
endfunction()

check_case("ON"   "1" "1")
check_case("1"    "1" "1")
check_case("TRUE" "1" "1")
check_case("on"   "1" "1")
check_case("YES"  "1" "1")
check_case("OFF"  "0" "0")
check_case("0"    "0" "0")

file(REMOVE_RECURSE "${_tmp_root}")
message(STATUS "ok")
