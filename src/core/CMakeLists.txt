# Copyright 2006 Milan Digital Audio LLC
# Copyright 2009-2026 GrandOrgue contributors (see AUTHORS)
# License GPL-2.0 or later (https://www.gnu.org/licenses/old-licenses/gpl-2.0.html).

include(UsewxWidgets)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/go_defs.h.in ${CMAKE_CURRENT_BINARY_DIR}/go_defs.h/go_defs.h)
include_directories(${WAVPACK_INCLUDE_DIRS})
include_directories(${ZLIB_INCLUDE_DIRS})
include_directories(${CMAKE_CURRENT_BINARY_DIR}/go_defs.h)
include_directories(${CMAKE_CURRENT_SOURCE_DIR})

include(${CMAKE_SOURCE_DIR}/cmake/CpuVariables.cmake)

if(GO_CPU_REQUIRED)
  # GrandOrgueCore is built with GO_CPU_FLAGS like the rest of GrandOrgue. Only
  # the generated go_check_cpu.cpp is compiled for the oldest CPU of the
  # architecture: it checks the CPU at start and must run on any CPU

  # Generates go_check_cpu.cpp: the check of the features of GO_CPU_REQUIRED
  set(GO_CPU_REQUIRED_CHECKS "")
  set(_is_cpuid_needed FALSE)
  foreach(_feature IN LISTS GO_CPU_REQUIRED)
    if(GO_IS_ARMHF)
      # neon -> HWCAP_NEON, vfpv4 -> HWCAP_VFPv4
      string(TOUPPER "${_feature}" _hwcap)
      string(REPLACE "VFPV" "VFPv" _hwcap "${_hwcap}")
      set(_condition "!(getauxval(AT_HWCAP) & HWCAP_${_hwcap})")
    elseif(_feature STREQUAL "f16c")
      # Apple clang 14 does not accept f16c in __builtin_cpu_supports
      set(_condition "!(go_cpu_ecx & (1u << 29))")
      set(_is_cpuid_needed TRUE)
    elseif(_feature STREQUAL "movbe")
      # Apple clang 14 does not accept movbe in __builtin_cpu_supports
      set(_condition "!(go_cpu_ecx & (1u << 22))")
      set(_is_cpuid_needed TRUE)
    else()
      set(_condition "!__builtin_cpu_supports(\"${_feature}\")")
    endif()
    string(APPEND GO_CPU_REQUIRED_CHECKS
      "  if (${_condition}) {\n"
      "    if (isSupported)\n"
      "      fputs(\"This GrandOrgue build requires a CPU with:\", stderr);\n"
      "    fputs(\" ${_feature}\", stderr);\n"
      "    isSupported = false;\n"
      "  }\n")
  endforeach()
  if(NOT GO_IS_ARMHF)
    if(_is_cpuid_needed)
      string(PREPEND GO_CPU_REQUIRED_CHECKS
        "  unsigned go_cpu_eax, go_cpu_ebx, go_cpu_ecx, go_cpu_edx;\n"
        "  __get_cpuid(1, &go_cpu_eax, &go_cpu_ebx, &go_cpu_ecx,\n"
        "    &go_cpu_edx);\n")
    endif()
    # needed in constructors that run before libgcc's own
    string(PREPEND GO_CPU_REQUIRED_CHECKS "  __builtin_cpu_init();\n")
  endif()
  configure_file(go_check_cpu.cpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/go_check_cpu.cpp @ONLY)

  # The check must run on any CPU, even if GO_CPU_FLAGS or the compiler default
  # target a newer one, so it is compiled for the generic x86_64 or for the
  # armhf baseline. The file flags are appended after the target options, so the
  # last architecture option wins
  if(GO_IS_X86_64)
    include(CheckCXXCompilerFlag)
    check_cxx_compiler_flag(-march=x86-64 GO_HAS_MARCH_X86_64)
    if(GO_HAS_MARCH_X86_64)
      # COMPILE_FLAGS instead of COMPILE_OPTIONS, which needs CMake 3.11
      set_source_files_properties(
        ${CMAKE_CURRENT_BINARY_DIR}/go_check_cpu.cpp
        PROPERTIES COMPILE_FLAGS -march=x86-64)
    endif()
  elseif(GO_IS_ARMHF)
    set_source_files_properties(
      ${CMAKE_CURRENT_BINARY_DIR}/go_check_cpu.cpp
      PROPERTIES COMPILE_FLAGS -mfpu=vfpv3-d16)
  endif()
endif()

set(src
archive/GOArchive.cpp
archive/GOArchiveCreator.cpp
archive/GOArchiveFile.cpp
archive/GOArchiveIndex.cpp
archive/GOArchiveEntryFile.cpp
archive/GOArchiveManager.cpp
archive/GOArchiveReader.cpp
archive/GOArchiveWriter.cpp
config/GOConfigEnum.cpp
config/GOConfigFileReader.cpp
config/GOConfigFileWriter.cpp
config/GOConfigReader.cpp
config/GOConfigReaderDB.cpp
config/GOConfigWriter.cpp
contrib/sha1.cpp
files/GOInvalidFile.cpp
files/GOStandardFile.cpp
files/GOStdFileName.cpp
settings/GOSetting.cpp
settings/GOSettingBool.cpp
settings/GOSettingDirectory.cpp
settings/GOSettingEnum.cpp
settings/GOSettingFile.cpp
settings/GOSettingFloat.cpp
settings/GOSettingStore.cpp
settings/GOSettingString.cpp
threading/GOCondition.cpp
threading/GOMutex.cpp
threading/GOMutexLocker.cpp
threading/GOThread.cpp
threading/threading_impl.cpp
GOCompress.cpp
GOCrashHandler.cpp
GOHash.cpp
GOLogicalColour.cpp
GOMemoryPool.cpp
GONameMap.cpp
GOOrgan.cpp
GOOrganList.cpp
GOSampleStatistic.cpp
GOStdPath.cpp
GOTimer.cpp
GOWave.cpp
GOWavPack.cpp
GOWavPackWriter.cpp
go_path.cpp
)
if(GO_CPU_REQUIRED)
  # The check must run before the other initializers of GrandOrgueCore. On ELF
  # and PE this is ensured by the constructor priority. On Mach-O the
  # priorities are not supported: the initializers run in the link order, so
  # the check object goes first
  set(src ${CMAKE_CURRENT_BINARY_DIR}/go_check_cpu.cpp ${src})
endif()

BUILD_LIBRARY(GrandOrgueCore ${src})
target_link_libraries(GrandOrgueCore ${wxWidgets_LIBRARIES} ${WAVPACK_LIBRARIES} ${ZLIB_LIBRARIES})
# GOCrashHandler takes stack traces with cpptrace. PUBLIC because everything
# linked against GrandOrgueCore gets the crash reporting as well
if(TARGET cpptrace::cpptrace)
  target_link_libraries(GrandOrgueCore cpptrace::cpptrace)
  target_compile_definitions(GrandOrgueCore PUBLIC GO_HAS_CPPTRACE)
endif()
link_directories(${wxWidgets_LIBRARY_DIRS} ${WAVPACK_LIBDIR} ${ZLIB_LIBDIR})
