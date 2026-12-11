---
layout: default
title: Creating the First Diff
parent: Branches
grand_parent: Source Code
nav_order: 3
---

# Creating the First Diff

{: .warning }
This page is a work in progress. It is being written as a walkthrough of creating the Axon device, which isn't finished yet, so some steps may be incomplete or change.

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

New hardware can mean entirely new systems too: Axon adds behaviour and accelerometer code (`src/Behaviours/` and the accel work) that no other device has yet.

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

### How the Version Is Found

Every build works out its version in the 'Determine Version and Build Number' step of the device's build YML:

1. It lists every tag ending in the device's `BRANCH_SUFFIX`, for example `git tag --list "*a"` for axon.
2. It takes the highest one, for example `1.5a`, which gives the major and minor version `1.5`.
3. It counts the commits from that tag to the commit being built, which gives the build number.

So the commit the tag is placed on is version `1.5.0`, the next commit is `1.5.1`, and so on. Until the device has a tag, its builds fall back to version `0.1.x`.

### Choosing the Version

Tags are `major.minor` followed by the branch suffix, with no build number.

Chromadeck and Spark both started at the core's version at the time (`1.2c` and `1.2s`, when the core was `1.2`), so they lined up with every other device from their first build. Starting the new device at the latest core tag does the same; check it with:

```
git tag --list | grep -E '^[0-9]+\.[0-9]+$' | sort -V | tail -n1
```

{: .warning }
Before tagging, make sure the suffix doesn't match any existing tag: `git tag --list "*a"` must print nothing. If it prints another device's tags, the two devices will read each other's versions.

### Placing the Tag

The tag goes on the device branch after the setup pull request has been merged into it, so the first commit on the official device branch is the `.0` build:

```
git switch axon
git pull
git tag 1.5a
git push origin 1.5a
```

Pushing a tag doesn't start a build, and the build for the merge already ran before the tag existed, so it was versioned `0.1.x`. To get a correctly versioned first release:

1. Merge the setup pull request **without** the `deploy` label.
2. Push the tag as above.
3. Add the `deploy` label to the merged pull request, then re-run the workflow run for the merge from the Actions page. The re-run fetches the tags again, so it builds and deploys `1.5.0`.

See [Automated Builds and Deployment]({{ site.baseurl }}{% link source-code/building.md %}#automated-builds-and-deployment) for more on deploying.

### Future Version Bumps

When the minor version is increased later, every device is tagged at once with the `create_tags.sh` script from `daniel/scripts_backup`, and a tag placed on the wrong commit can be redone with `move_tags.sh`. Add the new device to both scripts so it gets tagged with the rest (see the next section).

## After the Device Is Created

Once the device branch exists, is tagged, and has deployed, a few things outside the device branch need to know about it:

- **README:** add the device and its build badge to the README in the master branch.
- **Vortex Community:** add the 512x512 icons for the Downloads page.
- **Scripts:** the scripts in `daniel/scripts_backup` have hard-coded device lists, so add the new branch to `create_tags.sh`, `move_tags.sh`, `reintegrate_commit.sh`, `gendiffs.sh`, `rebase_all.sh`, `pullall.sh`, and `pushall.sh`, and to `reintegrate_as_branch.sh`.
- **Doxygen docs:** on the `gh-pages` branch, add the device to `pull_branch_docs.sh`, to the `include` list in `docs/_config.yml`, and to the Doxygen links on the [Source Code]({{ site.baseurl }}{% link source-code/index.md %}) page.
- **Device docs:** add a page for the device to the [Vortex Devices Section]({{ site.baseurl }}{% link vortex-devices/index.md %}).
- **Reintegration:** from now on, the device is one of the branches that core changes are reintegrated into; see [Reintegrating Changes]({{ site.baseurl }}{% link source-code/branches/reintegrating-changes.md %}).
