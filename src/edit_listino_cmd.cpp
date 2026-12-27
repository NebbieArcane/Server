/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/*
 * Comando giocatore "listino": mostra in gioco il listino edit (oggetti ed
 * editpool) letto live da edit_listino / edit_caps, e simula i costi
 * (xp, rune, oro) di un acquisto con le stesse funzioni del portale.
 */
#include "edit_listino.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "constants.hpp"
#include "utils.hpp"
#include "comm.hpp"
#include "edit_caps.hpp"
#include "edit_pool.hpp"
#include "modify.hpp"
#include "multiclass.hpp"
#include "obj_value.hpp"
#include "utility.hpp"
#include <vector>

namespace Alarmud {

namespace {

/* ------------------------------------------------------------------ */
/* Testo                                                               */
/* ------------------------------------------------------------------ */

[[nodiscard]] std::string lower_ascii(std::string_view s) {
	std::string out;
	out.reserve(s.size());
	for(const unsigned char c : s) {
		out.push_back(static_cast<char>(std::tolower(c)));
	}
	return out;
}

/** Lunghezza visibile: i codici colore $cNNNN non contano. */
[[nodiscard]] std::size_t visible_len(std::string_view s) {
	std::size_t n = 0;
	for(std::size_t i = 0; i < s.size(); ++i) {
		if(s[i] == '$' && i + 1 < s.size() && s[i + 1] == 'c' && i + 5 < s.size()) {
			i += 5;
			continue;
		}
		++n;
	}
	return n;
}

[[nodiscard]] std::string pad_right(const std::string& s, std::size_t w) {
	const std::size_t v = visible_len(s);
	return v >= w ? s : s + std::string(w - v, ' ');
}

[[nodiscard]] std::string pad_left(const std::string& s, std::size_t w) {
	const std::size_t v = visible_len(s);
	return v >= w ? s : std::string(w - v, ' ') + s;
}

[[nodiscard]] std::string clip(const std::string& s, std::size_t w) {
	return s.size() <= w ? s : s.substr(0, w);
}

[[nodiscard]] std::string num(long long v) {
	return format_thousands(v);
}

[[nodiscard]] std::string frac_text(int n, int d) {
	std::ostringstream os;
	if(d <= 0) {
		d = 1;
	}
	if(d == 1) {
		os << n << "x";
		return os.str();
	}
	os.setf(std::ios::fixed);
	os.precision(2);
	os << (static_cast<double>(n) / static_cast<double>(d)) << "x (" << n << "/" << d << ")";
	return os.str();
}

[[nodiscard]] std::string pct_text(int n, int d) {
	std::ostringstream os;
	if(d <= 0 || d == 1) {
		os << n << "%";
		return os.str();
	}
	os.setf(std::ios::fixed);
	os.precision(2);
	os << (static_cast<double>(n) * 100.0 / static_cast<double>(d)) << "%";
	return os.str();
}

[[nodiscard]] std::vector<std::string> split_tokens(const char* arg) {
	std::vector<std::string> out;
	if(arg == nullptr) {
		return out;
	}
	std::istringstream is(arg);
	std::string t;
	while(is >> t) {
		out.push_back(lower_ascii(t));
	}
	return out;
}

[[nodiscard]] bool parse_int(std::string_view s, int& out) {
	if(s.empty()) {
		return false;
	}
	const char* first = s.data();
	const char* last = s.data() + s.size();
	if(*first == '+') {
		++first;
	}
	if(first == last) {
		return false;
	}
	const auto [ptr, ec] = std::from_chars(first, last, out);
	return ec == std::errc{} && ptr == last;
}

/* ------------------------------------------------------------------ */
/* Righe e costi                                                       */
/* ------------------------------------------------------------------ */

[[nodiscard]] bool row_on_obj(const EditListinoEntry& e) noexcept {
	return e.mud_supported != 0 && e.enabled != 0 && e.on_obj != 0;
}

[[nodiscard]] bool row_on_pc(const EditListinoEntry& e) noexcept {
	return e.mud_supported != 0 && e.enabled != 0 && e.on_pc != 0;
}

[[nodiscard]] bool is_bit_row(const EditListinoEntry& e) noexcept {
	return e.apply_bit != 0 || e.apply_loc == APPLY_WEAPON_SPELL;
}

[[nodiscard]] int pc_buy_step(const EditListinoEntry& e) noexcept {
	return e.buy_step > 0 ? e.buy_step : 1;
}

[[nodiscard]] long long mul_div_ll(long long v, int n, int d) noexcept {
	if(d <= 0) {
		d = 1;
	}
	return (v * static_cast<long long>(n)) / static_cast<long long>(d);
}

/** XP addebitati al PG: ripartiti per classi se la regola e' accesa. */
[[nodiscard]] long long split_xp(long long xp_total, int n_classes) noexcept {
	const auto& r = edit_listino_rules_cache();
	const int n = std::max(1, n_classes);
	if(!r.xp_split_by_classes || n <= 1 || xp_total <= 0) {
		return std::max(0LL, xp_total);
	}
	return xp_total / static_cast<long long>(n);
}

struct Cost {
	long long xp_total = 0; /* listino, somma delle classi */
	long long xp = 0;       /* addebito al PG */
	long long rune = 0;
	long long gold = 0;

	Cost& operator+=(const Cost& o) {
		xp_total += o.xp_total;
		xp += o.xp;
		rune += o.rune;
		gold += o.gold;
		return *this;
	}
};

[[nodiscard]] Cost from_listino(const EditListinoCost& c) {
	Cost out;
	out.xp_total = c.xp_total;
	out.xp = c.xp;
	out.rune = c.rune;
	out.gold = c.gold;
	return out;
}

/**
 * Costo di un edit su OGGETTO per 'units' unita' (punti raw), come il motore
 * del portale (ListinoAffectXpCore): base = (units * xp/10000 / step) * 10000,
 * x class_mult sugli xp, x artifact_mult su xp e rune se il pezzo e' ARTIFACT.
 * Le rune derivano dagli xp senza class_mult, per eccesso.
 */
[[nodiscard]] Cost obj_cost(const EditListinoEntry& e, int units, int n_classes,
							bool artifact) {
	Cost c;
	units = std::abs(units);
	if(units <= 0) {
		return c;
	}
	const auto& r = edit_listino_rules_cache();
	n_classes = std::max(1, n_classes);

	if(e.code == "artifact") {
		/* Flag ARTIFACT: artifact_cost_xp x class_mult, ripartito, senza artifact_mult. */
		const int den = r.artifact_cost_xp_den > 0 ? r.artifact_cost_xp_den : 1;
		long long base = r.artifact_cost_xp_num;
		if(base <= 0) {
			base = e.xp > 0 ? e.xp : 0;
		}
		const auto [cn, cd] = edit_listino_class_mult_frac(n_classes);
		c.xp_total = std::max(0LL, mul_div_ll(base, cn, cd > 0 ? cd : 1) /
									   static_cast<long long>(den)) *
					 units;
		c.xp = split_xp(c.xp_total, n_classes);
		const int rden = e.rune_den > 0 ? e.rune_den : 1;
		c.rune = static_cast<long long>(std::max(0, e.rune_num / rden)) * units;
		return c;
	}

	const int step = edit_listino_entry_step(e);
	const long long unit_raw = e.xp / kObjValueStorageScale;
	const long long raw = is_bit_row(e)
							  ? unit_raw * units
							  : (unit_raw * units) / static_cast<long long>(step);
	long long flat = raw * kObjValueStorageScale;
	const double cm = edit_listino_class_mult(n_classes);
	long long with_class = flat;
	if(cm != 1.0) {
		with_class = std::llround(static_cast<double>(flat) * cm);
	}
	if(artifact) {
		const int den = r.artifact_mult_den > 0 ? r.artifact_mult_den : 1;
		flat = mul_div_ll(flat, r.artifact_mult_num, den);
		with_class = mul_div_ll(with_class, r.artifact_mult_num, den);
	}
	c.xp_total = std::max(0LL, with_class);
	c.xp = split_xp(c.xp_total, n_classes);

	if(flat > 0 && e.xp > 0 && e.rune_num > 0) {
		const double xp_per_unit = static_cast<double>(e.xp) / static_cast<double>(step);
		const double rune = static_cast<double>(flat) * static_cast<double>(e.rune_num) /
							(static_cast<double>(e.rune_den > 0 ? e.rune_den : 1) *
							 static_cast<double>(step) * xp_per_unit);
		c.rune = std::max(0, static_cast<int>(std::ceil(rune - 1e-9)));
	}
	return c;
}

/** Commissione Soraya: broker_fee_percent del listino (xp_total), poi / classi. */
[[nodiscard]] Cost broker_fee(long long listino_xp_total, int n_classes) {
	Cost c;
	if(listino_xp_total <= 0) {
		return c;
	}
	const auto [n, d] = edit_listino_broker_fee_frac();
	const long long den = static_cast<long long>(d > 0 ? d : 1) * 100LL;
	c.xp_total = (listino_xp_total / den) * n + ((listino_xp_total % den) * n) / den;
	c.xp = split_xp(c.xp_total, n_classes);
	return c;
}

/* ------------------------------------------------------------------ */
/* Stato editpool del PG                                               */
/* ------------------------------------------------------------------ */

struct PoolState {
	bool known = false;
	int edit = 0;
	int over = 0;
};

[[nodiscard]] const EditPoolResistType* resist_for_code(std::string_view code) {
	for(const auto& rt : kEditPoolResistTypes) {
		if(rt.code == code) {
			return &rt;
		}
	}
	return nullptr;
}

[[nodiscard]] PoolState pc_pool_state(const struct char_data* ch, const EditListinoEntry& e) {
	PoolState s;
	if(ch == nullptr || IS_NPC(ch)) {
		return s;
	}
	if(const EditPoolResistType* rt = resist_for_code(e.code)) {
		const int slot = edit_pool_resist_slot(rt->bit);
		if(slot < 0 || slot >= kMaxResistTypes) {
			return s;
		}
		s.known = true;
		s.edit = ch->edit_resistance[static_cast<std::size_t>(slot)];
		s.over = ch->overedit_resistance[static_cast<std::size_t>(slot)];
		return s;
	}
	s.known = true;
	const auto& p = ch->edit_pool;
	if(e.code == "hit") {
		s.edit = p.edit_hp;
		s.over = p.overedit_hp;
	} else if(e.code == "mana") {
		s.edit = p.edit_mana;
		s.over = p.overedit_mana;
	} else if(e.code == "move") {
		s.edit = p.edit_move;
		s.over = p.overedit_move;
	} else if(e.code == "hit_regen") {
		s.edit = p.edit_hp_regen;
		s.over = p.overedit_hp_regen;
	} else if(e.code == "mana_regen") {
		s.edit = p.edit_mana_regen;
		s.over = p.overedit_mana_regen;
	} else if(e.code == "move_regen") {
		s.edit = p.edit_move_regen;
		s.over = p.overedit_move_regen;
	} else if(e.code == "spellfail") {
		s.edit = ch->edit_spellfail;
		s.over = ch->overedit_spellfail;
	} else if(e.code == "dispel_bonus") {
		s.edit = 0;
		s.over = ch->overedit_dispel_bonus;
	} else {
		s.known = false;
	}
	return s;
}

/** Over pagato a costo fisso xp + rune + oro (tutti tranne drain/poison/charm). */
[[nodiscard]] bool over_is_fixed(const EditListinoEntry& e) {
	const EditPoolResistType* rt = resist_for_code(e.code);
	return rt == nullptr || !edit_pool_over_is_flexible(rt->bit);
}

/* ------------------------------------------------------------------ */
/* Alias e ricerca                                                     */
/* ------------------------------------------------------------------ */

[[nodiscard]] const char* alias_code(std::string_view t) {
	struct Alias {
		std::string_view alias;
		std::string_view code;
	};
	static constexpr Alias kAliases[] = {
		{"dam", "damroll"},          {"dr", "damroll"},
		{"danno", "damroll"},        {"hit", "hitroll"},
		{"hr", "hitroll"},           {"sp", "spellpower"},
		{"hnd", "hitndam"},          {"hnsp", "hitnsp"},
		{"armor", "ac"},             {"armatura", "ac"},
		{"ca", "ac"},                {"hp", "hit"},
		{"pf", "hit"},               {"mv", "move"},
		{"hpregen", "hit_regen"},    {"hpr", "hit_regen"},
		{"manaregen", "mana_regen"}, {"moveregen", "move_regen"},
		{"sf", "spellfail"},         {"fail", "spellfail"},
		{"dispel", "dispel_bonus"},  {"db", "dispel_bonus"},
		{"forza", "str"},            {"destrezza", "dex"},
		{"intelligenza", "intel"},   {"int", "intel"},
		{"saggezza", "wis"},         {"carisma", "chr"},
		{"cha", "chr"},
	};
	for(const auto& a : kAliases) {
		if(a.alias == t) {
			return a.code.data();
		}
	}
	std::string k(t);
	if(k.rfind("res_", 0) == 0) {
		k = "resist_" + k.substr(4);
	}
	if(const EditListinoEntry* e = edit_listino_find(k.c_str())) {
		return e->code.c_str();
	}
	for(const auto& rt : kEditPoolResistTypes) {
		if(rt.token == t) {
			return rt.code.data();
		}
	}
	return nullptr;
}

/** Riga per una simulazione: alias/codice, poi sottostringa unica. */
[[nodiscard]] const EditListinoEntry* resolve_sim_row(const std::string& tok,
													  std::string& why) {
	if(const char* code = alias_code(tok)) {
		if(const EditListinoEntry* e = edit_listino_find(code)) {
			if(row_on_obj(*e) || row_on_pc(*e)) {
				return e;
			}
			why = "'" + tok + "' non e' in vendita.";
			return nullptr;
		}
	}
	std::vector<const EditListinoEntry*> hits;
	for(const auto& e : edit_listino_all_rows()) {
		if(!row_on_obj(e) && !row_on_pc(e)) {
			continue;
		}
		if(e.code.find(tok) != std::string::npos ||
		   lower_ascii(e.label).find(tok) != std::string::npos) {
			hits.push_back(&e);
		}
	}
	if(hits.size() == 1) {
		return hits.front();
	}
	if(hits.empty()) {
		why = "Voce sconosciuta: '" + tok + "'.";
	} else {
		why = "'" + tok + "' e' ambiguo:";
		for(const auto* e : hits) {
			why += " " + e->code;
		}
		why += ".";
	}
	return nullptr;
}

/* ------------------------------------------------------------------ */
/* Tabelle                                                             */
/* ------------------------------------------------------------------ */

[[nodiscard]] int viewer_classes(struct char_data* ch) {
	if(ch == nullptr || IS_NPC(ch)) {
		return 1;
	}
	return std::max(1, HowManyClasses(ch));
}

[[nodiscard]] std::string category_label(const std::string& cat) {
	if(cat == "combat") {
		return "Combattimento";
	}
	if(cat == "stat") {
		return "Statistiche";
	}
	if(cat == "affect") {
		return "Affect permanenti";
	}
	if(cat == "aff2") {
		return "Affect psionici";
	}
	if(cat == "weapon_spell") {
		return "Incantesimi sull'arma";
	}
	if(cat == "extra") {
		return "Flag speciali";
	}
	if(cat == "pool") {
		return "Risorse (editpool)";
	}
	if(cat == "resist_num") {
		return "Resistenze (editpool)";
	}
	return cat.empty() ? "Altro" : cat;
}

[[nodiscard]] std::string piece_cap_text(const EditListinoEntry& e) {
	const EditCapLimits lim = edit_cap_limits();
	if(e.apply_loc == APPLY_AC) {
		return "-" + std::to_string(lim.piece_armor);
	}
	if(edit_cap_is_stat_location(e.apply_loc)) {
		for(std::size_t i = 0; i < kEditCapStatCount; ++i) {
			if(edit_cap_stat_location(i) == e.apply_loc) {
				return std::to_string(lim.piece_stat[i]);
			}
		}
	}
	if(e.apply_loc == APPLY_HITROLL) {
		return std::to_string(lim.piece_hitroll);
	}
	if(e.apply_loc == APPLY_DAMROLL || e.apply_loc == APPLY_SPELLPOWER ||
	   e.apply_loc == APPLY_HITNDAM || e.apply_loc == APPLY_HITNSP) {
		return std::to_string(lim.piece_dam_sp);
	}
	if(e.cap_obj > 0 && e.apply_loc != APPLY_CON && !is_bit_row(e)) {
		return std::to_string(e.sign < 0 ? -e.cap_obj : e.cap_obj);
	}
	if(is_bit_row(e) || e.code == "artifact") {
		return "1";
	}
	return "-";
}

[[nodiscard]] std::string pc_cap_text(const EditListinoEntry& e) {
	const EditCapLimits lim = edit_cap_limits();
	if(e.cap_group == "dam_sp" || e.apply_loc == APPLY_DAMROLL ||
	   e.apply_loc == APPLY_SPELLPOWER || e.apply_loc == APPLY_HITNDAM ||
	   e.apply_loc == APPLY_HITNSP) {
		return std::to_string(lim.pc_dam_sp) + "*";
	}
	if(e.apply_loc == APPLY_HITROLL) {
		return std::to_string(lim.pc_hitroll) + "*";
	}
	if(e.cap_pc > 0) {
		return std::to_string(e.sign < 0 ? -e.cap_pc : e.cap_pc);
	}
	return "-";
}

void append_legend(std::ostringstream& os) {
	os << "\n\r$c0015Comandi$c0007\n\r"
	   << "  $c0015listino eq$c0007          edit sugli oggetti\n\r"
	   << "  $c0015listino pg$c0007          editpool sul personaggio\n\r"
	   << "  $c0015listino tutto$c0007       regole + eq + pg\n\r"
	   << "  $c0015listino <filtro>$c0007    es. listino dam, listino resist\n\r"
	   << "  $c0015listino simula <voce> <qta> [<voce> <qta> ...] [da <N>]$c0007\n\r"
	   << "  $c0015listino simula over <voce> <qta>$c0007  overedit partendo dal cap\n\r"
	   << "  Nomi: dam hit sp armor hp mana move sf res_<tipo> ...\n\r";
}

void append_rules(std::ostringstream& os, struct char_data* ch) {
	const auto& r = edit_listino_rules_cache();
	const int mine = viewer_classes(ch);
	const EditCapLimits lim = edit_cap_limits();
	const auto [bn, bd] = edit_listino_broker_fee_frac();

	os << "$c0015=== Listino Edit (aggiornato live) ===$c0007\n\r";
	os << "Moltiplicatore classi (xp):";
	for(int n = 1; n <= 3; ++n) {
		const auto [cn, cd] = edit_listino_class_mult_frac(n);
		const bool me = (n == std::min(mine, 3));
		os << "  " << (me ? "$c0010" : "$c0011") << n << (n == 1 ? " classe " : " classi ")
		   << frac_text(cn, cd) << (me ? " (tu)" : "") << "$c0007";
	}
	os << "\n\r";
	os << "XP ripartiti tra le classi: $c0011" << (r.xp_split_by_classes ? "si" : "no")
	   << "$c0007";
	if(r.xp_split_by_classes) {
		os << "  (l'addebito e' per ogni classe)";
	}
	os << "\n\r";
	os << "Moltiplicatore ARTIFACT: $c0011"
	   << frac_text(r.artifact_mult_num, r.artifact_mult_den) << "$c0007"
	   << "   Flag ARTIFACT da solo: $c0011";
	{
		const int den = r.artifact_cost_xp_den > 0 ? r.artifact_cost_xp_den : 1;
		os << num(static_cast<long long>(r.artifact_cost_xp_num) / den);
	}
	os << "$c0007 xp x classi\n\r";
	os << "Commissione Soraya (trasferimento): $c0011" << pct_text(bn, bd)
	   << "$c0007 del listino\n\r";
	os << "Soglia XP sotto cui non si scende (editpool, principi): $c0011" << num(PRINCEEXP)
	   << "$c0007\n\r";
	os << "\n\r$c0015Tetti$c0007\n\r";
	os << "  Per pezzo ([delta] e [trasferimento] separati): DAM+SP $c0011" << lim.piece_dam_sp
	   << "$c0007, Hitroll $c0011" << lim.piece_hitroll << "$c0007, Armor $c0011-"
	   << lim.piece_armor << "$c0007, statistiche $c0011";
	for(std::size_t i = 0; i < kEditCapStatCount; ++i) {
		os << (i != 0 ? "/" : "") << lim.piece_stat[i];
	}
	os << "$c0007\n\r";
	os << "  Per personaggio (delta + trasferimento): DAM+SP $c0011" << lim.pc_dam_sp
	   << "$c0007, Hitroll $c0011" << lim.pc_hitroll << "$c0007\n\r";
}

void append_eq(std::ostringstream& os, struct char_data* ch,
			   const std::vector<const EditListinoEntry*>& rows) {
	const int ncls = viewer_classes(ch);
	const auto& r = edit_listino_rules_cache();
	os << "\n\r$c0015=== Listino edit su oggetti ===$c0007  (prezzi per 1 step, "
		  "senza ARTIFACT)\n\r";
	os << "$c0015" << pad_right("Voce", 23) << pad_left("Step", 5) << pad_left("Base XP", 13)
	   << pad_left("Per te", 13) << pad_left("Rune", 6) << pad_left("CapPezzo", 9)
	   << pad_left("CapPG", 8) << "$c0007\n\r";

	std::vector<std::string> cats;
	for(const auto* e : rows) {
		if(std::find(cats.begin(), cats.end(), e->category) == cats.end()) {
			cats.push_back(e->category);
		}
	}
	static const std::vector<std::string> order = {"combat", "stat", "affect", "aff2",
												   "weapon_spell", "extra"};
	std::stable_sort(cats.begin(), cats.end(), [](const std::string& a, const std::string& b) {
		const auto ia = std::find(order.begin(), order.end(), a);
		const auto ib = std::find(order.begin(), order.end(), b);
		return ia < ib;
	});

	for(const auto& cat : cats) {
		os << "$c0015-- " << category_label(cat) << " --$c0007\n\r";
		for(const auto* e : rows) {
			if(e->category != cat) {
				continue;
			}
			const int step = edit_listino_entry_step(*e);
			const int units = is_bit_row(*e) ? 1 : step;
			const Cost base = obj_cost(*e, units, 1, false);
			const Cost mine = obj_cost(*e, units, ncls, false);
			std::string step_txt = std::to_string(units);
			if(e->sign < 0) {
				step_txt = "-" + step_txt;
			}
			os << pad_right(clip(e->code, 22), 23) << pad_left(step_txt, 5) << "$c0011"
			   << pad_left(num(base.xp_total), 13) << "$c0010" << pad_left(num(mine.xp), 13)
			   << "$c0011" << pad_left(num(base.rune), 6) << "$c0007"
			   << pad_left(piece_cap_text(*e), 9) << pad_left(pc_cap_text(*e), 8) << "\n\r";
		}
	}
	os << "$c0007\"Per te\" = addebito xp per le tue $c0010" << ncls
	   << "$c0007 classi. Su un pezzo ARTIFACT xp e rune x $c0011"
	   << frac_text(r.artifact_mult_num, r.artifact_mult_den) << "$c0007.\n\r"
	   << "* tetto condiviso per personaggio (DAM+SP insieme; hitroll con Hit-n-Dam/Hit-n-SP).\n\r"
	   << "CapPezzo vale per ciascun budget: [delta] e [trasferimento] (Soraya) separati.\n\r";
}

void append_pg(std::ostringstream& os, struct char_data* ch,
			   const std::vector<const EditListinoEntry*>& rows) {
	const int ncls = viewer_classes(ch);
	const auto& r = edit_listino_rules_cache();
	os << "\n\r$c0015=== Listino editpool sul personaggio ===$c0007  (prezzi per 1 step)\n\r";
	os << "$c0015" << pad_right("Voce", 21) << pad_left("Step", 5) << pad_left("Base XP", 13)
	   << pad_left("Per te", 13) << pad_left("Rune", 6) << pad_left("Cap", 6)
	   << pad_left("Over cap", 9) << "$c0007\n\r";
	bool any_over = false;
	for(const auto* e : rows) {
		any_over = any_over || e->over_cap > 0;
		/* Voci solo overedit (cap_pc <= 0, es. dispel_bonus): compaiono solo
		 * nella sezione Overedit, dove il pagamento e' quello corretto. */
		if(e->cap_pc <= 0) {
			continue;
		}
		const int step = pc_buy_step(*e);
		const Cost base = from_listino(edit_listino_normal_cost(e->code.c_str(), step, 1));
		const Cost mine = from_listino(edit_listino_normal_cost(e->code.c_str(), step, ncls));
		/* Step senza segno: sign indica solo il verso del bonus (spellfail
		 * migliora scendendo), non uno step negativo. */
		os << pad_right(clip(e->code, 20), 21) << pad_left(std::to_string(step), 5) << "$c0011"
		   << pad_left(num(base.xp_total), 13) << "$c0010" << pad_left(num(mine.xp), 13)
		   << "$c0011" << pad_left(num(base.rune), 6) << "$c0007"
		   << pad_left(std::to_string(e->cap_pc), 6)
		   << pad_left(e->over_cap > 0 ? std::to_string(e->over_cap) : "-", 9) << "\n\r";
	}
	if(ncls > 1 && r.xp_split_by_classes) {
		os << "\"Per te\" = addebito xp per ciascuna delle tue $c0010" << ncls
		   << "$c0007 classi.";
	} else if(ncls > 1) {
		os << "\"Per te\" = addebito xp totale per le tue $c0010" << ncls << "$c0007 classi.";
	} else {
		os << "\"Per te\" = addebito xp per la tua classe.";
	}
	os << "\n\rPagamento: xp, rune o misto.\n\r";
	if(!any_over) {
		return;
	}
	const auto [b2n, b2d] = edit_listino_class_mult_frac(2);
	const auto [b3n, b3d] = edit_listino_class_mult_frac(3);
	os << "\n\r$c0015Overedit$c0007 (oltre il cap, a slot; progressione "
	   << (r.over_progression ? "lineare" : "fissa") << ")\n\r"
	   << "prezzi del primo slot monoclasse, gia' con ARTIFACT;\n\r"
	   << "bi " << frac_text(b2n, b2d) << ", tri " << frac_text(b3n, b3d)
	   << " su XP/oro:\n\r";
	os << "$c0015" << pad_right("Voce", 21) << pad_left("Step", 5) << pad_left("XP/slot", 13)
	   << pad_left("Rune", 6) << pad_left("Oro/slot", 11) << pad_left("Inc%", 6)
	   << pad_left("Over cap", 9) << "$c0007\n\r";
	for(const auto* e : rows) {
		if(e->over_cap <= 0) {
			continue;
		}
		/* Primo slot monoclasse con le stesse funzioni dell'addebito:
		 * artifact gia' incluso, niente moltiplicatore classi. */
		const int step = e->over_step > 0 ? e->over_step : 1;
		const Cost c = from_listino(edit_listino_over_cost(e->code.c_str(), 0, step, 1));
		os << pad_right(clip(e->code, 20), 21) << pad_left(std::to_string(step), 5) << "$c0011"
		   << pad_left(num(c.xp_total), 13) << pad_left(num(c.rune), 6)
		   << pad_left(num(c.gold), 11) << pad_left(std::to_string(e->over_inc_pct), 6)
		   << "$c0007" << pad_left(std::to_string(e->over_cap), 9) << "\n\r";
	}
	os << "Slot n: base + (n-1) x base x Inc%/100, poi x classi (ARTIFACT gia' incluso).\n\r"
	   << "spellfail (step 1): +50% ogni 5 punti (fasce 1-5, 6-10, ... 46-50).\n\r"
	   << "Altri overedit con Inc% > 0 (es. dispel_bonus): +Inc% a ogni slot.\n\r"
	   << "drain/poison/charm: xp, rune o misto.\n\r"
	   << "Altri overedit: costo fisso xp + rune + oro insieme.\n\r";
}

[[nodiscard]] std::vector<const EditListinoEntry*> rows_eq() {
	std::vector<const EditListinoEntry*> out;
	for(const auto& e : edit_listino_all_rows()) {
		if(row_on_obj(e)) {
			out.push_back(&e);
		}
	}
	return out;
}

[[nodiscard]] std::vector<const EditListinoEntry*> rows_pg() {
	std::vector<const EditListinoEntry*> out;
	for(const auto& e : edit_listino_all_rows()) {
		if(row_on_pc(e)) {
			out.push_back(&e);
		}
	}
	return out;
}

void append_filter(std::ostringstream& os, struct char_data* ch, const std::string& f) {
	std::string alias_target;
	if(const char* c = alias_code(f)) {
		alias_target = c;
	}
	std::vector<const EditListinoEntry*> eq;
	std::vector<const EditListinoEntry*> pg;
	for(const auto& e : edit_listino_all_rows()) {
		const bool text = e.code.find(f) != std::string::npos ||
						  lower_ascii(e.label).find(f) != std::string::npos ||
						  lower_ascii(e.category).find(f) != std::string::npos ||
						  (!alias_target.empty() && e.code == alias_target);
		if(!text) {
			continue;
		}
		if(row_on_obj(e)) {
			eq.push_back(&e);
		}
		if(row_on_pc(e)) {
			pg.push_back(&e);
		}
	}
	if(eq.empty() && pg.empty()) {
		os << "Nessuna voce del listino corrisponde a '" << f << "'.\n\r";
		append_legend(os);
		return;
	}
	os << "$c0015Listino Edit - filtro '" << f << "'$c0007\n\r";
	if(!eq.empty()) {
		append_eq(os, ch, eq);
	}
	if(!pg.empty()) {
		append_pg(os, ch, pg);
	}
}

/* ------------------------------------------------------------------ */
/* Simulazione                                                         */
/* ------------------------------------------------------------------ */

struct SimItem {
	const EditListinoEntry* e = nullptr;
	int qty = 0; /* unita' richieste, sempre > 0 (miglioramento) */
};

void cost_line(std::ostringstream& os, const std::string& label, const Cost& c, int ncls,
			   bool alt_payment) {
	os << "  " << pad_right(label, 18) << "xp $c0010" << num(c.xp) << "$c0007";
	if(ncls > 1) {
		os << " per classe (listino " << num(c.xp_total) << ")";
	}
	os << (alt_payment ? "  oppure  " : "  +  ") << "rune $c0011" << num(c.rune) << "$c0007";
	if(c.gold > 0) {
		os << "  +  oro $c0011" << num(c.gold) << "$c0007";
	}
	os << "\n\r";
}

void append_afford(std::ostringstream& os, struct char_data* ch, const Cost& path,
				   bool uses_pool, const std::string& title) {
	if(ch == nullptr || IS_NPC(ch)) {
		return;
	}
	const long long have_xp = GET_EXP(ch);
	const long long have_gold = GET_GOLD(ch);
	const long long have_rune = GET_RUNEDEI(ch);
	const long long floor = (uses_pool || GetMaxLevel(ch) >= PRINCIPE) ? PRINCEEXP : 0;
	os << "\n\r$c0015" << title << "$c0007\n\r";
	os << "  Hai: xp $c0011" << num(have_xp) << "$c0007, rune $c0011" << num(have_rune)
	   << "$c0007, oro $c0011" << num(have_gold) << "$c0007\n\r";
	if(path.xp > 0) {
		const long long after = have_xp - path.xp;
		os << "  Pagando in xp: servono $c0010" << num(path.xp) << "$c0007";
		if(after >= floor) {
			os << ", ti resterebbero $c0011" << num(after) << "$c0007 xp.\n\r";
		} else {
			os << ", $c0009te ne mancano " << num(floor + path.xp - have_xp) << "$c0007";
			if(floor > 0 && after >= 0) {
				os << " (non puoi scendere sotto " << num(floor) << " xp)";
			}
			os << ".\n\r";
		}
	}
	if(path.rune > 0) {
		os << "  Rune richieste: $c0011" << num(path.rune) << "$c0007"
		   << (have_rune >= path.rune ? "" : "  $c0009(non bastano)$c0007") << "\n\r";
	}
	if(path.gold > 0) {
		os << "  Oro richiesto: $c0011" << num(path.gold) << "$c0007"
		   << (have_gold >= path.gold ? "" : "  $c0009(non basta)$c0007") << "\n\r";
	}
}

void simulate_obj(std::ostringstream& os, const SimItem& it, int ncls, Cost& tot_norm,
				  Cost& tot_art, Cost& fee_norm, Cost& fee_art) {
	const EditListinoEntry& e = *it.e;
	const int step = edit_listino_entry_step(e);
	os << "\n\r$c0015" << e.code << "$c0007 (" << e.label << ") su oggetto: "
	   << (e.sign < 0 ? "-" : "+") << it.qty << "\n\r";
	if(!is_bit_row(e) && step > 1 && (it.qty % step) != 0) {
		os << "  $c0009Attenzione:$c0007 si vende a slot di " << (e.sign < 0 ? "-" : "")
		   << step << "; " << it.qty << " non e' un multiplo.\n\r";
	}
	const std::string cap = piece_cap_text(e);
	if(cap != "-") {
		const int capv = std::abs(std::atoi(cap.c_str()));
		if(capv > 0 && it.qty > capv) {
			os << "  $c0009Attenzione:$c0007 supera il tetto per pezzo (" << cap << ").\n\r";
		}
	}
	const Cost n = obj_cost(e, it.qty, ncls, false);
	tot_norm += n;
	fee_norm += broker_fee(n.xp_total, ncls);
	if(e.code == "artifact") {
		cost_line(os, "Flag ARTIFACT:", n, ncls, true);
		fee_art += broker_fee(n.xp_total, ncls);
		tot_art += n;
		return;
	}
	const Cost a = obj_cost(e, it.qty, ncls, true);
	tot_art += a;
	fee_art += broker_fee(a.xp_total, ncls);
	cost_line(os, "Pezzo normale:", n, ncls, true);
	cost_line(os, "Pezzo ARTIFACT:", a, ncls, true);
}

void simulate_pc(std::ostringstream& os, struct char_data* ch, const SimItem& it, int ncls,
				 bool force_over, bool has_from, int from_value, Cost& tot) {
	const EditListinoEntry& e = *it.e;
	const int cap = std::max(0, e.cap_pc);
	const int over_cap = std::max(0, e.over_cap);
	const bool over_only = cap <= 0 && over_cap > 0;
	const PoolState st = pc_pool_state(ch, e);

	int normal_from = 0;
	int over_from = 0;
	std::string origin;
	if(has_from) {
		if(over_only) {
			over_from = std::max(0, from_value);
		} else if(from_value > cap) {
			normal_from = cap;
			over_from = from_value - cap;
		} else {
			normal_from = std::max(0, from_value);
		}
		origin = "da " + std::to_string(from_value) + " (ipotetico)";
	} else if(force_over) {
		normal_from = cap;
		over_from = st.known ? std::max(0, st.over) : 0;
		origin = st.known ? "dal tuo overedit attuale" : "dal cap normale (over da 0)";
	} else if(st.known) {
		normal_from = std::max(0, st.edit);
		over_from = std::max(0, st.over);
		origin = "dal tuo valore attuale";
	} else {
		origin = "da 0";
	}
	if(over_only) {
		normal_from = 0;
	}

	os << "\n\r$c0015" << e.code << "$c0007 (" << e.label << ") sul personaggio: +" << it.qty
	   << ", " << origin << "\n\r";
	if(st.known && !has_from) {
		os << "  Ora: edit $c0011" << st.edit << "$c0007/" << cap;
		if(over_cap > 0) {
			os << ", over $c0011" << st.over << "$c0007/" << over_cap;
		}
		os << "\n\r";
	}

	int normal_units = 0;
	int over_units = 0;
	if(over_only || force_over) {
		over_units = it.qty;
	} else {
		const int room = std::max(0, cap - normal_from);
		normal_units = std::min(it.qty, room);
		over_units = it.qty - normal_units;
	}
	if(force_over && over_cap <= 0) {
		os << "  $c0009" << e.code << " non ha overedit.$c0007\n\r";
		return;
	}

	const int bstep = pc_buy_step(e);
	if(normal_units > 0 && bstep > 1 && (normal_units % bstep) != 0) {
		os << "  $c0009Attenzione:$c0007 la parte normale si compra a slot di " << bstep
		   << ".\n\r";
	}
	const int ostep = e.over_step > 0 ? e.over_step : 1;
	if(over_units > 0 && over_cap > 0 && ostep > 1 && (over_units % ostep) != 0) {
		os << "  $c0009Attenzione:$c0007 l'overedit si compra a slot di " << ostep << ".\n\r";
	}

	Cost item;
	bool fixed = false;
	if(normal_units > 0) {
		const Cost c =
			from_listino(edit_listino_normal_cost(e.code.c_str(), normal_units, ncls));
		os << "  Normale: " << normal_from << " -> " << (normal_from + normal_units) << " ("
		   << normal_units << ")\n\r";
		cost_line(os, "   costo:", c, ncls, true);
		item += c;
	}
	if(over_units > 0) {
		if(over_cap <= 0) {
			os << "  $c0009Oltre il cap normale (" << cap << "): " << e.code
			   << " non ha overedit. Massimo acquistabile da qui: "
			   << std::max(0, cap - normal_from) << ".$c0007\n\r";
		} else {
			int buy = over_units;
			const int room = std::max(0, over_cap - over_from);
			if(buy > room) {
				os << "  $c0009Supera l'over cap (" << over_cap << "):$c0007 massimo "
				   << "acquistabile da qui: " << (normal_units + room) << " (over " << room
				   << ").\n\r";
				buy = room;
			}
			if(buy > 0) {
				const Cost c = from_listino(
					edit_listino_over_cost(e.code.c_str(), over_from, over_from + buy, ncls));
				fixed = over_is_fixed(e);
				os << "  Overedit: " << over_from << " -> " << (over_from + buy) << " (" << buy
				   << ")" << (fixed ? ", costo fisso xp + rune + oro" : "") << "\n\r";
				cost_line(os, "   costo:", c, ncls, !fixed);
				item += c;
			}
		}
	}
	if(normal_units > 0 && over_units > 0 && over_cap > 0) {
		cost_line(os, "  Totale voce:", item, ncls, !fixed);
	}
	tot += item;
}

void append_simula(std::ostringstream& os, struct char_data* ch,
				   const std::vector<std::string>& tok) {
	/* tok[0] == "simula" */
	bool force_over = false;
	bool has_from = false;
	int from_value = 0;
	std::vector<SimItem> items;
	std::vector<std::string> errors;

	std::size_t i = 1;
	if(i < tok.size() && tok[i] == "over") {
		force_over = true;
		++i;
	}
	while(i < tok.size()) {
		if(tok[i] == "da") {
			if(i + 1 < tok.size() && parse_int(tok[i + 1], from_value)) {
				has_from = true;
				i += 2;
				continue;
			}
			errors.push_back("Dopo 'da' serve un numero.");
			break;
		}
		const std::string name = tok[i];
		if(i + 1 >= tok.size()) {
			errors.push_back("Manca la quantita' per '" + name + "'.");
			break;
		}
		int q = 0;
		if(!parse_int(tok[i + 1], q)) {
			errors.push_back("Quantita' non valida per '" + name + "': " + tok[i + 1]);
			i += 2;
			continue;
		}
		std::string why;
		const EditListinoEntry* e = resolve_sim_row(name, why);
		if(e == nullptr) {
			errors.push_back(why);
		} else if(q == 0) {
			errors.push_back("La quantita' per '" + name + "' deve essere diversa da 0.");
		} else {
			items.push_back({e, std::abs(q)});
		}
		i += 2;
	}

	os << "$c0015=== Simulazione listino ===$c0007\n\r";
	for(const auto& err : errors) {
		os << "$c0009" << err << "$c0007\n\r";
	}
	if(items.empty()) {
		os << "Uso: $c0015listino simula <voce> <qta> [<voce> <qta> ...] [da <N>]$c0007\n\r"
		   << "     $c0015listino simula over <voce> <qta>$c0007\n\r"
		   << "Es.: listino simula dam 2 hit 2 armor -20 | listino simula hp 100\n\r";
		return;
	}
	if(has_from && items.size() > 1) {
		os << "$c0009'da <N>' vale solo con una sola voce: ignorato.$c0007\n\r";
		has_from = false;
	}

	const int ncls = viewer_classes(ch);
	os << "Classi: $c0010" << ncls
	   << "$c0007. Quantita' in punti (il segno non conta: si simula un miglioramento).\n\r";

	Cost obj_norm;
	Cost obj_art;
	Cost fee_norm;
	Cost fee_art;
	Cost pc_tot;
	bool any_obj = false;
	bool any_pc = false;
	for(const auto& it : items) {
		const bool pc = row_on_pc(*it.e);
		const bool obj = row_on_obj(*it.e);
		if(pc && (!obj || force_over || has_from)) {
			any_pc = true;
			simulate_pc(os, ch, it, ncls, force_over, has_from, from_value, pc_tot);
		} else if(obj) {
			any_obj = true;
			if(force_over) {
				os << "$c0009'over' vale solo per l'editpool.$c0007\n\r";
			}
			simulate_obj(os, it, ncls, obj_norm, obj_art, fee_norm, fee_art);
		}
	}

	os << "\n\r$c0015--- Totale ---$c0007\n\r";
	if(any_obj) {
		Cost n = obj_norm;
		n += pc_tot;
		Cost a = obj_art;
		a += pc_tot;
		cost_line(os, "Pezzo normale:", n, ncls, true);
		cost_line(os, "Pezzo ARTIFACT:", a, ncls, true);
		os << "  Soraya trasferimento (solo oggetti): normale xp $c0011" << num(fee_norm.xp)
		   << "$c0007, ARTIFACT xp $c0011" << num(fee_art.xp) << "$c0007"
		   << (ncls > 1 ? " (per classe)" : "") << "\n\r";
		append_afford(os, ch, n, any_pc,
					  "Confronto con le tue risorse (pezzo normale, pagando in xp)");
		append_afford(os, ch, a, any_pc, "Confronto (pezzo ARTIFACT, pagando in xp)");
	} else {
		cost_line(os, "Totale:", pc_tot, ncls, pc_tot.gold == 0);
		if(pc_tot.gold > 0) {
			os << "  (le parti a costo fisso richiedono xp + rune + oro insieme)\n\r";
		}
		append_afford(os, ch, pc_tot, true, "Confronto con le tue risorse (pagando in xp)");
	}
}

void send_paged(struct char_data* ch, const std::string& text) {
	if(ch->desc != nullptr) {
		page_string(ch->desc, text.c_str(), 1);
	} else {
		send_to_char(text.c_str(), ch);
	}
}

} // namespace

ACTION_FUNC(do_listino) {
	if(ch == nullptr) {
		return;
	}
	const std::vector<std::string> tok = split_tokens(arg);
	std::ostringstream os;

	if(tok.empty()) {
		append_rules(os, ch);
		append_legend(os);
	} else if(tok[0] == "eq" || tok[0] == "oggetti" || tok[0] == "ogg") {
		append_eq(os, ch, rows_eq());
	} else if(tok[0] == "pg" || tok[0] == "pool" || tok[0] == "editpool") {
		append_pg(os, ch, rows_pg());
	} else if(tok[0] == "tutto" || tok[0] == "all") {
		append_rules(os, ch);
		append_eq(os, ch, rows_eq());
		append_pg(os, ch, rows_pg());
		append_legend(os);
	} else if(tok[0] == "simula" || tok[0] == "sim") {
		append_simula(os, ch, tok);
	} else if(tok[0] == "aiuto" || tok[0] == "help") {
		append_legend(os);
	} else {
		append_filter(os, ch, tok[0]);
	}
	send_paged(ch, os.str());
}

} // namespace Alarmud
