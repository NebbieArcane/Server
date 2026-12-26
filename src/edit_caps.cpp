/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#include "edit_caps.hpp"

#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "utils.hpp"
#include "db.hpp"
#include "edit_listino.hpp"
#include "object_instance.hpp"
#include "obj_value.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace Alarmud {
namespace {

constexpr std::array<int, kEditCapStatCount> kStatLocations {
	{APPLY_STR, APPLY_DEX, APPLY_INT, APPLY_WIS, APPLY_CHR}};

/** cap_obj della riga listino, o fallback se manca / vale 0. */
[[nodiscard]] int piece_cap(int loc, int fallback) {
	const EditListinoEntry* e = edit_listino_find_apply(loc, 0UL);
	return (e != nullptr && e->cap_obj > 0) ? e->cap_obj : fallback;
}

/** cap_pc della riga listino, o fallback se manca / vale 0. */
[[nodiscard]] int toon_cap(int loc, int fallback) {
	const EditListinoEntry* e = edit_listino_find_apply(loc, 0UL);
	return (e != nullptr && e->cap_pc > 0) ? e->cap_pc : fallback;
}

/** Differenza vs baseline; con paid_malus la parte sotto zero non conta. */
[[nodiscard]] long channel_total(long current, long baseline, bool paid_malus) {
	if(paid_malus) {
		return std::max(0L, current) - std::max(0L, baseline);
	}
	return current - baseline;
}

/** Quota broker dentro [0, max(0, total)]. */
[[nodiscard]] long clamp_transfer(long raw, long total) {
	if(total <= 0 || raw <= 0) {
		return 0;
	}
	return std::min(raw, total);
}

} // namespace

EditCapLimits edit_cap_limits() {
	EditCapLimits out;
	/* DAM+SP e' un tetto unico: se le due righe divergono vale la piu' alta. */
	out.piece_dam_sp = std::max(piece_cap(APPLY_DAMROLL, out.piece_dam_sp),
								piece_cap(APPLY_SPELLPOWER, out.piece_dam_sp));
	out.piece_hitroll = piece_cap(APPLY_HITROLL, out.piece_hitroll);
	out.piece_armor = piece_cap(APPLY_AC, out.piece_armor);
	for(std::size_t i = 0; i < kEditCapStatCount; ++i) {
		out.piece_stat[i] = piece_cap(kStatLocations[i], out.piece_stat[i]);
	}
	out.pc_dam_sp = std::max(toon_cap(APPLY_DAMROLL, out.pc_dam_sp),
							 toon_cap(APPLY_SPELLPOWER, out.pc_dam_sp));
	out.pc_hitroll = toon_cap(APPLY_HITROLL, out.pc_hitroll);
	return out;
}

int edit_cap_stat_location(std::size_t idx) {
	return idx < kEditCapStatCount ? kStatLocations[idx] : static_cast<int>(APPLY_NONE);
}

bool edit_cap_is_stat_location(int loc) {
	return std::find(kStatLocations.begin(), kStatLocations.end(), loc) !=
		   kStatLocations.end();
}

bool edit_cap_covers_location(int loc) {
	switch(loc) {
	case APPLY_HITROLL:
	case APPLY_DAMROLL:
	case APPLY_SPELLPOWER:
	case APPLY_HITNDAM:
	case APPLY_HITNSP:
	case APPLY_AC:
		return true;
	default:
		return edit_cap_is_stat_location(loc);
	}
}

struct obj_data* edit_cap_load_baseline(const struct obj_data* obj) {
	if(obj == nullptr) {
		return nullptr;
	}
#if USE_MYSQL
	return object_edit_load_baseline(obj);
#else
	/* Senza MySQL non esistono instance: la baseline e' sempre il prototipo. */
	const int rnum = real_object(ResolvePrototypeVnum(obj));
	return rnum < 0 ? nullptr : read_object(rnum, REAL);
#endif
}

EditCapChannels edit_cap_channels_from(const std::function<long(int)>& mod_of) {
	EditCapChannels c;
	const long hitndam = mod_of(APPLY_HITNDAM);
	const long hitnsp = mod_of(APPLY_HITNSP);
	c.hr = mod_of(APPLY_HITROLL) + hitndam + hitnsp;
	c.dam = mod_of(APPLY_DAMROLL) + hitndam;
	c.sp = mod_of(APPLY_SPELLPOWER) + hitnsp;
	c.armor = -mod_of(APPLY_AC);
	for(std::size_t i = 0; i < kEditCapStatCount; ++i) {
		c.stat[i] = mod_of(kStatLocations[i]);
	}
	return c;
}

EditCapChannels edit_cap_channels(const struct obj_data* obj, int skip_slot,
								  long replacement) {
	if(obj == nullptr) {
		return {};
	}
	return edit_cap_channels_from([&](int loc) noexcept {
		long sum = 0;
		for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
			if(obj->affected[i].location == loc) {
				sum += (i == skip_slot) ? replacement
										: static_cast<long>(obj->affected[i].modifier);
			}
		}
		return sum;
	});
}

EditCapPieceState edit_cap_piece_state(const EditCapChannels& current,
									   const EditCapChannels& baseline,
									   unsigned long long instance_id,
									   bool paid_malus) {
	EditCapPieceState s;
	EditCapChannels& t = s.total;
	t.hr = channel_total(current.hr, baseline.hr, paid_malus);
	t.dam = channel_total(current.dam, baseline.dam, paid_malus);
	t.sp = channel_total(current.sp, baseline.sp, paid_malus);
	t.armor = channel_total(current.armor, baseline.armor, paid_malus);
	for(std::size_t i = 0; i < kEditCapStatCount; ++i) {
		t.stat[i] = channel_total(current.stat[i], baseline.stat[i], paid_malus);
	}

	/* Lo storico broker si legge (una query per location) solo sui canali saliti:
	 * sugli altri la quota trasferimento e' comunque 0. */
	const EditCapChannels raw = edit_cap_channels_from([&](int loc) -> long {
		bool needed = false;
		switch(loc) {
		case APPLY_HITROLL:
			needed = t.hr > 0;
			break;
		case APPLY_DAMROLL:
			needed = t.dam > 0;
			break;
		case APPLY_SPELLPOWER:
			needed = t.sp > 0;
			break;
		case APPLY_HITNDAM:
			needed = t.hr > 0 || t.dam > 0;
			break;
		case APPLY_HITNSP:
			needed = t.hr > 0 || t.sp > 0;
			break;
		case APPLY_AC:
			needed = t.armor > 0;
			break;
		default:
			for(std::size_t i = 0; i < kEditCapStatCount; ++i) {
				needed = needed || (kStatLocations[i] == loc && t.stat[i] > 0);
			}
			break;
		}
		return (needed && instance_id != 0)
				   ? object_instance_sum_broker_delta(instance_id, loc)
				   : 0L;
	});

	s.transfer.hr = clamp_transfer(raw.hr, t.hr);
	s.transfer.dam = clamp_transfer(raw.dam, t.dam);
	s.transfer.sp = clamp_transfer(raw.sp, t.sp);
	s.transfer.armor = clamp_transfer(raw.armor, t.armor);
	s.delta.hr = t.hr - s.transfer.hr;
	s.delta.dam = t.dam - s.transfer.dam;
	s.delta.sp = t.sp - s.transfer.sp;
	s.delta.armor = t.armor - s.transfer.armor;
	for(std::size_t i = 0; i < kEditCapStatCount; ++i) {
		s.transfer.stat[i] = clamp_transfer(raw.stat[i], t.stat[i]);
		s.delta.stat[i] = t.stat[i] - s.transfer.stat[i];
	}
	return s;
}

EditCapPieceState edit_cap_piece_state(const struct obj_data* obj,
									   const struct obj_data* baseline) {
	if(obj == nullptr) {
		return {};
	}
	return edit_cap_piece_state(edit_cap_channels(obj), edit_cap_channels(baseline),
								obj->db_instance_id,
								IS_OBJ_STAT2(obj, ITEM2_PAID_MALUS) != 0);
}

std::vector<EditCapBreach> edit_cap_piece_breaches(const EditCapPieceState& state,
												   EditCapBudget budget,
												   const EditCapLimits& limits) {
	std::vector<EditCapBreach> out;
	const EditCapChannels& c =
		budget == EditCapBudget::Transfer ? state.transfer : state.delta;
	auto check = [&](EditCapChannel channel, int stat_location, long value, int limit) {
		if(value <= limit) {
			return;
		}
		const bool armor = channel == EditCapChannel::Armor;
		EditCapBreach b;
		b.budget = budget;
		b.channel = channel;
		b.stat_location = stat_location;
		b.value = armor ? -value : value;
		b.limit = armor ? -limit : limit;
		out.push_back(b);
	};
	check(EditCapChannel::Hitroll, 0, c.hr, limits.piece_hitroll);
	check(EditCapChannel::DamSp, 0, c.dam_sp(), limits.piece_dam_sp);
	check(EditCapChannel::Armor, 0, c.armor, limits.piece_armor);
	for(std::size_t i = 0; i < kEditCapStatCount; ++i) {
		check(EditCapChannel::Stat, kStatLocations[i], c.stat[i], limits.piece_stat[i]);
	}
	return out;
}

std::vector<EditCapBreach> edit_cap_piece_breaches(const EditCapPieceState& state,
												   const EditCapLimits& limits) {
	std::vector<EditCapBreach> out =
		edit_cap_piece_breaches(state, EditCapBudget::Delta, limits);
	const std::vector<EditCapBreach> transfer =
		edit_cap_piece_breaches(state, EditCapBudget::Transfer, limits);
	out.insert(out.end(), transfer.begin(), transfer.end());
	return out;
}

bool edit_cap_breach_touches(const EditCapBreach& breach, int loc) {
	const bool compound = loc == APPLY_HITNDAM || loc == APPLY_HITNSP;
	switch(breach.channel) {
	case EditCapChannel::DamSp:
		return compound || loc == APPLY_DAMROLL || loc == APPLY_SPELLPOWER;
	case EditCapChannel::Hitroll:
		return compound || loc == APPLY_HITROLL;
	case EditCapChannel::Armor:
		return loc == APPLY_AC;
	case EditCapChannel::Stat:
		return loc == breach.stat_location;
	}
	return false;
}

const char* edit_cap_breach_label(const EditCapBreach& breach) {
	switch(breach.channel) {
	case EditCapChannel::DamSp:
		return "Damroll/Spellpower";
	case EditCapChannel::Hitroll:
		return "Hitroll";
	case EditCapChannel::Armor:
		return "Armor";
	case EditCapChannel::Stat:
		break;
	}
	switch(breach.stat_location) {
	case APPLY_STR:
		return "Forza";
	case APPLY_DEX:
		return "Destrezza";
	case APPLY_INT:
		return "Intelligenza";
	case APPLY_WIS:
		return "Saggezza";
	case APPLY_CHR:
		return "Carisma";
	default:
		return "?";
	}
}

const char* edit_cap_budget_tag(EditCapBudget budget) {
	return budget == EditCapBudget::Transfer ? "[trasferimento]" : "[delta]";
}

long edit_cap_transfer_quota(unsigned long long instance_id, int loc) {
	if(instance_id == 0 || !edit_cap_covers_location(loc)) {
		return 0;
	}
	auto raw = [&](int l) { return object_instance_sum_broker_delta(instance_id, l); };
	long quota = 0;
	switch(loc) {
	case APPLY_AC:
		quota = -raw(APPLY_AC);
		break;
	case APPLY_HITROLL:
		quota = raw(APPLY_HITROLL) + raw(APPLY_HITNDAM) + raw(APPLY_HITNSP);
		break;
	case APPLY_DAMROLL:
		quota = raw(APPLY_DAMROLL) + raw(APPLY_HITNDAM);
		break;
	case APPLY_SPELLPOWER:
		quota = raw(APPLY_SPELLPOWER) + raw(APPLY_HITNSP);
		break;
	case APPLY_HITNDAM:
		quota = std::max(edit_cap_transfer_quota(instance_id, APPLY_HITROLL),
						 edit_cap_transfer_quota(instance_id, APPLY_DAMROLL));
		break;
	case APPLY_HITNSP:
		quota = std::max(edit_cap_transfer_quota(instance_id, APPLY_HITROLL),
						 edit_cap_transfer_quota(instance_id, APPLY_SPELLPOWER));
		break;
	default:
		quota = raw(loc);
		break;
	}
	return std::max(0L, quota);
}

bool edit_cap_lower_is_better(int loc) noexcept {
	switch(loc) {
	case APPLY_AC:
	case APPLY_SPELLFAIL:
	case APPLY_SAVE_ALL:
	case APPLY_SAVING_PARA:
	case APPLY_SAVING_ROD:
	case APPLY_SAVING_PETRI:
	case APPLY_SAVING_BREATH:
	case APPLY_SAVING_SPELL:
		return true;
	default:
		return false;
	}
}

long edit_cap_transfer_step(int loc, long running, long broker_delta,
							bool is_add) noexcept {
	switch(loc) {
	case APPLY_IMMUNE:
	case APPLY_M_IMMUNE:
	case APPLY_SUSC:
	case APPLY_SPELL:
	case APPLY_AFF2:
		return is_add ? (running | broker_delta) : (running & ~broker_delta);
	default:
		break;
	}
	const long next = is_add ? running + broker_delta : running - broker_delta;
	return edit_cap_lower_is_better(loc) ? std::min(0L, next) : std::max(0L, next);
}

bool edit_cap_owner_combat_totals(const char* owner, ToonCombatTotals& out) {
	return object_instance_owner_combat_totals(owner, out);
}

bool edit_cap_toon_exceeded(long long before, long long projected, int limit) {
	return projected > limit && projected > before;
}

} // namespace Alarmud
