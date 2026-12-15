# Computes the names (without the mingw-w64-ucrt-x86_64- prefix) of the MSYS2
# mingw-w64 library packages GrandOrgue links against on Windows, into the
# MSYS2_LIB_PACKAGES array. Shared between prepare-debian-based.sh (fetched via
# msys2dl and converted to .deb, for ABI compatibility with the cross-compiling
# mingw toolchain) and prepare-msys2.sh (installed directly via pacman for a
# native build), so both stay in sync.
#
# $1 - wx version: auto (default) or a wxXY keyword, e.g. wx34. auto chooses
#      the latest wxWidgets version available in the MSYS2 ucrt64 repository.

MSYS2_LIB_PACKAGES=(curl-winssl fftw jack2 wavpack yaml-cpp)
MSYS2_WX_API_URL="https://packages.msys2.org/api/search?query=wxwidgets"

. "$(dirname "${BASH_SOURCE[0]}")/../wx-version.bash"

# Prints the MSYS2 name (without the mingw-w64-ucrt-x86_64- prefix) of the
# wxWidgets package to install.
#
# $1 - wx version: auto or a wxXY keyword
msys2_wx_package() {
  local wx_ver=${1:-auto}
  local version

  if [[ "$wx_ver" == "auto" ]]; then
    version=$(
      wget -qO- "$MSYS2_WX_API_URL" \
        | sed -e 's/},{/}\n{/g' \
        | grep '"name": *"mingw-w64-wxwidgets' \
        | grep '"ucrt64"' \
        | sed -e 's/.*"name": *"mingw-w64-wxwidgets\([0-9][0-9.]*\)".*/\1/' \
        | wx_select_latest_version
    )
    if [[ -z "$version" ]]; then
      echo "No wxWidgets package available in the MSYS2 ucrt64 repository" >&2
      return 1
    fi
  else
    version=$(wx_keyword_to_version "$wx_ver") || {
      echo "Unknown wx version $wx_ver: use auto or wxXY, e.g. wx34" >&2
      return 1
    }
  fi

  echo "wxwidgets$version-msw"
}

MSYS2_WX_PACKAGE=$(msys2_wx_package "${1:-auto}") || return 1
MSYS2_LIB_PACKAGES+=("$MSYS2_WX_PACKAGE")
