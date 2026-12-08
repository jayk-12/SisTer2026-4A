#ifndef BH1750_H
#define BH1750_H
#include <stdint.h>
#include <stdbool.h>
#include "stm32f1xx_hal.h"

bool bh1750_init(I2C_HandleTypeDef *h);                 /* power on + continuous H-res */
bool bh1750_read_lux(I2C_HandleTypeDef *h, uint16_t *lux);
#endif
