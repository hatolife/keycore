#pragma once

namespace {
enum Trial:unsigned {
	Basic=1, OtherClient, NoClient, Corrupt, WrongHost, WrongOrigin, WrongCsrf, WrongRecord,
	Otp, ZeroSequence, Pipelined, Truncated, NoConsent, Revoke, Deadline, Disconnect, Cancel, BadPassword,
	StaleOwner, LateRevoke, LateCancel, Replay, Busy, NoTime, Watchdog, Short, Fragmented, Last
};
}
