#include <common.h>
#include <asm/arch/gpio.h>
#include <asm/gpio.h>
#include <asm/io.h>
#include <dm.h>
#include <errno.h>
#include <linux/delay.h>
#include <wshw_soundbar.h>

static int read_devmode_gpio(void)
{
	char *devmode_gpio = "GPIO1_1";
	int   ret;
	unsigned int gpio_number;

	struct gpio_desc devmode_desc;

	ret = dm_gpio_lookup_name(devmode_gpio, &devmode_desc);
	if (ret) {
		printf("%s: '%s' is not found\n", __func__, devmode_gpio);
		return ret;
	}

	struct gpio_dev_priv *uc_priv = dev_get_uclass_priv(devmode_desc.dev);
	gpio_number = uc_priv->gpio_base + devmode_desc.offset;

	ret = dm_gpio_request(&devmode_desc, "devmode_gpio");
	if (ret && ret != -EBUSY) {
		printf("%s: requesting gpio: '%s' (gpio %u) failed\n",
			__func__, devmode_gpio, gpio_number);
		return ret;
	}

	dm_gpio_set_dir_flags(&devmode_desc, GPIOD_IS_IN);
	udelay(10);

	ret = dm_gpio_get_value(&devmode_desc);

	if (ret != -EBUSY)
		dm_gpio_free(devmode_desc.dev, &devmode_desc);

	if (IS_ERR_VALUE(ret)) {
		printf("%s: '%s' value is unknown (ret=%d)\n",
			__func__, devmode_gpio, ret);
		return ret;
	}

	printf("%s: pin '%s' (gpio %u) value is %d\n",
		 __func__, devmode_gpio, gpio_number, ret);

	return ret;
}

/* Return true when in dev mode. */
int wshw_soundbar_is_devmode(void)
{
	int ret;
	ret = read_devmode_gpio();
	// GPIO is low when in dev mode.
	if (IS_ERR_VALUE(ret)) return 0;  // Not in dev mode.
	return (ret == 0) ? 1 : 0;
}

