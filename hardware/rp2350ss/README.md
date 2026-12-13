# RP2350ss 基板設計

| 版 | データ | 状態 |
|---|---|---|
| **14.8 mm / Astra A2** | [設計と配線図](14.8mm/README.md) · [KiCadプロジェクト](14.8mm/rp2350ss.kicad_pro) · [基板図](14.8mm/board.svg) | 元のAstra A2。USB-Cは16 mm版と別部品。製造未承認 |
| **16 mm / FG・切断線33.13 mm** | [設計と検査結果](16mm/README.md) · [KiCadプロジェクト](16mm/rp2350ss-fg-16mm-slim3-fit.kicad_pro) · [配線比較図](16mm/RP2350ss-A2-16mm-compact-comparison.svg) | 全長版は未接続・DRCエラー0。切断試験ではC23が端に近く、製造未承認 |

それぞれのフォルダにPCB、回路図、ライブラリを収録。対応する `.kicad_pro` を開く。

旧P30と回路図生成・配線試験の一式は [rp2350ss-legacy](../rp2350ss-legacy/README.md) に移動した。設計方針は [RP2350ssハードウェア](../../docs/rp2350ss-hardware.md) を参照。
