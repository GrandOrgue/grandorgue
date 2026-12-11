#!/bin/bash

# Runs apt-get, retrying on transient repository failures: a package with an
# unexpected size, a temporary 404, or a mirrored index not yet updated.
# Between attempts the package lists are refreshed and the process pauses.
#
# update is run with --error-on=any (apt 2.1.16 or newer; Ubuntu 22.04 has
# apt 2.4): without it apt-get update may exit successfully even when some
# index files failed to download, and the failure would never reach the retry
# loop.

# $@ - apt-get arguments, e.g. install -y cmake

set -e

N_ATTEMPTS=3
PAUSE_SECONDS=30

if [ "$(id -u)" = "0" ] || ! command -v sudo >/dev/null 2>&1; then
	SUDO=
else
	SUDO=sudo
fi

APT_GET_ARGS=("$@")
if [ "${1:-}" = "update" ]; then
	APT_GET_ARGS+=(--error-on=any)
fi

attemptN=1
while true; do
	if $SUDO env DEBIAN_FRONTEND=noninteractive \
		apt-get -o Acquire::Retries=5 "${APT_GET_ARGS[@]}"; then
		break
	elif [ "$attemptN" -ge "$N_ATTEMPTS" ]; then
		echo >&2 "apt-get $* failed after $N_ATTEMPTS attempts"
		exit 1
	else
		echo >&2 "apt-get $* failed (attempt $attemptN of $N_ATTEMPTS), retrying"
		$SUDO apt-get -o Acquire::Retries=5 update --error-on=any || true
		sleep "$PAUSE_SECONDS"
		attemptN=$((attemptN + 1))
	fi
done
