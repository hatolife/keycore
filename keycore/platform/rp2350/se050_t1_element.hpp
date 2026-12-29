#pragma once
#include "se050_t1.hpp"
#include "se050_scp03.hpp"

namespace keycore {
// 0122評価専用。専有・再同期・版照合の後にのみ鍵を取得する。
// 生のAPDU、認証鍵、通信セッションを利用側に引き渡さない。
template<class Port> class Se050T1Element {
	Se050T1Probe<Port> probe_;
public:
	explicit Se050T1Element(Port& port):probe_(port){}
	template<class Keys,class Visit> bool evaluate(const Se050Profile& profile,Keys& keys,Visit visit){
		struct Invocation {
			const Se050Profile binding;
			Keys& source;
			Visit& call;
		} ctx{profile,keys,visit};
		return probe_.run(ctx.binding.version,&ctx,[](void* p,nxp_detail::Selected& port){
			auto& c=*static_cast<Invocation*>(p);
			Se050AesSession session(port,c.source,c.binding);
			if(!session.open()){ return false; }
			Se050P256<Se050AesSession> driver(session,c.binding);
			return c.call(driver) && session.authenticated(c.binding.identity,c.binding.session);
		});
	}
};
}
