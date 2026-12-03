#include "../keycore/auth/oath/selection.hpp"
using namespace keycore;
static_assert(oathSelected(OathKind::Totp)==(EXPECT_TOTP!=0),"TOTP selection mismatch");
static_assert(oathSelected(OathKind::Hotp)==(EXPECT_HOTP!=0),"HOTP selection mismatch");
static_assert(!oathSelected(static_cast<OathKind>(255)),"invalid kind");
int main(){}
