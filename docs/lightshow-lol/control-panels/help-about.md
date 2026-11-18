---
layout: default
title: Help & About
nav_order: 6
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

# Help & About

<div class="preview-img-container">
  <img src="{{ '/assets/images/lightshow-lol-help-about.png' | relative_url }}" alt="Lightshow.lol Help & About Panel">
</div>

The **Help & About Panel** collects the links you need when you're stuck or want to learn more about lightshow.lol and Vortex devices.

### Buttons

| Button | What it does |
|--------|--------------|
| Wiki | Opens this wiki in a new tab |
| Community | Opens [Vortex Community](https://lightshow.lol/community), where people share and download modes and patterns |
| GitHub | Opens the Vortex Engine source code on GitHub |
| Welcome | Reopens the Welcome panel, with the latest news and updates and the guided tours |

### Guided Tours

The Welcome panel's **Take a tour** option walks you through the editor step by step, highlighting each panel as it goes. There are three tours:

- **Make a mode**: design a mode from scratch, no device needed.
- **Edit your device's modes**: connect a device, load its modes, edit them and save them back.
- **Chromalink a Duo**: use a Chromadeck and the Chromalink to edit a Duo's modes.

Each step has a **Read more** button that opens that panel's page on this wiki.

### Help for Any Panel

Right-click any panel and choose **Help** to open its wiki page in a popup right inside the editor, without leaving lightshow.lol. See [Context Menus]({{ site.baseurl }}{% link lightshow-lol/control-panels/context-menus.md %}) for everything else the right-click menus can do.

## Other Panels

<div class="panel-grid">
  <a href="{{ site.baseurl }}{% link lightshow-lol/control-panels/animation.md %}" class="panel-link">
    <span class="panel-title">← Animation Panel 🔗</span>
    <img src="{{ '/assets/images/lightshow-lol-animation.png' | relative_url }}" class="panel-img">
  </a>
  <a href="{{ site.baseurl }}{% link lightshow-lol/control-panels/layout.md %}" class="panel-link">
    <span class="panel-title">🔗 Layout Panel →</span>
    <img src="{{ '/assets/images/lightshow-lol-layout.png' | relative_url }}" class="panel-img">
  </a>
</div>
