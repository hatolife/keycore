// 保護入力と、通常側が照合する公開情報を別のファイルへ出す。両方とも単発試験専用。
#include "../se050_applet.hpp"
#include "../se050_t1_peer.hpp"
#include "../element_assertion_cmse.hpp"
#include "capture.hpp"

int main(){
	SecretBuffer<SealedBytes+16+Requests::Size> input;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()) && std::cin.peek()==EOF);
	const Requests req{input.data()+SealedBytes+16};
	Provision p;
	CHECK(p.start(input.data()));
	p.policy.target=req.key();
	Source source;
	source.secret.assign(input.data()+SealedBytes,input.data()+SealedBytes+16);
	Wire retained;
	Capture generation(source,retained),assertion(source,retained);
	CHECK(prepare(p,generation.peer,generation.random.data()) && generation.app.transfers==10);
	Ledger ledger(p,2);
	CHECK(ledger.reg.open());
	const auto packet=req.expected(true,1);
	CHECK(SHA256(packet.data()+35,69,retained.signingDigest.data()));
	Authorized<Peer> flow(p,ledger.reg,assertion.peer,assertion.random.data(),req);
	CHECK(flow.prepare(req,1) && !flow.random.used);
	const auto ticket=flow.service.begin(packet);
	CHECK(ticket==1);
	AssertionReply reply{};
	for(unsigned i=1;i<=samples;++i){
		flow.sensor.tick(i);
		const auto status=flow.service.poll(ticket,reply);
		if(i<samples){ CHECK(status==1 && reply==AssertionReply{} && !flow.random.used); }
		else{ CHECK(status==2 && reply[0]>=8 && reply[0]<=72 && flow.random.used); }
	}
	CHECK(retained.generateCount==1 && retained.signCount==1 && !retained.deleteCount && assertion.app.transfers==9);
	CHECK(flow.peer.head.revision==2 && flow.peer.calls==2);
	auto* out=std::fopen("protected.bin","wbx");
	CHECK(out);
	auto write=[&](const auto& bytes){ CHECK(std::fwrite(bytes.data(),1,bytes.size(),out)==bytes.size()); };
	CHECK(std::fwrite(input.data(),1,SealedBytes,out)==SealedBytes);
	CHECK(std::fwrite(req.input,1,Requests::Size,out)==Requests::Size);
	write(generation.random); write(assertion.random);
	generation.write(out); assertion.write(out);
	CHECK(!std::fclose(out));
	out=std::fopen("public.bin","wbx");
	CHECK(out); write(packet); write(reply); CHECK(!std::fclose(out));
}
