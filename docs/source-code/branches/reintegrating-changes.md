---
layout: default
title: Reintegrating Changes
parent: Branches
grand_parent: Source Code
nav_order: 1
---

# Reintegrating Changes

Whenever changes are made to the core (master), they must be reintegrated across all device branches.

{: .important }
When merging any reintegration pull request, **DO NOT SQUASH OR REBASE**. A regular merge commit must be used to retain history.

## Updating Master

The first step in reintegration is updating **master** with the latest core changes. Do this by creating a branch like:

```
git switch -c yourname/core/master-reintegration-update
```

Apply the changes to this branch, commit, and push, then switch to the first device branch to reintegrate into.

## Reintegrating Into Each Device

After master has been updated, pull requests for each device can be created by merging master into the respective device branch.

Follow these steps:

1. Create a new branch for the device reintegration, e.g.:  
   `git branch -c name/orbit/reintegrate-new-fix`
2. Create a pull request to merge the new branch into the device branch, e.g.:  
   `name/orbit/reintegrate-new-fix -> orbit`
3. When merging the pull request, **DO NOT SQUASH OR REBASE**.  
   A regular merge commit must be used to retain history.

## Reintegration Script

In the branch `daniel/scripts_backup` there is a script called `reintegrate_as_branch.sh`, which will take a branch like `daniel/core/master-change` and reintegrate it across every device interactively.

It will detect whether there are conflicts and allow you to stop and edit them. When you run the script again, it will continue from where you left off.

### Conflicts

If the changes don't conflict, they can be freely reintegrated. However, due to the differences between devices, there is a high chance at least one device will conflict.

The most likely branch to conflict is `desktop`, which may need global static classes to be switched to local instances.

### Making More Changes

You can continue making changes to the core branch and running the reintegration script, and it will distribute the changes to all of the matching device branches.

### Merging

Once each device has been reintegrated, the branches can be opened as separate PRs.

{: .warning }
It is important to merge them in order: merge the master/core change first, and **DO NOT SQUASH COMMITS**, otherwise device history will break.

After merging the core branch, merge the device branches.
