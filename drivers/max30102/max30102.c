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
#define MAX30102_MODE_MASK BIT_MASK(3) /* MODE_CONFIG: 3 bits for mode selection */
#define MAX30102_MODE_SHDN BIT(7) /* MODE_CONFIG: 1 = shutdown, 0 = normal operation */
#define MAX30102_MULTI_LED 0x07 /* MODE_CONFIG: 7 = multi-LED mode */

/* SPO2_CONFIG (0x0A) fields, datasheet p. 18 */
#define MAX30102_SPO2_ADC_RGE GENMASK(6, 5)
#define MAX30102_SPO2_SR      GENMASK(4, 2)
#define MAX30102_SPO2_LED_PW  GENMASK(1, 0)

/* FIFO_CONFIG (0x08) fields, p. 17. Rollover (bit 4) stays 0 on purpose:
 * a full FIFO keeps the oldest samples and OVF_COUNTER counts the lost ones.
 */
#define MAX30102_FIFO_SMP_AVE GENMASK(7, 5)

/* Multi-LED slot fields (0x11), p. 21, and the slot codes from Table 9 */
#define MAX30102_SLOT1       GENMASK(2, 0)
#define MAX30102_SLOT_LED_IR 0x2

/* ---- FIFO layout (p. 13-14) ---- */
#define MAX30102_FIFO_DEPTH        32              /* samples the FIFO holds */
#define MAX30102_BYTES_PER_SAMPLE  3               /* one active slot (IR) = 3 bytes */
#define MAX30102_FIFO_PTR_MASK     GENMASK(4, 0)   /* pointers are 5 bits: 0-31 */
#define MAX30102_FIFO_DATA_MASK    GENMASK(17, 0)  /* 18 data bits per sample */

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

int max30102_read(const struct i2c_dt_spec *bus, struct max30102_sample *samples,
		  size_t max_samples, size_t *lost_samples)
{
	uint8_t ptrs[3]; /* WR_PTR, OVF_COUNTER, RD_PTR: three registers in a row */
	uint8_t data[MAX30102_FIFO_DEPTH * MAX30102_BYTES_PER_SAMPLE];
	size_t count;
	int ret;

	if (samples == NULL || lost_samples == NULL) {
		return -EINVAL;
	}

	/* 1. Read the pointers and the lost-sample count in one go. This must
	 *    come before reading data: OVF_COUNTER resets once a sample is
	 *    read (p. 13).
	 */
	ret = i2c_burst_read_dt(bus, MAX30102_FIFO_WR_PTR, ptrs, sizeof(ptrs));
	if (ret) {
		return ret;
	}

	uint8_t wr = ptrs[0] & MAX30102_FIFO_PTR_MASK;
	uint8_t ovf = ptrs[1] & MAX30102_FIFO_PTR_MASK;
	uint8_t rd = ptrs[2] & MAX30102_FIFO_PTR_MASK;

	/* 2. How many samples are waiting? The gap between the pointers,
	 *    wrapped around the 32-slot ring. Equal pointers mean empty,
	 *    unless samples are being lost, which means full.
	 */
	count = (wr - rd) & MAX30102_FIFO_PTR_MASK;
	if (count == 0 && ovf > 0) {
		count = MAX30102_FIFO_DEPTH;
	}

	/* 3. Never write past the end of the caller's array. */
	if (count > max_samples) {
		count = max_samples;
	}

	/* Saturates at 31 (p. 13), so 31 means "31 or more". */
	*lost_samples = ovf;

	if (count == 0) {
		return 0;
	}

	/* 4. One burst read: FIFO_DATA hands over the next sample each time
	 *    and moves RD_PTR on by itself (p. 14).
	 */
	ret = i2c_burst_read_dt(bus, MAX30102_FIFO_DATA, data,
				count * MAX30102_BYTES_PER_SAMPLE);
	if (ret) {
		return ret;
	}

	/* 5. Rebuild each sample: 3 bytes, most significant first, 18 data
	 *    bits with the top bit always at bit 17 (p. 14).
	 */
	for (size_t i = 0; i < count; i++) {
		const uint8_t *b = &data[i * MAX30102_BYTES_PER_SAMPLE];
		uint32_t raw = ((uint32_t)b[0] << 16) | ((uint32_t)b[1] << 8) | b[2];

		samples[i].ir_led_value = raw & MAX30102_FIFO_DATA_MASK;
	}

	return (int)count;
}

int max30102_stop(const struct i2c_dt_spec *bus)
{
	uint8_t mode;
	int ret;

	/* Read, change one bit, write: set SHDN and leave the mode alone, so
	 * start() can wake the chip with the same settings. Registers keep
	 * their values in shutdown (p. 18).
	 */
	ret = max30102_read_reg(bus, MAX30102_MODE_CONFIG, &mode);
	if (ret) {
		return ret;
	}

	return max30102_write_reg(bus, MAX30102_MODE_CONFIG, mode | MAX30102_MODE_SHDN);
}

int max30102_start(const struct i2c_dt_spec *bus)
{
	uint8_t mode = FIELD_PREP(MAX30102_MODE_MASK, MAX30102_MULTI_LED);
	uint8_t expected; /* SPO2_CONFIG as init wrote it */
	uint8_t actual;   /* SPO2_CONFIG once sampling has started */
	int ret;

	/* What init asked for: the chip hasn't changed it yet. */
	ret = max30102_read_reg(bus, MAX30102_SPO2_CONFIG, &expected);
	if (ret) {
		return ret;
	}

	/* 1. Valid mode but still asleep, so the FIFO pointers become
	 *    writable (p. 13) without the LED running yet.
	 */
	ret = max30102_write_reg(bus, MAX30102_MODE_CONFIG, mode | MAX30102_MODE_SHDN);
	if (ret) {
		return ret;
	}

	/* 2. Empty the FIFO so the first read starts from fresh data (p. 14). */
	ret = max30102_write_reg(bus, MAX30102_FIFO_WR_PTR, 0x00);
	if (ret) {
		return ret;
	}
	ret = max30102_write_reg(bus, MAX30102_OVF_COUNTER, 0x00);
	if (ret) {
		return ret;
	}
	ret = max30102_write_reg(bus, MAX30102_FIFO_RD_PTR, 0x00);
	if (ret) {
		return ret;
	}

	/* 3. Wake up: sampling starts now. */
	ret = max30102_write_reg(bus, MAX30102_MODE_CONFIG, mode);
	if (ret) {
		return ret;
	}

	/* The chip silently lowers a sample rate too high for the pulse width
	 * (p. 19). Tested 2026-12-22: SPO2_CONFIG 0x3F (3200 Hz, 411 us) read
	 * back unchanged until the mode was set, then became 0x37 (1000 Hz).
	 * With one slot it follows Table 12 (HR mode), not Table 11.
	 */
	ret = max30102_read_reg(bus, MAX30102_SPO2_CONFIG, &actual);
	if (ret == 0 && actual != expected) {
		ret = -ENOTSUP; /* rate and pulse width combination not allowed */
	}
	if (ret) {
		(void)max30102_stop(bus); /* don't leave the LED running on failure */
		return ret;
	}

	return 0;
}


int max30102_init(const struct i2c_dt_spec *bus, const struct max30102_config *cfg)
{
	uint8_t part_id;
	int ret;

	if (bus == NULL || cfg == NULL) {
		return -EINVAL; /* caller bug: nothing to work with */
	}

	/* Reject values outside each enum, so a bug can't quietly become a
	 * different setting. ir_current needs no check: 0x00-0xFF are all valid.
	 */
	if (cfg->sample_rate > MAX30102_SR_3200 ||
	    cfg->pulse_width > MAX30102_PW_411US_18BIT ||
	    cfg->adc_range > MAX30102_ADC_16384NA ||
	    cfg->sample_avg > MAX30102_AVG_32) {
		return -EINVAL;
	}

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

	/* 4. Apply settings. Sampling starts later, in max30102_start(). */
	uint8_t spo2_value = FIELD_PREP(MAX30102_SPO2_ADC_RGE, cfg->adc_range) |
			     FIELD_PREP(MAX30102_SPO2_SR, cfg->sample_rate) |
			     FIELD_PREP(MAX30102_SPO2_LED_PW, cfg->pulse_width);
	uint8_t fifo_value = FIELD_PREP(MAX30102_FIFO_SMP_AVE, cfg->sample_avg);
	uint8_t slot_value = FIELD_PREP(MAX30102_SLOT1, MAX30102_SLOT_LED_IR);

	/* Not read back here: the chip only lowers an invalid sample rate once
	 * sampling starts, so max30102_start() does that check.
	 */
	ret = max30102_write_reg(bus, MAX30102_SPO2_CONFIG, spo2_value);
	if (ret) {
		return ret;
	}

	ret = max30102_write_reg(bus, MAX30102_FIFO_CONFIG, fifo_value);
	if (ret) {
		return ret;
	}

	ret = max30102_write_reg(bus, MAX30102_LED2_PA, cfg->ir_current);
	if (ret) {
		return ret;
	}

	ret = max30102_write_reg(bus, MAX30102_MULTI_LED_SLOT_2_1, slot_value);
	if (ret) {
		return ret;
	}

	return 0; /* success */
}
