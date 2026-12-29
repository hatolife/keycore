// 一時ファイルにだけ試験鍵と1回分のI²C入出力を保存する。実デバイスとの通信経路は持たない。
#include "../se050_applet.hpp"
#include "../se050_t1_peer.hpp"
#include "../se050_steps.hpp"
#include <cstdio>

int main(){
	Source source;
	Applet device(source);
	Peer peer;
	peer.selected=profile().version;
	peer.session=[&](const Bytes& request){ ++device.transfers; return device.evaluate(request); };
	Bytes trace;
	peer.observe=[&](bool input,Byte b){ trace.push_back(input?1:0); trace.push_back(b); };
	Authority authority;
	Se050T1Element<Peer> connection(peer);
	CHECK(connection.evaluate(profile(),source,[&](auto& d){ return exercise(d,authority); }));
	CHECK(trace.size()==2*1668 && peer.halted && peer.frames==20 && !peer.ena);
	auto* out=std::fopen("fixture.bin","wbx");
	CHECK(out);
	auto write=[&](const auto& value){
		CHECK(std::fwrite(value.data(),1,value.size(),out)==value.size());
	};
	write(source.secret); write(source.nonce); write(digest()); write(trace);
	CHECK(!std::fclose(out));
}
