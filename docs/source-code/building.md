---
layout: default
title: Building
nav_order: 9
parent: Source Code
---

# Building Vortex Engine

The steps to build Vortex Engine differ based on the device/branch you are targeting.

If you have access to Linux, this is the easiest way to build for the target device.

Alternatively windows is available but significantly more complicated and less supported.

## Common Build Steps

Whether building for Linux or Windows the first few steps are universal.

First checkout the repository:

```
git clone https://github.com/StoneOrbits/VortexEngine.git
```

Then switch to the desired device branch:
```
cd VortexEngine
git switch duo
```
Read more about the branches [here]({{ site.baseurl }}{% link source-code/branches.md %})

## Linux Build Steps
The following steps should work on Linux (Ubuntu/debian)

Run the install dependencies make target
```
make install
```

This should install all the required build dependencies to build the device.

Now run the build:
```
make
```

### Building Duo Example
After running make the output should end with something like this:

```
$ make
"C:/Program Files (x86)/Atmel/Studio/7.0/toolchain/avr8/avr8-gnu-toolchain/bin/"/avr-objdump --disassemble --source --line-numbers --demangle --section=.text vortex.elf > vortex.lst
"C:/Program Files (x86)/Atmel/Studio/7.0/toolchain/avr8/avr8-gnu-toolchain/bin/"/avr-nm --numeric-sort --line-numbers --demangle --print-size --format=s vortex.elf > vortex.map
chmod +x avrsize.sh
./avrsize.sh vortex.elf 0x7e00
Success! Program uses 32150/32768 or 0x7d96/0x8000 bytes of flash space (98.11%)
Global variables use 167/2048 or 0xa7/0x800 bytes of SRAM (8.15%)
== Success building Duo v1.5.14 ==
```

This should produce several files, the important one is **vortex.bin**

From here, with a **Chromadeck** and **Chromalink**, use the **Flash Custom Firmware** option on [lightshow.lol](https://lightshow.lol) to flash a Duo with **vortex.bin**

Congratulations the Duo is now running a custom firmware

## Building Other Devices

Other devices are slightly more complicated, reachout on [discord]({{ site.baseurl }}{% link support/index.md %})

## Windows Build Steps
This is quite a pain and not really worth documenting, it would be easier to automate this with similar commands to Linux than to document the current process.

If you really need to build on Windows just join the [discord]({{ site.baseurl }}{% link support/index.md %}) and ask, I'll be happy to help.

## Automated Builds and Deployment

Every device branch has its own GitHub Actions workflow in `.github/workflows/`, for example `duo_build.yml` on the **duo** branch. More about how these workflows are set up for a new device can be found in [Creating a New Device]({{ site.baseurl }}{% link source-code/branches/creating-a-device.md %}).

### When Builds Run

A device workflow runs when:

- A commit is pushed to the device branch, for example merging a pull request into **duo**
- A pull request is opened or updated that targets the device branch

Pushing a personal branch like `yourname/duo/some-fix` on its own does not run anything; open a pull request into the device branch to get a build.

Each run versions, tests, and builds the device, and the built files can be downloaded from the run's page on GitHub under **Artifacts**. This is the easiest way to get a build without setting up a toolchain.

### Deploying

A deploy uploads the built firmware to Vortex Community, where it appears on the Downloads page as the latest version for that device.

{: .important }
Deploys are opt-in. A build on a device branch does **not** deploy unless it is asked to.

The deploy job only runs for pushes to the device branch, never for pull request builds, and then only uploads if one of these is true:

- The newest commit message starts with `[deploy <branch>]`, for example `[deploy duo] fixed the menu`
- The commit came from a pull request that has the `deploy` label

The branch name must match exactly, so `[deploy duo]` only deploys from **duo**. A plain `[deploy]`, another device's name, or the tag anywhere other than the very start of the message does nothing. This also means reverts are safe, since a revert's message starts with `Revert`.

The **master** branch has no deploy job at all, because it is not a complete device.

### How to Deploy

| You are... | Do this |
|---|---|
| Merging a pull request (the normal way) | Add the `deploy` label to the pull request before merging |
| Pushing a commit directly to the device branch | Start the commit message with `[deploy <branch>]` |
| Deploying a merge you already made without the label | Add the `deploy` label to the merged pull request, then re-run the workflow run for that merge from the Actions page |

{: .note }
Pull requests into device branches are merged with a regular merge commit, whose message starts with `Merge pull request`, so the commit message tag can't be used there; use the label instead. See [Reintegrating Changes]({{ site.baseurl }}{% link source-code/branches/reintegrating-changes.md %}) for why device branches must not be squashed.

Avoid pushing an empty commit just to trigger a deploy: the build number counts commits since the last version tag, so an extra commit also bumps the version.

The `deploy` label only needs to be created once in the repository's labels; after that it can be added to any pull request.

If a run skipped the deploy, the log of the deploy job's **Check for deploy request** step says why.
