#!/bin/bash

# Icicle U-boot build scripts
#
# By default, fail on any error.

set -euo pipefail

# Flag to specify board revision. Possible values: reva, revb, revb2, proto1 proto2, proto3, proto3_prod_keys.
BOARD=${1:-"proto3"}

# U-boot build type. Possuble values: dbg, dev, mfg, prod, ram.
# For dbg build it is possible to interrupt U-boot by key press and enter U-boot command prompt
# For dev build DM-verity rootfs check is enabled based on dev mdoe GPIO pin
# For mfg and ram builds DM-verity rootfs check is always disabled
# For prod build DM-verity rootfs check is always enabled
# Thes properties are set in corresponding defconfig files
BUILD_TYPE=${2:-"dev"}

# Rootfs salt value which will be passed to the kernel if DM-Verity is enabled
ROOTFS_SALT=${3:-""}

# Rootfs hash value which will be passed to the kernel if DM-Verity is enabled
ROOTFS_HASH=${4:-""}

function export_globals() {
  export BUILD_OUTPUT_DIR="build-icicle"
  export INTERMEDIATES_DIR="intermediates-icicle"
  export IMX_MKIMAGE_UNPAK="${INTERMEDIATES_DIR}/imx-mkimage"
  export IMX_MKIMAGE_DEST="${IMX_MKIMAGE_UNPAK}/iMX8M"
}

#################################
# Build U-boot for Icicle board.
#################################
function build_uboot() {
  echo "------------------- build_imx8mm for ${BOARD}"
  export ARCH=arm
  export CROSS_COMPILE=aarch64-linux-gnu-

  make mrproper
  # RevA, RevB and Proto1 boards use the same defconfig with SST26WF064C SPI flash.
  # RevB2 and Proto2 boards use defconfig with AT25SL641 SPI flash.
  # Proto3 board uses defconfig with MX25U6432FM2I02 flash
  if [ $BOARD = "proto3" ] || [ $BOARD = "proto3_prod_keys" ]; then
    UBOOT_BOARD="proto3"
  elif [ $BOARD = "revb2" ] || [ $BOARD = "proto2" ];  then
    UBOOT_BOARD="proto2"
  else
    UBOOT_BOARD="proto1"
  fi
  local defconfig_name="imx8mm_icicle_${UBOOT_BOARD}_${BUILD_TYPE}_defconfig"
  echo "Using defconfig: ${defconfig_name}"
  make "${defconfig_name}"

  # Optionally update .config file with rootfs hash and salt values from command line
  if [ ! -z "${ROOTFS_SALT}" ]; then
    CONFIG_ROOTFS_SALT="CONFIG_ROOTFS_SALT=\"${ROOTFS_SALT}\""
    echo "Replace ${CONFIG_ROOTFS_SALT}"
    sed -i "/CONFIG_ROOTFS_SALT/s/.*/${CONFIG_ROOTFS_SALT}/" .config
  fi
  if [ ! -z "${ROOTFS_HASH}" ]; then
    CONFIG_ROOTFS_HASH="CONFIG_ROOTFS_HASH=\"${ROOTFS_HASH}\""
    echo "Replace ${CONFIG_ROOTFS_HASH}"
    sed -i "/CONFIG_ROOTFS_HASH/s/.*/${CONFIG_ROOTFS_HASH}/" .config
  fi

  make -j 32
}

#################################
# Generate QSPI flash image
#################################
function build_spi_image() {
  export ARCH=arm
  export CROSS_COMPILE=aarch64-linux-gnu-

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
  cp "arch/arm/dts/fsl-imx8mm-icicle-revb.dtb" "${IMX_MKIMAGE_DEST}/fsl-imx8mm-evk.dtb"

  # TODO: Fix this.
  # For now, use the old atf binary to be able to boot with the latest uart settings.
  # cp "${IMX_ATF_UNPAK}/build/imx8mm/release/bl31.bin" "${IMX_MKIMAGE_DEST}/"
  cp tools-imx8mm/imx-atf/build/imx8mm/release/bl31.bin "${IMX_MKIMAGE_DEST}/"

  cp tools-imx8mm/firmware-imx-8.5/firmware/ddr/synopsys/lpddr4_pmu_train_* "${IMX_MKIMAGE_DEST}/"
  cp tools/mkimage "${IMX_MKIMAGE_DEST}/mkimage_uboot"

  # This is required to generate u-boot-spl-ddr.bin used later as SPL bootloader
  pushd "${IMX_MKIMAGE_UNPAK}"
    echo "--------------- make SOC=iMX8MM flash_evk_flexspi"
    make SOC=iMX8MM flash_evk_flexspi 2>&1 | tee flash_evk_flexspi.txt
    make SOC=iMX8MM print_fit_hab_flexspi 2>&1 | tee print_fit_hab_flexspi.txt
  popd

  # Rename flash.bin -> spi-image-a.bin
  pushd "${IMX_MKIMAGE_DEST}"
    mv flash.bin spi-image-a.bin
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
#################################
function expose_artifacts() {
  echo "------------------- expose_artifacts"
  local artifacts=( \
    "${IMX_MKIMAGE_DEST}/spi-image-a.bin" \
    "${IMX_MKIMAGE_UNPAK}/flash_evk_flexspi.txt" \
    "${IMX_MKIMAGE_UNPAK}/print_fit_hab_flexspi.txt" \
    "${IMX_MKIMAGE_UNPAK}/csf_spl_block.txt" \
    "${IMX_MKIMAGE_UNPAK}/csf_fit_block.txt" \
    "${IMX_MKIMAGE_UNPAK}/spl_csf_offset.txt" \
    "${IMX_MKIMAGE_UNPAK}/sld_csf_offset.txt" \
    "spl/u-boot-spl.bin" \
    "u-boot-nodtb.bin" \
    "arch/arm/dts/fsl-imx8mm-icicle-revb.dtb" \
    "tools-imx8mm/imx-atf/build/imx8mm/release/bl31.bin" \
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

  rm -rf "${INTERMEDIATES_DIR}"
}

# Generate offsets and sizes for the parts of U-boot image which need to be signed.
# For detailed steps descrption refer to doc/imx/habv4/guides/mx8m_mx8mm_secure-boot.txt
# and AN4581 NXP document.
function generate_hab_blocks() {
  echo "------------------- generate_hab_blocks"

  pushd "${IMX_MKIMAGE_UNPAK}"
    # U-boot SPL image part which need to be signed is extracted from the build log line:
    # spl hab block: 	0x7e1fc0 0x1000 0x2a800
    SPL_HAB="$(awk '/spl hab block/{ print "Blocks =", $4, $5, $6, "\"flash.bin\""} ' flash_evk_flexspi.txt)"
    echo "SPL HAB:"
    echo "${SPL_HAB}"
    echo "${SPL_HAB}" > csf_spl_block.txt

    # U-boot proper (stage 3) image parts which need to be signed are extracted from this line of the build log:
    # sld hab block: 	0x401fcdc0 0x60000 0x1020
    # and from the lines in print_fit_hab_flexspi.txt
    # 0x40200000 0x63000 0xB41C8
    SLD_HAB="$(awk '/sld hab block/{ print "Blocks =", $4, $5, $6, "\"flash.bin\", \\"} ' flash_evk_flexspi.txt)"
    echo "SLD HAB:"
    echo "${SLD_HAB}"
    echo "${SLD_HAB}" > csf_fit_block.txt

    # print_fit_hab_flexspi.txt contains multiple HAB signing blocks - need to format the last block differenty
    HAB_BLOCKS="$(awk '/^[[:digit:]]+/{ COUNT += 1} END { print COUNT }' print_fit_hab_flexspi.txt)"
    PRINT_HAB="$(awk -v lastBlock="$HAB_BLOCKS" '/^[[:digit:]]+/          \
      {                                                      \
        COUNT += 1;                                          \
        if (COUNT < lastBlock) {                             \
          print "        ", $1, $2, $3, "\"flash.bin\", \\"  \
        } else {                                             \
          print "        ", $1, $2, $3, "\"flash.bin\""      \
        }                                                    \
      }                                                      \
      ' print_fit_hab_flexspi.txt)"
    echo "${PRINT_HAB}"
    echo "${PRINT_HAB}" >> csf_fit_block.txt
  popd
}

# Generate offsets of CSF (command sequence file) data in U-boot image.
# For detailed steps descrption refer to doc/imx/habv4/guides/mx8m_mx8mm_secure-boot.txt
# and AN4581 NXP document.
function generate_csf_offsets() {
  echo "------------------- generate_csf_offsets"
  pushd "${IMX_MKIMAGE_UNPAK}"
    # CSF offset for U-boot SPL image is extracted from "csf_off" line in the build log
    # csf_off 		0x2b800
    SPL_CSF_OFF="$(awk '/\scsf_off/{ print $2 } ' flash_evk_flexspi.txt)"
    echo "SPL_CSF_OFF: ${SPL_CSF_OFF}"
    echo "${SPL_CSF_OFF}" >> spl_csf_offset.txt

    # CSF offset for U-boot proper (stage 3) image is extracted from "sld_csf_off" line in the build log:
    # sld_csf_off 		0x61020
    SLD_CSF_OFF="$(awk '/\ssld_csf_off/{ print $2 } ' flash_evk_flexspi.txt)"
    echo "SLD_CSF_OFF: ${SLD_CSF_OFF}"
    echo "${SLD_CSF_OFF}" >> sld_csf_offset.txt
  popd
}

export_globals
build_uboot
build_spi_image
generate_hab_blocks
generate_csf_offsets
expose_artifacts
