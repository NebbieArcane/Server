/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#include "obj_edit_catalog.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "autoenums.hpp"
#include "constants.hpp"
#include "db.hpp"
#include "edit_caps.hpp"
#include "edit_pool.hpp"
#include "edit_system_config.hpp"
#include "flags.hpp"
#include "handler.hpp"
#include "object_instance.hpp"
#include "obj_value.hpp"
#include "edit_portal_listino.hpp"
#include "clan_symbol.hpp"
#include "procarea.hpp"
#include "spell_parser.hpp"
#include "structs.hpp"
#include "typedefs.hpp"
#include "utility.hpp"
#include "utils.hpp"

namespace Alarmud {

/**
 * Copia di lavoro per quote/apply portal: a differenza di clone_obj() (solo
 * proto + name/short/long), conserva affect, flags, valori e char_vnum dello
 * stato attuale. Senza questo il delta listino e' spesso 0 (after=proto+nuovo
 * vs before=pezzo gia' editato).
 */
[[nodiscard]] static struct obj_data* portal_clone_obj_state(struct obj_data* obj) {
	if(!obj || obj->item_number < 0) {
		return nullptr;
	}
	struct obj_data* ocopy = read_object(obj->item_number, REAL);
	if(!ocopy) {
		return nullptr;
	}

	auto replace_str = [](char*& dst, const char* src) {
		if(dst) {
			free(dst);
			dst = nullptr;
		}
		if(src) {
			dst = strdup(src);
		}
	};
	replace_str(ocopy->name, obj->name);
	replace_str(ocopy->short_description, obj->short_description);
	replace_str(ocopy->description, obj->description);
	replace_str(ocopy->action_description, obj->action_description);
	replace_str(ocopy->szForbiddenWearToChar, obj->szForbiddenWearToChar);
	replace_str(ocopy->szForbiddenWearToRoom, obj->szForbiddenWearToRoom);

	ocopy->obj_flags = obj->obj_flags;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		ocopy->affected[i] = obj->affected[i];
	}
	ocopy->char_vnum = obj->char_vnum;
	ocopy->sector = obj->sector;
	/*
	 * Owner per class_mult listino (Analyze / rune). Senza questo i clone di
	 * quote restano senza personal_owner: XP monoclasse e rune che "tolgono"
	 * un bi mai applicato (es. Charm 40 rune invece di 60).
	 */
	std::strncpy(ocopy->personal_owner, obj->personal_owner,
				 sizeof(ocopy->personal_owner) - 1);
	ocopy->personal_owner[sizeof(ocopy->personal_owner) - 1] = '\0';
	/*
	 * Conserva db_instance_id: serve a object_edit_load_baseline (create-baseline
	 * premi procarea). Non collegare l'inventario (scratch di analisi).
	 */
	ocopy->db_instance_id = obj->db_instance_id;
	ocopy->db_inventory_id = 0;
	return ocopy;
}

[[nodiscard]] static bool proto_vnum_is_tan(int vnum) noexcept {
	return vnum == TAN_BAG || vnum == TAN_SHIELD || vnum == TAN_JACKET
		   || vnum == TAN_BOOTS || vnum == TAN_GLOVES || vnum == TAN_LEGGINGS
		   || vnum == TAN_SLEEVES || vnum == TAN_HELMET || vnum == TAN_ARMOR;
}

bool object_vnum_is_tan_proto(int vnum) noexcept {
	return proto_vnum_is_tan(vnum);
}

[[nodiscard]] int sum_location_mod(const struct obj_data* obj, int location) {
	if(!obj) {
		return 0;
	}
	int tot = 0;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == location) {
			tot += obj->affected[i].modifier;
		}
	}
	return tot;
}

[[nodiscard]] int find_affect_slot_for_location(const struct obj_data* obj,
												int location) {
	if(!obj) {
		return -1;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == location) {
			return i;
		}
	}
	return -1;
}

[[nodiscard]] int find_free_affect_slot(const struct obj_data* obj) {
	if(!obj) {
		return -1;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == APPLY_NONE ||
		   obj->affected[i].location == APPLY_SKIP) {
			return i;
		}
	}
	return -1;
}

[[nodiscard]] int count_free_affect_slots(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	int free_slots = 0;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == APPLY_NONE ||
		   obj->affected[i].location == APPLY_SKIP) {
			++free_slots;
		}
	}
	return free_slots;
}

static void json_listino_pricing(Json& j, const ObjEditListinoSpec& spec) {
	/* Costo per uno step UI (es. armor step −10 → 10 MXP, non 1 MXP/punto). */
	const int abs_step = std::abs(spec.step) > 0 ? std::abs(spec.step) : 1;
	const long raw =
		spec.positive_unit_raw * static_cast<long>(abs_step) * kObjValueStorageScale;
	long mxp_w = 0;
	long mxp_f = 0;
	mxp_parts_from_xp(raw, mxp_w, mxp_f);
	j["xp_raw_per_step"] = raw;
	j["mxp_per_step"] = mxp_w;
	j["mxp_frac_per_step"] = mxp_f;
	int rn = 0;
	int rd = 1;
	long rune_step = 0;
	if(portal_listino_affect_rune(spec.location, rn, rd) && rn > 0 && rd > 0 &&
	   spec.positive_unit_raw > 0) {
		const double xp_unit =
			static_cast<double>(spec.positive_unit_raw) *
			static_cast<double>(kObjValueStorageScale);
		rune_step = static_cast<long>(std::ceil(
			static_cast<double>(raw) * static_cast<double>(rn) /
				(static_cast<double>(rd) * xp_unit) -
			1e-9));
	}
	j["rune_per_step"] = std::max(0L, rune_step);
	j["unit_raw"] = spec.positive_unit_raw;
	j["step_abs"] = abs_step;
}

[[nodiscard]] static int combat_hitroll_total(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	return sum_location_mod(obj, APPLY_HITROLL) + sum_location_mod(obj, APPLY_HITNDAM) +
		   sum_location_mod(obj, APPLY_HITNSP);
}

[[nodiscard]] static int combat_damroll_total(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	return sum_location_mod(obj, APPLY_DAMROLL) + sum_location_mod(obj, APPLY_HITNDAM);
}

[[nodiscard]] static int combat_spellpower_total(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	return sum_location_mod(obj, APPLY_SPELLPOWER) + sum_location_mod(obj, APPLY_HITNSP);
}

static bool place_affect_modifier(struct obj_data* obj, int location,
												int modifier) {
	if(modifier == 0) {
		/* Azzerare = liberare lo slot, non lasciare APPLY_X By 0. */
		const int existing = find_affect_slot_for_location(obj, location);
		if(existing >= 0) {
			obj->affected[existing].location = APPLY_NONE;
			obj->affected[existing].modifier = 0;
		}
		return true;
	}
	int slot = find_affect_slot_for_location(obj, location);
	if(slot < 0) {
		slot = find_free_affect_slot(obj);
		if(slot < 0) {
			return false;
		}
		obj->affected[slot].location = static_cast<sh_int>(location);
	}
	/* modifier e' int su obj_affected_type: NON castare a sh_int - bitvector
	 * APPLY_SPELL (es. AFF_SCRYING=67108864) andrebbero a 0 e scrub li cancella. */
	obj->affected[slot].modifier = modifier;
	return true;
}

/** Rimuove affect con modifier 0 che occupano comunque uno slot (fantasma). */
static void scrub_zero_modifier_affects(struct obj_data* obj) noexcept {
	if(!obj) {
		return;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		const int loc = obj->affected[i].location;
		if(loc == APPLY_NONE || loc == APPLY_SKIP) {
			continue;
		}
		if(obj->affected[i].modifier != 0) {
			continue;
		}
		/* Bitvector vuoto (immune/spell) o scalare a 0: libera lo slot. */
		obj->affected[i].location = APPLY_NONE;
		obj->affected[i].modifier = 0;
	}
}

void object_compact_edit_affects(struct obj_data* obj) noexcept {
	if(!obj) {
		return;
	}

	struct SavedAffect {
		int location;
		int modifier;
	};
	SavedAffect saved[MAX_OBJ_AFFECT];
	int saved_count = 0;

	int hitroll = 0;
	int damroll = 0;
	int spellpower = 0;

	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		const int loc = obj->affected[i].location;
		const int mod = obj->affected[i].modifier;
		obj->affected[i].location = APPLY_NONE;
		obj->affected[i].modifier = 0;

		switch(loc) {
		case APPLY_HITROLL:
			hitroll += mod;
			break;
		case APPLY_DAMROLL:
			damroll += mod;
			break;
		case APPLY_HITNDAM:
			hitroll += mod;
			damroll += mod;
			break;
		case APPLY_SPELLPOWER:
			spellpower += mod;
			break;
		case APPLY_HITNSP:
			hitroll += mod;
			spellpower += mod;
			break;
		case APPLY_NONE:
		case APPLY_SKIP:
			break;
		default:
			if(mod != 0 && saved_count < MAX_OBJ_AFFECT) {
				saved[saved_count].location = loc;
				saved[saved_count].modifier = mod;
				++saved_count;
			}
			break;
		}
	}

	if(hitroll > 0 && hitroll == damroll && damroll > 0) {
		place_affect_modifier(obj, APPLY_HITNDAM, hitroll);
		hitroll = 0;
		damroll = 0;
	}
	if(hitroll > 0 && hitroll == spellpower && damroll == 0) {
		place_affect_modifier(obj, APPLY_HITNSP, hitroll);
		hitroll = 0;
		spellpower = 0;
	}

	if(hitroll > 0) {
		place_affect_modifier(obj, APPLY_HITROLL, hitroll);
	}
	if(damroll > 0) {
		place_affect_modifier(obj, APPLY_DAMROLL, damroll);
	}
	if(spellpower > 0) {
		place_affect_modifier(obj, APPLY_SPELLPOWER, spellpower);
	}

	for(int i = 0; i < saved_count; ++i) {
		place_affect_modifier(obj, saved[i].location, saved[i].modifier);
	}
	scrub_zero_modifier_affects(obj);
}

/*
 * Merge combat senza slot libero: solo assi dedicati (non totali aggregati).
 * HITNDAM conta come hr>0 e apriva SPELLPOWER anche a pezzo pieno.
 */
struct ScalarCombatMergeFlags {
	bool hitndam = false;
	bool hitnsp = false;
};

[[nodiscard]] static ScalarCombatMergeFlags
scalar_combat_merge_flags(const struct obj_data* obj, int location) noexcept {
	ScalarCombatMergeFlags out;
	if(!obj) {
		return out;
	}
	const int hr_slot = sum_location_mod(obj, APPLY_HITROLL);
	const int dr_slot = sum_location_mod(obj, APPLY_DAMROLL);
	const int hr = combat_hitroll_total(obj);
	const int dr = combat_damroll_total(obj);
	const int sp = combat_spellpower_total(obj);
	/* hitroll dedicato + niente dam → si puo' unire in hit-n-dam */
	if(location == APPLY_DAMROLL && hr_slot > 0 && dr == 0) {
		out.hitndam = true;
	}
	/* damroll dedicato + niente hit → si puo' unire in hit-n-dam */
	if(location == APPLY_HITROLL && dr_slot > 0 && hr == 0) {
		out.hitndam = true;
	}
	/* hitroll dedicato + niente sp → si puo' unire in hit-n-sp */
	if(location == APPLY_SPELLPOWER && hr_slot > 0 && sp == 0) {
		out.hitnsp = true;
	}
	if(location == APPLY_HITNDAM && hr > 0 && dr > 0) {
		out.hitndam = true;
	}
	if(location == APPLY_HITNSP && hr > 0 && sp > 0) {
		out.hitnsp = true;
	}
	return out;
}

[[nodiscard]] static bool scalar_can_edit(const struct obj_data* obj, int location,
										  int free_slots) noexcept {
	if(!obj) {
		return false;
	}
	if(find_affect_slot_for_location(obj, location) >= 0) {
		return true;
	}
	if(sum_location_mod(obj, location) != 0) {
		return true;
	}
	if(free_slots > 0) {
		return true;
	}
	const auto merge = scalar_combat_merge_flags(obj, location);
	return merge.hitndam || merge.hitnsp;
}

[[nodiscard]] static bool object_has_owner_lock(const struct obj_data* obj) noexcept {
	if(!obj) {
		return false;
	}
	if(obj->personal_owner[0] != '\0') {
		return true;
	}
	return !object_instance_extract_ed_owner(obj->name).empty();
}

[[nodiscard]] bool owner_matches(const struct obj_data* obj, const char* toon_name) {
	if(!obj || !toon_name || !*toon_name) {
		return false;
	}
	/* Proto / non ancora editato: nessun ED nel name ne' personal_owner. */
	if(!object_has_owner_lock(obj)) {
		return true;
	}
	if(obj->personal_owner[0] != '\0' &&
	   strcasecmp(obj->personal_owner, toon_name) == 0) {
		return true;
	}
	const std::string ed = object_instance_extract_ed_owner(obj->name);
	return !ed.empty() && strcasecmp(ed.c_str(), toon_name) == 0;
}

[[nodiscard]] static bool is_combat_edit_location(int location) noexcept {
	switch(location) {
	case APPLY_HITROLL:
	case APPLY_DAMROLL:
	case APPLY_SPELLPOWER:
	case APPLY_HITNDAM:
	case APPLY_HITNSP:
		return true;
	default:
		return false;
	}
}

/**
 * Cap listino pezzo relativo al proto (stats +3, hit/dam +2, …).
 * Armor: pavimento = min(0, proto) + extra −40 − trasferimento (il malus del
 * proto non consuma il tetto); tetto = proto (non si peggiora).
 * Spellfail sull'oggetto: solo rimozione del malus, da proto fino a
 * min(0, proto); il bonus spellfail si compra solo sul PG.
 */
[[nodiscard]] static bool listino_uses_proto_relative_range(int location) noexcept {
	ObjEditListinoSpec spec;
	return obj_edit_listino_spec(location, spec);
}

[[nodiscard]] static int prototype_display_current(const struct obj_data* obj,
												   int location) noexcept {
	struct obj_data* baseline = object_edit_load_baseline(obj);
	if(!baseline) {
		return 0;
	}
	const int v = object_edit_display_current(baseline, location);
	extract_obj(baseline);
	return v;
}

/**
 * Proto usato per il delta listino. Hit-n-dam / hit-n-sp: se il proto ha
 * hit/dam (o hit/sp) separati e nessuno slot combinato, il proto "vero" e'
 * il max degli assi - altrimenti +1 sul combinato partiva da 0 e poteva
 * settare sotto i bonus proto.
 */
[[nodiscard]] static int listino_proto_base_for_delta(const struct obj_data* obj,
													 int location) noexcept {
	const int slot_proto = prototype_display_current(obj, location);
	if(location == APPLY_HITNDAM) {
		const int hr = prototype_display_current(obj, APPLY_HITROLL);
		const int dr = prototype_display_current(obj, APPLY_DAMROLL);
		return std::max(slot_proto, std::max(hr, dr));
	}
	if(location == APPLY_HITNSP) {
		const int hr = prototype_display_current(obj, APPLY_HITROLL);
		const int sp = prototype_display_current(obj, APPLY_SPELLPOWER);
		return std::max(slot_proto, std::max(hr, sp));
	}
	return slot_proto;
}

/**
 * Minimo totale assoluto consentito in apply (solo aumentare / unire).
 * Hit-n-dam/sp: max degli assi effettivi gia' presenti sul pezzo.
 */
[[nodiscard]] static int object_edit_apply_floor(const struct obj_data* obj,
												int location) noexcept {
	if(!obj) {
		return 0;
	}
	switch(location) {
	case APPLY_HITNDAM:
		return std::max(combat_hitroll_total(obj), combat_damroll_total(obj));
	case APPLY_HITNSP:
		return std::max(combat_hitroll_total(obj), combat_spellpower_total(obj));
	case APPLY_HITROLL:
		return combat_hitroll_total(obj);
	case APPLY_DAMROLL:
		return combat_damroll_total(obj);
	case APPLY_SPELLPOWER:
		return combat_spellpower_total(obj);
	case APPLY_AC:
	case APPLY_SPELLFAIL:
		/* Lower-is-better: gestito da listino_target_worsens_bonus. */
		return object_edit_display_current(obj, location);
	default:
		return object_edit_display_current(obj, location);
	}
}

[[nodiscard]] static bool listino_higher_is_better(int location) noexcept {
	return location != APPLY_AC && location != APPLY_SPELLFAIL;
}

[[nodiscard]] static bool listino_target_allowed(const struct obj_data* obj,
												 const ObjEditListinoSpec& spec,
												 int target_modifier,
												 std::string& err) {
	if(!listino_uses_proto_relative_range(spec.location)) {
		if(target_modifier < spec.min_total || target_modifier > spec.max_total) {
			err = std::string("valore fuori listino per ") + spec.label + " (consentito "
				  + std::to_string(spec.min_total) + "…" + std::to_string(spec.max_total)
				  + ", richiesto " + std::to_string(target_modifier) + ")";
			return false;
		}
		return true;
	}

	const int proto_val = listino_proto_base_for_delta(obj, spec.location);
	const int delta = target_modifier - proto_val;
	const int abs_step = std::abs(spec.step) > 0 ? std::abs(spec.step) : 1;

	/*
	 * Cap pezzo sul solo [delta] vs baseline: il [trasferimento] ha un budget
	 * suo, quindi alza il massimo raggiungibile invece di consumarlo.
	 * AC −40 di delta → baseline −5 e −10 da trasferimento puo' arrivare a −55.
	 * Stats: baseline + 3 + trasferimento (malus di baseline esclusi, si pagano a
	 * parte). Non si puo' peggiorare rispetto alla baseline.
	 */
	const int transfer_quota =
		static_cast<int>(edit_cap_transfer_quota(obj->db_instance_id, spec.location));
	if(spec.location == APPLY_SPELLFAIL) {
		/*
		 * Spellfail sull'oggetto: solo rimozione del malus (bonus solo sul PG).
		 * Consentito min(0, proto)…proto, senza quota trasferimento.
		 */
		const int step_base = std::min(0, proto_val);
		if(target_modifier < step_base || target_modifier > proto_val) {
			err = std::string("totale fuori listino per ") + spec.label +
				  " (consentito " + std::to_string(step_base) + "…" +
				  std::to_string(proto_val) +
				  ": sull'oggetto lo spellfail puo' solo togliere il malus fino a " +
				  std::to_string(step_base) + ", bonus solo sul PG; richiesto " +
				  std::to_string(target_modifier) + ")";
			return false;
		}
		/* Step contato da min(0, proto): il target proto resta sempre ammesso. */
		const int sf_delta = target_modifier - step_base;
		if(target_modifier != proto_val && sf_delta != 0 &&
		   (std::abs(sf_delta) % abs_step) != 0) {
			err = std::string("step non allineato per ") + spec.label + " (step " +
				  std::to_string(spec.step) + ")";
			return false;
		}
		return true;
	}
	if(spec.min_total < 0) {
		/*
		 * Armor: pavimento = min(0, baseline) + min_total − trasferimento.
		 * Il malus della baseline non consuma il tetto: proto +10 → fino a −40,
		 * proto −5 → fino a −45. Step contato da min(0, proto).
		 */
		const int step_base = std::min(0, proto_val);
		const int abs_floor = step_base + spec.min_total - transfer_quota;
		if(target_modifier < abs_floor || target_modifier > proto_val) {
			err = std::string("totale fuori listino per ") + spec.label + " (consentito "
				  + std::to_string(abs_floor) + "…" + std::to_string(proto_val)
				  + ": pavimento min(0, proto " + std::to_string(proto_val) + ") + extra "
				  + std::to_string(spec.min_total) + " + trasferimento "
				  + std::to_string(-transfer_quota) + "; richiesto "
				  + std::to_string(target_modifier) + ")";
			return false;
		}
		const int ac_delta = target_modifier - step_base;
		if(target_modifier != proto_val && ac_delta != 0 &&
		   (std::abs(ac_delta) % abs_step) != 0) {
			err = std::string("step non allineato per ") + spec.label + " (step " +
				  std::to_string(spec.step) + ")";
			return false;
		}
		return true;
	}
	else {
		/*
		 * Stats / combat a segno +: non peggiorare sotto baseline. Combat: tetto
		 * largo, i limiti effettivi (canali combinati) restano in
		 * enforce_piece_combat_wiz_caps. Altri scalari: tetto assoluto max_total.
		 */
		const bool combat = spec.location == APPLY_HITROLL ||
							spec.location == APPLY_DAMROLL ||
							spec.location == APPLY_SPELLPOWER ||
							spec.location == APPLY_HITNDAM ||
							spec.location == APPLY_HITNSP;
		int abs_hi = spec.max_total;
		if(combat) {
			const int soft_broker = spec.max_total * 2;
			const int edit_headroom = proto_val + spec.max_total + transfer_quota;
			abs_hi = std::max(soft_broker, edit_headroom);
		}
		else if(edit_cap_is_stat_location(spec.location)) {
			abs_hi = std::max(0, proto_val) + spec.max_total + transfer_quota;
		}
		const int abs_lo = std::min(proto_val, spec.min_total);
		if(target_modifier > abs_hi || target_modifier < abs_lo) {
			err = std::string("totale fuori listino per ") + spec.label + " (consentito "
				  + std::to_string(abs_lo) + "…" + std::to_string(abs_hi)
				  + " assoluti" +
				  (abs_hi != spec.max_total
					   ? (", cap edit " + std::to_string(spec.max_total) +
						  ", trasferimento " + std::to_string(transfer_quota))
					   : std::string()) +
				  ", proto " + std::to_string(proto_val) + "; richiesto " +
				  std::to_string(target_modifier) + ")";
			return false;
		}
	}

	if(delta != 0 && (std::abs(delta) % abs_step) != 0) {
		err = std::string("step non allineato per ") + spec.label + " (step "
			  + std::to_string(spec.step) + ")";
		return false;
	}
	return true;
}

/**
 * Riscrive i totali combat preservando gli altri affect.
 * Accorpamento HITNDAM/HITNSP solo se allow_merge (conferma esplicita UI):
 * altrimenti lascia HITROLL/DAMROLL/SPELLPOWER separati anche se uguali.
 * Compatta PRIMA di ripristinare non-combat: con MAX_OBJ_AFFECT=5
 * piazzare HITROLL+DAMROLL separati mangia uno slot di troppo e droppava
 * IMMUNE/SPELL in silenzio (es. hit-n-dam dopo resi+spy).
 */
[[nodiscard]] static bool rewrite_combat_totals(struct obj_data* obj, int hitroll,
												int damroll, int spellpower,
												std::string& err, bool allow_merge) {
	if(!obj) {
		err = "oggetto null";
		return false;
	}

	struct SavedAffect {
		int location;
		int modifier;
	};
	SavedAffect saved[MAX_OBJ_AFFECT];
	int saved_count = 0;

	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		const int loc = obj->affected[i].location;
		const int mod = obj->affected[i].modifier;
		obj->affected[i].location = APPLY_NONE;
		obj->affected[i].modifier = 0;

		switch(loc) {
		case APPLY_HITROLL:
		case APPLY_DAMROLL:
		case APPLY_HITNDAM:
		case APPLY_SPELLPOWER:
		case APPLY_HITNSP:
		case APPLY_NONE:
		case APPLY_SKIP:
			break;
		default:
			if(mod != 0 && saved_count < MAX_OBJ_AFFECT) {
				saved[saved_count].location = loc;
				saved[saved_count].modifier = mod;
				++saved_count;
			}
			break;
		}
	}

	int hr = hitroll;
	int dr = damroll;
	int sp = spellpower;
	auto place_or_fail = [&](int location, int modifier) -> bool {
		if(!place_affect_modifier(obj, location, modifier)) {
			err = "slot affect insufficienti per salvare combat e gli altri bonus "
				  "(max " +
				  std::to_string(MAX_OBJ_AFFECT) +
				  "): libera uno slot o unisci hit/dam";
			return false;
		}
		return true;
	};

	if(allow_merge && hr > 0 && hr == dr && dr > 0) {
		if(!place_or_fail(APPLY_HITNDAM, hr)) {
			return false;
		}
		hr = 0;
		dr = 0;
	}
	if(allow_merge && hr > 0 && hr == sp && dr == 0) {
		if(!place_or_fail(APPLY_HITNSP, hr)) {
			return false;
		}
		hr = 0;
		sp = 0;
	}
	if(hr > 0 && !place_or_fail(APPLY_HITROLL, hr)) {
		return false;
	}
	if(dr > 0 && !place_or_fail(APPLY_DAMROLL, dr)) {
		return false;
	}
	if(sp > 0 && !place_or_fail(APPLY_SPELLPOWER, sp)) {
		return false;
	}

	for(int i = 0; i < saved_count; ++i) {
		if(!place_affect_modifier(obj, saved[i].location, saved[i].modifier)) {
			err = "slot affect insufficienti: non posso mantenere tutti i bonus "
				  "non-combat dopo l'edit (max " +
				  std::to_string(MAX_OBJ_AFFECT) + " slot)";
			return false;
		}
	}

	scrub_zero_modifier_affects(obj);
	return true;
}

/**
 * Bitvector -> nomi mud separati da virgola (FIRE, BLUNT, DETECT-INVISIBLE).
 * Usa solo le tabelle constants (niente label listino IT/EN).
 */
[[nodiscard]] static std::string format_portal_bit_names(unsigned long bits,
														 const char* names[]) {
	if(!names || bits == 0UL) {
		return bits == 0UL ? std::string() : std::to_string(bits);
	}
	std::string out;
	for(unsigned long bit = 1UL; bit != 0UL; bit <<= 1) {
		if((bits & bit) == 0UL) {
			continue;
		}
		char one[MAX_STRING_LENGTH];
		one[0] = '\0';
		sprintbit(bit, names, one);
		std::string token = one;
		while(!token.empty() &&
			  (token.back() == ' ' || token.back() == '|' || token.back() == ',')) {
			token.pop_back();
		}
		while(!token.empty() &&
			  (token.front() == ' ' || token.front() == '|' || token.front() == ',')) {
			token.erase(token.begin());
		}
		if(token.empty()) {
			token = std::to_string(bit);
		}
		if(!out.empty()) {
			out += ", ";
		}
		out += token;
	}
	if(out.empty()) {
		char buf[MAX_STRING_LENGTH];
		buf[0] = '\0';
		sprintbit(bits, names, buf);
		return buf;
	}
	return out;
}

/** Etichetta umana per modifier (bitvector spell/immune, nomi spell, ecc.). */
[[nodiscard]] static std::string format_portal_affect_modifier(int loc, int mod) {
	char buf[MAX_STRING_LENGTH];
	buf[0] = '\0';
	/* Label display portal: italiano (come rt.label / headers edits). */
	switch(loc) {
	case APPLY_M_IMMUNE:
	case APPLY_IMMUNE:
	case APPLY_SUSC:
		return format_portal_bit_names(static_cast<unsigned long>(mod), immunity_names_ita);
	case APPLY_SPELL:
		return format_portal_bit_names(static_cast<unsigned long>(mod), affected_bits_ita);
	case APPLY_AFF2:
		return format_portal_bit_names(static_cast<unsigned long>(mod), affected_bits2_ita);
	case APPLY_WEAPON_SPELL:
	case APPLY_EAT_SPELL:
		if(mod >= 1) {
			const std::string sn = spell_display_name(mod, true);
			if(!sn.empty() && sn[0] != '!' && sn.compare(0, 10, "UNDEFINED(") != 0) {
				return sn;
			}
		}
		return std::to_string(mod);
	case APPLY_RACE_SLAYER:
		if(mod >= 0 && RaceName[mod] && *RaceName[mod] && *RaceName[mod] != '\n') {
			return RaceName[mod];
		}
		return std::to_string(mod);
	case APPLY_ALIGN_SLAYER:
		sprintbit(static_cast<unsigned long>(mod), gaszAlignSlayerBits, buf);
		return buf;
	case APPLY_ATTACKS: {
		char num[64];
		snprintf(num, sizeof(num), "%.1f", static_cast<double>(mod) / 10.0);
		return num;
	}
	default:
		return std::to_string(mod);
	}
}

Json object_affect_slots_json(const struct obj_data* obj) {
	Json root;
	Json slots = Json::array();
	int used = 0;
	if(!obj) {
		root["slots"] = slots;
		root["max_slots"] = MAX_OBJ_AFFECT;
		root["used"] = 0;
		root["free_count"] = MAX_OBJ_AFFECT;
		return root;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		const int loc = obj->affected[i].location;
		const int mod = obj->affected[i].modifier;
		const bool free =
			loc == APPLY_NONE || loc == APPLY_SKIP || (loc == 0 && mod == 0);
		Json s;
		s["slot"] = i;
		s["free"] = free;
		if(!free) {
			++used;
			s["location"] = loc;
			if(loc > APPLY_NONE) {
				char buf[MAX_STRING_LENGTH];
				sprinttype(loc, apply_types_ita, buf);
				/* apply_types_ita: display portal (parsing resta EN altrove). */
				s["location_name"] = buf;
			}
			s["modifier"] = mod;
			const std::string label = format_portal_affect_modifier(loc, mod);
			s["modifier_label"] = label;
			/* Retrocompat UI: immune_labels resta per RESI/IMM. */
			if(loc == APPLY_IMMUNE || loc == APPLY_M_IMMUNE || loc == APPLY_SUSC) {
				s["immune_labels"] = label;
			}
		}
		slots.push_back(s);
	}
	root["slots"] = slots;
	root["max_slots"] = MAX_OBJ_AFFECT;
	root["used"] = used;
	root["free_count"] = MAX_OBJ_AFFECT - used;
	return root;
}

static void wipe_affect_slot(struct obj_data* obj, int slot) noexcept {
	if(!obj || slot < 0 || slot >= MAX_OBJ_AFFECT) {
		return;
	}
	obj->affected[slot].location = APPLY_NONE;
	obj->affected[slot].modifier = 0;
}

/**
 * Libera lo slot listino per `location` (combat → azzera quel componente).
 * Listino: malus a 2× / effetto positivo gratis; lo slot deve risultare libero.
 */
[[nodiscard]] static bool clear_listino_affect(struct obj_data* obj, int location,
											   std::string& err) {
	if(!obj) {
		err = "oggetto null";
		return false;
	}
	if(is_combat_edit_location(location)) {
		const int before_hr = combat_hitroll_total(obj);
		const int before_dr = combat_damroll_total(obj);
		const int before_sp = combat_spellpower_total(obj);
		int hitroll = before_hr;
		int damroll = before_dr;
		int spellpower = before_sp;
		switch(location) {
		case APPLY_HITROLL:
			hitroll = 0;
			break;
		case APPLY_DAMROLL:
			damroll = 0;
			break;
		case APPLY_SPELLPOWER:
			spellpower = 0;
			break;
		case APPLY_HITNDAM:
			hitroll = 0;
			damroll = 0;
			break;
		case APPLY_HITNSP:
			hitroll = 0;
			spellpower = 0;
			break;
		default:
			break;
		}
		if(hitroll == before_hr && damroll == before_dr && spellpower == before_sp) {
			err = "nessuno slot da rimuovere";
			return false;
		}
		/* Clear: mai accorpare d'ufficio i restanti combat. */
		return rewrite_combat_totals(obj, hitroll, damroll, spellpower, err, false);
	}

	const int slot = find_affect_slot_for_location(obj, location);
	if(slot < 0) {
		err = "nessuno slot da rimuovere";
		return false;
	}
	wipe_affect_slot(obj, slot);
	return true;
}

/** AC, spellfail e saving: piu' basso = meglio (come in handler). */
[[nodiscard]] static bool listino_lower_is_better(int location) noexcept {
	return edit_cap_lower_is_better(location);
}

bool object_edit_is_saving_apply(int location) noexcept {
	return location == APPLY_SAVE_ALL || location == APPLY_SAVING_PARA ||
		   location == APPLY_SAVING_ROD || location == APPLY_SAVING_PETRI ||
		   location == APPLY_SAVING_BREATH || location == APPLY_SAVING_SPELL;
}

[[nodiscard]] static bool listino_current_is_malus(int location, int current) noexcept {
	if(listino_lower_is_better(location)) {
		return current > 0;
	}
	return current < 0;
}

bool object_edit_recovers_listino_malus(const struct obj_data* obj, int location,
									   int target_modifier, bool clear_slot) noexcept {
	if(!obj || clear_slot) {
		return false;
	}
	/* Bitfield: rimozione gratis via clear_slot, non "recupero malus" listino. */
	if(location == APPLY_IMMUNE || location == APPLY_M_IMMUNE || location == APPLY_SPELL
	   || location == APPLY_AFF2 || location == APPLY_SUSC) {
		return false;
	}
	ObjEditListinoSpec spec;
	bool pc_pool = false;
	if(!obj_edit_listino_spec(location, spec)) {
		/*
		 * Pool on_pc (HIT/MANA/MOVE/regen/SF) presente sul pezzo: stesso trattamento
		 * dei malus listino oggetto (proto / premio / procarea-reward).
		 */
		if(!obj_edit_listino_pc_pool_spec(location, spec)) {
			return false;
		}
		pc_pool = true;
	}
	const int cur = object_edit_display_current(obj, location);
	if(!listino_current_is_malus(location, cur)) {
		return false;
	}
	/* Pool: solo azzeramento completo (non si comprano bonus sull'eq). */
	if(pc_pool) {
		return target_modifier == 0;
	}
	if(listino_lower_is_better(location)) {
		/* Piu' basso = meglio (AC/spellfail/saving). */
		return target_modifier < cur;
	}
	/* Stats/combat: -3 → 0 / +1 migliora. */
	return target_modifier > cur;
}

bool object_edit_malus_crosses_to_bonus(int location, int current,
									   int target) noexcept {
	if(!listino_current_is_malus(location, current)) {
		return false;
	}
	if(listino_lower_is_better(location)) {
		/* Malus >0, bonus <0: attraversa lo zero. */
		return target < 0;
	}
	/* Stats: malus <0, bonus >0. */
	return target > 0;
}

static void portal_force_paid_malus(struct obj_data* obj) noexcept {
	if(obj) {
		SET_BIT(obj->obj_flags.extra_flags2, ITEM2_PAID_MALUS);
	}
}

[[nodiscard]] static bool listino_current_is_positive_effect(int location,
															int current) noexcept {
	if(listino_lower_is_better(location)) {
		return current < 0;
	}
	return current > 0;
}

/** true se `target` e' peggiorativo rispetto a un bonus gia' presente. */
[[nodiscard]] static bool listino_target_worsens_bonus(int location, int current,
													  int target) noexcept {
	if(!listino_current_is_positive_effect(location, current)) {
		return false;
	}
	if(listino_lower_is_better(location)) {
		/* Piu' alto = peggio (meno armor / piu' spellfail / save peggiori). */
		return target > current;
	}
	return target < current;
}

[[nodiscard]] bool apply_target_modifier(struct obj_data* obj, int location,
										 int target_modifier, std::string& err,
										 bool clear_slot = false,
										 bool allow_combat_merge = false) {
	if(!obj) {
		err = "oggetto null";
		return false;
	}
	/*
	 * Pool HIT/MANA/MOVE/regen/SF: di regola solo sul PG. Eccezioni sul pezzo:
	 * - clear gratis solo di BONUS nativi (proto / premio / qualunque pezzo);
	 * - malus pool (anche su proto/premio): recupero a pagamento (target→0, 2×).
	 */
	ObjEditListinoSpec pc_pool_spec {};
	const bool has_pc_pool_price = obj_edit_listino_pc_pool_spec(location, pc_pool_spec);
	const bool is_pool_or_save =
		edit_pool_is_pool_apply(location) || object_edit_is_saving_apply(location);
	const int pool_cur =
		is_pool_or_save ? object_edit_display_current(obj, location) : 0;
	const bool pool_malus_now =
		is_pool_or_save && listino_current_is_malus(location, pool_cur);
	const bool pool_bonus_now =
		is_pool_or_save && listino_current_is_positive_effect(location, pool_cur);
	const bool native_pool_clear = clear_slot && pool_bonus_now;
	const bool paid_pool_malus_recovery =
		has_pc_pool_price && pool_malus_now && !clear_slot &&
		object_edit_recovers_listino_malus(obj, location, target_modifier, false);
	if(edit_pool_location_blocked_on_eq(location) && !native_pool_clear &&
	   !paid_pool_malus_recovery) {
		if(clear_slot && pool_malus_now) {
			err = "per eliminare un malus pool porta il selettore a 0 (costo listino "
				  "2×); «Rimuovi slot» gratis non e' disponibile";
			return false;
		}
		err = "campo pool: edit sul personaggio, non sull'oggetto";
		return false;
	}
	if(edit_pool_resist_blocked_on_eq(location) && !clear_slot) {
		err = "resistenze: edit sul personaggio (editpool <pg> res_<tipo>), non sull'oggetto";
		return false;
	}
	if(edit_system_blocked_on_object(location, target_modifier) && !native_pool_clear &&
	   !paid_pool_malus_recovery) {
		err = "campo configurato sul personaggio";
		return false;
	}

	if(location == APPLY_IMMUNE || location == APPLY_M_IMMUNE
	   || location == APPLY_SPELL || location == APPLY_AFF2 || location == APPLY_SUSC) {
		/*
		 * Listino: rimozione effetto positivo gratis.
		 * clear_slot + bit in target_modifier: spegne quel bit; se lo slot
		 * resta a 0 lo libera (es. Res. Slash → «No, rimuovi dallo slot»).
		 */
		if(clear_slot) {
			if(target_modifier == 0) {
				err = "specifica il bit da rimuovere dallo slot";
				return false;
			}
			const int slot = find_affect_slot_for_location(obj, location);
			if(slot < 0) {
				err = "nessuno slot da rimuovere";
				return false;
			}
			if((obj->affected[slot].modifier & target_modifier) == 0) {
				err = "effetto non presente sullo slot";
				return false;
			}
			obj->affected[slot].modifier &= ~target_modifier;
			if(obj->affected[slot].modifier == 0) {
				wipe_affect_slot(obj, slot);
			}
			return true;
		}
		if(target_modifier == 0) {
			err = (location == APPLY_SPELL || location == APPLY_AFF2)
					  ? "per togliere una spell usa «No, rimuovi dallo slot»"
					  : "per togliere una resistenza/immunita' usa «No, rimuovi dallo slot»";
			return false;
		}
		const int slot = find_affect_slot_for_location(obj, location);
		if(slot >= 0) {
			obj->affected[slot].modifier |= target_modifier;
			return true;
		}
		const int free = find_free_affect_slot(obj);
		if(free < 0) {
			err = "nessuno slot affect libero";
			return false;
		}
		obj->affected[free].location = static_cast<sh_int>(location);
		obj->affected[free].modifier = target_modifier;
		return true;
	}

	ObjEditListinoSpec spec;
	bool in_listino = obj_edit_listino_spec(location, spec);
	if(!in_listino && paid_pool_malus_recovery) {
		spec = pc_pool_spec;
		in_listino = true;
	}

	/* Rimuovi slot: solo BONUS (gratis), su qualunque pezzo. I malus → selettore a 0. */
	if(clear_slot) {
		const int cur = object_edit_display_current(obj, location);
		if(native_pool_clear) {
			if(find_affect_slot_for_location(obj, location) < 0 && cur == 0) {
				err = "nessuno slot da rimuovere";
				return false;
			}
			return clear_listino_affect(obj, location, err);
		}
		if(pool_malus_now) {
			err = "per eliminare un malus pool porta il selettore a 0; "
				  "il costo e' il doppio del listino";
			return false;
		}
		if(!in_listino) {
			err = "campo non presente nel listino oggetto";
			return false;
		}
		if(listino_current_is_malus(location, cur)) {
			err = "per eliminare un malus porta il selettore a 0 (o un bonus); "
				  "il costo e' il doppio del listino e lo slot si libera";
			return false;
		}
		if(!listino_current_is_positive_effect(location, cur)) {
			err = "nessuno slot bonus da rimuovere";
			return false;
		}
		return clear_listino_affect(obj, location, err);
	}

	if(!in_listino) {
		err = "campo non presente nel listino oggetto";
		return false;
	}

	const int current_total = object_edit_display_current(obj, location);
	const int apply_floor = object_edit_apply_floor(obj, location);
	/*
	 * Bonus gia' presenti: solo aumentare (o «Rimuovi slot»).
	 * Floor combat include assi su slot separati (hitndam current=0 ma hr/dam=3).
	 */
	if(listino_target_worsens_bonus(location, current_total, target_modifier)) {
		err = "non puoi ridurre un bonus: usa «Rimuovi slot» (gratis) oppure migliora";
		return false;
	}
	if(listino_higher_is_better(location) && target_modifier < apply_floor) {
		err = std::string("non puoi sovrascrivere un bonus gia' presente (floor ")
			  + std::to_string(apply_floor) + ", richiesto "
			  + std::to_string(target_modifier)
			  + "): scegli un totale >= floor oppure «Rimuovi slot»";
		return false;
	}

	/*
	 * Target 0 su malus (es. armor +10→0): libera lo slot pagando 2×.
	 * Su bonus non arriva qui (bloccato sopra → clear_slot).
	 */
	if(target_modifier == 0) {
		if(!listino_target_allowed(obj, spec, target_modifier, err)) {
			return false;
		}
		if(is_combat_edit_location(location)) {
			std::string clear_err;
			(void)clear_listino_affect(obj, location, clear_err);
			return true;
		}
		const int slot = find_affect_slot_for_location(obj, location);
		if(slot >= 0) {
			wipe_affect_slot(obj, slot);
		}
		return true;
	}

	if(!listino_target_allowed(obj, spec, target_modifier, err)) {
		return false;
	}

	if(is_combat_edit_location(location)) {
		int hitroll = combat_hitroll_total(obj);
		int damroll = combat_damroll_total(obj);
		int spellpower = combat_spellpower_total(obj);
		switch(location) {
		case APPLY_HITROLL:
			hitroll = target_modifier;
			break;
		case APPLY_DAMROLL:
			damroll = target_modifier;
			break;
		case APPLY_SPELLPOWER:
			spellpower = target_modifier;
			break;
		case APPLY_HITNDAM:
			hitroll = target_modifier;
			damroll = target_modifier;
			break;
		case APPLY_HITNSP:
			hitroll = target_modifier;
			spellpower = target_modifier;
			break;
		default:
			break;
		}
		/* Hit-n-dam / Hit-n-sp scelti esplicitamente = merge voluto.
		 * Hit/dam/sp separati: merge solo con conferma UI (allow_combat_merge). */
		const bool merge =
			!clear_slot
			&& (allow_combat_merge || location == APPLY_HITNDAM
				|| location == APPLY_HITNSP);
		return rewrite_combat_totals(obj, hitroll, damroll, spellpower, err, merge);
	}

	int slot = find_affect_slot_for_location(obj, location);
	if(slot < 0) {
		slot = find_free_affect_slot(obj);
		if(slot < 0) {
			err = "nessuno slot affect libero";
			return false;
		}
		obj->affected[slot].location = static_cast<sh_int>(location);
	}
	obj->affected[slot].modifier = target_modifier;
	return true;
}

bool inventory_row_is_worn(int wearpos) noexcept {
	return wearpos > 0;
}

bool object_portal_allows_worn_edit(const struct obj_data* obj) noexcept {
	/* Apply/quote/options lavorano su character_inventory MySQL a PG offline:
	 * wear_pos e' solo un flag sulla riga, non eq live. Primo edit e ri-edit
	 * sono entrambi sicuri anche se indossato. */
	return obj != nullptr;
}

bool object_is_tanned(const struct obj_data* obj) noexcept {
	if(!obj) {
		return false;
	}
	if(obj->item_number >= 0 && obj->item_number <= top_of_objt
	   && proto_vnum_is_tan(obj_index[obj->item_number].iVNum)) {
		return true;
	}
	if(obj->char_vnum > 0 && proto_vnum_is_tan(obj->char_vnum)) {
		return true;
	}
	return false;
}

const char* object_portal_item_type_slug(int item_type) noexcept {
	switch(item_type) {
	case ITEM_LIGHT:
		return "light";
	case ITEM_SCROLL:
		return "scroll";
	case ITEM_WAND:
		return "wand";
	case ITEM_STAFF:
		return "staff";
	case ITEM_WEAPON:
		return "weapon";
	case ITEM_FIREWEAPON:
		return "fireweapon";
	case ITEM_MISSILE:
		return "missile";
	case ITEM_TREASURE:
		return "treasure";
	case ITEM_ARMOR:
		return "armor";
	case ITEM_POTION:
		return "potion";
	case ITEM_WORN:
		return "worn";
	case ITEM_OTHER:
		return "other";
	case ITEM_TRASH:
		return "trash";
	case ITEM_TRAP:
		return "trap";
	case ITEM_CONTAINER:
		return "container";
	case ITEM_NOTE:
		return "note";
	case ITEM_DRINKCON:
		return "drinkcon";
	case ITEM_KEY:
		return "key";
	case ITEM_FOOD:
		return "food";
	case ITEM_MONEY:
		return "money";
	case ITEM_PEN:
		return "pen";
	case ITEM_BOAT:
		return "boat";
	case ITEM_AUDIO:
		return "audio";
	case ITEM_BOARD:
		return "board";
	case ITEM_TREE:
		return "tree";
	case ITEM_ROCK:
		return "rock";
	case ITEM_M_GEM:
		return "m_gem";
	case ITEM_M_MINERAL:
		return "m_mineral";
	case ITEM_BAR:
		return "bar";
	case ITEM_JEWEL:
		return "jewel";
	case ITEM_CLAN_SYMBOL:
		return "clan_symbol";
	default:
		return nullptr;
	}
}

/**
 * Pezzo gia' in DB edits (show db / oload db = object_instance) oppure
 * personalizzato ITEM2_EDIT + EDNomeToon / personal_owner.
 * Questi possono essere ri-editati anche se [RARO]. TAN resta sempre escluso.
 */
[[nodiscard]] static bool object_portal_is_registered_edit(
	const struct obj_data* obj) noexcept {
	if(!obj) {
		return false;
	}
	if(obj->db_instance_id != 0) {
		return true;
	}
	if(IS_OBJ_STAT2(obj, ITEM2_EDIT) && object_has_owner_lock(obj)) {
		return true;
	}
	return false;
}

/**
 * Esclusioni dure:
 * - TAN: mai (ne' primo edit ne' ri-edit)
 * - HAS-GEMS / simbolo clan: mai
 * - RARO: bloccato al primo edit; permesso in ri-edit se in DB edits
 *   (object_instance) oppure ITEM2_EDIT + EDNomeToon
 */
[[nodiscard]] static bool object_portal_passes_exclusions(const struct obj_data* obj) noexcept {
	if(!obj) {
		return false;
	}
	if(object_is_tanned(obj)) {
		return false;
	}
	if(obj->obj_flags.type_flag == ITEM_CLAN_SYMBOL) {
		return false;
	}
	if(IS_OBJ_STAT2(obj, ITEM2_INSERT)) {
		return false;
	}
	if(obj->obj_flags.cost >= LIM_ITEM_COST_MIN &&
	   !object_portal_is_registered_edit(obj)) {
		return false;
	}
	return true;
}

[[nodiscard]] static bool object_portal_is_existing_edit(const struct obj_data* obj) noexcept {
	if(!obj) {
		return false;
	}
	if(object_portal_is_registered_edit(obj)) {
		return true;
	}
	if(IS_OBJ_STAT2(obj, ITEM2_EDIT)) {
		return true;
	}
	if(object_has_owner_lock(obj)) {
		return true;
	}
	return false;
}

[[nodiscard]] static bool object_portal_included(const struct obj_data* obj) noexcept {
	if(!obj) {
		return false;
	}
	const char* slug = object_portal_item_type_slug(ITEM_TYPE(obj));
	if(slug && edit_system_portal_type_always_hidden(slug)) {
		return false;
	}
	/*
	 * Pezzi gia' personalizzati / instance: restano in lista anche con
	 * categoria ITEM_* spenta (TAN escluso a monte; RARO solo se named edit).
	 */
	if(object_portal_is_existing_edit(obj)) {
		return true;
	}
	if(slug) {
		return edit_system_portal_category_enabled(slug);
	}
	return false;
}

std::string object_portal_skip_reason(const struct obj_data* obj,
									  const char* toon_name) {
	if(!obj || !toon_name || !*toon_name) {
		return "oggetto o PG non valido";
	}
	if(object_is_tanned(obj)) {
		return "conciato (skill tan)";
	}
	if(obj->obj_flags.cost >= LIM_ITEM_COST_MIN &&
	   !object_portal_is_registered_edit(obj)) {
		return "RARO";
	}
	if(obj->obj_flags.type_flag == ITEM_CLAN_SYMBOL) {
		return "simbolo clan";
	}
	if(IS_OBJ_STAT2(obj, ITEM2_INSERT)) {
		return "HAS-GEMS (insert)";
	}
	if(!owner_matches(obj, toon_name)) {
		return "owner diverso dal PG (ED/personal per altro PG)";
	}
	if(!object_portal_included(obj)) {
		const char* slug = object_portal_item_type_slug(ITEM_TYPE(obj));
		if(slug) {
			return "categoria disabilitata (staff)";
		}
		return "tipo non supportato nel portale";
	}
	return {};
}

bool object_portal_show_in_inventory_list(const struct obj_data* obj,
										  const char* toon_name) noexcept {
	(void)toon_name;
	if(!obj) {
		return false;
	}
	/*
	 * Visibilita' inventario:
	 * - TAN / HAS-GEMS / simbolo: mai
	 * - RARO senza registrazione in DB edits / EDIT+EDNomeToon: nascosto;
	 *   se in object_instance (show db) o EDIT+EDNomeToon: visibile per ri-edit
	 * - categorie staff (EDIT/instance/owner bypassano solo le categorie)
	 */
	if(!object_portal_passes_exclusions(obj)) {
		return false;
	}
	return object_portal_included(obj);
}

bool object_portal_editable(const struct obj_data* obj, const char* toon_name) noexcept {
	if(!obj || !toon_name || !*toon_name) {
		return false;
	}
	if(!object_portal_passes_exclusions(obj)) {
		return false;
	}
	if(!owner_matches(obj, toon_name)) {
		return false;
	}
	return object_portal_included(obj);
}

Json object_edit_catalog_json(const struct obj_data* obj) {
	const int free_slots = count_free_affect_slots(obj);

	Json entries = Json::array();
	const bool is_reward = procarea_obj_is_reward(obj);
	for(int i = 0; i < obj_edit_listino_scalar_count(); ++i) {
		ObjEditListinoSpec spec;
		if(!obj_edit_listino_scalar_at(i, spec)) {
			continue;
		}
		if(edit_pool_location_blocked_on_eq(spec.location)) {
			continue;
		}
		const int occupied_slot = find_affect_slot_for_location(obj, spec.location);
		const int current_total = object_edit_display_current(obj, spec.location);
		const int proto_total = prototype_display_current(obj, spec.location);
		const bool relative = listino_uses_proto_relative_range(spec.location);
		const bool has_affect = occupied_slot >= 0 || current_total != 0;
		const bool can_edit = scalar_can_edit(obj, spec.location, free_slots);
		/* can_add = solo slot libero vero; merge combat e' un flag dedicato. */
		const bool can_add = free_slots > 0 && !has_affect;
		const auto merge = scalar_combat_merge_flags(obj, spec.location);
		Json j;
		j["id"] = spec.id;
		j["label"] = spec.label;
		j["location"] = spec.location;
		j["step"] = spec.step;
		/* Il trasferimento non consuma il budget edit: sposta il fondo scala. */
		const int transfer_quota = static_cast<int>(
			edit_cap_transfer_quota(obj->db_instance_id, spec.location));
		j["min"] = spec.min_total < 0 ? spec.min_total - transfer_quota : spec.min_total;
		j["max"] = spec.max_total > 0 ? spec.max_total + transfer_quota : spec.max_total;
		j["transfer_quota"] = transfer_quota;
		j["proto"] = proto_total;
		j["proto_effective"] = listino_proto_base_for_delta(obj, spec.location);
		j["relative"] = relative;
		j["kind"] = "scalar";
		j["has_affect"] = has_affect;
		j["occupied_slot"] = occupied_slot;
		j["can_add"] = can_add;
		j["can_merge_hitndam"] = merge.hitndam && !has_affect;
		j["can_merge_hitnsp"] = merge.hitnsp && !has_affect;
		j["can_edit"] = can_edit;
		j["current"] = current_total;
		j["value_floor"] = object_edit_apply_floor(obj, spec.location);
		{
			/* Solo bonus positivi: «Rimuovi slot» gratis. Malus → selettore a 0. */
			const bool clear_positive =
				listino_current_is_positive_effect(spec.location, current_total);
			j["can_clear_slot"] = can_edit && clear_positive;
		}
		json_listino_pricing(j, spec);
		entries.push_back(j);
	}

	/*
	 * HIT/MANA/MOVE/regen/SPELLFAIL/saving sul pezzo: fuori listino oggetto
	 * (pool PG). Malus → recupero a 0 (2×). Bonus → «Rimuovi slot» gratis.
	 * Saving: polarita' come AC (negativo = meglio).
	 */
	{
		static const struct {
			int location;
			const char* id_reward;
			const char* id_native;
			const char* label_reward;
			const char* label_native;
		} native_clearables[] = {
			{APPLY_HIT, "reward.hit", "native.hit", "Hit points (nativo Dimensione)",
			 "Hit points (nativo pezzo)"},
			{APPLY_MANA, "reward.mana", "native.mana", "Mana (nativo Dimensione)",
			 "Mana (nativo pezzo)"},
			{APPLY_MOVE, "reward.move", "native.move", "Move (nativo Dimensione)",
			 "Move (nativo pezzo)"},
			{APPLY_HIT_REGEN, "reward.hit_regen", "native.hit_regen",
			 "Hit regen (nativo Dimensione)", "Hit regen (nativo pezzo)"},
			{APPLY_MANA_REGEN, "reward.mana_regen", "native.mana_regen",
			 "Mana regen (nativo Dimensione)", "Mana regen (nativo pezzo)"},
			{APPLY_MOVE_REGEN, "reward.move_regen", "native.move_regen",
			 "Move regen (nativo Dimensione)", "Move regen (nativo pezzo)"},
			{APPLY_SPELLFAIL, "reward.spellfail", "native.spellfail",
			 "Spellfail (nativo Dimensione)", "Spellfail (nativo pezzo)"},
			{APPLY_SAVE_ALL, "reward.save_all", "native.save_all",
			 "Save all (nativo Dimensione)", "Save all (nativo pezzo)"},
			{APPLY_SAVING_PARA, "reward.saving_para", "native.saving_para",
			 "Save para (nativo Dimensione)", "Save para (nativo pezzo)"},
			{APPLY_SAVING_ROD, "reward.saving_rod", "native.saving_rod",
			 "Save rod (nativo Dimensione)", "Save rod (nativo pezzo)"},
			{APPLY_SAVING_PETRI, "reward.saving_petri", "native.saving_petri",
			 "Save petri (nativo Dimensione)", "Save petri (nativo pezzo)"},
			{APPLY_SAVING_BREATH, "reward.saving_breath", "native.saving_breath",
			 "Save breath (nativo Dimensione)", "Save breath (nativo pezzo)"},
			{APPLY_SAVING_SPELL, "reward.saving_spell", "native.saving_spell",
			 "Save spell (nativo Dimensione)", "Save spell (nativo pezzo)"},
		};
		for(const auto& rc : native_clearables) {
			const int occupied_slot = find_affect_slot_for_location(obj, rc.location);
			const int current_total = object_edit_display_current(obj, rc.location);
			if(occupied_slot < 0 && current_total == 0) {
				continue;
			}
			ObjEditListinoSpec pc_spec {};
			const bool is_malus = listino_current_is_malus(rc.location, current_total);
			const bool is_bonus =
				listino_current_is_positive_effect(rc.location, current_total);
			const bool priced_pool_malus =
				is_malus && obj_edit_listino_pc_pool_spec(rc.location, pc_spec);
			Json j;
			j["id"] = is_reward ? rc.id_reward : rc.id_native;
			j["label"] = is_reward ? rc.label_reward : rc.label_native;
			j["location"] = rc.location;
			j["proto"] = current_total;
			j["relative"] = false;
			j["kind"] = "scalar";
			j["has_affect"] = true;
			j["occupied_slot"] = occupied_slot;
			j["can_add"] = false;
			j["current"] = current_total;
			if(priced_pool_malus) {
				j["step"] = pc_spec.step;
				j["min"] = 0;
				j["max"] = 0;
				j["clear_only"] = false;
				j["can_edit"] = true;
				j["can_clear_slot"] = false;
				j["paid_malus_pool"] = true;
				json_listino_pricing(j, pc_spec);
				j["hint"] =
					"Malus pool sul pezzo (proto/premio): porta a 0 (costo listino 2×)";
			}
			else if(is_bonus) {
				j["step"] = 1;
				j["min"] = current_total;
				j["max"] = current_total;
				j["clear_only"] = true;
				j["can_edit"] = true;
				j["can_clear_slot"] = true;
				j["mxp_per_step"] = 0;
				j["rune_per_step"] = 0;
				j["hint"] =
					is_reward
						? "Bonus nativo del premio: puoi solo liberare lo slot (gratis)"
						: "Bonus nativo del pezzo (pool): puoi solo liberare lo slot "
						  "(gratis), non modificarlo qui";
			}
			else {
				/* Ne' malus listino ne' bonus (es. saving senza prezzo): solo info. */
				j["step"] = 1;
				j["min"] = current_total;
				j["max"] = current_total;
				j["clear_only"] = true;
				j["can_edit"] = false;
				j["can_clear_slot"] = false;
				j["mxp_per_step"] = 0;
				j["rune_per_step"] = 0;
				j["hint"] = "Affect nativo non editabile da portale";
			}
			entries.push_back(j);
		}
	}

	/*
	 * Resistenze (APPLY_IMMUNE) ≠ Immunita' (APPLY_M_IMMUNE).
	 * Non in vendita sull'eq (editpool PG); sotto solo clear se presenti.
	 */
	static const struct {
		unsigned bit;
		const char* slug;
		const char* label;
	} listino_resists[] = {
		/* Spell resistances */
		{IMM_ACID, "acid", "Acid Resistance"},
		{IMM_ELEC, "elec", "Lightning Resistance"},
		{IMM_FIRE, "fire", "Fire Resistance"},
		{IMM_COLD, "cold", "Cold Resistance"},
		{IMM_ENERGY, "energy", "Force Resistance"},
		{IMM_DRAIN, "drain", "Necrotic Resistance"},
		{IMM_HOLD, "hold", "Hold Resistance"},
		{IMM_POISON, "poison", "Poison Resistance"},
		/* Physical resistances */
		{IMM_SLASH, "slash", "Slashing Resistance"},
		{IMM_PIERCE, "pierce", "Piercing Resistance"},
		{IMM_BLUNT, "blunt", "Bludgeoning Resistance"},
	};
	/*
	 * Resistenze/immunita': non piu' in vendita sull'eq (editpool sul PG).
	 * Solo bit gia' presenti → clear gratis (apply consente clear_slot).
	 */
	for(const auto& r : listino_resists) {
		const int immune_bits = object_immune_current_bits(obj);
		const bool has_affect = (immune_bits & static_cast<int>(r.bit)) != 0;
		if(!has_affect) {
			continue;
		}
		const int imm_slot = find_affect_slot_for_location(obj, APPLY_IMMUNE);
		Json j;
		j["id"] = std::string("resist.") + r.slug;
		j["label"] = r.label;
		j["location"] = APPLY_IMMUNE;
		j["immune_bit"] = r.bit;
		j["kind"] = "immune";
		j["listino_group"] = "resistance";
		j["has_affect"] = true;
		j["current"] = 1;
		j["occupied_slot"] = imm_slot;
		j["can_add"] = false;
		j["can_edit"] = true;
		j["can_clear_slot"] = true;
		j["clear_only"] = true;
		j["mxp_per_step"] = 0;
		j["rune_per_step"] = 0;
		j["hint"] =
			"Resistenza sull'eq: solo rimozione gratis; nuove resistenze si "
			"comprano sul personaggio (editpool)";
		entries.push_back(j);
	}

	/* Immunita' Concesse - solo clear se gia' presenti (niente vendita su eq). */
	static const struct {
		unsigned bit;
		const char* slug;
		const char* label;
	} listino_immunities[] = {
		{IMM_DRAIN, "drain", "Necrotic Immunity"},
		{IMM_CHARM, "charm", "Charm Immunity"},
		{IMM_POISON, "poison", "Poison Immunity"},
	};
	for(const auto& r : listino_immunities) {
		const int bits = object_m_immune_current_bits(obj);
		const bool has_affect = (bits & static_cast<int>(r.bit)) != 0;
		if(!has_affect) {
			continue;
		}
		const int slot = find_affect_slot_for_location(obj, APPLY_M_IMMUNE);
		Json j;
		j["id"] = std::string("immunity.") + r.slug;
		j["label"] = r.label;
		j["location"] = APPLY_M_IMMUNE;
		j["immune_bit"] = r.bit;
		j["kind"] = "m_immune";
		j["listino_group"] = "immunity";
		j["has_affect"] = true;
		j["current"] = 1;
		j["occupied_slot"] = slot;
		j["can_add"] = false;
		j["can_edit"] = true;
		j["can_clear_slot"] = true;
		j["clear_only"] = true;
		j["mxp_per_step"] = 0;
		j["rune_per_step"] = 0;
		j["hint"] =
			"Immunita' sull'eq: solo rimozione gratis; nuove immunita'/resi "
			"si comprano sul personaggio (editpool)";
		entries.push_back(j);
	}

	/* Spell editabili - listino https://www.nebbiearcane.it/listino-edits/
	 * Spy = AFF_SCRYING (APPLY_SPELL); Danger Sense = AFF2_DANGER_SENSE (APPLY_AFF2). */
	static const struct {
		int location;
		unsigned long bit;
		const char* slug;
		const char* label;
		long mxp;
		long rune;
	} spell_edits[] = {
		{APPLY_SPELL, AFF_TELEPATHY, "telepathy", "Telepathy", 50, 70},
		{APPLY_SPELL, AFF_GLOBE_DARKNESS, "darkness", "Darkness", 50, 70},
		{APPLY_SPELL, AFF_WATERBREATH, "waterbreath", "Waterbreath", 50, 70},
		{APPLY_SPELL, AFF_TRUE_SIGHT, "true_sight", "True Sight", 50, 70},
		{APPLY_SPELL, AFF_INVISIBLE, "invisibility", "Invisibility", 30, 70},
		{APPLY_SPELL, AFF_SENSE_LIFE, "sense_life", "Sense Life", 50, 70},
		{APPLY_AFF2, AFF2_DANGER_SENSE, "danger_sense", "Psionic Danger Sense", 150, 180},
		{APPLY_SPELL, AFF_SCRYING, "spy", "Spy", 150, 180},
		{APPLY_SPELL, AFF_PROTECT_FROM_EVIL, "prot_evil", "Protection from Evil", 50, 70},
		{APPLY_SPELL, AFF_FLYING, "fly", "Fly", 50, 70},
	};
	for(const auto& sp : spell_edits) {
		const int bits = sum_location_mod(obj, sp.location);
		const int sp_slot = find_affect_slot_for_location(obj, sp.location);
		const bool has_affect = (bits & static_cast<int>(sp.bit)) != 0;
		const bool can_add = !has_affect && (sp_slot >= 0 || free_slots > 0);
		Json j;
		j["id"] = std::string("spell.") + sp.slug;
		j["label"] = sp.label;
		j["location"] = sp.location;
		j["spell_bit"] = sp.bit;
		j["kind"] = "spell";
		j["has_affect"] = has_affect;
		j["current"] = has_affect ? 1 : 0;
		j["occupied_slot"] = sp_slot;
		j["can_add"] = can_add;
		j["can_edit"] = has_affect || can_add;
		j["can_clear_slot"] = has_affect;
		j["can_remove"] = has_affect;
		j["mxp_per_step"] = sp.mxp;
		j["rune_per_step"] = sp.rune;
		entries.push_back(j);
	}

	/* Flag ARTIFACT: solo su pezzo pulito (niente EDIT, niente PERSONAL).
	 * Gia' Artifact: resta com'e'. XP oppure rune (slider). */
	{
		const bool is_artifact = IS_OBJ_STAT(obj, ITEM_IMMUNE);
		const bool dirty_piece =
			!is_artifact &&
			(IS_OBJ_STAT2(obj, ITEM2_EDIT) || IS_OBJ_STAT2(obj, ITEM2_PERSONAL));
		const bool can_add_artifact = !is_artifact && !dirty_piece;
		const long art_xp =
			can_add_artifact
				? EditArtifactFlagListinoCost(const_cast<struct obj_data*>(obj))
				: 0L;
		Json j;
		j["id"] = "artifact";
		j["label"] = "Artifact";
		j["kind"] = "flag";
		j["flag"] = "artifact";
		j["location"] = 0;
		j["current"] = is_artifact ? 1 : 0;
		j["has_affect"] = is_artifact;
		j["occupied_slot"] = -1;
		j["can_add"] = can_add_artifact;
		j["can_edit"] = can_add_artifact;
		j["can_remove"] = false;
		j["xp_raw"] = art_xp;
		{
			long mxp_w = 0;
			long mxp_f = 0;
			mxp_parts_from_xp(art_xp, mxp_w, mxp_f);
			j["mxp"] = mxp_w;
			j["mxp_frac"] = mxp_f;
		}
		j["waive_artifact_fee"] = 0;
		j["clean_for_artifact"] = (!is_artifact && !dirty_piece) ? 1 : 0;
		/* Max rune alternative (slider), non un costo extra obbligatorio. */
		const int art_runes =
			can_add_artifact ? EditArtifactFlagListinoRunes() : 0;
		j["pq"] = art_runes;
		j["rune_listino"] = art_runes;
		j["hint"] = is_artifact
						? "Permanente. Gli edit affect successive usano il listino "
						  "(artifact_mult sul pezzo/pacchetto)."
						: dirty_piece
							  ? "Artifact si puo aggiungere solo su un pezzo pulito, "
								"senza EDIT e senza PERSONAL. Dopo il primo edit non "
								"si puo aggiungere."
							  : "Costo listino (100 MXP base x class_mult), oppure fino a "
								"100 rune in alternativa (senza class_mult), con lo slider. "
								"Si puo mettere da solo o insieme agli affect, solo sul "
								"primo edit. Con affect nello stesso pacchetto il flag e' "
								"gratis e gli affect hanno il +50%.";
		entries.push_back(j);
	}

	return entries;
}

int object_affect_current_modifier(const struct obj_data* obj, int location) noexcept {
	return sum_location_mod(obj, location);
}

int object_edit_display_current(const struct obj_data* obj, int location) noexcept {
	if(!obj) {
		return 0;
	}
	switch(location) {
	case APPLY_HITROLL:
		return combat_hitroll_total(obj);
	case APPLY_DAMROLL:
		return combat_damroll_total(obj);
	case APPLY_SPELLPOWER:
		return combat_spellpower_total(obj);
	case APPLY_HITNDAM:
		/* Solo lo slot combinato reale: hit/dam separati uguali restano distinti
		 * finche' il giocatore non conferma l'accorpamento. */
		return sum_location_mod(obj, APPLY_HITNDAM);
	case APPLY_HITNSP:
		return sum_location_mod(obj, APPLY_HITNSP);
	default:
		return sum_location_mod(obj, location);
	}
}

int object_immune_current_bits(const struct obj_data* obj) noexcept {
	return sum_location_mod(obj, APPLY_IMMUNE);
}

int object_m_immune_current_bits(const struct obj_data* obj) noexcept {
	return sum_location_mod(obj, APPLY_M_IMMUNE);
}

int object_susc_current_bits(const struct obj_data* obj) noexcept {
	return sum_location_mod(obj, APPLY_SUSC);
}

int object_spell_current_bits(const struct obj_data* obj) noexcept {
	return sum_location_mod(obj, APPLY_SPELL);
}

int object_aff2_current_bits(const struct obj_data* obj) noexcept {
	return sum_location_mod(obj, APPLY_AFF2);
}

bool object_edit_location_affects_dam(int location) noexcept {
	return location == APPLY_DAMROLL || location == APPLY_HITNDAM;
}

bool object_edit_location_affects_spellpower(int location) noexcept {
	return location == APPLY_SPELLPOWER || location == APPLY_HITNSP;
}

bool object_edit_location_affects_hitroll(int location) noexcept {
	return location == APPLY_HITROLL || location == APPLY_HITNDAM ||
		   location == APPLY_HITNSP;
}

bool object_edit_location_affects_spellfail(int location) noexcept {
	return location == APPLY_SPELLFAIL;
}

int object_edit_damroll_total(const struct obj_data* obj) noexcept {
	return combat_damroll_total(obj);
}

int object_edit_spellpower_total(const struct obj_data* obj) noexcept {
	return combat_spellpower_total(obj);
}

int object_edit_hitroll_total(const struct obj_data* obj) noexcept {
	return combat_hitroll_total(obj);
}

[[nodiscard]] static int resolve_edit_prototype_vnum(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	int iVNum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
	const bool useOriginal =
		(IS_OBJ_STAT2(obj, ITEM2_PERSONAL) || IS_OBJ_STAT2(obj, ITEM2_EDIT)) &&
		obj->char_vnum > 0 && static_cast<int>(obj->char_vnum) != iVNum;
	if(useOriginal) {
		return static_cast<int>(obj->char_vnum);
	}
	/* object_instance: prefer base world vnum when available. */
	const int base = object_instance_resolve_base_vnum(obj);
	if(base > 0) {
		return base;
	}
	return iVNum;
}

int object_edit_damroll_edited_delta(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	const int cur = combat_damroll_total(obj);
	struct obj_data* baseline = object_edit_load_baseline(obj);
	if(!baseline) {
		return 0;
	}
	const int base = combat_damroll_total(baseline);
	extract_obj(baseline);
	return std::max(0, cur - base);
}

int object_edit_spellpower_edited_delta(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	const int cur = combat_spellpower_total(obj);
	struct obj_data* baseline = object_edit_load_baseline(obj);
	if(!baseline) {
		return 0;
	}
	const int base = combat_spellpower_total(baseline);
	extract_obj(baseline);
	return std::max(0, cur - base);
}

int object_edit_spellfail_total(const struct obj_data* obj) noexcept {
	return sum_location_mod(obj, APPLY_SPELLFAIL);
}

int object_edit_spellfail_prototype_total(const struct obj_data* obj) noexcept {
	struct obj_data* baseline = object_edit_load_baseline(obj);
	if(!baseline) {
		return 0;
	}
	const int base = sum_location_mod(baseline, APPLY_SPELLFAIL);
	extract_obj(baseline);
	return base;
}

int object_edit_spellfail_edited_delta(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	/* Piu' negativo = piu' edit: baseline 0, current −20 → delta 20. */
	const int cur = sum_location_mod(obj, APPLY_SPELLFAIL);
	struct obj_data* baseline = object_edit_load_baseline(obj);
	if(!baseline) {
		return 0;
	}
	const int base = sum_location_mod(baseline, APPLY_SPELLFAIL);
	extract_obj(baseline);
	return std::max(0, base - cur);
}

int object_edit_hitroll_edited_delta(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	const int cur = combat_hitroll_total(obj);
	struct obj_data* baseline = object_edit_load_baseline(obj);
	if(!baseline) {
		return 0;
	}
	const int base = combat_hitroll_total(baseline);
	extract_obj(baseline);
	return std::max(0, cur - base);
}

int object_edit_damroll_prototype_total(const struct obj_data* obj) noexcept {
	if(!obj) {
		return 0;
	}
	struct obj_data* baseline = object_edit_load_baseline(obj);
	if(!baseline) {
		return 0;
	}
	const int base = combat_damroll_total(baseline);
	extract_obj(baseline);
	return base;
}

int object_edit_prototype_vnum(const struct obj_data* obj) noexcept {
	return resolve_edit_prototype_vnum(obj);
}

bool object_edit_counts_toward_combat_budget(const struct obj_data* obj,
											 const char* toon_name) noexcept {
	if(!obj || !toon_name || !*toon_name) {
		return false;
	}
	if(!IS_OBJ_STAT2(obj, ITEM2_EDIT)) {
		return false;
	}
	/* Simbolo di clan: dam/sp non entrano nei tetti edit di nessun toon. */
	if(clan_symbol_is_obj(obj) || obj->obj_flags.type_flag == ITEM_CLAN_SYMBOL) {
		return false;
	}
	/* Deve essere dell'owner (personal_owner o keyword ED<nome>). */
	if(obj->personal_owner[0] != '\0') {
		return strcasecmp(obj->personal_owner, toon_name) == 0;
	}
	const std::string ed = object_instance_extract_ed_owner(obj->name);
	return !ed.empty() && strcasecmp(ed.c_str(), toon_name) == 0;
}

ObjEditCombatWizCaps object_edit_combat_wiz_caps(const struct obj_data* obj) noexcept {
	ObjEditCombatWizCaps out {};
	struct obj_data* baseline = edit_cap_load_baseline(obj);
	if(!baseline) {
		return out;
	}
	const EditCapPieceState s = edit_cap_piece_state(obj, baseline);
	extract_obj(baseline);
	out.hr_full = static_cast<int>(std::max(0L, s.total.hr));
	out.dam_full = static_cast<int>(std::max(0L, s.total.dam));
	out.sp_full = static_cast<int>(std::max(0L, s.total.sp));
	out.hr_broker = static_cast<int>(s.transfer.hr);
	out.dam_broker = static_cast<int>(s.transfer.dam);
	out.sp_broker = static_cast<int>(s.transfer.sp);
	return out;
}

[[nodiscard]] static bool location_touches_piece_combat_caps(int location) noexcept {
	return location == APPLY_HITROLL || location == APPLY_DAMROLL ||
		   location == APPLY_SPELLPOWER || location == APPLY_HITNDAM ||
		   location == APPLY_HITNSP;
}

/**
 * Tetti pezzo combat sul solo [delta] (hitroll e dam+sp, edit_caps).
 * I [trasferimento] broker restano fuori (budget separato).
 */
[[nodiscard]] static bool enforce_piece_combat_wiz_caps(
	const struct obj_data* after_obj, std::string& err,
	const struct obj_data* baseline) {
	if(!after_obj || !baseline) {
		return true;
	}
	const EditCapPieceState s = edit_cap_piece_state(after_obj, baseline);
	for(const EditCapBreach& b :
		edit_cap_piece_breaches(s, EditCapBudget::Delta, edit_cap_limits())) {
		if(b.channel == EditCapChannel::Hitroll) {
			err = "tetto hitroll delta per pezzo superato (" + std::to_string(b.value) +
				  "/" + std::to_string(b.limit) + "; esclusi trasferimenti broker +" +
				  std::to_string(s.transfer.hr) + ")";
			return false;
		}
		if(b.channel == EditCapChannel::DamSp) {
			err = "tetto dam+spellpower delta per pezzo superato (" +
				  std::to_string(b.value) + "/" + std::to_string(b.limit) +
				  "; dam delta +" + std::to_string(std::max(0L, s.delta.dam)) +
				  " sp delta +" + std::to_string(std::max(0L, s.delta.sp)) +
				  "; esclusi trasferimenti broker dam +" +
				  std::to_string(s.transfer.dam) + " sp +" +
				  std::to_string(s.transfer.sp) + ")";
			return false;
		}
		/* Armor e stats: gia' limitati da listino_target_allowed. */
	}
	return true;
}

/** Tetto personaggio DAM+SP combinato <= 30 (come EditAffectBroker). */
[[nodiscard]] static bool enforce_char_dam_sp_budget(
	const struct obj_data* after_obj, int other_edited_dam, int other_edited_sp,
	std::string& err, const struct obj_data* frozen_baseline = nullptr) {
	if(!after_obj) {
		return true;
	}
	if(other_edited_dam < 0 && other_edited_sp < 0) {
		return true;
	}
	const int od = other_edited_dam < 0 ? 0 : other_edited_dam;
	const int os = other_edited_sp < 0 ? 0 : other_edited_sp;
	int piece_dam = 0;
	int piece_sp = 0;
	if(frozen_baseline) {
		piece_dam = std::max(
			0, combat_damroll_total(after_obj) - combat_damroll_total(frozen_baseline));
		piece_sp = std::max(0, combat_spellpower_total(after_obj) -
								   combat_spellpower_total(frozen_baseline));
	}
	else {
		piece_dam = object_edit_damroll_edited_delta(after_obj);
		piece_sp = object_edit_spellpower_edited_delta(after_obj);
	}
	const int total = od + os + piece_dam + piece_sp;
	const int cap = edit_cap_limits().pc_dam_sp;
	if(total > cap) {
		err = "tetto DAM+SP personaggio superato (" + std::to_string(total) + "/"
			  + std::to_string(cap) + "; altri pezzi dam +"
			  + std::to_string(od) + " sp +" + std::to_string(os) + ", questo pezzo dam +"
			  + std::to_string(piece_dam) + " sp +" + std::to_string(piece_sp)
			  + " vs baseline; hit-n-dam conta come dam, hit-n-sp come spellpower)";
		return false;
	}
	return true;
}

/**
 * Tetto personaggio hitroll (delta + trasferimento, come EditAffectBroker).
 * Blocca solo se l'edit alza l'hitroll: chi e' gia' oltre puo' ancora toccare
 * il pezzo (es. hit-n-dam al posto di hitroll) senza peggiorare.
 */
[[nodiscard]] static bool enforce_char_hitroll_budget(
	const struct obj_data* before_obj, const struct obj_data* after_obj,
	int other_edited_hr, std::string& err, const struct obj_data* baseline) {
	if(other_edited_hr < 0 || !before_obj || !after_obj || !baseline) {
		return true;
	}
	const int base = combat_hitroll_total(baseline);
	const int piece_before = std::max(0, combat_hitroll_total(before_obj) - base);
	const int piece_after = std::max(0, combat_hitroll_total(after_obj) - base);
	const int total = other_edited_hr + piece_after;
	const int cap = edit_cap_limits().pc_hitroll;
	if(edit_cap_toon_exceeded(other_edited_hr + piece_before, total, cap)) {
		err = "tetto hitroll personaggio superato (" + std::to_string(total) + "/" +
			  std::to_string(cap) + "; altri pezzi +" + std::to_string(other_edited_hr) +
			  ", questo pezzo +" + std::to_string(piece_after) +
			  " vs baseline; contano anche hit-n-dam e hit-n-sp)";
		return false;
	}
	return true;
}

[[nodiscard]] static bool enforce_char_spellfail_budget(const struct obj_data* after_obj,
														int other_edited_sf,
														std::string& err) {
	if(other_edited_sf < 0 || !after_obj) {
		return true;
	}
	const int piece_sf = object_edit_spellfail_edited_delta(after_obj);
	const int total = other_edited_sf + piece_sf;
	if(total > kObjEditMaxSpellfailEditableTotal) {
		err = "tetto spellfail editabile personaggio superato (" +
			  std::to_string(total) + "/" +
			  std::to_string(kObjEditMaxSpellfailEditableTotal)
			  + "; altri pezzi EDIT +" + std::to_string(other_edited_sf)
			  + ", questo pezzo +" + std::to_string(piece_sf) + " vs proto)";
		return false;
	}
	return true;
}

bool object_quote_affect_target(struct obj_data* obj, int location, int target_modifier,
								long& xp_raw, int& pq, std::string& err,
								int other_worn_edited_dam, int other_worn_edited_sp,
								bool clear_slot, int other_owned_edited_spellfail,
								bool allow_combat_merge, ObjEditMalusSplit* split_out,
								int other_owned_edited_hr) {
	if(split_out) {
		*split_out = {};
	}
	if(!obj) {
		err = "oggetto null";
		return false;
	}
	/*
	 * ITEM2_PAID_MALUS: senza flag AnalyzeObjEdit ignora i malus (NonNeg) e il
	 * recupero costerebbe 0. Se l'edit recupera un malus (o il pezzo ha gia' il
	 * flag), forziamo PAID_MALUS sui clone di analisi cosi' diff.valore include
	 * la tariffa 2× e, in un solo posto, class_mult + Artifact +50%.
	 */
	const bool recovers_malus =
		object_edit_recovers_listino_malus(obj, location, target_modifier, clear_slot);
	const bool use_paid_malus =
		IS_OBJ_STAT2(obj, ITEM2_PAID_MALUS) || recovers_malus;

	/*
	 * Baseline congelata prima dell'edit: per premi senza instance gli affect
	 * vivi sono la baseline sospesa; dopo la mutazione del clone non vanno
	 * rilette da object_edit_load_baseline(clone).
	 */
	struct obj_data* frozen_baseline = object_edit_load_baseline(obj);
	if(!frozen_baseline) {
		err = "baseline pezzo non disponibile";
		return false;
	}
	/*
	 * Artifact gia' sul pezzo o pending_artifact (portal setta ITEM_IMMUNE prima
	 * della quote): allinea il flag anche sulla baseline cosi' Analyze non
	 * addebita il costo standalone del flag nel before. Altrimenti
	 * after(affect×1.5) − before(artifact_cost) azzera immunita' economiche
	 * (es. Charm 60 MXP) e sottostima drain/poison.
	 */
	if(IS_OBJ_STAT(obj, ITEM_IMMUNE)) {
		SET_BIT(frozen_baseline->obj_flags.extra_flags, ITEM_IMMUNE);
	}

	struct obj_data* clone = portal_clone_obj_state(obj);
	if(!clone) {
		extract_obj(frozen_baseline);
		err = "impossibile clonare oggetto";
		return false;
	}
	if(use_paid_malus) {
		portal_force_paid_malus(clone);
	}
	if(!apply_target_modifier(clone, location, target_modifier, err, clear_slot,
							  allow_combat_merge)) {
		extract_obj(clone);
		extract_obj(frozen_baseline);
		return false;
	}
	if(location_touches_piece_combat_caps(location)
	   && !enforce_piece_combat_wiz_caps(clone, err, frozen_baseline)) {
		extract_obj(clone);
		extract_obj(frozen_baseline);
		return false;
	}
	if((object_edit_location_affects_dam(location)
		|| object_edit_location_affects_spellpower(location))
	   && !enforce_char_dam_sp_budget(clone, other_worn_edited_dam,
									  other_worn_edited_sp, err, frozen_baseline)) {
		extract_obj(clone);
		extract_obj(frozen_baseline);
		return false;
	}
	if(object_edit_location_affects_hitroll(location)
	   && !enforce_char_hitroll_budget(obj, clone, other_owned_edited_hr, err,
									   frozen_baseline)) {
		extract_obj(clone);
		extract_obj(frozen_baseline);
		return false;
	}
	if(object_edit_location_affects_spellfail(location)
	   && !enforce_char_spellfail_budget(clone, other_owned_edited_spellfail, err)) {
		extract_obj(clone);
		extract_obj(frozen_baseline);
		return false;
	}

	/*
	 * Recupero malus: 2× sul tratto fino a 0. Se il target e' un bonus oltre
	 * lo zero (AC +10→−10), spezza: 2×(cur→0) + 1×(0→target).
	 */
	if(recovers_malus) {
		const int cur = object_edit_display_current(obj, location);
		pq = 0;
		if(!clear_slot &&
		   object_edit_malus_crosses_to_bonus(location, cur, target_modifier)) {
			/* Malus→0 a tariffa 2× (helper); 0→bonus a 1×. Artifact solo se flag. */
			const long malus_xp = EditAffectDeltaListinoCost(
				obj, location, 0 - cur, /*apply_malus_tariff=*/true);

			struct obj_data* mid = portal_clone_obj_state(obj);
			if(!mid) {
				extract_obj(clone);
				extract_obj(frozen_baseline);
				err = "impossibile clonare oggetto";
				return false;
			}
			std::string mid_err;
			if(!apply_target_modifier(mid, location, 0, mid_err, false, false)) {
				extract_obj(mid);
				extract_obj(clone);
				extract_obj(frozen_baseline);
				err = mid_err.empty() ? "impossibile azzerare malus in quote" : mid_err;
				return false;
			}
			portal_force_paid_malus(mid);
			/* mid e' a 0: target_modifier e' il delta numerico del bonus. */
			const long bonus_xp = EditAffectDeltaListinoCost(
				mid, location, target_modifier, /*apply_malus_tariff=*/false);
			extract_obj(mid);

			xp_raw = std::max(0L, malus_xp) + std::max(0L, bonus_xp);
			if(split_out) {
				split_out->active = true;
				split_out->malus_xp_raw = std::max(0L, malus_xp);
				split_out->bonus_xp_raw = std::max(0L, bonus_xp);
				split_out->from = cur;
				split_out->to = target_modifier;
			}
			extract_obj(clone);
			extract_obj(frozen_baseline);
			return true;
		}

		const int delta_mod = target_modifier - cur;
		xp_raw = EditAffectDeltaListinoCost(obj, location, delta_mod,
										   /*apply_malus_tariff=*/true);
		extract_obj(clone);
		extract_obj(frozen_baseline);
		return true;
	}

	struct obj_data* before_obj = portal_clone_obj_state(obj);
	if(!before_obj) {
		extract_obj(clone);
		extract_obj(frozen_baseline);
		err = "impossibile clonare oggetto";
		return false;
	}
	if(use_paid_malus) {
		portal_force_paid_malus(before_obj);
	}
	const ObjEditAnalysis before =
		AnalyzeObjEditAgainst(before_obj, frozen_baseline, true);
	extract_obj(before_obj);

	const ObjEditAnalysis after =
		AnalyzeObjEditAgainst(clone, frozen_baseline, true);
	extract_obj(clone);
	extract_obj(frozen_baseline);

	/* diff.valore e' gia' scalato e include class_mult + Artifact. */
	xp_raw = std::max(0L, after.diff.valore - before.diff.valore);
	pq = std::max(0, after.diff.rune - before.diff.rune);
	return true;
}

bool object_apply_affect_target(struct obj_data* obj, int location, int target_modifier,
								std::string& err, int other_worn_edited_dam,
								int other_worn_edited_sp, bool clear_slot,
								int other_owned_edited_spellfail,
								bool allow_combat_merge, int other_owned_edited_hr) {
	if(!obj) {
		err = "oggetto null";
		return false;
	}
	const bool recovers_malus =
		object_edit_recovers_listino_malus(obj, location, target_modifier, clear_slot);
	const bool need_budget =
		location_touches_piece_combat_caps(location)
		|| ((object_edit_location_affects_dam(location)
			 || object_edit_location_affects_spellpower(location))
			&& (other_worn_edited_dam >= 0 || other_worn_edited_sp >= 0))
		|| (object_edit_location_affects_spellfail(location)
			&& other_owned_edited_spellfail >= 0);
	if(need_budget) {
		struct obj_data* frozen_baseline = object_edit_load_baseline(obj);
		if(!frozen_baseline) {
			err = "baseline pezzo non disponibile";
			return false;
		}
		struct obj_data* clone = portal_clone_obj_state(obj);
		if(!clone) {
			extract_obj(frozen_baseline);
			err = "impossibile clonare oggetto";
			return false;
		}
		/* Come in quote: un malus recuperato non deve consumare il tetto qui e
		 * bloccare un edit gia' pagato. */
		if(recovers_malus) {
			portal_force_paid_malus(clone);
		}
		if(!apply_target_modifier(clone, location, target_modifier, err, clear_slot,
								  allow_combat_merge)) {
			extract_obj(clone);
			extract_obj(frozen_baseline);
			return false;
		}
		if(location_touches_piece_combat_caps(location)
		   && !enforce_piece_combat_wiz_caps(clone, err, frozen_baseline)) {
			extract_obj(clone);
			extract_obj(frozen_baseline);
			return false;
		}
		if((object_edit_location_affects_dam(location)
			|| object_edit_location_affects_spellpower(location))
		   && !enforce_char_dam_sp_budget(clone, other_worn_edited_dam,
										  other_worn_edited_sp, err,
										  frozen_baseline)) {
			extract_obj(clone);
			extract_obj(frozen_baseline);
			return false;
		}
		if(object_edit_location_affects_hitroll(location)
		   && !enforce_char_hitroll_budget(obj, clone, other_owned_edited_hr, err,
										   frozen_baseline)) {
			extract_obj(clone);
			extract_obj(frozen_baseline);
			return false;
		}
		if(!enforce_char_spellfail_budget(clone, other_owned_edited_spellfail, err)) {
			extract_obj(clone);
			extract_obj(frozen_baseline);
			return false;
		}
		extract_obj(clone);
		extract_obj(frozen_baseline);
	}
	if(!apply_target_modifier(obj, location, target_modifier, err, clear_slot,
							  allow_combat_merge)) {
		return false;
	}
	/* Persistenza: dopo aver pagato il recupero malus a 2×, il pezzo deve avere
	 * ITEM2_PAID_MALUS (Montero: listino si, edit pool no). */
	if(recovers_malus) {
		portal_force_paid_malus(obj);
	}
	return true;
}

} // namespace Alarmud
