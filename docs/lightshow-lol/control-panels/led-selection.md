---
layout: default
title: Led Selection
nav_order: 20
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

  .led-dot {
    display: inline-block;
    width: 11px;
    height: 11px;
    margin-right: 4px;
    border-radius: 50%;
    vertical-align: -1px;
  }
  .led-dot.source { background: rgb(83, 255, 0); box-shadow: 0 0 5px rgb(83, 255, 0); }
  .led-dot.selected { background: rgb(180, 180, 0); box-shadow: 0 0 5px rgb(180, 180, 0); }
  .led-dot.unselected { background: #323232; border: 1px solid #000; }
  .swap-grid {
    display: flex;
    align-items: center;
    justify-content: center;
    gap: 12px;
    margin: 12px 0 24px;
  }
  .swap-grid figure {
    flex: 1;
    max-width: 280px;
    margin: 0;
    text-align: center;
  }
  .swap-grid img {
    width: 100%;
    border: 2px solid #444;
    border-radius: 8px;
  }
  .swap-grid figcaption {
    margin-top: 4px;
    font-weight: bold;
  }
  .swap-arrow {
    font-size: 1.6em;
    color: #888;
  }
</style>
# LED Selection Panel

<img style="float:right;max-width:40%;margin:10px;" src="{{ '/assets/images/lightshow-lol-led-select.png' | relative_url }}">

The **LED Selection Panel** picks which LEDs of the current mode you're editing. Every LED in a mode can have its own colors and pattern, so before you change anything in the [Colorset]({{ site.baseurl }}{% link lightshow-lol/control-panels/colorset.md %}) or [Pattern]({{ site.baseurl }}{% link lightshow-lol/control-panels/pattern.md %}) panels, you choose the LEDs those changes go to here.

The panel shows a picture of your device with a dot for each LED. It appears once a device has been selected or connected in the [Device Control Panel]({{ site.baseurl }}{% link lightshow-lol/control-panels/device-controls.md %}).

### Source and Selected LEDs

Each LED dot is one of three colors, shown in the legend at the top of the panel:

| LED | Meaning |
|-----|---------|
| <span style="white-space:nowrap"><span class="led-dot source"></span> **Source**</span> | The Colorset and Pattern panels show this LED's colors and pattern. |
| <span style="white-space:nowrap"><span class="led-dot selected"></span> **Selected**</span> | Changed along with the source whenever you edit the colorset or pattern. |
| <span style="white-space:nowrap"><span class="led-dot unselected"></span> **Unselected**</span> | Not touched by your edits. These LEDs keep whatever colors and pattern they already have. |

Edits go to the source **and** every selected LED, but the panels only show the source's colors and pattern. If a selected LED had different colors, changing the colorset replaces them with a copy of the source's.

For example, to give a whole glove the same look, select all the LEDs and change the colors once. To make one finger different, click just that LED and change it on its own.

### Selecting with the Mouse

| Action | Result |
|--------|--------|
| **Click** an LED | Selects only that LED and makes it the source |
| **Click** an LED that's already selected | Makes it the source without changing the selection |
| **Drag a box** over the device | Selects every LED inside the box; the lowest-numbered one becomes the source |
| **Shift** + click or drag | Adds LEDs to the current selection |
| **Ctrl** + click or drag | Removes LEDs from the current selection |
| **Click empty space** around the device | Deselects all LEDs |

### Selection Buttons

The buttons along the top change the selection in one click:

- **All**: Select every LED.
- **None**: Deselect every LED.
- **Invert**: Swap selected and unselected LEDs.
- **Evens** / **Odds**: Select every other LED, starting with the first or the second LED.

### LED List

<img style="float:right;max-width:40%;margin:10px;" src="{{ '/assets/images/lightshow-lol-led-select-list.png' | relative_url }}">

Below the device picture is a list of every LED; click the **arrow** at the bottom of the panel to hide or show it. Each row shows the LED's name, the pattern it's using and a preview of its colors, so you can see at a glance which LEDs match. This is handy on devices with many LEDs, like the Orbit. Selected rows are highlighted with the same colors as the dots: a green edge for the source and a yellow edge for the other selected LEDs.

| Action | Result |
|--------|--------|
| **Click** an LED | Selects only that LED and makes it the source |
| **Click** an LED that's already selected | Makes it the source without changing the selection |
| **Click** the source again | Selects only the source |
| **Drag** over the list | Selects the range you drag over; the LED you started on becomes the source |
| **Shift** + click | Selects every LED from the last one you clicked to this one |
| **Ctrl** + click | Adds or removes a single LED; an LED you add becomes the source |
| **Ctrl** + drag | Adds or removes a whole range, depending on whether the first LED was being added or removed |
| **Ctrl** + **Shift** + click | Adds the range to the current selection |

Dragging past the top or bottom of the list scrolls it.

<div style="clear:both;"></div>

### Multi-LED Patterns

Some patterns run across all of the device's LEDs at once instead of one LED at a time. When the selected mode uses one of these **multi-LED** patterns, every LED shows as the source, the selection buttons are disabled, and individual LEDs can't be picked. Switch to a single-LED pattern in the [Pattern Panel]({{ site.baseurl }}{% link lightshow-lol/control-panels/pattern.md %}) to select LEDs individually again.

### Switching the Device View

The **swap** button (outlined in red below) only appears in the top left corner of the device picture when the **Spark** or the **Chromadeck** is selected. It switches the picture to a different device so the LED dots match what you're editing.

**Spark**: switches between the Spark Orbit and Spark Handle pictures. Both have 6 LEDs, so pick whichever picture matches the one you have.

<div class="swap-grid">
  <figure>
    <img src="{{ '/assets/images/lightshow-lol-led-select-spark.png' | relative_url }}" alt="LED Selection showing the Spark Orbit">
    <figcaption>Spark Orbit</figcaption>
  </figure>
  <span class="swap-arrow">⇄</span>
  <figure>
    <img src="{{ '/assets/images/lightshow-lol-led-select-spark-handle.png' | relative_url }}" alt="LED Selection showing the Spark Handle">
    <figcaption>Spark Handle</figcaption>
  </figure>
</div>

**Chromadeck**: switches between editing the Chromadeck's own 20 LEDs and editing modes for a **Duo**, which has 2 LEDs. Switching resets the LED selection to all LEDs. To load and save a real Duo's modes, see the [Chromalink Duo Panel]({{ site.baseurl }}{% link lightshow-lol/control-panels/chromalink-duo.md %}).

<div class="swap-grid">
  <figure>
    <img src="{{ '/assets/images/lightshow-lol-led-select-chromadeck.png' | relative_url }}" alt="LED Selection showing the Chromadeck">
    <figcaption>Chromadeck</figcaption>
  </figure>
  <span class="swap-arrow">⇄</span>
  <figure>
    <img src="{{ '/assets/images/lightshow-lol-led-select-chromadeck-duo.png' | relative_url }}" alt="LED Selection showing the Duo">
    <figcaption>Duo</figcaption>
  </figure>
</div>

## Other Panels

<div class="panel-grid">
  <a href="{{ site.baseurl }}{% link lightshow-lol/control-panels/modes-list.md %}" class="panel-link">
    <span class="panel-title">← Modes Panel 🔗</span>
    <img src="{{ '/assets/images/lightshow-lol-modes.png' | relative_url }}" class="panel-img">
  </a>
  <a href="{{ site.baseurl }}{% link lightshow-lol/control-panels/pattern.md %}" class="panel-link">
    <span class="panel-title">🔗 Pattern Panel →</span>
    <img src="{{ '/assets/images/lightshow-lol-pattern.png' | relative_url }}" class="panel-img">
  </a>
</div>

