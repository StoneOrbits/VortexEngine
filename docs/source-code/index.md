---
layout: default
title: Source Code
nav_order: 6
---

# Source Code

The source code for Vortex Engine is entirely on github [here](https://github.com/StoneOrbits/VortexEngine)

A fine balance must be made between readability and hardware requirements of the various devices, despite the
restrictive environment of some devices Vortex Engine strives to be a readable and well documented project.

## Source Code Layout

This chart shows how the engine fits together, from the code that starts it down to the hardware it runs on.

The parts above the red band come from the core and mostly stay the same on every device. The red boxes are the connection points, where each device plugs in its own hardware. Pick a device to see what it uses at each one.

{::nomarkdown}
{% include engine-map.html %}
{:/nomarkdown}

### Connection Points

Making a new device is mainly filling in these seven parts for its board. All of the files are in `VortexEngine/src`.

| Part | Files | What to fill in |
|---|---|---|
| Buttons | `Buttons/Buttons.h`, `Buttons.cpp`, `Button.cpp` | The number of buttons, the pin of each, and how to read whether it's pressed |
| Wireless | `Wireless/IRConfig.h`, `VLConfig.h`, and the sender and receiver files | The infrared and light sensor pins, and how to send and receive. Turn off what the device lacks with the `IR_ENABLE_` and `VL_ENABLE_` settings in `VortexConfig.h` |
| Serial | `Serial/Serial.cpp` | How to detect a connected editor, and read and write bytes |
| Storage | `Storage/Storage.cpp`, `VortexConfig.h` | How to save and load a mode slot, with `MAX_MODES` and `MAX_MODE_SIZE` set to fit the chip |
| Leds | `Leds/LedTypes.h`, `Leds.cpp` | The list of LEDs, and how to send their colors and brightness to the hardware |
| Time | `Time/TimeControl.cpp` | A steady microsecond clock and the delays |
| Power | `VortexEngine.cpp`, `Buttons/Button.cpp` | How to cut power to the LEDs, sleep the chip, and wake it with the button |

Code that only runs on the device goes inside `#ifdef VORTEX_EMBEDDED`. The `VORTEX_LIB` code should be left alone, because it lets the same engine run on a computer for lightshow.lol and the tests.

For the full process, see [Creating a New Device]({{ site.baseurl }}{% link source-code/branches/creating-a-device.md %}) and [Creating the First Diff]({{ site.baseurl }}{% link source-code/branches/first-device-diff.md %}).

## Doxygen Documentation

You can find generated Doxygen documentation for all devices and the core here

 - [Core](core)
 - [Desktop](desktop)
 - [Gloves](gloves)
 - [Orbit](orbit)
 - [Handle](handle)
 - [Duo](duo)
 - [Chromadeck](chromadeck)
 - [Spark](spark)

