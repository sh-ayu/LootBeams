<p align="center">
  <img src="assets/icon.png" alt="LootBeams Icon" width="128" height="128">
</p>

# LootBeams (LeviLamina Client Mod)

[日本語版 README はこちら (README.ja.md)](README.ja.md)

A native C++20 **LeviLamina Client** mod for **Minecraft: Bedrock Edition (Windows x64)** inspired by [**shiroroku/LootBeams**](https://github.com/shiroroku/LootBeams). It renders glowing, rarity-colored rotating light beams above dropped items along with sneak/look item nametags.

---

## Compatibility

- **Minecraft: Bedrock Edition**: `1.26.60.5` (Windows x64)
- **LeviLamina Client**: `26.60.9` (`26.60.x` client runtime)
- **Graphics Modes**: Works on **Vibrant Visuals (Deferred)**, **Fancy**, and **Simple**
- **Multiplayer**: 100% client-side, read-only rendering. Safe to use on any server without server-side installation.

---

## Features

- **Classic Loot Beams Silhouette with Glowing Core**: Slender, straight rotating 3D square prism paired with a soft outer halo, an incandescent white-tinted inner core, and smooth 8-stop vertical fadeout.
- **Vanilla Rarity Colors**:
  - **Common**: White (`#FFFFFF`)
  - **Uncommon**: Yellow (`#FFFF55`)
  - **Rare**: Aqua (`#55FFFF`)
  - **Epic**: Light Purple (`#FF55FF`)
  - Leading formatting color codes (`§0`–`§f`) on custom-named items automatically override the beam and nametag color.
- **Smooth Close-Range Fadeout**: Beams smoothly fade away as you walk close (`2.4` → `1.1` blocks from player feet) so they never block your view.
- **Item Nametags**: Hold **Sneak** or **look at** a dropped item to display its localized name (and `x<count>` for stacks) in its rarity color.
- **Lightweight & Bounded**: Draws up to the 128 nearest drops within `renderDistance` in a single batched pass.

---

## Installation

### Via Lip (LeviMC)
```bash
lip install github.com/sh-ayu/LootBeams
```

### Manual Installation
1. Install **LeviLamina Client** (`26.60.x`) for Minecraft Bedrock `1.26.60.5` (e.g., via LeviLauncher).
2. Download `LootBeams-client-windows-x64.zip` from the [GitHub Releases](https://github.com/sh-ayu/LootBeams/releases) page.
3. Close Minecraft and extract the `LootBeams` folder into your instance's `mods/` directory:
   ```text
   <Instance>/mods/LootBeams/
     ├── LootBeams.dll
     ├── manifest.json
     └── LICENSE
   ```
4. Launch Minecraft. On first startup, `mods/LootBeams/config/config.json` is generated automatically.

---

## Configuration

Edit `<Instance>/mods/LootBeams/config/config.json` and restart the game to apply changes.

| Option | Default | Description |
| --- | --- | --- |
| `enabled` | `true` | Enable or disable the mod |
| `showCommon` | `true` | Render beams for Common-rarity items |
| `useCustomNameColor` | `true` | Use the leading `§` color code of a custom item name |
| `fadeNearPlayer` | `true` | Smoothly fade beams out when close to the player |
| `renderDistance` | `24.0` | Maximum render distance in blocks (`4.0`–`96.0`) |
| `beamRadius` | `1.0` | Beam radius multiplier (`0.1`–`5.0`) |
| `beamHeight` | `1.0` | Beam height multiplier (`0.2`–`10.0`; `1.0` ≈ 2 blocks total) |
| `beamYOffset` | `0.0` | Vertical offset in blocks (`-4.0`–`8.0`) |
| `beamAlpha` | `0.85` | Overall beam opacity (`0.0`–`1.0`) |
| `renderNametags` | `true` | Enable dropped item nametags |
| `renderNametagsOnLook` | `true` | Show nametag when looking directly at an item |
| `renderStackCount` | `true` | Append `x<count>` when stack size > 1 |
| `nametagLookSensitivity` | `0.025` | Look-angle tolerance for nametag trigger (`0.002`–`0.5`) |
| `nametagScale` | `1.0` | Nametag size multiplier (`0.4`–`2.5`) |
| `nametagYOffset` | `0.75` | Nametag vertical offset in blocks (`-2.0`–`4.0`) |

---

## Building from Source

Requires Windows x64, `clang-cl`, and `xmake` 3.x.

```powershell
xmake f -m release -y
xmake -y
```

To specify a custom LeviLamina headers checkout path:

```powershell
xmake f -m release --ll_src=<path-to-LeviLamina> -y
xmake -y
```

Output is generated under `bin/LootBeams/`.

---

## Credits & License

- Inspired by [shiroroku/LootBeams](https://github.com/shiroroku/LootBeams) (MIT).
- Licensed under the [MIT License](LICENSE).
