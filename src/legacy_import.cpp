/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* legacy_import.cpp - file → MySQL character_* (see legacy_import.hpp).
 * */
#include "legacy_import.hpp"

#include "config.hpp"
#include "flags.hpp"
#include "structs.hpp"
#include "db.hpp"
#include "utility.hpp"

#if USE_MYSQL

#include "legacy_loader.hpp"
#include "maximums.hpp"
#include "logging.hpp"
#include "Sql.hpp"
#include "toon_migration.hpp"
#include "object_instance.hpp"
#include "odb/account-odb.hxx"
#include "autoenums.hpp"

#include <odb/mysql/database.hxx>
#include <odb/mysql/connection.hxx>
#include <mysql/mysql.h>

#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace Alarmud {
namespace {

std::string legacy_sql_escape(const char* s) {
	if(!s) {
		return "";
	}
	std::string out;
	out.reserve(std::strlen(s) * 2 + 4);
	for(const char* p = s; *p; ++p) {
		if(*p == '\'' || *p == '\\') {
			out.push_back('\\');
		}
		out.push_back(*p);
	}
	return out;
}

/* Campi char[] in char_file_u spesso non sono '\0'-terminated: non usare strlen. */
std::string legacy_utf8_from_legacy_bytes(const char* s, std::size_t cap) {
	if(!s || cap == 0) {
		return "";
	}
	std::string out;
	const unsigned char* p = reinterpret_cast<const unsigned char*>(s);
	const unsigned char* const end = p + strnlen(s, cap);
	out.reserve(static_cast<std::size_t>(end - p) + 8);
	while(p < end) {
		const unsigned char c = *p;
		if(c < 0x80) {
			if(c >= 0x20 || c == '\n' || c == '\r' || c == '\t') {
				out.push_back(static_cast<char>(c));
			}
			++p;
			continue;
		}
		std::size_t need = 0;
		if((c & 0xE0) == 0xC0) {
			need = 2;
		}
		else if((c & 0xF0) == 0xE0) {
			need = 3;
		}
		else if((c & 0xF8) == 0xF0) {
			need = 4;
		}
		if(need > 1 && p + need <= end) {
			bool ok = true;
			for(std::size_t i = 1; i < need; ++i) {
				if((p[i] & 0xC0) != 0x80) {
					ok = false;
					break;
				}
			}
			if(ok) {
				out.append(reinterpret_cast<const char*>(p), need);
				p += need;
				continue;
			}
		}
		/* ISO-8859-1 (testi MUD storici) → Unicode U+00xx → UTF-8 */
		out.push_back(static_cast<char>(0xC0 | (c >> 6)));
		out.push_back(static_cast<char>(0x80 | (c & 0x3F)));
		++p;
	}
	return out;
}

std::string legacy_sql_string_literal(const char* s, std::size_t cap, bool allow_sql_null) {
	const std::string utf8 = legacy_utf8_from_legacy_bytes(s, cap);
	if(utf8.empty()) {
		return allow_sql_null ? "NULL" : "''";
	}
	return "'" + legacy_sql_escape(utf8.c_str()) + "'";
}

int legacy_condition_for_db(int raw) {
	if(raw < -1) {
		return -1;
	}
	if(raw > 24) {
		return 24;
	}
	return raw;
}

/** Chiave univoca per character_prefs: achievement/mercy hanno piu righe .aux con lo stesso tag. */
std::string legacy_pref_key_for_aux(const std::string& tag, const std::string& value) {
	std::string key = tag;
	if(key == "achie_racekill" || key == "achie_bosskill" || key == "achie_class" ||
	   key == "achie_quest" || key == "achie_other" || key == "mercy") {
		const std::size_t hash = value.find('#');
		if(hash != std::string::npos && hash > 0) {
			key.push_back('#');
			key.append(value, 0, hash);
		}
	}
	if(key.size() > 32) {
		key.resize(32);
	}
	return key;
}

void legacy_insert_core(odb::database* db, unsigned long long toon_id, const char_file_u& st) {
	body_digest_invalidate_all(); /* import: character_* riscritte da qui */
	const int wimpy = std::atoi(st.WimpyLevel);
	std::ostringstream sql;
	sql << "INSERT INTO character_core (toon_id, description, class_primary, sex, race, "
		   "birth, played, last_logon, weight, height, hometown, "
		   "talks_0, talks_1, talks_2, speaks, user_flags, extra_flags, age_modifier, "
		   "authcode, wimpy_level, load_room, start_room, spells_to_learn, alignment, act, "
		   "affected_by, affected_by2, "
		   "condition_drunk, condition_full, condition_thirst, "
		   "save_throw_0, save_throw_1, save_throw_2, save_throw_3, "
		   "save_throw_4, save_throw_5, save_throw_6, save_throw_7) VALUES ("
		<< toon_id << ','
		<< legacy_sql_string_literal(st.description, sizeof(st.description), true) << ','
		<< st.iClass << ','
		<< static_cast<int>(st.sex)
		<< ',' << st.race << ',' << st.birth << ',' << st.played << ',' << st.last_logon << ','
		<< st.weight << ',' << st.height << ',' << st.hometown << ','
		<< (st.talks[0] ? 1 : 0) << ',' << (st.talks[1] ? 1 : 0) << ','
		<< (st.talks[2] ? 1 : 0) << ',' << st.speaks << ',' << st.user_flags << ','
		<< st.extra_flags << ',' << st.agemod << ','
		<< legacy_sql_string_literal(st.authcode, sizeof(st.authcode), false) << ','
		<< wimpy << ',' << decode_sh_room(st.load_room) << ',' << decode_sh_room(st.startroom) << ','
		<< static_cast<int>(st.spells_to_learn) << ',' << st.alignment << ',' << st.act << ','
		<< st.affected_by << ',' << st.affected_by2 << ','
		<< legacy_condition_for_db(st.conditions[0]) << ','
		<< legacy_condition_for_db(st.conditions[1]) << ','
		<< legacy_condition_for_db(st.conditions[2]) << ',';
	for(int i = 0; i < MAX_SAVES; ++i) {
		if(i > 0) {
			sql << ',';
		}
		sql << st.apply_saving_throw[i];
	}
	sql << ')';
	db->execute(sql.str().c_str());
}

void legacy_insert_stats(odb::database* db, unsigned long long toon_id, const char_file_u& st) {
	body_digest_invalidate_all(); /* import: character_* riscritte da qui */
	const char_ability_data& a = st.abilities;
	const char_point_data& p = st.points;
	std::ostringstream sql;
	sql << "INSERT INTO character_stats (toon_id, str, str_add, intel, wis, dex, con, chr, extra, "
		   "extra2, mana, max_mana, mana_gain, hit, max_hit, hit_gain, move, max_move, move_gain, "
		   "p_rune_dei, points_extra1, points_extra2, points_extra3, armor, gold, bank_gold, exp, "
		   "true_exp, extra_dual, hitroll, damroll, libero, "
		   "edit_hp, edit_mana, edit_move, edit_hp_regen, edit_mana_regen, edit_move_regen, "
		   "overedit_hp, overedit_mana, overedit_move, overedit_hp_regen, "
		   "overedit_mana_regen, overedit_move_regen, edit_pool_migrated) VALUES ("
		<< toon_id << ',' << static_cast<int>(a.str) << ',' << static_cast<int>(a.str_add) << ','
		<< static_cast<int>(a.intel) << ',' << static_cast<int>(a.wis) << ','
		<< static_cast<int>(a.dex) << ',' << static_cast<int>(a.con) << ','
		<< static_cast<int>(a.chr) << ',' << static_cast<int>(a.extra) << ','
		<< static_cast<int>(a.extra2) << ',' << p.mana << ',' << p.max_mana << ','
		<< static_cast<int>(p.mana_gain) << ',' << p.hit << ',' << p.max_hit << ','
		<< static_cast<int>(p.hit_gain) << ',' << p.move << ',' << p.max_move << ','
		<< static_cast<int>(p.move_gain) << ',' << p.pRuneDei << ',' << p.extra1 << ',' << p.extra2
		<< ',' << static_cast<int>(p.extra3) << ',' << p.armor << ',' << p.gold << ',' << p.bankgold
		<< ',' << p.exp << ',' << p.true_exp << ',' << p.extra_dual << ','
		<< static_cast<int>(p.hitroll) << ',' << static_cast<int>(p.damroll) << ','
		<< static_cast<int>(p.libero) << ','
		<< st.edit_pool.edit_hp << ',' << st.edit_pool.edit_mana << ','
		<< st.edit_pool.edit_move << ',' << st.edit_pool.edit_hp_regen << ','
		<< st.edit_pool.edit_mana_regen << ',' << st.edit_pool.edit_move_regen << ','
		<< st.edit_pool.overedit_hp << ',' << st.edit_pool.overedit_mana << ','
		<< st.edit_pool.overedit_move << ',' << st.edit_pool.overedit_hp_regen << ','
		<< st.edit_pool.overedit_mana_regen << ',' << st.edit_pool.overedit_move_regen << ','
		<< static_cast<int>(st.edit_pool.migrated) << ')';
	db->execute(sql.str().c_str());
}

/** Snapshot edit_pool da MySQL (se presente) prima di DELETE character_stats. */
bool legacy_snapshot_edit_pool(odb::database* db, unsigned long long toon_id,
							   char_edit_pool_data& out) {
	out = char_edit_pool_data {};
	try {
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();
		std::ostringstream sel;
		sel << "SELECT edit_hp, edit_mana, edit_move, edit_hp_regen, edit_mana_regen, "
			   "edit_move_regen, overedit_hp, overedit_mana, overedit_move, "
			   "overedit_hp_regen, overedit_mana_regen, overedit_move_regen, "
			   "edit_pool_migrated FROM character_stats WHERE toon_id="
			<< toon_id << " LIMIT 1";
		if(mysql_query(h, sel.str().c_str()) != 0) {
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
		out.edit_hp = static_cast<sh_int>(row[0] ? std::atoi(row[0]) : 0);
		out.edit_mana = static_cast<sh_int>(row[1] ? std::atoi(row[1]) : 0);
		out.edit_move = static_cast<sh_int>(row[2] ? std::atoi(row[2]) : 0);
		out.edit_hp_regen = static_cast<sh_int>(row[3] ? std::atoi(row[3]) : 0);
		out.edit_mana_regen = static_cast<sh_int>(row[4] ? std::atoi(row[4]) : 0);
		out.edit_move_regen = static_cast<sh_int>(row[5] ? std::atoi(row[5]) : 0);
		out.overedit_hp = static_cast<sh_int>(row[6] ? std::atoi(row[6]) : 0);
		out.overedit_mana = static_cast<sh_int>(row[7] ? std::atoi(row[7]) : 0);
		out.overedit_move = static_cast<sh_int>(row[8] ? std::atoi(row[8]) : 0);
		out.overedit_hp_regen = static_cast<sh_int>(row[9] ? std::atoi(row[9]) : 0);
		out.overedit_mana_regen = static_cast<sh_int>(row[10] ? std::atoi(row[10]) : 0);
		out.overedit_move_regen = static_cast<sh_int>(row[11] ? std::atoi(row[11]) : 0);
		out.migrated = static_cast<ubyte>(row[12] ? std::atoi(row[12]) : 0);
		mysql_free_result(res);
		return true;
	}
	catch(...) {
		return false;
	}
}

std::size_t legacy_insert_classes(odb::database* db, unsigned long long toon_id,
								  const char_file_u& st) {
	body_digest_invalidate_all(); /* import: character_* riscritte da qui */
	std::size_t n = 0;
	for(int i = 0; i < MAX_CLASS; ++i) {
		if(st.level[i] == 0) {
			continue;
		}
		std::ostringstream sql;
		sql << "INSERT INTO character_classes (toon_id, class_index, level) VALUES ("
			<< toon_id << ',' << i << ',' << static_cast<int>(st.level[i]) << ')';
		db->execute(sql.str().c_str());
		++n;
	}
	return n;
}

/* Storico HP per livello del pg importato: stessa baseline del boot (maximums.cpp). */
std::size_t legacy_insert_level_hp(odb::database* db, unsigned long long toon_id,
								   const char_file_u& st) {
	std::array<int, MAX_CLASS> levels{};
	for(int i = 0; i < MAX_CLASS; ++i) {
		levels[static_cast<std::size_t>(i)] = st.level[i];
	}
	const std::vector<LevelHpCell> cells =
		level_hp_baseline(levels.data(), st.abilities.con, st.points.max_hit, st.race);
	for(const LevelHpCell& c : cells) {
		std::ostringstream sql;
		sql << "INSERT INTO character_level_hp (toon_id, class_index, level, hp, base_hp) VALUES ("
			<< toon_id << ',' << c.class_index << ',' << c.level << ',' << c.hp << ',' << c.hp << ')';
		db->execute(sql.str().c_str());
	}
	return cells.size();
}

std::size_t legacy_insert_skills(odb::database* db, unsigned long long toon_id,
								 const char_file_u& st) {
	body_digest_invalidate_all(); /* import: character_* riscritte da qui */
	std::size_t n = 0;
	for(int i = 0; i < MAX_SKILLS; ++i) {
		const char_skill_data& sk = st.skills[i];
		if(sk.learned == 0 && sk.flags == 0) {
			continue;
		}
		std::ostringstream sql;
		sql << "INSERT INTO character_skills (toon_id, skill_id, learned, flags, special, nummem) "
			   "VALUES ("
			<< toon_id << ',' << i << ',' << static_cast<int>(sk.learned) << ','
			<< static_cast<int>(sk.flags) << ',' << static_cast<int>(sk.special) << ','
			<< static_cast<int>(sk.nummem) << ')';
		db->execute(sql.str().c_str());
		++n;
	}
	return n;
}

std::size_t legacy_insert_affects(odb::database* db, unsigned long long toon_id,
								  const char_file_u& st) {
	body_digest_invalidate_all(); /* import: character_* riscritte da qui */
	std::size_t n = 0;
	for(int i = 0; i < MAX_AFFECT; ++i) {
		if(st.affected[i].type == 0) {
			continue;
		}
		const affected_type_u& af = st.affected[i];
		std::ostringstream sql;
		sql << "INSERT INTO character_affects (toon_id, slot, type, duration, modifier, location, "
			   "bitvector) VALUES ("
			<< toon_id << ',' << i << ',' << af.type << ',' << af.duration << ',' << af.modifier
			<< ',' << af.location << ',' << af.bitvector << ')';
		db->execute(sql.str().c_str());
		++n;
	}
	return n;
}

std::size_t legacy_insert_resistances(odb::database* db, unsigned long long toon_id,
									  const char_file_u& st) {
	unsigned immune = 0, m_immune = 0, susc = 0;
	legacy_derive_resistance_from_file(st, immune, m_immune, susc);
	std::vector<LegacyResistanceRow> rows;
	legacy_resistance_rows_from_bitvectors(immune, m_immune, susc, rows);

	std::size_t n = 0;
	for(const auto& row : rows) {
		if(row.value == 0) {
			continue;
		}
		std::ostringstream sql;
		sql << "INSERT INTO character_resistance (toon_id, damage_type, value) VALUES ("
			<< toon_id << ',' << row.damage_type << ',' << static_cast<int>(row.value) << ')';
		db->execute(sql.str().c_str());
		++n;
	}
	return n;
}

struct LegacyAuxStructuredCounts {
	std::size_t achievements = 0;
	std::size_t aliases = 0;
	std::size_t mercy = 0;
};

bool legacy_tag_is_numeric_alias_slot(const std::string& tag, int& slot) {
	if(tag.empty() || tag.size() > 2) {
		return false;
	}
	for(const char c : tag) {
		if(!std::isdigit(static_cast<unsigned char>(c))) {
			return false;
		}
	}
	slot = std::atoi(tag.c_str());
	return slot >= 0 && slot <= 9;
}

bool legacy_parse_aux_slot_value(const std::string& value, int& slot, int& val) {
	const std::size_t hash = value.find('#');
	if(hash == std::string::npos || hash == 0) {
		return false;
	}
	slot = std::atoi(value.substr(0, hash).c_str());
	val = std::atoi(value.substr(hash + 1).c_str());
	return slot >= 0 && val > 0;
}

bool legacy_insert_achievement(odb::database* db, unsigned long long toon_id, int category,
							   int max_slot, int slot, int value,
							   LegacyAuxStructuredCounts& counts) {
	if(slot < 0 || slot >= max_slot || value <= 0) {
		return false;
	}
	std::ostringstream sql;
	sql << "INSERT INTO character_achievements (toon_id, category, slot_index, value) VALUES ("
		<< toon_id << ',' << category << ',' << slot << ',' << value
		<< ") ON DUPLICATE KEY UPDATE value = VALUES(value)";
	db->execute(sql.str().c_str());
	++counts.achievements;
	return true;
}

LegacyAuxStructuredCounts legacy_insert_aux_structured(odb::database* db,
													   unsigned long long toon_id,
													   const LegacyCharAux& aux) {
	LegacyAuxStructuredCounts counts;
	for(const auto& e : aux.entries) {
		if(e.tag.empty()) {
			continue;
		}

		const char* tag = e.tag.c_str();
		if(!std::strcmp(tag, "achie_racekill")) {
			int slot = 0;
			int val = 0;
			if(legacy_parse_aux_slot_value(e.value, slot, val)) {
				legacy_insert_achievement(db, toon_id, RACESLAYER_ACHIE, MAX_RACE_ACHIE, slot,
										  val, counts);
			}
		}
		else if(!std::strcmp(tag, "achie_bosskill")) {
			int slot = 0;
			int val = 0;
			if(legacy_parse_aux_slot_value(e.value, slot, val)) {
				legacy_insert_achievement(db, toon_id, BOSSKILL_ACHIE, MAX_BOSS_ACHIE, slot, val,
										  counts);
			}
		}
		else if(!std::strcmp(tag, "achie_class")) {
			int slot = 0;
			int val = 0;
			if(legacy_parse_aux_slot_value(e.value, slot, val)) {
				legacy_insert_achievement(db, toon_id, CLASS_ACHIE, MAX_CLASS_ACHIE, slot, val,
										  counts);
			}
		}
		else if(!std::strcmp(tag, "achie_quest")) {
			int slot = 0;
			int val = 0;
			if(legacy_parse_aux_slot_value(e.value, slot, val)) {
				legacy_insert_achievement(db, toon_id, QUEST_ACHIE, MAX_QUEST_ACHIE, slot, val,
										  counts);
			}
		}
		else if(!std::strcmp(tag, "achie_other")) {
			int slot = 0;
			int val = 0;
			if(legacy_parse_aux_slot_value(e.value, slot, val)) {
				legacy_insert_achievement(db, toon_id, OTHER_ACHIE, MAX_OTHER_ACHIE, slot, val,
										  counts);
			}
		}
		else if(!std::strcmp(tag, "mercy")) {
			int slot = 0;
			int val = 0;
			if(legacy_parse_aux_slot_value(e.value, slot, val) && slot >= 0 &&
			   slot < MAX_QUEST_ACHIE && val > 0) {
				std::ostringstream sql;
				sql << "INSERT INTO character_mercy (toon_id, quest_index, value) VALUES ("
					<< toon_id << ',' << slot << ',' << val
					<< ") ON DUPLICATE KEY UPDATE value = VALUES(value)";
				db->execute(sql.str().c_str());
				++counts.mercy;
			}
		}
		else {
			int alias_slot = -1;
			if(!legacy_tag_is_numeric_alias_slot(e.tag, alias_slot) || e.value.empty()) {
				continue;
			}
			{
				std::string alias_text = e.value;
				while(!alias_text.empty() &&
					  (alias_text.front() == ' ' || alias_text.front() == '\t')) {
					alias_text.erase(alias_text.begin());
				}
				if(alias_text.size() > 512) {
					alias_text.resize(512);
				}
				std::ostringstream sql;
				sql << "INSERT INTO character_aliases (toon_id, slot, alias_text) VALUES ("
					<< toon_id << ',' << alias_slot << ','
					<< legacy_sql_string_literal(alias_text.c_str(), alias_text.size() + 1, false)
					<< ") ON DUPLICATE KEY UPDATE alias_text = VALUES(alias_text)";
				db->execute(sql.str().c_str());
				++counts.aliases;
			}
		}
	}
	return counts;
}

std::size_t legacy_insert_prefs(odb::database* db, unsigned long long toon_id,
								const LegacyCharAux& aux) {
	std::size_t n = 0;
	for(const auto& e : aux.entries) {
		if(e.tag.empty()) {
			continue;
		}
		const std::string key = legacy_pref_key_for_aux(e.tag, e.value);
		std::string val = e.value;
		if(val.size() > 1024) {
			val.resize(1024);
		}
		std::ostringstream sql;
		sql << "INSERT INTO character_prefs (toon_id, pref_key, pref_value) VALUES (" << toon_id
			<< ",'" << legacy_sql_escape(key.c_str()) << "','" << legacy_sql_escape(val.c_str())
			<< "') ON DUPLICATE KEY UPDATE pref_value = VALUES(pref_value)";
		db->execute(sql.str().c_str());
		++n;
	}
	return n;
}

std::size_t legacy_insert_rent(odb::database* db, unsigned long long toon_id,
							   const obj_file_u& rent) {
	std::ostringstream sql;
	sql << "INSERT INTO character_rent (toon_id, gold_left, total_cost, last_update, minimum_stay, "
		   "object_count) VALUES ("
		<< toon_id << ',' << rent.gold_left << ',' << rent.total_cost << ',' << rent.last_update
		<< ',' << rent.minimum_stay << ',' << rent.number << ')';
	db->execute(sql.str().c_str());

	std::size_t n = 0;
	for(int i = 0; i < rent.number && i < MAX_OBJ_SAVE; ++i) {
		const obj_file_elem& o = rent.objects[i];
		unsigned vnum = o.item_number;
		unsigned long long iid = 0;
		object_instance_normalize_stored(&vnum, &iid);
		std::ostringstream ins;
		ins << "INSERT INTO character_inventory (toon_id, list_index, item_number, value0, value1, "
			   "value2, value3, extra_flags, extra_flags2, weight, timer, bitvector, obj_name, "
			   "short_desc, description, wear_pos, depth, instance_id) VALUES ("
			<< toon_id << ',' << i << ',' << vnum << ',' << o.value[0] << ',' << o.value[1]
			<< ',' << o.value[2] << ',' << o.value[3] << ',' << o.extra_flags << ','
			<< o.extra_flags2 << ',' << o.weight << ',' << o.timer << ',' << o.bitvector << ","
			<< legacy_sql_string_literal(o.name, sizeof(o.name), false) << ','
			<< legacy_sql_string_literal(o.sd, sizeof(o.sd), false) << ','
			<< legacy_sql_string_literal(o.desc, sizeof(o.desc), false) << ','
			<< static_cast<int>(o.wearpos) << ','
			<< static_cast<int>(o.depth) << ',';
		if(iid > 0) {
			ins << iid;
		}
		else {
			ins << "NULL";
		}
		ins << ')';
		db->execute(ins.str().c_str());

		for(int a = 0; a < MAX_OBJ_AFFECT; ++a) {
			const obj_affected_type& oa = o.affected[a];
			if(oa.location == 0 && oa.modifier == 0) {
				continue;
			}
			std::ostringstream aff;
			aff << "INSERT INTO character_inventory_affect (inventory_id, affect_slot, location, "
				   "modifier) SELECT id, "
				<< a << ',' << oa.location << ',' << oa.modifier
				<< " FROM character_inventory WHERE toon_id = " << toon_id << " AND list_index = "
				<< i;
			db->execute(aff.str().c_str());
		}
		++n;
	}
	return n;
}

} /* anonymous */

bool legacy_upsert_character_resistance(odb::database* db, unsigned long long toon_id,
										unsigned damage_type, int value,
										std::string& err) {
	if(!db || toon_id == 0 || damage_type == 0) {
		err = "parametri resistenza non validi";
		return false;
	}
	if(value < -100 || value > 100) {
		err = "value deve essere tra -100 e +100";
		return false;
	}
	try {
		odb::connection_ptr cp(db->connection());
		auto& mc = static_cast<odb::mysql::connection&>(*cp);
		MYSQL* h = mc.handle();
		auto exec = [&](const std::string& sql) -> bool {
			if(mysql_query(h, sql.c_str()) != 0) {
				err = mysql_error(h) ? mysql_error(h) : "mysql_query failed";
				return false;
			}
			return true;
		};
		if(value == 0) {
			/* Le colonne edit_value/overedit_value (editpool) restano: si
			 * cancella la riga solo se e' tutta a zero. */
			std::ostringstream upd;
			upd << "UPDATE character_resistance SET value = 0 WHERE toon_id = "
				<< toon_id << " AND damage_type = " << damage_type;
			std::ostringstream del;
			del << "DELETE FROM character_resistance WHERE toon_id = " << toon_id
				<< " AND damage_type = " << damage_type
				<< " AND value = 0 AND edit_value = 0 AND overedit_value = 0";
			return exec(upd.str()) && exec(del.str());
		}
		std::ostringstream sql;
		sql << "INSERT INTO character_resistance (toon_id, damage_type, value) VALUES ("
			<< toon_id << ',' << damage_type << ',' << value
			<< ") ON DUPLICATE KEY UPDATE value = " << value;
		return exec(sql.str());
	}
	catch(const std::exception& e) {
		err = std::string("[portal:resistance] ") + e.what();
		return false;
	}
}

/** Editpool fuori da char_edit_pool_data: spellfail (character_stats) e
 *  resistenze (character_resistance edit/over). Da leggere prima del DELETE. */
struct LegacyEditExtras {
	bool have_spellfail = false;
	int edit_spellfail = 0;
	int overedit_spellfail = 0;
	std::vector<std::array<int, 3>> resist; /* {bit, edit, over} */
};

LegacyEditExtras legacy_snapshot_edit_extras(odb::database* db, unsigned long long toon_id) {
	LegacyEditExtras out;
	odb::connection_ptr cp(db->connection());
	auto& mc = static_cast<odb::mysql::connection&>(*cp);
	MYSQL* h = mc.handle();
	{
		std::ostringstream sel;
		sel << "SELECT edit_spellfail, overedit_spellfail FROM character_stats WHERE toon_id="
			<< toon_id << " LIMIT 1";
		if(mysql_query(h, sel.str().c_str()) == 0) {
			if(MYSQL_RES* res = mysql_store_result(h)) {
				if(MYSQL_ROW row = mysql_fetch_row(res)) {
					out.have_spellfail = true;
					out.edit_spellfail = row[0] ? std::atoi(row[0]) : 0;
					out.overedit_spellfail = row[1] ? std::atoi(row[1]) : 0;
				}
				mysql_free_result(res);
			}
		}
	}
	{
		std::ostringstream sel;
		sel << "SELECT damage_type, edit_value, overedit_value FROM character_resistance "
			   "WHERE toon_id=" << toon_id << " AND (edit_value <> 0 OR overedit_value <> 0)";
		if(mysql_query(h, sel.str().c_str()) == 0) {
			if(MYSQL_RES* res = mysql_store_result(h)) {
				while(MYSQL_ROW row = mysql_fetch_row(res)) {
					out.resist.push_back({row[0] ? std::atoi(row[0]) : 0,
										  row[1] ? std::atoi(row[1]) : 0,
										  row[2] ? std::atoi(row[2]) : 0});
				}
				mysql_free_result(res);
			}
		}
	}
	return out;
}

void legacy_restore_edit_extras(odb::database* db, unsigned long long toon_id,
								const LegacyEditExtras& ex) {
	if(ex.have_spellfail && (ex.edit_spellfail != 0 || ex.overedit_spellfail != 0)) {
		std::ostringstream upd;
		upd << "UPDATE character_stats SET edit_spellfail=" << ex.edit_spellfail
			<< ", overedit_spellfail=" << ex.overedit_spellfail << " WHERE toon_id=" << toon_id;
		db->execute(upd.str().c_str());
	}
	for(const auto& r : ex.resist) {
		std::ostringstream ups;
		ups << "INSERT INTO character_resistance "
			   "(toon_id, damage_type, value, edit_value, overedit_value) VALUES ("
			<< toon_id << ',' << r[0] << ",0," << r[1] << ',' << r[2]
			<< ") ON DUPLICATE KEY UPDATE edit_value=" << r[1] << ", overedit_value=" << r[2];
		db->execute(ups.str().c_str());
	}
}

void legacy_delete_character_rows(odb::database* db, unsigned long long toon_id) {
	const std::string id = std::to_string(toon_id);
	db->execute(("DELETE cia FROM character_inventory_affect cia "
				 "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
				 "WHERE ci.toon_id = " +
				 id)
					.c_str());
	const char* tables[] = {"character_inventory", "character_rent",	 "character_prefs",
							"character_aliases", "character_achievements", "character_mercy",
							"character_quest_progress", "character_resistance", "character_affects",
							"character_skills",		"character_classes",	"character_level_hp",	"character_stats",
							"character_core"};
	for(const char* table : tables) {
		std::string sql = "DELETE FROM ";
		sql += table;
		sql += " WHERE toon_id = ";
		sql += id;
		db->execute(sql.c_str());
	}
}

bool legacy_import_character_mysql(const char* file_name, LegacyImportReport& report) {
	report = LegacyImportReport {};

	if(!file_name || !*file_name) {
		report.message = "nome file mancante";
		return false;
	}

	char_file_u st {};
	if(!legacy_load_char_file(file_name, st)) {
		report.message = "impossibile leggere .dat";
		return false;
	}

	toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(st.name));
	if(!pg || !pg->id) {
		pg = Sql::getOne<toon>(toonQuery::name == std::string(file_name));
	}
	if(!pg || !pg->id) {
		report.message = "nessun record toon per ";
		report.message += st.name;
		return false;
	}

	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);

		/* Non perdere edit_pool gia' in MySQL: .dat legacy di solito e' a zero. */
		char_edit_pool_data saved_pool {};
		const bool keep_pool = legacy_snapshot_edit_pool(db, pg->id, saved_pool);
		if(keep_pool) {
			st.edit_pool = saved_pool;
		}

		/* Spellfail e resistenze editpool non sono nel .dat: snapshot e ripristino. */
		const LegacyEditExtras extras = legacy_snapshot_edit_extras(db, pg->id);

		legacy_delete_character_rows(db, pg->id);
		legacy_insert_core(db, pg->id, st);
		legacy_insert_stats(db, pg->id, st);
		report.classes = legacy_insert_classes(db, pg->id, st);
		(void)legacy_insert_level_hp(db, pg->id, st);
		report.skills = legacy_insert_skills(db, pg->id, st);
		report.affects = legacy_insert_affects(db, pg->id, st);
		report.resistances = legacy_insert_resistances(db, pg->id, st);
		legacy_restore_edit_extras(db, pg->id, extras);

		LegacyCharAux aux {};
		if(legacy_load_char_aux(file_name, aux)) {
			report.prefs = legacy_insert_prefs(db, pg->id, aux);
			const LegacyAuxStructuredCounts structured =
				legacy_insert_aux_structured(db, pg->id, aux);
			report.achievements = structured.achievements;
			report.aliases = structured.aliases;
			report.mercy = structured.mercy;
		}

		obj_file_u rent {};
		if(legacy_load_rent_file(file_name, rent)) {
			report.inventory = legacy_insert_rent(db, pg->id, rent);
		}

#if DEATH_FIX
		{
			char deadpath[256];
			std::snprintf(deadpath, sizeof(deadpath), "%s/%s.dead", PLAYERS_DIR,
						  lower(st.name));
			FILE* fdeath = std::fopen(deadpath, "r");
			if(fdeath) {
				long snap_exp = 0;
				long snap_at = 0;
				if(std::fscanf(fdeath, "%ld : %ld", &snap_exp, &snap_at) == 2) {
					death_snapshot_save(st.name, snap_exp, snap_at);
				}
				std::fclose(fdeath);
			}
		}
#endif

		toon_mark_migrated_tx(db, pg->id, CHARACTER_MIGRATION_SCHEMA_VERSION);

		t.commit();
		resist_edit_persisted_store(pg->name.c_str(), extras.resist);
		mudlog(LOG_CHECK, "legacy_import: %s kept spellfail %d/%d and %zu editpool resistance(s)",
			   pg->name.c_str(), extras.edit_spellfail, extras.overedit_spellfail,
			   extras.resist.size());

		report.ok = true;
		report.toon_id = pg->id;
		char buf[256];
		std::snprintf(buf, sizeof(buf),
					  "import OK toon_id=%llu core+stats classi=%zu skill=%zu affect=%zu "
					  "resist=%zu prefs=%zu achie=%zu alias=%zu mercy=%zu oggetti=%zu",
					  static_cast<unsigned long long>(pg->id), report.classes, report.skills,
					  report.affects, report.resistances, report.prefs, report.achievements,
					  report.aliases, report.mercy, report.inventory);
		report.message = buf;
		return true;
	}
	catch(const odb::exception& e) {
		report.message = e.what();
		mudlog(LOG_SYSERR, "legacy_import: %s", e.what());
		return false;
	}
	catch(const std::exception& e) {
		report.message = e.what();
		return false;
	}
}

} /* namespace Alarmud */

#else /* !USE_MYSQL */

namespace Alarmud {

bool legacy_import_character_mysql(const char* file_name, LegacyImportReport& report) {
	(void)file_name;
	report = LegacyImportReport {};
	report.message = "MySQL non abilitato in build";
	return false;
}

bool legacy_upsert_character_resistance(odb::database* db, unsigned long long toon_id,
										unsigned damage_type, int value,
										std::string& err) {
	(void)db;
	(void)toon_id;
	(void)damage_type;
	(void)value;
	err = "MySQL non abilitato in build";
	return false;
}

void legacy_delete_character_rows(odb::database* db, unsigned long long toon_id) {
	(void)db;
	(void)toon_id;
}

} /* namespace Alarmud */

#endif /* USE_MYSQL */
