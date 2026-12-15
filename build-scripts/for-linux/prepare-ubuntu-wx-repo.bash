#!/bin/bash

# add an ppa repository for wxWidgets

# $1 - wx package name

set -e

DIR=`dirname $0`
APT_GET_RETRY=$(readlink -f "$DIR/../apt-get-retry.sh")

WX_PACKAGE_NAME=$1

$APT_GET_RETRY update
if ! apt-cache show $WX_PACKAGE_NAME 2>/dev/null; then
  # the wx package is not found
  if [[ "$WX_PACKAGE_NAME" == "libwxgtk3.2-dev" ]]; then
    $APT_GET_RETRY install -y software-properties-common
    echo "" | sudo DEBIAN_FRONTEND=noninteractive add-apt-repository ppa:sjr/wx32
  fi
fi
