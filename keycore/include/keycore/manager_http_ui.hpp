#pragma once
#include <keycore/manager_access.hpp>
#include <keycore/manager_http.hpp>
#include <cstdio>
namespace keycore {
enum class ManagerUiResult : std::uint8_t { Ok, Denied, Invalid, TooSmall, Unsupported };
// 検証済みの管理USB経路からだけ呼び出す。認証・変更・永続保存は提供しない。
class ManagerHttpUi {
public:
	static ManagerUiResult render(const ManagerHttpRequest& request,const ManagerAccess& access,ManagerTransport transport,bool usbManagement,std::uint64_t channel,std::uint32_t generation,const char* csrf,char* output,std::size_t capacity,std::size_t& written){
		using R=ManagerUiResult;
		written=0;
		if(!usbManagement || !channel || (transport!=ManagerTransport::Http && transport!=ManagerTransport::VerifiedHttps) || !access.admit(ManagerOperation::PublicInfo,{transport,false,false,false,false,generation})){ return R::Denied; }
		if(request.post || !request.path.equals("/")){ return R::Unsupported; }
		if(request.body.size || !csrf || !output){ return R::Invalid; }
		for(std::size_t i=0;i<32;++i){ const char c=csrf[i]; if(!((c>='0' && c<='9') || (c>='a' && c<='f'))){ return R::Invalid; } }
		if(csrf[32]){ return R::Invalid; }
		static const char before[]=R"HTML(<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta name="keycore-csrf" content=")HTML";
		static const char after[]=R"HTML("><title>KeyCore Manager</title></head><body><main><h1>KeyCore Manager</h1><p>Read-only preview. Editing, saving and credential management are unavailable.</p><button id="read" type="button">Read keymap</button><p id="status" role="status">Not read</p></main><script>'use strict';
const button=document.getElementById('read'),status=document.getElementById('status');
button.addEventListener('click',async()=>{
 button.disabled=true; status.textContent='Reading...';
 const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),5000);
 try{
  const response=await fetch('/api/v1/keymap',{method:'POST',headers:{'Content-Type':'application/octet-stream','X-KeyCore-CSRF':document.querySelector('meta[name=keycore-csrf]').content},body:new Uint8Array(0),credentials:'same-origin',cache:'no-store',redirect:'error',signal:controller.signal});
  if(!response.ok||response.headers.get('Content-Type')!=='application/octet-stream')throw Error('Unavailable');
  const length=response.headers.get('Content-Length');
  if(!length||!/^\d{1,5}$/.test(length)||Number(length)<20||Number(length)>16384)throw Error('Invalid length');
  const data=new Uint8Array(await response.arrayBuffer());
  if(data.length!==Number(length)||String.fromCharCode(...data.slice(0,4))!=='KCKM'||data[4]!==1)throw Error('Invalid image');
  const view=new DataView(data.buffer),layers=data[5],keys=view.getUint16(6,true);
  if(!layers||!keys||data.length!==16+4*layers*keys)throw Error('Invalid dimensions');
  let crc=0xffffffff;
  for(let i=0;i<data.length-4;i++){crc^=data[i];for(let b=0;b<8;b++)crc=(crc>>>1)^((crc&1)?0xedb88320:0);}
  if((~crc>>>0)!==view.getUint32(data.length-4,true))throw Error('Invalid CRC');
  status.textContent='Board '+view.getUint32(8,true).toString(16).padStart(8,'0')+' / '+layers+' layers / '+keys+' keys';
 }catch(e){status.textContent='Read failed. Reconnect or retry manually.';}
 finally{clearTimeout(timer);button.disabled=false;}
});
</script></body></html>)HTML";
		constexpr std::size_t bodySize=sizeof(before)-1+32+sizeof(after)-1;
		char header[512];
		const int n=std::snprintf(header,sizeof(header),"HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'none'; script-src 'sha256-21bCfIUz2MPe48ma8QYNSv6bEx7k55JnetxsLbk9AKU='; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\nConnection: close\r\n\r\n",bodySize);
		if(n<0 || static_cast<std::size_t>(n)>=sizeof(header)){ return R::Invalid; }
		const auto headerSize=static_cast<std::size_t>(n);
		if(capacity<headerSize+bodySize){ return R::TooSmall; }
		std::memcpy(output,header,headerSize);
		std::memcpy(output+headerSize,before,sizeof(before)-1);
		std::memcpy(output+headerSize+sizeof(before)-1,csrf,32);
		std::memcpy(output+headerSize+sizeof(before)-1+32,after,sizeof(after)-1);
		written=headerSize+bodySize;
		return R::Ok;
	}
};
}
