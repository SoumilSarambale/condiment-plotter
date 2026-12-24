#ifndef CONFIG_H
#define CONFIG_H

#include <ti/devices/msp/msp.h>

// System clock
#define BUS_CLOCK_HZ          80000000
#define TIMG0_CLOCK_HZ        40000000

// Operating mode
// 0 = virtual testing
// 1 = physical motor testing
// 2 = calibrated gantry operation
#define PLOTTER_MODE          0
#define CALIBRATION_CONFIRMED 0
#define PRESET_DRY_RUN        0

#if PLOTTER_MODE == 2 && !CALIBRATION_CONFIRMED
#error "Confirm mechanical calibration before enabling Mode 2"
#endif

// Motor timing
#define MOTOR_TICK_US         20
#define MOTOR_MIN_PERIOD_US   10000
#define MOTOR_MAX_PERIOD_US   10000
#define MOTOR_RAMP_US         40
#define GANTRY_MAX_PERIOD_US  10000000

// X motor
#define X_STEP                (1 << 16)
#define X_DIR                 (1 << 21)
#define X_STEP_INDEX          IOMUX_PINCM38
#define X_DIR_INDEX           IOMUX_PINCM46

// Y motor
#define Y_STEP                (1 << 2)
#define Y_DIR                 (1 << 3)
#define Y_STEP_INDEX          IOMUX_PINCM7
#define Y_DIR_INDEX           IOMUX_PINCM8

// Syringe motor
#define S_STEP                (1 << 4)
#define S_DIR                 (1 << 15)
#define S_STEP_INDEX          IOMUX_PINCM9
#define S_DIR_INDEX           IOMUX_PINCM37

// Heartbeat LED
#define HEARTBEAT_PIN         (1 << 23)
#define HEARTBEAT_INDEX       IOMUX_PINCM53

// HiLetgo ST7735 LCD
#define LCD_CS                (1 << 27)
#define LCD_SCK               (1 << 17)
#define LCD_MOSI              (1 << 18)
#define LCD_DC                (1 << 13)
#define LCD_RESET             (1 << 24)

#define LCD_CS_INDEX          IOMUX_PINCM60
#define LCD_SCK_INDEX         IOMUX_PINCM39
#define LCD_MOSI_INDEX        IOMUX_PINCM40
#define LCD_DC_INDEX          IOMUX_PINCM35
#define LCD_RESET_INDEX       IOMUX_PINCM54

#define LCD_WIDTH             128
#define LCD_HEIGHT            160

// Joystick ADC
#define JOY_X_INDEX           IOMUX_PINCM47
#define JOY_Y_INDEX           IOMUX_PINCM52   // PB24 on LaunchPad

#define JOY_X_CHANNEL         7
#define JOY_Y_CHANNEL         5

#define JOY_MIN_X             0
#define JOY_CENTER_X          2048
#define JOY_MAX_X             4095

#define JOY_MIN_Y             0
#define JOY_CENTER_Y          2048
#define JOY_MAX_Y             4095

#define JOY_DEADZONE          250

#define JOY_X_SIGN            1
#define JOY_Y_SIGN            1

// Joystick pushbutton
#define JOY_SW_PIN            (1 << 7)
#define JOY_SW_INDEX          IOMUX_PINCM14

// Pushbuttons
#define DISPENSE_PIN          (1 << 8)
#define DISPENSE_INDEX        IOMUX_PINCM19

#define UP_PIN                (1 << 9)
#define UP_INDEX              IOMUX_PINCM20

#define DOWN_PIN              (1 << 12)
#define DOWN_INDEX            IOMUX_PINCM34

#define SELECT_PIN            (1 << 14)
#define SELECT_INDEX          IOMUX_PINCM36

#define BUTTON_ACTIVE_LOW_MASK JOY_SW_PIN

// ESP8266 - disabled
#define ESP_PINS_CONFIRMED    0

#define ESP_TX_INDEX          IOMUX_PINCM21
#define ESP_RX_INDEX          IOMUX_PINCM22

#define ESP_RESET_PIN         (1 << 25)
#define ESP_RESET_INDEX       IOMUX_PINCM55

#define UART_BAUD             115200
#define UART_CLOCK_HZ         40000000

// Gantry calibration
#define GANTRY_X_STEPS_MM     40.0f
#define GANTRY_Y_STEPS_MM     40.0f

#define GANTRY_WIDTH_MM       5.0f
#define GANTRY_HEIGHT_MM      5.0f

#define GANTRY_X_SIGN         1
#define GANTRY_Y_SIGN         1

// Syringe calibration
#define SYRINGE_STEPS_MM      40.0f
#define SYRINGE_DIAMETER_MM   10.0f
#define SYRINGE_TRAVEL_MM     5.0f

#define SYRINGE_SIGN          1

// Operating speeds
#define DEFAULT_SPEED_MM_S    2.0f
#define MAX_SPEED_MM_S        2.0f
#define JOG_SPEED_MM_S        2.0f

// Condiment dispensing
#define DEFAULT_FLOW_UL_MM    3.0f
#define MAX_FLOW_UL_MM        15.0f

#define MANUAL_FLOW_UL_S      10.0f
#define PRIME_UL              20.0f
#define RETRACT_UL            5.0f

// Pattern dimensions and placement
#define PATTERN_WIDTH_MM      3.0f
#define PATTERN_HEIGHT_MM     2.0f

#define PATTERN_X_MM          1.0f
#define PATTERN_Y_MM          1.0f

// System timing
#define REMOTE_LEASE_MS       350
#define INPUT_INTERVAL_MS     10
#define LCD_INTERVAL_MS       150

#endif