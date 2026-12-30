// 0093・0122。単発の生成と署名の送受信を作る。通常側に渡す照合用入力は公開署名だけ。
#include "../se050_applet.hpp"
#include "../se050_t1_peer.hpp"
#include "../element_cmse.hpp"
#include <cstdio>

namespace {
struct Capture {
	Applet app;
	Peer peer;
	Bytes random=fresh(24),trace;
	Capture(const Source& source,Wire& retained):app(source){
		peer.selected=profile().version;
		app.retained=&retained;
		peer.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
		peer.observe=[&](bool input,Byte b){ trace.push_back(input?1:0); trace.push_back(b); };
	}
	void write(std::FILE* out){
		const unsigned n=peer.clocks;
		CHECK(peer.halted && !peer.ena && n && n<2048 && trace.size()==n*2);
		const Byte lengths[]={Byte(n),Byte(n>>8)};
		CHECK(std::fwrite(lengths,1,2,out)==2 && std::fwrite(trace.data(),1,n*2,out)==n*2);
	}
};
}
int main(){
	SecretBuffer<SealedBytes+16> input;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()) && std::cin.peek()==EOF);
	Provision p;
	CHECK(p.start(input.data()));
	Source source;
	source.secret.assign(input.data()+SealedBytes,input.data()+SealedBytes+16);
	Wire retained;
	Capture generation(source,retained),assertion(source,retained);
	CHECK(prepare(p,generation.peer,generation.random.data()) && generation.app.transfers==10);
	Ledger ledger(p,2);
	CHECK(ledger.reg.open());
	Flow<Peer> flow(p,ledger.reg,assertion.peer,assertion.random.data());
	AssertionPacket packet{{1,1,0}};
	const auto auth=data(); const auto hash=client();
	const auto& id=p.policy.registered.key.credential;
	std::copy(id.begin(),id.end(),packet.begin()+3);
	std::copy(auth.begin(),auth.end(),packet.begin()+35);
	std::copy(hash.begin(),hash.end(),packet.begin()+72);
	const auto ticket=flow.gateway.begin(packet);
	CHECK(ticket==1 && !flow.random.used);
	AssertionReply reply{};
	unsigned step=0;
	for(unsigned k:{0,0,1,1,0,0}){
		p.policy.sample.now+=20; p.policy.sample.keys=k;
		const auto status=flow.gateway.poll(ticket,reply);
		if(++step<6){ CHECK(status==1 && reply==AssertionReply{} && !flow.random.used); }
		else{ CHECK(status==2 && reply[0]>=8 && reply[0]<=72 && flow.random.used); }
	}
	CHECK(retained.generateCount==1 && retained.signCount==1 && !retained.deleteCount && assertion.app.transfers==9);
	auto* out=std::fopen("protected.bin","wbx");
	CHECK(out);
	auto write=[&](const auto& bytes){ CHECK(std::fwrite(bytes.data(),1,bytes.size(),out)==bytes.size()); };
	CHECK(std::fwrite(input.data(),1,SealedBytes,out)==SealedBytes);
	write(digest()); write(generation.random); write(assertion.random);
	generation.write(out); assertion.write(out);
	CHECK(!std::fclose(out));
	out=std::fopen("public.bin","wbx");
	CHECK(out); write(reply); CHECK(!std::fclose(out));
}
