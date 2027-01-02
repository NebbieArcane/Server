/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/***************************  System  include ************************************/
#include <algorithm>
#include <charconv>
#include <array>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <ctime>
#include <dirent.h>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <sys/stat.h>
#include <filesystem>
#include <boost/filesystem.hpp>
#include <boost/range/iterator_range.hpp>
/***************************  General include ************************************/
#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utils.hpp"
/***************************  Local    include ************************************/
#include "db.hpp"
#include "auction.hpp"
#include "comm.hpp"
#include "act.other.hpp"
#include "inventory_overflow.hpp"
#include "mobact.hpp"
#include "modify.hpp"
#include "mail.hpp"
#include "fight.hpp"
#include "act.social.hpp"
#include "gilde.hpp"
#include "interpreter.hpp"
#include "spell_parser.hpp"
#include "reception.hpp"
#include "server_text.hpp"
#include "weather.hpp"
#include "handler.hpp"
#include "opinion.hpp"
#include "spec_procs3.hpp"  // QuestDurationAfterOffline
#include "spell_list.hpp"

#include "Registered.hpp"
#include "regen.hpp"
#include "script.hpp"
#include "Sql.hpp"
#include "utility.hpp"
#include "odb/account-odb.hxx" //Sirio per gestione registrazione pg su db
#include "multiclass.hpp" //Sirio per gestione registrazione pg su db
#include "toon_migration.hpp"
#include "procarea.hpp"
#include "procarea_balance.hpp"
#include "dispel_balance.hpp"
#include "edit_listino.hpp"
#include "service_balance.hpp"
#include "create.obj.hpp"
#include "editor_term.hpp"
#include "object_instance.hpp"
#include "clan_symbol.hpp"
#include "mob.editor.hpp"
#include "edit_pool.hpp"
#include "combat_view.hpp"
#include "zone_slots.hpp"
#include <array>
#include <cstddef>
#include <fstream>
#include <map>
#include <sstream>
#include <iterator>
#include <string>
#include <stdexcept>
#include <tuple>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <chrono>
#include <odb/exception.hxx>
#include <odb/mysql/connection.hxx>
#include <odb/transaction.hxx>
#include <mysql/mysql.h>

namespace Alarmud {

// Helper function to get executable directory from argv[0] using C++17 filesystem
static std::string get_executable_dir(const char* argv0) {
    namespace fs = std::filesystem;
    
    try {
        // If argv0 is an absolute path, use it directly
        if (argv0 && argv0[0] == '/') {
            fs::path exec_path(argv0);
            return exec_path.parent_path().string();
        }
        
        // Try /proc/self/exe (Linux) for symlinks
        if (fs::exists("/proc/self/exe")) {
            fs::path exec_path = fs::read_symlink("/proc/self/exe");
            return exec_path.parent_path().string();
        }
        
        // Fallback: use current directory
        return fs::current_path().string();
    } catch (const fs::filesystem_error& e) {
        // Ultimate fallback: use current directory
        return ".";
    }
}

// Dynamic path variables
std::string PAGES_DIR;
std::string POSEMESS_FILE;
std::string MESS_FILE;
std::string SOCMESS_FILE;
std::string LOGIN_FILE;
std::string CREDITS_FILE;
std::string NEWS_FILE;
std::string WIZNEWS_FILE;
std::string MOTD_FILE;
std::string WIZ_MOTD_FILE;
std::string HELP_KWRD_FILE;
std::string HELP_PAGE_FILE;
std::string WIZ_HELP_FILE;
std::string INFO_FILE;

void init_paths(const char* argv0) {
    std::string exec_dir = get_executable_dir(argv0);
    PAGES_DIR = exec_dir + "/pages";
    
    POSEMESS_FILE = PAGES_DIR + "/myst.pos";
    MESS_FILE = PAGES_DIR + "/myst.dam";
    SOCMESS_FILE = PAGES_DIR + "/myst.act";
    LOGIN_FILE = PAGES_DIR + "/login";
    CREDITS_FILE = PAGES_DIR + "/credits";
    NEWS_FILE = PAGES_DIR + "/news";
    WIZNEWS_FILE = PAGES_DIR + "/wiznews";
    MOTD_FILE = PAGES_DIR + "/motd";
    WIZ_MOTD_FILE = PAGES_DIR + "/wizmotd";
    HELP_KWRD_FILE = PAGES_DIR + "/helptbl";
    HELP_PAGE_FILE = PAGES_DIR + "/help";
    WIZ_HELP_FILE = PAGES_DIR + "/wizhelptbl";
    INFO_FILE = PAGES_DIR + "/info";
}

long long sql_to_ll(const char* s, long long fallback = 0) {
	if(!s) {
		return fallback;
	}
	char* end = nullptr;
	const long long v = std::strtoll(s, &end, 10);
	return (end == s) ? fallback : v;
}

bool mysql_query_select(DB* db, const std::string& sql, MYSQL_RES*& out_res) {
	out_res = nullptr;
	if(!db) {
		return false;
	}
	/* Pool may hand back a socket killed by wait_timeout (MySQL 4031); ODB ping
	 * then throws. Catch + one retry so login/load does not abort the process. */
	for(int attempt = 0; attempt < 2; ++attempt) {
		try {
	odb::connection_ptr cp(db->connection());
	auto& mc = static_cast<odb::mysql::connection&>(*cp);
	MYSQL* h = mc.handle();
	if(mysql_query(h, sql.c_str()) != 0) {
				mudlog(LOG_SYSERR, "mysql_query_select: %s", mysql_error(h));
		return false;
	}
	out_res = mysql_store_result(h);
	return true;
		}
		catch(const odb::exception& e) {
			const char* phase = (attempt == 0) ? " (will retry)" : " (giving up)";
			mudlog(LOG_SYSERR, "mysql_query_select: odb%s: %s", phase, e.what());
			if(attempt != 0) {
				return false;
			}
		}
	}
	return false;
}

bool mysql_query_select_tx(DB* db, const std::string& sql, MYSQL_RES*& out_res) {
	out_res = nullptr;
	if(!db) {
		return false;
	}
	const bool in_tx = odb::transaction::has_current();
	const int max_attempts = in_tx ? 1 : 2;
	for(int attempt = 0; attempt < max_attempts; ++attempt) {
		try {
			odb::connection_ptr owned;
			odb::connection& conn = in_tx ? odb::transaction::current().connection()
										  : *(owned = db->connection());
			auto& mc = static_cast<odb::mysql::connection&>(conn);
			MYSQL* h = mc.handle();
			if(mysql_query(h, sql.c_str()) != 0) {
				mudlog(LOG_SYSERR, "mysql_query_select_tx: %s", mysql_error(h));
				return false;
			}
			out_res = mysql_store_result(h);
			return true;
		}
		catch(const odb::exception& e) {
			const char* phase =
				(!in_tx && attempt == 0) ? " (will retry)" : " (giving up)";
			mudlog(LOG_SYSERR, "mysql_query_select_tx: odb%s: %s", phase, e.what());
			if(in_tx || attempt != 0) {
				return false;
			}
		}
	}
	return false;
}

std::string db_sql_escape(const char* s) {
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

std::string db_sql_literal(const char* s, bool allow_null = false) {
	if(!s || !*s) {
		return allow_null ? "NULL" : "''";
	}
	return "'" + db_sql_escape(s) + "'";
}

struct char_data* save_char_resolve_pc(struct char_data* ch) {
	if(!ch || !IS_PC(ch)) {
		return nullptr;
	}
	if(IS_POLY(ch)) {
		if(!ch->desc || !ch->desc->original) {
			return nullptr;
		}
		return ch->desc->original;
	}
	/* Ghost/LD without desc: save the real PC (empty lasthost if absent). */
	if(!ch->desc) {
		return ch;
	}
	return ch;
}

namespace {

/* Spellfail non vive in char_file_u (.dat): transito load/save per nome PG. */
struct SpellfailSnap {
	sh_int edit = 0;
	sh_int over = 0;
	sh_int over_dispel = 0;
};

[[nodiscard]] std::string spellfail_key_from_name(const char* name, std::size_t maxlen) {
	if(!name || !*name) {
		return {};
	}
	return std::string(name, strnlen(name, maxlen));
}

std::unordered_map<std::string, SpellfailSnap> g_spellfail_by_name;

void remember_spellfail(const char* name, std::size_t maxlen, sh_int edit, sh_int over,
						sh_int over_dispel = 0) {
	const auto key = spellfail_key_from_name(name, maxlen);
	if(key.empty()) {
		return;
	}
	g_spellfail_by_name[key] = SpellfailSnap{edit, over, over_dispel};
}

[[nodiscard]] SpellfailSnap lookup_spellfail(const char* name, std::size_t maxlen) {
	const auto key = spellfail_key_from_name(name, maxlen);
	if(key.empty()) {
		return {};
	}
	const auto it = g_spellfail_by_name.find(key);
	return it == g_spellfail_by_name.end() ? SpellfailSnap{} : it->second;
}

/* Resistenze editpool: come lo spellfail, non sono nel .dat. Transito
 * load/save per nome PG; persistenza su character_resistance (edit_pool). */
struct ResistEditSnap {
	std::array<sh_int, kMaxResistTypes> edit {};
	std::array<sh_int, kMaxResistTypes> over {};
};

std::unordered_map<std::string, ResistEditSnap> g_resist_edit_by_name;

void remember_resist_edit(const char* name, std::size_t maxlen, const ResistEditSnap& snap) {
	const auto key = spellfail_key_from_name(name, maxlen);
	if(key.empty()) {
		return;
	}
	g_resist_edit_by_name[key] = snap;
}

[[nodiscard]] ResistEditSnap lookup_resist_edit(const char* name, std::size_t maxlen) {
	const auto key = spellfail_key_from_name(name, maxlen);
	if(key.empty()) {
		return {};
	}
	const auto it = g_resist_edit_by_name.find(key);
	return it == g_resist_edit_by_name.end() ? ResistEditSnap{} : it->second;
}

/* Ultimo stato edit/over di character_resistance noto al MUD (letto al load o
 * scritto dal save/commit), per nome PG minuscolo. Assente se la lettura al
 * load e' fallita: il save allora non tocca le resistenze. */
std::unordered_map<std::string, ResistEditSnap> g_resist_edit_persisted;

[[nodiscard]] std::string resist_persist_key(std::string_view name) {
	std::string key(name);
	for(char& c : key) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return key;
}

constexpr std::size_t kBodyBatch = 200;

struct BodyDeltaCount {
	int skipped = 0;
	int upserted = 0;
	int deleted = 0;
};

/** Snapshot numerico+stringhe di character_core (senza updated_at). */
struct CoreSnap {
	std::string description; /* vuoto <=> NULL in DB */
	std::string authcode;
	std::array<long long, 28 + MAX_SAVES> nums{}; /* 27 campi + MAX_SAVES + combat_view */

	[[nodiscard]] bool operator==(const CoreSnap& o) const {
		return description == o.description && authcode == o.authcode && nums == o.nums;
	}
};

[[nodiscard]] CoreSnap core_from_st(const struct char_file_u& st) {
	CoreSnap s;
	s.description = st.description[0] ? st.description : "";
	s.authcode = st.authcode;
	std::size_t i = 0;
	s.nums[i++] = st.iClass;
	s.nums[i++] = static_cast<long long>(st.sex);
	s.nums[i++] = st.race;
	s.nums[i++] = st.birth;
	s.nums[i++] = st.played;
	s.nums[i++] = st.last_logon;
	s.nums[i++] = st.weight;
	s.nums[i++] = st.height;
	s.nums[i++] = st.hometown;
	s.nums[i++] = st.talks[0] ? 1 : 0;
	s.nums[i++] = st.talks[1] ? 1 : 0;
	s.nums[i++] = st.talks[2] ? 1 : 0;
	s.nums[i++] = st.speaks;
	s.nums[i++] = st.user_flags;
	s.nums[i++] = st.extra_flags;
	s.nums[i++] = st.agemod;
	s.nums[i++] = std::atoi(st.WimpyLevel);
	s.nums[i++] = decode_sh_room(st.load_room);
	s.nums[i++] = st.startroom;
	s.nums[i++] = static_cast<long long>(st.spells_to_learn);
	s.nums[i++] = st.alignment;
	s.nums[i++] = st.act;
	s.nums[i++] = st.affected_by;
	s.nums[i++] = st.affected_by2;
	s.nums[i++] = st.conditions[0];
	s.nums[i++] = st.conditions[1];
	s.nums[i++] = st.conditions[2];
	for(int j = 0; j < MAX_SAVES; ++j) {
		s.nums[i++] = st.apply_saving_throw[j];
	}
	s.nums[i++] = st.combat_view;
	return s;
}

[[nodiscard]] bool core_from_row(MYSQL_ROW row, CoreSnap& out) {
	if(row == nullptr) {
		return false;
	}
	out = CoreSnap{};
	out.description = row[0] ? row[0] : "";
	std::size_t i = 0;
	out.nums[i++] = sql_to_ll(row[1]);  /* class_primary */
	out.nums[i++] = sql_to_ll(row[2]);  /* sex */
	out.nums[i++] = sql_to_ll(row[3]);
	out.nums[i++] = sql_to_ll(row[4]);
	out.nums[i++] = sql_to_ll(row[5]);
	out.nums[i++] = sql_to_ll(row[6]);
	out.nums[i++] = sql_to_ll(row[7]);
	out.nums[i++] = sql_to_ll(row[8]);
	out.nums[i++] = sql_to_ll(row[9]);
	out.nums[i++] = sql_to_ll(row[10]);
	out.nums[i++] = sql_to_ll(row[11]);
	out.nums[i++] = sql_to_ll(row[12]);
	out.nums[i++] = sql_to_ll(row[13]);
	out.nums[i++] = sql_to_ll(row[14]);
	out.nums[i++] = sql_to_ll(row[15]);
	out.nums[i++] = sql_to_ll(row[16]);
	out.authcode = row[17] ? row[17] : "";
	out.nums[i++] = sql_to_ll(row[18]); /* wimpy */
	out.nums[i++] = sql_to_ll(row[19]);
	out.nums[i++] = sql_to_ll(row[20]);
	out.nums[i++] = sql_to_ll(row[21]);
	out.nums[i++] = sql_to_ll(row[22]);
	out.nums[i++] = sql_to_ll(row[23]);
	out.nums[i++] = sql_to_ll(row[24]);
	out.nums[i++] = sql_to_ll(row[25]);
	out.nums[i++] = sql_to_ll(row[26]);
	out.nums[i++] = sql_to_ll(row[27]);
	out.nums[i++] = sql_to_ll(row[28]);
	for(int j = 0; j < MAX_SAVES; ++j) {
		out.nums[i++] = sql_to_ll(row[29 + j]);
	}
	out.nums[i++] = sql_to_ll(row[29 + MAX_SAVES]); /* combat_view */
	return true;
}

/** Snapshot character_stats (tutte le colonne numeriche del save). */
struct StatsSnap {
	std::array<long long, 47> nums{};

	[[nodiscard]] bool operator==(const StatsSnap& o) const {
		return nums == o.nums;
	}
};

[[nodiscard]] StatsSnap stats_from_st(const struct char_file_u& st) {
	StatsSnap s;
	std::size_t i = 0;
	s.nums[i++] = st.abilities.str;
	s.nums[i++] = st.abilities.str_add;
	s.nums[i++] = st.abilities.intel;
	s.nums[i++] = st.abilities.wis;
	s.nums[i++] = st.abilities.dex;
	s.nums[i++] = st.abilities.con;
	s.nums[i++] = st.abilities.chr;
	s.nums[i++] = st.abilities.extra;
	s.nums[i++] = st.abilities.extra2;
	s.nums[i++] = st.points.mana;
	s.nums[i++] = st.points.max_mana;
	s.nums[i++] = st.points.mana_gain;
	s.nums[i++] = st.points.hit;
	s.nums[i++] = st.points.max_hit;
	s.nums[i++] = st.points.hit_gain;
	s.nums[i++] = st.points.move;
	s.nums[i++] = st.points.max_move;
	s.nums[i++] = st.points.move_gain;
	s.nums[i++] = st.points.pRuneDei;
	s.nums[i++] = st.points.extra1;
	s.nums[i++] = st.points.extra2;
	s.nums[i++] = st.points.extra3;
	s.nums[i++] = st.points.armor;
	s.nums[i++] = st.points.gold;
	s.nums[i++] = st.points.bankgold;
	s.nums[i++] = st.points.exp;
	s.nums[i++] = st.points.true_exp;
	s.nums[i++] = st.points.extra_dual;
	s.nums[i++] = st.points.hitroll;
	s.nums[i++] = st.points.damroll;
	s.nums[i++] = st.points.libero;
	s.nums[i++] = st.edit_pool.edit_hp;
	s.nums[i++] = st.edit_pool.edit_mana;
	s.nums[i++] = st.edit_pool.edit_move;
	s.nums[i++] = st.edit_pool.edit_hp_regen;
	s.nums[i++] = st.edit_pool.edit_mana_regen;
	s.nums[i++] = st.edit_pool.edit_move_regen;
	s.nums[i++] = st.edit_pool.overedit_hp;
	s.nums[i++] = st.edit_pool.overedit_mana;
	s.nums[i++] = st.edit_pool.overedit_move;
	s.nums[i++] = st.edit_pool.overedit_hp_regen;
	s.nums[i++] = st.edit_pool.overedit_mana_regen;
	s.nums[i++] = st.edit_pool.overedit_move_regen;
	{
		const SpellfailSnap sf = lookup_spellfail(st.name, sizeof(st.name));
		s.nums[i++] = sf.edit;
		s.nums[i++] = sf.over;
		s.nums[i++] = sf.over_dispel;
	}
	s.nums[i++] = st.edit_pool.migrated;
	return s;
}

[[nodiscard]] bool stats_from_row(MYSQL_ROW row, StatsSnap& out) {
	if(row == nullptr) {
		return false;
	}
	out = StatsSnap{};
	for(std::size_t i = 0; i < out.nums.size(); ++i) {
		out.nums[i] = sql_to_ll(row[i]);
	}
	return true;
}

using SkillVal = std::tuple<int, int, int, int>; /* learned, flags, special, nummem */
using AffectVal = std::tuple<int, int, int, int, int>; /* type, dur, mod, loc, bit */

void body_delete_ids(DB* db, const std::string& del_prefix, const std::vector<std::string>& ids) {
	for(std::size_t off = 0; off < ids.size(); off += kBodyBatch) {
		const std::size_t end = std::min(off + kBodyBatch, ids.size());
		std::string sql = del_prefix;
		for(std::size_t i = off; i < end; ++i) {
			if(i > off) {
				sql.push_back(',');
			}
			sql += ids[i];
		}
		sql.push_back(')');
		db->execute(sql.c_str());
	}
}

void body_exec_value_batches(DB* db, const std::string& prefix, const std::string& suffix,
							 const std::vector<std::string>& rows) {
	for(std::size_t off = 0; off < rows.size(); off += kBodyBatch) {
		const std::size_t end = std::min(off + kBodyBatch, rows.size());
		std::string sql = prefix;
		for(std::size_t i = off; i < end; ++i) {
			if(i > off) {
				sql.push_back(',');
			}
			sql += rows[i];
		}
		sql += suffix;
		db->execute(sql.c_str());
	}
}

[[nodiscard]] std::string core_row_sql(const std::string& toon_id, const struct char_file_u& st) {
	const int wimpy = std::atoi(st.WimpyLevel);
	std::ostringstream core;
	core << "INSERT INTO character_core (toon_id, description, class_primary, sex, race, "
			"birth, played, last_logon, weight, height, hometown, "
			"talks_0, talks_1, talks_2, speaks, user_flags, extra_flags, age_modifier, "
			"authcode, wimpy_level, load_room, start_room, spells_to_learn, alignment, act, "
			"affected_by, affected_by2, condition_drunk, condition_full, condition_thirst, "
			"save_throw_0, save_throw_1, save_throw_2, save_throw_3, save_throw_4, "
			"save_throw_5, save_throw_6, save_throw_7, combat_view) VALUES ("
		 << toon_id << ','
		 << db_sql_literal(st.description, true) << ','
		 << st.iClass << ',' << static_cast<int>(st.sex) << ',' << st.race << ','
		 << st.birth << ',' << st.played << ',' << st.last_logon << ','
		 << st.weight << ',' << st.height << ',' << st.hometown << ','
		 << (st.talks[0] ? 1 : 0) << ',' << (st.talks[1] ? 1 : 0) << ','
		 << (st.talks[2] ? 1 : 0) << ',' << st.speaks << ',' << st.user_flags << ','
		 << st.extra_flags << ',' << st.agemod << ','
		 << db_sql_literal(st.authcode, false) << ',' << wimpy << ',' << decode_sh_room(st.load_room) << ','
		 << st.startroom << ',' << static_cast<int>(st.spells_to_learn) << ','
		 << st.alignment << ',' << st.act << ',' << st.affected_by << ','
		 << st.affected_by2 << ',' << st.conditions[0] << ',' << st.conditions[1] << ','
		 << st.conditions[2];
	for(int i = 0; i < MAX_SAVES; ++i) {
		core << ',' << st.apply_saving_throw[i];
	}
	core << ',' << st.combat_view;
	core << ") ON DUPLICATE KEY UPDATE "
			"description=VALUES(description), class_primary=VALUES(class_primary), "
			"sex=VALUES(sex), race=VALUES(race), birth=VALUES(birth), played=VALUES(played), "
			"last_logon=VALUES(last_logon), weight=VALUES(weight), height=VALUES(height), "
			"hometown=VALUES(hometown), talks_0=VALUES(talks_0), talks_1=VALUES(talks_1), "
			"talks_2=VALUES(talks_2), speaks=VALUES(speaks), user_flags=VALUES(user_flags), "
			"extra_flags=VALUES(extra_flags), age_modifier=VALUES(age_modifier), "
			"authcode=VALUES(authcode), wimpy_level=VALUES(wimpy_level), "
			"load_room=VALUES(load_room), start_room=VALUES(start_room), "
			"spells_to_learn=VALUES(spells_to_learn), alignment=VALUES(alignment), "
			"act=VALUES(act), affected_by=VALUES(affected_by), "
			"affected_by2=VALUES(affected_by2), condition_drunk=VALUES(condition_drunk), "
			"condition_full=VALUES(condition_full), condition_thirst=VALUES(condition_thirst), "
			"save_throw_0=VALUES(save_throw_0), save_throw_1=VALUES(save_throw_1), "
			"save_throw_2=VALUES(save_throw_2), save_throw_3=VALUES(save_throw_3), "
			"save_throw_4=VALUES(save_throw_4), save_throw_5=VALUES(save_throw_5), "
			"save_throw_6=VALUES(save_throw_6), save_throw_7=VALUES(save_throw_7), "
			"combat_view=VALUES(combat_view)";
	return core.str();
}

void insert_core_row(DB* db, const std::string& toon_id, const struct char_file_u& st) {
	db->execute(core_row_sql(toon_id, st).c_str());
}

[[nodiscard]] std::string stats_row_sql(const std::string& toon_id, const struct char_file_u& st) {
	std::ostringstream stats;
	stats << "INSERT INTO character_stats (toon_id, str, str_add, intel, wis, dex, con, chr, "
			 "extra, extra2, mana, max_mana, mana_gain, hit, max_hit, hit_gain, move, "
			 "max_move, move_gain, p_rune_dei, points_extra1, points_extra2, points_extra3, "
			 "armor, gold, bank_gold, exp, true_exp, extra_dual, hitroll, damroll, libero, "
			 "edit_hp, edit_mana, edit_move, edit_hp_regen, edit_mana_regen, edit_move_regen, "
			 "overedit_hp, overedit_mana, overedit_move, overedit_hp_regen, "
			 "overedit_mana_regen, overedit_move_regen, edit_spellfail, "
			 "overedit_spellfail, overedit_dispel_bonus, edit_pool_migrated) "
			 "VALUES ("
		  << toon_id << ',' << static_cast<int>(st.abilities.str) << ','
		  << static_cast<int>(st.abilities.str_add) << ','
		  << static_cast<int>(st.abilities.intel) << ','
		  << static_cast<int>(st.abilities.wis) << ','
		  << static_cast<int>(st.abilities.dex) << ','
		  << static_cast<int>(st.abilities.con) << ','
		  << static_cast<int>(st.abilities.chr) << ','
		  << static_cast<int>(st.abilities.extra) << ','
		  << static_cast<int>(st.abilities.extra2) << ','
		  << st.points.mana << ',' << st.points.max_mana << ','
		  << static_cast<int>(st.points.mana_gain) << ',' << st.points.hit << ','
		  << st.points.max_hit << ',' << static_cast<int>(st.points.hit_gain) << ','
		  << st.points.move << ',' << st.points.max_move << ','
		  << static_cast<int>(st.points.move_gain) << ',' << st.points.pRuneDei << ','
		  << st.points.extra1 << ',' << st.points.extra2 << ','
		  << static_cast<int>(st.points.extra3) << ',' << st.points.armor << ','
		  << st.points.gold << ',' << st.points.bankgold << ',' << st.points.exp << ','
		  << st.points.true_exp << ',' << st.points.extra_dual << ','
		  << static_cast<int>(st.points.hitroll) << ','
		  << static_cast<int>(st.points.damroll) << ','
		  << static_cast<int>(st.points.libero) << ','
		  << st.edit_pool.edit_hp << ',' << st.edit_pool.edit_mana << ','
		  << st.edit_pool.edit_move << ',' << st.edit_pool.edit_hp_regen << ','
		  << st.edit_pool.edit_mana_regen << ',' << st.edit_pool.edit_move_regen << ','
		  << st.edit_pool.overedit_hp << ',' << st.edit_pool.overedit_mana << ','
		  << st.edit_pool.overedit_move << ',' << st.edit_pool.overedit_hp_regen << ','
		  << st.edit_pool.overedit_mana_regen << ','
		  << st.edit_pool.overedit_move_regen << ','
		  << lookup_spellfail(st.name, sizeof(st.name)).edit << ','
		  << lookup_spellfail(st.name, sizeof(st.name)).over << ','
		  << lookup_spellfail(st.name, sizeof(st.name)).over_dispel << ','
		  << static_cast<int>(st.edit_pool.migrated)
		  << ") ON DUPLICATE KEY UPDATE "
			 "str=VALUES(str), str_add=VALUES(str_add), intel=VALUES(intel), wis=VALUES(wis), "
			 "dex=VALUES(dex), con=VALUES(con), chr=VALUES(chr), extra=VALUES(extra), "
			 "extra2=VALUES(extra2), mana=VALUES(mana), max_mana=VALUES(max_mana), "
			 "mana_gain=VALUES(mana_gain), hit=VALUES(hit), max_hit=VALUES(max_hit), "
			 "hit_gain=VALUES(hit_gain), move=VALUES(move), max_move=VALUES(max_move), "
			 "move_gain=VALUES(move_gain), p_rune_dei=VALUES(p_rune_dei), "
			 "points_extra1=VALUES(points_extra1), points_extra2=VALUES(points_extra2), "
			 "points_extra3=VALUES(points_extra3), armor=VALUES(armor), gold=VALUES(gold), "
			 "bank_gold=VALUES(bank_gold), exp=VALUES(exp), true_exp=VALUES(true_exp), "
			 "extra_dual=VALUES(extra_dual), hitroll=VALUES(hitroll), damroll=VALUES(damroll), "
			 "libero=VALUES(libero), edit_hp=VALUES(edit_hp), edit_mana=VALUES(edit_mana), "
			 "edit_move=VALUES(edit_move), edit_hp_regen=VALUES(edit_hp_regen), "
			 "edit_mana_regen=VALUES(edit_mana_regen), edit_move_regen=VALUES(edit_move_regen), "
			 "overedit_hp=VALUES(overedit_hp), overedit_mana=VALUES(overedit_mana), "
			 "overedit_move=VALUES(overedit_move), overedit_hp_regen=VALUES(overedit_hp_regen), "
			 "overedit_mana_regen=VALUES(overedit_mana_regen), "
			 "overedit_move_regen=VALUES(overedit_move_regen), "
			 "edit_spellfail=VALUES(edit_spellfail), "
			 "overedit_spellfail=VALUES(overedit_spellfail), "
			 "overedit_dispel_bonus=VALUES(overedit_dispel_bonus), "
			 "edit_pool_migrated=VALUES(edit_pool_migrated)";
	return stats.str();
}

void insert_stats_row(DB* db, const std::string& toon_id, const struct char_file_u& st) {
	db->execute(stats_row_sql(toon_id, st).c_str());
}

void db_write_character_snapshot_full_tx(DB* db, const std::string& toon_id,
										 const struct char_file_u& st) {
	db->execute(("DELETE FROM character_affects WHERE toon_id = " + toon_id).c_str());
	db->execute(("DELETE FROM character_skills WHERE toon_id = " + toon_id).c_str());
	db->execute(("DELETE FROM character_classes WHERE toon_id = " + toon_id).c_str());
	db->execute(("DELETE FROM character_stats WHERE toon_id = " + toon_id).c_str());
	db->execute(("DELETE FROM character_core WHERE toon_id = " + toon_id).c_str());
	insert_core_row(db, toon_id, st);
	insert_stats_row(db, toon_id, st);

	for(int i = 0; i < MAX_CLASS; ++i) {
		if(st.level[i] == 0) {
			continue;
		}
		std::ostringstream classes;
		classes << "INSERT INTO character_classes (toon_id, class_index, level) VALUES ("
				<< toon_id << ',' << i << ',' << static_cast<int>(st.level[i]) << ')';
		db->execute(classes.str().c_str());
	}

	for(int i = 0; i < MAX_SKILLS; ++i) {
		const char_skill_data& sk = st.skills[i];
		if(sk.learned == 0 && sk.flags == 0 && sk.special == 0 && sk.nummem == 0) {
			continue;
		}
		std::ostringstream skills;
		skills << "INSERT INTO character_skills "
				  "(toon_id, skill_id, learned, flags, special, nummem) VALUES ("
			   << toon_id << ',' << i << ',' << static_cast<int>(sk.learned) << ','
			   << static_cast<int>(sk.flags) << ',' << static_cast<int>(sk.special) << ','
			   << static_cast<int>(sk.nummem) << ')';
		db->execute(skills.str().c_str());
	}

	for(int i = 0; i < MAX_AFFECT; ++i) {
		const affected_type_u& af = st.affected[i];
		if(af.type == 0 || af.duration <= 0) {
			continue;
		}
		std::ostringstream affects;
		affects << "INSERT INTO character_affects "
				   "(toon_id, slot, type, duration, modifier, location, bitvector) VALUES ("
				<< toon_id << ',' << i << ',' << af.type << ',' << af.duration << ','
				<< af.modifier << ',' << af.location << ',' << af.bitvector << ')';
		db->execute(affects.str().c_str());
	}
}

[[nodiscard]] bool sync_core_incremental(DB* db, const std::string& toon_id,
										 const struct char_file_u& st, BodyDeltaCount& cnt) {
	const CoreSnap want = core_from_st(st);
	MYSQL_RES* res = nullptr;
	const std::string sql =
		"SELECT description, class_primary, sex, race, birth, played, last_logon, weight, "
		"height, hometown, talks_0, talks_1, talks_2, speaks, user_flags, extra_flags, "
		"age_modifier, authcode, wimpy_level, load_room, start_room, spells_to_learn, "
		"alignment, act, affected_by, affected_by2, condition_drunk, condition_full, "
		"condition_thirst, save_throw_0, save_throw_1, save_throw_2, save_throw_3, "
		"save_throw_4, save_throw_5, save_throw_6, save_throw_7, combat_view FROM character_core "
		"WHERE toon_id = " +
		toon_id + " LIMIT 1";
	if(!mysql_query_select_tx(db, sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	CoreSnap have;
	const bool have_row = (row != nullptr) && core_from_row(row, have);
	mysql_free_result(res);
	if(have_row && have == want) {
		++cnt.skipped;
		return true;
	}
	insert_core_row(db, toon_id, st);
	++cnt.upserted;
	return true;
}

[[nodiscard]] bool sync_stats_incremental(DB* db, const std::string& toon_id,
										  const struct char_file_u& st, BodyDeltaCount& cnt) {
	const StatsSnap want = stats_from_st(st);
	MYSQL_RES* res = nullptr;
	const std::string sql =
		"SELECT str, str_add, intel, wis, dex, con, `chr`, extra, extra2, mana, max_mana, "
		"mana_gain, hit, max_hit, hit_gain, move, max_move, move_gain, p_rune_dei, "
		"points_extra1, points_extra2, points_extra3, armor, gold, bank_gold, exp, true_exp, "
		"extra_dual, hitroll, damroll, libero, edit_hp, edit_mana, edit_move, edit_hp_regen, "
		"edit_mana_regen, edit_move_regen, overedit_hp, overedit_mana, overedit_move, "
		"overedit_hp_regen, overedit_mana_regen, overedit_move_regen, "
		"edit_spellfail, overedit_spellfail, overedit_dispel_bonus, edit_pool_migrated "
		"FROM character_stats WHERE toon_id = " +
		toon_id + " LIMIT 1";
	if(!mysql_query_select_tx(db, sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	StatsSnap have;
	const bool have_row = (row != nullptr) && stats_from_row(row, have);
	mysql_free_result(res);
	if(have_row && have == want) {
		++cnt.skipped;
		return true;
	}
	insert_stats_row(db, toon_id, st);
	++cnt.upserted;
	return true;
}

[[nodiscard]] bool sync_classes_incremental(DB* db, const std::string& toon_id,
											const struct char_file_u& st, BodyDeltaCount& cnt) {
	std::map<int, int> want;
	for(int i = 0; i < MAX_CLASS; ++i) {
		if(st.level[i] != 0) {
			want[i] = static_cast<int>(st.level[i]);
		}
	}
	std::map<int, int> have;
	MYSQL_RES* res = nullptr;
	const std::string sql =
		"SELECT class_index, level FROM character_classes WHERE toon_id = " + toon_id;
	if(!mysql_query_select_tx(db, sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row;
	while((row = mysql_fetch_row(res)) != nullptr) {
		const int idx = static_cast<int>(sql_to_ll(row[0], -1));
		const int lvl = static_cast<int>(sql_to_ll(row[1]));
		if(idx >= 0) {
			have[idx] = lvl;
		}
	}
	mysql_free_result(res);

	std::vector<std::string> dels;
	for(const auto& kv : have) {
		if(want.find(kv.first) == want.end()) {
			dels.push_back(std::to_string(kv.first));
		}
	}
	body_delete_ids(db,
					"DELETE FROM character_classes WHERE toon_id = " + toon_id +
						" AND class_index IN (",
					dels);
	cnt.deleted += static_cast<int>(dels.size());

	std::vector<std::string> rows;
	for(const auto& kv : want) {
		const auto it = have.find(kv.first);
		if(it != have.end() && it->second == kv.second) {
			++cnt.skipped;
			continue;
		}
		rows.push_back("(" + toon_id + "," + std::to_string(kv.first) + "," +
					   std::to_string(kv.second) + ")");
	}
	body_exec_value_batches(
		db, "INSERT INTO character_classes (toon_id, class_index, level) VALUES ",
		" ON DUPLICATE KEY UPDATE level = VALUES(level)", rows);
	cnt.upserted += static_cast<int>(rows.size());
	return true;
}

[[nodiscard]] bool sync_skills_incremental(DB* db, const std::string& toon_id,
										   const struct char_file_u& st, BodyDeltaCount& cnt) {
	std::map<int, SkillVal> want;
	for(int i = 0; i < MAX_SKILLS; ++i) {
		const char_skill_data& sk = st.skills[i];
		if(sk.learned == 0 && sk.flags == 0 && sk.special == 0 && sk.nummem == 0) {
			continue;
		}
		want[i] = SkillVal{static_cast<int>(sk.learned), static_cast<int>(sk.flags),
						   static_cast<int>(sk.special), static_cast<int>(sk.nummem)};
	}
	std::map<int, SkillVal> have;
	MYSQL_RES* res = nullptr;
	const std::string sql =
		"SELECT skill_id, learned, flags, special, nummem FROM character_skills WHERE toon_id = " +
		toon_id;
	if(!mysql_query_select_tx(db, sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row;
	while((row = mysql_fetch_row(res)) != nullptr) {
		const int id = static_cast<int>(sql_to_ll(row[0], -1));
		if(id >= 0) {
			have[id] = SkillVal{static_cast<int>(sql_to_ll(row[1])),
								static_cast<int>(sql_to_ll(row[2])),
								static_cast<int>(sql_to_ll(row[3])),
								static_cast<int>(sql_to_ll(row[4]))};
		}
	}
	mysql_free_result(res);

	std::vector<std::string> dels;
	for(const auto& kv : have) {
		if(want.find(kv.first) == want.end()) {
			dels.push_back(std::to_string(kv.first));
		}
	}
	body_delete_ids(
		db, "DELETE FROM character_skills WHERE toon_id = " + toon_id + " AND skill_id IN (",
		dels);
	cnt.deleted += static_cast<int>(dels.size());

	std::vector<std::string> rows;
	for(const auto& kv : want) {
		const auto it = have.find(kv.first);
		if(it != have.end() && it->second == kv.second) {
			++cnt.skipped;
			continue;
		}
		rows.push_back("(" + toon_id + "," + std::to_string(kv.first) + "," +
					   std::to_string(std::get<0>(kv.second)) + "," +
					   std::to_string(std::get<1>(kv.second)) + "," +
					   std::to_string(std::get<2>(kv.second)) + "," +
					   std::to_string(std::get<3>(kv.second)) + ")");
	}
	body_exec_value_batches(
		db,
		"INSERT INTO character_skills (toon_id, skill_id, learned, flags, special, nummem) VALUES ",
		" ON DUPLICATE KEY UPDATE learned=VALUES(learned), flags=VALUES(flags), "
		"special=VALUES(special), nummem=VALUES(nummem)",
		rows);
	cnt.upserted += static_cast<int>(rows.size());
	return true;
}

[[nodiscard]] bool sync_affects_incremental(DB* db, const std::string& toon_id,
											const struct char_file_u& st, BodyDeltaCount& cnt) {
	std::map<int, AffectVal> want;
	for(int i = 0; i < MAX_AFFECT; ++i) {
		const affected_type_u& af = st.affected[i];
		if(af.type == 0 || af.duration <= 0) {
			continue;
		}
		want[i] = AffectVal{af.type, af.duration, af.modifier, af.location, af.bitvector};
	}
	std::map<int, AffectVal> have;
	MYSQL_RES* res = nullptr;
	const std::string sql =
		"SELECT slot, type, duration, modifier, location, bitvector FROM character_affects "
		"WHERE toon_id = " +
		toon_id;
	if(!mysql_query_select_tx(db, sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row;
	while((row = mysql_fetch_row(res)) != nullptr) {
		const int slot = static_cast<int>(sql_to_ll(row[0], -1));
		if(slot >= 0) {
			have[slot] = AffectVal{static_cast<int>(sql_to_ll(row[1])),
								   static_cast<int>(sql_to_ll(row[2])),
								   static_cast<int>(sql_to_ll(row[3])),
								   static_cast<int>(sql_to_ll(row[4])),
								   static_cast<int>(sql_to_ll(row[5]))};
		}
	}
	mysql_free_result(res);

	std::vector<std::string> dels;
	for(const auto& kv : have) {
		if(want.find(kv.first) == want.end()) {
			dels.push_back(std::to_string(kv.first));
		}
	}
	body_delete_ids(db,
					"DELETE FROM character_affects WHERE toon_id = " + toon_id + " AND slot IN (",
					dels);
	cnt.deleted += static_cast<int>(dels.size());

	std::vector<std::string> rows;
	for(const auto& kv : want) {
		const auto it = have.find(kv.first);
		if(it != have.end() && it->second == kv.second) {
			++cnt.skipped;
			continue;
		}
		rows.push_back("(" + toon_id + "," + std::to_string(kv.first) + "," +
					   std::to_string(std::get<0>(kv.second)) + "," +
					   std::to_string(std::get<1>(kv.second)) + "," +
					   std::to_string(std::get<2>(kv.second)) + "," +
					   std::to_string(std::get<3>(kv.second)) + "," +
					   std::to_string(std::get<4>(kv.second)) + ")");
	}
	body_exec_value_batches(
		db,
		"INSERT INTO character_affects (toon_id, slot, type, duration, modifier, location, "
		"bitvector) VALUES ",
		" ON DUPLICATE KEY UPDATE type=VALUES(type), duration=VALUES(duration), "
		"modifier=VALUES(modifier), location=VALUES(location), bitvector=VALUES(bitvector)",
		rows);
	cnt.upserted += static_cast<int>(rows.size());
	return true;
}

} /* namespace */

void db_write_character_snapshot_tx(DB* db, const std::string& toon_id,
									const struct char_file_u& st) {
	BodyDeltaCount c_core;
	BodyDeltaCount c_stats;
	BodyDeltaCount c_cls;
	BodyDeltaCount c_sk;
	BodyDeltaCount c_af;

	const bool ok = sync_core_incremental(db, toon_id, st, c_core) &&
					sync_stats_incremental(db, toon_id, st, c_stats) &&
					sync_classes_incremental(db, toon_id, st, c_cls) &&
					sync_skills_incremental(db, toon_id, st, c_sk) &&
					sync_affects_incremental(db, toon_id, st, c_af);
	if(!ok) {
		mudlog(LOG_CHECK,
			   "db_write_character_snapshot_tx: toon_id %s incremental failed, full replace",
			   toon_id.c_str());
		db_write_character_snapshot_full_tx(db, toon_id, st);
		return;
	}
	mudlog(LOG_SAVE,
		   "db_write_character_snapshot_tx: toon_id %s core skip=%d ups=%d stats skip=%d ups=%d "
		   "class skip=%d ups=%d del=%d skill skip=%d ups=%d del=%d affect skip=%d ups=%d del=%d",
		   toon_id.c_str(), c_core.skipped, c_core.upserted, c_stats.skipped, c_stats.upserted,
		   c_cls.skipped, c_cls.upserted, c_cls.deleted, c_sk.skipped, c_sk.upserted, c_sk.deleted,
		   c_af.skipped, c_af.upserted, c_af.deleted);
}

/* --- Digest del body salvato (FNV-1a 64 bit) -------------------------------
 * Per ogni PG (chiave: nome minuscolo) ricordiamo il digest dei valori
 * scritti nell'ultimo commit riuscito di character_core/stats/classes/
 * skills/affects. Se al save successivo il digest e' uguale saltiamo SELECT
 * e scrittura di quella tabella; se e' diverso scriviamo subito (core/stats
 * senza SELECT: e' un upsert). Prima save della sessione: percorso completo.
 * Chiunque scriva queste tabelle fuori da qui deve invalidare la cache. */
namespace {

struct BodyDigests {
	std::uint64_t core = 0;
	std::uint64_t stats = 0;
	std::uint64_t classes = 0;
	std::uint64_t skills = 0;
	std::uint64_t affects = 0;
};

/* migrated_at/schema_version sono transient in ODB (sempre vuoti nella riga
 * letta): ricordiamo i toon gia' marcati da questo processo per non rifare
 * UPDATE toon a ogni save. Svuotato con body_digest_invalidate_all. */
std::unordered_set<unsigned long long>& marked_migrated_toons() {
	static std::unordered_set<unsigned long long> marked;
	return marked;
}

std::unordered_map<std::string, BodyDigests>& body_digest_cache() {
	static std::unordered_map<std::string, BodyDigests> cache;
	return cache;
}

[[nodiscard]] std::string body_digest_key(std::string_view name) {
	std::string key(name);
	for(char& c : key) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return key;
}

[[nodiscard]] std::uint64_t fnv1a64(std::string_view text) {
	std::uint64_t hash = 14695981039346656037ULL;
	for(const char c : text) {
		hash ^= static_cast<unsigned char>(c);
		hash *= 1099511628211ULL;
	}
	return hash;
}

void digest_append(std::string& text, long long value, char sep) {
	text += std::to_string(value);
	text.push_back(sep);
}

/* Stessi filtri di sync_*_incremental: righe vuote non contano. */
[[nodiscard]] BodyDigests body_digests_from_st(const std::string& toon_id,
											   const struct char_file_u& st) {
	BodyDigests out;
	out.core = fnv1a64(core_row_sql(toon_id, st));
	out.stats = fnv1a64(stats_row_sql(toon_id, st));
	std::string text;
	for(int i = 0; i < MAX_CLASS; ++i) {
		if(st.level[i] != 0) {
			digest_append(text, i, ':');
			digest_append(text, st.level[i], ';');
		}
	}
	out.classes = fnv1a64(text);
	text.clear();
	for(int i = 0; i < MAX_SKILLS; ++i) {
		const char_skill_data& sk = st.skills[i];
		if(sk.learned == 0 && sk.flags == 0 && sk.special == 0 && sk.nummem == 0) {
			continue;
		}
		digest_append(text, i, ':');
		digest_append(text, sk.learned, ',');
		digest_append(text, sk.flags, ',');
		digest_append(text, sk.special, ',');
		digest_append(text, sk.nummem, ';');
	}
	out.skills = fnv1a64(text);
	text.clear();
	for(int i = 0; i < MAX_AFFECT; ++i) {
		const affected_type_u& af = st.affected[i];
		if(af.type == 0 || af.duration <= 0) {
			continue;
		}
		digest_append(text, i, ':');
		digest_append(text, af.type, ',');
		digest_append(text, af.duration, ',');
		digest_append(text, af.modifier, ',');
		digest_append(text, af.location, ',');
		digest_append(text, af.bitvector, ';');
	}
	out.affects = fnv1a64(text);
	return out;
}

/* Scrive il body usando i digest dell'ultimo commit (last == nullptr: percorso
 * completo). Ritorna i digest da salvare in cache DOPO il commit. */
BodyDigests db_write_character_snapshot_cached_tx(DB* db, const std::string& toon_id,
												  const struct char_file_u& st,
												  const BodyDigests* last) {
	const BodyDigests now = body_digests_from_st(toon_id, st);
	if(last == nullptr) {
		db_write_character_snapshot_tx(db, toon_id, st);
		return now;
	}
	const bool core_changed = now.core != last->core;
	const bool stats_changed = now.stats != last->stats;
	const bool classes_changed = now.classes != last->classes;
	const bool skills_changed = now.skills != last->skills;
	const bool affects_changed = now.affects != last->affects;
	if(core_changed) {
		insert_core_row(db, toon_id, st);
	}
	if(stats_changed) {
		insert_stats_row(db, toon_id, st);
	}
	BodyDeltaCount c_cls;
	BodyDeltaCount c_sk;
	BodyDeltaCount c_af;
	const bool ok = (!classes_changed || sync_classes_incremental(db, toon_id, st, c_cls)) &&
					(!skills_changed || sync_skills_incremental(db, toon_id, st, c_sk)) &&
					(!affects_changed || sync_affects_incremental(db, toon_id, st, c_af));
	if(!ok) {
		mudlog(LOG_CHECK,
			   "db_write_character_snapshot_cached_tx: toon_id %s incremental failed, full replace",
			   toon_id.c_str());
		db_write_character_snapshot_full_tx(db, toon_id, st);
		return now;
	}
	mudlog(LOG_SAVE,
		   "db_write_character_snapshot_cached_tx: toon_id %s core=%d stats=%d classes=%d "
		   "skills=%d affects=%d",
		   toon_id.c_str(), static_cast<int>(core_changed), static_cast<int>(stats_changed),
		   static_cast<int>(classes_changed), static_cast<int>(skills_changed),
		   static_cast<int>(affects_changed));
	return now;
}

} // namespace

void body_digest_invalidate(const std::string& name) {
	body_digest_cache().erase(body_digest_key(name));
}

void resist_edit_mark_persisted(const char* name, int slot, int edit, int over) {
	if(name == nullptr || *name == '\0' || slot < 0 || slot >= kMaxResistTypes) {
		return;
	}
	const auto it = g_resist_edit_persisted.find(resist_persist_key(name));
	if(it == g_resist_edit_persisted.end()) {
		return; /* load fallito: resta senza snapshot, il save continua a non scrivere */
	}
	it->second.edit[static_cast<std::size_t>(slot)] = static_cast<sh_int>(edit);
	it->second.over[static_cast<std::size_t>(slot)] = static_cast<sh_int>(over);
}

void resist_edit_persisted_store(const char* name,
								 const std::vector<std::array<int, 3>>& rows) {
	if(name == nullptr || *name == '\0') {
		return;
	}
	ResistEditSnap snap;
	for(const auto& r : rows) {
		const unsigned bit = static_cast<unsigned>(r[0]);
		if(bit == 0u || (bit & (bit - 1u)) != 0u) {
			continue;
		}
		std::size_t slot = 0;
		for(unsigned b = bit; b > 1u; b >>= 1) {
			++slot;
		}
		if(slot >= snap.edit.size()) {
			continue;
		}
		snap.edit[slot] = static_cast<sh_int>(r[1]);
		snap.over[slot] = static_cast<sh_int>(r[2]);
	}
	g_resist_edit_persisted[resist_persist_key(name)] = snap;
}

void body_digest_invalidate_all() {
	body_digest_cache().clear();
	marked_migrated_toons().clear();
}

/* La password non si scrive qui: solo toon_set_password / account_set_password
 * (password.hpp). st.pwd e' il campo da 11 byte del .dat e troncherebbe l'hash. */
void db_update_toon_registry_tx(DB* db, const std::string& toon_id, struct char_data* ch,
								const struct char_file_u& st) {
	const int level = static_cast<int>(st.level[BestClassIND(ch)]);
	const char* title = st.title[0] ? st.title : "";
	const char* host = (ch->desc && ch->desc->host[0]) ? ch->desc->host : "";
	std::ostringstream sql;
	sql << "UPDATE toon SET title="
		<< db_sql_literal(title, false) << ",level=" << level << ",lastlogin=NOW(),lasthost="
		<< db_sql_literal(host, false) << " WHERE id=" << toon_id;
	db->execute(sql.str().c_str());
}

namespace {

constexpr int kInventoryInsertBatch = 50;

std::string inventory_insert_values(const std::string& toon_id, int list_index,
									  const obj_file_elem& o, bool soft_delete,
									  bool parent_supported, int parent_list_index,
									  unsigned long long parent_id,
									  unsigned long long instance_id,
									  int wear_flags) {
	std::ostringstream row;
	row << '(' << toon_id << ',' << list_index << ',' << o.item_number << ',' << o.value[0] << ','
		<< o.value[1] << ',' << o.value[2] << ',' << o.value[3] << ',' << o.extra_flags << ','
		<< o.extra_flags2 << ',' << o.weight << ',' << o.timer << ',' << o.bitvector << ','
		<< db_sql_literal(o.name, false) << ',' << db_sql_literal(o.sd, false) << ','
		<< db_sql_literal(o.desc, false) << ',' << static_cast<int>(o.wearpos) << ','
		<< static_cast<int>(o.depth);
	if(parent_supported) {
		(void)parent_list_index;
		if(parent_id > 0) {
			row << ',' << parent_id;
		}
		else {
			/* Parent non ancora noto: NULL; parent da flat/depth dopo assign ids. */
			row << ",NULL";
		}
	}
	if(instance_id > 0) {
		row << ',' << instance_id;
	}
	else {
		row << ",NULL";
	}
	/* -1 = wear flags del prototipo. */
	row << ',' << wear_flags;
	if(soft_delete) {
		row << ",0,NULL,NULL";
	}
	row << ')';
	return row.str();
}

const char* inventory_insert_columns(bool soft_delete, bool parent_supported) {
	if(parent_supported && soft_delete) {
		return "INSERT INTO character_inventory (toon_id, list_index, item_number, value0, "
			   "value1, value2, value3, extra_flags, extra_flags2, weight, timer, bitvector, "
			   "obj_name, short_desc, description, wear_pos, depth, parent_inventory_id, "
			   "instance_id, wear_flags, deleted, deleted_on, deleted_for) VALUES ";
	}
	if(parent_supported) {
		return "INSERT INTO character_inventory (toon_id, list_index, item_number, value0, "
			   "value1, value2, value3, extra_flags, extra_flags2, weight, timer, bitvector, "
			   "obj_name, short_desc, description, wear_pos, depth, parent_inventory_id, "
			   "instance_id, wear_flags) VALUES ";
	}
	if(soft_delete) {
		return "INSERT INTO character_inventory (toon_id, list_index, item_number, value0, "
			   "value1, value2, value3, extra_flags, extra_flags2, weight, timer, bitvector, "
			   "obj_name, short_desc, description, wear_pos, depth, instance_id, wear_flags, "
			   "deleted, deleted_on, deleted_for) VALUES ";
	}
	return "INSERT INTO character_inventory (toon_id, list_index, item_number, value0, "
		   "value1, value2, value3, extra_flags, extra_flags2, weight, timer, bitvector, "
		   "obj_name, short_desc, description, wear_pos, depth, instance_id, wear_flags) VALUES ";
}

void execute_values_batch(DB* db, const char* prefix, const std::vector<std::string>& rows,
						  int batch_size) {
	if(rows.empty()) {
		return;
	}
	for(size_t off = 0; off < rows.size(); off += static_cast<size_t>(batch_size)) {
		std::ostringstream sql;
		sql << prefix << rows[off];
		const size_t end = std::min(off + static_cast<size_t>(batch_size), rows.size());
		for(size_t i = off + 1; i < end; ++i) {
			sql << ',' << rows[i];
		}
		db->execute(sql.str().c_str());
	}
}

void execute_union_batch(DB* db, const char* prefix, const std::vector<std::string>& parts,
						 int batch_size) {
	if(parts.empty()) {
		return;
	}
	for(size_t off = 0; off < parts.size(); off += static_cast<size_t>(batch_size)) {
		std::ostringstream sql;
		sql << prefix << parts[off];
		const size_t end = std::min(off + static_cast<size_t>(batch_size), parts.size());
		for(size_t i = off + 1; i < end; ++i) {
			sql << " UNION ALL " << parts[i];
		}
		db->execute(sql.str().c_str());
	}
}

const char* inventory_affect_insert_select_prefix() {
	return "INSERT INTO character_inventory_affect (inventory_id, affect_slot, location, "
		   "modifier) ";
}

std::string inventory_affect_select_row(const std::string& toon_id, int list_index,
										int affect_slot, int location, int modifier,
										bool soft_delete_supported) {
	std::ostringstream row;
	row << "SELECT ci.id, " << affect_slot << ", " << location << ", " << modifier
		<< " FROM character_inventory ci WHERE ci.toon_id = " << toon_id
		<< " AND ci.list_index = " << list_index;
	if(soft_delete_supported) {
		row << " AND (ci.deleted = 0 OR ci.deleted IS NULL)";
	}
	return row.str();
}

void insert_inventory_affects_batch_tx(DB* db, const std::string& toon_id, int object_count,
									   const struct obj_file_u& rent,
									   bool soft_delete_supported) {
	std::vector<std::string> select_rows;
	for(int i = 0; i < object_count; ++i) {
		for(int a = 0; a < MAX_OBJ_AFFECT; ++a) {
			const obj_affected_type& oa = rent.objects[i].affected[a];
			if(oa.location == 0 && oa.modifier == 0) {
				continue;
			}
			select_rows.push_back(inventory_affect_select_row(
				toon_id, i, a, static_cast<int>(oa.location), static_cast<int>(oa.modifier),
				soft_delete_supported));
		}
	}
	execute_union_batch(db, inventory_affect_insert_select_prefix(), select_rows,
						kInventoryInsertBatch);
}

bool inventory_parent_column_exists_tx(DB* db) {
	MYSQL_RES* cols_res = nullptr;
	const std::string cols_sql =
		"SELECT COUNT(*) FROM information_schema.COLUMNS "
		"WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'character_inventory' "
		"AND COLUMN_NAME = 'parent_inventory_id'";
	if(!mysql_query_select(db, cols_sql, cols_res) || !cols_res) {
		return false;
	}
	MYSQL_ROW cols_row = mysql_fetch_row(cols_res);
	const bool exists = cols_row && sql_to_ll(cols_row[0], 0) >= 1;
	mysql_free_result(cols_res);
	return exists;
}

bool inventory_parent_index_exists_tx(DB* db) {
	MYSQL_RES* idx_res = nullptr;
	const std::string idx_sql =
		"SELECT COUNT(*) FROM information_schema.STATISTICS "
		"WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'character_inventory' "
		"AND INDEX_NAME = 'idx_inventory_parent'";
	if(!mysql_query_select(db, idx_sql, idx_res) || !idx_res) {
		return false;
	}
	MYSQL_ROW idx_row = mysql_fetch_row(idx_res);
	const bool exists = idx_row && sql_to_ll(idx_row[0], 0) >= 1;
	mysql_free_result(idx_res);
	return exists;
}

bool mysql_execute_ddl_db(DB* db, const char* sql) {
	if(!db || !sql || !*sql) {
		return false;
	}
	if(odb::transaction::has_current()) {
		mudlog(LOG_SYSERR,
			   "mysql_execute_ddl_db: refused DDL inside open transaction: %s", sql);
		return false;
	}
	try {
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		db->execute(sql);
		t.commit();
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "mysql_execute_ddl_db: %s", e.what());
		return false;
	}
}

bool mysql_execute_sql_db(DB* db, const char* sql) {
	if(!db || !sql || !*sql) {
		return false;
	}
	try {
		if(odb::transaction::has_current()) {
			db->execute(sql);
			return true;
		}
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		db->execute(sql);
		t.commit();
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "mysql_execute_sql_db: %s", e.what());
		return false;
	}
}

bool inventory_parent_id_supported_tx(DB* db) {
	static int parent_col_cache = -1;
	if(parent_col_cache == 1) {
		return true;
	}
	if(!db) {
		return false;
	}

	if(inventory_parent_column_exists_tx(db)) {
		if(!inventory_parent_index_exists_tx(db) && !odb::transaction::has_current()) {
			mudlog(LOG_SAVE,
				   "inventory_parent_id_supported_tx: adding idx_inventory_parent index");
			mysql_execute_ddl_db(db, "ALTER TABLE character_inventory "
									   "ADD INDEX idx_inventory_parent (parent_inventory_id)");
		}
		parent_col_cache = 1;
		return true;
	}

	if(odb::transaction::has_current()) {
		return false;
	}

	mudlog(LOG_SAVE, "inventory_parent_id_supported_tx: adding parent_inventory_id column");
	if(!mysql_execute_ddl_db(db,
							 "ALTER TABLE character_inventory "
							 "ADD COLUMN parent_inventory_id BIGINT UNSIGNED NULL DEFAULT NULL "
							 "COMMENT 'FK esplicita al contenitore padre; NULL = root (carry/equip)' "
							 "AFTER depth")) {
		return false;
	}
	if(!inventory_parent_column_exists_tx(db)) {
		mudlog(LOG_SYSERR,
			   "inventory_parent_id_supported_tx: parent_inventory_id column still missing");
		return false;
	}
	if(!inventory_parent_index_exists_tx(db)) {
		mudlog(LOG_SAVE,
			   "inventory_parent_id_supported_tx: adding idx_inventory_parent index");
		if(!mysql_execute_ddl_db(db, "ALTER TABLE character_inventory "
									   "ADD INDEX idx_inventory_parent (parent_inventory_id)")) {
			return false;
		}
	}
	parent_col_cache = 1;
	return true;
}

unsigned long long resolve_parent_id_from_flat(int parent_list_index,
											   const std::vector<inventory_flat_item>& flat) {
	if(parent_list_index < 0) {
		return 0;
	}
	for(const inventory_flat_item& item : flat) {
		if(item.list_index == parent_list_index && item.db_inventory_id != 0) {
			return item.db_inventory_id;
		}
	}
	return 0;
}

/** SELECT separata: evita UPDATE/INSERT con subquery su character_inventory (MySQL 1093). */
unsigned long long lookup_parent_inventory_id_tx(DB* db, const std::string& toon_id,
												 int list_index, bool soft_delete_supported) {
	if(db == nullptr || list_index < 0 || toon_id.empty()) {
		return 0;
	}
	MYSQL_RES* res = nullptr;
	std::ostringstream sql;
	sql << "SELECT id FROM character_inventory WHERE toon_id=" << toon_id
		<< " AND list_index=" << list_index;
	if(soft_delete_supported) {
		sql << " AND (deleted=0 OR deleted IS NULL)";
	}
	sql << " LIMIT 1";
	if(!mysql_query_select_tx(db, sql.str(), res) || !res) {
		return 0;
	}
	unsigned long long id = 0;
	if(MYSQL_ROW row = mysql_fetch_row(res)) {
		id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
	}
	mysql_free_result(res);
	return id;
}

/** parent_id noto, altrimenti lookup, altrimenti NULL. Mai subquery. */
unsigned long long resolve_parent_inventory_id_tx(DB* db, const std::string& toon_id,
												  int parent_list_index,
												  unsigned long long parent_id,
												  bool soft_delete_supported) {
	if(parent_id > 0) {
		return parent_id;
	}
	if(parent_list_index < 0) {
		return 0;
	}
	return lookup_parent_inventory_id_tx(db, toon_id, parent_list_index, soft_delete_supported);
}

void backfill_inventory_parent_ids_for_toon_tx(DB* db, const std::string& toon_id,
											   bool soft_delete_supported);

/** Parent dal tree live (flat), non da prototipo/container check.
 *  known_parent/inserted_parent (opzionali, vanno passati insieme): ultimo parent
 *  noto nel DB per id (snapshot, aggiornato con quanto scritto dal primo passaggio
 *  di save) e parent scritto dall'INSERT per list_index (righe nuove, id non noto
 *  prima). Se il valore gia' nel DB e' uguale a quello finale non c'e' UPDATE.
 *  Senza i due puntatori scrive sempre (comportamento storico).
 *  Ritorna il numero di UPDATE eseguiti. */
int apply_inventory_parent_ids_from_flat_tx(
	DB* db, const std::string& toon_id, const std::vector<inventory_flat_item>& flat,
	bool soft_delete_supported,
	const std::unordered_map<unsigned long long, unsigned long long>* known_parent = nullptr,
	const std::unordered_map<int, unsigned long long>* inserted_parent = nullptr) {
	if(db == nullptr || toon_id.empty() || flat.empty()) {
		return 0;
	}
	int updates = 0;
	for(const inventory_flat_item& item : flat) {
		if(item.db_inventory_id == 0) {
			continue;
		}
		unsigned long long parent_id = 0;
		if(item.parent_list_index >= 0) {
			parent_id = resolve_parent_id_from_flat(item.parent_list_index, flat);
			if(parent_id == 0) {
				parent_id = lookup_parent_inventory_id_tx(
					db, toon_id, item.parent_list_index, soft_delete_supported);
			}
		}
		if(known_parent != nullptr && inserted_parent != nullptr) {
			const auto known = known_parent->find(item.db_inventory_id);
			if(known != known_parent->end()) {
				if(known->second == parent_id) {
					continue; /* il DB ha gia' questo parent */
				}
			}
			else {
				const auto ins = inserted_parent->find(item.list_index);
				if(ins != inserted_parent->end() && ins->second == parent_id) {
					continue; /* l'INSERT ha gia' scritto questo parent */
				}
			}
		}
		std::ostringstream upd;
		if(parent_id > 0) {
			upd << "UPDATE character_inventory SET parent_inventory_id=" << parent_id
				<< " WHERE id=" << item.db_inventory_id << " AND toon_id=" << toon_id;
		}
		else {
			upd << "UPDATE character_inventory SET parent_inventory_id=NULL WHERE id="
				<< item.db_inventory_id << " AND toon_id=" << toon_id;
		}
		mysql_execute_sql_db(db, upd.str().c_str());
		++updates;
	}
	return updates;
}

/** Voce del flat per list_index (nullptr se assente o flat nullo). */
const inventory_flat_item* flat_item_at(const std::vector<inventory_flat_item>* flat,
									 int list_index) {
	if(!flat || list_index < 0) {
		return nullptr;
	}
	for(const inventory_flat_item& item : *flat) {
		if(item.list_index == list_index) {
			return &item;
		}
	}
	return nullptr;
}

void save_rent_mysql_tx(DB* db, const std::string& toon_id, const struct obj_file_u& rent,
						const std::vector<inventory_flat_item>* flat = nullptr) {
	static int soft_delete_cols = -1;
	if(soft_delete_cols < 0) {
		MYSQL_RES* cols_res = nullptr;
		const std::string cols_sql =
			"SELECT COUNT(*) FROM information_schema.COLUMNS "
			"WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'character_inventory' "
			"AND COLUMN_NAME IN ('deleted','deleted_on','deleted_for')";
		if(mysql_query_select(db, cols_sql, cols_res) && cols_res) {
			MYSQL_ROW cols_row = mysql_fetch_row(cols_res);
			soft_delete_cols = static_cast<int>(cols_row ? sql_to_ll(cols_row[0], 0) : 0);
			mysql_free_result(cols_res);
		}
		else {
			soft_delete_cols = 0;
		}
	}
	const bool soft_delete_supported = (soft_delete_cols >= 3);
	const bool parent_supported = inventory_parent_id_supported_tx(db);
	const int object_count = std::clamp(rent.number, 0, static_cast<int>(MAX_OBJ_SAVE));
	/* Rent vuoto (zero_rent/morte): non cancellare il simbolo del clan ancora
	 * sul PG. Un rent pieno lo riscrive comunque sotto. */
	const bool keep_clan_symbol = (object_count == 0);
	const int clan_wear_pos = static_cast<int>(WEAR_CLAN_SYMBOL) + 1;
	const std::string clan_keep_sql =
		keep_clan_symbol
			? (" AND wear_pos <> " + std::to_string(clan_wear_pos))
			: std::string();

	if(soft_delete_supported) {
		db->execute(("DELETE cia FROM character_inventory_affect cia "
					 "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
					 "WHERE ci.toon_id = " +
					 toon_id + " AND (ci.deleted = 0 OR ci.deleted IS NULL)" +
					 clan_keep_sql)
						.c_str());
		db->execute(("DELETE FROM character_inventory WHERE toon_id = " + toon_id +
					 " AND (deleted = 0 OR deleted IS NULL)" + clan_keep_sql)
						.c_str());
	}
	else {
		db->execute(("DELETE cia FROM character_inventory_affect cia "
					 "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
					 "WHERE ci.toon_id = " +
					 toon_id + clan_keep_sql)
						.c_str());
		db->execute(("DELETE FROM character_inventory WHERE toon_id = " + toon_id +
					 clan_keep_sql)
						.c_str());
	}
	db->execute(("DELETE FROM character_rent WHERE toon_id = " + toon_id).c_str());
	std::ostringstream rent_sql;
	rent_sql << "INSERT INTO character_rent (toon_id, gold_left, total_cost, last_update, "
				"minimum_stay, object_count) VALUES ("
			 << toon_id << ',' << rent.gold_left << ',' << rent.total_cost << ','
			 << rent.last_update << ',' << rent.minimum_stay << ',' << object_count << ')';
	db->execute(rent_sql.str().c_str());

	if(object_count > 0) {
		std::vector<std::string> inventory_rows;
		inventory_rows.reserve(static_cast<size_t>(object_count));
		int cur_depth = 0;
		int parent_at_depth[64] {};
		for(int i = 0; i < 64; ++i) {
			parent_at_depth[i] = -1;
		}
	for(int i = 0; i < object_count; ++i) {
			obj_file_elem o = rent.objects[i];
			const inventory_flat_item* const fitem = flat_item_at(flat, i);
			unsigned long long iid = fitem ? fitem->db_instance_id : 0;
			const int wear_flags = fitem ? fitem->wear_flags : -1;
			{
				unsigned vnum = o.item_number;
				object_instance_normalize_stored(&vnum, &iid);
				o.item_number = static_cast<int>(vnum);
			}
			if(o.depth > cur_depth) {
				if(cur_depth < 64) {
					parent_at_depth[cur_depth] = i - 1;
				}
				cur_depth = o.depth;
			}
			else if(o.depth < cur_depth) {
				cur_depth = o.depth;
			}
			int parent_list_index = -1;
			if(cur_depth > 0 && cur_depth <= 64) {
				parent_list_index = parent_at_depth[cur_depth - 1];
			}
			inventory_rows.push_back(inventory_insert_values(
				toon_id, i, o, soft_delete_supported, parent_supported, parent_list_index, 0,
				iid, wear_flags));
		}
		execute_values_batch(db, inventory_insert_columns(soft_delete_supported, parent_supported),
							 inventory_rows, kInventoryInsertBatch);

		insert_inventory_affects_batch_tx(db, toon_id, object_count, rent,
										  soft_delete_supported);
	}
	/* Full replace: parent da depth (senza check prototipo/container). */
	if(parent_supported) {
		backfill_inventory_parent_ids_for_toon_tx(db, toon_id, soft_delete_supported);
	}
}

/** Repair legacy: ricostruisce parent da depth. Non usa prototipo/container (edit objects). */
void backfill_inventory_parent_ids_for_toon_tx(DB* db, const std::string& toon_id,
											   bool soft_delete_supported) {
	MYSQL_RES* res = nullptr;
	std::ostringstream sql;
	sql << "SELECT id, list_index, depth FROM character_inventory WHERE toon_id = " << toon_id;
	if(soft_delete_supported) {
		sql << " AND (deleted = 0 OR deleted IS NULL)";
	}
	sql << " ORDER BY list_index";
	if(!mysql_query_select_tx(db, sql.str(), res) || !res) {
		return;
	}

	struct row_meta {
		unsigned long long id;
		int list_index;
		int depth;
	};
	std::vector<row_meta> rows;
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		row_meta meta {};
		meta.id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
		meta.list_index = static_cast<int>(sql_to_ll(row[1], -1));
		meta.depth = static_cast<int>(sql_to_ll(row[2], 0));
		if(meta.id > 0 && meta.list_index >= 0) {
			rows.push_back(meta);
		}
	}
	mysql_free_result(res);

	if(rows.empty()) {
		return;
	}

	int cur_depth = 0;
	unsigned long long in_obj[64] {};
	unsigned long long last_id = 0;
	for(int i = 0; i < 64; ++i) {
		in_obj[i] = 0;
	}

	for(const row_meta& meta : rows) {
		int depth = meta.depth;
		if(depth > 60) {
			depth = 0;
		}
		if(depth > cur_depth) {
			if(last_id != 0 && cur_depth < 64) {
				in_obj[cur_depth] = last_id;
			}
			cur_depth = depth;
		}
		else if(depth < cur_depth) {
			cur_depth = depth;
		}

		unsigned long long parent_id = 0;
		if(cur_depth > 0 && cur_depth <= 64) {
			parent_id = in_obj[cur_depth - 1];
		}

		std::ostringstream upd;
		if(parent_id > 0) {
			upd << "UPDATE character_inventory SET parent_inventory_id=" << parent_id
				<< " WHERE id=" << meta.id << " AND toon_id=" << toon_id;
		}
		else {
			upd << "UPDATE character_inventory SET parent_inventory_id=NULL WHERE id=" << meta.id
				<< " AND toon_id=" << toon_id;
		}
		mysql_execute_sql_db(db, upd.str().c_str());

		last_id = meta.id;
	}
}

bool inventory_soft_delete_supported_tx(DB* db) {
	static int soft_delete_cols = -1;
	if(soft_delete_cols < 0) {
		MYSQL_RES* cols_res = nullptr;
		const std::string cols_sql =
			"SELECT COUNT(*) FROM information_schema.COLUMNS "
			"WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'character_inventory' "
			"AND COLUMN_NAME IN ('deleted','deleted_on','deleted_for')";
		if(mysql_query_select(db, cols_sql, cols_res) && cols_res) {
			MYSQL_ROW cols_row = mysql_fetch_row(cols_res);
			soft_delete_cols = static_cast<int>(cols_row ? sql_to_ll(cols_row[0], 0) : 0);
			mysql_free_result(cols_res);
		}
		else {
			soft_delete_cols = 0;
		}
	}
	return soft_delete_cols >= 3;
}

bool obj_file_elem_snapshot_equal(const obj_file_elem& a, const obj_file_elem& b) {
	if(a.item_number != b.item_number) {
		return false;
	}
	for(int i = 0; i < 4; ++i) {
		if(a.value[i] != b.value[i]) {
			return false;
		}
	}
	if(a.extra_flags != b.extra_flags || a.extra_flags2 != b.extra_flags2 ||
	   a.weight != b.weight || a.timer != b.timer || a.bitvector != b.bitvector ||
	   a.wearpos != b.wearpos || a.depth != b.depth) {
		return false;
	}
	if(std::strcmp(a.name, b.name) != 0 || std::strcmp(a.sd, b.sd) != 0 ||
	   std::strcmp(a.desc, b.desc) != 0) {
		return false;
	}
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(a.affected[i].location != b.affected[i].location ||
		   a.affected[i].modifier != b.affected[i].modifier) {
			return false;
		}
	}
	return true;
}

void elem_from_db_inventory_row(const MYSQL_ROW row, obj_file_elem& o) {
	o = obj_file_elem {};
	o.item_number = static_cast<int>(sql_to_ll(row[2]));
	o.value[0] = static_cast<int>(sql_to_ll(row[3]));
	o.value[1] = static_cast<int>(sql_to_ll(row[4]));
	o.value[2] = static_cast<int>(sql_to_ll(row[5]));
	o.value[3] = static_cast<int>(sql_to_ll(row[6]));
	o.extra_flags = static_cast<int>(sql_to_ll(row[7]));
	o.extra_flags2 = static_cast<int>(sql_to_ll(row[8]));
	o.weight = static_cast<int>(sql_to_ll(row[9]));
	o.timer = static_cast<int>(sql_to_ll(row[10]));
	o.bitvector = static_cast<unsigned int>(sql_to_ll(row[11]));
	std::snprintf(o.name, sizeof(o.name), "%s", row[12] ? row[12] : "");
	std::snprintf(o.sd, sizeof(o.sd), "%s", row[13] ? row[13] : "");
	std::snprintf(o.desc, sizeof(o.desc), "%s", row[14] ? row[14] : "");
	o.wearpos = static_cast<ubyte>(sql_to_ll(row[15]));
	o.depth = static_cast<ubyte>(sql_to_ll(row[16]));
}

std::string sql_id_in_list(const std::vector<unsigned long long>& ids) {
	std::ostringstream sql;
	for(size_t i = 0; i < ids.size(); ++i) {
		if(i) {
			sql << ',';
		}
		sql << ids[i];
	}
	return sql.str();
}

void delete_inventory_ids_tx(DB* db, const std::string& toon_id,
							 const std::vector<unsigned long long>& ids) {
	if(ids.empty()) {
		return;
	}
	const std::string id_list = sql_id_in_list(ids);
	db->execute(("DELETE cia FROM character_inventory_affect cia "
				 "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
				 "WHERE ci.toon_id = " +
				 toon_id + " AND ci.id IN (" + id_list + ")")
					.c_str());
	db->execute(("DELETE FROM character_inventory WHERE toon_id = " + toon_id + " AND id IN (" +
				 id_list + ")")
					.c_str());
}

/** Ritorna il parent_inventory_id scritto (0 = NULL o parent non supportato). */
unsigned long long update_inventory_row_tx(DB* db, const std::string& toon_id,
										   unsigned long long id, int list_index,
										   const obj_file_elem& o, bool parent_supported,
										   int parent_list_index, unsigned long long parent_id,
										   bool soft_delete_supported,
										   unsigned long long instance_id,
										   int wear_flags) {
	unsigned long long written_parent = 0;
	std::ostringstream sql;
	sql << "UPDATE character_inventory SET list_index=" << list_index << ",item_number="
		<< o.item_number << ",value0=" << o.value[0] << ",value1=" << o.value[1]
		<< ",value2=" << o.value[2] << ",value3=" << o.value[3] << ",extra_flags=" << o.extra_flags
		<< ",extra_flags2=" << o.extra_flags2 << ",weight=" << o.weight << ",timer=" << o.timer
		<< ",bitvector=" << o.bitvector << ",obj_name=" << db_sql_literal(o.name, false)
		<< ",short_desc=" << db_sql_literal(o.sd, false) << ",description="
		<< db_sql_literal(o.desc, false) << ",wear_pos=" << static_cast<int>(o.wearpos)
		<< ",depth=" << static_cast<int>(o.depth) << ",wear_flags=" << wear_flags;
	if(instance_id > 0) {
		sql << ",instance_id=" << instance_id;
	}
	else {
		sql << ",instance_id=NULL";
	}
	if(parent_supported) {
		const unsigned long long resolved = resolve_parent_inventory_id_tx(
			db, toon_id, parent_list_index, parent_id, soft_delete_supported);
		written_parent = resolved;
		if(resolved > 0) {
			sql << ",parent_inventory_id=" << resolved;
		}
		else {
			sql << ",parent_inventory_id=NULL";
		}
	}
	sql << " WHERE id=" << id << " AND toon_id=" << toon_id;
	db->execute(sql.str().c_str());
	return written_parent;
}

/** Righe che cambiano SOLO list_index (id, nuovo list_index). */
using InventoryReindexRows = std::vector<std::pair<unsigned long long, int>>;

constexpr std::size_t kInventoryReindexBatch = 200;

/** Un solo UPDATE ... CASE id per blocco di kInventoryReindexBatch righe invece di
 *  un UPDATE per riga. Nessun UNIQUE su (toon_id, list_index): i duplicati
 *  transitori non danno errore. Ritorna il numero di statement eseguiti. */
int flush_inventory_reindex_tx(DB* db, const std::string& toon_id,
							   const InventoryReindexRows& rows) {
	int statements = 0;
	for(std::size_t start = 0; start < rows.size(); start += kInventoryReindexBatch) {
		const std::size_t end = std::min(rows.size(), start + kInventoryReindexBatch);
		std::ostringstream sql;
		std::ostringstream ids;
		sql << "UPDATE character_inventory SET list_index = CASE id";
		for(std::size_t i = start; i < end; ++i) {
			sql << " WHEN " << rows[i].first << " THEN " << rows[i].second;
			if(i > start) {
				ids << ',';
			}
			ids << rows[i].first;
		}
		sql << " END WHERE toon_id=" << toon_id << " AND id IN (" << ids.str() << ")";
		db->execute(sql.str().c_str());
		++statements;
	}
	return statements;
}

void delete_inventory_affects_for_id_tx(DB* db, unsigned long long inventory_id) {
	std::ostringstream sql;
	sql << "DELETE FROM character_inventory_affect WHERE inventory_id=" << inventory_id;
	db->execute(sql.str().c_str());
}

void upsert_character_rent_tx(DB* db, const std::string& toon_id, const struct obj_file_u& rent,
							  int object_count) {
	std::ostringstream sql;
	sql << "INSERT INTO character_rent (toon_id, gold_left, total_cost, last_update, "
		   "minimum_stay, object_count) VALUES ("
		<< toon_id << ',' << rent.gold_left << ',' << rent.total_cost << ',' << rent.last_update
		<< ',' << rent.minimum_stay << ',' << object_count
		<< ") ON DUPLICATE KEY UPDATE gold_left=VALUES(gold_left), "
		   "total_cost=VALUES(total_cost), last_update=VALUES(last_update), "
		   "minimum_stay=VALUES(minimum_stay), object_count=VALUES(object_count)";
	db->execute(sql.str().c_str());
}

bool flat_has_any_db_inventory_id(const std::vector<inventory_flat_item>& flat) {
	for(const inventory_flat_item& item : flat) {
		if(item.db_inventory_id != 0) {
			return true;
		}
	}
	return false;
}

unsigned long long count_active_inventory_rows_tx(DB* db, const std::string& toon_id,
												  bool soft_delete_supported) {
	std::ostringstream sql;
	sql << "SELECT COUNT(*) FROM character_inventory WHERE toon_id = " << toon_id;
	if(soft_delete_supported) {
		sql << " AND (deleted = 0 OR deleted IS NULL)";
	}
	MYSQL_RES* res = nullptr;
	if(!mysql_query_select_tx(db, sql.str(), res) || !res) {
		return 0;
	}
	unsigned long long count = 0;
	if(MYSQL_ROW row = mysql_fetch_row(res)) {
		count = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
	}
	mysql_free_result(res);
	return count;
}

void assign_db_inventory_ids_tx(DB* db, const std::string& toon_id,
								std::vector<inventory_flat_item>& flat, int object_count,
								bool soft_delete_supported) {
	if(flat.empty() || object_count <= 0) {
		return;
	}
	std::ostringstream sql;
	sql << "SELECT list_index, id FROM character_inventory WHERE toon_id = " << toon_id;
	if(soft_delete_supported) {
		sql << " AND (deleted = 0 OR deleted IS NULL)";
	}
	sql << " ORDER BY list_index";
	MYSQL_RES* res = nullptr;
	if(!mysql_query_select_tx(db, sql.str(), res) || !res) {
		return;
	}
	std::unordered_map<int, unsigned long long> id_by_index;
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		const int idx = static_cast<int>(sql_to_ll(row[0], -1));
		const unsigned long long id = static_cast<unsigned long long>(sql_to_ll(row[1], 0));
		if(idx >= 0 && idx < object_count && id > 0) {
			id_by_index[static_cast<size_t>(idx)] = id;
		}
	}
	mysql_free_result(res);
	for(inventory_flat_item& item : flat) {
		if(item.list_index < 0 || item.list_index >= object_count) {
			continue;
		}
		const auto it = id_by_index.find(static_cast<size_t>(item.list_index));
		if(it != id_by_index.end()) {
			item.db_inventory_id = it->second;
		}
	}
}

void save_rent_mysql_incremental_tx(DB* db, const std::string& toon_id,
									const struct obj_file_u& rent,
									std::vector<inventory_flat_item>& flat) {
	const bool soft_delete_supported = inventory_soft_delete_supported_tx(db);
	const bool parent_supported = inventory_parent_id_supported_tx(db);
	const int object_count = std::clamp(rent.number, 0, static_cast<int>(MAX_OBJ_SAVE));

	if(!flat_has_any_db_inventory_id(flat) &&
	   count_active_inventory_rows_tx(db, toon_id, soft_delete_supported) > 0) {
		mudlog(LOG_SAVE,
			   "save_rent_mysql_incremental_tx: no db ids in memory for toon_id %s, full replace",
			   toon_id.c_str());
		save_rent_mysql_tx(db, toon_id, rent, &flat);
		assign_db_inventory_ids_tx(db, toon_id, flat, object_count, soft_delete_supported);
		if(parent_supported) {
			apply_inventory_parent_ids_from_flat_tx(db, toon_id, flat, soft_delete_supported);
		}
		return;
	}

	std::unordered_map<unsigned long long, obj_file_elem> db_elems;
	std::unordered_map<unsigned long long, int> db_list_index;
	std::unordered_map<unsigned long long, unsigned long long> db_parent_id;
	std::unordered_map<unsigned long long, unsigned long long> db_instance_id;
	std::unordered_map<unsigned long long, int> db_wear_flags;
	std::unordered_set<unsigned long long> kept_ids;
	MYSQL_RES* res = nullptr;
	std::ostringstream snap_sql;
	snap_sql << "SELECT id, list_index, item_number, value0, value1, value2, value3, extra_flags, "
				"extra_flags2, weight, timer, bitvector, obj_name, short_desc, description, "
				"wear_pos, depth";
	if(parent_supported) {
		snap_sql << ", parent_inventory_id";
	}
	snap_sql << ", instance_id, wear_flags FROM character_inventory WHERE toon_id = " << toon_id;
	if(soft_delete_supported) {
		snap_sql << " AND (deleted = 0 OR deleted IS NULL)";
	}
	if(!mysql_query_select_tx(db, snap_sql.str(), res) || !res) {
		mudlog(LOG_SYSERR,
			   "save_rent_mysql_incremental_tx: snapshot failed for toon_id %s, full replace",
			   toon_id.c_str());
		save_rent_mysql_tx(db, toon_id, rent, &flat);
		assign_db_inventory_ids_tx(db, toon_id, flat, object_count, soft_delete_supported);
		if(parent_supported) {
			apply_inventory_parent_ids_from_flat_tx(db, toon_id, flat, soft_delete_supported);
		}
		return;
	}
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		const unsigned long long id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
		const int list_index = static_cast<int>(sql_to_ll(row[1], -1));
		if(id == 0) {
			continue;
		}
		obj_file_elem elem {};
		elem_from_db_inventory_row(row, elem);
		db_elems[id] = elem;
		db_list_index[id] = list_index;
		const int instance_col = parent_supported ? 18 : 17;
		db_instance_id[id] = static_cast<unsigned long long>(sql_to_ll(row[instance_col], 0));
		/* wear_flags subito dopo instance_id: 19 con parent, 18 senza. */
		db_wear_flags[id] = static_cast<int>(sql_to_ll(row[instance_col + 1], -1));
		if(parent_supported) {
			db_parent_id[id] = static_cast<unsigned long long>(sql_to_ll(row[17], 0));
		}
	}
	mysql_free_result(res);

	res = nullptr;
	std::ostringstream aff_sql;
	aff_sql << "SELECT ci.id, cia.affect_slot, cia.location, cia.modifier "
			   "FROM character_inventory_affect cia "
			   "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
			   "WHERE ci.toon_id = "
			<< toon_id;
	if(soft_delete_supported) {
		aff_sql << " AND (ci.deleted = 0 OR ci.deleted IS NULL)";
	}
	if(mysql_query_select_tx(db, aff_sql.str(), res) && res) {
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			const unsigned long long id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
			const int slot = static_cast<int>(sql_to_ll(row[1], -1));
			auto it = db_elems.find(id);
			if(it == db_elems.end() || slot < 0 || slot >= MAX_OBJ_AFFECT) {
				continue;
			}
			it->second.affected[slot].location = static_cast<short>(sql_to_ll(row[2]));
			it->second.affected[slot].modifier = static_cast<int>(sql_to_ll(row[3]));
		}
		mysql_free_result(res);
	}

	std::vector<unsigned long long> removed_ids;
	for(const auto& entry : db_elems) {
		kept_ids.insert(entry.first);
	}
	for(const inventory_flat_item& item : flat) {
		if(item.db_inventory_id != 0) {
			kept_ids.erase(item.db_inventory_id);
		}
	}
	removed_ids.assign(kept_ids.begin(), kept_ids.end());
	delete_inventory_ids_tx(db, toon_id, removed_ids);

	upsert_character_rent_tx(db, toon_id, rent, object_count);

	std::vector<std::string> insert_rows;
	std::unordered_set<int> affect_refresh_indices;
	/* Parent scritto dagli INSERT per list_index (l'id della riga non c'e' ancora). */
	std::unordered_map<int, unsigned long long> inserted_parent;
	/* Righe che cambiano solo list_index: un UPDATE raggruppato dopo il loop. */
	InventoryReindexRows reindex_rows;
	int skipped = 0;
	int updated = 0;
	int inserted = 0;

	for(inventory_flat_item& item : flat) {
		if(item.list_index < 0 || item.list_index >= object_count) {
			continue;
		}
		const obj_file_elem& elem = rent.objects[item.list_index];
		const unsigned long long id = item.db_inventory_id;
		unsigned long long new_parent_id =
			resolve_parent_id_from_flat(item.parent_list_index, flat);
		if(parent_supported && new_parent_id == 0 && item.parent_list_index >= 0) {
			new_parent_id = lookup_parent_inventory_id_tx(
				db, toon_id, item.parent_list_index, soft_delete_supported);
		}

		if(id != 0) {
			const auto db_it = db_elems.find(id);
			if(db_it == db_elems.end()) {
				delete_inventory_ids_tx(db, toon_id, {id});
				item.db_inventory_id = 0;
				insert_rows.push_back(inventory_insert_values(
					toon_id, item.list_index, elem, soft_delete_supported, parent_supported,
					item.parent_list_index, new_parent_id, item.db_instance_id, item.wear_flags));
				inserted_parent[item.list_index] = new_parent_id;
				++inserted;
				affect_refresh_indices.insert(item.list_index);
				continue;
			}
			/* wear_flags non sta in obj_file_elem: confronto a parte. */
			const bool same_elem = obj_file_elem_snapshot_equal(elem, db_it->second) &&
				db_wear_flags[id] == item.wear_flags;
			const int old_index = db_list_index[id];
			const unsigned long long old_parent_id =
				parent_supported ? db_parent_id[id] : new_parent_id;
			const unsigned long long old_instance_id = db_instance_id[id];
			if(same_elem && old_index == item.list_index && old_parent_id == new_parent_id &&
			   old_instance_id == item.db_instance_id) {
				++skipped;
				continue;
			}
			if(same_elem && (old_index != item.list_index || old_parent_id != new_parent_id) &&
			   old_instance_id == item.db_instance_id) {
				unsigned long long resolved = old_parent_id;
				if(parent_supported) {
					resolved = resolve_parent_inventory_id_tx(
						db, toon_id, item.parent_list_index, new_parent_id,
						soft_delete_supported);
				}
				if(resolved == old_parent_id) {
					/* Il parent nel DB e' gia' quello giusto: se cambia solo
					 * list_index va nel blocco raggruppato (db_parent_id invariato,
					 * la passata finale dei parent resta valida). */
					if(old_index != item.list_index) {
						reindex_rows.emplace_back(id, item.list_index);
						++updated;
					}
					else {
						++skipped;
					}
					continue;
				}
				/* Qui parent_supported e' vero (altrimenti resolved == old_parent_id). */
				std::ostringstream sql;
				sql << "UPDATE character_inventory SET list_index=" << item.list_index;
				db_parent_id[id] = resolved; /* valore ora nel DB */
				if(resolved > 0) {
					sql << ",parent_inventory_id=" << resolved;
				}
				else {
					sql << ",parent_inventory_id=NULL";
				}
				sql << " WHERE id=" << id << " AND toon_id=" << toon_id;
				db->execute(sql.str().c_str());
				++updated;
				continue;
			}
			db_parent_id[id] = update_inventory_row_tx(
				db, toon_id, id, item.list_index, elem, parent_supported,
				item.parent_list_index, new_parent_id, soft_delete_supported,
				item.db_instance_id, item.wear_flags);
			delete_inventory_affects_for_id_tx(db, id);
			affect_refresh_indices.insert(item.list_index);
			++updated;
			continue;
		}

		insert_rows.push_back(inventory_insert_values(
			toon_id, item.list_index, elem, soft_delete_supported, parent_supported,
			item.parent_list_index, new_parent_id, item.db_instance_id, item.wear_flags));
		inserted_parent[item.list_index] = new_parent_id;
		++inserted;
		affect_refresh_indices.insert(item.list_index);
	}

	/* Prima di INSERT, assign ids, affect e passata parent: da qui in poi list_index
	 * nel DB e' quello finale (denso, uguale all'indice in memoria). */
	const int reindex_statements = flush_inventory_reindex_tx(db, toon_id, reindex_rows);

	if(!insert_rows.empty()) {
		execute_values_batch(db,
							 inventory_insert_columns(soft_delete_supported, parent_supported),
							 insert_rows, kInventoryInsertBatch);
	}

	assign_db_inventory_ids_tx(db, toon_id, flat, object_count, soft_delete_supported);

	int parent_updates = 0;
	if(parent_supported) {
		/* Parent dal tree live: non backfill depth (rompe container edit).
		 * Se il DB ha gia' il parent finale (snapshot o scritto dal primo passaggio)
		 * non si riscrive. */
		parent_updates = apply_inventory_parent_ids_from_flat_tx(
			db, toon_id, flat, soft_delete_supported, &db_parent_id, &inserted_parent);
	}

	if(!affect_refresh_indices.empty()) {
		std::vector<std::string> affect_rows;
		for(int idx : affect_refresh_indices) {
			if(idx < 0 || idx >= object_count) {
				continue;
			}
		for(int a = 0; a < MAX_OBJ_AFFECT; ++a) {
				const obj_affected_type& oa = rent.objects[idx].affected[a];
			if(oa.location == 0 && oa.modifier == 0) {
				continue;
			}
				affect_rows.push_back(inventory_affect_select_row(
					toon_id, idx, a, static_cast<int>(oa.location),
					static_cast<int>(oa.modifier), soft_delete_supported));
			}
		}
		execute_union_batch(db, inventory_affect_insert_select_prefix(), affect_rows,
							kInventoryInsertBatch);
	}

	mudlog(LOG_SAVE,
		   "save_rent_mysql_incremental_tx: toon_id %s skipped=%d updated=%d inserted=%d removed=%d parent_updates=%d reindex_stmts=%d",
		   toon_id.c_str(), skipped, updated, inserted, static_cast<int>(removed_ids.size()),
		   parent_updates, reindex_statements);
}

} // namespace

void apply_flat_inventory_ids_to_live(std::vector<inventory_flat_item>& flat) {
	for(inventory_flat_item& item : flat) {
		if(item.obj != nullptr && item.db_inventory_id != 0) {
			item.obj->db_inventory_id = item.db_inventory_id;
		}
	}
}

bool inventory_parent_column_supported() {
#if !USE_MYSQL
	return false;
#else
	try {
		DB* db = Sql::getMysql();
		return inventory_parent_id_supported_tx(db);
	}
	catch(...) {
		return false;
	}
#endif
}

void assign_db_inventory_ids_after_rent_save(DB* db, const std::string& toon_id,
											 std::vector<inventory_flat_item>& flat,
											 int object_count) {
	static int soft_delete_cols = -1;
	if(soft_delete_cols < 0) {
		MYSQL_RES* cols_res = nullptr;
		const std::string cols_sql =
			"SELECT COUNT(*) FROM information_schema.COLUMNS "
			"WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'character_inventory' "
			"AND COLUMN_NAME IN ('deleted','deleted_on','deleted_for')";
		if(mysql_query_select(db, cols_sql, cols_res) && cols_res) {
			MYSQL_ROW cols_row = mysql_fetch_row(cols_res);
			soft_delete_cols = static_cast<int>(cols_row ? sql_to_ll(cols_row[0], 0) : 0);
			mysql_free_result(cols_res);
		}
		else {
			soft_delete_cols = 0;
		}
	}
	const int count = std::clamp(object_count, 0, static_cast<int>(MAX_OBJ_SAVE));
	const bool soft_delete_supported = (soft_delete_cols >= 3);
	assign_db_inventory_ids_tx(db, toon_id, flat, count, soft_delete_supported);
	if(inventory_parent_id_supported_tx(db)) {
		apply_inventory_parent_ids_from_flat_tx(db, toon_id, flat, soft_delete_supported);
	}
	/* Dopo full replace senza flat a save-time, o refresh post-save: allinea instance_id. */
	for(const inventory_flat_item& item : flat) {
		if(item.db_inventory_id == 0) {
			continue;
		}
		std::ostringstream sql;
		sql << "UPDATE character_inventory SET instance_id=";
		if(item.db_instance_id > 0) {
			sql << item.db_instance_id;
		}
		else {
			sql << "NULL";
		}
		sql << " WHERE id=" << item.db_inventory_id << " AND toon_id=" << toon_id;
		db->execute(sql.str().c_str());
	}
	apply_flat_inventory_ids_to_live(flat);
}

bool save_character_rent_incremental(struct char_data* ch, const struct obj_file_u* rent,
									 std::vector<inventory_flat_item>& flat) {
#if !USE_MYSQL
	(void)ch;
	(void)rent;
	(void)flat;
	return false;
#else
	struct char_data* pc = save_char_resolve_pc(ch);
	if(!pc || !rent) {
		return false;
	}
	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(GET_NAME(pc)));
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "save_character_rent_incremental: missing toon for %s", GET_NAME(pc));
		return false;
	}
	const auto save_started = std::chrono::steady_clock::now();
	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::string toon_id = std::to_string(pg->id);
		save_rent_mysql_incremental_tx(db, toon_id, *rent, flat);
		save_char_extra_mysql_tx(db, pg->id, pc);
		t.commit();
		/* Keep live obj ids in sync so the next incremental save can skip unchanged rows. */
		apply_flat_inventory_ids_to_live(flat);
		const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
							std::chrono::steady_clock::now() - save_started)
							.count();
		if(ms >= 2000) {
			mudlog(LOG_SYSERR,
				   "save_character_rent_incremental: SLOW %s %lldms",
				   GET_NAME(pc), static_cast<long long>(ms));
		}
		mudlog(LOG_SAVE, "save_character_rent_incremental: OK %s", GET_NAME(pc));
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "save_character_rent_incremental: %s", e.what());
		return false;
	}
	catch(const std::exception& e) {
		mudlog(LOG_SYSERR, "save_character_rent_incremental: %s", e.what());
		return false;
	}
#endif
}

#if USE_MYSQL
namespace {
/* Resistenze editpool nel save normale (stessa transazione del body): scrive
 * solo gli slot cambiati rispetto a g_resist_edit_persisted. Riga cancellata
 * se edit e over sono entrambi 0. pc e' gia' il PG reale (save_char_resolve_pc: se polato
 * e' desc->original). Ritorna lo snapshot da ricordare DOPO il commit;
 * nullopt se il load delle resistenze era fallito (niente scrittura). */
[[nodiscard]] std::optional<ResistEditSnap>
sync_resistance_incremental(DB* db, const std::string& toon_id, const struct char_data* pc) {
	const auto it = g_resist_edit_persisted.find(resist_persist_key(GET_NAME(pc)));
	if(it == g_resist_edit_persisted.end()) {
		return std::nullopt;
	}
	const ResistEditSnap& last = it->second;
	ResistEditSnap now;
	now.edit = pc->edit_resistance;
	now.over = pc->overedit_resistance;
	int upserted = 0;
	int cleared = 0;
	for(std::size_t slot = 0; slot < now.edit.size(); ++slot) {
		if(now.edit[slot] == last.edit[slot] && now.over[slot] == last.over[slot]) {
			continue;
		}
		const unsigned bit = 1u << slot;
		const int edit = now.edit[slot];
		const int over = now.over[slot];
		if(edit == 0 && over == 0) {
			std::ostringstream upd;
			upd << "UPDATE character_resistance SET edit_value=0, overedit_value=0 "
				   "WHERE toon_id=" << toon_id << " AND damage_type=" << bit;
			db->execute(upd.str().c_str());
			std::ostringstream del;
			del << "DELETE FROM character_resistance WHERE toon_id=" << toon_id
				<< " AND damage_type=" << bit
				<< " AND edit_value=0 AND overedit_value=0";
			db->execute(del.str().c_str());
			++cleared;
		} else {
			std::ostringstream ups;
			ups << "INSERT INTO character_resistance "
				   "(toon_id, damage_type, edit_value, overedit_value) VALUES ("
				<< toon_id << ',' << bit << ',' << edit << ',' << over
				<< ") ON DUPLICATE KEY UPDATE edit_value=" << edit
				<< ", overedit_value=" << over;
			db->execute(ups.str().c_str());
			++upserted;
		}
	}
	if(upserted != 0 || cleared != 0) {
		mudlog(LOG_SAVE, "sync_resistance_incremental: %s toon_id %s ups=%d cleared=%d",
			   GET_NAME(pc), toon_id.c_str(), upserted, cleared);
	}
	return now;
}

/* pg: riga toon gia' letta dal chiamante (save_char), o vuoto per leggerla qui. */
bool save_character_to_db_impl(struct char_data* ch, const struct char_file_u* st,
							   const struct obj_file_u* rent, unsigned save_flags,
							   const std::vector<inventory_flat_item>* rent_flat, toonPtr pg) {
	struct char_data* pc = save_char_resolve_pc(ch);
	if(!pc) {
		const char* who = "?";
		if(ch && IS_PC(ch) && GET_NAME(ch)) {
			who = GET_NAME(ch);
		}
		mudlog(LOG_SYSERR, "save_character_to_db: cannot resolve PC for %s", who);
		return false;
	}

	const bool want_body = (save_flags & CHAR_DB_SAVE_BODY) != 0;
	const bool want_toon = (save_flags & CHAR_DB_SAVE_TOON) != 0;
	const bool want_extra = (save_flags & CHAR_DB_SAVE_EXTRA) != 0;
	const bool want_rent = (save_flags & CHAR_DB_SAVE_RENT) != 0;

	if(want_body && !st) {
		return false;
	}
	if(want_toon && !st) {
		return false;
	}
	if(want_rent && !rent) {
		return false;
	}
	if(!want_body && !want_toon && !want_extra && !want_rent) {
		return false;
	}

	if(!pg) {
		pg = Sql::getOne<toon>(toonQuery::name == std::string(GET_NAME(pc)));
	}
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "save_character_to_db: missing toon for %s", GET_NAME(pc));
		return false;
	}

	const std::string digest_key = body_digest_key(GET_NAME(pc));
	const auto save_started = std::chrono::steady_clock::now();
	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::string toon_id = std::to_string(pg->id);
		std::optional<BodyDigests> committed_digests;
		std::optional<ResistEditSnap> committed_resist;
		auto& marked_toons = marked_migrated_toons();
		bool marked_now = false;

		if(want_body && st) {
			const auto& cache = body_digest_cache();
			const auto cached = cache.find(digest_key);
			committed_digests = db_write_character_snapshot_cached_tx(
				db, toon_id, *st, cached != cache.end() ? &cached->second : nullptr);
			committed_resist = sync_resistance_incremental(db, toon_id, pc);
			/* gia' marcato da questo processo: niente UPDATE toon a ogni save */
			if(marked_toons.count(pg->id) == 0) {
				toon_mark_migrated_tx(db, pg->id, CHARACTER_MIGRATION_SCHEMA_VERSION);
				marked_now = true;
			}
		}
		if(want_toon && st) {
			db_update_toon_registry_tx(db, toon_id, pc, *st);
		}
		if(want_extra) {
			save_char_extra_mysql_tx(db, pg->id, pc);
		}
		if(want_rent && rent) {
			save_rent_mysql_tx(db, toon_id, *rent, rent_flat);
#if INVENTORY_SAVE_INCREMENTAL
			refresh_inventory_db_ids_after_rent_save(pc, db, toon_id);
#endif
		}

		t.commit();
		if(marked_now) {
			marked_toons.insert(pg->id);
		}
		if(committed_digests) {
			body_digest_cache()[digest_key] = *committed_digests;
		}
		if(committed_resist) {
			g_resist_edit_persisted[resist_persist_key(GET_NAME(pc))] = *committed_resist;
		}
		if(want_body) {
			pc->body_save_pending_since = 0; /* body salvato: niente piu' in sospeso */
		}
		const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
							std::chrono::steady_clock::now() - save_started)
							.count();
		if(ms >= 2000) {
			mudlog(LOG_SYSERR,
				   "save_character_to_db: SLOW %s flags=0x%x %lldms",
				   GET_NAME(pc), save_flags, static_cast<long long>(ms));
		}
		mudlog(LOG_SAVE, "save_character_to_db: OK %s flags=0x%x", GET_NAME(pc), save_flags);
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "save_character_to_db: %s", e.what());
		body_digest_cache().erase(digest_key); /* rollback: il DB non e' piu' quello in cache */
		return false;
	}
	catch(const std::exception& e) {
		mudlog(LOG_SYSERR, "save_character_to_db: %s", e.what());
		body_digest_cache().erase(digest_key); /* rollback: il DB non e' piu' quello in cache */
		return false;
	}
}
} // namespace
#endif

bool save_character_to_db(struct char_data* ch, const struct char_file_u* st,
						  const struct obj_file_u* rent, unsigned save_flags,
						  const std::vector<inventory_flat_item>* rent_flat) {
#if !USE_MYSQL
	(void)ch;
	(void)st;
	(void)rent;
	(void)save_flags;
	(void)rent_flat;
	return false;
#else
	return save_character_to_db_impl(ch, st, rent, save_flags, rent_flat, toonPtr());
#endif
}

bool save_char_mysql_snapshot(struct char_data* ch, const struct char_file_u& st) {
	return save_character_to_db(ch, &st, nullptr, CHAR_DB_SAVE_BODY_TOON);
}

/**************************************************************************
 *  declarations of most of the 'global' variables                         *
 ************************************************************************ */
const long beginning_of_time = BEG_OF_TIME;
int no_mail = 0;
int top_of_scripts = 0;
int top_of_world = 0; /* ref to the top element of world */
#if HASH
struct hash_header room_db;
#else
struct room_data* room_db[WORLD_SIZE];
#endif

struct obj_data* object_list = 0; /* the global linked list of obj's */
struct char_data* character_list = 0; /* global l-list of chars          */

struct zone_data* zone_table = NULL; /* table of reset data             */
int top_of_zone_table = 0;
struct message_list fight_messages[MAX_MESSAGES]; /* fighting messages   */
struct player_index_element* player_table = 0; /* index to player file   */
int top_of_p_table = 0; /* ref to top of table             */
int top_of_p_file = 0;
long total_bc = 0;
long room_count = 0;
long mob_count = 0;
long obj_count = 0;
long obj_count_edit = 0;
long obj_count_clan_symbol = 0;
long total_mbc = 0;
long total_obc = 0;


/*
 **  distributed monster stuff
 */
int mob_tick_count = 0;
char wmotd[MAX_STRING_LENGTH];
char credits[MAX_STRING_LENGTH]; /* the Credits List                */
char news[MAX_STRING_LENGTH]; /* the news                        */
char wiznews[MAX_STRING_LENGTH]; /* wiz news                        */
char motd[MAX_STRING_LENGTH]; /* the messages of today           */
char help[MAX_STRING_LENGTH]; /* the main help page              */
char info[MAX_STRING_LENGTH]; /* the info text                   */
char wizlist[MAX_STRING_LENGTH * 2]; /* the wizlist                     */
char princelist[MAX_STRING_LENGTH * 2]; /* the princelist                  */
char immlist[MAX_STRING_LENGTH * 2]; /* the princelist                  */
std::string rarelist; /*Acidus 2004-show rare*/
char login[MAX_STRING_LENGTH];

FILE* mob_f; /* file containing mob prototypes  */
FILE* obj_f; /* obj prototypes                  */
FILE* help_fl; /* file for help texts (HELP <kwd>)*/
FILE* wizhelp_fl; /* file for wizhelp */

struct index_data* mob_index; /* index table for mobile file     */
struct index_data* obj_index; /* index table for object file     */
struct help_index_element* help_index = 0;
struct help_index_element* wizhelp_index = 0;
int top_of_mobt = 0; /* top of mobile index table       */
int top_of_objt = 0; /* top of object index table       */
int top_of_sort_mobt = 0;
int top_of_sort_objt = 0;
int top_of_alloc_mobt = 0;
int top_of_alloc_objt = 0;
int top_of_helpt; /* top of help index table         */
int top_of_wizhelpt; /* top of wiz help index table         */

struct NebbieQuest KnownObjQuest[MAX_QUEST_ACHIE];

struct time_info_data time_info; /* the infomation about the time   */
struct weather_data weather_info; /* the infomation about the weather */
long saved_rooms[WORLD_SIZE];
long number_of_saved_rooms = 0;
struct script_com* gpComp = NULL;
struct scripts* gpScript_data = NULL;
struct reset_q_type gReset_q = { NULL, NULL };
char curfile[256]; /* Informazioni sul file in lettura */

static unsigned g_fread_quiet_depth = 0;
static int g_fread_error_count = 0;

static void fread_note_error() {
	g_fread_error_count++;
}

void fread_quiet_begin() {
	if(g_fread_quiet_depth == 0) {
		g_fread_error_count = 0;
	}
	g_fread_quiet_depth++;
}

int fread_quiet_end() {
	const int errs = g_fread_error_count;
	if(g_fread_quiet_depth > 0) {
		g_fread_quiet_depth--;
	}
	if(g_fread_quiet_depth == 0) {
		g_fread_error_count = 0;
	}
	return errs;
}

int fread_is_quiet() {
	return g_fread_quiet_depth > 0 ? 1 : 0;
}

/*************************************************************************
 *  routines for booting the system                                       *
 *********************************************************************** */
void FrozeHim_old(struct char_data* ch, int hp) {
	char buf[500];
	snprintf(buf, 499,
			 "$c0115Non ti sembra che %d hp siano davvero un po' troppi?$c0007\n\r",
			 hp);
	send_to_char(buf, ch);
	SET_BIT(ch->specials.act, PLR_FREEZE);
	buglog(LOG_PLAYERS, "%s congelato per HP", GET_NAME(ch));
	do_title(ch, "has been frozen by Alar! [CDB]", CMD_TITLE);
}

void FrozeHim(struct char_data* ch, int hp) {
	char buf[500];

	if(GetMaxLevel(ch) < IMMORTAL) {
		snprintf(buf, 499,
				 "$c0115Non ti sembra che %d hp siano davvero un po' troppi?$c0007\n\r",
				 hp);
		send_to_char(buf, ch);
		SET_BIT(ch->specials.act, PLR_FREEZE);
		buglog(LOG_PLAYERS, "%s congelato per HP", GET_NAME(ch));
		do_title(ch, "has been frozen by Alar! [CDB]", CMD_TITLE);
	}
	else {
		snprintf(buf, 499,
				 "$c0115Non ti sembra che %d hp siano troppi? Segnala la cosa ai capoccia$c0007\n\r",
				 hp);
		send_to_char(buf, ch);
		buglog(LOG_PLAYERS, "%s e' immortale ma gli HP sono strani...",
			   GET_NAME(ch));
	}
}

#if USE_MYSQL
namespace {

/*
 * Toon sottostimati ("media attesa"): se max_hit < HP iniziali stimati + righe possedute
 * (niente spazio per 1 HP a livello) e < HP iniziali + guadagno medio di ogni livello, max_hit sale al target e lo storico posseduto viene riscritto
 * con hp = base_hp = guadagno medio. Mai abbassato; righe perse e immortali intatti.
 * Gira prima della baseline, nella stessa transazione per toon; idempotente (dopo, max_hit == target).
 */
void level_hp_underest_boot() {
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return;
	}
	struct ToonStats {
		std::array<int, MAX_CLASS> levels{};
		int con = 0;
		int max_hit = 0;
		int race = 0;
		std::string name;
	};
	try {
		odb::transaction t(db->begin());
		std::map<unsigned long long, ToonStats> toons;
		MYSQL_RES* res = nullptr;
		const std::string sql =
			"SELECT cc.toon_id, cc.class_index, cc.level, cs.max_hit, cs.con, co.race, t.name "
			"FROM character_classes cc INNER JOIN character_stats cs ON cs.toon_id = cc.toon_id "
			"INNER JOIN character_core co ON co.toon_id = cc.toon_id "
			"INNER JOIN toon t ON t.id = cc.toon_id "
			"WHERE cc.level > 0 AND NOT EXISTS (SELECT 1 FROM character_classes c3 "
			"WHERE c3.toon_id = cc.toon_id AND c3.level >= " + std::to_string(IMMORTALE) + ") ORDER BY cc.toon_id";
		if(!mysql_query_select_tx(db, sql, res) || res == nullptr) {
			mudlog(LOG_SYSERR, "level_hp media attesa: SELECT fallita, nessun max_hit alzato");
			return;
		}
		MYSQL_ROW row;
		while((row = mysql_fetch_row(res)) != nullptr) {
			const auto toon_id = static_cast<unsigned long long>(sql_to_ll(row[0]));
			const auto class_index = static_cast<int>(sql_to_ll(row[1], -1));
			if(toon_id == 0 || class_index < 0 || class_index >= MAX_CLASS) {
				continue;
			}
			ToonStats& s = toons[toon_id];
			s.levels[static_cast<std::size_t>(class_index)] = static_cast<int>(sql_to_ll(row[2]));
			s.max_hit = static_cast<int>(sql_to_ll(row[3]));
			s.con = static_cast<int>(sql_to_ll(row[4]));
			s.race = static_cast<int>(sql_to_ll(row[5]));
			s.name = row[6] != nullptr ? row[6] : "";
		}
		mysql_free_result(res);

		std::vector<std::string> rows;
		int raised = 0;
		long long added = 0;
		for(const auto& [toon_id, s] : toons) {
			const LevelHpExpected exp = level_hp_expected(s.levels.data(), s.con, s.race);
			/* Solo chi non ha spazio per 1 HP a riga posseduta: gli altri hanno uno storico valido. */
			const long long room = static_cast<long long>(exp.start) + static_cast<long long>(exp.cells.size());
			if(exp.target <= 0 || s.max_hit >= exp.target || s.max_hit >= room) {
				continue;
			}
			const std::string id = std::to_string(toon_id);
			db->execute("UPDATE character_stats SET max_hit = " + std::to_string(exp.target) +
						" WHERE toon_id = " + id);
			for(const LevelHpCell& c : exp.cells) {
				const std::string hp = std::to_string(c.hp);
				rows.push_back("(" + id + "," + std::to_string(c.class_index) + "," +
							   std::to_string(c.level) + "," + hp + "," + hp + ")");
			}
			++raised;
			added += exp.target - s.max_hit;
			if(*std::max_element(s.levels.begin(), s.levels.end()) > 5) {
				mudlog(LOG_CHECK, "level_hp media attesa: %s (toon_id %s) max_hit %d -> %d",
					   s.name.c_str(), id.c_str(), s.max_hit, exp.target);
			}
		}
		body_exec_value_batches(
			db, "INSERT INTO character_level_hp (toon_id, class_index, level, hp, base_hp) VALUES ",
			" ON DUPLICATE KEY UPDATE hp = VALUES(hp), base_hp = VALUES(base_hp)", rows);
		t.commit();
		mudlog(LOG_CHECK, "level_hp media attesa: %d toon alzati, %ld HP aggiunti, %d righe scritte",
			   raised, static_cast<long>(added), static_cast<int>(rows.size()));
	}
	catch(const std::exception& e) {
		mudlog(LOG_SYSERR, "level_hp media attesa: %s", e.what());
	}
}

/*
 * Storico HP per livello mancante: toon senza righe o con buchi (livelli posseduti,
 * 1..livello attuale, senza riga). Distribuisce solo sui livelli mancanti con
 * level_hp_baseline_missing (residuo = max_hit - HP iniziali stimati - righe possedute).
 * Le righe esistenti non si toccano; INSERT IGNORE a blocchi, idempotente.
 */
void level_hp_baseline_boot() {
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return;
	}
	struct PendingToon {
		std::array<int, MAX_CLASS> levels{};
		int con = 0;
		int max_hit = 0;
		int race = 0;
		std::string name;
		std::vector<LevelHpCell> existing;
	};
	/* Toon con almeno un livello posseduto senza riga; esclusi gli immortali. */
	const std::string candidates =
		"SELECT c2.toon_id FROM character_classes c2 WHERE c2.level > 0 AND "
		"(SELECT COUNT(*) FROM character_level_hp h2 WHERE h2.toon_id = c2.toon_id "
		"AND h2.class_index = c2.class_index AND h2.level BETWEEN 1 AND LEAST(c2.level, " + std::to_string(BARONE) +
		")) < LEAST(c2.level, " + std::to_string(BARONE) + ") "
		"AND NOT EXISTS (SELECT 1 FROM character_classes c3 WHERE c3.toon_id = c2.toon_id AND c3.level >= " +
		std::to_string(IMMORTALE) + ")";
	try {
		odb::transaction t(db->begin());
		std::map<unsigned long long, PendingToon> toons;
		MYSQL_RES* res = nullptr;
		const std::string sql =
			"SELECT cc.toon_id, cc.class_index, cc.level, cs.max_hit, cs.con, co.race, t.name "
			"FROM character_classes cc INNER JOIN character_stats cs ON cs.toon_id = cc.toon_id "
			"INNER JOIN character_core co ON co.toon_id = cc.toon_id "
			"INNER JOIN toon t ON t.id = cc.toon_id "
			"WHERE cc.level > 0 AND cc.toon_id IN (" + candidates + ") ORDER BY cc.toon_id";
		if(!mysql_query_select_tx(db, sql, res) || res == nullptr) {
			mudlog(LOG_SYSERR, "level_hp baseline: SELECT fallita, storico HP non generato");
			return;
		}
		MYSQL_ROW row;
		while((row = mysql_fetch_row(res)) != nullptr) {
			const auto toon_id = static_cast<unsigned long long>(sql_to_ll(row[0]));
			const auto class_index = static_cast<int>(sql_to_ll(row[1], -1));
			if(toon_id == 0 || class_index < 0 || class_index >= MAX_CLASS) {
				continue;
			}
			PendingToon& p = toons[toon_id];
			p.levels[static_cast<std::size_t>(class_index)] = static_cast<int>(sql_to_ll(row[2]));
			p.max_hit = static_cast<int>(sql_to_ll(row[3]));
			p.con = static_cast<int>(sql_to_ll(row[4]));
			p.race = static_cast<int>(sql_to_ll(row[5]));
			p.name = row[6] != nullptr ? row[6] : "";
		}
		mysql_free_result(res);

		if(!toons.empty()) {
			res = nullptr;
			const std::string rows_sql =
				"SELECT h.toon_id, h.class_index, h.level, h.hp FROM character_level_hp h "
				"WHERE h.level <> " + std::to_string(PRINCIPE) + " AND h.toon_id IN (" + candidates + ")";
			if(!mysql_query_select_tx(db, rows_sql, res) || res == nullptr) {
				mudlog(LOG_SYSERR, "level_hp baseline: SELECT righe esistenti fallita, storico HP non generato");
				return;
			}
			while((row = mysql_fetch_row(res)) != nullptr) {
				const auto it = toons.find(static_cast<unsigned long long>(sql_to_ll(row[0])));
				if(it == toons.end()) {
					continue;
				}
				it->second.existing.push_back(LevelHpCell{static_cast<int>(sql_to_ll(row[1], -1)),
														  static_cast<int>(sql_to_ll(row[2])),
														  static_cast<int>(sql_to_ll(row[3]))});
			}
			mysql_free_result(res);
		}

		std::vector<std::string> rows;
		int partial = 0;
		int clamped = 0;
		int rebuilt_rows = 0;
		for(const auto& [toon_id, p] : toons) {
			const LevelHpFill fill = level_hp_baseline_missing(p.levels.data(), p.con, p.max_hit, p.race, p.existing);
			if(!p.existing.empty()) {
				++partial;
			}
			const std::string id = std::to_string(toon_id);
			if(fill.clamped) {
				/* Storico incoerente (righe possedute gia' oltre max_hit): max_hit non si tocca,
				 * si riscrive tutto lo storico POSSEDUTO con la baseline; righe perse intatte. */
				++clamped;
				const std::vector<LevelHpCell> full = level_hp_baseline(p.levels.data(), p.con, p.max_hit, p.race);
				std::vector<std::string> rebuilt;
				for(const LevelHpCell& c : full) {
					const std::string hp = std::to_string(c.hp);
					rebuilt.push_back("(" + id + "," + std::to_string(c.class_index) + "," +
									  std::to_string(c.level) + "," + hp + "," + hp + ")");
				}
				body_exec_value_batches(
					db, "INSERT INTO character_level_hp (toon_id, class_index, level, hp, base_hp) VALUES ",
					" ON DUPLICATE KEY UPDATE hp = VALUES(hp), base_hp = VALUES(base_hp)", rebuilt);
				const int rewritten = static_cast<int>(full.size() - fill.cells.size());
				mudlog(LOG_CHECK, "level_hp baseline: %s (toon_id %s) storico incoerente ricostruito, %d righe riscritte, %d aggiunte",
					   p.name.c_str(), id.c_str(), rewritten, static_cast<int>(fill.cells.size()));
				rebuilt_rows += static_cast<int>(full.size());
				continue;
			}
			for(const LevelHpCell& c : fill.cells) {
				const std::string hp = std::to_string(c.hp);
				rows.push_back("(" + id + "," + std::to_string(c.class_index) + "," +
							   std::to_string(c.level) + "," + hp + "," + hp + ")");
			}
		}
		body_exec_value_batches(
			db, "INSERT IGNORE INTO character_level_hp (toon_id, class_index, level, hp, base_hp) VALUES ",
			"", rows);
		t.commit();
		mudlog(LOG_CHECK, "level_hp baseline: %d toon da completare (%d con buchi parziali, %d ricostruiti), %d righe aggiunte, %d righe ricostruite",
			   static_cast<int>(toons.size()), partial, clamped, static_cast<int>(rows.size()), rebuilt_rows);
	}
	catch(const std::exception& e) {
		mudlog(LOG_SYSERR, "level_hp baseline: %s", e.what());
	}
}

} /* namespace */

/* ---- Storico HP per livello: accesso diretto, riga per riga (ODB, query parametrizzate) ---- */
namespace {

using LevelHpQ = odb::query<character_level_hp>;

/* Transazione propria, o quella gia' aperta dal chiamante. Errori DB: log e false. */
template <typename Fn>
bool level_hp_db_run(const char* what, Fn&& fn) {
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return false;
	}
	try {
		if(odb::transaction::has_current()) {
			return fn(db);
		}
		odb::transaction t(db->begin());
		const bool ok = fn(db);
		t.commit();
		return ok;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "%s: %s", what, e.what());
		return false;
	}
}

/* 0 = pg non (ancora) presente in toon. */
[[nodiscard]] unsigned long long level_hp_toon_id(DB* db, struct char_data* ch) {
	if(ch == nullptr || IS_NPC(ch) || GET_NAME(ch) == nullptr) {
		return 0;
	}
	for(const toon& row : db->query<toon>(toonQuery::name == std::string(GET_NAME(ch)))) {
		return row.id;
	}
	return 0;
}

} /* namespace */

std::optional<int> level_hp_db_get(struct char_data* ch, int class_index, int level) {
	std::optional<int> out;
	level_hp_db_run("level_hp_db_get", [&](DB* db) {
		const unsigned long long toon_id = level_hp_toon_id(db, ch);
		if(toon_id == 0) {
			return false;
		}
		const LevelHpQ q = LevelHpQ::key.toon_id == toon_id &&
						   LevelHpQ::key.class_index == static_cast<unsigned char>(class_index) &&
						   LevelHpQ::key.level == static_cast<unsigned char>(level);
		for(const character_level_hp& row : db->query<character_level_hp>(q)) {
			if(row.hp > 0) {
				out = row.hp;
			}
		}
		return true;
	});
	return out;
}

void level_hp_db_insert(struct char_data* ch, int class_index, int level, int hp) {
	const bool ok = level_hp_db_run("level_hp_db_insert", [&](DB* db) {
		const unsigned long long toon_id = level_hp_toon_id(db, ch);
		if(toon_id == 0) {
			return false;
		}
		character_level_hp row {};
		row.key.toon_id = toon_id;
		row.key.class_index = static_cast<unsigned char>(class_index);
		row.key.level = static_cast<unsigned char>(level);
		row.hp = static_cast<short>(hp);
		row.base_hp = row.hp;
		db->persist(row);
		return true;
	});
	if(!ok) {
		mudlog(LOG_CHECK, "level_hp_db_insert: %s classe %d livello %d non registrato (toon non su DB o errore)",
			   GET_NAME(ch), class_index, level);
	}
}

std::optional<std::vector<LevelHpRow>> level_hp_db_rows(struct char_data* ch, bool only_changed) {
	std::vector<LevelHpRow> rows;
	const bool ok = level_hp_db_run("level_hp_db_rows", [&](DB* db) {
		const unsigned long long toon_id = level_hp_toon_id(db, ch);
		if(toon_id == 0) {
			return false;
		}
		LevelHpQ q = LevelHpQ::key.toon_id == toon_id && LevelHpQ::key.level != static_cast<unsigned char>(PRINCIPE);
		if(only_changed) {
			q = q && LevelHpQ::hp != LevelHpQ::base_hp;
		}
		for(const character_level_hp& row : db->query<character_level_hp>(q)) {
			rows.push_back(LevelHpRow{row.key.class_index, row.key.level, row.hp, row.base_hp});
		}
		return true;
	});
	if(!ok) {
		return std::nullopt;
	}
	return rows;
}

bool level_hp_db_update_hp(struct char_data* ch, const std::vector<LevelHpRow>& rows) {
	if(rows.empty()) {
		return true;
	}
	return level_hp_db_run("level_hp_db_update_hp", [&](DB* db) {
		const unsigned long long toon_id = level_hp_toon_id(db, ch);
		if(toon_id == 0) {
			return false;
		}
		for(const LevelHpRow& r : rows) {
			character_level_hp row {};
			row.key.toon_id = toon_id;
			row.key.class_index = static_cast<unsigned char>(r.class_index);
			row.key.level = static_cast<unsigned char>(r.level);
			row.hp = static_cast<short>(r.hp);
			row.base_hp = static_cast<short>(r.base_hp);
			db->update(row); /* UPDATE ... SET hp, base_hp WHERE chiave: una riga */
		}
		return true;
	});
}

bool level_hp_db_seed_new(struct char_data* ch) {
	if(ch == nullptr || IS_NPC(ch)) {
		return false;
	}
	std::array<int, MAX_CLASS> levels {};
	for(int i = 0; i < MAX_CLASS; ++i) {
		levels[static_cast<std::size_t>(i)] = GET_LEVEL(ch, i);
	}
	const std::vector<LevelHpCell> cells =
		level_hp_baseline(levels.data(), GET_CON(ch), ch->points.max_hit, GET_RACE(ch));
	if(cells.empty()) {
		return true;
	}
	return level_hp_db_run("level_hp_db_seed_new", [&](DB* db) {
		const unsigned long long toon_id = level_hp_toon_id(db, ch);
		if(toon_id == 0) {
			return false;
		}
		/* Solo interi generati qui: nessun testo utente nella query. */
		const std::string id = std::to_string(toon_id);
		std::vector<std::string> rows;
		for(const LevelHpCell& c : cells) {
			const std::string hp = std::to_string(c.hp);
			rows.push_back("(" + id + "," + std::to_string(c.class_index) + "," + std::to_string(c.level) + "," +
						   hp + "," + hp + ")");
		}
		body_exec_value_batches(
			db, "INSERT IGNORE INTO character_level_hp (toon_id, class_index, level, hp, base_hp) VALUES ", "",
			rows);
		return true;
	});
}

std::optional<bool> level_hp_db_has_rows(struct char_data* ch) {
	bool found = false;
	const bool ok = level_hp_db_run("level_hp_db_has_rows", [&](DB* db) {
		const unsigned long long toon_id = level_hp_toon_id(db, ch);
		if(toon_id == 0) {
			return false;
		}
		const LevelHpQ q =
			(LevelHpQ::key.toon_id == toon_id && LevelHpQ::key.level != static_cast<unsigned char>(PRINCIPE)) + "LIMIT 1";
		odb::result<character_level_hp> res(db->query<character_level_hp>(q));
		found = !res.empty();
		return true;
	});
	if(!ok) {
		return std::nullopt;
	}
	return found;
}

std::optional<bool> level_hp_db_any_differs(struct char_data* ch) {
	bool differs = false;
	const bool ok = level_hp_db_run("level_hp_db_any_differs", [&](DB* db) {
		const unsigned long long toon_id = level_hp_toon_id(db, ch);
		if(toon_id == 0) {
			return false;
		}
		const LevelHpQ q = (LevelHpQ::key.toon_id == toon_id && LevelHpQ::key.level != static_cast<unsigned char>(PRINCIPE) &&
							LevelHpQ::hp != LevelHpQ::base_hp) +
						   "LIMIT 1";
		odb::result<character_level_hp> res(db->query<character_level_hp>(q));
		differs = !res.empty();
		return true;
	});
	if(!ok) {
		return std::nullopt;
	}
	return differs;
}

#else

std::optional<int> level_hp_db_get(struct char_data*, int, int) {
	return std::nullopt;
}

void level_hp_db_insert(struct char_data*, int, int, int) {
}

std::optional<std::vector<LevelHpRow>> level_hp_db_rows(struct char_data*, bool) {
	return std::nullopt;
}

bool level_hp_db_update_hp(struct char_data*, const std::vector<LevelHpRow>&) {
	return false;
}

bool level_hp_db_seed_new(struct char_data*) {
	return false;
}

std::optional<bool> level_hp_db_has_rows(struct char_data*) {
	return std::nullopt;
}

std::optional<bool> level_hp_db_any_differs(struct char_data*) {
	return std::nullopt;
}

#endif

/* body of the booting system */

void boot_db() {
	int i;

	mudlog(LOG_CHECK, "Boot db --- BEGIN.");

	mudlog(LOG_CHECK, "Resetting the game time:");
	reset_time();

	mudlog(LOG_CHECK, "Reading newsfile, credits, help-page, info and motd.");
#if USE_MYSQL
	server_text_boot();
	level_hp_underest_boot();
	level_hp_baseline_boot();
#else
	file_to_string(NEWS_FILE.c_str(), news);
	file_to_string(WIZNEWS_FILE.c_str(), wiznews);
	file_to_string(MOTD_FILE.c_str(), motd);
	file_to_string(WIZ_MOTD_FILE.c_str(), wmotd);
#endif
	file_to_string(CREDITS_FILE.c_str(), credits);
	file_to_string(HELP_PAGE_FILE.c_str(), help);
	file_to_string(INFO_FILE.c_str(), info);
	file_to_string(WIZLIST_FILE, wizlist);
	file_to_string(LOGIN_FILE.c_str(), login);
    /* achievement stuff
     file_to_string(LVL1_ACHIE_DONE, achie_lvl1_done);
     file_to_string(LVL2_ACHIE_DONE, achie_lvl2_done);
     file_to_string(LVL3_ACHIE_DONE, achie_lvl3_done);
     file_to_string(LVL4_ACHIE_DONE, achie_lvl4_done);
     file_to_string(LVL5_ACHIE_DONE, achie_lvl5_done); */

	mudlog(LOG_CHECK, "Initializing Script Files.");

	/* some machines are pre-allocation specific when dealing with realloc */
	gpScript_data = (struct scripts*) malloc(sizeof(struct scripts));
	if(gpScript_data == NULL) {
		mudlog(LOG_SYSERR, "Cannot allocate memory for gpScript_data");
		abort();
	}
	CommandSetup();
	InitScripts();
	mudlog(LOG_CHECK, "Opening mobile, object and help files.");
	if(!(mob_f = fopen(MOB_FILE, "r"))) {
		mudlog(LOG_ERROR,"%s:%s","Opening mob file",strerror(errno));
		abort();
	}

	if(!(obj_f = fopen(OBJ_FILE, "r"))) {
		mudlog(LOG_ERROR,"%s:%s","Opening obj file",strerror(errno));
		abort();
	}
	if(!(help_fl = fopen(HELP_KWRD_FILE.c_str(), "r"))) {
		mudlog(LOG_ERROR, "   Could not open help file.");
	}
	else {
		help_index = build_help_index(help_fl, &top_of_helpt);
	}
	if(!(wizhelp_fl = fopen(WIZ_HELP_FILE.c_str(), "r"))) {
		mudlog(LOG_ERROR, "   Could not open wizhelp file.");
	}
	else {
		wizhelp_index = build_help_index(wizhelp_fl, &top_of_wizhelpt);
	}
#if CLEAN_AT_BOOT
	mudlog(LOG_CHECK, "Clearing inactive players");
	clean_playerfile();
#else
	mudlog(LOG_CHECK, "Skipping inactive players check");
#endif

	mudlog(LOG_CHECK, "Booting mail system.");
	if(!scan_mail_file()) {
		mudlog(LOG_ERROR, "   Mail system error -- mail system disabled!");
		no_mail = 1;
	}
#if ENABLE_AUCTION
	Start_Auction();
#endif
	mudlog(LOG_CHECK, "Loading zone table.");
	boot_zones();

	mudlog(LOG_CHECK, "Boot procarea zone table.");
	procarea_boot_zone();

	mudlog(LOG_CHECK, "Loading saved zone table.");
	boot_saved_zones();

	mudlog(LOG_CHECK, "Loading rooms.");
	boot_world();

	mudlog(LOG_CHECK, "Boot procarea static rooms.");
	procarea_boot_darkstar_temple();

	mudlog(LOG_CHECK, "Boot procarea reward object prototypes.");
	procarea_boot_reward_shields();
	procarea_boot_reward_gear();

	mudlog(LOG_CHECK, "Boot procarea balance config.");
	procarea_balance_boot();

	mudlog(LOG_CHECK, "Boot spell/dispel balance config.");
	dispel_balance_boot();

	mudlog(LOG_CHECK, "Boot editpool balance config.");
	edit_listino_boot();

	mudlog(LOG_CHECK, "Boot service balance config (derent/disincanta).");
	service_balance_boot();

	mudlog(LOG_CHECK, "Loading saved rooms.");
	boot_saved_rooms();

	mudlog(LOG_CHECK, "Generating index tables for mobile and object files.");
	mob_index = generate_indices(mob_f, &top_of_mobt, &top_of_sort_mobt,
								 &top_of_alloc_mobt, MOB_DIR);
	obj_index = generate_indices(obj_f, &top_of_objt, &top_of_sort_objt,
								 &top_of_alloc_objt, OBJ_DIR);

	mudlog(LOG_CHECK, "Renumbering zone table.");
	renum_zone_table(0);

	mudlog(LOG_CHECK, "Generating player index.");
	build_player_index();

	mudlog(LOG_CHECK, "Loading fight messages.");
	load_messages();

	mudlog(LOG_CHECK, "Loading social messages.");
	boot_social_messages();

	mudlog(LOG_CHECK, "Loading pose messages.");
	boot_pose_messages();

	mudlog(LOG_CHECK, "Assigning function pointers:");
	if(!no_specials) {
		mudlog(LOG_CHECK, "   Mobiles, Objects, Rooms.");
		assign_speciales();
		mudlog(LOG_CHECK, "   Guilds.");
		BootGuilds();
	}

	mudlog(LOG_CHECK, "   Commands.");
	assign_command_pointers();

	mudlog(LOG_CHECK, "   Nannies.");
	assign_nannies_pointers();

	mudlog(LOG_CHECK, "   Spells.");
	assign_spell_pointers();
	boot_spells();

#if USE_MYSQL
	mudlog(LOG_CHECK, "Migrating OK edit objects (34k) into object_instance:");
	object_instance_boot_migrate();

	mudlog(LOG_CHECK,
		   "Healing object_instance container weights (shell vs contents bug):");
	object_instance_heal_container_weights();

	mudlog(LOG_CHECK, "Reconciling open EditAffectBroker transfers:");
	edit_broker_reconcile_boot();

	mudlog(LOG_CHECK,
		   "Migrating clan symbols (ITEM_CLAN_SYMBOL + free 34k -> instance):");
	clan_symbol_boot_migrate();

	mudlog(LOG_CHECK,
		   "Migrating pending characters (.dat -> MySQL) before edit_pool credit:");
	boot_migrate_pending_characters();

	mudlog(LOG_CHECK, "Migrating edit hp/mana/move/regen from eq to character_stats:");
	edit_pool_boot_migrate();

	mudlog(LOG_CHECK, "Restoring proto pool applies on edit_pool-stripped instances:");
	edit_pool_heal_proto_pool_affects();

	mudlog(LOG_CHECK, "Archiving legacy files for migrated characters:");
	cleanup_migrated_legacy_files();

	mudlog(LOG_CHECK, "Expiring stale inventory overflow (>%d hours):",
		   OVERFLOW_EXPIRE_HOURS);
	inventory_overflow_expire_stale();
#endif

	mudlog(LOG_CHECK, "Updating characters with saved items:");
	update_obj_file();

#if LIMITED_ITEMS
#if USE_MYSQL
	mudlog(LOG_CHECK, "Counting rare items in MySQL inventories:");
	CountLimitedItemsMysql();
#endif
	PrintLimitedItems();
#endif

	mudlog(LOG_CHECK, "Loading objects for saved rooms.");
	ReloadRooms();

	for(i = 0; i <= top_of_zone_table; i++) {
		char* s;
		int d, e;
		s = zone_table[i].name;
		d = (i ? (zone_table[i - 1].top + 1) : 0);
		zone_table[i].bottom = d;
		e = zone_table[i].top;
		mudlog(LOG_WORLD, "Performing boot-time init of %d:%s (rooms %d-%d).",
			   zone_table[i].num, s, d, e);
		zone_table[i].start = 0;

		if(i == 0) {
			mudlog(LOG_WORLD, "Performing boot-time reload of static mobs.");
			reset_zone(0);
		}

		if(i == 1) {
			mudlog(LOG_WORLD, "Reset of %s", s);
			reset_zone(1);
		}
	}

	gReset_q.head = gReset_q.tail = 0;

	QuestReachabilityBuild();  /* mappa delle stanze raggiungibili per le quest fisse */

	mudlog(LOG_CHECK, "Boot db -- DONE.");
}

/* reset the time in the game from file */
void reset_time() {

	//struct time_info_data mud_time_passed(time_t t2, time_t t1);

	time_info = mud_time_passed(time(0), beginning_of_time);

	moontype = time_info.day;

	switch(time_info.hours) {
	case 0:
	case 1:
	case 2:
	case 3:
	case 4: {
		weather_info.sunlight = SUN_DARK;
		switch_light(MOON_SET);
		break;
	}
	case 5:
	case 6: {
		weather_info.sunlight = SUN_RISE;
		switch_light(SUN_RISE);
		break;
	}
	case 7:
	case 8:
	case 9:
	case 10:
	case 11:
	case 12:
	case 13:
	case 14:
	case 15:
	case 16:
	case 17:
	case 18: {
		weather_info.sunlight = SUN_LIGHT;
		switch_light(SUN_LIGHT);
		break;
	}
	case 19:
	case 20: {
		weather_info.sunlight = SUN_SET;
		switch_light(SUN_SET);
		break;
	}
	case 21:
	case 22:
	case 23:
	default: {
		switch_light(SUN_DARK);
		weather_info.sunlight = SUN_DARK;
		break;
	}
	}

	mudlog(LOG_CHECK, "   Current Gametime: %dH %dD %dM %dY.",
		   static_cast<int>(time_info.hours), static_cast<int>(time_info.day),
		   static_cast<int>(time_info.month), static_cast<int>(time_info.year));

	weather_info.pressure = 960;
	if((time_info.month >= 7) && (time_info.month <= 12)) {
		weather_info.pressure += dice(1, 50);
	}
	else {
		weather_info.pressure += dice(1, 80);
	}

	weather_info.change = 0;

	if(weather_info.pressure <= 980) {
		if((time_info.month >= 3) && (time_info.month <= 14)) {
			weather_info.sky = SKY_LIGHTNING;
		}
		else {
			weather_info.sky = SKY_LIGHTNING;
		}
	}
	else if(weather_info.pressure <= 1000) {
		if((time_info.month >= 3) && (time_info.month <= 14)) {
			weather_info.sky = SKY_RAINING;
		}
		else {
			weather_info.sky = SKY_RAINING;
		}
	}
	else if(weather_info.pressure <= 1020) {
		weather_info.sky = SKY_CLOUDY;
	}
	else {
		weather_info.sky = SKY_CLOUDLESS;
	}
}

/* update the time file */
void update_time() {
	return;
}

struct wizs {
	char name[20];
	int level;
};

int intcomp(struct wizs* j, struct wizs* k) {
	return (k->level - j->level);
}

namespace {

void append_centered_wiz_line(std::string& out, const std::string& line) {
	const int visible =
		static_cast<int>(std::strlen(ParseAnsiColors(0, line.c_str())));
	const int center = 38 - visible / 2;
	if(center >= 0) {
		/* Stesso comportamento storico: i <= center → center+1 spazi. */
		out.append(static_cast<std::size_t>(center) + 1u, ' ');
	}
	out += line;
}

const char* wiz_section_heading(int livello) {
	switch(livello) {
	case IMMENSO:
		return "$c0011-* Immenso *-$c0007\n\r";
	case MAESTRO_DEI_CREATORI:
		return "$c0011-* Maestro dei Creatori *-$c0007\n\r";
	case MAESTRO_DEL_CREATO:
		return "$c0011-* Maestro del Creato *-$c0007\n\r";
	case QUESTMASTER:
		return "$c0011-* Maestro del Fato *-$c0007\n\r";
	case CREATORE:
		return "$c0011-* Creatore *-$c0007\n\r";
	case MAESTRO_DEGLI_DEI:
		return "$c0011-* Maestro degli Dei *-$c0007\n\r";
	case DIO:
		return "$c0011-* Dio *-$c0007\n\r";
	case DIO_MINORE:
		return "$c0011 -* Dio Minore *-$c0007\n\r";
	case IMMORTALE:
		return "$c0011-* Immortale *-$c0007\n\r";
	case PRINCIPE:
		return "$c0011-* Principi *-$c0007\n\r";
	default:
		return nullptr;
	}
}

int wiz_section_pad_to(int livello, int count) {
	/* Solo i ranghi "dei" paddano slot vuoti; principi/immortali no. */
	switch(livello) {
	case IMMENSO:
		return (count > 1) ? count : 1;
	case MAESTRO_DEI_CREATORI:
	case MAESTRO_DEL_CREATO:
	case QUESTMASTER:
	case CREATORE:
	case MAESTRO_DEGLI_DEI:
	case DIO:
	case DIO_MINORE:
		return (count > 0) ? count : 1;
	default:
		return 0;
	}
}

void append_into_cbuf(char* dest, std::size_t dest_size, const std::string& src) {
	if(dest == nullptr || dest_size == 0) {
		return;
	}
	const std::size_t used = std::strlen(dest);
	if(used + 1 >= dest_size) {
		return;
	}
	const std::size_t space = dest_size - used - 1;
	const std::size_t n = std::min(space, src.size());
	if(n > 0) {
		std::memcpy(dest + used, src.data(), n);
	}
	dest[used + n] = '\0';
}

} // namespace

std::string GeneraSezione(int livello, const struct wizlistgen* list_wiz) {
	std::string out;
	if(list_wiz == nullptr) {
		return out;
	}
	if(livello < 0 || livello > MAX_IMMORT) {
		return out;
	}

	const char* heading = wiz_section_heading(livello);
	if(heading == nullptr) {
		return out;
	}
	append_centered_wiz_line(out, heading);

	const int count = list_wiz->number[livello];
	for(int i = 0; i < count; ++i) {
		const char* name = list_wiz->lookup[livello].stuff[i].name;
		const char* title = list_wiz->lookup[livello].stuff[i].title;
		std::string line;
		line.reserve(160);
		line += (name != nullptr) ? name : "";
		line += ' ';
		line += (title != nullptr) ? title : "";
		line += "$c0007\n\r";
		append_centered_wiz_line(out, line);
	}

	const int pad_to = wiz_section_pad_to(livello, count);
	for(int i = count; livello > DIO_MINORE && i < pad_to; ++i) {
		append_centered_wiz_line(out, "  $c0007\n\r");
	}
	return out;
}

/**
 * Search a toon name in the
 */
bool getFromDb(const char* cname,const char* pwd, const char* title) {
	string name(cname);
	DB* db = Sql::getMysql();
	//odb::session s;
	odb::transaction t(db->begin());
	t.tracer(logTracer);
	toon pg("","");
	if(!db->query_one<toon>(toonQuery::name==name,pg)) {
		pg.name=name;
		pg.password.assign(pwd);
		pg.title.assign(title);
		mudlog(LOG_CONNECT, "Creating record for %s", pg.name.c_str());
		try {
			db->persist<toon>(pg);
			t.commit();
			return true;
		}
		catch(odb::exception &e) {
			mudlog(LOG_ERROR, "Error creating record for %s %s", pg.name.c_str(),e.what());
		}
	}
	t.commit();
	return false;
}

namespace {

constexpr int kWizSlotCap =
	static_cast<int>(sizeof(wiznode::stuff) / sizeof(wiznode::stuff[0]));

std::string wizlist_name_key(const char* name) {
	std::string key = name ? name : "";
	for(char& c : key) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return key;
}

bool wizlist_add_entry(struct wizlistgen* list_wiz, int max_level, const char* name,
					   const char* title, std::unordered_set<std::string>* seen) {
	if(list_wiz == nullptr || name == nullptr || name[0] == '\0') {
		return false;
	}
	if(max_level < PRINCIPE || max_level > MAX_IMMORT) {
		return false;
	}
	if(list_wiz->number[max_level] >= kWizSlotCap) {
		mudlog(LOG_SYSERR,
			   "wizlist: slot pieno per livello %d, salto %s (cap %d)", max_level, name,
			   kWizSlotCap);
		return false;
	}
	if(seen != nullptr) {
		const std::string key = wizlist_name_key(name);
		if(!seen->insert(key).second) {
			return false;
		}
	}
	const int slot = list_wiz->number[max_level];
	list_wiz->lookup[max_level].stuff[slot].name = strdup(name);
	list_wiz->lookup[max_level].stuff[slot].title = strdup(title ? title : "");
	list_wiz->number[max_level]++;
	return true;
}

#if USE_MYSQL
int wizlist_add_from_mysql(struct wizlistgen* list_wiz,
						   std::unordered_set<std::string>* seen) {
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		mudlog(LOG_SYSERR, "wizlist: MySQL non disponibile, uso solo .dat");
		return 0;
	}

	/* toon.level puo' essere 0 anche se character_classes ha 51+: usa MAX(cc.level). */
	const std::string sql =
		"SELECT t.name, t.title, MAX(cc.level) AS max_level "
		"FROM toon t "
		"INNER JOIN character_classes cc ON cc.toon_id = t.id "
		"GROUP BY t.id, t.name, t.title "
		"HAVING max_level >= " +
		std::to_string(PRINCIPE) +
		" AND max_level <= " + std::to_string(MAX_IMMORT) +
		" ORDER BY max_level DESC, t.name";

	MYSQL_RES* res = nullptr;
	if(!mysql_query_select(db, sql, res) || res == nullptr) {
		mudlog(LOG_SYSERR, "wizlist: query MySQL fallita");
		return 0;
	}

	int added = 0;
	MYSQL_ROW row = nullptr;
	while((row = mysql_fetch_row(res)) != nullptr) {
		const char* name = row[0] ? row[0] : "";
		const char* title = row[1] ? row[1] : "";
		const int max_level = static_cast<int>(sql_to_ll(row[2]));
		if(wizlist_add_entry(list_wiz, max_level, name, title, seen)) {
			if(max_level > PRINCIPE) {
				const char* kind = (max_level > IMMORTALE) ? "GOD" : "IMM";
				mudlog(LOG_CHECK, "%s: %s (MySQL max_level=%d)", kind, name,
					   max_level);
			}
			++added;
		}
	}
	mysql_free_result(res);
	return added;
}
#endif /* USE_MYSQL */

} // namespace

/* generate index table for the player file */
void build_player_index() {
	using namespace boost::filesystem;
	struct wizlistgen list_wiz;
	int j, i;
	char buf[512];
	std::unordered_set<std::string> seen_wiz;

	/* might use ABS_MAX_CLASS here some time */
	for(j = 0; j <= MAX_IMMORT; j++) {
		list_wiz.number[j] = 0;
	}

	top_of_p_table = 0;
	path p(current_path());
	p/=PLAYERS_DIR; // Overloaded operator: concats adding path separator
	vector<path> todelete;
	if(exists(p) and is_directory(p)) {
		for(auto &entry : boost::make_iterator_range(directory_iterator(p), directory_iterator())) {
			const path &file=entry.path();
			if(is_regular_file(file) and file.extension()==".dat") {
				FILE* pFile;
				struct char_file_u Player;
				if(!(pFile = fopen(file.c_str(), "r"))) {
					continue;
				}
				if(fread(&Player, 1, sizeof(Player), pFile)
						== sizeof(Player)) {
					int max;
					if(strcasecmp(file.stem().c_str(),Player.name)) {
						mudlog(LOG_SYSERR,"Strangeness: %s contains wrong name %s",file.filename().c_str(),Player.name);
						todelete.push_back(file);
						fclose(pFile);
						continue;
					}
					if(forceDbInit and not getFromDb(Player.name,Player.pwd,Player.title)) {
						mudlog(LOG_ERROR,"Updated: %s for %s",file.filename().c_str(),Player.name);

					}
					top_of_p_table++;

					for(j = 0, max = 0; j < MAX_CLASS; j++) {
						if(Player.level[j] > MAX_IMMORT) {
							Player.level[j] = 0;
							max = ABS_MAX_LVL + 1;
						}

						if(Player.level[j] > max) {
							max = Player.level[j];
						}
					}
					if(max >= (ABS_MAX_LVL + 1)) {
						mudlog(LOG_ERROR,
							   "ERR: %s, Levels [%d][%d][%d][%d][%d][%d][%d][%d]",
							   Player.name,
							   static_cast<unsigned int>(Player.level[0]),
							   static_cast<unsigned int>(Player.level[1]),
							   static_cast<unsigned int>(Player.level[2]),
							   static_cast<unsigned int>(Player.level[3]),
							   static_cast<unsigned int>(Player.level[4]),
							   static_cast<unsigned int>(Player.level[5]),
							   static_cast<unsigned int>(Player.level[6]),
							   static_cast<unsigned int>(Player.level[7]));
						mudlog(LOG_CHECK, "ERR: %s", file.c_str());
					}
					else if(max >= PRINCIPE) {
						/*		       (max==PRINCIPE && Player.points.exp>=PRINCEEXP) */
						/**Modifica Urhar sull' esperienza dei principi: con il nuovo livello
						 il check sui px non e' piu' necessario */
						if(max > PRINCIPE) {
                            sprintf(buf, "%s: %s, Levels [%d][%d][%d][%d][%d][%d][%d][%d][%d][%d][%d]", max > IMMORTALE ? "GOD" : "IMM",
							   Player.name,
							   static_cast<unsigned int>(Player.level[0]),
							   static_cast<unsigned int>(Player.level[1]),
							   static_cast<unsigned int>(Player.level[2]),
							   static_cast<unsigned int>(Player.level[3]),
							   static_cast<unsigned int>(Player.level[4]),
							   static_cast<unsigned int>(Player.level[5]),
							   static_cast<unsigned int>(Player.level[6]),
                               static_cast<unsigned int>(Player.level[7]),
                               static_cast<unsigned int>(Player.level[8]),
                               static_cast<unsigned int>(Player.level[9]),
                               static_cast<unsigned int>(Player.level[10]));
                            mudlog(LOG_CHECK, buf);
						}

						wizlist_add_entry(&list_wiz, max, Player.name, Player.title,
										  &seen_wiz);
                    }
				}
				fclose(pFile);
                }
		}
	}
	for(auto &file : todelete) {
		mudlog(LOG_SYSERR,"Removed invalid file %s",file.c_str());
		remove(file.string());
	}

#if USE_MYSQL
	/* I migrati non hanno piu' .dat in players/: completa da character_classes. */
	{
		const int from_mysql = wizlist_add_from_mysql(&list_wiz, &seen_wiz);
		mudlog(LOG_CHECK, "Wizlist MySQL: added %d (after .dat merge)", from_mysql);
	}
#endif

	mudlog(LOG_CHECK, "Began Wizlist Generation.");

	std::snprintf(wizlist, sizeof(wizlist), "\n\r\n\r");
	for(i = IMMENSO; i > IMMORTALE; i--) {
		append_into_cbuf(wizlist, sizeof(wizlist), GeneraSezione(i, &list_wiz));
	}
	append_into_cbuf(wizlist, sizeof(wizlist), "\n\r");
	j = 0;
	for(i = DIO_MINORE; i <= IMMENSO; i++) {
		j += list_wiz.number[i];
	}
	{
		std::string totale = "$c0007Totale Dei: " + std::to_string(j) + "\n\r";
		append_into_cbuf(wizlist, sizeof(wizlist), totale);
	}

	/* Immortali */
	std::snprintf(immlist, sizeof(immlist), "\n\r\n\r");
	append_into_cbuf(immlist, sizeof(immlist), GeneraSezione(IMMORTALE, &list_wiz));
	/* Principi */
	std::snprintf(princelist, sizeof(princelist), "\n\r\n\r");
	append_into_cbuf(princelist, sizeof(princelist), GeneraSezione(PRINCIPE, &list_wiz));

	mudlog(LOG_CHECK, "Wizlist counts: principi=%d immortali=%d dei=%d",
		   list_wiz.number[PRINCIPE], list_wiz.number[IMMORTALE], j);
	return;
}

void ReplaceInIndex(struct index_data* pIndex, char* szName, int nRNum,
					int nVNum, int nTop) {

	if(nRNum < 0 || nRNum >= nTop) {
		mudlog(LOG_SYSERR, "Invalid RNum in ReplaceInIndex (db.c).");
		return;
	}

	pIndex[nRNum].iVNum = nVNum;
	pIndex[nRNum].pos = -1;
	pIndex[nRNum].name = strdup(szName);
	pIndex[nRNum].data = NULL;
}

struct index_data* InsertInIndex(struct index_data* pIndex, char* szName,
								 int nVNum, int* alloc_top, int* top) {
	if(*top >= *alloc_top) {
		if(!(pIndex = (struct index_data*) realloc(pIndex,
					  (*top + 50) * sizeof(struct index_data)))) {
			mudlog(LOG_ERROR,"%s:%s","load indices",strerror(errno));
			assert(0);
		}
		*alloc_top += 50;
	}
	pIndex[*top].iVNum = nVNum;
	pIndex[*top].pos = -1;
	pIndex[*top].name = strdup(szName);
	pIndex[*top].number = 0;
	pIndex[*top].func = 0;
	pIndex[*top].data = NULL;
	(*top)++;
	return pIndex;
}

void InsertObject(struct obj_data* pObj, int nVNum) {
	int nRNum = real_object(nVNum);
	if(nRNum < 0) {
		obj_index = InsertInIndex(obj_index, pObj->name, nVNum,
								  &top_of_alloc_objt, &top_of_objt);
	}
	else {
		ReplaceInIndex(obj_index, pObj->name, nRNum, nVNum, top_of_objt);
	}
}

void InsertMobile(struct char_data* pMob, int nVNum) {
	int nRNum = real_mobile(nVNum);
	if(nRNum < 0) {
		obj_index = InsertInIndex(mob_index, GET_NAME(pMob), nVNum,
								  &top_of_alloc_mobt, &top_of_mobt);
	}
	else {
		ReplaceInIndex(mob_index, GET_NAME(pMob), nRNum, nVNum, top_of_mobt);
	}
}

void read_object_to_memory(int nVNum) {
	int i = real_object(nVNum);
	if(i >= 0) {
		obj_index[i].data = (void*) read_object(i, REAL);
	}
}

int compare_index(const void* p1, const void* p2) {
	const struct index_data* s1, *s2;
	s1 = static_cast<const struct index_data*>(p1);
	s2 = static_cast<const struct index_data*>(p2);
	return (s1->iVNum - s2->iVNum);
}

/* generate index table for object or monster file */
struct index_data* generate_indices(FILE* fl, int* top, int* sort_top,
									int* alloc_top, const char* dirname) {
	FILE* f;
	DIR* dir;
	struct index_data* index;
	struct dirent* ent;
	long i = 0, di = 0, vnum, j;
	long bc = 2000;
	long dvnums[2000]; /* guess 2000 stored objects is enuff */
	int mobvnum = 0;
	char buf[300], tbuf[128];
	char loaded[100000];
	for(i = 0; i < 100000; i++) {
		loaded[i] = 0;
	}
	i = 0;
	/* scan main obj file */
	rewind(fl);
	for(;;) {
		if(fgets(buf, sizeof(buf), fl)) {
			if(*buf == '#') {
				if(!i) {  /* first cell */
					CREATE(index, struct index_data, bc);
				}
				else if(i >= bc) {
					if(!(index = (struct index_data*) realloc(index,
								 (i + 50) * sizeof(struct index_data)))) {
						mudlog(LOG_ERROR,"%s:%s","load indices",strerror(errno));
						assert(0);
					}
					bc += 50;
				}
				sscanf(buf, "#%d", &index[i].iVNum);
				mobvnum = index[i].iVNum;
				if(!loaded[mobvnum]) {
					loaded[mobvnum] = 1;
					sprintf(tbuf, "%s/%d", dirname, index[i].iVNum);
					/* Se non esiste nella dir obj/mob salvati */
					if((f = fopen(tbuf, "rt")) == NULL) {
						index[i].pos = ftell(fl);
						index[i].name =
							(index[i].iVNum < 99999) ?
							fread_string(fl) : strdup("omega");
					}
					else {
						index[i].pos = -1;
						fscanf(f, "#%*d\n");
						index[i].name =
							(index[i].iVNum < 99999) ?
							fread_string(f) : strdup("omega");
						dvnums[di++] = index[i].iVNum;
						fclose(f);
					}
					index[i].number = 0;
					index[i].func = 0;
					index[i].data = NULL;
					index[i].specname = NULL;
					index[i].specparms = NULL;
					i++;
				}
			}
			else {
				if(*buf == '%' && buf[1] == '%') {  /* EOF */
					break;
				}
			}
		}
		else {
			fprintf(stderr, "generate indices");
			assert(0);
		}
	}
	*sort_top = i;
	*alloc_top = bc;
	*top = *sort_top;
	mudlog(LOG_CHECK, "Sorting %s....", dirname);
	qsort(index, i, sizeof(index_data), compare_index);
	mudlog(LOG_CHECK, "Done!");
	/* scan for directory entrys */
	if((dir = opendir(dirname)) == NULL) {
		mudlog(LOG_CHECK, "Ignored missing directory %s", dirname);
		return (index);
	}
	while((ent = readdir(dir)) != NULL) {
		if(*ent->d_name == '.') {
			continue;
		}
		/* Solo file il cui nome e' interamente numerico (vnum).
		 * Altrimenti objects/34030.bak verrebbe ripreso al reboot (atoi ferma a .). */
		{
			const char* p = ent->d_name;
			bool all_digits = *p != '\0';
			for(; *p; ++p) {
				if(!isdigit(static_cast<unsigned char>(*p))) {
					all_digits = false;
					break;
				}
			}
			if(!all_digits) {
				continue;
			}
		}
		vnum = atoi(ent->d_name);
		if(vnum == 0) {
			continue;
		}
		/* search if vnum was already sorted in main database */
		for(j = 0; j < di; j++)
			if(dvnums[j] == vnum) {
				break;
			}
		if(dvnums[j] == vnum) {
			continue;
		}
		snprintf(buf, sizeof(buf)-1,"%s/%s", dirname, ent->d_name);
		if((f = fopen(buf, "rt")) == NULL) {
			mudlog(LOG_ERROR, "Can't open file %s for reading\n", buf);
			continue;
		}
		if(!i) {
			CREATE(index, struct index_data, bc);
		}
		else if(i >= bc) {
			if(!(index = (struct index_data*) realloc(index,
						 (i + 50) * sizeof(struct index_data)))) {
				mudlog(LOG_ERROR,"%s:%s","load indices",strerror(errno));
				assert(0);
			}
			bc += 50;
		}
		fscanf(f, "#%*d\n");
		index[i].iVNum = vnum;
		index[i].pos = -1;
		index[i].name =
			(index[i].iVNum < 99999) ? fread_string(f) : strdup("omega");
		index[i].number = 0;
		index[i].func = 0;
		index[i].data = NULL;
		fclose(f);
		i++;
	}
	*alloc_top = bc;
	*top = i;
	*sort_top = *top;
	mudlog(LOG_CHECK, "Extra Sorting %s ....", dirname);
	qsort(index, i, sizeof(index_data), compare_index);
	mudlog(LOG_CHECK, "Done!");
	return (index);
}

void cleanout_room(struct room_data* rp) {
	int i;
	struct extra_descr_data* exptr, *nptr;

	/* string/edit/redit sui testi della stanza: staccati prima del free. */
	EditorReleaseRoom(rp);
	free(rp->name);
	rp->name = NULL;
	free(rp->description);
	rp->description = NULL;
	for(i = 0; i < 6; i++) {
		if(rp->dir_option[i]) {
			free(rp->dir_option[i]->general_description);
			free(rp->dir_option[i]->keyword);
			free(rp->dir_option[i]);
			rp->dir_option[i] = NULL;
		}
	}

	for(exptr = rp->ex_description; exptr; exptr = nptr) {
		nptr = exptr->next;
		free(exptr->keyword);
		free(exptr->description);
		free(exptr);
	}
	rp->ex_description = NULL;
}

void completely_cleanout_room(struct room_data* rp) {
	struct char_data* ch;
	struct obj_data* obj;

	while(rp->people) {
		ch = rp->people;
		act(
			"The hand of god sweeps across the land and you are swept into the Void.",
			FALSE, NULL, NULL, NULL, TO_VICT);
		char_from_room(ch);
		char_to_room(ch, 0); /* send character to the void */
	}

	while(rp->contents) {
		obj = rp->contents;
		obj_from_room(obj);
		obj_to_room(obj, 0); /* send item to the void */
	}

	cleanout_room(rp);
}

void load_one_room(FILE* fl, struct room_data* rp) {
	char chk[161];
	int bc = 0;
	long int tmp;

	struct extra_descr_data* new_descr;

	bc = sizeof(struct room_data);

	rp->name = fread_string(fl);
	if(IsTest()) {
		mudlog(LOG_WORLD, "LR: vnum %d name %s", rp->number, rp->name);
	}

	if(rp->name && *rp->name) {
		bc += strlen(rp->name);
	}
	rp->description = fread_string(fl);
	if(rp->description && *rp->description) {
		bc += strlen(rp->description);
	}

	if(top_of_zone_table >= 0) {
		int zone;
		fscanf(fl, " %*d ");

		/* OBS: Assumes ordering of input rooms */

		for(zone = 0;
				rp->number > zone_table[zone].top && zone <= top_of_zone_table;
				zone++)
			;
		if(zone > top_of_zone_table) {
			mudlog(LOG_SYSERR, "Room %ld (%s) is outside of any zone (%d/%d).\n",
				   rp->number, rp->name,zone,top_of_zone_table);
			exit(1);
		}
		rp->zone = zone;
	}
	sprintf(curfile, "Caricando stanza %ld .\n", rp->number);
	tmp = fread_number(fl);
	rp->room_flags = tmp;
	tmp = fread_number(fl);
	rp->sector_type = tmp;

	sprintf(curfile, "Letto flags= %ld , sector= %ld \n", rp->room_flags,
			rp->sector_type);
	if(tmp == -1) {
		sprintf(curfile, "Stanza con settore -1 (teleport) room: %ld %s\n",
				rp->number, rp->name);
		tmp = fread_number(fl);
		sprintf(curfile,
				"Stanza con settore -1 (teleport) room: %ld %s teletime %ld\n",
				rp->number, rp->name, tmp);
		rp->tele_time = tmp;
		tmp = fread_number(fl);
		sprintf(curfile,
				"Stanza con settore -1 (teleport) room: %ld %s teletarget %ld\n",
				rp->number, rp->name, tmp);
		rp->tele_targ = tmp;
		tmp = fread_number(fl);
		sprintf(curfile,
				"Stanza con settore -1 (teleport) room: %ld %s telemask %ld\n",
				rp->number, rp->name, tmp);
		rp->tele_mask = tmp;
		if(IS_SET(TELE_COUNT, rp->tele_mask)) {
			tmp = fread_number(fl);
			sprintf(curfile,
					"Stanza con settore -1 (teleport) room: %ld %s telecount %ld\n",
					rp->number, rp->name, tmp);
			rp->tele_cnt = tmp;
		}
		else {
			rp->tele_cnt = 0;
		}
		tmp = fread_number(fl);
		sprintf(curfile,
				"Stanza con settore -1 (teleport) room: %ld %s true sector %ld\n",
				rp->number, rp->name, tmp);
		rp->sector_type = tmp;
	}
	else {
		rp->tele_time = 0;
		rp->tele_targ = 0;
		rp->tele_mask = 0;
		rp->tele_cnt = 0;
	}

	if(tmp == SECT_WATER_NOSWIM || tmp == SECT_UNDERWATER) {
		/* river
		 * read direction and rate of flow
		 * su myst non tutte le stanze subaquee hanno la corrente, per cui
		 * uso fread_if_number che non da' errore se non trova un numero
		 * */
		tmp = fread_if_number(fl);
		rp->river_speed = tmp;
		tmp = fread_if_number(fl);
		rp->river_dir = tmp;
	}

	if(rp->room_flags & TUNNEL) {
		/* read in mobile limit on tunnel */
		tmp = fread_number(fl);
		/* corretto per evitare stanze in cui non si puo' entrare Gaia 2001 */
		rp->moblim = MAX(tmp, 1);
	}

	rp->funct = 0;
	rp->light = 0; /* Zero light sources */

	for(tmp = 0; tmp <= 5; tmp++) {
		rp->dir_option[tmp] = 0;
	}

	rp->ex_description = 0;

	while(fscanf(fl, " %160s \n", chk) == 1) {
		switch(*chk) {
		case 'D':
			setup_dir(fl, rp->number, atoi(chk + 1));
			bc += sizeof(struct room_direction_data);
			break;
		case 'E': /* extra description field */

			CREATE(new_descr, struct extra_descr_data, 1);
			bc += sizeof(struct extra_descr_data);

			new_descr->keyword = fread_string(fl);
			if(new_descr->keyword && *new_descr->keyword) {
				bc += strlen(new_descr->keyword);
			}
			else {
				sprintf(curfile, "No keyword in room %ld\n", rp->number);
			}

			new_descr->description = fread_string(fl);
			if(new_descr->description && *new_descr->description) {
				bc += strlen(new_descr->description);
			}
			else {
				sprintf(curfile, "No desc in room %ld\n", rp->number);
			}

			new_descr->next = rp->ex_description;
			rp->ex_description = new_descr;
			break;
		case 'L':
			rp->szWhenBrightAtNight = fread_string(fl);
			rp->szWhenBrightAtDay = fread_string(fl);
			break;
		case 'S': /* end of current room */

			total_bc += bc;
			room_count++;

			if(IS_SET(rp->room_flags, SAVE_ROOM)) {
				saved_rooms[number_of_saved_rooms] = rp->number;
				number_of_saved_rooms++;
			}
			else {
				FILE* fp;
				char buf[255];

				sprintf(buf, "world/%ld", rp->number);
				fp = fopen(buf, "r");
				if(fp) {
					saved_rooms[number_of_saved_rooms] = rp->number;
					number_of_saved_rooms++;
					fclose(fp);
				}
			}
			return;
		case 'C':
			/* Commento, non deve fare nulla. Il tutto deve stare su una sola
			 * linea. */
			break;
		default:
			mudlog(LOG_ERROR,
				   "unknown auxiliary code '%s' in room load of #%ld", chk,
				   rp->number)
			;
			break;
		}
	}
}

/* load the rooms */
void boot_world() {
	FILE* fl;
	long lVNum, last;
	struct room_data* rp;

#if HASH
	init_hash_table(&room_db, sizeof(struct room_data), 2048);
#else
	init_world(room_db);
#endif
	character_list = 0;
	object_list = 0;

	if(!(fl = fopen(WORLD_FILE, "r"))) {
		mudlog(LOG_ERROR,"%s:%s","fopen",strerror(errno));
		mudlog(LOG_ERROR, "boot_world: could not open world file.");
		assert(0);
	}
	/* GG Sto meditando di dividere il file delle stanze in un file per ogni zona
	 * Questo e' un pezzo di codice che scorre una directory leggendo tutti i
	 * files presenti
	 *   DIR *dir;
	 *  struct wizlistgen list_wiz;
	 *  int j, i, center;
	 *  char buf[ 256 ];
	 *
	 *   might use ABS_MAX_CLASS here some time
	 *  for(j = 0; j < MAX_CLASS; j++)
	 *    list_wiz.number[j] = 0;
	 *
	 * top_of_p_table = 0;
	 *
	 * if( ( dir = opendir( PLAYERS_DIR ) ) != NULL )
	 * {
	 *   struct dirent *ent;
	 *   while( ( ent = readdir( dir ) ) != NULL )
	 *   {
	 *     FILE *pFile;
	 *     char szFileName[ 40 ];
	 *
	 *     if( *ent->d_name == '.' )
	 *       continue;
	 *
	 *     sprintf( szFileName, "%s/%s", PLAYERS_DIR, ent->d_name );
	 *
	 *     if( ( pFile = fopen( szFileName, "r+" ) ) != NULL )
	 */

	last = 0;
	while(1 == fscanf(fl, " #%ld\n", &lVNum)) {
		allocate_room(lVNum);
		rp = real_roomp(lVNum);
		if(rp)
#ifdef CYGWIN
			bzero((char*) rp, sizeof(*rp));
#else
			bzero(rp, sizeof(*rp));
#endif
		else {
			fprintf(stderr, "Error, room %ld not in database!(%ld)\n", lVNum,
					last);
			assert(0);
		}

		rp->number = lVNum;
		load_one_room(fl, rp);
		last = lVNum;
	}

	fclose(fl);
}

void allocate_room(long room_number) {
	if(room_number > top_of_world) {
		top_of_world = room_number;
	}
#if HASH
	hash_find_or_create(&room_db, room_number);
#else
	room_find_or_create(room_db, room_number);
#endif
}

/* read direction data */
void setup_dir(FILE* fl, long room, int dir) {
	long tmp;
	int trashroom = 0;
	struct room_data* rp, dummy;

	rp = real_roomp(room);

	if(!rp) {
		mudlog(LOG_CHECK, "Trashing room: %d", room);
		trashroom = 1;
		rp = &dummy; /* this is a quick fix to make the game */
		dummy.number = room; /* stop crashing   */
	}

	CREATE(rp->dir_option[dir], struct room_direction_data, 1);

	rp->dir_option[dir]->general_description = fread_string(fl);
	rp->dir_option[dir]->keyword = fread_string(fl);

	rp->dir_option[dir]->exit_info = fread_number(fl);

	rp->dir_option[dir]->key = fread_number(fl);

	rp->dir_option[dir]->to_room = fread_number(fl);

	tmp = -1;
	fscanf(fl, " %ld ", &tmp);
	rp->dir_option[dir]->open_cmd = tmp;
	if(trashroom) {

		/* Ho fatto lo stesso tutta la routine per posizionare correttamente
		 * il file, pero adesso rimuovo e libero la memoria
		 * */
		free(rp->dir_option[dir]->general_description);
		free(rp->dir_option[dir]->keyword);
		free(rp->dir_option[dir]);
	}

}

void boot_saved_zones() {
	DIR* dir;
	FILE* fp;
	struct dirent* ent;
	char buf[300];
	long zone;

	if((dir = opendir("zones")) == NULL) {
		mudlog(LOG_ERROR, "Unable to open zones directory.\n");
		return;
	}

	while((ent = readdir(dir)) != NULL) {
		if(*ent->d_name == '.') {
			continue;
		}
		zone = atoi(ent->d_name);
		if(!zone || zone > top_of_zone_table) {
			continue;
		}
		snprintf(buf, sizeof(buf)-1 ,"zones/%s", ent->d_name);
		if((fp = fopen(buf, "rt")) == NULL) {
			mudlog(LOG_ERROR, "Can't open file %s for reading\n", buf);
			continue;
		}
		mudlog(LOG_CHECK, "Loading saved zone %ld:%s", zone,
			   zone_table[zone].name);
		LoadZoneFile(fp, zone);
		fclose(fp);
	}
}

void boot_saved_rooms() {
	DIR* dir;
	FILE* fp;
	long oldnum = 0;
	struct dirent* ent;
	char buf[300];
	struct room_data* rp;
	long rooms = 0, vnum;

	if((dir = opendir("rooms")) == NULL) {
		mudlog(LOG_ERROR, "Unable to open rooms directory.\n");
		return;
	}

	while((ent = readdir(dir)) != NULL) {
		if(*ent->d_name == '.') {
			continue;
		}
		vnum = atoi(ent->d_name);
		if(!vnum || vnum > top_of_world) {
			continue;
		}
		snprintf(buf, sizeof(buf)-1, "rooms/%s", ent->d_name);
		if((fp = fopen(buf, "rt")) == NULL) {
			mudlog(LOG_ERROR, "Can't open file %s for reading\n", buf);
			continue;
		}
		while(!feof(fp)) {
			fscanf(fp, "#%ld\n", &oldnum);
			mudlog(LOG_CHECK, "Extra room %s (old number %d)", buf, oldnum);
			if((rp = real_roomp(vnum)) == NULL) {  /* empty room */
				rp = (struct room_data*) malloc(sizeof(struct room_data));
				if(rp)
#ifdef CYGWIN
					bzero((char*) rp, sizeof(struct room_data));
#else
					bzero(rp, sizeof(struct room_data));
#endif
#if HASH
				room_enter(&room_db, vnum, rp);
#else
				room_enter(room_db, vnum, rp);
#endif
			}
			else {
				cleanout_room(rp);
			}
			rp->number = vnum;
			load_one_room(fp, rp);
		}
		fclose(fp);
		rooms++;
	}
	if(rooms) {
		mudlog(LOG_CHECK, "Loaded %ld rooms", rooms);
	}
}

namespace {

/** Numero (vnum) di una riga di reset che non si risolve. */
void log_zone_error(const int zone, const int cmd_no, const char command,
					const std::string_view what) {
	mudlog(LOG_ERROR, "error in zone %s cmd %d (%c) resolving %s number",
		   zone_table[zone].name, cmd_no, command, what);
}

/** true se la stanza (vnum) esiste. */
[[nodiscard]] bool reset_room_exists(const int room) {
	return room >= 0 && real_roomp(room) != nullptr;
}

/** Da vnum a numero reale per mob (M/C) e oggetti (O/G/E/P) di una riga. */
void renum_reset_line(const int zone, const int cmd_no, reset_com& cmd) {
	switch(cmd.command) {
	case 'M':
	case 'C':
		cmd.arg1 = real_mobile(cmd.arg1);
		if(cmd.arg1 < 0) {
			log_zone_error(zone, cmd_no, cmd.command, "mobile");
		}
		if(cmd.command == 'M' && !reset_room_exists(cmd.arg3)) {
			log_zone_error(zone, cmd_no, cmd.command, "room");
		}
		break;
	case 'O':
		cmd.arg1 = real_object(cmd.arg1);
		if(cmd.arg1 < 0) {
			log_zone_error(zone, cmd_no, cmd.command, "object");
		}
		if(cmd.arg3 != NOWHERE && !reset_room_exists(cmd.arg3)) {
			log_zone_error(zone, cmd_no, cmd.command, "room");
		}
		break;
	case 'G':
	case 'E':
		cmd.arg1 = real_object(cmd.arg1);
		if(cmd.arg1 < 0) {
			log_zone_error(zone, cmd_no, cmd.command, "object");
		}
		break;
	case 'P':
		cmd.arg1 = real_object(cmd.arg1);
		if(cmd.arg1 < 0) {
			log_zone_error(zone, cmd_no, cmd.command, "object");
		}
		cmd.arg3 = real_object(cmd.arg3);
		if(cmd.arg3 < 0) {
			log_zone_error(zone, cmd_no, cmd.command, "object");
		}
		break;
	case 'D':
		if(!reset_room_exists(cmd.arg1)) {
			log_zone_error(zone, cmd_no, cmd.command, "room");
		}
		break;
	default:
		break;
	}
}

} // namespace

void renum_zone_table(int spec_zone) {
	const int first = spec_zone != 0 ? spec_zone : 0;
	const int last = spec_zone != 0 ? spec_zone : top_of_zone_table;

	for(int zone = first; zone <= last; ++zone) {
		reset_com* const cmds = zone_table[zone].cmd;
		if(cmds == nullptr) {
			continue;
		}
		for(int cmd_no = 0; cmds[cmd_no].command != 'S'; ++cmd_no) {
			renum_reset_line(zone, cmd_no, cmds[cmd_no]);
		}
		/* numeri reali pronti: punti di spawn e gruppi della zona */
		zone_slots::setup_zone(zone);
	}
}

/* load the zone table and command tables */
void boot_zones() {

	FILE* fl;
	int zon = 0, cmd_no = 0, expand, bc = 100, cc = 22, znumber;
	char* check, buf[256];

	if(!(fl = fopen(ZONE_FILE, "r"))) {
		mudlog(LOG_ERROR,"%s:%s","boot_zones",strerror(errno));
		assert(0);
	}

	for(;;) {
		/*read Riga1 = #nnn */
		fscanf(fl, " #%d\n", &znumber);
		/*read riga2 Nome della zona~ */
		check = fread_string(fl);
		if(*check == '$') {
			mudlog(LOG_WORLD,"Letto $");
			break;
		} /* end of file */
		SetStatus(check, NULL);
		/* alloc a new zone */

		if(!zon) {
			CREATE(zone_table, struct zone_data, bc);
		}
		else if(zon >= bc) {
			if(!(zone_table = (struct zone_data*) realloc(zone_table,
							  (zon + 10) * sizeof(struct zone_data)))) {
				mudlog(LOG_ERROR,"%s:%s","boot_zones realloc",strerror(errno));
				assert(0);
			}
			bc += 10;
		}
		zone_table[zon].num = znumber;
		zone_table[zon].name = check;
		zone_table[zon].bottom = -1;
		zone_table[zon].top = -1;
		zone_table[zon].lifespan = -1;
		zone_table[zon].reset_mode = -1;
		fscanf(fl, "%d", &zone_table[zon].top);
		fscanf(fl, "%d", &zone_table[zon].lifespan);
		fscanf(fl, "%d", &zone_table[zon].reset_mode);
		zone_table[zon].bottom = zon ? zone_table[zon - 1].top + 1 : 0;
		strncpy(buf, zone_table[zon].name, 20);
		buf[20] = '\0';
		mudlog(LOG_WORLD, "#%d(%d): %s %d-%d %dm %d", zon, zone_table[zon].num,
			   buf, zone_table[zon].bottom, zone_table[zon].top,
			   zone_table[zon].lifespan, zone_table[zon].reset_mode);

		/* read the command table */

		/*
		 * new code to allow the game to be 'static' i.e. all the mobs are saved
		 * in one big zone file, and restored later.
		 */

		cmd_no = 0;

		if(zon == 0) {
			cc = 20;
		}

		for(expand = 1;;) {
			if(expand) {
				if(!cmd_no) {
					CREATE(zone_table[zon].cmd, struct reset_com, cc);
				}
				else if(cmd_no >= cc) {
					cc += 5;
					if(!(zone_table[zon].cmd = (struct reset_com*) realloc(
												   zone_table[zon].cmd,
												   (cc * sizeof(struct reset_com))))) {
						mudlog(LOG_ERROR,"%s:%s","reset command load",strerror(errno));
						assert(0);
					}
				}
			}

			expand = 1;
			fscanf(fl, " "); /* skip blanks */
			fscanf(fl, "%c", &zone_table[zon].cmd[cmd_no].command);
			if(!strchr(" HFMCOGEPD*;SR",
					   zone_table[zon].cmd[cmd_no].command)) {
				fgets(buf, 250, fl); /* skip command */
				mudlog(LOG_CHECK, "'%c' strangeness in zon %s: %s",
					   zone_table[zon].cmd[cmd_no].command, check, buf);
				continue;
				/* Codice strano nel file zon */
			}

			if(zone_table[zon].cmd[cmd_no].command == 'S') {
				break;
			}

			if(zone_table[zon].cmd[cmd_no].command == '#') {
				mudlog(LOG_ERROR, "!!!!!!!!!!!!!!!!!!!!!!");
				fgets(buf, 80, fl); /* skip command */
				mudlog(LOG_ERROR, "-->%s", buf); /* Sta saltando una zona...*/
			}
			if(zone_table[zon].cmd[cmd_no].command == 'R') {
				fgets(buf, 80, fl); /* skip command */
				mudlog(LOG_ERROR, "R not implemented in %s", buf); /* Sta saltando una zona...*/
			}

			if(zone_table[zon].cmd[cmd_no].command == '*') {
				expand = 0;
				fgets(buf, 250, fl); /* skip command */
				continue;
			}

			if(zone_table[zon].cmd[cmd_no].command == ';') {
				expand = 0;
				fgets(buf, 250, fl); /* skip command */
				continue;
			}
			fgets(buf, 255, fl);
			{
				/* " if_flag arg1 arg2 arg3 [arg4]": i campi mancanti restano
				 * ai valori di partenza; le righe aggiunte da realloc non
				 * sono azzerate, quindi si scrivono tutti i campi */
				const std::vector<int> args = parse_leading_ints(buf, 5);
				const auto arg_or = [&args](const std::size_t i, const int fallback) {
					return i < args.size() ? args[i] : fallback;
				};
				reset_com& cmd = zone_table[zon].cmd[cmd_no];
				cmd.if_flag = arg_or(0, 0) != 0;
				cmd.arg1 = arg_or(1, -1);
				cmd.arg2 = arg_or(2, 0);
				cmd.arg3 = arg_or(3, -1);
				cmd.arg4 = arg_or(4, 0);
				cmd.owner_ref = 0;
				cmd.spawn_max = 0;
				cmd.group_id = 0;
				// O senza tetto nel mondo ne' nella stanza: si accumula a ogni reset
				if(cmd.command == 'O' && cmd.arg2 == 0 && cmd.arg4 == 0) {
					mudlog(LOG_ERROR, "Zone %d: O %d in room %d has no world or room max, it piles up on every reset",
						   zone_table[zon].num, cmd.arg1, cmd.arg3);
				}
			}
			/*         mudlog(LOG_CHECK,"Skipping comment: %s",buf);*/
			cmd_no++;
		}
		zon++;
		if(zon == 1) {
			/* fix the cheat */
			/*      if (fl != tmp_fl && fl != 0)
			 fclose(fl);
			 mudlog(LOG_CHECK,"File chiuso???");
			 fl = tmp_fl;*/
		}

	}
	top_of_zone_table = --zon;
	free(check);
	fclose(fl);
}

/*************************************************************************
 *  procedures for resetting, both play-time and boot-time                *
 *********************************************************************** */

static void read_mob_base_spellpower(FILE* fl, struct char_data* mob);
static void read_mob_resistance_overrides(FILE* fl, struct char_data* mob);

/* read a mobile from MOB_FILE */
struct char_data* read_mobile(int nr, int type) {
	int i;
	long tmp, tmp2, tmp3, bc = 0;
	struct char_data* mob;
	char letter;

	i = nr;
	if(type == VIRTUAL) {
		if((nr = real_mobile(nr)) < 0) {
			mudlog(LOG_ERROR, "Mobile (V) %d does not exist in database.", i);
			return NULL;
		}
	}

	fseek(mob_f, mob_index[nr].pos, 0);

	CREATE(mob, struct char_data, 1);

	if(!mob) {
		mudlog(LOG_SYSERR, "Cannot create mob?! db.c read_mobile");
		return nullptr;
	}

	bc = sizeof(struct char_data);
	clear_char(mob);

	mob->specials.last_direction = -1; /* this is a fix for wander */

	/***** String data *** */
	mob->player.name = fread_string(mob_f);
	if(mob->player.name) {
		bc += strlen(mob->player.name);
	}
	mob->player.short_descr = fread_string(mob_f);
	if(mob->player.short_descr) {
		bc += strlen(mob->player.short_descr);
	}
	mob->player.long_descr = fread_string(mob_f);
	if(mob->player.long_descr) {
		bc += strlen(mob->player.long_descr);
	}
	mob->player.description = fread_string(mob_f);
	if(mob->player.description) {
		bc += strlen(mob->player.description);
	}
	mob->player.title = 0;

	/* *** Numeric data *** */

	mob->mult_att = 1.0;
	mob->specials.spellfail = 101;

	mob->specials.act = fread_number(mob_f);
	SET_BIT(mob->specials.act, ACT_ISNPC);
	if(IS_SET(mob->specials.act, ACT_POLYSELF)) {
		mudlog(LOG_ERROR, "ACT_POLYSELF bit set in mob #%d.",
			   mob_index[nr].iVNum);
		REMOVE_BIT(mob->specials.act, ACT_POLYSELF);
	}

	mob->specials.affected_by = fread_number(mob_f);

	mob->specials.alignment = fread_number(mob_f);

	mob->player.iClass = CLASS_WARRIOR;

	mob->player.oggetti = 0;

	fscanf(mob_f, " %c ", &letter);
    mob->specials.mobtype = letter;
	if(letter == 'S') {
		/* SIMPLE MOB */
		fscanf(mob_f, "\n");

		tmp = fread_number(mob_f);
		GET_LEVEL(mob, WARRIOR_LEVEL_IND) = tmp;

		mob->abilities.str = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.intel = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.wis = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.dex = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.con = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.chr = MIN(10 + number(0, MAX(1, tmp / 5)), 18);

		mob->points.hitroll = 20 - fread_number(mob_f);

		tmp = fread_number(mob_f);

		if(tmp > 10 || tmp < -10) {
			tmp /= 10;
		}

		mob->points.armor = 10 * tmp;

		fscanf(mob_f, " %ldd%ld+%ld ", &tmp, &tmp2, &tmp3);
		mob->points.max_hit = dice(tmp, tmp2) + tmp3;
		mob->points.hit = mob->points.max_hit;

		fscanf(mob_f, " %ldd%ld+%ld \n", &tmp, &tmp2, &tmp3);
		mob->points.damroll = tmp3;
		mob->specials.damnodice = tmp;
		mob->specials.damsizedice = tmp2;

		mob->points.max_mana = 10;
		mob->points.max_move = 50;

		tmp = fread_number(mob_f);
		if(tmp == -1) {
			mob->points.gold = fread_number(mob_f);
			GET_EXP(mob) = fread_number(mob_f);
			GET_RACE(mob) = fread_number(mob_f);
			/* -1 gold exp race [spellpower] */
			read_mob_base_spellpower(mob_f, mob);
			if(IsGiant(mob)) {
				mob->abilities.str += number(1, 4);
			}
			if(IsSmall(mob)) {
				mob->abilities.str -= 1;
			}
		}
		else {
			mob->points.gold = tmp;
			GET_EXP(mob) = fread_number(mob_f);
			/* S corto: gold exp [spellpower] */
			read_mob_base_spellpower(mob_f, mob);
		}
		mob->specials.position = fread_number(mob_f);

		mob->specials.default_pos = fread_number(mob_f);

		tmp = fread_number(mob_f);
		if(tmp < 3) {
			mob->player.sex = tmp;
			mob->immune = 0;
			mob->M_immune = 0;
			mob->susc = 0;
		}
		else if(tmp < 6) {
			mob->player.sex = tmp - 3;
			mob->immune = fread_number(mob_f);
			mob->M_immune = fread_number(mob_f);
			mob->susc = fread_number(mob_f);
		}
		else {
			mob->player.sex = 0;
			mob->immune = 0;
			mob->M_immune = 0;
			mob->susc = 0;
		}

		fscanf(mob_f, "\n");

		mob->player.iClass = 0;

		mob->player.time.birth = time(0);
		mob->player.time.played = 0;
		mob->player.time.logon = time(0);
		mob->player.weight = 200;
		mob->player.height = 198;

		for(i = 0; i < 3; i++) {
			GET_COND(mob, i) = -1;
		}

		for(i = 0; i < 5; i++)
			mob->specials.apply_saving_throw[i] = MAX(
					20 - GET_LEVEL(mob, WARRIOR_LEVEL_IND), 2);
	}/* FINE SIMPLE */
	else if(letter == 'A' || letter == 'N' || letter == 'B' || letter == 'L') {
		if(letter == 'A' || letter == 'B' || letter == 'L') {
			mob->mult_att = (float) fread_number(mob_f);
			/*Fine prima riga con dati numerici */
#if 0
			/*  read in types: */
			for(i = 0; i < mob->mult_att && i < 10; i++) {
				mob->att_type[i] = fread_number(mob_f);
			}
#endif
		}

		fscanf(mob_f, "\n");
		/* Righe numeriche */
		/* LIVELLO THAC0 AC HITPBONUS DAMROLL
		 * -1 GOLD XPBONUS RACE or GOLD XPBONUS
		 * POSITON DEFAULTPOS SEX (se sex >3 allora IMMUNE METAIMM SUSC
		 */
		tmp = fread_number(mob_f);
		GET_LEVEL(mob, WARRIOR_LEVEL_IND) = tmp;

		mob->abilities.str = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.intel = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.wis = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.dex = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.con = MIN(10 + number(0, MAX(1, tmp / 5)), 18);
		mob->abilities.chr = MIN(10 + number(0, MAX(1, tmp / 5)), 18);

		mob->points.hitroll = 20 - fread_number(mob_f);

		mob->points.armor = 10 * fread_number(mob_f);

		tmp = fread_number(mob_f);
		mob->points.max_hit = dice(GET_LEVEL(mob, WARRIOR_LEVEL_IND), 8) + tmp;
		mob->points.hit = mob->points.max_hit;

		fscanf(mob_f, " %ldd%ld+%ld \n", &tmp, &tmp2, &tmp3);
		mob->points.damroll = tmp3;
		mob->specials.damnodice = tmp;
		mob->specials.damsizedice = tmp2;

		mob->points.max_mana = 100;
		mob->points.max_move = 50;

		tmp = fread_number(mob_f);
		if(tmp == -1) {
			mob->points.gold = fread_number(mob_f);
			tmp = fread_number(mob_f);
			if(tmp >= 0) {
				GET_EXP(mob) = (DetermineExp(mob, tmp) + mob->points.gold);
			}
			else {
				GET_EXP(mob) = -tmp;
			}
			GET_RACE(mob) = fread_number(mob_f);
			/* -1 gold exp race [spellpower] */
			read_mob_base_spellpower(mob_f, mob);
			if(IsGiant(mob)) {
				mob->abilities.str += number(1, 4);
			}
			if(IsSmall(mob)) {
				mob->abilities.str -= 1;
			}
		}
		else {
			mob->points.gold = tmp;

			/* this is where the new exp will come into play */
			tmp = fread_number(mob_f);
			if(tmp >= 0) {
				GET_EXP(mob) = (DetermineExp(mob, tmp) + mob->points.gold);
			}
			else {
				GET_EXP(mob) = -tmp;
			}
			/* gold exp [spellpower] anche su A/N/B/L senza -1 */
			read_mob_base_spellpower(mob_f, mob);
		}

		mob->specials.position = fread_number(mob_f);

		mob->specials.default_pos = fread_number(mob_f);

		tmp = fread_number(mob_f);
		if(tmp < 3) {
			mob->player.sex = tmp;
			mob->immune = 0;
			mob->M_immune = 0;
			mob->susc = 0;
		}
		else if(tmp < 6) {
			mob->player.sex = tmp - 3;
			mob->immune = fread_number(mob_f);
			mob->M_immune = fread_number(mob_f);
			mob->susc = fread_number(mob_f);
		}
		else {
			mob->player.sex = 0;
			mob->immune = 0;
			mob->M_immune = 0;
			mob->susc = 0;
		}

		/* read in the sound string for a mobile */
		if(letter == 'L') {
			mob->player.sounds = fread_string(mob_f);
			if(mob->player.sounds && *mob->player.sounds) {
				bc += strlen(mob->player.sounds);
			}

			mob->player.distant_snds = fread_string(mob_f);
			if(mob->player.distant_snds && *mob->player.distant_snds) {
				bc += strlen(mob->player.distant_snds);
			}
		}
		else {
			mob->player.sounds = 0;
			mob->player.distant_snds = 0;
		}

		if(letter == 'B') {
			SET_BIT(mob->specials.act, ACT_HUGE);
		}

		mob->player.iClass = 0;

		mob->player.time.birth = time(0);
		mob->player.time.played = 0;
		mob->player.time.logon = time(0);
		mob->player.weight = 200;
		mob->player.height = 198;

		for(i = 0; i < 3; i++) {
			GET_COND(mob, i) = -1;
		}

		for(i = 0; i < 5; i++)
			mob->specials.apply_saving_throw[i] = MAX(
					20 - GET_LEVEL(mob, WARRIOR_LEVEL_IND), 2);
	}
	else {   /* The old monsters are down below here */
		fscanf(mob_f, "\n");

		fscanf(mob_f, " %ld ", &tmp);
		mob->abilities.str = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->abilities.intel = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->abilities.wis = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->abilities.dex = tmp;

		fscanf(mob_f, " %ld \n", &tmp);
		mob->abilities.con = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		fscanf(mob_f, " %ld ", &tmp2);

		mob->points.max_hit = number(tmp, tmp2);
		mob->points.hit = mob->points.max_hit;

		fscanf(mob_f, " %ld ", &tmp);
		mob->points.armor = 10 * tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->points.mana = tmp;
		mob->points.max_mana = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->points.move = tmp;
		mob->points.max_move = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->points.gold = tmp;

		fscanf(mob_f, " %ld \n", &tmp);
		GET_EXP(mob) = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->specials.position = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->specials.default_pos = tmp;

		fscanf(mob_f, " %ld ", &tmp);
		mob->player.sex = tmp;

		mob->player.iClass = fread_number(mob_f);

		fscanf(mob_f, " %ld ", &tmp);
		GET_LEVEL(mob, WARRIOR_LEVEL_IND) = tmp;

		mob->abilities.chr = MIN(10 + number(0, MAX(1, tmp / 5)), 18);

		fscanf(mob_f, " %ld ", &tmp);
		mob->player.time.birth = time(0);
		mob->player.time.played = 0;
		mob->player.time.logon = time(0);

		fscanf(mob_f, " %ld ", &tmp);
		mob->player.weight = tmp;

		fscanf(mob_f, " %ld \n", &tmp);
		mob->player.height = tmp;

		for(i = 0; i < 3; i++) {
			fscanf(mob_f, " %ld ", &tmp);
			GET_COND(mob, i) = tmp;
		}
		fscanf(mob_f, " \n ");

		for(i = 0; i < 5; i++) {
			fscanf(mob_f, " %ld ", &tmp);
			mob->specials.apply_saving_throw[i] = tmp;
		}

		fscanf(mob_f, " \n ");

		/* Set the damage as some standard 1d4 */
		mob->points.damroll = 0;
		mob->specials.damnodice = 1;
		mob->specials.damsizedice = 6;

		/* Calculate THAC0 as a formular of Level */
		mob->points.hitroll = MAX(1, GET_LEVEL(mob, WARRIOR_LEVEL_IND) - 3);
	}

	mob->tmpabilities = mob->abilities;

	for(i = 0; i < MAX_WEAR; i++) {  /* Initialisering Ok */
		mob->equipment[i] = 0;
	}

	mob->nr = nr;

	mob->desc = 0;

	if(!IS_SET(mob->specials.act, ACT_ISNPC)) {
		SET_BIT(mob->specials.act, ACT_ISNPC);
	}

	mob->generic = 0;
	mob->commandp = 0;
	mob->commandp2 = 0;
	mob->waitp = 0;

    mob->lastpkill = NULL;
    mob->lastmkill = NULL;

    mob->points.max_move = NewMobMov(mob);
    mob->points.move = mob->points.max_move;

	/* Check to see if associated with a script, if so, set it up */
	if(IS_SET(mob->specials.act, ACT_SCRIPT)) {
		REMOVE_BIT(mob->specials.act, ACT_SCRIPT);
	}

	for(i = 0; i < top_of_scripts; i++) {
		if(gpScript_data[i].iVNum == mob_index[nr].iVNum) {
			SET_BIT(mob->specials.act, ACT_SCRIPT);
			mob->script = i;
			break;
		}
	}

	/* insert in list */

	mob->next = character_list;
	character_list = mob;

#if LOW_GOLD
	if(mob->points.gold >= 10) {
		mob->points.gold /= 5;
	}
	else if(mob->points.gold > 0) {
		mob->points.gold = 1;
	}
#endif

	/* Baseline file/proto prima della razza (SyncImmunities = base + innate). */
	CaptureImmunityBase(mob);

	/* Righe opzionali 'R <TIPO> <VALORE>' (-100..+100) in fondo al mob nel .mob. */
	read_mob_resistance_overrides(mob_f, mob);

	/* set up things that all members of the race have */
	SetRacialStuff(mob);

	/* change exp for wimpy mobs (lower) */
	if(IS_SET(mob->specials.act, ACT_WIMPY)) {
		GET_EXP(mob) -= GET_EXP(mob) / 10;
	}

	/* change exp for agressive mobs (higher) */
	if(IS_SET(mob->specials.act, ACT_AGGRESSIVE)) {
		GET_EXP(mob) += GET_EXP(mob) / 10;
		/* big bonus for fully aggressive mobs for now */
		if(!IS_SET(mob->specials.act, ACT_WIMPY) ||
				IS_SET(mob->specials.act, ACT_META_AGG)) {
			GET_EXP(mob) += (GET_EXP(mob) / 2);
		}
	}

	mob->points.mana = mana_limit(mob);
	mob->points.move = move_limit(mob);

	/* set up distributed movement system */

	mob->specials.tick = mob_tick_count++;

	if(mob_tick_count == TICK_WRAP_COUNT) {
		mob_tick_count = 0;
	}

	mob_index[nr].number++;

	total_mbc += bc;
	mob_count++;

	return (mob);
}

void clone_obj_to_obj(struct obj_data* obj, struct obj_data* osrc) {
	struct extra_descr_data* new_descr, *tmp_descr;
	int i;

	if(osrc->name) {
		obj->name = strdup(osrc->name);
	}
	if(osrc->short_description) {
		obj->short_description = strdup(osrc->short_description);
	}
	if(osrc->description) {
		obj->description = strdup(osrc->description);
	}
	if(osrc->action_description) {
		obj->action_description = strdup(osrc->action_description);
	}

	/* *** numeric data *** */

	obj->obj_flags.type_flag = osrc->obj_flags.type_flag;
	obj->obj_flags.extra_flags = osrc->obj_flags.extra_flags;
    obj->obj_flags.extra_flags2 = osrc->obj_flags.extra_flags2;
	obj->obj_flags.wear_flags = osrc->obj_flags.wear_flags;
	obj->obj_flags.value[0] = osrc->obj_flags.value[0];
	obj->obj_flags.value[1] = osrc->obj_flags.value[1];
	obj->obj_flags.value[2] = osrc->obj_flags.value[2];
	obj->obj_flags.value[3] = osrc->obj_flags.value[3];
	obj->obj_flags.weight = osrc->obj_flags.weight;
	obj->obj_flags.cost = osrc->obj_flags.cost;
	obj->obj_flags.cost_per_day = osrc->obj_flags.cost_per_day;

	/* *** extra descriptions *** */

	obj->ex_description = 0;

	if(osrc->ex_description) {
		for(tmp_descr = osrc->ex_description; tmp_descr;
				tmp_descr = tmp_descr->next) {
			CREATE(new_descr, struct extra_descr_data, 1);
			new_descr->nMagicNumber = EXDESC_VALID_MAGIC;
			if(tmp_descr->keyword) {
				new_descr->keyword = strdup(tmp_descr->keyword);
			}
			if(tmp_descr->description) {
				new_descr->description = strdup(tmp_descr->description);
			}
			new_descr->next = obj->ex_description;
			obj->ex_description = new_descr;
		}
	}

	for(i = 0; i < MAX_OBJ_AFFECT; i++) {
		obj->affected[i].location = osrc->affected[i].location;
		obj->affected[i].modifier = osrc->affected[i].modifier;
	}

	if(osrc->szForbiddenWearToChar) {
		obj->szForbiddenWearToChar = strdup(osrc->szForbiddenWearToChar);
	}
	if(osrc->szForbiddenWearToRoom) {
		obj->szForbiddenWearToRoom = strdup(osrc->szForbiddenWearToRoom);
	}
}

static int lookup_resistance_type_index(std::string_view token);

/** Legge un token come fscanf(f, " %160s \n", ...): salta spazi iniziali e
 *  finali, e dice in newline_after se tra il token e il successivo c'e' un '\n'. */
static bool read_obj_token(FILE* f, std::string& tok, bool& newline_after) {
	tok.clear();
	newline_after = false;
	int c = fgetc(f);
	while(c != EOF && std::isspace(static_cast<unsigned char>(c))) {
		c = fgetc(f);
	}
	if(c == EOF) {
		return false;
	}
	while(c != EOF && !std::isspace(static_cast<unsigned char>(c))) {
		if(tok.size() < 160) {
			tok.push_back(static_cast<char>(c));
		}
		c = fgetc(f);
	}
	while(c != EOF && std::isspace(static_cast<unsigned char>(c))) {
		if(c == '\n') {
			newline_after = true;
		}
		c = fgetc(f);
	}
	if(c != EOF) {
		ungetc(c, f);
	}
	return true;
}

static bool obj_token_is(const std::string& tok, char letter) {
	return tok.size() == 1 && tok[0] == letter;
}

/** Mette APPLY_RES_<TIPO> = valore nel primo slot libero di obj->affected[]. */
static void add_obj_resistance_slot(struct obj_data* obj, int idx, int val,
									std::string_view type_tok) {
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(obj->affected[i].location == APPLY_NONE ||
		   obj->affected[i].location == APPLY_SKIP) {
			obj->affected[i].location =
				static_cast<short>(ApplyResLocationForIndex(idx));
			obj->affected[i].modifier = val;
			return;
		}
	}
	const std::string type_name(type_tok);
	const std::string obj_name = obj->name != nullptr ? obj->name : "?";
	mudlog(LOG_ERROR,
		   "read_obj_resistance_lines: nessuno slot affect libero (max %d) per '%s' %d su oggetto '%s', ignorato",
		   MAX_OBJ_AFFECT, type_name.c_str(), val, obj_name.c_str());
}

/** Coppie <TIPO> <VALORE> di una riga 'R' (anche piu' coppie sulla stessa riga). */
static void parse_obj_resistance_pairs(struct obj_data* obj, std::string_view line) {
	std::size_t pos = 0;
	const auto skip_ws = [&]() {
		while(pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) {
			++pos;
		}
	};
	const auto next_tok = [&]() {
		const std::size_t start = pos;
		while(pos < line.size() && line[pos] != ' ' && line[pos] != '\t') {
			++pos;
		}
		return line.substr(start, pos - start);
	};
	const std::string obj_name = obj->name != nullptr ? obj->name : "?";
	for(;;) {
		skip_ws();
		if(pos >= line.size()) {
			break;
		}
		const std::string_view type_tok = next_tok();
		skip_ws();
		if(pos >= line.size()) {
			const std::string bad_type(type_tok);
			mudlog(LOG_ERROR, "read_obj_resistance_lines: manca il valore per '%s' su oggetto '%s'",
				   bad_type.c_str(), obj_name.c_str());
			break;
		}
		std::string_view val_tok = next_tok();
		if(val_tok.size() > 1 && val_tok.front() == '+') {
			val_tok.remove_prefix(1);
		}
		int val = 0;
		const auto [ptr, ec] = std::from_chars(val_tok.data(), val_tok.data() + val_tok.size(), val);
		if(ec != std::errc{} || ptr != val_tok.data() + val_tok.size()) {
			const std::string bad_val(val_tok);
			const std::string bad_type(type_tok);
			mudlog(LOG_ERROR, "read_obj_resistance_lines: valore non valido '%s' per '%s' su oggetto '%s'",
				   bad_val.c_str(), bad_type.c_str(), obj_name.c_str());
			continue;
		}
		const int idx = lookup_resistance_type_index(type_tok);
		if(idx < 0) {
			const std::string bad_type(type_tok);
			mudlog(LOG_ERROR, "read_obj_resistance_lines: tipo sconosciuto '%s' su oggetto '%s'",
				   bad_type.c_str(), obj_name.c_str());
			continue;
		}
		if(val < -100 || val > 100) {
			const int clamped = std::clamp(val, -100, 100);
			const std::string type_name(type_tok);
			mudlog(LOG_ERROR,
				   "read_obj_resistance_lines: valore fuori range %d per '%s' su oggetto '%s' (clampato a %d)",
				   val, type_name.c_str(), obj_name.c_str(), clamped);
			val = clamped;
		}
		add_obj_resistance_slot(obj, idx, val, type_tok);
	}
}

/** Legge il resto della riga corrente (fino a '\n' incluso). */
static std::string read_obj_rest_of_line(FILE* f) {
	std::string line;
	int c = fgetc(f);
	while(c != EOF && c != '\n') {
		if(c != '\r') {
			line.push_back(static_cast<char>(c));
		}
		c = fgetc(f);
	}
	return line;
}

/**
 * Righe opzionali 'R <TIPO> <VALORE>' nel blocco oggetto.
 * tok/newline_after: token gia' letto dal chiamante e non ancora consumato
 * (has_tok=false se dopo 'F' il token successivo non e' stato letto).
 * Dopo le righe R accetta ancora 'F' e 'P' se non gia' letti, cosi' R puo'
 * stare anche prima di F/P. Si ferma al primo token estraneo (es. '#vnum'
 * successivo): ogni oggetto viene comunque riletto con fseek sulla sua posizione.
 */
static void read_obj_resistance_lines(struct obj_data* obj, FILE* f, std::string& tok,
									  bool& newline_after, bool has_tok,
									  bool seen_f, bool seen_p) {
	bool saw_r = false;
	for(;;) {
		if(!has_tok) {
			if(!read_obj_token(f, tok, newline_after)) {
				return;
			}
			has_tok = true;
		}
		if(obj_token_is(tok, 'R') || obj_token_is(tok, 'r')) {
			saw_r = true;
			if(!newline_after) {
				const std::string line = read_obj_rest_of_line(f);
				parse_obj_resistance_pairs(obj, line);
			}
			has_tok = false;
			continue;
		}
		if(saw_r && !seen_f && obj_token_is(tok, 'F')) {
			seen_f = true;
			obj->obj_flags.extra_flags2 = static_cast<unsigned int>(fread_number(f));
			has_tok = false;
			continue;
		}
		if(saw_r && !seen_p && obj_token_is(tok, 'P')) {
			seen_p = true;
			obj->szForbiddenWearToChar = fread_string(f);
			obj->szForbiddenWearToRoom = fread_string(f);
			has_tok = false;
			continue;
		}
		return;
	}
}

int read_obj_from_file(struct obj_data* obj, FILE* f) {
	int i, tmp;
	long bc = 0L;
	std::string chk;
	bool chk_nl = false;
	struct extra_descr_data* new_descr;

	obj->name = fread_string(f);

	if(obj->name) {
		bc += strlen(obj->name);
	}
	obj->short_description = fread_string(f);
	if(obj->short_description) {
		bc += strlen(obj->short_description);
	}
	obj->description = fread_string(f);
	if(obj->description) {
		bc += strlen(obj->description);
	}
	obj->action_description = fread_string(f);
	if(obj->action_description) {
		bc += strlen(obj->action_description);
	}

	/* *** numeric data *** */

	obj->obj_flags.type_flag = fread_number(f);
	obj->obj_flags.extra_flags = fread_number(f);
	obj->obj_flags.wear_flags = fread_number(f);
	obj->obj_flags.value[0] = fread_number(f);
	obj->obj_flags.value[1] = fread_number(f);
	obj->obj_flags.value[2] = fread_number(f);
	obj->obj_flags.value[3] = fread_number(f);
	obj->obj_flags.weight = fread_number(f);
	obj->obj_flags.cost = fread_number(f);
	obj->obj_flags.cost_per_day = fread_number(f);

	/* *** extra descriptions *** */

	obj->ex_description = 0;

	while(read_obj_token(f, chk, chk_nl) && chk == "E") {
		CREATE(new_descr, struct extra_descr_data, 1);
		new_descr->nMagicNumber = EXDESC_VALID_MAGIC;
		bc += sizeof(struct extra_descr_data);
		new_descr->keyword = fread_string(f);
		if(new_descr->keyword) {
			bc += strlen(new_descr->keyword);
		}
		new_descr->description = fread_string(f);
		if(new_descr->description) {
			bc += strlen(new_descr->description);
		}

		new_descr->next = obj->ex_description;
		obj->ex_description = new_descr;
	}

	for(i = 0; (i < MAX_OBJ_AFFECT) && (chk == "A"); i++) {
		fscanf(f, " %d ", &tmp);
		obj->affected[i].location = tmp;
		fscanf(f, " %d \n", &tmp);
		obj->affected[i].modifier = tmp;
		if(!read_obj_token(f, chk, chk_nl)) {
			i++;
			break;
		}
	}

	for(; (i < MAX_OBJ_AFFECT); i++) {
		obj->affected[i].location = APPLY_NONE;
		obj->affected[i].modifier = 0;
	}

	bool seen_f = false;
	bool seen_p = false;
	/* Dopo 'F' il token successivo non viene letto qui. */
	bool has_tok = true;

    if(chk == "F")
    {
		seen_f = true;
		has_tok = false;
        obj->obj_flags.extra_flags2 = fread_number(f);
    }

	SetStatus("Reading forbidden string in read_obj_from_file", NULL);

	if(chk == "P") {
		seen_p = true;
		obj->szForbiddenWearToChar = fread_string(f);
		obj->szForbiddenWearToRoom = fread_string(f);
		has_tok = read_obj_token(f, chk, chk_nl);
	}
	else {
		obj->szForbiddenWearToChar = NULL;
		obj->szForbiddenWearToRoom = NULL;
	}

	/* Righe opzionali 'R <TIPO> <VALORE>': riempiono slot APPLY_RES_<TIPO>. */
	read_obj_resistance_lines(obj, f, chk, chk_nl, has_tok, seen_f, seen_p);

	SetStatus("Returning from read_obj_from_file", "None");

	return bc;
}

void write_obj_to_file(struct obj_data* obj, FILE* f, long vnumber)
{
	int i;
	struct extra_descr_data* descr;

//	fprintf(f, "#%d\n", obj->item_number >= 0 ? obj_index[obj->item_number].iVNum : 0);
	fprintf(f, "#%ld\n", vnumber);
	{
		const std::string kn = obj_keywords_for_legacy_file(obj);
		fwrite_string(f, const_cast<char*>(kn.c_str()));
	}
	fwrite_string(f, obj->short_description);
	fwrite_string(f, obj->description);
	fwrite_string(f, obj->action_description);

	fprintf(f, "%d %d %d\n", obj->obj_flags.type_flag, obj->obj_flags.extra_flags, obj->obj_flags.wear_flags);
	fprintf(f, "%d %d %d %d\n", obj->obj_flags.value[0], obj->obj_flags.value[1], obj->obj_flags.value[2], obj->obj_flags.value[3]);
	fprintf(f, "%d %d %d\n", obj->obj_flags.weight, obj->obj_flags.cost, obj->obj_flags.cost_per_day);

	/* *** extra descriptions *** */
	if(obj->ex_description)
	{
		for(descr = obj->ex_description; descr; descr = descr->next)
		{
			fprintf(f, "E\n");
			fwrite_string(f, descr->keyword);
			fwrite_string(f, descr->description);
		}
	}

	for(i = 0; i < MAX_OBJ_AFFECT; i++)
	{
		if(obj->affected[i].location != APPLY_NONE)
		{
			fprintf(f, "A\n%d %d\n", obj->affected[i].location, obj->affected[i].modifier);
		}
	}

	if(obj->obj_flags.extra_flags2)
	{
		fprintf(f, "F\n");
		fprintf(f, "%d\n", obj->obj_flags.extra_flags2);
	}

	if(obj->szForbiddenWearToChar) {
		fprintf(f, "P\n");
		fwrite_string(f, obj->szForbiddenWearToChar);
		fwrite_string(f, obj->szForbiddenWearToRoom);
	}

}

/* read an object from OBJ_FILE */
struct obj_data* read_object(int nr, int type) {
	FILE* f;
	struct obj_data* obj;
	int i, tmp;
	long bc;
	char buf[300];

	SetStatus("read_object start", NULL);
	i = nr;
	if(type == VIRTUAL) {
		SetStatus("before real_object", NULL);
		nr = real_object(nr);
	}
	if(nr < 0 || nr >= top_of_objt) {
		fread_note_error();
		if(!fread_is_quiet()) {
		mudlog(LOG_ERROR, "Object (V) %d does not exist in database.", i);
		}
		return NULL;
	}

	SetStatus("before CREATE object", NULL);

	CREATE(obj, struct obj_data, 1);

	bc = sizeof(struct obj_data);

	SetStatus("before clear_object", NULL);
	clear_object(obj);

	if(obj_index[nr].data == NULL) {
		/* object haven't data structure */
		if(obj_index[nr].pos == -1) {
			/* object in external file */
			snprintf(buf, sizeof(buf)-1, "%s/%d", OBJ_DIR, obj_index[nr].iVNum);
			if((f = fopen(buf, "rt")) == NULL) {
				fread_note_error();
				if(!fread_is_quiet()) {
				mudlog(LOG_ERROR, "can't open object file for object %d",
					   obj_index[nr].iVNum);
				}
				free(obj);
				return (0);
			}
			{
				char stbuf[128];
				snprintf(stbuf, sizeof(stbuf), "read_obj file %d", obj_index[nr].iVNum);
				SetStatus(stbuf, NULL);
			}
			fscanf(f, "#%d \n", &tmp);
			obj->char_vnum = tmp;
//			fscanf(f, "#%*d \n");	formato vecchio
			SetStatus("before read_obj_from_file 1", NULL);
			read_obj_from_file(obj, f);
			fclose(f);
		}
		else {
			if(fseek(obj_f, obj_index[nr].pos, 0) == 0) {
				SetStatus("before read_obj_from_file 2", NULL);
				read_obj_from_file(obj, obj_f);
			}
			else {
				fread_note_error();
				if(!fread_is_quiet()) {
				mudlog(LOG_ERROR,
					   "Cannot seek obj file at %l for obj n. %d(%d) in "
					   "read_object (%s).", obj_index[nr].pos, nr,
					   obj_index[nr].iVNum, __FILE__);
				}
				free(obj);
				return NULL;
			}
		}
	}
	else {
		SetStatus("before clone_obj_to_obj", NULL);
		/* data for object present */
		clone_obj_to_obj(obj, (struct obj_data*) obj_index[nr].data);
	}

	SetStatus("before inzializing object", NULL);

	obj->in_room = NOWHERE;
	obj->next_content = 0;
	obj->carried_by = 0;
	obj->equipped_by = 0;
	obj->eq_pos = -1;
	obj->in_obj = 0;
	obj->contains = 0;
	obj->item_number = nr;
	obj->in_obj = 0;

	obj->next = object_list;
	object_list = obj;

	obj_index[nr].number++;

	obj_count++;

	total_obc += bc;

	// se l'oggetto e' un premio di una quest setto il bit solo se il caricamento e' 'REAL'
	if(type == REAL)
	{
		if(IsQuestItem(obj))
		{
			if(!IS_SET(obj->obj_flags.extra_flags2, ITEM2_QUEST))
			{
				SET_BIT(obj->obj_flags.extra_flags2, ITEM2_QUEST);
			}
		}
	}

	/* PERSONAL / ED* da file objects: owner in campo, keyword senza ED* in RAM. */
	hydrate_personal_owner_from_ed(obj, true);

	SetStatus("ending read_object", NULL);

	return (obj);
}

#define ZO_DEAD  999

/* update zone ages, queue for reset if necessary, and dequeue when possible */
void zone_update() {
	int i;
	struct reset_q_element* update_u, *temp, *tmp2;

	/* enqueue zones */

	for(i = 0; i <= top_of_zone_table; i++) {
		if(zone_table[i].start) {
			if(zone_table[i].age < zone_table[i].lifespan
					&& zone_table[i].reset_mode) {

				(zone_table[i].age)++;
			}
			else if(zone_table[i].age < ZO_DEAD
					&& zone_table[i].reset_mode) {

				/* enqueue zone */

				CREATE(update_u, struct reset_q_element, 1);

				update_u->zone_to_reset = i;
				update_u->next = 0;

				if(!gReset_q.head) {
					gReset_q.head = gReset_q.tail = update_u;
				}
				else {
					gReset_q.tail->next = update_u;
					gReset_q.tail = update_u;
				}

				zone_table[i].age = ZO_DEAD;
			}
		}
	}

	/* dequeue zones (if possible) and reset */

	for(update_u = gReset_q.head; update_u; update_u = tmp2) {
		if(update_u->zone_to_reset > top_of_zone_table) {

			/*  this may or may not work */
			/*  may result in some lost memory, but the loss is not signifigant
			 *   over the short run
			 */
			update_u->zone_to_reset = 0;
			update_u->next = 0;
		}
		tmp2 = update_u->next;

		if(IS_SET(zone_table[update_u->zone_to_reset].reset_mode, ZONE_ALWAYS)
				|| (IS_SET(zone_table[update_u->zone_to_reset].reset_mode,
						   ZONE_EMPTY)
					&& is_empty(update_u->zone_to_reset))) {
			SetStatus("Before reset_zone", NULL);
			reset_zone(update_u->zone_to_reset);
			SetStatus("After reset_zone", NULL);
			/* dequeue */

			if(update_u == gReset_q.head) {
				gReset_q.head = gReset_q.head->next;
			}
			else {
				for(temp = gReset_q.head; temp->next != update_u;
						temp = temp->next)
					;

				if(!update_u->next) {
					gReset_q.tail = temp;
				}

				temp->next = update_u->next;
			}
			free(update_u);
		}
	}
}

#if 0

typedef struct tagZoneCommand {
	int nCmdNo;

} ZoneCommand;

void ExecuteZoneCommand(ZoneCommand* pZC, NumberType NT) {

}
#endif

namespace {

/**
 * Resolve container for zone-reset P without scanning global object_list.
 * Prefers the last O/G/E/P context (last_cont), then children / ancestors so
 * nested and sibling P chains work, without filling PG-held same-vnum bags.
 */
[[nodiscard]] obj_data* resolve_reset_container(obj_data* const last, const int rnum) {
	if(last == nullptr) {
		return nullptr;
	}
	if(last->item_number == rnum) {
		return last;
	}
	for(obj_data* t = last->contains; t != nullptr; t = t->next_content) {
		if(t->item_number == rnum) {
			return t;
		}
	}
	for(obj_data* outer = last->in_obj; outer != nullptr; outer = outer->in_obj) {
		if(outer->item_number == rnum) {
			return outer;
		}
		for(obj_data* t = outer->contains; t != nullptr; t = t->next_content) {
			if(t->item_number == rnum) {
				return t;
			}
		}
	}
	return nullptr;
}

/** Stato del reset di una zona condiviso fra le righe. */
struct ResetCtx {
	char_data* master = nullptr;   /* capo per le C fuori catena */
	char_data* last_mob = nullptr; /* mob a cui vanno G/E/H/F/Z */
	/* Ultimo oggetto caricato da O/G/E (contenitore atteso dai P successivi).
	 * Non usare get_obj_num: prende il primo vnum in object_list e puo' riempire
	 * forziere/borse gia' in mano ai PG al reset zona (es. Mordor 37129). */
	obj_data* last_cont = nullptr;
	bool last_ok = true;     /* l'ultima riga e' riuscita (righe con if_flag) */
	int loads = 0;           /* mob caricati in questo reset */
	bool cap_logged = false; /* tetto di sicurezza gia' segnalato */
};

/** Tetto di sicurezza ai mob caricati in un solo reset di zona. */
constexpr int kMaxResetLoads = 20000;
/** NICE_LIMITED: il max degli oggetti nei reset vale il doppio. */
constexpr bool kNiceLimited = NICE_LIMITED;

[[nodiscard]] bool is_mob_line(const reset_com& cmd) {
	return cmd.command == 'M' || cmd.command == 'C';
}

/** Stato per SetStatus: "<if_flag arg1 arg2 arg3 arg4>". */
[[nodiscard]] std::string reset_status(const reset_com& cmd) {
	return "<" + std::to_string(cmd.if_flag ? 1 : 0) + " " + std::to_string(cmd.arg1) + " " +
		   std::to_string(cmd.arg2) + " " + std::to_string(cmd.arg3) + " " +
		   std::to_string(cmd.arg4) + ">";
}

void set_reset_status(const reset_com& cmd) {
	const std::string what = std::string("Command ") + cmd.command;
	const std::string status = reset_status(cmd);
	SetStatus(what.c_str(), status.c_str());
}

/** Oggetti per cui il max dei reset vale com'e' scritto, senza il doppio. */
constexpr int kUniqueObjects[] = {
	8511 /* scaglia del Leviatano */
};

/** Oggetto (O/P/G/E) sotto il suo max nel mondo (arg2, 0 = nessuno). */
[[nodiscard]] bool obj_under_world_max(const reset_com& cmd) {
	if(cmd.arg2 == 0) {
		return true;
	}
	const bool unique = std::find(std::begin(kUniqueObjects), std::end(kUniqueObjects),
								  obj_index[cmd.arg1].iVNum) != std::end(kUniqueObjects);
	const int limit = (kNiceLimited && cmd.arg2 > 0 && !unique) ? cmd.arg2 * 2 : cmd.arg2;
	return obj_index[cmd.arg1].number < limit;
}

/** Chiave unica (max 1) gia' presente nel mondo: la copia appena letta va distrutta.
 *  type_flag e' un tipo, non una maschera: si confronta, non si usa IS_SET. */
[[nodiscard]] bool duplicate_key(const obj_data& obj, const reset_com& cmd) {
	return ITEM_TYPE(&obj) == ITEM_KEY && cmd.arg2 == 1 &&
		   obj_index[cmd.arg1].number > 1;
}

/** Oggetto da caricare per O/P/G/E: numero valido e sotto il max del mondo. */
[[nodiscard]] bool obj_loadable(const reset_com& cmd) {
	return cmd.arg1 >= 0 && obj_under_world_max(cmd);
}

/** Razza del mob fra quelle tollerate nella zona (come sempre, senza uscire dall'array). */
void note_zone_race(const int zone, const char_data& mob) {
	const int race = GET_RACE(&mob);
	if(race <= RACE_GNOME) {
		return;
	}
	auto& races = zone_table[zone].races;
	const char code = static_cast<char>(race);
	const std::size_t len = static_cast<std::size_t>(
		std::find(std::begin(races), std::end(races), '\0') - std::begin(races));
	if(std::string_view(races, len).find(code) != std::string_view::npos ||
	   len + 1 >= std::size(races)) {
		return;
	}
	races[len] = code;
	races[len + 1] = '\0';
}

/* Z: l'ultimo mob appartiene a questa zona. */
void reset_set_zone(const ResetCtx& ctx, const int zone) {
	if(ctx.last_mob != nullptr) {
		ctx.last_mob->specials.zone = zone;
		note_zone_race(zone, *ctx.last_mob);
	}
}

/* O: oggetto in una stanza. */
void reset_obj_to_room(ResetCtx& ctx, const int zone, const reset_com& cmd) {
	ctx.last_cont = nullptr;
	ctx.last_ok = false;
	if(!obj_loadable(cmd)) {
		return;
	}
	room_data* const rp = cmd.arg3 >= 0 ? real_roomp(cmd.arg3) : nullptr;
	if(rp == nullptr) {
		mudlog(LOG_ERROR, "O Cannot find room #%d in zone %s", cmd.arg3, zone_table[zone].name);
		return;
	}
	const int in_room = ObjRoomCount(cmd.arg1, rp);
	if((cmd.arg4 != 0 && in_room >= cmd.arg4) || (cmd.arg2 != 0 && in_room >= cmd.arg2)) {
		return;
	}
	obj_data* const obj = read_object(cmd.arg1, REAL);
	if(obj == nullptr) {
		return;
	}
	if(duplicate_key(*obj, cmd)) {
		extract_obj(obj);
		return;
	}
	obj_to_room(obj, cmd.arg3);
	ctx.last_cont = obj;
	ctx.last_ok = true;
}

/* P: oggetto dentro un contenitore del contesto (ultimo O/G/E/P). */
void reset_obj_to_obj(ResetCtx& ctx, const int zone, const reset_com& cmd) {
	obj_data* const cont = resolve_reset_container(ctx.last_cont, cmd.arg3);
	if(!obj_loadable(cmd) || cont == nullptr) {
		/* Non toccare last_ok: i P successivi con if_flag devono continuare
		 * (fallimento tipico = cap mondo o container non nel contesto reset). */
		return;
	}
	obj_data* const obj = read_object(cmd.arg1, REAL);
	if(obj == nullptr) {
		return;
	}
	if(duplicate_key(*obj, cmd)) {
		extract_obj(obj);
		/* Come su HEAD: restiamo nel ramo "letto" senza spezzare la catena. */
		ctx.last_ok = true;
		return;
	}
	if(ITEM_TYPE(cont) != ITEM_CONTAINER) {
		const int cont_vnum = cont->item_number >= 0 ? obj_index[cont->item_number].iVNum : -1;
		const int put_vnum = obj->item_number >= 0 ? obj_index[obj->item_number].iVNum : -1;
		const std::string_view cont_name =
			cont->short_description != nullptr ? cont->short_description : "?";
		mudlog(LOG_ERROR, "zone %s cmd P: refuse put obj #%d into non-container '%s' (vnum %d)",
			   zone_table[zone].name, put_vnum, cont_name, cont_vnum);
		extract_obj(obj);
		/* Contesto P rotto: non riempire altri non-container. */
		ctx.last_cont = nullptr;
		ctx.last_ok = false;
		return;
	}
	obj_to_obj(obj, cont);
	/* nesting: P successivi nel bag appena messo; sibling: resta il contenitore esterno */
	ctx.last_cont = ITEM_TYPE(obj) == ITEM_CONTAINER ? obj : cont;
	ctx.last_ok = true;
}

/* G: oggetto nell'inventario dell'ultimo mob. */
void reset_obj_to_char(ResetCtx& ctx, const reset_com& cmd) {
	if(!obj_loadable(cmd) || ctx.last_mob == nullptr) {
		return;
	}
	obj_data* const obj = read_object(cmd.arg1, REAL);
	if(obj == nullptr) {
		return;
	}
	if(duplicate_key(*obj, cmd)) {
		extract_obj(obj);
		return;
	}
	obj_to_char(obj, ctx.last_mob);
	if(ITEM_TYPE(obj) == ITEM_CONTAINER) {
		ctx.last_cont = obj;
	}
}

/* E: oggetto indossato dall'ultimo mob nella posizione arg3. */
void reset_obj_equip(ResetCtx& ctx, const int zone, const int cmd_no, const reset_com& cmd) {
	if(!obj_loadable(cmd) || ctx.last_mob == nullptr) {
		return;
	}
	obj_data* const obj = read_object(cmd.arg1, REAL);
	if(obj == nullptr) {
		return;
	}
	char_data& mob = *ctx.last_mob;
	const bool pos_ok = cmd.arg3 >= 0 &&
						static_cast<std::size_t>(cmd.arg3) < std::size(mob.equipment);
	if(!pos_ok || mob.equipment[cmd.arg3] != nullptr) {
		mudlog(LOG_ERROR, "eq error - zone %d, cmd %d, item %d, mob %d, loc %d in zone %s\n",
			   zone, cmd_no, obj_index[cmd.arg1].iVNum, mob_index[mob.nr].iVNum, cmd.arg3,
			   zone_table[zone].name);
		/* Slot gia' occupato: l'oggetto non e' da nessuna parte, ma e'
		 * in object_list e conta nei limiti del vnum. */
		extract_obj(obj);
		return;
	}
	if(duplicate_key(*obj, cmd)) {
		extract_obj(obj);
		return;
	}
	equip_char(&mob, obj, cmd.arg3);
	if(ITEM_TYPE(obj) == ITEM_CONTAINER) {
		ctx.last_cont = obj;
	}
}

/* D: stato di una porta (0 aperta, 1 chiusa, 2 chiusa a chiave). */
void reset_door(const int zone, const int cmd_no, const reset_com& cmd) {
	room_data* const rp = real_roomp(cmd.arg1);
	const bool dir_ok = cmd.arg2 >= 0 && rp != nullptr &&
						static_cast<std::size_t>(cmd.arg2) < std::size(rp->dir_option);
	room_direction_data* const door = dir_ok ? rp->dir_option[cmd.arg2] : nullptr;
	if(door == nullptr) {
		/* that exit doesn't exist anymore */
		mudlog(LOG_ERROR, "Exit error - zone %d, cmd %d, loc %d", zone, cmd_no, cmd.arg1);
		return;
	}
	if(!IS_SET(door->exit_info, EX_ISDOOR)) {
		mudlog(LOG_ERROR, "Door error - zone %d, cmd %d, loc %d (fixed) in %s", zone, cmd_no,
			   cmd.arg1, zone_table[zone].name);
		SET_BIT(door->exit_info, EX_ISDOOR);
	}
	switch(cmd.arg3) {
	case 0:
		REMOVE_BIT(door->exit_info, EX_LOCKED);
		REMOVE_BIT(door->exit_info, EX_CLOSED);
		break;
	case 1:
		SET_BIT(door->exit_info, EX_CLOSED);
		REMOVE_BIT(door->exit_info, EX_LOCKED);
		break;
	case 2:
		SET_BIT(door->exit_info, EX_LOCKED);
		SET_BIT(door->exit_info, EX_CLOSED);
		break;
	default:
		break;
	}
}

/** Righe non mob (O/P/G/E/H/F/Z/D). */
void exec_reset_line(ResetCtx& ctx, const int zone, const int cmd_no) {
	const reset_com& cmd = zone_table[zone].cmd[cmd_no];
	set_reset_status(cmd);
	switch(cmd.command) {
	case 'Z':
		reset_set_zone(ctx, zone);
		break;
	case 'O':
		reset_obj_to_room(ctx, zone, cmd);
		break;
	case 'P':
		reset_obj_to_obj(ctx, zone, cmd);
		break;
	case 'G':
		reset_obj_to_char(ctx, cmd);
		break;
	case 'H': /* hatred to char */
		if(ctx.last_mob != nullptr) {
			AddHatred(ctx.last_mob, cmd.arg1, cmd.arg2);
		}
		break;
	case 'F': /* fear to char */
		if(ctx.last_mob != nullptr) {
			AddFears(ctx.last_mob, cmd.arg1, cmd.arg2);
		}
		break;
	case 'E':
		reset_obj_equip(ctx, zone, cmd_no, cmd);
		break;
	case 'D':
		reset_door(zone, cmd_no, cmd);
		break;
	default:
		mudlog(LOG_ERROR, "Undef cmd '%c' in reset: zone %s cmd# %d\n\r", cmd.command,
			   zone_table[zone].name, cmd_no);
		break;
	}
}

/** Carica un mob per la riga M (nella stanza arg3) o C (dal capo owner, che
 *  segue). arg1 e' gia' il numero reale (renum_zone_table); il sesto campo
 *  (arg4) e' il tetto per stanza. nullptr se non si puo'. */
[[nodiscard]] char_data* load_reset_mob(ResetCtx& ctx, const int zone, const int cmd_no,
		char_data* const owner) {
	const reset_com& cmd = zone_table[zone].cmd[cmd_no];
	const int mob_rnum = cmd.arg1;
	if(ctx.loads >= kMaxResetLoads) {
		if(!ctx.cap_logged) {
			ctx.cap_logged = true;
			mudlog(LOG_ERROR, "reset zone %s: more than %d mobs in one reset, stop",
				   zone_table[zone].name, kMaxResetLoads);
		}
		return nullptr;
	}
	if(mob_rnum < 0 || CheckKillFile(mob_index[mob_rnum].iVNum) != 0) {
		return nullptr;
	}
	const bool is_m = cmd.command == 'M';
	if(!is_m && owner == nullptr) {
		return nullptr;
	}
	const int room = is_m ? cmd.arg3 : owner->in_room;
	room_data* const rp = real_roomp(room);
	if(rp == nullptr) {
		if(is_m) {
			mudlog(LOG_ERROR, "M Cannot find room #%d in zone %s", room, zone_table[zone].name);
		}
		return nullptr;
	}
	if((cmd.arg4 != 0 && MobRoomCount(mob_rnum, rp) >= cmd.arg4) // Room cap
			|| fighting_in_room(room) != 0) { // Combattimento in corso
		return nullptr;
	}
	char_data* const mob = read_mobile(mob_rnum, REAL);
	if(mob == nullptr) {
		return nullptr;
	}
	++ctx.loads;
	mob->specials.zone = zone;
	char_to_room(mob, room);
	if(is_m) {
		if(IS_SET(mob->specials.act, ACT_SENTINEL)) {
			mob->lStartRoom = room;
		}
	}
	else {
		/* add the charm bit to the dude.  */
		add_follower(mob, owner);
		SET_BIT(mob->specials.affected_by, AFF_CHARM);
		SET_BIT(mob->specials.act, cmd.arg3);
	}
	note_zone_race(zone, *mob);
	return mob;
}

[[nodiscard]] char_data* process_mob_line(ResetCtx& ctx, int zone, int line_no, char_data* owner);

/** Un orfano puo' raggiungere il nuovo capo: e' in una stanza, non combatte,
 *  non cavalca e non e' cavalcato (altrimenti resta orfano fino a un altro reset). */
[[nodiscard]] bool orphan_can_join(const char_data& orphan) {
	return orphan.in_room != NOWHERE && orphan.specials.fighting == nullptr &&
		   MOUNTED(&orphan) == nullptr && RIDDEN(&orphan) == nullptr;
}

/** L'orfano adottato raggiunge il nuovo capo, se e' altrove. */
void orphan_join_master(char_data& orphan, char_data& master) {
	if(orphan.in_room == master.in_room) {
		return;
	}
	act("$n si allontana in fretta, richiamat$b da qualcuno.", TRUE, &orphan, nullptr, nullptr,
		TO_ROOM);
	char_from_room(&orphan);
	char_to_room(&orphan, master.in_room);
	act("$n arriva di corsa e si mette al fianco di $N.", TRUE, &orphan, nullptr, &master,
		TO_ROOM);
}

/** Righe della catena che appartengono all'istanza inst della riga line_no:
 *  i mob dipendenti sempre (si ricaricano quelli che mancano a inst), le
 *  altre righe (G/E/P/O/H/F/Z/D) solo se inst e' appena nato (fresh), cosi'
 *  a un mob gia' vivo non si ridanno oggetti. */
void process_owned_lines(ResetCtx& ctx, const int zone, const int line_no, char_data& inst,
		const bool fresh) {
	const reset_com* const cmds = zone_table[zone].cmd;
	ctx.last_ok = true;
	/* Ogni istanza parte senza contenitore: se il G/E della sua borsa fallisce,
	 * i P non devono finire nella borsa del mob precedente. */
	ctx.last_cont = nullptr;
	for(int j = line_no + 1; cmds[j].command != 'S' && cmds[j].if_flag; ++j) {
		if(zone_slots::owner_of(cmds[j]) != line_no) {
			continue;
		}
		if(is_mob_line(cmds[j])) {
			(void)process_mob_line(ctx, zone, j, &inst);
			/* la catena del dipendente non lascia il suo contenitore a inst */
			ctx.last_cont = nullptr;
		}
		else if(fresh) {
			ctx.last_mob = &inst;
			if(ctx.last_ok) {
				exec_reset_line(ctx, zone, j);
			}
		}
	}
}

/** Riga M/C: prima i mob vivi della riga (solo i loro dipendenti mancanti),
 *  poi gli orfani, poi i posti liberi, ognuno con tutta la sua catena.
 *  owner = istanza del proprietario per le righe dipendenti, capo per le C
 *  fuori catena, nullptr per le M capo. Restituisce l'ultimo mob caricato. */
char_data* process_mob_line(ResetCtx& ctx, const int zone, const int line_no,
		char_data* const owner) {
	const reset_com& line = zone_table[zone].cmd[line_no];
	set_reset_status(line);
	const bool dependent = zone_slots::owner_of(line) >= 0;
	if(dependent && owner == nullptr) {
		return nullptr;
	}
	const std::vector<char_data*> alive =
		dependent ? zone_slots::dependent_members(*owner, line_no) : zone_slots::line_members(line);
	/* vivi: solo i dipendenti che mancano, niente oggetti; un mob che segue
	 * qualcuno (charmato, pet) non riceve rinforzi */
	for(char_data* const inst : alive) {
		if(inst->master == nullptr) {
			process_owned_lines(ctx, zone, line_no, *inst, false);
		}
	}
	int missing = line.spawn_max - static_cast<int>(alive.size());
	/* poi gli orfani della riga (capo morto): niente oggetti; raggiungono
	 * il nuovo capo (C e M) e le C tornano a seguirlo */
	if(dependent && missing > 0 && real_roomp(owner->in_room) != nullptr) {
		const std::vector<char_data*> adopted =
			zone_slots::adopt_orphans(*owner, zone, line_no, missing, &orphan_can_join);
		for(char_data* const orphan : adopted) {
			orphan_join_master(*orphan, *owner);
			if(line.command == 'C') {
				add_follower(orphan, owner);
				SET_BIT(orphan->specials.affected_by, AFF_CHARM);
			}
			process_owned_lines(ctx, zone, line_no, *orphan, false);
		}
		missing -= static_cast<int>(adopted.size());
	}
	char_data* last = nullptr;
	for(int k = 0; k < missing; ++k) {
		char_data* const mob = load_reset_mob(ctx, zone, line_no, owner);
		if(mob == nullptr) {
			break;
		}
		if(dependent) {
			zone_slots::add_dependent(*owner, zone, line_no, *mob);
		}
		else {
			zone_slots::add_line_member(zone, line_no, *mob);
		}
		last = mob;
		process_owned_lines(ctx, zone, line_no, *mob, true);
	}
	return last;
}

} // namespace

/* execute the reset command table of a given zone */
void reset_zone(int zone) {
	zone_data& zd = zone_table[zone];
	const int bottom = zone != 0 ? zone_table[zone - 1].top + 1 : 0;
	zd.bottom = bottom;
	const std::string_view phase = zd.start == 0 ? "initialization" : "reset";
	mudlog(LOG_CHECK, "Run time %s of zone %s (%d), rooms (%d-%d)", phase, zd.name, zone, bottom,
		   zd.top);

	if(zd.cmd == nullptr) {
		return;
	}

	ResetCtx ctx{};
	const reset_com* const cmds = zd.cmd;
	for(int cmd_no = 0; cmds[cmd_no].command != 'S'; ++cmd_no) {
		const reset_com& cmd = cmds[cmd_no];
		/* righe della catena di un mob: le esegue process_mob_line */
		if(zone_slots::owner_of(cmd) >= 0) {
			continue;
		}
		if(!ctx.last_ok && cmd.if_flag) {
			continue;
		}
		if(is_mob_line(cmd)) {
			char_data* const owner = cmd.command == 'C' ? ctx.master : nullptr;
			char_data* const last = process_mob_line(ctx, zone, cmd_no, owner);
			ctx.last_mob = last;
			ctx.last_cont = nullptr;
			if(cmd.command == 'M') {
				ctx.master = last;
			}
			ctx.last_ok = last != nullptr;
		}
		else {
			exec_reset_line(ctx, zone, cmd_no);
		}
	}

	zd.age = 0;
	zd.start = 1;
	SetStatus("Out of loop");
}


/* for use in reset_zone; return TRUE if zone 'nr' is free of PC's  */
int is_empty(int zone_nr) {
	struct descriptor_data* i;

	for(i = descriptor_list; i; i = i->next)
		if(!i->connected)
			if(real_roomp(i->character->in_room)->zone == zone_nr) {
				return (0);
			}

	return (1);
}

/*************************************************************************
 *  stuff related to the save/load player system                                                           *
 *********************************************************************** */

/* Load a char, TRUE if loaded, FALSE if not */
int load_char(const char* name, struct char_file_u* char_element) {
	FILE* fl;
	struct stat fileinfo;
	char szFileName[41];
	long filesize = 0;

	snprintf(szFileName, sizeof(szFileName)-1,"%s/%s.dat", PLAYERS_DIR, lower(name));
	if((fl = fopen(szFileName, "r")) != NULL) {
		if(stat(szFileName, &fileinfo)) {
			filesize = fileinfo.st_size;
		}
		else {
			filesize = 999999;
		}
		char_element->agemod = 0;
		fread(char_element, MIN(filesize, sizeof(struct char_file_u)), 1, fl);
		fclose(fl);
		/* Campi append-only assenti nei .dat vecchi. */
		if(filesize < static_cast<long>(offsetof(struct char_file_u, edit_pool) +
										sizeof(char_element->edit_pool))) {
			std::memset(&char_element->edit_pool, 0, sizeof(char_element->edit_pool));
		}
		if(filesize < static_cast<long>(offsetof(struct char_file_u, combat_view) +
										sizeof(char_element->combat_view))) {
			char_element->combat_view = 0;
		}
		/*
		 **  Kludge for ressurection
		 */
		char_element->talks[2] = FALSE; /* they are not dead */
		/* Spellfail e resistenze editpool non sono nel .dat. */
		remember_spellfail(char_element->name, sizeof(char_element->name), 0, 0);
		remember_resist_edit(char_element->name, sizeof(char_element->name),
							 ResistEditSnap{});
		g_resist_edit_persisted.erase(resist_persist_key(std::string_view(
			char_element->name, strnlen(char_element->name, sizeof(char_element->name)))));
		return TRUE;
	}
	else {
		return FALSE;
	}
}

/* Load character from MySQL character_* into char_file_u. */
int load_char_mysql(const char* name, struct char_file_u* char_element) {
#if !USE_MYSQL
	(void)name;
	(void)char_element;
	return FALSE;
#else
	if(!name || !*name || !char_element) {
		return FALSE;
	}

	*char_element = char_file_u {};

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return FALSE;
	}

	DB* db = Sql::getMysql();
	odb::transaction t(db->begin());
	t.tracer(logTracer);

	const std::string toon_id = std::to_string(pg->id);
	MYSQL_RES* res = nullptr;

	const std::string core_stats_sql =
		"SELECT "
		"cc.class_primary, cc.sex, cc.race, cc.birth, cc.played, cc.weight, cc.height, "
		"cc.hometown, cc.description, cc.talks_0, cc.talks_1, cc.talks_2, "
		"cc.speaks, cc.user_flags, cc.extra_flags, cc.age_modifier, cc.authcode, "
		"cc.wimpy_level, cc.load_room, cc.start_room, cc.spells_to_learn, cc.alignment, "
		"cc.act, cc.affected_by, cc.affected_by2, cc.last_logon, "
		"cc.condition_drunk, cc.condition_full, cc.condition_thirst, "
		"cc.save_throw_0, cc.save_throw_1, cc.save_throw_2, cc.save_throw_3, "
		"cc.save_throw_4, cc.save_throw_5, cc.save_throw_6, cc.save_throw_7, cc.combat_view, "
		"cs.str, cs.str_add, cs.intel, cs.wis, cs.dex, cs.con, cs.chr, cs.extra, cs.extra2, "
		"cs.mana, cs.max_mana, cs.mana_gain, cs.hit, cs.max_hit, cs.hit_gain, "
		"cs.move, cs.max_move, cs.move_gain, cs.p_rune_dei, cs.points_extra1, cs.points_extra2, "
		"cs.points_extra3, cs.armor, cs.gold, cs.bank_gold, cs.exp, cs.true_exp, "
		"cs.extra_dual, cs.hitroll, cs.damroll, cs.libero, "
		"cs.edit_hp, cs.edit_mana, cs.edit_move, cs.edit_hp_regen, cs.edit_mana_regen, "
		"cs.edit_move_regen, cs.overedit_hp, cs.overedit_mana, cs.overedit_move, "
		"cs.overedit_hp_regen, cs.overedit_mana_regen, cs.overedit_move_regen, "
		"cs.edit_spellfail, cs.overedit_spellfail, cs.overedit_dispel_bonus, "
		"cs.edit_pool_migrated "
		"FROM character_core cc "
		"INNER JOIN character_stats cs ON cs.toon_id = cc.toon_id "
		"WHERE cc.toon_id = " + toon_id + " LIMIT 1";

	if(!mysql_query_select(db, core_stats_sql, res) || !res) {
		t.commit();
		return FALSE;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	if(!row) {
		mysql_free_result(res);
		t.commit();
		return FALSE;
	}

	int c = 0;
	char_file_u& st = *char_element;

	st.iClass = static_cast<int>(sql_to_ll(row[c++]));
	st.sex = static_cast<ubyte>(sql_to_ll(row[c++]));
	st.race = static_cast<int>(sql_to_ll(row[c++]));
	st.birth = static_cast<unsigned int>(sql_to_ll(row[c++]));
	st.played = static_cast<int>(sql_to_ll(row[c++]));
	st.weight = static_cast<unsigned int>(sql_to_ll(row[c++]));
	st.height = static_cast<unsigned int>(sql_to_ll(row[c++]));
	st.hometown = static_cast<sh_int>(sql_to_ll(row[c++]));
	std::snprintf(st.description, sizeof(st.description), "%s", row[c++] ? row[c - 1] : "");
	st.talks[0] = (sql_to_ll(row[c++]) != 0);
	st.talks[1] = (sql_to_ll(row[c++]) != 0);
	st.talks[2] = (sql_to_ll(row[c++]) != 0);
	st.speaks = static_cast<int>(sql_to_ll(row[c++]));
	st.user_flags = static_cast<int>(sql_to_ll(row[c++]));
	st.extra_flags = static_cast<int>(sql_to_ll(row[c++]));
	st.agemod = static_cast<int>(sql_to_ll(row[c++]));
	std::snprintf(st.authcode, sizeof(st.authcode), "%s", row[c++] ? row[c - 1] : "");
	const int wimpy = static_cast<int>(sql_to_ll(row[c++]));
	std::snprintf(st.WimpyLevel, sizeof(st.WimpyLevel), "%03d", std::clamp(wimpy, 0, 999));
	st.load_room = encode_sh_room(sql_to_ll(row[c++])); /* DB: vnum vero; struct: sh_int */
	st.startroom = static_cast<int>(sql_to_ll(row[c++]));
	st.spells_to_learn = static_cast<byte>(sql_to_ll(row[c++]));
	st.alignment = static_cast<int>(sql_to_ll(row[c++]));
	st.act = static_cast<unsigned int>(sql_to_ll(row[c++]));
	st.affected_by = static_cast<unsigned int>(sql_to_ll(row[c++]));
	st.affected_by2 = static_cast<unsigned int>(sql_to_ll(row[c++]));
	st.last_logon = static_cast<unsigned int>(sql_to_ll(row[c++]));
	st.conditions[0] = static_cast<int>(sql_to_ll(row[c++]));
	st.conditions[1] = static_cast<int>(sql_to_ll(row[c++]));
	st.conditions[2] = static_cast<int>(sql_to_ll(row[c++]));
	for(int i = 0; i < MAX_SAVES; ++i) {
		st.apply_saving_throw[i] = static_cast<sh_int>(sql_to_ll(row[c++]));
	}
	st.combat_view = static_cast<int>(sql_to_ll(row[c++]));
	st.abilities.str = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.abilities.str_add = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.abilities.intel = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.abilities.wis = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.abilities.dex = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.abilities.con = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.abilities.chr = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.abilities.extra = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.abilities.extra2 = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.points.mana = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.max_mana = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.mana_gain = static_cast<ubyte>(sql_to_ll(row[c++]));
	st.points.hit = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.max_hit = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.hit_gain = static_cast<ubyte>(sql_to_ll(row[c++]));
	st.points.move = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.max_move = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.move_gain = static_cast<ubyte>(sql_to_ll(row[c++]));
	st.points.pRuneDei = static_cast<ush_int>(sql_to_ll(row[c++]));
	st.points.extra1 = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.extra2 = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.extra3 = static_cast<ubyte>(sql_to_ll(row[c++]));
	st.points.armor = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.points.gold = static_cast<int>(sql_to_ll(row[c++]));
	st.points.bankgold = static_cast<int>(sql_to_ll(row[c++]));
	st.points.exp = static_cast<int>(sql_to_ll(row[c++]));
	st.points.true_exp = static_cast<int>(sql_to_ll(row[c++]));
	st.points.extra_dual = static_cast<int>(sql_to_ll(row[c++]));
	st.points.hitroll = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.points.damroll = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.points.libero = static_cast<sbyte>(sql_to_ll(row[c++]));
	st.edit_pool.edit_hp = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.edit_mana = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.edit_move = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.edit_hp_regen = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.edit_mana_regen = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.edit_move_regen = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.overedit_hp = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.overedit_mana = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.overedit_move = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.overedit_hp_regen = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.overedit_mana_regen = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.overedit_move_regen = static_cast<sh_int>(sql_to_ll(row[c++]));
	const sh_int loaded_edit_spellfail = static_cast<sh_int>(sql_to_ll(row[c++]));
	const sh_int loaded_overedit_spellfail = static_cast<sh_int>(sql_to_ll(row[c++]));
	const sh_int loaded_overedit_dispel_bonus = static_cast<sh_int>(sql_to_ll(row[c++]));
	st.edit_pool.migrated = static_cast<ubyte>(sql_to_ll(row[c++]));

	mysql_free_result(res);
	res = nullptr;

	std::snprintf(st.name, sizeof(st.name), "%s", pg->name.c_str());
	remember_spellfail(st.name, sizeof(st.name), loaded_edit_spellfail,
					   loaded_overedit_spellfail, loaded_overedit_dispel_bonus);
	{
		/* Resistenze editpool: edit_value/overedit_value. */
		ResistEditSnap rs;
		const std::string res_sql =
			"SELECT damage_type, edit_value, overedit_value FROM character_resistance "
			"WHERE toon_id = " + toon_id +
			" AND (edit_value <> 0 OR overedit_value <> 0)";
		if(mysql_query_select(db, res_sql, res) && res) {
			while((row = mysql_fetch_row(res)) != nullptr) {
				const auto bit = static_cast<unsigned>(sql_to_ll(row[0]));
				if(bit == 0u || (bit & (bit - 1u)) != 0u) {
					continue;
				}
				std::size_t slot = 0;
				for(unsigned b = bit; b > 1u; b >>= 1) {
					++slot;
				}
				if(slot >= rs.edit.size()) {
					continue;
				}
				rs.edit[slot] = static_cast<sh_int>(std::clamp<long long>(
					sql_to_ll(row[1]), -100, 100));
				rs.over[slot] = static_cast<sh_int>(std::clamp<long long>(
					sql_to_ll(row[2]), -100, 100));
			}
			mysql_free_result(res);
			res = nullptr;
			g_resist_edit_persisted[resist_persist_key(pg->name)] = rs;
		}
		else {
			/* Lettura fallita: nessuno snapshot "DB", cosi' il save non
			 * scambia lo zero in memoria per una cancellazione. */
			g_resist_edit_persisted.erase(resist_persist_key(pg->name));
			mudlog(LOG_SYSERR, "load_char_mysql: character_resistance edit read failed for %s",
				   pg->name.c_str());
		}
		remember_resist_edit(st.name, sizeof(st.name), rs);
	}
	std::snprintf(st.title, sizeof(st.title), "%s", pg->title.c_str());
	/* st.pwd resta vuoto: la password vive solo in toon.password */

	const std::string classes_sql =
		"SELECT class_index, level FROM character_classes WHERE toon_id = " + toon_id;
	if(mysql_query_select(db, classes_sql, res) && res) {
		while((row = mysql_fetch_row(res)) != nullptr) {
			const int idx = static_cast<int>(sql_to_ll(row[0], -1));
			const int lvl = static_cast<int>(sql_to_ll(row[1]));
			if(idx >= 0 && idx < ABS_MAX_CLASS) {
				st.level[idx] = static_cast<ubyte>(std::clamp(lvl, 0, 255));
			}
		}
		mysql_free_result(res);
		res = nullptr;
	}

	const std::string skills_sql =
		"SELECT skill_id, learned, flags, special, nummem FROM character_skills WHERE toon_id = " +
		toon_id;
	if(mysql_query_select(db, skills_sql, res) && res) {
		while((row = mysql_fetch_row(res)) != nullptr) {
			const int skill_id = static_cast<int>(sql_to_ll(row[0], -1));
			if(skill_id >= 0 && skill_id < MAX_SKILLS) {
				st.skills[skill_id].learned = static_cast<ubyte>(sql_to_ll(row[1]));
				st.skills[skill_id].flags = static_cast<byte>(sql_to_ll(row[2]));
				st.skills[skill_id].special = static_cast<byte>(sql_to_ll(row[3]));
				st.skills[skill_id].nummem = static_cast<byte>(sql_to_ll(row[4]));
			}
		}
		mysql_free_result(res);
		res = nullptr;
	}

	const std::string affects_sql =
		"SELECT slot, type, duration, modifier, location, bitvector "
		"FROM character_affects WHERE toon_id = " +
		toon_id + " AND duration > 0";
	if(mysql_query_select(db, affects_sql, res) && res) {
		while((row = mysql_fetch_row(res)) != nullptr) {
			const int slot = static_cast<int>(sql_to_ll(row[0], -1));
			if(slot >= 0 && slot < MAX_AFFECT) {
				st.affected[slot].type = static_cast<short>(sql_to_ll(row[1]));
				st.affected[slot].duration = static_cast<sh_int>(sql_to_ll(row[2]));
				st.affected[slot].modifier = static_cast<int>(sql_to_ll(row[3]));
				st.affected[slot].location = static_cast<int>(sql_to_ll(row[4]));
				st.affected[slot].bitvector = static_cast<int>(sql_to_ll(row[5]));
				st.affected[slot].next = 0;
			}
		}
		mysql_free_result(res);
		res = nullptr;
	}

	t.commit();
	st.talks[2] = FALSE; // compat load_char file-path
	return TRUE;
#endif
}

#if USE_MYSQL
static std::string refund_inventory_time_filter(bool has_time_window, long long from_epoch,
												long long to_epoch) {
	if(!has_time_window) {
		return {};
	}
	std::ostringstream filter;
	filter << " AND deleted_on BETWEEN FROM_UNIXTIME(" << from_epoch << ")"
		   << " AND FROM_UNIXTIME(" << to_epoch << ")";
	return filter.str();
}


static void dedupe_inventory_wear_pos_mysql(DB* db, const std::string& toon_id) {
	// Dopo refund SQL piu' snapshot possono riattivare lo stesso wear_pos:
	// tieni la riga piu' vecchia (id minimo) equipaggiata ed elimina le copie.
	const std::string dup_ids =
		"SELECT c1.id "
		"FROM character_inventory c1 "
		"INNER JOIN character_inventory c2 "
		"  ON c1.toon_id = c2.toon_id "
		" AND c1.wear_pos = c2.wear_pos "
		" AND c1.wear_pos > 0 "
		" AND c1.id > c2.id "
		" AND (c1.deleted = 0 OR c1.deleted IS NULL) "
		" AND (c2.deleted = 0 OR c2.deleted IS NULL) "
		"WHERE c1.toon_id = " +
		toon_id;
	db->execute(("DELETE cia FROM character_inventory_affect cia "
				 "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
				 "INNER JOIN (" +
				 dup_ids + ") dup ON ci.id = dup.id")
					.c_str());
	db->execute(("DELETE ci FROM character_inventory ci "
				 "INNER JOIN (" +
				 dup_ids + ") dup ON ci.id = dup.id")
					.c_str());
}

static void refund_finalize_inventory_tx(DB* db, const std::string& toon_id) {
	db->execute("SET @rent_idx := -1");
	db->execute(("UPDATE character_inventory ci "
				 "INNER JOIN ("
				 "SELECT id, (@rent_idx := @rent_idx + 1) AS new_list_index "
				 "FROM character_inventory "
				 "WHERE toon_id = " + toon_id +
				 " AND (deleted = 0 OR deleted IS NULL) "
				 "ORDER BY id"
				 ") ord ON ord.id = ci.id "
				 "SET ci.list_index = ord.new_list_index")
					.c_str());
	db->execute(("UPDATE character_rent SET object_count = ("
				 "SELECT COUNT(*) FROM character_inventory "
				 "WHERE toon_id = " + toon_id +
				 " AND (deleted = 0 OR deleted IS NULL)) "
				 "WHERE toon_id = " + toon_id)
					.c_str());
	dedupe_inventory_wear_pos_mysql(db, toon_id);
}

static bool refund_detect_inventory_event(DB* db, const std::string& toon_id,
										  bool has_time_window, long long from_epoch,
										  long long to_epoch, std::string& cause_out,
										  std::string& event_time_out, bool& partial_out) {
	const std::string time_filter =
		refund_inventory_time_filter(has_time_window, from_epoch, to_epoch);
	MYSQL_RES* res = nullptr;
	const std::string full_sql =
		"SELECT deleted_for, deleted_on, COUNT(*) AS cnt "
		"FROM character_inventory "
		"WHERE toon_id = " +
				 toon_id +
		" AND deleted = 1 "
		"AND deleted_for IN ('DEATH','RENT_EXPIRED','NUKE','TRAP','MANUAL')" +
		time_filter + " GROUP BY deleted_for, deleted_on "
					  "ORDER BY deleted_on DESC LIMIT 1";
	if(mysql_query_select(db, full_sql, res) && res) {
		MYSQL_ROW row = mysql_fetch_row(res);
		if(row && row[0] && row[1]) {
			cause_out = row[0];
			event_time_out = row[1];
			/* DEATH: merge dei pezzi mancanti; altri cause full-replace. */
			partial_out = (cause_out == "DEATH");
			mysql_free_result(res);
			return true;
		}
		mysql_free_result(res);
	}

	res = nullptr;
	const std::string scrap_sql =
		"SELECT deleted_for, deleted_on, COUNT(*) AS cnt "
		"FROM character_inventory "
		"WHERE toon_id = " +
		toon_id + " AND deleted = 1 AND deleted_for = 'SCRAP'" + time_filter +
		" GROUP BY deleted_for, deleted_on "
		"ORDER BY deleted_on DESC LIMIT 1";
	if(!mysql_query_select(db, scrap_sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	if(!row || !row[0]) {
		mysql_free_result(res);
		return false;
	}
	cause_out = row[0];
	event_time_out = row[1] ? row[1] : "";
	partial_out = true;
	mysql_free_result(res);
	return true;
}

static std::string refund_inventory_snapshot_where(const std::string& toon_id, const char* cause,
												   bool has_time_window, long long from_epoch,
												   long long to_epoch) {
	std::ostringstream where;
	where << "toon_id = " << toon_id << " AND deleted = 1 AND deleted_for = "
		  << db_sql_literal(cause, false);
	where << refund_inventory_time_filter(has_time_window, from_epoch, to_epoch);
	return where.str();
}

static std::string refund_inventory_event_filter(const std::string& event_time) {
	/* Finestra di qualche secondo: NOW() e client TZ possono non combaciare
	 * al secondo esatto su tutto il batch soft-deleted. */
	std::ostringstream filter;
	filter << " AND deleted_on >= (" << db_sql_literal(event_time.c_str(), false)
		   << " - INTERVAL 5 SECOND)"
		   << " AND deleted_on < (" << db_sql_literal(event_time.c_str(), false)
		   << " + INTERVAL 5 SECOND)";
	return filter.str();
}

/* Id delle righe di restore_where che il pg non ha gia' attive: stesso instance_id
 * oppure, senza instance, stessa impronta (vnum, value0-3, wear_pos, obj_name). */
static bool refund_collect_merge_ids_tx(DB* db, const std::string& toon_id,
										const std::string& restore_where,
										std::vector<unsigned long long>& restore_ids) {
	restore_ids.clear();
	/* Conta pezzi attivi: per instance_id e per fingerprint senza instance. */
	std::unordered_map<unsigned long long, int> active_instances;
	std::unordered_map<std::string, int> active_fingerprints;
	{
		MYSQL_RES* res = nullptr;
		const std::string sql =
			"SELECT instance_id, item_number, value0, value1, value2, value3, "
			"wear_pos, IFNULL(obj_name,'') FROM character_inventory "
			"WHERE toon_id = " +
			toon_id + " AND (deleted = 0 OR deleted IS NULL)";
		if(!mysql_query_select_tx(db, sql, res) || !res) {
			return false;
		}
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			const unsigned long long iid =
				static_cast<unsigned long long>(sql_to_ll(row[0], 0));
			if(iid > 0) {
				active_instances[iid] += 1;
				continue;
			}
			std::ostringstream fp;
			fp << sql_to_ll(row[1], 0) << '|' << sql_to_ll(row[2], 0) << '|'
			   << sql_to_ll(row[3], 0) << '|' << sql_to_ll(row[4], 0) << '|'
			   << sql_to_ll(row[5], 0) << '|' << sql_to_ll(row[6], 0) << '|'
			   << (row[7] ? row[7] : "");
			active_fingerprints[fp.str()] += 1;
		}
		mysql_free_result(res);
	}

	{
		MYSQL_RES* res = nullptr;
		const std::string sql =
			"SELECT id, instance_id, item_number, value0, value1, value2, value3, "
			"wear_pos, IFNULL(obj_name,'') FROM character_inventory WHERE " +
			restore_where + " ORDER BY id";
		if(!mysql_query_select_tx(db, sql, res) || !res) {
			return false;
		}
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			const unsigned long long id =
				static_cast<unsigned long long>(sql_to_ll(row[0], 0));
			const unsigned long long iid =
				static_cast<unsigned long long>(sql_to_ll(row[1], 0));
			if(iid > 0) {
				if(active_instances[iid] > 0) {
					continue;
				}
				active_instances[iid] += 1;
				restore_ids.push_back(id);
				continue;
			}
			std::ostringstream fp;
			fp << sql_to_ll(row[2], 0) << '|' << sql_to_ll(row[3], 0) << '|'
			   << sql_to_ll(row[4], 0) << '|' << sql_to_ll(row[5], 0) << '|'
			   << sql_to_ll(row[6], 0) << '|' << sql_to_ll(row[7], 0) << '|'
			   << (row[8] ? row[8] : "");
			const std::string key = fp.str();
			if(active_fingerprints[key] > 0) {
				active_fingerprints[key] -= 1;
				continue;
			}
			restore_ids.push_back(id);
		}
		mysql_free_result(res);
	}
	return true;
}

static bool refund_merge_missing_from_snapshot_tx(DB* db, const std::string& toon_id,
												  const std::string& restore_where,
												  long* restored_count_out) {
	std::vector<unsigned long long> restore_ids;
	if(!refund_collect_merge_ids_tx(db, toon_id, restore_where, restore_ids)) {
		return false;
	}

	if(restore_ids.empty()) {
		if(restored_count_out) {
			*restored_count_out = 0;
		}
		return true;
	}

	std::ostringstream ids;
	for(size_t i = 0; i < restore_ids.size(); ++i) {
		if(i) {
			ids << ',';
		}
		ids << restore_ids[i];
	}
	db->execute(("UPDATE character_inventory "
				 "SET deleted = 0, deleted_on = NULL, deleted_for = NULL "
				 "WHERE toon_id = " +
				 toon_id + " AND id IN (" + ids.str() + ")")
					.c_str());
	if(restored_count_out) {
		*restored_count_out = static_cast<long>(restore_ids.size());
	}
	return true;
}

static bool refund_apply_inventory_restore_tx(DB* db, const std::string& toon_id, const char* name,
											  const std::string& restore_where, bool partial_restore,
											  const char* cause_label, long* restored_count_out) {
	MYSQL_RES* res = nullptr;
	const std::string count_sql =
		"SELECT COUNT(*) FROM character_inventory WHERE " + restore_where;
	if(!mysql_query_select(db, count_sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	const long matching =
		(row && row[0]) ? sql_to_ll(row[0], 0) : 0;
	mysql_free_result(res);

	if(matching <= 0) {
		return false;
	}

	long restored_count = 0;
	const bool merge_death =
		partial_restore && cause_label && strcmp(cause_label, "DEATH") == 0;

	if(merge_death) {
		if(!refund_merge_missing_from_snapshot_tx(db, toon_id, restore_where,
												  &restored_count)) {
			return false;
		}
	}
	else {
	if(!partial_restore) {
		db->execute(("UPDATE character_inventory "
					 "SET deleted = 1, deleted_on = NOW(), deleted_for = 'MANUAL' "
					 "WHERE toon_id = " +
					 toon_id + " AND (deleted = 0 OR deleted IS NULL)")
						.c_str());
	}

	std::ostringstream upd;
	upd << "UPDATE character_inventory "
		   "SET deleted = 0, deleted_on = NULL, deleted_for = NULL "
		   "WHERE "
		<< restore_where;
	db->execute(upd.str().c_str());
		restored_count = matching;
	}

	refund_finalize_inventory_tx(db, toon_id);
	if(restored_count_out) {
		*restored_count_out = restored_count;
	}
	const char* restore_mode =
		merge_death ? "merge" : (partial_restore ? "partial" : "replace");
	mudlog(LOG_PLAYERS,
		   "refund_apply_inventory_restore: %s restored %d items (cause=%s, mode=%s, "
		   "snapshot=%d)",
		   name, static_cast<int>(restored_count), cause_label, restore_mode,
		   static_cast<int>(matching));
	return true;
}

static void dedupe_rent_wear_pos(struct obj_file_u* rent) {
	bool used_wear[MAX_WEAR + 1] {};

	for(int i = 0; i < MAX_OBJ_SAVE; i++) {
		obj_file_elem& o = rent->objects[i];
		if(o.item_number <= 0 || o.wearpos == 0) {
			continue;
		}
		if(o.wearpos > MAX_WEAR || used_wear[o.wearpos]) {
			o.wearpos = 0;
			continue;
		}
		used_wear[o.wearpos] = true;
	}
}

/** Inventario attivo di un toon da character_inventory, senza character_rent
 *  (portale edit, toon offline). Sola lettura. */
bool load_character_inventory_mysql(unsigned long long toon_id,
									std::vector<inventory_mysql_row>& rows) {
	rows.clear();
	if(toon_id == 0) {
		return false;
	}
	DB* db = Sql::getMysql();
	if(!db) {
		return false;
	}
	const std::string toon_id_str = std::to_string(toon_id);
	const bool soft_delete_supported = inventory_soft_delete_supported_tx(db);
	const bool parent_supported = inventory_parent_id_supported_tx(db);
	MYSQL_RES* res = nullptr;

	std::ostringstream inv_sql;
	inv_sql << "SELECT id, list_index, item_number, value0, value1, value2, value3, extra_flags, "
			   "extra_flags2, weight, timer, bitvector, obj_name, short_desc, description, "
			   "wear_pos, depth, "
			<< (parent_supported ? "parent_inventory_id" : "0")
			<< ", instance_id, wear_flags FROM character_inventory WHERE toon_id = "
			<< toon_id_str;
	if(soft_delete_supported) {
		inv_sql << " AND (deleted = 0 OR deleted IS NULL)";
	}
	inv_sql << " ORDER BY list_index";
	if(!mysql_query_select(db, inv_sql.str(), res) || !res) {
		mudlog(LOG_SYSERR, "load_character_inventory_mysql: query fallita per toon_id %s",
			   toon_id_str.c_str());
		return false;
	}
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		inventory_mysql_row inv_row {};
		inv_row.id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
		inv_row.list_index = static_cast<int>(sql_to_ll(row[1], -1));
		inv_row.parent_inventory_id = static_cast<unsigned long long>(sql_to_ll(row[17], 0));
		inv_row.instance_id = static_cast<unsigned long long>(sql_to_ll(row[18], 0));
		inv_row.wear_flags = static_cast<int>(sql_to_ll(row[19], -1));
		elem_from_db_inventory_row(row, inv_row.elem);
		rows.push_back(inv_row);
	}
	mysql_free_result(res);
	res = nullptr;

	std::ostringstream aff_sql;
	aff_sql << "SELECT ci.id, cia.affect_slot, cia.location, cia.modifier "
			   "FROM character_inventory_affect cia "
			   "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
			   "WHERE ci.toon_id = "
			<< toon_id_str;
	if(soft_delete_supported) {
		aff_sql << " AND (ci.deleted = 0 OR ci.deleted IS NULL)";
	}
	aff_sql << " ORDER BY ci.id, cia.affect_slot";
	if(mysql_query_select(db, aff_sql.str(), res) && res) {
		std::unordered_map<unsigned long long, size_t> row_by_id;
		row_by_id.reserve(rows.size());
		for(size_t i = 0; i < rows.size(); ++i) {
			if(rows[i].id != 0) {
				row_by_id[rows[i].id] = i;
			}
		}
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			const unsigned long long id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
			const int slot = static_cast<int>(sql_to_ll(row[1], -1));
			const auto it = row_by_id.find(id);
			if(it == row_by_id.end() || slot < 0 || slot >= MAX_OBJ_AFFECT) {
				continue;
			}
			rows[it->second].elem.affected[slot].location =
				static_cast<short>(sql_to_ll(row[2]));
			rows[it->second].elem.affected[slot].modifier = static_cast<int>(sql_to_ll(row[3]));
		}
		mysql_free_result(res);
	}
	return true;
}

bool try_load_rent_mysql_by_parent(const char* name, struct obj_file_u* rent,
								   unsigned long long* db_inventory_ids,
								   std::vector<inventory_mysql_row>& rows) {
	rows.clear();
	if(!name || !*name || !rent) {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return false;
	}

	DB* db = Sql::getMysql();
	if(!inventory_parent_id_supported_tx(db)) {
		return false;
	}

	*rent = obj_file_u {};
	const std::string toon_id = std::to_string(pg->id);
	const bool soft_delete_supported = inventory_soft_delete_supported_tx(db);
	MYSQL_RES* res = nullptr;

	const std::string rent_sql =
		"SELECT gold_left, total_cost, last_update, minimum_stay, object_count "
		"FROM character_rent WHERE toon_id = " +
		toon_id + " LIMIT 1";
	if(!mysql_query_select(db, rent_sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	if(!row) {
		mysql_free_result(res);
		return false;
	}

	rent->gold_left = static_cast<int>(sql_to_ll(row[0]));
	rent->total_cost = static_cast<int>(sql_to_ll(row[1]));
	rent->last_update = static_cast<int>(sql_to_ll(row[2]));
	rent->minimum_stay = static_cast<int>(sql_to_ll(row[3]));
	rent->number = static_cast<int>(sql_to_ll(row[4]));
	if(rent->number < 0) {
		rent->number = 0;
	}
	if(rent->number > MAX_OBJ_SAVE) {
		rent->number = MAX_OBJ_SAVE;
	}
	if(db_inventory_ids) {
		for(int i = 0; i < MAX_OBJ_SAVE; ++i) {
			db_inventory_ids[i] = 0;
		}
	}
	mysql_free_result(res);
	res = nullptr;

	{
		std::ostringstream backfill_check;
		backfill_check << "SELECT COUNT(*) FROM character_inventory WHERE toon_id = " << toon_id
					   << " AND depth > 0 AND parent_inventory_id IS NULL";
		if(soft_delete_supported) {
			backfill_check << " AND (deleted = 0 OR deleted IS NULL)";
		}
		if(mysql_query_select(db, backfill_check.str(), res) && res) {
			if(MYSQL_ROW bf_row = mysql_fetch_row(res)) {
				if(sql_to_ll(bf_row[0], 0) > 0) {
					backfill_inventory_parent_ids_for_toon_tx(db, toon_id,
															  soft_delete_supported);
				}
			}
			mysql_free_result(res);
			res = nullptr;
		}
	}

	std::ostringstream inv_sql;
	inv_sql << "SELECT id, list_index, item_number, value0, value1, value2, value3, extra_flags, "
			   "extra_flags2, weight, timer, bitvector, obj_name, short_desc, description, "
			   "wear_pos, depth, parent_inventory_id, instance_id, wear_flags FROM character_inventory "
			   "WHERE toon_id = "
			<< toon_id;
	if(soft_delete_supported) {
		inv_sql << " AND (deleted = 0 OR deleted IS NULL)";
	}
	inv_sql << " ORDER BY list_index";
	if(!mysql_query_select(db, inv_sql.str(), res) || !res) {
		return false;
	}

	rows.reserve(static_cast<size_t>(rent->number));
	while((row = mysql_fetch_row(res)) != nullptr) {
		const int idx = static_cast<int>(sql_to_ll(row[1], -1));
		if(idx < 0 || idx >= MAX_OBJ_SAVE) {
			continue;
		}
		inventory_mysql_row inv_row {};
		inv_row.id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
		inv_row.list_index = idx;
		inv_row.parent_inventory_id =
			static_cast<unsigned long long>(sql_to_ll(row[17], 0));
		inv_row.instance_id = static_cast<unsigned long long>(sql_to_ll(row[18], 0));
		inv_row.wear_flags = static_cast<int>(sql_to_ll(row[19], -1));
		elem_from_db_inventory_row(row, inv_row.elem);
		rows.push_back(inv_row);

		if(db_inventory_ids) {
			db_inventory_ids[idx] = inv_row.id;
		}
		rent->objects[idx] = inv_row.elem;
	}
	mysql_free_result(res);
	res = nullptr;

	std::ostringstream aff_sql;
	aff_sql << "SELECT ci.id, cia.affect_slot, cia.location, cia.modifier "
			   "FROM character_inventory_affect cia "
			   "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
			   "WHERE ci.toon_id = "
			<< toon_id;
	if(soft_delete_supported) {
		aff_sql << " AND (ci.deleted = 0 OR ci.deleted IS NULL)";
	}
	aff_sql << " ORDER BY ci.id, cia.affect_slot";
	if(mysql_query_select(db, aff_sql.str(), res) && res) {
		std::unordered_map<unsigned long long, size_t> row_by_id;
		row_by_id.reserve(rows.size());
		for(size_t i = 0; i < rows.size(); ++i) {
			if(rows[i].id != 0) {
				row_by_id[rows[i].id] = i;
			}
		}
		while((row = mysql_fetch_row(res)) != nullptr) {
			const unsigned long long id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
			const int slot = static_cast<int>(sql_to_ll(row[1], -1));
			const auto it = row_by_id.find(id);
			if(it == row_by_id.end() || slot < 0 || slot >= MAX_OBJ_AFFECT) {
				continue;
			}
			rows[it->second].elem.affected[slot].location =
				static_cast<short>(sql_to_ll(row[2]));
			rows[it->second].elem.affected[slot].modifier = static_cast<int>(sql_to_ll(row[3]));
			rent->objects[rows[it->second].list_index].affected[slot].location =
				rows[it->second].elem.affected[slot].location;
			rent->objects[rows[it->second].list_index].affected[slot].modifier =
				rows[it->second].elem.affected[slot].modifier;
		}
		mysql_free_result(res);
	}

	{
		bool used_wear[MAX_WEAR + 1] {};
		for(inventory_mysql_row& inv_row : rows) {
			if(inv_row.elem.item_number <= 0 || inv_row.elem.wearpos == 0) {
				continue;
			}
			if(inv_row.elem.wearpos > MAX_WEAR || used_wear[inv_row.elem.wearpos]) {
				inv_row.elem.wearpos = 0;
				if(inv_row.list_index >= 0 && inv_row.list_index < MAX_OBJ_SAVE) {
					rent->objects[inv_row.list_index].wearpos = 0;
				}
				continue;
			}
			used_wear[inv_row.elem.wearpos] = true;
		}
	}

	std::snprintf(rent->owner, sizeof(rent->owner), "%s", pg->name.c_str());
	mudlog(LOG_CHECK, "try_load_rent_mysql_by_parent: %s loaded %zu items", name, rows.size());
	return true;
}
#endif

bool load_rent_mysql(const char* name, struct obj_file_u* rent,
					 unsigned long long* db_inventory_ids) {
#if !USE_MYSQL
	(void)name;
	(void)rent;
	(void)db_inventory_ids;
	return false;
#else
	static int soft_delete_cols_cache = -1; // -1 unknown, 0 missing, 1 available.
	auto inventory_soft_delete_supported = [&](DB* db) -> bool {
		if(soft_delete_cols_cache != -1) {
			return soft_delete_cols_cache == 1;
		}
		MYSQL_RES* cols_res = nullptr;
		const std::string cols_sql =
			"SELECT COUNT(*) FROM information_schema.COLUMNS "
			"WHERE TABLE_SCHEMA = DATABASE() AND TABLE_NAME = 'character_inventory' "
			"AND COLUMN_NAME IN ('deleted','deleted_on','deleted_for')";
		if(!mysql_query_select(db, cols_sql, cols_res) || !cols_res) {
			soft_delete_cols_cache = 0;
			return false;
		}
		MYSQL_ROW cols_row = mysql_fetch_row(cols_res);
		const long count = cols_row ? sql_to_ll(cols_row[0], 0) : 0;
		mysql_free_result(cols_res);
		soft_delete_cols_cache = (count >= 3) ? 1 : 0;
		return soft_delete_cols_cache == 1;
	};

	if(!name || !*name || !rent) {
		return false;
	}

	*rent = obj_file_u {};

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return false;
	}

	DB* db = Sql::getMysql();
	const std::string toon_id = std::to_string(pg->id);
	const bool soft_delete_supported = inventory_soft_delete_supported(db);
	MYSQL_RES* res = nullptr;

	const std::string rent_sql =
		"SELECT gold_left, total_cost, last_update, minimum_stay, object_count "
		"FROM character_rent WHERE toon_id = " +
		toon_id + " LIMIT 1";
	if(!mysql_query_select(db, rent_sql, res) || !res) {
		return false;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	if(!row) {
		mysql_free_result(res);
		return false;
	}

	rent->gold_left = static_cast<int>(sql_to_ll(row[0]));
	rent->total_cost = static_cast<int>(sql_to_ll(row[1]));
	rent->last_update = static_cast<int>(sql_to_ll(row[2]));
	rent->minimum_stay = static_cast<int>(sql_to_ll(row[3]));
	rent->number = static_cast<int>(sql_to_ll(row[4]));
	if(rent->number < 0) {
		rent->number = 0;
	}
	if(rent->number > MAX_OBJ_SAVE) {
		rent->number = MAX_OBJ_SAVE;
	}
	if(db_inventory_ids) {
		for(int i = 0; i < MAX_OBJ_SAVE; ++i) {
			db_inventory_ids[i] = 0;
		}
	}
	mysql_free_result(res);
	res = nullptr;

	std::string inv_sql =
		"SELECT id, list_index, item_number, value0, value1, value2, value3, extra_flags, "
		"extra_flags2, weight, timer, bitvector, obj_name, short_desc, description, "
		"wear_pos, depth FROM character_inventory WHERE toon_id = " +
		toon_id;
	if(soft_delete_supported) {
		inv_sql += " AND deleted = 0";
	}
	inv_sql += " ORDER BY list_index";
	if(!mysql_query_select(db, inv_sql, res) || !res) {
		return false;
	}
	while((row = mysql_fetch_row(res)) != nullptr) {
		const int idx = static_cast<int>(sql_to_ll(row[1], -1));
		if(idx < 0 || idx >= MAX_OBJ_SAVE) {
			continue;
		}
		if(db_inventory_ids) {
			db_inventory_ids[idx] = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
		}
		obj_file_elem& o = rent->objects[idx];
		o = obj_file_elem {};
		o.item_number = static_cast<int>(sql_to_ll(row[2]));
		o.value[0] = static_cast<int>(sql_to_ll(row[3]));
		o.value[1] = static_cast<int>(sql_to_ll(row[4]));
		o.value[2] = static_cast<int>(sql_to_ll(row[5]));
		o.value[3] = static_cast<int>(sql_to_ll(row[6]));
		o.extra_flags = static_cast<int>(sql_to_ll(row[7]));
		o.extra_flags2 = static_cast<int>(sql_to_ll(row[8]));
		o.weight = static_cast<int>(sql_to_ll(row[9]));
		o.timer = static_cast<int>(sql_to_ll(row[10]));
		o.bitvector = static_cast<unsigned int>(sql_to_ll(row[11]));
		std::snprintf(o.name, sizeof(o.name), "%s", row[12] ? row[12] : "");
		std::snprintf(o.sd, sizeof(o.sd), "%s", row[13] ? row[13] : "");
		std::snprintf(o.desc, sizeof(o.desc), "%s", row[14] ? row[14] : "");
		o.wearpos = static_cast<ubyte>(sql_to_ll(row[15]));
		o.depth = static_cast<ubyte>(sql_to_ll(row[16]));
	}
	mysql_free_result(res);
	res = nullptr;

	std::string aff_sql =
		"SELECT ci.list_index, cia.affect_slot, cia.location, cia.modifier "
		"FROM character_inventory_affect cia "
		"INNER JOIN character_inventory ci ON ci.id = cia.inventory_id "
		"WHERE ci.toon_id = " + toon_id;
	if(soft_delete_supported) {
		aff_sql += " AND ci.deleted = 0";
	}
	aff_sql += " ORDER BY ci.list_index, cia.affect_slot";
	if(mysql_query_select(db, aff_sql, res) && res) {
		while((row = mysql_fetch_row(res)) != nullptr) {
			const int idx = static_cast<int>(sql_to_ll(row[0], -1));
			const int slot = static_cast<int>(sql_to_ll(row[1], -1));
			if(idx < 0 || idx >= MAX_OBJ_SAVE || slot < 0 || slot >= MAX_OBJ_AFFECT) {
				continue;
			}
			rent->objects[idx].affected[slot].location =
				static_cast<short>(sql_to_ll(row[2]));
			rent->objects[idx].affected[slot].modifier = static_cast<int>(sql_to_ll(row[3]));
		}
		mysql_free_result(res);
	}

	dedupe_rent_wear_pos(rent);

	std::snprintf(rent->owner, sizeof(rent->owner), "%s", pg->name.c_str());
	return true;
#endif
}

bool mark_scrapped_item_mysql(const char* name, const struct obj_data* obj) {
#if !USE_MYSQL
	(void)name;
	(void)obj;
	return false;
#else
	if(!name || !*name || !obj || obj->item_number < 0) {
		return false;
	}
	try {
		const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
		if(!pg || !pg->id) {
			return false;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::string toon_id = std::to_string(pg->id);
		unsigned vnum = static_cast<unsigned>(obj_index[obj->item_number].iVNum);
		unsigned long long iid = obj->db_instance_id;
		object_instance_normalize_stored(&vnum, &iid);
		if(iid != 0) {
			const int base = object_instance_resolve_base_vnum(obj);
			if(base > 0) {
				vnum = static_cast<unsigned>(base);
			}
		}
		const int wearpos = obj->equipped_by ? static_cast<int>(obj->eq_pos) + 1 : 0;

		std::ostringstream ins;
		ins << "INSERT INTO character_inventory (toon_id, list_index, item_number, value0, "
			   "value1, value2, value3, extra_flags, extra_flags2, weight, timer, bitvector, "
			   "obj_name, short_desc, description, wear_pos, depth, instance_id, wear_flags, "
			   "deleted, deleted_on, deleted_for) VALUES ("
			<< toon_id << ",0," << vnum << ',' << obj->obj_flags.value[0] << ','
			<< obj->obj_flags.value[1] << ',' << obj->obj_flags.value[2] << ','
			<< obj->obj_flags.value[3] << ','
			<< static_cast<int>(obj->obj_flags.extra_flags) << ','
			<< static_cast<int>(obj->obj_flags.extra_flags2) << ','
			<< obj->obj_flags.weight << ','
			<< obj->obj_flags.timer << ','
			<< static_cast<int>(obj->obj_flags.bitvector) << ','
			<< db_sql_literal(obj->name ? obj->name : "", false) << ','
			<< db_sql_literal(obj->short_description ? obj->short_description : "", false) << ','
			<< db_sql_literal(obj->description ? obj->description : "", false) << ','
			<< wearpos << ",0,";
		if(iid > 0) {
			ins << iid;
		}
		else {
			ins << "NULL";
		}
		ins << ',' << inventory_wear_flags_override(obj);
		ins << ",1,NOW()," << db_sql_literal("SCRAP", false) << ')';
		db->execute(ins.str().c_str());

		for(int a = 0; a < MAX_OBJ_AFFECT; ++a) {
			const obj_affected_type& oa = obj->affected[a];
			if(oa.location == 0 && oa.modifier == 0) {
				continue;
			}
			std::ostringstream aff;
			aff << "INSERT INTO character_inventory_affect (inventory_id, affect_slot, "
				   "location, modifier) SELECT id, "
				<< a << ',' << static_cast<int>(oa.location) << ','
				<< static_cast<int>(oa.modifier)
				<< " FROM character_inventory WHERE id = LAST_INSERT_ID()";
			db->execute(aff.str().c_str());
		}

		t.commit();
		mudlog(LOG_PLAYERS,
			   "mark_scrapped_item_mysql: SCRAP snapshot for %s vnum %u instance %llu",
			   name, vnum, static_cast<unsigned long long>(iid));
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "mark_scrapped_item_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

bool mark_inventory_deleted_mysql(const char* name, const char* cause, long long deleted_epoch) {
#if !USE_MYSQL
	(void)name;
	(void)cause;
	(void)deleted_epoch;
	return false;
#else
	if(!name || !*name || !cause || !*cause) {
		return false;
	}
	try {
		const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
		if(!pg || !pg->id) {
			return false;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::string toon_id = std::to_string(pg->id);
		std::ostringstream upd;
		upd << "UPDATE character_inventory SET deleted = 1, deleted_on = ";
		if(deleted_epoch > 0) {
			upd << "FROM_UNIXTIME(" << deleted_epoch << ')';
		}
		else {
			upd << "NOW()";
		}
		upd << ", deleted_for = " << db_sql_literal(cause, false)
			<< " WHERE toon_id = " << toon_id
			<< " AND (deleted = 0 OR deleted IS NULL)"
			/* Simbolo del clan: resta sul PG alla morte, non entra nello snapshot DEATH. */
			<< " AND wear_pos <> " << (static_cast<int>(WEAR_CLAN_SYMBOL) + 1);
		db->execute(upd.str().c_str());
		// Allinea il contatore rent al numero di righe attive ripristinate,
		// altrimenti load_rent_mysql vede number=0 e non ricarica alcun oggetto.
		db->execute(("UPDATE character_rent SET object_count = ("
					 "SELECT COUNT(*) FROM character_inventory "
					 "WHERE toon_id = " + toon_id +
					 " AND (deleted = 0 OR deleted IS NULL)) "
					 "WHERE toon_id = " + toon_id)
						.c_str());
		t.commit();
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "mark_inventory_deleted_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

bool refund_restore_inventory_mysql(const char* name, long long from_epoch, long long to_epoch,
									std::string* matched_cause) {
#if !USE_MYSQL
	(void)name;
	(void)from_epoch;
	(void)to_epoch;
	(void)matched_cause;
	return false;
#else
	if(!name || !*name) {
		return false;
	}
	try {
		const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
		if(!pg || !pg->id) {
			return false;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::string toon_id = std::to_string(pg->id);
		const bool has_time_window = from_epoch > 0 && to_epoch > 0 && from_epoch <= to_epoch;

		std::string detected_cause;
		std::string event_time;
		bool partial_restore = false;
		if(!refund_detect_inventory_event(db, toon_id, has_time_window, from_epoch, to_epoch,
										  detected_cause, event_time, partial_restore)) {
			t.commit();
			return false;
		}

		std::string restore_where =
			refund_inventory_snapshot_where(toon_id, detected_cause.c_str(), has_time_window,
											from_epoch, to_epoch);
		/* SCRAP: tutte le righe; altrimenti filtra sul batch evento. */
		if(detected_cause != "SCRAP") {
			if(event_time.empty()) {
			t.commit();
			return false;
			}
			restore_where += refund_inventory_event_filter(event_time);
		}

		long restored_count = 0;
		if(!refund_apply_inventory_restore_tx(db, toon_id, name, restore_where, partial_restore,
											  detected_cause.c_str(), &restored_count)) {
			t.commit();
			return false;
		}
		t.commit();
		if(matched_cause) {
			*matched_cause = detected_cause;
		}
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "refund_restore_inventory_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

/* ---- Refund SQL per evento: elenchi numerati, ripristino, fotografia della morte ---- */
#if USE_MYSQL
namespace {

/* Soft-delete a meno di cosi' l'uno dall'altro sono lo stesso evento. */
constexpr long long kRefundEventWindowSec = 5;

/* Colonne di character_stats nello stesso ordine di stats_from_st (StatsSnap::nums). */
constexpr std::array<const char*, 47> kDeathStatsCols = {
	"str", "str_add", "intel", "wis", "dex", "con", "chr", "extra", "extra2",
	"mana", "max_mana", "mana_gain", "hit", "max_hit", "hit_gain", "move", "max_move",
	"move_gain", "p_rune_dei", "points_extra1", "points_extra2", "points_extra3", "armor",
	"gold", "bank_gold", "exp", "true_exp", "extra_dual", "hitroll", "damroll", "libero",
	"edit_hp", "edit_mana", "edit_move", "edit_hp_regen", "edit_mana_regen",
	"edit_move_regen", "overedit_hp", "overedit_mana", "overedit_move", "overedit_hp_regen",
	"overedit_mana_regen", "overedit_move_regen", "edit_spellfail", "overedit_spellfail",
	"overedit_dispel_bonus", "edit_pool_migrated"};
static_assert(kDeathStatsCols.size() == std::tuple_size<decltype(StatsSnap::nums)>::value,
			  "kDeathStatsCols deve seguire stats_from_st");

/* Colonna del core salvata nella fotografia insieme alle stats. */
constexpr const char* kDeathSpellsCol = "spells_to_learn";

/* Testo "chiave=valore;chiave=valore" delle colonne della fotografia. */
using RefundKv = std::map<std::string, long long>;

std::string refund_kv_encode(const RefundKv& kv) {
	std::ostringstream out;
	bool first = true;
	for(const auto& [key, value] : kv) {
		if(!first) {
			out << ';';
		}
		first = false;
		out << key << '=' << value;
	}
	return out.str();
}

RefundKv refund_kv_decode(const char* text) {
	RefundKv out;
	if(text == nullptr) {
		return out;
	}
	std::istringstream in {std::string(text)};
	std::string item;
	while(std::getline(in, item, ';')) {
		const std::size_t eq = item.find('=');
		if(eq == std::string::npos || eq == 0) {
			continue;
		}
		out[item.substr(0, eq)] = sql_to_ll(item.c_str() + eq + 1, 0);
	}
	return out;
}

struct DeathPgSnap {
	RefundKv stats;  /* colonne di character_stats + spells_to_learn */
	RefundKv levels; /* class_index -> livello (solo classi possedute) */
};

/* Valori come li scrive il save (char_to_store toglie eq e affect dai massimi). */
DeathPgSnap death_snap_from_char(struct char_data* ch) {
	DeathPgSnap snap;
	const auto st = std::make_unique<char_file_u>();
	char_to_store(ch, st.get());
	const StatsSnap nums = stats_from_st(*st);
	for(std::size_t i = 0; i < kDeathStatsCols.size(); ++i) {
		snap.stats[kDeathStatsCols[i]] = nums.nums[i];
	}
	snap.stats[kDeathSpellsCol] = static_cast<long long>(st->spells_to_learn);
	for(int i = 0; i < MAX_CLASS; ++i) {
		if(st->level[i] != 0) {
			snap.levels[std::to_string(i)] = static_cast<long long>(st->level[i]);
		}
	}
	return snap;
}

/* Storico HP per livello (vive solo nel DB): "classe:livello:hp:base;...". */
std::string death_level_hp_text_tx(DB* db, const std::string& toon_id) {
	MYSQL_RES* res = nullptr;
	if(!mysql_query_select_tx(db,
							  "SELECT class_index, level, hp, base_hp FROM character_level_hp "
							  "WHERE toon_id = " + toon_id + " ORDER BY class_index, level",
							  res) || !res) {
		return {};
	}
	std::ostringstream out;
	bool first = true;
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		if(!first) {
			out << ';';
		}
		first = false;
		out << sql_to_ll(row[0]) << ':' << sql_to_ll(row[1]) << ':' << sql_to_ll(row[2]) << ':'
			<< sql_to_ll(row[3]);
	}
	mysql_free_result(res);
	return out.str();
}

std::vector<LevelHpRow> death_level_hp_decode(const char* text) {
	std::vector<LevelHpRow> out;
	if(text == nullptr) {
		return out;
	}
	std::istringstream in {std::string(text)};
	std::string item;
	while(std::getline(in, item, ';')) {
		std::istringstream cell(item);
		std::string part;
		std::array<long long, 4> v {};
		std::size_t n = 0;
		while(n < v.size() && std::getline(cell, part, ':')) {
			v[n++] = sql_to_ll(part.c_str(), -1);
		}
		if(n != v.size() || v[0] < 0 || v[1] <= 0 || v[2] <= 0) {
			continue;
		}
		out.push_back(LevelHpRow {static_cast<int>(v[0]), static_cast<int>(v[1]),
								  static_cast<int>(v[2]), static_cast<int>(v[3])});
	}
	return out;
}

std::string refund_toon_id_str(const char* name) {
	if(name == nullptr || *name == '\0') {
		return {};
	}
	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return {};
	}
	return std::to_string(pg->id);
}

/* Un evento di soft-delete: righe con deleted_on a catena entro kRefundEventWindowSec. */
struct RefundBatch {
	long long min_epoch = 0;
	long long max_epoch = 0;
	std::string from_time; /* deleted_on minimo, come lo restituisce MySQL */
	std::string to_time;   /* deleted_on massimo */
	int count = 0;
};

/* Batch della causa per il toon, piu' recente prima. */
std::vector<RefundBatch> refund_event_batches_tx(DB* db, const std::string& toon_id,
												 const char* cause) {
	std::vector<RefundBatch> out;
	MYSQL_RES* res = nullptr;
	const std::string sql =
		"SELECT UNIX_TIMESTAMP(deleted_on), deleted_on, COUNT(*) FROM character_inventory "
		"WHERE toon_id = " + toon_id + " AND deleted = 1 AND deleted_for = " +
		db_sql_literal(cause, false) +
		" AND deleted_on IS NOT NULL GROUP BY deleted_on ORDER BY deleted_on DESC";
	if(!mysql_query_select_tx(db, sql, res) || !res) {
		return out;
	}
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		if(row[0] == nullptr || row[1] == nullptr) {
			continue;
		}
		const long long epoch = sql_to_ll(row[0], 0);
		const int count = static_cast<int>(sql_to_ll(row[2], 0));
		if(!out.empty() && out.back().min_epoch - epoch < kRefundEventWindowSec) {
			RefundBatch& batch = out.back();
			batch.min_epoch = epoch;
			batch.from_time = row[1];
			batch.count += count;
			continue;
		}
		RefundBatch batch;
		batch.min_epoch = epoch;
		batch.max_epoch = epoch;
		batch.from_time = row[1];
		batch.to_time = row[1];
		batch.count = count;
		out.push_back(std::move(batch));
	}
	mysql_free_result(res);
	return out;
}

/* Righe riattivate da un refund: wear_pos gia' occupato (o pg online) -> inventario;
 * contenitore non ripristinato -> radice. Altrimenti dedupe_inventory_wear_pos_mysql
 * cancellerebbe una delle due righe e il loader troverebbe parent inesistenti. */
void refund_fix_restored_rows_tx(DB* db, const std::string& toon_id,
								 const std::vector<unsigned long long>& ids, bool online) {
	if(ids.empty()) {
		return;
	}
	const std::string id_list = sql_id_in_list(ids);
	const std::unordered_set<unsigned long long> restored(ids.begin(), ids.end());
	bool used_wear[MAX_WEAR + 1] {};
	MYSQL_RES* res = nullptr;
	if(!online &&
	   mysql_query_select_tx(db,
							 "SELECT DISTINCT wear_pos FROM character_inventory WHERE toon_id = " +
								 toon_id +
								 " AND (deleted = 0 OR deleted IS NULL) AND wear_pos > 0 "
								 "AND id NOT IN (" + id_list + ")",
							 res) &&
	   res) {
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			const long long wear_pos = sql_to_ll(row[0], 0);
			if(wear_pos > 0 && wear_pos <= MAX_WEAR) {
				used_wear[wear_pos] = true;
			}
		}
		mysql_free_result(res);
	}

	struct RestoredRow {
		unsigned long long id;
		long long wear_pos;
		unsigned long long parent;
		long long depth;
	};
	std::vector<RestoredRow> rows;
	std::vector<unsigned long long> outside_parents;
	if(!mysql_query_select_tx(db,
							  "SELECT id, wear_pos, IFNULL(parent_inventory_id, 0), depth "
							  "FROM character_inventory WHERE toon_id = " + toon_id +
								  " AND id IN (" + id_list + ") ORDER BY id",
							  res) || !res) {
		return;
	}
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		const RestoredRow r {static_cast<unsigned long long>(sql_to_ll(row[0], 0)),
							 sql_to_ll(row[1], 0),
							 static_cast<unsigned long long>(sql_to_ll(row[2], 0)),
							 sql_to_ll(row[3], 0)};
		if(r.parent > 0 && restored.count(r.parent) == 0) {
			outside_parents.push_back(r.parent);
		}
		rows.push_back(r);
	}
	mysql_free_result(res);

	std::unordered_set<unsigned long long> active_parents;
	if(!online && !outside_parents.empty() &&
	   mysql_query_select_tx(db,
							 "SELECT id FROM character_inventory WHERE toon_id = " + toon_id +
								 " AND (deleted = 0 OR deleted IS NULL) AND id IN (" +
								 sql_id_in_list(outside_parents) + ")",
							 res) &&
	   res) {
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			active_parents.insert(static_cast<unsigned long long>(sql_to_ll(row[0], 0)));
		}
		mysql_free_result(res);
	}

	std::vector<unsigned long long> clear_wear;
	std::vector<unsigned long long> to_root;
	for(const RestoredRow& r : rows) {
		if(r.wear_pos > 0) {
			if(online || r.wear_pos > MAX_WEAR || used_wear[r.wear_pos]) {
				clear_wear.push_back(r.id);
			}
			else {
				used_wear[r.wear_pos] = true;
			}
		}
		if(r.parent > 0) {
			const bool parent_ok = restored.count(r.parent) > 0 ||
								   (!online && active_parents.count(r.parent) > 0);
			if(!parent_ok) {
				to_root.push_back(r.id);
			}
		}
		else if(online && r.depth > 0) {
			/* Annidamento solo per depth (righe vecchie): online non ricostruibile. */
			to_root.push_back(r.id);
		}
	}
	if(!clear_wear.empty()) {
		db->execute(("UPDATE character_inventory SET wear_pos = 0 WHERE toon_id = " + toon_id +
					 " AND id IN (" + sql_id_in_list(clear_wear) + ")")
						.c_str());
	}
	if(!to_root.empty()) {
		db->execute(("UPDATE character_inventory SET parent_inventory_id = NULL, depth = 0 "
					 "WHERE toon_id = " + toon_id + " AND id IN (" + sql_id_in_list(to_root) +
					 ")")
						.c_str());
	}
}

/* Righe (con affect) pronte per obj_store_to_char_by_parent, ordine del batch. */
bool refund_load_rows_tx(DB* db, const std::string& toon_id,
						 const std::vector<unsigned long long>& ids,
						 std::vector<inventory_mysql_row>& rows_out) {
	rows_out.clear();
	if(ids.empty()) {
		return true;
	}
	const std::string id_list = sql_id_in_list(ids);
	MYSQL_RES* res = nullptr;
	const std::string sql =
		"SELECT id, list_index, item_number, value0, value1, value2, value3, extra_flags, "
		"extra_flags2, weight, timer, bitvector, obj_name, short_desc, description, "
		"wear_pos, depth, parent_inventory_id, instance_id, wear_flags FROM character_inventory "
		"WHERE toon_id = " + toon_id + " AND id IN (" + id_list + ") ORDER BY list_index, id";
	if(!mysql_query_select_tx(db, sql, res) || !res) {
		return false;
	}
	std::unordered_map<unsigned long long, std::size_t> by_id;
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		if(rows_out.size() >= static_cast<std::size_t>(MAX_OBJ_SAVE)) {
			break;
		}
		inventory_mysql_row inv_row {};
		inv_row.id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
		inv_row.list_index = static_cast<int>(rows_out.size());
		inv_row.parent_inventory_id = static_cast<unsigned long long>(sql_to_ll(row[17], 0));
		inv_row.instance_id = static_cast<unsigned long long>(sql_to_ll(row[18], 0));
		inv_row.wear_flags = static_cast<int>(sql_to_ll(row[19], -1));
		elem_from_db_inventory_row(row, inv_row.elem);
		by_id[inv_row.id] = rows_out.size();
		rows_out.push_back(inv_row);
	}
	mysql_free_result(res);

	if(mysql_query_select_tx(db,
							 "SELECT inventory_id, affect_slot, location, modifier "
							 "FROM character_inventory_affect WHERE inventory_id IN (" +
								 id_list + ")",
							 res) &&
	   res) {
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			const auto it = by_id.find(static_cast<unsigned long long>(sql_to_ll(row[0], 0)));
			const long long slot = sql_to_ll(row[1], -1);
			if(it == by_id.end() || slot < 0 || slot >= MAX_OBJ_AFFECT) {
				continue;
			}
			obj_affected_type& aff = rows_out[it->second].elem.affected[slot];
			aff.location = static_cast<short>(sql_to_ll(row[2]));
			aff.modifier = static_cast<int>(sql_to_ll(row[3]));
		}
		mysql_free_result(res);
	}
	return true;
}

/* DELETE delle righe storiche (e dei loro affect) che soddisfano where. */
unsigned long long refund_delete_history_rows_tx(DB* db, const std::string& where) {
	db->execute(("DELETE cia FROM character_inventory_affect cia "
				 "INNER JOIN character_inventory ci ON ci.id = cia.inventory_id WHERE " +
				 where)
					.c_str());
	return db->execute(("DELETE FROM character_inventory WHERE " + where).c_str());
}

/* Tiene per ogni toon solo gli ultimi keep eventi della causa. */
unsigned long long refund_purge_keep_latest_events_tx(DB* db, const char* cause, int keep) {
	MYSQL_RES* res = nullptr;
	const std::string cause_sql = db_sql_literal(cause, false);
	if(!mysql_query_select_tx(db,
							  "SELECT toon_id, UNIX_TIMESTAMP(deleted_on), deleted_on "
							  "FROM character_inventory WHERE deleted = 1 AND deleted_for = " +
								  cause_sql +
								  " AND deleted_on IS NOT NULL GROUP BY toon_id, deleted_on "
								  "ORDER BY toon_id, deleted_on DESC",
							  res) || !res) {
		return 0;
	}
	/* toon_id -> deleted_on piu' recente del primo evento da cancellare. */
	std::vector<std::pair<std::string, std::string>> cutoffs;
	std::string cur_toon;
	int events = 0;
	long long last_epoch = 0;
	bool cut = false;
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		if(row[0] == nullptr || row[2] == nullptr) {
			continue;
		}
		const std::string toon_id = row[0];
		const long long epoch = sql_to_ll(row[1], 0);
		if(toon_id != cur_toon) {
			cur_toon = toon_id;
			events = 0;
			cut = false;
		}
		else if(cut || last_epoch - epoch < kRefundEventWindowSec) {
			last_epoch = epoch;
			continue;
		}
		last_epoch = epoch;
		++events;
		if(events > keep) {
			cutoffs.emplace_back(toon_id, row[2]);
			cut = true;
		}
	}
	mysql_free_result(res);

	unsigned long long deleted = 0;
	for(const auto& [toon_id, cutoff] : cutoffs) {
		deleted += refund_delete_history_rows_tx(
			db, "toon_id = " + toon_id + " AND deleted = 1 AND deleted_for = " + cause_sql +
					" AND deleted_on <= " + db_sql_literal(cutoff.c_str(), false));
	}
	return deleted;
}

unsigned long long refund_purge_older_than_tx(DB* db, const char* cause, int days) {
	return refund_delete_history_rows_tx(
		db, "deleted = 1 AND deleted_for = " + db_sql_literal(cause, false) +
				" AND deleted_on < (NOW() - INTERVAL " + std::to_string(days) + " DAY)");
}

/* character_death_history: ultime keep righe per toon. */
unsigned long long death_history_purge_tx(DB* db, int keep) {
	MYSQL_RES* res = nullptr;
	if(!mysql_query_select_tx(db,
							  "SELECT id, toon_id FROM character_death_history "
							  "ORDER BY toon_id, died_at DESC, id DESC",
							  res) || !res) {
		return 0;
	}
	std::vector<unsigned long long> old_ids;
	std::string cur_toon;
	int seen = 0;
	while(MYSQL_ROW row = mysql_fetch_row(res)) {
		const std::string toon_id = row[1] ? row[1] : "";
		if(toon_id != cur_toon) {
			cur_toon = toon_id;
			seen = 0;
		}
		if(++seen > keep) {
			old_ids.push_back(static_cast<unsigned long long>(sql_to_ll(row[0], 0)));
		}
	}
	mysql_free_result(res);
	unsigned long long deleted = 0;
	constexpr std::size_t kBatch = 500;
	for(std::size_t off = 0; off < old_ids.size(); off += kBatch) {
		const std::vector<unsigned long long> part(
			old_ids.begin() + static_cast<std::ptrdiff_t>(off),
			old_ids.begin() + static_cast<std::ptrdiff_t>(std::min(off + kBatch, old_ids.size())));
		deleted += db->execute(
			("DELETE FROM character_death_history WHERE id IN (" + sql_id_in_list(part) + ")")
				.c_str());
	}
	return deleted;
}

} // namespace
#endif

bool refund_list_death_events_mysql(const char* name, std::vector<RefundDeathEvent>& out) {
	out.clear();
#if !USE_MYSQL
	(void)name;
	return false;
#else
	try {
		const std::string toon_id = refund_toon_id_str(name);
		if(toon_id.empty()) {
			return false;
		}
		struct Slot {
			RefundDeathEvent ev;
			long long min_epoch = 0;
			long long max_epoch = 0;
		};
		std::vector<Slot> slots;
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		for(const RefundBatch& batch : refund_event_batches_tx(db, toon_id, "DEATH")) {
			Slot slot;
			slot.ev.epoch = batch.max_epoch;
			slot.ev.from_time = batch.from_time;
			slot.ev.to_time = batch.to_time;
			slot.ev.item_count = batch.count;
			slot.min_epoch = batch.min_epoch;
			slot.max_epoch = batch.max_epoch;
			slots.push_back(std::move(slot));
		}
		MYSQL_RES* res = nullptr;
		const std::string sql =
			"SELECT id, UNIX_TIMESTAMP(died_at), killer, room, exp_before, exp_after, "
			"runes_before, runes_after, levels_before, levels_after, "
			"pg_restored_at IS NOT NULL FROM character_death_history WHERE toon_id = " +
			toon_id + " ORDER BY died_at DESC, id DESC LIMIT " +
			std::to_string(REFUND_DEATH_KEEP * 2);
		if(mysql_query_select_tx(db, sql, res) && res) {
			while(MYSQL_ROW row = mysql_fetch_row(res)) {
				const long long died = sql_to_ll(row[1], 0);
				std::size_t idx = slots.size();
				for(std::size_t i = 0; i < slots.size(); ++i) {
					const Slot& slot = slots[i];
					if(slot.ev.history_id == 0 &&
					   died >= slot.min_epoch - kRefundEventWindowSec &&
					   died <= slot.max_epoch + kRefundEventWindowSec) {
						idx = i;
						break;
					}
				}
				if(idx == slots.size()) {
					/* Morte senza oggetti rimasti da ridare: solo la fotografia. */
					Slot slot;
					slot.ev.epoch = died;
					slot.min_epoch = died;
					slot.max_epoch = died;
					slots.push_back(std::move(slot));
				}
				RefundDeathEvent& ev = slots[idx].ev;
				ev.history_id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
				ev.killer = row[2] ? row[2] : "";
				ev.room = static_cast<long>(sql_to_ll(row[3], 0));
				ev.exp_before = sql_to_ll(row[4], 0);
				ev.exp_after = sql_to_ll(row[5], -1);
				ev.runes_before = sql_to_ll(row[6], 0);
				ev.runes_after = sql_to_ll(row[7], -1);
				ev.levels_before = row[8] ? row[8] : "";
				ev.levels_after = row[9] ? row[9] : "";
				ev.pg_restored = sql_to_ll(row[10], 0) != 0;
			}
			mysql_free_result(res);
		}
		t.commit();
		std::stable_sort(slots.begin(), slots.end(),
						 [](const Slot& a, const Slot& b) { return a.ev.epoch > b.ev.epoch; });
		for(const Slot& slot : slots) {
			if(out.size() >= static_cast<std::size_t>(REFUND_DEATH_KEEP)) {
				break;
			}
			out.push_back(slot.ev);
		}
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "refund_list_death_events_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

bool refund_list_scrap_mysql(const char* name, std::vector<RefundScrapEntry>& out) {
	out.clear();
#if !USE_MYSQL
	(void)name;
	return false;
#else
	try {
		const std::string toon_id = refund_toon_id_str(name);
		if(toon_id.empty()) {
			return false;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		MYSQL_RES* res = nullptr;
		const std::string sql =
			"SELECT id, UNIX_TIMESTAMP(deleted_on), item_number, short_desc, wear_pos "
			"FROM character_inventory WHERE toon_id = " + toon_id +
			" AND deleted = 1 AND deleted_for = 'SCRAP' AND deleted_on >= (NOW() - INTERVAL " +
			std::to_string(REFUND_SCRAP_DAYS) + " DAY) ORDER BY deleted_on DESC, id DESC";
		if(!mysql_query_select_tx(db, sql, res) || !res) {
			t.commit();
			return false;
		}
		while(MYSQL_ROW row = mysql_fetch_row(res)) {
			RefundScrapEntry entry;
			entry.id = static_cast<unsigned long long>(sql_to_ll(row[0], 0));
			entry.epoch = sql_to_ll(row[1], 0);
			entry.vnum = static_cast<int>(sql_to_ll(row[2], 0));
			entry.short_desc = row[3] ? row[3] : "";
			entry.worn = sql_to_ll(row[4], 0) > 0;
			out.push_back(std::move(entry));
		}
		mysql_free_result(res);
		t.commit();
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "refund_list_scrap_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

bool refund_latest_rent_event_mysql(const char* name, std::string& from_time,
									std::string& to_time, int& item_count) {
	from_time.clear();
	to_time.clear();
	item_count = 0;
#if !USE_MYSQL
	(void)name;
	return false;
#else
	try {
		const std::string toon_id = refund_toon_id_str(name);
		if(toon_id.empty()) {
			return false;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::vector<RefundBatch> batches =
			refund_event_batches_tx(db, toon_id, "RENT_EXPIRED");
		t.commit();
		if(batches.empty()) {
			return false;
		}
		from_time = batches.front().from_time;
		to_time = batches.front().to_time;
		item_count = batches.front().count;
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "refund_latest_rent_event_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

bool refund_restore_selection_mysql(const char* name, const RefundRestoreSpec& spec,
									long& restored_out,
									std::vector<inventory_mysql_row>& rows_out) {
	restored_out = 0;
	rows_out.clear();
#if !USE_MYSQL
	(void)name;
	(void)spec;
	return false;
#else
	if(spec.cause.empty() ||
	   (spec.ids.empty() && (spec.from_time.empty() || spec.to_time.empty()))) {
		return false;
	}
	try {
		const std::string toon_id = refund_toon_id_str(name);
		if(toon_id.empty()) {
			return false;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		std::ostringstream where;
		where << "toon_id = " << toon_id << " AND deleted = 1 AND deleted_for = "
			  << db_sql_literal(spec.cause.c_str(), false);
		if(!spec.ids.empty()) {
			where << " AND id IN (" << sql_id_in_list(spec.ids) << ')';
		}
		else {
			where << " AND deleted_on >= " << db_sql_literal(spec.from_time.c_str(), false)
				  << " AND deleted_on <= " << db_sql_literal(spec.to_time.c_str(), false);
		}

		std::vector<unsigned long long> restore_ids;
		if(spec.merge) {
			if(!refund_collect_merge_ids_tx(db, toon_id, where.str(), restore_ids)) {
				t.commit();
				return false;
			}
		}
		else {
			MYSQL_RES* res = nullptr;
			if(!mysql_query_select_tx(db,
									  "SELECT id FROM character_inventory WHERE " + where.str() +
										  " ORDER BY id",
									  res) || !res) {
				t.commit();
				return false;
			}
			while(MYSQL_ROW row = mysql_fetch_row(res)) {
				restore_ids.push_back(static_cast<unsigned long long>(sql_to_ll(row[0], 0)));
			}
			mysql_free_result(res);
		}
		if(restore_ids.empty()) {
			t.commit();
			return true;
		}

		db->execute(("UPDATE character_inventory "
					 "SET deleted = 0, deleted_on = NULL, deleted_for = NULL "
					 "WHERE toon_id = " + toon_id + " AND id IN (" +
					 sql_id_in_list(restore_ids) + ")")
						.c_str());
		refund_fix_restored_rows_tx(db, toon_id, restore_ids, spec.online);
		refund_finalize_inventory_tx(db, toon_id);
		if(spec.online && !refund_load_rows_tx(db, toon_id, restore_ids, rows_out)) {
			mudlog(LOG_SYSERR,
				   "refund_restore_selection_mysql(%s): restored rows not readable, the "
				   "next login will load them",
				   name);
		}
		t.commit();
		restored_out = static_cast<long>(restore_ids.size());
		mudlog(LOG_PLAYERS,
			   "refund_restore_selection_mysql: %s restored %ld rows (cause=%s, mode=%s, %s)",
			   name, restored_out, spec.cause.c_str(), spec.merge ? "merge" : "pick",
			   spec.online ? "online" : "offline");
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "refund_restore_selection_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

bool refund_restore_death_pg_mysql(const char* name, unsigned long long history_id,
								   const char* by_name, std::string& message_out) {
	message_out.clear();
#if !USE_MYSQL
	(void)name;
	(void)history_id;
	(void)by_name;
	return false;
#else
	if(history_id == 0) {
		message_out = "Per questa morte non c'e' la fotografia del pg.";
		return false;
	}
	try {
		const std::string toon_id = refund_toon_id_str(name);
		if(toon_id.empty()) {
			return false;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		MYSQL_RES* res = nullptr;
		if(!mysql_query_select_tx(db,
								  "SELECT stats_before, stats_after, levels_before, levels_after, "
								  "level_hp, pg_restored_at IS NOT NULL, resist_before "
								  "FROM character_death_history WHERE id = " +
									  std::to_string(history_id) + " AND toon_id = " + toon_id,
								  res) || !res) {
			t.commit();
			return false;
		}
		MYSQL_ROW row = mysql_fetch_row(res);
		if(row == nullptr) {
			mysql_free_result(res);
			t.commit();
			message_out = "Fotografia della morte non trovata.";
			return false;
		}
		if(sql_to_ll(row[5], 0) != 0) {
			mysql_free_result(res);
			t.commit();
			message_out = "Il pg di questa morte e' gia' stato ripristinato.";
			return false;
		}
		const RefundKv before = refund_kv_decode(row[0]);
		const RefundKv after = refund_kv_decode(row[1]);
		const RefundKv lv_before = refund_kv_decode(row[2]);
		const RefundKv lv_after = refund_kv_decode(row[3]);
		const std::vector<LevelHpRow> level_hp = death_level_hp_decode(row[4]);
		const std::string resist_before = row[6] ? row[6] : "";
		const bool has_after = !after.empty();
		mysql_free_result(res);
		if(before.empty()) {
			t.commit();
			message_out = "Fotografia della morte vuota.";
			return false;
		}

		/* Valori attuali: si rida' solo quello che la morte ha tolto (prima - dopo),
		 * cosi' quanto guadagnato dopo la morte resta. Senza "dopo": valori di prima. */
		std::ostringstream cols;
		for(std::size_t i = 0; i < kDeathStatsCols.size(); ++i) {
			cols << (i ? ", " : "") << '`' << kDeathStatsCols[i] << '`';
		}
		RefundKv current;
		if(!mysql_query_select_tx(db,
								  "SELECT " + cols.str() + " FROM character_stats WHERE toon_id = " +
									  toon_id,
								  res) || !res) {
			t.commit();
			return false;
		}
		row = mysql_fetch_row(res);
		if(row != nullptr) {
			for(std::size_t i = 0; i < kDeathStatsCols.size(); ++i) {
				current[kDeathStatsCols[i]] = sql_to_ll(row[i], 0);
			}
		}
		mysql_free_result(res);
		if(mysql_query_select_tx(db,
								 "SELECT spells_to_learn FROM character_core WHERE toon_id = " +
									 toon_id,
								 res) &&
		   res) {
			if(MYSQL_ROW core_row = mysql_fetch_row(res)) {
				current[kDeathSpellsCol] = sql_to_ll(core_row[0], 0);
			}
			mysql_free_result(res);
		}

		const auto target_of = [&](const RefundKv& snap_before, const RefundKv& snap_after,
								   const RefundKv& now, const std::string& key) {
			const auto b = snap_before.find(key);
			if(b == snap_before.end()) {
				return std::optional<long long> {};
			}
			const auto n = now.find(key);
			const auto a = snap_after.find(key);
			if(!has_after || a == snap_after.end() || n == now.end()) {
				return std::optional<long long> {b->second};
			}
			return std::optional<long long> {n->second + (b->second - a->second)};
		};

		RefundKv target;
		std::ostringstream upd;
		bool any = false;
		for(const char* col : kDeathStatsCols) {
			const std::string key(col);
			if(key == "hit" || key == "mana" || key == "move") {
				continue;
			}
			const std::optional<long long> value = target_of(before, after, current, key);
			if(!value) {
				continue;
			}
			/* Il delta non porta sotto zero cio' che prima della morte non lo era. */
			const long long v = (*value < 0 && before.at(key) >= 0) ? 0 : *value;
			target[key] = v;
			const auto cur = current.find(key);
			if(cur != current.end() && cur->second == v) {
				continue;
			}
			upd << (any ? ", " : "") << '`' << key << "` = " << v;
			any = true;
		}
		/* HP, mana e move attuali al massimo, come quando si rientra. */
		upd << (any ? ", " : "") << "`hit` = `max_hit`, `mana` = `max_mana`, `move` = `max_move`";
		db->execute(("UPDATE character_stats SET " + upd.str() + " WHERE toon_id = " + toon_id)
						.c_str());

		if(const std::optional<long long> spells =
			   target_of(before, after, current, kDeathSpellsCol)) {
			db->execute(("UPDATE character_core SET spells_to_learn = " +
						 std::to_string(std::clamp(*spells, 0LL, 255LL)) +
						 " WHERE toon_id = " + toon_id)
							.c_str());
		}

		RefundKv cur_levels;
		if(mysql_query_select_tx(db,
								 "SELECT class_index, level FROM character_classes WHERE toon_id = " +
									 toon_id,
								 res) &&
		   res) {
			while(MYSQL_ROW lv_row = mysql_fetch_row(res)) {
				cur_levels[std::to_string(sql_to_ll(lv_row[0], -1))] = sql_to_ll(lv_row[1], 0);
			}
			mysql_free_result(res);
		}
		std::ostringstream levels_msg;
		for(const auto& [cls, lvl_before] : lv_before) {
			long long lvl = lvl_before;
			const auto a = lv_after.find(cls);
			const auto n = cur_levels.find(cls);
			if(has_after && a != lv_after.end() && n != cur_levels.end()) {
				lvl = n->second + (lvl_before - a->second);
			}
			lvl = std::clamp(lvl, 1LL, 255LL);
			const long long now_lvl = n != cur_levels.end() ? n->second : 0;
			if(lvl == now_lvl) {
				continue;
			}
			db->execute(("INSERT INTO character_classes (toon_id, class_index, level) VALUES (" +
						 toon_id + "," + cls + "," + std::to_string(lvl) +
						 ") ON DUPLICATE KEY UPDATE level = VALUES(level)")
							.c_str());
			levels_msg << " classe " << cls << ": " << now_lvl << " -> " << lvl << ';';
		}

		if(!level_hp.empty()) {
			std::vector<std::string> values;
			values.reserve(level_hp.size());
			for(const LevelHpRow& r : level_hp) {
				values.push_back("(" + toon_id + "," + std::to_string(r.class_index) + "," +
								 std::to_string(r.level) + "," + std::to_string(r.hp) + "," +
								 std::to_string(r.base_hp) + ")");
			}
			body_exec_value_batches(
				db, "INSERT INTO character_level_hp (toon_id, class_index, level, hp, base_hp) VALUES ",
				" ON DUPLICATE KEY UPDATE hp = VALUES(hp), base_hp = VALUES(base_hp)", values);
		}

		/* Resistenze editpool: per slot si torna almeno al valore di prima
		 * della morte (max fra attuale e prima), edit e over separati. */
		std::vector<std::array<int, 3>> resist_now;
		int resist_restored = 0;
		{
			std::map<unsigned, std::pair<int, int>> cur_res;
			if(mysql_query_select_tx(db,
									 "SELECT damage_type, edit_value, overedit_value FROM "
									 "character_resistance WHERE toon_id = " + toon_id +
										 " AND (edit_value <> 0 OR overedit_value <> 0)",
									 res) &&
			   res) {
				while(MYSQL_ROW rr = mysql_fetch_row(res)) {
					cur_res[static_cast<unsigned>(sql_to_ll(rr[0], 0))] = {
						static_cast<int>(sql_to_ll(rr[1], 0)),
						static_cast<int>(sql_to_ll(rr[2], 0))};
				}
				mysql_free_result(res);
			}
			std::map<unsigned, std::pair<int, int>> target_res = cur_res;
			std::istringstream rs(resist_before);
			std::string item;
			while(std::getline(rs, item, ';')) {
				unsigned bit = 0;
				int e = 0;
				int o = 0;
				char c1 = 0;
				char c2 = 0;
				std::istringstream is(item);
				if(!(is >> bit >> c1 >> e >> c2 >> o) || c1 != ':' || c2 != ':' || bit == 0u) {
					continue;
				}
				auto& tgt = target_res[bit];
				const std::pair<int, int> want {std::max(tgt.first, e), std::max(tgt.second, o)};
				if(want == tgt) {
					continue;
				}
				tgt = want;
				std::ostringstream ups;
				ups << "INSERT INTO character_resistance "
					   "(toon_id, damage_type, edit_value, overedit_value) VALUES ("
					<< toon_id << ',' << bit << ',' << want.first << ',' << want.second
					<< ") ON DUPLICATE KEY UPDATE edit_value=" << want.first
					<< ", overedit_value=" << want.second;
				db->execute(ups.str().c_str());
				++resist_restored;
			}
			for(const auto& [bit, eo] : target_res) {
				if(eo.first != 0 || eo.second != 0) {
					resist_now.push_back({static_cast<int>(bit), eo.first, eo.second});
				}
			}
		}

		db->execute(("UPDATE character_death_history SET pg_restored_at = NOW(), "
					 "pg_restored_by = " +
					 db_sql_literal(by_name ? by_name : "", true) + " WHERE id = " +
					 std::to_string(history_id))
						.c_str());
		t.commit();
		body_digest_invalidate(std::string(name));
		resist_edit_persisted_store(name, resist_now);

		std::ostringstream msg;
		const auto exp_now = current.find("exp");
		msg << "XP " << (exp_now != current.end() ? exp_now->second : 0) << " -> "
			<< (target.count("exp") ? target["exp"] : 0) << ", max hp "
			<< (current.count("max_hit") ? current["max_hit"] : 0) << " -> "
			<< (target.count("max_hit") ? target["max_hit"] : 0) << '.';
		if(!levels_msg.str().empty()) {
			msg << " Livelli:" << levels_msg.str();
		}
		if(resist_restored > 0) {
			msg << " Resistenze editpool ridate: " << resist_restored << '.';
		}
		message_out = msg.str();
		mudlog(LOG_PLAYERS, "refund_restore_death_pg_mysql: %s pg restored from death history %llu "
			   "by %s (%s)",
			   name, history_id, by_name ? by_name : "?", message_out.c_str());
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "refund_restore_death_pg_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

void death_history_record_before_mysql(struct char_data* ch, struct char_data* killer,
									   int killed_by_type, long long died_epoch) {
#if !USE_MYSQL
	(void)ch;
	(void)killer;
	(void)killed_by_type;
	(void)died_epoch;
#else
	if(ch == nullptr || IS_NPC(ch) || GET_NAME(ch) == nullptr || died_epoch <= 0) {
		return;
	}
	try {
		const std::string toon_id = refund_toon_id_str(GET_NAME(ch));
		if(toon_id.empty()) {
			return;
		}
		const DeathPgSnap snap = death_snap_from_char(ch);
		std::string killer_name;
		if(killer != nullptr && GET_NAME_DESC(killer) != nullptr) {
			killer_name = GET_NAME_DESC(killer);
			if(killer_name.size() > 128) {
				killer_name.resize(128);
			}
		}
		const auto value_of = [&snap](const char* key) {
			const auto it = snap.stats.find(key);
			return it != snap.stats.end() ? it->second : 0LL;
		};
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::string level_hp = death_level_hp_text_tx(db, toon_id);
		std::ostringstream resist_txt;
		for(std::size_t slot = 0; slot < ch->edit_resistance.size(); ++slot) {
			const int e = ch->edit_resistance[slot];
			const int o = ch->overedit_resistance[slot];
			if(e == 0 && o == 0) {
				continue;
			}
			if(resist_txt.tellp() > 0) {
				resist_txt << ';';
			}
			resist_txt << (1u << slot) << ':' << e << ':' << o;
		}
		std::ostringstream ins;
		ins << "INSERT INTO character_death_history (toon_id, died_at, killer, killed_by_type, "
			   "room, exp_before, runes_before, levels_before, stats_before, level_hp, "
			   "resist_before) VALUES ("
			<< toon_id << ", FROM_UNIXTIME(" << died_epoch << "), "
			<< db_sql_literal(killer_name.c_str(), false) << ", " << killed_by_type << ", "
			<< static_cast<long>(ch->in_room) << ", " << value_of("exp") << ", "
			<< value_of("p_rune_dei") << ", "
			<< db_sql_literal(refund_kv_encode(snap.levels).c_str(), false) << ", "
			<< db_sql_literal(refund_kv_encode(snap.stats).c_str(), false) << ", "
			<< db_sql_literal(level_hp.c_str(), true) << ", "
			<< db_sql_literal(resist_txt.str().c_str(), true) << ')';
		db->execute(ins.str().c_str());
		t.commit();
		mudlog(LOG_PLAYERS, "death_history: %s before death exp=%lld runes=%lld killer=%s room=%ld",
			   GET_NAME(ch), value_of("exp"), value_of("p_rune_dei"),
			   killer_name.empty() ? "-" : killer_name.c_str(), static_cast<long>(ch->in_room));
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "death_history_record_before_mysql(%s): %s", GET_NAME(ch), e.what());
	}
#endif
}

void death_history_record_after_mysql(struct char_data* ch, long long died_epoch) {
#if !USE_MYSQL
	(void)ch;
	(void)died_epoch;
#else
	if(ch == nullptr || IS_NPC(ch) || GET_NAME(ch) == nullptr || died_epoch <= 0) {
		return;
	}
	try {
		const std::string toon_id = refund_toon_id_str(GET_NAME(ch));
		if(toon_id.empty()) {
			return;
		}
		const DeathPgSnap snap = death_snap_from_char(ch);
		const auto value_of = [&snap](const char* key) {
			const auto it = snap.stats.find(key);
			return it != snap.stats.end() ? it->second : 0LL;
		};
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		std::ostringstream upd;
		upd << "UPDATE character_death_history SET exp_after = " << value_of("exp")
			<< ", runes_after = " << value_of("p_rune_dei")
			<< ", levels_after = " << db_sql_literal(refund_kv_encode(snap.levels).c_str(), false)
			<< ", stats_after = " << db_sql_literal(refund_kv_encode(snap.stats).c_str(), false)
			<< " WHERE toon_id = " << toon_id << " AND died_at = FROM_UNIXTIME(" << died_epoch
			<< ") ORDER BY id DESC LIMIT 1";
		db->execute(upd.str().c_str());
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "death_history_record_after_mysql(%s): %s", GET_NAME(ch), e.what());
	}
#endif
}

void refund_history_purge_mysql() {
#if USE_MYSQL
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return;
	}
	try {
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const unsigned long long death_rows =
			refund_purge_keep_latest_events_tx(db, "DEATH", REFUND_DEATH_KEEP);
		const unsigned long long rent_rows =
			refund_purge_keep_latest_events_tx(db, "RENT_EXPIRED", 1);
		const unsigned long long scrap_rows =
			refund_purge_older_than_tx(db, "SCRAP", REFUND_SCRAP_DAYS);
		const unsigned long long manual_rows =
			refund_purge_older_than_tx(db, "MANUAL", REFUND_MANUAL_DAYS);
		const unsigned long long history_rows = death_history_purge_tx(db, REFUND_DEATH_KEEP);
		t.commit();
		mudlog(LOG_CHECK,
			   "refund history purge: DEATH %llu rows (keep %d events/toon), RENT_EXPIRED %llu "
			   "(keep latest), SCRAP %llu (> %d days), MANUAL %llu (> %d days), "
			   "character_death_history %llu (keep %d/toon)",
			   death_rows, REFUND_DEATH_KEEP, rent_rows, scrap_rows, REFUND_SCRAP_DAYS,
			   manual_rows, REFUND_MANUAL_DAYS, history_rows, REFUND_DEATH_KEEP);
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "refund_history_purge_mysql: %s", e.what());
	}
#endif
}

bool save_rent_mysql(const char* name, const struct obj_file_u& rent) {
#if !USE_MYSQL
	(void)name;
	(void)rent;
	return false;
#else
	if(!name || !*name) {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "save_rent_mysql: missing toon for %s", name);
		return false;
	}

	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::string toon_id = std::to_string(pg->id);
		save_rent_mysql_tx(db, toon_id, rent);
		t.commit();
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "save_rent_mysql: %s", e.what());
		return false;
	}
#endif
}

void vault_inventory_remove_rows_tx(const std::string& toon_id,
                                    const std::vector<unsigned long long>& ids) {
#if !USE_MYSQL
	(void)toon_id;
	(void)ids;
#else
	delete_inventory_ids_tx(Sql::getMysql(), toon_id, ids);
#endif
}

bool vault_inventory_add_rows_tx(struct char_data* ch, const std::string& toon_id,
                                 const std::vector<struct obj_data*>& objs,
                                 std::vector<unsigned long long>& new_ids) {
	new_ids.clear();
#if !USE_MYSQL
	(void)ch;
	(void)toon_id;
	(void)objs;
	return false;
#else
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return false;
	}
	/* Una riga per oggetto in coda (list_index max+1); il prossimo save
	 * incrementale riallinea ordine e parent. */
	const bool soft = inventory_soft_delete_supported_tx(db);
	const bool parent = inventory_parent_id_supported_tx(db);
	MYSQL_RES* res = nullptr;
	if(!mysql_query_select_tx(db,
	                          "SELECT COALESCE(MAX(list_index),-1) FROM character_inventory "
	                          "WHERE toon_id = " + toon_id,
	                          res) || !res) {
		return false;
	}
	MYSQL_ROW row = mysql_fetch_row(res);
	long long list_index = row ? sql_to_ll(row[0], -1) : -1;
	mysql_free_result(res);

	static obj_file_u tmp; /* grande: fuori dallo stack */
	for(struct obj_data* obj : objs) {
		tmp.number = 0;
		put_obj_in_store(obj, &tmp, ch);
		if(tmp.number != 1) {
			return false;
		}
		obj_file_elem& e = tmp.objects[0];
		e.depth = 0;
		e.wearpos = 0;
		++list_index;
		db->execute((std::string(inventory_insert_columns(soft, parent)) +
		             inventory_insert_values(toon_id, static_cast<int>(list_index), e, soft,
		                                     parent, -1, 0, 0,
		                                     inventory_wear_flags_override(obj))).c_str());
		if(!mysql_query_select_tx(db, "SELECT LAST_INSERT_ID()", res) || !res) {
			return false;
		}
		row = mysql_fetch_row(res);
		const unsigned long long inv_id =
			row ? static_cast<unsigned long long>(sql_to_ll(row[0], 0)) : 0;
		mysql_free_result(res);
		if(inv_id == 0) {
			return false;
		}
		for(int a = 0; a < MAX_OBJ_AFFECT; ++a) {
			const obj_affected_type& oa = e.affected[a];
			if(oa.location == 0 && oa.modifier == 0) {
				continue;
			}
			std::ostringstream aff;
			aff << "INSERT INTO character_inventory_affect "
			    << "(inventory_id, affect_slot, location, modifier) VALUES (" << inv_id << ","
			    << a << "," << static_cast<int>(oa.location) << ","
			    << static_cast<int>(oa.modifier) << ")";
			db->execute(aff.str().c_str());
		}
		new_ids.push_back(inv_id);
	}
	return true;
#endif
}

/* copy data from the file structure to a char struct */
void store_to_char(struct char_file_u* st, struct char_data* ch) {
	int i;
	int max;

	/* PG appena caricato: la prossima save rifa' il confronto completo col DB */
	body_digest_invalidate(std::string(st->name, strnlen(st->name, sizeof(st->name))));

	GET_SEX(ch) = st->sex;
	ch->player.iClass = st->iClass;

	for(i = MAGE_LEVEL_IND; i < MAX_CLASS; i++) {
		ch->player.level[i] = st->level[i];
	}

	/* to make sure all levels above the normal are 0 */
	for(i = MAX_CLASS; i < ABS_MAX_CLASS; i++) {
		ch->player.level[i] = 0;
	}
	ch->points.exp = st->points.exp;

	/* azzero i contatori delle posizioni */
	for(i = 0; i < MAX_POSITION; i++) {
		GET_TEMPO_IN(ch, i) = 0;
	}

	GET_POS_PREV(ch) = POSITION_STANDING;

	GET_RACE(ch) = st->race;

	ch->player.short_descr = 0;
	ch->player.long_descr = 0;

	if(*st->title) {
		CREATE(ch->player.title, char, strlen(st->title) + 1);
		strcpy(ch->player.title, st->title);
	}
	else {
		GET_TITLE(ch) = 0;
	}

	if(*st->description) {
		CREATE(ch->player.description, char, strlen(st->description) + 1);
		strcpy(ch->player.description, st->description);
	}
	else {
		ch->player.description = 0;
	}

	ch->player.hometown = st->hometown;

	ch->player.time.birth = st->birth;

	ch->player.time.played = st->played;

	ch->player.time.logon = time(0);

	for(i = 0; i <= MAX_TOUNGE - 1; i++) {
		ch->player.talks[i] = st->talks[i];
	}

	ch->player.weight = st->weight;
	ch->player.height = st->height;

	ch->player.oggetti = 0;

	ch->abilities = st->abilities;
	ch->tmpabilities = st->abilities;
	mudlog(LOG_SAVE, "<-Mana/Hits prima di reload: %d/%d", GET_MAX_MANA(ch),
		   GET_MAX_HIT(ch));
	ch->points = st->points;
	ch->edit_pool = st->edit_pool;
	{
		const SpellfailSnap sf = lookup_spellfail(st->name, sizeof(st->name));
		ch->edit_spellfail = sf.edit;
		ch->overedit_spellfail = sf.over;
		ch->overedit_dispel_bonus = sf.over_dispel;
		const ResistEditSnap rs = lookup_resist_edit(st->name, sizeof(st->name));
		ch->edit_resistance = rs.edit;
		ch->overedit_resistance = rs.over;
	}
	/* Snapshot SUBITO: affect_remove/affect_to_char chiamano affect_total →
	 * alter_* e clampano al max nudo prima di arrivare a fine funzione. */
	const sh_int load_hit = ch->points.hit;
	const sh_int load_mana = ch->points.mana;
	const sh_int load_move = ch->points.move;
	mudlog(LOG_SAVE, "<-Mana/Hits dopo reload    : %d/%d", GET_MAX_MANA(ch),
		   GET_MAX_HIT(ch));
	mudlog(LOG_SAVE, "<-MMana/MHits from points: %d/%d", ch->points.max_mana,
		   ch->points.max_hit);
	mudlog(LOG_SAVE, "<- Mana/ Hits from points: %d/%d", ch->points.mana,
		   ch->points.hit);

	SpaceForSkills(ch);

	if(IS_IMMORTAL(ch)) {
		max = 100;
	}
	else if(HowManyClasses(ch) >= 3) {
		max = 81;
	}
	else if(HowManyClasses(ch) == 2) {
		max = 86;
	}
	else {
		max = 95;
	}

	for(i = 0; i <= MAX_SKILLS - 1; i++) {
		ch->skills[i].flags = st->skills[i].flags;
		ch->skills[i].special = st->skills[i].special;
		ch->skills[i].nummem = st->skills[i].nummem;
		ch->skills[i].learned = MIN(st->skills[i].learned, max);
	}

	/* Specials */
	ch->specials.spells_to_learn = st->spells_to_learn;
	ch->specials.alignment = st->alignment;

	ch->specials.act = st->act;
	ch->specials.WimpyLevel = atoi(st->WimpyLevel);
	if(IS_SET(ch->specials.act, PLR_WIMPY)
			&& (ch->specials.WimpyLevel < 1
				|| ch->specials.WimpyLevel > GET_MAX_HIT(ch) / 3 * 2)) {
		ch->specials.WimpyLevel = GET_MAX_HIT(ch) / 5;
	}
	if(!IS_SET(ch->specials.act, PLR_WIMPY)) {
		ch->specials.WimpyLevel = 0;
	}

	ch->specials.carry_weight = 0;
	ch->specials.carry_items = 0;
	ch->specials.pmask = 0;
	ch->specials.poofin = 0;
	ch->specials.poofout = 0;
	ch->specials.group_name = 0;
	ch->points.armor = 100;
	ch->points.hitroll = 0;
	ch->points.damroll = 0;
	GET_EQ_SPELLPOWER(ch) = 0;
	ch->specials.affected_by = st->affected_by;
	ch->specials.affected_by2 = st->affected_by2;
	/* start_room salvata troncata a sh_int (rent in stanze > 32767): recupera il vnum */
	ch->specials.start_room = decode_sh_room(st->startroom);
	ch->player.vassallodi = 0;
	ch->specials.email = 0;
	ch->specials.realname = 0;
	ch->specials.authcode = 0;
	ch->specials.AuthorizedBy = 0;
	ch->specials.supporting = 0;
	ch->specials.bodyguarding = 0;
	ch->specials.bodyguard = 0;
	ch->specials.lastversion = 0;
	/* Reset posizioni */
	for(i = 0; i < MAX_POSITION; i++) {
		GET_TEMPO_IN(ch, i) = 0;
	}

	GET_POS_PREV(ch) = POSITION_STANDING;

	ch->player.speaks = st->speaks;
	ch->player.user_flags = st->user_flags;
	ch->player.combat_view = st->combat_view;
	/* vecchi bit COMBAT_* di user_flags -> combat_view (tutte le categorie) */
	combat_view::migrate_legacy(ch->player.user_flags, ch->player.combat_view);
	ch->player.extra_flags = st->extra_flags;
	ch->AgeModifier = st->agemod;
	CREATE(GET_NAME(ch), char, strlen(st->name) + 1);

	strcpy(GET_NAME(ch), st->name);

	/*GGPATCH*/
	if(*st->authcode) {

		CREATE(GET_AUTHCODE(ch), char, Registered::REG_CODELEN + 1);
		strncpy(GET_AUTHCODE(ch), st->authcode, Registered::REG_CODELEN);
	}
	else {
		GET_AUTHCODE(ch) = 0;
	}
	mudlog(LOG_PLAYERS, "Loading %s registrato come %s", GET_NAME(ch),
		   GET_AUTHCODE(ch));

	for(i = 0; i <= 4; i++) {
		ch->specials.apply_saving_throw[i] = 0;
	}

	for(i = 0; i <= 2; i++) {
		GET_COND(ch, i) = st->conditions[i];
	}

	/* Replace persisted affects (avoid stacking on repeated store_to_char). */
	while(ch->affected) {
		affect_remove(ch, ch->affected);
	}

	/* Add all spell effects.
	 * Do not skip by type: spells like invis/stone skin/barkskin/mirror images
	 * legitimately store multiple rows with the same type. The clear above already
	 * prevents stacking on repeated store_to_char. */
	for(i = 0; i < MAX_AFFECT; i++) {
		if(st->affected[i].type) {
			if(IsInnateAffectType(st->affected[i].type)) {
				continue;
			}
			/* Inside file, we had to save a fake structure because reserving space for the pointer was architecture dependend
			 * Now, we copy the data in a temporary structure.
			 * Fortunately, the passed value will be copied so we dont need to allocate memory
			 */

			struct affected_type temp_affect;
			temp_affect.bitvector = st->affected[i].bitvector;
			temp_affect.duration = st->affected[i].duration;
			temp_affect.location = st->affected[i].location;
			temp_affect.modifier = st->affected[i].modifier;
			temp_affect.type = st->affected[i].type;
			temp_affect.next = (struct affected_type*) NULL;
			if(temp_affect.type == STATUS_QUEST) {
				/* quest conclusa: il cooldown scorre anche offline */
				temp_affect.duration = static_cast<sh_int>(QuestDurationAfterOffline(
					temp_affect.modifier, temp_affect.duration,
					static_cast<long>(st->last_logon), static_cast<long>(time(nullptr))));
				if(temp_affect.duration <= 0 && st->affected[i].duration > 0) {
					continue;  /* cooldown finito mentre il pg era via */
				}
			}
			affect_to_char(ch, &temp_affect);
		}
	}
	mudlog(LOG_SAVE, "<-Mana/Hits dopo affect   : %d/%d", GET_MAX_MANA(ch),
		   GET_MAX_HIT(ch));

	/* load_room e' sh_int nel .dat: vnum 32768-65535 salvati negativi (vedi decode_sh_room) */
	ch->in_room = decode_sh_room(st->load_room);

	ch->term = 0;

	/* set default screen size */
	ch->size = 25;
	ch->width = 80;

	/* affect_total (e gli affect_* sopra) clampano al max nudo senza eq.
	 * Ripristina i valori del file: restano validi fino a dopo load_char_objs. */
	affect_total(ch);

	GET_HIT(ch) = load_hit;
	GET_MANA(ch) = load_mana;
	GET_MOVE(ch) = load_move;

	mudlog(LOG_SAVE, "<-Mana/Hits dopo affecttot : %d/%d", GET_MAX_MANA(ch),
		   GET_MAX_HIT(ch));
	ch->nMagicNumber = CHAR_VALID_MAGIC;
	/* Rimuove il FREEZE */
	if(IS_SET(ch->specials.act, PLR_FREEZE)) {
		REMOVE_BIT(ch->specials.act, PLR_FREEZE);
		mudlog(LOG_PLAYERS, "FREEZE removed from %s", GET_NAME(ch));
	}

} /* store_to_char */

/* copy vital data from a players char-structure to the file structure */
void char_to_store(struct char_data* ch, struct char_file_u* st) {
	int i;
	struct affected_type* af;
	struct obj_data* char_eq[MAX_WEAR];
	char buf[300];
	sh_int hit, mana, move;

	hit = GET_HIT(ch);
	mana = GET_MANA(ch);
	move = GET_MOVE(ch);

	/* Unaffect everything a character can be affected by */

	mudlog(LOG_SAVE, "Building Nebbie save snapshot for %s.", GET_NAME(ch));
	/* inizializzo area dummy */
	strcpy(st->dummy, "123456789012345678"); // SALVO la dummy e un array di 19
	for(i = 0; i < MAX_WEAR; i++) {
		if(ch->equipment[i]) {
			char_eq[i] = unequip_char(ch, i);
		}
		else {
			char_eq[i] = 0;
		}
	}
	mudlog(LOG_CHECK, "Removing all affects from %s", GET_NAME(ch));
	for(af = ch->affected, i = 0; af && i < MAX_AFFECT; af = af->next) {
		if(IsInnateAffectType(af->type)) {
			continue;
		}
			/* Inside file, we had to save a fake structure because reserving space for the pointer was architecture dependend
			 * Now, we need to assign item per item
			 */
			st->affected[i].bitvector = af->bitvector;
			st->affected[i].duration = af->duration;
			st->affected[i].location = af->location;
			st->affected[i].modifier = af->modifier;
			st->affected[i].type = af->type;
			st->affected[i].next = 0;
			/* subtract effect of the spell or the effect will be doubled */
			affect_modify(ch, st->affected[i].location,
						  st->affected[i].modifier, st->affected[i].bitvector, FALSE);
			snprintf(buf,sizeof(buf)-1, "Saving %s modifies %s by %d points", GET_NAME(ch),
					apply_types[st->affected[i].location],
					st->affected[i].modifier);
		i++;
		}
	for(; i < MAX_AFFECT; i++) {
			st->affected[i].type = 0; /* Zero signifies not used */
			st->affected[i].duration = 0;
			st->affected[i].modifier = 0;
			st->affected[i].location = 0;
			st->affected[i].bitvector = 0;
			st->affected[i].next = 0;
	}

	if(af != nullptr) {
		mudlog(LOG_CHECK, "WARNING: OUT OF STORE ROOM FOR AFFECTED TYPES!!!");
	}

	ch->tmpabilities = ch->abilities;

	st->birth = ch->player.time.birth;
	st->played = ch->player.time.played;
	st->played += (long)(time(0) - ch->player.time.logon);
	st->last_logon = time(0);

	ch->player.time.played = st->played;
	ch->player.time.logon = time(0);

	st->hometown = ch->player.hometown;

	st->weight = GET_WEIGHT(ch);
	st->height = GET_HEIGHT(ch);
	st->sex = GET_SEX(ch);
	st->iClass = ch->player.iClass;

	for(i = MAGE_LEVEL_IND; i < MAX_CLASS; i++) {
		st->level[i] = ch->player.level[i];
	}

	st->race = GET_RACE(ch);

	ch->specials.charging = 0; /* null it out to be sure. */
	ch->specials.charge_dir = -1; /* null it out */

    if(!affected_by_spell(ch,STATUS_QUEST)) {
        ch->specials.quest_ref = 0;
    }

	st->abilities = ch->abilities;

	st->points = ch->points;
	st->edit_pool = ch->edit_pool;

	st->alignment = ch->specials.alignment;
	st->spells_to_learn = ch->specials.spells_to_learn;
    if(!IS_SET(ch->specials.act, PLR_NEW_EQ))
    {
        SET_BIT(ch->specials.act, PLR_NEW_EQ);
    }
	st->act = ch->specials.act;
	st->affected_by = ch->specials.affected_by;
	st->affected_by2 = ch->specials.affected_by2;
	const int wimpy = std::clamp<int>(ch->specials.WimpyLevel, 0, 999);
	std::snprintf(st->WimpyLevel, sizeof(st->WimpyLevel), "%03d", wimpy);
	/* do not store group_name */
	st->startroom = ch->specials.start_room;
	st->extra_flags = ch->player.extra_flags;
	st->agemod = ch->AgeModifier;

	st->speaks = ch->player.speaks;
	st->user_flags = ch->player.user_flags;
	st->combat_view = ch->player.combat_view;

	st->points.armor = 100;
	st->points.hitroll = 0;
	st->points.damroll = 0;
	/* Dopo unequip, ch->points.hit/mana/move sono gia' clampati al max nudo.
	 * Persisti i valori pre-unequip (altrimenti al login resti "nudo"). */
	st->points.hit = hit;
	st->points.mana = mana;
	st->points.move = move;

	if(GET_TITLE(ch)) {
		strcpy(st->title, GET_TITLE(ch));
	}
	else {
		*st->title = '\0';
	}

	/*GGPATCH*/

	if(GET_AUTHBY(ch) && GET_AUTHCODE(ch)) {
		strncpy(st->authcode, GET_AUTHCODE(ch), Registered::REG_CODELEN);
	}
	else {
		*st->authcode = '\0';
	}

	if(ch->player.description) {
		strcpy(st->description, ch->player.description);
	}
	else {
		*st->description = '\0';
	}

	for(i = 0; i <= MAX_TOUNGE - 1; i++) {
		st->talks[i] = ch->player.talks[i];
	}

	for(i = 0; i <= MAX_SKILLS - 1; i++) {
		st->skills[i] = ch->skills[i];
		st->skills[i].flags = ch->skills[i].flags;
		st->skills[i].special = ch->skills[i].special;
		st->skills[i].nummem = ch->skills[i].nummem;
	}

	strcpy(st->name, GET_NAME(ch));
	remember_spellfail(st->name, sizeof(st->name), ch->edit_spellfail,
					   ch->overedit_spellfail, ch->overedit_dispel_bonus);
	{
		ResistEditSnap rs;
		rs.edit = ch->edit_resistance;
		rs.over = ch->overedit_resistance;
		remember_resist_edit(st->name, sizeof(st->name), rs);
	}

	for(i = 0; i <= 4; i++) {
		st->apply_saving_throw[i] = ch->specials.apply_saving_throw[i];
	}

	for(i = 0; i <= 2; i++) {
		st->conditions[i] = GET_COND(ch, i);
	}

	for(af = ch->affected, i = 0; i < MAX_AFFECT; i++) {
		if(af) {
			/* Add effect of the spell or it will be lost */
			/* When saving without quitting               */
			affect_modify(ch, st->affected[i].location,
						  st->affected[i].modifier, st->affected[i].bitvector, TRUE);
			af = af->next;
		}
	}

	{
		/* Stesso motivo del load rent: non rifare ego/align mentre si
		 * rimette l'eq appena tolta per il save. */
		const long room_bak = ch->in_room;
		ch->in_room = NOWHERE;
	for(i = 0; i < MAX_WEAR; i++) {
		if(char_eq[i]) {
			equip_char(ch, char_eq[i], i);
		}
		}
		ch->in_room = room_bak;
	}

	affect_total(ch);

	//FLYP 2003 Perdono
	/*if (strcmp(ch->has_killed,"perdonato")==0)
	 {
	 for(af = st->affected, i = 0; i<MAX_AFFECT; i++)
	 {
	 if (af && st->affected[i].bitvector==AFF2_PKILLER)
	 {
	 affect_remove (ch, af);
	 af = af->next;
	 }
	 }
	 }*/

    // rimuovo il realname se presente
    if(ch->specials.realname) {
        free(ch->specials.realname);
        ch->specials.realname = NULL;
    }

	/* Unequip ha clampato i current al max nudo; dopo re-equip ripristinali. */
	restore_char_points_after_equip(ch, hit, mana, move);
} /* Char to store */

/* write the vital data of a player to the player file */

/* Body del PG solo su MySQL: in gioco entrano solo PG migrati, il .dat non si scrive piu'. */
void save_char(struct char_data* ch, int load_room, int bonus) {
	struct char_file_u st;
	struct char_data* tmp = NULL;

	if(!IS_PC(ch)) {
		return;
	}

	if(IS_POLY(ch)) {
		if(!ch->desc) {
			return;
		}
		tmp = ch->desc->original;
		if(!tmp) {
			return;
		}
		/* Come do_save: durante il poly xp, oro e allineamento vivono sul mob.
		 * Assegnazioni (non somme): rifarle e' innocuo e SwitchStuff al return
		 * riassegna gli xp, quindi niente doppi conteggi. */
		if(!IS_IMMORTAL(tmp)) {
			GET_EXP(tmp) = GET_EXP(ch); /* come SwitchStuff: mai xp del mob a un immortale */
		}
		GET_GOLD(tmp) = GET_GOLD(ch);
		GET_ALIGNMENT(tmp) = GET_ALIGNMENT(ch);
	}
	/* non poly senza desc = linkdead: si salva lo stesso (prima ritornava e
	 * perdeva xp/oro da linkdead). */
	if(!tmp) {
		tmp = ch;
	}

	char_to_store(tmp, &st);

	st.load_room = encode_sh_room(load_room);
	st.last_logon += bonus * 60 * 60 * 24;
	/* la password non passa dal salvataggio (vedi db_update_toon_registry_tx) */
	st.pwd[0] = '\0';

#if USE_MYSQL
	/* riga toon letta una volta sola per il salvataggio DB */
	toonPtr known_toon;
	try {
		known_toon = Sql::getOne<toon>(toonQuery::name == std::string(GET_NAME(tmp)));
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "save_char: lookup toon %s: %s", GET_NAME(tmp), e.what());
		known_toon = toonPtr();
	}

	char_data* const ch_to_sync = save_char_resolve_pc(ch);
	if(ch_to_sync == nullptr) {
		mudlog(LOG_SYSERR, "save_char: cannot resolve PC for %s, body non salvato", GET_NAME(tmp));
		return;
	}
	/* la riga toon (title/level/lastlogin/lasthost) non tocca piu' la password */
	const unsigned db_flags = CHAR_DB_SAVE_BODY_TOON;
	/* Il pending si azzera solo se MySQL ha salvato (lo fa save_character_to_db_impl):
	 * se fallisce resta in coda e flush/body_save_pulse riprovano con backoff. */
	if(!save_character_to_db_impl(ch_to_sync, &st, nullptr, db_flags, nullptr, known_toon)) {
		mudlog(LOG_SYSERR, "save_char: save_character_to_db failed for %s",
			   GET_NAME(ch_to_sync));
	}
#else
	mudlog(LOG_SYSERR, "save_char: MySQL disattivato, %s non salvato", GET_NAME(tmp));
#endif
}

namespace {
/* Chi passare a save_char per salvare il PG: il corpo poly che lo controlla
 * se e' l'originale di un poly, altrimenti lui stesso (anche linkdead o dio
 * switchato: save_char ora salva anche senza descriptor). */
[[nodiscard]] struct char_data* body_save_carrier(struct char_data* pc) {
	if(pc->desc == nullptr) {
		for(struct descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
			/* d->character->desc == d: save_char esce subito su un poly senza desc */
			if(d->original == pc && d->character != nullptr && IS_POLY(d->character) &&
					d->character->desc == d) {
				return d->character;
			}
		}
	}
	return pc;
}

/* Dopo un save fallito il pending resta (xp non persistita), ma si riprova
 * fra qualche secondo invece che a ogni pulse (body_save_pulse salva un PG per pulse). */
constexpr unsigned long kBodySaveRetryPulses = 120;

void body_save_after_attempt(struct char_data* pc) {
	if(pc != nullptr && pc->body_save_pending_since != 0) {
		pc->body_save_pending_since = pulse + kBodySaveRetryPulses;
	}
}
} // namespace

void mark_body_save_pending(struct char_data* ch) {
	struct char_data* const pc = save_char_resolve_pc(ch);
	if(pc == nullptr || IS_NPC(pc)) {
		return;
	}
	if(pc->body_save_pending_since == 0) {
		pc->body_save_pending_since = pulse + 1;
	}
}

void flush_body_save(struct char_data* ch) {
	struct char_data* const pc = save_char_resolve_pc(ch);
	if(pc == nullptr || pc->body_save_pending_since == 0) {
		return;
	}
	struct char_data* const carrier = body_save_carrier(pc);
	if(carrier != nullptr) {
		/* pending azzerato solo da save_char se la persistenza riesce */
		save_char(carrier, AUTO_RENT, 0);
		body_save_after_attempt(pc);
	}
}

void body_save_pulse() {
	struct char_data* oldest = nullptr;
	struct char_data* oldest_carrier = nullptr;
	for(struct char_data* ch = character_list; ch != nullptr; ch = ch->next) {
		if(IS_NPC(ch) || ch->body_save_pending_since == 0) {
			continue;
		}
		/* in backoff dopo un save fallito: non ancora il suo turno */
		if(ch->body_save_pending_since > pulse + 1) {
			continue;
		}
		if(oldest != nullptr && ch->body_save_pending_since >= oldest->body_save_pending_since) {
			continue;
		}
		oldest = ch;
		oldest_carrier = body_save_carrier(ch);
	}
	if(oldest_carrier != nullptr) {
		/* pending azzerato solo da save_char se la persistenza riesce */
		save_char(oldest_carrier, AUTO_RENT, 0);
		body_save_after_attempt(oldest);
	}
}

void save_linkdead_players() {
	for(struct char_data* ch = character_list; ch != nullptr; ch = ch->next) {
		if(IS_NPC(ch) || ch->desc != nullptr) {
			continue;
		}
		bool is_poly_original = false;
		for(struct descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
			if(d->original == ch) {
				is_poly_original = true; /* lo salva il do_save del suo descriptor */
				break;
			}
		}
		if(!is_poly_original) {
			InventoryOverflowHold ov_hold;
			const bool ov_ok = inventory_overflow_begin_persist(ch, ov_hold);
			do_save(ch, "", 0); /* body + inventario, come al link loss */
			if(ov_ok) {
				inventory_overflow_finish_persist(ov_hold, true);
			}
		}
	}
}

void flush_all_pending_body_saves() {
	for(struct char_data* ch = character_list; ch != nullptr; ch = ch->next) {
		if(!IS_NPC(ch) && ch->body_save_pending_since != 0) {
			flush_body_save(ch);
		}
	}
}
/* void save_char(struct char_data *ch, sh_int load_room)
 {
 save_char(ch,load_room,0);
 } */

/* for possible later use with qsort */
int compare(struct player_index_element* arg1,
			struct player_index_element* arg2) {
	return (str_cmp(arg1->name, arg2->name));
}

/************************************************************************
 *  procs of a (more or less) general utility nature
 *
 ********************************************************************** */

int fwrite_string(FILE* fl, char* buf) {
	if(buf) {
		return (fprintf(fl, "%s~\n", buf));
	}
	else {
		return (fprintf(fl, "~\n"));
	}
}

char* fread_string(FILE* f1) {
	char buf[ MAX_STRING_LENGTH];
	int i = 0, tmp;
	char* pReturnString = NULL;

	buf[0] = '\0';

	while(i < MAX_STRING_LENGTH - 3) {
		if((tmp = fgetc(f1)) == EOF) {
			fread_note_error();
			if(!fread_is_quiet()) {
			mudlog(LOG_ERROR, "Error '%s' reading file in fread_string",
				   strerror(errno));
			}
			break;
		}

		if(tmp == '~') {
			break;
		}

		buf[i++] = (char) tmp;
		if(buf[i - 1] == '\n') {
			buf[i++] = '\r';
		}
	}

	if(i >= MAX_STRING_LENGTH - 3) {
		/* We filled the buffer */
		fread_note_error();
		if(!fread_is_quiet()) {
		mudlog(LOG_ERROR, "Line too long (fread_string). Flushing");
		}
		while((tmp = fgetc(f1)) != EOF)
			if(tmp == '~') {
				break;
			}
	}

	buf[i] = '\0';

	fgetc(f1);

	if(strlen(buf)) {

		/*     if (!malloc(strlen(buf)+1))
		 mudlog(LOG_ERROR,"Malloc ha ritornato un puntatore nullo"); */

		PushStatus("fread_string malloc");
		pReturnString = (char*) malloc(strlen(buf) + 1);
		if(pReturnString) {
			PushStatus("fread_string strcpy");
			strcpy(pReturnString, buf);
			PopStatus();
		}
		PopStatus();

		if(pReturnString == NULL) {
			mudlog(LOG_ERROR, "Fread_string:Errore nel ritornare la stringa %s",
				   buf);
		}
		fflush(NULL);

	}

	return pReturnString;
}

/****************************************************************************
 * Legge un numero dal file puntato da pFIle. Se il numero contiene il
 * carattere | le due porzioni di numero vengono addizionate. Ad esempio
 * 4|128 diventa 132. Molto utile per i flags.
 ****************************************************************************/
long fread_number_int(FILE* pFile, const char* cmdfile, int cmdline,
					  const char* infofile) {
	long number;
	bool sign;
	char c;
	char memo[1024];
	long l;
	l = 0;
	SetStatus(infofile);
	SetLine(cmdfile, cmdline);
	do {
		c = getc(pFile);
		if(l < 1023) {
			memo[l++] = c;
		}
	}
	while(isspace(c));

	number = 0;

	sign = FALSE;
	if(c == '+') {
		c = getc(pFile);
	}
	else if(c == '-') {
		sign = TRUE;
		c = getc(pFile);
		if(l < 1023) {
			memo[l++] = c;
		}

	}

	if(!isdigit(c)) {
		memo[l] = 0;
		fread_note_error();
		if(!fread_is_quiet()) {
			char errbuf[1200];
			snprintf(errbuf, sizeof(errbuf),
					 "Fread_number: bad char %c line %s Info: %s",
					 c, memo, infofile ? infofile : "");
			mudlog(LOG_ERROR, "%s", errbuf);
		PrintStatus(1);
		}
		ungetc(c, pFile);
		return 0;
	}

	while(isdigit(c)) {
		number = number * 10 + c - '0';
		c = getc(pFile);
	}

	if(sign) {
		number = 0 - number;
	}

	if(c == '|') {
		number += fread_number(pFile);
	}
	else if(c != ' ') {
		ungetc(c, pFile);
	}

	return number;
}

long fread_if_number(FILE* pFile) {
	long number;
	bool sign;
	char c;

	do {
		c = getc(pFile);
	}
	while(isspace(c));

	number = 0;

	sign = FALSE;
	if(c == '+') {
		c = getc(pFile);
	}
	else if(c == '-') {
		sign = TRUE;
		c = getc(pFile);
	}

	if(!isdigit(c)) {
		ungetc(c, pFile);
		return 0;
	}

	while(isdigit(c)) {
		number = number * 10 + c - '0';
		c = getc(pFile);
	}

	if(sign) {
		number = 0 - number;
	}

	if(c == '|') {
		number += fread_number(pFile);
	}
	else if(c != ' ') {
		ungetc(c, pFile);
	}

	return number;
}

bool fread_optional_same_line(FILE* pFile, long* out) {
	int c;

	if(out == nullptr || pFile == nullptr) {
		return false;
	}

	do {
		c = getc(pFile);
	} while(c == ' ' || c == '\t');

	if(c == EOF) {
		return false;
	}
	/* Newline / CR: campo assente, non consumare (serve alla riga dopo). */
	if(c == '\n' || c == '\r') {
		ungetc(c, pFile);
		return false;
	}

	ungetc(c, pFile);
	/* Qui il prossimo non-spazio e' sulla stessa riga: fread_number ok. */
	*out = fread_number(pFile);
	return true;
}

/* Opzionale sulla stessa riga di gold/exp/race; clamp 0..127. */
static void read_mob_base_spellpower(FILE* fl, struct char_data* mob) {
	long sp = 0;
	if(!fread_optional_same_line(fl, &sp)) {
		return;
	}
	if(sp < 0) {
		sp = 0;
	}
	if(sp > 127) {
		sp = 127;
	}
	GET_BASE_SPELLPOWER(mob) = static_cast<sbyte>(sp);
}

static int lookup_resistance_type_index(std::string_view token) {
	if(token.empty()) {
		return -1;
	}
	auto eq_ci = [](std::string_view a, std::string_view b) {
		if(a.size() != b.size()) {
			return false;
		}
		for(std::size_t i = 0; i < a.size(); ++i) {
			if(std::toupper(static_cast<unsigned char>(a[i])) !=
			   std::toupper(static_cast<unsigned char>(b[i]))) {
				return false;
			}
		}
		return true;
	};
	for(int i = 0; immunity_names[i] != nullptr && immunity_names[i][0] != '\n'; ++i) {
		if(eq_ci(token, immunity_names[i])) {
			return i;
		}
	}
	if(eq_ci(token, "ELEC") || eq_ci(token, "ELECTRICITY")) return 2;
	if(eq_ci(token, "ENERGY")) return 3;
	if(eq_ci(token, "BLUNT")) return 4;
	if(eq_ci(token, "PIERCE")) return 5;
	if(eq_ci(token, "SLASH")) return 6;
	if(eq_ci(token, "DRAIN")) return 9;
	if(eq_ci(token, "NONMAG")) return 13;
	return -1;
}

static void read_mob_resistance_overrides(FILE* fl, struct char_data* mob) {
	if(fl == nullptr || mob == nullptr) {
		return;
	}
	for(;;) {
		const long line_start = ftell(fl);
		int ch = fgetc(fl);
		while(ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
			ch = fgetc(fl);
		}
		if(ch != 'R' && ch != 'r') {
			if(line_start >= 0) {
				fseek(fl, line_start, SEEK_SET);
			}
			break;
		}
		const int sep = fgetc(fl);
		if(sep != ' ' && sep != '\t') {
			if(line_start >= 0) {
				fseek(fl, line_start, SEEK_SET);
			}
			break;
		}
		std::string line;
		int c = fgetc(fl);
		while(c != EOF && c != '\n') {
			if(c != '\r') {
				line.push_back(static_cast<char>(c));
			}
			c = fgetc(fl);
		}
		std::size_t pos = 0;
		while(pos < line.size()) {
			while(pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) {
				++pos;
			}
			if(pos >= line.size()) {
				break;
			}
			const std::size_t tok_start = pos;
			while(pos < line.size() && line[pos] != ' ' && line[pos] != '\t') {
				++pos;
			}
			const std::string_view type_tok(line.data() + tok_start, pos - tok_start);
			while(pos < line.size() && (line[pos] == ' ' || line[pos] == '\t')) {
				++pos;
			}
			if(pos >= line.size()) {
				break;
			}
			const std::size_t val_start = pos;
			while(pos < line.size() && line[pos] != ' ' && line[pos] != '\t') {
				++pos;
			}
			std::string_view val_tok(line.data() + val_start, pos - val_start);
			if(val_tok.size() > 1 && val_tok.front() == '+') {
				val_tok.remove_prefix(1);
			}
			int val = 0;
			const auto [ptr, ec] = std::from_chars(val_tok.data(), val_tok.data() + val_tok.size(), val);
			if(ec != std::errc{} || ptr != val_tok.data() + val_tok.size()) {
				const std::string bad_val(val_tok);
				mudlog(LOG_ERROR, "read_mob_resistance_overrides: valore non valido '%s' su mob #%d",
					   bad_val.c_str(), mob_index[mob->nr].iVNum);
				continue;
			}
			const int idx = lookup_resistance_type_index(type_tok);
			if(idx < 0) {
				const std::string bad_type(type_tok);
				mudlog(LOG_ERROR, "read_mob_resistance_overrides: tipo sconosciuto '%s' su mob #%d",
					   bad_type.c_str(), mob_index[mob->nr].iVNum);
				continue;
			}
			if(val < -100 || val > 100) {
				const int clamped = std::clamp(val, -100, 100);
				const std::string type_name(type_tok);
				mudlog(LOG_ERROR,
					   "read_mob_resistance_overrides: valore fuori range %d per '%s' su mob #%d (clampato a %d)",
					   val, type_name.c_str(), mob_index[mob->nr].iVNum, clamped);
				val = clamped;
			}
			SetMobBaseResistance(mob, idx, static_cast<short>(val));
		}
	}
}

void fwrite_flag(FILE* pFile, unsigned long ulFlags) {
	unsigned long ulBit = 1;
	short bPrimaVolta = TRUE;

	while(ulFlags) {
		if(ulFlags & 1) {
			if(!bPrimaVolta) {
				fprintf(pFile, "|");
			}
			else {
				bPrimaVolta = FALSE;
			}

			fprintf(pFile, "%lu", ulBit);
		}
		ulBit *= 2;
		ulFlags >>= 1;
	}
}

/* release memory allocated for a char struct */
void free_char(struct char_data* ch) {
	struct affected_type* af, *pNext = NULL;
	int i;

	if(auction->item) {  // SALVO pulisco in auction
		if(auction->seller == ch) {
			auction->seller = NULL;
		}
		if(auction->buyer == ch) {
			auction->buyer = NULL;
		}
	}
#ifndef NOEVENTS
	/* cancel point updates */
	for(i = 0; i < 3; i++)
		if(GET_POINTS_EVENT(ch, i)) {
			GET_POINTS_EVENT(ch, i) = NULL;
		}
#endif

	if(ch->nMagicNumber != CHAR_VALID_MAGIC) {
		mudlog(LOG_SYSERR,
			   "Characters char %s with uncorrect magic number in free_char!",
			   GET_NAME_DESC(ch));
		return;
	}

	mudlog(LOG_CHECK, "Freeing char %s (ADDR: %p, magic %d)", GET_NAME_DESC(ch),
		   ch, ch->nMagicNumber);

	purge_char_from_combat(ch);
	oedit_snapshot_clear(ch); /* snapshot oedit indicizzato per puntatore */
	/* Mob di un reset: il suo posto torna libero per il prossimo reset. */
	zone_slots::release(*ch);

	if(GET_NAME(ch)) {
		free(GET_NAME(ch));
		GET_NAME(ch) = NULL;
	}
	if(GET_PRINCE(ch)) {
		free(GET_PRINCE(ch));
		GET_PRINCE(ch) = NULL;
	}

	if(ch->specials.poofin) {
		free(ch->specials.poofin);
		ch->specials.poofin = NULL;
	}
	if(ch->specials.poofout) {
		free(ch->specials.poofout);
		ch->specials.poofout = NULL;
	}
	if(ch->specials.prompt) {
		free(ch->specials.prompt);
		ch->specials.prompt = NULL;
	}
	for(int sb = 0; sb < VT_STATUSBAR_LINES; ++sb) {
		if(ch->specials.statusbar[sb]) {
			free(ch->specials.statusbar[sb]);
			ch->specials.statusbar[sb] = nullptr;
		}
	}
	if(ch->specials.lastversion) {
		free(ch->specials.lastversion);
		ch->specials.lastversion = NULL;
	}
	if(ch->specials.email) {
		free(ch->specials.email);
		ch->specials.email = NULL;
	}
	if(ch->specials.realname) {
		free(ch->specials.realname);
		ch->specials.realname = NULL;
	}
	if(ch->specials.authcode) {
		free(ch->specials.authcode);
		ch->specials.authcode = NULL;
	}
	if(ch->specials.AuthorizedBy) {
		free(ch->specials.AuthorizedBy);
		ch->specials.AuthorizedBy = NULL;
	}
	if(ch->specials.supporting) {
		free(ch->specials.supporting);
		ch->specials.supporting = NULL;
	}
	if(ch->specials.bodyguarding) {
		free(ch->specials.bodyguarding);
		ch->specials.bodyguarding = NULL;
	}
	if(ch->specials.bodyguard) {
		free(ch->specials.bodyguard);
		ch->specials.bodyguard = NULL;
	}

	if(ch->player.title) {
		free(ch->player.title);
		ch->player.title = NULL;
	}
	if(ch->player.short_descr) {
		free(ch->player.short_descr);
		ch->player.short_descr = NULL;
	}
	if(ch->player.long_descr) {
		free(ch->player.long_descr);
		ch->player.long_descr = NULL;
	}
	if(ch->player.description) {
		free(ch->player.description);
		ch->player.description = NULL;
	}
	if(ch->player.sounds) {
		free(ch->player.sounds);
		ch->player.sounds = NULL;
	}
	if(ch->player.distant_snds) {
		free(ch->player.distant_snds);
		ch->player.distant_snds = NULL;
	}
	if(ch->specials.A_list) {
		for(i = 0; i < MAX_ALIAS; i++) {
			if(GET_ALIAS(ch, i)) {
				free(GET_ALIAS(ch, i));
				GET_ALIAS(ch, i) = NULL;
			}
		}
		free(ch->specials.A_list);
		ch->specials.A_list = NULL;
	}

	for(af = ch->affected; af; af = pNext) {
		pNext = af->next;
		affect_remove(ch, af);
	}

    if(ch->lastpkill)       // destroy
    {
        free(ch->lastpkill);
        ch->lastpkill = NULL;
    }

    if(ch->lastmkill)       // quests
    {
        free(ch->lastmkill);
        ch->lastmkill = NULL;
    }

	if(ch->skills) {
		free(ch->skills);
		ch->skills = NULL;
	}
	if(ch->desc) {
		ch->desc->character = nullptr;
		ch->desc = nullptr;
	}
	if(ch->nMagicNumber != CHAR_FREEDED_MAGIC) {
		ch->nMagicNumber = CHAR_FREEDED_MAGIC;
		free(ch);
	}

}

/* Sposta objects/<vnum> sotto deleted/objects/ e invalida obj_index. */
bool archive_object_file(int vnum, std::string& err) {
	char src[256];
	char dest[320];
	struct stat st;

	if(vnum < 1) {
		err = "vnum non valido";
		return false;
	}

	snprintf(src, sizeof(src), "%s/%d", OBJ_DIR, vnum);
	if(stat(src, &st) != 0 || !S_ISREG(st.st_mode)) {
		err = "file non trovato in objects/";
		return false;
	}

	auto ensure_dir = [](const char* path) -> bool {
		struct stat dst {};
		if(stat(path, &dst) == 0) {
			return S_ISDIR(dst.st_mode);
		}
		return mkdir(path, 0755) == 0 || errno == EEXIST;
	};

	if(!ensure_dir(DELETED_DIR) || !ensure_dir(DELETED_OBJ_DIR)) {
		err = "impossibile creare deleted/objects/";
		return false;
	}

	snprintf(dest, sizeof(dest), "%s/%d", DELETED_OBJ_DIR, vnum);
	if(stat(dest, &st) == 0) {
		snprintf(dest, sizeof(dest), "%s/%d.%ld", DELETED_OBJ_DIR, vnum,
				 static_cast<long>(time(nullptr)));
	}

	if(rename(src, dest) != 0) {
		err = "rename verso deleted/objects/ fallito";
		return false;
	}

	const int rnum = real_object(vnum);
	if(rnum >= 0) {
		if(obj_index[rnum].data) {
			free_obj(static_cast<struct obj_data*>(obj_index[rnum].data));
			obj_index[rnum].data = nullptr;
		}
		if(obj_index[rnum].name) {
			free(obj_index[rnum].name);
		}
		obj_index[rnum].name = strdup("(deleted)");
		obj_index[rnum].pos = -1;
	}

	mudlog(LOG_CHECK, "archive_object_file: %s -> %s", src, dest);
	return true;
}

/* release memory allocated for an obj struct */
void free_obj(struct obj_data* obj) {
	struct extra_descr_data* pExDescr, *next_one;

	if(!obj) {
		/* bug fix, msw */
		mudlog(LOG_SYSERR, "!obj in free_obj, db.c");
		return;
	}
	free(obj->name);
	obj->name = NULL;
	free(obj->description);
	obj->description = NULL;
	free(obj->short_description);
	obj->short_description = NULL;
	free(obj->action_description);
	obj->action_description = NULL;

	for(pExDescr = obj->ex_description; pExDescr; pExDescr = next_one) {
		if(pExDescr->nMagicNumber == EXDESC_VALID_MAGIC) {
			next_one = pExDescr->next;
			pExDescr->nMagicNumber = EXDESC_FREED_MAGIC;
			free(pExDescr->keyword);
			pExDescr->keyword = NULL;
			free(pExDescr->description);
			pExDescr->description = NULL;
			free(pExDescr);
		}
		else {
			next_one = NULL;
			mudlog(LOG_SYSERR,
				   "Invalid extra description freeing object in free_obj (db.c)");
		}
	}
	obj->ex_description = NULL;

	free(obj->szForbiddenWearToChar);
	obj->szForbiddenWearToChar = NULL;
	free(obj->szForbiddenWearToRoom);
	obj->szForbiddenWearToRoom = NULL;

	free(obj);
}

/** Legge un file di testo in buf (max MAX_STRING_LENGTH-1). Ritorna 0 ok, -1 errore. */
int file_to_string(const char* name, char* buf) {
	if(!name || !buf) {
		return -1;
	}
	buf[0] = '\0';

	std::ifstream file(name);
	if(!file.is_open()) {
		mudlog(LOG_ERROR, "Unable to open %s, continuing", name);
		return -1;
	}

	std::ostringstream oss;
	oss << file.rdbuf();
	std::string content = oss.str();

	const std::size_t max_len = MAX_STRING_LENGTH - 1;
	int rc = 0;
	if(content.size() > max_len) {
		mudlog(LOG_ERROR, "File %s too big for buffer (len: %zu)!", name,
			content.size());
		content.resize(max_len);
		rc = -1;
	}

	std::memcpy(buf, content.data(), content.size());
	buf[content.size()] = '\0';
	return rc;
}

void ClearDeadBit(struct char_data* ch) {
}

/* clear some of the the working variables of a char */
void restore_char_points_after_equip(struct char_data* ch, int hit, int mana,
									int move) {
	if(!ch) {
		return;
	}

	/* std::min: evita Alarmud::MIN e lascia i current fino al max con eq. */
	GET_HIT(ch) = std::min(hit, GET_MAX_HIT(ch));
	GET_MANA(ch) = std::min(mana, GET_MAX_MANA(ch));
	GET_MOVE(ch) = std::min(move, GET_MAX_MOVE(ch));

	if(GET_HIT(ch) <= 0) {
		GET_HIT(ch) = 1;
	}
	if(GET_MANA(ch) <= 0) {
		GET_MANA(ch) = 1;
	}
	if(GET_MOVE(ch) <= 0) {
		GET_MOVE(ch) = 1;
	}

	alter_hit(ch, 0);
	alter_mana(ch, 0);
	alter_move(ch, 0);
}

void reset_char_and_load_objs(struct char_data* ch, bool ghost) {
	if(!ch) {
		return;
	}

	const int hit = GET_HIT(ch);
	const int mana = GET_MANA(ch);
	const int move = GET_MOVE(ch);

	reset_char(ch);
	load_char_objs(ch, ghost);
	affect_total(ch);
	restore_char_points_after_equip(ch, hit, mana, move);
	mudlog(LOG_SAVE, "reset_char_and_load_objs %s: hit %d (max %d, saved %d)",
		   GET_NAME(ch), GET_HIT(ch), GET_MAX_HIT(ch), hit);
}

void reset_char(struct char_data* ch) {
	double ratio = 0.0;
	int i;
	double absmaxhp;
	mudlog(LOG_SAVE, "Resetting char %s", GET_NAME(ch));
	for(i = 0; i < MAX_WEAR; i++) {  /* Initializing */
		ch->equipment[i] = 0;
	}

	ch->player.oggetti = 0;
	ch->followers = 0;
	ch->master = 0;
	ch->carrying = 0;
	ch->next = 0;

	ch->immune = 0;
	ch->M_immune = 0;
	ch->susc = 0;
	ch->resistance.fill(0);
	ch->mult_att = 1.0;

	if(!GET_RACE(ch)) {
		GET_RACE(ch) = RACE_HUMAN;
	}

	for(i = 0; i < MAX_CLASS; i++) {
		if(GET_LEVEL(ch, i) > IMMENSO) {
			GET_LEVEL(ch, i) = 51;
		}
	}

	SET_BIT(ch->specials.act, PLR_ECHO);

	ch->hunt_dist = 0;
	ch->hatefield = 0;
	ch->fearfield = 0;
	ch->hates.clist = 0;
	ch->fears.clist = 0;

	/* AC adjustment */
	GET_AC(ch) = 100;

	GET_HITROLL(ch) = 0;
	GET_DAMROLL(ch) = 0;
	GET_EQ_SPELLPOWER(ch) = 0;

	ch->next_fighting = 0;
	ch->next_in_room = 0;
	ch->specials.fighting = 0;
    ch->specials.quest_ref = 0;
    ch->specials.eq_val_idx = 0.0;
	ch->specials.PosPrev = POSITION_STANDING;
	for(i = 0; i < MAX_POSITION; i++) {
		ch->specials.TempoPassatoIn[i] = 0;
	}
	ch->specials.position = POSITION_STANDING;
	ch->specials.default_pos = POSITION_STANDING;
	ch->specials.carry_weight = 0;
	ch->specials.carry_items = 0;
	ch->specials.spellfail = 101;


	/* Achievements / quest tracking */
	for(auto& row : ch->specials.achievements) {
		std::fill(std::begin(row), std::end(row), 0);
	}
	std::fill(std::begin(ch->specials.mercy), std::end(ch->specials.mercy), 0);
	for(auto& row : ch->specials.quest_mob) {
		std::fill(std::begin(row), std::end(row), 0);
	}
	for(auto& row : ch->specials.achie_paid_level) {
		std::fill(std::begin(row), std::end(row), -1);
	}

	if(GET_HIT(ch) <= 0) {
		GET_HIT(ch) = 1;
	} /*** SALVO il regen parte prima di uscire ***/
	if(GET_MOVE(ch) <= 0) {
		GET_MOVE(ch) = 1;
	}
	if(GET_MANA(ch) <= 0) {
		GET_MANA(ch) = 1;
	}
	ch->points.max_mana = 0;
	ch->points.max_move = GET_CON(ch) + number(0, 6) - 3;
	ch->points.mana_gain = 0;
	ch->points.move_gain = 0;
	ch->points.hit_gain = 0;

	if(IS_IMMORTAL(ch)) {
		GET_BANK(ch) = 0;
		GET_GOLD(ch) = 1000000;
	}

	if(GET_BANK(ch) > GetMaxLevel(ch) * 10000) {
		mudlog(LOG_PLAYERS, "%s has %d coins in bank.", GET_NAME(ch),
			   GET_BANK(ch));
	}
	if(GET_GOLD(ch) > GetMaxLevel(ch) * 10000) {
		mudlog(LOG_PLAYERS, "%s has %d coins.", GET_NAME(ch), GET_GOLD(ch));
	}

	/* rimettiamo a posto le condizioni di affamato od assetato in modo che
	 * qualche bug non tolga la necessita di bere o di mangiare al PC >:) */
	if(!IS_IMMORTALE(ch)) {
		if(GET_COND(ch, DRUNK) < 0) {
			GET_COND(ch, DRUNK) = 0;
		}
		if(GET_COND(ch, FULL) < 0) {
			GET_COND(ch, FULL) = 0;
		}
		if(GET_COND(ch, THIRST) < 0) {
			GET_COND(ch, THIRST) = 0;
		}
	}

	/*
	 * Class specific Stuff
	 */

	ClassSpecificStuff(ch);

	if(HasClass(ch, CLASS_MONK)) {
		GET_AC(ch) -= MIN(150, (GET_LEVEL(ch, MONK_LEVEL_IND) * 5));
		ch->points.max_move += GET_LEVEL(ch, MONK_LEVEL_IND);
	}

	/*
	 * racial stuff
	 */
	SetRacialStuff(ch);

	/*
	 * update the affects on the character.
	 */

	ch->specials.sev = LOG_SYSERR | LOG_ERROR | LOG_CONNECT;
#if 0
	for(af = ch->affected; af; af = af->next) {
		affect_modify(ch, af->location, af->modifier, af->bitvector, TRUE);
	}
#endif
	if(!HasClass(ch, CLASS_MONK)) {
		GET_AC(ch) += dex_app[(int) GET_DEX(ch)].defensive;
	}

	/* could add barbarian double dex bonus here.... ... Nah! */

	if(GET_AC(ch) > 100) {
		GET_AC(ch) = 100;
	}

	/*
	 * clear out the 'dead' bit on characters
	 */
	if(ch->desc) {
		ClearDeadBit(ch);
	}
	/*
	 * Clear out berserk flags case there was a crash in a fight
	 */
	if(IS_SET(ch->specials.affected_by2, AFF2_BERSERK)) {
		REMOVE_BIT(ch->specials.affected_by2, AFF2_BERSERK);
	}
	/*
	 * Clear out Parry flags case there was a crash in a fight
	 */
	if(IS_SET(ch->specials.affected_by2, AFF2_PARRY)) {
		REMOVE_BIT(ch->specials.affected_by2, AFF2_PARRY);
	}
	/*
	 * Clear out MAILING flags case there was a crash
	 */
	if(IS_SET(ch->specials.act, PLR_MAILING)) {
		REMOVE_BIT(ch->specials.act, PLR_MAILING);
	}

	/*
	 * Clear out objedit flags
	 */
	if(IS_SET(ch->player.user_flags, CAN_OBJ_EDIT)) {
		REMOVE_BIT(ch->player.user_flags, CAN_OBJ_EDIT);
	}
	/*
	 * Clear out group/order/AFK flags
	 */

	REMOVE_BIT(ch->specials.affected_by, AFF_GROUP);
	if(IS_SET(ch->specials.affected_by2, AFF2_CON_ORDER)) {
		REMOVE_BIT(ch->specials.affected_by2, AFF2_CON_ORDER);
	}
	if(IS_AFFECTED2(ch, AFF2_AFK)) {
		REMOVE_BIT(ch->specials.affected_by2, AFF2_AFK);
	}

	/*
	 * Remove bogus flags on mortals
	 */

	if(IS_SET(ch->specials.act, PLR_NOHASSLE) && GetMaxLevel(ch) < IMMORTALE) {
		REMOVE_BIT(ch->specials.act, PLR_NOHASSLE);
	}

	/* check spells and if lower than 95 remove special flag */
	if(!IS_IMMORTALE(ch)) {
		for(i = 0; i < MAX_SKILLS - 1; i++) {
			if(ch->skills[i].learned < 95||
					!IS_SET(ch->skills[i].flags, SKILL_KNOWN)) {
				ch->skills[i].special = 0;
			}
		}
	}

	SetDefaultLang(ch);

	/* Imposta i livelli di default obbligatori per gli dei */
	//if( !strcmp(GET_NAME(ch),"Isildur"))
	//{
	//GET_LEVEL(ch,0) = 60;
	//}
	//if( !strcmp(GET_NAME(ch),"Flyp"))
	//{
	//GET_LEVEL(ch,0) = 60;
	//}

	if(!strcmp(GET_NAME(ch), "Alar")) {         //Giovanni
		GET_LEVEL(ch, 0) = 60;
	}
	if(!strcmp(GET_NAME(ch), "Isildur")) {      //Nicola
		GET_LEVEL(ch, 0) = 59;
	}
	if(!strcmp(GET_NAME(ch), "Requiem")) {      //Francesco
		GET_LEVEL(ch, 0) = 59;
	}
	if(!strcmp(GET_NAME(ch), "Flyp")) {         //Enrico
		GET_LEVEL(ch, 0) = 59;
	}
	if(!strcmp(GET_NAME(ch), "Nihil")) {        //Marco
		GET_LEVEL(ch, 0) = 58;

        if(PORT == DEVEL_PORT)                  //Marco su DEVEL_PORT
        {
            GET_LEVEL(ch, 0) = 59;
        }
	}
	if(!strcmp(GET_NAME(ch), "LadyOfPain")) {   //Giuseppe
		GET_LEVEL(ch, 0) = 58;

        if(PORT == DEVEL_PORT)                  //Giuseppe su DEVEL_PORT
        {
            GET_LEVEL(ch, 0) = 59;
        }
	}
    if(!strcmp(GET_NAME(ch), "Croneh"))  {       //Corrado
        GET_LEVEL(ch, 0) = 59;
    }

    /* Montero 10-Sep-2018 db.cpp: controllo se il livello del toon e' >= 58 */
    if ( GET_LEVEL(ch, 0) >= 58 )
    {
        /* assegno i livelli se >= 58 */
        for(i = 0; i < MAX_CLASS; i++)
        {
            if(GET_LEVEL(ch, i) < GetMaxLevel(ch)) {
                GET_LEVEL(ch, i) = GetMaxLevel(ch);
            }
        }

        /* le classi */
        for(i = 1; i <= CLASS_PSI; i *= 2)
        {
            if(!HasClass(ch, i)) {
                ch->player.iClass += i;
            }
        }

        /* le skill */
        for(i = 0; i <= MAX_SKILLS - 1; i++)
        {
            ch->skills[i].learned = 100;
            ch->skills[i].flags = 1;        // con 0 non vengono mostrate con prac classe, con 1 si
            ch->skills[i].special = 1;
            ch->skills[i].nummem = 0;
        }


    } /* fine Montero 10-Sep-2018 db.cpp */

	/* this is to clear up bogus levels on people that where here before */
	/* these classes where made... */

	if(!HasClass(ch, CLASS_MAGIC_USER)) {
		ch->player.level[0] = 0;
	}
	if(!HasClass(ch, CLASS_CLERIC)) {
		ch->player.level[1] = 0;
	}
	if(!HasClass(ch, CLASS_WARRIOR)) {
		ch->player.level[2] = 0;
	}
	if(!HasClass(ch, CLASS_THIEF)) {
		ch->player.level[3] = 0;
	}
	if(!HasClass(ch, CLASS_WARRIOR)) {
		ch->player.level[2] = 0;
	}
	if(!HasClass(ch, CLASS_DRUID)) {
		ch->player.level[4] = 0;
	}
	if(!HasClass(ch, CLASS_MONK)) {
		ch->player.level[5] = 0;
	}
	if(!HasClass(ch, CLASS_BARBARIAN)) {
		ch->player.level[6] = 0;
	}
	if(!HasClass(ch, CLASS_SORCERER)) {
		ch->player.level[7] = 0;
	}
	if(!HasClass(ch, CLASS_PALADIN)) {
		ch->player.level[8] = 0;
	}
	if(!HasClass(ch, CLASS_RANGER)) {
		ch->player.level[9] = 0;
	}
	if(!HasClass(ch, CLASS_PSI)) {
		ch->player.level[10] = 0;
	}
	for(i = MAX_CLASS; i < ABS_MAX_CLASS; i++) {
		ch->player.level[i] = 0;
	}
	/* Qui viene impostato il flag PKILL
	 * per i personaggi dal 31esimo livello in su e rimosso per gli immortali
	 * */
	if(GetMaxLevel(ch) >= INIZIATO) {
		if(IS_PC(
					ch) && !IS_IMMORTALE(ch) && !IS_SET(ch->player.user_flags, RACE_WAR)) {
			send_to_char(
				"$c0115      ATTENTO! ADESSO SEI PKILL                $c0007\n\r",
				ch);
			SET_BIT(ch->player.user_flags, RACE_WAR);
		}
		if(IS_PC(ch) && IS_IMMORTAL(ch)) {
			REMOVE_BIT(ch->player.user_flags, RACE_WAR);
		}

	}
	/* Controlli per giocatori scorretti */
	if(GetMaxLevel(ch) >= DIO_MINORE) {
		ratio = 0.0;
	}
	else if(GetMaxLevel(ch) >= BARONE) {
		ratio = 0.8;
	}
	else if(GetMaxLevel(ch) >= MAESTRO) {
		ratio = 0.7;
	}
	else if(GetMaxLevel(ch) >= ESPERTO) {
		ratio = 0.6;
	}
	else if(GetMaxLevel(ch) >= INIZIATO) {
		ratio = 0.4;
	}
	else if(GetMaxLevel(ch) >= ALLIEVO) {
		ratio = 0.2;
	}
	else if(GetMaxLevel(ch) >= NOVIZIO) {
		ratio = 0.1;
	}

	{
		if((ch->player.time.played / SECS_PER_REAL_HOUR)
				< (ratio * GetTotLevel(ch))) {
			int minplayed = (ch->player.time.played % SECS_PER_REAL_HOUR) / 60;
			buglog(LOG_PLAYERS,
				   "%s ha fatto %d livelli in %5d ore e %2d minuti",
				   GET_NAME(ch), GetTotLevel(ch),
				   (ch->player.time.played / SECS_PER_REAL_HOUR), minplayed);
		}
	}

	/* Controllo sugli hp, per bug o trucchi*/
	absmaxhp = (float) GetExtimatedHp(ch);
	ratio = (float) GET_MHIT(ch) / absmaxhp;
	if(ratio > 1.0) {
		buglog(LOG_SYSERR, "%s ha %d hp (stimati: %f) ratio %f", GET_NAME(ch),
			   hit_limit(ch), absmaxhp, ratio);
	}

	/* start regening new points */
	alter_hit(ch, 0);
	alter_mana(ch, 0);
	alter_move(ch, 0);

	if(ratio > 1.19) {
		if(GetMaxLevel(ch) > CHUMP) {
			FrozeHim(ch, GET_MHIT(ch));
		}
	}
}

/* clear ALL the working variables of a char and do NOT free any space alloc'ed*/
void clear_char(struct char_data* ch) {
	memset(ch, '\0', sizeof(struct char_data));

	ch->in_room = NOWHERE;
	ch->specials.was_in_room = NOWHERE;
	ch->specials.position = POSITION_STANDING;
	ch->specials.default_pos = POSITION_STANDING;
	GET_AC(ch) = 100; /* Basic Armor */
	ch->size = 25;
	ch->width = 80;
	ch->nMagicNumber = CHAR_VALID_MAGIC;
}

void clear_object(struct obj_data* obj) {
	memset(obj, '\0', sizeof(struct obj_data));

	obj->item_number = -1;
	obj->in_room = NOWHERE;
	obj->eq_pos = -1;
}

/* initialize a new character only if class is set */
void init_char(struct char_data* ch) {
	int i;

	/* *** if this is our first player --- he be God *** */
	mudlog(LOG_CHECK, "Creazione di %s in corso", GET_NAME(ch));

	if((top_of_p_table < 0) || !strcmp(GET_NAME(ch), "Alar")) {

		mudlog(LOG_CHECK, "Building FIRST CHAR, setting up IMPLEMENTOR STATUS!");

		GET_EXP(ch) = 500000000;
		GET_LEVEL(ch, 0) = IMMENSO;
		ch->points.max_hit = 1000;

		/* set all levels */

		for(i = 0; i < MAX_CLASS; i++) {
			if(GET_LEVEL(ch, i) < GetMaxLevel(ch)) {
				GET_LEVEL(ch, i) = GetMaxLevel(ch);
			}
		}/* for */

		/* set all classes */
		for(i = 1; i <= CLASS_PSI; i *= 2) {
			if(!HasClass(ch, i)) {
				ch->player.iClass += i;
			}
		} /* for */

	} /* end implmentor setup */

	set_title(ch);

	ch->player.short_descr = 0;
	ch->player.long_descr = 0;
	ch->player.description = 0;

	ch->player.hometown = number(1, 4);

	ch->player.time.birth = time(0);
	ch->player.time.played = 0;
	ch->player.time.logon = time(0);

	SET_BIT(ch->player.user_flags, USE_PAGING);

	for(i = 0; i < MAX_TOUNGE; i++) {
		ch->player.talks[i] = 0;
	}

	ch->abilities.str = 9;
	ch->abilities.intel = 9;
	ch->abilities.wis = 9;
	ch->abilities.dex = 9;
	ch->abilities.con = 9;
	ch->abilities.chr = 9;
	ch->tmpabilities = ch->abilities;

	/* make favors for sex */
	switch(GET_RACE(ch)) {
	case RACE_HUMAN:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(120, 180);
			ch->player.height = number(160, 200);
		}
		else {
			ch->player.weight = number(100, 160);
			ch->player.height = number(150, 180);
		}
		break;

	case RACE_DWARF:
	case RACE_GNOME:
	case RACE_DARK_DWARF:
	case RACE_DEEP_GNOME:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(120, 180);
			ch->player.height = number(100, 150);
		}
		else {
			ch->player.weight = number(100, 160);
			ch->player.height = number(100, 150);
		}
		break;

	case RACE_HALFLING:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(70, 120);
			ch->player.height = number(80, 120);
		}
		else {
			ch->player.weight = number(60, 110);
			ch->player.height = number(70, 115);
		}
		break;

	case RACE_ELVEN:
	case RACE_DARK_ELF:
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
	case RACE_SEA_ELF:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(100, 150);
			ch->player.height = number(160, 200);
		}
		else {
			ch->player.weight = number(80, 230);
			ch->player.height = number(150, 180);
		}
		break;

	case RACE_HALF_ELVEN:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(110, 160);
			ch->player.height = number(140, 180);
		}
		else {
			ch->player.weight = number(90, 150);
			ch->player.height = number(140, 170);
		}
		break;

	case RACE_HALF_OGRE:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(200, 400);
			ch->player.height = number(200, 230);
		}
		else {
			ch->player.weight = number(180, 350);
			ch->player.height = number(190, 220);
		}
		break;

	case RACE_HALF_ORC:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(120, 180);
			ch->player.height = number(160, 200);
		}
		else {
			ch->player.weight = number(100, 160);
			ch->player.height = number(150, 180);
		}
		break;

	case RACE_HALF_GIANT:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(300, 900);
			ch->player.height = number(300, 400);
		}
		else {
			ch->player.weight = number(250, 800);
			ch->player.height = number(290, 350);
		}
		break;

	case RACE_ORC:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(140, 200);
			ch->player.height = number(150, 190);
		}
		else {
			ch->player.weight = number(120, 180);
			ch->player.height = number(140, 170);
		}
		break;

	case RACE_GOBLIN:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(60, 90);
			ch->player.height = number(130, 160);
		}
		else {
			ch->player.weight = number(60, 90);
			ch->player.height = number(120, 150);
		}
		break;

	case RACE_DEMON:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(120, 150);
			ch->player.height = number(150, 190);
		}
		{
			ch->player.weight = number(135, 170);
			ch->player.height = number(160, 200);
		}
		break;

	case RACE_TROLL:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(220, 430);
			ch->player.height = number(210, 250);
		}
		else {
			ch->player.weight = number(200, 400);
			ch->player.height = number(200, 240);
		}
		break;

	default:
		if(ch->player.sex == SEX_MALE) {
			ch->player.weight = number(120, 180);
			ch->player.height = number(160, 200);
		}
		else {
			ch->player.weight = number(100, 160);
			ch->player.height = number(150, 180);
		}
	}

	ch->points.mana = GET_MAX_MANA(ch);
	ch->points.hit = GET_MAX_HIT(ch);
	ch->points.move = GET_MAX_MOVE(ch);

	ch->points.armor = 100;

	if(!ch->skills) {
		SpaceForSkills(ch);
	}

	for(i = 0; i <= MAX_SKILLS - 1; i++) {
		if(GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) {
			ch->skills[i].learned = 0;
			ch->skills[i].flags = 0;
			ch->skills[i].special = 0;
			ch->skills[i].nummem = 0;
		}
		else {
			ch->skills[i].learned = 100;
			ch->skills[i].flags = 0;
			ch->skills[i].special = 1;
			ch->skills[i].nummem = 0;
		}
	}

	ch->specials.affected_by = 0;
	ch->specials.spells_to_learn = 0;

	for(i = 0; i < 5; i++) {
		ch->specials.apply_saving_throw[i] = 0;
	}

	if(GetMaxLevel(ch) > CREATORE) {
		for(i = 0; i < 3; i++) {
			GET_COND(ch, i) = -1;
		}
	}
	else {
		GET_COND(ch, FULL) = 24;
		GET_COND(ch, THIRST) = 24;
		GET_COND(ch, DRUNK) = 0;
	}
}

/* returns the real number of the monster with given virtual number */
int real_mobile(int iVNum) {
	int bot, top, mid;

	bot = 0;
	top = top_of_sort_mobt - 1;

	/* perform binary search on mob-table */
	for(;;) {
		mid = (bot + top) / 2;

		if((mob_index + mid)->iVNum == iVNum) {
			return (mid);
		}
		if(bot >= top) {
			/* start unsorted search now */
			for(mid = top_of_sort_mobt; mid < top_of_mobt; mid++)
				if((mob_index + mid)->iVNum == iVNum) {
					return (mid);
				}
			return (-1);
		}
		if((mob_index + mid)->iVNum > iVNum) {
			top = mid - 1;
		}
		else {
			bot = mid + 1;
		}
	}
	return -1;
}

/* returns the real number of the object with given virtual number */
int real_object(int nVNum) {
	long bot, top, mid;

	bot = 0;
	top = top_of_sort_objt - 1;

	/* perform binary search on obj-table */
	for(;;) {
		mid = (bot + top) / 2;

		if((obj_index + mid)->iVNum == nVNum) {
			return (mid);
		}
		if(bot >= top) {
			/* start unsorted search now */
			for(mid = top_of_sort_objt; mid < top_of_objt; mid++)
				if((obj_index + mid)->iVNum == nVNum) {
					return (mid);
				}
			return (-1);
		}
		if((obj_index + mid)->iVNum > nVNum) {
			top = mid - 1;
		}
		else {
			bot = mid + 1;
		}
	}
	return -1;
}

int ObjRoomCount(int nr, struct room_data* rp) {
	struct obj_data* o;
	int count = 0;

	for(o = rp->contents; o; o = o->next_content) {
		if(o->item_number == nr) {
			count++;
		}
	}
	return (count);
}

int MobRoomCount(int nr, struct room_data* rp) {
	struct char_data* o;
	int count = 0;

	for(o = rp->people; o; o = o->next_in_room) {
		if(o->nr == nr) {
			count++;
		}
	}
	return (count);
}

int str_len(char* buf) {
	int i = 0;
	while(buf[i] != '\0') {
		i++;
	}
	return (i);
}
void reload_files_and_scripts() {

	mudlog(LOG_CHECK, "Rebooting Essential Text Files.");

#if USE_MYSQL
	server_text_reload();
#else
	file_to_string(NEWS_FILE.c_str(), news);
	file_to_string(WIZNEWS_FILE.c_str(), wiznews);
	file_to_string(MOTD_FILE.c_str(), motd);
	file_to_string(WIZ_MOTD_FILE.c_str(), wmotd);
#endif
	file_to_string(CREDITS_FILE.c_str(), credits);
	file_to_string(HELP_PAGE_FILE.c_str(), help);
	mudlog(LOG_CHECK, "Initializing Scripts.");
	InitScripts();

	/* jdb -- you don't appear to re-install the scripts after you
	 * reset the script db
	 */

	for(struct char_data* p = character_list; p; p = p->next) {
		if(!IS_MOB(p)) {
			continue;
		}
		for(int i = 0; i < top_of_scripts; i++) {
			if(gpScript_data[i].iVNum == mob_index[p->nr].iVNum) {
				SET_BIT(p->specials.act, ACT_SCRIPT);
				mudlog(LOG_CHECK, "Setting SCRIPT bit for mobile %s, file %s.",
					   GET_NAME(p), gpScript_data[i].filename);
				p->script = i;
				break;
			}
		}
	}
	return;

}
ACTION_FUNC(reboot_text) {
	reload_files_and_scripts();
}
void InitScripts() {
	char buf[255], buf2[255];
	FILE* f1, *f2;
	int count;
	struct char_data* mob;

	if(!gpScript_data) {
		top_of_scripts = 0;
	}

	/* what is ths for?  turn off all the scripts ??? */
	/* -yes, just in case the script file was removed, saves pointer probs */

	for(mob = character_list; mob; mob = mob->next) {
		if(IS_MOB(mob) && IS_SET(mob->specials.act, ACT_SCRIPT)) {
			mob->commandp = 0;
			REMOVE_BIT(mob->specials.act, ACT_SCRIPT);
		}
	}

	if(!(f1 = fopen("scripts.dat", "r"))) {
		mudlog(LOG_ERROR, "Unable to open file \"scripts.dat\".");
		return;
	}

	if(gpScript_data) {
		for(int i = 0; i < top_of_scripts; i++) {
			free(gpScript_data[i].script);
			free(gpScript_data[i].filename);
		}
		free(gpScript_data);
		top_of_scripts = 0;
	}

	gpScript_data = NULL;
	gpScript_data = (struct scripts*) malloc(sizeof(struct scripts));

	while(1) {
		int i;
		if(fgets(buf, 254, f1) == NULL) {
			break;
		}

		const size_t len = strlen(buf);
		if(len > 0 && buf[len - 1] == '\n') {
			buf[len - 1] = '\0';
		}

		/* righe vuote o commentate (#): saltale, buf2/i sarebbero vecchi o non inizializzati */
		if(buf[0] == '\0' || buf[0] == '#' || sscanf(buf, "%254s %d", buf2, &i) != 2) {
			continue;
		}

		std::snprintf(buf, sizeof(buf), "scripts/%.240s", buf2);
		if(!(f2 = fopen(buf, "r"))) {
			mudlog(LOG_ERROR, "Unable to open script \"%s\" for reading.", buf2);
		}
		else {

			gpScript_data = (struct scripts*) realloc(gpScript_data,
							(top_of_scripts + 1) * sizeof(struct scripts));

			count = 0;
			/* fgets nel while: con while(!feof) l'ultima riga veniva aggiunta due volte */
			while(fgets(buf, 254, f2) != NULL) {
				const size_t len = strlen(buf);
				if(len > 0 && buf[len - 1] == '\n') {
					buf[len - 1] = '\0';
				}
				/* you really don't want to do a lot of reallocs all at once */
				if(count == 0) {
					gpScript_data[top_of_scripts].script =
						(struct foo_data*) malloc(sizeof(struct foo_data));
				}
				else {
					gpScript_data[top_of_scripts].script =
						(struct foo_data*) realloc(
							gpScript_data[top_of_scripts].script,
							sizeof(struct foo_data) * (count + 1));
				}
				gpScript_data[top_of_scripts].script[count].line =
					(char*) malloc(sizeof(char) * (strlen(buf) + 1));

				strcpy(gpScript_data[top_of_scripts].script[count].line, buf);

				count++;
			}

			if(count == 0) {
				/* file vuoto: prima il ciclo girava comunque una volta */
				gpScript_data[top_of_scripts].script =
					(struct foo_data*) malloc(sizeof(struct foo_data));
				gpScript_data[top_of_scripts].script[0].line = (char*) malloc(4);
				strcpy(gpScript_data[top_of_scripts].script[0].line, "end");
			}

			gpScript_data[top_of_scripts].iVNum = i;
			gpScript_data[top_of_scripts].filename = (char*) malloc(
						(strlen(buf2) + 1) * sizeof(char));
			strcpy(gpScript_data[top_of_scripts].filename, buf2);
			mudlog(LOG_CHECK, "Script %s assigned to mobile %d.", buf2, i);
			top_of_scripts++;
			fclose(f2);
		}
	}

	if(top_of_scripts) {
		mudlog(LOG_CHECK, "%d scripts assigned.", top_of_scripts);
	}
	else {
		mudlog(LOG_CHECK, "No scripts found to assign.");
	}
	fclose(f1);
}

int CheckKillFile(int iVNum) {
	FILE* f1;
	char buf[255];
	int i;

	if(!(f1 = fopen(killfile, "r"))) {
		mudlog(LOG_ERROR, "Unable to find killfile.");
		exit(0);
	}

	while(fgets(buf, 254, f1) != NULL) {
		sscanf(buf, "%d", &i);
		if(i == iVNum) {
			fclose(f1);
			return (1);
		}
	}

	fclose(f1);
	return (0);
}

void ReloadRooms() {
	int i;

	for(i = 0; i < number_of_saved_rooms; i++) {
		load_room_objs(saved_rooms[i]);
	}
}

void SaveTheWorld() {
#if SAVEWORLD

	static int ctl = 0;
	char cmd, buf[80];
	int i, j, arg1, arg2, arg3;
	struct char_data* p;
	struct obj_data* o;
	struct room_data* room;
	FILE* fp;

	if(ctl == WORLD_SIZE) {
		ctl = 0;
	}

	sprintf(buf, "world/mobs.%d", ctl);
	fp = (FILE*) fopen(buf, "w"); /* append */

	if(!fp) {
		mudlog(LOG_ERROR, "Unable to open zone writing file.");
		return;
	}

	i = ctl;
	ctl += 1000;

	for(; i < ctl; i++) {
		room = real_roomp(i);
		if(room && !IS_SET(room->room_flags, DEATH)) {
			/*
			 *  first write out monsters
			 */
			for(p = room->people; p; p = p->next_in_room) {
				if(IS_MOB(p)) {
					cmd = 'M';
					arg1 = MobVnum(p);
					arg2 = mob_index[p->nr].number;
					arg3 = i;
					Zwrite(fp, cmd, 0, arg1, arg2, arg3, 0, p->player.short_descr);
					fprintf(fp, "Z 1 %d 1\n", p->specials.zone);

					/* save hatreds && fears */
					if(IS_SET(p->hatefield, HATE_SEX)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_SEX, p->hates.sex);
					}
					if(IS_SET(p->hatefield, HATE_RACE)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_RACE, p->hates.race);
					}
					if(IS_SET(p->hatefield, HATE_GOOD)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_GOOD, p->hates.good);
					}
					if(IS_SET(p->hatefield, HATE_EVIL)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_EVIL, p->hates.evil);
					}
					if(IS_SET(p->hatefield, HATE_CLASS)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_CLASS, p->hates.iClass);
					}
					if(IS_SET(p->hatefield, HATE_VNUM)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_VNUM, p->hates.vnum);
					}

					if(IS_SET(p->fearfield, FEAR_SEX)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_SEX, p->fears.sex);
					}
					if(IS_SET(p->fearfield, FEAR_RACE)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_RACE, p->fears.race);
					}
					if(IS_SET(p->fearfield, FEAR_GOOD)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_GOOD, p->fears.good);
					}
					if(IS_SET(p->fearfield, FEAR_EVIL)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_EVIL, p->fears.evil);
					}
					if(IS_SET(p->fearfield, FEAR_CLASS)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_CLASS, p->fears.iClass);
					}
					if(IS_SET(p->fearfield, FEAR_VNUM)) {
						fprintf(fp, "H 1 %d %d -1\n", OP_VNUM, p->fears.vnum);
					}

					for(j = 0; j < MAX_WEAR; j++) {
						if(p->equipment[j]) {
							if(p->equipment[j]->item_number >= 0) {
								cmd = 'E';
								arg1 = ObjVnum(p->equipment[j]);
								arg2 = obj_index[p->equipment[j]->item_number].number;
								arg3 = j;
								strcpy(buf, p->equipment[j]->short_description);
								Zwrite(fp, cmd, 1, arg1, arg2, arg3, 0, buf);
								RecZwriteObj(fp, p->equipment[j]);
							}
						}
					}
					for(o = p->carrying; o; o = o->next_content) {
						if(o->item_number >= 0) {
							cmd = 'G';
							arg1 = ObjVnum(o);
							arg2 = obj_index[o->item_number].number;
							arg3 = 0;
							strcpy(buf, o->short_description);
							Zwrite(fp, cmd, 1, arg1, arg2, arg3, 0, buf);
							RecZwriteObj(fp, o);
						}
					}
				}
			}
		}
	}
	fprintf(fp, "S\n");
	fclose(fp);

#endif
}

int ENomeValido(char* pchNome) {
	if(pchNome) {
		while(strlen(pchNome) && !isalpha(pchNome[strlen(pchNome) - 1])) {
			pchNome[strlen(pchNome) - 1] = 0;
		}

		if(strlen(pchNome)) {
			while(pchNome) {
				if(!isalpha(*pchNome)) {
					return FALSE;
				}
				pchNome++;
			}
			return TRUE;
		}
	}
	return FALSE;
}
void clean_playerfile() {

	struct junk {
		struct char_file_u dummy;
		bool AXE;
	};
	struct junk grunt;
	struct dirent* ent;

	time_t timeH;
	int j, max, num_warned, num_processed, num_deleted, num_demoted, ones;
	long age;
	long life;
	DIR* dir;
	long lSize;

	num_warned = num_processed = num_deleted = num_demoted = ones = 0;
	timeH = time(0);

	mudlog(LOG_SYSERR, "time now %i", timeH);

	if((dir = opendir(PLAYERS_DIR)) != NULL) {
		while((ent = readdir(dir)) != NULL) {
			FILE* pFile;
			char szFileName[300];

			if(*ent->d_name == '.') {
				continue;
			}

			snprintf(szFileName, sizeof(szFileName)-1, "%s/%s", PLAYERS_DIR, ent->d_name);

			if(strstr(ent->d_name, ".dat")) {
				if((pFile = fopen(szFileName, "r+")) != NULL) {
					grunt.AXE = FALSE;

					fseek(pFile, 0, SEEK_END);
					lSize = ftell(pFile);
					rewind(pFile);

					mudlog(LOG_SYSERR, "%i -- %i", sizeof(grunt.dummy), lSize);
					if(fread(&grunt.dummy, 1, sizeof(grunt.dummy), pFile) != sizeof(grunt.dummy)) {
						mudlog(LOG_SYSERR, "Nome: %s", grunt.dummy.name);
						num_processed++;

						/* Fa la lista dei personaggi attivi.. a bit tedious */
						const char* classname[] = { "Mu", "Cl", "Wa", "Th",
													"Dr", "Mo", "Ba", "So", "Pa", "Ra", "Ps", "?",
													"??"
												  };
						char classes[100];
						classes[0] = '\0';
						int i;

						for(i = max = 0; i < MAX_CLASS; i++) {
							/*calcola il livello piu' alto in max*/
							if(grunt.dummy.level[i] > max) {
								max = grunt.dummy.level[i];
							}

							if(grunt.dummy.level[i] > 0) {
								if(strlen(classes) != 0) {
									strcat(classes, "/");
								}

								sprintf(classes + strlen(classes), "%s",
										classname[i]);
							}
						}

						if(grunt.dummy.points.max_hit > 500) {
							buglog(LOG_PLAYERS,
								   "%s (%s) ha piu' di 500 hp (%d)",
								   grunt.dummy.name, classes,
								   grunt.dummy.points.max_hit);
						}

						if(max < IMMORTALE) {
							j = (int) max;
							if(j < 5) {
								j = 5;
							}

							age = timeH - grunt.dummy.last_logon;

							mudlog(LOG_SYSERR,
								   "*****%s****Last logon: %i***age-->%i",
								   grunt.dummy.name, grunt.dummy.last_logon,
								   age);
							mudlog(LOG_SYSERR, "*****%s",
								   grunt.dummy.description);

							/* BUG BUG BUG */
							/* Cancella il player dopo j settimane
							 mudlog(LOG_PLAYERS, "%---Trascorso da Last Log %i---Time to delete %i", age, (long) j * (SECS_PER_REAL_DAY * 7));
							 if (!grunt.AXE && age > (long) j * (SECS_PER_REAL_DAY * 7) && !IS_SET(grunt.dummy.user_flags, NO_DELETE)) {
							 num_deleted++;
							 regdelete(grunt.dummy.name);
							 grunt.AXE = TRUE;
							 mudlog(LOG_PLAYERS, "%s marked for deletion after more than %d weeks of inactivity.", grunt.dummy.name, j);
							 } */

							/* even the no_deletes get deleted after a time
							 if (IS_SET(grunt.dummy.user_flags, NO_DELETE)) {
							 j *= 3;
							 if (!grunt.AXE && age > (long) (j) * (SECS_PER_REAL_DAY * 7)) {
							 num_deleted++;
							 // regdelete(lower(grunt.dummy.name));
							 grunt.AXE = TRUE;
							 mudlog(LOG_PLAYERS, "%s marked for deletion after %d weeks of inactivity (NO_DELETE).", grunt.dummy.name, j);
							 }
							 } */

							/* Avviso di cancellazione imminente*/

							if(!grunt.AXE
									&& age
									> (long)(j - 1)
									* (SECS_PER_REAL_DAY * 7)&& !IS_SET(grunt.dummy.user_flags, NO_DELETE)) {
								num_warned++;
								life = (long)(j * 7)
									   - (age / SECS_PER_REAL_DAY);
								if(life < 2) {
									mudlog(LOG_PLAYERS,
										   "XXX %s to be deleted in %d day",
										   grunt.dummy.name, (int) life);
								}
							}
						}
						else if(max >= IMMORTALE) {
							if(max > IMMENSO) {
								num_deleted++;
								grunt.AXE = TRUE;
								mudlog(LOG_PLAYERS,
									   "%s marked for deletion (TOOHIGHLEVEL).",
									   grunt.dummy.name);
							}
						}
						else {
							mudlog(LOG_ERROR, "Error %s reading file %s.",
								   strerror(errno), szFileName);
						}

						fclose(pFile);

						if(grunt.AXE) {
							mudlog(LOG_CHECK, "%s doveva essere cancellato",
								   grunt.dummy.name);
						}
					}
					else {
						mudlog(LOG_ERROR, "Error opening file %s.", szFileName);
					}
				}
			}
		} /* while */
	}
	else {
		mudlog(LOG_ERROR, "Error opening dir %s.", PLAYERS_DIR);
	}
	mudlog(LOG_CHECK, "-- %d characters processed.", num_processed);
	mudlog(LOG_CHECK, "-- %d characters warned.", num_warned);
	mudlog(LOG_CHECK, "-- %d characters deleted.  ", num_deleted);
	mudlog(LOG_CHECK, "-- %d gods demoted due to inactivity.", num_demoted);
	mudlog(LOG_CHECK, "Cleaning done.");
}

#if ENABLE_AUCTION

void Start_Auction() {
	auction = (AUCTION_DATA*) calloc(1, sizeof(AUCTION_DATA)); /* DOH!!! */
	if(auction == NULL) {
		mudlog(LOG_ERROR, "malloc'ing AUCTION_DATA didn't give %d bytes",
			   sizeof(AUCTION_DATA));
		exit(1);
	}

	auction->item = NULL; /* nothing is being sold */
}
#endif

ACTION_FUNC(do_WorldSave) {
	if(!ch->desc) {
		return;
	}

	send_to_char("Comando disabilitato\r\n", ch);
	return;
}

/* Mob related handy functions */

    int NewMobMov (struct char_data* mob) {
        int extra_mov = 0;

    /* Nuova assegnazione punti movimento mob */
        if(GET_LEVEL(mob, WARRIOR_LEVEL_IND) > ALLIEVO && GET_LEVEL(mob, WARRIOR_LEVEL_IND) < INIZIATO )
        {
            extra_mov += GET_LEVEL(mob, WARRIOR_LEVEL_IND);
        }
        else if(GET_LEVEL(mob, WARRIOR_LEVEL_IND) >= INIZIATO && GET_LEVEL(mob, WARRIOR_LEVEL_IND) < MAESTRO)
        {
            extra_mov += (50 + GET_LEVEL(mob, WARRIOR_LEVEL_IND));
        }
        else if(GET_LEVEL(mob, WARRIOR_LEVEL_IND) >= MAESTRO && GET_LEVEL(mob, WARRIOR_LEVEL_IND) < PRINCIPE)
        {
            extra_mov += (100 + GET_LEVEL(mob, WARRIOR_LEVEL_IND));
        }
        else if(GET_LEVEL(mob, WARRIOR_LEVEL_IND) >= PRINCIPE)
        {
            extra_mov += (250 + GET_LEVEL(mob, WARRIOR_LEVEL_IND));
        }

    return(mob->points.max_move+extra_mov);

    }

#if DEATH_FIX

static void death_snapshot_write_file(const char* name, long saved_exp, long saved_at_epoch) {
	char nomefile[256];
	std::snprintf(nomefile, sizeof(nomefile), "%s/%s.dead", PLAYERS_DIR, lower(name));
	mudlog(LOG_PLAYERS, "death_snapshot: opening %s", nomefile);
	FILE* fdeath = std::fopen(nomefile, "w+");
	if(!fdeath) {
		mudlog(LOG_PLAYERS, "death_snapshot: cannot save xp for %s", name);
		return;
	}
	std::fprintf(fdeath, "%ld : %ld", saved_exp, saved_at_epoch);
	std::fclose(fdeath);
	mudlog(LOG_PLAYERS, "death_snapshot: file %s exp=%ld at=%ld", name, saved_exp, saved_at_epoch);
}

void death_snapshot_save(const char* name, long saved_exp, long saved_at_epoch) {
	if(!name || !*name) {
		return;
	}
	death_snapshot_write_file(name, saved_exp, saved_at_epoch);

#if USE_MYSQL
	try {
		toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
		if(!pg || !pg->id) {
			return;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		const std::string toon_id = std::to_string(pg->id);
		const std::string sql =
			"INSERT INTO character_death_snapshot (toon_id, saved_exp, saved_at) VALUES (" +
			toon_id + ',' + std::to_string(saved_exp) + ',' +
			std::to_string(static_cast<unsigned long>(saved_at_epoch)) +
			") ON DUPLICATE KEY UPDATE saved_exp = VALUES(saved_exp), saved_at = VALUES(saved_at)";
		db->execute(sql.c_str());
		t.commit();
		mudlog(LOG_SAVE, "death_snapshot: DB for %s exp=%ld at=%ld", name, saved_exp,
			   saved_at_epoch);
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "death_snapshot_save DB(%s): %s", name, e.what());
	}
#endif
}

static bool death_snapshot_read_file(const char* name, long& saved_exp, long& saved_at_epoch) {
	char nomefile[256];
	std::snprintf(nomefile, sizeof(nomefile), "%s/%s.dead", PLAYERS_DIR, lower(name));
	FILE* fdeath = std::fopen(nomefile, "r");
	if(!fdeath) {
		return false;
	}
	long xp = 0;
	long ora = 0;
	if(std::fscanf(fdeath, "%ld : %ld", &xp, &ora) != 2) {
		std::fclose(fdeath);
		return false;
	}
	std::fclose(fdeath);
	saved_exp = xp;
	saved_at_epoch = ora;
	return true;
}

bool death_snapshot_load(const char* name, long& saved_exp, long& saved_at_epoch) {
	if(!name || !*name) {
		return false;
	}

#if USE_MYSQL
	if(toon_is_migrated_by_name(name)) {
		try {
			toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
			if(pg && pg->id) {
				DB* db = Sql::getMysql();
				const std::string sql =
					"SELECT saved_exp, saved_at FROM character_death_snapshot WHERE toon_id = " +
					std::to_string(pg->id) + " LIMIT 1";
				MYSQL_RES* res = nullptr;
				if(mysql_query_select(db, sql, res) && res) {
					MYSQL_ROW row = mysql_fetch_row(res);
					if(row && row[0] && row[1]) {
						saved_exp = std::atol(row[0]);
						saved_at_epoch = std::atol(row[1]);
						mysql_free_result(res);
						mudlog(LOG_PLAYERS, "death_snapshot_load: DB %s exp=%ld", name, saved_exp);
						return true;
					}
					mysql_free_result(res);
				}
			}
		}
		catch(const odb::exception& e) {
			mudlog(LOG_SYSERR, "death_snapshot_load DB(%s): %s", name, e.what());
		}
	}
#endif

	if(death_snapshot_read_file(name, saved_exp, saved_at_epoch)) {
		mudlog(LOG_PLAYERS, "death_snapshot_load: file %s exp=%ld", name, saved_exp);
		return true;
	}
	return false;
}

bool death_snapshot_sync_exp_mysql(const char* name, long saved_exp) {
#if !USE_MYSQL
	(void)name;
	(void)saved_exp;
	return false;
#else
	if(!name || !*name || !toon_is_migrated_by_name(name)) {
		return false;
	}
	try {
		toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
		if(!pg || !pg->id) {
			return false;
		}
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		body_digest_invalidate_all(); /* scrive character_stats fuori da save_char */
		const std::string sql = "UPDATE character_stats SET exp = " +
								std::to_string(saved_exp) + " WHERE toon_id = " +
								std::to_string(pg->id);
		db->execute(sql.c_str());
		t.commit();
		mudlog(LOG_SAVE, "death_snapshot_sync_exp_mysql: %s exp=%ld", name, saved_exp);
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "death_snapshot_sync_exp_mysql(%s): %s", name, e.what());
		return false;
	}
#endif
}

#endif /* DEATH_FIX */

}
