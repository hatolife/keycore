# 0116: 配線済み候補（モデル/配線JSON）の品質指標を出力する。使い方: python3 review-routing-0116.py ディレクトリ...
import json,math,collections,heapq,sys
def W(c,p):
	a=-math.radians(c['a']);return (c['x']+p['x']*math.cos(a)-p['y']*math.sin(a),c['y']+p['x']*math.sin(a)+p['y']*math.cos(a))
def seg_dist(a,b,c,d):
	# 2線分間の最短距離（交差は0）。
	def pd(p,a,b):
		ab=(b[0]-a[0],b[1]-a[1]);l=ab[0]**2+ab[1]**2
		t=0 if l==0 else max(0,min(1,((p[0]-a[0])*ab[0]+(p[1]-a[1])*ab[1])/l));q=(a[0]+t*ab[0],a[1]+t*ab[1]);return math.dist(p,q)
	def cross(o,p,q):return (p[0]-o[0])*(q[1]-o[1])-(p[1]-o[1])*(q[0]-o[0])
	if cross(a,b,c)*cross(a,b,d)<0 and cross(c,d,a)*cross(c,d,b)<0:return 0
	return min(pd(a,c,d),pd(b,c,d),pd(c,a,b),pd(d,a,b))
def analyze(d):
	M=json.load(open(d+'/pcb-14.8-rgb-model.json'));R=json.load(open(d+'/pcb-14.8-rgb-routes.json'))
	by=collections.defaultdict(list)
	for t in R['tracks']:by[t['net']].append(t)
	print('==',d)
	for n,T in by.items():
		L=collections.Counter()
		for t in T:L[t['layer']]+=math.dist(t['a'],t['b'])
		v=sum(1 for x in R['vias'] if x['net']==n)
		# 角度
		nonstd=0;acute=0;ends=collections.defaultdict(list)
		for t in T:
			for p,q in((t['a'],t['b']),(t['b'],t['a'])):ends[(round(p[0],3),round(p[1],3),t['layer'])].append((q[0]-p[0],q[1]-p[1]))
		for k,vs in ends.items():
			if len(vs)==2:
				a1=math.degrees(math.atan2(vs[0][1],vs[0][0]));a2=math.degrees(math.atan2(vs[1][1],vs[1][0]));ang=abs((a1-a2+180)%360-180)
				if ang<89:acute+=1
				if abs(ang-round(ang/45)*45)>1:nonstd+=1
		print(' %-10s len %.1f layers %s vias %d seg %d 鋭角(<90°)接続 %d 非45°倍数 %d'%(n,sum(L.values()),{k:round(x,1) for k,x in L.items()},v,len(T),acute,nonstd))
	# 差動ペア
	P=by['USB_D_P'];N=by['USB_D_N']
	lp=sum(math.dist(t['a'],t['b']) for t in P);ln=sum(math.dist(t['a'],t['b']) for t in N)
	print(' 差動 総長 D+ %.2f D- %.2f 差 %.2f mm(≈%.0f ps)'%(lp,ln,abs(lp-ln),abs(lp-ln)*6.7),'ビア D+',sum(1 for x in R['vias'] if x['net']=='USB_D_P'),'D-',sum(1 for x in R['vias'] if x['net']=='USB_D_N'))
	lay=lambda T:sorted({t['layer'] for t in T})
	print(' 差動 使用層 D+',lay(P),'D-',lay(N))
	# 並走・近接
	close=0;par=0;mind=9
	for a in P:
		for b in N:
			if a['layer']!=b['layer']:continue
			dd=seg_dist(a['a'],a['b'],b['a'],b['b'])-0.09
			mind=min(mind,dd)
			if dd<0.3:
				close+=1
	print(' D+/D-同層で端間<0.30 mmのセグメント組',close,'最小端間 %.2f mm'%mind)
	# J1パッド行より上・J1下端までの配線
	for n,T in by.items():
		up=sum(math.dist(t['a'],t['b']) for t in T if min(t['a'][1],t['b'][1])<6.7)
		if up>0:print(' J1パッド列より上（y<6.7、コネクタ底面下）',n,'%.2f mm'%up)
	# 基板端
	e=min(min(min(t['a'][0],t['b'][0]),14.8-max(t['a'][0],t['b'][0])) for t in R['tracks']);print(' 基板縁までの最小距離（中心線）%.2f mm'%e)
	# 部品座標
	print(' ビア一覧',[(v['net'],tuple(round(c,2) for c in v['c'])) for v in R['vias']])
for d in sys.argv[1:]:analyze(d)
