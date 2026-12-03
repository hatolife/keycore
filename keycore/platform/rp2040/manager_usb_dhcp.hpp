#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace keycore {
// 管理専用の単一PC向けIPv4 DHCP応答。アドレスは認証に使用しない。
// ルーター・DNS・ドメイン・経路を配布しない。リレーと複数クライアントには対応しない。
class ManagerUsbDhcp {
	static constexpr std::size_t Header=240;
	static bool zero(const std::uint8_t* p,std::size_t n){ for(std::size_t i=0;i<n;++i){ if(p[i]){ return false; } } return true; }
	static bool same(const std::uint8_t* a,const std::uint8_t* b){ return std::memcmp(a,b,4)==0; }
	static void option(std::uint8_t*& p,std::uint8_t type,const std::uint8_t* value,std::uint8_t n){ *p++=type; *p++=n; std::memcpy(p,value,n); p+=n; }
public:
	static constexpr std::size_t ReplySize=300, MaxRequest=576;
	// 入出力は別バッファ。server/client/maskはネットワーク順の4バイト。成功時だけ応答を生成する。
	static bool reply(const std::uint8_t* in,std::size_t size,const std::uint8_t* server,const std::uint8_t* client,const std::uint8_t* mask,std::uint8_t* out,std::size_t capacity){
		const std::uint8_t cookie[]={99,130,83,99};
		if(!in || !out || !server || !client || !mask || size<Header+1 || size>MaxRequest || capacity<ReplySize || in==out || zero(server,4) || zero(client,4) || same(server,client)){ return false; }
		if(in[0]!=1 || in[1]!=1 || in[2]!=6 || in[3] || !zero(in+24,4) || zero(in+28,6) || (in[28]&1) || !same(in+236,cookie)){ return false; }
		std::uint8_t type=0; const std::uint8_t* requested=nullptr; const std::uint8_t* selected=nullptr; bool ended=false;
		for(std::size_t pos=Header;pos<size;){
			const auto code=in[pos++]; if(!code){ continue; } if(code==255){ ended=true; break; }
			if(pos==size){ return false; }
			const auto length=in[pos++]; if(length>size-pos){ return false; }
			switch(code){
			case 53: { if(length!=1 || type || !in[pos]){ return false; } type=in[pos]; break; }
			case 50: { if(length!=4 || requested){ return false; } requested=in+pos; break; }
			case 54: { if(length!=4 || selected){ return false; } selected=in+pos; break; }
			case 52: { return false; }
			default: { break; }
			}
			pos+=length;
		}
		if(!ended || (selected && !same(selected,server))){ return false; }
		const bool initial=zero(in+12,4);
		std::uint8_t response=0;
		if(type==1 && initial && !selected){ response=2; }
		else if(type==3){
			if(initial && requested && same(requested,client)){ response=5; }
			else if(!initial && !requested && !selected && same(in+12,client)){ response=5; }
		}
		if(!response){ return false; }
		std::memset(out,0,ReplySize); out[0]=2; out[1]=1; out[2]=6;
		std::memcpy(out+4,in+4,4); out[10]=0x80; std::memcpy(out+16,client,4); std::memcpy(out+28,in+28,6); std::memcpy(out+236,cookie,4);
		std::uint8_t* p=out+Header; const std::uint8_t lease[]={0,0,14,16};
		option(p,53,&response,1); option(p,54,server,4); option(p,51,lease,4); option(p,1,mask,4); *p=255;
		return true;
	}
};
}
