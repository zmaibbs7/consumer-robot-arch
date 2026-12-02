# Shared C++17 compiler flags and strict warning baseline for V2 packages.

option(CBOT_ENABLE_ASAN "Enable AddressSanitizer/UBSan in Debug builds" OFF)

function(cbot_apply_compiler_options target_name)
  target_compile_features(${target_name} PUBLIC cxx_std_17)
  set_target_properties(${target_name} PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
  )

  if (MSVC)
    target_compile_options(${target_name} PRIVATE /W4 /WX)
  else()
    target_compile_options(${target_name} PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      -Werror
    )
    if (CBOT_ENABLE_ASAN)
      target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
    endif()
  endif()
endfunction()
