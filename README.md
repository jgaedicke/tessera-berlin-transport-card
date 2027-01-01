# Berlin Transport Departure Board for Tessera

An independent departure-board plugin for [Tessera](https://tessera-maxgramser.on-forge.com/). It displays data from the [Berlin Transport integration for Home Assistant](https://github.com/vas3k/home-assistant-berlin-transport).

![Station board layout on a 480×480 Guition display](docs/guition-480x480.png)

*480×480 firmware preview with sample departures.*

- **Direct sensor** shows up to three departures from one sensor selected in Tessera Manager. Add the tile again to show another station or direction.
- **Departure board** shows up to four departures from multiple sensors combined by the optional [Home Assistant blueprint](home-assistant/tessera_departures.yaml).
- Both tiles offer a choice of **Classic** and **Station board** layouts. They show destination, expected departure time, countdown, delay and cancellation status. The station board adds colored line badges and adapts to narrow tiles.

## Install

You need Tessera Plugin API 0.39 or newer and at least one configured Berlin Transport sensor.

1. In Tessera Manager, open **Plugins → Add with a link** and use the GitHub URL to the [`departure_board/` plugin folder](departure_board/). If the repository has no release yet, select **Test a branch** and enter `main`.
2. Add the plugin to your screen and let Tessera build the firmware.
3. In the layout editor, add **Departure board · Direct sensor**, select a Berlin Transport sensor and choose the layout. Select **Save & send** to apply it.

For a local installation, copy only the `departure_board/` folder to `/config/tessera-plugins/departure_board/`. The `home-assistant/` folder is only needed when combining several sensors into a single tile.

[Deutschsprachige Einrichtung und Blueprint-Beispiel](departure_board/README.md) · [Tessera plugin installation](https://tessera-maxgramser.on-forge.com/docs/plugins#add-with-a-link)

## Compatibility and development

The plugin was checked in the Tessera firmware preview for the **480×480 Guition ESP32-S3-4848S040** in light and dark mode, with both layouts and the default and maximum grids. The preview uses [sample sensor data](departure_board/preview.yaml).

The plugin manifest and firmware component are in `departure_board/`. The internal plugin ID is `departure_board`. The plugin is licensed under the [MIT License](LICENSE). The station board layout was inspired by the [Lovelace Berlin Transport Card](https://github.com/vas3k/lovelace-berlin-transport-card).
