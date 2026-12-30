# FG 16 mm 注釈付き回路図

**FG16は発注停止。** [J1の部品図と実装位置の不一致](../../../../docs/fg16-j1.md)により、図面どおりの部品ではUSBのD+とD−が同じ配線に入ります。単体の導通確認と設計の照合まで、以下のデータで発注・実装・通電しないでください。

[KiCadプロジェクト](rp2350ss-fg16-annotated.kicad_pro) · [回路図](rp2350ss-fg16-annotated.kicad_sch) · [SVG](rp2350ss-fg16-annotated.svg) · [高解像度PNG (8800 × 4678)](rp2350ss-fg16-annotated.png)

[現行40.78 mm版](../README.md)の[正本](../rp2350ss-fg-16mm-slim3-fit.kicad_sch)から生成した注釈付きの説明用コピー。正本と75ネット・254端子・61部品が一致し、ERCは0件。日本語注釈はKiCadで編集可能（Noto Sans CJK JP推奨）。親フォルダのライブラリを参照するため、フォルダ構成を保って開く。

正本を変更したら、このフォルダで次を実行し、同じ名前で上書きする（KiCad 10、Inkscape、Noto Sans CJK JP）。

```sh
python3 annotate.py ../rp2350ss-fg-16mm-slim3-fit.kicad_sch rp2350ss-fg16-annotated.kicad_sch
kicad-cli sch erc --exit-code-violations -o /tmp/rp2350ss-fg16-annotated-erc.rpt rp2350ss-fg16-annotated.kicad_sch
kicad-cli sch export svg -o . rp2350ss-fg16-annotated.kicad_sch
inkscape rp2350ss-fg16-annotated.svg --export-width=8800 --export-filename=rp2350ss-fg16-annotated.png
```
