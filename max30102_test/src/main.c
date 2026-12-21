/*
 * MAX30102 bring-up app: is the sensor there, and is it the right chip?
 */

#include <zephyr/drivers/i2c.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "max30102.h"

/* Bus and address come from the board overlay, so this file can stay the
 * same on the XIAO.
 */
static const struct i2c_dt_spec ppg_bus = I2C_DT_SPEC_GET(DT_NODELABEL(max30102));

int main(void)
{
	int ret = max30102_init(&ppg_bus);

	if (ret) {
		printk("MAX30102 init failed (%d)\n", ret);
		return 0;
	}

	printk("MAX30102 found\n");
	return 0;
}
