#include "element_tls_device.hpp"

namespace {
void operations(const Byte* input,const std::string& path){
	Device d(input,path); d.commission(); d.head(1);
	CHECK(d.run(Op::Generate,Stop::Reject)==R::Denied && !d.objects.generateCount);
	CHECK(d.run(Op::Generate)==R::Created && d.objects.generateCount==1);
	d.head(3);
	const auto registered=d.flash;
	// 鍵の封印が破損した場合、試験用の鍵ファイルを代用しない。
	d.identity.sealed.record.bytes.back()^=1;
	d.session(Fault::NoKey,[](Ledger& ledger,Lease&){ CHECK(!ledger.open()); });
	d.identity.sealed.record.bytes.back()^=1;
	d.head(3);
	CHECK(d.run(Op::Assert,Stop::Reject)==R::Denied && d.run(Op::Assert,Stop::NoScan)==R::Denied);
	CHECK(d.run(Op::Assert,Stop::Early)==R::Denied);
	CHECK(d.run(Op::Assert,Stop::Disconnect)==R::Denied && !d.objects.signCount);
	CHECK(d.run(Op::Assert,Stop::Late)==R::Denied && d.objects.signCount==1);
	CHECK(d.run(Op::Assert,Stop::AfterClose)==R::Denied && d.objects.signCount==2);
	CHECK(d.run(Op::Assert,Stop::Timeout)==R::Denied && d.objects.signCount==3);
	CHECK(d.run(Op::Assert)==R::Signed && d.objects.signCount==4);
	d.head(3);
	CHECK(d.run(Op::Delete)==R::Deleted && d.objects.deleteCount==1);
	d.head(5);
	d.flash=registered;
	d.session(Fault::None,[](Ledger& ledger,Lease&){ CHECK(!ledger.open()); });
}
// 確定結果が不明な場合、チップ操作は開始せず別のTLSと保護通信で状態を照合する。
void lost(const Byte* input,const std::string& prefix){
	unsigned n=0;
	for(auto f:{Fault::Lost,Fault::ChangedReceipt,Fault::WrongSession,Fault::WrongScope,
			Fault::WrongChallenge,Fault::ServerRevoked}){
		Device d(input,prefix+std::to_string(++n));
		d.commission();
		CHECK(d.run(Op::Generate,Stop::None,f)==R::Fault && !d.objects.generateCount);
		const bool saved=f==Fault::Lost || f==Fault::ChangedReceipt;
		d.head(saved?2:1);
		d.session(Fault::None,[&](Ledger& ledger,Lease&){
			CHECK(ledger.open());
			Mode mode{};
			ElementHandle handle;
			CHECK(ledger.pending(0,mode,handle)==saved);
			if(saved){
				CHECK(mode==Mode::Creating && handle.key==credential());
				Peer peer;
				Applet app(d.source);
				app.retained=&d.objects;
				peer.selected=profile().version;
				peer.session=[&](const Bytes& request){ ++app.transfers; return app.evaluate(request); };
				Bus access(peer);
				CHECK(ledger.evaluate(access,d.control,d.random,[&](auto& chip){
					RegisteredElement<Se050P256<Se050AesSession>,Ledger> driver(chip,ledger);
					Se050Capacity capacity;
					return chip.probe(capacity) && driver.reconcile(handle,permit)==Resolve::Absent;
				}));
			}
			std::uint32_t next;
			CHECK(ledger.nextObject(next) && next==credential().object+saved);
		});
		CHECK(!d.objects.generateCount && !d.objects.deleteCount && !d.objects.signCount);
		d.head(saved?3:1);
	}
}

}
int main(int argc,char** argv){
	CHECK(argc==2);
	std::signal(SIGPIPE,SIG_IGN);
	SecretBuffer<SealedBytes+16> input;
	CHECK(std::cin.read(reinterpret_cast<char*>(input.data()),input.size()) && std::cin.peek()==EOF);
	operations(input.data(),std::string(argv[1])+"-lifecycle");
	lost(input.data(),std::string(argv[1])+"-cut");
	std::cout<<"FIDO / NXP SCP03 / mTLS / SQLite: consent, session renewal, revocation, 6 CAS faults, reconciliation and stale flash PASS\n";
}
