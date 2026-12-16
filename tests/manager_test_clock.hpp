#pragma once
#include "manager_client_time.hpp"
#include "manager_tls_mbedtls.hpp"
#include <chrono>
// Linux試験だけの同期源。OS時計で自己承認する仕組みを製品へ持ち込まない。
struct ManagerTestClock {
	keycore::ManagerClientTime lease;
	std::uint32_t revision=1;
	std::uint64_t offset=0;
	std::uint64_t ticks() const{
		return offset+static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
	}
	bool sample(){
		const auto now=keycore::ManagerTlsMbedTls::verificationUtc();
		return lease.bind(revision,now,300,ticks(),now);
	}
	std::uint32_t current(){ return lease.current(revision,ticks(),keycore::ManagerTlsMbedTls::verificationUtc()); }
};
