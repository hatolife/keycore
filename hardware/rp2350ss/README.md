# RP2350ss 基板設計

**FG16は発注停止。** [J1の部品図と実装位置の不一致](../../docs/fg16-j1.md)により、図面どおりの部品ではUSBのD+とD−が同じ配線に入ります。単体の導通確認と設計の照合まで、以下のデータで発注・実装・通電しないでください。

**現行FG16（8f55f6b）を33.13 mmで切断しないでください。** [単品Gerberの検査](../../docs/fg16-checks.md#全長版を切断したときの断線)でGNDと3V3の分断を確認しました。標準・LED付きの両方が対象です。

| 版 | データ | 状態 |
|---|---|---|
| **14.8 mm / Astra A2** | [設計と配線図](14.8mm/README.md) · [KiCadプロジェクト](14.8mm/rp2350ss.kicad_pro) · [基板図](14.8mm/board.svg) · 層別グリッド [SVG](14.8mm/RP2350ss-A2-14.8mm-layers-grid.svg) / [PNG](14.8mm/RP2350ss-A2-14.8mm-layers-grid.png) · 注釈付き上面組立図 [SVG](14.8mm/RP2350ss-A2-14.8mm-top-assembly.svg) / [PNG](14.8mm/RP2350ss-A2-14.8mm-top-assembly.png) | 元のAstra A2。USB-Cは16 mm版と別部品。製造未承認 |
| **16 mm / FG・全長40.78 mm** | [設計と検査結果](16mm/README.md) · [KiCadプロジェクト](16mm/rp2350ss-fg-16mm-slim3-fit.kicad_pro) · PCB全5面 [SVG](16mm/RP2350ss-FG-16mm-direct-layers.svg) / [PNG](16mm/RP2350ss-FG-16mm-direct-layers.png) · [注釈付き回路図](16mm/annotated/README.md) | 発注・切断停止。J1の端子順と切断による電源の分断を要修正。 |

14.8 mm版の旧形式の層別配線グリッドは、上面組立図と4銅層を表面視点で並べた確認用の図。基板データから再生成するには、このフォルダで `/usr/bin/python3 render-layer-grids.py --png` を実行する（KiCad 10 CLI、KiCad の Python モジュール `pcbnew`、PNG出力には Inkscape が必要）。

**16 mm版のPCB図は既存名のSVG＋高解像度PNGの1組のみ。** `/usr/bin/python3 render-direct-labels.py --variant 16mm --png` で上書き生成する（`pcbnew` と Inkscape が必要）。回路図は[専用手順](16mm/annotated/README.md)で正本から更新する。

それぞれのフォルダにPCB、回路図、ライブラリを収録。対応する `.kicad_pro` を開く。

旧P30と回路図生成・配線試験の一式は Git 履歴の [rp2350ss-legacy](https://github.com/hatolife/keycore/blob/bb42b77a22383e847f383e4c821e95b956e760f5/hardware/rp2350ss-legacy/README.md) で参照できる。現行の `main` には含めない。設計方針は [RP2350ssハードウェア](../../docs/rp2350ss-hardware.md) を参照。
