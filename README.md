# Condiment Plotter

An automatic hot dog condiment dispenser built as a team project for **ECE445L Embedded Systems Laboratory at The University of Texas at Austin**.

The system uses an MSPM0G3507 microcontroller to coordinate an X/Y gantry and a motorized syringe. Users calibrate the usable area with a joystick, select a dispensing pattern on an LCD, and let the system draw the design before returning to the calibrated center.

## Demo

**[View the project demonstration (.mov)](docs/media/condiment-plotter-demo.mov)** · **[Download the original video](docs/media/condiment-plotter-demo.mov?raw=true)**

If the video does not play in your browser, download it and open it locally.

## Main features

- **Interactive calibration:** record the four boundaries of the hot dog and the syringe's full and empty positions using the joystick and pushbuttons.
- **Automatic patterns:** select straight, zigzag, wave, crosshair, or swirl designs scaled to the calibrated area.
- **Free draw:** manually steer the gantry with the joystick while dispensing.
- **Coordinated motion:** synchronize the X, Y, and syringe motors using timer driven stepping and acceleration ramps.
- **LCD interface:** display calibration prompts, pattern choices, dispensing progress, and reload screens.
- **Center return and reload:** return to the calibrated center after a completed design and retract the syringe to its recorded full position when reloading.

## Hardware and software

| Component | Role |
|---|---|
| MSPM0G3507 at 80 MHz | Application control and motion scheduling |
| Three stepper motors with DRV8825 drivers | X axis, Y axis, and syringe advancement |
| ST7735 128 × 160 LCD | User interface over hardware SPI |
| Analog joystick and three pushbuttons | Manual movement, calibration, and menu control |
| Embedded C and Code Composer Studio | Firmware implementation and development |
| KiCad | Circuit schematics and PCB design |

The foreground handles calibration, input filtering, path planning, and display updates. A 10 kHz SysTick interrupt drives the motor step outputs, with acceleration profiles and coordinated integer stepping implemented in the motion module.

## Explore the project

- [Application firmware](sw/src/main.c): calibration, controls, pattern generation, and system state.
- [Motion control](sw/src/Motion.c): coordinated stepping and acceleration ramps.
- [Joystick input](sw/src/Joystick.c): ADC acquisition, filtering, and center calibration.
- [LCD interface](sw/src/Display.c) and [graphics](sw/src/Art.c): prompts, menus, and animations.
- [Hardware design](hw/ECE445L_Lab7): KiCad schematics, PCB layout, and Gerbers.
- [Mechanical CAD](output_v5): Fusion 360 and STEP models of the mechanism.

This portfolio copy includes the active project firmware and required driver files, hardware design, mechanical CAD, and demo video. Existing author notices and driver attribution are preserved in the source files.
