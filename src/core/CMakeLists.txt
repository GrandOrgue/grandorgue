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

# GrandOrgueCore must be compiled without GO_CPU_FLAGS (do not include
# AddCpuOptions.cmake here): go_check_cpu.cpp checks the CPU at start and must
# run on any CPU

# Generates go_check_cpu.cpp: the check of the features of GO_CPU_REQUIRED
set(GO_CPU_REQUIRED_CHECKS "")
foreach(_feature IN LISTS GO_CPU_REQUIRED)
  string(APPEND GO_CPU_REQUIRED_CHECKS
    "  if (!__builtin_cpu_supports(\"${_feature}\")) {\n"
    "    if (isSupported)\n"
    "      fputs(\"This GrandOrgue build requires a CPU with:\", stderr);\n"
    "    fputs(\" ${_feature}\", stderr);\n"
    "    isSupported = false;\n"
    "  }\n")
endforeach()
if(GO_CPU_REQUIRED)
  # needed in constructors that run before libgcc's own
  string(PREPEND GO_CPU_REQUIRED_CHECKS "  __builtin_cpu_init();\n")
endif()
configure_file(go_check_cpu.cpp.in
  ${CMAKE_CURRENT_BINARY_DIR}/go_check_cpu.cpp @ONLY)

# The start check must run on any x86_64 CPU, even if the compiler targets a
# newer baseline by default (for example on Ubuntu 26.04), so it is compiled
# for the generic x86_64
if(GO_IS_X86_64)
  include(CheckCXXCompilerFlag)
  check_cxx_compiler_flag(-march=x86-64 GO_HAS_MARCH_X86_64)
  if(GO_HAS_MARCH_X86_64)
    # COMPILE_FLAGS instead of COMPILE_OPTIONS, which needs CMake 3.11
    set_source_files_properties(
      ${CMAKE_CURRENT_BINARY_DIR}/go_check_cpu.cpp
      PROPERTIES COMPILE_FLAGS -march=x86-64)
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
${CMAKE_CURRENT_BINARY_DIR}/go_check_cpu.cpp
)

BUILD_LIBRARY(GrandOrgueCore ${src})
target_link_libraries(GrandOrgueCore ${wxWidgets_LIBRARIES} ${WAVPACK_LIBRARIES} ${ZLIB_LIBRARIES})
# GOCrashHandler takes stack traces with cpptrace. PUBLIC because everything
# linked against GrandOrgueCore gets the crash reporting as well
if(TARGET cpptrace::cpptrace)
  target_link_libraries(GrandOrgueCore cpptrace::cpptrace)
  target_compile_definitions(GrandOrgueCore PUBLIC GO_HAS_CPPTRACE)
endif()
link_directories(${wxWidgets_LIBRARY_DIRS} ${WAVPACK_LIBDIR} ${ZLIB_LIBDIR})
