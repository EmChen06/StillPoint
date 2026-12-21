/*
 * MAX30102 PPG sensor driver: implementation (the "kitchen").
 */

#include "max30102.h"

#include <errno.h>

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

/* ---- Expected values ---- */
#define MAX30102_PART_ID_VALUE 0x15

/* ---- Private helpers: "static" keeps them inside this file ---- */

/* Read one 8-bit register into *value. */
static int read_reg(const struct i2c_dt_spec *bus, uint8_t reg, uint8_t *value)
{
	return i2c_reg_read_byte_dt(bus, reg, value);
}

/* TODO: write a register */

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
	ret = read_reg(bus, MAX30102_PART_ID, &part_id);
	if (ret) {
		return ret; /* the I2C read itself failed */
	}

	if (part_id != MAX30102_PART_ID_VALUE) {
		return -ENODEV; /* wrong chip */
	}

	/* TODO later: 3. Reset the chip, with a time limit on the wait. */
	/* TODO later: 4. Apply settings. */

	return 0; /* success */
}
