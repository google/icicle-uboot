/* Based from viking verified boot spl*lock.c */

#include <common.h>
#include <dm.h>
#include <dm/device.h>
#include <dm/device-internal.h>
#include <linux/mtd/spi-nor.h>
#include <spi.h>
#include <spi_flash.h>
#include <time.h>
#include <wshw_soundbar.h>

#define TPP_TIMEOUT_US			1500
#define STATUS_REGISTER_BUSY_BIT	BIT(0)

static struct spi_flash *flash;

int wshw_spi_flash_probe(void)
{
	unsigned int bus = CONFIG_SF_DEFAULT_BUS;
	unsigned int cs = CONFIG_SF_DEFAULT_CS;
	unsigned int speed = CONFIG_SF_DEFAULT_SPEED;
	unsigned int mode = CONFIG_SF_DEFAULT_MODE;

	struct udevice *bus_dev, *flash_dev;
	int ret;

	/* Remove device if already been probed, otherwise it will be a nop */
	ret = spi_find_bus_and_cs(bus, cs, &bus_dev, &flash_dev);
	if (!ret) {
		device_remove(flash_dev, DM_REMOVE_NORMAL);
	}

	flash = NULL;
	ret = spi_flash_probe_bus_cs(bus, cs, speed, mode, &flash_dev);
	if (ret) {
		printf("Failed to probe SPI flash at %u:%u\n", bus, cs);
		return 1;
	}

	flash = dev_get_uclass_priv(flash_dev);
	return 0;
}

int wshw_soundbar_unlock(void)
{
	if (!flash) {
		if (wshw_spi_flash_probe())
			return -EIO;
	}

	if (flash->write_reg(flash, SPINOR_OP_WREN, NULL, 0)) {
		printf("SPI WREN failed\n");
		return -EIO;
	}

	if (flash->write_reg(flash, SPINOR_OP_ULBPR, NULL, 0)) {
		printf("SPI ULBPR failed\n");
		return -EIO;
	}

	return 0;
}

int wshw_soundbar_lock(void)
{
	if (!flash) {
		if (wshw_spi_flash_probe())
			return -EIO;
	}

#ifdef IMX8MM_SOUNDBAR_PERMANENT_LOCK
	if (wshw_soundbar_is_devmode()) {
		printf("[SPI permanent lockdown skipped because dev mode]\n");
	} else {
		// SST26 BPR pattern which permanently locks down 0..17FFFFh.
		uint8_t permanent_ro_bpr[] = {
			0x00, 0x55,
			0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
			0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xff, 0xff,
		};

		// Issue a PERMANENT lock on RO SPL and RO RBF.
		printf("[SPI permanent lockdown]\n");
		if (flash->write_reg(flash, SPINOR_OP_NVWLDR,
			permanent_ro_bpr, sizeof(permanent_ro_bpr))) {
			printf("SPI nVWLDR failed\n");
			return -EIO;
		}
	}
#else
	printf("[SPI permanent lockdown skipped-not compiled into dev build.]\n");
#endif

	// Wait while nvwldr write in progress
	uint8_t status_register;
	int count = 0;
	unsigned long write_timeout;
	write_timeout = timer_get_us() + TPP_TIMEOUT_US;
	do {
		// Read Status register
		if (flash->read_reg(flash, SPINOR_OP_RDSR, &status_register, sizeof(uint8_t))) {
			puts("SPI RDSR failed\n");
			return -EIO;
		}
		++count;
	} while (timer_get_us() <= write_timeout && (status_register & STATUS_REGISTER_BUSY_BIT));
	if (status_register & STATUS_REGISTER_BUSY_BIT) {
		puts("Write still in progress after Tpp timeout\n");
		return -EIO;
	}
	printf("Waited %d read_reg cycles for the status register busy bit to clear.\n", count);

	// Issue a TEMPORARY lock on RO SPL+DDR, RO STAGE3, and MAIN STAGE3.
	// This takes effect until next reset.
	// No need for sending a WREN command, already covered in flexspi driver.
	if (spi_flash_protect(flash, 0, CONFIG_UPGRADE_STAGE3_OFFS, 1)) {
		printf("SPI protect (RO+stage3) failed\n");
		return -EIO;
	}

	// Issue LBPR; lock further changes to protection until next reset.
	// No need for sending a WREN command, already covered in flexspi driver.
	if (flash->write_reg(flash, SPINOR_OP_LBPR, NULL, 0)) {
		printf("SPI LBPR failed\n");
		return -EIO;
	}

	return 0;
}

int wshw_spi_flash_read_dm(u32 offset, size_t len, void *buf)
{
	if (!flash) {
		printf("No active SPI flash. Call `wshw_spi_flash_probe()`.\n");
		return -ENODEV;
	}

	return spi_flash_read_dm(flash->dev, offset, len, buf);
}

int wshw_spi_flash_write_dm(u32 offset, size_t len, const void *buf)
{
	if (!flash) {
		printf("No active SPI flash. Call `wshw_spi_flash_probe()`.\n");
		return -ENODEV;
	}

	return spi_flash_write_dm(flash->dev, offset, len, buf);
}

int wshw_spi_flash_erase_dm(u32 offset, size_t len)
{
	if (!flash) {
		printf("No active SPI flash. Call `wshw_spi_flash_probe()`.\n");
		return -ENODEV;
	}

	return spi_flash_erase_dm(flash->dev, offset, len);
}

int wshw_spi_flash_protect(u32 offset, u32 len, bool prot)
{
	if (!flash) {
		printf("No active SPI flash. Call `wshw_spi_flash_probe()`.\n");
		return -ENODEV;
	}

	return spi_flash_protect(flash, offset, len, prot);
}

int wshw_get_mtd_info(struct mtd_info **mtd_info)
{
	if (!flash) {
		printf("No active SPI flash. Call `wshw_spi_flash_probe()`.\n");
		return -ENODEV;
	}

	struct mtd_info *mtd = &flash->mtd;
	*mtd_info = mtd;
	return 0;
}
