"""J1の端子順・接続の比較用。無給電の検査用に部品面から示す。"""
from html import escape

from check_fg16_pins import CONTACTS, DRAWING, ORIGINAL, XS


def chart():
	out = ['''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1536 866" width="1536" height="866" role="img">
<title>FG16のUSB-C端子を部品面で照合する</title>
<desc>上がコネクター開口。図面どおりなら現行基板はA6とA7を同じ配線につなぎ、B6とB7も同じ配線につなぐ。評価案の採用は未決定。</desc>
<rect width="1536" height="866" fill="#f3f7fb"/>
<rect width="1536" height="134" fill="#112e43"/>
<g font-family="Noto Sans CJK JP, Hiragino Sans, Meiryo, sans-serif" fill="#153447">''']
	def text(x,y,s,size=19,color='#143246',weight=500,align='start'):
		out.append(f'<text x="{x}" y="{y}" fill="{color}" font-size="{size}" font-weight="{weight}" text-anchor="{align}">{escape(s)}</text>')
	def tile(x,y,w,h,bg,r=8):
		out.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{bg}"/>')
	text(46,47,'KEYCORE    /    FG16     +     SSS44        •        J1     /     C51911911',18,'#93ded9',700)
	text(44,102,'USB-C のはんだ端子を照合する',37,'#ffffff',700)
	text(1488,60,'↑   開口を上にし、部品面から見る',24,'#ffffff',700,'end')
	text(1488,100,'無給電の単体で確認     /     発注・実装前の評価用',19,'#d3e8f0',500,'end')
	text(45,182,'中央からの X',21,'#31556b',700)
	text(45,215,'mm   /   右が正',17,'#546d7b')
	text(45,272,'部品図',23,'#143246',700)
	text(45,305,'接点名と機能',17,'#546d7b')
	tile(32,351,1472,115,'#ffffff')
	tile(32,478,1472,115,'#ffffff')
	for y,h,sub,c in [(399,'現行版','8f55f6b ほか','#a32921'),(526,'評価案','FG16-33-USB','#0a665e')]:
		text(50,y,h,24,c,700)
		text(50,y+35,sub,17,'#546d7b')
	colors = {'D+':'#136653','D−':'#6343a1','CC1':'#855300','CC2':'#855300','VBUS':'#a53d29'}
	for i,(x,old,pin) in enumerate(zip(XS,ORIGINAL,DRAWING,strict=True)):
		c = 241+i*109
		# 光学的な比較用で、列幅は実際の間隔に比例しない。
		def label(value):
			return value.replace('D-','D−').replace('SBU1','開放').replace('SBU2','開放')
		fn = CONTACTS[pin][0].replace('D-','D−')
		text(c,183,f'{x:+.2f}',19,'#36576b',500,'middle')
		tile(c-45,201,90,9,'#68849a',3)
		text(c,264,pin,21,'#143246',700,'middle')
		text(c,305,fn,21,colors.get(fn,'#536b78'),700,'middle')
		for y,net in [(361,old),(488,pin)]:
			value = label(CONTACTS[net][0])
			bad = value!=label(fn)
			tile(c-50,y,100,95,('#ffe4de' if bad else '#eff3f7') if net==old else '#e1f5f1')
			text(c,y+36,net,17,'#6f3b36' if bad else '#526977',500,'middle')
			text(c,y+73,value,21,'#a12018' if bad else colors.get(value,'#314e5f'),700,'middle')
	text(46,640,'各マスは上段がランド名、下段が接続先。列間隔は模式表示。左右のCCはそれぞれ別の5.1 kΩでGNDに接続します。',19,'#3d5768')
	tile(32,670,720,163,'#fce7e4')
	tile(769,670,735,163,'#deeeef')
	for x,c,h,a,b in [(55,'#8e2b24','現行版は発注停止','図面どおりなら A6 と A7 は共に D−、B6 と B7 は共に D+。','A5 は開放、B8 は CC2 抵抗につながります。'),
			(793,'#0c5958','評価案は現物の確認が必要','16接点と12ランドを独立に調べ、測定した表を図面と照合。','シェル4本、端子間の絶縁、部品改訂とロットも確認します。')]:
		text(x,716,h,24,c,700)
		text(x,764,a,20,c)
		text(x,804,b,20,c)
	out.append('</g></svg>')
	return '\n'.join(out)+'\n'


if __name__=='__main__':
	print(chart(),end='')
