#include "bh1750.h"

#define BH1750_ADDR        (0x23u << 1)   /* ADDR ke GND */
#define BH1750_CMD_POWERON 0x01u
#define BH1750_CMD_CONT_H  0x10u          /* continuous H-resolution, 1 lx, ~120-180 ms */
#define BH1750_TIMEOUT_MS  20u            /* jangan HAL_MAX_DELAY */

static bool tx_cmd(I2C_HandleTypeDef *h, uint8_t c)
{
    return HAL_I2C_Master_Transmit(h, BH1750_ADDR, &c, 1, BH1750_TIMEOUT_MS) == HAL_OK;
}

bool bh1750_init(I2C_HandleTypeDef *h)
{
    return tx_cmd(h, BH1750_CMD_POWERON) && tx_cmd(h, BH1750_CMD_CONT_H);
}

bool bh1750_read_lux(I2C_HandleTypeDef *h, uint16_t *lux)
{
    uint8_t b[2];
    if (HAL_I2C_Master_Receive(h, BH1750_ADDR, b, 2, BH1750_TIMEOUT_MS) != HAL_OK) return false;
    uint32_t raw = ((uint32_t)b[0] << 8) | b[1];
    *lux = (uint16_t)((raw * 10u) / 12u);  /* raw / 1.2 */
    return true;
}
