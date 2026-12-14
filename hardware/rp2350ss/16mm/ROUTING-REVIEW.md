# FG 16 mm版：4層の手配線・線幅レビュー

- 対象 PCB: `96a611fe3b99f934554b2bf1b0887f2e05c6b8d1` → `0bb67f0fe5df99b446ff52a7e427bd8edaac1570`。基板外形、61フットプリント、266パッドとそのネット割り当て、回路図、BOM/CPLは維持。
- Astra 6.3で旧版の全834直線区間と128ビアを層別に確認。手で選んだ経路だけ修正し、自動配線は使用していない。
- [配線の変更前後（SVG）](https://github.com/hatolife/keycore/blob/6c5785711ff46eb1594110451de03e0f52d0a3b5/hardware/rp2350ss/16mm/RP2350ss-FG-16mm-routing-refine.svg) / [PNG](https://github.com/hatolife/keycore/blob/6c5785711ff46eb1594110451de03e0f52d0a3b5/hardware/rp2350ss/16mm/RP2350ss-FG-16mm-routing-refine.png)。

| 層 | 線分数 | 配線の整理 | 線幅の見直し |
|---|---:|---|---|
| A / F.Cu | 411 → 400 | GP6〜GP12の逃げ、局所GND、C13の3V3、R13.2のSE_SCLを整理 | U4付近の5V_SYS 0.32→0.35 mm。広げられる3V3・GND区間を主に0.18 mmへ |
| B / In1.Cu | 128 → 101 | GPIOの細かい折れ・遠回りを除去。R13.2のSE_SCLをA層へ | 3V3 0.15→0.22 mm、余裕のあるGND 0.10→0.15 mm、一部のGPIOを0.12 mmへ |
| C / In2.Cu | 144 → 119 | GPIO束の直線化、J3.1向け5V_SYSの段差を整理 | 5V_SYSは内層のまま最細0.10→0.11 mm。細い区間約4.99→1.59 mm、残りは0.18 mm |
| D / B.Cu | 151 → 134 | J2.6の3V3は既存ビアから素直に接続し、GNDベタの分断を回避。SWD・RUNの段差、GND・VBUSの迂回を整理 | USB_VBUSを0.28 mm、TP5側5V_SYSを0.22→0.30 mm、3V3幹線の広い区間を最大0.40 mmに |

総線分834→754、中心線の合計878.840→873.424 mm。接続点を重複させず、直線区間は45°刻み。細い逃げや等ピッチの信号束は、クリアランスを削ってまで拡幅しない。USB差動/ESD、QSPI、水晶、LXの配線・線幅とJ1切り欠きのキープアウトは変更していない。

ビアは128→127。R13.2のSE_SCLをA層で既存ビアまでつなぎ、不要な層移動1個を削除。残り127個は移動せず、TPの整列、近接していても別用途のGND帰路を維持した。ドリルと表面ペースト開口の重なりは3→2（C18.2、R13.1）。ビアの樹脂充填・銅キャップ指定は維持し、U3のGNDビアも製造時確認対象。

KiCad 10でベタ再充填後、全長版のDRC・未接続・回路図不一致・ERCは各0件。33.13 mmの独立切断モデルもDRC・未接続0件。これは電流容量・製造公差・手切断・実機動作の確認ではない。J3.1 5V_SYSのJ1固定穴横は公称間隔が設計下限に近く、初回は製造側CAM確認を行う。J3.1を外部負荷の電源にする場合の許容電流は未確認。

## 追加修正：表層の指定箇所と図面表示

PCB blob `6016d3cac5116d3d8a830e349529deb16b9f3cd5`。A層の USB_VBUS、USB_D_P、VREG_AVDD、左右のGNDを手修正。A層400→393区間、全体754→747区間（873.424→871.914 mm）。USB_D_Pの線幅と総配線長（4.8901 mm）、127ビアの位置・寸法、部品とパッド、基板外形、J1禁止領域を維持。DRC・未接続・回路図不一致・ERCは0件。上段の比較画像・表は初回4層レビューの記録。

現行のdirect図では、Top AssemblyにF.Fab由来の部品外形、A層に表面パッドを表示。各層に適用するJ1/L1/X1の禁止領域は破線、33.13 mmの任意切断位置は別の線で表示する。

## 画像レビュー：USB-C周辺・RP2350左側・SW周辺

[変更前後の拡大図（PNG）](https://github.com/hatolife/keycore/blob/6c5785711ff46eb1594110451de03e0f52d0a3b5/hardware/rp2350ss/16mm/RP2350ss-FG-16mm-visual-review.png) / [SVG](https://github.com/hatolife/keycore/blob/6c5785711ff46eb1594110451de03e0f52d0a3b5/hardware/rp2350ss/16mm/RP2350ss-FG-16mm-visual-review.svg)。
PCB blob `6016d3c` → `dc7337031729f39fa57d899b91cb98e7eb1e6fe6`。D1.2の不要なVBUS枝線を除去。U2.9のGNDビアは維持して直結し、C7周辺の電源・GNDビアを縦に整列。R15は基板幅の中心 X=57.40 mm に置き、SW1/SW2のGND配線・ビアを左右対称化。BOOTSELは層を切り替えるが、RESET_SWは表面でつながるのでビアは追加しない。
配線747→733区間、871.914→869.801 mm。ビア127個、GNDベタの分割数・USB信号の配線・基板外形はそのまま。DRC/ERC・未接続・回路図不一致・短縮モデルのDRC/未接続はいずれも0件。発注にはこの版のGerber、CPLおよびビア座標を使用すること。

## 水晶・QSPIの帰路とベタ表示

[水晶直下の比較図（PNG）](https://github.com/hatolife/keycore/blob/6c5785711ff46eb1594110451de03e0f52d0a3b5/hardware/rp2350ss/16mm/RP2350ss-FG-16mm-crystal-return.png) / [SVG](https://github.com/hatolife/keycore/blob/6c5785711ff46eb1594110451de03e0f52d0a3b5/hardware/rp2350ss/16mm/RP2350ss-FG-16mm-crystal-return.svg)。
PCB blob `dc73370` → `731c6388499f5310087e1ae5eee10046492dbc32`。GP15の段差をなくし、水晶配線から離してBのGND被覆を改善。配線中心線の直下にベタがない長さは、XIN 1.902→1.393 mm、XOUT 0.208→0 mm、XTAL_OUT 0.568→0 mm。QSPI_SD3のC層直下のDのGND欠落は1.848→1.383 mm。QSPI_CS（QSPI_SS）のD層分岐直下のCの3.3 Vベタ欠落は合計9.093→8.093 mm。いずれも幾何学的な投影であり、信号品質やインピーダンス測定ではない。

GP11〜14、USB D+/D−の実配線、B層GNDの橋渡し、部品座標、127ビアの座標・寸法は維持。GP11/12のD層移設案はGND分割が増えるため、J1側D+の変更案は隣接GNDの幅が狭くなるため不採用。DRC、ERC、未接続、回路図不一致0件。direct層別図には保存済みのベタを表示し、Top Assemblyではベタを省略。

## 追加修正：XIN直下とJ1側のGNDを改善

[変更前後（PNG）](https://github.com/hatolife/keycore/blob/6c5785711ff46eb1594110451de03e0f52d0a3b5/hardware/rp2350ss/16mm/RP2350ss-FG-16mm-crystal-return-r2.png) / [SVG](https://github.com/hatolife/keycore/blob/6c5785711ff46eb1594110451de03e0f52d0a3b5/hardware/rp2350ss/16mm/RP2350ss-FG-16mm-crystal-return-r2.svg)。PCB blob `731c638` → `73054152b0ad6ff8a4f6e304d8789ab78a20d6f6`。
- GP11〜14をB層内で0.30 mm寄せ、XINの直下にGNDがない長さを1.393→1.093 mmに短縮。XOUT・XTAL_OUTは0 mmを維持。B/DのGND分割数は14/8で増やさず、水晶近傍のGNDビア3本の接続を維持。
- J1の反転側D+をCで直線化し、近傍にB/DのGNDをつなぐビア1本を追加。CのD+直下にDのGNDがある長さは約0.56→0.61 mm。DのVBUSを同じ0.28 mm幅で調整し、D+／CC2ビアとの公称銅間隔は約0.123 mm。USBの主差動経路とJ1の配線禁止領域はそのまま。
- QSPIのD層CSプルアップ分岐をわずかに寄せ、SD3直下のGND欠落を1.383→1.122 mmに短縮。CS自身のC層3.3 Vベタ投影上の欠落は8.093→8.107 mm。いずれも幾何チェックであり、90 Ωや波形の実測ではない。
- 128ビア、配線731区間。DRC/ERC、未接続・回路図不一致は0。基板外形・部品位置・BOM/CPLは変更なし。ビア座標とGerber/ドリルはこのバージョンの試作セットを利用。

## A層のGNDベタと図の統合

PCB blob `e9df0ffd137a219b216b93bbf428405dd315e26a`。表面AにGNDベタを追加（保存済み充填166.1 mm²、浮き銅は除去）。USB差動、X1、L1/LXとJ1のシェル／切り欠き周辺ではベタを避け、既存配線・ビア・パッド・外形およびB/C/Dの充填は変更しない。全長版DRC・ERC・未接続・回路図不一致と短縮版のDRC・未接続は0件。現行PCB図は[SVG](RP2350ss-FG-16mm-direct-layers.svg)と[PNG](RP2350ss-FG-16mm-direct-layers.png)だけ。

## 浮きベタの点検と基板下端のGND接続

PCB blob `b160dd57a9c037d990d25a5507817e2bd55ebeb4`。切り欠き、USB差動、水晶、L1周辺のベタ禁止は維持。別コピーの診断で、実機データから除外されていた面を確認。基板下部の中央、SWとテストパッドの間（X=57.40、Y=88.75 mm）にGNDビアを1本追加し、B層を介してAとDの領域を接地。AのGND 166.12→171.99 mm²、DのGND 312.28→321.26 mm²。Cの3.3 Vベタはビアの逃げで0.47 mm²減るが領域数は同じ。浮いた銅は引き続き除去し、ほかは絶縁間隔と禁止領域を優先する。配線・部品位置・BOM・CPLは変更なし。全長・短縮モデルのDRC、未接続およびERCは0件。Gerber/ドリルと129本のVIA-FILL.csvはこの版を使う。

### 既存のGNDビアを転用

PCB blob `2dec632b6f9beca018552b4d7424c2b4eed94fe1`。R15.1近傍のRUNビアとSW1.1のUSB_BOOTビアは信号接続用であり、GNDには転用不可。SW2.2はA層の充填後GNDベタですでに接地されるため、SW2脇のGNDビアを下部中央（X57.40、Y88.75 mm）に転用し、旧位置へ伸びる不要な短い枝を削除。SW1側を動かす別案ではB層GNDが約8.31 mm²減るため不採用。今回の案ではA/B/DのGNDの領域数と面積は変わらず、SW1とテストパッドの接地ビアを維持。部品位置、信号配線と銅箔禁止領域は変更なし。ビア129→128、DRC/ERC・未接続・回路図不一致は0件。

### D層：X1上側のSWDIO/RUNを上寄せ

PCB blob `a9a941afe2b2c492fad622bb6def7800ff0e0b0f`。SWDIO/RUNの水平部をUSB-C側へ0.20 mm移し、2本の間隔とX1の配線禁止領域を維持。D層GNDの面積321.263→321.736 mm²、領域数9のまま。0.30 mm案はGP12ビアのクリアランス0.075 mmで不採用。採用案の同箇所の公称間隔は約0.175 mm。ビア、部品、外形、信号のネット割り当て、BOM/CPLは変更なし。全長・短縮モデルのDRC、ERC、未接続は0。
