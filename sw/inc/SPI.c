#include "Config.h"
#include <SPI.h>
#include "../inc/Clock.h"

volatile uint32_t debugSPIBytes;

static bool healthy;

void SPI1_Init(void){

    healthy = true;
    debugSPIBytes = 0;

    SPI1->GPRCM.RSTCTL = 0xB1000003;
    SPI1->GPRCM.PWREN = 0x26000001;

    Clock_Delay(24);

    GPIOA->DOUTSET31_0 = LCD_CS | LCD_RESET;
    GPIOA->DOUTCLR31_0 = LCD_DC;

    IOMUX->SECCFG.PINCM[LCD_CS_INDEX] = 0x81;
    IOMUX->SECCFG.PINCM[LCD_DC_INDEX] = 0x81;
    IOMUX->SECCFG.PINCM[LCD_RESET_INDEX] = 0x81;

    GPIOA->DOESET31_0 = LCD_CS | LCD_DC | LCD_RESET;

    IOMUX->SECCFG.PINCM[LCD_SCK_INDEX] = 0x83;
    IOMUX->SECCFG.PINCM[LCD_MOSI_INDEX] = 0x83;

    SPI1->CLKSEL = SPI_CLKSEL_SYSCLK_SEL_ENABLE;
    SPI1->CLKDIV = 0;

    SPI1->CTL1 = SPI_CTL1_CP_ENABLE |
                 SPI_CTL1_MSB_ENABLE;

    SPI1->CTL0 = SPI_CTL0_DSS_DSS_8 |
                 SPI_CTL0_FRF_MOTOROLA_3WIRE |
                 SPI_CTL0_SPO_LOW |
                 SPI_CTL0_SPH_FIRST;

    SPI1->CLKCTL = 15;

    SPI1->CTL1 |= SPI_CTL1_ENABLE_ENABLE;

    GPIOA->DOUTCLR31_0 = LCD_RESET;
    Clock_Delay1ms(20);

    GPIOA->DOUTSET31_0 = LCD_RESET;
    Clock_Delay1ms(120);
}

static bool Transfer(uint8_t data){

    if(!healthy)
        return false;

    uint32_t timeout = 10000;

    while(!(SPI1->STAT & SPI_STAT_TNF_MASK) &&
          --timeout){}

    if(!timeout){
        healthy = false;
        return false;
    }

    SPI1->TXDATA = data;

    timeout = 10000;

    while((SPI1->STAT & SPI_STAT_RFE_MASK) &&
          --timeout){}

    if(!timeout){
        healthy = false;
        return false;
    }

    (void)SPI1->RXDATA;

    timeout = 10000;

    while((SPI1->STAT & SPI_STAT_BUSY_MASK) &&
          --timeout){}

    if(!timeout){
        healthy = false;
        return false;
    }

    debugSPIBytes++;
    return true;
}

void TFT_OutCommand(uint32_t command){

    GPIOA->DOUTCLR31_0 = LCD_DC;
    GPIOA->DOUTCLR31_0 = LCD_CS;

    Transfer((uint8_t)command);

    GPIOA->DOUTSET31_0 = LCD_CS;
}

void TFT_OutData(uint32_t data){

    GPIOA->DOUTSET31_0 = LCD_DC;
    GPIOA->DOUTCLR31_0 = LCD_CS;

    Transfer((uint8_t)data);

    GPIOA->DOUTSET31_0 = LCD_CS;
}
bool SPI1_Healthy(void){
    return healthy;
}
