<p align="center">
  <img src="assets/icon.png" alt="LootBeams Icon" width="128" height="128">
</p>

# LootBeams (LeviLamina クライアント Mod)

[English README is here (README.md)](README.md)

Java 版 [**shiroroku/LootBeams**](https://github.com/shiroroku/LootBeams) に着想を得た、**Minecraft: Bedrock Edition (Windows x64)** 向け **LeviLamina クライアント Mod** です。地面に落ちたアイテムの上にレア度別の回転する光の柱（ビーム）と、スニーク・照準時のアイテムネームタグを表示します。

---

## 対応環境

- **Minecraft: Bedrock Edition**：`1.26.60.5`（Windows x64）
- **LeviLamina Client**：`26.60.9`（`26.60.x` クライアント）
- **グラフィックモード**：**Vibrant Visuals (Deferred)** / **Fancy** / **Simple** に対応
- **マルチプレイ**：完全クライアントサイド（読み取り専用描画）のため、サーバー側の導入なしでそのまま使用できます。

---

## 特徴

- **本家準拠の細身ビーム＋美しい発光表現**：回転する細い 3D 四角柱に、ソフトな外側ハロー・中心の白熱コア・8 段階の滑らかな上下フェードを組み合わせています。
- **バニラ準拠のレア度カラー**：
  - **コモン**：白 (`#FFFFFF`)
  - **アンコモン**：黄 (`#FFFF55`)
  - **レア**：水色 (`#55FFFF`)
  - **エピック**：マゼンタ (`#FF55FF`)
  - カスタム名の先頭に色コード（`§0`～`§f`）がある場合はその色を優先します。
- **近距離フェードアウト**：プレイヤーの足元から近づく（`2.4` → `1.1` ブロック）と滑らかに透明になり、視界を遮りません。
- **アイテムネームタグ**：**スニーク中**、または**アイテムに視線を合わせたとき**にアイテム名（2 個以上は `x個数` 付き）をレア度カラーで表示します。
- **軽量設計**：描画距離内のカメラに近い最大 128 個のドロップアイテムを 1 パスでまとめて描画します。

---

## 導入方法

### Lip (LeviMC) を使う場合
```bash
lip install github.com/sh-ayu/LootBeams
```

### 手動導入
1. Minecraft Bedrock `1.26.60.5` に **LeviLamina Client** (`26.60.x`) を導入します（LeviLauncher 等）。
2. [GitHub Releases](https://github.com/sh-ayu/LootBeams/releases) から `LootBeams-client-windows-x64.zip` をダウンロードします。
3. ゲームを終了した状態で ZIP を展開し、インスタンスの `mods/` フォルダーに配置します。
   ```text
   <Instance>/mods/LootBeams/
     ├── LootBeams.dll
     ├── manifest.json
     └── LICENSE
   ```
4. ゲームを起動すると、`mods/LootBeams/config/config.json` が自動生成されます。

---

## 設定

`<Instance>/mods/LootBeams/config/config.json` を編集し、ゲームを再起動すると反映されます。

| 設定 | 初期値 | 動作 |
| --- | --- | --- |
| `enabled` | `true` | Mod 全体の有効・無効 |
| `showCommon` | `true` | コモンアイテムのビーム表示 |
| `useCustomNameColor` | `true` | カスタム名の先頭にある基本色コードを使う |
| `fadeNearPlayer` | `true` | 至近距離でビームをフェードアウトする |
| `renderDistance` | `24.0` | カメラからの表示距離（`4.0`～`96.0` ブロック） |
| `beamRadius` | `1.0` | ビームの太さ倍率（`0.1`～`5.0`） |
| `beamHeight` | `1.0` | ビームの高さ倍率（`0.2`～`10.0`、`1.0` で全長約 2 ブロック） |
| `beamYOffset` | `0.0` | ビームの縦位置オフセット（`-4.0`～`8.0`） |
| `beamAlpha` | `0.85` | ビームの不透明度（`0.0`～`1.0`） |
| `renderNametags` | `true` | ネームタグ表示の有効・無効 |
| `renderNametagsOnLook` | `true` | アイテムに視線を合わせたときにネームタグを表示 |
| `renderStackCount` | `true` | スタック数が 2 以上のとき `x個数` を表示 |
| `nametagLookSensitivity` | `0.025` | 視線判定の許容範囲（`0.002`～`0.5`） |
| `nametagScale` | `1.0` | ネームタグの表示倍率（`0.4`～`2.5`） |
| `nametagYOffset` | `0.75` | ネームタグの縦位置オフセット（`-2.0`～`4.0`） |

---

## ビルド方法

Windows x64 環境の `clang-cl` と `xmake` 3.x が必要です。

```powershell
xmake f -m release -y
xmake -y
```

LeviLamina ヘッダーのパスを変更する場合は `--ll_src=<path>` を指定してください。成果物は `bin/LootBeams/` に出力されます。

---

## クレジット・ライセンス

- 着想元：[shiroroku/LootBeams](https://github.com/shiroroku/LootBeams)（MIT）
- ライセンス：[MIT License](LICENSE)
