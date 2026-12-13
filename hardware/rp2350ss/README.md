# RP2350ss 設計記録

2026-12-09。設計レビュー用・製造不可。設計方針の正本は [docs/rp2350ss-hardware.md](../../docs/rp2350ss-hardware.md)。

## 最新KiCadプロジェクト（P30 / 0116-207）

[KiCadプロジェクト](schematic/kicad/rp2350ss.kicad_pro) / [回路図](schematic/kicad/rp2350ss.kicad_sch) / [PCB](schematic/kicad/rp2350ss.kicad_pcb)

`schematic/kicad/rp2350ss.kicad_pro` を開くと、同じディレクトリにある6シートの回路図と最新PCBを参照できる。PCBは [0116-207-v4-p30-hdr](0116-207-v4-p30-hdr/) の `d2cff59` 時点の生成物と同一（blob `8fe33d4391b8ac29e86d2534bbe615cf5cb9543f`）。現行RGB端子接続案と60部品・252端子（NCを含む）・58ネットが一致することを確認した。配線形状は変更していない。

[最新表面図](0116-207-v4-p30-hdr/RP2350ss-14.8-rgb-front.svg) / [最新4層図](0116-207-v4-p30-hdr/RP2350ss-14.8-rgb-layers.svg) / [充填後DRC記録](0116-207-v4-p30-hdr/kicad-drc-fill.rpt)

最新の保存済みDRCは違反92件（暫定ライブラリ60件、基板端離隔32件）、未接続3件（C14.2、U5の内部結線2件）。GNDゾーンはPCBファイルを開いた後に必要に応じて再充填する。ERC・正式ランド・回路図とPCBのフットプリントリンク・実機は未検証または未整備。製造不可。

ディレクトリ直下の `RP2350ss-14.8-rgb.kicad_pcb`、モデル、配線JSON、SVGは旧ルータ・比較試験の基準データとして残す。最新設計の閲覧には上記プロジェクトを使用する。再同期手順は [回路図README](schematic/README.md#最新pcbの同期) を参照。

## 回路図

[回路図6シート（部品間を配線でつないだ図）](schematic/README.md)。端子接続案から生成し、描いた配線から接続を再構成して全252端子・58ネットの一致を検証済み。[KiCad回路図](schematic/kicad/rp2350ss.kicad_sch)を同じ配線から生成し、KiCadのネットリスト出力でも一致を確認済み。ERC・メーカー資料との端子名照合は未完了（[0117](../../issue/0117-rp2350ss-schematic.md)）。

[![RP2350ss 回路図 全6シート](schematic/rp2350ss-schematic-all.svg)](schematic/rp2350ss-schematic-all.svg)

## 旧14.8 mm RGB版・4層PCB（比較・再現用）

![RP2350ss RGB 4層部分配線](RP2350ss-14.8-rgb-layers.svg)

[KiCad PCB](RP2350ss-14.8-rgb.kicad_pcb) / [表面実装](RP2350ss-14.8-rgb-front.svg) / [a層](RP2350ss-14.8-rgb-layer-a.svg) / [b層](RP2350ss-14.8-rgb-layer-b.svg) / [c層](RP2350ss-14.8-rgb-layer-c.svg) / [d層](RP2350ss-14.8-rgb-layer-d.svg)

旧14.8 mm ZIPの原本取得ができなかったため、読み出し可能な15.4 mm版PCBのローカルランド形状と現行RGB配置CSV・端子接続案からPCBを再構築し、配線を新規探索した。旧配線座標は流用していない。現行の65部品・262番号付き端子・61ネットを使用。D2のランドはV6のメーカー資料、SWは4.45 mm端子間隔を基にした暫定ランド。すべての実フットプリントは要照合。

| 項目 | 現行RGB部分配線 |
|---|---:|
| 幅 × 長さ | 14.8 × 62.5 mm |
| 切断位置 | 38.21 mm |
| 完全接続（GND除外） | 38 / 60 ネット |
| 未完了ネット / 最低残接続 | 22 / 40 |
| 配線セグメント / ビア | 967 / 136 |
| Fan-in / Fan-out | 27 / 4 |
| GND接続候補 | 54 / 54（ゾーン未充填） |
| a層セグメント / 長さ | 587 / 332.85 mm |
| b層 | GNDゾーン2領域、未充填・LX Keepoutあり |
| c層セグメント / 長さ | 214 / 199.82 mm |
| d層セグメント / 長さ | 166 / 181.41 mm |

モデルに対する独自の全銅箔ペア検査では異ネット短絡・0.1 mm離隔違反・ビア間隔違反・via-in-pad・基板外銅箔は各0件。USBデータ4ネット、CC1/CC2、RGB信号2ネットは幾何学上接続済み。3V3、USB_VBUS、QSPI_SD0/SD3、GPIO等は未完了。b層のSVGのハッチは未充填ゾーン領域を表し、実際の銅箔充填結果ではない。差動ペア品質、電源品質、GND連続性、切断後の機能、KiCad読込・ERC/DRCは未検証。製造不可。

再現: [ランドモデル](pcb-14.8-rgb-model.json)、[配線・検証結果](pcb-14.8-rgb-routes.json)、[配線探索](route-rgb-draft.cjs)、[PCB/SVG生成](export-rgb-draft.cjs)。同ディレクトリで `node repair-cc-0116.cjs`、`node export-rgb-draft.cjs` を実行する。SVGとPCBは同一の配線座標を使う。今回の実行はJavaScript環境で行い、Node.jsでの再実行およびKiCad正式検証は未実施。

## 0116 配線重要度・探索順

[配線重要度定義](routing-priority.json) / [改善チケット](../../issue/0116-rp2350ss-pcb-routing-quality.md)。GNDを含む全61ネットをP0〜P5に分類し、電源・発振・USB差動・QSPIを優先する。重要回路の領域予約、グループ配線と品質ゲートを先に設計する。優先度順の実験モードと水晶保護領域を実装し、旧配線なしで試験した。P0の3V3未接続により下位配線を停止した。採用PCBには未反映。製造不可。

## 0115 製造前信頼性改善

[レビュー結果](0115-review.md) / [暫定BOM](bom-14.8-rgb-draft.csv) / [SE DPD選択案](0115-se-dpd.md) / [初回実機検証](0115-bringup.md)。LX表層化、L1ドット側VOUT、C18公称4.7 µF、内層15・表層1 Rule Area、切断線近傍GND接続候補を反映。赤破線はKeepout。旧版より1V1配線長および最低残接続数が悪化しており、正式ランド、電源帰還と全配線を優先して再改善する。L1正式ランドとC18近接は未成立。GP25割当は未変更。製造不可。

## 基板配置図（配線なしの比較用）

![RP2350ss 14.8 mm RGB部品配置図](placement-14.8-rgb.svg)

[SVGを直接開く](placement-14.8-rgb.svg)。現行の配置CSV・端子接続案から生成した部品面のレビュー用図。全65部品の位置・角度、外部端子名、切断線、RGB操作部を表示する。部品外形・ランドは暫定的な描画であり、実配線やKiCadの銅箔プロット、DRC結果ではない。

## 採用方針

RP2350ssはRP2350とSecure Elementを搭載する小型共通マイコンモジュール。自作キーボードの入力制御・認証・設定管理に利用し、SSS44等の薄型キーボードへの垂直実装を想定する。14.8 mm幅を第一候補とし、15.4 mmを許容限界とする。端面スルーホールは採用しない。4層・1.6 mm厚・片面PCBA、RP2350A −45度配置、左右16端子ずつ2.54 mmピッチの連続した通常PTH。穴径1.0 mm、ランド径1.6 mm、端から穴中心1.25 mmは暫定。切断前62.5 mm、切断線38.21 mm、切断可能長24.29 mm。USB-C突出と公差を含む使用時外形は49.5 mm未満を目標とする。これ以上の寸法縮小より全配線・品質を優先する。

a=表面重要配線、b=GND基準面、c=電源・長手信号、d=幅方向信号。QFN内向きFan-inと通常貫通via（0.20/0.45 mm候補）を使う。有料Via-in-Pad、HDIは原則不採用。初回2枚PCBA、SE両方搭載、送料・税等を含む総支払1万円を目標とし、正式見積もりと利用者判断を経る。

## 基板仕様

Cherry MXを使用した薄型キーボードへの垂直実装を想定し、基板幅14.8 mmを第一候補とする。キーピッチ16.5 mmの3キー分（49.5 mm）未満に収まるよう、必須回路と切断可能領域を分離する。

| 項目 | RP2350ss（設計途中） |
|---|---:|
| 基板幅 mm | 14.8 |
| 切断前長 mm | 62.5 |
| 切断可能長 mm | 26.83 |
| 切断後長 mm | 35.67 |
| 切断前面積 mm² | 925 |
| 切断後面積 mm² | 527.916 |
| 外部GPIO | 26 |
| 切断後GPIO | 20 |
| 基板厚 mm | 1.6 |
| 層数 | 4 |
| 実装 | 片面 |
| SE | SE051C2候補 |

切断後の外形長はUSB-Cコネクタの突出・切断公差を含めて検証する。上記寸法は配置・部分配線段階の設計値であり、全配線・実機検証は未完了。

## 回路・端子

主要部品はU1 RP2350A-A4、U2 W25Q128JVPIQ（16 MiB）、U3 SE051C2HQ1/Z01XDZ、U4 AP2112K-3.3、U5 USBLC6-2SC6、J1 HRO TYPE-C-31-M-12、D1 PMEG2010ER、X1 ABM8-272-T3 12 MHz、L1 3.3 µH（C42411119）。R11はDNP。TRRS（J4・JP1・R8・TP6）とTP8（QSPI_SS）は0116-196で廃止。GP17はRGB LED制御（新案）、GP20/21はSE専用I2C、GP25はUSB VBUS検出（USB VBUS DET機能。0116でGP24から変更。J3は0116-201で上から降順GP29…GP14に並べ替え（GP24はJ3.6）。分圧R9=47k/R10=68k、U1.37直近にC26=100n）。旧単色LED回路図は64シンボル、258端子、61ネット（GND含む）、15明示NC。新RGB端子接続案は60部品、252端子、58ネット（GND含む、0116-196でTRRS等を廃止）。部品と接続は暫定であり、メーカー端子定義や電源・デバッグ仕様の正式レビューは残る。

| 行（USB側から） | J2 左 | J3 右 |
|---|---|---|
| 1 | GP0 | 5V_SYS |
| 2 | GP1 | GP29 |
| 3 | GP2 | GP28 |
| 4 | GP3 | GP27 |
| 5 | GP4 | GP26 |
| 6 | 3V3 | GP24 |
| 7 | GND | GP23 |
| 8 | GP5 | GND |
| 9 | GP6 | GP22 |
| 10 | GP7 | GP19 |
| 11 | GP8 | GP18 |
| 切断線 | 35.67 mm | 35.67 mm |
| 12 | GP9 | GP16 |
| 13 | GP10 | GP15 |
| 14 | GP11 | GP14 |
| 15 | GP12 | GND |
| 16 | GP13 | 3V3 |

切断後は22端子、18 GPIO（GP0〜GP8、GP18、GP19、GP22〜GP24、GP26〜GP29）、GND 2本（J2.7・J3.8）、3V3（J2.6）、5V_SYS。0116-207（2026-12-13、利用者承認）でJ2/J3の中段にGND・3V3を移した（U1左右のデカップリングのGNDをヘッダの貫通穴からIn1へ直結するため。本体側からGP9・GP16が切断側へ移った）。0116-189（2026-12-12）で切断線を38.21から35.67（J2/J3の11番と12番端子の中間）へ上げ、当初はGP22/GP23の間で切る指定（GP10・GP23が切断側）。0116-201で利用者の許可（できるだけ数字順）によりJ3を上から降順GP29…GP14（U1外周の反時計回りの順、In2で交差なく引ける並び）に並べ替え、J3の切断側はGP15・GP14になった（切断線は11番と12番の間のまま）。SW1/SW2とテストパッドを切断可能とした。0116-196でTRRSとTP8を廃止し、テストパッドはSWCLK・SWDIO・RUN（上段）、5V_SYS・3V3・GND（下段）の6個の角パッドを2.54 mm格子の2行×3列（x=4.86/7.4/9.94、y=43.18/45.72）に整列。R7は必須側に残る。R15は0116-197で切断側（SW1とSW2の間）へ移した（U1下でRESET_SWの出口が無く、RUNはTP7で切断側へ出るため）。0116-197で切断線をまたぐSWCLK・SWDIO・RUN・USB_BOOT・3V3を手配線（すべて裏面で通過）。TP5（5V_SYS）は0116-198で、D1のパッド間の右寄りのvia(12.25,10.75)から裏面の右端x=12.435（幅0.09）を下ろして接続（VBUS_SENSEは内側のx=12.245へ寄せた）。GNDは0116-206〜207で手配線（C14.2・R2.2の2パッドは未接続、上下のIn1ゾーンの接続方針は未決）。切断後のBOOTSEL/RUN/SWDアクセス、外部3V3給電、信号スタブ、切断面処理は要検討。復旧用微小パッドは未追加。OTP不可逆操作は別途利用者確認。

## 実施履歴

最初の仮想配置探索は部品の占有領域と近接距離のみを評価。次に64シンボルのKiCad回路図・暫定フットプリント・部分配線を生成。15.4×62.5 mmの初版は切断後48.4 mm、GND除外43/60ネット完了、27 Fan-in・5 Fan-out、149 via、1136セグメント。KiCadが実行できず正式ERC/DRC未実施。

利用者の改善指示により、U4をUSB側へ移動、USB差動配線の迂回を削減する方針、X1を45度回転させU1へ近接、C22/C23/R14を整理、U3/R12/R13を近接、c/d層配線の短縮、SW1/SW2・TP1〜8を切断側へ移動。15.4 mm改善主案ではU4を2.375 mm、U3を2.25 mm USB側へ移動、X1回転270→225度、XIN端子距離3.18→1.70 mm、U3/R12のSDA端子距離2.13→0.96 mm、SDA/SCL合計34.28→9.56 mm。主案は42/60ネット完了（USB_DP未完了）、144 via。全4幅で64個の暫定フットプリントが干渉なく配置できた。異なる未完了ネットを含む配線長を全面的な改善とみなさない。

| 幅 mm・試行 | GND除外完了/60 | 最低残接続 | via | セグメント |
|---|---:|---:|---:|---:|
| 14.8 USB優先 | 34 | 41 | 140 | 987 |
| 15.0 USB優先 | 34 | 43 | 138 | 987 |
| 15.2 USB優先 | 35 | 41 | 143 | 985 |
| 15.4 USB優先 | 39 | 38 | 134 | 1080 |

旧単色LED版の14.8 USB優先案の記録。USBデータ・QSPI等の幾何学的接続は完了しているが、CC2、VBUS、3V3、GPIO、RUN、SWD等に未接続がある。GND53パッドのゾーンは未充填。独自幾何学検査の短絡・0.1 mm離隔・via間隔・via-in-pad・銅箔突出・courtyard重複は0件。正式KiCad検証の代替ではない。切断線を横切るセグメントはQSPI_SS、5V_SYS、GP29、GP11、RUN。切断後のコア接続や露出銅箔の処理は未検証。

## 操作部の整列配置（旧単色LED案・比較履歴）

SW1・D2・SW2を幅方向に同じ高さで並べ、R16をD2の直下（TRRS側）に移す。14.8 mm幅、切断線38.21 mm、既存の端子列・回路は維持する。部品面からUSB-C側を上に見て左からSW1（BOOTSEL）、D2（状態LED）、SW2（RUN/RESET）とする。

| 部品 | X mm | Y mm | KiCad角度 |
|---|---:|---:|---:|
| SW1 | 4.25 | 41.125 | 90° |
| D2 | 7.40 | 41.125 | 0° |
| SW2 | 10.55 | 41.125 | 90° |
| R16 | 7.40 | 42.625 | 0° |

[新しい配置候補CSV](placement-14.8-controls.csv)は旧[部分配線時の配置CSV](placement-14.8-usb.csv)から4部品の位置・角度のみ変更した別案。旧配線結果は新案に引き継がない。従来の仮想確保寸法（SW 4.5×3.7 mm、D2/R16 1.8×0.8 mm、PTH確保半径1.0 mm）で切断側の部品・端子との幾何学的干渉を検査した。SW対PTH最小余裕0.15 mm、D2/R16対SW最小余裕0.40 mm、SW確保領域と切断線の距離0.665 mm。正式フットプリント、実配線、ERC/DRCは未検証。GP17・R16 1 kΩ・D2緑色0402の既存回路を使用する。切断後は状態LEDが失われる点に注意し、常設表示要件は別途検討する。旧位置にあったD2/R16の空きは次のコア再配置に利用する。

## RGB操作部（利用者承認済み・現行設計案）

従来サイズのXUNPU TS-1088-AR02016（C720477、3.9×3.0×2.0 mm）を2個維持し、中央のD2をWS2812B-2020-V6（C52917434、2.2×2.0×0.84 mm）に変更する。R16は33 Ωのデータ直列抵抗候補、C25は100 nF/10 V（0402候補）を追加する。GP17のみを使用し5V_SYS給電とする（0116-191で3V3給電へ変更し、D2・R16・C25を本体側のX1の左へ移した。データシートp.1で3.3 V電源対応、最大定格VDD +3.3〜+5.3 V、p.5でVIH 0.55 VDD（5 V測定条件）を確認。0116-195のD案を採用し、D2の3V3はLDO出力のC2.1から表裏の専用線（約23.2 mm、via 2、幅0.09）で給電する）。DOは未接続。V6のメーカー図面p.2により端子番号1=DO、2=GND、3=DI、4=VDD、ランド0.7×0.7 mm、中心間隔1.83×1.10 mmを確認した。制御は800 kbps・GRB順24 bit・MSB first・リセットLow 280 µs以上を基準に現物と確認する。低輝度使用、PIO割当、5V_SYSの電源範囲・過渡電流・起動順序・逆給電・3.3 V信号のマージンを検証する。

| 部品 | X mm | Y mm | KiCad角度 |
|---|---:|---:|---:|
| SW1 | 4.25 | 41.875 | 90° |
| D2 | 7.40 | 41.875 | 90° |
| SW2 | 10.55 | 41.875 | 90° |
| R16 | 7.40 | 44.00 | 0° |
| C25 | 7.40 | 45.10 | 0° |

[現行配置CSV](placement-14.8-rgb.csv)・[現行端子接続案](pin-netlist-rgb-draft.txt)を再開時に使用する。旧単色案を保存したまま、65部品の参照名と262端子の対応を検査した。SWは端子突出を含め旧4.5×3.7 mmより長い仮の6.0×3.7 mm確保領域、RGBはメーカーランド・本体寸法を含む仮の2.9×2.3 mm確保領域とし、それぞれ90度回転。D2とSWの最小確保領域間隔0.15 mm、SWとPTH確保領域0.15 mm、SWと切断線0.665 mm。C25追加とSWの長手寸法増加に合わせTP1〜5/7/8とJP1を移動し、切断側の部品間・全外周PTH・基板端との重複なしを幾何学検査した（切断側全体の最小部品間隔0.05 mmはJ4周辺）。実ランド、組立公差、シルク、配線、正式DRCは要確認。切断後はRGB表示を失う。14.8 mm幅、切断位置38.21 mm、ピン割当は維持する。

参照: [RGB LED](https://jlcpcb.com/partdetail/Worldsemi-LED/C52917434)、[V6メーカー資料](https://datasheet.lcsc.com/datasheet/pdf/3d7b9e7b14ab294153a71be7a578635c.pdf?productCode=C52917434)、[SW](https://jlcpcb.com/partdetail/TS-1088-AR02016/C720477)。正式BOM・価格・在庫は未確定。旧KiCad原本ZIPは取得できなかったが、旧PCBのランド情報を用いて現行RGB版のPCBを再構築した。回路図原本の更新・正式ERC/DRCは未実施。

## 再開箇所

1. [0115](../../issue/0115-rp2350ss-preproduction-reliability.md)の電源周辺配置・正式ランドを優先し、現行RGB版PCBを起点に回路図を更新。実フットプリント、回路、電源、コネクタ、SEの照合とKiCad読み込み・ERC。
2. 14.8 mmで配置と配線を反復。U5/R3/R4の差動ペアを短く整合させ、必要時のみ層移動。X1周辺、SEプルアップ、c/d層の迂回を改善。逐次ルータのRip-up and Reroute、電源面分配を導入。残存端子数と幅を維持。
3. 全ネット、GND充填、正式DRC、電源/信号品質、切断後の復旧・絶縁・必須接続を検証。寸法制約は実装突出・公差込みで確認。
4. 正式BOM・CPL・Gerber・費用・実機検証。未完了の基板を発注しない。

## 保存データの範囲

本ディレクトリには会話で生成した14.8 mm USB優先案の全部品配置・部品値と部品番号候補、端子接続をテキストで転記する。KiCad本体、配線座標、全フットプリント、旧配線画像、探索スクリプトを含む原本ZIPは実行環境側の成果物であり、GitHub連携にローカルファイルを直接送る機能がないため、リポジトリには収録していない。現行RGB版については旧PCBランドから再構築したKiCad PCB・ランドモデル・配線座標・探索コード・各層SVGを収録済み。下記SHA-256で原本を識別し、別途収録すること。テキスト記録から原本PCBを完全再現できるとは限らない。

| 原本ZIP | SHA-256 |
|---|---|
| RP2350ss.20261209.162900.zip | 4ca7a27ccc4d52bcbd0f2e7c117c5489b42b8c15d6f5cecccf8e3ada9713ea70 |
| RP2350ss-pcb.20261209.165721.zip | 00b292ff71bda26b7243dfaa0b5504242a08a9fbc2b7913f1bb8457dbec5aada |
| RP2350ss-compact-study.20261209.zip | 41b3dcc2e8c052ba533036ad8439122017539d51bea80e2b75e29f9fe6e76507 |

旧単色LED版の原本は最新版ZIP内の trials/14.8-usb/。現行設計には上記の再構築RGB PCBを使用する。ZIPのメインディレクトリは15.4 mm主案であり混同しない。製造用データではない。

0116: 現行PCBの完全重複45セグメントを除去し、銅箔形状の集合が不変であることを確認して同一モデルからPCB/SVGを再生成した。部分重複・正式DRCは未検証。

## 0116 試験・診断の再現

- `node placement-0116.cjs --baseline`: 現行配置の上位接続ゲート試験。診断のみ全段階へ進む場合は `--diagnostic`。
- `node placement-0116.cjs --route`: U1移動量とL1回転の15候補を別ファイルに保存し、暫定配置成立案を実配線試験。
- `node audit-routing-0116.cjs pcb-14.8-rgb-model.json pcb-14.8-rgb-routes.json 0116-033-routing-audit.json`: 全ネット品質診断。

[配線診断結果](0116-033-routing-audit.json) / [配置候補](0116-067-placement-trials.json) / [全段階診断](0116-068-priority-diagnostic-trial.json)。いずれも正式ランド、GND充填、電気品質、KiCad ERC/DRC未検証。採用PCBの全61ネット配線は未成立。配線試験は現行PCBを上書きしない。

局所配線の失敗も停止対象に追加したため、現在の `--baseline` 試験ではC18局所配線失敗によりbuck段階で停止する。[局所ゲート試験](0116-024-priority-local-gate-trial.json)。水晶保護の既存配線修復2候補は侵入0件となったが既存接続を失ったため不採用。[mode 0](0116-066-crystal-repair-mode0.json) / [mode 1](0116-066-crystal-repair-mode1.json)。

## 0116 CC1/CC2局所修復（現行PCBに採用）

R1を(5,9,270°)から(13,6.75,90°)へ移動。CC1 12.879→6.674 mm、CC2 2.477 mmで新規接続、両線表層・ビアなし・他部品下通過0。R1のGND引出し1本とビア1個のみを更新し、非対象ネットの銅箔・USB区間長差は不変。38/60ネット接続、残接続40、GND候補54/54。独自検査は短絡・離隔・ビア間隔・via-in-pad・LX Keepout・基板外各0。正式コネクタ実装領域とERC/DRCは未確認、製造不可。

再現: [修復コード](repair-cc-0116.cjs) / [修復前モデル](0116-001-before-cc-model.json) / [修復前ルート](0116-002-before-cc-routes.json) / [現行品質診断](0116-034-routing-audit-after-cc.json)。旧ルータの直接起動は比較用の出力だけを生成する。

DC-DC: [グループ探索](buck-group-0116.cjs) / [探索結果](0116-003-buck-group-study.json)。メーカー推奨ランドのL1を試験モデルに使用。8候補の局所試験ではC18表層1.117 mmが成立したがLX・PGND・水晶の一部未成立、全体配置も未成立。不採用。

電源・QSPI追加試験: [電源](0116-023-power-repair-trials.json) / [QSPI](0116-028-qspi-keepout-trials.json) / [SD0接続候補](0116-027-qspi-clean-candidate.json)。VBUSはU5未接続、QSPIはSD3未接続・SCLK長増加のため不採用。14.8/15.4 mmの一括幅比較は実行時間上限で未完了。現行PCBはCC修復版を維持する。

## 0116 発振/C18の局所成立候補（不採用・比較用）

[モデル・配線](0116-016-clock-priority-candidate.json) / [KiCad PCB](0116-016-clock-priority-candidate.kicad_pcb) / [各層SVG](0116-016-clock-priority-candidate-layers.svg) / [表面SVG](0116-016-clock-priority-candidate-front.svg)。14.8 mm、局所14/14、C18表層1.263 mm。3V3残U1.38/U3.14の2端子で上位ゲート停止。L1旧暫定ランド、全ネット・電源面・正式DRC未成立、製造不可。現行PCBを置換しない。水晶保護は独自ルータで適用し、KiCad側等価ルールは未実装。

幅比較: [14.8/+2.54](0116-071-width-14.8-shift-2.54.json) / [15.4/0](0116-071-width-15.4-shift-0.json) / [15.4/+2.54](0116-071-width-15.4-shift-2.54.json)。一括試験ではなく各条件上位3候補を比較済み。全体配置は未成立。

再現: `node reproduce-clock-0116.cjs`（比較用ファイルのみ生成）、`node reproduce-clock-0116.cjs 15.4 0`（指定幅・U1移動量の上位3候補を探索）。

## 0116 電源・USB接続ゲート比較（不採用）

| 候補 | 接続済み/60 | 残接続 | 停止箇所 |
|---|---:|---:|---|
| [電源優先](0116-020-power-link-priority-trial-layers.svg) | 9 | 62 | USBデータ |
| [USB全4区間予約](0116-053-usb-inner-priority-trial-layers.svg) | 9 | 60 | 入力電源 |
| [P0/USB接続成立](0116-056-usb-power-bridge-trial-layers.svg) | 16 | 50 | QSPI |

各候補の同名 .json、.kicad_pcb、-audit.json を保存。最後の候補はP0/USB接続ゲートのみ通過、USB独立監査長差13.229/11.228/11.174/2.057mm、品質不合格。L1旧暫定ランド、GND未充填、正式DRC未実施。現行CC修復PCBを置換しない。

再現: `node reproduce-power-usb-0116.cjs power`、`node reproduce-power-usb-0116.cjs usb`、`node reproduce-power-usb-0116.cjs bridge`。比較用JSONを別名で出力し、現行PCBを上書きしない。

## 0116 USB内部結線・独立品質ゲート（不採用）

U5 USBLC6-2SC6は[ST DS4260 Rev7 p.1](https://www.st.com/resource/en/datasheet/usblc6-2.pdf) により1–6、3–4内部接続。試験では銅箔接続と部品装着時接続を別集計。KiCad側のjumper pad表現は未実装。U5.5→C3.1をc層へ分離して電源/USBの接続と長さ差を改善。[接続試験](0116-052-usb-inner-power-priority-trial.json) は装着時16/60、銅箔15/60、QSPIで停止。R3/R4微調整後の[品質ゲート候補JSON](0116-050-usb-geometry-gate-trial.json) / [PCB](0116-050-usb-geometry-gate-trial.kicad_pcb) / [各層SVG](0116-050-usb-geometry-gate-trial-layers.svg) は独立監査長差0.508/1.397/1.425/1.820mm、全4区間暫定目標0.5mm未達によりUSBで停止。装着時13/60、銅箔12/60。正式電気品質、L1正式ランド、GND充填、KiCad ERC/DRC未成立。現行PCBを上書きしない。

再現: `node reproduce-usb-quality-0116.cjs`。試験JSONを別名に出力する。

## 0116 USB差動同時探索・端子近傍合流（比較用・不採用）

[モデル・配線](0116-037-usb-branch-priority-trial.json) / [独立監査](0116-036-usb-branch-priority-audit.json) / [PCB](0116-037-usb-branch-priority-trial.kicad_pcb) / [各層SVG](0116-037-usb-branch-priority-trial-layers.svg) / [表面SVG](0116-037-usb-branch-priority-trial-front.svg)。14.8mm、U5角度90°・内部接続を利用した入出力反転、R3/R4を同じ高さに整列、U5→抵抗および抵抗→MCUはc層で同時探索、A/B端子はコネクタ近傍で合流。局所14/14・P0/USB全接続、4区間長差0.032/0.071/0.209/0.021mm、端間中心線長差0.220/0.259mm。長い2区間並走率67.5〜69.6%、対応ビア距離0.632mm。コネクタ2区間は暫定並走率未達のため厳格探索をUSBで停止。装着時13/60、銅箔11/60、残接続56。L1旧暫定ランド、GNDゾーン未充填、正式DRC未実施。現行38/60のCC修復版を上書きしない。

再現: `node reproduce-usb-branch-0116.cjs`。配置比較: `node usb-cluster-0116.cjs 14.8 --mcu-order`、`node usb-l1-cluster-0116.cjs 15.4`。比較結果は製造不可。

## 0116 L1/USB/QSPI一体配置・ESD GND比較（不採用）

[推奨L1ランド拡張探索](0116-072-usb-l1-expanded-14.8.json) / [縦向き探索](0116-073-usb-l1-vertical-14.8.json)。14.8mmでL1推奨ランドの合法配置を得たが最大局所13/14、LX/C4とUSB通路の両立未成立。別の旧L1候補に対して[基準面投影監査](0116-077-usb-reference-plane-audit.json) とU5.2の0.25mm幅、0.8mm長のGND局所接続を追加。[モデル・配線・監査](0116-079-usb-esd-ground-priority-trial.json) / [PCB](0116-079-usb-esd-ground-priority-trial.kicad_pcb) / [各層SVG](0116-079-usb-esd-ground-priority-trial-layers.svg) / [表面SVG](0116-079-usb-esd-ground-priority-trial-front.svg)。P0/USB装着時全接続・長差最大0.209mm、独自幾何違反0、USBコネクタ並走率未達。未充填計画面の投影診断であり帰還・ESD性能は未保証。正式L1ランド、KiCad DRC、全配線・GND充填未成立。現行PCBを上書きしない。

再現: `node reproduce-usb-esd-ground-0116.cjs`、`node usb-l1-expanded-0116.cjs 14.8`、`node usb-l1-vertical-0116.cjs 14.8`。比較用のみ、製造不可。

## 0116 CC1取付穴離隔・銅箔充填診断

現行CC1表層の7セグメントを3本に整理。J1取付穴からの既定KiCad離隔違反を4件解消し、接続グループと他ネット銅箔を維持。充填後DRCは警告を含め1,092件、未接続40件。正式DRC合格ではなく製造不可。試験は `/usr/bin/python3 check-pcb-0116.py RP2350ss-14.8-rgb.kicad_pcb --cut-y 88.21`。KiCad 10.0.8と同版のpcbnew Pythonバインディングで実行。元PCBは更新せず、一時コピーだけを充填する。[比較結果](0116-080-kicad-drc-summary.json)・[チケット0116](../../issue/0116-rp2350ss-pcb-routing-quality.md)。

CC1全体の最終局所修正では20セグメントを9本に整理してJ1信号端子・シールドとR1のGNDも回避。充填後KiCadのCC1指摘は0。全基板は1,087件（警告を含む）、未接続40件。正式製造用データではない。

## 0116 USB電源枝とESD接地の局所修正

現在の生成は `node repair-usb-power-0116.cjs && node export-rgb-draft.cjs`。J1.A9B4のVBUS枝を追加、U5.2のGND枝は同じ経路で0.30 mm幅。KiCad充填後は違反1,087件（警告込み）、未接続39件。U5.5は未接続、正式DRC未合格で製造不可。[比較結果](0116-080-kicad-drc-summary.json)。

U5.5までつなぐ比較案は `node trial-u5-vbus-0116.cjs 新規出力先` で別出力する。KiCad再充填後の比較値は1,083違反/未接続38。現行PCBは未接続39の版を維持する。[比較診断](0116-081-u5-vbus-trial-drc.json)。

## 0116 U5.5電源/C1専用接地とQSPI近傍離隔（現行レビューPCB）

現行図面は `node repair-u5-clearance-0116.cjs` で再生成する。U5.5をVBUSへ接続、C1の接地はC17と共用せず0.750 mm/幅0.20 mmの表層枝と径0.50 mm/穴径0.30 mmのビアで帰還させる。5V_SYS内層経路を引き直し、USB_D_Nの中心線長は維持。GP29/RUNの既存ビア2個とGP29/SWDIO/RUNの切断側表層8区間も拡幅。KiCad 10.0.8既定規則の再充填後は違反1,074件、未接続38件。正式フットプリント、USB・電源品質、切断後・全ネット・正式ERC/DRCは未確認のため製造不可。 [診断JSON](0116-080-kicad-drc-summary.json)。

## 0116試行ファイルの命名規則

`hardware/rp2350ss/` の 0116 の試行結果・比較候補は `0116-<試行番号3桁>-<内容>` とする（例: `0116-097-l1-channel-wide-candidate`）。番号は最初にコミットされた順の連番で、名前順に並べると古い→新しいの順になる。同じ試行の `.json/.kicad_pcb/.svg` は同じ番号を共有する。次の新規試行は `0116-099-` から付ける（2026-12-10時点で最大098）。動的に名前を作る生成スクリプトも同じ番号を接頭辞に含める。同一コミットで追加された既存ファイルの番号順は、コミット時刻が同じため名前順で付与した。
