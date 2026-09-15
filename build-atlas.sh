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



export SOUNDBAR_BOARD=moonrock

#################################
# Build an imx8mm-based soundbar.
# Arguments:
#   Board name
#################################
function build_imx8mm() {
  echo "------------------- build_imx8mm"
  local board="$1"
  export ARCH=arm
  export CROSS_COMPILE=aarch64-linux-gnu-

  make mrproper
  make "imx8mm_${board}_defconfig"
  make -j 24

  export BUILD_OUTPUT_DIR="build-${board}"
  export INTERMEDIATES_DIR="intermediates-${board}"
  export IMX_MKIMAGE_UNPAK="${INTERMEDIATES_DIR}/imx-mkimage"
  export IMX_MKIMAGE_DEST="${IMX_MKIMAGE_UNPAK}/iMX8M"

  for dir in "${BUILD_OUTPUT_DIR}" "${INTERMEDIATES_DIR}"; do
    if [[ -e "${dir}" ]]; then
      rm -r  "${dir}"
    fi
    mkdir -p "${dir}"
  done

  cp -r tools-imx8mm/imx-mkimage "${INTERMEDIATES_DIR}"

  mkdir -p "${IMX_MKIMAGE_DEST}"
  cp spl/u-boot-spl.bin "${IMX_MKIMAGE_DEST}/"
  cp u-boot-nodtb.bin "${IMX_MKIMAGE_DEST}/"
  cp "arch/arm/dts/fsl-imx8mm-${board}.dtb" "${IMX_MKIMAGE_DEST}/fsl-imx8mm-evk.dtb"

  # TODO: Fix this.
  # For now, use the old atf binary to be able to boot with the latest uart settings.
  # cp "${IMX_ATF_UNPAK}/build/imx8mm/release/bl31.bin" "${IMX_MKIMAGE_DEST}/"
  cp tools-imx8mm/imx-atf/build/imx8mm/release/bl31.bin "${IMX_MKIMAGE_DEST}/"

  cp tools-imx8mm/firmware-imx-8.5/firmware/ddr/synopsys/lpddr4_pmu_train_* "${IMX_MKIMAGE_DEST}/"
  cp tools/mkimage "${IMX_MKIMAGE_DEST}/mkimage_uboot"

  pushd "${IMX_MKIMAGE_UNPAK}"
    echo "--------------- make SOC=iMX8MM flash_evk_flexspi"
    make SOC=iMX8MM flash_evk_flexspi
  popd
}

#################################
# Construct stage 3
# fit images for testing & dev builds.
#
# These FITs will contain
# metadata payloads with prebuilts.
#
# Release builds will have fits built
# by the go/wshw-os-signer service.#
# Arguments:
#   Board name
#################################
function build_stage3_fits() {
  echo "------------------- build_stage3_fits"
  local board="$1"
  local stage3_its="board/freescale/imx8mm_${board}/fit_stage3.its"
  local metadata_src_dir="board/freescale/imx8mm_${board}/prebuilt_metadata"
  local mkimage_tool="$(realpath tools/mkimage)"

  # TODO: Fix this.
  # For now, use the old atf binary to be able to boot with the latest uart settings.
  # cp "${IMX_ATF_UNPAK}/build/imx8mm/release/bl31.bin" "${INTERMEDIATES_DIR}/"
  cp tools-imx8mm/imx-atf/build/imx8mm/release/bl31.bin "${INTERMEDIATES_DIR}/"

  #
  # TODO: Create an RSA key pair and certificate via the keystore.
  # In the meantime, generate a key pair for development/testing.
  #
  pushd "${INTERMEDIATES_DIR}"
  echo "Build keys"
  KEYS="dev-keys"
  mkdir -p "${KEYS}"

  # Only regenerate the keys if they aren't already there.
  # Repeated local builds will use the same signing keys.
  if [[ ! -e "${KEYS}/rsa_2048.key" ||
        ! -e "${KEYS}/rsa_2048.crt" ]]; then
    openssl genpkey -algorithm RSA -out ${KEYS}/rsa_2048.key -pkeyopt rsa_keygen_bits:2048 \
      -pkeyopt rsa_keygen_pubexp:65537
    openssl req -batch -new -x509 -key ${KEYS}/rsa_2048.key -out ${KEYS}/rsa_2048.crt
  fi
  popd

  # Sign images with our dev keys.
  # Write public key to dtb file.

  cp "${stage3_its}" "${INTERMEDIATES_DIR}/fit_stage3.its"
  cp "u-boot-nodtb.bin" "${INTERMEDIATES_DIR}"
  cp "arch/arm/dts/fsl-imx8mm-${board}.dtb" "${INTERMEDIATES_DIR}"

  # Second loader image (stage 3.0 from go/imx8-soundbar-boot-flow).
  # This image loads the main stage 3 FIT (one of the two below)
  cp "${metadata_src_dir}/${board}.fit-metadata-ro.bin" "${INTERMEDIATES_DIR}/fit-metadata.bin"
  pushd "${INTERMEDIATES_DIR}"
    ${mkimage_tool} -f "fit_stage3.its" -k ${KEYS} fit_ro_stage_3.itb
  popd

  # Boot-from-A fit.
  # Main Stage3 FIT (stage 3.5 from go/imx8-soundbar-boot-flow).
  cp "${metadata_src_dir}/${board}.fit-metadata-a.bin" "${INTERMEDIATES_DIR}/fit-metadata.bin"
  pushd "${INTERMEDIATES_DIR}"
    ${mkimage_tool} -f "fit_stage3.its" -k ${KEYS} fit_stage_3_a.itb
  popd
}

#################################
# Add stage3 FIT images
# to full spi{a, b} images.
#################################
function add_fit_dtb_to_bin() {
  echo "------------------- add_fit_dtb_to_bin"
  # iMX8MM defines from soc.mak
  SPL_FSPI_LOAD_ADDR=0x7E2000
  SECOND_LOADER_ADDR=0x60000
  MAIN_STAGE3_ADDR=0x180000
  QSPI_HEADER="../scripts/fspi_header"
  QSPI_HEADER_ZERO=0
  QSPI_PACKER="../scripts/fspi_packer.sh"
  VERSION="v1"

  uboot_ro_itb="$(realpath "${INTERMEDIATES_DIR}/fit_ro_stage_3.itb")"
  uboot_itb="$(realpath "${INTERMEDIATES_DIR}/fit_stage_3_a.itb")"
  echo "U-Boot ro: ${uboot_ro_itb}"
  echo "U-Boot Stage 3 FIT: ${uboot_itb}"
  pushd "${IMX_MKIMAGE_DEST}"
    cp flash.bin flash.bin.out
    ./mkimage_imx8 -version "${VERSION}" -dev flexspi -fit \
       -loader u-boot-spl-ddr.bin "${SPL_FSPI_LOAD_ADDR}" \
       -second_loader "${uboot_ro_itb}" 0x40200000 "${SECOND_LOADER_ADDR}" -out flash.bin
    ./"${QSPI_PACKER}" "${QSPI_HEADER}" "${QSPI_HEADER_ZERO}"
    dd if="${uboot_itb}" of=flash.bin bs=$((${MAIN_STAGE3_ADDR})) seek=1 conv=notrunc
    mv flash.bin spi-image-a.bin
    mv flash.bin.out flash.bin
  popd
}

#################################
# Put the build artifacts in a single place,
# so devs and kokoro can find them.
#
# This function will expose the unsigned
# flash.bin, and also everything needed
# to create signed bootloader images
# in a future step.
#
# Arguments:
#   Board name
#################################
function expose_artifacts() {
  echo "------------------- expose_artifacts"
  local board="$1"
  local artifacts=( \
    "${IMX_MKIMAGE_DEST}/spi-image-a.bin" \
    "${IMX_MKIMAGE_DEST}/spi-image-b.bin" \
    "spl/u-boot-spl.bin" \
    "u-boot-nodtb.bin" \
    "arch/arm/dts/fsl-imx8mm-${board}.dtb" \
    "tools-imx8mm/imx-atf/build/imx8mm/release/bl31.bin" \
    "tools/mkimage" \
    "${INTERMEDIATES_DIR}/fit_ro_stage_3.itb" \
    "${INTERMEDIATES_DIR}/fit_stage_3_a.itb" \
    "board/freescale/imx8mm_${board}/fit_stage3.its" \
    "cp210x.py" \
    "update_uboot.uuu" \
    "update_uboot.sh" \
  )

  build_output="$(realpath "$BUILD_OUTPUT_DIR")"
  for artifact in "${artifacts[@]}"; do
    if [[ -e "${artifact}" ]]; then
      cp "${artifact}" "${build_output}"
    fi
  done

  echo "spi-image-a.bin at $(realpath "${build_output}/spi-image-a.bin")"
}

build_imx8mm "${SOUNDBAR_BOARD}"
build_stage3_fits "${SOUNDBAR_BOARD}"
add_fit_dtb_to_bin
expose_artifacts "${SOUNDBAR_BOARD}"
