# NXP Application Code Hub
[<img src="https://mcuxpresso.nxp.com/static/icon/nxp-logo-color.svg" width="100"/>](https://www.nxp.com)

## FRDM-RW612 Voice Intelligent Technology on Zephyr RTOS
This demo shows how to integrate NXP's [Voice Intelligent Technology (VIT)](https://www.nxp.com/design/software/embedded-software/voice-intelligent-technology:VOICE-INTELLIGENT-TECHNOLOGY?tid=vanvit) library with Zephyr RTOS in a basic hello world example which allows you to control the on board RGB LED and trigger serial terminal prints with voice commands.

This demo uses our free [VIT Wake Word and Voice Command Engines](https://www.nxp.com/design/design-center/software/embedded-software/voice-intelligent-technology-wake-word-and-voice-command-engines:VOICE-INTELLIGENT-TECHNOLOGY) available through the MCUXpresso SDK and [online model tool](https://vit.nxp.com/). These engines are excellent for easily customized wake words and basic voice control for rapid prototyping and quick development cycles where natural language understanding isn’t required.

If your application requires more natural language understanding functionality, contact your local NXP representative or email Voice@nxp.com to get started with [VIT Speech to Intent](https://www.nxp.com/design/design-center/software/embedded-software/voice-intelligent-technology-speech-to-intent-engine:VIT-SPEECH-TO-INTENT)

To add VIT to your own Zephyr project you can copy the VIT folder, the boards folder with the necesary overlay, and the src folder with the implematation of the app for this demo and added to your existing application. Aditionally make sure the top CMakeLists.txt includes the following:

```cmake
target_include_directories(app PRIVATE VIT)
target_include_directories(app PRIVATE src)
target_include_directories(app PRIVATE VIT/Inc)

add_subdirectory(VIT)
target_link_libraries(app PRIVATE VITlib)
```

and your prj.conf has the following:

```conf
CONFIG_AUDIO=y
CONFIG_AUDIO_DMIC=y
CONFIG_LOG=y

# PDM interface configuration
CONFIG_CLOCK_CONTROL=y

# Memory configuration for audio buffers
CONFIG_MAIN_STACK_SIZE=8192
CONFIG_HEAP_MEM_POOL_SIZE=64000

# Enable DMA
CONFIG_DMA=y

# Enable all CMSIS DSP modules
CONFIG_CMSIS_DSP=y
CONFIG_CMSIS_DSP_MATRIX=y
CONFIG_CMSIS_DSP_TRANSFORM=y
CONFIG_CMSIS_DSP_STATISTICS=y
CONFIG_CMSIS_DSP_FILTERING=y
CONFIG_CMSIS_DSP_CONTROLLER=y
CONFIG_CMSIS_DSP_INTERPOLATION=y
CONFIG_CMSIS_DSP_BAYES=y
CONFIG_CMSIS_DSP_DISTANCE=y
CONFIG_CMSIS_DSP_SVM=y
```

## Alternative integration
You can also use the repo version of the library in the SDK by using the CMakeLists.txt and Kconfig files available [here](https://github.com/nxp-mcuxpresso/VIT/tree/release/24.12.00/zephyr)

## Managing Zephyr repo with west

This demo uses west to clone the needed version of the Zephyr repository, which will clone the whole repo.

If you wish to use your own Zephyr repo or want more information on how to clone Zephyr RTOS demos refer to this ACH entry: [Create Zephyr app repo](https://github.com/nxp-appcodehub/dm-create-zephyr-app-repo/tree/main)

------

#### Boards: FRDM-RW612
#### Categories: Voice, RTOS, Tools
#### Peripherals: UART, GPIO
#### Toolchains: VS Code

## Table of Contents
1. [Software](#step1)
2. [Hardware](#step2)
3. [Setup](#step3)
4. [Results](#step4)
5. [FAQs](#step5) 
6. [Support](#step6)
7. [Release Notes](#step7)

## 1. Software<a name="step1"></a>
- MCUXpresso For VS Code extension
- VIT_CM33_RW61X Library V4.10.00
- Zephyr Repository V4.2.0
- [FRDM-RW612 VIT on Zephyr RTOS Demo project](/hello_world_VIT/)

## 2. Hardware<a name="step2"></a>
### Configurable Digital Microphone Board
#### 8CH-DMIC

[<p align="center"><img src="https://www.nxp.com/assets/images/en/dev-board-image/X-8CH-DMIC_TOP.jpg" width="600"/>](https://www.nxp.com/design/design-center/development-boards-and-designs/i-mx-evaluation-and-development-boards/configurable-digital-microphone-board:8CH-DMIC)

##### 8CH-DMIC configuration:
<li>Connect 1-2 jumpers J3/J4/J8/J9/J12
<li>Connect 1-2 jumper J5/J14/J15
<li>Disconnect the rest of the jumpers</li>

### FRDM RW612 Board

## 3. Setup<a name="step3"></a>

#### DMICs:

<li>Connect pin 3 of DMIC board into pin 7 of header J4 of the FRDM-RW612.
<li>Connect pin 4 of DMIC board into pin 9 of header J4 of the FRDM-RW612.
<li>Connect pin 11 of DMIC board into pin 14 of header J3 of the FRDM-RW612 (GND).
<li>Connect pin 1 of DMIC board into pin 8 of header J3 of the FRDM-RW612 (3.3V).</li>

#### How to run

1. Connect the FRDM-RW612 Board with the USB-C cable to your computer.
2. Import the project into MCUXpresso for VS Code and flash the application.
3. Open a serial terminal.
4. Run demo.
5. Interact with the demo via voice commands.

#### WakeWords supported

<li>Hey NXP
<li>Hey Zephyr
<li>Hey VIT</li>

#### Voice Command examples

```txt
   Hey NXP,      HI
   Hey VIT,      HELLO
   Hey Zephyr,   GOODBYE
   Hey NXP,      BLUE LIGHT
   Hey NXP,      RED LIGHT
   Hey Zephyr,   GREEN LIGHT
   Hey NXP,      WHITE LIGHT
   Hey VIT,      TELL ME SOMETHING
   Hey NXP,      TURN THE LIGHT OFF
   Hey VIT,      RANDOM NUMBER
```

## 4. Results<a name="step4"></a>

Once the demo is running on your board, on the serial terminal you should see the WakeWords, Commands supported and VIT model information printed on the screen:

```md
  Wake Words supported:
   'HEY NXP'
   'HEY ZEPHYR'
   'HEY VIT'
  Voice commands supported:
   'HI'
   'HELLO'
   'GOODBYE'
   'BLUE LIGHT'
   'RED LIGHT'
   'GREEN LIGHT'
   'WHITE LIGHT'
   'TELL ME SOMETHING'
   'TURN THE LIGHT OFF'
   'RANDOM NUMBER'

  VIT Lib Info
  VIT LIB Release: 0x40a00
  VIT Features supported by the lib: 0x000e
  Number of channels supported by VIT lib: 1
  VITMemoryTable.Region[SLOW_DATA VITMemoryTable.Region[FAST_DATA VITMemoryTable.Region[FAST_COEF VITMemoryTable.Region[TEMP_FAST VIT_MODEL_IN_RAM @ 0x1801bd00 Size = 329.7 kB

[VIT] Started
```

You will also see the db information of 2 channels of DMICs which helps make sure they are properly connected and that the signal is going through correctly. Aditionally when you trigger a WakeWord and a Command you will see if they were properly identified by VIT and the corresponding action on the terminal or the RGB LED on the FRDM Board:

[<p align="center"><img src="Images/SerialTerminal1.png" width="500"/></p>](Images/SerialTerminal1.png)

[<p align="center"><img src="Images/Zephyr_VIT_demo.webp" width="500"/></p>](Images/Zephyr_VIT_demo.webp)

## 5. FAQs<a name="step5"></a>

No FAQs have been identified for this project.

## 6. Support<a name="step6"></a>

#### Project Metadata

<!----- Boards ----->
[![Board badge](https://img.shields.io/badge/Board-FRDM&ndash;RW612-blue)]()

<!----- Categories ----->
[![Category badge](https://img.shields.io/badge/Category-VOICE-yellowgreen)](https://mcuxpresso.nxp.com/appcodehub?category=voice)
[![Category badge](https://img.shields.io/badge/Category-RTOS-yellowgreen)](https://mcuxpresso.nxp.com/appcodehub?category=rtos)
[![Category badge](https://img.shields.io/badge/Category-TOOLS-yellowgreen)](https://mcuxpresso.nxp.com/appcodehub?category=tools)

<!----- Peripherals ----->
[![Peripheral badge](https://img.shields.io/badge/Peripheral-UART-yellow)](https://mcuxpresso.nxp.com/appcodehub?peripheral=uart)
[![Peripheral badge](https://img.shields.io/badge/Peripheral-GPIO-yellow)](https://mcuxpresso.nxp.com/appcodehub?peripheral=gpio)

<!----- Toolchains ----->
[![Toolchain badge](https://img.shields.io/badge/Toolchain-VS%20CODE-orange)](https://mcuxpresso.nxp.com/appcodehub?toolchain=vscode)

Questions regarding the content/correctness of this example can be entered as Issues within this GitHub repository.

>**Warning**: For more general technical questions regarding NXP Microcontrollers and the difference in expected functionality, enter your questions on the [NXP Community Forum](https://community.nxp.com/)

[![Follow us on Youtube](https://img.shields.io/badge/Youtube-Follow%20us%20on%20Youtube-red.svg)](https://www.youtube.com/NXP_Semiconductors)
[![Follow us on LinkedIn](https://img.shields.io/badge/LinkedIn-Follow%20us%20on%20LinkedIn-blue.svg)](https://www.linkedin.com/company/nxp-semiconductors)
[![Follow us on Facebook](https://img.shields.io/badge/Facebook-Follow%20us%20on%20Facebook-blue.svg)](https://www.facebook.com/nxpsemi/)
[![Follow us on Twitter](https://img.shields.io/badge/X-Follow%20us%20on%20X-black.svg)](https://x.com/NXP)

## 7. Release Notes<a name="step7"></a>
| Version | Description / Update                           | Date                        |
|:-------:|------------------------------------------------|----------------------------:|
| 1.0     | Initial release on Application Code Hub        | February 27<sup>th</sup> 2026 |

<small>
<b>Trademarks and Service Marks</b>: There are a number of proprietary logos, service marks, trademarks, slogans and product designations ("Marks") found on this Site. By making the Marks available on this Site, NXP is not granting you a license to use them in any fashion. Access to this Site does not confer upon you any license to the Marks under any of NXP or any third party's intellectual property rights. While NXP encourages others to link to our URL, no NXP trademark or service mark may be used as a hyperlink without NXP’s prior written permission. The following Marks are the property of NXP. This list is not comprehensive; the absence of a Mark from the list does not constitute a waiver of intellectual property rights established by NXP in a Mark.
</small>
<br>
<small>
NXP, the NXP logo, NXP SECURE CONNECTIONS FOR A SMARTER WORLD, Airfast, Altivec, ByLink, CodeWarrior, ColdFire, ColdFire+, CoolFlux, CoolFlux DSP, DESFire, EdgeLock, EdgeScale, EdgeVerse, elQ, Embrace, Freescale, GreenChip, HITAG, ICODE and I-CODE, Immersiv3D, I2C-bus logo , JCOP, Kinetis, Layerscape, MagniV, Mantis, MCCI, MIFARE, MIFARE Classic, MIFARE FleX, MIFARE4Mobile, MIFARE Plus, MIFARE Ultralight, MiGLO, MOBILEGT, NTAG, PEG, Plus X, POR, PowerQUICC, Processor Expert, QorIQ, QorIQ Qonverge, RoadLink wordmark and logo, SafeAssure, SafeAssure logo , SmartLX, SmartMX, StarCore, Symphony, Tower, TriMedia, Trimension, UCODE, VortiQa, Vybrid are trademarks of NXP B.V. All other product or service names are the property of their respective owners. © 2021 NXP B.V.
</small>