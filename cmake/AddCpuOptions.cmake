# Copyright 2006 Milan Digital Audio LLC
# Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
# License GPL-2.0 or later
# (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).

include(${CMAKE_SOURCE_DIR}/cmake/CpuVariables.cmake)
include(CheckCXXCompilerFlag)

# GO_CPU_FLAGS is mandatory: a flag the compiler rejects must not be silently
# dropped, otherwise the build would miss the baseline that GO_CPU_REQUIRED
# checks at start.
# When cross-compiling, the flags are checked with the target compiler
# (CMAKE_CXX_COMPILER), not with the host one.
foreach(_cpu_flag IN LISTS GO_CPU_FLAGS)
  string(MAKE_C_IDENTIFIER "GO_CPU_FLAG_${_cpu_flag}" _cpu_flag_var)
  check_cxx_compiler_flag("${_cpu_flag}" ${_cpu_flag_var})
  if(NOT ${_cpu_flag_var})
    message(FATAL_ERROR "The compiler does not support ${_cpu_flag}. "
      "Set GO_CPU_FLAGS to options it supports, see \"Building for old processors\" in BUILD.md")
  endif()
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:${_cpu_flag}>")
endforeach()

# Optional: used if the compiler supports it
check_cxx_compiler_flag(-mstackrealign GO_HAS_MSTACKREALIGN)
if(GO_HAS_MSTACKREALIGN)
  add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-mstackrealign>")
endif()

# Debug on x86_64 only. Intel CPUs from Skylake to Comet Lake (JCC erratum)
# execute loops slower when a jump crosses or ends at a 32-byte boundary, so
# the speed of a Debug build depends on where the compiler happened to place
# the code. The assembler pads such jumps. Optional: used if supported
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  check_cxx_compiler_flag(-Wa,-mbranches-within-32B-boundaries
    GO_HAS_JCC_PADDING)
  if(GO_HAS_JCC_PADDING)
    add_compile_options("$<$<AND:$<CONFIG:Debug>,$<COMPILE_LANGUAGE:CXX>>:\
-Wa,-mbranches-within-32B-boundaries>")
  endif()
endif()
