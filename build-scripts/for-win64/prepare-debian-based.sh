#!/bin/bash

# $1 - wx version: empty or auto chooses the latest version available in the
#      MSYS2 ucrt64 repository; wxXY pins a version, e.g. wx34

set -e

BASE_DIR=$(dirname "$0")
WX_VER=$1
APT_GET_RETRY=$(readlink -f "$BASE_DIR/../apt-get-retry.sh")

case "${WX_VER:-auto}" in
auto | wx[0-9][0-9]*) ;;
*)
  echo "Unsupported wx version $WX_VER: use auto or wxXY, e.g. wx34" >&2
  exit 1
  ;;
esac

sudo dpkg --add-architecture i386
$APT_GET_RETRY update

# remove an odd version of packages that prevents installing wine32
$BASE_DIR/../for-linux/prepare-debian-based-align-libs.sh $TARGET_ARCH i386

$APT_GET_RETRY install -y wget

$BASE_DIR/prepare-debian-based-mingw.sh

# install dependencies for wine32
$APT_GET_RETRY install -y \
  libgcc-s1:i386 libstdc++6:i386

$APT_GET_RETRY install -y \
  wget unzip cmake g++ pkg-config nsis \
  docbook-xsl xsltproc gettext po4a imagemagick zip \
  wine32 winbind pipx gnupg

if ! command -v msys2dl &> /dev/null; then
  # Install a tool to download pre-compiled libraries from msys2 repositories
  sudo PIPX_HOME=/opt/pipx PIPX_BIN_DIR=/usr/local/bin \
    pipx install msys2dl==2.2.0
fi

if ! command -v cygpath &> /dev/null; then
  # Install the script that does nothing useful but is required by wx-config from MSYS2
  sudo mkdir -p /usr/local/bin
  sudo cp "$BASE_DIR"/cygpath /usr/local/bin/cygpath
fi

mkdir -p deb
pushd deb

# MSYS2 packages are built against newer libstdc++.
# It will be downloaded as a dependency for the packages below.
source "$BASE_DIR/msys2-packages.sh" "${WX_VER:-auto}"
PACKAGES_FROM_MSYS2=("${MSYS2_LIB_PACKAGES[@]}")
DEB_PACKAGES_FROM_MSYS2=("${PACKAGES_FROM_MSYS2[@]/%/-msys2-ucrt64}")
if ! dpkg -l "${DEB_PACKAGES_FROM_MSYS2[@]}" &>/dev/null; then
  # Download packages from MSYS2 repositories and convert them to .deb.
  rm -rf ./msys2
  mkdir msys2
  # Exclude gcc-libs: it is an empty transitional metapackage pulled in
  # transitively (e.g. via readline->termcap), and msys2dl treats its
  # versioned CONFLICTS (e.g. "gcc-libs<16.2.0-4", declared by the
  # libgcc/libstdc++/libatomic/libgomp/libquadmath split) as unconditional,
  # so it reports a conflict even though the installed gcc-libs is the
  # newer, compatible version. Excluding it is safe since it carries no
  # files of its own.
  # msys2dl downloads its package database only if it is missing, so a stale
  # cached database may not know the wxWidgets version chosen above.
  rm -rf "${MSYS2DL_HOME:-$HOME/.local/share/msys2dl}/db"
  msys2dl make-deb --output ./msys2 --env ucrt64 --exclude mingw-w64-ucrt-x86_64-gcc-libs -- "${PACKAGES_FROM_MSYS2[@]}"
  sudo dpkg -i msys2/*.deb
fi

popd

# download and install ASIO sdk
$BASE_DIR/download-asio-sdk.sh

# download VC for wine
if [ ! -d /usr/local/share/wine/msvc ]; then
	DL_DIR=`mktemp -d -t vc.XXX`
	wget -O $DL_DIR/VC2019.zip https://github.com/GrandOrgue/DockerMsvcCpp/releases/download/0.1/VC2019.zip
	sudo mkdir -p /usr/local/share/wine/msvc.tmp
	sudo rm -rf /usr/local/share/wine/msvc.tmp/*
	sudo unzip -d /usr/local/share/wine/msvc.tmp $DL_DIR/VC2019.zip
	rm -rf $DL_DIR
	sudo mv /usr/local/share/wine/msvc.tmp /usr/local/share/wine/msvc
fi

# download cv2pdb
$BASE_DIR/download-cv2pdb.sh /usr/local/share/wine/cv2pdb
