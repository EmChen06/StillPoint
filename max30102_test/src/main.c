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

/* Starting values to tune by watching the signal. */
static const struct max30102_config ppg_cfg = {
	.sample_rate = MAX30102_SR_100,
	.pulse_width = MAX30102_PW_215US_17BIT,
	.adc_range = MAX30102_ADC_4096NA,
	.sample_avg = MAX30102_AVG_1,
	.ir_current = 0x1F, /* about 6.2 mA: start low */
};

int main(void)
{
	int ret = max30102_init(&ppg_bus, &ppg_cfg);

	if (ret) {
		printk("MAX30102 init failed (%d)\n", ret);
		return 0;
	}

	printk("MAX30102 found\n");

	ret = max30102_start(&ppg_bus);
	if (ret) {
		printk("MAX30102 start failed (%d)\n", ret);
		return 0;
	}

	printk("MAX30102 sampling\n");

	struct max30102_sample samples[32]; /* room for a full FIFO */
	size_t lost;

	while (1) {
		k_msleep(200); /* the FIFO fills in about 320 ms at 100 Hz */

		ret = max30102_read(&ppg_bus, samples, ARRAY_SIZE(samples), &lost);
		if (ret < 0) {
			printk("MAX30102 read failed (%d)\n", ret);
			continue;
		}

		if (lost > 0) {
			printk("lost %u samples\n", (unsigned int)lost);
		}

		for (int i = 0; i < ret; i++) {
			printk("%u\n", samples[i].ir_led_value);
		}
	}

	return 0;
}
