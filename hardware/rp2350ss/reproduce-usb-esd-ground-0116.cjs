// 0116: ESD素子GND近傍接続の比較候補を再現する。現行PCBは上書きしない。
const fs=require("node:fs"),path=require("node:path"),p=__dirname;
const {routeModel}=require("./route-rgb-draft.cjs"),{auditRouting,reviewUsbGeometry}=require("./audit-routing-0116.cjs");
const read=n=>JSON.parse(fs.readFileSync(path.join(p,n),"utf8"));
const name="0116-079-usb-esd-ground-priority-trial",C=read(name+".json");
const R=routeModel(C.model,null,0,read("routing-priority.json"),true,{...C.options,usbGeometryReview:(m,r)=>reviewUsbGeometry(m,r,C.limits)});
for(const k of ["tracks","vias","connectionGroups","copperConnectionGroups"])if(JSON.stringify(R[k])!==JSON.stringify(C.route[k]))throw Error("reproduction mismatch "+k);
const A=auditRouting(C.model,R),phase=R.priorityTrial.phaseLog.at(-1);
if(R.localResults.length!==14||R.localResults.some(x=>!x.ok)||!R.earlyGroundLinks.some(x=>x.tag==="U5.2"&&x.ok&&x.w===.25&&Math.abs(x.length-.8)<1e-6))throw Error("local/GND regression");
if(A.usbPairs.some(x=>x.deltaMm===null||x.deltaMm>.5)||A.usbEndToEnd.some(x=>x.deltaMm===null||x.deltaMm>.5))throw Error("USB length regression");
if(!A.referencePlane.available||A.referencePlane.reports.some(x=>!x.connected||x.projectedKeepoutMm>0||x.outsidePlannedZoneMm>0||x.foreignAntipadMm>0))throw Error("planned plane projection regression");
if(phase.id!=="usb-data"||phase.connectionGatePassed!==true||phase.geometryGatePassed!==false)throw Error("USB geometry gate regression");
if(["shorts","clearanceViolations","viaSpacing","viaInPad","outside","keepoutViolations"].some(k=>R.validation[k].length)||R.priorityTrial.crystalViolations.length)throw Error("geometric violation");
fs.writeFileSync(path.join(p,name+".reproduced.json"),JSON.stringify({model:C.model,options:C.options,limits:C.limits,route:R,audit:A})+"\n");
