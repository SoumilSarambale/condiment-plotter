#ifndef PLOTTER_SPI_H
#define PLOTTER_SPI_H

#include <stdint.h>
#include <stdbool.h>

void SPI1_Init(void);

void TFT_OutCommand(uint32_t command);
void TFT_OutData(uint32_t data);

bool SPI1_Healthy(void);

#endif