"""FG16短縮案の基板裏面。確認済みのパッド座標から治具の参照図を作る。"""
import sys
from pathlib import Path

import pcbnew as k

from fg16_short import PADS,xy


def rear(board):
	fps = {f.GetReference():f for f in board.GetFootprints()}
	def pad(ref,pin='1'):
		p = fps[ref].FindPadByNumber(pin)
		x,y = xy(p.GetPosition())
		return 65.4-x,y-50,p.GetNetname()

	colors = dict(TP1='#93dccd',TP2='#9fc9ff',TP7='#ffbd97',TP8='#f9d56a')
	out = ['''<svg xmlns="http://www.w3.org/2000/svg" width="1120" height="830" viewBox="0 0 1120 830" role="img">
<title>FG16 短縮評価案の裏面接点</title>
<desc>USB側を上に、部品のない裏面から見る。左がJ3。上段の接点はTP1、下段は左からTP7、TP2、TP8。</desc>
<rect width="1120" height="830" fill="#f4f7f6"/>
<g font-family="Noto Sans CJK JP, sans-serif" fill="#142f37">
<text x="46" y="44" font-size="16" font-weight="700" fill="#286c67">KEYCORE   /   FG16    •    16.00 × 33.13 mm    /    評価専用</text>
<text x="46" y="94" font-size="34" font-weight="700">復旧用の接点　裏面から見た位置</text>
<text x="1070" y="91" text-anchor="end" font-size="18" fill="#9a4222">全長版の切断は禁止</text>
<path d="M46 117 H1074" stroke="#b0c2c2"/>
<text x="220" y="155" font-size="17" font-weight="700" text-anchor="middle">USB側 ↑</text>
<g transform="translate(92 176) scale(16)">
<path d="M0 0 H3.4 V6.5 A.4 .4 0 0 0 4.2 6.5 H11.8 A.4 .4 0 0 0 12.6 6.5 V0 H16 V33.13 H0Z" fill="#173f42"/>
<path d="M0 -1.6V-1H16V-1.6 M-1.8 0H-1.2V33.13H-1.8" fill="none" stroke="#6f8b8c" stroke-width=".08"/>
<g font-size="1" font-weight="700" fill="#e3efec" text-anchor="middle">
<text x="3.4" y="10">J3</text><text x="12.6" y="10">J2</text>
<text x="8" y="16.5">裏面</text></g>''']
	for ref in ('J2','J3'):
		for n in range(1,14):
			x,y,net = pad(ref,str(n))
			col = {'3V3':'#ffae76','GND':'#8af3cf'}.get(net,'#93aaa9')
			if net in ('3V3','GND'):
				label = 12.6 if ref=='J2' else 3.4
				out.append(f'<text x="{label}" y="{y+.29:.2f}" font-size=".85" font-weight="700" text-anchor="middle" fill="{col}">{net}</text>')
			out.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r=".595" fill="#f4f7f6" stroke="{col}" stroke-width=".18"><title>{ref}.{n} {net}</title></circle>')
	for ref in sorted(PADS):
		x,y,net = pad(ref)
		out.append(f'<rect x="{x-.5:.2f}" y="{y-.5:.2f}" width="1" height="1" fill="{colors[ref]}"><title>{ref} {net}</title></rect>')
	out.append('''<rect x="7.12" y="25.36" width="5.2" height="3.75" rx=".28" stroke="white" stroke-width=".08" stroke-dasharray=".25 .15" fill="none"/>
</g>
<g font-size="16" fill="#415d64">
<text x="220" y="739" text-anchor="middle">左上が原点。右が +X、下が +Y。</text>
<text x="220" y="765" text-anchor="middle">単位 mm、実寸印刷用ではありません。</text>
</g>
<text x="426" y="158" font-size="19" font-weight="700">接点の拡大図</text>
<text x="1070" y="158" text-anchor="end" font-size="16">1.00 mm 角　中心間隔 1.27 mm</text>
<rect x="424" y="178" width="650" height="253" rx="11" fill="#173f42"/>
<path d="M530 203V408 M651 203V408 M772 203V408 M449 247 H832 M449 368 H832" fill="none" stroke="#8bb2b5" stroke-dasharray="4 6"/>
<g font-size="16" fill="#e8f3ef"><text x="882" y="240">部品面は下</text><text x="882" y="271">USB側は上</text>
<text x="882" y="353">右端の縦2点は</text><text x="882" y="382">X座標が同じ</text></g>
<g font-size="15" fill="#41616b" font-weight="700">
<text x="437" y="470">番号</text><text x="560" y="470">信号</text><text x="887" y="470" text-anchor="end">X 中心</text><text x="1059" y="470" text-anchor="end">Y 中心</text></g>''')
	for index,ref in enumerate(sorted(PADS)):
		x,y,net = pad(ref)
		px,py = 530+(x-8.42)*95,247+(y-26.6)*95
		row = 509+40*index
		out.append(f'''<rect x="{px-47.5:.2f}" y="{py-47.5:.2f}" width="95" height="95" fill="{colors[ref]}"/>
<g text-anchor="middle"><text x="{px:.2f}" y="{py-4:.2f}" font-size="20" font-weight="700">{ref}</text>
<text x="{px:.2f}" y="{py+19:.2f}" font-size="13" font-weight="700">{net}</text></g>
<path d="M426 {row-26} H1074" stroke="#c8d6d4"/>
<rect x="436" y="{row-14}" width="15" height="15" fill="{colors[ref]}"/>
<g font-size="18" font-weight="500"><text x="464" y="{row}">{ref}</text><text x="560" y="{row}">{net}</text>
<text x="887" y="{row}" text-anchor="end">{x:.2f}</text><text x="1059" y="{row}" text-anchor="end">{y:.2f}</text></g>''')
	out.append('''<path d="M426 644 H1074" stroke="#b0c2c2"/>
<g font-size="16"><text x="428" y="679" font-weight="700">キャリア実装前に、試験個体で導通と復旧を確認してください。</text>
<text x="428" y="709">GND は J2.7、J3.8、J3.12。J2.6 の 3V3 は電圧確認用です。</text>
<text x="428" y="739">TP7 は RUN 直結、TP8 は R7 を介して QSPI_SS に接続します。</text>
<text x="428" y="769">5 V を接点に印加しないでください。保護設定後の復旧は未検証です。</text></g>
</g></svg>''')
	return '\n'.join(out)+'\n'


if __name__=='__main__':
	sys.stdout.write(rear(k.LoadBoard(str(Path(sys.argv[1]).resolve()))))
