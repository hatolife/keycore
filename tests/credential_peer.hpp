#pragma once
#include "se050_applet.hpp"
#include "se050_t1_peer.hpp"

namespace {
// 生成と自己署名の間にDPDを挟む。新たな同期・SELECT・認証交換を要求し、鍵だけを引き継ぐ。
struct CredentialPeer:Peer {
	Applet generation,attest;
	CredentialPeer(const Source& source,Wire& retained):generation(source),attest(source){
		selected=profile().version;
		generation.retained=attest.retained=&retained;
		session=[&](const Bytes& request){
			CHECK(pulses==1 || pulses==3);
			auto& app=pulses==1?generation:attest;
			++app.transfers;
			return app.evaluate(request);
		};
	}
	void powerDown(){
		if(pulses==2){
			CHECK(generation.transfers==10 && !attest.transfers && tx.empty() && pending.empty() && fifo.empty());
			frames=0;
		}
		Peer::powerDown();
	}
};
}
