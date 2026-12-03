#pragma once
#include <cstdint>
bool tud_network_can_xmit(std::uint16_t);
void tud_network_xmit(void*,std::uint16_t);
void tud_network_recv_renew();
