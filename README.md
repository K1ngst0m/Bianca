# Bianca

A native Linux x86-64 port of **Dragon Quest V for PS2**. Battles, church saves and loading after a restart work. A full playthrough is still unverified.

**[Download v0.0.1-preview](https://github.com/K1ngst0m/Bianca/releases/tag/v0.0.1-preview)** · Linux x64 tar.zst or AppImage

## Play

You need Vulkan, 5 GB free and your own PS2 ISO or CHD. Supported editions are Japanese, Chinese fan translation and English v1.2 DQ.

Extract the tar.zst into an empty folder. Import it into [RecompLauncher](https://recomplauncher.com), select your disc and choose **Set Up**, then **Play**. Setup compiles the game offline once.

Or run these commands in the extracted folder.

```sh
./dq5 --prepare --game="path/to/Dragon Quest V.iso"
./dq5
```

## Features

- Remap keyboard, mouse and controller inputs with F1.
- Choose 2× HD or Retro 240p/240i. Toggle CRT with F3.
- Experimental widescreen expands supported scenes. Others stay at 4:3.
- Hold F4 for faster battles.
- Each edition has its own saves. Disable mods to return to your original card.

[Player guide](PLAY.md) · [Build and replay](BUILD.md) · [RecompLauncher SDK](https://recomplauncher.com/sdk)

## Showcase

<table>
  <tr>
    <td width="33%"><a href="docs/showcase/B010.png"><img src="docs/showcase/B010.png" alt="B010 Three slimes block the road" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/B016.png"><img src="docs/showcase/B016.png" alt="B016 A sabercub by the river" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/B038.png"><img src="docs/showcase/B038.png" alt="B038 A heavy blow from the boss" width="100%"></a></td>
  </tr>
  <tr>
    <td width="33%"><a href="docs/showcase/B064.png"><img src="docs/showcase/B064.png" alt="B064 Farewell in the throne room" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/B070.png"><img src="docs/showcase/B070.png" alt="B070 Iron armour in the monster lair" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/B072.png"><img src="docs/showcase/B072.png" alt="B072 Reunion with the great sabrecat" width="100%"></a></td>
  </tr>
  <tr>
    <td width="33%"><a href="docs/showcase/B077.png"><img src="docs/showcase/B077.png" alt="B077 A castle above the clouds" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/B078.png"><img src="docs/showcase/B078.png" alt="B078 On the road with the party" width="100%"></a></td>
    <td width="33%"><a href="docs/showcase/B080.png"><img src="docs/showcase/B080.png" alt="B080 An ice spell in the forest" width="100%"></a></td>
  </tr>
</table>
