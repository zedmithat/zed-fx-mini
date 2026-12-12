# Third-party components

- STMicroelectronics supplies the STM32F7xx HAL, STM32746G-Discovery BSP, FT5336 and WM8994 drivers in STM32CubeF7 1.17.4. During the build, CMake adjusts the copy of the WM8994 header in the build directory to declare a 16-bit return value for `AUDIO_IO_Read`. [BSD-3-Clause](third-party/ST-BSD-3-Clause.txt)
- CMSIS and STM32F7xx device support come from Arm Limited and STMicroelectronics via STM32CubeF7. [Apache-2.0](third-party/Apache-2.0.txt)
- The [startup graphics](ui/zed_art.h) use existing ZED FX ONE artwork and Montserrat Medium glyphs. The generated file carries the SPDX identifier GPL-3.0-or-later. [GPL text](third-party/GPL-3.0-or-later.txt) · [Montserrat OFL](third-party/Montserrat-OFL.txt) · [Conversion tool](tools/import_zed_art.py)
- Obtain the original board STEP file, optional oak vector artwork and STM32CubeF7 package separately. The repository includes the compiled graphics table and the connector contours used for enclosure generation.

These notices apply to the listed components. A project-wide license has yet to be selected.
