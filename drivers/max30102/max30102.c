/*
 * MAX30102 PPG sensor driver: implementation (the "kitchen").
 */

#include "max30102.h"

#include <errno.h>

#include <zephyr/kernel.h>   /* k_msleep() */
#include <zephyr/sys/util.h> /* BIT() */

/* ---- Register map (from the datasheet) ---- */
#define MAX30102_INTR_STATUS_1 0x00
#define MAX30102_INTR_STATUS_2 0x01
#define MAX30102_INTR_ENABLE_1 0x02
#define MAX30102_INTR_ENABLE_2 0x03

#define MAX30102_FIFO_WR_PTR 0x04
#define MAX30102_OVF_COUNTER 0x05
#define MAX30102_FIFO_RD_PTR 0x06
#define MAX30102_FIFO_DATA 0x07

#define MAX30102_FIFO_CONFIG 0x08
#define MAX30102_MODE_CONFIG 0x09
#define MAX30102_SPO2_CONFIG 0x0A
#define MAX30102_LED1_PA 0x0C /* red LED current */
#define MAX30102_LED2_PA 0x0D /* IR LED current */

/* Multi-LED mode only. Two slots share each register:
 *
 *   bits     6..4     2..0
 *   0x11     slot 2   slot 1
 *   0x12     slot 4   slot 3
 */
#define MAX30102_MULTI_LED_SLOT_2_1 0x11
#define MAX30102_MULTI_LED_SLOT_4_3 0x12

/* Die (chip) temperature, not skin temperature */
#define MAX30102_DIE_TEMP_INT 0x1F
#define MAX30102_DIE_TEMP_FRAC 0x20
#define MAX30102_DIE_TEMP_CONFIG 0x21

#define MAX30102_REV_ID 0xFE
#define MAX30102_PART_ID 0xFF

/* ---- Bits inside registers ---- */
#define MAX30102_MODE_RESET BIT(6) /* MODE_CONFIG: write 1 to reset; chip clears it when done */

/* ---- Expected values ---- */
#define MAX30102_PART_ID_VALUE 0x15

/* ---- Timing ---- */
#define MAX30102_RESET_POLL_MS    1   /* sleep between checks */
#define MAX30102_RESET_TIMEOUT_MS 100 /* give up after this long */

/* ---- Private helpers: "static" keeps them inside this file ---- */

/* Read one 8-bit register into *value. */
static int max30102_read_reg(const struct i2c_dt_spec *bus, uint8_t reg, uint8_t *value)
{
	return i2c_reg_read_byte_dt(bus, reg, value);
}

/* Write one 8-bit register */
static int max30102_write_reg(const struct i2c_dt_spec *bus, uint8_t reg, uint8_t value)
{
	return i2c_reg_write_byte_dt(bus, reg, value);
}

/* Reset every register to its power-on value, then wait for the chip to
 * finish. Returns 0, an I2C error, or -ETIMEDOUT if it never finishes.
 */
static int max30102_reset(const struct i2c_dt_spec *bus)
{
	uint8_t mode;
	int ret;

	ret = max30102_write_reg(bus, MAX30102_MODE_CONFIG, MAX30102_MODE_RESET);
	if (ret) {
		return ret;
	}

	for (int waited_ms = 0; waited_ms < MAX30102_RESET_TIMEOUT_MS;
	     waited_ms += MAX30102_RESET_POLL_MS) {
		ret = max30102_read_reg(bus, MAX30102_MODE_CONFIG, &mode);
		if (ret) {
			return ret;
		}

		if ((mode & MAX30102_MODE_RESET) == 0) {
			return 0; /* chip cleared the bit: reset finished */
		}

		k_msleep(MAX30102_RESET_POLL_MS);
	}

	return -ETIMEDOUT;
}

/* ---- Public functions (declared in max30102.h) ---- */

int max30102_init(const struct i2c_dt_spec *bus)
{
	uint8_t part_id;
	int ret;

	/* 1. Is the I2C bus ready? */
	if (!i2c_is_ready_dt(bus)) {
		return -ENODEV;
	}

	/* 2. Is the right kind of chip answering? */
	ret = max30102_read_reg(bus, MAX30102_PART_ID, &part_id);
	if (ret) {
		return ret; /* the I2C read itself failed */
	}

	if (part_id != MAX30102_PART_ID_VALUE) {
		return -ENODEV; /* wrong chip */
	}

	/* 3. Start from a known state, whatever earlier firmware left behind. */
	ret = max30102_reset(bus);
	if (ret) {
		return ret;
	}

	/* TODO: 4. Apply settings. */

	return 0; /* success */
}
