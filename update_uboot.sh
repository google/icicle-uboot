#!/bin/sh

# Script to update U-boot image

set -e

if [ "$EUID" -ne 0 ]
  then echo "Please use sudo to run the script."
  exit
fi

echo "Enable serial boot mode."
python3 cp210x.py --dev-mode 1 --boot-sel 0 --reset
sleep 1s

echo "Start Icicle U-boot update."
uuu update_uboot.uuu

echo "Enable normal boot mode."
python3 cp210x.py --dev-mode 1 --boot-sel 1 --reset
