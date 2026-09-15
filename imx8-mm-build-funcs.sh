#!/bin/bash

# By default, fail on any error.
set -euo pipefail


#################################
# Fetch Required tools, NXP blobs, etc.
# if necessary.
#################################
function fetch_tools() {
  IMX_FIRMWARE="firmware-imx-8.5"
  IMX_ATF="imx-atf"
  IMX_MKIMAGE="imx-mkimage"
  GCC_TOOLCHAIN="gcc-linaro-7.5.0-2019.12-i686_aarch64-linux-gnu"
  # Tools found to be missing from cluster:UBUNTU/pool:"ubuntu2004-docker"
  MISSING_FROM_KOKORO_UBUNTU_20_04="kokoro-missing-from-ubuntu2004-docker"

  TOOLS=("${IMX_FIRMWARE}" "${IMX_ATF}" "${IMX_MKIMAGE}" "${GCC_TOOLCHAIN}")

  # We haven't been migrated to ubuntu2004-docker yet. So detect when we do by
  # looking for flex, which was one of the missing tools.
  which flex || TOOLS+=("${MISSING_FROM_KOKORO_UBUNTU_20_04}")

  if [[ -d "${KOKORO_GFILE_DIR:-}" ]]; then
    TOOLS_PACKED="${KOKORO_GFILE_DIR}"
  else
    TOOLS_PACKED="/google/data/ro/teams/meet-devices-os/tools-imx8mm"
  fi

  if [[ -d "${TMP:-}" ]]; then
    TOOLS_UNPACKED="${TMP}/tools-iMX8MM"
  else
    TOOLS_UNPACKED="/tmp/tools-iMX8MM"
  fi
  #
  # See if the tools were unpacked within the last 12 hours.
  #
  local need_unpack
  local -i exp_time
  local -i cur_time

  need_unpack=1
  if [[ -d "${TOOLS_UNPACKED}" ]]; then

    exp_time="$(stat -c %Y ${TOOLS_UNPACKED})"
    exp_time="$(( exp_time + 43200 ))"
    cur_time="$(date +%s)"
    if (( cur_time < exp_time )); then
      need_unpack=0
    fi
  fi
  #
  # Unpack tools if needed.
  #
  if (( need_unpack )); then
    mkdir -p "${TOOLS_UNPACKED}"
    touch "${TOOLS_UNPACKED}"
    pushd "${TOOLS_UNPACKED}"
    for f in "${TOOLS[@]}"; do
      tarfile="${TOOLS_PACKED}/${f}.tar.gz"
      if [ ! -f "${tarfile}" ]; then
        echo "Error: Required tool not found: ${tarfile}"
        exit 1
      fi
      echo "Extracting ${tarfile} -> ${TOOLS_UNPACKED}"
      tar xf "${tarfile}"
    done
    popd
  fi

  #
  # Install any tools missing since the go/kokoro-native-docker-migration and
  # package them up to replace
  # /x20/teams/meet-devices-os/tools-imx8mm/kokoro-missing-from-ubuntu2004-docker.tar.gz
  #
  # Keep this commented out except when running in a local docker to get stuff
  # running again.
  #
  # mkdir -p /tmp/missing/$MISSING_FROM_KOKORO_UBUNTU_20_04
  # sudo apt-get update
  # for pkg in "flex" "device-tree-compiler" "xxd"; do
  #   dpkg-query -s "$pkg" &> /dev/null || sudo apt -y install "$pkg"
  #   dpkg-query --listfiles "$pkg" |grep /usr/bin/|xargs -I{} bash -c "test -d {} || cp {} /tmp/missing/$MISSING_FROM_KOKORO_UBUNTU_20_04"
  # done
  # pushd /tmp/missing
  # tar -acf $MISSING_FROM_KOKORO_UBUNTU_20_04.tar.gz $MISSING_FROM_KOKORO_UBUNTU_20_04
  # popd

  # Put stuff found to be missing from cluster:UBUNTU/pool:"ubuntu2004-docker"
  # on the path
  export PATH="$TOOLS_UNPACKED/$MISSING_FROM_KOKORO_UBUNTU_20_04:$PATH"

  # Put linaro compiler toolchain on the path.
  export PATH="$TOOLS_UNPACKED/$GCC_TOOLCHAIN/bin:$PATH"

  export IMX_MKIMAGE_UNPAK="${TOOLS_UNPACKED}/imx-mkimage"
  export IMX_FIRMWARE_UNPAK="${TOOLS_UNPACKED}/firmware-imx-8.5"
  export IMX_ATF_UNPAK="${TOOLS_UNPACKED}/imx-atf"
  export IMX_MKIMAGE_DEST="${IMX_MKIMAGE_UNPAK}/iMX8M"
}

#################################
# Build an imx8mm-based soundbar.
# Arguments:
#   Board name
#################################
function build_imx8mm() {
  local board="$1"
  export ARCH=arm
  export CROSS_COMPILE=aarch64-linux-gnu-

  #
  # *** HERE BE DRAGONS ***
  #
  # Enable the PERMANENT lock down of the SPL+RO FIT. With this config set, the
  # RO bootloader will immediately send QSPI commands to make the RO section
  # read-only FOREVER. THIS IS IRREVERSIBLE -- YOU HAVE BEEN WARNED.
  #
  # Double-check the behavior of the resulting binary:
  #   strings build-${board}/spi-image-a.bin |grep lockdown
  #   strings build-${board}/spi-image-a.bin |grep lockdown
  #
  # When compiled in, you should see this among the results:
  # [SPI permanent lockdown]
  #
  # When NOT compiled in you should see this among the results:
  # [SPI permanent lockdown skipped-not compiled into dev build.]
  #
  if [ "${KOKORO_JOB_NAME:-}" = "meet-devices-os/wshw-os-fit/release" ]; then
    export KCFLAGS=-DIMX8MM_SOUNDBAR_PERMANENT_LOCK
    echo "******************** WARNING: IRREVERSIBLE ACTION ********************"
    echo "Release build detected, ENABLING RO SPI PERMANENT LOCK DOWN"
    echo
    echo "Setting the IMX8MM_SOUNDBAR_PERMANENT_LOCK config. This enables the PERMANENT "
    echo "lock down of the SPL+RO FIT. The SPL bootloader will immediately send "
    echo "QSPI commands to make the RO section read-only FOREVER."
    echo
    echo "THIS IS IRREVERSIBLE -- YOU HAVE BEEN WARNED."
    echo "**********************************************************************"
  else
    echo "Non-release build detected, skipping RO SPI permanent lock down."
  fi

  make mrproper
  make "imx8mm_${board}_defconfig"
  make -j 24

  export BUILD_OUTPUT_DIR="build-${board}"
  export INTERMEDIATES_DIR="intermediates"

  for dir in "${BUILD_OUTPUT_DIR}" "${INTERMEDIATES_DIR}"; do
    if [[ -e "${dir}" ]]; then
      rm -r  "${dir}"
    fi
    mkdir -p "${dir}"
  done

  mkdir -p "${IMX_MKIMAGE_DEST}"
  cp spl/u-boot-spl.bin "${IMX_MKIMAGE_DEST}/"
  cp u-boot-nodtb.bin "${IMX_MKIMAGE_DEST}/"
  cp "arch/arm/dts/fsl-imx8mm-${board}.dtb" "${IMX_MKIMAGE_DEST}/fsl-imx8mm-evk.dtb"

  # TODO: Fix this.
  # For now, use the old atf binary to be able to boot with the latest uart settings.
  # cp "${IMX_ATF_UNPAK}/build/imx8mm/release/bl31.bin" "${IMX_MKIMAGE_DEST}/"
  cp imx-atf/build/imx8mm/release/bl31.bin "${IMX_MKIMAGE_DEST}/"

  cp "${IMX_FIRMWARE_UNPAK}/firmware/ddr/synopsys/lpddr4_pmu_train_"* "${IMX_MKIMAGE_DEST}/"
  cp tools/mkimage "${IMX_MKIMAGE_DEST}/mkimage_uboot"
  pushd "${IMX_MKIMAGE_UNPAK}"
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
  local board="$1"
  local stage3_its="board/freescale/imx8mm_${board}/fit_stage3.its"
  local metadata_src_dir="board/freescale/imx8mm_${board}/prebuilt_metadata"
  local mkimage_tool="$(realpath tools/mkimage)"
  # This crazy ${varname+x} construction is a wacky test see if the variable
  # has been set.
  if [[ -n "${RAPID_VERSION+x}" ]]; then
    # This is a release build. Grab metadata from the gfile dir.
    metadata_src_dir="${KOKORO_GFILE_DIR}"
  fi

  # TODO: Fix this.
  # For now, use the old atf binary to be able to boot with the latest uart settings.
  # cp "${IMX_ATF_UNPAK}/build/imx8mm/release/bl31.bin" "${INTERMEDIATES_DIR}/"
  cp imx-atf/build/imx8mm/release/bl31.bin "${INTERMEDIATES_DIR}/"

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

  # Stage 4.
  if [[ -e "${board}/vmlinuz" ]]; then
    cp "board/freescale/imx8mm_${board}/fit_stage4.its" "${INTERMEDIATES_DIR}"
    cp "${board}/vmlinuz" "${INTERMEDIATES_DIR}"
    cp "${board}/"*.dtb "${INTERMEDIATES_DIR}"
    cp "${metadata_src_dir}/${board}.fit-metadata-kernel.bin" "${INTERMEDIATES_DIR}/fit-metadata.bin"
    pushd "${INTERMEDIATES_DIR}"
      ${mkimage_tool} -f "fit_stage4.its" -k ${KEYS} -K fsl-imx8mm-${board}.dtb \
      -r vmlinuz
    popd

  fi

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
  # Boot-from-B fit.
  # Main Stage3 FIT (stage 3.5 from go/imx8-soundbar-boot-flow).
  cp "${metadata_src_dir}/${board}.fit-metadata-b.bin" "${INTERMEDIATES_DIR}/fit-metadata.bin"
  pushd "${INTERMEDIATES_DIR}"
    ${mkimage_tool} -f "fit_stage3.its" -k ${KEYS} fit_stage_3_b.itb
  popd

}

#################################
# Add stage3 FIT images
# to full spi{a, b} images.
#################################
function add_fit_dtb_to_bin() {
  # iMX8MM defines from soc.mak
  SPL_FSPI_LOAD_ADDR=0x7E2000
  SECOND_LOADER_ADDR=0x60000
  MAIN_STAGE3_ADDR=0x180000
  QSPI_HEADER="../scripts/fspi_header"
  QSPI_HEADER_ZERO=0
  QSPI_PACKER="../scripts/fspi_packer.sh"
  VERSION="v1"

  local boot_sources=("a" "b")
  for boot_src in "${boot_sources[@]}"; do
    uboot_ro_itb="$(realpath "${INTERMEDIATES_DIR}/fit_ro_stage_3.itb")"
    uboot_itb="$(realpath "${INTERMEDIATES_DIR}/fit_stage_3_"${boot_src}".itb")"
    echo "${uboot_ro_itb}"
    echo "${uboot_itb}"
    pushd "${IMX_MKIMAGE_DEST}"
      cp flash.bin flash.bin.out
      ./mkimage_imx8 -version "${VERSION}" -dev flexspi -fit \
        -loader u-boot-spl-ddr.bin "${SPL_FSPI_LOAD_ADDR}" \
        -second_loader "${uboot_ro_itb}" 0x40200000 "${SECOND_LOADER_ADDR}" -out flash.bin
      ./"${QSPI_PACKER}" "${QSPI_HEADER}" "${QSPI_HEADER_ZERO}"
      dd if="${uboot_itb}" of=flash.bin \
        bs=$((${MAIN_STAGE3_ADDR})) seek=1 conv=notrunc
      mv flash.bin spi-image-"${boot_src}".bin
      mv flash.bin.out flash.bin
    popd
  done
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
  local board="$1"
  local artifacts=( \
    "${IMX_MKIMAGE_DEST}/spi-image-a.bin" \
    "${IMX_MKIMAGE_DEST}/spi-image-b.bin" \
    "spl/u-boot-spl.bin" \
    "u-boot-nodtb.bin" \
    "arch/arm/dts/fsl-imx8mm-${board}.dtb" \
    "imx-atf/build/imx8mm/release/bl31.bin" \
    "tools/mkimage" \
    "${INTERMEDIATES_DIR}/fit_ro_stage_3.itb" \
    "${INTERMEDIATES_DIR}/fit_stage_3_a.itb" \
    "${INTERMEDIATES_DIR}/fit_stage_3_b.itb" \
    "${INTERMEDIATES_DIR}/vmlinuz" \
    "board/freescale/imx8mm_${board}/fit_stage3.its" \
    "board/freescale/imx8mm_${board}/fit_stage4.its" \
  )

  build_output="$(realpath "$BUILD_OUTPUT_DIR")"
  for artifact in "${artifacts[@]}"; do
    if [[ -e "${artifact}" ]]; then
      cp "${artifact}" "${build_output}"
    fi
  done

  echo "spi-image-a.bin at $(realpath "${build_output}/spi-image-a.bin")"
  echo "spi-image-b.bin at $(realpath "${build_output}/spi-image-b.bin")"
}

#################################
# A dumping ground for debugging info.
#################################
function debugging() {
  if [[ -d "${KOKORO_GFILE_DIR:-}" ]]; then
    echo "Build Script is running in kokoro. What files have we been passed?"
    ls "${KOKORO_GFILE_DIR}"
  fi
}
