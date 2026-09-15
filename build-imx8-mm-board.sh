#!/bin/bash

# Board-agnostic build script. Typically only called directly by kokoro.
#
# For local development, you probably want one of the wrappers:
#   * build-imx8-mm-scooter.sh
#   * build-imx8-mm-moonrock.sh

# This script requires that the SOUNDBAR_BOARD variable be
# set before calling.
#
# Example:
#   $ SOUNDBAR_BOARD=scooter ./build-imx8-mm-board.sh

# By default, fail on any error.
set -euo pipefail

# Kokoro runs this script from a few directories up.
SRC_DIR=$(dirname "$(realpath "$0")")
cd "${SRC_DIR}"

source ./imx8-mm-build-funcs.sh

debugging

# This crazy ${varname+x} construction is a wacky test see if the variable
# has been set.
if [[ -z "${SOUNDBAR_BOARD+x}" ]]; then
  echo "This script requires that the SOUNDBAR_BOARD variable be "
  echo "set before calling."
  exit 1
fi

fetch_tools
build_imx8mm "${SOUNDBAR_BOARD}"
build_stage3_fits "${SOUNDBAR_BOARD}"
add_fit_dtb_to_bin
expose_artifacts "${SOUNDBAR_BOARD}"

