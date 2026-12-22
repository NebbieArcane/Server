/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* object_instance.cpp - CRUD MySQL per eq editato (edit db). */
#include "object_instance.hpp"

#if USE_MYSQL

#include "logging.hpp"
#include "structs.hpp"
#include "utils.hpp"
#include "autoenums.hpp"
#include "constants.hpp"
#include "db.hpp"
#include "comm.hpp"
#include "handler.hpp"
#include "Sql.hpp"
#include "odb/account-odb.hxx"
#include "utility.hpp"
#include "spell_parser.hpp"
#include "clan_symbol.hpp"
#include "procarea.hpp"
#include "legacy_import.hpp"
#include "legacy_loader.hpp"
#include "toon_migration.hpp"
#include "reception.hpp"
#include "modify.hpp"
#include "edit_pool.hpp"
#include "edit_listino.hpp"
#include "obj_value.hpp"
#include "procarea_legacy_drop.hpp"

#include <boost/date_time/posix_time/posix_time.hpp>
#include <odb/mysql/database.hxx>
#include <mysql/mysql.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <dirent.h>
#include <sys/stat.h>
#include <map>
#include <sstream>
#include <string>
#include <strings.h>
#include <string_view>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace Alarmud {

/* Etichetta audit per create senza PG (migrazione edit al boot). */
constexpr const char* kBootMigrateActor = "boot";

std::string event_actor_label(const object_instance_event& ev) {
	if(!ev.actor_name.null() && !ev.actor_name.get().empty()) {
		return ev.actor_name.get();
	}
	/* Create pre-etichetta: unica via senza actor era boot_migrate. */
	if(ev.kind == "create") {
		return kBootMigrateActor;
	}
	if(ev.kind == "edit_pool") {
		return "edit_pool";
	}
	return "-";
}

namespace {

const char* safe_cstr(const char* s) {
	return s ? s : "";
}

void set_nullable_name(odb::nullable<std::string>& field, const std::string& name) {
	if(name.empty()) {
		field = odb::nullable<std::string>();
	}
	else {
		field = name;
	}
}

void set_nullable_id(odb::nullable<unsigned long long>& field, unsigned long long id) {
	if(id == 0) {
		field = odb::nullable<unsigned long long>();
	}
	else {
		field = id;
	}
}

unsigned long long lookup_toon_id_tx(DB* db, const std::string& name) {
	if(name.empty()) {
		return 0;
	}
	toon pg;
	if(db->query_one<toon>(odb::query<toon>::name == name, pg)) {
		return pg.id;
	}
	return 0;
}

void copy_personal_owner(struct obj_data* obj, const std::string& owner) {
	if(!obj) {
		return;
	}
	if(owner.empty()) {
		obj->personal_owner[0] = '\0';
		return;
	}
	strncpy(obj->personal_owner, owner.c_str(), sizeof(obj->personal_owner) - 1);
	obj->personal_owner[sizeof(obj->personal_owner) - 1] = '\0';
}

std::string resolve_owner_name(const struct obj_data* obj, char_data* actor) {
	if(obj && obj->personal_owner[0] != '\0') {
		return obj->personal_owner;
	}
	const std::string from_ed = object_instance_extract_ed_owner(obj ? obj->name : nullptr);
	if(!from_ed.empty()) {
		return from_ed;
	}
	/* Solo per PERSONAL: il wiz che salva non diventa owner di eq generico. */
	if(obj && IS_OBJ_STAT2(obj, ITEM2_PERSONAL) && actor && !IS_NPC(actor) &&
	   GET_NAME(actor)) {
		return GET_NAME(actor);
	}
	return {};
}

void append_instance_event_tx(DB* db, unsigned long long instance_id, char_data* actor,
							  const char* kind, const char* note, const char* detail,
							  const char* system_actor = nullptr) {
	object_instance_event ev {};
	ev.instance_id = instance_id;
	ev.at = boost::posix_time::second_clock::local_time();
	ev.kind = kind ? kind : "update";
	if(actor && !IS_NPC(actor) && GET_NAME(actor)) {
		const std::string aname = GET_NAME(actor);
		set_nullable_name(ev.actor_name, aname);
		set_nullable_id(ev.actor_toon_id, lookup_toon_id_tx(db, aname));
	}
	else if(system_actor && *system_actor) {
		set_nullable_name(ev.actor_name, std::string(system_actor));
	}
	if(note && *note) {
		ev.note = std::string(note);
	}
	if(detail && *detail) {
		ev.detail = std::string(detail);
	}
	db->persist(ev);
}

} // namespace

void object_instance_append_event_tx(odb::database* db, unsigned long long instance_id,
									 const char* kind, const char* note,
									 const char* detail, const char* system_actor,
									 char_data* actor) {
	if(!db || instance_id == 0) {
		return;
	}
	append_instance_event_tx(db, instance_id, actor, kind, note, detail, system_actor);
}

bool object_instance_append_event(unsigned long long instance_id, const char* kind,
								  const char* note, const char* detail,
								  const char* system_actor, char_data* actor) {
	DB* db = Sql::getMysql();
	if(!db || instance_id == 0) {
		return false;
	}
	try {
		odb::transaction t(db->begin());
		append_instance_event_tx(db, instance_id, actor, kind, note, detail,
								 system_actor);
		t.commit();
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_append_event: %s", e.what());
		return false;
	}
}

namespace {

void diff_push(std::string& out, const std::string& piece) {
	if(piece.empty()) {
		return;
	}
	if(!out.empty()) {
		out += "; ";
	}
	out += piece;
}

std::string nullable_str(const odb::nullable<std::string>& v) {
	return (!v.null() && !v.get().empty()) ? v.get() : "";
}

std::string truncate_for_diff(const std::string& s, size_t maxn = 40) {
	if(s.size() <= maxn) {
		return s;
	}
	return s.substr(0, maxn - 3) + "...";
}

std::string apply_loc_name(short loc) {
	if(loc >= 0 && loc <= APPLY_SKIP) {
		return apply_types[loc];
	}
	return "loc" + std::to_string(loc);
}

std::string format_named_type(int type, const char* names[]) {
	if(!names) {
		return std::to_string(type);
	}
	int nr = 0;
	for(; names[nr] && *names[nr] != '\n'; ++nr) {
	}
	if(type >= 0 && type < nr) {
		return names[type];
	}
	return std::string("UNDEFINED(") + std::to_string(type) + ")";
}

std::string format_item_type_name(int type_flag) {
	return format_named_type(type_flag, item_types);
}

/* Nei value scroll/potion/wand/staff lo spell e' 1-based (0 = nessuno). */
std::string format_spell_ref(int spell_num) {
	if(spell_num < 1) {
		return "none";
	}
	return spell_display_name(spell_num);
}

std::string format_yes_no(int v) {
	return v ? "Yes" : "No";
}

using ValueField = std::pair<std::string, std::string>;

/* Label/decode v0–v3 come in stat/identify, in forma compatta per history. */
std::vector<ValueField> typed_obj_value_fields(int type_flag, int v0, int v1, int v2,
											   int v3) {
	std::vector<ValueField> fields;
	auto add = [&](const char* key, std::string val) {
		fields.emplace_back(key, std::move(val));
	};

	switch(type_flag) {
	case ITEM_LIGHT:
		add("colour", std::to_string(v0));
		add("light_type", std::to_string(v1));
		add("hours", std::to_string(v2));
		break;
	case ITEM_SCROLL:
	case ITEM_POTION:
		add("level", std::to_string(v0));
		add("spell1", format_spell_ref(v1));
		add("spell2", format_spell_ref(v2));
		add("spell3", format_spell_ref(v3));
		break;
	case ITEM_WAND:
	case ITEM_STAFF:
		add("level", std::to_string(v0));
		add("max_charges", std::to_string(v1));
		add("charges", std::to_string(v2));
		add("spell", format_spell_ref(v3));
		break;
	case ITEM_WEAPON:
		add("reserved", std::to_string(v0));
		add("todam", std::to_string(v1) + "D" + std::to_string(v2));
		add("damtype", format_named_type(v3, aszWeaponType));
		break;
	case ITEM_FIREWEAPON:
		add("min_str", std::to_string(v0));
		add("max_range", std::to_string(v1));
		add("bonus_range", std::to_string(v2));
		add("fw_type", std::to_string(v3));
		break;
	case ITEM_MISSILE:
		add("break_pct", std::to_string(v0));
		add("todam", std::to_string(v1) + "D" + std::to_string(v2));
		add("missile_type", std::to_string(v3));
		break;
	case ITEM_ARMOR:
		add("AC", std::to_string(v0));
		add("full_str", std::to_string(v1));
		break;
	case ITEM_TRAP:
		add("eff_type", std::to_string(v0));
		add("dam_type", std::to_string(v1));
		add("level", std::to_string(v2));
		add("charges", std::to_string(v3));
		break;
	case ITEM_CONTAINER:
		add("max_contains", std::to_string(v0));
		add("locktype", std::to_string(v1));
		add("corpse", format_yes_no(v3));
		break;
	case ITEM_DRINKCON:
		add("max_contains", std::to_string(v0));
		add("contains", std::to_string(v1));
		add("liquid", format_named_type(v2, drinks));
		add("poisoned", format_yes_no(v3));
		break;
	case ITEM_NOTE:
		add("tongue", std::to_string(v0));
		break;
	case ITEM_KEY:
		add("keytype", std::to_string(v0));
		break;
	case ITEM_FOOD:
		add("full", std::to_string(v0));
		add("poisoned", format_yes_no(v3));
		break;
	case ITEM_MONEY:
		add("coins", std::to_string(v0));
		break;
	default:
		add("v0", std::to_string(v0));
		add("v1", std::to_string(v1));
		add("v2", std::to_string(v2));
		add("v3", std::to_string(v3));
		break;
	}
	return fields;
}

std::string summarize_typed_values(int type_flag, int v0, int v1, int v2, int v3) {
	std::string s;
	for(const auto& f : typed_obj_value_fields(type_flag, v0, v1, v2, v3)) {
		if(!s.empty()) {
			s += ' ';
		}
		s += f.first;
		s += '=';
		s += f.second;
	}
	return s;
}

void append_typed_values(std::string& out, int type_flag, int v0, int v1, int v2, int v3) {
	for(const auto& f : typed_obj_value_fields(type_flag, v0, v1, v2, v3)) {
		diff_push(out, f.first + "=" + f.second);
	}
}

void append_typed_value_diffs(std::string& out, const object_instance& before,
							  const object_instance& after) {
	const bool vals_changed = before.value0 != after.value0 || before.value1 != after.value1 ||
							  before.value2 != after.value2 || before.value3 != after.value3;
	if(before.type_flag != after.type_flag) {
		/* Cambia il significato degli slot: mostra i due riassunti tipizzati. */
		diff_push(out, std::string("values '") +
						   summarize_typed_values(before.type_flag, before.value0, before.value1,
												  before.value2, before.value3) +
						   "'->'" +
						   summarize_typed_values(after.type_flag, after.value0, after.value1,
												  after.value2, after.value3) +
						   "'");
		return;
	}
	if(!vals_changed) {
		return;
	}
	const auto a =
		typed_obj_value_fields(before.type_flag, before.value0, before.value1, before.value2,
							   before.value3);
	const auto b = typed_obj_value_fields(after.type_flag, after.value0, after.value1,
										  after.value2, after.value3);
	const size_t n = std::min(a.size(), b.size());
	for(size_t i = 0; i < n; ++i) {
		if(a[i].second != b[i].second) {
			diff_push(out, a[i].first + " " + a[i].second + "->" + b[i].second);
		}
	}
}

std::string format_affect_modifier(short loc, int mod) {
	switch(loc) {
	case APPLY_M_IMMUNE:
	case APPLY_IMMUNE:
	case APPLY_SUSC:
		return format_bit_names(static_cast<unsigned long>(mod), immunity_names);
	case APPLY_SPELL:
		return format_bit_names(static_cast<unsigned long>(mod), affected_bits);
	case APPLY_AFF2:
		return format_bit_names(static_cast<unsigned long>(mod), affected_bits2);
	default:
		return std::to_string(mod);
	}
}

std::string format_affect_piece(short loc, int mod, char sign) {
	std::string out;
	out.push_back(sign);
	out += apply_loc_name(loc);
	out += " ";
	out += format_affect_modifier(loc, mod);
	return out;
}

[[nodiscard]] std::string format_instance_source_short(const std::string& s) {
	if(s.empty()) {
		return "-";
	}
	if(s == kObjInstSourceProcareaLoot) {
		return "proc";
	}
	if(s == kObjInstSourceGodEdit) {
		return "god";
	}
	if(s == kObjInstSourceClanSymbol) {
		return "clan";
	}
	return s.size() <= 4 ? s : s.substr(0, 4);
}

std::string build_instance_snapshot(const object_instance& row,
									const short* aff_loc, const int* aff_mod) {
	std::string out;
	char buf[220];
	snprintf(buf, sizeof(buf), "base=%u cost=%d cost/day=%d weight=%d", row.base_vnum,
			 row.cost, row.cost_per_day, row.weight);
	diff_push(out, buf);
	diff_push(out, std::string("short=") + truncate_for_diff(row.short_desc, 60));
	diff_push(out, std::string("name=") + truncate_for_diff(row.obj_name, 40));
	const std::string owner = nullable_str(row.owner_name);
	if(!owner.empty()) {
		diff_push(out, std::string("owner=") + owner);
	}
	if(!row.source.null() && !row.source.get().empty()) {
		diff_push(out, std::string("source=") + row.source.get());
	}
	diff_push(out, std::string("type=") + format_item_type_name(row.type_flag));
	diff_push(out, std::string("wear=") + format_bit_names(row.wear_flags, wear_bits));
	diff_push(out,
			  std::string("extra=") +
				  format_bit_names(static_cast<unsigned long>(row.extra_flags), extra_bits));
	diff_push(out,
			  std::string("extra2=") +
				  format_bit_names(static_cast<unsigned long>(row.extra_flags2), extra_bits2));
	if(row.bitvector != 0) {
		diff_push(out, std::string("bitv=") +
						   format_bit_names(row.bitvector, affected_bits));
	}
	append_typed_values(out, row.type_flag, row.value0, row.value1, row.value2, row.value3);
	if(aff_loc && aff_mod) {
		for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
			if(aff_loc[i] == 0 && aff_mod[i] == 0) {
				continue;
			}
			diff_push(out, format_affect_piece(aff_loc[i], aff_mod[i], '+'));
		}
	}
	return out;
}

void send_wrapped_detail_lines(char_data* ch, const std::string& detail) {
	if(!ch || detail.empty()) {
		return;
	}
	std::string rest = detail;
	while(!rest.empty()) {
		size_t cut = rest.size();
		if(cut > 90) {
			const size_t semi = rest.rfind("; ", 90);
			cut = (semi != std::string::npos && semi > 20) ? semi + 2 : 90;
		}
		std::string chunk = rest.substr(0, cut);
		while(!chunk.empty() && (chunk.back() == ' ' || chunk.back() == ';')) {
			chunk.pop_back();
		}
		rest = (cut < rest.size()) ? rest.substr(cut) : std::string();
		while(!rest.empty() && rest.front() == ' ') {
			rest.erase(rest.begin());
		}
		/* chunk ≤90 + indent; evita snprintf se la riga cresce. */
		send_to_char(("    " + chunk + "\n\r").c_str(), ch);
	}
}

std::string build_instance_diff(const object_instance* before, const object_instance& after,
								const short* before_loc, const int* before_mod,
								const struct obj_data* obj) {
	std::string out;
	char buf[220];

	if(!before) {
		snprintf(buf, sizeof(buf), "create base=%u cost=%d cost/day=%d", after.base_vnum,
				 after.cost, after.cost_per_day);
		diff_push(out, buf);
		if(!after.short_desc.empty()) {
			diff_push(out, std::string("short=") + truncate_for_diff(after.short_desc, 60));
		}
		const std::string owner = nullable_str(after.owner_name);
		if(!owner.empty()) {
			diff_push(out, std::string("owner=") + owner);
		}
		diff_push(out, std::string("type=") + format_item_type_name(after.type_flag));
		diff_push(out, std::string("wear=") + format_bit_names(after.wear_flags, wear_bits));
		diff_push(out, std::string("extra=") +
						   format_bit_names(static_cast<unsigned long>(after.extra_flags),
											extra_bits));
		diff_push(out, std::string("extra2=") +
						   format_bit_names(static_cast<unsigned long>(after.extra_flags2),
											extra_bits2));
		append_typed_values(out, after.type_flag, after.value0, after.value1, after.value2,
							after.value3);
		if(obj) {
			for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
				if(obj->affected[i].location == 0 && obj->affected[i].modifier == 0) {
					continue;
				}
				diff_push(out, format_affect_piece(obj->affected[i].location,
												   obj->affected[i].modifier, '+'));
			}
		}
		return out;
	}

	auto push_int = [&](const char* label, int a, int b) {
		if(a != b) {
			snprintf(buf, sizeof(buf), "%s %d->%d", label, a, b);
			diff_push(out, buf);
		}
	};
	auto push_uint = [&](const char* label, unsigned a, unsigned b) {
		if(a != b) {
			snprintf(buf, sizeof(buf), "%s %u->%u", label, a, b);
			diff_push(out, buf);
		}
	};
	auto push_str = [&](const char* label, const std::string& a, const std::string& b) {
		if(a != b) {
			diff_push(out, std::string(label) + " '" + truncate_for_diff(a) + "'->'" +
							   truncate_for_diff(b) + "'");
		}
	};
	auto push_flags = [&](const char* label, unsigned long a, unsigned long b,
						  const char* names[]) {
		if(a != b) {
			diff_push(out, std::string(label) + " '" + format_bit_names(a, names) + "'->'" +
							   format_bit_names(b, names) + "'");
		}
	};

	push_uint("base", before->base_vnum, after.base_vnum);
	push_int("cost", before->cost, after.cost);
	push_int("cost/day", before->cost_per_day, after.cost_per_day);
	push_int("weight", before->weight, after.weight);
	push_int("timer", before->timer, after.timer);
	if(before->type_flag != after.type_flag) {
		diff_push(out, std::string("type '") + format_item_type_name(before->type_flag) +
						   "'->'" + format_item_type_name(after.type_flag) + "'");
	}
	push_flags("wear", before->wear_flags, after.wear_flags, wear_bits);
	push_flags("extra", static_cast<unsigned long>(before->extra_flags),
			   static_cast<unsigned long>(after.extra_flags), extra_bits);
	push_flags("extra2", static_cast<unsigned long>(before->extra_flags2),
			   static_cast<unsigned long>(after.extra_flags2), extra_bits2);
	push_flags("bitv", before->bitvector, after.bitvector, affected_bits);
	append_typed_value_diffs(out, *before, after);
	push_str("name", before->obj_name, after.obj_name);
	push_str("short", before->short_desc, after.short_desc);
	push_str("long", before->description, after.description);
	push_str("owner", nullable_str(before->owner_name), nullable_str(after.owner_name));

	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		const short ol = before_loc ? before_loc[i] : 0;
		const int om = before_mod ? before_mod[i] : 0;
		const short nl = obj ? obj->affected[i].location : 0;
		const int nm = obj ? obj->affected[i].modifier : 0;
		if(ol == nl && om == nm) {
			continue;
		}
		if(ol == 0 && om == 0) {
			diff_push(out, format_affect_piece(nl, nm, '+'));
		}
		else if(nl == 0 && nm == 0) {
			diff_push(out, format_affect_piece(ol, om, '-'));
		}
		else {
			diff_push(out, apply_loc_name(nl) + " '" + format_affect_modifier(ol, om) +
							   "'->'" + format_affect_modifier(nl, nm) + "'");
		}
	}

	if(out.empty()) {
		out = "(nessuna differenza rilevata)";
	}
	return out;
}

/* Peso del solo guscio (container: peso runtime meno contenuto). Usato sia da
 * fill_instance_from_obj sia dal digest, cosi' non possono divergere. */
[[nodiscard]] int instance_shell_weight(const struct obj_data* obj) {
	int shell_weight = obj->obj_flags.weight;
	if(GET_ITEM_TYPE(obj) == ITEM_CONTAINER) {
		shell_weight -= contained_weight(const_cast<struct obj_data*>(obj));
		if(shell_weight < 0) {
			shell_weight = 0;
		}
	}
	return shell_weight;
}

/* --- Digest dello stato persistito (FNV-1a 64 bit) -----------------------
 * ATTENZIONE: instance_state_digest deve coprire ESATTAMENTE gli input di
 * fill_instance_from_obj, replace_instance_affects_tx e
 * replace_instance_extradesc_tx. Se aggiungi una colonna/campo persistito
 * la' dentro, aggiungilo anche qui, altrimenti il sync viene saltato a torto.
 * Esclusi di proposito: updated_at / updated_by_name (solo audit). */
constexpr unsigned long long kDigestOffset = 1469598103934665603ULL;
constexpr unsigned long long kDigestPrime = 1099511628211ULL;

void digest_bytes(unsigned long long& h, const void* data, std::size_t len) {
	const unsigned char* p = static_cast<const unsigned char*>(data);
	for(std::size_t i = 0; i < len; ++i) {
		h ^= static_cast<unsigned long long>(p[i]);
		h *= kDigestPrime;
	}
}

void digest_int(unsigned long long& h, long long v) {
	digest_bytes(h, &v, sizeof(v));
}

template <typename... T>
void digest_ints(unsigned long long& h, T... values) {
	(digest_int(h, static_cast<long long>(values)), ...);
}

void digest_str(unsigned long long& h, const char* s) {
	if(s == nullptr) {
		digest_int(h, -1);
		return;
	}
	const std::size_t n = std::strlen(s);
	digest_int(h, static_cast<long long>(n));
	digest_bytes(h, s, n);
}

[[nodiscard]] unsigned long long instance_state_digest(const struct obj_data* obj) {
	unsigned long long h = kDigestOffset;
	const int cur_vnum =
		(obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
	digest_ints(h, obj->char_vnum, cur_vnum);
	digest_ints(h, obj->obj_flags.type_flag, obj->obj_flags.wear_flags,
				obj->obj_flags.extra_flags, obj->obj_flags.extra_flags2);
	digest_ints(h, obj->dust_hp, obj->dust_mana, obj->dust_move, obj->dust_hp_regen,
				obj->dust_mana_regen, obj->dust_move_regen, obj->dust_spellfail);
	digest_ints(h, instance_shell_weight(obj), obj->obj_flags.cost,
				obj->obj_flags.cost_per_day, obj->obj_flags.timer,
				obj->obj_flags.bitvector);
	digest_ints(h, obj->obj_flags.value[0], obj->obj_flags.value[1],
				obj->obj_flags.value[2], obj->obj_flags.value[3]);
	digest_str(h, obj->name);
	digest_str(h, obj->short_description);
	digest_str(h, obj->description);
	digest_str(h, obj->action_description);
	digest_str(h, obj->personal_owner);
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		digest_ints(h, obj->affected[i].location, obj->affected[i].modifier);
	}
	/* Stesso filtro di replace_instance_extradesc_tx. */
	for(const struct extra_descr_data* ed = obj->ex_description; ed; ed = ed->next) {
		if(!ed->keyword || !*ed->keyword || !ed->description) {
			continue;
		}
		digest_str(h, ed->keyword);
		digest_str(h, ed->description);
	}
	if(h == 0) {
		h = 1; /* 0 e' riservato a "sconosciuto" */
	}
	return h;
}

void fill_instance_from_obj(object_instance& row, const struct obj_data* obj, int base_vnum,
							char_data* actor, bool is_create,
							const char* system_actor = nullptr) {
	row.base_vnum = static_cast<unsigned int>(base_vnum);
	/* char_vnum = prototipo originale; mai un vnum del range edit 34k. */
	if(obj->char_vnum > 0 &&
	   (obj->char_vnum < LOW_EDITED_ITEMS || obj->char_vnum > HIGH_EDITED_ITEMS)) {
		row.char_vnum = static_cast<unsigned int>(obj->char_vnum);
	}
	else {
		row.char_vnum = static_cast<unsigned int>(base_vnum);
	}
	row.type_flag = obj->obj_flags.type_flag;
	row.wear_flags = obj->obj_flags.wear_flags;
	row.extra_flags = static_cast<int>(obj->obj_flags.extra_flags);
	row.extra_flags2 = static_cast<int>(obj->obj_flags.extra_flags2);
	row.dust_hp = obj->dust_hp;
	row.dust_mana = obj->dust_mana;
	row.dust_move = obj->dust_move;
	row.dust_hp_regen = obj->dust_hp_regen;
	row.dust_mana_regen = obj->dust_mana_regen;
	row.dust_move_regen = obj->dust_move_regen;
	row.dust_spellfail = obj->dust_spellfail;
	/* Come obj_to_store: per i container il peso runtime include il contenuto.
	 * In MySQL va il solo guscio, altrimenti al reload si "cuoce" peso pieno. */
	row.weight = instance_shell_weight(obj);
	row.cost = obj->obj_flags.cost;
	row.cost_per_day = obj->obj_flags.cost_per_day;
	row.timer = obj->obj_flags.timer;
	row.bitvector = obj->obj_flags.bitvector;
	row.value0 = obj->obj_flags.value[0];
	row.value1 = obj->obj_flags.value[1];
	row.value2 = obj->obj_flags.value[2];
	row.value3 = obj->obj_flags.value[3];
	/* Keyword senza ED*: ownership va in owner_name. */
	row.obj_name = object_instance_strip_ed_tokens(obj->name);
	if(row.obj_name.empty()) {
		row.obj_name = safe_cstr(obj->name);
	}
	row.short_desc = safe_cstr(obj->short_description);
	row.description = safe_cstr(obj->description);
	if(obj->action_description && *obj->action_description) {
		row.action_desc = std::string(obj->action_description);
	}
	else {
		row.action_desc = odb::nullable<std::string>();
	}
	const int cur_vnum =
		(obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
	if(cur_vnum >= LOW_EDITED_ITEMS && cur_vnum <= HIGH_EDITED_ITEMS) {
		row.legacy_edit_vnum = static_cast<unsigned int>(cur_vnum);
	}

	if(is_create) {
		if(procarea_is_reward_vnum(base_vnum)) {
			row.source = kObjInstSourceProcareaLoot;
		}
		else if(obj->obj_flags.type_flag == ITEM_CLAN_SYMBOL) {
			row.source = kObjInstSourceClanSymbol;
		}
		else {
			row.source = kObjInstSourceGodEdit;
		}
	}

	set_nullable_name(row.owner_name, resolve_owner_name(obj, actor));

	const boost::posix_time::ptime now = boost::posix_time::second_clock::local_time();
	if(is_create) {
		row.created_at = now;
		row.deleted = false;
		row.deleted_on = odb::nullable<boost::posix_time::ptime>();
	}
	row.updated_at = now;

	if(actor && !IS_NPC(actor) && GET_NAME(actor)) {
		const std::string aname = GET_NAME(actor);
		if(is_create) {
			set_nullable_name(row.created_by_name, aname);
		}
		set_nullable_name(row.updated_by_name, aname);
	}
	else if(system_actor && *system_actor) {
		const std::string label(system_actor);
		if(is_create) {
			set_nullable_name(row.created_by_name, label);
		}
		set_nullable_name(row.updated_by_name, label);
	}
}

void fill_actor_and_owner_ids_tx(DB* db, object_instance& row, char_data* actor,
								 bool is_create) {
	if(!row.owner_name.null() && !row.owner_name.get().empty()) {
		set_nullable_id(row.owner_toon_id, lookup_toon_id_tx(db, row.owner_name.get()));
	}
	if(actor && !IS_NPC(actor) && GET_NAME(actor)) {
		const unsigned long long aid = lookup_toon_id_tx(db, GET_NAME(actor));
		if(is_create) {
			set_nullable_id(row.created_by_toon_id, aid);
		}
		set_nullable_id(row.updated_by_toon_id, aid);
	}
}

bool replace_instance_affects_tx(DB* db, unsigned long long instance_id,
								 const struct obj_data* obj) {
	using AffQ = odb::query<object_instance_affect>;
	db->erase_query<object_instance_affect>(AffQ::key.instance_id == instance_id);
	for(unsigned char slot = 0; slot < MAX_OBJ_AFFECT; ++slot) {
		const auto& af = obj->affected[slot];
		if(af.location == 0 && af.modifier == 0) {
			continue;
		}
		object_instance_affect row;
		row.key.instance_id = instance_id;
		row.key.affect_slot = slot;
		row.location = af.location;
		row.modifier = af.modifier;
		db->persist(row);
	}
	return true;
}

void clear_obj_ex_descriptions(struct obj_data* obj) {
	if(!obj) {
		return;
	}
	struct extra_descr_data* next = nullptr;
	for(struct extra_descr_data* ed = obj->ex_description; ed; ed = next) {
		next = ed->next;
		if(ed->nMagicNumber == EXDESC_VALID_MAGIC) {
			ed->nMagicNumber = EXDESC_FREED_MAGIC;
			free(ed->keyword);
			ed->keyword = nullptr;
			free(ed->description);
			ed->description = nullptr;
			free(ed);
		}
		else {
			mudlog(LOG_SYSERR,
				   "clear_obj_ex_descriptions: invalid magic on instance obj");
			break;
		}
	}
	obj->ex_description = nullptr;
}

bool replace_instance_extradesc_tx(DB* db, unsigned long long instance_id,
								   const struct obj_data* obj) {
	if(!db || instance_id == 0 || !obj) {
		return false;
	}
	using EdQ = odb::query<object_instance_extradesc>;
	db->erase_query<object_instance_extradesc>(EdQ::key.instance_id == instance_id);

	unsigned char slot = 0;
	for(const struct extra_descr_data* ed = obj->ex_description; ed;
		ed = ed->next) {
		if(!ed->keyword || !*ed->keyword || !ed->description) {
			continue;
		}
		object_instance_extradesc row;
		row.key.instance_id = instance_id;
		row.key.slot = slot;
		row.keyword = ed->keyword;
		row.description = ed->description;
		db->persist(row);
		if(slot == 255) {
			break;
		}
		++slot;
	}
	return true;
}

bool apply_instance_extradesc_tx(DB* db, unsigned long long instance_id,
								 struct obj_data* obj) {
	if(!db || !obj || instance_id == 0) {
		return false;
	}
	/* Via le E del proto; poi solo quelle salvate sull'instance (anche vuote). */
	clear_obj_ex_descriptions(obj);

	using EdQ = odb::query<object_instance_extradesc>;
	std::vector<object_instance_extradesc> rows;
	for(const auto& row : db->query<object_instance_extradesc>(
			EdQ::key.instance_id == instance_id)) {
		rows.push_back(row);
	}
	std::sort(rows.begin(), rows.end(),
			  [](const object_instance_extradesc& a,
				 const object_instance_extradesc& b) {
				  return a.key.slot < b.key.slot;
			  });

	struct extra_descr_data* head = nullptr;
	struct extra_descr_data* tail = nullptr;
	for(const auto& row : rows) {
		if(row.keyword.empty()) {
			continue;
		}
		struct extra_descr_data* ed = nullptr;
		CREATE(ed, struct extra_descr_data, 1);
		ed->nMagicNumber = EXDESC_VALID_MAGIC;
		ed->keyword = strdup(row.keyword.c_str());
		ed->description = strdup(row.description.c_str());
		ed->next = nullptr;
		if(!head) {
			head = tail = ed;
		}
		else {
			tail->next = ed;
			tail = ed;
		}
	}
	obj->ex_description = head;
	return true;
}

[[nodiscard]] bool extradesc_has_rows_tx(DB* db, unsigned long long instance_id) {
	if(!db || instance_id == 0) {
		return false;
	}
	using EdQ = odb::query<object_instance_extradesc>;
	auto r = db->query<object_instance_extradesc>(EdQ::key.instance_id == instance_id);
	return r.begin() != r.end();
}

[[nodiscard]] bool try_load_legacy_edit_extradesc(unsigned edit_vnum,
												  struct obj_data* dest) {
	if(!dest || edit_vnum == 0) {
		return false;
	}
	clear_obj_ex_descriptions(dest);
	char path[256];
	FILE* f = nullptr;
	snprintf(path, sizeof(path), "%s/%u", DELETED_OBJ_DIR, edit_vnum);
	f = fopen(path, "rt");
	if(!f) {
		snprintf(path, sizeof(path), "%s/%u", OBJ_DIR, edit_vnum);
		f = fopen(path, "rt");
	}
	if(!f) {
		return false;
	}
	int tmp_vnum = 0;
	if(fscanf(f, "#%d \n", &tmp_vnum) != 1) {
		fclose(f);
		return false;
	}
	struct obj_data* scratch = nullptr;
	CREATE(scratch, struct obj_data, 1);
	clear_object(scratch);
	read_obj_from_file(scratch, f);
	fclose(f);
	dest->ex_description = scratch->ex_description;
	scratch->ex_description = nullptr;
	/* free_obj libera anche lo struct (calloc); non free(scratch) di nuovo. */
	free_obj(scratch);
	return true; /* file letto (anche se senza E) */
}

void object_instance_backfill_extradesc(DB* db) {
	if(!db) {
		return;
	}
	int filled = 0;
	int empty_ok = 0;
	int missing_file = 0;
	mudlog(LOG_CHECK, "object_instance_backfill_extradesc: start");
	try {
		odb::transaction t(db->begin());
		using Q = odb::query<object_instance>;
		for(const auto& row : db->query<object_instance>(
				Q::deleted == false && Q::legacy_edit_vnum.is_not_null())) {
			if(extradesc_has_rows_tx(db, row.id)) {
				continue;
			}
			const unsigned legacy = row.legacy_edit_vnum.get();
			struct obj_data tmp {};
			clear_object(&tmp);
			if(!try_load_legacy_edit_extradesc(legacy, &tmp)) {
				++missing_file;
				continue;
			}
			if(tmp.ex_description) {
				replace_instance_extradesc_tx(db, row.id, &tmp);
				++filled;
			}
			else {
				++empty_ok;
			}
			clear_obj_ex_descriptions(&tmp);
		}
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_backfill_extradesc: %s", e.what());
		return;
	}
	catch(const std::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_backfill_extradesc: %s", e.what());
		return;
	}
	mudlog(LOG_CHECK,
		   "object_instance_extradesc backfill: filled=%d empty_file=%d "
		   "no_file=%d",
		   filled, empty_ok, missing_file);
}

/** Se c'e' gia' una tx sul thread, riusala (no begin/commit). Altrimenti aprine una. */
template <typename F>
auto with_odb_tx(DB* db, F&& work) -> decltype(work()) {
	if(odb::transaction::has_current()) {
		return work();
	}
	odb::transaction t(db->begin());
	t.tracer(logTracer);
	auto result = work();
	t.commit();
	return result;
}

unsigned long long persist_body_tx(DB* db, struct obj_data* obj, int base_vnum,
								   unsigned long long update_id, char_data* actor,
								   bool write_event, const char* system_actor = nullptr) {
	unsigned long long id = update_id ? update_id : obj->db_instance_id;
	bool is_create = (id == 0);
	object_instance before {};
	object_instance row {};
	short before_loc[MAX_OBJ_AFFECT] {};
	int before_mod[MAX_OBJ_AFFECT] {};
	bool have_before = false;

	if(id != 0) {
		try {
			db->load<object_instance>(id, row);
			if(row.deleted) {
				/* Soft-deleted: non riaprire, crea nuovo edit. */
				id = 0;
				row = object_instance {};
				is_create = true;
				have_before = false;
			}
			else {
				before = row;
				have_before = true;
				is_create = false;
				using AffQ = odb::query<object_instance_affect>;
				for(const auto& af :
					db->query<object_instance_affect>(AffQ::key.instance_id == id)) {
					if(af.key.affect_slot >= MAX_OBJ_AFFECT) {
						continue;
					}
					before_loc[af.key.affect_slot] = af.location;
					before_mod[af.key.affect_slot] = af.modifier;
				}
			}
		}
		catch(const odb::exception&) {
			id = 0;
			row = object_instance {};
			is_create = true;
			have_before = false;
		}
	}
	edit_pool_maybe_capture_dust(obj);
	fill_instance_from_obj(row, obj, base_vnum, actor, is_create, system_actor);
	fill_actor_and_owner_ids_tx(db, row, actor, is_create);

	std::string detail;
	if(write_event || is_create) {
		detail = build_instance_diff(have_before ? &before : nullptr, row,
									 have_before ? before_loc : nullptr,
									 have_before ? before_mod : nullptr, obj);
	}

	if(is_create) {
		row.id = 0;
		db->persist(row);
		id = row.id;
	}
	else {
		row.id = id;
		db->update(row);
	}
	replace_instance_affects_tx(db, id, obj);
	replace_instance_extradesc_tx(db, id, obj);
	if(write_event || is_create) {
		char note[96];
		if(is_create && procarea_is_reward_vnum(base_vnum)) {
			snprintf(note, sizeof(note), "base=%d source=procarea_loot", base_vnum);
		}
		else if(is_create && !row.source.null() && !row.source.get().empty()) {
			snprintf(note, sizeof(note), "base=%d source=%s", base_vnum,
					 row.source.get().c_str());
		}
		else {
			snprintf(note, sizeof(note), "base=%d", base_vnum);
		}
		append_instance_event_tx(db, id, actor, is_create ? "create" : "update", note,
								 detail.c_str(), system_actor);
	}
	return id;
}

void apply_strings(struct obj_data* obj, const std::string& name, const std::string& sd,
				   const std::string& desc, const odb::nullable<std::string>& action) {
	if(obj->name) {
		free(obj->name);
	}
	if(obj->short_description) {
		free(obj->short_description);
	}
	if(obj->description) {
		free(obj->description);
	}
	if(obj->action_description) {
		free(obj->action_description);
		obj->action_description = nullptr;
	}
	obj->name = static_cast<char*>(malloc(name.size() + 1));
	obj->short_description = static_cast<char*>(malloc(sd.size() + 1));
	obj->description = static_cast<char*>(malloc(desc.size() + 1));
	std::strcpy(obj->name, name.c_str());
	std::strcpy(obj->short_description, sd.c_str());
	std::strcpy(obj->description, desc.c_str());
	if(!action.null() && !action.get().empty()) {
		const std::string& a = action.get();
		obj->action_description = static_cast<char*>(malloc(a.size() + 1));
		std::strcpy(obj->action_description, a.c_str());
	}
}

} // namespace

int object_instance_resolve_base_vnum(const struct obj_data* obj) {
	if(!obj) {
		return 0;
	}
	const int iVNum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
	if(obj->char_vnum > 0) {
		const int cv = obj->char_vnum;
		if(cv < LOW_EDITED_ITEMS || cv > HIGH_EDITED_ITEMS) {
			return cv;
		}
	}
	if(iVNum > 0 && (iVNum < LOW_EDITED_ITEMS || iVNum > HIGH_EDITED_ITEMS)) {
		return iVNum;
	}
	return 0;
}

unsigned long long object_instance_persist(struct obj_data* obj, int base_vnum,
										   unsigned long long update_id,
										   char_data* actor, bool write_event,
										   const char* system_actor) {
	if(!obj || base_vnum <= 0) {
		return 0;
	}
	{
		std::string serr;
		if(!object_instance_check_string_limits(obj, nullptr, &serr)) {
			mudlog(LOG_SYSERR, "object_instance_persist: %s (base=%d)", serr.c_str(),
				   base_vnum);
			return 0;
		}
	}
	DB* db = Sql::getMysql();
	if(!db) {
		mudlog(LOG_SYSERR, "object_instance_persist: no database");
		return 0;
	}

	unsigned long long id = 0;
	try {
		id = with_odb_tx(db, [&]() {
			return persist_body_tx(db, obj, base_vnum, update_id, actor, write_event,
								  system_actor);
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_persist: %s", e.what());
		return 0;
	}

	obj->db_instance_id = id;
	{
		const std::string owner = resolve_owner_name(obj, actor);
		copy_personal_owner(obj, owner);
		const std::string stripped = object_instance_strip_ed_tokens(obj->name);
		if(!stripped.empty() && obj->name && stripped != obj->name) {
			free(obj->name);
			obj->name = static_cast<char*>(malloc(stripped.size() + 1));
			std::strcpy(obj->name, stripped.c_str());
		}
		if(obj->char_vnum == 0 ||
		   (obj->char_vnum >= LOW_EDITED_ITEMS && obj->char_vnum <= HIGH_EDITED_ITEMS)) {
			obj->char_vnum = base_vnum;
		}
	}
	/* Solo se l'oggetto live punta gia' al prototipo base (non ai 34k legacy). */
	if(obj->item_number >= 0 && obj->item_number < top_of_objt &&
	   obj_index[obj->item_number].iVNum == base_vnum) {
		object_exclude_from_zone_limit(obj);
	}
	/* DB == stato attuale (dopo le normalizzazioni sopra): ricorda il digest. */
	obj->instance_digest = instance_state_digest(obj);
	return id;
}

namespace {

void finish_persist_side_effects(struct obj_data* obj, unsigned long long id, int base_vnum,
								 char_data* actor) {
	if(!obj || id == 0 || base_vnum <= 0) {
		return;
	}
	obj->db_instance_id = id;
	const std::string owner = resolve_owner_name(obj, actor);
	copy_personal_owner(obj, owner);
	const std::string stripped = object_instance_strip_ed_tokens(obj->name);
	if(!stripped.empty() && obj->name && stripped != obj->name) {
		free(obj->name);
		obj->name = static_cast<char*>(malloc(stripped.size() + 1));
		std::strcpy(obj->name, stripped.c_str());
	}
	if(obj->char_vnum == 0 ||
	   (obj->char_vnum >= LOW_EDITED_ITEMS && obj->char_vnum <= HIGH_EDITED_ITEMS)) {
		obj->char_vnum = base_vnum;
	}
	if(obj->item_number >= 0 && obj->item_number < top_of_objt &&
	   obj_index[obj->item_number].iVNum == base_vnum) {
		object_exclude_from_zone_limit(obj);
	}
}

} // namespace

bool object_instance_broker_transfer_commit(
	struct obj_data* obj_a, struct obj_data* obj_b, struct char_data* actor,
	const char* note_a, const char* note_b, const char* detail, const char* xfer_id,
	const obj_affected_type* b_create_baseline_affects) {
	if(!obj_a || !obj_b || !xfer_id || !*xfer_id) {
		return false;
	}
	const int base_a = object_instance_resolve_base_vnum(obj_a);
	const int base_b = object_instance_resolve_base_vnum(obj_b);
	if(base_a <= 0 || base_b <= 0) {
		return false;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		mudlog(LOG_SYSERR, "object_instance_broker_transfer_commit: no database");
		return false;
	}

	SET_BIT(obj_a->obj_flags.extra_flags2, ITEM2_EDIT);
	SET_BIT(obj_b->obj_flags.extra_flags2, ITEM2_EDIT);

	const bool create_b_with_baseline =
		b_create_baseline_affects != nullptr && obj_b->db_instance_id == 0;

	unsigned long long id_a = 0;
	unsigned long long id_b = 0;
	try {
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		id_a = persist_body_tx(db, obj_a, base_a, obj_a->db_instance_id, actor, false);
		if(create_b_with_baseline) {
			obj_affected_type post_affects[MAX_OBJ_AFFECT];
			std::memcpy(post_affects, obj_b->affected, sizeof(post_affects));
			std::memcpy(obj_b->affected, b_create_baseline_affects, sizeof(post_affects));
			id_b = persist_body_tx(db, obj_b, base_b, 0, actor, true);
			std::memcpy(obj_b->affected, post_affects, sizeof(post_affects));
			if(id_b != 0) {
				id_b = persist_body_tx(db, obj_b, base_b, id_b, actor, false);
			}
		}
		else {
			id_b = persist_body_tx(db, obj_b, base_b, obj_b->db_instance_id, actor, false);
		}
		if(id_a == 0 || id_b == 0) {
			mudlog(LOG_SYSERR,
				   "object_instance_broker_transfer_commit: persist_body returned 0 "
				   "(A=%llu B=%llu)",
				   static_cast<unsigned long long>(id_a),
				   static_cast<unsigned long long>(id_b));
			return false; /* rollback on t dtor */
		}
		std::string note_a_use = note_a ? note_a : "";
		std::string note_b_use = note_b ? note_b : "";
		std::string detail_use = detail ? detail : "";
		if(create_b_with_baseline) {
			const std::string from = "B_inst=0";
			const std::string to = "B_inst=" + std::to_string(id_b);
			auto rewrite = [&](std::string& s) {
				size_t pos = 0;
				while((pos = s.find(from, pos)) != std::string::npos) {
					s.replace(pos, from.size(), to);
					pos += to.size();
				}
			};
			rewrite(note_a_use);
			rewrite(note_b_use);
			rewrite(detail_use);
		}
		append_instance_event_tx(db, id_a, actor, "broker_transfer", note_a_use.c_str(),
								 detail_use.c_str(), nullptr);
		append_instance_event_tx(db, id_b, actor, "broker_transfer", note_b_use.c_str(),
								 detail_use.c_str(), nullptr);
		append_instance_event_tx(db, id_b, actor, "broker_xfer_applied", xfer_id,
								 detail_use.c_str(), nullptr);
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_broker_transfer_commit: %s", e.what());
		return false;
	}

	finish_persist_side_effects(obj_a, id_a, base_a, actor);
	finish_persist_side_effects(obj_b, id_b, base_b, actor);
	if(create_b_with_baseline && procarea_is_reward_vnum(base_b)) {
		SET_BIT(obj_b->obj_flags.extra_flags2, ITEM2_PROCAREA_REWARD);
		const int base_rnum = real_object(base_b);
		if(base_rnum >= 0) {
			obj_b->item_number = base_rnum;
		}
		object_exclude_from_zone_limit(obj_b);
	}
	return true;
}

bool object_instance_broker_transfer_mark_done(unsigned long long inst_b, const char* xfer_id,
											   const char* detail, char_data* actor,
											   const char* system_actor) {
	if(inst_b == 0 || !xfer_id || !*xfer_id) {
		return false;
	}
	return object_instance_append_event(inst_b, "broker_xfer_done", xfer_id, detail,
										system_actor, actor);
}

namespace {

/* true se il detail contiene il pezzo "weight A->B" scritto da build_instance_diff
 * (push_int("weight")): all'inizio del testo o dopo "; ". Case-sensitive, cosi'
 * non confonde "+CHAR_WEIGHT 300" (affect) con il peso dell'oggetto. */
[[nodiscard]] bool detail_has_weight_change(const std::string& detail) {
	constexpr std::string_view kKey = "weight ";
	std::size_t pos = detail.find(kKey);
	while(pos != std::string::npos) {
		const bool at_start =
			(pos == 0) || (pos >= 2 && detail.compare(pos - 2, 2, "; ") == 0);
		if(at_start) {
			return true;
		}
		pos = detail.find(kKey, pos + kKey.size());
	}
	return false;
}

/* true se tra gli eventi 'update' dell'istanza ce n'e' uno che registra un
 * cambio di peso (osave/oedit). I sync da inventario non scrivono eventi. */
[[nodiscard]] bool instance_has_weight_event_tx(DB* db, unsigned long long instance_id) {
	using EvQ = odb::query<object_instance_event>;
	for(const auto& ev : db->query<object_instance_event>(EvQ::instance_id == instance_id)) {
		if(ev.kind != "update" || ev.detail.null()) {
			continue;
		}
		if(detail_has_weight_change(ev.detail.get())) {
			return true;
		}
	}
	return false;
}

} // namespace

bool object_instance_apply(struct obj_data* obj, unsigned long long instance_id) {
	if(!obj || instance_id == 0) {
		return false;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return false;
	}
	try {
		const bool ok = with_odb_tx(db, [&]() {
			object_instance row;
			db->load<object_instance>(instance_id, row);
			if(row.deleted) {
				return false;
			}

			/* obj e' appena uscito da read_object(base): il peso e' quello del
			 * prototipo (guscio). Serve per l'autoriparazione dei container. */
			const int proto_weight = obj->obj_flags.weight;

			obj->obj_flags.type_flag = row.type_flag;
			obj->obj_flags.wear_flags = row.wear_flags;
			obj->obj_flags.extra_flags = static_cast<unsigned int>(row.extra_flags);
			obj->obj_flags.extra_flags2 = static_cast<unsigned int>(row.extra_flags2);
			obj->dust_hp = row.dust_hp;
			obj->dust_mana = row.dust_mana;
			obj->dust_move = row.dust_move;
			obj->dust_hp_regen = row.dust_hp_regen;
			obj->dust_mana_regen = row.dust_mana_regen;
			obj->dust_move_regen = row.dust_move_regen;
			obj->dust_spellfail = row.dust_spellfail;
			obj->obj_flags.weight = row.weight;
			/* Autoriparazione RAM: bug passato scriveva guscio-contenuto in DB.
			 * Il heal a boot (object_instance_heal_container_weights) ripara le
			 * righe; qui resta un safety net se il DB non e' ancora sanato. */
			if(row.type_flag == ITEM_CONTAINER && row.weight < proto_weight &&
			   !instance_has_weight_event_tx(db, instance_id)) {
				mudlog(LOG_CHECK,
					   "object_instance_apply: istanza %ld container peso %d -> %d (prototipo)",
					   static_cast<long>(instance_id), row.weight, proto_weight);
				obj->obj_flags.weight = proto_weight;
			}
			obj->obj_flags.cost = row.cost;
			obj->obj_flags.cost_per_day = row.cost_per_day;
			obj->obj_flags.timer = row.timer;
			obj->obj_flags.bitvector = row.bitvector;
			obj->obj_flags.value[0] = row.value0;
			obj->obj_flags.value[1] = row.value1;
			obj->obj_flags.value[2] = row.value2;
			obj->obj_flags.value[3] = row.value3;
			apply_strings(obj, row.obj_name, row.short_desc, row.description, row.action_desc);
			/* Original = prototipo (base); non ripristinare mai un 34k salvato per sbaglio. */
			{
				int orig = static_cast<int>(row.base_vnum);
				if(!row.char_vnum.null()) {
					const int cv = static_cast<int>(row.char_vnum.get());
					if(cv > 0 && (cv < LOW_EDITED_ITEMS || cv > HIGH_EDITED_ITEMS)) {
						orig = cv;
					}
				}
				obj->char_vnum = orig;
			}
			SET_BIT(obj->obj_flags.extra_flags2, ITEM2_EDIT);
			if(!row.owner_name.null() && !row.owner_name.get().empty()) {
				copy_personal_owner(obj, row.owner_name.get());
			}
			else {
				obj->personal_owner[0] = '\0';
			}

			for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
				obj->affected[i].location = 0;
				obj->affected[i].modifier = 0;
			}
			using AffQ = odb::query<object_instance_affect>;
			for(const auto& af :
				db->query<object_instance_affect>(AffQ::key.instance_id == instance_id)) {
				if(af.key.affect_slot >= MAX_OBJ_AFFECT) {
					continue;
				}
				obj->affected[af.key.affect_slot].location = af.location;
				obj->affected[af.key.affect_slot].modifier = af.modifier;
			}
			apply_instance_extradesc_tx(db, instance_id, obj);
			return true;
		});
		if(!ok) {
			return false;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_apply(%llu): %s",
			   static_cast<unsigned long long>(instance_id), e.what());
		return false;
	}
	obj->db_instance_id = instance_id;
	obj->instance_digest = 0; /* stato appena riletto/riscritto: riparti da zero */
	return true;
}

namespace {

void trim_segment(std::string& s) {
	while(!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
		s.erase(s.begin());
	}
	while(!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
		s.pop_back();
	}
}

[[nodiscard]] unsigned long flags_from_label_string(const std::string& label,
													const char* names[]) {
	if(label.empty() || label == "NONE" || label == "NOBITS") {
		return 0;
	}
	unsigned long bits = 0;
	long nr = 0;
	for(; names[nr] && *names[nr] != '\n'; ++nr) {
		const std::string flag = names[nr];
		if(flag.empty()) {
			continue;
		}
		size_t pos = 0;
		while((pos = label.find(flag, pos)) != std::string::npos) {
			const bool left_ok = (pos == 0) || label[pos - 1] == ' ';
			const bool right_ok = (pos + flag.size() == label.size()) ||
								  label[pos + flag.size()] == ' ';
			if(left_ok && right_ok) {
				SET_BIT(bits, 1UL << nr);
				break;
			}
			pos += 1;
		}
	}
	return bits;
}

[[nodiscard]] int parse_item_type_name(const std::string& name) {
	int nr = 0;
	for(; item_types[nr] && *item_types[nr] != '\n'; ++nr) {
		if(name == item_types[nr]) {
			return nr;
		}
	}
	return -1;
}

[[nodiscard]] int resolve_apply_name(const std::string& name) {
	for(int loc = 0; loc <= APPLY_SKIP; ++loc) {
		if(apply_types[loc] && *apply_types[loc] != '\n' && name == apply_types[loc]) {
			return loc;
		}
	}
	return APPLY_NONE;
}

[[nodiscard]] bool parse_affect_segment(const std::string& seg, short& loc, int& mod) {
	if(seg.size() < 2) {
		return false;
	}
	const bool remove = seg[0] == '-';
	const bool add = seg[0] == '+';
	if(!remove && !add) {
		return false;
	}
	std::string rest = seg.substr(1);
	trim_segment(rest);
	const size_t sp = rest.rfind(' ');
	if(sp == std::string::npos || sp == 0) {
		return false;
	}
	const std::string loc_name = rest.substr(0, sp);
	mod = std::atoi(rest.substr(sp + 1).c_str());
	if(remove) {
		mod = -mod;
	}
	loc = static_cast<short>(resolve_apply_name(loc_name));
	return loc != APPLY_NONE || mod == 0;
}

[[nodiscard]] bool parse_create_header(const std::string& seg, unsigned& base_vnum, int& cost,
									   int& cost_per_day) {
	if(seg.compare(0, 7, "create ") != 0) {
		return false;
	}
	unsigned base = 0;
	int c = 0;
	int cpd = 0;
	if(std::sscanf(seg.c_str(), "create base=%u cost=%d cost/day=%d", &base, &c, &cpd) < 1 ||
	   base == 0) {
		return false;
	}
	base_vnum = base;
	cost = c;
	cost_per_day = cpd;
	return true;
}

[[nodiscard]] bool split_kv(const std::string& seg, std::string& key, std::string& val) {
	const size_t eq = seg.find('=');
	if(eq == std::string::npos) {
		return false;
	}
	key = seg.substr(0, eq);
	val = seg.substr(eq + 1);
	trim_segment(key);
	trim_segment(val);
	return !key.empty();
}

bool apply_create_detail_to_obj(struct obj_data* obj, const std::string& detail) {
	if(!obj || detail.empty()) {
		return false;
	}
	std::vector<short> aff_loc(MAX_OBJ_AFFECT, 0);
	std::vector<int> aff_mod(MAX_OBJ_AFFECT, 0);
	int aff_slot = 0;

	std::string rest = detail;
	while(!rest.empty()) {
		size_t cut = rest.find(';');
		std::string seg = (cut == std::string::npos) ? rest : rest.substr(0, cut);
		rest = (cut == std::string::npos) ? std::string() : rest.substr(cut + 1);
		trim_segment(seg);
		if(seg.empty()) {
			continue;
		}

		if(seg[0] == '+' || seg[0] == '-') {
			short loc = 0;
			int mod = 0;
			if(parse_affect_segment(seg, loc, mod) && aff_slot < MAX_OBJ_AFFECT) {
				aff_loc[aff_slot] = loc;
				aff_mod[aff_slot] = mod;
				++aff_slot;
			}
			continue;
		}

		unsigned tmp_base = 0;
		int cost = 0;
		int cost_per_day = 0;
		if(parse_create_header(seg, tmp_base, cost, cost_per_day)) {
			obj->obj_flags.cost = cost;
			obj->obj_flags.cost_per_day = cost_per_day;
			continue;
		}

		std::string key;
		std::string val;
		if(!split_kv(seg, key, val)) {
			continue;
		}

		if(key == "short") {
			if(obj->short_description) {
				free(obj->short_description);
			}
			obj->short_description = strdup(val.c_str());
		}
		else if(key == "name") {
			if(obj->name) {
				free(obj->name);
			}
			obj->name = strdup(val.c_str());
		}
		else if(key == "type") {
			const int t = parse_item_type_name(val);
			if(t >= 0) {
				obj->obj_flags.type_flag = static_cast<unsigned char>(t);
			}
		}
		else if(key == "wear") {
			obj->obj_flags.wear_flags = flags_from_label_string(val, wear_bits);
		}
		else if(key == "extra") {
			obj->obj_flags.extra_flags =
				static_cast<unsigned int>(flags_from_label_string(val, extra_bits));
		}
		else if(key == "extra2") {
			obj->obj_flags.extra_flags2 =
				static_cast<unsigned int>(flags_from_label_string(val, extra_bits2));
		}
		else if(key == "AC") {
			obj->obj_flags.value[0] = std::atoi(val.c_str());
		}
		else if(key == "full_str") {
			obj->obj_flags.value[1] = std::atoi(val.c_str());
		}
		else if(key == "cost") {
			obj->obj_flags.cost = std::atoi(val.c_str());
		}
		else if(key == "cost/day") {
			obj->obj_flags.cost_per_day = std::atoi(val.c_str());
		}
		else if(key == "weight") {
			obj->obj_flags.weight = std::atoi(val.c_str());
		}
	}

	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		obj->affected[i].location = 0;
		obj->affected[i].modifier = 0;
	}
	for(int i = 0; i < aff_slot; ++i) {
		obj->affected[i].location = aff_loc[i];
		obj->affected[i].modifier = aff_mod[i];
	}
	return true;
}

} // namespace

obj_data* object_instance_materialize_create_baseline(unsigned long long instance_id) {
	if(instance_id == 0) {
		return nullptr;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return nullptr;
	}

	unsigned int base_vnum = 0;
	std::string detail;
	try {
		const bool ok = with_odb_tx(db, [&]() {
			using EvQ = odb::query<object_instance_event>;
			object_instance_event create_ev {};
			bool found = false;
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::instance_id == instance_id)) {
				if(ev.kind != "create") {
					continue;
				}
				if(!found || ev.at < create_ev.at) {
					create_ev = ev;
					found = true;
				}
			}
			if(!found) {
				return false;
			}
			if(!create_ev.detail.null() && !create_ev.detail.get().empty()) {
				detail = create_ev.detail.get();
			}
			else if(!create_ev.note.null() && !create_ev.note.get().empty()) {
				detail = create_ev.note.get();
			}
			if(detail.empty()) {
				return false;
			}
			unsigned base = 0;
			int cost = 0;
			int cpd = 0;
			const size_t semi = detail.find(';');
			const std::string header =
				(semi == std::string::npos) ? detail : detail.substr(0, semi);
			if(!parse_create_header(header, base, cost, cpd)) {
				return false;
			}
			base_vnum = base;
			return true;
		});
		if(!ok || base_vnum == 0) {
			return nullptr;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_materialize_create_baseline(%llu): %s",
			   static_cast<unsigned long long>(instance_id), e.what());
		return nullptr;
	}

	if(real_object(static_cast<int>(base_vnum)) < 0) {
		return nullptr;
	}
	struct obj_data* obj = read_object(static_cast<int>(base_vnum), VIRTUAL);
	if(obj == nullptr) {
		return nullptr;
	}
	if(!apply_create_detail_to_obj(obj, detail)) {
		extract_obj(obj);
		return nullptr;
	}
	obj->char_vnum = static_cast<int>(base_vnum);
	obj->personal_owner[0] = '\0';
	REMOVE_BIT(obj->obj_flags.extra_flags2, ITEM2_EDIT);
	REMOVE_BIT(obj->obj_flags.extra_flags2, ITEM2_PERSONAL);
	return obj;
}

bool object_instance_rebase_create_baseline(struct obj_data* obj,
											const char* system_actor) {
	if(!obj || obj->db_instance_id == 0) {
		return false;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return false;
	}
	int base = object_instance_resolve_base_vnum(obj);
	if(base <= 0) {
		base = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
	}
	if(base <= 0) {
		return false;
	}

	object_instance row {};
	fill_instance_from_obj(row, obj, base, nullptr, true, system_actor);
	const std::string detail =
		build_instance_diff(nullptr, row, nullptr, nullptr, obj);
	if(detail.empty()) {
		return false;
	}

	constexpr const char* kPaidMalusTag = "paid_malus_baseline";
	const unsigned long long instance_id = obj->db_instance_id;
	try {
		const bool ok = with_odb_tx(db, [&]() {
			using EvQ = odb::query<object_instance_event>;
			object_instance_event create_ev {};
			bool found = false;
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::instance_id == instance_id)) {
				if(ev.kind != "create") {
					continue;
				}
				if(!found || ev.at < create_ev.at) {
					create_ev = ev;
					found = true;
				}
			}
			char note_buf[128];
			snprintf(note_buf, sizeof(note_buf), "base=%d %s", base, kPaidMalusTag);
			if(found) {
				create_ev.detail = detail;
				create_ev.note = note_buf;
				db->update(create_ev);
			}
			else {
				append_instance_event_tx(db, instance_id, nullptr, "create", note_buf,
										 detail.c_str(), system_actor);
			}
			return true;
		});
		if(ok) {
			mudlog(LOG_CHECK,
				   "paid_malus_baseline: rebased create of instance %llu base %d",
				   static_cast<unsigned long long>(instance_id), base);
		}
		return ok;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_rebase_create_baseline(%llu): %s",
			   static_cast<unsigned long long>(instance_id), e.what());
		return false;
	}
}

obj_data* object_edit_load_baseline(const struct obj_data* obj) {
	if(!obj) {
		return nullptr;
	}

	auto load_world_proto = [](const struct obj_data* o) -> struct obj_data* {
		int iVNum = object_instance_resolve_base_vnum(o);
		if(iVNum <= 0) {
			iVNum = (o->item_number >= 0) ? obj_index[o->item_number].iVNum : 0;
		}
		const int rNum = real_object(iVNum);
		if(rNum < 0) {
			return nullptr;
		}
		return read_object(rNum, REAL);
	};

	/* Dopo recupero malus: create-baseline = stato post-wipe (niente ripagamento). */
	if(IS_OBJ_STAT2(obj, ITEM2_PAID_MALUS) && obj->db_instance_id != 0) {
		if(struct obj_data* baseline =
			   object_instance_materialize_create_baseline(obj->db_instance_id)) {
			return baseline;
		}
	}

	if(procarea_obj_is_reward(obj)) {
		if(obj->db_instance_id != 0) {
			if(struct obj_data* baseline =
				   object_instance_materialize_create_baseline(obj->db_instance_id)) {
				return baseline;
			}
		}
		/* Premio senza create usabile: baseline sospesa = affect vivi. */
		struct obj_data* proto = load_world_proto(obj);
		if(!proto) {
			return nullptr;
		}
		for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
			proto->affected[i].location = obj->affected[i].location;
			proto->affected[i].modifier = obj->affected[i].modifier;
		}
		return proto;
	}
	return load_world_proto(obj);
}

bool object_instance_sync(struct obj_data* obj, char_data* actor) {
	if(!obj || obj->db_instance_id == 0) {
		return false;
	}
	int base = object_instance_resolve_base_vnum(obj);
	if(base <= 0) {
		base = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;
	}
	if(base <= 0) {
		return false;
	}
	/* Stato identico all'ultimo persist riuscito: la riga DB e' gia' giusta.
	 * Il primo sync di un oggetto (digest 0) scrive sempre. */
	if(obj->instance_digest != 0 && obj->instance_digest == instance_state_digest(obj)) {
		return true;
	}
	/* Path espliciti (odust / edit_pool strip): aggiorna riga, no flood event. */
	return object_instance_persist(obj, base, obj->db_instance_id, actor, false) != 0;
}

obj_data* object_instance_materialize(unsigned long long instance_id) {
	if(instance_id == 0) {
		return nullptr;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return nullptr;
	}
	unsigned int base_vnum = 0;
	try {
		base_vnum = with_odb_tx(db, [&]() {
			object_instance row;
			db->load<object_instance>(instance_id, row);
			if(row.deleted) {
				return 0u;
			}
			return row.base_vnum;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_materialize(%llu): %s",
			   static_cast<unsigned long long>(instance_id), e.what());
		return nullptr;
	}
	if(base_vnum == 0 || real_object(static_cast<int>(base_vnum)) < 0) {
		mudlog(LOG_SYSERR, "object_instance_materialize(%llu): bad base_vnum %u",
			   static_cast<unsigned long long>(instance_id), base_vnum);
		return nullptr;
	}
	struct obj_data* obj = read_object(static_cast<int>(base_vnum), VIRTUAL);
	if(!obj) {
		return nullptr;
	}
	if(!object_instance_apply(obj, instance_id)) {
		extract_obj(obj);
		return nullptr;
	}
	/* Istanza DB: non deve saturare il max del prototipo nei reset zona. */
	object_exclude_from_zone_limit(obj);
	return obj;
}

unsigned long long object_instance_find_by_legacy_edit(unsigned edit_vnum,
													  unsigned* out_base_vnum) {
	if(out_base_vnum) {
		*out_base_vnum = 0;
	}
	if(edit_vnum == 0) {
		return 0;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return 0;
	}
	try {
		return with_odb_tx(db, [&]() {
			using Q = odb::query<object_instance>;
			object_instance row;
			if(!db->query_one<object_instance>(
				   Q::legacy_edit_vnum == edit_vnum && Q::deleted == false, row)) {
				return 0ull;
			}
			if(out_base_vnum) {
				*out_base_vnum = row.base_vnum;
			}
			return row.id;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_find_by_legacy_edit(%u): %s", edit_vnum,
			   e.what());
		return 0;
	}
}

bool object_instance_normalize_stored(unsigned* item_number,
									  unsigned long long* instance_id) {
	if(!item_number || *item_number == 0) {
		return false;
	}
	bool changed = false;

	if(instance_id && *instance_id != 0) {
		DB* db = Sql::getMysql();
		if(db) {
			try {
				unsigned base = with_odb_tx(db, [&]() {
					object_instance row;
					db->load<object_instance>(*instance_id, row);
					if(row.deleted) {
						return 0u;
					}
					return row.base_vnum;
				});
				if(base > 0 && *item_number != base) {
					*item_number = base;
					changed = true;
				}
			}
			catch(const odb::exception&) {
				/* keep existing numbers */
			}
		}
	}

	if(*item_number >= static_cast<unsigned>(LOW_EDITED_ITEMS) &&
	   *item_number <= static_cast<unsigned>(HIGH_EDITED_ITEMS)) {
		unsigned base = 0;
		const unsigned long long id =
			object_instance_find_by_legacy_edit(*item_number, &base);
		if(id != 0 && base > 0) {
			*item_number = base;
			if(instance_id && *instance_id == 0) {
				*instance_id = id;
			}
			changed = true;
		}
	}

	if(!changed && (!instance_id || *instance_id == 0)) {
		unsigned base = 0;
		const unsigned long long id =
			clan_symbol_find_active_instance(*item_number, &base);
		if(id != 0 && base > 0) {
			*item_number = base;
			if(instance_id) {
				*instance_id = id;
			}
			changed = true;
		}
	}
	return changed;
}

obj_data* object_instance_load_stored(int item_number, unsigned long long instance_id) {
	if(instance_id != 0) {
		struct obj_data* obj = object_instance_materialize(instance_id);
		if(obj) {
			return obj;
		}
		mudlog(LOG_CHECK,
			   "object_instance_load_stored: instance %llu missing, fallback vnum %d",
			   static_cast<unsigned long long>(instance_id), item_number);
	}

	if(item_number >= LOW_EDITED_ITEMS && item_number <= HIGH_EDITED_ITEMS) {
		unsigned base = 0;
		const unsigned long long id =
			object_instance_find_by_legacy_edit(static_cast<unsigned>(item_number), &base);
		if(id != 0) {
			struct obj_data* obj = object_instance_materialize(id);
			if(obj) {
				return obj;
			}
		}
	}

	if(item_number > 0) {
		const unsigned long long id =
			clan_symbol_find_active_instance(static_cast<unsigned>(item_number));
		if(id != 0) {
			struct obj_data* obj = object_instance_materialize(id);
			if(obj) {
				return obj;
			}
		}
	}

	if(item_number > 0 && real_object(item_number) > -1) {
		return read_object(item_number, VIRTUAL);
	}
	return nullptr;
}

bool object_instance_latest_event_line(unsigned long long instance_id, char* buf,
									   size_t buflen) {
	if(!buf || buflen == 0 || instance_id == 0) {
		return false;
	}
	buf[0] = '\0';
	DB* db = Sql::getMysql();
	if(!db) {
		return false;
	}
	try {
		return with_odb_tx(db, [&]() {
			using EvQ = odb::query<object_instance_event>;
			bool have = false;
			object_instance_event best {};
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::instance_id == instance_id)) {
				if(!have || ev.at > best.at || (ev.at == best.at && ev.id > best.id)) {
					best = ev;
					have = true;
				}
			}
			if(!have) {
				return false;
			}
		const std::string actor = event_actor_label(best);
		const std::string detail =
			(!best.detail.null() && !best.detail.get().empty())
				? best.detail.get()
				: ((!best.note.null() && !best.note.get().empty()) ? best.note.get() : "");
		std::string shown = detail;
		if(shown.size() > 120) {
			shown = shown.substr(0, 117) + "...";
		}
		snprintf(buf, buflen, "%s by %s at %s%s%s", best.kind.c_str(), actor.c_str(),
				 boost::posix_time::to_simple_string(best.at).c_str(),
				 shown.empty() ? "" : " - ", shown.c_str());
		return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_latest_event_line: %s", e.what());
		return false;
	}
}

namespace {

constexpr size_t kShowDbNeedleCap = 2000;
constexpr size_t kResolveNeedleCap = 20;

std::string mysql_escape(MYSQL* h, std::string_view s) {
	std::string esc;
	esc.resize(s.size() * 2 + 1);
	esc.resize(mysql_real_escape_string(h, esc.data(), s.data(),
										static_cast<unsigned long>(s.size())));
	return esc;
}

MYSQL* mysql_from_db(DB* db, odb::connection_ptr& keep_alive) {
	keep_alive = db->connection();
	return static_cast<odb::mysql::connection&>(*keep_alive).handle();
}

/* Numero denso 1..N (ORDER BY id) senza caricare la tabella. */
unsigned dense_list_num_mysql(MYSQL* h, unsigned long long instance_id, bool deleted_list) {
	if(!h || instance_id == 0) {
		return 0;
	}
	char sql[220];
	snprintf(sql, sizeof(sql),
			 "SELECT (SELECT COUNT(*) FROM object_instance x "
			 "WHERE x.deleted=%d AND x.id<=oi.id) "
			 "FROM object_instance oi WHERE oi.id=%llu AND oi.deleted=%d LIMIT 1",
			 deleted_list ? 1 : 0,
			 static_cast<unsigned long long>(instance_id), deleted_list ? 1 : 0);
	if(mysql_query(h, sql) != 0) {
		mudlog(LOG_SYSERR, "dense_list_num_mysql: %s", mysql_error(h));
		return 0;
	}
	MYSQL_RES* res = mysql_store_result(h);
	if(!res) {
		return 0;
	}
	unsigned n = 0;
	if(MYSQL_ROW row = mysql_fetch_row(res)) {
		if(row[0]) {
			n = static_cast<unsigned>(strtoul(row[0], nullptr, 10));
		}
	}
	mysql_free_result(res);
	return n;
}

unsigned long long count_instances_mysql(MYSQL* h, bool deleted_list) {
	char sql[96];
	snprintf(sql, sizeof(sql),
			 "SELECT COUNT(*) FROM object_instance WHERE deleted=%d",
			 deleted_list ? 1 : 0);
	if(mysql_query(h, sql) != 0) {
		mudlog(LOG_SYSERR, "count_instances_mysql: %s", mysql_error(h));
		return 0;
	}
	MYSQL_RES* res = mysql_store_result(h);
	if(!res) {
		return 0;
	}
	unsigned long long n = 0;
	if(MYSQL_ROW row = mysql_fetch_row(res)) {
		if(row[0]) {
			n = strtoull(row[0], nullptr, 10);
		}
	}
	mysql_free_result(res);
	return n;
}

struct InstListRow {
	unsigned list_n{0};
	unsigned long long id{0};
	unsigned base_vnum{0};
	std::string source;
	std::string owner;
	std::string short_desc;
	std::string obj_name;
};

InstListRow row_from_mysql(MYSQL_ROW row, unsigned long* lengths) {
	InstListRow r;
	auto col = [&](unsigned i) -> std::string {
		if(!row[i] || !lengths) {
			return row[i] ? std::string(row[i]) : std::string{};
		}
		return std::string(row[i], lengths[i]);
	};
	if(row[0]) {
		r.list_n = static_cast<unsigned>(strtoul(row[0], nullptr, 10));
	}
	if(row[1]) {
		r.id = strtoull(row[1], nullptr, 10);
	}
	if(row[2]) {
		r.base_vnum = static_cast<unsigned>(strtoul(row[2], nullptr, 10));
	}
	r.source = col(3);
	r.owner = col(4);
	if(r.owner.empty()) {
		r.owner = "-";
	}
	r.short_desc = col(5);
	r.obj_name = col(6);
	return r;
}

constexpr const char* kInstListSelect =
	"SELECT "
	"(SELECT COUNT(*) FROM object_instance x WHERE x.deleted=oi.deleted AND x.id<=oi.id), "
	"oi.id, oi.base_vnum, IFNULL(oi.source,''), IFNULL(oi.owner_name,''), "
	"oi.short_desc, oi.obj_name "
	"FROM object_instance oi ";

bool fetch_instance_by_list_n(MYSQL* h, bool deleted_list, unsigned long long list_n,
							  InstListRow& out) {
	if(!h || list_n == 0) {
		return false;
	}
	std::ostringstream sql;
	sql << kInstListSelect << "WHERE oi.deleted=" << (deleted_list ? 1 : 0)
		<< " ORDER BY oi.id LIMIT 1 OFFSET " << (list_n - 1);
	if(mysql_query(h, sql.str().c_str()) != 0) {
		mudlog(LOG_SYSERR, "fetch_instance_by_list_n: %s", mysql_error(h));
		return false;
	}
	MYSQL_RES* res = mysql_store_result(h);
	if(!res) {
		return false;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	if(!row) {
		mysql_free_result(res);
		return false;
	}
	out = row_from_mysql(row, mysql_fetch_lengths(res));
	mysql_free_result(res);
	return out.id != 0;
}

std::vector<InstListRow> fetch_instances_by_needle(MYSQL* h, bool deleted_list,
												   const std::string& needle, size_t cap,
												   unsigned long long* match_total) {
	std::vector<InstListRow> out;
	if(match_total) {
		*match_total = 0;
	}
	if(!h || needle.empty()) {
		return out;
	}
	const std::string esc = mysql_escape(h, needle);
	std::string like_pat;
	like_pat.reserve(esc.size() * 2 + 2);
	like_pat.push_back('%');
	for(char c : esc) {
		if(c == '%' || c == '_' || c == '\\') {
			like_pat.push_back('\\');
		}
		like_pat.push_back(c);
	}
	like_pat.push_back('%');
	const std::string like =
		"LOWER(CONCAT(IFNULL(oi.short_desc,''),' ',IFNULL(oi.obj_name,''),' ',"
		"IFNULL(oi.owner_name,''))) LIKE LOWER('" +
		like_pat + "')";

	{
		std::ostringstream cnt;
		cnt << "SELECT COUNT(*) FROM object_instance oi WHERE oi.deleted="
			<< (deleted_list ? 1 : 0) << " AND " << like;
		if(mysql_query(h, cnt.str().c_str()) == 0) {
			if(MYSQL_RES* res = mysql_store_result(h)) {
				if(MYSQL_ROW row = mysql_fetch_row(res)) {
					if(row[0] && match_total) {
						*match_total = strtoull(row[0], nullptr, 10);
					}
				}
				mysql_free_result(res);
			}
		}
		else {
			mudlog(LOG_SYSERR, "fetch_instances_by_needle count: %s", mysql_error(h));
		}
	}

	std::ostringstream sql;
	sql << kInstListSelect << "WHERE oi.deleted=" << (deleted_list ? 1 : 0) << " AND " << like
		<< " ORDER BY oi.id LIMIT " << cap;
	if(mysql_query(h, sql.str().c_str()) != 0) {
		mudlog(LOG_SYSERR, "fetch_instances_by_needle: %s", mysql_error(h));
		return out;
	}
	MYSQL_RES* res = mysql_store_result(h);
	if(!res) {
		return out;
	}
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		out.push_back(row_from_mysql(row, mysql_fetch_lengths(res)));
	}
	mysql_free_result(res);
	return out;
}

/*
 * Elenco intero in una sola query. Numero lista = posizione (ORDER BY id),
 * identico al conteggio denso usato da dense_list_num_mysql.
 */
std::vector<InstListRow> fetch_all_instances(MYSQL* h, bool deleted_list) {
	std::vector<InstListRow> out;
	if(!h) {
		return out;
	}
	std::ostringstream sql;
	sql << "SELECT 0, oi.id, oi.base_vnum, IFNULL(oi.source,''), IFNULL(oi.owner_name,''), "
		   "oi.short_desc, oi.obj_name FROM object_instance oi WHERE oi.deleted="
		<< (deleted_list ? 1 : 0) << " ORDER BY oi.id";
	if(mysql_query(h, sql.str().c_str()) != 0) {
		mudlog(LOG_SYSERR, "fetch_all_instances: %s", mysql_error(h));
		return out;
	}
	MYSQL_RES* res = mysql_store_result(h);
	if(!res) {
		return out;
	}
	out.reserve(static_cast<size_t>(mysql_num_rows(res)));
	unsigned n = 0;
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		InstListRow r = row_from_mysql(row, mysql_fetch_lengths(res));
		r.list_n = ++n;
		out.push_back(std::move(r));
	}
	mysql_free_result(res);
	return out;
}

/*
 * Campo per una riga di elenco: i codici colore ($c....) restano, a capo e tab
 * diventano spazi. Non si tronca il testo grezzo: tagliare in mezzo a un
 * $c.... rompe ParseAnsiColors.
 */
std::string list_field(const std::string& s) {
	std::string out = s;
	for(char& c : out) {
		if(c == '\n' || c == '\r' || c == '\t') {
			c = ' ';
		}
	}
	return out;
}

std::string lower_ascii_copy(const char* s) {
	std::string out = s ? s : "";
	for(char& c : out) {
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	}
	return out;
}

std::unordered_set<std::string> online_pc_names_lower() {
	std::unordered_set<std::string> names;
	for(struct char_data* c = character_list; c; c = c->next) {
		if(IS_NPC(c) || !GET_NAME(c)) {
			continue;
		}
		names.insert(lower_ascii_copy(GET_NAME(c)));
	}
	return names;
}

std::unordered_map<unsigned long long, unsigned>
count_online_for_ids(const std::unordered_set<unsigned long long>& ids) {
	std::unordered_map<unsigned long long, unsigned> counts;
	if(ids.empty()) {
		return counts;
	}
	for(struct obj_data* obj = object_list; obj; obj = obj->next) {
		if(obj->db_instance_id != 0 && ids.count(obj->db_instance_id) != 0) {
			++counts[obj->db_instance_id];
		}
	}
	return counts;
}

/*
 * Inventario MySQL offline solo per gli id richiesti (PG online esclusi:
 * gia' in object_list → evita doppio conteggio).
 */
std::unordered_map<unsigned long long, unsigned>
count_inventory_for_ids(MYSQL* h, const std::unordered_set<unsigned long long>& ids) {
	std::unordered_map<unsigned long long, unsigned> counts;
	if(!h || ids.empty()) {
		return counts;
	}
	const auto online_names = online_pc_names_lower();
	std::ostringstream sql;
	sql << "SELECT ci.instance_id, t.name FROM character_inventory ci "
		   "INNER JOIN toon t ON t.id = ci.toon_id "
		   "WHERE ";
	/* Poche righe: IN (...). Elenco intero: una scansione sola, niente lista enorme. */
	if(ids.size() <= 200) {
		sql << "ci.instance_id IN (";
		bool first = true;
		for(unsigned long long id : ids) {
			if(!first) {
				sql << ',';
			}
			first = false;
			sql << id;
		}
		sql << ")";
	}
	else {
		sql << "ci.instance_id IS NOT NULL";
	}
	sql << " AND (ci.deleted = 0 OR ci.deleted IS NULL) "
		   "AND t.migrated_at IS NOT NULL";
	if(mysql_query(h, sql.str().c_str()) != 0) {
		mudlog(LOG_SYSERR, "count_inventory_for_ids: %s", mysql_error(h));
		return counts;
	}
	MYSQL_RES* res = mysql_store_result(h);
	if(!res) {
		return counts;
	}
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		if(!row[0]) {
			continue;
		}
		const unsigned long long iid = strtoull(row[0], nullptr, 10);
		if(iid == 0) {
			continue;
		}
		if(row[1] && online_names.count(lower_ascii_copy(row[1])) != 0) {
			continue;
		}
		++counts[iid];
	}
	mysql_free_result(res);
	return counts;
}

} // namespace

unsigned object_instance_active_list_num(unsigned long long instance_id) {
	if(instance_id == 0) {
		return 0;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return 0;
	}
	try {
		return with_odb_tx(db, [&]() {
			odb::connection_ptr cp;
			return dense_list_num_mysql(mysql_from_db(db, cp), instance_id, false);
		});
	}
	catch(const odb::exception&) {
		return 0;
	}
}

unsigned object_instance_deleted_list_num(unsigned long long instance_id) {
	if(instance_id == 0) {
		return 0;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return 0;
	}
	try {
		return with_odb_tx(db, [&]() {
			odb::connection_ptr cp;
			return dense_list_num_mysql(mysql_from_db(db, cp), instance_id, true);
		});
	}
	catch(const odb::exception&) {
		return 0;
	}
}

unsigned long long object_instance_resolve_id(struct char_data* ch, const char* filter,
											 bool deleted_list) {
	if(!filter || !*filter) {
		if(ch) {
			send_to_char(
				deleted_list
					? "Uso: show db history deleted <n>\n\r"
					: "Uso: oload/odelete/show db <n|short|nome|owner>\n\r",
				ch);
		}
		return 0;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		if(ch) {
			send_to_char("Nessuna connessione MySQL.\n\r", ch);
		}
		return 0;
	}

	const char* list_label = deleted_list ? "cancellati" : "attivi";

	if(isdigit(static_cast<unsigned char>(*filter))) {
		const unsigned long long list_n = strtoull(filter, nullptr, 10);
		if(list_n == 0) {
			if(ch) {
				send_to_char("numero lista non valido.\n\r", ch);
			}
			return 0;
		}
		try {
			InstListRow row;
			const bool ok = with_odb_tx(db, [&]() {
				odb::connection_ptr cp;
				return fetch_instance_by_list_n(mysql_from_db(db, cp), deleted_list, list_n,
												row);
			});
			if(!ok || row.id == 0) {
				if(ch) {
					char buf[160];
					snprintf(buf, sizeof(buf),
							 "Nessun edit #%llu nella lista %s.\n\r",
							 static_cast<unsigned long long>(list_n), list_label);
					send_to_char(buf, ch);
				}
				return 0;
			}
			return row.id;
		}
		catch(const odb::exception& e) {
			mudlog(LOG_SYSERR, "object_instance_resolve_id: %s", e.what());
			if(ch) {
				send_to_char("Errore lettura object_instance.\n\r", ch);
			}
			return 0;
		}
	}

	std::string needle = filter;
	for(char& c : needle) {
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
	}

	std::vector<InstListRow> hits;
	try {
		with_odb_tx(db, [&]() {
			odb::connection_ptr cp;
			hits = fetch_instances_by_needle(mysql_from_db(db, cp), deleted_list, needle,
											 kResolveNeedleCap, nullptr);
			return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_resolve_id: %s", e.what());
		if(ch) {
			send_to_char("Errore lettura object_instance.\n\r", ch);
		}
		return 0;
	}

	if(hits.empty()) {
		if(ch) {
			send_to_char("Nessun edit corrisponde.\n\r", ch);
		}
		return 0;
	}
	if(hits.size() == 1) {
		return hits[0].id;
	}
	if(ch) {
		char line[256];
		send_to_char("Piu' edit corrispondono, specifica il numero lista:\n\r", ch);
		for(const InstListRow& h : hits) {
			snprintf(line, sizeof(line), "  #%u base %u owner %-20.20s %s\n\r", h.list_n,
					 h.base_vnum, h.owner.c_str(), h.short_desc.c_str());
			send_to_char(line, ch);
		}
	}
	return 0;
}

void object_instance_show_list(struct char_data* ch, const char* filter, bool deleted_list) {
	if(!ch) {
		return;
	}
	if(!ch->desc) {
		return;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		send_to_char("Nessuna connessione MySQL.\n\r", ch);
		return;
	}

	unsigned long long want_list_n = 0;
	std::string needle;
	if(filter && *filter) {
		if(isdigit(static_cast<unsigned char>(*filter))) {
			want_list_n = strtoull(filter, nullptr, 10);
		}
		else {
			needle = filter;
			for(char& c : needle) {
				c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
			}
		}
	}

	using clock = std::chrono::steady_clock;
	const auto t0 = clock::now();
	const auto ms_since = [](clock::time_point from) {
		return static_cast<long long>(
			std::chrono::duration_cast<std::chrono::milliseconds>(clock::now() - from)
				.count());
	};

	std::vector<InstListRow> rows;
	unsigned long long total = 0;
	try {
		with_odb_tx(db, [&]() {
			odb::connection_ptr cp;
			MYSQL* h = mysql_from_db(db, cp);
			total = count_instances_mysql(h, deleted_list);
			if(want_list_n > 0) {
				InstListRow one;
				if(fetch_instance_by_list_n(h, deleted_list, want_list_n, one)) {
					rows.push_back(std::move(one));
				}
			}
			else if(!needle.empty()) {
				rows = fetch_instances_by_needle(h, deleted_list, needle, kShowDbNeedleCap,
												 nullptr);
			}
			else {
				rows = fetch_all_instances(h, deleted_list);
			}
			return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_show_list: %s", e.what());
		send_to_char("Errore lettura object_instance.\n\r", ch);
		return;
	}
	const long long ms_rows = ms_since(t0);

	std::unordered_set<unsigned long long> ids;
	ids.reserve(rows.size());
	for(const auto& r : rows) {
		ids.insert(r.id);
	}
	const auto online = count_online_for_ids(ids);
	std::unordered_map<unsigned long long, unsigned> in_db;
	try {
		with_odb_tx(db, [&]() {
			odb::connection_ptr cp;
			in_db = count_inventory_for_ids(mysql_from_db(db, cp), ids);
			return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_show_list inv: %s", e.what());
	}

	std::string out;
	out.reserve(rows.size() * 120 + 256);
	char line[640];
	snprintf(line, sizeof(line), "%s (totale DB: %llu)\n\r",
			 deleted_list ? "Edits cancellati:" : "Edits attivi:",
			 static_cast<unsigned long long>(total));
	out += line;
	out += "   #   base  src   on  db tot owner                short / name\n\r";
	out += "---- ------ ---- ---- --- --- -------------------- ------------------------------\n\r";

	int shown = 0;
	int multi = 0;
	for(const auto& row : rows) {
		unsigned on = 0;
		unsigned dbn = 0;
		if(const auto it = online.find(row.id); it != online.end()) {
			on = it->second;
		}
		if(const auto it = in_db.find(row.id); it != in_db.end()) {
			dbn = it->second;
		}
		const unsigned tot = on + dbn;
		const std::string src = format_instance_source_short(row.source);
		const bool clan_shared = (row.source == kObjInstSourceClanSymbol);
		const bool dup_warn = (tot > 1 && !clan_shared);
		if(dup_warn) {
			++multi;
		}
		const std::string owner = list_field(row.owner);
		const std::string sh = list_field(row.short_desc);
		const std::string nm = list_field(row.obj_name);
		snprintf(line, sizeof(line),
				 "$c0007%4u %6u %4s %4u %3u %3u%s %-20.20s %s$c0007 (%s)$c0007\n\r",
				 row.list_n, row.base_vnum, src.c_str(), on, dbn, tot, dup_warn ? "*" : " ",
				 owner.c_str(), sh.c_str(), nm.c_str());
		out += line;
		++shown;
	}

	if(shown == 0) {
		out += "Nessun edit corrisponde.\n\r";
	}
	else {
		snprintf(line, sizeof(line),
				 "%d mostrati / %llu in lista. tot=on+db(offline). "
				 "Con tot>1: %d (* possibili duplicati).\n\r",
				 shown, static_cast<unsigned long long>(total), multi);
		out += line;
		if(!needle.empty() && rows.size() >= kShowDbNeedleCap) {
			snprintf(line, sizeof(line),
					 "Mostrati i primi %zu risultati. Restringi il filtro.\n\r",
					 kShowDbNeedleCap);
			out += line;
		}
	}
	mudlog(LOG_CHECK, "show db: rows=%zu bytes=%zu rows_ms=%lld total_ms=%lld",
		   rows.size(), out.size(), ms_rows, ms_since(t0));
	/* Pager del PG: con "set pause off" scorre tutto in un colpo. */
	page_string(ch->desc, out.c_str(), true);
}

namespace {

[[nodiscard]] bool apply_loc_is_bitmask(short loc) noexcept {
	switch(loc) {
	case APPLY_M_IMMUNE:
	case APPLY_IMMUNE:
	case APPLY_SUSC:
	case APPLY_SPELL:
	case APPLY_AFF2:
		return true;
	default:
		return false;
	}
}

[[nodiscard]] struct char_data* find_online_pc_ci(const char* name) {
	if(!name || !*name) {
		return nullptr;
	}
	for(struct char_data* i = character_list; i; i = i->next) {
		if(IS_PC(i) && GET_NAME(i) && strcasecmp(GET_NAME(i), name) == 0) {
			return i;
		}
	}
	return nullptr;
}

struct AffectTotals {
	std::map<short, long long> numeric;
	std::map<short, unsigned long> bits;
};

void accumulate_affect_slot(AffectTotals& tot, short loc, int mod) {
	if(loc == APPLY_NONE || loc == APPLY_SKIP || mod == 0) {
		return;
	}
	if(apply_loc_is_bitmask(loc)) {
		tot.bits[loc] |= static_cast<unsigned long>(mod);
	}
	else {
		tot.numeric[loc] += mod;
	}
}

void accumulate_obj_affects(const struct obj_data* obj, AffectTotals& tot) {
	if(!obj) {
		return;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		accumulate_affect_slot(tot, static_cast<short>(obj->affected[i].location),
							   obj->affected[i].modifier);
	}
}

[[nodiscard]] bool load_instance_affects(MYSQL* h, unsigned long long iid,
										 AffectTotals& tot) {
	std::ostringstream asql;
	asql << "SELECT location, modifier FROM object_instance_affect "
			"WHERE key_instance_id="
		 << iid;
	if(mysql_query(h, asql.str().c_str()) != 0) {
		return false;
	}
	MYSQL_RES* res = mysql_store_result(h);
	if(!res) {
		return false;
	}
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		if(!row[0] || !row[1]) {
			continue;
		}
		accumulate_affect_slot(tot, static_cast<short>(atoi(row[0])), atoi(row[1]));
	}
	mysql_free_result(res);
	return true;
}

[[nodiscard]] const AffectTotals& proto_affects_cached(
	unsigned base_vnum, std::map<unsigned, AffectTotals>& cache) {
	if(const auto it = cache.find(base_vnum); it != cache.end()) {
		return it->second;
	}
	AffectTotals tot;
	if(base_vnum != 0 && real_object(static_cast<int>(base_vnum)) >= 0) {
		if(struct obj_data* proto =
			   read_object(static_cast<int>(base_vnum), VIRTUAL)) {
			accumulate_obj_affects(proto, tot);
			extract_obj(proto);
		}
	}
	return cache.emplace(base_vnum, std::move(tot)).first->second;
}

/**
 * Create-baseline solo per premi Dimensione (rolled nello snapshot).
 * Gli edit god/portale tengono il create gia' "pieno" di edit: vs create
 * i delta sarebbero tutti 0 - per quelli si usa il proto mondo.
 */
[[nodiscard]] bool instance_uses_create_baseline(const std::string& source,
												 int extra_flags2) noexcept {
	if(source == kObjInstSourceProcareaLoot) {
		return true;
	}
	return IS_SET(static_cast<unsigned long>(extra_flags2), ITEM2_PROCAREA_REWARD) != 0;
}

[[nodiscard]] const AffectTotals& baseline_affects_for_instance(
	unsigned long long instance_id, unsigned base_vnum, bool use_create_snapshot,
	std::map<unsigned long long, AffectTotals>& create_cache,
	std::map<unsigned, AffectTotals>& proto_cache) {
	if(!use_create_snapshot) {
		return proto_affects_cached(base_vnum, proto_cache);
	}
	if(const auto it = create_cache.find(instance_id); it != create_cache.end()) {
		return it->second;
	}
	AffectTotals tot;
	if(instance_id != 0) {
		if(struct obj_data* baseline =
			   object_instance_materialize_create_baseline(instance_id)) {
			accumulate_obj_affects(baseline, tot);
			extract_obj(baseline);
			return create_cache.emplace(instance_id, std::move(tot)).first->second;
		}
	}
	/* Procarea senza create usabile: meglio proto mondo che inventare. */
	tot = proto_affects_cached(base_vnum, proto_cache);
	return create_cache.emplace(instance_id, std::move(tot)).first->second;
}

[[nodiscard]] long long affect_num(const AffectTotals& t, short loc) {
	const auto it = t.numeric.find(loc);
	return it == t.numeric.end() ? 0 : it->second;
}

[[nodiscard]] unsigned long affect_bits(const AffectTotals& t, short loc) {
	const auto it = t.bits.find(loc);
	return it == t.bits.end() ? 0ul : it->second;
}

[[nodiscard]] long long affect_delta(const AffectTotals& edited,
									 const AffectTotals& proto, short loc) {
	return affect_num(edited, loc) - affect_num(proto, loc);
}

void add_edit_deltas(const AffectTotals& edited, const AffectTotals& proto,
					 std::map<short, long long>& numeric_totals,
					 std::map<short, unsigned long>& bit_added,
					 std::map<short, unsigned long>& bit_removed) {
	std::unordered_set<short> locs;
	for(const auto& kv : edited.numeric) {
		locs.insert(kv.first);
	}
	for(const auto& kv : proto.numeric) {
		locs.insert(kv.first);
	}
	for(const auto& kv : edited.bits) {
		locs.insert(kv.first);
	}
	for(const auto& kv : proto.bits) {
		locs.insert(kv.first);
	}

	for(short loc : locs) {
		if(edit_pool_is_pool_apply(loc)) {
			/* Gia' nel pool PG. */
			continue;
		}
		if(apply_loc_is_bitmask(loc)) {
			const unsigned long e = affect_bits(edited, loc);
			const unsigned long p = affect_bits(proto, loc);
			const unsigned long added = e & ~p;
			const unsigned long removed = p & ~e;
			if(added) {
				bit_added[loc] |= added;
			}
			if(removed) {
				bit_removed[loc] |= removed;
			}
		}
		else {
			const long long delta = affect_delta(edited, proto, loc);
			if(delta != 0) {
				numeric_totals[loc] += delta;
			}
		}
	}
}

/* Listino edits (nebbiearcane.it/listino-edits): tetti PG / per pezzo. */
constexpr int kListinoMaxPieces = 21;
constexpr int kListinoMaxDamSp = 30;
constexpr int kListinoPerPieceDam = 2;
constexpr int kListinoPerPieceHr = 2;
constexpr int kListinoPerPieceArmor = -40;
constexpr int kListinoPerPieceStat = 3;
constexpr int kListinoMaxHitroll = kListinoPerPieceHr * kListinoMaxPieces;

constexpr unsigned long kListinoSpellBits =
	AFF_TELEPATHY | AFF_GLOBE_DARKNESS | AFF_WATERBREATH | AFF_TRUE_SIGHT |
	AFF_INVISIBLE | AFF_SENSE_LIFE | AFF_SCRYING | AFF_PROTECT_FROM_EVIL |
	AFF_FLYING;
constexpr unsigned long kListinoSpell2Bits = AFF2_DANGER_SENSE;

[[nodiscard]] long long map_num(const std::map<short, long long>& m, short loc) {
	const auto it = m.find(loc);
	return it == m.end() ? 0 : it->second;
}

[[nodiscard]] unsigned long map_bits(const std::map<short, unsigned long>& m,
									 short loc) {
	const auto it = m.find(loc);
	return it == m.end() ? 0ul : it->second;
}

/* Nomi listino solo per show edits / edits: non tocca affected_bits globale.
 * Remap solo sulla tabella EN; la tabella IT ha gia' i nomi display. */
[[nodiscard]] const char* listino_bit_display_name(const char* name,
												   bool italian) noexcept {
	if(!name) {
		return "";
	}
	if(italian) {
		return name;
	}
	if(std::strcmp(name, "SENCE-LIFE") == 0) {
		return "SENSE-LIFE";
	}
	if(std::strcmp(name, "TRUE SIGHT") == 0) {
		return "TRUE-SIGHT";
	}
	if(std::strcmp(name, "DARKNESS") == 0) {
		return "GLOBE-DARKNESS";
	}
	return name;
}

void append_bit_names_filtered(std::ostringstream& out, unsigned long bits,
							   const char* names[], unsigned long mask,
							   const char* color, bool italian) {
	bool first = true;
	unsigned long b = bits & mask;
	const char* col = (color && *color) ? color : "";
	const char* reset = (color && *color) ? "$c0007" : "";
	for(int i = 0; b && names && names[i] && names[i][0] != '\n'; ++i) {
		const unsigned long bit = 1ul << i;
		if(b & bit) {
			if(!first) {
				out << ' ';
			}
			out << col << listino_bit_display_name(names[i], italian) << reset;
			first = false;
			b &= ~bit;
		}
	}
	if(first) {
		out << "$c0008-$c0007";
	}
}

/* Toglie $cNNNN e $$cNNNN solo se dopo la c ci sono 4 cifre.
 * color_code_at / ParseAnsiColors non richiedono le cifre, quindi
 * un helper locale: evito di mangiare testi tipo $corazza$. */
std::string strip_color_codes(const std::string& s) {
	std::string out;
	out.reserve(s.size());
	for(std::size_t i = 0; i < s.size();) {
		if(s[i] == '$') {
			std::size_t digits = 0;
			if(i + 1 < s.size() && (s[i + 1] == 'c' || s[i + 1] == 'C')) {
				digits = i + 2;
			}
			else if(i + 2 < s.size() && s[i + 1] == '$' &&
					(s[i + 2] == 'c' || s[i + 2] == 'C')) {
				digits = i + 3;
			}
			if(digits != 0 && digits + 3 < s.size() &&
			   std::isdigit(static_cast<unsigned char>(s[digits])) &&
			   std::isdigit(static_cast<unsigned char>(s[digits + 1])) &&
			   std::isdigit(static_cast<unsigned char>(s[digits + 2])) &&
			   std::isdigit(static_cast<unsigned char>(s[digits + 3]))) {
				i = digits + 4;
				continue;
			}
		}
		out.push_back(s[i]);
		++i;
	}
	return out;
}

std::string short_label(const std::string& short_desc) {
	std::string s = strip_color_codes(short_desc);
	while(!s.empty() && s.front() == ' ') {
		s.erase(s.begin());
	}
	if(s.size() > 24) {
		s.resize(24);
		s += "..";
	}
	return s.empty() ? "?" : s;
}

/* Pieno verde, parziale giallo, oltre il cap rosso, zero neutro.
 * I colori stanno intorno al testo, cosi' non spostano allineamenti. */
[[nodiscard]] const char* ratio_color(long long cur, long long maxv) noexcept {
	if(maxv > 0 && cur > maxv) {
		return "$c0009";
	}
	if(maxv > 0 && cur == maxv) {
		return "$c0010";
	}
	if(cur > 0) {
		return "$c0011";
	}
	return "$c0007";
}

struct EditTotalsData {
	std::string canon;
	unsigned long long toon_id{0};
	char_edit_pool_data pool {};
	short edit_spellfail{0};
	short overedit_spellfail{0};
	short overedit_dispel_bonus{0};
	/* Resistenze editpool (indice = posizione bit IMM_*). */
	std::array<short, kMaxResistTypes> edit_resist {};
	std::array<short, kMaxResistTypes> overedit_resist {};
	bool have_pool{false};
	unsigned n_instances{0};
	unsigned n_clan_symbols{0}; /* simbolo clan tenuto (non conta nel cap pezzi) */
	std::map<short, long long> numeric_totals;
	std::map<short, unsigned long> bit_added;
	std::map<short, unsigned long> bit_removed;
	unsigned long spell_present{0}; /* OR attuale APPLY_SPELL sui pezzi */
	unsigned long aff2_present{0}; /* OR attuale APPLY_AFF2 sui pezzi */
	std::vector<std::string> piece_warn;
};

[[nodiscard]] unsigned count_held_clan_symbols(struct char_data* ch) {
	if(!ch) {
		return 0;
	}
	unsigned n = 0;
	for(int i = 0; i < MAX_WEAR; ++i) {
		if(clan_symbol_is_obj(ch->equipment[i])) {
			++n;
		}
	}
	for(struct obj_data* obj = ch->carrying; obj; obj = obj->next_content) {
		if(clan_symbol_is_obj(obj)) {
			++n;
		}
		for(struct obj_data* in = obj->contains; in; in = in->next_content) {
			if(clan_symbol_is_obj(in)) {
				++n;
			}
		}
	}
	return n;
}

enum class EditTotalsStatus { Ok, NoDb, DbError, NotFound };

[[nodiscard]] EditTotalsStatus collect_edit_totals(const char* name,
												   EditTotalsData& data) {
	data = {};
	if(!name || !*name) {
		return EditTotalsStatus::NotFound;
	}

	DB* db = Sql::getMysql();
	if(!db) {
		return EditTotalsStatus::NoDb;
	}

	try {
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();

		std::string esc;
		esc.resize(std::strlen(name) * 2 + 1);
		esc.resize(mysql_real_escape_string(
			h, esc.data(), name, static_cast<unsigned long>(std::strlen(name))));

		{
			std::ostringstream sql;
			sql << "SELECT id, name FROM toon WHERE LOWER(name)=LOWER('" << esc
				<< "') LIMIT 1";
			if(mysql_query(h, sql.str().c_str()) == 0) {
				MYSQL_RES* res = mysql_store_result(h);
				if(res) {
					if(MYSQL_ROW row = mysql_fetch_row(res)) {
						if(row[0]) {
							data.toon_id = strtoull(row[0], nullptr, 10);
						}
						if(row[1]) {
							data.canon = row[1];
						}
					}
					mysql_free_result(res);
				}
			}
		}
		if(data.canon.empty()) {
			data.canon = name;
		}

		if(struct char_data* online = find_online_pc_ci(data.canon.c_str())) {
			data.pool = online->edit_pool;
			data.edit_spellfail = online->edit_spellfail;
			data.overedit_spellfail = online->overedit_spellfail;
			data.overedit_dispel_bonus = online->overedit_dispel_bonus;
			for(std::size_t i = 0; i < data.edit_resist.size(); ++i) {
				data.edit_resist[i] = online->edit_resistance[i];
				data.overedit_resist[i] = online->overedit_resistance[i];
			}
			data.have_pool = true;
		}
		else if(data.toon_id != 0) {
			std::ostringstream sql;
			sql << "SELECT edit_hp, edit_mana, edit_move, edit_hp_regen, "
				   "edit_mana_regen, edit_move_regen, overedit_hp, overedit_mana, "
				   "overedit_move, overedit_hp_regen, overedit_mana_regen, "
				   "overedit_move_regen, edit_spellfail, overedit_spellfail, "
				   "overedit_dispel_bonus "
				   "FROM character_stats WHERE toon_id="
				<< data.toon_id << " LIMIT 1";
			if(mysql_query(h, sql.str().c_str()) == 0) {
				MYSQL_RES* res = mysql_store_result(h);
				if(res) {
					if(MYSQL_ROW row = mysql_fetch_row(res)) {
						auto as_short = [](const char* s) -> short {
							return s ? static_cast<short>(atoi(s)) : 0;
						};
						data.pool.edit_hp = as_short(row[0]);
						data.pool.edit_mana = as_short(row[1]);
						data.pool.edit_move = as_short(row[2]);
						data.pool.edit_hp_regen = as_short(row[3]);
						data.pool.edit_mana_regen = as_short(row[4]);
						data.pool.edit_move_regen = as_short(row[5]);
						data.pool.overedit_hp = as_short(row[6]);
						data.pool.overedit_mana = as_short(row[7]);
						data.pool.overedit_move = as_short(row[8]);
						data.pool.overedit_hp_regen = as_short(row[9]);
						data.pool.overedit_mana_regen = as_short(row[10]);
						data.pool.overedit_move_regen = as_short(row[11]);
						data.edit_spellfail = as_short(row[12]);
						data.overedit_spellfail = as_short(row[13]);
						data.overedit_dispel_bonus = as_short(row[14]);
						data.have_pool = true;
					}
					mysql_free_result(res);
				}
			}
		}

		if(!find_online_pc_ci(data.canon.c_str()) && data.toon_id != 0) {
			std::ostringstream rsql;
			rsql << "SELECT damage_type, edit_value, overedit_value "
					"FROM character_resistance WHERE toon_id="
				 << data.toon_id
				 << " AND (edit_value <> 0 OR overedit_value <> 0)";
			if(mysql_query(h, rsql.str().c_str()) == 0) {
				if(MYSQL_RES* res = mysql_store_result(h)) {
					while(MYSQL_ROW row = mysql_fetch_row(res)) {
						const unsigned bit =
							row[0] ? static_cast<unsigned>(strtoul(row[0], nullptr, 10)) : 0u;
						const int slot = edit_pool_resist_slot(bit);
						if(slot < 0) {
							continue;
						}
						const auto idx = static_cast<std::size_t>(slot);
						data.edit_resist[idx] =
							row[1] ? static_cast<short>(atoi(row[1])) : 0;
						data.overedit_resist[idx] =
							row[2] ? static_cast<short>(atoi(row[2])) : 0;
					}
					mysql_free_result(res);
				}
			}
		}

		std::ostringstream sql;
		sql << "SELECT oi.id, oi.base_vnum, oi.short_desc, IFNULL(oi.source,''), "
			   "oi.extra_flags2 FROM object_instance oi WHERE "
			   "(oi.deleted = 0 OR oi.deleted IS NULL) "
			   "AND (oi.source IS NULL OR oi.source <> '"
			<< kObjInstSourceClanSymbol << "') AND (";
		if(data.toon_id != 0) {
			sql << "oi.owner_toon_id=" << data.toon_id << " OR ";
		}
		sql << "LOWER(oi.owner_name)=LOWER('" << esc << "'))";

		struct InstRef {
			unsigned long long id;
			unsigned base_vnum;
			std::string short_desc;
			std::string source;
			int extra_flags2{0};
		};
		std::vector<InstRef> instances;
		if(mysql_query(h, sql.str().c_str()) == 0) {
			MYSQL_RES* res = mysql_store_result(h);
			if(res) {
				while(MYSQL_ROW row = mysql_fetch_row(res)) {
					if(!row[0]) {
						continue;
					}
					InstRef r {};
					r.id = strtoull(row[0], nullptr, 10);
					r.base_vnum = row[1] ? static_cast<unsigned>(strtoul(row[1], nullptr, 10))
										 : 0u;
					if(row[2]) {
						r.short_desc = row[2];
					}
					if(row[3]) {
						r.source = row[3];
					}
					r.extra_flags2 = row[4] ? atoi(row[4]) : 0;
					instances.push_back(std::move(r));
				}
				mysql_free_result(res);
			}
		}
		data.n_instances = static_cast<unsigned>(instances.size());

		std::map<unsigned, AffectTotals> proto_cache;
		std::map<unsigned long long, AffectTotals> create_cache;
		for(const InstRef& inst : instances) {
			AffectTotals edited;
			if(!load_instance_affects(h, inst.id, edited)) {
				continue;
			}
			data.spell_present |= affect_bits(edited, APPLY_SPELL);
			data.aff2_present |= affect_bits(edited, APPLY_AFF2);
			const bool use_create =
				instance_uses_create_baseline(inst.source, inst.extra_flags2);
			const AffectTotals& baseline = baseline_affects_for_instance(
				inst.id, inst.base_vnum, use_create, create_cache, proto_cache);
			add_edit_deltas(edited, baseline, data.numeric_totals, data.bit_added,
							data.bit_removed);

			/* Delta combat = differenza sui canali effective, non slot-per-slot. */
			const long long piece_hr =
				(affect_num(edited, APPLY_HITROLL) + affect_num(edited, APPLY_HITNDAM) +
				 affect_num(edited, APPLY_HITNSP)) -
				(affect_num(baseline, APPLY_HITROLL) + affect_num(baseline, APPLY_HITNDAM) +
				 affect_num(baseline, APPLY_HITNSP));
			const long long piece_dam =
				(affect_num(edited, APPLY_DAMROLL) + affect_num(edited, APPLY_HITNDAM)) -
				(affect_num(baseline, APPLY_DAMROLL) + affect_num(baseline, APPLY_HITNDAM));
			const long long piece_sp =
				(affect_num(edited, APPLY_SPELLPOWER) + affect_num(edited, APPLY_HITNSP)) -
				(affect_num(baseline, APPLY_SPELLPOWER) +
				 affect_num(baseline, APPLY_HITNSP));
			const long long d_ac = affect_delta(edited, baseline, APPLY_AC);

			std::ostringstream w;
			bool any_w = false;
			auto push_w = [&](const std::string& msg) {
				if(any_w) {
					w << ',';
				}
				w << msg;
				any_w = true;
			};
			if(piece_dam > kListinoPerPieceDam) {
				push_w("dam+" + std::to_string(piece_dam));
			}
			if(piece_sp > kListinoPerPieceDam) {
				push_w("sp+" + std::to_string(piece_sp));
			}
			if(piece_hr > kListinoPerPieceHr) {
				push_w("hr+" + std::to_string(piece_hr));
			}
			if(d_ac < kListinoPerPieceArmor) {
				push_w("ac" + std::to_string(d_ac));
			}
			for(short st : {static_cast<short>(APPLY_STR), static_cast<short>(APPLY_DEX),
							static_cast<short>(APPLY_CON), static_cast<short>(APPLY_INT),
							static_cast<short>(APPLY_WIS), static_cast<short>(APPLY_CHR)}) {
				const long long ds = affect_delta(edited, baseline, st);
				if(ds > kListinoPerPieceStat) {
					push_w(apply_loc_name(st) + "+" + std::to_string(ds));
				}
			}
			if(any_w) {
				data.piece_warn.push_back(short_label(inst.short_desc) + " (" + w.str() +
										  ")");
			}
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "collect_edit_totals: %s", e.what());
		return EditTotalsStatus::DbError;
	}

	if(!data.have_pool && data.n_instances == 0 && data.toon_id == 0) {
		return EditTotalsStatus::NotFound;
	}
	return EditTotalsStatus::Ok;
}

void combat_totals_from_edits(const EditTotalsData& data, long long& tot_hr,
							  long long& tot_dam, long long& tot_sp,
							  long long& tot_dam_sp, long long& tot_sf,
							  long long& tot_ac) {
	tot_hr = map_num(data.numeric_totals, APPLY_HITROLL) +
			 map_num(data.numeric_totals, APPLY_HITNDAM) +
			 map_num(data.numeric_totals, APPLY_HITNSP);
	tot_dam = map_num(data.numeric_totals, APPLY_DAMROLL) +
			  map_num(data.numeric_totals, APPLY_HITNDAM);
	tot_sp = map_num(data.numeric_totals, APPLY_SPELLPOWER) +
			 map_num(data.numeric_totals, APPLY_HITNSP);
	tot_dam_sp = tot_dam + tot_sp;
	tot_sf = map_num(data.numeric_totals, APPLY_SPELLFAIL);
	tot_ac = map_num(data.numeric_totals, APPLY_AC);
}

/* Spell listino: APPLY_SPELL (kListinoSpellBits) + DANGER-SENSE su AFF2.
 * Evita il trattino se c'e' solo danger-sense. */
void append_listino_spells(std::ostringstream& out, unsigned long spl,
						   unsigned long sp2, const char* color, bool italian) {
	const bool has_ds = (sp2 & kListinoSpell2Bits) != 0;
	const unsigned long shown = spl & kListinoSpellBits;
	const char** bit_names = italian ? affected_bits_ita : affected_bits;
	if(shown == 0 && !has_ds) {
		out << "$c0008-$c0007";
		return;
	}
	if(shown != 0) {
		append_bit_names_filtered(out, shown, bit_names, kListinoSpellBits, color,
								  italian);
	}
	if(has_ds) {
		if(shown != 0) {
			out << ' ';
		}
		const char* ds = italian ? "PERCEZIONE-PERICOLO" : "DANGER-SENSE";
		if(color && *color) {
			out << color << ds << "$c0007";
		}
		else {
			out << ds;
		}
	}
}

/* --- Layout a colonne per edits (vista giocatore e staff) --- */
constexpr std::size_t kEditsWidth = 80;
constexpr std::size_t kEditsGroupIndent = 4;
constexpr std::size_t kEditsGroupLabelW = 10;
constexpr std::size_t kEditsLineLabelW = 15; /* "Spell da edit" + 2 spazi */

struct EditsCell {
	std::string label;
	long long cur;
	long long maxv;
};

struct EditsGroup {
	std::string name;
	std::vector<EditsCell> cells;
};

[[nodiscard]] std::string edits_pad(std::string s, std::size_t w) {
	if(s.size() < w) {
		s.append(w - s.size(), ' ');
	}
	return s;
}

[[nodiscard]] std::string edits_ratio(long long cur, long long maxv) {
	return std::to_string(cur) + '/' + std::to_string(maxv);
}

/** Righe di un gruppo: "    Gruppo    LABEL   n/max  LABEL   n/max";
 *  celle a larghezza fissa, quante ne stanno in kEditsWidth. */
void append_edits_cell_rows(std::ostringstream& out, const EditsGroup& g, std::size_t lab_w,
							std::size_t rat_w) {
	const std::size_t cell_w = lab_w + rat_w + 2;
	const std::size_t lead = kEditsGroupIndent + kEditsGroupLabelW;
	const std::size_t per_row = std::max<std::size_t>(1, (kEditsWidth - lead) / cell_w);
	for(std::size_t i = 0; i < g.cells.size(); ++i) {
		if(i % per_row == 0) {
			if(i > 0) {
				out << "\n\r";
			}
			out << std::string(kEditsGroupIndent, ' ') << "$c0014"
				<< edits_pad(i == 0 ? g.name : std::string(), kEditsGroupLabelW) << "$c0007";
		}
		else {
			out << "  ";
		}
		const EditsCell& c = g.cells[i];
		const std::string r = edits_ratio(c.cur, c.maxv);
		out << "$c0014" << edits_pad(c.label, lab_w) << "$c0007"
			<< std::string(rat_w > r.size() ? rat_w - r.size() : 0, ' ')
			<< ratio_color(c.cur, c.maxv) << r << "$c0007";
	}
	out << "\n\r";
}

/** Blocco "  Titolo:" + gruppi, con le colonne allineate su tutto il blocco. */
void append_edits_block(std::ostringstream& out, std::string_view title,
						const std::vector<EditsGroup>& groups) {
	if(groups.empty()) {
		return;
	}
	std::size_t lab_w = 0;
	std::size_t rat_w = 0;
	for(const EditsGroup& g : groups) {
		for(const EditsCell& c : g.cells) {
			lab_w = std::max(lab_w, c.label.size());
			rat_w = std::max(rat_w, edits_ratio(c.cur, c.maxv).size());
		}
	}
	lab_w += 2;
	out << "  $c0015" << title << ":$c0007\n\r";
	for(const EditsGroup& g : groups) {
		if(!g.cells.empty()) {
			append_edits_cell_rows(out, g, lab_w, rat_w);
		}
	}
}

/** "  Etichetta    parola parola ...": a capo per parole intere, rientro fisso. */
void append_edits_wrapped(std::ostringstream& out, std::string_view label,
						  const std::string& colored,
						  const char* label_color = "$c0014") {
	const std::size_t lead = 2 + kEditsLineLabelW;
	out << "  " << label_color << edits_pad(std::string(label), kEditsLineLabelW) << "$c0007";
	std::size_t x = lead;
	std::istringstream in(colored);
	std::string w;
	bool first = true;
	while(in >> w) {
		const std::size_t vis = strip_color_codes(w).size();
		if(!first && x + 1 + vis > kEditsWidth - 2) {
			out << "\n\r" << std::string(lead, ' ');
			x = lead;
		}
		else if(!first) {
			out << ' ';
			++x;
		}
		out << w;
		x += vis;
		first = false;
	}
	if(first) {
		out << "$c0008-";
	}
	out << "$c0007\n\r";
}

[[nodiscard]] std::string edits_stats_text(const EditTotalsData& data, bool italian) {
	const char** apply_names = italian ? apply_types_ita : apply_types;
	std::string s;
	for(short st : {static_cast<short>(APPLY_STR), static_cast<short>(APPLY_DEX),
					static_cast<short>(APPLY_CON), static_cast<short>(APPLY_INT),
					static_cast<short>(APPLY_WIS), static_cast<short>(APPLY_CHR)}) {
		const long long v = map_num(data.numeric_totals, st);
		if(!v) {
			continue;
		}
		const char* loc_name =
			(st >= 0 && apply_names[st] && apply_names[st][0] != '\n') ? apply_names[st]
																	   : "loc";
		if(!s.empty()) {
			s += ' ';
		}
		s += "$c0014";
		s += loc_name;
		s += "$c0007";
		if(v > 0) {
			s += '+';
		}
		s += std::to_string(v);
	}
	return s;
}

[[nodiscard]] std::string edits_spells_text(unsigned long spl, unsigned long sp2,
											const char* color, bool italian) {
	std::ostringstream o;
	append_listino_spells(o, spl, sp2, color, italian);
	return o.str();
}

/** Resistenze editabili per gruppo (anche a 0), piu' il gruppo Overedit. */
[[nodiscard]] std::vector<EditsGroup> edits_resist_groups(const EditTotalsData& data,
														  bool italian, bool short_en_phys) {
	constexpr unsigned long kPhys = IMM_BLUNT | IMM_PIERCE | IMM_SLASH;
	constexpr unsigned long kMagic = IMM_FIRE | IMM_COLD | IMM_ELEC | IMM_ENERGY | IMM_ACID |
									 IMM_RADIANT | IMM_PSYCHIC | IMM_THUNDER;
	constexpr unsigned long kStatus = IMM_POISON | IMM_DRAIN;
	constexpr unsigned long kGrouped = kPhys | kMagic | kStatus;
	struct G {
		const char* it;
		const char* en;
		unsigned long mask;
		bool other;
	};
	const G groups[] = {
		{"Fisiche", "Physical", kPhys, false},
		{"Magiche", "Magic", kMagic, false},
		{"Status", "Status", kStatus, false},
		{"Altro", "Other", 0UL, true},
	};
	std::vector<EditsGroup> res;
	std::vector<EditsCell> over;
	for(const G& g : groups) {
		EditsGroup eg {italian ? g.it : g.en, {}};
		for(const EditPoolResistType& rt : kEditPoolResistTypes) {
			if(!edit_pool_resist_editable(rt)) {
				continue;
			}
			if(g.other ? (rt.bit & kGrouped) != 0u : (rt.bit & g.mask) == 0u) {
				continue;
			}
			const int slot = edit_pool_resist_slot(rt.bit);
			if(slot < 0) {
				continue;
			}
			const auto idx = static_cast<std::size_t>(slot);
			int edit = data.edit_resist[idx];
			int ov = data.overedit_resist[idx];
			edit_pool_normalize_resist_edit_over(edit, ov, rt.bit);
			const std::string code(rt.code);
			const std::string lab(edit_pool_resist_display_label(rt, italian, short_en_phys));
			eg.cells.push_back(EditsCell {lab, edit, edit_listino_cap_pc(code.c_str())});
			const int oc = edit_listino_over_cap(code.c_str());
			if(oc > 0) {
				over.push_back(EditsCell {lab, ov, oc});
			}
		}
		if(!eg.cells.empty()) {
			res.push_back(std::move(eg));
		}
	}
	if(!over.empty()) {
		res.push_back(EditsGroup {"Overedit", std::move(over)});
	}
	return res;
}

/** Caratteristiche per gruppo (Punti, Rigenera, Magia), piu' il gruppo Overedit. */
[[nodiscard]] std::vector<EditsGroup> edits_characteristic_groups(const EditTotalsData& data,
																  bool italian) {
	const auto& pool = data.pool;
	const std::string lab_hit = italian ? "PF" : "HIT";
	const std::string lab_mana = italian ? "PM" : "MANA";
	const std::string lab_move = italian ? "MOV" : "MOVE";
	const std::string lab_hrgn = italian ? "RIG-PF" : "HRgn";
	const std::string lab_mrgn = italian ? "RIG-PM" : "MRgn";
	const std::string lab_vrgn = italian ? "RIG-MOV" : "VRgn";
	const std::string lab_sf = italian ? "FALL-MAGIA" : "SF";

	std::vector<EditsGroup> car;
	car.push_back(EditsGroup {italian ? "Punti" : "Points",
							  {{lab_hit, pool.edit_hp, kEditPoolMaxHit},
							   {lab_mana, pool.edit_mana, kEditPoolMaxMana},
							   {lab_move, pool.edit_move, kEditPoolMaxMove}}});
	car.push_back(EditsGroup {italian ? "Rigenera" : "Regen",
							  {{lab_hrgn, pool.edit_hp_regen, kEditPoolMaxHitRegen},
							   {lab_mrgn, pool.edit_mana_regen, kEditPoolMaxManaRegen},
							   {lab_vrgn, pool.edit_move_regen, kEditPoolMaxMoveRegen}}});
	car.push_back(EditsGroup {italian ? "Magia" : "Magic",
							  {{lab_sf, data.edit_spellfail, edit_listino_cap_pc("spellfail")}}});
	EditsGroup car_over {"Overedit", {}};
	auto add_over = [&car_over](const std::string& lab, long long cur, const char* code) {
		const int oc = edit_listino_over_cap(code);
		if(oc > 0) {
			car_over.cells.push_back(EditsCell {lab, cur, oc});
		}
	};
	add_over(lab_hit, pool.overedit_hp, "hit");
	add_over(lab_mana, pool.overedit_mana, "mana");
	add_over(lab_move, pool.overedit_move, "move");
	add_over(lab_hrgn, pool.overedit_hp_regen, "hit_regen");
	add_over(lab_mrgn, pool.overedit_mana_regen, "mana_regen");
	add_over(lab_vrgn, pool.overedit_move_regen, "move_regen");
	add_over(lab_sf, data.overedit_spellfail, "spellfail");
	add_over(italian ? "Bonus dispel" : "Dispel bonus",
			 data.overedit_dispel_bonus, "dispel_bonus");
	if(!car_over.cells.empty()) {
		car.push_back(std::move(car_over));
	}
	return car;
}

std::string format_edit_totals_player(const EditTotalsData& data, bool italian,
									  bool short_en_phys = false) {
	long long tot_hr = 0;
	long long tot_dam = 0;
	long long tot_sp = 0;
	long long tot_dam_sp = 0;
	long long tot_sf = 0;
	long long tot_ac = 0;
	combat_totals_from_edits(data, tot_hr, tot_dam, tot_sp, tot_dam_sp, tot_sf, tot_ac);
	(void)tot_sf;
	(void)tot_ac;

	const std::vector<EditsGroup> car = edits_characteristic_groups(data, italian);

	std::ostringstream out;
	out << "$c0015Hai editato sul personaggio:$c0007\n\r";
	append_edits_block(out, italian ? "Caratteristiche" : "Attributes", car);
	out << "\n\r";
	append_edits_block(out, italian ? "Resistenze" : "Resistances",
					   edits_resist_groups(data, italian, short_en_phys));
	out << "\n\r";

	out << "$c0015Hai editato sull'equipaggiamento:$c0007\n\r";
	auto eq_line = [&out](const std::string& lab, long long cur, long long maxv,
						  const std::string& note) {
		out << "  $c0014" << edits_pad(lab, kEditsLineLabelW) << "$c0007"
			<< ratio_color(cur, maxv) << edits_ratio(cur, maxv) << "$c0007" << note
			<< "\n\r";
	};
	std::string pieces_note;
	if(data.n_clan_symbols > 0) {
		pieces_note = "  $c0008(+$c0007" + std::to_string(data.n_clan_symbols) + "$c0008 " +
					  (italian ? (data.n_clan_symbols == 1 ? "simbolo" : "simboli")
							   : (data.n_clan_symbols == 1 ? "symbol" : "symbols")) +
					  ")$c0007";
	}
	eq_line(italian ? "Pezzi" : "Pieces", data.n_instances, kListinoMaxPieces, pieces_note);
	eq_line(italian ? "DANNO+POT" : "DAM+SP", tot_dam_sp, kListinoMaxDamSp,
			"  $c0008(" + std::string(italian ? "DANNO " : "DAM ") + std::to_string(tot_dam) +
				(italian ? " + POT " : " + SP ") + std::to_string(tot_sp) + ")$c0007");
	eq_line(italian ? "TPC" : "HITROLL", tot_hr, kListinoMaxHitroll, std::string());

	append_edits_wrapped(out, "Stats", edits_stats_text(data, italian));
	append_edits_wrapped(out, "Spell",
						 edits_spells_text(data.spell_present, data.aff2_present, "$c0010",
										   italian));
	append_edits_wrapped(out, italian ? "Mancano" : "Missing",
						 edits_spells_text(kListinoSpellBits & ~data.spell_present,
										   kListinoSpell2Bits & ~data.aff2_present,
										   "$c0009", italian));
	append_edits_wrapped(out, "Spell edit",
						 edits_spells_text(map_bits(data.bit_added, APPLY_SPELL),
										   map_bits(data.bit_added, APPLY_AFF2), "$c0010",
										   italian));
	return out.str();
}

std::string format_edit_totals_staff(const EditTotalsData& data, bool italian,
									 bool short_en_phys = false) {
	long long tot_hr = 0;
	long long tot_dam = 0;
	long long tot_sp = 0;
	long long tot_dam_sp = 0;
	long long tot_sf = 0;
	long long tot_ac = 0;
	combat_totals_from_edits(data, tot_hr, tot_dam, tot_sp, tot_dam_sp, tot_sf, tot_ac);
	(void)tot_sf;

	std::ostringstream out;
	out << "$c0015Edit " << data.canon << "$c0007 - $c0014pezzi$c0007 "
		<< ratio_color(data.n_instances, kListinoMaxPieces) << data.n_instances
		<< '/' << kListinoMaxPieces << "$c0007\n\r";
	append_edits_block(out, italian ? "Caratteristiche" : "Attributes",
					   edits_characteristic_groups(data, italian));
	out << "\n\r";
	append_edits_block(out, italian ? "Resistenze" : "Resistances",
					   edits_resist_groups(data, italian, short_en_phys));
	out << "\n\r";

	auto ratio_text = [](long long cur, long long maxv) {
		return std::string(ratio_color(cur, maxv)) + edits_ratio(cur, maxv) + "$c0007";
	};
	append_edits_wrapped(out, italian ? "DANNO+POT" : "DAM+SP",
						 ratio_text(tot_dam_sp, kListinoMaxDamSp) + "  $c0008(d" +
							 std::to_string(tot_dam) + "+sp" + std::to_string(tot_sp) +
							 ")$c0007");
	append_edits_wrapped(out, italian ? "TPC" : "HR", ratio_text(tot_hr, kListinoMaxHitroll));
	append_edits_wrapped(out, "AC", std::to_string(tot_ac));

	append_edits_wrapped(out, "Stats", edits_stats_text(data, italian));
	append_edits_wrapped(out, "Spell totali",
						 edits_spells_text(data.spell_present, data.aff2_present, "$c0010",
										   italian));
	append_edits_wrapped(out, italian ? "Mancano" : "Missing",
						 edits_spells_text(kListinoSpellBits & ~data.spell_present,
										   kListinoSpell2Bits & ~data.aff2_present,
										   "$c0009", italian));
	append_edits_wrapped(out, "Spell da edit",
						 edits_spells_text(map_bits(data.bit_added, APPLY_SPELL),
										   map_bits(data.bit_added, APPLY_AFF2), "$c0010",
										   italian));

	(void)data.bit_removed;
	if(!data.piece_warn.empty()) {
		std::string warn;
		const std::size_t max_show = 5;
		for(std::size_t i = 0; i < data.piece_warn.size() && i < max_show; ++i) {
			const std::string& w = data.piece_warn[i];
			const auto paren = w.find(" (");
			if(!warn.empty()) {
				warn += ' ';
			}
			if(paren != std::string::npos) {
				warn += "$c0007" + w.substr(0, paren) + "$c0009" + w.substr(paren) +
						"$c0007;";
			}
			else {
				warn += "$c0007" + w + "$c0007;";
			}
		}
		if(data.piece_warn.size() > max_show) {
			warn += " $c0009+" + std::to_string(data.piece_warn.size() - max_show) +
					" altri$c0007";
		}
		append_edits_wrapped(out, "Warn", warn, "$c0009");
	}
	return out.str();
}

void send_edit_totals_page(struct char_data* ch, const std::string& text) {
	if(!ch) {
		return;
	}
	if(ch->desc) {
		page_string(ch->desc, text.c_str(), true);
	}
	else {
		send_to_char(text.c_str(), ch);
	}
}

/**
 * Elenco pezzi con edit listinabili / trasferimento / ARTIFACT vs baseline
 * (create per procarea, proto altrimenti). Vuoto se nessun pezzo qualifica.
 */
[[nodiscard]] std::string format_edit_pieces_list(const char* name, bool italian) {
	std::ostringstream out;
	out << "\n\r$c0015" << (italian ? "Elenco pezzi" : "Piece list") << ":$c0007\n\r";

	if(!name || !*name) {
		out << "  $c0008-$c0007\n\r";
		return out.str();
	}

	DB* db = Sql::getMysql();
	if(!db) {
		out << "  $c0008-$c0007\n\r";
		return out.str();
	}

	struct PieceRef {
		unsigned long long id{0};
		std::string short_desc;
	};
	std::vector<PieceRef> pieces;

	try {
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();

		std::string esc;
		esc.resize(std::strlen(name) * 2 + 1);
		esc.resize(mysql_real_escape_string(
			h, esc.data(), name, static_cast<unsigned long>(std::strlen(name))));

		unsigned long long toon_id = 0;
		{
			std::ostringstream sql;
			sql << "SELECT id FROM toon WHERE LOWER(name)=LOWER('" << esc
				<< "') LIMIT 1";
			if(mysql_query(h, sql.str().c_str()) == 0) {
				if(MYSQL_RES* res = mysql_store_result(h)) {
					if(MYSQL_ROW row = mysql_fetch_row(res)) {
						if(row[0]) {
							toon_id = strtoull(row[0], nullptr, 10);
						}
					}
					mysql_free_result(res);
				}
			}
		}

		std::ostringstream sql;
		sql << "SELECT oi.id, oi.short_desc FROM object_instance oi WHERE "
			   "(oi.deleted = 0 OR oi.deleted IS NULL) "
			   "AND (oi.source IS NULL OR oi.source <> '"
			<< kObjInstSourceClanSymbol << "') AND (";
		if(toon_id != 0) {
			sql << "oi.owner_toon_id=" << toon_id << " OR ";
		}
		sql << "LOWER(oi.owner_name)=LOWER('" << esc << "')) ORDER BY oi.id ASC";

		if(mysql_query(h, sql.str().c_str()) == 0) {
			if(MYSQL_RES* res = mysql_store_result(h)) {
				while(MYSQL_ROW row = mysql_fetch_row(res)) {
					if(!row[0]) {
						continue;
					}
					PieceRef p {};
					p.id = strtoull(row[0], nullptr, 10);
					if(row[1]) {
						p.short_desc = row[1];
					}
					pieces.push_back(std::move(p));
				}
				mysql_free_result(res);
			}
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "format_edit_pieces_list: %s", e.what());
		out << "  $c0009errore lettura pezzi$c0007\n\r";
		return out.str();
	}

	unsigned shown = 0;
	for(const PieceRef& p : pieces) {
		struct obj_data* obj = object_instance_materialize(p.id);
		if(!obj) {
			continue;
		}
		struct obj_data* baseline = object_edit_load_baseline(obj);
		if(!baseline) {
			extract_obj(obj);
			continue;
		}
		const std::vector<std::string> lines =
			FormatListinoPieceEditLines(obj, baseline, italian);
		extract_obj(baseline);
		extract_obj(obj);
		if(lines.empty()) {
			continue;
		}
		++shown;
		std::string title = strip_color_codes(p.short_desc);
		while(!title.empty() && title.front() == ' ') {
			title.erase(title.begin());
		}
		if(title.empty()) {
			title = "?";
		}
		out << "  $c0014#" << p.id << "$c0007  " << title << "\n\r";
		for(const std::string& line : lines) {
			/* Valore colorato, tag [delta]/[trasferimento] neutro. */
			const auto tag_pos = line.rfind(" [");
			if(tag_pos != std::string::npos) {
				out << "    $c0011" << line.substr(0, tag_pos) << "$c0007"
					<< line.substr(tag_pos) << "\n\r";
			}
			else {
				out << "    $c0011" << line << "$c0007\n\r";
			}
		}
		out << "\n\r";
	}

	if(shown == 0) {
		out << "  $c0008"
			<< (italian ? "(nessun pezzo con edit o trasferimento)"
						: "(no pieces with edit or transfer)")
			<< "$c0007\n\r";
	}
	return out.str();
}

} // namespace

void object_instance_show_edit_totals(struct char_data* ch, const char* name,
									  bool with_list) {
	if(!ch) {
		return;
	}
	if(!name || !*name) {
		send_to_char("Uso: show edits <nome> [list]\n\r", ch);
		return;
	}
	if(isdigit(static_cast<unsigned char>(*name))) {
		send_to_char(
			"Uso: show edits <nome> [list]  (non un numero; per la lista: show db)\n\r",
			ch);
		return;
	}

	EditTotalsData data;
	switch(collect_edit_totals(name, data)) {
	case EditTotalsStatus::NoDb:
		send_to_char("Nessuna connessione MySQL.\n\r", ch);
		return;
	case EditTotalsStatus::DbError:
		send_to_char("Errore lettura edit del personaggio.\n\r", ch);
		return;
	case EditTotalsStatus::NotFound:
		send_to_char("Nessun personaggio o edit trovato con quel nome.\n\r", ch);
		return;
	case EditTotalsStatus::Ok:
		break;
	}

	const bool italian = wants_italian_labels(ch);
	std::string text =
		format_edit_totals_staff(data, italian, wants_short_en_phys_labels(ch));
	if(with_list) {
		text += format_edit_pieces_list(data.canon.empty() ? name : data.canon.c_str(),
										italian);
	}
	send_edit_totals_page(ch, text);
}

void object_instance_show_own_edits(struct char_data* ch, bool with_list) {
	if(!ch) {
		return;
	}

	struct char_data* pc = procarea_real_pc(ch);
	if(!pc || !IS_PC(pc)) {
		send_to_char("Solo i personaggi giocanti possono usare edits.\n\r", ch);
		return;
	}
	const char* name = GET_NAME(pc);
	if(!name || !*name) {
		send_to_char("Nome personaggio non valido.\n\r", ch);
		return;
	}

	EditTotalsData data;
	switch(collect_edit_totals(name, data)) {
	case EditTotalsStatus::NoDb:
		send_to_char("Nessuna connessione MySQL.\n\r", ch);
		return;
	case EditTotalsStatus::DbError:
		send_to_char("Errore lettura edit del personaggio.\n\r", ch);
		return;
	case EditTotalsStatus::NotFound:
		/* PG online: mostra almeno il pool live anche senza righe DB. */
		data.canon = name;
		data.pool = pc->edit_pool;
		data.have_pool = true;
		break;
	case EditTotalsStatus::Ok:
		data.pool = pc->edit_pool;
		data.have_pool = true;
		break;
	}
	data.n_clan_symbols = count_held_clan_symbols(pc);

	const bool italian = wants_italian_labels(ch);
	std::string text =
		format_edit_totals_player(data, italian, wants_short_en_phys_labels(ch));
	if(with_list) {
		text += format_edit_pieces_list(name, italian);
	}
	send_edit_totals_page(ch, text);
}

bool object_instance_owner_dam_sp_totals(const char* owner_name, ObjInstDamSpTotals& out) {
	out = {};
	if(!owner_name || !*owner_name) {
		return false;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return false;
	}
	try {
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();

		std::string esc;
		esc.resize(std::strlen(owner_name) * 2 + 1);
		esc.resize(mysql_real_escape_string(
			h, esc.data(), owner_name,
			static_cast<unsigned long>(std::strlen(owner_name))));

		unsigned long long toon_id = 0;
		{
			std::ostringstream sql;
			sql << "SELECT id FROM toon WHERE LOWER(name)=LOWER('" << esc << "') LIMIT 1";
			if(mysql_query(h, sql.str().c_str()) == 0) {
				MYSQL_RES* res = mysql_store_result(h);
				if(res) {
					if(MYSQL_ROW row = mysql_fetch_row(res)) {
						if(row[0]) {
							toon_id = strtoull(row[0], nullptr, 10);
						}
					}
					mysql_free_result(res);
				}
			}
		}

		std::ostringstream sql;
		sql << "SELECT oi.id, oi.base_vnum, IFNULL(oi.source,''), oi.extra_flags2 "
			   "FROM object_instance oi WHERE "
			   "(oi.deleted = 0 OR oi.deleted IS NULL) "
			   "AND (oi.source IS NULL OR oi.source <> '"
			<< kObjInstSourceClanSymbol << "') AND (";
		if(toon_id != 0) {
			sql << "oi.owner_toon_id=" << toon_id << " OR ";
		}
		sql << "LOWER(oi.owner_name)=LOWER('" << esc << "'))";

		struct InstRef {
			unsigned long long id;
			unsigned base_vnum;
			std::string source;
			int extra_flags2{0};
		};
		std::vector<InstRef> instances;
		if(mysql_query(h, sql.str().c_str()) == 0) {
			MYSQL_RES* res = mysql_store_result(h);
			if(res) {
				while(MYSQL_ROW row = mysql_fetch_row(res)) {
					if(!row[0]) {
						continue;
					}
					InstRef r {};
					r.id = strtoull(row[0], nullptr, 10);
					r.base_vnum =
						row[1] ? static_cast<unsigned>(strtoul(row[1], nullptr, 10)) : 0u;
					if(row[2]) {
						r.source = row[2];
					}
					r.extra_flags2 = row[3] ? atoi(row[3]) : 0;
					instances.push_back(r);
				}
				mysql_free_result(res);
			}
		}

		std::map<unsigned, AffectTotals> proto_cache;
		std::map<unsigned long long, AffectTotals> create_cache;
		long long tot_dam = 0;
		long long tot_sp = 0;
		for(const InstRef& inst : instances) {
			AffectTotals edited;
			if(!load_instance_affects(h, inst.id, edited)) {
				continue;
			}
			const bool use_create =
				instance_uses_create_baseline(inst.source, inst.extra_flags2);
			const AffectTotals& baseline = baseline_affects_for_instance(
				inst.id, inst.base_vnum, use_create, create_cache, proto_cache);
			tot_dam += affect_delta(edited, baseline, APPLY_DAMROLL) +
					   affect_delta(edited, baseline, APPLY_HITNDAM);
			tot_sp += affect_delta(edited, baseline, APPLY_SPELLPOWER) +
					  affect_delta(edited, baseline, APPLY_HITNSP);
		}
		out.dam = tot_dam;
		out.sp = tot_sp;
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_owner_dam_sp_totals: %s", e.what());
		return false;
	}
}

namespace {

[[nodiscard]] bool parse_detail_long(const std::string& detail, const char* key,
									 long& out) {
	if(!key || !*key) {
		return false;
	}
	const std::string needle = std::string(key) + "=";
	const auto pos = detail.find(needle);
	if(pos == std::string::npos) {
		return false;
	}
	const char* p = detail.c_str() + pos + needle.size();
	char* end = nullptr;
	const long v = std::strtol(p, &end, 10);
	if(end == p) {
		return false;
	}
	out = v;
	return true;
}

[[nodiscard]] bool parse_detail_token(const std::string& detail, const char* key,
									  std::string& out) {
	if(!key || !*key) {
		return false;
	}
	const std::string needle = std::string(key) + "=";
	const auto pos = detail.find(needle);
	if(pos == std::string::npos) {
		return false;
	}
	const char* p = detail.c_str() + pos + needle.size();
	std::string tok;
	while(*p && !std::isspace(static_cast<unsigned char>(*p))) {
		tok.push_back(*p++);
	}
	if(tok.empty()) {
		return false;
	}
	out = std::move(tok);
	return true;
}

struct BrokerOpenXfer {
	unsigned long long inst_b{};
	std::string xfer_id;
	std::string detail;
	std::string actor;
	long payment{};
};

[[nodiscard]] long long broker_xp_after_payment(long long cur, long payment) noexcept {
	const long long floor = static_cast<long long>(PRINCEEXP);
	if(payment <= 0) {
		return cur;
	}
	return std::max(floor, cur - static_cast<long long>(payment));
}

/** Persiste solo exp/body del PG online; false se la scrittura DB fallisce. */
[[nodiscard]] bool broker_persist_online_xp(char_data* ch, const std::string& actor_name) {
	if(!ch) {
		return false;
	}
	struct char_file_u st {};
	char_to_store(ch, &st);
	if(!save_character_to_db(ch, &st, nullptr, CHAR_DB_SAVE_BODY_TOON)) {
		mudlog(LOG_SYSERR, "broker_persist_online_xp: save_character_to_db failed for %s",
			   actor_name.c_str());
		return false;
	}
	return true;
}

/**
 * Chiude un transfer aperto: XP + broker_xfer_done senza doppio addebito.
 * Online: scala XP in memoria, persiste, poi mark_done; se mark_done fallisce
 * ripristina XP in memoria e su DB. Offline: stessa TX per UPDATE exp + done.
 */
[[nodiscard]] bool broker_close_open_xfer(const BrokerOpenXfer& ox) {
	if(ox.actor.empty() || ox.xfer_id.empty() || ox.inst_b == 0) {
		return false;
	}

	for(char_data* ch = character_list; ch; ch = ch->next) {
		if(IS_NPC(ch) || !GET_NAME(ch) || str_cmp(GET_NAME(ch), ox.actor.c_str()) != 0) {
			continue;
		}
		const long long cur = static_cast<long long>(GET_EXP(ch));
		const long long next = broker_xp_after_payment(cur, ox.payment);
		GET_EXP(ch) = static_cast<int>(next);
		if(ox.payment > 0 && !broker_persist_online_xp(ch, ox.actor)) {
			GET_EXP(ch) = static_cast<int>(cur);
			return false;
		}
		if(!object_instance_broker_transfer_mark_done(ox.inst_b, ox.xfer_id.c_str(),
													  ox.detail.c_str(), nullptr,
													  "broker_reconcile")) {
			GET_EXP(ch) = static_cast<int>(cur);
			if(ox.payment > 0) {
				(void)broker_persist_online_xp(ch, ox.actor);
			}
			mudlog(LOG_SYSERR,
				   "broker_close_open_xfer: mark_done failed after XP debit, "
				   "restored xfer=%s actor=%s",
				   ox.xfer_id.c_str(), ox.actor.c_str());
			return false;
		}
		return true;
	}

	/* Offline: XP + done nella stessa TX (niente debit orfano). */
	body_digest_invalidate_all();
	DB* db = Sql::getMysql();
	if(!db) {
		return false;
	}
	try {
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		using EvQ = odb::query<object_instance_event>;
		for(const auto& ev :
			db->query<object_instance_event>(EvQ::kind == "broker_xfer_done" &&
											 EvQ::note == ox.xfer_id)) {
			(void)ev;
			t.commit();
			return true; /* gia' chiuso (idempotente) */
		}
		if(ox.payment > 0) {
			const unsigned long long tid = lookup_toon_id_tx(db, ox.actor);
			if(tid == 0) {
				mudlog(LOG_SYSERR, "broker_close_open_xfer: no toon for %s",
					   ox.actor.c_str());
				return false;
			}
			character_stats stats {};
			try {
				db->load<character_stats>(tid, stats);
			}
			catch(const odb::exception&) {
				mudlog(LOG_SYSERR, "broker_close_open_xfer: no stats for %s",
					   ox.actor.c_str());
				return false;
			}
			stats.exp = static_cast<int>(
				broker_xp_after_payment(static_cast<long long>(stats.exp), ox.payment));
			db->update(stats);
		}
		append_instance_event_tx(db, ox.inst_b, nullptr, "broker_xfer_done",
								 ox.xfer_id.c_str(),
								 ox.detail.empty() ? nullptr : ox.detail.c_str(),
								 "broker_reconcile");
		t.commit();
		mudlog(LOG_PLAYERS, "broker_close_open_xfer: offline %s pay=%ld xfer=%s",
			   ox.actor.c_str(), ox.payment, ox.xfer_id.c_str());
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "broker_close_open_xfer(%s): %s", ox.actor.c_str(), e.what());
		return false;
	}
}

} // namespace

unsigned object_instance_broker_reconcile(const char* actor_name, bool notify_player) {
	DB* db = Sql::getMysql();
	if(!db) {
		return 0;
	}

	std::vector<BrokerOpenXfer> open;

	try {
		with_odb_tx(db, [&]() {
			using EvQ = odb::query<object_instance_event>;
			std::unordered_set<std::string> done_ids;
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::kind == "broker_xfer_done")) {
				if(!ev.note.null() && !ev.note.get().empty()) {
					done_ids.insert(ev.note.get());
				}
			}
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::kind == "broker_xfer_applied")) {
				if(ev.note.null() || ev.note.get().empty()) {
					continue;
				}
				const std::string xfer_id = ev.note.get();
				if(done_ids.count(xfer_id) != 0) {
					continue;
				}
				const std::string detail =
					(!ev.detail.null() && !ev.detail.get().empty()) ? ev.detail.get() : "";
				std::string actor;
				if(!parse_detail_token(detail, "actor", actor)) {
					if(!ev.actor_name.null()) {
						actor = ev.actor_name.get();
					}
				}
				if(actor_name && *actor_name) {
					if(actor.empty() || str_cmp(actor.c_str(), actor_name) != 0) {
						continue;
					}
				}
				long payment = 0;
				(void)parse_detail_long(detail, "payment_xp", payment);
				long b_inst = 0;
				if(!parse_detail_long(detail, "B_inst", b_inst) || b_inst <= 0) {
					b_inst = static_cast<long>(ev.instance_id);
				}
				BrokerOpenXfer ox {};
				ox.inst_b = static_cast<unsigned long long>(b_inst);
				ox.xfer_id = xfer_id;
				ox.detail = detail;
				ox.actor = actor;
				ox.payment = payment;
				open.push_back(std::move(ox));
			}
			return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_broker_reconcile scan: %s", e.what());
		return 0;
	}

	unsigned closed = 0;
	for(const auto& ox : open) {
		if(ox.actor.empty()) {
			mudlog(LOG_SYSERR,
				   "object_instance_broker_reconcile: skip xfer %s (no actor)",
				   ox.xfer_id.c_str());
			continue;
		}
		if(!broker_close_open_xfer(ox)) {
			mudlog(LOG_SYSERR,
				   "object_instance_broker_reconcile: close failed xfer=%s actor=%s",
				   ox.xfer_id.c_str(), ox.actor.c_str());
			continue;
		}
		++closed;
		mudlog(LOG_PLAYERS,
			   "object_instance_broker_reconcile: closed xfer=%s actor=%s pay=%ld "
			   "B_inst=%llu",
			   ox.xfer_id.c_str(), ox.actor.c_str(), ox.payment,
			   static_cast<unsigned long long>(ox.inst_b));

		if(notify_player) {
			for(char_data* ch = character_list; ch; ch = ch->next) {
				if(IS_NPC(ch) || !GET_NAME(ch) ||
				   str_cmp(GET_NAME(ch), ox.actor.c_str()) != 0) {
					continue;
				}
				char buf[256];
				snprintf(buf, sizeof(buf),
						 "$c0011[trasferimento]$c0007 Addebitati %ld XP per un "
						 "trasferimento interrotto.\n\r",
						 ox.payment);
				send_to_char(buf, ch);
				break;
			}
		}
	}
	return closed;
}

namespace {

struct BrokerResistRefund {
	unsigned long long done_ev = 0;
	unsigned long long applied_ev = 0;
	unsigned long long inst = 0;
	std::string xfer_id;
	std::string actor;
	long payment = 0;
	long location = 0;
};

void broker_refund_send(char_data* ch, const std::string& text) {
	if(ch == nullptr) {
		return;
	}
	if(ch->desc != nullptr) {
		page_string(ch->desc, text.c_str(), 1);
	} else {
		send_to_char(text.c_str(), ch);
	}
}

[[nodiscard]] std::string broker_refund_detail(const BrokerResistRefund& r, const char* by) {
	std::ostringstream d;
	d << "xfer_id=" << r.xfer_id << " toon=" << r.actor << " xp=" << r.payment
	  << " location=" << r.location << " done_ev=" << r.done_ev
	  << " applied_ev=" << r.applied_ev << " by=" << (by ? by : "system");
	return d.str();
}

} // namespace

void object_instance_broker_resist_refund(char_data* ch, bool apply) {
	const char* mode = apply ? "apply" : "sim";
	const char* by = (ch && GET_NAME(ch)) ? GET_NAME(ch) : "system";
	DB* db = Sql::getMysql();
	if(!db) {
		broker_refund_send(ch, "broker_refund: MySQL non disponibile.\n\r");
		return;
	}
	std::vector<BrokerResistRefund> todo;
	int already = 0;
	try {
		with_odb_tx(db, [&]() {
			using EvQ = odb::query<object_instance_event>;
			std::unordered_set<std::string> refunded;
			for(const auto& ev : db->query<object_instance_event>(EvQ::kind == "broker_refund")) {
				if(!ev.note.null()) {
					refunded.insert(ev.note.get());
				}
			}
			std::unordered_map<std::string, unsigned long long> applied;
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::kind == "broker_xfer_applied")) {
				if(!ev.note.null()) {
					applied[ev.note.get()] = ev.id;
				}
			}
			std::unordered_set<std::string> seen;
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::kind == "broker_xfer_done")) {
				if(ev.note.null() || ev.note.get().empty() || ev.detail.null()) {
					continue;
				}
				const std::string& detail = ev.detail.get();
				BrokerResistRefund r;
				if(!parse_detail_long(detail, "location", r.location) ||
				   (r.location != APPLY_IMMUNE && r.location != APPLY_M_IMMUNE)) {
					continue; /* solo resistenze (26/28); susc 27 escluso */
				}
				r.xfer_id = ev.note.get();
				if(!seen.insert(r.xfer_id).second) {
					continue;
				}
				if(refunded.count(r.xfer_id) != 0) {
					++already;
					continue;
				}
				(void)parse_detail_long(detail, "payment_xp", r.payment);
				(void)parse_detail_token(detail, "actor", r.actor);
				r.done_ev = ev.id;
				r.inst = ev.instance_id;
				const auto ap = applied.find(r.xfer_id);
				r.applied_ev = ap != applied.end() ? ap->second : 0;
				todo.push_back(std::move(r));
			}
			return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "broker_resist_refund scan: %s", e.what());
		broker_refund_send(ch, "broker_refund: errore DB in lettura (vedi log).\n\r");
		return;
	}

	std::map<std::string, std::pair<int, long long>> per_actor;
	long long total = 0;
	std::ostringstream rep;
	rep << "$c0014broker_refund " << mode << "$c0007: " << todo.size()
		<< " trasferimenti di resistenze da rimborsare, " << already
		<< " gia' rimborsati.\n\r";
	for(const auto& r : todo) {
		auto& pa = per_actor[r.actor.empty() ? std::string("?") : r.actor];
		++pa.first;
		pa.second += r.payment;
		total += r.payment;
		mudlog(LOG_CHECK, "broker_resist_refund %s: xfer=%s actor=%s xp=%ld location=%ld inst=%llu",
			   mode, r.xfer_id.c_str(), r.actor.c_str(), r.payment, r.location, r.inst);
	}
	for(const auto& [name, pa] : per_actor) {
		rep << "  $c0015" << name << "$c0007: " << pa.first << " trasferimenti, "
			<< pa.second << " xp\n\r";
	}
	rep << "Totale: " << total << " xp.\n\r";
	if(!apply) {
		rep << "Per applicare: configure editpool broker_refund apply\n\r";
		broker_refund_send(ch, rep.str());
		return;
	}

	int done = 0;
	int failed = 0;
	for(const auto& r : todo) {
		if(r.actor.empty() || r.payment <= 0) {
			++failed;
			mudlog(LOG_SYSERR, "broker_resist_refund: skip xfer=%s (actor/payment missing)",
				   r.xfer_id.c_str());
			continue;
		}
		const std::string detail = broker_refund_detail(r, by);
		char_data* online = nullptr;
		for(char_data* c = character_list; c; c = c->next) {
			if(!IS_NPC(c) && GET_NAME(c) && str_cmp(GET_NAME(c), r.actor.c_str()) == 0) {
				online = c;
				break;
			}
		}
		for(descriptor_data* d = descriptor_list; d && online == nullptr; d = d->next) {
			/* polato: il PG vero e' desc->original */
			if(d->original && GET_NAME(d->original) &&
			   str_cmp(GET_NAME(d->original), r.actor.c_str()) == 0) {
				online = d->original;
			}
		}
		if(online != nullptr) {
			/* Online: XP in memoria + save, poi evento; se l'evento fallisce si torna indietro. */
			const long long cur = static_cast<long long>(GET_EXP(online));
			GET_EXP(online) = static_cast<int>(
				std::min(cur + static_cast<long long>(r.payment), static_cast<long long>(MAX_XP)));
			if(!broker_persist_online_xp(online, r.actor)) {
				GET_EXP(online) = static_cast<int>(cur);
				++failed;
				continue;
			}
			bool ok = false;
			try {
				ok = with_odb_tx(db, [&]() {
					append_instance_event_tx(db, r.inst, ch, "broker_refund", r.xfer_id.c_str(),
											 detail.c_str(), "broker_refund");
					return true;
				});
			}
			catch(const odb::exception& e) {
				mudlog(LOG_SYSERR, "broker_resist_refund event %s: %s", r.xfer_id.c_str(), e.what());
			}
			if(!ok) {
				GET_EXP(online) = static_cast<int>(cur);
				(void)broker_persist_online_xp(online, r.actor);
				++failed;
				continue;
			}
			std::ostringstream msg;
			msg << "$c0011[rimborso]$c0007 Ti sono stati rimborsati " << r.payment
				<< " XP di un trasferimento di resistenze fatto dal gioielliere.\n\r";
			send_to_char(msg.str().c_str(), online);
		} else {
			try {
				odb::transaction t(db->begin());
				t.tracer(logTracer);
				const unsigned long long tid = lookup_toon_id_tx(db, r.actor);
				if(tid == 0) {
					mudlog(LOG_SYSERR, "broker_resist_refund: no toon for %s", r.actor.c_str());
					++failed;
					continue;
				}
				character_stats stats {};
				db->load<character_stats>(tid, stats);
				const long long next =
					std::min(static_cast<long long>(stats.exp) + static_cast<long long>(r.payment),
							 static_cast<long long>(MAX_XP));
				stats.exp = static_cast<int>(next);
				db->update(stats);
				append_instance_event_tx(db, r.inst, ch, "broker_refund", r.xfer_id.c_str(),
										 detail.c_str(), "broker_refund");
				t.commit();
				body_digest_invalidate(r.actor);
			}
			catch(const odb::exception& e) {
				mudlog(LOG_SYSERR, "broker_resist_refund offline %s xfer=%s: %s", r.actor.c_str(),
					   r.xfer_id.c_str(), e.what());
				++failed;
				continue;
			}
		}
		++done;
		mudlog(LOG_PLAYERS, "broker_resist_refund: refunded %ld xp to %s (%s) xfer=%s by %s",
			   r.payment, r.actor.c_str(), online ? "online" : "offline", r.xfer_id.c_str(), by);
	}
	rep << "$c0010Applicato$c0007: " << done << " rimborsi scritti";
	if(failed > 0) {
		rep << ", $c0009" << failed << " falliti$c0007 (vedi log; rilancia apply per riprovare)";
	}
	rep << ".\n\r";
	broker_refund_send(ch, rep.str());
}

long object_instance_sum_broker_delta(unsigned long long instance_id, int location) {
	if(instance_id == 0 || location == APPLY_NONE || location == APPLY_SKIP) {
		return 0;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return 0;
	}
	long sum = 0;
	try {
		with_odb_tx(db, [&]() {
			using EvQ = odb::query<object_instance_event>;
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::instance_id == instance_id)) {
				/* kind dedicato broker_transfer, o legacy affect_transfer. */
				if(ev.kind != "broker_transfer" && ev.kind != "affect_transfer") {
					continue;
				}
				const std::string note =
					(!ev.note.null() && !ev.note.get().empty()) ? ev.note.get() : "";
				const bool is_add = note.find("trasferimento ADD") != std::string::npos ||
									note.find("brokeraggio ADD") != std::string::npos ||
									note.find("transfer add") != std::string::npos;
				const bool is_remove =
					note.find("trasferimento REMOVE") != std::string::npos ||
					note.find("brokeraggio REMOVE") != std::string::npos ||
					note.find("transfer remove") != std::string::npos;
				/* ADD su B e REMOVE su A (stesso broker_delta in detail). */
				if(!is_add && !is_remove) {
					continue;
				}
				const std::string detail =
					(!ev.detail.null() && !ev.detail.get().empty()) ? ev.detail.get()
																   : note;
				long loc = -1;
				long delta = 0;
				if(!parse_detail_long(detail, "location", loc) ||
				   loc != static_cast<long>(location)) {
					continue;
				}
				if(!parse_detail_long(detail, "broker_delta", delta)) {
					continue;
				}
				if(is_add) {
					sum += delta;
				}
				else {
					sum -= delta;
				}
			}
			return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_sum_broker_delta: %s", e.what());
		return 0;
	}
	return sum;
}

void object_instance_show_history(struct char_data* ch, unsigned long long instance_id) {
	if(!ch || instance_id == 0) {
		return;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		send_to_char("Nessuna connessione MySQL.\n\r", ch);
		return;
	}
	char line[320];
	try {
		with_odb_tx(db, [&]() {
			object_instance row {};
			try {
				db->load<object_instance>(instance_id, row);
			}
			catch(const odb::exception&) {
				snprintf(line, sizeof(line), "Nessun edit (pk %llu).\n\r",
						 static_cast<unsigned long long>(instance_id));
				send_to_char(line, ch);
				return false;
			}

			const std::string owner =
				(!row.owner_name.null() && !row.owner_name.get().empty())
					? row.owner_name.get()
					: "-";
			const std::string src =
				(!row.source.null() && !row.source.get().empty()) ? row.source.get() : "-";
			odb::connection_ptr cp;
			MYSQL* h = mysql_from_db(db, cp);
			if(row.deleted) {
				const unsigned dn = dense_list_num_mysql(h, instance_id, true);
				snprintf(line, sizeof(line),
						 "Lista cancellati #%u  base %u  source %s  owner %s\n\r  %s (%s)\n\r",
						 dn, row.base_vnum, src.c_str(), owner.c_str(), row.short_desc.c_str(),
						 row.obj_name.c_str());
			}
			else {
				const unsigned an = dense_list_num_mysql(h, instance_id, false);
				snprintf(line, sizeof(line),
						 "Lista attivi #%u  base %u  source %s  owner %s\n\r  %s (%s)\n\r", an,
						 row.base_vnum, src.c_str(), owner.c_str(), row.short_desc.c_str(),
						 row.obj_name.c_str());
			}
			send_to_char(line, ch);

			short aff_loc[MAX_OBJ_AFFECT] {};
			int aff_mod[MAX_OBJ_AFFECT] {};
			using AffQ = odb::query<object_instance_affect>;
			for(const auto& af :
				db->query<object_instance_affect>(AffQ::key.instance_id == instance_id)) {
				if(af.key.affect_slot >= MAX_OBJ_AFFECT) {
					continue;
				}
				aff_loc[af.key.affect_slot] = af.location;
				aff_mod[af.key.affect_slot] = af.modifier;
			}
			send_to_char("Stato attuale (salvato in DB):\n\r", ch);
			send_wrapped_detail_lines(ch, build_instance_snapshot(row, aff_loc, aff_mod));
			if(!row.deleted_on.null()) {
				snprintf(line, sizeof(line), "  deleted_on %s\n\r",
						 boost::posix_time::to_simple_string(row.deleted_on.get()).c_str());
				send_to_char(line, ch);
			}
			snprintf(line, sizeof(line), "  updated_at %s\n\r",
					 boost::posix_time::to_simple_string(row.updated_at).c_str());
			send_to_char(line, ch);

			send_to_char("Storico (recente → vecchio):\n\r", ch);

			using EvQ = odb::query<object_instance_event>;
			std::vector<object_instance_event> events;
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::instance_id == instance_id)) {
				events.push_back(ev);
			}
			std::sort(events.begin(), events.end(),
					  [](const object_instance_event& a, const object_instance_event& b) {
						  if(a.at != b.at) {
							  return a.at > b.at;
						  }
						  return a.id > b.id;
					  });
			if(events.empty()) {
				send_to_char("  (nessun event)\n\r", ch);
				return true;
			}
			int shown = 0;
			for(const auto& ev : events) {
				const std::string actor = event_actor_label(ev);
				snprintf(line, sizeof(line), "  %s  %-8s by %s\n\r",
						 boost::posix_time::to_simple_string(ev.at).c_str(),
						 ev.kind.c_str(), actor.c_str());
				send_to_char(line, ch);
				const std::string detail =
					(!ev.detail.null() && !ev.detail.get().empty())
						? ev.detail.get()
						: ((!ev.note.null() && !ev.note.get().empty()) ? ev.note.get()
																	   : "");
				send_wrapped_detail_lines(ch, detail);
				++shown;
				if(shown >= 100) {
					send_to_char("  ... tronco a 100 event.\n\r", ch);
					break;
				}
			}
			return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_show_history: %s", e.what());
		send_to_char("Errore lettura object_instance_event.\n\r", ch);
	}
}

void object_instance_where(struct char_data* ch, unsigned long long instance_id) {
	if(!ch || instance_id == 0) {
		return;
	}
	char buf[256];
	int found = 0;

	const unsigned list_n = object_instance_active_list_num(instance_id);
	const unsigned del_n = object_instance_deleted_list_num(instance_id);
	if(list_n > 0) {
		snprintf(buf, sizeof(buf), "Lista attivi #%u - online:\n\r", list_n);
	}
	else if(del_n > 0) {
		snprintf(buf, sizeof(buf), "Lista cancellati #%u - online:\n\r", del_n);
	}
	else {
		snprintf(buf, sizeof(buf), "Edit (pk %llu) - online:\n\r",
				 static_cast<unsigned long long>(instance_id));
	}
	send_to_char(buf, ch);

	for(struct obj_data* obj = object_list; obj; obj = obj->next) {
		if(obj->db_instance_id != instance_id) {
			continue;
		}
		++found;
		const char* label = obj->short_description ? obj->short_description : obj->name;
		if(obj->carried_by) {
			snprintf(buf, sizeof(buf), "  %s - inventario di %s (room %d)\n\r", label,
					 GET_NAME_DESC(obj->carried_by),
					 obj->carried_by->in_room);
		}
		else if(obj->equipped_by) {
			snprintf(buf, sizeof(buf), "  %s - equip di %s (room %d)\n\r", label,
					 GET_NAME_DESC(obj->equipped_by),
					 obj->equipped_by->in_room);
		}
		else if(obj->in_obj) {
			snprintf(buf, sizeof(buf), "  %s - dentro %s\n\r", label,
					 obj->in_obj->short_description ? obj->in_obj->short_description
													: obj->in_obj->name);
		}
		else if(obj->in_room != NOWHERE) {
			snprintf(buf, sizeof(buf), "  %s - room %d\n\r", label, obj->in_room);
		}
		else {
			snprintf(buf, sizeof(buf), "  %s - (posizione sconosciuta)\n\r", label);
		}
		send_to_char(buf, ch);
	}
	if(found == 0) {
		send_to_char("  (nessuna copia online)\n\r", ch);
	}

	DB* db = Sql::getMysql();
	if(!db) {
		return;
	}
	send_to_char("Inventori MySQL (migrati):\n\r", ch);
	try {
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();
		std::ostringstream sql;
		sql << "SELECT t.name, COUNT(*) FROM character_inventory ci "
			   "INNER JOIN toon t ON t.id = ci.toon_id "
			   "WHERE ci.instance_id = "
			<< instance_id
			<< " AND (ci.deleted = 0 OR ci.deleted IS NULL) "
			   "AND t.migrated_at IS NOT NULL "
			   "GROUP BY t.name ORDER BY t.name";
		if(mysql_query(h, sql.str().c_str()) != 0) {
			mudlog(LOG_SYSERR, "object_instance_where: %s", mysql_error(h));
			send_to_char("  (query inventori fallita)\n\r", ch);
			return;
		}
		MYSQL_RES* res = mysql_store_result(h);
		if(!res) {
			send_to_char("  (nessuna riga inventorio)\n\r", ch);
			return;
		}
		int db_found = 0;
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			++db_found;
			snprintf(buf, sizeof(buf), "  [mysql] %s x%s\n\r", row[0] ? row[0] : "?",
					 row[1] ? row[1] : "0");
			send_to_char(buf, ch);
		}
		mysql_free_result(res);
		if(db_found == 0) {
			send_to_char("  (nessuna riga inventorio)\n\r", ch);
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_where: %s", e.what());
		send_to_char("  (errore MySQL)\n\r", ch);
	}
}

bool object_instance_send_summary(struct char_data* ch, unsigned long long instance_id) {
	if(!ch || instance_id == 0) {
		return false;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		send_to_char("Nessuna connessione MySQL.\n\r", ch);
		return false;
	}
	char line[320];
	try {
		return with_odb_tx(db, [&]() {
			object_instance row;
			db->load<object_instance>(instance_id, row);
			if(row.deleted) {
				send_to_char("Questo edit e' gia' nella lista cancellati.\n\r", ch);
				return false;
			}
			odb::connection_ptr cp;
			const unsigned list_n =
				dense_list_num_mysql(mysql_from_db(db, cp), instance_id, false);
			const std::string owner =
				(!row.owner_name.null() && !row.owner_name.get().empty())
					? row.owner_name.get()
					: "-";
			snprintf(line, sizeof(line),
					 "Lista attivi #%u\n\r"
					 "  base %u  cost %d  owner %s\n\r"
					 "  short: %s\n\r"
					 "  name:  %s\n\r",
					 list_n, row.base_vnum, row.cost, owner.c_str(),
					 row.short_desc.c_str(), row.obj_name.c_str());
			send_to_char(line, ch);

			int online = 0;
			for(struct obj_data* obj = object_list; obj; obj = obj->next) {
				if(obj->db_instance_id == instance_id) {
					++online;
				}
			}
			snprintf(line, sizeof(line), "  copie online con questo id: %d\n\r", online);
			send_to_char(line, ch);

			MYSQL* h = static_cast<odb::mysql::connection&>(*cp).handle();
			std::ostringstream sql;
			sql << "SELECT COUNT(*) FROM character_inventory WHERE instance_id="
				<< instance_id << " AND (deleted=0 OR deleted IS NULL)";
			unsigned long long inv_n = 0;
			if(mysql_query(h, sql.str().c_str()) == 0) {
				MYSQL_RES* res = mysql_store_result(h);
				if(res) {
					if(MYSQL_ROW r = mysql_fetch_row(res)) {
						inv_n = r[0] ? strtoull(r[0], nullptr, 10) : 0;
					}
					mysql_free_result(res);
				}
			}
			snprintf(line, sizeof(line),
					 "  righe inventorio MySQL collegate: %llu\n\r",
					 static_cast<unsigned long long>(inv_n));
			send_to_char(line, ch);
			return true;
		});
	}
	catch(const odb::exception&) {
		send_to_char("Nessun edit attivo con quel numero.\n\r", ch);
		return false;
	}
}

bool object_instance_delete(unsigned long long instance_id, char_data* actor) {
	if(instance_id == 0) {
		return false;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return false;
	}
	try {
		const bool ok = with_odb_tx(db, [&]() {
			object_instance row;
			db->load<object_instance>(instance_id, row);
			if(row.deleted) {
				return false;
			}

			std::string detail;
			diff_push(detail, "delete base=" + std::to_string(row.base_vnum));
			diff_push(detail, "cost=" + std::to_string(row.cost));
			diff_push(detail, "short=" + truncate_for_diff(row.short_desc));
			{
				const std::string owner = nullable_str(row.owner_name);
				if(!owner.empty()) {
					diff_push(detail, "owner=" + owner);
				}
			}

			append_instance_event_tx(db, instance_id, actor, "delete", nullptr,
									 detail.c_str());

			row.deleted = true;
			const boost::posix_time::ptime now =
				boost::posix_time::second_clock::local_time();
			row.deleted_on = now;
			row.updated_at = now;
			db->update(row);

			/* Affect e event restano; inventori perdono il legame. */
			std::ostringstream sql;
			sql << "UPDATE character_inventory SET instance_id=NULL WHERE instance_id="
				<< instance_id;
			db->execute(sql.str().c_str());
			return true;
		});
		if(!ok) {
			return false;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_delete(%llu): %s",
			   static_cast<unsigned long long>(instance_id), e.what());
		return false;
	}

	for(struct obj_data* obj = object_list; obj; obj = obj->next) {
		if(obj->db_instance_id == instance_id) {
			obj->db_instance_id = 0;
		}
	}
	return true;
}

namespace {

bool objects_file_is_regular(int vnum) {
	char path[256];
	struct stat st;
	snprintf(path, sizeof(path), "%s/%d", OBJ_DIR, vnum);
	return (stat(path, &st) == 0 && S_ISREG(st.st_mode));
}

void collect_mysql_holders(DB* db, unsigned edit_vnum,
						   std::unordered_set<std::string>& out) {
	try {
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();
		std::ostringstream sql;
		sql << "SELECT DISTINCT t.name FROM character_inventory ci "
			   "INNER JOIN toon t ON t.id = ci.toon_id "
			   "WHERE ci.item_number = "
			<< edit_vnum
			<< " AND (ci.deleted = 0 OR ci.deleted IS NULL)";
		if(mysql_query(h, sql.str().c_str()) != 0) {
			mudlog(LOG_SYSERR, "edit_boot_migrate mysql holders: %s", mysql_error(h));
			return;
		}
		MYSQL_RES* res = mysql_store_result(h);
		if(!res) {
			return;
		}
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			if(row[0] && *row[0]) {
				out.insert(row[0]);
			}
		}
		mysql_free_result(res);
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "edit_boot_migrate mysql holders: %s", e.what());
	}
}

long count_mysql_item_number(DB* db, unsigned edit_vnum) {
	try {
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();
		std::ostringstream sql;
		sql << "SELECT COUNT(*) FROM character_inventory "
			   "WHERE item_number = "
			<< edit_vnum << " AND (deleted = 0 OR deleted IS NULL)";
		if(mysql_query(h, sql.str().c_str()) != 0) {
			mudlog(LOG_SYSERR, "edit_boot_migrate count inv: %s", mysql_error(h));
			return -1;
		}
		MYSQL_RES* res = mysql_store_result(h);
		if(!res) {
			return -1;
		}
		MYSQL_ROW row = mysql_fetch_row(res);
		long n = (row && row[0]) ? strtol(row[0], nullptr, 10) : 0;
		mysql_free_result(res);
		return n;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "edit_boot_migrate count inv: %s", e.what());
		return -1;
	}
}

bool relink_inventory_to_instance(DB* db, unsigned edit_vnum, unsigned base_vnum,
								  unsigned long long instance_id) {
	try {
		return with_odb_tx(db, [&]() {
			std::ostringstream sql;
			sql << "UPDATE character_inventory SET item_number=" << base_vnum
				<< ", instance_id=" << instance_id << " WHERE item_number=" << edit_vnum
				<< " AND (deleted = 0 OR deleted IS NULL)";
			db->execute(sql.str().c_str());
			return true;
		});
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "edit_boot_migrate relink %u: %s", edit_vnum, e.what());
		return false;
	}
}

void index_rent_edit_holders(
	std::unordered_map<unsigned, std::unordered_set<std::string>>& out) {
	DIR* dir = opendir(RENT_DIR);
	if(!dir) {
		mudlog(LOG_CHECK, "edit_boot_migrate: no rent dir %s", RENT_DIR);
		return;
	}
	int files = 0;
	struct dirent* ent;
	while((ent = readdir(dir)) != NULL) {
		if(*ent->d_name == '.' || strstr(ent->d_name, ".aux") != nullptr) {
			continue;
		}
		/* Skip non-player names that look like backup junk. */
		bool ok_name = true;
		for(const char* p = ent->d_name; *p; ++p) {
			const unsigned char c = static_cast<unsigned char>(*p);
			if(!(std::isalnum(c) || c == '_' || c == '-')) {
				ok_name = false;
				break;
			}
		}
		if(!ok_name) {
			continue;
		}
		char path[512];
		snprintf(path, sizeof(path), "%s/%s", RENT_DIR, ent->d_name);
		struct stat stbuf;
		if(stat(path, &stbuf) != 0 || !S_ISREG(stbuf.st_mode)) {
			continue;
		}
		obj_file_u st {};
		if(!legacy_load_rent_file_path(path, st)) {
			continue;
		}
		++files;
		const std::string pname = ent->d_name;
		for(int i = 0; i < st.number && i < MAX_OBJ_SAVE; ++i) {
			const unsigned v = st.objects[i].item_number;
			if(v >= static_cast<unsigned>(LOW_EDITED_ITEMS) &&
			   v <= static_cast<unsigned>(HIGH_EDITED_ITEMS)) {
				out[v].insert(pname);
			}
		}
	}
	closedir(dir);
	mudlog(LOG_CHECK, "edit_boot_migrate: indexed %d rent files (%zu edit vnums)",
		   files, out.size());
}

bool rewrite_rent_edit_to_base(const std::string& name, unsigned edit_vnum,
							   unsigned base_vnum) {
	obj_file_u st {};
	if(!legacy_load_rent_file(name.c_str(), st)) {
		return false;
	}
	bool changed = false;
	for(int i = 0; i < st.number && i < MAX_OBJ_SAVE; ++i) {
		if(st.objects[i].item_number == edit_vnum) {
			st.objects[i].item_number = static_cast<ush_int>(base_vnum);
			changed = true;
		}
	}
	if(!changed) {
		return true;
	}
	char path[512];
	snprintf(path, sizeof(path), "%s/%s", RENT_DIR, name.c_str());
	FILE* fl = fopen(path, "w+b");
	if(!fl) {
		mudlog(LOG_SYSERR, "edit_boot_migrate: cannot rewrite rent %s", path);
		return false;
	}
	WriteObjs(fl, &st);
	fclose(fl);
	return true;
}

constexpr const char* kLegacyDropBaselineTag = "legacy_drop_baseline";

/* Pezza transitoria: riscrive il create event con la foto drop (tabella
 * procarea_legacy_drop.cpp). Eq live invariata. Togliere con la tabella. */
bool create_event_has_legacy_drop_tag(DB* db, unsigned long long instance_id) {
	return with_odb_tx(db, [&]() {
		using EvQ = odb::query<object_instance_event>;
		object_instance_event create_ev {};
		bool found = false;
		for(const auto& ev :
			db->query<object_instance_event>(EvQ::instance_id == instance_id)) {
			if(ev.kind != "create") {
				continue;
			}
			if(!found || ev.at < create_ev.at) {
				create_ev = ev;
				found = true;
			}
		}
		if(!found || create_ev.note.null()) {
			return false;
		}
		return create_ev.note.get().find(kLegacyDropBaselineTag) != std::string::npos;
	});
}

void patch_legacy_procarea_drop_create(DB* db, unsigned long long instance_id,
										unsigned edit_vnum, int base_vnum) {
	if(!db || instance_id == 0 || !procarea_legacy_drop_has(edit_vnum)) {
		return;
	}
	try {
		if(create_event_has_legacy_drop_tag(db, instance_id)) {
			/* Gia' in MySQL: i boot successivi non riapplicano la tabella. */
			return;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "legacy_drop_baseline: tag check %llu: %s", instance_id,
			   e.what());
		return;
	}
	if(real_object(base_vnum) < 0) {
		return;
	}
	struct obj_data* proto = read_object(base_vnum, VIRTUAL);
	if(!proto) {
		mudlog(LOG_SYSERR, "legacy_drop_baseline: cannot read proto %d for edit %u",
			   base_vnum, edit_vnum);
		return;
	}
	if(!procarea_legacy_drop_apply_to_proto(proto, edit_vnum)) {
		extract_obj(proto);
		return;
	}
	object_instance row {};
	fill_instance_from_obj(row, proto, base_vnum, nullptr, true, nullptr);
	const std::string detail = build_instance_diff(nullptr, row, nullptr, nullptr, proto);
	extract_obj(proto);
	if(detail.empty()) {
		return;
	}

	try {
		const bool patched = with_odb_tx(db, [&]() {
			using EvQ = odb::query<object_instance_event>;
			object_instance_event create_ev {};
			bool found = false;
			for(const auto& ev :
				db->query<object_instance_event>(EvQ::instance_id == instance_id)) {
				if(ev.kind != "create") {
					continue;
				}
				if(!found || ev.at < create_ev.at) {
					create_ev = ev;
					found = true;
				}
			}
			if(!found) {
				return false;
			}
			if(!create_ev.note.null() &&
			   create_ev.note.get().find(kLegacyDropBaselineTag) != std::string::npos) {
				return false;
			}
			create_ev.detail = detail;
			std::string note = create_ev.note.null() ? std::string() : create_ev.note.get();
			if(!note.empty()) {
				note += " ";
			}
			note += kLegacyDropBaselineTag;
			create_ev.note = note;
			db->update(create_ev);
			return true;
		});
		if(patched) {
			mudlog(LOG_CHECK,
				   "legacy_drop_baseline: patched create of instance %llu (edit %u base %d)",
				   instance_id, edit_vnum, base_vnum);
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "legacy_drop_baseline: instance %llu: %s", instance_id, e.what());
	}
}

} // namespace

[[nodiscard]] int proto_shell_weight_for_vnum(int base_vnum) {
	const int rnum = real_object(base_vnum);
	if(rnum < 0) {
		return -1;
	}
	if(obj_index[rnum].data) {
		const auto* proto = static_cast<const obj_data*>(obj_index[rnum].data);
		return proto->obj_flags.weight;
	}
	struct obj_data* loaded = read_object(rnum, REAL);
	if(!loaded) {
		return -1;
	}
	const int w = loaded->obj_flags.weight;
	extract_obj(loaded);
	return w;
}

void object_instance_heal_container_weights() {
	DB* db = Sql::getMysql();
	if(!db) {
		mudlog(LOG_CHECK, "object_instance_heal_container_weights: no MySQL, skip");
		return;
	}

	int scanned = 0;
	int healed = 0;
	int skipped = 0;
	int bad_proto = 0;

	try {
		odb::transaction t(db->begin());
		using Q = odb::query<object_instance>;
		for(object_instance row :
			db->query<object_instance>(Q::type_flag ==
										   static_cast<unsigned char>(ITEM_CONTAINER) &&
									   Q::deleted == false)) {
			++scanned;
			const int proto_weight =
				proto_shell_weight_for_vnum(static_cast<int>(row.base_vnum));
			if(proto_weight < 0) {
				++bad_proto;
				continue;
			}
			if(row.weight >= proto_weight) {
				++skipped;
				continue;
			}
			if(instance_has_weight_event_tx(db, row.id)) {
				++skipped;
				continue;
			}

			std::ostringstream detail;
			detail << "weight " << row.weight << "->" << proto_weight;
			const int old_w = row.weight;
			row.weight = proto_weight;
			row.updated_at = boost::posix_time::second_clock::local_time();
			set_nullable_name(row.updated_by_name, std::string("boot"));
			db->update(row);
			append_instance_event_tx(db, row.id, nullptr, "heal", "container_weight",
									 detail.str().c_str(), "boot");
			++healed;
			mudlog(LOG_CHECK,
				   "object_instance_heal_container_weights: id %llu base %u "
				   "weight %d -> %d",
				   static_cast<unsigned long long>(row.id), row.base_vnum, old_w,
				   proto_weight);
		}
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "object_instance_heal_container_weights: %s", e.what());
		return;
	}

	mudlog(LOG_CHECK,
		   "object_instance_heal_container_weights: scanned %d, healed %d, "
		   "skipped %d, bad_proto %d",
		   scanned, healed, skipped, bad_proto);
}

void object_instance_boot_migrate() {
	DB* db = Sql::getMysql();
	if(!db) {
		mudlog(LOG_CHECK, "edit_boot_migrate: no MySQL, skip");
		return;
	}

	std::unordered_map<unsigned, std::unordered_set<std::string>> rent_holders;
	index_rent_edit_holders(rent_holders);

	int migrated = 0;
	int skipped = 0;
	int failed = 0;

	for(int rnum = 0; rnum < top_of_objt; ++rnum) {
		const int edit_vnum = obj_index[rnum].iVNum;
		if(edit_vnum < LOW_EDITED_ITEMS || edit_vnum > HIGH_EDITED_ITEMS) {
			continue;
		}
		if(clan_symbol_is_listed_vnum(static_cast<unsigned>(edit_vnum))) {
			/* Liberati da clan_symbol_boot_migrate (template shared, non edit PG). */
			continue;
		}
		if(obj_index[rnum].pos != -1) {
			continue;
		}
		if(!objects_file_is_regular(edit_vnum)) {
			continue;
		}

		struct obj_data* obj = read_object(edit_vnum, VIRTUAL);
		if(!obj) {
			++skipped;
			continue;
		}

		const int base_vnum = obj->char_vnum;
		if(base_vnum <= 0 ||
		   (base_vnum >= LOW_EDITED_ITEMS && base_vnum <= HIGH_EDITED_ITEMS) ||
		   real_object(base_vnum) < 0) {
			mudlog(LOG_CHECK,
				   "edit_boot_migrate: skip %d (header/base %d not OK_HEADER)",
				   edit_vnum, base_vnum);
			extract_obj(obj);
			++skipped;
			continue;
		}

		/* Dopo hydrate in read_object, ED* e' in personal_owner (keyword strip).
		 * Controlla entrambi: non rompere edit legacy ne' personalize moderno. */
		std::string owner;
		if(obj->personal_owner[0] != '\0') {
			owner = obj->personal_owner;
		}
		else {
			owner = object_instance_extract_ed_owner(obj->name);
		}
		if(owner.empty()) {
			mudlog(LOG_CHECK,
				   "edit_boot_migrate: skip %d (no owner, not an edit)",
				   edit_vnum);
			extract_obj(obj);
			++skipped;
			continue;
		}

		unsigned long long instance_id =
			object_instance_find_by_legacy_edit(static_cast<unsigned>(edit_vnum));

		if(instance_id == 0) {
			instance_id = object_instance_persist(obj, base_vnum, 0, nullptr, true,
												 kBootMigrateActor);
			if(instance_id == 0) {
				mudlog(LOG_SYSERR, "edit_boot_migrate: persist failed for %d",
					   edit_vnum);
				extract_obj(obj);
				++failed;
				continue;
			}
			mudlog(LOG_CHECK, "edit_boot_migrate: created instance %llu for edit %d "
							  "(base %d owner %s)",
				   static_cast<unsigned long long>(instance_id), edit_vnum, base_vnum,
				   owner.c_str());
		}
		else {
			mudlog(LOG_CHECK,
				   "edit_boot_migrate: reuse instance %llu for edit %d (base %d owner %s)",
				   static_cast<unsigned long long>(instance_id), edit_vnum, base_vnum,
				   owner.c_str());
		}
		patch_legacy_procarea_drop_create(db, instance_id, static_cast<unsigned>(edit_vnum),
										  base_vnum);
		extract_obj(obj);
		obj = nullptr;

		std::unordered_set<std::string> holders = rent_holders[edit_vnum];
		collect_mysql_holders(db, static_cast<unsigned>(edit_vnum), holders);

		bool can_archive = true;
		for(const std::string& name : holders) {
			if(toon_is_migrated_by_name(name.c_str())) {
				continue;
			}
			LegacyImportReport rep;
			if(!legacy_import_character_mysql(name.c_str(), rep)) {
				mudlog(LOG_ERROR,
					   "edit_boot_migrate: legacyimport %s for edit %d failed: %s",
					   name.c_str(), edit_vnum, rep.message.c_str());
				can_archive = false;
			}
			else {
				mudlog(LOG_CHECK,
					   "edit_boot_migrate: legacyimport %s for edit %d OK (%s)",
					   name.c_str(), edit_vnum, rep.message.c_str());
			}
		}

		if(!relink_inventory_to_instance(db, static_cast<unsigned>(edit_vnum),
										 static_cast<unsigned>(base_vnum),
										 instance_id)) {
			can_archive = false;
		}

		for(const std::string& name : rent_holders[edit_vnum]) {
			if(!toon_is_migrated_by_name(name.c_str())) {
				can_archive = false;
				continue;
			}
			if(!rewrite_rent_edit_to_base(name, static_cast<unsigned>(edit_vnum),
										  static_cast<unsigned>(base_vnum))) {
				can_archive = false;
			}
		}

		const long left = count_mysql_item_number(db, static_cast<unsigned>(edit_vnum));
		if(left < 0 || left > 0) {
			if(left > 0) {
				mudlog(LOG_CHECK,
					   "edit_boot_migrate: edit %d still has %ld inventory rows",
					   edit_vnum, left);
			}
			can_archive = false;
		}

		if(can_archive) {
			std::string err;
			if(!archive_object_file(edit_vnum, err)) {
				mudlog(LOG_ERROR, "edit_boot_migrate: archive %d failed: %s",
					   edit_vnum, err.c_str());
				++failed;
			}
			else {
				mudlog(LOG_CHECK, "edit_boot_migrate: archived objects/%d -> %s/",
					   edit_vnum, DELETED_OBJ_DIR);
				++migrated;
			}
		}
		else {
			mudlog(LOG_CHECK,
				   "edit_boot_migrate: edit %d instance ok, archive deferred "
				   "(refs remain)",
				   edit_vnum);
			++migrated;
		}
	}

	mudlog(LOG_CHECK, "edit_boot_migrate: done migrated=%d skipped=%d failed=%d",
		   migrated, skipped, failed);
	object_instance_backfill_extradesc(db);
}

} // namespace Alarmud

#endif /* USE_MYSQL */

#include <cctype>
#include <cstring>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include "autoenums.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "handler.hpp"
#include "structs.hpp"
#include "utils.hpp"
#include "clan_symbol.hpp"

namespace Alarmud {

namespace {

[[nodiscard]] int vault_resolve_proto_vnum(const obj_data* obj) {
	if(!obj) {
		return 0;
	}
	const int base = object_instance_resolve_base_vnum(obj);
	if(base > 0) {
		return base;
	}
	if(obj->char_vnum > 0) {
		const int cv = static_cast<int>(obj->char_vnum);
		if(cv < LOW_EDITED_ITEMS || cv > HIGH_EDITED_ITEMS) {
			return cv;
		}
	}
	if(obj->item_number >= 0) {
		const int vnum = obj_index[obj->item_number].iVNum;
		if(vnum > 0 && (vnum < LOW_EDITED_ITEMS || vnum > HIGH_EDITED_ITEMS)) {
			return vnum;
		}
	}
	return 0;
}

[[nodiscard]] bool check_one_obj_string(const char* field, const char* value,
										std::size_t max_len, std::string& err) {
	const std::size_t n = (value && *value) ? std::strlen(value) : 0;
	if(n <= max_len) {
		return true;
	}
	std::ostringstream os;
	os << "Campo " << field << " troppo lungo: " << n << " caratteri (max " << max_len
	   << "). Accorcia il testo o riduci i codici colore.";
	err = os.str();
	return false;
}

} // namespace

bool object_instance_check_string_limits(const obj_data* obj, char_data* ch,
										 std::string* out_err) {
	if(!obj) {
		if(out_err) {
			*out_err = "Oggetto non valido.";
		}
		if(ch) {
			send_to_char("Oggetto non valido.\n\r", ch);
		}
		return false;
	}
	std::string err;
	if(!check_one_obj_string("keywords/name", obj->name, kObjInstMaxName, err) ||
	   !check_one_obj_string("short_desc", obj->short_description, kObjInstMaxShort, err) ||
	   !check_one_obj_string("description", obj->description, kObjInstMaxDesc, err) ||
	   !check_one_obj_string("action_desc", obj->action_description, kObjInstMaxAction,
							 err)) {
		if(out_err) {
			*out_err = err;
		}
		if(ch) {
			send_to_char(err.c_str(), ch);
			send_to_char("\n\r", ch);
		}
		return false;
	}
	return true;
}

bool object_is_zone_limit_exempt(const obj_data* obj) noexcept {
	return obj != nullptr && obj->zone_limit_exempt;
}

bool obj_vault_allowed(const obj_data* obj) {
	const int proto_vnum = vault_resolve_proto_vnum(obj);
	if(proto_vnum <= 0) {
		return false;
	}
	const int rnum = real_object(proto_vnum);
	if(rnum < 0) {
		return false;
	}
	if(obj_index[rnum].data) {
		const auto* proto = static_cast<const obj_data*>(obj_index[rnum].data);
		return IS_OBJ_STAT2(proto, ITEM2_VAULT);
	}
	struct obj_data* loaded = read_object(rnum, REAL);
	if(!loaded) {
		return false;
	}
	const bool ok = IS_OBJ_STAT2(loaded, ITEM2_VAULT);
	extract_obj(loaded);
	return ok;
}

void object_exclude_from_zone_limit(obj_data* obj, int rnum_to_release) {
	if(!obj || obj->zone_limit_exempt) {
		return;
	}
	obj->zone_limit_exempt = true;
	const int rnum = (rnum_to_release == -2) ? obj->item_number : rnum_to_release;
	if(rnum >= 0 && rnum < top_of_objt && obj_index[rnum].number > 0) {
		obj_index[rnum].number--;
	}
	/* obj_count resta: l'oggetto e' ancora in gioco. */
	if(clan_symbol_is_obj(obj)) {
		++obj_count_clan_symbol;
	}
	else {
		++obj_count_edit;
	}
}

std::string object_instance_extract_ed_owner(const char* keywords) {
	if(!keywords || !*keywords) {
		return {};
	}
	const char* p = keywords;
	while(*p) {
		while(*p && isspace(static_cast<unsigned char>(*p))) {
			++p;
		}
		if(!*p) {
			break;
		}
		const char* start = p;
		while(*p && !isspace(static_cast<unsigned char>(*p))) {
			++p;
		}
		if((p - start) > 2 && start[0] == 'E' && start[1] == 'D') {
			return std::string(start + 2, p);
		}
	}
	return {};
}

std::string object_instance_strip_ed_tokens(const char* keywords) {
	if(!keywords || !*keywords) {
		return {};
	}
	std::string out;
	const char* p = keywords;
	while(*p) {
		while(*p && isspace(static_cast<unsigned char>(*p))) {
			++p;
		}
		if(!*p) {
			break;
		}
		const char* start = p;
		while(*p && !isspace(static_cast<unsigned char>(*p))) {
			++p;
		}
		if((p - start) > 2 && start[0] == 'E' && start[1] == 'D') {
			continue;
		}
		if(!out.empty()) {
			out.push_back(' ');
		}
		out.append(start, p);
	}
	return out;
}

namespace {

[[nodiscard]] std::string edit_desc_strip_colors(const std::string& s) {
	std::string out;
	out.reserve(s.size());
	for(std::size_t i = 0; i < s.size();) {
		if(s[i] == '$') {
			std::size_t digits = 0;
			if(i + 1 < s.size() && (s[i + 1] == 'c' || s[i + 1] == 'C')) {
				digits = i + 2;
			}
			else if(i + 2 < s.size() && s[i + 1] == '$' &&
					(s[i + 2] == 'c' || s[i + 2] == 'C')) {
				digits = i + 3;
			}
			if(digits != 0 && digits + 3 < s.size() &&
			   std::isdigit(static_cast<unsigned char>(s[digits])) &&
			   std::isdigit(static_cast<unsigned char>(s[digits + 1])) &&
			   std::isdigit(static_cast<unsigned char>(s[digits + 2])) &&
			   std::isdigit(static_cast<unsigned char>(s[digits + 3]))) {
				i = digits + 4;
				continue;
			}
		}
		out.push_back(s[i]);
		++i;
	}
	return out;
}

[[nodiscard]] std::vector<std::string> edit_desc_words(std::string_view plain) {
	std::vector<std::string> words;
	std::string cur;
	for(const char c : plain) {
		const unsigned char uc = static_cast<unsigned char>(c);
		if(std::isalpha(uc) || c == '\'') {
			cur.push_back(static_cast<char>(std::tolower(uc)));
		}
		else if(!cur.empty()) {
			words.push_back(cur);
			cur.clear();
		}
	}
	if(!cur.empty()) {
		words.push_back(cur);
	}
	return words;
}

[[nodiscard]] bool edit_desc_states_place(std::string_view plain) {
	static constexpr std::string_view kSingle[] = {
		"qui", "qua", "li'", "la'", "giace", "giacciono", "riposa", "riposano",
	};
	static constexpr std::string_view kPrefix[] = {
		"abbandonat", "smarrit", "dimenticat",
	};
	static constexpr std::string_view kPairs[][2] = {
		{"per", "terra"}, {"a", "terra"}, {"sul", "pavimento"},
		{"sul", "terreno"}, {"al", "suolo"},
	};
	const auto words = edit_desc_words(plain);
	for(std::size_t i = 0; i < words.size(); ++i) {
		const std::string_view w = words[i];
		for(const auto cue : kSingle) {
			if(w == cue) {
				return true;
			}
		}
		for(const auto pre : kPrefix) {
			if(w.size() > pre.size() && w.compare(0, pre.size(), pre) == 0) {
				return true;
			}
		}
		if(i + 1 < words.size()) {
			for(const auto& pair : kPairs) {
				if(w == pair[0] && words[i + 1] == pair[1]) {
					return true;
				}
			}
		}
	}
	return false;
}

void edit_desc_capitalize_first_visible(std::string& text) {
	std::size_t i = 0;
	while(i < text.size()) {
		if(text[i] == '$') {
			std::size_t j = i + 1;
			if(j < text.size() && text[j] == '$') {
				++j;
			}
			if(j < text.size() && (text[j] == 'c' || text[j] == 'C') &&
			   j + 5 <= text.size()) {
				i = j + 5;
				continue;
			}
		}
		const unsigned char uc = static_cast<unsigned char>(text[i]);
		if(std::isalpha(uc)) {
			text[i] = static_cast<char>(std::toupper(uc));
			return;
		}
		if(!std::isspace(uc)) {
			return;
		}
		++i;
	}
}

} // namespace

bool object_edit_keywords_valid_chars(std::string_view in) {
	for(const char ch : in) {
		const unsigned char uc = static_cast<unsigned char>(ch);
		const bool ok = (uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z') ||
						(uc >= '0' && uc <= '9') || uc == ' ';
		if(!ok) {
			return false;
		}
	}
	return true;
}

std::string object_edit_finalize_description(const std::string& body,
											 std::string_view plain) {
	std::string out = body;
	edit_desc_capitalize_first_visible(out);
	std::string plain_buf;
	if(plain.empty()) {
		plain_buf = edit_desc_strip_colors(body);
		plain = plain_buf;
	}
	while(!plain.empty() &&
		  std::isspace(static_cast<unsigned char>(plain.back()))) {
		plain.remove_suffix(1);
	}
	if(!plain.empty() &&
	   (plain.back() == '.' || plain.back() == '!' || plain.back() == '?')) {
		return out;
	}
	if(edit_desc_states_place(plain)) {
		return out + ".";
	}
	return out + kObjEditGroundSuffix;
}

} // namespace Alarmud

#if !USE_MYSQL
#include "comm.hpp"
#include "db.hpp"
#include "structs.hpp"

namespace Alarmud {

obj_data* object_instance_load_stored(int item_number, unsigned long long instance_id) {
	(void)instance_id;
	if(item_number > 0 && real_object(item_number) > -1) {
		return read_object(item_number, VIRTUAL);
	}
	return nullptr;
}

void object_instance_show_edit_totals(struct char_data* ch, const char* name,
									  bool with_list) {
	(void)name;
	(void)with_list;
	if(ch) {
		send_to_char("MySQL non abilitato.\n\r", ch);
	}
}

void object_instance_show_own_edits(struct char_data* ch, bool with_list) {
	(void)with_list;
	if(ch) {
		send_to_char("MySQL non abilitato.\n\r", ch);
	}
}

} // namespace Alarmud
#endif
