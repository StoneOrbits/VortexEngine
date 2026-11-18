---
layout: default
title: Layout
nav_order: 7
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
</style>

# Layout

<div class="preview-img-container">
  <img src="{{ '/assets/images/lightshow-lol-layout.png' | relative_url }}" alt="Lightshow.lol Layout Panel">
</div>

The **Layout Panel** controls how the editor panels are arranged on screen. Panels can **float** anywhere over the preview, **dock** to the left or right side of the screen, or **stack** together into a column that moves as one.

Your arrangement is saved automatically in your browser, so the editor looks the same the next time you open it.

The Layout Panel is only part of the desktop editor. The mobile version of lightshow.lol has its own interface and doesn't use these panels.

### Presets

Pick a preset to rearrange every panel at once. The active preset is highlighted.

| Preset | Arrangement |
|--------|-------------|
| Classic Floating | Two floating stacks: editing panels on the left, device panels on the right |
| Classic Docked | Editing panels docked left, device panels docked right |
| Condensed Docked Left | All panels docked left, collapsed |
| Condensed Docked Right | All panels docked right, collapsed |
| Condensed Floating Left | All panels collapsed in a single floating stack on the left |
| Condensed Floating Right | All panels collapsed in a single floating stack on the right |

### Arranging Panels Yourself

You don't need a preset; every panel can be moved by hand:

- **Move**: Drag a panel by its header to float it anywhere on screen. Panels snap to the edges of nearby panels.
- **Dock**: Drag a panel to the left or right edge of the screen to dock it there. Drag docked panels up or down to reorder them.
- **Resize a dock**: Drag the inner edge of a dock to make it wider or narrower.
- **Stack**: Drop a floating panel onto the bottom of another floating panel to stack them. A stack moves together when you drag its top panel.
- **Collapse**: Click a panel's header to collapse it down to just its title, or click again to expand it.

### Custom Layouts

Once you have an arrangement you like, click **Save Current** and give it a name. Saved layouts are listed under **Custom Layouts**: click one to switch back to it, or click **✕** to delete it.

### Sharing Layouts

- **Export**: Downloads the current layout as a `lightshow-layout.json` file.
- **Import**: Loads a layout from a `.json` file, for example one exported on another computer or shared by a friend.

Press **Ctrl + Shift + L** to copy the current layout to your clipboard as JSON.

## Other Panels

<div class="panel-grid">
  <a href="{{ site.baseurl }}{% link lightshow-lol/control-panels/help-about.md %}" class="panel-link">
    <span class="panel-title">← Help & About Panel 🔗</span>
    <img src="{{ '/assets/images/lightshow-lol-help-about.png' | relative_url }}" class="panel-img">
  </a>
  <a href="{{ site.baseurl }}{% link lightshow-lol/control-panels/device-controls.md %}" class="panel-link">
    <span class="panel-title">🔗 Device Control →</span>
    <img src="{{ '/assets/images/lightshow-lol-device.png' | relative_url }}" class="panel-img" alt="Device Control">
  </a>
</div>
