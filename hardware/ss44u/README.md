# ss44u — SS44 一体型 — 第2案・9点固定

片側15°、44キー、16.5 mmピッチ。rp2350ss FG16全長版は母基板上側へ1.8 mmオフセットし、部品面を下向きに搭載。TRRSなし。下板はネジで着脱し、BOOTSEL/RESET操作穴は設けない。

## 3Dモデル

[設計チャットの高精細STL・生成コード・検証結果を含む元ZIP](ss44u-fasteners.20261215.zip)（アーカイブ内部は作成当時のまま）。以下はGitHubで確認しやすくした閲覧用STLです。

[全体STL](overlap_assembly.stl) · [下板なしSTL](overlap_bottom_open.stl) · [トッププレート](overlap_top_plate.stl) · [メインPCB](overlap_carrier.stl) · [ボトムプレート](overlap_bottom_plate.stl)

![上面](top_view.png)

![下板なし](overlap_bottom_open.png)

[寸法](comparison.csv) · [固定穴](mounting.csv) · [干渉検査の詳細](checks.json)

## 固定構造

- M2固定9点、3枚ともφ2.2 mm。座標は mounting.csv（原点は既存CAD、Y正方向は手前）。
- 上側：M2両メネジスペーサー3.5 mm、平径4 mm、貫通ねじ。トッププレート上からM2×3低頭ネジ。かかり代1.5 mm。
- 下側：M2オス・メススペーサー長3 mm、オスねじ長3 mm、平径4 mm。母基板を挟み、上側スペーサーへのかかり代1.4 mm。上側のネジ先端間の公称隙間0.6 mm。
- ボトムプレート：厚さ1 mm、M2×3超極低頭ネジ（頭径4、高さ0.5 mm）。かかり代2 mm。下側スペーサーの雌ねじ有効深さ2.4 mm以上が必要。下側ネジ9本のみで取り外せる。
- ゴム足：φ7×1 mm、6か所。ネジ頭と机の隙間は公称0.5 mm。圧縮後の高さを確認する。
- 下側スペーサーの調達容易性を優先し、従来2.7→3.0 mm。構造厚10.6 mm、足込み11.6 mm（スイッチ・キーキャップ除く）。
- 上下スペーサー、ネジは寸法包絡モデル。ねじ山はモデル化していない。実品の有効ねじ深さ・締結強度・工具の逃げを確認する。

## 検証

- 選択290部品ペアについて交差体積0。ボタン先端から下板内面2.8 mm。USB-C中心は机面から6.78 mm、8 mm厚プラグは2.78 mm、10 mm厚プラグは1.78 mmの隙間（上下対称仮定）。
- ネジ穴中心から基板外周の最短距離4.11 mm、キーキャップ包絡への最短距離3.87 mm。穴端から外周まで3.01 mm。
- キー中心から最寄り固定点への最大平面距離47.93 mm。これは支持点の配置指標であり、剛性・強度の検証ではない。
- 全STLは10 MB未満、mm単位、組立は複数部品メッシュ。実際のキーキャップは未モデル化。
- 参考部品：低頭ねじ https://static.nbk1560.com/products/specialscrew/nedzicom/spacesaving/SEC-TBZ/SEC-M2-TBZ/ 、下側スペーサー https://buy.parts4world.com/fasteners/m2x3-3mm-brass-hex-standoffs 。寸法に合う実品の有効ねじ深さは未確認。

## 再生成

`python -m pip install -r requirements.txt` の後、`python build.py`。`source/model.py` から基礎モデルを生成するため、中間STEPは不要。ローカル再生成で寸法、290組の干渉結果、STLの外接寸法が一致した。収録STLはGitHub閲覧用にメッシュ密度を下げた版（線形0.15 mm、角度0.6 rad）。高密度STLは `python build.py --high-resolution`（線形0.10 mm、角度0.2 rad）で再生成できる。いずれも同じCAD形状から生成し、干渉検査はメッシュ化前のCAD形状を用いる。CADのテッセレーション順序等によりバイナリは一致しない場合がある。

未検証：荷重・基板のたわみ、実装公差、ダイオード等の小型部品、ねじ締結強度、USB挿抜荷重、ピンヘッダはんだ接合、電気配線、製造。製造用CADではない。

基準のrp2350ss PCB blob: `20870f177cb1ab19147fe62f43749e72c4f1f77c`。部品外形・端子形状は簡略モデルであり、製造用の正本ではない。
