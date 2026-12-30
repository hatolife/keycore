// 一時ファイルにだけ試験鍵と各接続のI²C入出力を保存する。実デバイスとの通信経路は持たない。
#include "../se050_applet.hpp"
#include "../se050_t1_peer.hpp"
#include "../element_change_steps.hpp"
#include <cstdio>

int main(){
	SecretBuffer<SealedBytes+16> input;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()) && std::cin.peek()==EOF);
	Control control;
	DeviceKeys keys;
	CHECK(startDevice(input.data(),keys,control));
	Source source;
	source.secret.assign(input.data()+SealedBytes,input.data()+SealedBytes+16);
	const auto random=fresh(24);
	auto rng=[&](Byte* out,std::size_t n){
		CHECK(n==random.size()); std::copy(random.begin(),random.end(),out); return true;
	};
	Applet device(source);
	Peer peer;
	peer.selected=profile().version;
	peer.session=[&](const Bytes& request){ ++device.transfers; return device.evaluate(request); };
	Bytes trace;
	peer.observe=[&](bool input,Byte b){ trace.push_back(input?1:0); trace.push_back(b); };
	Authority authority;
	Se050T1Element<Peer> connection(peer);
	ElementChannel remote;
	CHECK(useRegistered(keys,control,control.registration,input.data(),connection,authority,rng,&remote));
	CHECK(trace.size()==2*1668 && peer.halted && peer.frames==20 && !peer.ena);
	auto* out=std::fopen("fixture.bin","wbx");
	CHECK(out);
	auto write=[&](const auto& value){
		CHECK(std::fwrite(value.data(),1,value.size(),out)==value.size());
	};
	CHECK(std::fwrite(input.data(),1,SealedBytes,out)==SealedBytes);
	write(random); write(digest()); write(trace);
	const auto target=successor();
	Source newSource;
	Se050Registration next;
	SecretBuffer<16> key;
	std::copy_n(newSource.secret.begin(),16,key.data());
	auto sealNonce=[](Byte* data,std::size_t n){
		CHECK(n==12); const auto random=fresh(n); std::copy_n(random.begin(),n,data); return true;
	};
	CHECK(Link::protect(keys,next,target.identity,target.version,key,sealNonce));
	key.clear();
	write(next.image.bytes);
	for(unsigned i=0;i<4;++i){
		Peer port;
		Applet app(newSource);
		app.principal=next.identity.principal; app.oldVisible=false;
		port.selected=next.version;
		port.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
		port.observe=peer.observe;
		trace.clear();
		unsigned calls=0;
		const auto freshBytes=fresh(24);
		auto randomize=[&](Byte* data,std::size_t n){
			CHECK(!calls++ && n==freshBytes.size()); std::copy_n(freshBytes.data(),n,data); return true;
		};
		CHECK(changeStep(i,keys,remote,input.data(),control.registration,next,port,randomize));
		CHECK(app.transfers==(!i?0u:i==2?7u:6u) && app.oldChecks==(i==2?1u:0u) && port.halted && !port.ena);
		if(!i){ CHECK(!calls && trace.empty()); continue; }
		CHECK(calls==1 && trace.size()==2*port.clocks && port.clocks && port.clocks<1000);
		write(freshBytes);
		write(Bytes{Byte(port.clocks),Byte(port.clocks>>8)});
		write(trace);
	}
	CHECK(remote.head.revision==8 && !std::fclose(out));
}
