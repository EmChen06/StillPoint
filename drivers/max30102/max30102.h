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

/* Check the sensor is present and get it ready.
 * Returns 0 on success, or a negative error code.
 */
int max30102_init(const struct i2c_dt_spec *bus);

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
