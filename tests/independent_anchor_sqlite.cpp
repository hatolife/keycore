#include "anchor_sqlite_store.hpp"

namespace {
using Anchor=IndependentAnchor<Storage>;
void initialize(const std::string& path){
	manufacture(path);
	Storage storage{path}; Anchor anchor(storage,scope,id(4)); OwnerAnchor old{};
	CHECK(anchor.load(old) && old==OwnerAnchor{} && anchor.replace(old,first,permit)==Write::Saved);
}

int waitStatus(pid_t pid){
	int status=0;
	CHECK(pid>0 && waitpid(pid,&status,0)==pid && WIFEXITED(status));
	return WEXITSTATUS(status);
}
void interruptions(const std::string& root){
	for(auto cut:{Cut::Begin,Cut::Read,Cut::Authorized,Cut::Updated,Cut::Flushed,Cut::Committed}){
		const auto path=root+"/cut"+std::to_string(static_cast<int>(cut));
		initialize(path);
		const auto child=fork();
		if(!child){
			Storage storage{path,cut}; Anchor writer(storage,scope,id(5)); OwnerAnchor old{};
			CHECK(writer.load(old) && old==first);
			writer.replace(old,second,permit);
			_exit(1);
		}
		CHECK(waitStatus(child)==86);
		Storage storage{path}; Anchor reboot(storage,scope,id(6)); OwnerAnchor now{};
		CHECK(reboot.load(now) && now==(cut==Cut::Committed?second:first));
		AnchorRequest req; req.scope=scope; AnchorReceipt answer;
		CHECK(storage.read(req,answer) && answer.remaining==(cut==Cut::Committed?498u:499u));
		CHECK(reboot.replace(first,second,permit)==(cut==Cut::Committed?Write::Conflict:Write::Saved));
	}
}

void competition(const std::string& path){
	initialize(path);
	int start[2], loaded[2]; CHECK(!pipe(start) && !pipe(loaded));
	pid_t writers[2]{};
	for(unsigned i=0;i<2;++i){
		writers[i]=fork(); CHECK(writers[i]>=0);
		if(!writers[i]){
			close(start[1]); close(loaded[0]);
			Storage storage{path}; Anchor anchor(storage,scope,id(7+i));
			// 初回読出しからCASまでの間に別ライターが確定する競合を作る。
			OwnerAnchor old{}; CHECK(anchor.load(old) && old==first && write(loaded[1],"X",1)==1);
			char ready; CHECK(read(start[0],&ready,1)==1);
			const auto status=anchor.replace(first,value(2,2+i),permit);
			_exit(status==Write::Saved?0:status==Write::Conflict?2:1);
		}
	}
	close(loaded[1]); close(start[0]); char signal;
	CHECK(read(loaded[0],&signal,1)==1 && read(loaded[0],&signal,1)==1);
	close(loaded[0]); CHECK(write(start[1],"XX",2)==2); close(start[1]);
	int x=waitStatus(writers[0]), y=waitStatus(writers[1]);
	CHECK((x==0 && y==2) || (x==2 && y==0));
	Storage storage{path}; Anchor reader(storage,scope,id(9)); OwnerAnchor now{};
	CHECK(reader.load(now) && now==value(2,x==0?2:3));
	AnchorRequest req; req.scope=scope; req.operation=AnchorOperation::Replace;
	req.before=now; req.before.tag.back()^=1; req.after=value(3,4);
	AnchorReceipt answer;
	CHECK(storage.replace(req,permit,answer) && answer.status==AnchorStatus::Conflict && answer.current==now);
	for(unsigned i=0;i<5;++i){
		AnchorScope other=scope;
		if(!i){ other.device[0]^=8; }
		if(i==1){ other.key[0]^=8; }
		if(i==2){ ++other.generation; }
		if(i==3){ ++other.object; }
		if(i==4){ other.purpose=AnchorPurpose::Owner; }
		Anchor swapped(storage,other,id(10+i)); CHECK(!swapped.load(now));
	}
}

// 既存Logへの結合。MAC用の試験鍵はこの手続きだけが参照する。
struct Auth {
	bool mac(const std::uint8_t* data,std::size_t size,std::uint8_t* out){
		std::array<std::uint8_t,32> key{}; key.fill(0x6b);
		const auto* md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
		return md && !mbedtls_md_hmac(md,key.data(),key.size(),data,size,out);
	}
};
struct Flash {
	std::array<std::array<std::uint8_t,512>,2> slots{};
	std::size_t budget=512;
	bool read(unsigned index,std::size_t offset,std::uint8_t* out,std::size_t n){
		CHECK(index<2 && offset<=256 && n==256);
		std::copy_n(slots[index].data()+offset,n,out); return true;
	}
	bool erase(unsigned index){ CHECK(index<2); slots[index].fill(0xff); return true; }
	bool program(unsigned index,std::size_t offset,const std::uint8_t* data,std::size_t n){
		CHECK(index<2 && offset<=256 && n==256);
		const auto written=std::min(budget,n); budget-=written;
		std::copy_n(data,written,slots[index].data()+offset);
		return written==n;
	}
};
using Log=ManagerOwnerAnchoredLog<256,256,Flash,Auth,Anchor>;
void ownerLog(const std::string& path){
	manufacture(path); Storage storage{path};
	Anchor anchor(storage,scope,id(16)); Auth auth; Flash flash; Log log(flash,auth,anchor);
	Log::Payload a{},b{},out{}; a.fill(1); b.fill(2);
	CHECK(log.append(nullptr,a,permit)==OwnerLogWrite::Saved);
	const Flash original=flash;
	for(std::size_t n=0;n<512;++n){
		Flash interrupted=original; interrupted.budget=n;
		Log writer(interrupted,auth,anchor);
		CHECK(writer.append(&a,b,permit)==OwnerLogWrite::Failed);
		Log next(interrupted,auth,anchor);
		CHECK(next.load(out)==OwnerLogState::Ready && out==a);
	}
	flash.budget=512; storage.cut=Cut::LoseReply;
	CHECK(log.append(&a,b,permit)==OwnerLogWrite::Uncertain && log.load(out)==OwnerLogState::Fault);
	storage.cut=Cut::None;
	CHECK(anchor.reconcile()==AnchorResolution::Committed);
	CHECK(log.load(out)==OwnerLogState::Fault);
	Log recovered(flash,auth,anchor);
	CHECK(recovered.load(out)==OwnerLogState::Ready && out==b);
	// 正しいMACを持つ古いFlash画像を戻しても最新記録とは一致しない。
	Flash rolledBack=original; Anchor boot(storage,scope,id(17)); Log stale(rolledBack,auth,boot);
	out.fill(7); const auto sentinel=out;
	CHECK(stale.load(out)==OwnerLogState::Fault && out==sentinel);
	// 全領域を失っても製造時の未登録状態に戻らない。
	Flash empty; Log lost(empty,auth,boot); CHECK(lost.load(out)==OwnerLogState::Fault && out==sentinel);
	Db db(path);
	db.exec("DELETE FROM local");
	Anchor missing(storage,scope,id(18)); Log reset(flash,auth,missing);
	CHECK(reset.load(out)==OwnerLogState::Fault && out==sentinel);
}
}
int main(int argc,char** argv){
	CHECK(argc==2); const std::string root=argv[1];
	interruptions(root); competition(root+"/competition"); ownerLog(root+"/log");
	std::cout<<"Independent anchor SQLite "<<sqlite3_libversion()<<": 6 process cuts, 2 writers, 512 Flash cuts and log recovery PASS\n";
}
