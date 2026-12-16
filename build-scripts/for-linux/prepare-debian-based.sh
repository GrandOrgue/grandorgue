#!/bin/bash

# $1 - wxWidgets package version: empty - autoselect, wx30 - libwxgtk3.0-gtk3-dev or wx32 - libwxgtk3.2-dev
# $2 - target architecture: ex arm64, amd64, armhf

set -e

DIR=`dirname $0`
APT_GET_RETRY=$(readlink -f "$DIR/../apt-get-retry.sh")

. $DIR/prepare-parse-prms.bash
. "$DIR/../wx-version.bash"

CURRENT_ARCH=$(dpkg --print-architecture)
if [[ "$TARGET_CPU" == "auto" ]]; then
  TARGET_ARCH=$CURRENT_ARCH
else
  TARGET_ARCH=$TARGET_CPU
fi

# calculate wx package name
if [[ "$WX_VER" == "auto" ]]; then
  $APT_GET_RETRY update
  # search for the latest available version of libwxgtk
  WX_PKG_NAME=$(
    apt-cache pkgnames libwxgtk \
      | grep -e 'libwxgtk3\.0-gtk3-dev\|libwxgtk[0-9]\.[0-9]*-dev' \
      | while read -r wx_pkg; do
          case "$wx_pkg" in
          libwxgtk3.0-gtk3-dev) wx_version=3.0 ;;
          *) wx_version=${wx_pkg#libwxgtk}; wx_version=${wx_version%-dev} ;;
          esac
          printf '%s\t%s\n' "$wx_version" "$wx_pkg"
        done \
      | wx_select_latest_entry
    )
  if [[ -z "$WX_PKG_NAME" ]]; then
    echo >&2 "No libwxgtk*-dev package available for this linux distribution"
    return 1 2>/dev/null || exit 1
  fi
else
  WX_VERSION=$(wx_keyword_to_version "$WX_VER")
  if [[ "$WX_VERSION" == "3.0" ]]; then
    WX_PKG_NAME=libwxgtk3.0-gtk3-dev
  else
    WX_PKG_NAME=libwxgtk$WX_VERSION-dev
  fi
fi

echo "wx package: $WX_PKG_NAME"

OS_DISTR=$(awk -F= '$1=="ID" {print $2;}' /etc/os-release)
[[ "$OS_DISTR" == "ubuntu" ]] && $DIR/prepare-ubuntu-wx-repo.bash $WX_PKG_NAME

if [[ "$TARGET_ARCH" == "$CURRENT_ARCH" ]]; then
  GCC_SUFFIX=""
  $APT_GET_RETRY update
else
  sudo dpkg --add-architecture "$TARGET_ARCH"

  # ubuntu has different urls for different architectures
  [[ "$OS_DISTR" == "ubuntu" ]] && $DIR/prepare-ubuntu-multiarch-repos.sh
  $APT_GET_RETRY update

  # remove an odd version of packages that prevents installing same packages for foreign arch
  $DIR/prepare-debian-based-align-libs.sh $TARGET_ARCH

  $APT_GET_RETRY install -y dpkg-dev
  GCC_SUFFIX=-$(dpkg-architecture -A $TARGET_ARCH -q DEB_TARGET_MULTIARCH)
fi

# it is necessary for future installing wx
$APT_GET_RETRY install -y \
  libcups2:$TARGET_ARCH

OPTIONAL_PKGS=""
[[ "$INSTALL_TESTS" == "tests" ]] && OPTIONAL_PKGS="$OPTIONAL_PKGS gcovr"
# libasan.a (static) is included in the gcc package, no extra install needed for ASAN

$APT_GET_RETRY install -y \
  cmake \
  docbook-xsl \
  dpkg-dev \
  file \
  gettext \
  imagemagick \
  librsvg2-bin \
  pkg-config \
  po4a \
  rpm \
  wget \
  xsltproc \
  g++$GCC_SUFFIX \
  libasound2-dev:$TARGET_ARCH \
  libfftw3-dev:$TARGET_ARCH \
  libjack-dev:$TARGET_ARCH \
  libudev-dev:$TARGET_ARCH \
  libwavpack-dev:$TARGET_ARCH \
  ${WX_PKG_NAME}:$TARGET_ARCH \
  libyaml-cpp-dev:$TARGET_ARCH \
  zlib1g-dev:$TARGET_ARCH \
  libzstd-dev:$TARGET_ARCH \
  libcurl4-openssl-dev:$TARGET_ARCH \
  $OPTIONAL_PKGS

# download and install additional packages

mkdir -p deb
pushd deb

wget \
  https://github.com/GrandOrgue/YamlCppAdd/releases/download/0.6.2-5.go/libyaml-cpp-static_0.6.2-5.go_all.deb

$APT_GET_RETRY install -y \
  ./libyaml-cpp-static_0.6.2-5.go_all.deb
popd

# old linux versions have libgcc1 instead of libgcc-s1
# prevent generating dependencies on libgcc-s1
if [ -f /var/lib/dpkg/info/libgcc-s1:$TARGET_ARCH.symbols ]; then
  sudo sh -c "echo \"libgcc_s 1 libgcc1 (>= 1:3.0)\" >>/etc/dpkg/shlibs.override"
  # overriding does not work while the symbol file exists
  sudo mv /var/lib/dpkg/info/libgcc-s1:$TARGET_ARCH.symbols /var/lib/dpkg/info/libgcc-s1:$TARGET_ARCH.symbols.old
fi

# some ppas for wxWidgets give very high dependency version that prevents
# installing on other systems. Remove the version
if dpkg -s libwxgtk3.2-dev 2>/dev/null && ! grep -q libwx /etc/dpkg/shlibs.override; then
  cut -d " " -f 1-3 /var/lib/dpkg/info/libwx*3.2*.shlibs | sudo sh -c "cat >>/etc/dpkg/shlibs.override"
fi

# Use pipewire-jack as alternative for libjack so the package installs on both
# old Ubuntu (libjack-jackd2-0) and new Ubuntu with PipeWire (pipewire-jack)
if ! grep -q libjack /etc/dpkg/shlibs.override; then
  echo "libjack 0 pipewire-jack | libjack-jackd2-0 | libjack0" \
    | sudo sh -c "cat >>/etc/dpkg/shlibs.override"
fi
