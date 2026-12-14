# FG 16 mm 注釈付き回路図

[KiCadプロジェクト](rp2350ss-fg16-annotated.kicad_pro) · [回路図](rp2350ss-fg16-annotated.kicad_sch) · [SVG](rp2350ss-fg16-annotated.svg) · [高解像度PNG (8800 × 4678)](rp2350ss-fg16-annotated.png)

[現行40.78 mm版](../README.md)の[正本](../rp2350ss-fg-16mm-slim3-fit.kicad_sch)から生成した注釈付きの説明用コピー。正本と75ネット・254端子・61部品が一致し、ERCは0件。日本語注釈はKiCadで編集可能（Noto Sans CJK JP推奨）。親フォルダのライブラリを参照するため、フォルダ構成を保って開く。

正本を変更したら、このフォルダで次を実行し、同じ名前で上書きする（KiCad 10、Inkscape、Noto Sans CJK JP）。

```sh
python3 annotate.py ../rp2350ss-fg-16mm-slim3-fit.kicad_sch rp2350ss-fg16-annotated.kicad_sch
kicad-cli sch erc --exit-code-violations -o /tmp/rp2350ss-fg16-annotated-erc.rpt rp2350ss-fg16-annotated.kicad_sch
kicad-cli sch export svg --exclude-drawing-sheet -o . rp2350ss-fg16-annotated.kicad_sch
inkscape rp2350ss-fg16-annotated.svg --export-width=8800 --export-filename=rp2350ss-fg16-annotated.png
```
