---
layout: default
title: Creating a New Device
parent: Branches
grand_parent: Source Code
nav_order: 2
---

# Creating New Devices

{: .warning }
This page is a work in progress. It is being written as a walkthrough of creating the Axon device, which isn't finished yet, so some steps may be incomplete or change.

To create a new device for Vortex Engine, the first step is to start with a fully up-to-date master branch.

The examples on this page use a device named **axon**.

## Creating the Device Branch

From the master branch, a new device can be created simply by creating a branch.

For example:

```
git switch -c axon
```

To start, this can be pushed to GitHub without any changes, so it is identical to master.

```
git push origin HEAD -u
```

## Creating the Setup Branch

To make the first changes to this device, create a branch off of axon:

```
git switch -c daniel/axon/initial-setup
```

This branch will then be used to perform all of the initial setup of the device, and a pull request will merge it into the official axon branch.

This allows workflows to be run on the new testing branch without deploying them to Vortex Community for archiving.

The changes that make up this first setup are covered in [Creating the First Diff]({{ site.baseurl }}{% link source-code/branches/first-device-diff.md %}).

## Basing a Device on Another Device

{: .important }
Every new device starts from master, even when it is very similar to an existing device. A device must never be branched from another device's branch.

Devices can share a lot of changes, but each device branch should only have master in its history. Branching one device off another makes it inherit that device's history, tags and future changes, which makes reintegration and versioning much harder to follow.

Instead, when a new device is close to an existing one, start from master as usual and re-apply the existing device's diff as the starting point. For example, **Infinity**, a new orbit that is very close to the Spark, would start like this:

```
git switch master
git pull
git switch -c infinity
git push origin HEAD -u
git switch -c daniel/infinity/initial-setup
```

Then apply Spark's changes against master, without its tests:

```
git diff origin/master...origin/spark -- . ':!VortexEngine/tests/' > spark.diff
git apply --3way spark.diff
```

The three dots compare Spark against the point where it last took in master, so the diff only contains Spark's own changes. The `gendiffs.sh` script in `daniel/scripts_backup` generates diffs like this for every device at once, but it compares against master directly, so if master has changes Spark hasn't taken in yet, its diff will also undo them.

{: .note }
`git apply --3way` stages the changes it applies and marks any parts that don't apply cleanly as conflicts to resolve, the same as a merge.

The result is just a starting point, and it becomes part of the device's single initial commit, described in [Creating the First Diff]({{ site.baseurl }}{% link source-code/branches/first-device-diff.md %}). From there:

- **Rename the workflow that came with the diff**, so `spark_build.yml` becomes `infinity_build.yml`, and change everything in it that names Spark: the branch in the triggers, `BRANCH_SUFFIX`, the docs folder, the artifact names, and `DEVICE_TYPE` in the deploy step.
- **Change the device-specific parts**, such as `VORTEX_NAME`, the Doxyfile `OUTPUT_DIRECTORY`, the LED layout, menus, and default modes.
- **Re-record the tests** for the new device rather than copying the other device's.

Because the diff is applied rather than merged, nothing ties the two devices together afterwards. A later change that both devices need is made to each branch separately; if it applies to every device, it belongs in master and gets reintegrated.

## Naming the Device

Each device branch needs to have a unique name, and up until now they have also started with unique letters (G, H, O, D, S, C, A). This has led to a naming convention that uses only the first letter, for example 1.0g means 1.0-gloves.

{: .warning }
Unfortunately, that was a bad naming convention, and using only the first letter should be avoided going forward.

The versioning code in the build YMLs may need to be updated to account for the new version naming convention, but for now it isn't an issue. However, once a device is created that uses the same first letter as another device, there will be issues.

## The Automated Build

The part that really makes a device is the automated build, which lives in the directory:

```
.github/workflows/
```

The workflows in this folder are YML files, and they are detected by GitHub's automated runner to trigger the builds when the respective branch has been updated.

### Renaming the Workflow

The workflow files are global across the entire repo, so they must have unique names.

For example, the workflow in the master branch is called `core_build.yml`, and each device has a differently named file like `duo_build.yml`. If they share a name, GitHub will only detect one of them, even if they appear in separate branches.

So the next step after branching off master into a new device branch is to rename the workflow file accordingly:

```
git mv .github/workflows/core_build.yml .github/workflows/axon_build.yml
```

### Updating the Workflow

The next step is to edit the build file and update the references inside.

For example, it needs to reference the new branch name instead of 'master'. A good way to do this is to compare another device's build YML against the core build YML to see what kind of changes were made for that device.

{: .note }
Referencing other devices will be a powerful tool when creating a new device, especially if the two devices share a platform or hardware.

### Versioning

The core build YML has different versioning code in the 'Determine Version and Build Number' step: it does not reference any `BRANCH_SUFFIX`, whereas device builds all have a branch suffix (the first letter of the branch). In the future, the branch suffix will be the full branch name after a hyphen. So `1.0a` is 1.0 axon right now, but in the future branch suffixes will be like `1.0-axon`.

These names like `1.0a` and `1.0-axon` are tags that are placed on the commits at the given version. For example, 5 commits after `1.0a` would be versioned as `1.0.5`. The next time the minor version is manually increased, to say `1.1a`, all versions would be based off that, like `1.1.25` (25 commits after 1.1).

More on how versions work can be found on the [Versioning]({{ site.baseurl }}{% link source-code/versioning.md %}) page.

### Docs

The Docs step needs to be updated to reference the correct branch names.

### Deployment

The master build YML does not have a deploy step because the master branch is not a complete device, but rather just a starting point for devices to branch from.

The new device must be given a deploy step in its build YML; see other devices' deploy steps for reference. How deploys are triggered is described in [Automated Builds and Deployment]({{ site.baseurl }}{% link source-code/building.md %}#automated-builds-and-deployment).

The key part of the deploy step is that Vortex Community will need to be updated to handle this new device. The update is not that hard to do, since the website is already designed to work with any device name it is given. It will store and serve up the file without problems. The issue will be on the Downloads page, where there is no icon associated with the new device name.

So icons will need to be created for this new device: square 512x512 icons with no border or edge around the image.

## Updating the README

The README in the master branch needs to be updated to reference the new device and link to its build badge.
