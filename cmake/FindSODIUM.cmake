find_path(SODIUM_INCLUDE_DIR sodium.h PATH_SUFFIXES sodium)
find_library(SODIUM_LIBRARY sodium)

set(SODIUM_VERSION "")
if(SODIUM_INCLUDE_DIR)
  foreach(_sodium_ver_hdr
    "${SODIUM_INCLUDE_DIR}/sodium/version.h"
    "${SODIUM_INCLUDE_DIR}/version.h")
    if(EXISTS "${_sodium_ver_hdr}")
      file(STRINGS "${_sodium_ver_hdr}" _sodium_ver_line
        REGEX "^#define[ \t]+SODIUM_VERSION_STRING[ \t]+\"[^\"]+\"")
      if(_sodium_ver_line MATCHES "\"([0-9]+\\.[0-9]+(\\.[0-9]+)?)")
        set(SODIUM_VERSION "${CMAKE_MATCH_1}")
      endif()
      break()
    endif()
  endforeach()
  unset(_sodium_ver_hdr)
  unset(_sodium_ver_line)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(
  SODIUM
  REQUIRED_VARS SODIUM_INCLUDE_DIR SODIUM_LIBRARY
  VERSION_VAR SODIUM_VERSION
  FAIL_MESSAGE "Could not find libsodium."
)
