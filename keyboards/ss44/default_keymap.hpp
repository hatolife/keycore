#pragma once
// Copyright 2026 SS44 contributors
// SPDX-License-Identifier: GPL-2.0-or-later
#include "board.hpp"
#include <mod_tap.hpp>
#include <layer_tap.hpp>
namespace ss44 {
using Keymap=std::array<keycore::Action,KeyCount*Layers>;
// 左手側の物理列は反転し、Vial行優先IDに変換する。
inline void assignLayer(Keymap& map,std::size_t layer,const std::array<keycore::Action,KeyCount>& visual){
	const auto offset=layer*KeyCount;
	for(std::size_t r=0;r<3;++r){ for(std::size_t c=0;c<6;++c){ map[offset+r*6+5-c]=visual[r*12+c]; map[offset+KeysPerSide+r*6+c]=visual[r*12+6+c]; } }
	for(std::size_t c=0;c<4;++c){ map[offset+18+3-c]=visual[36+c]; map[offset+KeysPerSide+18+c]=visual[40+c]; }
}
// 公開Vial既定配列をJISのUSB Usageに変換する。マウス・QK_BOOTは無効化する。
inline Keymap defaultKeymap(){
	using namespace keycore;
	Keymap map{}; const auto N=Action{},T=transparent();
	auto K=[](std::uint8_t u){ return key(u); }; auto S=[](std::uint8_t u){ return key(u,2); }; auto G=[](std::uint8_t u){ return key(u,8); };
	assignLayer(map,0,{{
		layerTap(20,3),K(26),K(8),K(21),K(23),K(43), K(47),K(28),K(24),K(12),K(18),K(19),
		modTap(4,4),K(22),K(7),layerTap(9,3),K(10),K(45), K(52),K(11),K(13),K(14),K(15),K(51),
		K(29),K(27),modTap(6,1),K(25),K(5),S(0x89), K(0x87),K(17),K(16),K(54),K(55),K(56),
		layerTap(0x8b,2),momentary(1),modTap(44,2),modTap(41,1), K(76),K(42),K(40),layerTap(0x8a,3)}});
	assignLayer(map,1,{{
		K(30),K(31),K(32),K(33),K(34),S(46), T,K(35),K(36),K(37),K(38),K(39),
		S(30),S(31),S(32),S(33),S(34),K(46), T,S(35),S(36),S(37),S(38),S(52),
		S(48),S(50),N,key(73,1),S(73),T, T,K(48),K(50),N,N,K(0x89),
		T,T,T,T,T,K(42),K(40),K(76)}});
	assignLayer(map,2,{{
		N,N,N,N,N,N,N,N,N,N,N,N,
		K(58),K(59),K(60),K(61),K(62),K(63), K(74),K(80),K(81),K(82),K(79),K(77),
		K(64),K(65),K(66),K(67),K(68),K(69),N,N,N,N,N,N,
		N,N,N,N,T,T,T,N}});
	assignLayer(map,3,{{
		T,G(25),G(55),N,key(0,8),key(22,10), N,K(56),K(36),K(37),K(38),S(52),
		N,K(42),K(76),T,N,N, N,K(55),K(33),K(34),K(35),K(45),
		N,N,N,N,N,N, N,K(39),K(30),K(31),K(32),K(51),
		N,N,N,N,T,T,T,T}});
	return map;
}
}
