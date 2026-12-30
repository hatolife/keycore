// 公開応答をPython側で検証し、同じIDを指定した署名要求を受け取る。
#include "../credential_peer.hpp"
#include "../element_credential_cmse.hpp"
#include <cstdio>

namespace {
template<class T> void send(const T& part){
	CHECK(std::cout.write(reinterpret_cast<const char*>(part.data()),part.size()));
}
}

int main(){
	SecretBuffer<SealedBytes+16> input;
	SecretBuffer<Message::Size> raw,follow;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()));
	CHECK(std::cin.read(reinterpret_cast<char*>(raw.data()),raw.size()));
	const Message creation{raw.data()};
	Provision p;
	CHECK(p.start(input.data()));
	Ledger ledger(p,1);
	CHECK(ledger.reg.enroll(p.control.registration,[&](const auto& r){ return p.control.current(r); }));
	Source source;
	source.secret.assign(input.data()+SealedBytes,input.data()+SealedBytes+16);
	Wire retained;
	CredentialPeer peer(source,retained);
	ElementHash digest{};
	retained.attestation=&digest;
	Bytes trace;
	peer.observe=[&](bool input,Byte value){ trace.push_back(input?1:0); trace.push_back(value); };
	const Bytes random=fresh(CreationRandom::Size);
	RegistrationFlow<CredentialPeer> flow(p,ledger.reg,peer,random.data(),creation);
	CHECK(flow.begin(creation,1)==1);
	CredentialReply created;
	for(unsigned i=1;i<=samples;++i){
		flow.sensor.tick(i);
		const auto status=flow.make.poll(1,created);
		if(i<samples){ CHECK(status==1 && empty(created) && !flow.random.used); }
		else{ CHECK(status==2 && created.size>300 && !created.bytes[0]); }
	}
	CHECK(retained.generateCount==1 && retained.signCount==1 && p.remote.head.revision==3);
	CHECK(peer.pulses==4 && peer.generation.transfers==10 && peer.attest.transfers==9 && flow.random.used==92);
	CHECK(flow.peer.head.revision==1 && flow.peer.calls==1 && digest!=ElementHash{});
	retained.attestation=nullptr;
	const std::array<Byte,2> size{{Byte(created.size),Byte(created.size>>8)}};
	send(size); send(created.bytes); send(digest); std::cout.flush();
	CHECK(std::cin.read(reinterpret_cast<char*>(follow.data()),follow.size()) && std::cin.peek()==EOF);
	AssertionPacket packet;
	CHECK(flow.authorize({follow.data()},packet) && flow.get.begin(packet)==2);
	CHECK(SHA256(packet.data()+35,69,retained.signingDigest.data()));
	AssertionReply reply{};
	for(unsigned i=1;i<=samples;++i){
		flow.sensor.tick(i);
		const auto status=flow.get.poll(2,reply);
		if(i<samples){ CHECK(status==1 && reply==AssertionReply{} && flow.random.used==92); }
		else{ CHECK(status==2 && reply[0]>=8 && reply[0]<=72); }
	}
	CHECK(flow.peer.head.revision==2 && flow.peer.calls==2 && flow.random.used==random.size());
	CHECK(retained.signCount==2 && !retained.deleteCount && peer.assertion.transfers==9);
	CHECK(peer.pulses==6 && peer.halted && !peer.ena && trace.size()==2*(879+892+892));
	auto* out=std::fopen("protected.bin","wbx");
	CHECK(out);
	auto write=[&](const auto& bytes){ CHECK(std::fwrite(bytes.data(),1,bytes.size(),out)==bytes.size()); };
	CHECK(std::fwrite(input.data(),1,SealedBytes,out)==SealedBytes);
	write(raw); write(follow); write(random); write(trace);
	CHECK(!std::fclose(out));
	out=std::fopen("public.bin","wbx");
	CHECK(out); write(size); write(created.bytes); write(packet); write(reply); CHECK(!std::fclose(out));
	send(packet); send(reply);
}
