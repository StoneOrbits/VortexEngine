---
layout: default
title: Community Browser
nav_order: 50
parent: Control Panels
---

<style>
  .panel-grid {
    display: grid;
    grid-template-columns: repeat(auto-fit, minmax(200px, 1fr));
    gap: 16px;
    margin: 0 auto;
    max-width: 80%;
    margin-top: 10px;
  }

  .panel-link {
    background-color: #2e2e2e;
    border-radius: 8px;
    text-decoration: none;
    color: #ffffff;
    padding: 16px;
    display: flex;
    flex-direction: column;
    align-items: center;
    transition: transform 0.2s;
    border: 1px solid #080808;
  }

  .panel-link:hover {
    transform: scale(1.02);
  }

  .panel-title {
    margin-bottom: 8px;
    font-weight: bold;
    color: #ffcc00;
  }

  .panel-img {
    max-width: 100%;
  }

  .preview-img-container {
    float: right;
    margin: 20px;
    max-width: 40%;
    border: 2px solid #444;
    border-radius: 8px;
  }

  .preview-img-container img {
    display: block;
    width: 100%;
    height: auto;
    border-radius: 6px;
  }
  .inline-shot {
    display: block;
    max-width: 420px;
    width: 100%;
    margin: 12px auto 20px;
    border: 2px solid #444;
    border-radius: 8px;
  }
</style>

# Community Browser

<div class="preview-img-container">
  <img src="{{ '/assets/images/lightshow-lol-community-browser.png' | relative_url }}" alt="Lightshow.lol Community Browser Panel">
</div>

The **Community Browser Panel** lets you try modes and patterns shared on [Vortex Community]({{ site.baseurl }}{% link vortex-community/index.md %}) without leaving the editor. Everything in the list comes from the community site at [lightshow.lol/community](https://lightshow.lol/community), where people upload and share their work.

### Modes and Patterns

Two tabs at the top switch between what you're browsing:

- **Modes**: Complete modes, with the colors and pattern for every LED. Each entry shows the mode's name, the device it was made for, who shared it, and a preview of its colorsets.
- **Patterns**: Single patterns with their colorset, for when you only want to change one part of a mode.

Type in the **search** box to filter the list by name.

### Filtering by Device

On the Modes tab, the row of device buttons filters the list to modes made for those devices. Click a device to show only its modes, click more devices to include them too, and click a device again to remove it from the filter. With no device picked, modes for every device are shown.

### Loading a Mode

- **Click** a mode to load it into the selected mode in the [Modes List]({{ site.baseurl }}{% link lightshow-lol/control-panels/modes-list.md %}), replacing it.
- **Right-click** a mode and choose **Add as new mode** to add it to the end of your list instead, keeping your current modes as they are.

You can undo either with **Ctrl + Z**.

### Modes From Other Devices

You can load a mode made for any device, not just the one you have. If the mode was made for a different device than the one selected, lightshow.lol asks how to handle it:

<img class="inline-shot" src="{{ '/assets/images/lightshow-lol-community-convert.png' | relative_url }}" alt="Prompt asking to switch to the mode's device or convert the mode">

- **Switch to** the mode's device, to edit it exactly as it was made.
- **Convert to** your device, to adapt the mode so it runs on the device you have selected.

When a device is connected, the editor is locked to that device, so the mode is converted to it without asking.

### Loading a Pattern

On the Patterns tab, **click** a pattern to apply it, with its colors, to the LEDs selected in the [LED Selection Panel]({{ site.baseurl }}{% link lightshow-lol/control-panels/led-selection.md %}). The rest of the mode stays as it is.

### Sharing Your Own

To share your own modes, use the share buttons in the [Modes List]({{ site.baseurl }}{% link lightshow-lol/control-panels/modes-list.md %}), or visit [Vortex Community]({{ site.baseurl }}{% link vortex-community/index.md %}) to learn more about the community site.

## Other Panels

<div class="panel-grid">
  <a href="{{ site.baseurl }}{% link lightshow-lol/control-panels/chromalink-duo.md %}" class="panel-link">
    <span class="panel-title">← Chromalink Panel 🔗</span>
    <img src="{{ '/assets/images/lightshow-lol-chromalink-duo-basic.png' | relative_url }}" class="panel-img">
  </a>
  <a href="{{ site.baseurl }}{% link vortex-community/index.md %}" class="panel-link">
    <span class="panel-title">🔗 Vortex Community →</span>
    <img src="{{ '/assets/images/lightshow-lol-community-browser.png' | relative_url }}" class="panel-img">
  </a>
</div>
