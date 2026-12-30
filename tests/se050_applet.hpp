#pragma once
#include "se050_fixture.hpp"
#include "../keycore/platform/rp2350/se050_scp03.hpp"
#include <openssl/rand.h>

namespace {
// 試験専用の相手。NXPやKeyCore側の暗号関数・セッション状態を参照しない。
Bytes fresh(std::size_t n){
	Bytes bytes(n);
	CHECK(RAND_bytes(bytes.data(),static_cast<int>(n))==1);
	return bytes;
}
void extend(Bytes& a,const Bytes& b){ a.insert(a.end(),b.begin(),b.end()); }
Bytes cmac(const Bytes& key,const Bytes& data){
	Bytes result(16);
	std::size_t used=0;
	CHECK(key.size()==16 && EVP_Q_mac(nullptr,"CMAC",nullptr,"AES-128-CBC",nullptr,key.data(),key.size(),
		data.data(),data.size(),result.data(),result.size(),&used) && used==16);
	return result;
}
Bytes cipher(const Bytes& key,const Bytes& iv,const Bytes& data,bool encrypt){
	CHECK(key.size()==16 && iv.size()==16 && data.size()%16==0);
	auto* ctx=EVP_CIPHER_CTX_new();
	CHECK(ctx && EVP_CipherInit_ex(ctx,EVP_aes_128_cbc(),nullptr,key.data(),iv.data(),encrypt?1:0)==1);
	CHECK(EVP_CIPHER_CTX_set_padding(ctx,0)==1);
	Bytes result(data.size()+16);
	int written=0,last=0;
	CHECK(EVP_CipherUpdate(ctx,result.data(),&written,data.data(),static_cast<int>(data.size()))==1);
	CHECK(EVP_CipherFinal_ex(ctx,result.data()+written,&last)==1 && !last && written==static_cast<int>(data.size()));
	EVP_CIPHER_CTX_free(ctx);
	result.resize(written);
	return result;
}

struct Source {
	Bytes secret=fresh(16);
	Bytes nonce=fresh(8);
	bool live=true,available=true;
	unsigned calls=0;
	bool active(const Se050Profile& p) const{
		return live && p.identity==profile().identity && p.session==profile().session && p.version==profile().version;
	}
	bool acquire(const Se050Profile& p,SecretBuffer<16>& key,SecretBuffer<8>& challenge){
		CHECK(active(p) && !calls++);
		std::copy(secret.begin(),secret.end(),key.data());
		std::copy(nonce.begin(),nonce.end(),challenge.data());
		return available;
	}
};

struct Applet {
	Bytes secret,sid=fresh(8),card=fresh(8),context,enc,mac,rmac,chain=Bytes(16);
	Byte counter=1;
	Wire wire;
	// 新しいセッション間で、模擬チップ上のオブジェクトだけを引き継ぐ。
	Wire* retained=nullptr;
	unsigned transfers=0,closes=0,oldChecks=0;
	std::uint32_t principal=profile().identity.principal;
	bool oldVisible=true;
	bool online=true,wrongChip=false;
	std::function<bool(unsigned,Bytes&)> filter;
	explicit Applet(const Source& src):secret(src.secret){}
	bool current() const{ return online; }
	void close(){ CHECK(!closes++); online=false; }

	Bytes derive(const Bytes& key,Byte label,Byte bits=128) const{
		Bytes b(11);
		extend(b,{label,0,0,bits,1});
		extend(b,context);
		auto tag=cmac(key,b);
		tag.resize(bits/8);
		return tag;
	}
	Bytes iv(bool response) const{
		Bytes block(16);
		block.front()=response?0x80:0;
		block.back()=counter;
		return cipher(enc,Bytes(16),block,true);
	}
	Bytes command(const Bytes& packet){
		CHECK(packet.size()>=13 && packet[0]==0x84 && packet[4]+5u==packet.size() && (packet[4]-8)%16==0);
		Bytes buffer=chain;
		buffer.insert(buffer.end(),packet.begin(),packet.end()-8);
		chain=cmac(mac,buffer);
		CHECK(std::equal(packet.end()-8,packet.end(),chain.begin()));
		Bytes cmd{0x80,packet[1],packet[2],packet[3]};
		if(packet.size()>13){
			auto payload=cipher(enc,iv(false),Bytes(packet.begin()+5,packet.end()-8),false);
			while(!payload.empty() && !payload.back()){ payload.pop_back(); }
			CHECK(!payload.empty() && payload.back()==0x80);
			payload.pop_back();
			cmd.push_back(static_cast<Byte>(payload.size()));
			extend(cmd,payload);
		}
		// 既存の平文側の期待値と照合するため、ラッパーから省かれたLeだけを戻す。
		if(cmd[1]==4 && cmd[3]==0x20){ cmd.push_back(11); }
		else if(cmd[1]==4 && cmd[3]==0x22){ cmd.push_back(6); }
		else if(cmd[1]!=1 && !(cmd[1]==4 && cmd[3]==0x28)){ cmd.push_back(0); }
		return cmd;
	}
	Bytes respond(Bytes data){
		Bytes out;
		if(data.size()){
			data.push_back(0x80);
			while(data.size()%16){ data.push_back(0); }
			out=cipher(enc,iv(true),data,true);
		}
		Bytes input=chain;
		extend(input,out); extend(input,{0x90,0});
		const auto tag=cmac(rmac,input);
		out.insert(out.end(),tag.begin(),tag.begin()+8);
		extend(out,{0x90,0});
		++counter;
		return out;
	}
	Bytes evaluate(const Bytes& request){
		if(transfers==1){
			CHECK((request==Bytes{0x80,4,0,0x1b,6,0x41,4,0x4b,0x41,Byte(principal>>8),Byte(principal),12}));
			Bytes out{0x41,8}; extend(out,sid); extend(out,{0x90,0}); return out;
		}
		CHECK(request.size()>=23 && request.size()==request[4]+6u && request.back()==0);
		CHECK((Bytes(request.begin(),request.begin()+4)==Bytes{0x80,5,0,0}));
		CHECK(request[5]==0x10 && request[6]==8 && std::equal(sid.begin(),sid.end(),request.begin()+7));
		CHECK(request[15]==0x41 && request[16]+18u==request.size());
		const Bytes packet(request.begin()+17,request.end()-1);
		if(transfers==2){
			CHECK(packet.size()==13 && (Bytes(packet.begin(),packet.begin()+5)==Bytes{0x80,0x50,0,0,8}));
			context.assign(packet.begin()+5,packet.end());
			extend(context,card);
			enc=derive(secret,4); mac=derive(secret,6); rmac=derive(secret,7);
			Bytes out(10);
			extend(out,{0,3,0x60}); extend(out,card); extend(out,derive(mac,0,64)); extend(out,{0x90,0});
			return out;
		}
		if(transfers==3){
			Bytes expected{0x84,0x82,0x33,0,16};
			extend(expected,derive(mac,1,64));
			Bytes input=chain; extend(input,expected); chain=cmac(mac,input);
			expected.insert(expected.end(),chain.begin(),chain.begin()+8);
			CHECK(packet==expected);
			return {0x90,0};
		}
		const auto cmd=command(packet);
		if(transfers==4){
			CHECK((cmd==Bytes{0x80,2,0,0,6,0x41,4,0x7f,0xff,2,6,0}));
			Bytes out{0x41,18};
			const auto uid=profile().identity.chip;
			out.insert(out.end(),uid.begin(),uid.end());
			if(wrongChip){ out.back()^=1; }
			return respond(out);
		}
		if(principal==0x4b410002 && cmd==Bytes{0x80,4,0,0x27,6,0x41,4,0x4b,0x41,0,1,0}){
			++oldChecks;
			return respond({0x41,1,static_cast<Byte>(oldVisible?1:2)});
		}
		Bytes result(80);
		std::size_t n=0;
		CHECK((retained?*retained:wire).exchange(cmd.data(),cmd.size(),result.data(),result.size(),n) && n>=2);
		CHECK(result[n-2]==0x90 && !result[n-1]);
		result.resize(n-2);
		return respond(result);
	}
	bool transfer(const Byte* tx,std::size_t n,Byte* out,std::size_t cap,std::size_t& size){
		CHECK(current());
		++transfers;
		auto reply=evaluate(Bytes(tx,tx+n));
		CHECK(reply.size()<=cap);
		if(filter && !filter(transfers,reply)){ return false; }
		size=reply.size();
		std::copy_n(reply.begin(),std::min(size,cap),out);
		return true;
	}
};
}
