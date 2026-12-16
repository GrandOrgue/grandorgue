#!/bin/bash

# Helpers for choosing the wxWidgets version, shared between the Linux and the
# Windows build scripts.

# Converts a wx version keyword to the version it denotes.
#
# $1 - wxXY keyword, e.g. wx30, wx32, wx34 or wx310
# Prints the X.Y version on success, returns 1 on an invalid keyword.
wx_keyword_to_version() {
  local keyword=$1
  local digits=${keyword#wx}

  if [[ ! "$digits" =~ ^[0-9][0-9]+$ ]]; then
    return 1
  fi

  echo "${digits:0:1}.${digits:1}"
}

# Prints the greatest version among the lines read from stdin.
wx_select_latest_version() {
  sort -V | tail -n 1
}

# Prints the value of the line with the greatest version. Every input line
# has the form <version><tab><value>.
wx_select_latest_entry() {
  sort -V -k1,1 | tail -n 1 | cut -f2
}
