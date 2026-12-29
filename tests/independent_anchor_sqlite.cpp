// Linux隔離試験用。SQLiteは通信認証や物理的な巻戻し拒否を提供しない。
#include "../keycore/auth/secret/independent_anchor.hpp"
#include <mbedtls/md.h>
#include <sqlite3.h>
#include <sys/wait.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

namespace {
using namespace keycore;
#define CHECK(x) do { if(!(x)){ std::cerr<<__LINE__<<": "<<#x<<'\n'; std::exit(1); } }while(false)
using Write=OwnerAnchorWrite;
AnchorId id(unsigned n){ AnchorId value{}; value[0]=static_cast<std::uint8_t>(n); return value; }
const AnchorScope scope{id(1),id(2),3,4,AnchorPurpose::Vault};
OwnerAnchor value(std::uint32_t r,unsigned tag){
	OwnerAnchor result; result.revision=r; result.tag.fill(static_cast<std::uint8_t>(tag)); return result;
}
const OwnerAnchor first=value(1,1), second=value(2,2);
bool permit(){ return true; }

struct Db {
	sqlite3* db=nullptr;
	explicit Db(const std::string& path,bool create=false){
		CHECK(sqlite3_open_v2(path.c_str(),&db,SQLITE_OPEN_READWRITE|(create?SQLITE_OPEN_CREATE:0),nullptr)==SQLITE_OK);
		CHECK(sqlite3_busy_timeout(db,3000)==SQLITE_OK);
		exec("PRAGMA synchronous=FULL");
	}
	~Db(){ CHECK(sqlite3_close(db)==SQLITE_OK); }
	void exec(const char* query){ CHECK(sqlite3_exec(db,query,nullptr,nullptr,nullptr)==SQLITE_OK); }
};

struct Query {
	sqlite3_stmt* stmt=nullptr;
	Query(Db& db,const char* sql,const AnchorScope& binding){
		CHECK(sqlite3_prepare_v2(db.db,sql,-1,&stmt,nullptr)==SQLITE_OK);
		blob(1,binding.device); blob(2,binding.key);
		number(3,binding.generation); number(4,binding.object); number(5,static_cast<unsigned>(binding.purpose));
	}
	~Query(){ CHECK(sqlite3_finalize(stmt)==SQLITE_OK); }
	void number(int i,std::uint32_t n){ CHECK(sqlite3_bind_int64(stmt,i,n)==SQLITE_OK); }
	template<std::size_t N> void blob(int i,const std::array<std::uint8_t,N>& b){
		CHECK(sqlite3_bind_blob(stmt,i,b.data(),static_cast<int>(N),SQLITE_TRANSIENT)==SQLITE_OK);
	}
};

// localは製造試験時にだけ作成する。未登録の個体・鍵・用途を通常の読取りで初期化しない。
void manufacture(const std::string& path){
	CHECK(access(path.c_str(),F_OK)!=0);
	Db db(path,true);
	db.exec("PRAGMA journal_mode=DELETE");
	db.exec("CREATE TABLE local(device BLOB,keyid BLOB,generation INTEGER,object INTEGER,purpose INTEGER,"
		"virgin INTEGER,revision INTEGER,tag BLOB,remaining INTEGER,"
		"PRIMARY KEY(device,keyid,generation,object,purpose)) STRICT, WITHOUT ROWID");
	Query row(db,"INSERT INTO local VALUES(?,?,?,?,?,1,0,zeroblob(32),500)",scope);
	CHECK(sqlite3_step(row.stmt)==SQLITE_DONE);
}

enum class Cut { None, Begin, Read, Authorized, Updated, Flushed, Committed, LoseReply };
struct Storage {
	std::string path;
	Cut cut=Cut::None;
	void point(Cut here) const{ if(cut==here){ _exit(86); } }
	static bool snapshot(Db& db,const AnchorRequest& req,AnchorReceipt& receipt){
		Query q(db,"SELECT virgin,revision,tag,remaining FROM local WHERE device=? AND keyid=? AND generation=? AND object=? AND purpose=?",req.scope);
		if(sqlite3_step(q.stmt)!=SQLITE_ROW){ return false; }
		const auto virgin=sqlite3_column_int64(q.stmt,0);
		const auto revision=sqlite3_column_int64(q.stmt,1);
		const auto remaining=sqlite3_column_int64(q.stmt,3);
		if((virgin!=0 && virgin!=1) || revision<0 || revision>UINT32_MAX ||
			remaining<0 || remaining>UINT32_MAX || sqlite3_column_bytes(q.stmt,2)!=32){ return false; }
		receipt.request=req; receipt.state=virgin?AnchorState::Virgin:AnchorState::Active;
		receipt.current.revision=static_cast<std::uint32_t>(revision);
		std::memcpy(receipt.current.tag.data(),sqlite3_column_blob(q.stmt,2),32);
		receipt.remaining=static_cast<std::uint32_t>(remaining);
		return sqlite3_step(q.stmt)==SQLITE_DONE;
	}
	bool read(const AnchorRequest& req,AnchorReceipt& reply){
		Db db(path); reply.status=AnchorStatus::Read;
		return snapshot(db,req,reply);
	}
	template<class Guard> bool replace(const AnchorRequest& req,Guard guard,AnchorReceipt& reply){
		Db db(path); db.exec("BEGIN IMMEDIATE"); point(Cut::Begin);
		if(!snapshot(db,req,reply)){ db.exec("ROLLBACK"); return false; }
		point(Cut::Read);
		if(!(reply.current==req.before)){
			reply.status=AnchorStatus::Conflict; db.exec("ROLLBACK"); return true;
		}
		if(req.operation!=AnchorOperation::Replace || req.before.revision==UINT32_MAX ||
			req.after.revision!=req.before.revision+1 || req.after.tag==OwnerAnchor{}.tag ||
			req.after.tag==req.before.tag || reply.remaining<=1 ||
			(reply.state==AnchorState::Virgin)!=(req.before==OwnerAnchor{})){
			db.exec("ROLLBACK"); return false;
		}
		Query cas(db,"UPDATE local SET virgin=0,revision=?6,tag=?7,remaining=remaining-1 "
			"WHERE device=?1 AND keyid=?2 AND generation=?3 AND object=?4 AND purpose=?5 "
			"AND revision=?8 AND tag=?9 AND remaining>1",req.scope);
		cas.number(6,req.after.revision); cas.blob(7,req.after.tag);
		cas.number(8,req.before.revision); cas.blob(9,req.before.tag);
		if(!guard()){ reply.status=AnchorStatus::Denied; db.exec("ROLLBACK"); return true; }
		point(Cut::Authorized);
		CHECK(sqlite3_step(cas.stmt)==SQLITE_DONE && sqlite3_changes(db.db)==1);
		point(Cut::Updated);
		CHECK(sqlite3_db_cacheflush(db.db)==SQLITE_OK);
		point(Cut::Flushed);
		db.exec("COMMIT"); point(Cut::Committed);
		reply.status=AnchorStatus::Saved; reply.current=req.after; reply.state=AnchorState::Active;
		--reply.remaining;
		return cut!=Cut::LoseReply;
	}
};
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
