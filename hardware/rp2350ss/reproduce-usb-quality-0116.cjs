// 0116: 独立USB品質ゲートの比較候補を再現する。現行PCBを上書きしない。
const fs=require("node:fs"),path=require("node:path"),p=__dirname;
const {routeModel}=require("./route-rgb-draft.cjs"),{reviewUsbGeometry}=require("./audit-routing-0116.cjs");
const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
const name="0116-050-usb-geometry-gate-trial",C=read(name+".json");
const R=routeModel(C.model,null,0,read("routing-priority.json"),true,{...C.options,usbGeometryReview:reviewUsbGeometry});
for(const k of ["tracks","vias","connectionGroups","copperConnectionGroups"])if(JSON.stringify(R[k])!==JSON.stringify(C.route[k]))throw Error("reproduction mismatch "+k);
const phase=R.priorityTrial.phaseLog.at(-1);
if(phase.id!=="usb-data"||phase.connectionGatePassed!==true||phase.geometryGatePassed!==false)throw Error("USB geometry gate regression");
fs.writeFileSync(path.join(p,name+".reproduced.json"),JSON.stringify({model:C.model,options:C.options,route:R})+"\n");
