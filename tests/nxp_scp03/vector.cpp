// 一時ファイルにだけ試験鍵と1回分のI²C入出力を保存する。実デバイスとの通信経路は持たない。
#include "../se050_applet.hpp"
#include "../se050_t1_peer.hpp"
#include "../se050_steps.hpp"
#include "../se050_device_fixture.hpp"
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
	Link link(keys,control,control.registration);
	Applet device(source);
	Peer peer;
	peer.selected=profile().version;
	peer.session=[&](const Bytes& request){ ++device.transfers; return device.evaluate(request); };
	Bytes trace;
	peer.observe=[&](bool input,Byte b){ trace.push_back(input?1:0); trace.push_back(b); };
	Authority authority;
	Se050T1Element<Peer> connection(peer);
	CHECK(link.evaluate(connection,rng,[&](auto& d){ return exercise(d,authority); }));
	CHECK(trace.size()==2*1668 && peer.halted && peer.frames==20 && !peer.ena);
	auto* out=std::fopen("fixture.bin","wbx");
	CHECK(out);
	auto write=[&](const auto& value){
		CHECK(std::fwrite(value.data(),1,value.size(),out)==value.size());
	};
	CHECK(std::fwrite(input.data(),1,SealedBytes,out)==SealedBytes);
	write(random); write(digest()); write(trace);
	CHECK(!std::fclose(out));
}
