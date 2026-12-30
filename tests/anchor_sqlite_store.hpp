#pragma once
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
inline bool permit(){ return true; }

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
void manufacture(const std::string& path,const AnchorScope& binding=scope){
	CHECK(access(path.c_str(),F_OK)!=0);
	Db db(path,true);
	db.exec("PRAGMA journal_mode=DELETE");
	db.exec("CREATE TABLE local(device BLOB,keyid BLOB,generation INTEGER,object INTEGER,purpose INTEGER,"
		"virgin INTEGER,revision INTEGER,tag BLOB,remaining INTEGER,"
		"PRIMARY KEY(device,keyid,generation,object,purpose)) STRICT, WITHOUT ROWID");
	Query row(db,"INSERT INTO local VALUES(?,?,?,?,?,1,0,zeroblob(32),500)",binding);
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
}
