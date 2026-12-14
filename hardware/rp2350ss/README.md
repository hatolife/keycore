# RP2350ss 基板設計

| 版 | データ | 状態 |
|---|---|---|
| **14.8 mm / Astra A2** | [設計と配線図](14.8mm/README.md) · [KiCadプロジェクト](14.8mm/rp2350ss.kicad_pro) · [基板図](14.8mm/board.svg) · 層別グリッド [SVG](14.8mm/RP2350ss-A2-14.8mm-layers-grid.svg) / [PNG](14.8mm/RP2350ss-A2-14.8mm-layers-grid.png) · 注釈付き上面組立図 [SVG](14.8mm/RP2350ss-A2-14.8mm-top-assembly.svg) / [PNG](14.8mm/RP2350ss-A2-14.8mm-top-assembly.png) | 元のAstra A2。USB-Cは16 mm版と別部品。製造未承認 |
| **16 mm / FG・全長40.78 mm** | [設計と検査結果](16mm/README.md) · [KiCadプロジェクト](16mm/rp2350ss-fg-16mm-slim3-fit.kicad_pro) · [全4層図](16mm/RP2350ss-A2-16mm-all-copper-45deg.svg) · 層別グリッド [SVG](16mm/RP2350ss-FG-16mm-layers-grid.svg) / [PNG](16mm/RP2350ss-FG-16mm-layers-grid.png) · 注釈付き上面組立図 [SVG](16mm/RP2350ss-FG-16mm-top-assembly.svg) / [PNG](16mm/RP2350ss-FG-16mm-top-assembly.png) | 40.78 mm全機能版・33.13 mm切断モデルのDRC通過。初回試作用データ整備済み。業者のCAM確認・実機検証は未実施 |

層別配線グリッドは、上面組立図と4銅層を表面視点で並べた確認用の図。基板データから再生成するには、このフォルダで `/usr/bin/python3 render-layer-grids.py --png` を実行する（KiCad 10 CLI、KiCad の Python モジュール `pcbnew`、PNG出力には Inkscape が必要）。

**図中に名前を直接表示:** [14.8 mm版](14.8mm/RP2350ss-A2-14.8mm-direct-layers.svg) / [16 mm版](16mm/RP2350ss-FG-16mm-direct-layers.svg)。各版のREADMEに上面組立図単体とPNGも掲載。再生成は `/usr/bin/python3 render-direct-labels.py --png`（`pcbnew` と Inkscape が必要）。

それぞれのフォルダにPCB、回路図、ライブラリを収録。対応する `.kicad_pro` を開く。

旧P30と回路図生成・配線試験の一式は Git 履歴の [rp2350ss-legacy](https://github.com/hatolife/keycore/blob/bb42b77a22383e847f383e4c821e95b956e760f5/hardware/rp2350ss-legacy/README.md) で参照できる。現行の `main` には含めない。設計方針は [RP2350ssハードウェア](../../docs/rp2350ss-hardware.md) を参照。
