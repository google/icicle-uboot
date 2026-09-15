# This module/script shows how to control GPIO pins on a SiLabs CP210x part
# over USB. It follows the vendor specific control request outlined on page 18
# of AN571: CP210x Virtual COM Port Interface.
#
# The only non-native Python dependency is on pyusb, which is effectively a
# Python wrapper around libusb for sending low level USB requests.
#
# When run as a script, this file acts as a basic demo tool to reset a Icicle
# Rev. B with the BOOT_MODE and DEV_MODE DIP switches temporarily overriden by
# the onboard CP2105.


from dataclasses import dataclass
import usb.core
from typing import Optional

import argparse
import time


@dataclass
class Config:
    vid: int = 0x10C4
    pid: int = 0xEA70
    part_num: Optional[str] = "cp2105"
    product: Optional[str] = None


@dataclass
class Gpio:
    interface: int = 0x0
    pin: int = 0x1


class Cp210x:
    def __init__(self, config: Config):
        self.config = config

    def set_gpio(self, gpio: Gpio, state: bool):
        dev = self._access_device()
        bm_req_type = 0x41  # Write latch vendor request type
        b_req = 0xFF  # Vendor specific request
        w_val = 0x37E1  # Specified by vendor
        mask = 0x1 << gpio.pin
        latch = mask if state else 0x0
        if self.config.part_num == "cp2105":
            w_index = gpio.interface
            data = [mask, latch]
        else:
            w_index = (latch << 8) | mask
            data = None
        dev.ctrl_transfer(
            bmRequestType=bm_req_type,
            bRequest=b_req,
            wValue=w_val,
            wIndex=w_index,
            data_or_wLength=data,
        )

    def _access_device(self):
        if self.config.product is not None:
            dev = usb.core.find(
                idVendor=self.config.vid,
                idProduct=self.config.pid,
                product=self.config.product,
            )
        else:
            dev = usb.core.find(idVendor=self.config.vid, idProduct=self.config.pid)
        if dev is None:
            raise ValueError(f"Could not find device with config: {self.config}")
        return dev


if __name__ == "__main__":
    parser = argparse.ArgumentParser(
        description="Toggle an SoC reset on Icile Rev. B while overriding BOOT_SEL and DEV_MODE DIP switches",
        epilog="Example usage:\n"
        "  This will reset Icicle Rev. B with DEV_MODE high and BOOT_SEL low.\n"
        "  $ python cp210x.py --dev-mode 1 --boot-sel 0 --reset",
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "--dev-mode",
        type=int,
        default=1,
        metavar="",
        help="set to 1 for DEV_MODE high, 0 for low",
    )
    parser.add_argument(
        "--boot-sel",
        type=int,
        default=1,
        metavar="",
        help="set to 1 for normal boot, 0 for serial downloader boot",
    )
    parser.add_argument(
        "--reset",
        action='store_true',
        help="set to toggle an SoC reset",
    )
    args = parser.parse_args()

    # Icicle Rev. B GPIO Configurations:
    # POR_B is interface 0, pin 1
    # DEV_MODE is interface 1, pin 1
    # BOOT_SEL is interface 1, pin 2
    cp2105 = Cp210x(Config())
    por_b = Gpio(interface=0, pin=1)
    dev_mode = Gpio(interface=1, pin=1)
    boot_sel = Gpio(interface=1, pin=2)

    # Only override DIP switches and perform a reset if requested
    if args.reset:
        cp2105.set_gpio(dev_mode, args.dev_mode)
        cp2105.set_gpio(boot_sel, args.boot_sel)
        time.sleep(0.1)
        cp2105.set_gpio(por_b, 0)
        time.sleep(1)
        cp2105.set_gpio(por_b, 1)
        time.sleep(1)
    # Release control of DEV_MODE and BOOT_SEL to DIP switches
    cp2105.set_gpio(boot_sel, 1)
    cp2105.set_gpio(dev_mode, 1)
