"""Hand-selected copper waypoints in board millimetres."""
# Local switch-row escapes, separate faces at crossings.
u=lambda n:pin('U1',n)
r=lambda n,l:pin('J1',n,l)
# Columns toward the first switch bank.
wire('col_6',F,u('L01'),(55,37.78),(56.27,39.05),(63.1,39.05),(65.25,41.2),(72.065685,41.2),width=.20)
wire('col_5',B,u('L02'),(49.0,40.32),(50.27,39.05),(61.75,39.05),(63.08,40.38),width=.20)
via('col_5',(63.08,40.38))
wire('col_4',F,u('L03'),(51.0,42.86),(52.27,41.59),(62.918629,41.59),(63.048629,41.72),(63.688628,41.72),(63.968628,42.0),width=.20)
wire('col_3',F,u('L04'),(54.0,45.4),(55.27,44.13),(62.404314,44.13),(64.134314,42.4),width=.20)
wire('col_2',F,u('L05'),(56.0,47.94),(57.27,46.67),(61.535725,46.67),(65.405725,42.8),width=.20)
cv1=(56.77,52.04);cv2=(58.17,52.04)
via('col_1',cv1);via('col_1',cv2)
wire('col_1',F,u('L08'),(53.25,55.56),cv1,width=.20)
wire('col_1',B,cv1,cv2,width=.20)
wire('col_1',F,cv2,(58.55,51.66),(58.55,50.21),(59.55,49.21),(63.07,49.21),(63.29,49.43),width=.20)
# Row connections to the inherited trunks.
wire('row_1',B,u('R03'),(58.85,44.26),(58.85,53.78),(59.36,54.29),(61.85,54.29),(62.15,54.59),(62.15,55.4292),(63.5,56.7792),width=.20)
wire('row_2',B,u('R04'),(62.55,47.70),(62.55,50.2),width=.20)
via('row_2',(62.55,50.2))
wire('row_2',F,(62.55,50.2),(62.15,50.6),(62.15,70.552),(64.198,72.6),(69.638,72.6),width=.20)
wire('row_3',F,u('R05'),(57.47,50.72),(57.47,67.52),(61.2,71.25),(61.2,90.637),(63.738,93.175),(65.538,93.175),width=.20)
wire('row_4',B,u('R13'),(60.25,86.75),(60,87),width=.20)
# Power and split wiring. R2 stays isolated from the circuit (only the two
# optional-face pads of the same contact are joined).
data_pt=(40.706,81.816786)
via('data',data_pt)
for l in (F,B):
 wire('data',l,r('R1',l),data_pt)
ds=(48.8,64.45)
via('data',ds)
wire('data',B,u('R02'),(55.5,40.32),(54.4,41.42),(54.4,58.85),ds,width=.28)
wire('data',F,ds,(45.20,64.45),(44.65,63.9),(42.05,63.9),(40.706,65.244),r('R1',F),width=.28)
nc='unconnected-(J1-PadR2)'
nc_pt=(37.706,81.816786)
via(nc,nc_pt)
for l in (F,B):wire(nc,l,r('R2',l),nc_pt)
tip='jumper_tip'
sleeve='jumper_sleeve'
tv=(44.706,76.9); sv=(46.806,86.30)
via(tip,tv);via(sleeve,sv)
wire(tip,F,pin('JP1','1'),(41.90,67.796786),(41.90,71.120786),(43.0,72.220786),pin('JP2','1'),(43.683,75.877),tv,r('T',F),width=.38)
wire(tip,B,r('T',B),(44.706,82.45),(44.45,82.194),(44.45,77.506),tv,width=.38)
wire(sleeve,B,pin('JP3','1'),(41.90,67.833786),(41.90,71.120786),(43.0,72.220786),pin('JP4','1'),(45.806,74.343786),r('S',B),(45.806,85.30),sv,width=.38)
wire(sleeve,F,r('S',F),(45.806,85.30),sv,width=.38)
pwr_pt=(44.40,65.27)
via('VCC',pwr_pt)
for ref,l in [('JP1',F),('JP3',B)]:
 pt=pin(ref,'2')
 wire('VCC',l,pt,(pt[0]+abs(pt[1]-pwr_pt[1]),pwr_pt[1]),pwr_pt,width=.40)
pv1=(52.0,38.40);pv2=(52.0,40.20)
via('VCC',pv1);via('VCC',pv2)
wire('VCC',B,u('R01'),(52.62,37.78),pv1,width=.40)
wire('VCC',F,pv1,pv2,width=.40)
wire('VCC',B,pv2,(52.0,42.70),(48.03,46.67),(45.48,46.67),(44.35,47.8),(44.35,65.22),pwr_pt,width=.42)
# Ground copper on both faces. Copper is clipped to the carrier profile by KiCad.
for lay in (F,B):
 z=k.ZONE(b);z.SetLayer(lay);z.SetNet(nets['GND'])
 z.SetLocalClearance(k.FromMM(.25));z.SetMinThickness(k.FromMM(.20))
 z.SetPadConnection(k.ZONE_CONNECTION_FULL)
 path=z.Outline();path.NewOutline()
 for x,y in ((34,35),(166,35),(166,117),(34,117)):
    path.Append(round(x*1e6),round(y*1e6))
 b.Add(z)
