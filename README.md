# Bianca

Bianca is a native PC port of the PS2 remake of **Dragon Quest V**.

https://github.com/user-attachments/assets/4b23fe80-2c1f-421a-80ec-0c2410d80816

**[Download v0.1.3-preview](https://github.com/K1ngst0m/Bianca/releases/tag/v0.1.3-preview)** · [Windows x64 ZIP](https://github.com/K1ngst0m/Bianca/releases/download/v0.1.3-preview/DQ5-v0.1.3-preview-Windows-x64.zip) · [Linux x64 tar.zst](https://github.com/K1ngst0m/Bianca/releases/download/v0.1.3-preview/DQ5-v0.1.3-preview-Linux-x64.tar.zst) · [AppImage](https://github.com/K1ngst0m/Bianca/releases/download/v0.1.3-preview/DQ5-v0.1.3-preview-Linux-x64.AppImage)

## Play

You’ll need your own PS2 ISO or CHD, Vulkan and 5 GB per language.

- **Windows** · Extract the ZIP, open `dq5.exe` and select your disc.
- **Linux** · Extract the tar.zst, run `./dq5 --prepare --game="disc.iso"`, then `./dq5`.
- **[RecompLauncher](https://recomplauncher.com)** · Import the extracted folder under **Bring Your Games**, then choose **Set Up** and **Play**.

## Supported languages

| Language | Required PS2 disc |
| --- | --- |
| Japanese | Original |
| English | English v1.2 DQ patch |
| Chinese | Chinese patch |
| Arabic | Arabic patch |

Add each disc once. Choose a language in Settings or RecompLauncher for your next launch. Each language has its own saves.

## Features

- Resume your latest save or pick an adventure log directly.
- Play at 60 FPS or choose the original 30 FPS.
- Play in 2× HD, Retro 240p or 240i.
- Choose from five CRT filters in Settings. Toggle with **F3**.
- Switch between widescreen and 4:3. Adjust the HUD separately.
- Read menus and dialogue in HD.
- Choose your confirm button. In-game hints follow your controls.
- Set EXP, gold and game speed separately from 1× to 8× in Settings.
- Adjust random encounters, item drops and monster recruitment separately.
- Hold **F4** for faster battles.
- Swap adult Bianca’s [field model](docs/model-mods.md) without changing your save.

*We reached the Japanese ending with boosts. This update was spot-checked on Linux and under Wine.*

[Player guide](PLAY.md) · [Build from source](BUILD.md)

## Roadmap

- **Party Chat** — DS-style one-button conversations with your party.
- **Maybe someday** — Debora as a fully playable third bride.

## Showcase

<table>
  <tr>
    <td width="33%"><a href="docs/showcase/slimes-en.png"><img src="docs/showcase/slimes-en.png" alt="English battle commands against three slimes" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/sabrecub-zh.png"><img src="docs/showcase/sabrecub-zh.png" alt="Chinese dialogue as Bianca suggests a name for the sabrecub" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/B038.png"><img src="docs/showcase/B038.png" alt="Japanese battle message after a heavy blow from the boss" width="100%"></a></td>
  </tr>
  <tr>
    <td width="33%"><a href="docs/showcase/shop-zh.png"><img src="docs/showcase/shop-zh.png" alt="Chinese trading menu at a weapons stall" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/B072.png"><img src="docs/showcase/B072.png" alt="Japanese battle commands facing the great sabrecat" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/town-en.png"><img src="docs/showcase/town-en.png" alt="English dialogue after a runaway dog leads the party into town" width="100%"></a></td>
  </tr>
  <tr>
    <td width="33%"><a href="docs/showcase/B008.png"><img src="docs/showcase/B008.png" alt="Japanese dialogue as a family thanks Pankraz at the docks" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/lancers-en.png"><img src="docs/showcase/lancers-en.png" alt="English encounter message as lancers appear under the moon" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/overworld-zh.png"><img src="docs/showcase/overworld-zh.png" alt="Chinese field menu beside a lakeside cabin" width="100%"></a></td>
  </tr>
</table>
