---
layout: default
title: Creating the First Diff
parent: Branches
grand_parent: Source Code
nav_order: 3
---

# Creating the First Diff

To create the device after branching off the new device branch, the first thing to be applied should be a single commit containing all of the changes to set up this new device.

The work can be done in more than one commit and then rebased and squashed into a single commit. The reason for having only a single commit to start is that it drives the version counting, and having multiple commits would cause the first version to be larger than 1.0.0, for example.

There are a number of things that must be filled out in the core Vortex Engine code for a device to be workable.

Going through a chromadeck diff, for example, these are the things I encountered while developing the Axon diff.

## Build Files

 - First, the main workflow file `.github/workflows/x_build.yml`
 - The primary Makefile for device builds
 - The Makefiles for VortexLib and VortexCLI
 - The creation of an .ino file for Arduino builds
 - The Doxyfile needs the `OUTPUT_DIRECTORY` field updated

## Source Code

Moving into the actual source code:

 - Button.cpp/h and Buttons.cpp/h may need updates if the number of buttons is different
 - LedTypes needs the Leds enum updated to match the number of LEDs
 - Leds.cpp needs to be updated to drive the LEDs, mainly `Leds::init()` and `Leds::update()`
 - Log.cpp might need updating to access logging, depending on the device type
 - Memory.cpp/h may be unnecessary on modern systems like ESP
 - Menu.cpp/h may need improvements to support various LED selections before entering menus

### Menus

Moving into the menus:

 - Most menus will need to be specifically checked, but some menus will still work
 - The randomizer menu is mostly agnostic and should work with minimal changes
 - Menus.cpp might need updates if there is a different number of buttons

### Modes and Patterns

The default modes should be updated for the device, based on the max number of modes and number of LEDs.

Some individual multi-LED patterns may need updating if their appearance is not suitable.

### Serial, Storage and Time

Sometimes Serial.cpp/h needs updating, depending on the device and how well serial works.

Storage.cpp/h needs to be updated to use the storage APIs available for the device. Any ESP device should have similar storage code.

TimeControl may need updates if it's an ESP device, along with Button, for `delayMicrosecondsCancellable` to work.

This is primarily used when sending LiFi, to allow cancelling the send while inside the transmit loop.

### Configuration

Next are the configuration changes in VortexConfig.h:

 - The device name needs to be updated (`VORTEX_NAME`)
 - `MAX_MODES` needs to be set for the device hardware
 - Check similar devices for any other important config changes

### VortexEngine.cpp

Next is VortexEngine.cpp, the heart of the project. This file needs to be updated to initialize any new components.

For example, Bluetooth or IR need to be initialized here if they aren't already.

This file is where all the main logic happens, so any main logic changes need to happen here.

Refer to other similar devices for guidance on changing this file.

### New Files

You might need to add files like Bluetooth.cpp/h, as they aren't in the core.

I think I will make an ESP base that all ESP devices can branch from in the future.

## Tests

Lastly, the tests need to be re-recorded and zipped, which can be done via the `record_tests.sh` script.

That should mostly conclude all the changes necessary to create the initial diff for the device.

## Testing and Saving Your Work

{: .important }
Now, before pushing this first commit to the new branch -- TEST IT!

Upload, test, fix, commit, rebase.

Creating the first device will take a lot of trial and error, so constantly review the diff against other devices.

Constantly test and make sure everything is working.

If you need to save your work and come back another day, put it in a branch. Do not push the device branch yet!

If you add a new commit, you can rebase and fix it up into the previous commit.

That way there is only one initial commit for the device, which is important for later.

## Initial Version Tag

The last step is setting the initial version tag for this new device, which is important.
