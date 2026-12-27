/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "structs.hpp"
#include "utils.hpp"
#include "logging.hpp"
#include "comm.hpp"
#include "interpreter.hpp"
#include "utility.hpp"
#include "configure.hpp"
#include "procarea_balance.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_map>

#if USE_MYSQL
#include "Sql.hpp"
#include "odb/odb.hpp"
#include <boost/date_time/posix_time/posix_time.hpp>
#endif

namespace Alarmud {

namespace {

ProcDensityConfig g_density{};
ProcRewardsConfig g_rewards{};
ProcLevelConfig g_levels{};
ProcSoloKitConfig g_solo_kit{};
ProcHirelingConfig g_hireling{};

constexpr const char* kCrystalNames[PROCAREA_CRYSTAL_COUNT] = {
	"verde", "blu", "rosso", "arancione", "fucsia",
};

constexpr const char* kSoloKitKeyNames[PROCAREA_SOLO_KIT_COUNT] = {
	"clmk",
	"fullhybrid",
	"healhybrid",
	"supportcaster",
	"dpshybrid",
	"puremelee",
	"purehealer",
	"beholdercaster",
	"othercaster",
};

/* Confronto senza maiuscole/minuscole (come strcasecmp == 0). */
[[nodiscard]] bool iequals(std::string_view a, std::string_view b) {
	return a.size() == b.size() &&
		   std::equal(a.begin(), a.end(), b.begin(), [](char l, char r) {
			   return std::tolower(static_cast<unsigned char>(l)) ==
					  std::tolower(static_cast<unsigned char>(r));
		   });
}

/** Primo token e resto (C++17, niente buffer C / one_argument). */
struct ArgSplit {
	std::string_view first;
	std::string_view rest;
};

[[nodiscard]] ArgSplit split_arg(std::string_view s) {
	const auto is_space = [](unsigned char c) { return std::isspace(c) != 0; };
	while(!s.empty() && is_space(static_cast<unsigned char>(s.front()))) {
		s.remove_prefix(1);
	}
	if(s.empty()) {
		return {};
	}
	std::size_t i = 0;
	while(i < s.size() && !is_space(static_cast<unsigned char>(s[i]))) {
		++i;
	}
	const std::string_view first = s.substr(0, i);
	std::string_view rest = s.substr(i);
	while(!rest.empty() && is_space(static_cast<unsigned char>(rest.front()))) {
		rest.remove_prefix(1);
	}
	return {first, rest};
}

[[nodiscard]] std::string ascii_lower(std::string_view s) {
	std::string out;
	out.reserve(s.size());
	for(unsigned char c : s) {
		out.push_back(static_cast<char>(std::tolower(c)));
	}
	return out;
}

/* Tre token del comando wiz (sotto-comando, chiave, valore). */
struct WizArgs {
	std::string arg1;
	std::string arg2;
	std::string arg3;
};

[[nodiscard]] WizArgs split_wiz_args(const char* rest) {
	const ArgSplit a = split_arg(rest != nullptr ? rest : "");
	const ArgSplit b = split_arg(a.rest);
	const ArgSplit c = split_arg(b.rest);
	return {std::string(a.first), std::string(b.first), std::string(c.first)};
}

/* Indice numerico in coda a una chiave ("gear_base_3" -> 3); -1 se non numerico. */
[[nodiscard]] int key_index(std::string_view key, size_t prefix_len) {
	if(prefix_len > key.size()) {
		return -1;
	}
	const std::string_view tail = key.substr(prefix_len);
	int idx = -1;
	const auto [ptr, ec] = std::from_chars(tail.data(), tail.data() + tail.size(), idx);
	if(ec != std::errc() || ptr != tail.data() + tail.size()) {
		return -1;
	}
	return idx;
}

[[nodiscard]] bool is_balance_wiz(char_data* ch) {
	return ch != nullptr && IS_PC(ch) && GetMaxLevel(ch) >= QUESTMASTER;
}

[[nodiscard]] int clamp_int(int v, int lo, int hi) {
	return std::clamp(v, lo, hi);
}

[[nodiscard]] float clamp_float(float v, float lo, float hi) {
	/* NaN/inf (da DB o da "set") non devono passare: std::clamp(NaN) resta NaN. */
	return std::isfinite(v) ? std::clamp(v, lo, hi) : lo;
}

void sanitize_density(ProcDensityConfig& d) {
	d.bias = clamp_float(d.bias, 0.50f, 1.50f);
	d.rooms_min_lo = clamp_int(d.rooms_min_lo, 4, PROCAREA_ROOMS_MAX);
	d.rooms_min_hi = clamp_int(d.rooms_min_hi, 4, PROCAREA_ROOMS_MAX);
	d.rooms_max_lo = clamp_int(d.rooms_max_lo, 4, PROCAREA_ROOMS_MAX);
	d.rooms_max_hi = clamp_int(d.rooms_max_hi, 4, PROCAREA_ROOMS_MAX);
	if(d.rooms_max_lo < d.rooms_min_lo) {
		d.rooms_max_lo = d.rooms_min_lo;
	}
	if(d.rooms_max_hi < d.rooms_min_hi) {
		d.rooms_max_hi = d.rooms_min_hi;
	}
	d.corr_lo = clamp_int(d.corr_lo, 5, 95);
	d.corr_hi = clamp_int(d.corr_hi, 5, 95);
	d.tes_lo = clamp_int(d.tes_lo, 5, 98);
	d.tes_hi = clamp_int(d.tes_hi, 5, 98);
	d.adds_lo = clamp_int(d.adds_lo, 0, 6);
	d.adds_hi = clamp_int(d.adds_hi, 0, 6);
	d.depth_lo = clamp_int(d.depth_lo, 0, 20);
	d.depth_hi = clamp_int(d.depth_hi, 0, 20);
	d.br_lo = clamp_int(d.br_lo, 0, 10);
	d.br_hi = clamp_int(d.br_hi, 0, 10);
	d.bc_lo = clamp_int(d.bc_lo, 0, 90);
	d.bc_hi = clamp_int(d.bc_hi, 0, 90);
	d.sec_corr = clamp_int(d.sec_corr, 0, 95);
	d.sec_tre = clamp_int(d.sec_tre, 0, 95);
	d.sec_trap = clamp_int(d.sec_trap, 0, 95);
	d.solo_rooms_pct = clamp_int(d.solo_rooms_pct, 20, 100);
	d.solo_rooms_min_floor = clamp_int(d.solo_rooms_min_floor, 4, PROCAREA_ROOMS_MAX);
	d.solo_rooms_max_floor = clamp_int(d.solo_rooms_max_floor, 4, PROCAREA_ROOMS_MAX);
	d.solo_branches_delta = clamp_int(d.solo_branches_delta, 0, 8);
	d.solo_branch_chance_delta = clamp_int(d.solo_branch_chance_delta, 0, 40);
	d.solo_branch_chance_floor = clamp_int(d.solo_branch_chance_floor, 0, 90);
	d.solo_corr_pct = clamp_int(d.solo_corr_pct, 20, 100);
	d.solo_corr_floor = clamp_int(d.solo_corr_floor, 5, 95);
	d.solo_tes_delta = clamp_int(d.solo_tes_delta, 0, 40);
	d.solo_tes_floor = clamp_int(d.solo_tes_floor, 5, 98);
	d.solo_adds_delta = clamp_int(d.solo_adds_delta, 0, 4);
	d.solo_depth_delta = clamp_int(d.solo_depth_delta, 0, 12);
	d.solo_depth_floor = clamp_int(d.solo_depth_floor, 0, 20);
}

void sanitize_rewards(ProcRewardsConfig& r) {
	for(int i = 0; i < PROCAREA_FATIGUE_TIER_COUNT; ++i) {
		r.fatigue_gear_base[i] = clamp_int(r.fatigue_gear_base[i], 0, 100);
		r.fatigue_gear_decay[i] = clamp_int(r.fatigue_gear_decay[i], 0, 100);
		r.fatigue_gold_pct[i] = clamp_int(r.fatigue_gold_pct[i], 0, 100);
	}
	for(int i = 0; i < 5; ++i) {
		r.frag_drop_pct[i] = clamp_int(r.frag_drop_pct[i], 0, 100);
		r.frag_qty_mult[i] = clamp_int(r.frag_qty_mult[i], 10, 1000);
	}
	r.frag_qty_bias = clamp_float(r.frag_qty_bias, 0.25f, 3.0f);
	r.fragments_per_rune = clamp_int(r.fragments_per_rune, 100, 100000);
	for(int i = 0; i < PROCAREA_CRYSTAL_COUNT; ++i) {
		r.crystal[i].mob_mult = clamp_float(r.crystal[i].mob_mult, 0.40f, 2.0f);
		r.crystal[i].frag_mult = clamp_float(r.crystal[i].frag_mult, 0.20f, 3.0f);
		r.crystal[i].frag_drop_corridor_pct =
			clamp_int(r.crystal[i].frag_drop_corridor_pct, 0, 100);
		r.crystal[i].frag_drop_treasure_pct =
			clamp_int(r.crystal[i].frag_drop_treasure_pct, 0, 100);
		r.crystal[i].xp_mult = clamp_float(r.crystal[i].xp_mult, 0.10f, 10.0f);
		r.crystal[i].gold_mult = clamp_float(r.crystal[i].gold_mult, 0.10f, 3.0f);
		r.crystal[i].band_down_pct = clamp_int(r.crystal[i].band_down_pct, 0, 100);
		/* down + up <= 100: un solo tiro per oggetto decide giu'/su/invariato */
		r.crystal[i].band_up_pct =
			clamp_int(r.crystal[i].band_up_pct, 0, 100 - r.crystal[i].band_down_pct);
		r.crystal[i].dispel_pct = clamp_int(r.crystal[i].dispel_pct, 0, 100);
	}
}

void sanitize_levels(ProcLevelConfig& L) {
	for(int i = 0; i < PROCAREA_TEMPLATE_BANDS; ++i) {
		L.fascia[i] = clamp_int(L.fascia[i], 0, 8);
	}
	L.boss_bonus = clamp_int(L.boss_bonus, 0, 10);
	L.trap_bonus_lo = clamp_int(L.trap_bonus_lo, 0, 10);
	L.trap_bonus_hi = clamp_int(L.trap_bonus_hi, 0, 10);
	if(L.trap_bonus_hi < L.trap_bonus_lo) {
		L.trap_bonus_hi = L.trap_bonus_lo;
	}
}

void sanitize_solo_kit(ProcSoloKitConfig& k) {
	for(int i = 0; i < PROCAREA_SOLO_KIT_COUNT; ++i) {
		k.kit_base[i] = clamp_float(k.kit_base[i], 0.50f, 1.20f);
		k.corridor_none_mult[i] = clamp_float(k.corridor_none_mult[i], 1.00f, 5.00f);
		k.caster_keep_mult[i] = clamp_float(k.caster_keep_mult[i], 0.0f, 1.00f);
	}
	/* cl/mk ancora: forzato a 1.00 dopo clamp soft */
	k.kit_base[static_cast<int>(ProcSoloKit::ClMk)] = 1.00f;
	k.corridor_none_mult[static_cast<int>(ProcSoloKit::ClMk)] = 1.00f;
	k.caster_keep_mult[static_cast<int>(ProcSoloKit::ClMk)] = 1.00f;
	k.beholder_mult_low = clamp_float(k.beholder_mult_low, 0.80f, 1.40f);
	k.beholder_mult_high = clamp_float(k.beholder_mult_high, 0.70f, 1.20f);
	k.toughness_min = clamp_float(k.toughness_min, 0.50f, 1.00f);
	k.toughness_max = clamp_float(k.toughness_max, 0.80f, 1.00f);
	if(k.toughness_max < k.toughness_min) {
		k.toughness_max = k.toughness_min;
	}
}

void sanitize_hireling(ProcHirelingConfig& h) {
	h.frag_num = clamp_int(h.frag_num, 1, 100);
	h.frag_den = clamp_int(h.frag_den, 1, 100);
	h.gold_per_level = clamp_int(h.gold_per_level, 0, 100000);
	if(h.class_mask == 0UL) {
		h.class_mask = PROCAREA_HIRELING_ALL_PC_CLASSES;
	}
}

using KeyMap = std::unordered_map<std::string, std::string>;

void put_int(KeyMap& m, const std::string& k, int v) {
	m[k] = std::to_string(v);
}

void put_float(KeyMap& m, const std::string& k, float v) {
	std::ostringstream os;
	os << std::fixed << std::setprecision(4) << static_cast<double>(v); /* come "%.4f" */
	m[k] = os.str();
}

void export_density(KeyMap& m) {
	put_float(m, "bias", g_density.bias);
	put_int(m, "rooms_min_lo", g_density.rooms_min_lo);
	put_int(m, "rooms_min_hi", g_density.rooms_min_hi);
	put_int(m, "rooms_max_lo", g_density.rooms_max_lo);
	put_int(m, "rooms_max_hi", g_density.rooms_max_hi);
	put_int(m, "corr_lo", g_density.corr_lo);
	put_int(m, "corr_hi", g_density.corr_hi);
	put_int(m, "tes_lo", g_density.tes_lo);
	put_int(m, "tes_hi", g_density.tes_hi);
	put_int(m, "adds_lo", g_density.adds_lo);
	put_int(m, "adds_hi", g_density.adds_hi);
	put_int(m, "depth_lo", g_density.depth_lo);
	put_int(m, "depth_hi", g_density.depth_hi);
	put_int(m, "br_lo", g_density.br_lo);
	put_int(m, "br_hi", g_density.br_hi);
	put_int(m, "bc_lo", g_density.bc_lo);
	put_int(m, "bc_hi", g_density.bc_hi);
	put_int(m, "sec_corr", g_density.sec_corr);
	put_int(m, "sec_tre", g_density.sec_tre);
	put_int(m, "sec_trap", g_density.sec_trap);
	put_int(m, "solo_rooms_pct", g_density.solo_rooms_pct);
	put_int(m, "solo_rooms_min_floor", g_density.solo_rooms_min_floor);
	put_int(m, "solo_rooms_max_floor", g_density.solo_rooms_max_floor);
	put_int(m, "solo_branches_delta", g_density.solo_branches_delta);
	put_int(m, "solo_branch_chance_delta", g_density.solo_branch_chance_delta);
	put_int(m, "solo_branch_chance_floor", g_density.solo_branch_chance_floor);
	put_int(m, "solo_corr_pct", g_density.solo_corr_pct);
	put_int(m, "solo_corr_floor", g_density.solo_corr_floor);
	put_int(m, "solo_tes_delta", g_density.solo_tes_delta);
	put_int(m, "solo_tes_floor", g_density.solo_tes_floor);
	put_int(m, "solo_adds_delta", g_density.solo_adds_delta);
	put_int(m, "solo_depth_delta", g_density.solo_depth_delta);
	put_int(m, "solo_depth_floor", g_density.solo_depth_floor);
}

void export_rewards(KeyMap& m) {
	for(int i = 0; i < PROCAREA_FATIGUE_TIER_COUNT; ++i) {
		put_int(m, "gear_base_" + std::to_string(i), g_rewards.fatigue_gear_base[i]);
		put_int(m, "gear_decay_" + std::to_string(i), g_rewards.fatigue_gear_decay[i]);
		put_int(m, "gold_pct_" + std::to_string(i), g_rewards.fatigue_gold_pct[i]);
	}
	static const char* const kFragKind[] = { "corr", "tes", "add", "trap", "boss" };
	for(int i = 0; i < 5; ++i) {
		put_int(m, std::string("frag_drop_") + kFragKind[i], g_rewards.frag_drop_pct[i]);
		put_int(m, std::string("frag_qty_") + kFragKind[i], g_rewards.frag_qty_mult[i]);
	}
	put_float(m, "frag_qty_bias", g_rewards.frag_qty_bias);
	put_int(m, "frag_per_rune", g_rewards.fragments_per_rune);
	for(int i = 0; i < PROCAREA_CRYSTAL_COUNT; ++i) {
		const std::string p = std::string("crystal_") + kCrystalNames[i] + "_";
		put_float(m, p + "mob", g_rewards.crystal[i].mob_mult);
		put_float(m, p + "frag", g_rewards.crystal[i].frag_mult);
		put_int(m, p + "drop_corr", g_rewards.crystal[i].frag_drop_corridor_pct);
		put_int(m, p + "drop_tes", g_rewards.crystal[i].frag_drop_treasure_pct);
		put_float(m, p + "xp", g_rewards.crystal[i].xp_mult);
		put_float(m, p + "gold", g_rewards.crystal[i].gold_mult);
		put_int(m, p + "band_down", g_rewards.crystal[i].band_down_pct);
		put_int(m, p + "band_up", g_rewards.crystal[i].band_up_pct);
		put_int(m, p + "dispel", g_rewards.crystal[i].dispel_pct);
	}
}

void export_levels(KeyMap& m) {
	for(int i = 0; i < PROCAREA_TEMPLATE_BANDS; ++i) {
		put_int(m, "fascia_" + std::to_string(i), g_levels.fascia[i]);
	}
	put_int(m, "boss_bonus", g_levels.boss_bonus);
	put_int(m, "trap_bonus_lo", g_levels.trap_bonus_lo);
	put_int(m, "trap_bonus_hi", g_levels.trap_bonus_hi);
}

void export_solo_kit(KeyMap& m) {
	for(int i = 0; i < PROCAREA_SOLO_KIT_COUNT; ++i) {
		const std::string name = kSoloKitKeyNames[i];
		put_float(m, "base_" + name, g_solo_kit.kit_base[i]);
		put_float(m, "none_" + name, g_solo_kit.corridor_none_mult[i]);
		put_float(m, "caster_" + name, g_solo_kit.caster_keep_mult[i]);
	}
	put_float(m, "beholder_low", g_solo_kit.beholder_mult_low);
	put_float(m, "beholder_high", g_solo_kit.beholder_mult_high);
	put_float(m, "toughness_min", g_solo_kit.toughness_min);
	put_float(m, "toughness_max", g_solo_kit.toughness_max);
}

[[nodiscard]] unsigned long hireling_class_bit_from_token(std::string_view tok) {
	if(tok == "mu" || tok == "mage" || tok == "magic" || tok == "magicuser") {
		return CLASS_MAGIC_USER;
	}
	if(tok == "sorc" || tok == "sorcerer") {
		return CLASS_SORCERER;
	}
	if(tok == "psi" || tok == "psionicist") {
		return CLASS_PSI;
	}
	if(tok == "druid" || tok == "dr") {
		return CLASS_DRUID;
	}
	if(tok == "cleric" || tok == "cl") {
		return CLASS_CLERIC;
	}
	if(tok == "wa" || tok == "warrior") {
		return CLASS_WARRIOR;
	}
	if(tok == "th" || tok == "thief") {
		return CLASS_THIEF;
	}
	if(tok == "mk" || tok == "monk") {
		return CLASS_MONK;
	}
	if(tok == "ba" || tok == "barb" || tok == "barbarian") {
		return CLASS_BARBARIAN;
	}
	if(tok == "pa" || tok == "paladin") {
		return CLASS_PALADIN;
	}
	if(tok == "ra" || tok == "ranger") {
		return CLASS_RANGER;
	}
	return 0UL;
}

[[nodiscard]] std::string hireling_class_mask_to_string(unsigned long mask) {
	struct Tok {
		unsigned long bit;
		const char* name;
	};
	static constexpr Tok kToks[] = {
		{ CLASS_MAGIC_USER, "mu" }, { CLASS_SORCERER, "sorc" }, { CLASS_PSI, "psi" },
		{ CLASS_DRUID, "druid" },   { CLASS_CLERIC, "cleric" }, { CLASS_WARRIOR, "wa" },
		{ CLASS_THIEF, "th" },      { CLASS_MONK, "mk" },       { CLASS_BARBARIAN, "ba" },
		{ CLASS_PALADIN, "pa" },    { CLASS_RANGER, "ra" },
	};
	std::string out;
	for(const Tok& t : kToks) {
		if((mask & t.bit) == 0UL) {
			continue;
		}
		if(!out.empty()) {
			out += ',';
		}
		out += t.name;
	}
	return out.empty() ? "none" : out;
}

[[nodiscard]] bool hireling_parse_class_mask(const std::string& s, unsigned long& out) {
	if(s == "default" || s == "all" || s == "tutte") {
		out = PROCAREA_HIRELING_ALL_PC_CLASSES;
		return true;
	}
	if(s == "casters") {
		out = CLASS_MAGIC_USER | CLASS_SORCERER | CLASS_PSI | CLASS_DRUID | CLASS_CLERIC;
		return true;
	}
	unsigned long mask = 0UL;
	std::string token;
	for(char c : s) {
		if(c == ',' || c == '|' || c == ' ' || c == '+') {
			if(!token.empty()) {
				for(char& ch : token) {
					ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
				}
				const unsigned long bit = hireling_class_bit_from_token(token);
				if(bit == 0UL) {
					return false;
				}
				mask |= bit;
				token.clear();
			}
			continue;
		}
		token.push_back(c);
	}
	if(!token.empty()) {
		for(char& ch : token) {
			ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
		}
		const unsigned long bit = hireling_class_bit_from_token(token);
		if(bit == 0UL) {
			return false;
		}
		mask |= bit;
	}
	if(mask == 0UL) {
		return false;
	}
	out = mask;
	return true;
}

void export_hireling(KeyMap& m) {
	put_int(m, "enabled", g_hireling.enabled ? 1 : 0);
	put_int(m, "rebuy", g_hireling.rebuy ? 1 : 0);
	put_int(m, "allow_multi", g_hireling.allow_multi ? 1 : 0);
	m["classes"] = hireling_class_mask_to_string(g_hireling.class_mask);
	put_int(m, "frag_num", g_hireling.frag_num);
	put_int(m, "frag_den", g_hireling.frag_den);
	put_int(m, "gold_per_level", g_hireling.gold_per_level);
}

[[nodiscard]] bool parse_int_val(const std::string& s, int& out) {
	/* configure: punti migliaia, k/m, segno (stesso contratto di parse_amount). */
	return configure_parse_int(s, out);
}

[[nodiscard]] bool parse_float_val(const std::string& s, float& out) {
	/* Come strtof: spazi iniziali e '+' ammessi, tutta la stringa numerica. */
	std::string_view v = s;
	while(!v.empty() && std::isspace(static_cast<unsigned char>(v.front()))) {
		v.remove_prefix(1);
	}
	if(!v.empty() && v.front() == '+') {
		v.remove_prefix(1);
	}
	float f = 0.0f;
	const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), f);
	if(v.empty() || ec != std::errc() || ptr != v.data() + v.size() || !std::isfinite(f)) {
		return false; /* from_chars accetta anche "nan" e "inf" */
	}
	out = f;
	return true;
}

[[nodiscard]] bool parse_configure_number(const std::string& s) {
	int iv = 0;
	float fv = 0.0f;
	return parse_int_val(s, iv) || parse_float_val(s, fv);
}

void apply_density_key(std::string_view key_in, const std::string& val) {
	const std::string key = ascii_lower(key_in);
	int iv = 0;
	float fv = 0.0f;
	if(key == "bias" && parse_float_val(val, fv)) {
		g_density.bias = fv;
	} else if(key == "rooms_min_lo" && parse_int_val(val, iv)) {
		g_density.rooms_min_lo = iv;
	} else if(key == "rooms_min_hi" && parse_int_val(val, iv)) {
		g_density.rooms_min_hi = iv;
	} else if(key == "rooms_max_lo" && parse_int_val(val, iv)) {
		g_density.rooms_max_lo = iv;
	} else if(key == "rooms_max_hi" && parse_int_val(val, iv)) {
		g_density.rooms_max_hi = iv;
	} else if(key == "corr_lo" && parse_int_val(val, iv)) {
		g_density.corr_lo = iv;
	} else if(key == "corr_hi" && parse_int_val(val, iv)) {
		g_density.corr_hi = iv;
	} else if(key == "tes_lo" && parse_int_val(val, iv)) {
		g_density.tes_lo = iv;
	} else if(key == "tes_hi" && parse_int_val(val, iv)) {
		g_density.tes_hi = iv;
	} else if(key == "adds_lo" && parse_int_val(val, iv)) {
		g_density.adds_lo = iv;
	} else if(key == "adds_hi" && parse_int_val(val, iv)) {
		g_density.adds_hi = iv;
	} else if(key == "depth_lo" && parse_int_val(val, iv)) {
		g_density.depth_lo = iv;
	} else if(key == "depth_hi" && parse_int_val(val, iv)) {
		g_density.depth_hi = iv;
	} else if(key == "br_lo" && parse_int_val(val, iv)) {
		g_density.br_lo = iv;
	} else if(key == "br_hi" && parse_int_val(val, iv)) {
		g_density.br_hi = iv;
	} else if(key == "bc_lo" && parse_int_val(val, iv)) {
		g_density.bc_lo = iv;
	} else if(key == "bc_hi" && parse_int_val(val, iv)) {
		g_density.bc_hi = iv;
	} else if(key == "sec_corr" && parse_int_val(val, iv)) {
		g_density.sec_corr = iv;
	} else if(key == "sec_tre" && parse_int_val(val, iv)) {
		g_density.sec_tre = iv;
	} else if(key == "sec_trap" && parse_int_val(val, iv)) {
		g_density.sec_trap = iv;
	} else if(key == "solo_rooms_pct" && parse_int_val(val, iv)) {
		g_density.solo_rooms_pct = iv;
	} else if(key == "solo_rooms_min_floor" && parse_int_val(val, iv)) {
		g_density.solo_rooms_min_floor = iv;
	} else if(key == "solo_rooms_max_floor" && parse_int_val(val, iv)) {
		g_density.solo_rooms_max_floor = iv;
	} else if(key == "solo_branches_delta" && parse_int_val(val, iv)) {
		g_density.solo_branches_delta = iv;
	} else if(key == "solo_branch_chance_delta" && parse_int_val(val, iv)) {
		g_density.solo_branch_chance_delta = iv;
	} else if(key == "solo_branch_chance_floor" && parse_int_val(val, iv)) {
		g_density.solo_branch_chance_floor = iv;
	} else if(key == "solo_corr_pct" && parse_int_val(val, iv)) {
		g_density.solo_corr_pct = iv;
	} else if(key == "solo_corr_floor" && parse_int_val(val, iv)) {
		g_density.solo_corr_floor = iv;
	} else if(key == "solo_tes_delta" && parse_int_val(val, iv)) {
		g_density.solo_tes_delta = iv;
	} else if(key == "solo_tes_floor" && parse_int_val(val, iv)) {
		g_density.solo_tes_floor = iv;
	} else if(key == "solo_adds_delta" && parse_int_val(val, iv)) {
		g_density.solo_adds_delta = iv;
	} else if(key == "solo_depth_delta" && parse_int_val(val, iv)) {
		g_density.solo_depth_delta = iv;
	} else if(key == "solo_depth_floor" && parse_int_val(val, iv)) {
		g_density.solo_depth_floor = iv;
	}
}

void apply_rewards_key(std::string_view key_in, const std::string& val) {
	const std::string key = ascii_lower(key_in);
	int iv = 0;
	float fv = 0.0f;
	if(key.rfind("gear_base_", 0) == 0 && parse_int_val(val, iv)) {
		const int idx = key_index(key, 10); /* "gear_base_" */
		if(idx >= 0 && idx < PROCAREA_FATIGUE_TIER_COUNT) {
			g_rewards.fatigue_gear_base[idx] = iv;
		}
	} else if(key.rfind("gear_decay_", 0) == 0 && parse_int_val(val, iv)) {
		const int idx = key_index(key, 11); /* "gear_decay_" */
		if(idx >= 0 && idx < PROCAREA_FATIGUE_TIER_COUNT) {
			g_rewards.fatigue_gear_decay[idx] = iv;
		}
	} else if(key.rfind("gold_pct_", 0) == 0 && parse_int_val(val, iv)) {
		const int idx = key_index(key, 9); /* "gold_pct_" */
		if(idx >= 0 && idx < PROCAREA_FATIGUE_TIER_COUNT) {
			g_rewards.fatigue_gold_pct[idx] = iv;
		}
	} else if(key == "frag_drop_corr" && parse_int_val(val, iv)) {
		g_rewards.frag_drop_pct[0] = iv;
	} else if(key == "frag_drop_tes" && parse_int_val(val, iv)) {
		g_rewards.frag_drop_pct[1] = iv;
	} else if(key == "frag_drop_add" && parse_int_val(val, iv)) {
		g_rewards.frag_drop_pct[2] = iv;
	} else if(key == "frag_drop_trap" && parse_int_val(val, iv)) {
		g_rewards.frag_drop_pct[3] = iv;
	} else if(key == "frag_drop_boss" && parse_int_val(val, iv)) {
		g_rewards.frag_drop_pct[4] = iv;
	} else if(key == "frag_qty_corr" && parse_int_val(val, iv)) {
		g_rewards.frag_qty_mult[0] = iv;
	} else if(key == "frag_qty_tes" && parse_int_val(val, iv)) {
		g_rewards.frag_qty_mult[1] = iv;
	} else if(key == "frag_qty_add" && parse_int_val(val, iv)) {
		g_rewards.frag_qty_mult[2] = iv;
	} else if(key == "frag_qty_trap" && parse_int_val(val, iv)) {
		g_rewards.frag_qty_mult[3] = iv;
	} else if(key == "frag_qty_boss" && parse_int_val(val, iv)) {
		g_rewards.frag_qty_mult[4] = iv;
	} else if(key == "frag_qty_bias" && parse_float_val(val, fv)) {
		g_rewards.frag_qty_bias = fv;
	} else if(key == "frag_per_rune" && parse_int_val(val, iv)) {
		g_rewards.fragments_per_rune = iv;
	} else {
		for(int i = 0; i < PROCAREA_CRYSTAL_COUNT; ++i) {
			const std::string p = std::string("crystal_") + kCrystalNames[i] + "_";
			if(key == p + "mob" && parse_float_val(val, fv)) {
				g_rewards.crystal[i].mob_mult = fv;
			} else if(key == p + "frag" && parse_float_val(val, fv)) {
				g_rewards.crystal[i].frag_mult = fv;
			} else if(key == p + "drop_corr" && parse_int_val(val, iv)) {
				g_rewards.crystal[i].frag_drop_corridor_pct = iv;
			} else if(key == p + "drop_tes" && parse_int_val(val, iv)) {
				g_rewards.crystal[i].frag_drop_treasure_pct = iv;
			} else if(key == p + "xp" && parse_float_val(val, fv)) {
				g_rewards.crystal[i].xp_mult = fv;
			} else if(key == p + "gold" && parse_float_val(val, fv)) {
				g_rewards.crystal[i].gold_mult = fv;
			} else if(key == p + "band_down" && parse_int_val(val, iv)) {
				g_rewards.crystal[i].band_down_pct = iv;
			} else if(key == p + "band_up" && parse_int_val(val, iv)) {
				g_rewards.crystal[i].band_up_pct = iv;
			} else if(key == p + "dispel" && parse_int_val(val, iv)) {
				g_rewards.crystal[i].dispel_pct = iv;
			}
		}
	}
}

void apply_levels_key(std::string_view key_in, const std::string& val) {
	const std::string key = ascii_lower(key_in);
	int iv = 0;
	if(!parse_int_val(val, iv)) {
		return;
	}
	if(key.rfind("fascia_", 0) == 0) {
		const int idx = key_index(key, 7); /* "fascia_" */
		if(idx >= 0 && idx < PROCAREA_TEMPLATE_BANDS) {
			g_levels.fascia[idx] = iv;
		}
	} else if(key == "boss_bonus") {
		g_levels.boss_bonus = iv;
	} else if(key == "trap_bonus_lo") {
		g_levels.trap_bonus_lo = iv;
	} else if(key == "trap_bonus_hi") {
		g_levels.trap_bonus_hi = iv;
	}
}

[[nodiscard]] int solo_kit_index_from_suffix(std::string_view suffix) {
	for(int i = 0; i < PROCAREA_SOLO_KIT_COUNT; ++i) {
		if(suffix == kSoloKitKeyNames[i]) {
			return i;
		}
	}
	return -1;
}

void apply_solo_kit_key(std::string_view key_in, const std::string& val) {
	const std::string key = ascii_lower(key_in);
	float fv = 0.0f;
	if(!parse_float_val(val, fv)) {
		return;
	}
	if(key == "beholder_low") {
		g_solo_kit.beholder_mult_low = fv;
		return;
	}
	if(key == "beholder_high") {
		g_solo_kit.beholder_mult_high = fv;
		return;
	}
	if(key == "toughness_min") {
		g_solo_kit.toughness_min = fv;
		return;
	}
	if(key == "toughness_max") {
		g_solo_kit.toughness_max = fv;
		return;
	}
	if(key.rfind("base_", 0) == 0) {
		const int idx = solo_kit_index_from_suffix(key.substr(5));
		if(idx >= 0) {
			g_solo_kit.kit_base[idx] = fv;
		}
		return;
	}
	if(key.rfind("none_", 0) == 0) {
		const int idx = solo_kit_index_from_suffix(key.substr(5));
		if(idx >= 0) {
			g_solo_kit.corridor_none_mult[idx] = fv;
		}
		return;
	}
	if(key.rfind("caster_", 0) == 0) {
		const int idx = solo_kit_index_from_suffix(key.substr(7));
		if(idx >= 0) {
			g_solo_kit.caster_keep_mult[idx] = fv;
		}
	}
}

void apply_hireling_key(std::string_view key_in, const std::string& val) {
	const std::string key = ascii_lower(key_in);
	if(key == "classes") {
		unsigned long mask = 0UL;
		if(hireling_parse_class_mask(val, mask)) {
			g_hireling.class_mask = mask;
		}
		return;
	}
	int iv = 0;
	if(!parse_int_val(val, iv)) {
		return;
	}
	if(key == "enabled") {
		g_hireling.enabled = iv != 0;
	} else if(key == "rebuy") {
		g_hireling.rebuy = iv != 0;
	} else if(key == "allow_multi") {
		g_hireling.allow_multi = iv != 0;
	} else if(key == "frag_num") {
		g_hireling.frag_num = iv;
	} else if(key == "frag_den") {
		g_hireling.frag_den = iv;
	} else if(key == "gold_per_level") {
		g_hireling.gold_per_level = iv;
	}
}

#if USE_MYSQL
void load_from_db() {
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return;
	}
	try {
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		int loaded = 0;
		for(const auto& row : db->query<procarea_balance>()) {
			const std::string& key = row.conf_key;
			const std::string& val = row.conf_value;
			if(key.rfind("d_", 0) == 0) {
				apply_density_key(key.substr(2), val);
				++loaded;
			} else if(key.rfind("r_", 0) == 0) {
				apply_rewards_key(key.substr(2), val);
				++loaded;
			} else if(key.rfind("l_", 0) == 0) {
				apply_levels_key(key.substr(2), val);
				++loaded;
			} else if(key.rfind("k_", 0) == 0) {
				apply_solo_kit_key(key.substr(2), val);
				++loaded;
			} else if(key.rfind("h_", 0) == 0) {
				apply_hireling_key(key.substr(2), val);
				++loaded;
			}
		}
		t.commit();
		sanitize_density(g_density);
		sanitize_rewards(g_rewards);
		sanitize_levels(g_levels);
		sanitize_solo_kit(g_solo_kit);
		sanitize_hireling(g_hireling);
		if(loaded > 0) {
			mudlog(LOG_CHECK, "procarea_balance: loaded %d keys from DB", loaded);
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "procarea_balance load: %s", e.what());
	}
}

void save_map_to_db(const KeyMap& density_map, const KeyMap& rewards_map,
					const KeyMap& levels_map, const KeyMap& kit_map,
					const KeyMap& hireling_map) {
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return;
	}
	try {
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		db->erase_query<procarea_balance>(odb::query<procarea_balance>(true));
		const boost::posix_time::ptime now = boost::posix_time::second_clock::universal_time();
		auto persist_map = [&](const char* prefix, const KeyMap& map) {
			for(const auto& kv : map) {
				procarea_balance row;
				row.conf_key = std::string(prefix) + kv.first;
				row.conf_value = kv.second;
				row.updated_at = now;
				db->persist(row);
			}
		};
		persist_map("d_", density_map);
		persist_map("r_", rewards_map);
		persist_map("l_", levels_map);
		persist_map("k_", kit_map);
		persist_map("h_", hireling_map);
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "procarea_balance save: %s", e.what());
	}
}
#endif

[[nodiscard]] std::string cfg_range_iv(int lo, int hi) {
	return cfg_v(std::to_string(lo) + ".." + std::to_string(hi));
}

void dump_density(char_data* ch) {
	const ProcDensityConfig& d = g_density;
	std::ostringstream bias_s;
	bias_s << std::fixed << std::setprecision(4) << static_cast<double>(d.bias);
	std::ostringstream os;
	os << "$c0014=== Densita' Dimensione (MID runtime) ===$c0007\n\r"
	   << "Vale solo per le $c0010prossime$c0007 istanze (gruppo e solitaria).\n\r"
	   << cfg_kv("bias", bias_s.str()) << "\n\r"
	   << cfg_k("rooms_min") << " " << cfg_range_iv(d.rooms_min_lo, d.rooms_min_hi)
	   << cfg_sep << cfg_k("rooms_max") << " "
	   << cfg_range_iv(d.rooms_max_lo, d.rooms_max_hi) << "\n\r"
	   << cfg_k("corr") << " " << cfg_range_iv(d.corr_lo, d.corr_hi) << cfg_sep
	   << cfg_k("tes") << " " << cfg_range_iv(d.tes_lo, d.tes_hi) << cfg_sep
	   << cfg_k("adds") << " " << cfg_range_iv(d.adds_lo, d.adds_hi) << "\n\r"
	   << cfg_k("depth") << " " << cfg_range_iv(d.depth_lo, d.depth_hi) << cfg_sep
	   << cfg_k("branches") << " " << cfg_range_iv(d.br_lo, d.br_hi) << cfg_sep
	   << cfg_k("branch_chance") << " " << cfg_range_iv(d.bc_lo, d.bc_hi) << "\n\r"
	   << cfg_kv("sec_corr", d.sec_corr) << cfg_sep << cfg_kv("sec_tre", d.sec_tre)
	   << cfg_sep << cfg_kv("sec_trap", d.sec_trap) << "\n\r"
	   << "solo: " << cfg_kv("rooms_pct", d.solo_rooms_pct) << cfg_sep << cfg_k("floors")
	   << " "
	   << cfg_v(std::to_string(d.solo_rooms_min_floor) + "/" +
				std::to_string(d.solo_rooms_max_floor))
	   << cfg_sep << cfg_kv("br_delta", d.solo_branches_delta) << cfg_sep
	   << cfg_k("bc_delta/floor") << "="
	   << cfg_v(std::to_string(d.solo_branch_chance_delta) + "/" +
				std::to_string(d.solo_branch_chance_floor))
	   << "\n\r"
	   << "solo: " << cfg_k("corr_pct/floor") << "="
	   << cfg_v(std::to_string(d.solo_corr_pct) + "/" + std::to_string(d.solo_corr_floor))
	   << cfg_sep << cfg_k("tes_delta/floor") << "="
	   << cfg_v(std::to_string(d.solo_tes_delta) + "/" + std::to_string(d.solo_tes_floor))
	   << cfg_sep << cfg_kv("adds_delta", d.solo_adds_delta) << cfg_sep
	   << cfg_k("depth_delta/floor") << "="
	   << cfg_v(std::to_string(d.solo_depth_delta) + "/" +
				std::to_string(d.solo_depth_floor))
	   << "\n\r"
	   << "Uso: $c0014configure dimensione densita set <chiave> <val>$c0007 | "
		  "$c0014bias <n>$c0007 | $c0014reset$c0007\n\r";
	send_to_char(os.str().c_str(), ch);
}

void dump_rewards(char_data* ch) {
	const ProcRewardsConfig& r = g_rewards;
	std::ostringstream os;
	os << "$c0014=== Premi Dimensione (runtime) ===$c0007\n\r"
	   << "Vale per loot/frammenti delle $c0010prossime$c0007 uccisioni/istanze.\n\r"
	   << cfg_k("fatigue gear_base") << ":";
	for(int i = 0; i < PROCAREA_FATIGUE_TIER_COUNT; ++i) {
		os << " " << cfg_kv("t" + std::to_string(i), r.fatigue_gear_base[i]);
	}
	os << "\n\r" << cfg_k("fatigue gear_decay") << ":";
	for(int i = 0; i < PROCAREA_FATIGUE_TIER_COUNT; ++i) {
		os << " " << cfg_kv("t" + std::to_string(i), r.fatigue_gear_decay[i]);
	}
	os << "\n\r" << cfg_k("fatigue gold_pct") << ":";
	for(int i = 0; i < PROCAREA_FATIGUE_TIER_COUNT; ++i) {
		os << " " << cfg_kv("t" + std::to_string(i), r.fatigue_gold_pct[i]);
	}
	{
		std::ostringstream drop;
		drop << r.frag_drop_pct[0] << "/" << r.frag_drop_pct[1] << "/" << r.frag_drop_pct[2]
			 << "/" << r.frag_drop_pct[3] << "/" << r.frag_drop_pct[4];
		std::ostringstream qty;
		qty << r.frag_qty_mult[0] << "/" << r.frag_qty_mult[1] << "/" << r.frag_qty_mult[2]
			<< "/" << r.frag_qty_mult[3] << "/" << r.frag_qty_mult[4];
		std::ostringstream bias;
		bias << r.frag_qty_bias;
		os << "\n\r" << cfg_kv("frag_drop corr/tes/add/trap/boss", drop.str()) << "\n\r"
		   << cfg_kv("frag_qty  corr/tes/add/trap/boss", qty.str()) << "\n\r"
		   << cfg_kv("frag_qty_bias", bias.str()) << cfg_sep
		   << cfg_kv("frag_per_rune", r.fragments_per_rune) << "\n\r";
	}
	for(int i = 0; i < PROCAREA_CRYSTAL_COUNT; ++i) {
		std::ostringstream line;
		line << "mob x" << r.crystal[i].mob_mult << " frag x" << r.crystal[i].frag_mult
			 << " drop " << r.crystal[i].frag_drop_corridor_pct << "/"
			 << r.crystal[i].frag_drop_treasure_pct << " xp x" << r.crystal[i].xp_mult
			 << " oro x" << r.crystal[i].gold_mult << " fascia -"
			 << r.crystal[i].band_down_pct << "% +" << r.crystal[i].band_up_pct
			 << "% dispel +" << r.crystal[i].dispel_pct << "%";
		os << cfg_k(std::string("crystal_") + kCrystalNames[i]) << ": " << cfg_v(line.str())
		   << "\n\r";
	}
	os << "Uso: $c0014configure dimensione premi set <chiave> <val>$c0007 | $c0014reset$c0007\n\r"
	   << "Chiavi: gear_base_N, gear_decay_N, gold_pct_N, frag_drop_*, frag_qty_*, "
		  "frag_qty_bias, frag_per_rune, crystal_<colore>_mob/frag/drop_corr/drop_tes/xp/gold/band_down/band_up/dispel\n\r";
	send_to_char(os.str().c_str(), ch);
}

void densita_help(char_data* ch) {
	send_to_char(
		"$c0014configure dimensione densita$c0007 - mostra config\n\r"
		"$c0014configure dimensione densita bias <0.5-1.5>$c0007 - moltiplicatore globale\n\r"
		"$c0014configure dimensione densita set <chiave> <val>$c0007 - ritocca un parametro\n\r"
		"$c0014configure dimensione densita reset$c0007 - torna al profilo MID di default\n\r"
		"Valori interi: cifre, punti migliaia o k/m; bias e' float.\n\r"
		"Chiavi: rooms_min_lo/hi, rooms_max_lo/hi, corr_lo/hi, tes_lo/hi, adds_lo/hi,\n\r"
		"depth_lo/hi, br_lo/hi, bc_lo/hi, sec_corr/tre/trap, solo_*\n\r"
		"Effetto: solo istanze $c0010nuove$c0007 (gruppo e touch-fontana).\n\r"
		"Esempi: $c0014wizhelp dimensione densita esempi$c0007\n\r",
		ch);
}

void premi_help(char_data* ch) {
	send_to_char(
		"$c0014configure dimensione premi$c0007 - mostra config premi numerici\n\r"
		"$c0014configure dimensione premi set <chiave> <val>$c0007\n\r"
		"Valori interi: cifre, punti migliaia o k/m; moltiplicatori float.\n\r"
		"$c0014configure dimensione premi reset$c0007 - default\n\r"
		"No editor oggetti: solo %, moltiplicatori, conversione frammenti.\n\r"
		"Cristalli: crystal_<verde|blu|rosso|arancione|fucsia>_<mob|frag|drop_corr|drop_tes|"
		"xp|gold|band_down|band_up|dispel> (vedi: $c0014wizhelp dimensione cristalli$c0007)\n\r"
		"\n\r"
		"$c0010Edit loot procarea (staff):$c0007\n\r"
		"  1) osave <obj> db procarea   (subito dopo il drop, con bonus rolled)\n\r"
		"  2) oedit <obj>\n\r"
		"  3) osave <obj> db            (update MySQL)\n\r"
		"  4) personalize <obj> <pg>\n\r"
		"  Non usare osave <obj> 651xx su file (prototipo condiviso).\n\r"
		"Esempi: $c0014wizhelp dimensione premi esempi$c0007\n\r",
		ch);
}

void dump_levels(char_data* ch) {
	const ProcLevelConfig& L = g_levels;
	std::ostringstream os;
	os << "$c0014=== Livelli Dimensione (runtime, default B1.5) ===$c0007\n\r"
	   << "Vale per i mob delle $c0010prossime$c0007 istanze.\n\r"
	   << "normale = (group_max_level - 1) + fascia[band]; trap +lo..hi; boss +bonus.\n\r"
	   << cfg_k("fascia bande 0..19") << ":";
	for(int i = 0; i < PROCAREA_TEMPLATE_BANDS; ++i) {
		os << " " << cfg_v(static_cast<long long>(L.fascia[i]));
	}
	os << "\n\r" << cfg_kv("boss_bonus", L.boss_bonus) << cfg_sep << cfg_k("trap_bonus")
	   << "=" << cfg_range_iv(L.trap_bonus_lo, L.trap_bonus_hi) << "\n\r"
	   << "Esempio PG 51 (normali):";
	for(int band = 0; band < PROCAREA_TEMPLATE_BANDS; ++band) {
		const int n = (51 - 1) + L.fascia[band];
		os << " " << cfg_kv("b" + std::to_string(band), n);
	}
	os << "\n\rUso: $c0014configure dimensione livelli set <chiave> <val>$c0007 | $c0014reset$c0007\n\r"
	   << "Chiavi: fascia_0..fascia_19, boss_bonus, trap_bonus_lo, trap_bonus_hi\n\r";
	send_to_char(os.str().c_str(), ch);
}

void livelli_help(char_data* ch) {
	send_to_char(
		"$c0014configure dimensione livelli$c0007 - mostra fascia livelli per banda\n\r"
		"$c0014configure dimensione livelli set <chiave> <val>$c0007\n\r"
		"$c0014configure dimensione livelli reset$c0007 - torna ai default su 20 fasce\n\r"
		"Chiavi: fascia_0..fascia_19 (0-8), boss_bonus, trap_bonus_lo/hi\n\r"
		"Effetto: solo istanze $c0010nuove$c0007.\n\r"
		"Esempi: $c0014wizhelp dimensione livelli esempi$c0007\n\r",
		ch);
}

void dump_solo_kit(char_data* ch) {
	const ProcSoloKitConfig& k = g_solo_kit;
	std::ostringstream os;
	std::ostringstream beh;
	beh << k.beholder_mult_low << "/" << k.beholder_mult_high;
	std::ostringstream tough;
	tough << k.toughness_min << ".." << k.toughness_max;
	os << "$c0014=== Kit solitaria Dimensione (runtime) ===$c0007\n\r"
	   << "cl/mk = baseline 1.00 (come oggi). Fascia da eq; kit ritocca durezza/mix.\n\r"
	   << cfg_kv("beholder_low/high", beh.str()) << cfg_sep
	   << cfg_kv("toughness", tough.str()) << "\n\r";
	for(int i = 0; i < PROCAREA_SOLO_KIT_COUNT; ++i) {
		std::ostringstream base;
		base << k.kit_base[i];
		std::ostringstream none;
		none << k.corridor_none_mult[i];
		std::ostringstream caster;
		caster << k.caster_keep_mult[i];
		os << cfg_k(kSoloKitKeyNames[i]) << ": " << cfg_kv("base", base.str()) << cfg_sep
		   << cfg_kv("none", none.str()) << cfg_sep << cfg_kv("caster", caster.str())
		   << "\n\r";
	}
	os << "Uso: $c0014configure dimensione kit set <chiave> <val>$c0007 | $c0014reset$c0007\n\r"
	   << "Chiavi: base_<kit>, none_<kit>, caster_<kit>, beholder_low/high, "
		  "toughness_min/max\n\r"
	   << "Kit: clmk fullhybrid healhybrid supportcaster dpshybrid puremelee "
		  "purehealer beholdercaster othercaster\n\r";
	send_to_char(os.str().c_str(), ch);
}

void kit_help(char_data* ch) {
	send_to_char(
		"$c0014configure dimensione kit$c0007 - mostra bilanciamento kit solitaria\n\r"
		"$c0014configure dimensione kit set <chiave> <val>$c0007\n\r"
		"$c0014configure dimensione kit reset$c0007 - default (cl/mk=1, altri sotto)\n\r"
		"Fascia: dall'eq. Durezza mob: kit_base * beholder (max 1.00).\n\r"
		"none_*: boost % none corridoio. caster_*: quanto tenere mu/psi/dr.\n\r"
		"Effetto: solo istanze $c0010solitarie nuove$c0007.\n\r"
		"Esempi: $c0014wizhelp dimensione kit esempi$c0007\n\r",
		ch);
}

[[nodiscard]] bool handle_levels_wiz(char_data* ch, const char* rest) {
	const auto [arg1, arg2, arg3] = split_wiz_args(rest);

	if(arg1[0] == '\0') {
		dump_levels(ch);
		return true;
	}
	if(iequals(arg1, "help") || iequals(arg1, "?")) {
		livelli_help(ch);
		return true;
	}
	if(iequals(arg1, "reset")) {
		procarea_balance_reset_levels();
		procarea_balance_save();
		send_to_char("Livelli ripristinati a B1.5 e salvati.\n\r", ch);
		mudlog(LOG_CHECK, "procarea_balance: %s reset livelli", GET_NAME(ch));
		return true;
	}
	if(iequals(arg1, "set")) {
		if(arg2[0] == '\0' || arg3[0] == '\0') {
			send_to_char("Uso: configure dimensione livelli set <chiave> <valore>\n\r", ch);
			return true;
		}
		KeyMap probe;
		export_levels(probe);
		const std::string key = ascii_lower(arg2);
		if(probe.find(key) == probe.end()) {
			send_to_char("Chiave livelli sconosciuta. Vedi: configure dimensione livelli help\n\r", ch);
			return true;
		}
		if(!parse_configure_number(arg3)) {
			configure_tell_bad_amount(ch);
			return true;
		}
		apply_levels_key(key, arg3);
		sanitize_levels(g_levels);
		procarea_balance_save();
		std::ostringstream os;
		os << "Impostato " << arg2.data() << "=" << arg3.data()
		   << " (clamp/salvato; prossime istanze).\n\r";
		send_to_char(os.str().c_str(), ch);
		mudlog(LOG_CHECK, "procarea_balance: %s livelli set %s=%s", GET_NAME(ch), arg2.data(),
			   arg3.data());
		return true;
	}
	send_to_char("Sotto-comandi: (vuoto) | help | set | reset\n\r", ch);
	return true;
}

[[nodiscard]] bool handle_density_wiz(char_data* ch, const char* rest) {
	const auto [arg1, arg2, arg3] = split_wiz_args(rest);

	if(arg1[0] == '\0' || iequals(arg1, "help") || iequals(arg1, "?")) {
		if(arg1[0] == '\0') {
			dump_density(ch);
		} else {
			densita_help(ch);
		}
		return true;
	}
	if(iequals(arg1, "reset")) {
		procarea_balance_reset_density();
		procarea_balance_save();
		send_to_char("Densita' ripristinata al profilo MID e salvata.\n\r", ch);
		mudlog(LOG_CHECK, "procarea_balance: %s reset densita", GET_NAME(ch));
		return true;
	}
	if(iequals(arg1, "bias")) {
		float fv = 0.0f;
		if(!parse_float_val(arg2.data(), fv)) {
			send_to_char("Uso: configure dimensione densita bias <0.5-1.5>\n\r", ch);
			return true;
		}
		g_density.bias = fv;
		sanitize_density(g_density);
		procarea_balance_save();
		std::ostringstream os;
		os << "bias=" << g_density.bias << " (salvato; vale dalle prossime istanze).\n\r";
		send_to_char(os.str().c_str(), ch);
		mudlog(LOG_CHECK, "procarea_balance: %s densita bias=%.3f", GET_NAME(ch), g_density.bias);
		return true;
	}
	if(iequals(arg1, "set")) {
		if(arg2[0] == '\0' || arg3[0] == '\0') {
			send_to_char("Uso: configure dimensione densita set <chiave> <valore>\n\r", ch);
			return true;
		}
		KeyMap probe;
		export_density(probe);
		const std::string key = ascii_lower(arg2);
		if(probe.find(key) == probe.end()) {
			send_to_char("Chiave densita' sconosciuta. Vedi: configure dimensione densita help\n\r", ch);
			return true;
		}
		if(!parse_configure_number(arg3)) {
			configure_tell_bad_amount(ch);
			return true;
		}
		apply_density_key(key, arg3);
		sanitize_density(g_density);
		procarea_balance_save();
		std::ostringstream os;
		os << "Impostato " << arg2.data() << "=" << arg3.data()
		   << " (clamp/salvato; prossime istanze).\n\r";
		send_to_char(os.str().c_str(), ch);
		mudlog(LOG_CHECK, "procarea_balance: %s densita set %s=%s", GET_NAME(ch), arg2.data(),
			   arg3.data());
		return true;
	}
	send_to_char("Sotto-comandi: (vuoto) | help | bias | set | reset\n\r", ch);
	return true;
}

[[nodiscard]] bool handle_rewards_wiz(char_data* ch, const char* rest) {
	const auto [arg1, arg2, arg3] = split_wiz_args(rest);

	if(arg1[0] == '\0') {
		dump_rewards(ch);
		return true;
	}
	if(iequals(arg1, "help") || iequals(arg1, "?")) {
		premi_help(ch);
		return true;
	}
	if(iequals(arg1, "reset")) {
		procarea_balance_reset_rewards();
		procarea_balance_save();
		send_to_char("Premi ripristinati ai default e salvati.\n\r", ch);
		mudlog(LOG_CHECK, "procarea_balance: %s reset premi", GET_NAME(ch));
		return true;
	}
	if(iequals(arg1, "set")) {
		if(arg2[0] == '\0' || arg3[0] == '\0') {
			send_to_char("Uso: configure dimensione premi set <chiave> <valore>\n\r", ch);
			return true;
		}
		KeyMap probe;
		export_rewards(probe);
		const std::string key = ascii_lower(arg2);
		if(probe.find(key) == probe.end()) {
			send_to_char("Chiave premi sconosciuta. Vedi: configure dimensione premi help\n\r", ch);
			return true;
		}
		if(!parse_configure_number(arg3)) {
			configure_tell_bad_amount(ch);
			return true;
		}
		apply_rewards_key(key, arg3);
		sanitize_rewards(g_rewards);
		procarea_balance_save();
		std::ostringstream os;
		os << "Impostato " << arg2.data() << "=" << arg3.data()
		   << " (clamp/salvato).\n\r";
		send_to_char(os.str().c_str(), ch);
		mudlog(LOG_CHECK, "procarea_balance: %s premi set %s=%s", GET_NAME(ch), arg2.data(),
			   arg3.data());
		return true;
	}
	send_to_char("Sotto-comandi: (vuoto) | help | set | reset\n\r", ch);
	return true;
}

[[nodiscard]] bool handle_solo_kit_wiz(char_data* ch, const char* rest) {
	const auto [arg1, arg2, arg3] = split_wiz_args(rest);

	if(arg1[0] == '\0') {
		dump_solo_kit(ch);
		return true;
	}
	if(iequals(arg1, "help") || iequals(arg1, "?")) {
		kit_help(ch);
		return true;
	}
	if(iequals(arg1, "reset")) {
		procarea_balance_reset_solo_kit();
		procarea_balance_save();
		send_to_char("Kit solitaria ripristinato ai default e salvato.\n\r", ch);
		mudlog(LOG_CHECK, "procarea_balance: %s reset kit", GET_NAME(ch));
		return true;
	}
	if(iequals(arg1, "set")) {
		if(arg2[0] == '\0' || arg3[0] == '\0') {
			send_to_char("Uso: configure dimensione kit set <chiave> <valore>\n\r", ch);
			return true;
		}
		KeyMap probe;
		export_solo_kit(probe);
		const std::string key = ascii_lower(arg2);
		if(probe.find(key) == probe.end()) {
			send_to_char("Chiave kit sconosciuta. Vedi: configure dimensione kit help\n\r", ch);
			return true;
		}
		if(!parse_configure_number(arg3)) {
			configure_tell_bad_amount(ch);
			return true;
		}
		apply_solo_kit_key(key, arg3);
		sanitize_solo_kit(g_solo_kit);
		procarea_balance_save();
		std::ostringstream os;
		os << "Impostato " << arg2.data() << "=" << arg3.data()
		   << " (clamp/salvato; prossime solitarie).\n\r";
		send_to_char(os.str().c_str(), ch);
		mudlog(LOG_CHECK, "procarea_balance: %s kit set %s=%s", GET_NAME(ch), arg2.data(),
			   arg3.data());
		return true;
	}
	send_to_char("Sotto-comandi: (vuoto) | help | set | reset\n\r", ch);
	return true;
}

void dump_hireling(char_data* ch) {
	const ProcHirelingConfig& h = g_hireling;
	std::ostringstream os;
	os << "$c0014=== Scorta solitaria (assolda) ===$c0007\n\r"
	   << cfg_kv("enabled", h.enabled ? 1 : 0) << cfg_sep
	   << cfg_kv("rebuy", h.rebuy ? 1 : 0) << cfg_sep
	   << cfg_kv("allow_multi", h.allow_multi ? 1 : 0) << "\n\r"
	   << cfg_kv("classes", hireling_class_mask_to_string(h.class_mask)) << "\n\r"
	   << "1o acquisto: solo frammenti=(livello*banda*" << cfg_v(h.frag_num) << ")/"
	   << cfg_v(h.frag_den) << " (0 oro)\n\r"
	   << "2o: solo oro=livello*banda*" << cfg_v(h.gold_per_level) << "\n\r"
	   << "3o: solo oro=(livello*banda*" << cfg_v(h.gold_per_level) << "*3)/2\n\r"
	   << "4o+: solo oro=livello*banda*" << cfg_v(h.gold_per_level) << "*2\n\r"
	   << "banda = fascia effettiva 1-based; se i frammenti non bastano spezza rune a "
	   << cfg_v(procarea_fragments_per_rune()) << " frag/runa, resto ai frammenti\n\r"
	   << "penalita' oggetti tesoro boss: -1 fascia per acquisto, cap -3; frammenti invariati\n\r"
	   << "Uso: $c0014configure dimensione scorta set <chiave> <val>$c0007 | $c0014reset$c0007\n\r";
	send_to_char(os.str().c_str(), ch);
}

void hireling_help(char_data* ch) {
	send_to_char(
		"$c0014configure dimensione scorta$c0007 - mostra config assolda\n\r"
		"$c0014configure dimensione scorta set <chiave> <val>$c0007\n\r"
		"$c0014configure dimensione scorta reset$c0007 - default (on, rebuy, multi, tutte le classi)\n\r"
		"Chiavi: enabled, rebuy, allow_multi, classes, frag_num, frag_den, gold_per_level\n\r"
		"Valori numerici: cifre, punti migliaia o k/m.\n\r"
		"classes: all|tutte|default, casters, oppure mu,sorc,psi,druid,cleric,wa,th,mk,ba,pa,ra\n\r"
		"Costi: 1o solo frammenti; 2o oro=livello*banda*gold_per_level; 3o x1.5; 4o+ x2\n\r"
		"Alias: hireling | assolda\n\r",
		ch);
}

[[nodiscard]] bool handle_hireling_wiz(char_data* ch, const char* rest) {
	const auto [arg1, arg2, arg3] = split_wiz_args(rest);

	if(arg1[0] == '\0') {
		dump_hireling(ch);
		return true;
	}
	if(iequals(arg1, "help") || iequals(arg1, "?")) {
		hireling_help(ch);
		return true;
	}
	if(iequals(arg1, "reset")) {
		procarea_balance_reset_hireling();
		procarea_balance_save();
		send_to_char("Scorta ripristinata ai default e salvata.\n\r", ch);
		mudlog(LOG_CHECK, "procarea_balance: %s reset hireling", GET_NAME(ch));
		return true;
	}
	if(iequals(arg1, "set")) {
		if(arg2[0] == '\0' || arg3[0] == '\0') {
			send_to_char("Uso: configure dimensione scorta set <chiave> <valore>\n\r", ch);
			return true;
		}
		KeyMap probe;
		export_hireling(probe);
		const std::string key = ascii_lower(arg2);
		if(probe.find(key) == probe.end()) {
			send_to_char("Chiave scorta sconosciuta. Vedi: configure dimensione scorta help\n\r", ch);
			return true;
		}
		if(key != "classes" && !parse_configure_number(arg3)) {
			configure_tell_bad_amount(ch);
			return true;
		}
		apply_hireling_key(key, arg3);
		sanitize_hireling(g_hireling);
		procarea_balance_save();
		std::ostringstream os;
		os << "Impostato " << arg2.data() << "=" << arg3.data() << " (salvato).\n\r";
		send_to_char(os.str().c_str(), ch);
		mudlog(LOG_CHECK, "procarea_balance: %s hireling set %s=%s", GET_NAME(ch), arg2.data(),
			   arg3.data());
		return true;
	}
	send_to_char("Sotto-comandi: (vuoto) | help | set | reset\n\r", ch);
	return true;
}

} // namespace

const ProcDensityConfig& procarea_density_config() {
	return g_density;
}

const ProcCrystalBalance& procarea_crystal_balance(int crystal_index) {
	const int idx = (crystal_index < 0 || crystal_index >= PROCAREA_CRYSTAL_COUNT) ? 2 : crystal_index;
	return g_rewards.crystal[idx];
}

const ProcRewardsConfig& procarea_rewards_config() {
	return g_rewards;
}

const ProcLevelConfig& procarea_level_config() {
	return g_levels;
}

const ProcSoloKitConfig& procarea_solo_kit_config() {
	return g_solo_kit;
}

const ProcHirelingConfig& procarea_hireling_config() {
	return g_hireling;
}

ProcDensityConfig& procarea_density_config_mut() {
	return g_density;
}

ProcRewardsConfig& procarea_rewards_config_mut() {
	return g_rewards;
}

ProcLevelConfig& procarea_level_config_mut() {
	return g_levels;
}

ProcSoloKitConfig& procarea_solo_kit_config_mut() {
	return g_solo_kit;
}

ProcHirelingConfig& procarea_hireling_config_mut() {
	return g_hireling;
}

int procarea_fragments_per_rune() {
	return g_rewards.fragments_per_rune;
}

void procarea_balance_reset_density() {
	g_density = ProcDensityConfig{};
	sanitize_density(g_density);
}

void procarea_balance_reset_rewards() {
	g_rewards = ProcRewardsConfig{};
	sanitize_rewards(g_rewards);
}

void procarea_balance_reset_levels() {
	g_levels = ProcLevelConfig{};
	sanitize_levels(g_levels);
}

void procarea_balance_reset_solo_kit() {
	g_solo_kit = ProcSoloKitConfig{};
	sanitize_solo_kit(g_solo_kit);
}

void procarea_balance_reset_hireling() {
	g_hireling = ProcHirelingConfig{};
	sanitize_hireling(g_hireling);
}

void procarea_balance_save() {
	sanitize_density(g_density);
	sanitize_rewards(g_rewards);
	sanitize_levels(g_levels);
	sanitize_solo_kit(g_solo_kit);
	sanitize_hireling(g_hireling);
#if USE_MYSQL
	KeyMap dmap;
	KeyMap rmap;
	KeyMap lmap;
	KeyMap kmap;
	KeyMap hmap;
	export_density(dmap);
	export_rewards(rmap);
	export_levels(lmap);
	export_solo_kit(kmap);
	export_hireling(hmap);
	save_map_to_db(dmap, rmap, lmap, kmap, hmap);
#endif
}

static void migrate_legacy_hireling_defaults() {
	constexpr unsigned long kOldCasterMask =
		CLASS_MAGIC_USER | CLASS_SORCERER | CLASS_PSI | CLASS_DRUID | CLASS_CLERIC;
	if(!g_hireling.rebuy && !g_hireling.allow_multi && g_hireling.class_mask == kOldCasterMask &&
	   g_hireling.gold_per_level == 1000 && g_hireling.frag_num == 1 &&
	   g_hireling.frag_den == 10) {
		procarea_balance_reset_hireling();
		procarea_balance_save();
		mudlog(LOG_CHECK, "procarea_balance: migrated hireling defaults to open solo access");
	}
}

void procarea_balance_boot() {
	procarea_balance_reset_density();
	procarea_balance_reset_rewards();
	procarea_balance_reset_levels();
	procarea_balance_reset_solo_kit();
	procarea_balance_reset_hireling();
#if USE_MYSQL
	load_from_db();
#endif
	migrate_legacy_hireling_defaults();
	mudlog(LOG_CHECK,
		   "procarea_balance: ready (bias=%.2f rooms_max_hi=%d fascia9=%d kit_clmk=%.2f)",
		   g_density.bias, g_density.rooms_max_hi, g_levels.fascia[PROCAREA_TEMPLATE_BANDS - 1],
		   g_solo_kit.kit_base[static_cast<int>(ProcSoloKit::ClMk)]);
	if(g_hireling.enabled) {
		mudlog(LOG_CHECK, "procarea_balance: hireling enabled");
	} else {
		mudlog(LOG_CHECK, "procarea_balance: hireling disabled");
	}
}

bool procarea_try_balance_wiz_command(char_data* ch, const char* subcmd, const char* rest) {
	if(ch == nullptr || subcmd == nullptr) {
		return false;
	}
	if(iequals(subcmd, "densita") || iequals(subcmd, "density")) {
		if(!is_balance_wiz(ch)) {
			send_to_char("Solo gli immortali possono modificare la densita'.\n\r", ch);
			return true;
		}
		return handle_density_wiz(ch, rest);
	}
	if(iequals(subcmd, "premi") || iequals(subcmd, "rewards") ||
	   iequals(subcmd, "loot")) {
		if(!is_balance_wiz(ch)) {
			send_to_char("Solo gli immortali possono modificare i premi.\n\r", ch);
			return true;
		}
		return handle_rewards_wiz(ch, rest);
	}
	if(iequals(subcmd, "livelli") || iequals(subcmd, "levels") ||
	   iequals(subcmd, "level")) {
		if(!is_balance_wiz(ch)) {
			send_to_char("Solo gli immortali possono modificare i livelli.\n\r", ch);
			return true;
		}
		return handle_levels_wiz(ch, rest);
	}
	if(iequals(subcmd, "kit") || iequals(subcmd, "solokit") ||
	   iequals(subcmd, "solo")) {
		if(!is_balance_wiz(ch)) {
			send_to_char("Solo gli immortali possono modificare il kit solitaria.\n\r", ch);
			return true;
		}
		return handle_solo_kit_wiz(ch, rest);
	}
	if(iequals(subcmd, "scorta") || iequals(subcmd, "hireling") ||
	   iequals(subcmd, "assolda")) {
		if(!is_balance_wiz(ch)) {
			send_to_char("Solo gli immortali possono modificare la scorta.\n\r", ch);
			return true;
		}
		return handle_hireling_wiz(ch, rest);
	}
	return false;
}

} // namespace Alarmud
