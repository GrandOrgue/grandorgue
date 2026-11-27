# Building GrandOrgue from sources
## Obtaining the source code
### With git
The simplest way of getting the source code is to use `git`.

1. Go to some directory where the GrandOrgue source subdirectory will be created
2. Clone the main GrandOrgue repository

    ```
    git clone --recurse-submodules https://github.com/GrandOrgue/grandorgue.git
    ```

The source code will be fetched in the GrandOrgue subdirectory of the current directory

### Manually
You can download the source code archive from GitHub

1. Download archive
    - For getting the last sources from `master` branch go to the [Download  ZIP](https://github.com/GrandOrgue/grandorgue/archive/refs/heads/master.zip) on GitHub
    - For getting sourcecode of a certain GrandOrgue release go to the [Releases page](https://github.com/GrandOrgue/grandorgue/releases), select the particular release, scroll down to `Assets` and download the ``Source code (zip)`` or ``Source code (tar.gz)``

2. Unpack this archive to some directory

3. Download external submodules
    1. `RtAudio`: Download [the source archive](https://github.com/thestk/rtaudio/archive/refs/heads/master.zip) and extract the contents of the ``rtaudio-master`` subdirectory from the archive to the ``submodules/RtAudio`` subdirectory of GrandOrgue source tree.
    2. `RtMidi`: Download [the source archive](https://github.com/thestk/rtmidi/archive/refs/heads/master.zip) and extract the contents of the ``rtmidi-master`` subdirectory from the archive to the ``submodules/RtMidi`` subdirectory of GrandOrgue source tree.
    3. `PortAudio`: Download [the source archive](https://github.com/PortAudio/portaudio/archive/refs/heads/master.zip) and extract the contents of the ``portaudio-master`` subdirectory from the archive to the ``submodules/PortAudio`` subdirectory of GrandOrgue source tree.
    4. `ZitaConvolver`: Download [the source archive](https://salsa.debian.org/multimedia-team/zita-convolver/-/archive/master/zita-convolver-master.zip) and extract the contents of the ``zita-convolver-master`` subdirectory from the archive to the ``submodules/ZitaConvolver`` subdirectory of GrandOrgue source tree.
    5. `MTS-ESP`: Download [the source archive](https://github.com/ODDSound/MTS-ESP/archive/refs/heads/main.zip) and extract the contents of the ``MTS-ESP-main`` subdirectory from the archive to the ``submodules/MTS-ESP`` subdirectory of GrandOrgue source tree. It is not needed when building with ``-DGO_USE_MTS_ESP=OFF``, which leaves out the MTS-ESP temperament and the loading of the MTS-ESP library at start.

## Building for Linux on Linux
1. Make sure that GrandOrgue source tree has been extracted to some subdirectory ``<GO source tree>``
2. Install required software
    - Manually
        1. Install gcc C++ compiler, make, cmake, imagemagick, pkg-config
        2. Install the development packages of wxWidgets, alsa (libasound), jack (libjack), fftw (fftw3), wavpack, yaml-cpp, zlib, libcurl, udev from your distribution.
        
            The exact name of packages differ from one distribution to another.
            For example, on any debian-based distribution (including Ubuntu,
            Mint and Raspberry Pi OS) they are libasound2-dev, libfftw3-dev,
            libjack-dev, libudev-dev, libwxgtk3.2-dev, libyaml-cpp-dev,
            zlib1g-dev, libcurl4-openssl-dev.
        3. Install docbook-xsl, xsltproc, zip, gettext and po4a (if present on your distribution).
    - Or run the prepared scripts for certain linux distributions by a sudoer user:
        - on Fedora run ``<GO source tree>/build-scripts/for-linux/prepare-fedora.sh``
        - on OpenSuse run ``<GO source tree>/build-scripts/for-linux/prepare-opensuse.sh``
        - on Debian 13+ or on Ubuntu 24.04+ run ``<GO source tree>/build-scripts/for-linux/prepare-debian-based.sh``
3. Build
    - Manually
        1. Create an empty build directory, eg:

            ```
            mkdir $HOME/gobuild
            ```

        2. Run cmake


            ```
            cd /home/user/gobuild
            cmake -DCMAKE_BUILD_TYPE=Release -G "Unix Makefiles" <GO source tree>
            ```

            Hint: For debugging a build, add the -DCMAKE_CXX_FLAGS=-g -DCMAKE_C_FLAGS=-g option to cmake.


        3. Run make


            ```
            make
            ```

        4. For making tar.gz, rpm and deb packages, run


            ```
            make package
            ```

        5. For making rpm source package, run

            ```
            cpack -G RPM --config ./CPackSourceConfig.cmake
            ```

    - Or run the prepared build script


        ```
        <GO source tree>/build-scripts/for-linux/build-on-linux.sh
        ```

        The built packages will appear in the build/linux subdirectory of current directory, the executables - in build/linux/bin

## Building for old processors

The ready-made packages and the default build require:

- x86_64: a CPU with AVX2 and the related extensions (x86-64-v3: Intel Haswell,
  2013, AMD Excavator, 2015, and newer). GrandOrgue checks it at start and exits
  with a message if the CPU is not suitable
- armhf: NEON and VFPv4 (Cortex-A7 and newer, for example Raspberry Pi 2 and
  newer; not Cortex-A8 and A9). GrandOrgue checks it at start and exits with a
  message if the CPU is not suitable
- aarch64 and macOS arm64: nothing special
- 32-bit x86: the default build has no special requirements

To build GrandOrgue for an older CPU, set two cmake variables:

- `GO_CPU_FLAGS` - a list of compiler options for the CPU separated by `;`.
  Empty means the compiler defaults
- `GO_CPU_REQUIRED` - a list of CPU features (x86_64: `avx2`, `sse3`, ...;
  armhf: `neon`, `vfpv3`, `vfpv4`) that are checked at start. Empty disables
  the check

Set the architecture options only with `GO_CPU_FLAGS`, not with `CMAKE_CXX_FLAGS`
or `CXXFLAGS`: they are added before `GO_CPU_FLAGS`, which overrides the
architecture options among them.

The message about an unsuitable processor is printed to stderr only. On Windows
the GUI application should be started from `cmd` with `2> log.txt` to see it.

The `build-scripts/*/build-on-*.sh` scripts pass the `GO_CMAKE_EXTRA_PRMS`
environment variable to `cmake`, for example:

```
GO_CMAKE_EXTRA_PRMS="-DGO_CPU_FLAGS=-march=x86-64;-msse3 -DGO_CPU_REQUIRED=" build-scripts/for-linux/build-on-linux.sh
```

On x86_64 the options start with `-march=x86-64`, because some compilers target
a newer architecture by default (for example, GCC on Ubuntu 26.04 targets
x86-64-v3), and `-msse3` alone does not lower it.

The start check is the only part of GrandOrgue that is compiled for the oldest
CPU of the architecture; everything else, including the core library and the
bundled libraries, is compiled with `GO_CPU_FLAGS`.

Examples of the parameters:

- Linux x86_64 and AppImage without AVX2:
  `-DGO_CPU_FLAGS=-march=x86-64;-msse3 -DGO_CPU_REQUIRED=` (without inner
  quotes in `GO_CMAKE_EXTRA_PRMS`)
- Linux 32-bit (built on a 32-bit system, not supported by CI):
  `-DGO_CPU_FLAGS=-msse3;-mfpmath=sse -DGO_CPU_REQUIRED=` (without inner quotes)
- armhf without NEON (`build-scripts/for-linux-armhf`): `-DGO_CPU_FLAGS=
  -DGO_CPU_REQUIRED=`
- armhf with NEON but without VFPv4, for example Cortex-A8 and A9:
  `-DGO_CPU_FLAGS=-mfpu=neon;-funsafe-math-optimizations -DGO_CPU_REQUIRED=neon`
- macOS Intel without AVX2 (for example, Mac Pro 2013, `build-scripts/for-osx`):
  `-DGO_CPU_FLAGS=-march=x86-64;-msse3 -DGO_CPU_REQUIRED=`
- Windows:
  `set GO_CMAKE_EXTRA_PRMS=-DGO_CPU_FLAGS=-march=x86-64;-msse3 -DGO_CPU_REQUIRED=`
  before running `build-on-windows.cmd`
- Manual cross-building for Windows: see the step "Build GO for windows" of
  "Cross-building for Windows on Linux" below

To keep the check at start on an old processor, set the features it must have,
for example `-DGO_CPU_REQUIRED=sse3`.

## Building AppImage for Linux on Linux (x86_64, without jack support)
1. Make sure that GrandOrgue source tree has been extracted to some subdirectory ``<GO source tree>``
2. Install required software
    - Manually
        1. Install gcc C++ compiler, make, cmake, imagemagick and the development packages of wxWidgets, pkg-config, fftw (fftw3), wavpack and alsa (libasound) from your distribution
        2. Install docbook-xsl, xsltproc, zip, gettext and po4a (if present on your distribution)
        3. Install patchelf, libgtk-3-dev and librsvg2-dev from your distribution (if you want to use linuxdeploy-plugin-gtk, otherwise you don't need them and can ignore all the plugin related commands below)
        4. Install linuxdeploy, linuxdeploy-plugin-gtk and appimagetool somewhere in path like /usr/local/bin
           (or $HOME/bin in which case the use of sudo below should be omitted and the patch changed accordingly)
           ```
           sudo wget -P /usr/local/bin https://raw.githubusercontent.com/linuxdeploy/linuxdeploy-plugin-gtk/master/linuxdeploy-plugin-gtk.sh
           sudo wget -P /usr/local/bin https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
           sudo wget -P /usr/local/bin https://github.com/AppImage/AppImageKit/releases/download/continuous/appimagetool-x86_64.AppImage

           sudo chmod +x /usr/local/bin/linuxdeploy-plugin-gtk.sh
           sudo chmod +x /usr/local/bin/linuxdeploy-x86_64.AppImage
           sudo chmod +x /usr/local/bin/appimagetool-x86_64.AppImage
           ```
    - Or run the prepared script by a sudoer user:
        - on Debian 13+ or on Ubuntu 24.04+ run ``<GO source tree>/build-scripts/for-appimage-x86_64/prepare-debian-based.sh``
3. Build
    - Manually
        1. Create an empty build directory, eg:

            ```
            mkdir $HOME/gobuild
            ```

        2. Run cmake

            ```
            cd /home/user/gobuild
            cmake -DCMAKE_INSTALL_PREFIX=/usr -DRTAUDIO_USE_JACK=OFF -DRTMIDI_USE_JACK=OFF -DGO_USE_JACK=OFF -DCMAKE_BUILD_TYPE=Release -G "Unix Makefiles" <GO source tree>
            ```

        3. Run make

            ```
            make
            ```

        4. For installing into AppDir

            ```
            make install DESTDIR=AppDir
            ```

        5. For initializing AppDir and building AppImage

            ```
            linuxdeploy-x86_64.AppImage --appdir AppDir --plugin gtk
            appimagetool-x86_64.AppImage --no-appstream AppDir grandorgue-<version_number>-<build_number>.x86_64.AppImage
            ```

            Note: On a local AppImage build you might get better results by omitting the linuxdeploy-plugin-gtk completely, and you can omit specifying the appimage output name like so

            ```
            linuxdeploy-x86_64.AppImage --appdir AppDir
            appimagetool-x86_64.AppImage --no-appstream AppDir
            ```
            
            The appimage will in any way appear in the build directory.

    - Or run the prepared build script

        ```
        <GO source tree>/build-scripts/for-appimage-x86_64/build-on-linux.sh
        ```

        The built appimage will appear in the build/appimage-x86_64 subdirectory of current directory

## Building for macOS on macOS

1. Prerequisites:
    1. A macOS version supported by Homebrew (the three latest major versions of macOS)
    2. Xcode or Command Line Tools for Xcode
    3. Homebrew

2. Extract the GO sources somewhere, eg: ~/documents/Projects/GrandOrgueDev/gosources using the Git method. The manual method may install the wrong version of an external submodule.

3. Install the required software by running (the commands in)
    ```
    <GO source tree>/build-scripts/for-osx/prepare-osx.sh
    ```

4. Build
    - Manually
        1. Create an empty build folder, eg: ~/documents/Projects/GrandOrgueDev/gobuild

        2. Change the working directory
            ```
            cd ~/documents/Projects/GrandOrgueDev/gobuild
            ```

        3. Run cmake:
            - on Apple silicon
                ```
                cmake -G "Unix Makefiles" -DDOCBOOK_DIR=/opt/homebrew/opt/docbook-xsl/docbook-xsl <GO source tree>
                ```
            - on Intel
                ```
                cmake -G "Unix Makefiles" -DDOCBOOK_DIR=/usr/local/opt/docbook-xsl/docbook-xsl <GO source tree>
                ```
            Hint: For debugging a build, add the ``-DCMAKE_CXX_FLAGS=-g -DCMAKE_C_FLAGS=-g`` option to `cmake`.

        4. Run make
            ```
            make
            ```

    - Automatically
        1. Create an empty build folder, eg: ~/documents/Projects/GrandOrgueDev/gobuild

        2. Change the working directory
            ```
            cd ~/documents/Projects/GrandOrgueDev/gobuild
            ```

        3. Run the prepared build script
            ```
            <GO source tree>/build-scripts/for-osx/build-on-osx.sh
            ```
            The built app will appear in the build/osx subdirectory of current directory.

## Building for Windows on Windows using MSYS2

This is the recommended way for Windows-only contributors to build GrandOrgue - it builds natively on Windows via the [MSYS2](https://www.msys2.org/) mingw-w64 toolchain in its UCRT64 environment, without needing a Linux machine for cross-compiling (see the next section for that alternative, still used for Linux-hosted CI/release builds).

1. Prerequisites:
    1. Windows 10/11, 64-bit.
    2. [MSYS2](https://www.msys2.org/) - `prepare-windows.cmd` (next step) installs it automatically if it isn't already present at `C:\msys64`; if it's installed somewhere else, set the `MSYS2_DIR` environment variable to that location first.
    3. (Optional) Visual Studio Build Tools with the "Desktop development with C++" workload, if you want split debug symbols (a separate `.pdb` file next to each executable/DLL). GrandOrgue itself is always compiled with the mingw-w64 gcc from MSYS2, not MSVC - Visual Studio is only used by `cv2pdb`, a small tool that converts the mingw debug info into the (proprietary) `.pdb` format. Without it, the build still succeeds, just without split `.pdb` files.

2. Install the build dependencies, from an elevated ("Run as administrator") `cmd.exe` prompt in the repo root:
    ```
    build-scripts\for-win64\prepare-windows.cmd
    ```
    This installs MSYS2 if needed, the required MSYS2 ucrt64 packages, and downloads the ASIO SDK, `vswhere`, and `cv2pdb`. Administrator rights are required because it may install MSYS2 itself and its packages.

    Optional keywords can be passed in any order, eg. `prepare-windows.cmd tests asan`:
    - `wxXY` (default: `auto`) - wxWidgets version. `auto` chooses the latest version available in the MSYS2 ucrt64 repository; pass a keyword like `wx34` to pin a version.
    - `tests` (default: `notests`) - also install `gcovr`, needed for generating code coverage reports.
    - `asan` (default: `noasan`) - accepted for parity with the Linux prepare scripts; [AddressSanitizer](https://github.com/google/sanitizers/wiki/AddressSanitizer) support is already bundled with the MSYS2 mingw-w64 gcc package, so nothing extra is installed.

3. Build, from a regular (non-elevated) `cmd.exe` prompt in the repo root:
    ```
    build-scripts\for-win64\build-on-windows.cmd
    ```
    The built packages (a `.zip` and an NSIS installer `.exe`) will appear in the `build\win64` subdirectory of the current directory.

    To build with AddressSanitizer enabled, pass `asan` as the 6th argument, eg. `build-on-windows.cmd "" "" "" "" OFF asan` (the earlier positional arguments - version, build version, source dir, package suffix, release flag - can be left empty to use their defaults).

## Cross-building for Windows on Linux (64-bit and 32-bit)

1. Install the mingw-w64 cross toolchain and all packages needed to build GO under Linux.
    - 64-bit: the UCRT toolchain with GCC 16 (Ubuntu 26.10 / Debian 14): the packages `g++-mingw-w64-ucrt64` and
      `gcc-mingw-w64-ucrt64`, see `build-scripts/for-win64/prepare-debian-based-mingw.sh`
    - 32-bit: the package `g++-mingw-w64-i686` (it uses msvcrt, there is no UCRT toolchain for 32-bit)
2. Prepare 4 directories:
    1. extract GO trunk sources to a directory (/gosrc)
    2. create empty install directory (/inst)
    3. create empty win build directory (/buildwin)
    4. create empty linux build directory (/buildlinux)


    In the following, I use the short path from above - normally you would put them somewhere under $HOME and use something like /home/user/GO/gosrc.

3. Install the libraries (wxWidgets and others) from the MSYS2 repositories. The tool `msys2dl` downloads them and converts to
   deb packages:

    - 64-bit:

        ```
        pipx install msys2dl==2.2.0
        source /gosrc/build-scripts/for-win64/msys2-packages.sh
        msys2dl make-deb --output ./msys2 --env ucrt64 --exclude mingw-w64-ucrt-x86_64-gcc-libs -- "${MSYS2_LIB_PACKAGES[@]}"
        sudo dpkg -i msys2/*.deb
        ```

        The libraries are installed to /ucrt64

        `msys2-packages.sh` chooses the wxWidgets version automatically (the latest one available in the MSYS2 ucrt64 repository); to pin it, pass a keyword like `wx34` as an argument, e.g. `source /gosrc/build-scripts/for-win64/msys2-packages.sh wx34`. It needs `wget` to query the MSYS2 package list.

    - 32-bit (the MSYS2 mingw32 repository has no wxWidgets 3.3, so 3.2 is used; jack2 is not installed, JACK is switched off
      at the step 6):

        ```
        msys2dl make-deb --output ./msys2-32 --env mingw32 -- curl-winssl fftw wavpack yaml-cpp wxwidgets3.2-msw
        sudo dpkg -i msys2-32/*.deb
        ```

        The libraries are installed to /mingw32

4. Build the tools for linux

    ```
    cd /buildlinux
    cmake -G "Unix Makefiles" /gosrc/src/build
    make
    ```

5. Create toolchain definition for windows

    - 64-bit, file /inst/toolchain64.def:

        ```
        # the name of the target operating system and processor
        SET(CMAKE_SYSTEM_NAME Windows)
        SET(CMAKE_SYSTEM_PROCESSOR x86_64)
        SET(MSYS 1)

         # which compilers to use for C and C++
        SET(CMAKE_C_COMPILER /usr/bin/x86_64-w64-mingw32ucrt-gcc)
        SET(CMAKE_CXX_COMPILER /usr/bin/x86_64-w64-mingw32ucrt-g++)
        SET(CMAKE_RC_COMPILER /usr/bin/x86_64-w64-mingw32ucrt-windres)

         # here is the target environment located
        SET(CMAKE_PREFIX_PATH /ucrt64)
        SET(CMAKE_LIBRARY_PATH /ucrt64/lib)

         # adjust the default behaviour of the FIND_XXX() commands:
         # search headers and libraries in the target environment, search
         # programs in the host environment
        set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
        set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
        set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
        ```

    - 32-bit, file /inst/toolchain32.def: the same, but with `SET(CMAKE_SYSTEM_PROCESSOR i686)`, the compilers
      `/usr/bin/i686-w64-mingw32-gcc`, `/usr/bin/i686-w64-mingw32-g++`, `/usr/bin/i686-w64-mingw32-windres`, and `/mingw32`,
      `/mingw32/lib` instead of `/ucrt64`, `/ucrt64/lib`.

        The 32-bit build is not supported by the build scripts and CI, and this recipe has not been tested. The MSYS2 packages
        for 32-bit are frozen but still available. The GCC version of the toolchain must match the GCC version that the MSYS2
        packages were built with (see the comment in `.github/workflows/build.yml`).

6. Build GO for windows

    ```
    sudo cp /gosrc/build-scripts/for-win64/cygpath /usr/local/bin/
    export PKG_CONFIG_PATH=/ucrt64/lib/pkgconfig
    export WX_CONFIG=/ucrt64/bin/wx-config
    cd /buildwin
    cmake -DCMAKE_TOOLCHAIN_FILE=/inst/toolchain64.def /gosrc -DCMAKE_INSTALL_PREFIX=/inst -DSTATIC=1 -DIMPORT_EXECUTABLES=/buildlinux/ImportExecutables.cmake -DRTAUDIO_USE_ASIO=OFF
    make
    ```

    `cygpath` is a stub that wx-config from MSYS2 requires.

    -DRTAUDIO_USE_ASIO=OFF turns building ASIO off - else you need to put the ASIO SDK into the sources

    - For 32-bit use `toolchain32.def`, `/mingw32` instead of `/ucrt64` in `PKG_CONFIG_PATH` and `WX_CONFIG`, and add
      `-DRTAUDIO_USE_JACK=OFF -DRTMIDI_USE_JACK=OFF -DGO_USE_JACK=OFF` (JACK is required if any of the three is on).
    - The build requires a CPU with AVX2 by default. To build for a CPU without AVX2 add
      `-DGO_CPU_FLAGS="-march=x86-64;-msse3" -DGO_CPU_REQUIRED=` (32-bit: `-DGO_CPU_FLAGS="-msse3;-mfpmath=sse" -DGO_CPU_REQUIRED=`), see
      "Building for old processors".

7. If you have installed NSIS too, run

    ```
    make package
    ```

    to create an installer

### Simplified cross-compiling for Windows on Linux

There are some ready-to use bash scripts that allow to build windows executables on linux.
Assume you have the GrandOrgue source extracted to GrandOrgue directory

1. Install the necessary software running a prepare-script by root or a sudoer-user
    - If you have OpenSuse, run


        ```
        GrandOrgue/build-scripts/for-win64/prepare-opensuse.sh
        ```

	- If you have Ubuntu 26.10+ or Debian 14+, run `GrandOrgue/build-scripts/for-win64/prepare-debian-based.sh`. On older releases, run it inside the `ubuntu:26.10` container as the CI does.

2. run build:

    ```
    GrandOrgue/build-scripts/for-win64/build-on-linux.sh
    ```

    Windows executables will appear in the build/win64 subdirectory of the current directory
