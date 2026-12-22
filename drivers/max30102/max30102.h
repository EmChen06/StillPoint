/*
 * MAX30102 PPG sensor driver: public interface (the "menu").
 *
 * Only what main.c needs goes here. Register numbers belong in max30102.c.
 */

#ifndef MAX30102_H_
#define MAX30102_H_

#include <stddef.h>
#include <stdint.h>

#include <zephyr/drivers/i2c.h>

/* TODO: what does one sample contain? Define a struct for it. 
 *        The sample should include the IR LED value, dont need red since we are just measuring heart rate, not oxygen.
 */

 /**
 * A sample from the MAX30102 sensor.
 * Contains the value from the IR LED.
 */
struct max30102_sample {
    uint32_t ir_led_value; /* 18-bit value from the IR LED */
};

/* Settings main.c can choose. Each enum value equals the datasheet's
 * register code, so the driver only has to shift it into place, and
 * main.c never needs to know which bits it lands in.
 */

/* Samples per second (datasheet Table 6) */
enum max30102_sample_rate {
	MAX30102_SR_50 = 0,
	MAX30102_SR_100 = 1,
	MAX30102_SR_200 = 2,
	MAX30102_SR_400 = 3,
	MAX30102_SR_800 = 4,
	MAX30102_SR_1000 = 5,
	MAX30102_SR_1600 = 6,
	MAX30102_SR_3200 = 7,
};

/* LED pulse width, which also sets ADC resolution (Table 7).
 * Longer pulse: more resolution, but the LED is on longer and costs power.
 */
enum max30102_pulse_width {
	MAX30102_PW_69US_15BIT = 0,
	MAX30102_PW_118US_16BIT = 1,
	MAX30102_PW_215US_17BIT = 2,
	MAX30102_PW_411US_18BIT = 3,
};

/* ADC full-scale range in nA (Table 5) */
enum max30102_adc_range {
	MAX30102_ADC_2048NA = 0,
	MAX30102_ADC_4096NA = 1,
	MAX30102_ADC_8192NA = 2,
	MAX30102_ADC_16384NA = 3,
};

/* Samples averaged on the chip into one FIFO sample (Table 3) */
enum max30102_sample_avg {
	MAX30102_AVG_1 = 0, /* no averaging */
	MAX30102_AVG_2 = 1,
	MAX30102_AVG_4 = 2,
	MAX30102_AVG_8 = 3,
	MAX30102_AVG_16 = 4,
	MAX30102_AVG_32 = 5,
};

struct max30102_config {
	enum max30102_sample_rate sample_rate;
	enum max30102_pulse_width pulse_width;
	enum max30102_adc_range adc_range;
	enum max30102_sample_avg sample_avg;
	uint8_t ir_current; /* Table 8 code: about 0.2 mA per step, 0x1F = 6.2 mA typ */
};

/**
 * Check the sensor is present, reset it and apply cfg. Sampling does not
 * start until max30102_start().
 * Returns 0 on success, or a negative error code.
 */
int max30102_init(const struct i2c_dt_spec *bus, const struct max30102_config *cfg);

/* TODO: how does main.c start and stop sampling? 
    max30102_start() and max30102_stop() functions
    what you suggested earlier: start fills the FIFO with LED on, stop turns off LED and is in low power shutdown
*/

/**
 * Start sampling from the MAX30102 sensor.
 *
 * @param bus The I2C bus to use.
 * @return 0 on success, or a negative error code if there was an error.
 */
int max30102_start(const struct i2c_dt_spec *bus); 

/**
 * Stop sampling from the MAX30102 sensor.
 *
 * @param bus The I2C bus to use.
 * @return 0 on success, or a negative error code if there was an error.
 */
int max30102_stop(const struct i2c_dt_spec *bus); 


/* TODO: how does main.c get a batch of samples?
 *       - Who provides the array, and how does the driver know its size?
 *            => main.c provides the array and its size as parameters to a function since no dynamic memory needed
 *       - How does main.c learn how many samples arrived?
 *            => the function returns the number of samples read with negative number if there was an error
 *       - How does it find out that samples were lost?
 *            => the function returns a count through a pointer so we could still correct for lost samples
 */

/**
 * Read a batch of samples from the MAX30102 sensor.
 *
 * @param bus The I2C bus to use.
 * @param samples The array to store the samples in.
 * @param max_samples The maximum number of samples to read.
 * @param lost_samples A pointer to a variable that will be updated with the number of lost samples.
 * @return The number of samples read, or a negative error code if there was an error.
 */
 int max30102_read(const struct i2c_dt_spec *bus, struct max30102_sample *samples, size_t max_samples, size_t *lost_samples); 

#endif /* MAX30102_H_ */
