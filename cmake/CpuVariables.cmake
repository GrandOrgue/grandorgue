# Copyright 2006 Milan Digital Audio LLC
# Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
# License GPL-2.0 or later
# (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).

# Baseline instruction set of the build.
# See "Building for old processors" in BUILD.md for how to change it.
#
# The branch is chosen by both CMAKE_SYSTEM_PROCESSOR and the pointer size of
# the target compiler: when building natively, CMAKE_SYSTEM_PROCESSOR comes from
# uname -m (the kernel), so a 32-bit userland on a 64-bit kernel reports
# aarch64 or x86_64. CMAKE_SIZEOF_VOID_P is always defined by the target
# compiler, also when cross-compiling.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$"
    AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(GO_IS_X86_64 TRUE)
else()
  set(GO_IS_X86_64 FALSE)
endif()

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm|aarch64)"
    AND CMAKE_SIZEOF_VOID_P EQUAL 4)
  set(GO_IS_ARMHF TRUE)
else()
  set(GO_IS_ARMHF FALSE)
endif()

if(GO_IS_X86_64)
  set(_default_cpu_flags "-march=x86-64-v3")
  set(_default_cpu_required "avx2;fma;bmi;bmi2;f16c;movbe")
elseif(GO_IS_ARMHF)
  # NEON is off by default on armhf, and without -funsafe-math-optimizations
  # gcc does not vectorize float code on ARMv7. VFPv4 (fused multiply-add) is
  # absent on Cortex-A8 and A9, which have NEON
  set(_default_cpu_flags "-mfpu=neon-vfpv4;-funsafe-math-optimizations")
  set(_default_cpu_required "neon;vfpv4")
else()
  set(_default_cpu_flags "")
  set(_default_cpu_required "")
endif()

# A CMake list of compiler options. Empty means the compiler default
set(GO_CPU_FLAGS "${_default_cpu_flags}" CACHE STRING
  "CPU-specific compiler options (a CMake list)")
# A CMake list of CPU features checked at start (x86_64: names of
# __builtin_cpu_supports, armhf: neon, vfpv3, vfpv4 and other HWCAP_ names).
# Empty means no check
set(GO_CPU_REQUIRED "${_default_cpu_required}" CACHE STRING
  "CPU features (a CMake list) checked at start")
