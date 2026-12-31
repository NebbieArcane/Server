/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* AlarMUD
 * $Id: act.wizard.c,v 1.5 2002/03/04 00:35:51 Thunder Exp $
 *
 */
/***************************  System  include ************************************/
#include <cstdio>
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <dirent.h>
#include <unistd.h>
#include <ctime>
#include <sys/stat.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <boost/algorithm/string.hpp>
#include <boost/algorithm/string/trim_all.hpp>
#include <string>
#include <vector>
#include <boost/format.hpp>
#include <iomanip>
#include <sstream>
#include <boost/algorithm/string.hpp>
#include <boost/lexical_cast.hpp>
#include <charconv>
#include <optional>
#include <functional>
#include <initializer_list>
#include <string_view>
#include <limits>
#include <map>
#include <stdexcept>
#include <unordered_map>
/***************************  General include ************************************/
#include "config.hpp"
#include "typedefs.hpp"
#include "spec_procs3.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utils.hpp"
/***************************  Local    include ************************************/
#include "act.wizard.hpp"
#include "snew.hpp"
#include "interpreter.hpp"
#include "cmdid.hpp"
#include "fight.hpp"
#include "Registered.hpp"
#include "signals.hpp"
#include "utility.hpp"
#include "handler.hpp"
#include "db.hpp"
#include "maximums.hpp"
#include "snew.hpp"
#include "spell_parser.hpp"
#include "comm.hpp"
#include "editor_term.hpp"
#include "magic.hpp"
#include "modify.hpp"
#include "multiclass.hpp"
#include "reception.hpp"
#include "act.info.hpp"
#include "act.other.hpp"
#include "parser.hpp"
#include "procarea_fatigue.hpp"
#include "procarea_rune_fragments.hpp"
#include "procarea.hpp"
#include "weather.hpp"
#include "ansi_parser.hpp"
#include "regen.hpp"
#include "spec_procs.hpp"
#include "magicutils.hpp"
#include "clan_symbol.hpp"
#include "toon_rename.hpp"
#include "spec_bank.hpp"
#include "edit_pool.hpp"
#include "edit_listino.hpp"
#include "Sql.hpp"
#include "odb/account-odb.hxx" // Header generato da ODB per le query
#if USE_MYSQL
#include <odb/mysql/connection.hxx>
#include <mysql/mysql.h>
#endif
#include "legacy_loader.hpp"
#include "legacy_import.hpp"
#include "toon_migration.hpp"
#include "toon_nuke_blacklist.hpp"
#include "edit_portal_lock.hpp"
#include "spec_procs2.hpp"
#include "obj_value.hpp"
#include "password.hpp"
#include "object_instance.hpp"
#include "character_item_loss.hpp"
#include "zone_slots.hpp"
namespace Alarmud {

char EasySummon = true;
long numero_mob_obj[100000];

ACTION_FUNC(do_auth) {
	char name[50], word[20], szMessage[ MAX_INPUT_LENGTH + 1];
	char buf[ MAX_INPUT_LENGTH + MAX_INPUT_LENGTH];
	int done = FALSE;
	struct descriptor_data* d;

	if(!IS_PC(ch)) {
		return;
	}

	/* parse the argument */
	/* get char name */
	arg = one_argument(arg, name);
	/*
	 * search through descriptor list for player name
	 */
	for(d = descriptor_list; d && !done; d = d->next) {
		if(d->character) {
			if(GET_NAME(d->character)
					&& (str_cmp(GET_NAME(d->character), name) == 0)) {
				done = TRUE;
				break;
			}
		}
	}

	/*
	 * if not found, return error
	 */
	if(!d) {
		send_to_char("That player was not found.\n\r", ch);
		return;
	}

	if(*arg) {
		/* get response (rest of argument) */
		one_argument(arg, word);
		if(str_cmp(word, "yes") == 0) {
			d->character->generic = NEWBIE_START;
			mudlog(LOG_PLAYERS, "%s has just accepted %s into the game.",
				   ch->player.name, name);
			SEND_TO_Q("You have been accepted.  Press enter\n\r", d);
		}
		else if(str_cmp(word, "no") == 0) {
			SEND_TO_Q("You have been denied.  Press enter\n\r", d);
			mudlog(LOG_PLAYERS, "%s has just denied %s from the game.",
				   ch->player.name, name);
			d->character->generic = NEWBIE_AXE;
		}
		else {
			only_argument(arg, szMessage);
			SEND_TO_Q(szMessage, d);
			SEND_TO_Q("\n\r", d);
			safe_sprintf(buf, "Hai mandato '%s' a %.20s\n\r", szMessage,
						 GET_NAME(d->character));
			send_to_char(buf, ch);
			return;
		}
	}
	else {
		send_to_char("Auth[orize] {Yes | No | Message} \n\r", ch);
		return;
	}
	return;
}
void plrRegister(struct char_data* ch, unsigned long int id=0) {
	if(!id) {
		id=ch->desc->AccountData.id;
	}
	if(!id) {
		send_to_char("Nessun personaggio registrato",ch);
		return;
	}
	string message("Elenco dei personaggi per ");
	userPtr ac=Sql::getOne<user>(id);
	if (!ac) {
		send_to_char("Invalid account",ch);
		return;
	}
	message.append(ac->email);
	message.append("\r\n");
	toonRows r=Sql::getAll<toon>(toonQuery::owner_id ==id);
	for(toonPtr pg : r) {
		message.append(pg->name);
		message.append(" ");
		message.append(pg->title.c_str());
		message.append("\r\n");
	}
	send_to_char(message.c_str(),ch);

}
void wizRegister(struct char_data* ch, std::vector<string> &parts) {
	thread_local static string entropy(
		"abcdefghijkmnopqrstuwxyz23456789ABCDEFGHJKLMNPQRSTUVZ.,");
	using std::invalid_argument;
	send_to_char("\r\nReceived\r\n", ch);
	if(parts.size() == 0) {
		send_to_char(
			"$c0011"
			"Con questo comando puoi esaminare le registrazioni\r\n"
			"Sintassi:\r\n"
			"register add -> assegna il personaggio corrente al tuo account (solo se il pg non appartiene a nessuno)\r\n"
//			"register add <personaggio> <email> -> assegna un personaggio a un account\r\n"
			"register list -> elenca i tuoi pg\r\n"
			"register list <email> -> elenca tutti i personaggi di un account\r\n"
			"register list <personaggio> -> come sopra ma cerca l'account a partire da un personaggio\r\n"
			"register list <id> -> come sopra ma cerca l'account a partire dall'id\r\n"
//			"register account <email> <nome cognome> -> crea l'account (da usare solo per prove) \r\n"
			"$c0007", ch);
		return;
	}
	try {
		boost::format fmt("Parts: %d\r\n");
		fmt % parts.size();
		send_to_char(fmt.str().c_str(),ch);
		if(false && parts[0] == "account") { /* disabilitato in produzione */
			if(parts.size() < 4) {
				throw invalid_argument(
					"Usa 'register account <email> <nome cognome>'");
			}
			string email(parts[1]);
			string realname;
			for(auto s : boost::make_iterator_range(parts.begin() + 2,
													parts.end())) {
				realname += s + " ";
			}
			{
				std::random_device rd;
				std::mt19937 gen(rd());
				std::shuffle(entropy.begin(), entropy.end(), gen);
			}
			user account(realname, email,
						 crypt(entropy.substr(0, 6).c_str(),
							   entropy.substr(11, 2).c_str()));
			boost::format fmt("$c00%s Registrazione %s per %s$c0007. Password=%s");
			if(Sql::save(account)) {
				fmt % "10" % "riuscita" % email % entropy.substr(0,6);
			}
			else {
				fmt % "09" % "fallita" % email % "";
			}
			send_to_char(fmt.str().c_str(), ch);
		}
		else if(parts[0] == "add") {
			if(parts.size() < 2) {
				boost::format fmt(R"(UPDATE toon SET owner_id =%d WHERE owner_id =0 and name="%s")");
				fmt % ch->desc->AccountData.id % ch->desc->AccountData.choosen;
				try {
					DB* db=Sql::getMysql();
					odb::transaction t(db->begin());
					t.tracer(logTracer);
					db->execute(fmt.str());
					t.commit();
				}
				catch(odb::exception &e) {
					mudlog(LOG_SYSERR,"Db error while registering %s: %s",ch->desc->AccountData.choosen.c_str(),e.what());
				}
				plrRegister(ch, ch->desc->AccountData.id);
			}
		}
		else if(parts[0]=="list") {
			if(parts.size()<2) {
				plrRegister(ch);
			}
			else {
				if(parts.size()>=2) {
					char tmp_name[100+1];
					unsigned long long id=parse_name(parts[1].substr(0,100).c_str(),tmp_name);
					if(id >2) {
						id-=2; // for numeric id parse_name returns the number plus 2
					}
					else if (id==2) {
						userPtr ac=Sql::getOne<user>(userQuery::email==parts[1]);
						if(ac) {
							id=ac->id;
						}
					}
					else {
						toonPtr pg=Sql::getOne<toon>(toonQuery::name==parts[1]);
						if(pg) {
							id=pg->owner_id;
						}
					}
					if(id) {
						toonRows r=Sql::getAll<toon>(toonQuery::owner_id==id);
						plrRegister(ch,id);
					}
					else {
						send_to_char("Non ho trovato nessuno\n\r",ch);
					}
				}
			}
		}
	}
	catch(invalid_argument &e) {
		send_to_char(e.what(), ch);
	}

}
ACTION_FUNC(do_register) {
	string input(arg);
	boost::algorithm::trim_all(input);
	std::vector<string> parts;
	if(input.length() > 0)
		boost::algorithm::split(parts, input, boost::algorithm::is_space(),
								boost::algorithm::token_compress_on);
	if(ch->desc->AccountData.level >= MAESTRO_DEL_CREATO) {
		wizRegister(ch, parts);
	}
	else {
		send_to_char("Per registrare un personaggio nuovo devi aver fatto login sull'account\n\r"
					 "Vai su https://www.nebbiearcane.it/mudcode per vedere come\n\r",ch);
		plrRegister(ch);
	}
}

namespace {

const char* DevAccessPtrLabel(unsigned char ptr) {
	switch(ptr) {
	case DevAccess::On:
		return "ON";
	case DevAccess::Revoked:
		return "REVOKED";
	default:
		return "OFF";
	}
}

bool DevAccessAllowsDevel(const user& ac) {
	return ac.level >= IMMORTALE || ac.ptr == DevAccess::On;
}

void DevAccessAppendAccountLines(std::ostringstream& os, const userRows& rows) {
	for(const userPtr& ac : rows) {
		if(!ac || ac->id == 0) {
			continue;
		}
		os << "  " << ac->email << " (id " << ac->id << ", level " << ac->level << ")\n\r";
	}
}

void do_devaccess_list(struct char_data* ch) {
	userRows enabled = Sql::getAll<user>(userQuery::ptr == DevAccess::On);
	userRows revoked = Sql::getAll<user>(userQuery::ptr == DevAccess::Revoked);

	const auto byEmail = [](const userPtr& a, const userPtr& b) {
		const std::string& ea = (a ? a->email : std::string());
		const std::string& eb = (b ? b->email : std::string());
		return ea < eb;
	};
	std::sort(enabled.begin(), enabled.end(), byEmail);
	std::sort(revoked.begin(), revoked.end(), byEmail);

	std::ostringstream os;
	os << "Devaccess abilitati (" << enabled.size() << "):\n\r";
	if(enabled.empty()) {
		os << "  (nessuno)\n\r";
	} else {
		DevAccessAppendAccountLines(os, enabled);
	}
	os << "Devaccess revocati, prima abilitati (" << revoked.size() << "):\n\r";
	if(revoked.empty()) {
		os << "  (nessuno)\n\r";
	} else {
		DevAccessAppendAccountLines(os, revoked);
	}
	send_to_char(os.str().c_str(), ch);
}

} /* namespace */

ACTION_FUNC(do_devaccess) {
	if(ch == nullptr || !IS_PC(ch)) {
		return;
	}

	char emailTok[MAX_INPUT_LENGTH];
	char modeTok[MAX_INPUT_LENGTH];
	/* No fill_word: email/list e mode (on/at/...) non vanno saltati. */
	const char* rest = OneArgumentNoFill(arg, emailTok);
	OneArgumentNoFill(rest, modeTok);

	if(emailTok[0] == '\0') {
		send_to_char(
			"Sintassi: devaccess list\n\r"
			"          devaccess <email> [enable|off]\n\r"
			"Autorizza un account mortale ad entrare sul server di sviluppo (4002).\n\r"
			"list: account abilitati e quelli revocati (prima ON).\n\r"
			"Senza enable/off mostra lo stato attuale.\n\r",
			ch);
		return;
	}

	if(!strcasecmp(emailTok, "list")) {
		do_devaccess_list(ch);
		return;
	}

	userPtr ac = Sql::getOne<user>(userQuery::email == string(emailTok));
	if(!ac || ac->id == 0) {
		send_to_char("Account non trovato (controlla l'email esatta).\n\r", ch);
		return;
	}

	if(modeTok[0] == '\0') {
		std::ostringstream os;
		os << "Account " << ac->email << " (id " << ac->id << "): level=" << ac->level
		   << " ptr=" << DevAccessPtrLabel(ac->ptr)
		   << " -> devel " << (DevAccessAllowsDevel(*ac) ? "OK" : "BLOCCATO")
		   << "\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}

	bool enable = false;
	if(!strcasecmp(modeTok, "enable") || !strcasecmp(modeTok, "on") ||
	   !strcasecmp(modeTok, "si") || !strcasecmp(modeTok, "yes")) {
		enable = true;
	} else if(!strcasecmp(modeTok, "off") || !strcasecmp(modeTok, "no") ||
			  !strcasecmp(modeTok, "disable")) {
		enable = false;
	} else {
		send_to_char("Usa enable oppure off (oppure: devaccess list).\n\r", ch);
		return;
	}

	const unsigned char newPtr = enable ? DevAccess::On : DevAccess::Revoked;
	if(enable && ac->ptr == DevAccess::On) {
		std::ostringstream os;
		os << "Account " << ac->email << ": ptr gia' ON.\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}
	if(!enable && ac->ptr != DevAccess::On) {
		std::ostringstream os;
		os << "Account " << ac->email << ": ptr gia' "
		   << DevAccessPtrLabel(ac->ptr) << " (non abilitato).\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}

	/* Solo ptr: evita overwrite full-row di password/level/email. */
	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		boost::format fmt("UPDATE user SET ptr=%u WHERE id=%llu");
		fmt % static_cast<unsigned>(newPtr) % ac->id;
		db->execute(fmt.str());
		t.commit();
	}
	catch(odb::exception& e) {
		mudlog(LOG_SYSERR, "devaccess UPDATE ptr: %s", e.what());
		send_to_char("Aggiornamento DB fallito.\n\r", ch);
		return;
	}
	ac->ptr = newPtr;

	for(struct descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
		if(d->AccountData.id == ac->id) {
			d->AccountData.ptr = newPtr;
		}
	}

	mudlog(LOG_PLAYERS, "%s set devaccess %s ptr=%s", GET_NAME(ch), ac->email.c_str(),
		   DevAccessPtrLabel(newPtr));
	std::ostringstream os;
	os << "Account " << ac->email << ": accesso devel "
	   << (enable ? "AUTORIZZATO (ptr ON)" : "revocato (ptr REVOKED)") << ".\n\r";
	send_to_char(os.str().c_str(), ch);
}

ACTION_FUNC(do_imptest) {
	char buf[255];
	sprintf(buf, "%s", ansi_parse(arg));
	if(!strcasecmp(buf, "on")) {
		SetTest(true);
		send_to_char("Test mode on", ch);
		return;
	}
	if(!strcasecmp(buf, "off")) {
		SetTest(false);
		send_to_char("Test mode off", ch);
		return;
	}
	send_to_char("Settest on/off", ch);
	return;

}

ACTION_FUNC(do_legacyprobe) {
	char name[MAX_INPUT_LENGTH];
	char buf[MAX_STRING_LENGTH];

	if(!IS_IMMORTAL(ch)) {
		send_to_char("Non autorizzato.\r\n", ch);
		return;
	}

	arg = one_argument(arg, name);
	if(!*name) {
		send_to_char("Uso: legacyprobe <nome-pg>\r\n", ch);
		return;
	}

	char_file_u st {};
	if(!legacy_load_char_file(name, st)) {
		snprintf(buf, sizeof(buf), "legacyprobe: .dat non trovato per '%s' (cwd=%s)\r\n",
				 name, PLAYERS_DIR);
		send_to_char(buf, ch);
		return;
	}

	snprintf(buf, sizeof(buf),
			 "legacyprobe .dat OK: name=%s race=%d exp=%d gold=%d hit=%d/%d\r\n", st.name,
			 st.race, st.points.exp, st.points.gold, st.points.hit, st.points.max_hit);
	send_to_char(buf, ch);

	unsigned immune = 0, m_immune = 0, susc = 0;
	legacy_derive_resistance_from_file(st, immune, m_immune, susc);
	snprintf(buf, sizeof(buf),
			 "  resist (da affect in .dat): immune=0x%x M_immune=0x%x susc=0x%x\r\n",
			 immune, m_immune, susc);
	send_to_char(buf, ch);

	LegacyCharAux aux {};
	if(legacy_load_char_aux(name, aux)) {
		snprintf(buf, sizeof(buf), "  .aux: %zu righe\r\n", aux.entries.size());
		send_to_char(buf, ch);
	}
	else {
		send_to_char("  .aux: assente\r\n", ch);
	}

	obj_file_u rent {};
	LegacyRentFormat fmt = LegacyRentFormat::None;
	if(legacy_load_rent_file(name, rent, &fmt)) {
		const char* fmtname = fmt == LegacyRentFormat::Old ? "old" : "new";
		snprintf(buf, sizeof(buf), "  rent (%s): oggetti=%d gold_left=%d\r\n", fmtname,
				 rent.number, rent.gold_left);
		send_to_char(buf, ch);
	}
	else {
		send_to_char("  rent: assente\r\n", ch);
	}
}

ACTION_FUNC(do_legacyimport) {
	char name[MAX_INPUT_LENGTH];
	char buf[MAX_STRING_LENGTH];

	if(!IS_IMMORTAL(ch)) {
		send_to_char("Non autorizzato.\r\n", ch);
		return;
	}

	arg = one_argument(arg, name);
	if(!*name) {
		send_to_char("Uso: legacyimport <nome-pg>\r\n", ch);
		return;
	}

	LegacyImportReport rep {};
	if(legacy_import_character_mysql(name, rep)) {
		legacy_archive_migrated_player(name);
		snprintf(buf, sizeof(buf), "legacyimport: %s (file legacy archiviati)\r\n",
				 rep.message.c_str());
	}
	else {
		snprintf(buf, sizeof(buf), "legacyimport FALLITO: %s\r\n", rep.message.c_str());
	}
	send_to_char(buf, ch);
}

ACTION_FUNC(do_legacyloadcheck) {
	char name[MAX_INPUT_LENGTH];
	char buf[MAX_STRING_LENGTH];

	if(!IS_IMMORTAL(ch)) {
		send_to_char("Non autorizzato.\r\n", ch);
		return;
	}

	arg = one_argument(arg, name);
	if(!*name) {
		send_to_char("Uso: legacyloadcheck <nome-pg>\r\n", ch);
		return;
	}

	char_file_u file_st {};
	char_file_u db_st {};
	const int file_ok = load_char(name, &file_st);
	const int db_ok = load_char_mysql(name, &db_st);

	std::snprintf(buf, sizeof(buf), "legacyloadcheck '%s': file=%s db=%s\r\n", name,
				  file_ok ? "OK" : "KO", db_ok ? "OK" : "KO");
	send_to_char(buf, ch);
	if(!file_ok || !db_ok) {
		return;
	}

	auto count_skills = [](const char_file_u& st) {
		int n = 0;
		for(int i = 0; i < MAX_SKILLS; ++i) {
			if(st.skills[i].learned || st.skills[i].flags || st.skills[i].special ||
			   st.skills[i].nummem) {
				++n;
			}
		}
		return n;
	};
	auto count_affects = [](const char_file_u& st) {
		int n = 0;
		for(int i = 0; i < MAX_AFFECT; ++i) {
			if(st.affected[i].type != 0) {
				++n;
			}
		}
		return n;
	};
	auto count_classes = [](const char_file_u& st) {
		int n = 0;
		for(int i = 0; i < MAX_CLASS; ++i) {
			if(st.level[i] > 0) {
				++n;
			}
		}
		return n;
	};

	std::snprintf(buf, sizeof(buf),
				  " exp file=%d db=%d | gold file=%d db=%d | hit file=%d/%d db=%d/%d\r\n",
				  file_st.points.exp, db_st.points.exp, file_st.points.gold, db_st.points.gold,
				  file_st.points.hit, file_st.points.max_hit, db_st.points.hit,
				  db_st.points.max_hit);
	send_to_char(buf, ch);
	std::snprintf(buf, sizeof(buf),
				  " classi file=%d db=%d | skill file=%d db=%d | affect file=%d db=%d\r\n",
				  count_classes(file_st), count_classes(db_st), count_skills(file_st),
				  count_skills(db_st), count_affects(file_st), count_affects(db_st));
	send_to_char(buf, ch);
	std::snprintf(buf, sizeof(buf),
				  " race file=%d db=%d | align file=%d db=%d | talks2 file=%d db=%d\r\n",
				  file_st.race, db_st.race, file_st.alignment, db_st.alignment, file_st.talks[2],
				  db_st.talks[2]);
	send_to_char(buf, ch);

	obj_file_u file_rent {};
	obj_file_u db_rent {};
	const bool file_rent_ok = legacy_load_rent_file(name, file_rent);
	const bool db_rent_ok = load_rent_mysql(name, &db_rent);
	std::snprintf(buf, sizeof(buf), " rent file=%s db=%s | oggetti file=%d db=%d\r\n",
				  file_rent_ok ? "OK" : "KO", db_rent_ok ? "OK" : "KO",
				  file_rent_ok ? file_rent.number : -1, db_rent_ok ? db_rent.number : -1);
	send_to_char(buf, ch);
	if(file_rent_ok && db_rent_ok) {
		std::snprintf(buf, sizeof(buf),
					  " rent gold file=%d db=%d | cost file=%d db=%d | lastupd file=%d db=%d\r\n",
					  file_rent.gold_left, db_rent.gold_left, file_rent.total_cost,
					  db_rent.total_cost, file_rent.last_update, db_rent.last_update);
		send_to_char(buf, ch);
	}

	LegacyCharAux file_aux {};
	const bool file_aux_ok = legacy_load_char_aux(name, file_aux);
	std::size_t db_prefs = 0;
#if USE_MYSQL
	{
		const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
		if(pg && pg->id) {
			try {
				DB* db = Sql::getMysql();
				odb::connection_ptr cp(db->connection());
				auto& mc = static_cast<odb::mysql::connection&>(*cp);
				MYSQL* h = mc.handle();
				const std::string sql = "SELECT COUNT(*) FROM character_prefs WHERE toon_id = " +
										std::to_string(pg->id);
				if(mysql_query(h, sql.c_str()) == 0) {
					MYSQL_RES* res = mysql_store_result(h);
					if(res) {
						if(MYSQL_ROW row = mysql_fetch_row(res)) {
							db_prefs = static_cast<std::size_t>(std::strtoull(
								row[0] ? row[0] : "0", nullptr, 10));
						}
						mysql_free_result(res);
					}
				}
			}
			catch(const odb::exception&) {
			}
		}
	}
#endif
	std::snprintf(buf, sizeof(buf), " aux file=%s righe=%zu | prefs db=%zu\r\n",
				  file_aux_ok ? "OK" : "KO", file_aux.entries.size(), db_prefs);
	send_to_char(buf, ch);
}


namespace {

/* Come one_argument (minuscolo, salta le parole di riempimento) ma senza
 * buffer C: consuma la parola da rest. Solo per il nome del PG. */
std::string passwd_next_argument(std::string_view& rest) {
	for(;;) {
		std::size_t begin = 0;
		while(begin < rest.size() && std::isspace(static_cast<unsigned char>(rest[begin]))) {
			++begin;
		}
		rest.remove_prefix(begin);
		std::size_t len = 0;
		while(len < rest.size() && static_cast<unsigned char>(rest[len]) > ' ') {
			++len;
		}
		std::string word(rest.substr(0, len));
		rest.remove_prefix(len);
		for(char& c : word) {
			c = static_cast<char>(LOWER(c));
		}
		if(word.empty() || !fill_word(word.c_str())) {
			return word;
		}
	}
}

/* Token successivo cosi' com'e' stato digitato (maiuscole/minuscole intatte). */
std::string passwd_next_raw_token(std::string_view& rest) {
	std::size_t begin = 0;
	while(begin < rest.size() && std::isspace(static_cast<unsigned char>(rest[begin]))) {
		++begin;
	}
	rest.remove_prefix(begin);
	std::size_t len = 0;
	while(len < rest.size() && static_cast<unsigned char>(rest[len]) > ' ') {
		++len;
	}
	std::string word(rest.substr(0, len));
	rest.remove_prefix(len);
	return word;
}

/* Il PG eventualmente connesso tiene l'hash nuovo nel descriptor. */
void passwd_update_online_descriptors(const std::string& toon_name, const std::string& hash) {
	for(struct descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
		struct char_data* who = d->original ? d->original : d->character;
		if(who && GET_NAME(who) && !str_cmp(GET_NAME(who), toon_name.c_str())) {
			d->pwd = hash;
		}
	}
}

/* Sessioni gia' loggate con l'account: evita che un Sql::update riscriva l'hash vecchio. */
void passwd_update_account_descriptors(unsigned long long user_id, const std::string& hash) {
	if(user_id == 0) {
		return;
	}
	for(struct descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
		if(d->AccountData.id == user_id) {
			d->AccountData.password = hash;
		}
	}
}

bool passwd_apply_toon(struct char_data* ch, const toon& pg, const std::string& name,
					   const std::string& hash) {
	if(!toon_set_password(pg.id, hash)) {
		send_to_char("Errore durante l'aggiornamento del database.\n\r", ch);
		mudlog(LOG_SYSERR, "do_passwd: toon_set_password failed for %s", name.c_str());
		return false;
	}
	const std::string msg = "OK, password di " + name + " aggiornata nel database.\n\r";
	send_to_char(msg.c_str(), ch);
	mudlog(LOG_PLAYERS, "%s changed toon password for %s.", GET_NAME(ch), name.c_str());
	passwd_update_online_descriptors(pg.name, hash);
	return true;
}

} // namespace

ACTION_FUNC(do_passwd) {
	std::string_view rest(arg ? arg : "");
	const std::string name = passwd_next_argument(rest);
	/* La password resta cosi' come e' stata digitata (maiuscole comprese). */
	const std::string npasswd = passwd_next_raw_token(rest);

	// CMD_SAVE era per ghost su file; solo CMD_CHPWD e' supportato.
	// Il .dat e' sola lettura: la password si cambia solo nel DB.
	if(cmd == CMD_CHPWD) {

		if(!password_length_ok(npasswd)) {
			send_to_char(kPasswordLengthMessage, ch);
			return;
		}

		try {
			toonPtr pg = Sql::getOne<toon>(toonQuery::name == name);

			if(!pg || !pg->id) {
				send_to_char("Non ho trovato quel personaggio nel database.\n\r", ch);
				return;
			}

			const std::optional<std::string> new_crypted_pass = password_hash(npasswd);
			if(!new_crypted_pass) {
				mudlog(LOG_SYSERR, "do_passwd: password_hash failed for %s", name.c_str());
				send_to_char("Si e' verificato un errore generico.\n\r", ch);
				return;
			}

			if(pg->owner_id != 0) {
				const userPtr owner = Sql::getOne<user>(userQuery::id == pg->owner_id);
				if(owner && owner->id) {
					if(account_set_password(owner->id, *new_crypted_pass)) {
						const std::string label =
							!owner->nickname.empty() ? owner->nickname : owner->email;
						std::string msg = "Password dell'account " + label;
						if(!owner->email.empty() && owner->email != label) {
							msg += " (" + owner->email + ")";
						}
						msg += " aggiornata: vale per tutti i suoi personaggi e per il portale.\n\r";
						send_to_char(msg.c_str(), ch);
						mudlog(LOG_PLAYERS,
							   "%s changed account password for user id %llu via toon %s.",
							   GET_NAME(ch),
							   static_cast<unsigned long long>(owner->id), pg->name.c_str());
						passwd_update_account_descriptors(owner->id, *new_crypted_pass);
					}
					else {
						send_to_char("Errore durante l'aggiornamento del database.\n\r", ch);
						mudlog(LOG_SYSERR, "do_passwd: account_set_password failed for user id %llu (toon %s)",
							   static_cast<unsigned long long>(pg->owner_id), name.c_str());
					}
					return;
				}
				mudlog(LOG_SYSERR,
					   "do_passwd: toon %s has owner_id %llu but no user row, fallback to toon password",
					   pg->name.c_str(), static_cast<unsigned long long>(pg->owner_id));
				send_to_char("L'account collegato al personaggio non esiste piu'. "
							 "Aggiorno solo la password del personaggio.\n\r",
							 ch);
			}

			passwd_apply_toon(ch, *pg, name, *new_crypted_pass);

		}
		catch(const odb::exception& e) {
			mudlog(LOG_SYSERR, "do_passwd: ODB error: %s", e.what());
			send_to_char("Si e' verificato un errore critico con il database.\n\r", ch);
		}
		catch(const std::exception& e) {
			mudlog(LOG_SYSERR, "do_passwd: error: %s", e.what());
			send_to_char("Si e' verificato un errore generico.\n\r", ch);
		}

	}
	else if(cmd == CMD_SAVE) {
		send_to_char("La logica 'save' di questo comando e' obsoleta.\n\r", ch);
	}
}

ACTION_FUNC(do_setsev) {
	char buf[255];
	int sev;

	arg = one_argument(arg, buf);

	if(!IS_PC(ch)) {
		return;
	}

	if(strlen(buf) != 0) {
		sev = atoi(buf);
		sev = sev > 255 ? 0 : sev;
		if(GetMaxLevel(ch) < MAESTRO_DEGLI_DEI) {
			REMOVE_BIT(sev, 16);
		}
		sprintbit(sev, aszLogMessagesType, buf);
		ch->specials.sev = sev;
		std::string msg = "Riceverai i seguenti tipi di messaggi: [";
		msg += buf;
		msg += "].\n\r";
		send_to_char(msg.c_str(), ch);
		return;
	}
	else {
		send_to_char(
			"\n\rCon il comando setsev <numero> puoi cambiare il tipo di messaggi di sistema\n\r",
			ch);
		send_to_char(
			"visualizzati. Il numero e' un vettore di bit con il seguente significato:\n\r\n\r",
			ch);
		send_to_char("   # Nome    Descrizione\n\r", ch);
		send_to_char(
			"   1 SYSERR  Messaggi di errore grave. Comunicarli ad Alar appena possibile.\n\r",
			ch);
		send_to_char(
			"   2 CHECK   Messaggi di controllo. Possono essere ignorati.\n\r",
			ch);
		send_to_char(
			"   4 PLAYERS Messaggi riguardanti i giocatori (morti ed altri eventi).\n\r",
			ch);
		send_to_char("   8 MOBILES Messaggi riguardanti i mobs.\n\r", ch);
		if(IS_MAESTRO_DEGLI_DEI(ch)) {
			send_to_char(
				"  16 CONNECT Messaggi riguardanti le nuove connessioni.\n\r",
				ch);
		}
		send_to_char(
			"  32 ERROR   Messaggi di errore non gravi riguardanti il database od altro.\n\r",
			ch);
		send_to_char("  64 WHO     Messaggi Informativi sui giocatori.\n\r",
					 ch);
		send_to_char(
			" 128 SAVE    Messaggi riguardanti il salvataggio dei giocatori.\n\r",
			ch);
		send_to_char(
			" 256 MAIL    Messaggi riguardanti il sistema deelle mail.\n\r",
			ch);
		send_to_char(" 512 RANK    Messaggi riguardanti i livelli.\n\r", ch);
		send_to_char("1024 WORLD   Messaggi riguardanti il mondo.\n\r", ch);
		send_to_char("2048 QUERY   Messaggi riguardanti le query sul db.\n\r",
					 ch);
		send_to_char("\r\n", ch);
		send_to_char(
			"Vi prego di tenere attivo almeno SYSERR in modo da individuare eventuali\n\r",
			ch);
		send_to_char("bugs.\n\r\n\r", ch);

		sprintbit(ch->specials.sev, aszLogMessagesType, buf);
		std::string msg = "Attualmente ricevi i seguenti tipi di messaggi: [";
		msg += buf;
		msg += "].\n\r";
		send_to_char(msg.c_str(), ch);

		return;
	}
}

void bamf(struct char_data* ch, const char* arg, int cmd) {
	string work(arg);
	boost::algorithm::trim(work);
	if(work.length() == 0) {
		if(cmd == CMD_BAMFIN) {
			send_to_char("Bamfin <bamf definition>\n\r", ch);
		}
		else {
			send_to_char("Bamfout <bamf definition>\n\r", ch);
		}
		send_to_char(" Additional arguments can include ~N for where you\n\r",
					 ch);
		send_to_char(" Want your name (if you want your name).  If you use\n\r",
					 ch);
		send_to_char(" ~H, it puts in either his or her depending on your\n\r",
					 ch);
		send_to_char(" sex.  If you use the keyword 'def' for your bamf,\n\r",
					 ch);
		send_to_char(" it turns on the default bamf.  \n\r", ch);
		return;
	}

	if(work == "def") {
		if(cmd == CMD_BAMFIN) {
			REMOVE_BIT(ch->specials.pmask, BIT_POOF_IN);
			free(ch->specials.poofin);
			ch->specials.poofin = nullptr;
		}
		else {
			REMOVE_BIT(ch->specials.pmask, BIT_POOF_OUT);
			free(ch->specials.poofout);
			ch->specials.poofout = nullptr;
		}
		send_to_char("Ok, resettato.\n\r", ch);
		return;
	}
	boost::replace_all(work, "~N", "$n");
	boost::replace_all(work, "~H", "$s");
	size_t len = work.length();
	if(len > 150) {
		work = work.substr(0, 150);
		send_to_char("String too long.  Truncated to:\n\r", ch);
		send_to_char(work.c_str(), ch);
		len = 150;
	}
	if(cmd == CMD_BAMFIN) {

		if(ch->specials.poofin) {
			ch->specials.poofin = static_cast<char*>(realloc(
									  ch->specials.poofin, len + 1));
		}
		else {
			ch->specials.poofin = static_cast<char*>(malloc(len + 1));
		}
		if(!ch->specials.poofin) {
			send_to_char("Something went wrong. No bamfin set.\n\r", ch);
			REMOVE_BIT(ch->specials.pmask, BIT_POOF_IN);
			return;
		}
		strncpy(ch->specials.poofin, work.c_str(), len + 1);
		SET_BIT(ch->specials.pmask, BIT_POOF_IN);
	}
	else {
		if(ch->specials.poofout) {
			ch->specials.poofout = static_cast<char*>(realloc(
									   ch->specials.poofout, len + 1));
		}
		else {
			ch->specials.poofout = static_cast<char*>(malloc(len + 1));
		}
		if(!ch->specials.poofout) {
			send_to_char("Something went wrong. No bamfout set.\n\r", ch);
			REMOVE_BIT(ch->specials.pmask, BIT_POOF_OUT);
			return;
		}
		strncpy(ch->specials.poofout, work.c_str(), len + 1);
		SET_BIT(ch->specials.pmask, BIT_POOF_OUT);
	}

}
ACTION_FUNC(do_bamfin) {
	return bamf(ch, arg, cmd);
}

ACTION_FUNC(do_bamfout) {
	return bamf(ch, arg, cmd);
}

ACTION_FUNC(do_zsave) {
	int start_room, end_room, zone;
	char c;
	FILE* fp;

	if(IS_NPC(ch)) {
		return;
	}

	/*
	 *   read in parameters (room #s)
	 */
	zone = start_room = end_room = -1;
	sscanf(arg, "%d%c%d%c%d", &zone, &c, &start_room, &c, &end_room);

	if((zone == -1)) {
		send_to_char("Zsave <zone_number> [<start_room> <end_room>]\n\r", ch);
		return;
	}

	if(zone > top_of_zone_table) {
		send_to_char("Invalid zone number\r\n", ch);
		return;
	}

	/* make some permission checks */
	if(GetMaxLevel(ch) < 56 && zone != GET_ZONE(ch)) {
		send_to_char("Sorry, you are not authorized to save this zone.\n\r",
					 ch);
		return;
	}

	if(!zone_table[zone].start) {
		send_to_char("Sorry, that zone isn't initialized yet\r\n", ch);
		return;
	}

	if(start_room == -1 || end_room == -1) {
		start_room = zone_table[zone].bottom;
		end_room = zone_table[zone].top;
	}

	fp = (FILE*) MakeZoneFile(ch, zone);
	if(!fp) {
		send_to_char("Couldn't make file.. try again later\n\r", ch);
		return;
	}

	fprintf(fp, "*Zone %d, rooms %d-%d, last modified by %s\n", zone,
			start_room, end_room, ch->player.name);

	SaveZoneFile(fp, start_room, end_room);
	fclose(fp);

	send_to_char("Ok\r\n", ch);

}

namespace {

/**
 * Legge l'indice della zona per zload/zclean e fa i controlli comuni.
 * Restituisce l'indice valido o std::nullopt (il messaggio al dio e' gia'
 * stato mandato).
 */
[[nodiscard]] std::optional<int> wiz_zone_arg(char_data* ch,
											 const char* arg,
											 std::string_view usage) {
	const std::vector<int> nums =
		parse_leading_ints(arg != nullptr ? arg : "", 1);
	if(nums.empty() || nums.front() < 1) {
		send_to_char(std::string(usage).c_str(), ch);
		return std::nullopt;
	}
	const int zone = nums.front();
	if(zone > top_of_zone_table) {
		send_to_char(("Zona non valida: l'ultima e' la " +
					  std::to_string(top_of_zone_table) + ".\r\n").c_str(), ch);
		return std::nullopt;
	}
	if(GetMaxLevel(ch) < CREATORE && zone != GET_ZONE(ch)) {
		send_to_char("Non hai il permesso di agire su questa zona.\n\r", ch);
		return std::nullopt;
	}
	return zone;
}

} // namespace

/**
 * zload <zona>: ripulisce la zona e ne rifa' subito il reset completo,
 * senza rileggere il file (le zone stanno tutte in myst.zon).
 */
ACTION_FUNC(do_zload) {
	if(IS_NPC(ch)) {
		return;
	}
	const std::optional<int> zone =
		wiz_zone_arg(ch, arg, "Zload <indice zona>\n\r");
	if(!zone) {
		return;
	}

	CleanZone(*zone);
	zone_table[*zone].start = 0;
	reset_zone(*zone);

	mudlog(LOG_CHECK, "zload of zone %d (%s) by %s.",
		   zone_table[*zone].num, zone_table[*zone].name, GET_NAME(ch));
	send_to_char("Ok, zona ripulita e ricaricata.\r\n", ch);
}

/** zclean <zona>: toglie mob e oggetti a terra dalla zona, senza reset. */
ACTION_FUNC(do_zclean) {
	if(IS_NPC(ch)) {
		return;
	}
	const std::optional<int> zone = wiz_zone_arg(
		ch, arg,
		"Zclean <indice zona> (e non pensare nemmeno di ripulire il Void)\n\r");
	if(!zone) {
		return;
	}

	CleanZone(*zone);

	send_to_char("4 3 2 1 0, Boom!\r\n", ch);
}

/**
 * zreset <zona>: rifa' il reset della zona senza pulirla prima.
 * Rinasce solo cio' che manca; i mob vivi non si duplicano.
 * Se la zona non e' ancora partita, la inizializza.
 */
ACTION_FUNC(do_zreset) {
	if(IS_NPC(ch)) {
		return;
	}
	const std::optional<int> zone =
		wiz_zone_arg(ch, arg, "Zreset <indice zona>\n\r");
	if(!zone) {
		return;
	}

	reset_zone(*zone);

	mudlog(LOG_CHECK, "zreset of zone %d (%s) by %s.",
		   zone_table[*zone].num, zone_table[*zone].name, GET_NAME(ch));
	send_to_char("Ok, zona resettata: rinasce solo cio' che manca.\n\r", ch);
}

ACTION_FUNC(do_highfive) {
	char buf[80];
	char mess[120];
	struct char_data* tch;

	if(arg) {
		only_argument(arg, buf);
		if((tch = get_char_room_vis(ch, buf)) != 0) {
			if(GetMaxLevel(tch) >= MAESTRO_DEL_CREATO && IS_PC(tch) &&
					GetMaxLevel(ch) >= MAESTRO_DEL_CREATO && IS_PC(ch)) {
				sprintf(mess,
						"Il tempo si ferma nello stupore mentre %s e %s si danno il 5!\n\r",
						ch->player.name, tch->player.name);
				send_to_all(mess);
			}

			else if(GetMaxLevel(tch) >= QUESTMASTER && IS_PC(tch) &&
					GetMaxLevel(ch) >= QUESTMASTER && IS_PC(ch)) {
				sprintf(mess,
						"Il Tempo si sposta in avanti e la realta' si distorce mentre %s e %s si danno il 5!\n\r",
						ch->player.name, tch->player.name);
				send_to_all(mess);
			}
			else if(GetMaxLevel(tch) >= DIO_MINORE && IS_PC(tch) &&
					GetMaxLevel(ch) >= DIO_MINORE && IS_PC(ch)) {
				sprintf(mess,
						"Il tempo si ferma per un istante mentre %s e %s si danno il 5!\n\r",
						ch->player.name, tch->player.name);
				send_to_all(mess);
			}
			else {
				act("$n ti da il 5!", TRUE, ch, 0, tch, TO_VICT);
				act("Dai un caloroso 5 a $N!", TRUE, ch, 0, tch, TO_CHAR);
				act("$n e $N si danno il 5!", TRUE, ch, 0, tch, TO_NOTVICT);
			}
		}
		else {
			sprintf(buf, "I don't see anyone here like that.\n\r");
			send_to_char(buf, ch);
		}
	}
}

ACTION_FUNC(do_addhost) {
}

ACTION_FUNC(do_removehost) {
}

ACTION_FUNC(do_listhosts) {
}

ACTION_FUNC(do_silence) {
	if(GetMaxLevel(ch) < DIO || !IS_PC(ch)) {
		send_to_char("You cannot Silence.\n\r", ch);
		return;
	}

	if(Silence == 0) {
		Silence = 1;
		send_to_char("You have now silenced polyed mobles.\n\r", ch);
		mudlog(LOG_PLAYERS,
			   "%s has stopped Polymophed characters from shouting.",
			   GET_NAME(ch));
	}
	else {
		Silence = 0;
		send_to_char("You have now unsilenced mobles.\n\r", ch);
		mudlog(LOG_PLAYERS, "%s has allowed Polymophed characters to shout.",
			   GET_NAME(ch));
	}
}
ACTION_FUNC(do_wizlock) {

	if((GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) || (IS_NPC(ch))) {
		send_to_char("You cannot WizLock.\n\r", ch);
		return;
	}

	if(WizLock) {
		send_to_char("WizLock is now off\n\r", ch);
		mudlog(LOG_PLAYERS, "Wizlock is now off.");
		WizLock = FALSE;
	}
	else {
		send_to_char("WizLock is now on\n\r", ch);
		mudlog(LOG_PLAYERS, "WizLock is now on.");
		WizLock = TRUE;
	}
	return;

}

ACTION_FUNC(do_mercy)
{
	char name[256], quest[256], amount[256], buf[MAX_STRING_LENGTH];
	int valore = 0, numero_quest = -1, i;
	std::string sb;
	struct char_data* tch;

	if(IS_NPC(ch))
	{
		return;
	}

	arg = one_argument(arg, name);
	arg = one_argument(arg, quest);
	only_argument(arg, amount);

	if(!*name && !*quest && !*amount)
	{
		send_to_char("La sintassi corretta e' '$c0015mercy nome_pg$c0007' se desideri conoscere i valori \n\roppure $c0015'mercy nome_pg numero_quest valore$c0007' se vuoi apportare delle modifiche.\n\r", ch);
		return;
	}

	if(*name)
	{
		if(!(tch = get_char_vis_world(ch, name, NULL)))
		{
			send_to_char("Non c'e' nessuno con quel nome in gioco.\n\r", ch);
			return;
		}
	}

	if(!IS_PC(tch))
	{
		send_to_char("Non puoi farlo sui mob!\n\r", ch);
		return;
	}

	if(IS_POLY(tch))
	{
		tch = tch->desc->original;
	}

	if(!*quest && !*amount)
	{
		sb.append("I valori di mercy per $c0009").append(GET_NAME(tch)).append(" $c0007sono:\n\r");
		for(i = 0; i < MAX_QUEST_ACHIE; i++)
		{
			boost::format fmt("$c0009[$c0015%4d$c0009] $c0015%-25s %6d\n\r");
			fmt % i % QuestNumber[i].mercy_name % tch->specials.mercy[i];
			sb.append(fmt.str().c_str());
			fmt.clear();
		}
		page_string(ch->desc, sb.c_str(), true);
		return;
	}

	if(!*quest || !*amount)
	{
		send_to_char("La sintassi corretta e' '$c0015mercy nome_pg$c0007' se desideri conoscere i valori \n\roppure $c0015'mercy nome_pg numero_quest valore$c0007' se vuoi apportare delle modifiche.\n\r", ch);
		return;
	}

	for(i = 0; i < MAX_QUEST_ACHIE; i++)
	{
		if(!strcmp(quest, lower(QuestNumber[i].mercy_name)))
		{
			numero_quest = i;
			break;
		}
	}

	if(numero_quest == -1)
	{
		if(is_number(quest))
		{
			numero_quest = atoi(quest);
		}
	}

	if(numero_quest < 0 || numero_quest >= MAX_QUEST_ACHIE)
	{
		send_to_char("A quale quest vuoi modificare il valore?\n\r", ch);
		for(i = 0; i < MAX_QUEST_ACHIE; i++)
		{
			boost::format fmt("$c0009[$c0015%4d$c0009] $c0015%s\n\r");
			fmt % i % QuestNumber[i].mercy_name;
			sb.append(fmt.str().c_str());
			fmt.clear();
		}
		page_string(ch->desc, sb.c_str(), true);
		return;
	}

	valore = atoi(amount);

	if(valore < 0)
	{
		send_to_char("Il valore deve essere maggiore od uguale a zero.\n\r", ch);
		return;
	}

	tch->specials.mercy[numero_quest] = valore;

	do_save(tch, "", 0);
	mudlog(LOG_PLAYERS, "%s set mercy amount for '%s' on %s to %d", GET_NAME(ch), QuestNumber[numero_quest].mercy_name, GET_NAME(tch), valore);
	sprintf(buf, "Hai assegnato %d come valore di mercy per '%s' a $N.", valore, QuestNumber[numero_quest].mercy_name);
	act(buf, FALSE, ch, NULL, tch, TO_CHAR);
	sprintf(buf, "$n ti ha assegnato %d come valore di mercy per '%s'.", valore, QuestNumber[numero_quest].mercy_name);
	act(buf, FALSE, ch, NULL, tch, TO_VICT);
}

ACTION_FUNC(do_rload) {

	int8_t i;
	int start = -1, end = -2;

	if(IS_NPC(ch)) {
		return;
	}
	if(GetMaxLevel(ch) < IMMORTAL) {
		return;
	}

	for(i = 0; *(arg + i) == ' '; i++)
		;
	if(!*(arg + i)) {
		start = end = ch->in_room;
	}
	else {
		sscanf(arg, "%d %d", &start, &end);
	}

	if(start == -1) {
		return;
	}
	if(end == -2) {
		end = start;
	}
	if(end < start) {
		send_to_char("Hey, end room must be >= start room\r\n", ch);
		return;
	}
	for(i = 0; start > zone_table[i].top && i <= top_of_zone_table; i++)
		;
	if(i > top_of_zone_table) {
		send_to_char("Strange, start room is outside of any zone.\r\n", ch);
		return;
	}
	if(end > zone_table[i].top) {
		send_to_char(
			"Forget about it, end room is outside of start room zone ;)\r\n",
			ch);
		return;
	}

	RoomLoad(ch, start, end);
}

ACTION_FUNC(do_rsave) {
	long start = -1, end = -2, i;

	if(IS_NPC(ch)) {
		return;
	}
	if(GetMaxLevel(ch) < IMMORTAL) {
		return;
	}

	for(i = 0; *(arg + i) == ' '; i++)
		;
	if(!*(arg + i)) {
		start = end = ch->in_room;
	}
	else {
		sscanf(arg, "%ld %ld", &start, &end);
	}

	if(start == -1) {
		return;
	}
	if(end == -2) {
		end = start;
	}
	if(end < start) {
		send_to_char("Hey, end room must be >= start room\r\n", ch);
		return;
	}

	if(start > WORLD_SIZE || end > WORLD_SIZE) {
		send_to_char("Nope, range to large.\n\r", ch);
		return;
	}

	for(i = 0; start > zone_table[i].top && i <= top_of_zone_table; i++)
		;
	if(i > top_of_zone_table) {
		send_to_char("Strange, start room is outside of any zone.\r\n", ch);
		return;
	}
	if(end > zone_table[i].top) {
		send_to_char(
			"Forget about it, end room is outside of start room zone ;)\r\n",
			ch);
		return;
	}

	RoomSave(ch, start, end);
}

ACTION_FUNC(do_emote) {
	int i;
	char buf[ MAX_INPUT_LENGTH * 2];

	if(check_soundproof(ch)) {
		return;
	}

	for(i = 0; *(arg + i) == ' '; i++)
		;

	if(!*(arg + i)) {
		send_to_char("Si... ma cosa?\n\r", ch);
	}
	else {
		if((IS_PC(ch) || IS_SET(ch->specials.act, ACT_POLYSELF))
				&& cmd != CMD_EMOTE_VIRGOLA)
			/* solo se il comando e' emote o : se e' , non evidenzia. Cosi' e'
			 * possibile fare gli scherzi :) */
		{
			sprintf(buf, "$c0015$n %.*s", MAX_INPUT_LENGTH, arg + i);
		}
		else {
			sprintf(buf, "$n %.*s", MAX_INPUT_LENGTH, arg + i);
		}
		act(buf, FALSE, ch, 0, 0, TO_ROOM);
		if(IS_SET(ch->specials.act, PLR_ECHO)) {
			act(buf, FALSE, ch, 0, 0, TO_CHAR);
		}
		else {
			send_to_char("Ok.\n\r", ch);
		}
	}
}

ACTION_FUNC(do_echo) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_echo (act.wizard.cpp)");
		return;
	}

	// Convertiamo l'input char* in stringa C++
	std::string argument(arg);

	// Rimuove gli spazi iniziali (Trim Left)
	boost::algorithm::trim_left(argument);

	// Se la stringa e' vuota
	if (argument.empty()) {
		if (!IS_NPC(ch)) {
			if (IS_SET(ch->specials.act, PLR_ECHO)) {
				send_to_char("echo off\n\r", ch);
				REMOVE_BIT(ch->specials.act, PLR_ECHO);
			} else {
				SET_BIT(ch->specials.act, PLR_ECHO);
				send_to_char("echo on\n\r", ch);
			}
		}
	} else {
		if (IS_DIO(ch)) {
			// Aggiunge il newline finale automaticamente
			argument += "\n\r";
			// Invia alla stanza (c_str() serve per compatibilita' con send_to_room)
			send_to_room(argument.c_str(), ch->in_room);
		}
	}
}

ACTION_FUNC(do_system) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_system (act.wizard.cpp)");
		return;
	}

	std::string argument(arg);
	boost::algorithm::trim_left(argument);

	if (argument.empty()) {
		send_to_char("Cosa vuoi comunicare a tutto il mondo?\n\r", ch);
	} else {
		std::string message = "\n\r" + argument + "\n\r";
		send_to_all(message.c_str());
		mudlog(LOG_PLAYERS, "%s system: %s", GET_NAME(ch), argument.c_str());
	}
}

ACTION_FUNC(do_trans) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_trans (act.wizard.cpp)");
		return;
	}

	struct descriptor_data* i;
	struct char_data* victim;
	char buf[MAX_INPUT_LENGTH];
	const long dest = ch->in_room;

	auto transfer_one = [&](struct char_data* vict) {
		if(!vict) {
			return;
		}
		act("$n viene risucchiato dalla nebbia.", FALSE, vict, 0, 0, TO_ROOM);
		/* chi viene spostato smette di combattere, e chi lo attaccava pure */
		if(vict->specials.fighting) {
			stop_fighting(vict);
		}
		StopAllFightingWith(vict);
		char_from_room(vict);
		char_to_room(vict, dest);
		act("$n prende forma davanti a te.", FALSE, vict, 0, 0, TO_ROOM);
		act("$n ti ha trasferito!", FALSE, ch, 0, vict, TO_VICT);
		if(IS_NPC(vict)) {
			vict->lStartRoom = 0;
		}
		do_look(vict, "", 15);
	};

	one_argument(arg, buf);
	std::string target_name(buf);

	if(target_name.empty()) {
		send_to_char("Chi vuoi trasferire?\n\r", ch);
		return;
	}

	if(boost::iequals(target_name, "all")) {
		for(i = descriptor_list; i; i = i->next) {
			if(i->character && i->character != ch && !i->connected) {
				transfer_one(i->character);
			}
		}
		send_to_char("Ok. Tutti trasferiti.\n\r", ch);
		mudlog(LOG_PLAYERS, "%s transfer all -> room %ld", GET_NAME(ch), dest);
	} else if(!(victim = get_char_vis_world(ch, target_name.c_str(), NULL))) {
		send_to_char("Non c'e' nessuno con quel nome in gioco.\n\r", ch);
	} else {
		transfer_one(victim);
		send_to_char("Ok.\n\r", ch);
		mudlog(LOG_PLAYERS, "%s transfer %s -> room %ld", GET_NAME(ch),
			GET_NAME(victim), dest);
	}
}

ACTION_FUNC(do_at) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_at (act.wizard.cpp)");
		return;
	}

	std::string argument(arg);
	boost::algorithm::trim_left(argument);

	if(argument.empty()) {
		send_to_char("Devi indicare un numero di stanza o un nome.\n\r", ch);
		return;
	}

	const size_t space_pos = argument.find(' ');
	if(space_pos == std::string::npos) {
		send_to_char("Cosa vuoi fare li'?\n\r", ch);
		return;
	}

	std::string loc_str = argument.substr(0, space_pos);
	std::string command = argument.substr(space_pos + 1);
	boost::algorithm::trim_left(command);

	if(command.empty()) {
		send_to_char("Cosa vuoi fare li'?\n\r", ch);
		return;
	}

	int location = NOWHERE;
	struct char_data* target_mob = nullptr;
	struct obj_data* target_obj = nullptr;

	if(isdigit(static_cast<unsigned char>(loc_str[0]))) {
		const int loc_nr = atoi(loc_str.c_str());
		if(NULL == real_roomp(loc_nr)) {
			send_to_char("Non esiste una stanza con quel numero.\n\r", ch);
			return;
		}
		location = loc_nr;
	} else if((target_mob = get_char_vis(ch, loc_str.c_str()))) {
		location = target_mob->in_room;
	} else if((target_obj = get_obj_vis_world(ch, loc_str.c_str(), NULL))) {
		if(target_obj->in_room != NOWHERE) {
			location = target_obj->in_room;
		} else {
			send_to_char("L'oggetto non e' disponibile.\n\r", ch);
			return;
		}
	} else {
		send_to_char("Nessuna creatura o oggetto del genere nei paraggi.\n\r", ch);
		return;
	}

	const int original_loc = ch->in_room;
	Alarmud::QuestOnEnterSuspend(true);  /* spostamento transitorio: niente effetti quest */
	char_from_room(ch);
	char_to_room(ch, location);
	command_interpreter(ch, command.c_str());

	bool found = false;
	for(target_mob = real_roomp(location)->people; target_mob;
			target_mob = target_mob->next_in_room) {
		if(ch == target_mob) {
			found = true;
			break;
		}
	}

	if(found) {
		char_from_room(ch);
		char_to_room(ch, original_loc);
	}
	Alarmud::QuestOnEnterSuspend(false);

	mudlog(LOG_PLAYERS, "%s at %d: %s", GET_NAME(ch), location, command.c_str());
}

ACTION_FUNC(do_goto) {
	char buf[MAX_INPUT_LENGTH];
	int loc_nr, location, i;
	struct char_data* target_mob, *pers, *v;
	struct obj_data* target_obj;

	only_argument(arg, buf);
	if(!*buf) {
		send_to_char("You must supply a room number or a name.\n\r", ch);
		return;
	}

	if(isdigit(*buf) && NULL == index(buf, '.')) {
		loc_nr = atoi(buf);
		if(NULL == real_roomp(loc_nr)) {
			if(GetMaxLevel(ch) < CREATOR || loc_nr < 0) {
				send_to_char("No room exists with that number.\n\r", ch);
				return;
			}
			else {
#if HASH
#else
				if(loc_nr < WORLD_SIZE) {
#endif
				send_to_char("You form order out of chaos.\n\r", ch);
				CreateOneRoom(loc_nr);

#if HASH
#else
			}
			else {
				send_to_char("Sorry, that room # is too large.\n\r", ch);
				return;
			}
#endif
			}
		}
		location = loc_nr;
	}
	else if((target_mob = get_char_vis_world(ch, buf, NULL))) {
		location = target_mob->in_room;
	}
	else if((target_obj = get_obj_vis_world(ch, buf, NULL))) {
		if(target_obj->in_room != NOWHERE) {
			location = target_obj->in_room;
		}
		else {
			send_to_char("The object is not available.\n\r", ch);
			send_to_char("Try where #.object to nail its room number.\n\r", ch);
			return;
		}
	}
	else {
		send_to_char("No such creature or object around.\n\r", ch);
		return;
	}

	/* a location has been found. */

	if(!real_roomp(location)) {
		mudlog(LOG_SYSERR, "Massive error in do_goto. Everyone Off NOW.");
		return;
	}

	if(IS_SET(real_roomp(location)->room_flags, PRIVATE)) {
		for(i = 0, pers = real_roomp(location)->people; pers;
				pers = pers->next_in_room, i++)
			;
		if(i > 1) {
			send_to_char("There's a private conversation going on in that "
						 "room.\n\r", ch);
			return;
		}
	}

	if(IS_SET(ch->specials.act, PLR_STEALTH)) {
		for(v = real_roomp(ch->in_room)->people; v; v = v->next_in_room) {
			if((ch != v) && (CAN_SEE(v, ch))) {
				if(!IS_SET(ch->specials.pmask, BIT_POOF_OUT)
						|| !ch->specials.poofout)
					act("$n svanisce nella nebbia.",
						FALSE, ch, 0, v, TO_VICT);
				else {
					act(ch->specials.poofout, FALSE, ch, 0, v, TO_VICT);
				}
			}
		}
	}
	else {
		if(!IS_SET(ch->specials.pmask, BIT_POOF_OUT) || !ch->specials.poofout)
			act("$n svanisce nella nebbia.",
				FALSE, ch, 0, 0, TO_ROOM);
		else if(*ch->specials.poofout != '!') {
			act(ch->specials.poofout, FALSE, ch, 0, 0, TO_ROOM);
		}
		else {
			command_interpreter(ch, (ch->specials.poofout + 1));
		}
	}

	if(ch->specials.fighting) {
		stop_fighting(ch);
	}
	char_from_room(ch);
	char_to_room(ch, location);

	if(IS_SET(ch->specials.act, PLR_STEALTH)) {
		for(v = real_roomp(ch->in_room)->people; v; v = v->next_in_room) {
			if(ch != v && CAN_SEE(v, ch)) {

				if(!IS_SET(ch->specials.pmask, BIT_POOF_IN)
						|| !ch->specials.poofin)
					act("$n appare fra le pieghe del reale.",
						FALSE, ch, NULL, v, TO_VICT);
				else {
					act(ch->specials.poofin, FALSE, ch, 0, v, TO_VICT);
				}
			}
		}
	}
	else {

		if(!IS_SET(ch->specials.pmask, BIT_POOF_IN) || !ch->specials.poofin)
			act("$n appare fra le pieghe del reale.",
				FALSE, ch, NULL, NULL, TO_ROOM);
		else if(*ch->specials.poofin != '!') {
			act(ch->specials.poofin, FALSE, ch, NULL, NULL, TO_ROOM);
		}
		else {
			command_interpreter(ch, (ch->specials.poofin + 1));
		}
	}
	do_look(ch, "", 15);
}

namespace {

void stat_act(struct char_data* ch, const std::string& msg) {
	act(msg.c_str(), FALSE, ch, nullptr, nullptr, TO_CHAR);
}

/** Come send_to_char sul master: niente ParseAct ne' reset $c0007 di act(). */
void stat_send(struct char_data* ch, const std::string& msg) {
	if(!msg.empty()) {
		send_to_char(msg.c_str(), ch);
	}
}

template<typename... Args>
void stat_format(struct char_data* ch, const char* fmt, Args&&... args) {
	boost::format f(fmt);
	(f % ... % std::forward<Args>(args));
	stat_act(ch, f.str());
}

std::string stat_ctime_strip(long t) {
	std::time_t tt = static_cast<std::time_t>(t);
	char buf[100];
	ctime_r(&tt, buf);
	std::string s(buf);
	if(!s.empty() && s.back() == '\n') {
		s.pop_back();
	}
	return s;
}

/** Lookup tabella Circle (sprinttype/sprintbit) -> std::string per do_stat. */
std::string stat_lookup_type(int type, const char** names) {
	char buf[MAX_STRING_LENGTH];
	sprinttype(type, names, buf);
	return buf;
}

std::string stat_lookup_bits(unsigned long bits, const char** names) {
	char buf[MAX_STRING_LENGTH];
	sprintbit(bits, names, buf);
	return buf;
}

void stat_room(struct char_data* ch) {
	struct room_data* rm = real_roomp(ch->in_room);

	send_to_char((boost::format(
		"Room name: %s, Of zone : %ld. V-Number : %ld, R-number : %d\n\r")
		% rm->name % rm->zone % rm->number % ch->in_room).str().c_str(), ch);

	send_to_char((std::string("Sector type : ") +
		stat_lookup_type(rm->sector_type, sector_types) + " ").c_str(), ch);

	std::string spec = "Special procedure : ";
	if(rm->funct) {
		spec += "Exists ";
		spec += rm->specname ? rm->specname : "";
		spec += " ";
		spec += rm->specparms ? rm->specparms : "";
	}
	else {
		spec += "NO";
	}
	send_to_char((spec + "\r\n").c_str(), ch);

	send_to_char((std::string("Room flags: ") +
		stat_lookup_bits(static_cast<unsigned long>(rm->room_flags), room_bits) +
		"\n\r").c_str(), ch);

	send_to_char("Description:\n\r", ch);
	send_to_char(rm->description ? rm->description : "None", ch);

	std::string extra = "Extra description keywords(s): ";
	if(rm->ex_description) {
		extra += "\n\r";
		for(struct extra_descr_data* desc = rm->ex_description; desc;
				desc = desc->next) {
			extra += desc->keyword;
			extra += "\n\r";
		}
		extra += "\n\r";
	}
	else {
		extra += "None\n\r";
	}
	send_to_char(extra.c_str(), ch);

	std::string listeners = "------- Chars listeners -------\n\r";
	for(struct char_data* k = rm->listeners; k; k = k->next_listener) {
		listeners += GET_NAME(k);
	}
	send_to_char((listeners + "\n\r").c_str(), ch);

	std::string present = "------- Chars present -------\n\r";
	for(struct char_data* k = rm->people; k; k = k->next_in_room) {
		if(CAN_SEE(ch, k)) {
			present += GET_NAME(k);
			present += (!IS_NPC(k) ?
				"(PC)\n\r" :
				(!IS_MOB(k) ? "(NPC)\n\r" : "(MOB)\n\r"));
		}
	}
	send_to_char((present + "\n\r").c_str(), ch);

	std::string contents = "--------- Contents ---------\n\r";
	for(struct obj_data* j = rm->contents; j; j = j->next_content) {
		if(j->name) {
			contents += j->name;
		}
		contents += "\n\r";
	}
	send_to_char((contents + "\n\r").c_str(), ch);

	send_to_char("------- Exits defined -------\n\r", ch);
	for(int i = 0; i <= 5; i++) {
		if(!rm->dir_option[i]) {
			continue;
		}
		struct room_direction_data* ex = rm->dir_option[i];
		if(ex->keyword) {
			send_to_char((boost::format("Direction %s . Keyword : %s\n\r")
				% dirs[i] % ex->keyword).str().c_str(), ch);
		}
		else {
			send_to_char((boost::format("Direction %s \n\r") % dirs[i]).str().c_str(), ch);
		}
		std::string desc = "Description:\n\r";
		desc += ex->general_description ? ex->general_description : "UNDEFINED\n\r";
		send_to_char(desc.c_str(), ch);
		send_to_char((boost::format(
			"Exit flag: %s \n\rKey no: %ld\n\rTo room (R-Number): %ld\r\n")
			% stat_lookup_bits(static_cast<unsigned>(ex->exit_info), exit_bits)
			% ex->key % ex->to_room).str().c_str(), ch);
		if(ex->open_cmd != -1) {
			send_to_char((boost::format(" OpenCommand: %ld\r\n") % ex->open_cmd).str().c_str(), ch);
		}
		send_to_char("---------------------------\r\n", ch);
	}
}

void stat_character(struct char_data* ch, struct char_data* k, int cmd) {
	const char* sex_tag = "$c0015ILLEGAL-SEX!!";
	switch(k->player.sex) {
	case SEX_NEUTRAL: sex_tag = "$c0015NEUTRAL-SEX"; break;
	case SEX_MALE: sex_tag = "$c0015MALE"; break;
	case SEX_FEMALE: sex_tag = "$c0015FEMALE"; break;
	default: break;
	}
	stat_act(ch, std::string(sex_tag) +
		(boost::format(
			" $c0014%s $c0005- Name : $c0015%s "
			"$c0005[R-Number $c0015%d$c0005], "
			"In room [$c0015%d$c0005]")
			% (!IS_NPC(k) ? "PC" : (!IS_MOB(k) ? "NPC" : "MOB"))
			% GET_NAME(k) % k->nr % k->in_room).str());

	if(IS_MOB(k)) {
		stat_format(ch, "$c0005V-Number [$c0015%d$c0005]",
			mob_index[k->nr].iVNum);
	}

	if(cmd == CMD_NAME) {
		stat_act(ch, std::string("$c0005Short description: $c0015") +
			(k->player.short_descr ? k->player.short_descr : "None"));
		stat_act(ch, std::string("$c0005Title:$c0015 ") +
			(k->player.title ? k->player.title : "None"));
		stat_format(ch, "$c0005Long description: $c0015%s",
			k->player.long_descr ? k->player.long_descr : "None");
		stat_format(ch, "$c0005Target type is: $c0015%s",
			GetTargetTypeString(GetTargetType(ch, k, 0)));
	}

	if(cmd == CMD_NAME || cmd == CMD_CKEQ) {
		if(!IS_PC(k)) {
			stat_act(ch, std::string("$c0005Monster Class:$c0015 ") +
				stat_lookup_type(k->player.iClass, npc_class_types));
		}
		else {
			stat_act(ch, std::string("$c0005Class:$c0015 ") +
				stat_lookup_bits(static_cast<unsigned>(k->player.iClass),
					pc_class_types));
		}

		stat_format(ch,
			"$c0005Level [M:$c0014%d$c0005/C:$c0015%d$c0005/W:$c0014%d$c0005/T:"
			"$c0015%d$c0005/D:$c0014%d$c0005/K:$c0015%d$c0005/B:$c0014%d$c0005"
			"/S:$c0015%d$c0005/P:$c0014%d$c0005/R:$c0015%d$c0005/I:"
			"$c0014%d$c0005] Alignment[$c0014%d$c0005]",
			static_cast<int>(k->player.level[0]),
			static_cast<int>(k->player.level[1]),
			static_cast<int>(k->player.level[2]),
			static_cast<int>(k->player.level[3]),
			static_cast<int>(k->player.level[4]),
			static_cast<int>(k->player.level[5]),
			static_cast<int>(k->player.level[6]),
			static_cast<int>(k->player.level[7]),
			static_cast<int>(k->player.level[8]),
			static_cast<int>(k->player.level[9]),
			static_cast<int>(k->player.level[10]),
			GET_ALIGNMENT(k));
	}

	if(cmd == CMD_NAME) {
		stat_format(ch, "$c0005Xp:$c0014%d (%d)$c0007", GET_EXP(k),
			MIN_EXP(k));

		stat_format(ch, "$c0005Birth : $c0014%s$c0005",
			stat_ctime_strip(k->player.time.birth));
		stat_format(ch, "$c0005Logon : $c0014%s$c0005",
			stat_ctime_strip(k->player.time.logon));

		long played_h = k->player.time.played / SECS_PER_REAL_HOUR;
		long played_m =
			(k->player.time.played % SECS_PER_REAL_HOUR) / 60;
		stat_format(ch, "$c0005Played : $c0014%-5d ore %2d minuti",
			static_cast<int>(played_h), static_cast<int>(played_m));

		struct time_info_data ma;
		age3(k, &ma);
		stat_format(ch,
			"$c0005Age: [$c0014%d (%d) $c0005] Y, [$c0014%d$c0005] M, "
			"[$c0014%d$c0005] D, [$c0014%d$c0005] H. ",
			static_cast<int>(ma.ayear), static_cast<int>(ma.year),
			static_cast<int>(ma.month), static_cast<int>(ma.day),
			static_cast<int>(ma.hours));

		stat_format(ch, "$c0005Height [$c0014%d$c0005]cm, "
			"Wgt [$c0014%d$c0005]chili NumAtks[$c0014%.1f$c0005]",
			GET_HEIGHT(k), (GET_WEIGHT(k) * 4536) / 10000, k->mult_att);

		if(IS_MAESTRO_DEL_CREATO(ch)) {
			stat_act(ch,
				"$c0005Pos. DEA MOR INC STU SLE RES SIT FIG STA MOU");
			stat_format(ch,
				"$c0014     %3ld %3ld %3ld %3ld %3ld %3ld %3ld %3ld %3ld %3ld",
				static_cast<long>(GET_TEMPO_IN(k, 0)),
				static_cast<long>(GET_TEMPO_IN(k, 1)),
				static_cast<long>(GET_TEMPO_IN(k, 2)),
				static_cast<long>(GET_TEMPO_IN(k, 3)),
				static_cast<long>(GET_TEMPO_IN(k, 4)),
				static_cast<long>(GET_TEMPO_IN(k, 5)),
				static_cast<long>(GET_TEMPO_IN(k, 6)),
				static_cast<long>(GET_TEMPO_IN(k, 7)),
				static_cast<long>(GET_TEMPO_IN(k, 8)),
				static_cast<long>(GET_TEMPO_IN(k, 9)));
			stat_format(ch, "$c0005Pos prev. : $c0014%d",
				static_cast<int>(GET_POS_PREV(k)));
		}
	}

	if(cmd == CMD_STAT || cmd == CMD_CKEQ) {
		stat_format(ch,
			"$c0015Stats: $c0005Str:[$c0014%d$c0005/$c0015%d$c0005] "
			"Int:[$c0014%d$c0005] Wis:[$c0014%d$c0005] "
			"Dex:[$c0014%d$c0005] Con:[$c0014%d$c0005] "
			"Cha:[$c0014%d$c0005]", static_cast<int>(GET_STR(k)),
			static_cast<int>(GET_ADD(k)), static_cast<int>(GET_INT(k)),
			static_cast<int>(GET_WIS(k)), static_cast<int>(GET_DEX(k)),
			static_cast<int>(GET_CON(k)), static_cast<int>(GET_CHR(k)));

		if(k == nullptr || GET_NAME(k) == nullptr) {
			return;
		}
		stat_format(ch,
			"$c0005Mana:[$c0014%d$c0005/$c0015%d$c0005+$c0011%d$c0005]\n"
			"Hit:[$c0014%d$c0005/$c0015%d$c0005+$c0011%d$c0005](%d)\n"
			"Move:[$c0014%d$c0005/$c0015%d$c0005+$c0011%d$c0005]",
			GET_MANA(k), mana_limit(k), mana_gain(k), GET_HIT(k),
			hit_limit(k), hit_gain(k), GetExtimatedHp(k),
			GET_MOVE(k), move_limit(k), move_gain(k));
		stat_format(ch,
			"$c0005Edit pool: hp[$c0014%d$c0005+$c0011%d$c0005] "
			"mana[$c0014%d$c0005+$c0011%d$c0005] "
			"move[$c0014%d$c0005+$c0011%d$c0005]\n"
			"regen hp/mana/move[$c0014%d$c0005+$c0011%d$c0005/"
			"$c0014%d$c0005+$c0011%d$c0005/"
			"$c0014%d$c0005+$c0011%d$c0005] "
			"spellfail[$c0014%d$c0005+$c0011%d$c0005] dispel_bonus[$c0011%d$c0005] migrated=%d\n"
			"$c0005Eq regen (APPLY): hp/mana/move[$c0014%d$c0005/"
			"$c0014%d$c0005/$c0014%d$c0005] base ghit/gmana/gmove[$c0014%d$c0005/"
			"$c0014%d$c0005/$c0014%d$c0005]",
			k->edit_pool.edit_hp, k->edit_pool.overedit_hp,
			k->edit_pool.edit_mana, k->edit_pool.overedit_mana,
			k->edit_pool.edit_move, k->edit_pool.overedit_move,
			k->edit_pool.edit_hp_regen, k->edit_pool.overedit_hp_regen,
			k->edit_pool.edit_mana_regen, k->edit_pool.overedit_mana_regen,
			k->edit_pool.edit_move_regen, k->edit_pool.overedit_move_regen,
			static_cast<int>(k->edit_spellfail),
			static_cast<int>(k->overedit_spellfail),
			static_cast<int>(k->overedit_dispel_bonus),
			static_cast<int>(k->edit_pool.migrated),
			static_cast<int>(k->eq_regen.hit),
			static_cast<int>(k->eq_regen.mana),
			static_cast<int>(k->eq_regen.move),
			static_cast<int>(k->points.hit_gain),
			static_cast<int>(k->points.mana_gain),
			static_cast<int>(k->points.move_gain));
	}

	if(cmd == CMD_STAT) {
		stat_format(ch,
			"$c0005AC:[$c0014%d$c0005/$c001510$c0005], "
			"Coins: [$c0014%d$c0005], Bank: [$c0014%d$c0005] \n\r"
			"Exp: [$c0014%d$c0005], Rune degli Dei: [$c0014%d$c0005]\n\r"
			"$c0005Hitroll: [$c0014%d$c0005+($c0015%d$c0005)], "
			"Damroll: [$c0014%d$c0005+($c0015%d$c0005)] "
			"Spellpower: [$c0014%d$c0005+$c0014%d$c0005+($c0015%d$c0005)=$c0014%d$c0005] "
			"Spellfail: [$c0014%d$c0005]", GET_AC(k),
			GET_GOLD(k), GET_BANK(k), GET_EXP(k), GET_RUNEDEI(k),
			static_cast<int>(k->points.hitroll),
			str_app[STRENGTH_APPLY_INDEX(k)].tohit,
			static_cast<int>(k->points.damroll),
			str_app[STRENGTH_APPLY_INDEX(k)].todam,
			static_cast<int>(GET_BASE_SPELLPOWER(k)),
			static_cast<int>(GET_EQ_SPELLPOWER(k)),
			SpellpowerFromInt(k),
			SpellpowerTotal(k),
			k->specials.spellfail);

		std::string pos_line = "$c0005Position: $c0014";
		pos_line += stat_lookup_type(GET_POS(k), position_types);
		pos_line += "$c0005, Default position: $c0014";
		pos_line += stat_lookup_type(k->specials.default_pos, position_types);
		pos_line += "$c0005, Fighting: $c0014";
		pos_line += (k->specials.fighting ?
			GET_NAME(k->specials.fighting) : "Nobody");
		stat_act(ch, pos_line);

		if(k->desc) {
			stat_format(ch, "$c0005Connected: $c0014%s",
				stat_lookup_type(k->desc->connected, connected_types));
		}

		stat_format(ch,
			"$c0005Level [M:$c0014%d$c0005/C:$c0015%d$c0005/W:$c0014%d$c0005/T:"
			"$c0015%d$c0005/D:$c0014%d$c0005/K:$c0015%d$c0005/B:$c0014%d$c0005"
			"/S:$c0015%d$c0005/P:$c0014%d$c0005/R:$c0015%d$c0005/I:"
			"$c0014%d$c0005] Alignment[$c0014%d$c0005]",
			static_cast<int>(k->player.level[0]),
			static_cast<int>(k->player.level[1]),
			static_cast<int>(k->player.level[2]),
			static_cast<int>(k->player.level[3]),
			static_cast<int>(k->player.level[4]),
			static_cast<int>(k->player.level[5]),
			static_cast<int>(k->player.level[6]),
			static_cast<int>(k->player.level[7]),
			static_cast<int>(k->player.level[8]),
			static_cast<int>(k->player.level[9]),
			static_cast<int>(k->player.level[10]),
			GET_ALIGNMENT(k));

		stat_format(ch, "$c0005Timer [$c0014%d$c0005]", k->specials.timer);

		if(!IS_NPC(k)) {
			stat_format(ch,
						"$c0005Dimensioni Effimere completate: [$c0014%d$c0005] "
						"(solitarie [$c0014%d$c0005], gruppo [$c0014%d$c0005])",
						procarea_clears_total_get(k), procarea_clears_solo_total_get(k),
						procarea_clears_group_total_get(k));
		}

		if(IS_NPC(k)) {
			stat_act(ch, std::string("$c0005NPC flags:$c0014 ") +
				stat_lookup_bits(k->specials.act, action_bits));
		}
		else {
			stat_act(ch, std::string("$c0005PC flags:$c0014 ") +
				stat_lookup_bits(k->specials.act, player_bits));
		}

		if(IS_MOB(k)) {
			std::string mob_spec = "$c0005Mobile Special procedure:$c0014 ";
			if(mob_index[k->nr].func) {
				mob_spec += "Exists ";
				mob_spec += mob_index[k->nr].specname;
				mob_spec += " ";
				mob_spec += mob_index[k->nr].specparms;
			}
			else {
				mob_spec += "NO";
			}
			stat_act(ch, mob_spec);
		}

		if(IS_NPC(k)) {
			stat_format(ch,
				"$c0005NPC Bare Hand Damage $c0014%dd$c0015%d$c0005.",
				static_cast<int>(k->specials.damnodice),
				static_cast<int>(k->specials.damsizedice));
		}

		int i2 = 0;
		for(int i = 0; i < MAX_WEAR; i++) {
			if(k->equipment[i]) {
				i2++;
			}
		}

		std::string carry_msg = (boost::format(
			"$c0005Carried weight: $c0014%d/%d$c0005 etti "
			"Carried items: $c0014%d/%d ")
			% static_cast<int>((IS_CARRYING_W(k) * 4536) / 1000)
			% static_cast<int>((CAN_CARRY_W(k) * 4536) / 1000)
			% static_cast<int>(IS_CARRYING_N(k))
			% static_cast<int>(CAN_CARRY_N(k))).str();
		carry_msg += (boost::format("$c0005Items in equipment: $c0014%d")
			% i2).str();

		int tot_obj = k->player.oggetti;
		if(!IS_PC(k)) {
			tot_obj = ContaOggetti(k->carrying);
			for(int i = 0; i < MAX_WEAR; i++) {
				tot_obj += ContaOggetti(k->equipment[i]);
			}
		}
		carry_msg += (boost::format(" $c0005Total items: $c0014%d")
			% tot_obj).str();
		stat_act(ch, carry_msg);

		stat_format(ch,
			"$c0005Apply saving throws: [$c0014%d$c0005] "
			"[$c0014%d$c0005] [$c0014%d$c0005] [$c0014%d$c0005] "
			"[$c0014%d$c0005] ",
			k->specials.apply_saving_throw[0],
			k->specials.apply_saving_throw[1],
			k->specials.apply_saving_throw[2],
			k->specials.apply_saving_throw[3],
			k->specials.apply_saving_throw[4]);

		stat_format(ch,
			"$c0005Thirst: $c0014%d$c0005, Hunger: $c0014%d$c0005, "
			"Drunk: $c0014%d",
			static_cast<int>(k->specials.conditions[THIRST]),
			static_cast<int>(k->specials.conditions[FULL]),
			static_cast<int>(k->specials.conditions[DRUNK]));

		stat_format(ch, "$c0005Supported is '$c0014%s$c0005' ",
			(k->specials.supporting ?
				k->specials.supporting : "NOBODY"));
		stat_format(ch, "$c0005Bodyguarded is '$c0014%s$c0005' ",
			(k->specials.bodyguarding ?
				k->specials.bodyguarding : "NOBODY"));
		stat_format(ch, "$c0005Bodyguard is '$c0014%s$c0005' ",
			(k->specials.bodyguard ?
				k->specials.bodyguard : "NOBODY"));

		stat_format(ch, "$c0005Master is '$c0014%s$c0005' ",
			((k->master) ? GET_NAME(k->master) : "NOBODY"));

		if(k->specials.quest_ref) {
			if(IS_PC(k)) {
				stat_format(ch, "$c0005Quest Target: $c0014%s",
					(k->specials.quest_ref->player.name ?
						k->specials.quest_ref->player.name : "-"));
			}
			else {
				stat_format(ch, "$c0005Quest Owner: $c0014%s",
					(k->specials.quest_ref->player.name ?
						k->specials.quest_ref->player.name : "-"));
			}
		}

		stat_act(ch, "$c0005Followers are:");
		for(struct follow_type* fol = k->followers; fol; fol = fol->next) {
			if(fol->follower != nullptr) {
				stat_format(ch, "$c0014 %s", GET_NAME(fol->follower));
			}
			else {
				mudlog(LOG_ERROR,
					"fol->follower == NULL in do_stat. Player %s.",
					GET_NAME(k));
			}
		}

		stat_format(ch, "$c0005Last PKill: $c0014%s",
			k->lastpkill == nullptr ? "-" : k->lastpkill);
		stat_format(ch, "$c0005Last MKill: $c0014%s",
			k->lastmkill == nullptr ? "-" : k->lastmkill);

		if(IS_SET(k->specials.pmask, BIT_POOF_IN) && IS_PC(k) &&
				IS_IMMORTAL(k)) {
			stat_format(ch, "$c0005Bamfin : $c0014%s",
				k->specials.poofin == nullptr ? "-" : k->specials.poofin);
		}

		if(IS_SET(k->specials.pmask, BIT_POOF_OUT) && IS_PC(k) &&
				IS_IMMORTAL(k)) {
			stat_format(ch, "$c0005Bamfout: $c0014%s",
				k->specials.poofout == nullptr ? "-" :
				k->specials.poofout);
		}

		{
			/* Nomi sempre cyan; solo il valore colorato per fascia.
			 * pos: +100 white, +50..+99 lt-green, +1..+49 yellow
			 * neg: -100 red, -99..-50 lt-red, -49..-1 brown
			 * Raggruppate: Physical / Magic / Other (righe vuote omesse). */
			constexpr unsigned long kResistPhysical =
				IMM_BLUNT | IMM_PIERCE | IMM_SLASH;
			constexpr unsigned long kResistMagic =
				IMM_FIRE | IMM_COLD | IMM_ELEC | IMM_ENERGY | IMM_ACID |
				IMM_POISON | IMM_DRAIN | IMM_RADIANT | IMM_PSYCHIC | IMM_THUNDER;
			constexpr unsigned long kResistOther =
				IMM_SLEEP | IMM_CHARM | IMM_HOLD | IMM_NONMAG |
				IMM_PLUS1 | IMM_PLUS2 | IMM_PLUS3 | IMM_PLUS4;

			auto resist_value_color = [](short rv) -> const char* {
				if(rv >= 100) {
					return "$c0015"; /* WHITE - immunita' piena */
				}
				if(rv >= 50) {
					return "$c0010"; /* LT_GREEN - resistenza */
				}
				if(rv > 0) {
					return "$c0011"; /* YELLOW - parziale */
				}
				if(rv <= -100) {
					return "$c0001"; /* RED - vulnerabilita' piena */
				}
				if(rv <= -50) {
					return "$c0009"; /* LT_RED - susc forte */
				}
				return "$c0003"; /* BROWN - susc lieve */
			};

			/* Header UI sempre IT; nomi tipo da set labels. */
			const char** resist_names = immunity_names_for(ch);

			auto append_resist_group = [&](unsigned long mask) -> std::string {
				std::string line;
				for(int ri = 0; ri < immunity_flag_count(); ++ri) {
					const unsigned long bit = 1UL << ri;
					if((mask & bit) == 0) {
						continue;
					}
					const short rv = k->resistance[ri];
					if(rv == 0) {
						continue;
					}
					if(!line.empty()) {
						line += "$c0007, ";
					}
					line += "$c0014"; /* LT_CYAN - nome */
					line += resist_names[ri];
					line += " ";
					line += resist_value_color(rv);
					if(rv > 0) {
						line += "+";
					}
					line += std::to_string(rv);
				}
				return line;
			};

			auto send_resist_row = [&](const char* label, unsigned long mask) {
				const std::string body = append_resist_group(mask);
				if(body.empty()) {
					return false;
				}
				stat_send(ch, label);
				stat_send(ch, body + "$c0007\n\r");
				return true;
			};
			/* | intenzionale: valuta tutte e tre le righe. */
			const bool any_numeric =
				send_resist_row("$c0005Resistenze (fisiche): ", kResistPhysical) |
				send_resist_row("$c0005Resistenze (magiche): ", kResistMagic) |
				send_resist_row("$c0005Resistenze (altro): ", kResistOther);

			if(!any_numeric && (k->M_immune || k->immune || k->susc)) {
				/* Fallback ponte bit se resistance[] non sincronizzato. */
				if(k->M_immune) {
					std::string imm = stat_lookup_bits(k->M_immune, resist_names);
					imm += "\n\r";
					stat_send(ch, "$c0005Immune a: $c0014");
					stat_send(ch, imm);
				}
				if(k->immune) {
					std::string imm = stat_lookup_bits(k->immune, resist_names);
					imm += "\n\r";
					stat_send(ch, "$c0005Resistente a: $c0014");
					stat_send(ch, imm);
				}
				if(k->susc) {
					std::string imm = stat_lookup_bits(k->susc, resist_names);
					imm += "\n\r";
					stat_send(ch, "$c0005Suscettibile a: $c0014");
					stat_send(ch, imm);
				}
			}
		}

		if(k->player.user_flags) {
			std::string flags = stat_lookup_bits(
				k->player.user_flags, special_user_flags);
			flags += "\n\r";
			stat_send(ch, "$c0005SPECIAL FLAGS: $c0014");
			stat_send(ch, flags);
		}

		stat_send(ch, "$c0005Race: $c0014");
		stat_send(ch, stat_lookup_type(k->race, RaceName));
		stat_send(ch, (boost::format("  $c0005Generic value: $c0014%d")
			% k->generic).str());
		stat_send(ch, (boost::format(
			"  $c0005Action pointer: $c0014%s\n\r")
			% (k->act_ptr ?
				boost::str(boost::format("%p") % k->act_ptr) :
				std::string("(nil)"))).str());
		if(IS_NPC(k)) {
			stat_send(ch, (boost::format("$c0005Start room: $c0014%ld\n\r")
				% k->lStartRoom).str());
			/* posto del reset di zona (riga M/C) che ha caricato il mob */
			std::string slot("nessuno");
			if(k->reset_serial != 0) {
				const std::optional<zone_slots::SlotLocation> loc =
					zone_slots::find(k->reset_serial);
				const std::string serial = std::to_string(k->reset_serial);
				if(loc && loc->zone >= 0) {
					const zone_data& z = zone_table[loc->zone];
					const std::string_view name = z.name != nullptr ? z.name : "?";
					slot = "zona #" + std::to_string(z.num) + " (" + std::string(name) +
						   ") comando " + std::to_string(loc->cmd) + ", serie " + serial;
				}
				else {
					slot = "serie " + serial;
				}
				if(loc && loc->master != 0) {
					slot += ", capo serie " + std::to_string(loc->master);
				}
				if(loc && loc->orphan) {
					slot += ", orfano";
				}
				else if(loc && loc->max > 1) {
					slot += ", punto di spawn " + std::to_string(loc->alive) + "/" +
							std::to_string(loc->max);
				}
			}
			stat_send(ch, "$c0005Posto reset: $c0014" + slot + "\n\r");
		}

		if(k->specials.affected_by) {
			std::string aff = stat_lookup_bits(
				k->specials.affected_by, affected_bits_for(ch));
			aff += "\n\r";
			stat_send(ch, "$c0005Affected by: $c0014");
			stat_send(ch, aff);
		}

		if(k->specials.affected_by2) {
			std::string aff = stat_lookup_bits(
				k->specials.affected_by2, affected_bits2_for(ch));
			aff += "\n\r";
			stat_send(ch, "$c0005Affected by2: $c0014");
			stat_send(ch, aff);
		}
	}

	if(cmd == CMD_CKEQ || cmd == CMD_STAT) {
		stat_format(ch, "$c0005Equipment index:$c0014%f",
			GetCharBonusIndex(k));
		stat_format(ch, "$c0005 (Medium value):$c0014%f",
			AverageEqIndex(-1));
	}

	if(cmd == CMD_SPELL) {
		if(k->affected) {
			stat_act(ch, wants_italian_labels(ch) ?
				"\n\r$c0005Incantesimi attivi:\n\r$c0015--------------" :
				"\n\r$c0005Affecting Spells:\n\r$c0015--------------");
			for(struct affected_type* aff = k->affected; aff;
					aff = aff->next) {
				if(IsInnateAffectType(aff->type)) {
					continue;
				}
				if(aff->type <= MAX_EXIST_SPELL) {
					stat_format(ch, wants_italian_labels(ch) ?
						"$c0005Incantesimo : '$c0014%s$c0005'" :
						"$c0005Spell : '$c0014%s$c0005'",
						spell_display_name(aff->type, wants_italian_labels(ch)).c_str());
					if(aff->location == APPLY_RESISTANCE) {
						/* bitvector = elemento IMM_*; modifier = punti (+ cap * 1000). */
						const std::string elem = stat_lookup_bits(
							static_cast<unsigned long>(static_cast<unsigned>(aff->bitvector)),
							immunity_names_for(ch));
						const int pts = ResistAffectPoints(aff->modifier);
						const int cap = ResistAffectCap(aff->modifier);
						const std::string cap_txt = cap > 0
							? (boost::format(wants_italian_labels(ch) ?
								" (max $c0015%d$c0005)" : " (cap $c0015%d$c0005)")
								% cap).str()
							: std::string();
						stat_format(ch, wants_italian_labels(ch) ?
							" $c0005Modifica $c0014%s %s $c0005di "
							"$c0015%+d$c0005 punti%s" :
							" $c0005Modifies $c0014%s %s $c0005by "
							"$c0015%+d$c0005 points%s",
							apply_types_for(ch)[aff->location], elem.c_str(), pts,
							cap_txt.c_str());
					}
					else if(ApplyModifierBitNames(aff->location) != nullptr) {
						stat_format(ch, wants_italian_labels(ch) ?
							" $c0005Modifica $c0014%s$c0005: $c0015%s" :
							" $c0005Modifies $c0014%s$c0005: $c0015%s",
							apply_types_for(ch)[aff->location],
							FormatApplyModifierText(aff->location, aff->modifier,
							wants_italian_labels(ch)).c_str());
					}
					else {
						stat_format(ch, wants_italian_labels(ch) ?
							" $c0005Modifica $c0014%s $c0005di "
							"$c0015%d$c0005 punti" :
							" $c0005Modifies $c0014%s $c0005by "
							"$c0015%d$c0005 points",
							apply_types_for(ch)[aff->location], aff->modifier);
					}

					const std::string aff_bits =
						(aff->location == APPLY_RESISTANCE) ?
						stat_lookup_bits(0UL, affected_bits_for(ch)) :
						(aff->location != APPLY_AFF2) ?
						stat_lookup_bits(aff->bitvector, affected_bits_for(ch)) :
						stat_lookup_bits(aff->bitvector, affected_bits2_for(ch));
					send_to_char((boost::format(wants_italian_labels(ch) ?
						" Scade tra %3d ore, Bit attivi %s\n\r" :
						" Expires in %3d hours, Bits set %s\n\r")
						% aff->duration % aff_bits).str().c_str(), ch);
				}
				else {
					mudlog(LOG_ERROR,
						"<%s> had a bogus aff->type act.wizard, do_stat",
						GET_NAME(k));
				}
			}
		}
	}
}

std::string stat_object_type_values(struct obj_data* j) {
	std::string out;

	switch(j->obj_flags.type_flag) {
	case ITEM_LIGHT:
		out = (boost::format(
			"$c0005Colour : [$c0014%d$c0005]\n\r$c0005Type : [$c0014%d$c0005]\n\r$c0005Hours : [$c0014%d$c0005]")
			% j->obj_flags.value[0] % j->obj_flags.value[1]
			% j->obj_flags.value[2]).str();
		break;
	case ITEM_SCROLL:
		out = (boost::format(
			"$c0005Level: $c0014%d $c0005Spells : $c0014%d$c0005, $c0014%d$c0005, $c0014%d")
			% j->obj_flags.value[0] % j->obj_flags.value[1]
			% j->obj_flags.value[2] % j->obj_flags.value[3]).str();
		break;
	case ITEM_WAND:
	case ITEM_STAFF:
		out = (boost::format(
			"$c0005Level: $c0014%d $c0005Spell : $c0014%d\n\r$c0005Charges : $c0014%d")
			% j->obj_flags.value[0] % j->obj_flags.value[3]
			% j->obj_flags.value[2]).str();
		break;
	case ITEM_WEAPON: {
		out = (boost::format("$c0005Reserved: $c0014%d\n\r")
			% j->obj_flags.value[0]).str();
		std::string todam = (boost::format(
			"$c0005Todam: $c0014%d$c0005D$c0014%d\n\r$c0005Damage type: $c0014")
			% j->obj_flags.value[1] % j->obj_flags.value[2]).str();
		out += todam;
		out += stat_lookup_type(j->obj_flags.value[3], aszWeaponType);
		break;
	}
	case ITEM_FIREWEAPON:
		out = (boost::format(
			"$c0005Min Strength: $c0014%d\n\r$c0005Max range: $c0014%d\n\r"
			"$c0005Bonus range: $c0014%d\n\r$c0005Type: $c0014%d")
			% j->obj_flags.value[0] % j->obj_flags.value[1]
			% j->obj_flags.value[2] % j->obj_flags.value[3]).str();
		break;
	case ITEM_MISSILE:
		out = (boost::format(
			"$c0005%% to break: $c0014%d\n\r$c0005Todam: $c0014%d$c0005D$c0014%d\n\r$c0005Type : $c0014%d")
			% j->obj_flags.value[0] % j->obj_flags.value[1]
			% j->obj_flags.value[2] % j->obj_flags.value[3]).str();
		break;
	case ITEM_ARMOR:
		out = (boost::format(
			"$c0005AC-apply : [$c0014%d$c0005]\n\r$c0005Full Strength : [$c0014%d$c0005]")
			% j->obj_flags.value[0] % j->obj_flags.value[1]).str();
		break;
	case ITEM_POTION:
		out = (boost::format(
			"$c0005Level: $c0014%d $c0005Spells : $c0014%d$c0005, $c0014%d$c0005, $c0014%d")
			% j->obj_flags.value[0] % j->obj_flags.value[1]
			% j->obj_flags.value[2] % j->obj_flags.value[3]).str();
		break;
	case ITEM_TRAP:
		out = (boost::format(
			"$c0005Eff type: $c0014%s$c0005, Dam type: $c0014%d$c0005, level: $c0014%d$c0005, charges: $c0014%d")
			% FormatBitNamesFromMod(j->obj_flags.value[0],
									ObjValueBitNames(ITEM_TRAP, 0))
			% j->obj_flags.value[1]
			% j->obj_flags.value[2] % j->obj_flags.value[3]).str();
		break;
	case ITEM_CONTAINER:
		out = (boost::format(
			"$c0005Max-contains : $c0014%d\n\r$c0005Locktype : $c0014%s\n\r$c0005Corpse : $c0014%s")
			% j->obj_flags.value[0]
			% FormatBitNamesFromMod(j->obj_flags.value[1],
									ObjValueBitNames(ITEM_CONTAINER, 1))
			% (j->obj_flags.value[3] ? "Yes" : "No")).str();
		break;
	case ITEM_DRINKCON:
		out = (boost::format(
			"$c0005Max-contains : $c0014%d\n\r$c0005Contains : $c0014%d\n\r$c0005Flags : $c0014%s"
			"\n\r$c0005Liquid : $c0014%s")
			% j->obj_flags.value[0] % j->obj_flags.value[1]
			% FormatBitNamesFromMod(j->obj_flags.value[3],
									ObjValueBitNames(ITEM_DRINKCON, 3))
			% stat_lookup_type(j->obj_flags.value[2], drinks)).str();
		break;
	case ITEM_NOTE:
		out = (boost::format("$c0005Tongue : $c0014%d")
			% j->obj_flags.value[0]).str();
		break;
	case ITEM_KEY:
		out = (boost::format("$c0005Keytype : $c0014%d")
			% j->obj_flags.value[0]).str();
		break;
	case ITEM_FOOD:
		out = (boost::format(
			"$c0005Makes full : $c0014%d\n\r$c0005Poisoned : $c0014%s")
			% j->obj_flags.value[0]
			% (j->obj_flags.value[3] ? "Yes" : "No")).str();
		break;
	case ITEM_CLAN_SYMBOL:
		out = (boost::format(
			"$c0005Prince toon_id (V0): $c0014%d$c0005  (clan)\n\r"
			"$c0005V1-V3 unused: [$c0014%d$c0005] [$c0014%d$c0005] [$c0014%d$c0005]")
			% j->obj_flags.value[0] % j->obj_flags.value[1]
			% j->obj_flags.value[2] % j->obj_flags.value[3]).str();
		break;
	default:
		out = (boost::format(
			"$c0005Values 0-3 : [$c0014%d$c0005] [$c0014%d$c0005] [$c0014%d$c0005] [$c0014%d$c0005]")
			% j->obj_flags.value[0] % j->obj_flags.value[1]
			% j->obj_flags.value[2] % j->obj_flags.value[3]).str();
		break;
	}
	return out;
}

void stat_object(struct char_data* ch, struct obj_data* j) {
	const int iVNum = (j->item_number >= 0) ? obj_index[j->item_number].iVNum : 0;
	send_to_char((boost::format(
		"$c0005Object name: [$c0011%s$c0005], R-number: [$c0014%d$c0005], "
		"V-number: [$c0011%d$c0005] Item type: $c0014%s\n\r")
		% j->name % j->item_number % iVNum
		% stat_lookup_type(GET_ITEM_TYPE(j), item_types_for(ch))).str().c_str(), ch);

	if(IS_CORPSE(j)) {
		send_to_char((boost::format(
			"$c0005Corpse original V-number: [$c0014%d$c0005]\r\n")
			% j->char_vnum).str().c_str(), ch);
	}
	else {
		send_to_char((boost::format(
			"$c0005Object Original V-number: [$c0014%d$c0005]\r\n")
			% j->char_vnum).str().c_str(), ch);
	}

#if USE_MYSQL
	if(j->db_instance_id != 0) {
		const int base = object_instance_resolve_base_vnum(j);
		const unsigned list_n = object_instance_active_list_num(j->db_instance_id);
		const unsigned del_n = object_instance_deleted_list_num(j->db_instance_id);
		if(list_n > 0) {
			send_to_char((boost::format(
				"$c0005Edit lista: [$c0015#%u$c0005], Base vnum: [$c0014%d$c0005]\r\n")
				% list_n
				% (base > 0 ? base : iVNum)).str().c_str(), ch);
		}
		else if(del_n > 0) {
			send_to_char((boost::format(
				"$c0005Edit cancellato lista: [$c0015#%u$c0005], Base vnum: [$c0014%d$c0005]\r\n")
				% del_n
				% (base > 0 ? base : iVNum)).str().c_str(), ch);
		}
		else {
			send_to_char((boost::format(
				"$c0005Edit (pk): [$c0015%llu$c0005], Base vnum: [$c0014%d$c0005]\r\n")
				% static_cast<unsigned long long>(j->db_instance_id)
				% (base > 0 ? base : iVNum)).str().c_str(), ch);
		}
	}
#endif
	{
		std::string owner;
		if(j->personal_owner[0] != '\0') {
			owner = j->personal_owner;
		}
		else {
			owner = object_instance_extract_ed_owner(j->name);
		}
		if(!owner.empty()) {
			send_to_char((boost::format(
				"$c0005Owner: [$c0015%s$c0005]\r\n")
				% owner).str().c_str(), ch);
		}
	}

	send_to_char((boost::format(
		"$c0005Short description: $c0014%s$c0005\n\r"
		"$c0005Long description:\n\r$c0014%s\n\r")
		% (j->short_description ? j->short_description : "None")
		% (j->description ? j->description : "None")).str().c_str(), ch);

	if(j->ex_description) {
		std::string extra =
			"$c0005Extra description keyword(s):\n\r----------\n\r$c0014";
		for(struct extra_descr_data* desc = j->ex_description; desc;
				desc = desc->next) {
			extra += desc->keyword;
			extra += "\n\r";
		}
		send_to_char((extra + "$c0005----------\n\r").c_str(), ch);
	}
	else {
		send_to_char("$c0005Extra description keyword(s): $c0014None\n\r", ch);
	}

	send_to_char((std::string("$c0005Can be worn on: $c0014") +
		stat_lookup_bits(j->obj_flags.wear_flags, wear_bits_for(ch)) + "\n\r").c_str(), ch);

	send_to_char((std::string("$c0005Set char bits: $c0014") +
		stat_lookup_bits(j->obj_flags.bitvector, affected_bits_for(ch)) + "\n\r").c_str(), ch);

	send_to_char((std::string("$c0005Extra flags: $c0014") +
		stat_lookup_bits(j->obj_flags.extra_flags, extra_bits_for(ch)) + "\n\r").c_str(), ch);

	send_to_char((std::string("$c0005Extra flags2: $c0014") +
		stat_lookup_bits(j->obj_flags.extra_flags2, extra_bits2_for(ch)) +
		"\n\r").c_str(), ch);

	if(j->dust_hp || j->dust_mana || j->dust_move || j->dust_hp_regen ||
	   j->dust_mana_regen || j->dust_move_regen || j->dust_spellfail) {
		send_to_char((boost::format(
			"$c0005Polvere (pool):$c0014 hit %+d mana %+d move %+d "
			"hregen %+d mregen %+d vregen %+d spellfail %+d\n\r")
			% j->dust_hp % j->dust_mana % j->dust_move % j->dust_hp_regen
			% j->dust_mana_regen % j->dust_move_regen % j->dust_spellfail)
						 .str()
						 .c_str(),
					 ch);
	}

	send_to_char((boost::format(
		"$c0005Weight: $c0014%d$c0005, Value: $c0014%d$c0005, "
		"Cost/day: $c0014%d$c0005, Timer: $c0014%d\n\r")
		% j->obj_flags.weight % j->obj_flags.cost
		% j->obj_flags.cost_per_day % j->obj_flags.timer).str().c_str(), ch);

	std::string loc = "$c0005In room: $c0014";
	loc += (j->in_room == NOWHERE) ?
		"Nowhere" : std::to_string(j->in_room);
	loc += "$c0005, In object: $c0014";
	loc += (!j->in_obj ? "None" : fname(j->in_obj->name));
	send_to_char((loc + "\n\r").c_str(), ch);

	std::string equip = "$c0005Equipment Status: $c0014";
	if(!j->carried_by) {
		equip += "NONE";
	}
	else {
		bool worn = false;
		for(int i = 0; i < MAX_WEAR; i++) {
			if(j->carried_by->equipment[i] == j) {
				equip += stat_lookup_type(i, equipment_types);
				worn = true;
			}
		}
		equip += worn ? "$c0005 by $c0011" : "$c0005Inventory of $c0011";
		equip += GET_NAME_DESC(j->carried_by);
	}
	send_to_char((equip + "\n\r").c_str(), ch);

	send_to_char(stat_object_type_values(j).c_str(), ch);

	std::string spec = "\n\r$c0005Special procedure : $c0014";
	if(j->item_number >= 0 && obj_index[j->item_number].func) {
		spec += "Exists ";
		spec += obj_index[j->item_number].specname;
		spec += " ";
		spec += obj_index[j->item_number].specparms;
	}
	else {
		spec += "NO";
	}
	send_to_char((spec + "\r\n").c_str(), ch);

	send_to_char((boost::format("$c0005Generic int: $c0014%d$c0005.\n")
		% j->iGeneric).str().c_str(), ch);

	if(j->contains) {
		std::string contains = "$c0005Contains :$c0014\n\r";
		bool any = false;
		for(struct obj_data* j2 = j->contains; j2; j2 = j2->next_content) {
			contains += fname(j2->name);
			contains += "\n\r";
			any = true;
		}
		if(!any) {
			contains = "$c0005Contains : $c0014Nothing\n\r";
		}
		send_to_char(contains.c_str(), ch);
	}

	send_to_char(wants_italian_labels(ch) ?
		"$c0005Effetti sul personaggio :$c0014\n\r" :
		"$c0005Can affect char :$c0014\n\r", ch);
	for(int i = 0; i < MAX_OBJ_AFFECT; i++) {
		if(j->affected[i].location) {
			if(ApplyModifierBitNames(j->affected[i].location) != nullptr) {
				send_to_char((boost::format(wants_italian_labels(ch) ?
					" $c0005Ti puo' dare : $c0014%s $c0005: $c0014%s\n\r" :
					" $c0005Affects : $c0014%s $c0005: $c0014%s\n\r")
					% stat_lookup_type(j->affected[i].location, apply_types_for(ch))
					% FormatApplyModifierText(j->affected[i].location,
											  j->affected[i].modifier,
											  wants_italian_labels(ch)))
								 .str()
								 .c_str(),
							 ch);
			}
			else {
				send_to_char((boost::format(wants_italian_labels(ch) ?
					" $c0005Ti puo' dare : $c0014%s $c0005di $c0014%d\n\r" :
					" $c0005Affects : $c0014%s $c0005By $c0014%d\n\r")
					% stat_lookup_type(j->affected[i].location, apply_types_for(ch))
					% j->affected[i].modifier).str().c_str(), ch);
			}
		}
	}

	ObjEditAnalysis edit;
	if(procarea_obj_is_reward(j)) {
		edit = AnalyzeProcareaStaffEdit(j);
		if(!edit.has_edit) {
			if(j->db_instance_id == 0) {
				send_to_char(
					"Premio procarea: salva con 'osave <obj> db procarea' per listino "
					"modifiche staff.\n\r",
					ch);
			}
			return;
		}
		send_to_char(
			"$c0005Premio procarea:$c0014 listino su modifiche staff (baseline create); "
			"escluso da edit pool al login.\n\r",
			ch);
#if USE_MYSQL
		if(j->db_instance_id != 0) {
			const unsigned list_n = object_instance_active_list_num(j->db_instance_id);
			if(list_n > 0) {
				send_to_char((boost::format(
					"$c0005Storico:$c0014 show db history $c0015#%u$c0014\n\r") % list_n)
								 .str()
								 .c_str(),
							 ch);
			}
		}
#endif
	}
	else {
		edit = AnalyzeObjEdit(j);
		if(!edit.has_edit && edit.listino_flags.empty()) {
			return;
		}
		if(!edit.has_edit) {
			send_to_char(edit.listino_flags.c_str(), ch);
			return;
		}
	}

	{
		std::ostringstream ev;
		ev << "$c0005Edit value (assoluto): valore=$c0014" << edit.absolute.valore
		   << "$c0005 derent (affitto)=$c0014" << edit.absolute.derent
		   << "$c0005 rune derent (affitto)=$c0014" << edit.absolute.rune
		   << "\n\r";
		ev << "$c0005Vs prototipo: " << FormatListinoXpAmount(edit.diff.valore,
															  edit.owner_classes);
		if(edit.diff.derent != 0 || edit.diff.rune != 0) {
			ev << ", affitto (derent): $c0014" << format_thousands(edit.diff.derent)
			   << "$c0007 xp, $c0014" << edit.diff.rune << "$c0007 rune";
		}
		ev << "\n\r";
		send_to_char(ev.str().c_str(), ch);
	}

	/* Rune alternative del listino (xp oppure rune), distinte dalle rune derent. */
	if(const std::string listino_alt = FormatListinoAlternativeLines(edit); !listino_alt.empty()) {
		send_to_char(listino_alt.c_str(), ch);
	}

	{
		char owner_line[256];
		if(!edit.owner_name.empty() && edit.owner_classes > 0) {
			snprintf(owner_line, sizeof(owner_line),
					 "$c0005Owner edit: $c0014%s$c0005 classi=$c0014%d$c0005 "
					 "moltiplicatore=$c0014%.1fx$c0005 (listino)\n\r",
					 edit.owner_name.c_str(), edit.owner_classes, edit.class_mult);
		}
		else if(!edit.owner_name.empty()) {
			snprintf(owner_line, sizeof(owner_line),
					 "$c0005Owner edit: $c0014%s$c0005 (classi non risolte, "
					 "moltiplicatore $c00141.0x$c0005)\n\r",
					 edit.owner_name.c_str());
		}
		else {
			snprintf(owner_line, sizeof(owner_line),
					 "$c0005Owner edit: $c0014-$c0005 (nessun ED*/personal, "
					 "moltiplicatore $c00141.0x$c0005)\n\r");
		}
		send_to_char(owner_line, ch);
	}

	if(!edit.changes.empty()) {
		send_to_char("$c0005Modifiche vs prototipo:$c0014\n\r", ch);
		send_to_char(edit.changes.c_str(), ch);
	}
	else {
		send_to_char("$c0005Modifiche vs prototipo: $c0014nessuna differenza strutturale\n\r", ch);
	}
	if(!edit.listino_flags.empty()) {
		send_to_char(edit.listino_flags.c_str(), ch);
	}
}

} // namespace

ACTION_FUNC(do_stat) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_stat (act.wizard.cpp)");
		return;
	}

	if(!IS_PC(ch)) {
		return;
	}

	char buf[MAX_INPUT_LENGTH];
	only_argument(arg, buf);
	const std::string target_name(buf);

	if(target_name.empty()) {
		send_to_char("Su chi o cosa?\n\r", ch);
		return;
	}

	/* l'output di stat e' lungo: lo si raccoglie e lo si manda col
	 * paginatore, cosi' in VT100 non scorre via dalla regione di scroll */
	struct descriptor_data* const d = ch->desc;
	std::string captured;
	const bool capture = (d != nullptr && d->page_capture == nullptr);
	if(capture) {
		d->page_capture = &captured;
	}

	const auto run = [&]() {
		if(boost::iequals(target_name, "room")) {
			stat_room(ch);
			return;
		}

		int count = 1;
		struct char_data* k = get_char_vis_world(ch, target_name.c_str(), &count);
		if(k) {
			stat_character(ch, k, cmd);
			return;
		}

		struct obj_data* tmpV =
			(struct obj_data*)get_obj_in_list_vis(ch, target_name.c_str(), ch->carrying);
		struct obj_data* tmpW =
			(struct obj_data*)get_obj_vis_world(ch, target_name.c_str(), &count);
		if(tmpV || tmpW) {
			struct obj_data* j = tmpV ? tmpV : tmpW;
			stat_object(ch, j);
			return;
		}

		send_to_char("Nessun mobile od oggetto con quel nome nel mondo.\n\r", ch);
	};
	run();

	if(capture) {
		d->page_capture = nullptr;
		if(!captured.empty()) {
			page_string(d, captured.c_str(), true);
		}
	}
}

ACTION_FUNC(do_ooedit) {
	char item[80], field[20], parmstr[MAX_STRING_LENGTH];
	char parmstr2[MAX_STRING_LENGTH];

	struct obj_data* j = 0;

	/* for objects
	 */

	if(IS_NPC(ch)) {
		return;
	}

	arg = one_argument(arg, item);

	if(!*item) {
		send_to_char(
			"Ooedit what?!? (Ooedit <item> <field> <num>) Use 'oedit help'.\n\r",
			ch);
		return;
	}

	if(!strcmp(item, "help")) {
		send_to_char(
			"Help for Ooedit.\n\r"
			"Command line Parameters OEDIT <NAME> <FIELD> <VALUE>\n\r"
			"List of Fields :\n\r"
			"ldesc  = Long Item description | sdesc    = Short description\n\r"
			"extra  = Extra descriptions*NI*| name     = Item name\n\r"
			"wflags = wear flags            | afflags  = affect flags\n\r"
			"exflags= extra flags           | exflags2 = extra flags2\n\r"
			"cost   = item cost to rent per day\n\r"
			"value  = Item value if sold    | timer    = item timer\n\r"
			"type   = item type             | weight   = item weight\n\r"
			"v0     = value[0] of item      | v1       = value[1] of item\n\r"
			"v2     = value[2] of item      | v3       = value[3] of item\n\r"
			"aff1   = special affect 1 (syntax is: oedit aff1 <modifer> <type>)\n\r"
			"aff2   = special affect 2      | aff3     = special affect 3\n\r"
			"aff4   = special affect 4      | aff5     = special affect 5\n\r"
			"\n\rNote: NI = Not implemented.\n\r", ch);
		return;
	} /* End Help! */

	arg = one_argument(arg, field);

	if(!*field) {
		send_to_char(
			"Oedit what?!? I need a FIELD! (oedit <item> <field> <num>)\n\r",
			ch);
		return;
	}

	if(!*arg) {
		send_to_char(
			"Oedit what?!? I need a <num/change>!(oedit <item> <field> <num>)\n\r",
			ch);
		return;
	}

	/* object */

	if((j = (struct obj_data*) get_obj_in_list_vis(ch, item, ch->carrying))) {

		if(!strcmp(field, "name")) {
			free(j->name);
			for(; isspace(*arg); arg++)
				;
			strcpy(parmstr, arg);
			j->name = strdup(parmstr);
			return;
		} /* end name */

		if(!strcmp(field, "ldesc")) {
			free(j->description);
			for(; isspace(*arg); arg++)
				;
			strcpy(parmstr, arg);
			j->description = strdup(parmstr);
			return;
		} /* end ldesc */

		if(!strcmp(field, "sdesc")) {
			free(j->short_description);
			for(; isspace(*arg); arg++)
				;
			strcpy(parmstr, arg);
			j->short_description = strdup(parmstr);
			return;
		} /* end sdesc */

		if(!strcmp(field, "extra")) {
			send_to_char("Not able modify extra descriptions (yet).\n\r", ch);
			return;
			/*  j->ex_description */
		} /* end extra desc */

		if(!strcmp(field, "wflags")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.wear_flags = atol(parmstr);
			return;
		} /* end wear flags */

		if(!strcmp(field, "afflags")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.bitvector = atol(parmstr);
			return;
		} /* end aff flags */

		if(!strcmp(field, "exflags")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.extra_flags = atol(parmstr);
			return;
		} /* end exflags */

        if(!strcmp(field, "exflags2")) {
            arg = one_argument(arg, parmstr);
            j->obj_flags.extra_flags2 = atol(parmstr);
            return;
        } /* end exflags2 */

		if(!strcmp(field, "weight")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.weight = atol(parmstr);
			return;
		} /* end weight */

		if(!strcmp(field, "cost")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.cost_per_day = atol(parmstr);
			return;
		} /* end item rent cost */

		if(!strcmp(field, "value")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.cost = atol(parmstr);
			return;
		} /* end value of item */

		if(!strcmp(field, "timer")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.timer = atol(parmstr);
			return;
		} /* end timer */

		if(!strcmp(field, "type")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.type_flag = atol(parmstr);
			return;
		} /* end type */

		if(!strcmp(field, "v0")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.value[0] = atol(parmstr);
			return;
		} /* end v0 */

		if(!strcmp(field, "v1")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.value[1] = atol(parmstr);
			return;
		} /* end v1 */

		if(!strcmp(field, "v2")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.value[2] = atol(parmstr);
			return;
		} /* end v2 */

		if(!strcmp(field, "v3")) {
			arg = one_argument(arg, parmstr);
			j->obj_flags.value[3] = atol(parmstr);
			return;
		} /* end v3 */

		if(!strcmp(field, "aff1")) {
			arg = one_argument(arg, parmstr);
			arg = one_argument(arg, parmstr2);
			j->affected[0].location = atol(parmstr2);
			j->affected[0].modifier = atol(parmstr);
			return;
		} /* end aff1 */

		if(!strcmp(field, "aff2")) {
			arg = one_argument(arg, parmstr);
			arg = one_argument(arg, parmstr2);
			j->affected[1].location = atol(parmstr2);
			j->affected[1].modifier = atol(parmstr);
			return;
		}

		if(!strcmp(field, "aff3")) {
			arg = one_argument(arg, parmstr);
			arg = one_argument(arg, parmstr2);
			j->affected[2].location = atol(parmstr2);
			j->affected[2].modifier = atol(parmstr);
			return;
		}

		if(!strcmp(field, "aff4")) {
			arg = one_argument(arg, parmstr);
			arg = one_argument(arg, parmstr2);
			j->affected[3].location = atol(parmstr2);
			j->affected[3].modifier = atol(parmstr);
			return;
		}

		if(!strcmp(field, "aff5")) {
			arg = one_argument(arg, parmstr);
			arg = one_argument(arg, parmstr2);
			j->affected[4].location = atol(parmstr2);
			j->affected[4].modifier = atol(parmstr);
			return;
		} /* end aff5 */

	}
	else {
		send_to_char("You do not have that object.\n\r", ch);
	}

} /* end of object edit */

ACTION_FUNC(do_resetskills) {
	char buf[256];
	struct char_data* mob;

	if(!IS_PC(ch)) {
		return;
	}

	if(GetMaxLevel(ch) < MAESTRO_DEL_CREATO
			|| IS_NPC(ch) || cmd != CMD_RESETSKILLS) {
		return;
	}

	arg = one_argument(arg, buf);

	if((mob = get_char_vis(ch, buf)) == NULL) {
		send_to_char("Non c'e' nessuno con quel nome qui.\n\r", ch);
	}
	else if(mob->skills == NULL) {
		send_to_char("Il giocatore non ha skills.\n\r", ch);
	}
	else {
		int i;
		for(i = 0; i < MAX_SKILLS; i++) {
			if(GetMaxLevel(mob) < MAESTRO_DEI_CREATORI) {
				mob->skills[i].learned = 0;
				mob->skills[i].flags = 0;
				mob->skills[i].special = 0;
				mob->skills[i].nummem = 0;
			}
			else {
				mob->skills[i].learned = 100;
				mob->skills[i].flags = SKILL_KNOWN;
				mob->skills[i].special = 1;
				mob->skills[i].nummem = 0;
			}
		}
		send_to_char("Fatto.\n\r", ch);
	}
}

ACTION_FUNC(do_showskills) {
	char buf[256];
	int i;
	struct char_data* mob;
	string sb;

	if(!IS_PC(ch)) {
		return;
	}

	if(GetMaxLevel(ch) < MAESTRO_DEL_CREATO
			|| !IS_PC(ch) || cmd != CMD_SHOWSKILLS) {
		return;
	}

	one_argument(arg, buf);
	if(!*buf) {
		send_to_char("showsk <nomepc>", ch);
		return;
	}
	if((mob = get_char_vis(ch, buf)) == NULL) {
		boost::format fmt("[%3d] %-30s\r\n");
		const bool labels_it = wants_italian_labels(ch);
		for(i = 0; i < MAX_EXIST_SPELL; i++) {
			fmt % (i + 1) % spell_list_name(i, labels_it);
			sb.append(fmt.str());
			fmt.clear();
		}
		sb.append("\r\n");
		page_string(ch->desc, sb.c_str(), true);
	}
	else if(mob->skills == NULL) {
		send_to_char("Il giocatore non ha skills.\n\r", ch);
	}
	else {
		int i;
        boost::format fmt("[%3d] %-30s %3d %-14s %s %s\n\r");
		sb.append(
			"NOTE: valori di flags 1=ok 2=C 4=M 8=S 16=T 32=K 64=D 128=W\n\r                      256=B 512=P 1024=R 2048=I\n\r\n\r");
		sb.append(
			"SkNum  Nome                          Val Conoscenza    flags\n\r");
		const bool labels_it = wants_italian_labels(ch);
		for(i = 0; i < MAX_EXIST_SPELL; i++) {
			if(spells[i] && *spells[i] != '\n' && mob->skills[i + 1].learned) {
				string sflags; // SALVO faccio vedere le classi di skills
				sflags.append(" ").append(
					to_string(
						static_cast<short>(mob->skills[i + 1].flags * 1))).append(
							" [");
				if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN)) {
					sflags.append("ok ");
				}
				if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_CLERIC)) {
					sflags.append("C ");
				}
				if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_MAGE)) {
					sflags.append("M ");
				}
				if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_SORCERER)) {
					sflags.append("S ");
				}
				if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_THIEF)) {
					sflags.append("T ");
				}
				if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_MONK)) {
					sflags.append("K ");
				}
				if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_DRUID)) {
					sflags.append("D ");
				}
				if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_WARRIOR)) {
					sflags.append("W ");
				}
                if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_BARBARIAN)) {
                    sflags.append("B ");
                }
                if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_PALADIN)) {
                    sflags.append("P ");
                }
                if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_RANGER)) {
                    sflags.append("R ");
                }
                if(IS_SET(mob->skills[i + 1].flags, SKILL_KNOWN_PSI)) {
                    sflags.append("I");
                }
				sflags.append("]");
				fmt % (i + 1) % spell_list_name(i, labels_it)
				% int(mob->skills[i + 1].learned)
				% how_good(mob->skills[i + 1].learned)
				% (IsSpecialized(mob->skills[i + 1].special) ?
				   "(special)" : "") % sflags.c_str();
                sb.append(fmt.str().c_str());
				fmt.clear();
			}
		}
		sb.append("\r\n");
		page_string(ch->desc, sb.c_str(), true);
	}
}


namespace {
/** Float con 2 decimali e virgola decimale: 1.5 -> "1,50". */
[[nodiscard]] std::string format_decimal2(float v) {
	std::ostringstream os;
	os << std::fixed << std::setprecision(2) << v;
	std::string out = os.str();
	const std::size_t dot = out.find('.');
	if(dot != std::string::npos) {
		out[dot] = ',';
	}
	return out;
}

/** Conferma di @ con valori gia' pronti: "<campo> di <nome>: <prima> -> <dopo>." */
void send_set_change_text(char_data* ch, const char* label, char_data* mob,
		const std::string& before, const std::string& after) {
	const std::string line = std::string(label) + " di " + GET_NAME(mob) + ": " +
		before + " -> " + after + ".\n\r";
	send_to_char(line.c_str(), ch);
}

/** Conferma di @ per valori numerici, con i punti delle migliaia. */
void send_set_change(char_data* ch, const char* label, char_data* mob,
		long long before, long long after) {
	send_set_change_text(ch, label, mob, format_thousands(before), format_thousands(after));
}

/** Conferma di @ per bitmask e codici: numeri senza punti. */
void send_set_change_flags(char_data* ch, const char* label, char_data* mob,
		long long before, long long after) {
	send_set_change_text(ch, label, mob, std::to_string(before), std::to_string(after));
}


struct SetHelpEntry {
	const char* field;
	const char* args;
	const char* note;
};

[[nodiscard]] std::string PadSetHelpVisible(std::string_view text, std::size_t width) {
	std::string out(text);
	if(out.size() > width) {
		out.resize(width);
	} else {
		out.append(width - out.size(), ' ');
	}
	return out;
}

[[nodiscard]] std::string FormatSetHelpCell(const SetHelpEntry& e) {
	/* Padding sul testo visibile (i $cXXXX non contano per le colonne).
	 * 10+11+17 = 38/cella -> 2 celle + spazi ~ 80 colonne.
	 * args a 11: ci sta "<liv> <cls>" senza tagliare la '>'. */
	/* campo giallo ($c0011), args ciano ($c0014), nota normale ($c0007) */
	return std::string("$c0011") + PadSetHelpVisible(e.field, 10) + "$c0014" +
		   PadSetHelpVisible(e.args, 11) + "$c0007" + PadSetHelpVisible(e.note, 17);
}

template <std::size_t N>
void AppendSetHelpSection(std::ostringstream& os, const char* title,
						  const SetHelpEntry (&entries)[N]) {
	const std::size_t titleLen = std::strlen(title);
	/* titoli sezione fucsia ($c0013) */
	os << "\n\r$c0013" << title << "$c0007\n\r"
	   << "$c0008" << std::string(titleLen, '-') << "$c0007\n\r";
	for(std::size_t i = 0; i < N; i += 2) {
		os << "  " << FormatSetHelpCell(entries[i]);
		if(i + 1 < N) {
			os << "  " << FormatSetHelpCell(entries[i + 1]);
		}
		os << "\n\r";
	}
}

constexpr SetHelpEntry kSetHelpPersonaggio[] = {
	{"align", "<n>", "allineamento"},
	{"class", "[h|+h|-h]", "bitmask classi"},
	{"exp", "<n>", "imposta XP"},
	{"expadd", "<n>", "aggiunge XP"},
	{"lev", "<liv> <cls>", "livello classe"},
	{"sex", "<n>", "sesso"},
	{"race", "<n>", "razza"},
	{"hunger", "<n>", "fame"},
	{"thirst", "<n>", "sete"},
	{"age", "<n>", "eta' (-birth)"},
	{"modage", "<n>", "modifica eta'"},
	{"prac", "<n>", "pratiche"},
	{"height", "<n>", "altezza"},
	{"weight", "<n>", "peso"},
	{"position", "<0-9>", "posizione"},
	{"prince", "[tit|.]", "titolo (. = via)"},
};
constexpr SetHelpEntry kSetHelpCaratteristiche[] = {
	{"str", "<n>", "forza"},
	{"stadd", "<n>", "forza extra"},
	{"int", "<n>", "intelligenza"},
	{"wis", "<n>", "saggezza"},
	{"dex", "<n>", "destrezza"},
	{"con", "<n>", "costituzione"},
	{"chr", "<n>", "carisma"},
	{"saves", "<0-4> <n>", "tiro salvezza"},
};
constexpr SetHelpEntry kSetHelpCombattimento[] = {
	{"hit", "[n|+n|-n]", "punti ferita"},
	{"mhit", "[n|+n|-n]", "max punti ferita"},
	{"ghit", "[n|+n|-n]", "recupero pf"},
	{"mana", "[n|+n|-n]", "mana"},
	{"mmana", "[n|+n|-n]", "max mana"},
	{"gmana", "[n|+n|-n]", "recupero mana"},
	{"move", "[n|+n|-n]", "movimento"},
	{"mmove", "[n|+n|-n]", "max movimento"},
	{"gmove", "[n|+n|-n]", "recupero movim."},
	{"tohit", "<n>", "hitroll"},
	{"todam", "<n>", "damroll"},
	{"spellpower", "<n>", "spellpower base"},
	{"ac", "<n>", "classe armatura"},
	{"numatks", "[<f>]", "numero attacchi"},
};
constexpr SetHelpEntry kSetHelpEconomia[] = {
	{"bank", "<n>", "oro in banca"},
	{"gold", "<n>", "oro in mano"},
	{"rune", "<n>", "rune degli dei"},
	{"frammenti", "<n>", "frammenti"},
	{"zone", "<n>", "zona di accesso"},
};
constexpr SetHelpEntry kSetHelpSkill[] = {
	{"skills", "<id> [n]", "skill: appreso"},
	{"known", "<id> [n]", "skill: flag"},
	{"specskill", "<id> [n]", "skill: special"},
	{"aff1", "[n|+n|-n]", "affected_by"},
	{"aff2", "[n|+n|-n]", "affected_by2"},
	{"act", "<n>", "act flags"},
	{"specflags", "<n>", "specflags"},
	{"remaffect", "", "rimuovi affect"},
};
constexpr SetHelpEntry kSetHelpStanze[] = {
	{"start", "<n>", "stanza di rent"},
	{"startroom", "<n>", "stanza iniziale"},
};
constexpr SetHelpEntry kSetHelpFlag[] = {
	{"pkill", "on|off", "flag pkill"},
	{"murder", "on|off", "flag assassino"},
	{"stole", "on|off", "flag ladro"},
	{"nodelete", "on|off", "no-delete"},
	{"objedit", "on|off", "edit oggetti"},
	{"mobedit", "on|off", "edit mob"},
	{"kill", "on|off", "kill globale"},
};

template <std::size_t N>
[[nodiscard]] const SetHelpEntry* FindSetHelpIn(const SetHelpEntry (&entries)[N],
		std::string_view field) {
	for(std::size_t i = 0; i < N; ++i) {
		if(field == entries[i].field) {
			return &entries[i];
		}
	}
	return nullptr;
}

[[nodiscard]] const SetHelpEntry* FindSetHelpEntry(std::string_view field) {
	if(const auto* e = FindSetHelpIn(kSetHelpPersonaggio, field)) {
		return e;
	}
	if(const auto* e = FindSetHelpIn(kSetHelpCaratteristiche, field)) {
		return e;
	}
	if(const auto* e = FindSetHelpIn(kSetHelpCombattimento, field)) {
		return e;
	}
	if(const auto* e = FindSetHelpIn(kSetHelpEconomia, field)) {
		return e;
	}
	if(const auto* e = FindSetHelpIn(kSetHelpSkill, field)) {
		return e;
	}
	if(const auto* e = FindSetHelpIn(kSetHelpStanze, field)) {
		return e;
	}
	return FindSetHelpIn(kSetHelpFlag, field);
}

/* Definito dopo i constexpr di range. */
std::string SetFieldExtraHelp(struct char_data* ch, std::string_view field);

void send_set_help(struct char_data* ch) {
	std::ostringstream os;
	os << "Sintassi: @ <campo> <personaggio> [<valore>]\n\r"
	   << "Help campo: @ <campo>   (range, bit, dettagli)\n\r"
	   << "\n\r"
	   << "$c0009Attenzione: modifica attributi/flag di un personaggio.$c0007\n\r"
	   << "Senza valore: di solito mostra lo stato attuale.\n\r"
	   << "Range fuori limiti: rifiutati.\n\r"
	   << "aff/class/hit|mana|move (+max/gain): <n>|+<n>|-<n>.\n\r"
	   << "Flag PC: on|off (non toggle).\n\r";

	AppendSetHelpSection(os, "Personaggio", kSetHelpPersonaggio);
	AppendSetHelpSection(os, "Caratteristiche", kSetHelpCaratteristiche);
	AppendSetHelpSection(os, "Punti e combattimento", kSetHelpCombattimento);
	AppendSetHelpSection(os, "Economia e progresso", kSetHelpEconomia);
	AppendSetHelpSection(os, "Skill e affect", kSetHelpSkill);
	AppendSetHelpSection(os, "Stanze", kSetHelpStanze);
	AppendSetHelpSection(os, "Flag", kSetHelpFlag);

	os << "\n\r$c0013Usa con $c0011attenzione$c0013: le modifiche sono immediate.$c0007\n\r";

	const std::string text = os.str();
	if(ch->desc != nullptr) {
		page_string(ch->desc, text.c_str(), true);
	} else {
		send_to_char(text.c_str(), ch);
	}
}

[[nodiscard]] bool send_set_field_help(struct char_data* ch,
		const std::string& field) {
	const SetHelpEntry* e = FindSetHelpEntry(field);
	if(e == nullptr) {
		return false;
	}

	std::ostringstream os;
	os << "$c0013Campo$c0007: $c0011" << e->field << "$c0007 - " << e->note
	   << "\n\r\n\r"
	   << "$c0013Sintassi$c0007: @ " << e->field << " <personaggio>";
	if(e->args != nullptr && e->args[0] != '\0') {
		os << " $c0014" << e->args << "$c0007";
	}
	os << "\n\r\n\r";

	const std::string extra = SetFieldExtraHelp(ch, field);
	if(!extra.empty()) {
		os << extra;
		if(extra.back() != '\r' && extra.back() != '\n') {
			os << "\n\r";
		}
		os << "\n\r";
	}
	os << "Digita $c0015@$c0007 per l'elenco completo dei campi.\n\r";

	const std::string text = os.str();
	if(ch->desc != nullptr) {
		page_string(ch->desc, text.c_str(), true);
	} else {
		send_to_char(text.c_str(), ch);
	}
	return true;
}

void set_mudlog(struct char_data* ch, const char* field, struct char_data* mob,
		const std::string& detail = {}) {
	if(!detail.empty()) {
		mudlog(LOG_PLAYERS, "%s @ %s %s: %s", GET_NAME(ch), field, GET_NAME(mob),
			detail.c_str());
	} else {
		mudlog(LOG_PLAYERS, "%s @ %s %s", GET_NAME(ch), field, GET_NAME(mob));
	}
}

void set_fmt(struct char_data* ch, const boost::format& fmt) {
	send_to_char(fmt.str().c_str(), ch);
}

struct SetParse {
	std::string field;
	std::string name;
	std::string value;
};

std::string take_set_word(std::string_view& input) {
	while(!input.empty()
			&& std::isspace(static_cast<unsigned char>(input.front()))) {
		input.remove_prefix(1);
	}
	std::string word;
	while(!input.empty() && input.front() > ' ') {
		word.push_back(static_cast<char>(LOWER(input.front())));
		input.remove_prefix(1);
	}
	return word;
}

std::string take_set_argument(std::string_view& input) {
	std::string word;
	do {
		word = take_set_word(input);
	} while(!word.empty() && fill_word(word.c_str()));
	return word;
}

bool parse_set_line(const char* argument, SetParse& out) {
	if(argument == nullptr) {
		return false;
	}
	std::string_view rest(argument);
	out.field = take_set_argument(rest);
	if(out.field.empty()) {
		return false;
	}
	/* Nome senza fill_word: altrimenti PG "On"/"At"/... vengono saltati.
	 * Nome puo' essere vuoto: @ <campo> -> help del campo. */
	out.name = take_set_word(rest);
	while(!rest.empty() && std::isspace(static_cast<unsigned char>(rest.front()))) {
		rest.remove_prefix(1);
	}
	out.value.assign(rest);
	return true;
}

/**
 * Intero di @: segno '-' opzionale e punti delle migliaia (399.990.000).
 * Niente spazi interni; false se non valido o fuori int.
 */
bool parse_int1(const std::string& s, int& v) {
	std::string_view body(s);
	bool negative = false;
	if(!body.empty() && body.front() == '-') {
		negative = true;
		body.remove_prefix(1);
	}
	if(body.empty() || body.find_first_of(" \t\r\n") != std::string_view::npos) {
		return false;
	}
	const std::optional<long long> amount = parse_amount(body);
	if(!amount) {
		return false;
	}
	const long long signed_amount = negative ? -*amount : *amount;
	if(signed_amount < static_cast<long long>(std::numeric_limits<int>::min()) ||
	   signed_amount > static_cast<long long>(std::numeric_limits<int>::max())) {
		return false;
	}
	v = static_cast<int>(signed_amount);
	return true;
}

/** Due interi separati da spazi, stesse regole di parse_int1. */
bool parse_int2(const std::string& s, int& a, int& b) {
	const std::size_t first_end = s.find_first_of(" \t");
	if(first_end == std::string::npos) {
		return false;
	}
	const std::size_t second_begin = s.find_first_not_of(" \t", first_end);
	if(second_begin == std::string::npos) {
		return false;
	}
	return parse_int1(s.substr(0, first_end), a) && parse_int1(s.substr(second_begin), b);
}

bool parse_hex1(const std::string& s, unsigned int& v) {
	if(s.empty()) {
		return false;
	}
	try {
		std::size_t pos = 0;
		v = static_cast<unsigned int>(std::stoul(s, &pos, 16));
		return pos == s.size();
	} catch(...) {
		return false;
	}
}

bool parse_ulong1(const std::string& s, unsigned long& v) {
	if(s.empty()) {
		return false;
	}
	try {
		std::size_t pos = 0;
		v = std::stoul(s, &pos);
		return pos == s.size();
	} catch(...) {
		return false;
	}
}

/** Float di @: virgola o punto come decimale (1,5 / 1.5); niente inf/nan. */
bool parse_float1(const std::string& s, float& v) {
	if(s.empty() || s.find_first_of(" \t\r\n") != std::string::npos) {
		return false;
	}
	std::string normalized = s;
	std::replace(normalized.begin(), normalized.end(), ',', '.');
	try {
		std::size_t pos = 0;
		const float parsed = std::stof(normalized, &pos);
		if(pos != normalized.size() || !std::isfinite(parsed)) {
			return false;
		}
		v = parsed;
		return true;
	} catch(...) {
		return false;
	}
}

/* Sigle allineate a pc_class_types / indici 1..MAX_CLASS. */
constexpr const char* kSetClassAbbrev[] = {
	"Mu", "Cl", "Wa", "Th", "Dr", "Mk", "Ba", "So", "Pa", "Ra", "Ps",
};

void AppendSetClassLegend(std::ostringstream& os) {
	os << "$c0013Classi$c0007 (n. = sigla):\n\r";
	for(int i = 0; i < MAX_CLASS; ++i) {
		const char* abbr =
			(i < static_cast<int>(sizeof(kSetClassAbbrev) / sizeof(kSetClassAbbrev[0])))
				? kSetClassAbbrev[i]
				: "?";
		os << (boost::format("  $c0014%2d$c0007 %-2s") % (i + 1) % abbr).str();
		if((i % 4) == 3 || i + 1 == MAX_CLASS) {
			os << "\n\r";
		} else {
			os << "    ";
		}
	}
}

/* Cataloghi id+nome su piu' colonne (~80 col. visibili, $c non contano).
 * id_width e' sempre >= lunghezza max degli id (mai troncati). */
void AppendSetIdNameColumns(std::ostringstream& os,
		const std::vector<std::pair<std::string, std::string>>& rows, int cols,
		std::size_t id_width, std::size_t name_width) {
	if(cols < 1) {
		cols = 1;
	}
	std::size_t need_id = id_width;
	for(const auto& row : rows) {
		need_id = std::max(need_id, row.first.size());
	}
	id_width = need_id;
	const std::size_t n = rows.size();
	for(std::size_t i = 0; i < n; ++i) {
		os << "  $c0014" << PadSetHelpVisible(rows[i].first, id_width) << "$c0007 "
		   << PadSetHelpVisible(rows[i].second, name_width);
		if(static_cast<int>(i % static_cast<std::size_t>(cols)) == cols - 1
				|| i + 1 == n) {
			os << "\n\r";
		}
	}
}

/* Sceglie colonne/larghezze in base agli id (es. razze oltre 99/999). */
void AppendSetIdNameColumnsAuto(std::ostringstream& os,
		const std::vector<std::pair<std::string, std::string>>& rows,
		int prefer_cols = 3) {
	if(rows.empty()) {
		return;
	}
	std::size_t id_w = 1;
	for(const auto& row : rows) {
		id_w = std::max(id_w, row.first.size());
	}
	/* "  " + id + " " + name  per cella; budget ~78 colonne. */
	constexpr std::size_t kBudget = 78;
	int cols = prefer_cols;
	if(cols < 1) {
		cols = 1;
	}
	std::size_t name_w = 18;
	auto cell_w = [&](std::size_t nw) {
		return 2 + id_w + 1 + nw;
	};
	while(cols > 1 && cell_w(name_w) * static_cast<std::size_t>(cols) > kBudget) {
		--cols;
	}
	if(cols >= 2) {
		const std::size_t fit =
			(kBudget / static_cast<std::size_t>(cols)) - 3 - id_w;
		name_w = std::max<std::size_t>(12, fit);
	} else {
		name_w = std::max<std::size_t>(12, kBudget - 3 - id_w);
	}
	AppendSetIdNameColumns(os, rows, cols, id_w, name_w);
}

void AppendSetBitNameColumns(std::ostringstream& os, const char* const* names,
		bool as_hex, int cols, std::size_t id_width, std::size_t name_width) {
	std::vector<std::pair<std::string, std::string>> rows;
	unsigned long bit = 1;
	for(int i = 0; names[i] != nullptr && names[i][0] != '\n'; ++i) {
		if(as_hex) {
			rows.emplace_back((boost::format("%lXh") % bit).str(), names[i]);
		} else {
			rows.emplace_back(std::to_string(bit), names[i]);
		}
		bit <<= 1;
		if(bit == 0) {
			break;
		}
	}
	AppendSetIdNameColumns(os, rows, cols, id_width, name_width);
}

void handle_set_lev(struct char_data* ch, struct char_data* mob,
		const std::string& value) {
	if(value.empty()) {
		std::ostringstream os;
		os << "$c0013lev$c0007 di $c0015" << GET_NAME(mob) << "$c0007\n\r\n\r"
		   << "$c0013Livelli attivi$c0007:\n\r";
		bool any = false;
		for(int i = 0; i < MAX_CLASS; ++i) {
			const int lev = static_cast<int>(GET_LEVEL(mob, i));
			if(lev <= 0) {
				continue;
			}
			any = true;
			const char* cname =
				(pc_class_types[i] != nullptr && pc_class_types[i][0] != '\n')
					? pc_class_types[i]
					: "?";
			os << (boost::format("  $c0014%2d$c0007  %-12s  $c0011%3d$c0007\n\r")
					% (i + 1) % cname % lev)
					  .str();
		}
		if(!any) {
			os << "  (nessuna classe con livello > 0)\n\r";
		}
		os << "\n\r";
		AppendSetClassLegend(os);
		os << "\n\rPer impostare: @ lev <nome> $c0014<livello> <n.classe>$c0007\n\r"
		   << "Help campo: @ lev\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}

	int level_val = 0;
	int class_num = 0;
	if(!parse_int2(value, level_val, class_num)) {
		send_to_char("Sintassi: @ lev <nome> <nuovo_livello> <numero_classe>\n\r", ch);
		return;
	}

	const auto class_ok = [](int c) {
		return c > 0 && c <= MAX_CLASS;
	};
	const auto apply_level = [&]() {
		const long long before = static_cast<long long>(GET_LEVEL(mob, class_num - 1));
		GET_LEVEL(mob, class_num - 1) = level_val;
		const char* cname = (pc_class_types[class_num - 1] != nullptr &&
							 pc_class_types[class_num - 1][0] != '\n')
								? pc_class_types[class_num - 1]
								: "?";
		const std::string label = std::string("Livello ") + cname;
		send_set_change(ch, label.c_str(), mob, before,
			static_cast<long long>(GET_LEVEL(mob, class_num - 1)));
		set_mudlog(ch, "lev", mob,
			(boost::format("%d class %d") % level_val % class_num).str().c_str());
	};

	if(IS_NPC(mob)) {
		if(level_val < 0) {
			send_to_char("Il livello non puo' essere negativo.\n\r", ch);
			return;
		}
		if(!class_ok(class_num)) {
			set_fmt(ch, boost::format(
					"Numero classe non valido (1-%d).\n\r") % MAX_CLASS);
			return;
		}
		apply_level();
		return;
	}

	if((GetMaxLevel(mob) > GetMaxLevel(ch)) && (ch != mob)) {
		send_to_char("Non puoi cambiare il livello di qualcuno piu' alto di te.\n\r",
			ch);
		send_to_char(GET_NAME(ch), mob);
		act("$N ha provato a cambiare il tuo livello.", FALSE, mob, 0, ch, TO_CHAR);
		return;
	}
	if(GetMaxLevel(mob) < IMMORTALE && GetMaxLevel(ch) < MAESTRO_DEI_CREATORI
			&& level_val > 50) {
		send_to_char("Non puoi creare nuovi immortali cosi', usa advance.\n\r", ch);
		return;
	}
	if(level_val < 0) {
		send_to_char("Bug fix. :-)\n\r", ch);
		return;
	}

	if(!(level_val < GetMaxLevel(ch) || boost::iequals(GET_NAME(ch), "alar"))) {
		send_to_char(
			"Non puoi impostare un livello maggiore o uguale al tuo.\n\r", ch);
		return;
	}

	if(GetMaxLevel(ch) < MAESTRO_DEI_CREATORI && level_val > DIO) {
		send_to_char(
			"Mi dispiace, non puoi avanzare il livello oltre il 54.\n\r", ch);
		return;
	}
	if(!class_ok(class_num)) {
		set_fmt(ch, boost::format(
				"Numero classe non valido (1-%d).\n\r") % MAX_CLASS);
		return;
	}
	apply_level();
}

enum class SkillField { Learned, Flags, Special };

void handle_set_skill(struct char_data* ch, struct char_data* mob,
		const std::string& value, const char* cmd_name, SkillField part) {
	int skill_id = 0;
	int skill_val = 0;
	const char* label = "valore";
	if(part == SkillField::Flags) {
		label = "flags";
	} else if(part == SkillField::Special) {
		label = "special";
	}

	if(parse_int1(value, skill_id)) {
		if(skill_id < 1 || skill_id >= MAX_SKILLS) {
			set_fmt(ch, boost::format("Non esiste uno skill con il numero %d.\n\r")
					% skill_id);
		} else if(!mob->skills) {
			set_fmt(ch, boost::format("%s non ha spazio per gli skills.\n\r")
					% GET_NAME(mob));
		} else if(part == SkillField::Learned) {
			set_fmt(ch, boost::format("Il valore dello skill %d e' %d.\n\r")
					% skill_id % static_cast<int>(mob->skills[skill_id].learned));
		} else if(part == SkillField::Flags) {
			set_fmt(ch, boost::format("Il valore dei flags dello skill %d e' %d.\n\r")
					% skill_id % static_cast<int>(mob->skills[skill_id].flags));
		} else {
			set_fmt(ch, boost::format("Il valore di special dello skill %d e' %d.\n\r")
					% skill_id % static_cast<int>(mob->skills[skill_id].special));
		}
		return;
	}
	if(parse_int2(value, skill_id, skill_val)) {
		if(skill_id < 0 || skill_id >= MAX_SKILLS) {
			set_fmt(ch, boost::format("Non esiste uno skill con il numero %d.\n\r")
					% skill_id);
		} else if(part == SkillField::Learned && (skill_val < 0 || skill_val > 100)) {
			set_fmt(ch, boost::format(
					"'%d' non e' un valore valido per lo skill %d.\n\r")
					% skill_val % skill_id);
		} else if(!mob->skills) {
			set_fmt(ch,
				boost::format(
					"%s non ha spazio per gli skills.\n\rMandalo alla gilda prima.\n\r")
					% GET_NAME(mob));
		} else {
			if(part == SkillField::Learned) {
				mob->skills[skill_id].learned = skill_val;
			} else if(part == SkillField::Flags) {
				mob->skills[skill_id].flags = skill_val;
			} else {
				mob->skills[skill_id].special = skill_val;
			}
			const std::string msg =
				(boost::format("Hai posto il %s dello skill %d a %d.\n\r") % label
					% skill_id % skill_val)
					.str();
			set_fmt(ch, boost::format("%s") % msg);
			set_mudlog(ch, cmd_name, mob, msg);
		}
		return;
	}
	set_fmt(ch, boost::format("Sintassi: @ %s <nome> <skill_id#> [<valore>]\n\r")
			% cmd_name);
}

/* Range hard-reject per @ (prima stesura: rifiuta e non scrive). */
constexpr int kSetStatMin = 3;
constexpr int kSetStatMax = 25;
constexpr int kSetStaddMin = 0;
constexpr int kSetStaddMax = 100;
constexpr int kSetSexMin = 0;
constexpr int kSetSexMax = 2;
constexpr int kSetCondMin = -1; /* -1 = immune fame/sete */
constexpr int kSetCondMax = 24;
constexpr int kSetAlignMin = -1000;
constexpr int kSetAlignMax = 1000;
constexpr int kSetPointsMin = 0;
constexpr int kSetHitMin = -100; /* DIKU: hit negativi = dying */
constexpr int kSetPointsMax = 1000000;
/* points.*_gain (ubyte / @ ghit): 0..255. Eq APPLY_*_REGEN va su eq_regen. */
constexpr int kSetGainMin = 0;
constexpr int kSetGainMax = 255;
constexpr int kSetCombatMin = -100;
constexpr int kSetCombatMax = 500;
constexpr int kSetAcMin = -500;
constexpr int kSetAcMax = 100;
constexpr int kSetMoneyMin = 0;
constexpr int kSetMoneyMax = 2000000000;
constexpr int kSetExpMin = 0;
constexpr int kSetExpMax = ABS_MAX_EXP;
constexpr int kSetExpAddMin = -ABS_MAX_EXP;
constexpr int kSetExpAddMax = ABS_MAX_EXP;
constexpr int kSetPracMin = 0;
constexpr int kSetPracMax = 10000;
constexpr int kSetModageMin = -1000;
constexpr int kSetModageMax = 1000;
constexpr int kSetAgeYearsMin = 1;
constexpr int kSetAgeYearsMax = 500;
constexpr int kSetHeightMin = 1;
constexpr int kSetHeightMax = 500;
constexpr int kSetWeightMin = 1;
constexpr int kSetWeightMax = 5000;
constexpr int kSetZoneMin = 0;
constexpr int kSetZoneMax = 100000;
constexpr int kSetRoomMin = 0;
constexpr int kSetRoomMax = 99999999;
constexpr int kSetRaceMin = 0;
constexpr int kSetRaceMax = E_RACES_MAX;
constexpr int kSetRuneMin = 0;
constexpr int kSetRuneMax =
	static_cast<int>(std::numeric_limits<ush_int>::max());
constexpr float kSetNumatksMin = 0.0f;
constexpr float kSetNumatksMax = 20.0f;

[[nodiscard]] bool set_reject_range(char_data* ch, int v, int lo, int hi) {
	if(v >= lo && v <= hi) {
		return false;
	}
	const std::string msg = "Valore fuori range (" + format_thousands(lo) + " - " +
		format_thousands(hi) + ").\n\r";
	send_to_char(msg.c_str(), ch);
	return true;
}

[[nodiscard]] bool set_reject_range_f(char_data* ch, float v, float lo,
		float hi) {
	if(v >= lo && v <= hi) {
		return false;
	}
	const std::string msg = "Valore fuori range (" + format_decimal2(lo) + " - " +
		format_decimal2(hi) + ").\n\r";
	send_to_char(msg.c_str(), ch);
	return true;
}

enum class SetIntOp { Show, Replace, Add, Sub };
enum class SetPointsAfter { None, Hit, Mana, Move };

[[nodiscard]] bool parse_set_int_op(const std::string& value, SetIntOp& op,
		int& n) {
	if(value.empty()) {
		op = SetIntOp::Show;
		n = 0;
		return true;
	}
	std::string_view rest(value);
	while(!rest.empty() && std::isspace(static_cast<unsigned char>(rest.front()))) {
		rest.remove_prefix(1);
	}
	if(rest.empty()) {
		return false;
	}
	if(rest.front() == '+') {
		op = SetIntOp::Add;
		rest.remove_prefix(1);
	} else if(rest.front() == '-') {
		op = SetIntOp::Sub;
		rest.remove_prefix(1);
	} else {
		op = SetIntOp::Replace;
	}
	while(!rest.empty() && std::isspace(static_cast<unsigned char>(rest.front()))) {
		rest.remove_prefix(1);
	}
	if(rest.empty()) {
		return false;
	}
	if(!parse_int1(std::string(rest), n)) {
		return false;
	}
	/* Delta e replace: niente valori negativi digitati ( -n = sottrai ). */
	if(n < 0) {
		return false;
	}
	return true;
}

void apply_set_points_after(char_data* mob, SetPointsAfter after) {
	switch(after) {
	case SetPointsAfter::Hit:
		alter_hit(mob, 0);
		break;
	case SetPointsAfter::Mana:
		alter_mana(mob, 0);
		break;
	case SetPointsAfter::Move:
		alter_move(mob, 0);
		break;
	case SetPointsAfter::None:
		break;
	}
}

void send_set_value_status(char_data* ch, const char* field, char_data* mob,
		const std::string& value_text, const char* args_hint);

/* hit/mana/move (+ max/gain): n | +n | -n */
template <typename T>
void handle_set_int_field(char_data* ch, char_data* mob, const char* field,
		const std::string& value, T& target, int lo, int hi,
		SetPointsAfter after = SetPointsAfter::None) {
	SetIntOp op = SetIntOp::Show;
	int n = 0;
	if(!parse_set_int_op(value, op, n)) {
		set_fmt(ch, boost::format(
				"Sintassi: @ %s <nome> [<n>|+<n>|-<n>]\n\r"
				"Help: @ %s\n\r")
			% field % field);
		return;
	}
	const int old_val = static_cast<int>(target);
	if(op == SetIntOp::Show) {
		send_set_value_status(ch, field, mob,
			"$c0011" + format_thousands(old_val) + "$c0007",
			"[n|+n|-n]");
		return;
	}

	int new_val = old_val;
	const char* op_label = "impostato";
	if(op == SetIntOp::Replace) {
		new_val = n;
		op_label = "impostato";
	} else if(op == SetIntOp::Add) {
		new_val = old_val + n;
		op_label = "aggiunto";
	} else {
		new_val = old_val - n;
		op_label = "sottratto";
	}

	if(set_reject_range(ch, new_val, lo, hi)) {
		return;
	}

	target = static_cast<T>(new_val);
	apply_set_points_after(mob, after);

	std::ostringstream os;
	os << "$c0013" << field << "$c0007 di $c0015" << GET_NAME(mob) << "$c0007\n\r\n\r"
	   << "$c0013Operazione$c0007: $c0010" << op_label << "$c0007\n\r";
	if(op == SetIntOp::Add) {
		os << "$c0013Delta$c0007:     $c0014+" << format_thousands(n) << "$c0007\n\r";
	} else if(op == SetIntOp::Sub) {
		os << "$c0013Delta$c0007:     $c0014-" << format_thousands(n) << "$c0007\n\r";
	}
	os << "$c0013Prima$c0007:     $c0011" << format_thousands(old_val) << "$c0007\n\r"
	   << "$c0013Valore$c0007:    $c0011" << format_thousands(static_cast<int>(target)) << "$c0007\n\r";
	send_to_char(os.str().c_str(), ch);
	set_mudlog(ch, field, mob, value);
}

/* Blocco stato uniforme: titolo, valore, hint, spazi. */
void send_set_value_status(char_data* ch, const char* field, char_data* mob,
		const std::string& value_text, const char* args_hint) {
	std::ostringstream os;
	os << "$c0013" << field << "$c0007 di $c0015" << GET_NAME(mob) << "$c0007\n\r\n\r"
	   << "$c0013Valore$c0007: " << value_text << "\n\r\n\r"
	   << "Per impostare: @ " << field << " <nome>";
	if(args_hint != nullptr && args_hint[0] != '\0') {
		os << " $c0014" << args_hint << "$c0007";
	}
	os << "\n\r"
	   << "Help campo: @ " << field << "\n\r";
	send_to_char(os.str().c_str(), ch);
}

enum class SetBitOp { Show, Replace, Add, Remove };

[[nodiscard]] bool parse_set_bit_op(const std::string& value, SetBitOp& op,
		unsigned long& bits, bool hex_nums = false) {
	if(value.empty()) {
		op = SetBitOp::Show;
		bits = 0;
		return true;
	}
	std::string_view rest(value);
	while(!rest.empty() && std::isspace(static_cast<unsigned char>(rest.front()))) {
		rest.remove_prefix(1);
	}
	if(rest.empty()) {
		return false;
	}
	if(rest.front() == '+') {
		op = SetBitOp::Add;
		rest.remove_prefix(1);
	} else if(rest.front() == '-') {
		op = SetBitOp::Remove;
		rest.remove_prefix(1);
	} else {
		op = SetBitOp::Replace;
	}
	while(!rest.empty() && std::isspace(static_cast<unsigned char>(rest.front()))) {
		rest.remove_prefix(1);
	}
	if(rest.empty()) {
		return false;
	}
	const std::string num(rest);
	if(hex_nums) {
		unsigned int hv = 0;
		if(!parse_hex1(num, hv)) {
			return false;
		}
		bits = hv;
		return true;
	}
	return parse_ulong1(num, bits);
}

/* Nomi dei bit in una maschera, per output leggibile. */
std::string format_aff_bit_names(unsigned long mask, const char* const* names) {
	if(mask == 0) {
		return "(nessuno)";
	}
	std::ostringstream os;
	unsigned long bit = 1;
	bool first = true;
	unsigned long matched = 0;
	for(int i = 0; names[i] != nullptr && names[i][0] != '\n'; ++i) {
		if((mask & bit) != 0) {
			if(!first) {
				os << ", ";
			}
			first = false;
			os << names[i];
			matched |= bit;
		}
		bit <<= 1;
		if(bit == 0) {
			break;
		}
	}
	const unsigned long unknown = mask & ~matched;
	if(unknown != 0) {
		if(!first) {
			os << ", ";
		}
		os << "?" << unknown;
	}
	return os.str();
}

void append_aff_active_bits(std::ostringstream& os, unsigned long bits,
		const char* const* names, bool as_hex = false) {
	os << "$c0013Bit attivi$c0007:\n\r";
	if(bits == 0) {
		os << "  (nessuno)\n\r";
		return;
	}
	unsigned long bit = 1;
	bool any = false;
	unsigned long matched = 0;
	for(int i = 0; names[i] != nullptr && names[i][0] != '\n'; ++i) {
		if((bits & bit) != 0) {
			any = true;
			matched |= bit;
			if(as_hex) {
				os << (boost::format("  $c0014%6lXh$c0007  %s\n\r") % bit % names[i])
						  .str();
			} else {
				os << (boost::format("  $c0014%10lu$c0007  %s\n\r") % bit % names[i])
						  .str();
			}
		}
		bit <<= 1;
		if(bit == 0) {
			break;
		}
	}
	const unsigned long unknown = bits & ~matched;
	if(unknown != 0) {
		any = true;
		if(as_hex) {
			os << (boost::format("  $c0014%6lXh$c0007  (sconosciuti)\n\r") % unknown)
					  .str();
		} else {
			os << (boost::format("  $c0014%10lu$c0007  (sconosciuti)\n\r") % unknown)
					  .str();
		}
	}
	if(!any) {
		os << "  (nessuno)\n\r";
	}
}

void send_set_affect_status(char_data* ch, char_data* mob, const char* field,
		unsigned long bits, const char* const* names, bool as_hex = false) {
	std::ostringstream os;
	os << "$c0013" << field << "$c0007 di $c0015" << GET_NAME(mob) << "$c0007\n\r\n\r";
	if(as_hex) {
		os << "$c0013Valore$c0007: $c0011" << (boost::format("%04lXh") % bits).str()
		   << "$c0007\n\r\n\r";
	} else {
		os << "$c0013Valore$c0007: $c0011" << bits << "$c0007\n\r\n\r";
	}
	append_aff_active_bits(os, bits, names, as_hex);
	os << "\n\rPer impostare:\n\r"
	   << "  @ " << field << " <nome> $c0014<"
	   << (as_hex ? "hex" : "n") << ">$c0007      sostituisce\n\r"
	   << "  @ " << field << " <nome> $c0014+<"
	   << (as_hex ? "hex" : "n") << ">$c0007     aggiunge bit\n\r"
	   << "  @ " << field << " <nome> $c0014-<"
	   << (as_hex ? "hex" : "n") << ">$c0007     toglie bit\n\r"
	   << "Lista completa: @ " << field << "\n\r";
	send_to_char(os.str().c_str(), ch);
}

/* Esito operazione aff/class: stesso stile dei blocchi status. */
void send_set_affect_result(char_data* ch, char_data* mob, const char* field,
		const char* op_label, unsigned long touched, unsigned long now,
		const char* const* names, const char* note = nullptr,
		bool as_hex = false) {
	std::ostringstream os;
	os << "$c0013" << field << "$c0007 di $c0015" << GET_NAME(mob) << "$c0007\n\r\n\r"
	   << "$c0013Operazione$c0007: $c0010" << op_label << "$c0007\n\r"
	   << "$c0013Bit$c0007:        $c0014";
	if(as_hex) {
		os << (boost::format("%lXh") % touched).str();
	} else {
		os << touched;
	}
	os << "$c0007  " << format_aff_bit_names(touched, names) << "\n\r"
	   << "$c0013Valore$c0007:     $c0011";
	if(as_hex) {
		os << (boost::format("%04lXh") % now).str();
	} else {
		os << now;
	}
	os << "$c0007\n\r";
	if(note != nullptr && note[0] != '\0') {
		os << "$c0009" << note << "$c0007\n\r";
	}
	os << "\n\r";
	append_aff_active_bits(os, now, names, as_hex);
	send_to_char(os.str().c_str(), ch);
}

void handle_set_affect_bits(char_data* ch, char_data* mob, const char* field,
		unsigned long& target, const std::string& value,
		const char* const* names, bool hex_nums = false) {
	SetBitOp op = SetBitOp::Show;
	unsigned long bits = 0;
	if(!parse_set_bit_op(value, op, bits, hex_nums)) {
		set_fmt(ch, boost::format(
				"Sintassi: @ %s <nome> [<%s>|+<%s>|-<%s>]\n\r"
				"Help: @ %s\n\r")
			% field
			% (hex_nums ? "hex" : "n")
			% (hex_nums ? "hex" : "n")
			% (hex_nums ? "hex" : "n")
			% field);
		return;
	}
	if(op == SetBitOp::Show) {
		send_set_affect_status(ch, mob, field, target, names, hex_nums);
		return;
	}
	if(op == SetBitOp::Replace) {
		target = bits;
		send_set_affect_result(ch, mob, field, "impostato", bits, target, names,
			nullptr, hex_nums);
		set_mudlog(ch, field, mob, value);
		return;
	}
	if(op == SetBitOp::Add) {
		if(bits == 0) {
			send_set_affect_result(ch, mob, field, "nessuna modifica", 0, target,
				names, "Nessun bit da aggiungere (0).", hex_nums);
			return;
		}
		const unsigned long already = target & bits;
		if(already == bits) {
			send_set_affect_result(ch, mob, field, "nessuna modifica", bits, target,
				names, "Bit gia' presenti.", hex_nums);
			return;
		}
		const char* note = (already != 0)
			? "Alcuni bit erano gia' presenti."
			: nullptr;
		target |= bits;
		send_set_affect_result(ch, mob, field, "aggiunti", bits, target, names,
			note, hex_nums);
		set_mudlog(ch, field, mob, value);
		return;
	}
	/* Remove */
	if(bits == 0) {
		send_set_affect_result(ch, mob, field, "nessuna modifica", 0, target,
			names, "Nessun bit da togliere (0).", hex_nums);
		return;
	}
	const unsigned long present = target & bits;
	if(present == 0) {
		send_set_affect_result(ch, mob, field, "nessuna modifica", bits, target,
			names, "Bit non presenti.", hex_nums);
		return;
	}
	const char* note = (present != bits)
		? "Alcuni bit non erano presenti."
		: nullptr;
	target &= ~bits;
	send_set_affect_result(ch, mob, field, "rimossi", bits, target, names, note,
		hex_nums);
	set_mudlog(ch, field, mob, value);
}

void handle_set_class(char_data* ch, char_data* mob, const std::string& value) {
	unsigned long cls = static_cast<unsigned long>(
		static_cast<unsigned int>(mob->player.iClass));
	handle_set_affect_bits(ch, mob, "class", cls, value, pc_class_types, true);
	mob->player.iClass = static_cast<int>(cls);
}

[[nodiscard]] const char* set_race_name(int race) {
	if(race < 0 || race > kSetRaceMax) {
		return "(fuori range)";
	}
	if(RaceName[race] == nullptr || RaceName[race][0] == '\n') {
		return "(sconosciuta)";
	}
	return RaceName[race];
}

void handle_set_race(char_data* ch, char_data* mob, const std::string& value) {
	if(value.empty()) {
		const int race = static_cast<int>(GET_RACE(mob));
		std::ostringstream os;
		os << "$c0013race$c0007 di $c0015" << GET_NAME(mob) << "$c0007\n\r\n\r"
		   << "$c0013Valore$c0007: $c0011" << race << "$c0007  "
		   << set_race_name(race) << "\n\r\n\r"
		   << "Per impostare: @ race <nome> $c0014<n>$c0007\n\r"
		   << "Help campo: @ race\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}
	int parm = 0;
	if(!parse_int1(value, parm)) {
		send_to_char("Sintassi: @ race <nome> <n>\n\rHelp: @ race\n\r", ch);
		return;
	}
	if(set_reject_range(ch, parm, kSetRaceMin, kSetRaceMax)) {
		return;
	}
	/* NPC: togli i bit razza vecchia da base_* (SyncImmunities riapplica la nuova). */
	StripRaceImmunityBase(mob, GET_RACE(mob));
	GET_RACE(mob) = parm;
	ApplyRaceChange(mob);
	std::ostringstream os;
	os << "$c0013race$c0007 di $c0015" << GET_NAME(mob) << "$c0007\n\r\n\r"
	   << "$c0013Operazione$c0007: $c0010impostato$c0007\n\r"
	   << "$c0013Valore$c0007:     $c0011" << parm << "$c0007  "
	   << set_race_name(parm) << "\n\r";
	send_to_char(os.str().c_str(), ch);
	set_mudlog(ch, "race", mob, value);
}

std::string SetFieldExtraHelp(struct char_data* ch, std::string_view field) {
	auto range_i = [](int lo, int hi) {
		return "$c0013Range$c0007: " + format_thousands(lo) + " .. " + format_thousands(hi) +
			"\n\r(valori fuori range vengono rifiutati)\n\r";
	};
	auto range_f = [](float lo, float hi) {
		return "$c0013Range$c0007: " + format_decimal2(lo) + " .. " + format_decimal2(hi) +
			"\n\r(valori fuori range vengono rifiutati)\n\r";
	};

	if(field == "lev") {
		std::ostringstream os;
		os << "$c0013Dettaglio$c0007:\n\r"
		   << "  @ lev <nome>                    mostra i livelli\n\r"
		   << "  @ lev <nome> <liv> <n.classe>   imposta\n\r"
		   << "Non puoi impostare un livello >= al tuo.\n\r\n\r";
		AppendSetClassLegend(os);
		return os.str();
	}
	if(field == "align") {
		return range_i(kSetAlignMin, kSetAlignMax)
			+ "Senza valore mostra l'allineamento attuale.\n\r";
	}
	if(field == "exp") {
		return range_i(kSetExpMin, kSetExpMax);
	}
	if(field == "expadd") {
		return range_i(kSetExpAddMin, kSetExpAddMax);
	}
	if(field == "sex") {
		return range_i(kSetSexMin, kSetSexMax) + "0=neutro, 1=maschio, 2=femmina.\n\r";
	}
	if(field == "race") {
		std::ostringstream os;
		os << range_i(kSetRaceMin, kSetRaceMax)
		   << "$c0013Lista razze$c0007:\n\r";
		std::vector<std::pair<std::string, std::string>> rows;
		for(int i = kSetRaceMin; i <= kSetRaceMax; ++i) {
			if(RaceName[i] == nullptr || RaceName[i][0] == '\n') {
				break;
			}
			rows.emplace_back(std::to_string(i), RaceName[i]);
		}
		/* Colonne/id width adattivi (id a 3+ cifre quando >99). */
		AppendSetIdNameColumnsAuto(os, rows, 3);
		return os.str();
	}
	if(field == "class") {
		std::ostringstream os;
		os << "$c0013Operazioni$c0007: (valori in $c0014hex$c0007)\n\r"
		   << "  @ class <nome>           mostra stato\n\r"
		   << "  @ class <nome> <hex>     sostituisce (es. 6 = Mu+Cl)\n\r"
		   << "  @ class <nome> +<hex>    aggiunge bit (es. +4 = Warrior)\n\r"
		   << "  @ class <nome> -<hex>    toglie bit\n\r"
		   << "Se il bit e' gia' presente (+) o assente (-), avvisa.\n\r\n\r"
		   << "$c0013Lista bit$c0007:\n\r";
		AppendSetBitNameColumns(os, pc_class_types, true, 2, 5, 14);
		return os.str();
	}
	if(field == "hunger" || field == "thirst") {
		return range_i(kSetCondMin, kSetCondMax) + "-1 = immune.\n\r";
	}
	if(field == "age") {
		return range_i(kSetAgeYearsMin, kSetAgeYearsMax)
			+ "Sottrae N anni mud dalla birth.\n\r";
	}
	if(field == "modage") {
		return range_i(kSetModageMin, kSetModageMax);
	}
	if(field == "prac") {
		return range_i(kSetPracMin, kSetPracMax);
	}
	if(field == "height") {
		return range_i(kSetHeightMin, kSetHeightMax);
	}
	if(field == "weight") {
		return range_i(kSetWeightMin, kSetWeightMax);
	}
	if(field == "position") {
		return "0..9 (Dead .. Mounted). Senza valore mostra la posizione.\n\r";
	}
	if(field == "prince") {
		return "Senza valore mostra; . rimuove il titolo.\n\r";
	}
	if(field == "str" || field == "int" || field == "wis" || field == "dex"
			|| field == "con" || field == "chr") {
		return range_i(kSetStatMin, kSetStatMax);
	}
	if(field == "stadd") {
		return range_i(kSetStaddMin, kSetStaddMax);
	}
	if(field == "saves") {
		return "Sintassi: @ saves <nome> <indice 0-4> <valore>\n\r";
	}
	if(field == "hit" || field == "mhit" || field == "ghit"
			|| field == "mana" || field == "mmana" || field == "gmana"
			|| field == "move" || field == "mmove" || field == "gmove") {
		std::ostringstream os;
		if(field == "hit") {
			os << range_i(kSetHitMin, kSetPointsMax);
		} else if(field == "ghit" || field == "gmana" || field == "gmove") {
			os << range_i(kSetGainMin, kSetGainMax);
		} else {
			os << range_i(kSetPointsMin, kSetPointsMax);
		}
		os << "$c0013Operazioni$c0007:\n\r"
		   << "  @ " << field << " <nome> <n>     sostituisce\n\r"
		   << "  @ " << field << " <nome> +<n>    aggiunge\n\r"
		   << "  @ " << field << " <nome> -<n>    sottrae\n\r"
		   << "  (es. +50, -20)\n\r";
		return os.str();
	}
	if(field == "tohit" || field == "todam") {
		return range_i(kSetCombatMin, kSetCombatMax);
	}
	if(field == "spellpower") {
		return range_i(0, 127);
	}
	if(field == "ac") {
		return range_i(kSetAcMin, kSetAcMax);
	}
	if(field == "numatks") {
		return range_f(kSetNumatksMin, kSetNumatksMax);
	}
	if(field == "bank" || field == "gold" || field == "frammenti") {
		return range_i(kSetMoneyMin, kSetMoneyMax);
	}
	if(field == "rune") {
		return range_i(kSetRuneMin, kSetRuneMax);
	}
	if(field == "zone") {
		return range_i(kSetZoneMin, kSetZoneMax);
	}
	if(field == "start" || field == "startroom") {
		return range_i(kSetRoomMin, kSetRoomMax);
	}
	if(field == "skills" || field == "known" || field == "specskill") {
		return "Senza valore numerico: @ <campo> <nome> <id> mostra lo skill.\n\r"
			   "Con valore: @ <campo> <nome> <id> <n> lo imposta.\n\r";
	}
	if(field == "aff1" || field == "aff2") {
		const char* const* names =
			(field == "aff1") ? affected_bits_for(ch) : affected_bits2_for(ch);
		std::ostringstream os;
		os << "$c0013Operazioni$c0007:\n\r"
		   << "  @ " << field << " <nome>           mostra stato\n\r"
		   << "  @ " << field << " <nome> <n>       sostituisce (es. 7 = 1+2+4)\n\r"
		   << "  @ " << field << " <nome> +<n>      aggiunge bit (es. +4)\n\r"
		   << "  @ " << field << " <nome> -<n>      toglie bit (es. -4)\n\r"
		   << "Se il bit e' gia' presente (+) o assente (-), avvisa.\n\r\n\r"
		   << "$c0013Lista bit$c0007:\n\r";
		/* aff1 ha nomi lunghi: 2 col; aff2 pochi: 2 col comunque */
		AppendSetBitNameColumns(os, names, false, 2, 10, 18);
		return os.str();
	}
	if(field == "pkill" || field == "murder" || field == "stole"
			|| field == "nodelete" || field == "objedit" || field == "mobedit") {
		return "on|off|enable|disable. Senza valore mostra lo stato.\n\r"
			   "Solo su PC.\n\r";
	}
	if(field == "kill") {
		return "Globale: on = kill mode (peaceful/easy summon off).\n\r"
			   "Serve comunque un nome visibile (ignorato). Senza valore: stato.\n\r";
	}
	if(field == "remaffect") {
		return "Rimuove tutti gli affect dal target (nessun valore).\n\r";
	}
	if(field == "act" || field == "specflags") {
		return "Bitmask: nessun range hard; usa con attenzione.\n\r";
	}
	return {};
}

/* Parse on|off|enable|disable; value vuoto = solo mostra stato. */
[[nodiscard]] bool parse_set_on_off(const std::string& value, bool& out_on,
		bool& is_show) {
	if(value.empty()) {
		is_show = true;
		out_on = false;
		return true;
	}
	is_show = false;
	if(boost::iequals(value, "on") || boost::iequals(value, "enable")) {
		out_on = true;
		return true;
	}
	if(boost::iequals(value, "off") || boost::iequals(value, "disable")) {
		out_on = false;
		return true;
	}
	return false;
}

void handle_set_pc_flag(char_data* ch, char_data* mob, const std::string& value,
		const char* field, unsigned long bit, const char* flag_label) {
	if(!IS_PC(mob)) {
		set_fmt(ch, boost::format("%s non e' un giocatore.\n\r") % GET_NAME_DESC(mob));
		return;
	}
	bool on = false;
	bool show = false;
	if(!parse_set_on_off(value, on, show)) {
		set_fmt(ch, boost::format("Sintassi: @ %s <nome> on|off\n\r") % field);
		return;
	}
	if(show) {
		const std::string state =
			IS_SET(mob->player.user_flags, bit) ? "$c0010ON$c0007" : "$c0009OFF$c0007";
		send_set_value_status(ch, field, mob, state, "on|off");
		return;
	}
	if(on) {
		SET_BIT(mob->player.user_flags, bit);
		set_fmt(ch, boost::format("%s assegnato a %s.\n\r") % flag_label
			% GET_NAME(mob));
		set_mudlog(ch, field, mob, "on");
	} else {
		REMOVE_BIT(mob->player.user_flags, bit);
		set_fmt(ch, boost::format("%s rimosso da %s.\n\r") % flag_label
			% GET_NAME(mob));
		set_mudlog(ch, field, mob, "off");
	}
}

/* @ default: MAESTRO_DEI_CREATORI (59). Allowlist: level 58 only. */
[[nodiscard]] bool can_use_imm_set(char_data* ch) {
	if(ch == nullptr || IS_NPC(ch) || GET_NAME(ch) == nullptr) {
		return false;
	}
	const int lev = GetMaxLevel(ch);
	if(lev >= MAESTRO_DEI_CREATORI) {
		return true;
	}
	if(lev < MAESTRO_DEL_CREATO) {
		return false;
	}
	return boost::iequals(GET_NAME(ch), "Sirio")
		|| boost::iequals(GET_NAME(ch), "Hephaistos")
		|| boost::iequals(GET_NAME(ch), "Tethys");
}

} // namespace

ACTION_FUNC(do_set) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_set (act.wizard.cpp)");
		return;
	}
	if(!can_use_imm_set(ch)) {
		if(!IS_NPC(ch) && GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
			send_to_char("Pardon?\n\r", ch);
		}
		return;
	}

	SetParse parsed;
	if(!parse_set_line(arg, parsed)) {
		/* @ da solo -> help generale */
		send_set_help(ch);
		return;
	}

	const std::string& field = parsed.field;
	const std::string& value = parsed.value;

	/* @ <campo> -> help del campo; @ <campo> <nome> [valore] -> esegue
	 * (senza valore: mostra stato se il campo lo supporta). */
	if(FindSetHelpEntry(field) == nullptr) {
		set_fmt(ch, boost::format(
				"Campo '%s' sconosciuto. Digita @ per l'elenco.\n\r")
			% field);
		return;
	}
	if(parsed.name.empty()) {
		(void)send_set_field_help(ch, field);
		return;
	}

	struct char_data* mob = get_char_vis(ch, parsed.name.c_str());
	if(!mob) {
		send_to_char("Nessuno con quel nome qui.\n\r", ch);
		return;
	}
	int parm = 0;
	float fparm = 0.0f;

	if(field == "lev") {
		handle_set_lev(ch, mob, value);
		return;
	}
	if(field == "skills") {
		handle_set_skill(ch, mob, value, "skills", SkillField::Learned);
		return;
	}
	if(field == "known") {
		handle_set_skill(ch, mob, value, "known", SkillField::Flags);
		return;
	}
	if(field == "specskill") {
		handle_set_skill(ch, mob, value, "specskill", SkillField::Special);
		return;
	}
	if(field == "saves") {
		int idx = 0;
		int val2 = 0;
		if(parse_int2(value, idx, val2) && idx >= 0 && idx <= 4) {
			const long long before = static_cast<long long>(mob->specials.apply_saving_throw[idx]);
			mob->specials.apply_saving_throw[idx] = val2;
			const std::string label = "Tiro salvezza " + std::to_string(idx);
			send_set_change(ch, label.c_str(), mob, before,
				static_cast<long long>(mob->specials.apply_saving_throw[idx]));
			set_mudlog(ch, "saves", mob, value.c_str());
		} else {
			send_to_char("Sintassi: @ saves <nome> <indice 0-4> <valore>\n\r", ch);
		}
		return;
	}
	if(field == "kill") {
		/* on = kill mode (peaceful/easy summon off); off = ripristina. */
		bool on = false;
		bool show = false;
		if(!parse_set_on_off(value, on, show)) {
			send_to_char(
				"Sintassi: @ kill <nome> on|off\n\r"
				"(on = disattiva peaceful/easy summon)\n\r",
				ch);
			return;
		}
		if(show) {
			std::ostringstream os;
			os << "$c0013kill$c0007 (globale)\n\r\n\r"
			   << "$c0013Kill mode$c0007: "
			   << (PeacefulWorks ? "$c0009OFF$c0007" : "$c0010ON$c0007")
			   << "\n\r"
			   << "  PeacefulWorks: $c0011" << (PeacefulWorks ? "on" : "off")
			   << "$c0007\n\r"
			   << "  EasySummon:    $c0011" << (EasySummon ? "on" : "off")
			   << "$c0007\n\r\n\r"
			   << "Per impostare: @ kill <nome> $c0014on|off$c0007\n\r"
			   << "Help campo: @ kill\n\r";
			send_to_char(os.str().c_str(), ch);
			return;
		}
		if(on) {
			PeacefulWorks = false;
			EasySummon = false;
			mudlog(LOG_PLAYERS, "Peaceful rooms and Easy Summon disabled by %s",
				GET_NAME(ch));
			send_to_char("Stanze peaceful e summon facili disattivati.\n\r", ch);
		} else {
			PeacefulWorks = true;
			EasySummon = true;
			mudlog(LOG_PLAYERS, "Peaceful rooms and Easy Summon enabled by %s",
				GET_NAME(ch));
			send_to_char("Stanze peaceful e summon facili attivati.\n\r", ch);
		}
		return;
	}

	if(field == "align") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetAlignMin, kSetAlignMax)) {
				const long long before = static_cast<long long>(GET_ALIGNMENT(mob));
				/* Wiz: raw, senza soft clamp di classe. */
				set_alignment_raw(mob, parm);
				send_set_change(ch, "Allineamento", mob, before, static_cast<long long>(GET_ALIGNMENT(mob)));
				set_mudlog(ch, "align", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "align", mob,
				"$c0011" + format_thousands(GET_ALIGNMENT(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "class") {
		handle_set_class(ch, mob, value);
	}
	else if(field == "exp") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetExpMin, kSetExpMax)) {
				const long long before = static_cast<long long>(GET_EXP(mob));
				GET_EXP(mob) = parm;
				send_set_change(ch, "Esperienza", mob, before, static_cast<long long>(GET_EXP(mob)));
				set_mudlog(ch, "exp", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "exp", mob,
				"$c0011" + format_thousands(GET_EXP(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "expadd") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetExpAddMin, kSetExpAddMax)) {
				const long long before = static_cast<long long>(GET_EXP(mob));
				GET_EXP(mob) += parm;
				send_set_change(ch, "Esperienza", mob, before, static_cast<long long>(GET_EXP(mob)));
				set_mudlog(ch, "expadd", mob, value.c_str());
			}
		} else {
			send_to_char("Valore numerico non valido.\n\r", ch);
		}
	}
	else if(field == "specflags") {
		if(parse_int1(value, parm)) {
			const long long before = static_cast<long long>(GET_SPECFLAGS(mob));
			GET_SPECFLAGS(mob) = parm;
			send_set_change_flags(ch, "Flag speciali", mob, before, static_cast<long long>(GET_SPECFLAGS(mob)));
			set_mudlog(ch, "specflags", mob, value.c_str());
		} else {
			send_to_char("Valore numerico non valido.\n\r", ch);
		}
	}
	else if(field == "zone") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetZoneMin, kSetZoneMax)) {
				const long long before = static_cast<long long>(GET_ZONE(mob));
				GET_ZONE(mob) = parm;
				send_set_change_flags(ch, "Zona di accesso", mob, before, static_cast<long long>(GET_ZONE(mob)));
				set_mudlog(ch, "zone", mob, value.c_str());
			}
		} else {
			send_to_char("Valore numerico non valido.\n\r", ch);
		}
	}
	else if(field == "pkill") {
		handle_set_pc_flag(ch, mob, value, "pkill", RACE_WAR, "PKILL");
	}
	else if(field == "aff1") {
		handle_set_affect_bits(ch, mob, "aff1", mob->specials.affected_by,
			value, affected_bits_for(ch));
	}
	else if(field == "aff2") {
		handle_set_affect_bits(ch, mob, "aff2", mob->specials.affected_by2,
			value, affected_bits2_for(ch));
	}
	else if(field == "act") {
		if(parse_int1(value, parm)) {
			const long long before = static_cast<long long>(mob->specials.act);
			mob->specials.act = parm;
			send_set_change_flags(ch, "Flag act", mob, before, static_cast<long long>(mob->specials.act));
			set_mudlog(ch, "act", mob, value.c_str());
		} else {
			send_to_char("Valore numerico non valido.\n\r", ch);
		}
	}
	else if(field == "numatks") {
		if(parse_float1(value, fparm)) {
			if(!set_reject_range_f(ch, fparm, kSetNumatksMin, kSetNumatksMax)) {
				const std::string before = format_decimal2(mob->mult_att);
				mob->mult_att = fparm;
				send_set_change_text(ch, "Numero attacchi", mob, before, format_decimal2(mob->mult_att));
				set_mudlog(ch, "numatks", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "numatks", mob,
				"$c0011" + format_decimal2(mob->mult_att) + "$c0007",
				"[<f>]");
		}
	}
	else if(field == "remaffect") {
		while(affected_type* af = mob->affected) {
			mob->affected = af->next;
			affect_modify(mob, af->location, af->modifier, af->bitvector, FALSE);
			free(af);
		}
		mob->specials.affected_by = 0;
		mob->specials.affected_by2 = 0;
		affect_total(mob);
		SyncInnateAffects(mob);
		send_to_char("Tutti gli affect sono stati rimossi dal personaggio!\n\r", ch);
		set_mudlog(ch, "remaffect", mob);
	}
	else if(field == "sex") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetSexMin, kSetSexMax)) {
				const long long before = static_cast<long long>(GET_SEX(mob));
				GET_SEX(mob) = parm;
				send_set_change_flags(ch, "Sesso", mob, before, static_cast<long long>(GET_SEX(mob)));
				set_mudlog(ch, "sex", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "sex", mob,
				(boost::format("$c0011%d$c0007") % static_cast<int>(GET_SEX(mob)))
					.str(),
				"<n>");
		}
	}
	else if(field == "race") {
		handle_set_race(ch, mob, value);
	}
	else if(field == "hunger") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetCondMin, kSetCondMax)) {
				const long long before = static_cast<long long>(GET_COND(mob, FULL));
				GET_COND(mob, FULL) = parm;
				send_set_change(ch, "Fame", mob, before, static_cast<long long>(GET_COND(mob, FULL)));
				set_mudlog(ch, "hunger", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "hunger", mob,
				"$c0011" + format_thousands(static_cast<int>(GET_COND(mob, FULL))) + "$c0007",
				"<n>");
		}
	}
	else if(field == "thirst") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetCondMin, kSetCondMax)) {
				const long long before = static_cast<long long>(GET_COND(mob, THIRST));
				GET_COND(mob, THIRST) = parm;
				send_set_change(ch, "Sete", mob, before, static_cast<long long>(GET_COND(mob, THIRST)));
				set_mudlog(ch, "thirst", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "thirst", mob,
				"$c0011" + format_thousands(static_cast<int>(GET_COND(mob, THIRST))) + "$c0007",
				"<n>");
		}
	}
	else if(field == "hit") {
		handle_set_int_field(ch, mob, "hit", value, GET_HIT(mob),
			kSetHitMin, kSetPointsMax, SetPointsAfter::Hit);
	}
	else if(field == "mhit") {
		handle_set_int_field(ch, mob, "mhit", value, mob->points.max_hit,
			kSetPointsMin, kSetPointsMax);
	}
	else if(field == "ghit") {
		handle_set_int_field(ch, mob, "ghit", value, mob->points.hit_gain,
			kSetGainMin, kSetGainMax);
	}
	else if(field == "tohit") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetCombatMin, kSetCombatMax)) {
				const long long before = static_cast<long long>(GET_HITROLL(mob));
				GET_HITROLL(mob) = parm;
				send_set_change(ch, "Hitroll", mob, before, static_cast<long long>(GET_HITROLL(mob)));
				set_mudlog(ch, "tohit", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "tohit", mob,
				"$c0011" + format_thousands(GET_HITROLL(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "todam") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetCombatMin, kSetCombatMax)) {
				const long long before = static_cast<long long>(GET_DAMROLL(mob));
				GET_DAMROLL(mob) = parm;
				send_set_change(ch, "Damroll", mob, before, static_cast<long long>(GET_DAMROLL(mob)));
				set_mudlog(ch, "todam", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "todam", mob,
				"$c0011" + format_thousands(GET_DAMROLL(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "spellpower") {
		/* Base SP da proto (non il canale eq GET_EQ_SPELLPOWER). */
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, 0, 127)) {
				const long long before = static_cast<long long>(GET_BASE_SPELLPOWER(mob));
				GET_BASE_SPELLPOWER(mob) = static_cast<sbyte>(parm);
				send_set_change(ch, "Spellpower base", mob, before, static_cast<long long>(GET_BASE_SPELLPOWER(mob)));
				set_mudlog(ch, "spellpower", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "spellpower", mob,
				"$c0011" + format_thousands(static_cast<int>(GET_BASE_SPELLPOWER(mob))) +
					"$c0007 (totale $c0011" + format_thousands(SpellpowerTotal(mob)) + "$c0007)",
				"<n>");
		}
	}
	else if(field == "ac") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetAcMin, kSetAcMax)) {
				const long long before = static_cast<long long>(GET_AC(mob));
				GET_AC(mob) = parm;
				send_set_change(ch, "AC", mob, before, static_cast<long long>(GET_AC(mob)));
				set_mudlog(ch, "ac", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "ac", mob,
				"$c0011" + format_thousands(GET_AC(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "bank") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetMoneyMin, kSetMoneyMax)) {
				const long long before = static_cast<long long>(GET_BANK(mob));
				GET_BANK(mob) = parm;
				send_set_change(ch, "Banca", mob, before, static_cast<long long>(GET_BANK(mob)));
				set_mudlog(ch, "bank", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "bank", mob,
				"$c0011" + format_thousands(GET_BANK(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "gold") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetMoneyMin, kSetMoneyMax)) {
				const long long before = static_cast<long long>(GET_GOLD(mob));
				GET_GOLD(mob) = parm;
				send_set_change(ch, "Oro", mob, before, static_cast<long long>(GET_GOLD(mob)));
				set_mudlog(ch, "gold", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "gold", mob,
				"$c0011" + format_thousands(GET_GOLD(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "rune") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetRuneMin, kSetRuneMax)) {
				const long long before = static_cast<long long>(GET_RUNEDEI(mob));
				GET_RUNEDEI(mob) = static_cast<ush_int>(parm);
				send_set_change(ch, "Rune degli Dei", mob, before, static_cast<long long>(GET_RUNEDEI(mob)));
				set_mudlog(ch, "rune", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "rune", mob,
				"$c0011" + format_thousands(static_cast<int>(GET_RUNEDEI(mob))) + "$c0007",
				"<n>");
		}
	}
	else if(field == "frammenti") {
		if(!IS_PC(mob)) {
			send_to_char("I frammenti di runa sono solo per i PG.\n\r", ch);
		} else if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetMoneyMin, kSetMoneyMax)) {
				const long long before = static_cast<long long>(procarea_rune_fragments_get(mob));
				procarea_rune_fragments_set(mob, parm);
				send_set_change(ch, "Frammenti di runa", mob, before,
					static_cast<long long>(procarea_rune_fragments_get(mob)));
				set_mudlog(ch, "frammenti", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "frammenti", mob,
				"$c0011" + format_thousands(procarea_rune_fragments_get(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "prac") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetPracMin, kSetPracMax)) {
				const long long before = static_cast<long long>(mob->specials.spells_to_learn);
				mob->specials.spells_to_learn = parm;
				send_set_change(ch, "Pratiche", mob, before, static_cast<long long>(mob->specials.spells_to_learn));
				set_mudlog(ch, "prac", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "prac", mob,
				"$c0011" + format_thousands(mob->specials.spells_to_learn) + "$c0007",
				"<n>");
		}
	}
	else if(field == "age") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetAgeYearsMin, kSetAgeYearsMax)) {
				mob->player.time.birth -= SECS_PER_MUD_YEAR * parm;
				send_to_char("Eta' modificata.\n\r", ch);
				set_mudlog(ch, "age", mob, value.c_str());
			}
		} else {
			send_to_char("Usa stat per vedere l'eta'.\r\n", ch);
		}
	}
	else if(field == "modage") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetModageMin, kSetModageMax)) {
				const long long before = static_cast<long long>(mob->AgeModifier);
				mob->AgeModifier = parm;
				send_set_change(ch, "Modificatore eta'", mob, before, static_cast<long long>(mob->AgeModifier));
				set_mudlog(ch, "modage", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "modage", mob,
				"$c0011" + format_thousands(static_cast<int>(mob->AgeModifier)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "str") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetStatMin, kSetStatMax)) {
				const long long before = static_cast<long long>(mob->abilities.str);
				mob->abilities.str = parm;
				mob->tmpabilities.str = parm;
				send_set_change(ch, "Forza", mob, before, static_cast<long long>(mob->abilities.str));
				set_mudlog(ch, "str", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "str", mob,
				"$c0011" + format_thousands(static_cast<int>(mob->abilities.str)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "stadd") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetStaddMin, kSetStaddMax)) {
				const long long before = static_cast<long long>(mob->abilities.str_add);
				mob->abilities.str_add = parm;
				mob->tmpabilities.str_add = parm;
				send_set_change(ch, "Forza aggiuntiva", mob, before, static_cast<long long>(mob->abilities.str_add));
				set_mudlog(ch, "stadd", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "stadd", mob,
				"$c0011" + format_thousands(static_cast<int>(mob->abilities.str_add)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "int") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetStatMin, kSetStatMax)) {
				const long long before = static_cast<long long>(mob->abilities.intel);
				mob->abilities.intel = parm;
				mob->tmpabilities.intel = parm;
				send_set_change(ch, "Intelligenza", mob, before, static_cast<long long>(mob->abilities.intel));
				set_mudlog(ch, "int", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "int", mob,
				"$c0011" + format_thousands(static_cast<int>(mob->abilities.intel)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "wis") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetStatMin, kSetStatMax)) {
				const long long before = static_cast<long long>(mob->abilities.wis);
				mob->abilities.wis = parm;
				mob->tmpabilities.wis = parm;
				send_set_change(ch, "Saggezza", mob, before, static_cast<long long>(mob->abilities.wis));
				set_mudlog(ch, "wis", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "wis", mob,
				"$c0011" + format_thousands(static_cast<int>(mob->abilities.wis)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "dex") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetStatMin, kSetStatMax)) {
				const long long before = static_cast<long long>(mob->abilities.dex);
				mob->abilities.dex = parm;
				mob->tmpabilities.dex = parm;
				send_set_change(ch, "Destrezza", mob, before, static_cast<long long>(mob->abilities.dex));
				set_mudlog(ch, "dex", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "dex", mob,
				"$c0011" + format_thousands(static_cast<int>(mob->abilities.dex)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "con") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetStatMin, kSetStatMax)) {
				const long long before = static_cast<long long>(mob->abilities.con);
				mob->abilities.con = parm;
				mob->tmpabilities.con = parm;
				send_set_change(ch, "Costituzione", mob, before, static_cast<long long>(mob->abilities.con));
				set_mudlog(ch, "con", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "con", mob,
				"$c0011" + format_thousands(static_cast<int>(mob->abilities.con)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "chr") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetStatMin, kSetStatMax)) {
				const long long before = static_cast<long long>(mob->abilities.chr);
				mob->abilities.chr = parm;
				mob->tmpabilities.chr = parm;
				send_set_change(ch, "Carisma", mob, before, static_cast<long long>(mob->abilities.chr));
				set_mudlog(ch, "chr", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "chr", mob,
				"$c0011" + format_thousands(static_cast<int>(mob->abilities.chr)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "nodelete") {
		handle_set_pc_flag(ch, mob, value, "nodelete", NO_DELETE, "NO_DELETE");
	}
	else if(field == "murder") {
		handle_set_pc_flag(ch, mob, value, "murder", MURDER_1, "MURDER");
	}
	else if(field == "objedit") {
		handle_set_pc_flag(ch, mob, value, "objedit", CAN_OBJ_EDIT, "OBJEDIT");
	}
	else if(field == "mobedit") {
		handle_set_pc_flag(ch, mob, value, "mobedit", CAN_MOB_EDIT, "MOBEDIT");
	}
	else if(field == "stole") {
		handle_set_pc_flag(ch, mob, value, "stole", STOLE_1, "STOLE");
	}
	else if(field == "prince") {
		if(value.empty()) {
			const char* title = HAS_PRINCE(mob) ? GET_PRINCE(mob) : "(nessuno)";
			send_set_value_status(ch, "prince", mob,
				(boost::format("$c0011%s$c0007") % title).str(),
				"[tit|.]");
		} else {
			const std::string before = HAS_PRINCE(mob) ? GET_PRINCE(mob) : "(nessuno)";
			if(HAS_PRINCE(mob)) {
				free(GET_PRINCE(mob));
				GET_PRINCE(mob) = nullptr;
			}
			if(value != ".") {
				GET_PRINCE(mob) = strdup(value.c_str());
				send_set_change_text(ch, "Titolo da principe", mob, before, value);
				set_mudlog(ch, "prince", mob, value.c_str());
			} else {
				send_set_change_text(ch, "Titolo da principe", mob, before, "(nessuno)");
				set_mudlog(ch, "prince", mob, ".");
			}
		}
	}
	else if(field == "mana") {
		handle_set_int_field(ch, mob, "mana", value, GET_MANA(mob),
			kSetPointsMin, kSetPointsMax, SetPointsAfter::Mana);
	}
	else if(field == "mmana") {
		handle_set_int_field(ch, mob, "mmana", value, mob->points.max_mana,
			kSetPointsMin, kSetPointsMax);
	}
	else if(field == "gmana") {
		handle_set_int_field(ch, mob, "gmana", value, mob->points.mana_gain,
			kSetGainMin, kSetGainMax);
	}
	else if(field == "start") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetRoomMin, kSetRoomMax)) {
				const long long before = static_cast<long long>(mob->specials.start_room);
				mob->specials.start_room = parm;
				send_set_change_flags(ch, "Stanza di rent", mob, before, static_cast<long long>(mob->specials.start_room));
				set_mudlog(ch, "start", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "start", mob,
				(boost::format("$c0011%d$c0007") % mob->specials.start_room).str(),
				"<n>");
		}
	}
	else if(field == "move") {
		handle_set_int_field(ch, mob, "move", value, GET_MOVE(mob),
			kSetPointsMin, kSetPointsMax, SetPointsAfter::Move);
	}
	else if(field == "mmove") {
		handle_set_int_field(ch, mob, "mmove", value, mob->points.max_move,
			kSetPointsMin, kSetPointsMax);
	}
	else if(field == "gmove") {
		handle_set_int_field(ch, mob, "gmove", value, mob->points.move_gain,
			kSetGainMin, kSetGainMax);
	}
	else if(field == "height") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetHeightMin, kSetHeightMax)) {
				const long long before = static_cast<long long>(GET_HEIGHT(mob));
				GET_HEIGHT(mob) = parm;
				send_set_change(ch, "Altezza", mob, before, static_cast<long long>(GET_HEIGHT(mob)));
				set_mudlog(ch, "height", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "height", mob,
				"$c0011" + format_thousands(GET_HEIGHT(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "weight") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetWeightMin, kSetWeightMax)) {
				const long long before = static_cast<long long>(GET_WEIGHT(mob));
				GET_WEIGHT(mob) = parm;
				send_set_change(ch, "Peso", mob, before, static_cast<long long>(GET_WEIGHT(mob)));
				set_mudlog(ch, "weight", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "weight", mob,
				"$c0011" + format_thousands(GET_WEIGHT(mob)) + "$c0007",
				"<n>");
		}
	}
	else if(field == "position") {
		if(parse_int1(value, parm)) {
			if(parm < 0 || parm > E_POSITIONS_MAX) {
				send_to_char(
					"Posizione non valida. Ecco l'elenco:\n\r\n\r"
					"  0 Dead\n\r"
					"  1 Mortally wounded\n\r"
					"  2 Incapacitated\n\r"
					"  3 Stunned\n\r"
					"  4 Sleeping\n\r"
					"  5 Resting\n\r"
					"  6 Sitting\n\r"
					"  7 Fighting\n\r"
					"  8 Standing\n\r"
					"  9 Mounted\n\r", ch);
			} else {
				const long long before = static_cast<long long>(GET_POS(mob));
				GET_POS(mob) = parm;
				send_set_change_flags(ch, "Posizione", mob, before, static_cast<long long>(GET_POS(mob)));
				set_mudlog(ch, "position", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "position", mob,
				(boost::format("$c0011%d$c0007") % GET_POS(mob)).str(),
				"<0-9>");
		}
	}
	else if(field == "startroom") {
		if(parse_int1(value, parm)) {
			if(!set_reject_range(ch, parm, kSetRoomMin, kSetRoomMax)) {
				const long long before = static_cast<long long>(mob->lStartRoom);
				mob->lStartRoom = parm;
				send_set_change_flags(ch, "Stanza iniziale", mob, before, static_cast<long long>(mob->lStartRoom));
				set_mudlog(ch, "startroom", mob, value.c_str());
			}
		} else if(!value.empty()) {
			send_to_char("Valore non valido: scrivi un numero (es. 1.500.000 o 1,50).\n\r", ch);
		} else {
			send_set_value_status(ch, "startroom", mob,
				(boost::format("$c0011%ld$c0007") % mob->lStartRoom).str(),
				"<n>");
		}
	}
	else {
		send_to_char("Che cosa vuoi assegnare?\n\r", ch);
	}
}

ACTION_FUNC(do_shutdow) {
    send_to_char("Sintassi (senza abbreviazioni): <shutdown> o <shutdown> <reboot/crash>\n\r", ch);
}

ACTION_FUNC(do_shutdown) {
	char buf[100], tmp[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}
	/*GGNOTE Controllo della password per i livelli inferiori.*/
	one_argument(arg, tmp);

	if(GetMaxLevel(ch) < CREATORE) {
		char szPass[20];
		FILE* pF = fopen("shutpass", "r");
		if(pF != NULL) {
			fscanf(pF, "%19s\n", szPass);
			if(*tmp && !strcmp(szPass, tmp)) {
				int nCount = 0;
				struct descriptor_data* pDesc;

				for(pDesc = descriptor_list; pDesc; pDesc = pDesc->next)
					if(pDesc->connected == CON_PLYNG) {
						nCount++;
					}
				if(nCount <= 1) {
					sprintf(buf, "Shutdown by %s.\n\r", GET_NAME(ch));
					send_to_all(buf);
					mudlog(LOG_PLAYERS, "Shutdown by %s.\n\r", GET_NAME(ch));
					mudshutdown = 1;
				}
			}
			fclose(pF);
		}
	}
	else {
		if(!*tmp) {
			sprintf(buf, "Shutdown by %s.\n\r", GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Shutdown by %s.\n\r", GET_NAME(ch));
			mudshutdown = 1;
		}
		else if(!str_cmp(tmp, "reboot")) {
			sprintf(buf, "Reboot by %s.\n\r", GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Reboot by %s.\n\r", GET_NAME(ch));
			mudshutdown = rebootgame = 1;
		}
		else if(!str_cmp(tmp, "crash")) {
			sprintf(buf, "Crashed by %s.\n\r", GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Crashed by %s.\n\r", GET_NAME(ch));
			assert(false);
		}
		else {
			send_to_char("Butta giu' qualcuno della tua taglia!\n\r", ch);
		}
	}
}

ACTION_FUNC(do_snoop) {
	static char tmp[MAX_STRING_LENGTH];
	struct char_data* victim;

	if(!ch->desc) {
		return;
	}

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, tmp);

	if(!*tmp) {
		send_to_char("Snoop who?\n\r", ch);
		return;
	}

	if(!(victim = get_char_vis(ch, tmp))) {
		send_to_char("No such person around.\n\r", ch);
		return;
	}

	if(!victim->desc) {
		send_to_char("There's no link.. nothing to snoop.\n\r", ch);
		return;
	}
	if(victim == ch) {
		send_to_char("Ok, you just snoop yourself.\n\r", ch);
		if(ch->desc->snoop.snooping) {
			if(ch->desc->snoop.snooping->desc) {
				ch->desc->snoop.snooping->desc->snoop.snoop_by = 0;
			}
			else {
				mudlog(LOG_CHECK,
					   "caught %s snooping %s who didn't have a descriptor!",
					   ch->player.name, ch->desc->snoop.snooping->player.name);
				/* logically.. this person has returned from being a creature? */
			}
			ch->desc->snoop.snooping = 0;
		}
		return;
	}

	if(victim->desc->snoop.snoop_by) {
		send_to_char("Busy already. \n\r", ch);
		return;
	}

	if(GetMaxLevel(victim) >= GetMaxLevel(ch)) {
		send_to_char("You failed.\n\r", ch);
		return;
	}

	send_to_char("Ok. \n\r", ch);
	/*
	 *   if (number(1,100)>90)
	 *   {
	 *      send_to_char("Lo sguardo di un Dio e' su di te",victim);
	 *   }
	 */
	if(ch->desc->snoop.snooping)
		if(ch->desc->snoop.snooping->desc) {
			ch->desc->snoop.snooping->desc->snoop.snoop_by = 0;
		}

	ch->desc->snoop.snooping = victim;
	victim->desc->snoop.snoop_by = ch;
	return;
}

ACTION_FUNC(do_switch) {
	static char tmp[80];
	struct char_data* victim;

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, tmp);

	if(!*tmp) {
		send_to_char("Switch with who?\n\r", ch);
	}
	else {
		if(!(victim = get_char(tmp))) {
			send_to_char("They aren't here.\n\r", ch);
		}
		else {
			if(ch == victim) {
				send_to_char("He he he... We are jolly funny today, eh?\n\r",
							 ch);
				return;
			}

			if(!ch->desc || ch->desc->snoop.snoop_by
					|| ch->desc->snoop.snooping) {
				send_to_char(
					"Mixing snoop & switch is bad for your health.\n\r",
					ch);
				return;
			}

			if(victim->desc || !IS_NPC(victim)) {
				send_to_char(
					"You can't do that, the body is already in use!\n\r",
					ch);
			}
			else {
				if(GetMaxLevel(victim) > GetMaxLevel(ch) &&
						GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) {
					send_to_char(
						"That being is much more powerful than you!\n\r",
						ch);
					return;
				}

				send_to_char("Ok.\n\r", ch);

				ch->desc->character = victim;
				ch->desc->original = ch;

				victim->desc = ch->desc;
				ch->desc = 0;
			}
		}
	}
}

void force_return(struct char_data* ch, const char* arg, int cmd) {
	struct char_data* mob = NULL, *per = NULL;

	if(!IS_PC(ch)) {
		return;
	}

	mudlog(LOG_CHECK, "%s is being forced to return.", ch->player.name);

	if(!ch->desc) {
		mudlog(LOG_CHECK, "%s does not have a descriptor!!", ch->player.name);
		return;
	}

	if(!ch->desc->original) {
		mudlog(LOG_CHECK, "%s has lost the original descriptor!!",
			   ch->player.name);
		return;
	}
	else {
		send_to_char("Ritorni alla tua forma originale.\n\r", ch);

		mudlog(LOG_CHECK, "%s has still the descriptors.", ch->player.name);
		if(ch->desc->snoop.snoop_by) {
			/* force the snooper to stop */
			do_snoop(ch->desc->snoop.snoop_by,
					 GET_NAME(ch->desc->snoop.snoop_by), 0);
		}

		if(IS_SET(ch->specials.act, ACT_POLYSELF) && cmd) {
			mudlog(LOG_CHECK, "%s was a POLY.", ch->player.name);
			mob = ch;
			per = ch->desc->original;

			act("$n riprende la sua forma originale.", TRUE, mob, 0, per,
				TO_ROOM);

			char_from_room(per);
			char_to_room(per, mob->in_room);

			mudlog(LOG_CHECK, "Switching the stuff of %s .", ch->player.name);
			SwitchStuff(mob, per);
			SyncInnateAffects(per);
			/* SwitchStuff scarica l'eq in inventario: ri-indossa il simbolo. */
			clan_symbol_enforce_single(per);
		}

		ch->desc->character = ch->desc->original;
		ch->desc->original = 0;

		ch->desc->character->desc = ch->desc;
		ch->desc = 0;
		if(IS_SET(ch->specials.act, ACT_POLYSELF) && cmd) {
			extract_char(mob);
		}
	}
}

ACTION_FUNC(do_return) {
	struct char_data* mob = NULL, *per = NULL;

	mudlog(LOG_CHECK, "%s is being returned.", ch->player.name);

	if(!ch->desc) {
		mudlog(LOG_CHECK, "%s does not have a descriptor!!", ch->player.name);
		return;
	}

	if(!ch->desc->original) {
		mudlog(LOG_CHECK, "%s has lost the original descriptor!!",
			   ch->player.name);
		return;
	}
	else {
		if(GET_POS(ch) == POSITION_FIGHTING && GetMaxLevel(ch) < IMMORTALE) {
			send_to_char("Non mentre combatti!\n\r", ch);
			return;
		}

		if(cmd != -1)
		{
			send_to_char("Ritorni alla tua forma originale.\n\r", ch);
		}

		mudlog(LOG_CHECK, "%s has still the descriptors.", ch->player.name);
		if(ch->desc->snoop.snoop_by) {
			/* force the snooper to stop */
			do_snoop(ch->desc->snoop.snoop_by,
					 GET_NAME(ch->desc->snoop.snoop_by), 0);
		}

		if(IS_SET(ch->specials.act, ACT_POLYSELF) && cmd) {
			mudlog(LOG_CHECK, "%s was a POLY.", ch->player.name);

			mob = ch;
			per = ch->desc->original;

			if(cmd == -1)
			{
				cmd = CMD_RETURN;
			}
			else
			{
				act("$n riprende la sua forma originale.", TRUE, mob, NULL, per, TO_ROOM);
			}

			char_from_room(per);
			char_to_room(per, mob->in_room);

			mudlog(LOG_CHECK, "Switching the stuff of %s .", ch->player.name);
			SwitchStuff(mob, per);
			SyncInnateAffects(per);
			/* SwitchStuff scarica l'eq in inventario: ri-indossa il simbolo. */
			clan_symbol_enforce_single(per);

		}

		ch->desc->character = ch->desc->original;
		ch->desc->original = 0;

		ch->desc->character->desc = ch->desc;
		ch->desc = 0;
		if(IS_SET(ch->specials.act, ACT_POLYSELF) && cmd) {
			extract_char(mob);
		}
	}
}

ACTION_FUNC(do_force) {
	struct descriptor_data* i;
	struct char_data* vict;
	char buf[150];

	if(!IS_PC(ch) && cmd != 0) {
		return;
	}

	const auto [victimName, forceCmd] = chop_argument(arg, 99, 99);

	if(victimName.empty() || forceCmd.empty()) {
		send_to_char("Chi vuoi forzare ed a fare cosa ?\n\r", ch);
	}
	else if(str_cmp("all", victimName.c_str())) {
		if(!(vict = get_char_vis(ch, victimName.c_str()))) {
			send_to_char("Non c'e' nessuno con quel nome...\n\r", ch);
		}
		else {
			if((GetMaxLevel(ch) <= GetMaxLevel(vict)) && (!IS_NPC(vict))) {
				if(CAN_SEE(ch, vict)) {
					send_to_char("Oh no, non puoi!\n\r", ch);
				}
			}
			else {
				if(!IS_NPC(ch) && !IS_SET(ch->specials.act, PLR_STEALTH)) {
					safe_sprintf(buf, "$n ti ha obbligat$B a '%s'.", forceCmd.c_str());
				}
				send_to_char("Ok.\n\r", ch);
				command_interpreter(vict, forceCmd.c_str());
			}
		}
	}
	else {
		/* force all */
		for(i = descriptor_list; i; i = i->next) {
			if(i->character != ch && !i->connected) {
				vict = i->character;
				if((GetMaxLevel(ch) <= GetMaxLevel(vict)) && (!IS_NPC(vict))) {
					if(CAN_SEE(ch, vict)) {
						send_to_char("Oh no, non puoi!!\n\r", ch);
					}
				}
				else {
					if(!IS_NPC(ch) && !IS_SET(ch->specials.act, PLR_STEALTH)) {
						sprintf(buf, "$n ti ha obbligat$B a '%s'.", forceCmd.c_str());
						act(buf, FALSE, ch, 0, vict, TO_VICT);
					}
					command_interpreter(vict, forceCmd.c_str());
				}
			}
		}
		send_to_char("Ok.\n\r", ch);
	}
}
/*************************************************************************
 *  do_mload porta una creatura in vita.
 *************************************************************************/
ACTION_FUNC(do_mload) {
	struct char_data* mob;
	char num[MAX_INPUT_LENGTH];
	int number;

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, num);
	if(isdigit(*num)) {
		number = atoi(num);
	}
	else {
		number = -1;
	}

	if(number < 0) {
		for(number = 0; number < top_of_mobt; number++)
			if(isname(num, mob_index[number].name)) {
				break;
			}
		if(number >= top_of_mobt) {
			number = -1;
		}
	}
	else {
		number = real_mobile(number);
	}
	if(number < 0 || number >= top_of_mobt) {
		send_to_char("There is no such monster.\n\r", ch);
		return;
	}
	mob = read_mobile(number, REAL);
	char_to_room(mob, ch->in_room);

	act("$n makes a quaint, magical gesture with one hand.", TRUE, ch, 0, 0,
		TO_ROOM);
	act("$n has summoned $N from the ether!", FALSE, ch, 0, mob, TO_ROOM);
	act("You bring forth $N from the the cosmic ether.", FALSE, ch, 0, mob,
		TO_CHAR);
}

/****************************************************************************
 * do_oload crea un oggetto
 ****************************************************************************/
ACTION_FUNC(do_oload) {
	struct obj_data* obj;
	char num[100], buf[100];
	int number;

	if(IS_NPC(ch)) {
		return;
	}

	{
		char first[100];
		const char* rest = one_argument(arg, first);
#if USE_MYSQL
		if(!str_cmp(first, "db")) {
			char key[MAX_INPUT_LENGTH];
			only_argument(rest, key);
			const unsigned long long iid = object_instance_resolve_id(ch, key);
			if(iid == 0) {
				return;
			}
			obj = object_instance_materialize(iid);
			if(!obj) {
				send_to_char("Edit non trovato o base_vnum invalido.\n\r", ch);
				return;
			}
			obj_to_char(obj, ch);
			{
				const unsigned list_n = object_instance_active_list_num(iid);
				if(GetMaxLevel(ch) < IMMENSO) {
					sprintf(buf, "%s loaded edit list#%u", GET_NAME(ch),
							list_n);
					mudlog(LOG_PLAYERS, "%s", buf);
				}
				act("$n esegue un rituale magico.", TRUE, ch, 0, 0, TO_ROOM);
				act("$n ha creato $p!", TRUE, ch, obj, 0, TO_ROOM);
				act("Adesso hai $p.", FALSE, ch, obj, 0, TO_CHAR);
				sprintf(buf, "(edit lista #%u)\n\r", list_n);
				send_to_char(buf, ch);
			}
			return;
		}
#else
		(void)rest;
#endif
	}

	only_argument(arg, num);
	if(isdigit(*num)) {
		number = atoi(num);
	}
	else {
		number = -1;
	}

	if(number < 0) {
		for(number = 0; number < top_of_objt; number++)
			if(isname(num, obj_index[number].name)) {
				break;
			}
		if(number >= top_of_objt) {
			number = -1;
		}
	}
	else {
		number = real_object(number);
	}
	if(number < 0 || number >= top_of_objt) {
		send_to_char("There is no such object.\n\r", ch);
		return;
	}

	if(GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) {
		switch(obj_index[number].iVNum) {
		case 5021:
			send_to_char(
				"No.  No more bows!  And don't kill the worm either!\n\r",
				ch);
			return;
		case 5112:
			send_to_char(
				"No, no more Ruby rings!  And don't kill for it either!\n\r",
				ch);
			return;
		case 233:
		case 21150:
		case 30012:
		case 30013:
		case 30014:
		case 30015:
		case 30016:
		case 30017:
		case 30018:
			send_to_char("When monkeys fly out of Ripper\'s butt.\n\r", ch);
			return;
		case 24:
		case 25:
		case 26:
		case 27:
		case 28:
			send_to_char("Sorry, private items.\n\r", ch);
			return;
		case 1600:
			send_to_char("Oh no! Basta ebony kris. C'e il kris d'ebano "
						 "ora!\n\r", ch);
			return;
		case 5311:
			send_to_char("Oh no! Basta mercury's boots. Ci sono gli stivali di "
						 "Mercurio ora!\n\r", ch);
			return;
		case 13702:
			send_to_char("Oh no! Basta lion skin. C'e la pelle del Leone "
						 "ora!\n\r", ch);
			return;
		case 21113:
		case 21117:
		case 21120:
		case 21121:
		case 21122:
			send_to_char("You can't load this item, sorry.\n\r", ch);
			return;

		}
	}
	if(obj_index[number].iVNum >= 150 && obj_index[number].iVNum < 200
			&& !isname("Alar", GET_NAME(ch))
			&& !isname("Croneh", GET_NAME(ch))) { /*GGPATCH*/
		send_to_char("Mi dispiace, ma e' un oggetto riservato.\n\r", ch); // Gaia 2001
		return;
	}

	obj = read_object(number, REAL);
	obj_to_char(obj, ch);

	if(GetMaxLevel(ch) < IMMENSO) {
		sprintf(buf, "%s loaded %s", GET_NAME(ch), obj->name);
		mudlog(LOG_PLAYERS, buf);
	}

	act("$n esegue un rituale magico.", TRUE, ch, 0, 0, TO_ROOM);
	act("$n ha creato $p!", TRUE, ch, obj, 0, TO_ROOM);

	act("Adesso hai $p.", FALSE, ch, obj, 0, TO_CHAR);
}

void purge_one_room(int rnum, struct room_data* rp, int* range) {
	struct char_data* ch = nullptr;
	struct obj_data* obj = nullptr;

	if(rnum == 0 ||  /* purge the void?  I think not */
			rnum < range[0] || rnum > range[1]) {
		return;
	}

	/* chi e' in redit qui va chiuso prima di finire nel Void, dove il menu
	 * lavorerebbe sulla stanza 0. */
	EditorReleaseRoom(rp);
	while(rp->people) {
		ch = rp->people;
		send_to_char(
			"A god strikes the heavens making the ground around you erupt into a",
			ch);
		send_to_char(
			"fluid fountain boiling into the ether.  All that's left is the Void.",
			ch);
		char_from_room(ch);
		char_to_room(ch, 0); /* send character to the void */
		do_look(ch, "", 15);
		act("$n tumbles into the Void.", TRUE, ch, 0, 0, TO_ROOM);
	}

	while(rp->contents) {
		obj = rp->contents;
		obj_from_room(obj);
		obj_to_room(obj, 0); /* send item to the void */
	}

	completely_cleanout_room(rp); /* clear out the pointers */
#if HASH
	hash_remove(&room_db, rnum); /* remove it from the database */
#else
	room_remove(room_db, rnum);
#endif
	room_count--;

}

/* clean a room of all mobiles and objects */
ACTION_FUNC(do_purge) {
	struct char_data* vict, *next_v;
	struct obj_data* obj, *next_o;

	char name[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, name);

	if(*name) {  /* argument supplied. destroy single object or char */
		if(strcmp(name, "links")
				== 0&& GetMaxLevel(ch)>= MAESTRO_DEI_CREATORI) {

			struct descriptor_data* d;

			for(d = descriptor_list; d; d = d->next) {
				close_socket(d);
			}
			return;
		}
		if((vict = get_char_room_vis(ch, name))) {
			if((!IS_NPC(vict) || IS_SET(vict->specials.act, ACT_POLYSELF))
					&& (GetMaxLevel(ch) < MAESTRO_DEI_CREATORI)) {
				send_to_char("I'm sorry...  I can't let you do that.\n\r", ch);
				return;
			}

			act("$n disintegrates $N.", FALSE, ch, 0, vict, TO_NOTVICT);

			if(IS_NPC(vict)) {
				extract_char(vict);
			}
			else {
				if(vict->desc) {
					close_socket(vict->desc);
					vict->desc = 0;
					extract_char(vict);
				}
				else {
					extract_char(vict);
				}
			}
		}
		else if((obj = get_obj_in_list_vis(ch, name,
										   real_roomp(ch->in_room)->contents))) {
			act("$n destroys $p.", FALSE, ch, obj, 0, TO_ROOM);
			extract_obj(obj);
		}
		else {
			arg = one_argument(arg, name);
			if(0 == str_cmp("room", name)) {
				int range[2];
				int i;
				struct room_data* rp;
				if(GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) {
					send_to_char("I'm sorry, I can't let you do that.\n\r", ch);
					return;
				}
				arg = one_argument(arg, name);
				if(!isdigit(*name)) {
					send_to_char("purge room start [end]", ch);
					return;
				}
				range[0] = atoi(name);
				arg = one_argument(arg, name);
				if(isdigit(*name)) {
					range[1] = atoi(name);
				}
				else {
					range[1] = range[0];
				}

				if(range[0] == 0 || range[1] == 0) {
					send_to_char("usage: purge room start [end]\n\r", ch);
					return;
				}
#if HASH
				hash_iterate(&room_db, purge_one_room, range);
#else
				if(range[0] >= WORLD_SIZE || range[1] >= WORLD_SIZE) {
					send_to_char("only purging to WORLD_SIZE\n\r", ch);
					return;
				}
				for(i = range[0]; i <= range[1]; i++) {
					if((rp = real_roomp(i)) != 0) {
						purge_one_room(i, rp, range);
					}
				}
#endif
			}
			else {
				send_to_char("I don't see that here.\n\r", ch);
				return;
			}
		}

		send_to_char("Ok.\n\r", ch);
	}
	else {   /* no argument. clean out the room */
		if(GetMaxLevel(ch) < DIO) {
			return;
		}
		if(IS_NPC(ch)) {
			send_to_char("You would only kill yourself..\n\r", ch);
			return;
		}

		act(
			"$n gestures... You are surrounded by thousands of tiny scrubbing bubbles!",
			FALSE, ch, 0, 0, TO_ROOM);
		send_to_room("The world seems a little cleaner.\n\r", ch->in_room);

		for(vict = real_roomp(ch->in_room)->people; vict; vict = next_v) {
			next_v = vict->next_in_room;
			if(IS_NPC(vict) && (!IS_SET(vict->specials.act, ACT_POLYSELF))) {
				extract_char(vict);
			}
		}

		for(obj = real_roomp(ch->in_room)->contents; obj; obj = next_o) {
			next_o = obj->next_content;
			extract_obj(obj);
		}
	}
}

/* Give pointers to the five abilities */
/*Qui vengono rollate le abilita'... vediamo da dove si e' portato i flags*/
void roll_abilities(struct char_data* ch) {
	int i, j, k, temp;
#if defined(NEW_ROLL)
	char Rollata;
#endif
#if DEATH_FIX
	void save_exp_to_file(struct char_data *ch, int xp);
#endif
	float avg;
	ubyte table[MAX_STAT];
	ubyte rools[4];
	mudlog(LOG_PLAYERS, "Rolling %s .", GET_NAME(ch));
	/* Siccome  est un nuovo personaggio, imposto a 1 il dead file
	 * */
#if DEATH_FIX
	save_exp_to_file(ch, 1);
#endif
#if defined(NEW_ROLL)
	char newstats[7];
	Rollata = ch->desc->TipoRoll;
	if(Rollata == 'V' || Rollata == 'S') {
#endif
		for(i = 0; i < MAX_STAT; table[i++] = 0)
			;

		do {
			for(i = 0; i < MAX_STAT; i++) {

				for(j = 0; j < 4; j++) {
					rools[j] = number(1, 6);
				}

				temp = (unsigned int) rools[0] + (unsigned int) rools[1]
					   + (unsigned int) rools[2] + (unsigned int) rools[3]
					 - MIN((int) rools[0],
							 MIN((int) rools[1],
								 MIN((int) rools[2], (int) rools[3])));

				for(k = 0; k < MAX_STAT; k++)
					if(table[k] < temp) {
						SWITCH(temp, table[k]);
					}
			}
			for(j = 0, avg = 0; j < MAX_STAT; j++) {
				avg += table[j];
			}
			avg /= j;
		}
		while(avg < 9.0);
#if defined (NEW_ROLL)
	}
	if(Rollata == 'V' || Rollata == 'S') {
		if(Rollata == 'S') {
			/* Nel caso di rollata "simple"
			 * imposta le stringhe di priorita' predefinite */
			if(IS_CASTER(ch) && IS_FIGHTER(ch)) {
				sprintf(newstats, "wodsih");
			}
			else if(IS_THIEF(ch) && IS_FIGHTER(ch)) {
				sprintf(newstats, "dsoihw");
			}
			else if(IS_THIEF(ch)) {
				sprintf(newstats, "dhisow");
			}
			else if(IS_MONK(ch)) {
				sprintf(newstats, "sodhiw");
			}
			else if(IS_CASTER(ch)) {
				sprintf(newstats, "wiohds");
			}
			else if(IS_FIGHTER(ch)) {
				sprintf(newstats, "osdiwh");
			}
			else {
				sprintf(newstats, "osdiwh");
			}
			mudlog(LOG_CHECK, "%s ha rollato con metodo simple : %s",
				   GET_NAME(ch), newstats);
		}
		else {
			strncpy(newstats, ch->desc->stat, MAX_STAT);
		}

#endif
		for(i = 0; i < MAX_STAT; i++) {

#if defined(NEW_ROLL)
			switch(newstats[i])
#else
			switch(ch->desc->stat[i])
#endif
			{
			case 's':
				ch->abilities.str = table[i];
				break;
			case 'i':
				ch->abilities.intel = table[i];
				break;
			case 'd':
				ch->abilities.dex = table[i];
				break;
			case 'w':
				ch->abilities.wis = table[i];
				break;
			case 'o':
				ch->abilities.con = table[i];
				break;
			case 'h':
				ch->abilities.chr = table[i];
				break;
			default:
				break;
			}
		}

		if(ch->abilities.str <= 9) {
			ch->abilities.str = 9;
		}
		if(ch->abilities.intel == 0) {
			ch->abilities.intel = 9;
		}
		if(ch->abilities.dex == 0) {
			ch->abilities.dex = 9;
		}
		if(ch->abilities.wis == 0) {
			ch->abilities.wis = 9;
		}
		if(ch->abilities.con == 0) {
			ch->abilities.con = 9;
		}
		if(ch->abilities.chr == 0) {
			ch->abilities.chr = 9;
		}

		ch->abilities.str_add = 0;

		ch->abilities.str = ch->abilities.str - (18 - MaxStrForRace(ch));
		ch->abilities.intel = ch->abilities.intel
							 - (18 - MaxIntForRace(ch));
		ch->abilities.dex = ch->abilities.dex - (18 - MaxDexForRace(ch));
		ch->abilities.wis = ch->abilities.wis - (18 - MaxWisForRace(ch));
		ch->abilities.con = ch->abilities.con - (18 - MaxConForRace(ch));
		ch->abilities.chr = ch->abilities.chr - (18 - MaxChrForRace(ch));

		/****** sistema vecchio.. sopra c'e' quello nuovo semplificato
		 if (GET_RACE(ch) == RACE_ELVEN)
		 {
		 ch->abilities.dex++;
		 ch->abilities.con--;
		 }

		 if (GET_RACE(ch) == RACE_SEA_ELF)
		 {
		 ch->abilities.str++;
		 ch->abilities.con--;
		 }
		 if (GET_RACE(ch) == RACE_WILD_ELF)
		 {
		 ch->abilities.str++;
		 ch->abilities.intel--;
		 ch->abilities.dex++;
		 ch->abilities.wis--;
		 }
		 if (GET_RACE(ch) == RACE_GOLD_ELF)
		 {
		 ch->abilities.intel++;
		 ch->abilities.wis--;
		 ch->abilities.dex++;
		 ch->abilities.con--;
		 }
		 else if (GET_RACE(ch) == RACE_DWARF || GET_RACE(ch) == RACE_DARK_DWARF)
		 {
		 ch->abilities.con++;
		 ch->abilities.dex--;
		 }
		 else if (GET_RACE(ch) == RACE_GNOME || GET_RACE(ch) == RACE_DEEP_GNOME)
		 {
		 ch->abilities.intel++;
		 ch->abilities.wis--;
		 }
		 else if (GET_RACE(ch) == RACE_HALFLING || GET_RACE(ch) == RACE_GOBLIN)
		 {
		 ch->abilities.dex++;
		 ch->abilities.str--;
		 }
		 else if (GET_RACE(ch) == RACE_DARK_ELF)
		 {
		 ch->abilities.dex+=2;
		 ch->abilities.con--;
		 ch->abilities.chr--;
		 }
		 else if (GET_RACE(ch) == RACE_HALF_OGRE )
		 {
		 ch->abilities.str++;
		 ch->abilities.con++;
		 ch->abilities.dex--;
		 ch->abilities.intel--;
		 }
		 else if (GET_RACE(ch) == RACE_HALF_ORC )
		 {
		 ch->abilities.con++;
		 ch->abilities.chr--;
		 }
		 else if (GET_RACE(ch) == RACE_HALF_GIANT || GET_RACE(ch) == RACE_TROLL)
		 {
		 ch->abilities.str+=2;
		 ch->abilities.con++;
		 ch->abilities.dex--;
		 ch->abilities.wis--;
		 ch->abilities.intel--;
		 }   */
#if defined (NEW_ROLL)
	}
	else {   /*NEW_ROLL, ch->desc->stat contiene i valori invece delle stat*/
		mudlog(LOG_PLAYERS, "%s ha rollato con metodo: %c", GET_NAME(ch),
			   Rollata);
		ch->abilities.str = STAT_MIN_VAL + ch->desc->stat[0]
							+ (Rollata == 'N' ? 0 : number(0, 2) - 1);
		ch->abilities.intel = STAT_MIN_VAL + ch->desc->stat[1]
							  + (Rollata == 'N' ? 0 : number(0, 2) - 1);
		ch->abilities.wis = STAT_MIN_VAL + ch->desc->stat[2]
							+ (Rollata == 'N' ? 0 : number(0, 2) - 1);
		ch->abilities.dex = STAT_MIN_VAL + ch->desc->stat[3]
							+ (Rollata == 'N' ? 0 : number(0, 2) - 1);
		ch->abilities.con = STAT_MIN_VAL + ch->desc->stat[4]
							+ (Rollata == 'N' ? 0 : number(0, 2) - 1);
		ch->abilities.chr = STAT_MIN_VAL + ch->desc->stat[5]
							+ (Rollata == 'N' ? 0 : number(0, 2) - 1);
	}
#endif
	ch->points.max_hit = HowManyClasses(ch) * 10;
	ch->points.max_move = GET_CON(ch) - 10 + number(1, 20);

	/* race specific hps stuff (stessa fonte della baseline storico HP) */
	ch->points.max_hit += creation_race_hp_bonus(GET_RACE(ch));

	/* class specific hps stuff */
	if(HasClass(ch, CLASS_BARBARIAN)) {
		ch->points.max_hit += 10; /* give barbs 10 more hps */
	}

	if(HasClass(ch, CLASS_MAGIC_USER)) {
		ch->points.max_hit += number(1, 4);
	}
	if(HasClass(ch, CLASS_SORCERER)) {
		ch->points.max_hit += number(1, 4);
	}
	if(HasClass(ch, CLASS_CLERIC)) {
		ch->points.max_hit += number(1, 8);
	}
	if(HasClass(ch,
				CLASS_WARRIOR | CLASS_BARBARIAN | CLASS_PALADIN
				| CLASS_RANGER)) {
		ch->points.max_hit += number(1, 10);
		if(ch->abilities.str == 18) {
			ch->abilities.str_add = number(0, 100);
		}
		if(ch->abilities.str > 18
				&& (GET_RACE(ch) != RACE_HALF_GIANT
					&& GET_RACE(ch) != RACE_TROLL)) {
			ch->abilities.str_add = number(((ch->abilities.str - 18) * 10),
										   100);
		}
		else if(ch->abilities.str > 18) /* was half-giant or troll
			 so just make 100 */
		{
			ch->abilities.str_add = 100;
		}
	}

	if(HasClass(ch, CLASS_THIEF | CLASS_PSI)) {
		ch->points.max_hit += number(1, 6);
	}
	if(HasClass(ch, CLASS_MONK)) {
		ch->points.max_hit += number(1, 6);
	}
	if(HasClass(ch, CLASS_DRUID)) {
		ch->points.max_hit += number(1, 8);
	}

	ch->points.max_hit /= HowManyClasses(ch);

	ch->tmpabilities = ch->abilities;
}

void do_start(struct char_data* ch) {
	int r_num;
	struct obj_data* obj;

	void advance_level(struct char_data *ch, int i);

	send_to_char("Benevenuto su Nebbie Arcane. Buon divertimento.\n\r", ch);
	ch->specials.start_room = NOWHERE;

	StartLevels(ch);

	GET_EXP(ch) = 1;

	set_title(ch);

	roll_abilities(ch);
	/*
	 *  This is the old style of determining hit points.  I modified it so that
	 *  characters get the standard AD&D + 10 hp to start.
	 *        GET_MAX_HIT(ch) = 10;
	 */

	/*
	 * outfit char with valueless items
	 */

	if((r_num = real_object(12)) >= 0) {
		obj = read_object(r_num, REAL);
		obj_to_char(obj, ch); /* bread   */
		obj = read_object(r_num, REAL);
		obj_to_char(obj, ch); /* bread   */
	}

	if((r_num = real_object(13)) >= 0) {
		obj = read_object(r_num, REAL);
		obj_to_char(obj, ch); /* water   */
		obj = read_object(r_num, REAL);
		obj_to_char(obj, ch); /* water   */
	}
	if((r_num = real_object(18006)) >= 0) {
		if(GET_RACE(ch) == RACE_TROLL) {
			obj = read_object(r_num, REAL);
			obj_to_char(obj, ch); /* il bastone dei troll*/
		}

	}

	if(HasClass(ch,
				CLASS_CLERIC | CLASS_MAGIC_USER | CLASS_SORCERER | CLASS_PSI
				| CLASS_PALADIN | CLASS_RANGER | CLASS_DRUID)) {
		ch->skills[SKILL_READ_MAGIC].learned = 95;
	}

	if(HasClass(ch, CLASS_RANGER | CLASS_PALADIN)) {
		/* set rangers and pals to good */
		set_alignment_raw(ch, 1000);
	}
	SetDefaultLang(ch); /* the skill */

	/* set default speaking language */
	switch(GET_RACE(ch)) {
	case RACE_DARK_ELF:
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
	case RACE_SEA_ELF:
	case RACE_ELVEN:
		ch->player.speaks = SPEAK_ELVISH;
		break;
	case RACE_DWARF:
	case RACE_DARK_DWARF:
	case RACE_GOBLIN:
		ch->player.speaks = SPEAK_DWARVISH;
		break;
	case RACE_GNOME:
	case RACE_DEEP_GNOME:
	case RACE_TROLL:
		ch->player.speaks = SPEAK_GNOMISH;
		break;
	case RACE_HALFLING:
		ch->player.speaks = SPEAK_HALFLING;
		break;
	case RACE_HALF_ORC:
	case RACE_ORC:
		ch->player.speaks = SPEAK_ORCISH;
		break;
	case RACE_HALF_GIANT:
		ch->player.speaks = SPEAK_GIANTISH;
		break;
	case RACE_HALF_OGRE:
		ch->player.speaks = SPEAK_OGRE;
		break;
	/* humans, half-elves all speak common so let default get them */
	default:
		ch->player.speaks = SPEAK_COMMON;
		break;
	} /* end race switch */

	/* set default to null */
	GET_SPECFLAGS(ch) = 0;
	/* set each user to pause screens */
	SET_BIT(ch->player.user_flags, USE_PAGING);

	if(IS_SET(ch->player.iClass, CLASS_THIEF)) {
		if(GET_RACE(ch) == RACE_HUMAN) {
			ch->skills[SKILL_SNEAK].learned = 10;
			ch->skills[SKILL_HIDE].learned = 5;
			ch->skills[SKILL_STEAL].learned = 15;
			ch->skills[SKILL_BACKSTAB].learned = 10;
			ch->skills[SKILL_PICK_LOCK].learned = 10;
		}
		else if(GET_RACE(ch) == RACE_ELVEN ||
				GET_RACE(ch) == RACE_GOLD_ELF ||
				GET_RACE(ch) == RACE_WILD_ELF ||
				GET_RACE(ch) == RACE_SEA_ELF) {
			ch->skills[SKILL_SNEAK].learned = 15;
			ch->skills[SKILL_HIDE].learned = 15;
			ch->skills[SKILL_STEAL].learned = 20;
			ch->skills[SKILL_BACKSTAB].learned = 10;
			ch->skills[SKILL_PICK_LOCK].learned = 5;
		}
		else if(GET_RACE(ch) == RACE_DARK_ELF) {
			ch->skills[SKILL_SNEAK].learned = 20;
			ch->skills[SKILL_HIDE].learned = 15;
			ch->skills[SKILL_STEAL].learned = 25;
			ch->skills[SKILL_BACKSTAB].learned = 20;
			ch->skills[SKILL_PICK_LOCK].learned = 5;
		}
		else if(GET_RACE(ch) == RACE_DWARF
				|| GET_RACE(ch) == RACE_DARK_DWARF) {
			ch->skills[SKILL_SNEAK].learned = 10;
			ch->skills[SKILL_HIDE].learned = 5;
			ch->skills[SKILL_STEAL].learned = 15;
			ch->skills[SKILL_BACKSTAB].learned = 10;
			ch->skills[SKILL_PICK_LOCK].learned = 10;
		}
		else if(GET_RACE(ch) == RACE_HALFLING) {
			ch->skills[SKILL_SNEAK].learned = 20;
			ch->skills[SKILL_HIDE].learned = 20;
			ch->skills[SKILL_STEAL].learned = 20;
			ch->skills[SKILL_BACKSTAB].learned = 10;
			ch->skills[SKILL_PICK_LOCK].learned = 10;
		}
		else if(GET_RACE(ch) == RACE_GNOME
				|| GET_RACE(ch) == RACE_DEEP_GNOME) {
			ch->skills[SKILL_SNEAK].learned = 10;
			ch->skills[SKILL_HIDE].learned = 5;
			ch->skills[SKILL_STEAL].learned = 15;
			ch->skills[SKILL_BACKSTAB].learned = 10;
			ch->skills[SKILL_PICK_LOCK].learned = 10;
		}
		else if(GET_RACE(ch) == RACE_HALF_ELVEN) {
			ch->skills[SKILL_HIDE].learned = 5;
			ch->skills[SKILL_STEAL].learned = 10;
		}

		else if(GET_RACE(ch) == RACE_HALF_OGRE) {
		}
		else if(GET_RACE(ch) == RACE_HALF_ORC) {
		}
		else if(GET_RACE(ch) == RACE_HALF_GIANT) {
		}
	}

	ch->skills[SKILL_BASH].learned = 0;
	ch->skills[SKILL_KICK].learned = 0;

	GET_HIT(ch) = GET_MAX_HIT(ch);
	GET_MANA(ch) = GET_MAX_MANA(ch);
	GET_MOVE(ch) = GET_MAX_MOVE(ch);

	GET_COND(ch,THIRST) = 24;
	GET_COND(ch,FULL) = 24;
	GET_COND(ch,DRUNK) = 0;

	ch->points.gold = 500; /* newbies starts with 150 coins */

	ch->player.time.played = 0;
	ch->player.time.logon = time(0);

}

ACTION_FUNC(do_advance) {
	struct char_data* victim;
	char name[100], level[100], achClass[100];
	int adv, newlevel, lin_class;

	if(IS_NPC(ch)) {
		return;
	}

	arg = one_argument(arg, name);

	if(*name) {
		if(!(victim = get_char_room_vis(ch, name))) {
			send_to_char("That player is not here.\n\r", ch);
			return;
		}
	}
	else {
		send_to_char("Advance who?\n\r", ch);
		return;
	}

	if(IS_NPC(victim)) {
		send_to_char("NO! Not on NPC's.\n\r", ch);
		return;
	}

	arg = one_argument(arg, achClass);

	if(!*achClass) {
		send_to_char("Supply a class: M C W T D K B S P R I\n\r", ch);
		send_to_char("Then desired level\n\r", ch);
		send_to_char("advance <char> <class> <newlevel>\n\r", ch);
		return;
	}

	switch(*achClass) {
	case 'M':
	case 'm':
		lin_class = MAGE_LEVEL_IND;
		break;

	case 'T':
	case 't':
		lin_class = THIEF_LEVEL_IND;
		break;

	case 'W':
	case 'w':
	case 'F':
	case 'f':
		lin_class = WARRIOR_LEVEL_IND;
		break;

	case 'C':
	case 'c':
		lin_class = CLERIC_LEVEL_IND;
		break;

	case 'D':
	case 'd':
		lin_class = DRUID_LEVEL_IND;
		break;

	case 'K':
	case 'k':
		lin_class = MONK_LEVEL_IND;
		break;

	case 'b':
	case 'B':
		lin_class = BARBARIAN_LEVEL_IND;
		break;

	case 'S':
	case 's':
		lin_class = SORCERER_LEVEL_IND;
		break;

	case 'P':
	case 'p':
		lin_class = PALADIN_LEVEL_IND;
		break;

	case 'R':
	case 'r':
		lin_class = RANGER_LEVEL_IND;
		break;

	case 'I':
	case 'i':
		lin_class = PSI_LEVEL_IND;
		break;

	default:
		send_to_char("Supply a class: M C W T D K B S P R I\n\r", ch);
		return;
		break;

	}

	arg = one_argument(arg, level);

	if(!*level) {
		send_to_char("You must supply a level number.\n\r", ch);
		return;
	}
	else {
		if(!isdigit(*level)) {
			send_to_char("Third argument must be a positive integer.\n\r",
						 ch);
			return;
		}
		if((newlevel = atoi(level)) < GET_LEVEL(victim, lin_class)) {
			send_to_char("Can't dimish a players status (yet).\n\r", ch);
			return;
		}
		adv = newlevel - GET_LEVEL(victim, lin_class);
	}

	if(((adv + GET_LEVEL(victim, lin_class)) > 1)
			&& (GetMaxLevel(ch) < MAESTRO_DEI_CREATORI)) {
		send_to_char("Thou art not godly enough.\n\r", ch);
		return;
	}

	if((adv + GET_LEVEL(victim, lin_class)) > MAESTRO_DEI_CREATORI) {
		send_to_char("Implementor is the highest possible level.\n\r", ch);
		return;
	}

	if(((adv + GET_LEVEL(victim, lin_class)) < 1)
			&& ((adv + GET_LEVEL(victim, lin_class)) != 1)) {
		send_to_char("1 is the lowest possible level.\n\r", ch);
		return;
	}

	send_to_char("You feel generous.\n\r", ch);
	act(
		"$n makes some strange gestures.\n\rA strange feeling comes upon you,"
		"\n\rLike a giant hand, light comes down from\n\rabove, grabbing your "
		"body, that begins\n\rto pulse with coloured lights from inside.\n\rYo"
		"ur head seems to be filled with daemons\n\rfrom another plane as your"
		" body dissolves\n\rinto the elements of time and space itself.\n\rSudde"
		"nly a silent explosion of light snaps\n\ryou back to reality. You fee"
		"l slightly\n\rdifferent.", FALSE, ch, 0, victim,
		TO_VICT);

	if(GET_LEVEL(victim, lin_class) == 0) {
		do_start(victim);
		send_to_char("Character is now advanced.\n\r", ch);
	}
	else if(adv <= 0) {
		send_to_char("Already at that level.\n\r", ch);
	}
	else if(GET_LEVEL(victim, lin_class) >= MAESTRO_DEI_CREATORI) {
		send_to_char("Some idiot just tried to advance your level.\n\r", victim);
		send_to_char("IMPOSSIBLE! IDIOTIC!\n\r", ch);
	}
	else {
		const int target_level = GET_LEVEL(victim, lin_class) + adv;
		if(target_level <= 0 || target_level >= ABS_MAX_LVL) {
			send_to_char("Invalid target level.\n\r", ch);
			return;
		}

		while(GET_LEVEL(victim, lin_class) < target_level) {
			const int next = GET_LEVEL(victim, lin_class) + 1;
			GET_EXP(victim) = titles[lin_class][next].exp;
			advance_level(victim, lin_class);
			if(GET_LEVEL(victim, lin_class) >= MAESTRO_DEI_CREATORI) {
				break;
			}
		}

		if(GET_LEVEL(victim, lin_class) != target_level) {
			send_to_char("Advance failed (level cap or bad state).\n\r", ch);
			return;
		}

		GET_EXP(victim) = titles[lin_class][target_level].exp;
		set_title(victim);
		save_char(victim, AUTO_RENT, 0);

		{
			char buf[MAX_STRING_LENGTH];
			std::snprintf(buf, sizeof(buf),
						  "Character advanced to level %d.\n\r", target_level);
			send_to_char(buf, ch);
			if(victim != ch) {
				std::snprintf(buf, sizeof(buf),
							  "$c0014La tua essenza si armonizza al nuovo livello "
							  "%d.$c0007\n\r",
							  target_level);
				send_to_char(buf, victim);
			}
		}
	}
}

ACTION_FUNC(do_reroll) {
	send_to_char("Use @ command instead.\n\r", ch);
}

ACTION_FUNC(do_immort) {
	struct char_data* victim;
	char buf[MAX_INPUT_LENGTH];
	int i;
	if(cmd == 0) {
		return;
	}

	if(!IS_PC(ch)) {
		return;
	}

	if(!IS_MAESTRO_DEL_CREATO(ch)) {
		do_immortal(ch, arg, cmd);
		return;
	}
	only_argument(arg, buf);
	if(!*buf) {
		send_to_char("Who do you wish to immort?\n\r", ch);
		do_immortal(ch, arg, cmd);
		return;
	}
	else if(!(victim = get_char(buf))) {
		send_to_char("No-one by that name in the world.\n\r", ch);
	}
	else {
		if(GetMaxLevel(victim) >= BARONE) {
			for(i = 0; i < MAX_CLASS; i++) {
				if(GET_LEVEL(victim,i) > 0) {
					GET_LEVEL(victim,i) = IMMORTALE;
				}
			} /* for */
			ch->specials.spells_to_learn = MAX(1,
											   MIN(ch->specials.spells_to_learn, 5));
			act(
				"$c0008L'oscurita' ti avvolge, senti la realta' torcersi ed urlare.\n\r"
				"Tutta la tua vita ti scorre davanti agli occhi...\n\r",
				FALSE, victim, 0, ch, TO_CHAR);
			act(
				"Scorgi per un attimo un sorriso... un sorriso di lupo.\n\n\r"
				"$c0001ORA SEI IMMORTALE!\n\r$c0007",
				FALSE, victim, 0, ch, TO_CHAR);
		}

		else {
			send_to_char("Ehm... non puoi immortalare questo PC.\n\r", ch);
		}

	}
}

#define REFUND_ALL			 1
#define REFUND_EQ				 2
#define REFUND_PG				 4
#define REFUND_ACHIE		 8
#define REFUND_MORNING	16
#define REFUND_NOON			32
#define REFUND_EVENING	64
#define BACKUP_DIR			"../backups/"

namespace {

namespace fs = std::filesystem;

struct RefundRequest {
	std::string name;
	std::string name_lower;
	std::string date;
	std::string sql_cause;
	int time_flag = 0;
	int type_flags = 0;
	bool sql_direct = false;
	bool auto_mode = false;
	std::vector<int> picks;   /* death N / scrap N N ...: numeri dell'elenco */
	bool pg_restore = false;  /* death N pg */
};

struct RefundAutoHit {
	fs::path zip_path;
	fs::path extracted_rent;
	int equipped = 0;
	int total_items = 0;
	int ymd = 0;
	int hhmm = 0;
};

#include "refund_last_dressed.inc"

std::string refund_to_lower(std::string value) {
	std::transform(value.begin(), value.end(), value.begin(),
				   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return value;
}

std::vector<std::string> refund_history_aliases(const std::string& name_lower) {
	std::vector<std::string> out;
	out.push_back(name_lower);
	for(const std::string& old : toon_previous_names_lower(name_lower)) {
		const std::string low = refund_to_lower(old);
		if(std::find(out.begin(), out.end(), low) == out.end()) {
			out.push_back(low);
		}
	}
	return out;
}

std::string refund_canonical_name(const std::string& name) {
	std::string s = refund_to_lower(name);
	if(!s.empty()) {
		s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
	}
	return s;
}

void refund_fix_extracted_aliases(const fs::path& dest, const std::string& name_lower, bool fix_dat,
								  bool fix_rent) {
	const std::string canon = refund_canonical_name(name_lower);
	for(const std::string& alias : refund_history_aliases(name_lower)) {
		if(alias == name_lower) {
			continue;
		}
		if(fix_dat) {
			toon_fix_player_dat_file(dest.string().c_str(), alias.c_str(), canon.c_str());
		}
		if(fix_rent) {
			toon_fix_rent_file(dest.string().c_str(), alias.c_str(), canon.c_str());
		}
	}
}


void refund_time_hour_range(int time_flag, int& start_hour, int& end_hour) {
	if(IS_SET(time_flag, REFUND_MORNING)) {
		start_hour = 0;
		end_hour = 9;
	}
	else if(IS_SET(time_flag, REFUND_NOON)) {
		start_hour = 10;
		end_hour = 15;
	}
	else {
		start_hour = 16;
		end_hour = 23;
	}
}

const char* refund_time_slot_label(int time_flag) {
	if(IS_SET(time_flag, REFUND_MORNING)) {
		return "m(00-09)";
	}
	if(IS_SET(time_flag, REFUND_NOON)) {
		return "p(10-15)";
	}
	return "s(16-23)";
}

bool refund_wants_rent_archive(int type_flags) {
	return IS_SET(type_flags, REFUND_ALL) || IS_SET(type_flags, REFUND_EQ) ||
		   IS_SET(type_flags, REFUND_ACHIE);
}

bool refund_wants_pg_archive(int type_flags) {
	return IS_SET(type_flags, REFUND_ALL) || IS_SET(type_flags, REFUND_PG);
}

bool refund_wants_eq(int type_flags) {
	return IS_SET(type_flags, REFUND_ALL) || IS_SET(type_flags, REFUND_EQ);
}

bool refund_wants_pg(int type_flags) {
	return IS_SET(type_flags, REFUND_ALL) || IS_SET(type_flags, REFUND_PG);
}

bool refund_wants_achie(int type_flags) {
	return IS_SET(type_flags, REFUND_ALL) || IS_SET(type_flags, REFUND_ACHIE);
}

bool refund_build_sql_window(const RefundRequest& request, long long& from_epoch,
							 long long& to_epoch) {
	if(request.date.size() != 8) {
		return false;
	}
	int yyyy = 0;
	int mm = 0;
	int dd = 0;
	try {
		yyyy = std::stoi(request.date.substr(0, 4));
		mm = std::stoi(request.date.substr(4, 2));
		dd = std::stoi(request.date.substr(6, 2));
	}
	catch(...) {
		return false;
	}
	if(yyyy < 1970 || mm < 1 || mm > 12 || dd < 1 || dd > 31) {
		return false;
	}

	int start_hour = 0;
	int end_hour = 23;
	refund_time_hour_range(request.time_flag, start_hour, end_hour);

	std::tm start_tm {};
	start_tm.tm_year = yyyy - 1900;
	start_tm.tm_mon = mm - 1;
	start_tm.tm_mday = dd;
	start_tm.tm_hour = start_hour;
	start_tm.tm_min = 0;
	start_tm.tm_sec = 0;
	start_tm.tm_isdst = -1;

	std::tm end_tm = start_tm;
	end_tm.tm_hour = end_hour;
	end_tm.tm_min = 59;
	end_tm.tm_sec = 59;

	const std::time_t start_time = std::mktime(&start_tm);
	const std::time_t end_time = std::mktime(&end_tm);
	if(start_time <= 0 || end_time <= 0 || end_time < start_time) {
		return false;
	}

	from_epoch = static_cast<long long>(start_time);
	to_epoch = static_cast<long long>(end_time);
	return true;
}

std::string refund_shell_quote(const fs::path& path) {
	std::string out = "'";
	for(const char c : path.string()) {
		if(c == '\'') {
			out += "'\\''";
		}
		else {
			out += c;
		}
	}
	out += "'";
	return out;
}

void refund_send_usage(struct char_data* ch) {
	send_to_char("Hai dimenticato qualcosa!\n\r", ch);
	send_to_char("La sintassi corretta e':\n\r", ch);
	send_to_char("$c0015refund nome_pg $c0009death$c0007"
				 "  elenco numerato delle ultime morti (1 = la piu' recente)\n\r",
				 ch);
	send_to_char("$c0015refund nome_pg $c0009death$c0015 N [$c0009pg$c0015]$c0007"
				 "  oggetti mancanti della morte N; con $c0009pg$c0007 anche XP, livelli"
				 " e rune (solo pg offline)\n\r",
				 ch);
	send_to_char("$c0015refund nome_pg $c0009rent$c0007"
				 "  oggetti mancanti dell'ultimo rent scaduto\n\r",
				 ch);
	send_to_char("$c0015refund nome_pg $c0009scrap$c0015 [N N ...]$c0007"
				 "  senza numeri elenco degli oggetti rotti negli ultimi 30 giorni,"
				 " con i numeri rida' quegli oggetti\n\r",
				 ch);
	send_to_char("$c0015refund nome_pg data($c0009aaaammgg$c0015) orario($c0009m$c0015/$c0009p$c0015/$c0009s$c0015) "
				 "$c0009all$c0015/$c0009eq$c0015/$c0009pg$c0015/$c0009achie$c0007"
				 " (da backup, solo pg offline)\n\r",
				 ch);
	send_to_char("$c0015refund nome_pg $c0009auto$c0015 [$c0009eq$c0015]"
				 " (ultimo rent vestito: eq+pg+.aux; $c0009eq$c0015 = solo inventario; solo pg offline)\n\r",
				 ch);
}

const char* refund_map_direct_cause_keyword(const char* keyword) {
	if(!keyword || !*keyword) {
		return nullptr;
	}
	if(!str_cmp(keyword, "death")) {
		return "DEATH";
	}
	if(!str_cmp(keyword, "rent")) {
		return "RENT_EXPIRED";
	}
	if(!str_cmp(keyword, "scrap")) {
		return "SCRAP";
	}
	return nullptr;
}

bool refund_parse_request(const char* arg, struct char_data* ch, RefundRequest& request) {
	char name[100] {};
	char second[16] {};
	char third[16] {};
	char fourth[16] {};

	arg = one_argument(arg, name);
	arg = one_argument(arg, second);
	const std::string after_second = arg != nullptr ? arg : "";
	arg = one_argument(arg, third);
	only_argument(arg, fourth);

	mudlog(LOG_PLAYERS, "do_refund: called with NAME=%s, ARG2=%s, ARG3=%s, ARG4=%s",
		   name, second, third, fourth);

	if(!*name || !*second) {
		refund_send_usage(ch);
		mudlog(LOG_PLAYERS, "do_refund: missing arguments, aborting");
		return false;
	}

	if(const char* sql_cause = refund_map_direct_cause_keyword(second)) {
		request.sql_direct = true;
		request.sql_cause = sql_cause;
		request.name = name;
		request.name_lower = refund_to_lower(request.name);
		/* Resto della riga: numeri dell'elenco e, per death, "pg". */
		std::istringstream rest(after_second);
		std::string token;
		while(rest >> token) {
			if(!str_cmp(token.c_str(), "pg")) {
				request.pg_restore = true;
				continue;
			}
			if(token.size() <= 4 &&
			   std::all_of(token.begin(), token.end(),
						   [](unsigned char c) { return std::isdigit(c) != 0; })) {
				request.picks.push_back(std::stoi(token));
				continue;
			}
			send_to_char(("Argomento non valido: $c0009" + token + "$c0007\n\r").c_str(), ch);
			refund_send_usage(ch);
			return false;
		}
		const bool is_death = request.sql_cause == "DEATH";
		const bool is_scrap = request.sql_cause == "SCRAP";
		if((!is_death && request.pg_restore) || (is_death && request.picks.size() > 1) ||
		   (is_death && request.pg_restore && request.picks.empty()) ||
		   (!is_death && !is_scrap && !request.picks.empty())) {
			refund_send_usage(ch);
			mudlog(LOG_PLAYERS, "do_refund: invalid arguments for cause %s: %s",
				   request.sql_cause.c_str(), after_second.c_str());
			return false;
		}
		mudlog(LOG_PLAYERS, "do_refund: direct SQL mode cause=%s picks=%zu pg=%d",
			   request.sql_cause.c_str(), request.picks.size(), request.pg_restore ? 1 : 0);
		return true;
	}

	if(!str_cmp(second, "auto")) {
		request.auto_mode = true;
		request.name = name;
		request.name_lower = refund_to_lower(request.name);
		if(!*third || !str_cmp(third, "all")) {
			SET_BIT(request.type_flags, REFUND_ALL);
		}
		else if(!str_cmp(third, "eq")) {
			SET_BIT(request.type_flags, REFUND_EQ);
		}
		else {
			send_to_char("Modalita' auto: usa $c0009refund nome auto$c0007 (tutto) oppure "
						 "$c0009refund nome auto eq$c0007 (solo inventario).\n\r",
						 ch);
			mudlog(LOG_PLAYERS, "do_refund: invalid auto type: %s", third);
			return false;
		}
		mudlog(LOG_PLAYERS, "do_refund: auto mode for %s flags=%d", request.name.c_str(),
			   request.type_flags);
		return true;
	}

	const std::string date_string(second);
	if(!*third || !*fourth) {
		refund_send_usage(ch);
		mudlog(LOG_PLAYERS, "do_refund: missing backup-mode arguments, aborting");
		return false;
	}

	if(date_string.size() != 8 ||
			!std::all_of(date_string.begin(), date_string.end(),
						 [](unsigned char c) { return std::isdigit(c) != 0; }) ||
			std::atoi(second) > 29999999) {
		send_to_char("Il formato da usare per la data e' $c0009aaaa$c0015mm$c0011gg$c0007!\n\r", ch);
		mudlog(LOG_PLAYERS, "do_refund: invalid date format: %s", second);
		return false;
	}

	if(!std::strcmp(third, "m")) {
		SET_BIT(request.time_flag, REFUND_MORNING);
	}
	else if(!std::strcmp(third, "p")) {
		SET_BIT(request.time_flag, REFUND_NOON);
	}
	else if(!std::strcmp(third, "s")) {
		SET_BIT(request.time_flag, REFUND_EVENING);
	}
	else {
		send_to_char("Quale vuoi recuperare? Quello della $c0009m$c0007attina, del $c0009p$c0007omeriggio o della $c0009s$c0007era?\n\r", ch);
		mudlog(LOG_PLAYERS, "do_refund: invalid time selector: %s", third);
		return false;
	}

	if(!std::strcmp(fourth, "all")) {
		SET_BIT(request.type_flags, REFUND_ALL);
	}
	else if(!std::strcmp(fourth, "pg")) {
		SET_BIT(request.type_flags, REFUND_PG);
	}
	else if(!std::strcmp(fourth, "eq")) {
		SET_BIT(request.type_flags, REFUND_EQ);
	}
	else if(!std::strcmp(fourth, "achie")) {
		SET_BIT(request.type_flags, REFUND_ACHIE);
	}
	else {
		send_to_char("Puoi scegliere di recuperare o tutto o l'equipaggiamento o i dati del personaggio oppure gli achievements!\n\r", ch);
		mudlog(LOG_PLAYERS, "do_refund: invalid refund type: %s", fourth);
		return false;
	}

	request.name = name;
	request.name_lower = refund_to_lower(request.name);
	request.date = second;
	const int parsed_flags = request.type_flags | request.time_flag;
	mudlog(LOG_PLAYERS, "do_refund: parsed bitmask value: %d", parsed_flags);
	return true;
}

bool refund_verify_toon_exists(struct char_data* ch, const std::string& name) {
	try {
		toonPtr pg = Sql::getOne<toon>(toonQuery::name == name);
		if(!pg || !pg->id) {
			send_to_char("$c0009ERRORE SICUREZZA:$c0007 Il personaggio non esiste nel Database (probabilmente Nukato).\n\r", ch);
			send_to_char("Non puoi fare refund su un fantasma. Questo causerebbe corruzione della password.\n\r", ch);
			send_to_char("$c0011SOLUZIONE:$c0007 Se vuoi ripristinarlo:\n\r", ch);
			send_to_char("1. Crea il personaggio normalmente (login nuovo).\n\r", ch);
			send_to_char("2. Fai il refund su quel personaggio appena creato.\n\r", ch);
			mudlog(LOG_PLAYERS, "do_refund: blocked refund attempt on missing DB toon: %s",
				   name.c_str());
			return false;
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "do_refund: DB verification error: %s", e.what());
		send_to_char("Errore database durante il controllo di sicurezza.\n\r", ch);
		return false;
	}
	return true;
}

/* Dove si trova il pg del refund: decide DB diretto, caricamento in gioco o rifiuto. */
enum class RefundPresence {
	Offline,     /* non collegato: si scrive nel DB */
	InGame,      /* in gioco (anche linkdead): oggetti direttamente in inventario */
	Polymorphed, /* in gioco ma polimorfato: niente refund finche' non torna normale */
	AtMenu       /* collegato ma non in gioco (menu): oggetti nel DB, pg/backup no */
};

RefundPresence refund_presence(const std::string& name, struct char_data*& pc_out) {
	pc_out = nullptr;
	const auto same_name = [&name](const struct char_data* c) {
		return c != nullptr && !IS_NPC(c) && GET_NAME(c) != nullptr &&
			   !str_cmp(GET_NAME(c), name.c_str());
	};
	for(struct descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
		if(same_name(d->original)) {
			pc_out = d->original;
			return RefundPresence::Polymorphed;
		}
	}
	for(struct char_data* i = character_list; i != nullptr; i = i->next) {
		if(same_name(i)) {
			pc_out = i;
			return RefundPresence::InGame;
		}
	}
	for(struct descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
		if(same_name(d->character)) {
			return RefundPresence::AtMenu;
		}
	}
	return RefundPresence::Offline;
}

void refund_send_must_quit(struct char_data* ch, const char* what) {
	send_to_char(("$c0009Il pg e' connesso:$c0007 " + std::string(what) +
				  ", fallo uscire prima (quit o rent) e riprova.\n\r")
					 .c_str(),
				 ch);
}

std::string refund_format_time(long long epoch) {
	if(epoch <= 0) {
		return "-";
	}
	const std::time_t when = static_cast<std::time_t>(epoch);
	std::tm local {};
	localtime_r(&when, &local);
	std::ostringstream out;
	out << std::put_time(&local, "%d/%m/%Y %H:%M:%S");
	return out.str();
}

/* "classe=livello;..." -> classe -> livello. */
std::map<int, int> refund_parse_levels(const std::string& text) {
	std::map<int, int> out;
	std::istringstream in(text);
	std::string item;
	while(std::getline(in, item, ';')) {
		const std::size_t eq = item.find('=');
		if(eq == std::string::npos || eq == 0) {
			continue;
		}
		const int cls = std::atoi(item.substr(0, eq).c_str());
		if(cls >= 0 && cls < MAX_CLASS) {
			out[cls] = std::atoi(item.c_str() + eq + 1);
		}
	}
	return out;
}

std::string refund_levels_label(const std::string& before, const std::string& after) {
	const std::map<int, int> lv_before = refund_parse_levels(before);
	const std::map<int, int> lv_after = refund_parse_levels(after);
	std::ostringstream out;
	bool first = true;
	for(const auto& [cls, lvl] : lv_before) {
		out << (first ? "" : ", ") << pc_class_types[cls] << ' ' << lvl;
		first = false;
		const auto a = lv_after.find(cls);
		if(!after.empty() && a != lv_after.end() && a->second != lvl) {
			out << "->$c0009" << a->second << "$c0007";
		}
	}
	return out.str();
}

/* Oggetti da non ridare di solito: attrezzi che si consumano lavorando e pepite. */
constexpr std::array<int, 4> kRefundScrapSkipVnums = {
	4240,  /* piccone */
	3006,  /* pala */
	19500, /* pepita di rame */
	19501  /* pepita di piombo */
};

/* Pozioni, pergamene, cibo, bevande, luci e la lista sopra: asterisco nell'elenco. */
bool refund_scrap_not_recommended(int vnum, std::unordered_map<int, bool>& cache) {
	if(std::find(kRefundScrapSkipVnums.begin(), kRefundScrapSkipVnums.end(), vnum) !=
	   kRefundScrapSkipVnums.end()) {
		return true;
	}
	if(const auto cached = cache.find(vnum); cached != cache.end()) {
		return cached->second;
	}
	int type = ITEM_NONE;
	const int rnum = real_object(vnum);
	if(rnum >= 0 && rnum < top_of_objt) {
		if(obj_index[rnum].data != nullptr) {
			type = ITEM_TYPE(static_cast<const struct obj_data*>(obj_index[rnum].data));
		}
		else if(struct obj_data* proto = read_object(rnum, REAL)) {
			type = ITEM_TYPE(proto);
			extract_obj(proto);
		}
	}
	const bool skip = type == ITEM_POTION || type == ITEM_SCROLL || type == ITEM_FOOD ||
					  type == ITEM_DRINKCON || type == ITEM_LIGHT;
	cache[vnum] = skip;
	return skip;
}

void refund_page(struct char_data* ch, const std::string& text) {
	if(ch->desc != nullptr) {
		page_string(ch->desc, text.c_str(), true);
	}
	else {
		send_to_char(text.c_str(), ch);
	}
}

void refund_show_death_list(struct char_data* ch, const std::string& name,
							const std::vector<RefundDeathEvent>& events) {
	if(events.empty()) {
		send_to_char(("Nessuna morte in archivio per $c0015" + name + "$c0007.\n\r").c_str(), ch);
		return;
	}
	std::ostringstream out;
	out << "$c0015Morti di " << name << "$c0007 (ultime " << REFUND_DEATH_KEEP
		<< ", 1 = la piu' recente):\n\r";
	for(std::size_t i = 0; i < events.size(); ++i) {
		const RefundDeathEvent& ev = events[i];
		out << "$c0011" << std::setw(2) << (i + 1) << "$c0007) " << refund_format_time(ev.epoch);
		if(ev.history_id != 0) {
			out << "  ucciso da $c0009" << (ev.killer.empty() ? "?" : ev.killer)
				<< "$c0007  stanza " << ev.room;
		}
		out << "  oggetti da ridare $c0011" << ev.item_count << "$c0007\n\r";
		if(ev.history_id == 0) {
			out << "     (nessuna fotografia del pg: solo oggetti)\n\r";
			continue;
		}
		out << "     XP " << format_thousands(ev.exp_before);
		if(ev.exp_after >= 0) {
			out << " -> $c0009" << format_thousands(ev.exp_after) << "$c0007";
		}
		out << "  rune " << ev.runes_before;
		if(ev.runes_after >= 0 && ev.runes_after != ev.runes_before) {
			out << " -> $c0009" << ev.runes_after << "$c0007";
		}
		out << "  livelli " << refund_levels_label(ev.levels_before, ev.levels_after);
		if(ev.pg_restored) {
			out << "  $c0010[pg gia' ridato]$c0007";
		}
		out << "\n\r";
	}
	out << "Usa $c0009refund " << name << " death N$c0007 per gli oggetti, $c0009refund " << name
		<< " death N pg$c0007 anche per XP, livelli e rune.\n\r";
	refund_page(ch, out.str());
}

void refund_show_scrap_list(struct char_data* ch, const std::string& name,
							const std::vector<RefundScrapEntry>& entries) {
	if(entries.empty()) {
		send_to_char(("Nessun oggetto rotto negli ultimi " + std::to_string(REFUND_SCRAP_DAYS) +
					  " giorni per $c0015" + name + "$c0007.\n\r")
						 .c_str(),
					 ch);
		return;
	}
	std::unordered_map<int, bool> skip_cache;
	std::ostringstream out;
	out << "$c0015Oggetti rotti di " << name << "$c0007 negli ultimi " << REFUND_SCRAP_DAYS
		<< " giorni (1 = il piu' recente, $c0009*$c0007 = refund sconsigliato):\n\r";
	for(std::size_t i = 0; i < entries.size(); ++i) {
		const RefundScrapEntry& e = entries[i];
		const bool skip = refund_scrap_not_recommended(e.vnum, skip_cache);
		out << (skip ? "$c0009*$c0007" : " ") << "$c0011" << std::setw(3) << (i + 1) << "$c0007) "
			<< refund_format_time(e.epoch) << "  [" << std::setw(5) << e.vnum << "] "
			<< (e.short_desc.empty() ? "?" : e.short_desc) << "$c0007"
			<< (e.worn ? "  $c0014(indossato)$c0007" : "") << "\n\r";
	}
	out << "Usa $c0009refund " << name << " scrap N [N ...]$c0007 per ridare gli oggetti scelti.\n\r";
	refund_page(ch, out.str());
}

int refund_count_objs(const struct obj_data* obj) {
	int count = 0;
	for(; obj != nullptr; obj = obj->next_content) {
		count += 1 + refund_count_objs(obj->contains);
	}
	return count;
}

/* Riattiva le righe e, col pg in gioco, gli mette gli oggetti in inventario.
 * Ritorna gli oggetti ridati, -1 = errore. */
long refund_apply_items(struct char_data* ch, const std::string& name, RefundRestoreSpec spec,
						struct char_data* victim, const std::string& label) {
	spec.online = (victim != nullptr);
	if(victim != nullptr) {
		/* Il DB deve rispecchiare quello che ha addosso adesso: il merge confronta li'. */
		do_save(victim, "", 0);
	}
	long restored = 0;
	std::vector<inventory_mysql_row> rows;
	if(!refund_restore_selection_mysql(name.c_str(), spec, restored, rows)) {
		send_to_char(("Refund " + label + " fallito: vedi log.\n\r").c_str(), ch);
		mudlog(LOG_PLAYERS, "do_refund: %s refund failed for %s (cause=%s)", label.c_str(),
			   name.c_str(), spec.cause.c_str());
		return -1;
	}
	if(restored == 0) {
		send_to_char(("Refund " + label + ": niente da ridare, il pg ha gia' tutto.\n\r").c_str(),
					 ch);
		return 0;
	}
	std::ostringstream msg;
	if(victim != nullptr) {
		const int before = refund_count_objs(victim->carrying);
		obj_store_to_char_by_parent(victim, rows, nullptr);
		const int given = refund_count_objs(victim->carrying) - before;
		edit_pool_migrate_char(victim);
		do_save(victim, "", 0);
		msg << "Refund " << label << ": $c0011" << given << "$c0007 oggetti messi nell'inventario di $c0015"
			<< name << "$c0007 (in gioco)";
		if(given < restored) {
			msg << ", $c0009" << (restored - given) << " non creati$c0007 (vedi log)";
		}
		msg << ".\n\r";
		send_to_char("$c0011Gli dei ti hanno restituito alcuni oggetti: controlla l'inventario.$c0007\n\r",
					 victim);
	}
	else {
		msg << "Refund " << label << ": $c0011" << restored << "$c0007 oggetti ripristinati nel DB di $c0015"
			<< name << "$c0007.\n\r";
	}
	send_to_char(msg.str().c_str(), ch);
	mudlog(LOG_PLAYERS, "do_refund: %s refunded %ld %s items to %s (%s)", GET_NAME(ch), restored,
		   spec.cause.c_str(), name.c_str(), victim != nullptr ? "online" : "offline");
	return restored;
}

void refund_sql_death(struct char_data* ch, const RefundRequest& request, RefundPresence presence,
					  struct char_data* victim) {
	std::vector<RefundDeathEvent> events;
	if(!refund_list_death_events_mysql(request.name.c_str(), events)) {
		send_to_char("Errore nel leggere lo storico delle morti: vedi log.\n\r", ch);
		return;
	}
	if(request.picks.empty()) {
		refund_show_death_list(ch, request.name, events);
		return;
	}
	const int number = request.picks.front();
	if(number < 1 || static_cast<std::size_t>(number) > events.size()) {
		send_to_char(("Morte numero " + std::to_string(number) + " inesistente: usa $c0009refund " +
					  request.name + " death$c0007 per l'elenco.\n\r")
						 .c_str(),
					 ch);
		return;
	}
	const RefundDeathEvent& ev = events[static_cast<std::size_t>(number - 1)];
	if(request.pg_restore) {
		if(presence != RefundPresence::Offline) {
			refund_send_must_quit(ch, "XP, livelli e rune si ridanno solo col pg offline");
			return;
		}
		if(ev.history_id == 0) {
			send_to_char(("Per la morte " + std::to_string(number) +
						  " non c'e' la fotografia del pg: posso ridare solo gli oggetti.\n\r")
							 .c_str(),
						 ch);
			return;
		}
	}
	const std::string label = "morte " + std::to_string(number) + " (" + refund_format_time(ev.epoch) + ")";
	if(ev.item_count > 0 && !ev.from_time.empty()) {
		RefundRestoreSpec spec;
		spec.cause = "DEATH";
		spec.from_time = ev.from_time;
		spec.to_time = ev.to_time;
		spec.merge = true;
		refund_apply_items(ch, request.name, spec,
						   presence == RefundPresence::InGame ? victim : nullptr, label);
	}
	else {
		send_to_char(("Refund " + label + ": nessun oggetto da ridare.\n\r").c_str(), ch);
	}
	if(request.pg_restore) {
		std::string result;
		if(refund_restore_death_pg_mysql(request.name.c_str(), ev.history_id, GET_NAME(ch), result)) {
			send_to_char(("Pg ridato com'era prima della " + label + ": " + result + "\n\r").c_str(),
						 ch);
		}
		else {
			send_to_char(("Pg non ridato: " + (result.empty() ? std::string("vedi log.") : result) +
						  "\n\r")
							 .c_str(),
						 ch);
		}
	}
}

void refund_sql_scrap(struct char_data* ch, const RefundRequest& request, RefundPresence presence,
					  struct char_data* victim) {
	std::vector<RefundScrapEntry> entries;
	if(!refund_list_scrap_mysql(request.name.c_str(), entries)) {
		send_to_char("Errore nel leggere gli oggetti rotti: vedi log.\n\r", ch);
		return;
	}
	if(request.picks.empty()) {
		refund_show_scrap_list(ch, request.name, entries);
		return;
	}
	RefundRestoreSpec spec;
	spec.cause = "SCRAP";
	for(const int number : request.picks) {
		if(number < 1 || static_cast<std::size_t>(number) > entries.size()) {
			send_to_char(("Numero " + std::to_string(number) + " non in elenco: usa $c0009refund " +
						  request.name + " scrap$c0007 per vederlo.\n\r")
							 .c_str(),
						 ch);
			return;
		}
		const unsigned long long id = entries[static_cast<std::size_t>(number - 1)].id;
		if(std::find(spec.ids.begin(), spec.ids.end(), id) == spec.ids.end()) {
			spec.ids.push_back(id);
		}
	}
	refund_apply_items(ch, request.name, spec,
					   presence == RefundPresence::InGame ? victim : nullptr, "scrap");
}

void refund_sql_rent(struct char_data* ch, const RefundRequest& request, RefundPresence presence,
					 struct char_data* victim) {
	RefundRestoreSpec spec;
	spec.cause = "RENT_EXPIRED";
	spec.merge = true;
	int count = 0;
	if(!refund_latest_rent_event_mysql(request.name.c_str(), spec.from_time, spec.to_time, count)) {
		send_to_char(("Nessun rent scaduto da ridare per $c0015" + request.name + "$c0007.\n\r").c_str(),
					 ch);
		return;
	}
	refund_apply_items(ch, request.name, spec,
					   presence == RefundPresence::InGame ? victim : nullptr,
					   "rent scaduto (" + std::to_string(count) + " righe)");
}

/* refund nome death|rent|scrap [...]: solo SQL, niente backup. */
void refund_handle_sql(struct char_data* ch, const RefundRequest& request) {
	struct char_data* victim = nullptr;
	const RefundPresence presence = refund_presence(request.name, victim);
	if(presence == RefundPresence::Polymorphed) {
		send_to_char("$c0009Il pg e' polimorfato:$c0007 aspetta che torni normale e riprova.\n\r",
					 ch);
		return;
	}
	if(request.sql_cause == "DEATH") {
		refund_sql_death(ch, request, presence, victim);
	}
	else if(request.sql_cause == "SCRAP") {
		refund_sql_scrap(ch, request, presence, victim);
	}
	else {
		refund_sql_rent(ch, request, presence, victim);
	}
}

/* Backup reali: {pg|rent}YYYYMMDD.HHMM.zip (HHMM = orario del dump).
 * m/p/s filtrano per fascia oraria (stesse di refund_build_sql_window). */
std::optional<int> refund_parse_backup_hhmm(const char* kind, const std::string& date,
										   const fs::path& path) {
	if(!kind || date.size() != 8 || path.extension() != ".zip") {
		return std::nullopt;
	}
	const std::string name = path.stem().string();
	const std::string prefix = std::string(kind) + date + ".";
	if(name.size() != prefix.size() + 4) {
		return std::nullopt;
	}
	if(name.compare(0, prefix.size(), prefix) != 0) {
		return std::nullopt;
	}
	for(size_t i = prefix.size(); i < name.size(); ++i) {
		if(!std::isdigit(static_cast<unsigned char>(name[i]))) {
			return std::nullopt;
		}
	}
	int hhmm = 0;
	try {
		hhmm = std::stoi(name.substr(prefix.size()));
	}
	catch(...) {
		return std::nullopt;
	}
	const int hour = hhmm / 100;
	const int minute = hhmm % 100;
	if(hour > 23 || minute > 59) {
		return std::nullopt;
	}
	return hhmm;
}

bool refund_backup_in_time_window(int hhmm, int time_flag) {
	int start_hour = 0;
	int end_hour = 23;
	refund_time_hour_range(time_flag, start_hour, end_hour);
	const int hour = hhmm / 100;
	return hour >= start_hour && hour <= end_hour;
}

std::optional<fs::path> refund_find_backup_zip(const char* kind, const RefundRequest& request) {
	const fs::path dir(BACKUP_DIR);

	std::error_code ec;
	if(!fs::is_directory(dir, ec)) {
		mudlog(LOG_PLAYERS, "do_refund: backup directory missing: %s", dir.string().c_str());
		return std::nullopt;
	}

	std::optional<fs::path> best;
	fs::file_time_type best_time {};
	int best_hhmm = -1;

	for(const fs::directory_entry& entry : fs::directory_iterator(dir, ec)) {
		if(ec) {
			break;
		}
		if(!entry.is_regular_file(ec) || ec) {
			continue;
		}
		const fs::path& candidate = entry.path();
		const std::optional<int> hhmm = refund_parse_backup_hhmm(kind, request.date, candidate);
		if(!hhmm || !refund_backup_in_time_window(*hhmm, request.time_flag)) {
			continue;
		}

		mudlog(LOG_PLAYERS, "do_refund: candidate %s: %s", kind,
			   candidate.filename().string().c_str());

		const fs::file_time_type mtime = fs::last_write_time(candidate, ec);
		if(ec) {
			continue;
		}
		/* Preferisci mtime piu' recente; a parita' HHMM piu' alto. */
		if(!best || mtime > best_time || (mtime == best_time && *hhmm > best_hhmm)) {
			best = candidate;
			best_time = mtime;
			best_hhmm = *hhmm;
		}
	}

	if(ec) {
		mudlog(LOG_SYSERR, "do_refund: scan error on %s: %s", dir.string().c_str(),
			   ec.message().c_str());
	}

	if(best) {
		mudlog(LOG_PLAYERS, "do_refund: selected backup %s: %s", kind, best->string().c_str());
	}
	else {
		mudlog(LOG_PLAYERS,
			   "do_refund: no %s backup for %s%s.HHMM.zip slot %s in %s", kind, kind,
			   request.date.c_str(), refund_time_slot_label(request.time_flag),
			   dir.string().c_str());
	}

	return best;
}

void refund_collect_rent_members(const RefundRequest& request, std::vector<std::string>& members) {
	// I backup usano nomi membro tipo ./lib/rent/nome (vedi tar tzf sullo zip).
	for(const std::string& alias : refund_history_aliases(request.name_lower)) {
		const std::string base = "./lib/rent/" + alias;
		if(refund_wants_eq(request.type_flags)) {
			members.push_back(base);
		}
		if(refund_wants_achie(request.type_flags)) {
			members.push_back(base + ".aux");
		}
	}
}

void refund_collect_pg_members(const RefundRequest& request, std::vector<std::string>& members) {
	if(refund_wants_pg(request.type_flags)) {
		for(const std::string& alias : refund_history_aliases(request.name_lower)) {
			members.push_back("./lib/players/" + alias + ".dat");
		}
	}
}

bool refund_extract_archive_members(const fs::path& archive, const fs::path& destination,
									const char* label, const std::vector<std::string>& members) {
	if(members.empty()) {
		return true;
	}

	std::string command = "tar xzf " + refund_shell_quote(archive) + " -C " +
						  refund_shell_quote(destination);
	for(const std::string& member : members) {
		command += " ";
		command += refund_shell_quote(member);
		mudlog(LOG_PLAYERS, "do_refund: selective extract %s: %s", label, member.c_str());
	}
	mudlog(LOG_PLAYERS, "do_refund: running extract %s: %s", label, command.c_str());
	const int rc = std::system(command.c_str());
	if(rc != 0) {
		mudlog(LOG_SYSERR, "do_refund: selective extract %s failed with code %d", label, rc);
		return false;
	}
	mudlog(LOG_PLAYERS, "do_refund: extract %s completed", label);
	return true;
}

bool refund_extract_archive(const fs::path& archive, const fs::path& destination,
							const char* label) {
	const std::string command = "tar xzf " + refund_shell_quote(archive) + " -C " +
								refund_shell_quote(destination);
	mudlog(LOG_PLAYERS, "do_refund: running full extract %s: %s", label, command.c_str());
	const int rc = std::system(command.c_str());
	if(rc != 0) {
		mudlog(LOG_SYSERR, "do_refund: full extract %s failed with code %d", label, rc);
		return false;
	}
	mudlog(LOG_PLAYERS, "do_refund: full extract %s completed", label);
	return true;
}

bool refund_extract_archive_selective(const fs::path& archive, const fs::path& destination,
									  const char* label, const std::vector<std::string>& members) {
	if(refund_extract_archive_members(archive, destination, label, members)) {
		return true;
	}
	mudlog(LOG_PLAYERS, "do_refund: fallback to full extract %s", label);
	return refund_extract_archive(archive, destination, label);
}

bool refund_copy_file(const fs::path& source, const fs::path& destination,
					  const char* label, struct char_data* ch,
					  const std::string& player_name) {
	std::error_code ec;
	fs::create_directories(destination.parent_path(), ec);
	ec.clear();
	/* copy_file overwrite fallisce su dest 0444. chmod + unlink, poi scrittura nuova. */
	fs::permissions(destination,
					fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read |
						fs::perms::others_read,
					fs::perm_options::add, ec);
	ec.clear();
	fs::remove(destination, ec);
	ec.clear();

	std::ifstream in(source, std::ios::binary);
	std::ofstream out(destination, std::ios::binary | std::ios::trunc);
	if(!in || !out || !(out << in.rdbuf()) || !out.flush()) {
		std::ostringstream log;
		log << "do_refund: copy " << label << " failed from " << source.string() << " to "
			<< destination.string() << ": "
			<< (!in ? "cannot read source" : "cannot write destination");
		mudlog(LOG_SYSERR, "%s", log.str().c_str());
		std::string msg = "Errore durante il recupero del file ";
		msg += label;
		msg += " per ";
		msg += player_name;
		msg += ".\n\r";
		send_to_char(msg.c_str(), ch);
		return false;
	}

	fs::permissions(destination,
					fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read |
						fs::perms::others_read,
					fs::perm_options::replace, ec);
	{
		std::ostringstream log;
		log << "do_refund: copied " << label << " from " << source.string() << " to "
			<< destination.string();
		mudlog(LOG_PLAYERS, "%s", log.str().c_str());
	}
	return true;
}

// Dopo restore equip: evita addebito pensione da last_update del 2021 (giorni x total_cost).
void refund_reset_rent_arrears(const std::string& name_lower) {
	const fs::path rent_path = fs::path(RENT_DIR) / name_lower;
	FILE* rent_fl = std::fopen(rent_path.string().c_str(), "r+b");
	if(rent_fl == nullptr) {
		mudlog(LOG_SYSERR, "do_refund: unable to open rent file for arrears reset %s",
			   rent_path.string().c_str());
		return;
	}

	obj_file_u layout {};
	const long total_cost_offset =
		static_cast<long>(sizeof(layout.owner) + sizeof(layout.gold_left));
	const int zero_cost = 0;
	const int now = static_cast<int>(time(nullptr));
	bool reset_ok = true;

	if(std::fseek(rent_fl, total_cost_offset, SEEK_SET) != 0 ||
	   std::fwrite(&zero_cost, sizeof(zero_cost), 1, rent_fl) != 1 ||
	   std::fwrite(&now, sizeof(now), 1, rent_fl) != 1 || std::fflush(rent_fl) != 0) {
		reset_ok = false;
	}
	if(std::fclose(rent_fl) != 0) {
		reset_ok = false;
	}

	if(!reset_ok) {
		mudlog(LOG_SYSERR, "do_refund: rent arrears reset failed for %s",
			   name_lower.c_str());
	}
	else {
		mudlog(LOG_PLAYERS, "do_refund: rent arrears reset for %s", name_lower.c_str());
	}
}

bool refund_restore_from_path(const fs::path& source, const fs::path& destination,
							  const char* label, struct char_data* ch,
							  const std::string& player_name, const char* success_message) {
	std::error_code ec;
	if(!fs::is_regular_file(source, ec)) {
		mudlog(LOG_PLAYERS, "do_refund: %s file missing: %s", label, source.string().c_str());
		std::string msg = "Non ho trovato il file ";
		msg += label;
		msg += " per ";
		msg += player_name;
		msg += ".\n\r";
		send_to_char(msg.c_str(), ch);
		return false;
	}
	if(!refund_copy_file(source, destination, label, ch, player_name)) {
		return false;
	}
	std::string msg = success_message;
	msg += player_name;
	msg += " e' stato recuperato.\n\r";
	send_to_char(msg.c_str(), ch);
	return true;
}

void refund_cleanup_temp_dir(const fs::path& temp_dir) {
	std::error_code ec;
	fs::remove_all(temp_dir, ec);
	if(ec) {
		mudlog(LOG_SYSERR, "do_refund: temp directory cleanup error %s: %s",
			   temp_dir.string().c_str(), ec.message().c_str());
	}
	else {
		mudlog(LOG_PLAYERS, "do_refund: temp directory cleaned: %s", temp_dir.string().c_str());
	}
}

bool refund_file_nonempty(const fs::path& path) {
	std::error_code ec;
	return fs::is_regular_file(path, ec) && !ec && fs::file_size(path, ec) > 0 && !ec;
}

int refund_count_equipped(const obj_file_u& rent) {
	int equipped = 0;
	const int n = std::min(rent.number, MAX_OBJ_SAVE);
	for(int i = 0; i < n; ++i) {
		if(rent.objects[i].wearpos > 1) {
			++equipped;
		}
	}
	return equipped;
}

std::optional<std::pair<int, int>> refund_parse_rent_zip_sort_key(const fs::path& path) {
	if(path.extension() != ".zip") {
		return std::nullopt;
	}
	const std::string stem = path.stem().string();
	/* rentYYYYMMDD.HHMM */
	if(stem.size() != 4 + 8 + 1 + 4 || stem.compare(0, 4, "rent") != 0 || stem[12] != '.') {
		return std::nullopt;
	}
	for(size_t i = 4; i < 12; ++i) {
		if(!std::isdigit(static_cast<unsigned char>(stem[i]))) {
			return std::nullopt;
		}
	}
	for(size_t i = 13; i < stem.size(); ++i) {
		if(!std::isdigit(static_cast<unsigned char>(stem[i]))) {
			return std::nullopt;
		}
	}
	try {
		const int ymd = std::stoi(stem.substr(4, 8));
		const int hhmm = std::stoi(stem.substr(13, 4));
		return std::make_pair(ymd, hhmm);
	}
	catch(...) {
		return std::nullopt;
	}
}

std::vector<fs::path> refund_list_rent_zips_newest_first() {
	const fs::path dir(BACKUP_DIR);
	std::vector<std::pair<std::pair<int, int>, fs::path>> ranked;
	std::error_code ec;
	if(!fs::is_directory(dir, ec)) {
		mudlog(LOG_PLAYERS, "do_refund: auto backup directory missing: %s", dir.string().c_str());
		return {};
	}
	for(const fs::directory_entry& entry : fs::directory_iterator(dir, ec)) {
		if(ec || !entry.is_regular_file(ec) || ec) {
			continue;
		}
		const auto key = refund_parse_rent_zip_sort_key(entry.path());
		if(!key) {
			continue;
		}
		ranked.emplace_back(*key, entry.path());
	}
	std::sort(ranked.begin(), ranked.end(),
			  [](const auto& a, const auto& b) { return a.first > b.first; });
	std::vector<fs::path> out;
	out.reserve(ranked.size());
	for(const auto& row : ranked) {
		out.push_back(row.second);
	}
	return out;
}

bool refund_run_shell_redirect(const std::string& command) {
	const int rc = std::system(command.c_str());
	return rc == 0;
}

enum class RefundZipKind { DirectRent, NestedTar, NestedTarGz, TarGzAsZip, Unknown };

struct RefundZipInfo {
	RefundZipKind kind = RefundZipKind::Unknown;
	std::string nested_tar; /* es. backup-rent.tar / backup-rent.tar.gz */
};

RefundZipInfo refund_detect_zip_kind_uncached(const fs::path& archive) {
	RefundZipInfo info;
	/* -Z1: solo nomi membri. head evita di scorrere zip enormi. */
	const std::string cmd =
		"unzip -Z1 " + refund_shell_quote(archive) + " 2>/dev/null | head -n 40";
	FILE* pipe = popen(cmd.c_str(), "r");
	if(!pipe) {
		return info;
	}

	char line[512];
	bool saw_lib_rent = false;
	while(fgets(line, sizeof(line), pipe) != nullptr) {
		std::string entry(line);
		while(!entry.empty() && (entry.back() == '\n' || entry.back() == '\r')) {
			entry.pop_back();
		}
		if(entry.empty()) {
			continue;
		}
		if(entry.find("lib/rent/") != std::string::npos ||
		   entry.find("lib/players/") != std::string::npos) {
			saw_lib_rent = true;
		}
		const bool is_tgz =
			(entry.size() >= 7 && entry.compare(entry.size() - 7, 7, ".tar.gz") == 0) ||
			(entry.size() >= 4 && entry.compare(entry.size() - 4, 4, ".tgz") == 0);
		const bool is_tar =
			!is_tgz && entry.size() >= 4 && entry.compare(entry.size() - 4, 4, ".tar") == 0;
		if(is_tgz && info.nested_tar.empty()) {
			info.nested_tar = entry;
			info.kind = RefundZipKind::NestedTarGz;
		}
		else if(is_tar && info.nested_tar.empty()) {
			info.nested_tar = entry;
			info.kind = RefundZipKind::NestedTar;
		}
	}
	pclose(pipe);

	if(saw_lib_rent) {
		info.kind = RefundZipKind::DirectRent;
		info.nested_tar.clear();
		return info;
	}
	if(info.kind == RefundZipKind::NestedTar || info.kind == RefundZipKind::NestedTarGz) {
		return info;
	}
	/* Nessun membro riconosciuto: spesso e' un tar.gz rinominato .zip. */
	info.kind = RefundZipKind::TarGzAsZip;
	return info;
}

const RefundZipInfo& refund_detect_zip_kind(const fs::path& archive) {
	static std::unordered_map<std::string, RefundZipInfo> cache;
	std::error_code ec;
	const fs::path resolved = fs::weakly_canonical(archive, ec);
	const std::string key = ec ? archive.string() : resolved.string();
	const auto it = cache.find(key);
	if(it != cache.end()) {
		return it->second;
	}
	RefundZipInfo info = refund_detect_zip_kind_uncached(archive);
	mudlog(LOG_PLAYERS, "do_refund: zip kind %s -> %d (%s)", archive.filename().string().c_str(),
		   static_cast<int>(info.kind), info.nested_tar.c_str());
	return cache.emplace(key, std::move(info)).first->second;
}

bool refund_try_extract_lib_member(const fs::path& archive, const std::string& under_lib,
									const fs::path& dest) {
	std::error_code ec;
	fs::create_directories(dest.parent_path(), ec);
	ec.clear();
	fs::remove(dest, ec);

	const std::string member = "lib/" + under_lib;
	const std::string member_dot = "./lib/" + under_lib;
	const RefundZipInfo& info = refund_detect_zip_kind(archive);

	auto try_cmd = [&](const std::string& cmd) {
		if(refund_run_shell_redirect(cmd) && refund_file_nonempty(dest)) {
			return true;
		}
		fs::remove(dest, ec);
		return false;
	};

	if(info.kind == RefundZipKind::DirectRent) {
		std::string cmd = "unzip -p " + refund_shell_quote(archive) + " " +
						  refund_shell_quote(member) + " > " + refund_shell_quote(dest) +
						  " 2>/dev/null";
		if(try_cmd(cmd)) {
			return true;
		}
		cmd = "unzip -p " + refund_shell_quote(archive) + " " + refund_shell_quote(member_dot) +
			  " > " + refund_shell_quote(dest) + " 2>/dev/null";
		return try_cmd(cmd);
	}

	if(info.kind == RefundZipKind::NestedTar || info.kind == RefundZipKind::NestedTarGz) {
		const std::string tar_member =
			!info.nested_tar.empty()
				? info.nested_tar
				: (info.kind == RefundZipKind::NestedTarGz ? "backup-rent.tar.gz"
														   : "backup-rent.tar");
		const bool gzipped = info.kind == RefundZipKind::NestedTarGz;
		std::string cmd = "unzip -p " + refund_shell_quote(archive) + " " +
						  refund_shell_quote(tar_member) + " 2>/dev/null | tar ";
		cmd += gzipped ? "xzOf - " : "xf - -O ";
		cmd += refund_shell_quote(member_dot);
		cmd += " > " + refund_shell_quote(dest) + " 2>/dev/null";
		if(try_cmd(cmd)) {
			return true;
		}
		cmd = "unzip -p " + refund_shell_quote(archive) + " " + refund_shell_quote(tar_member) +
			  " 2>/dev/null | tar ";
		cmd += gzipped ? "xzOf - " : "xf - -O ";
		cmd += refund_shell_quote(member);
		cmd += " > " + refund_shell_quote(dest) + " 2>/dev/null";
		return try_cmd(cmd);
	}

	std::string cmd = "tar xzOf " + refund_shell_quote(archive) + " " +
					  refund_shell_quote(member_dot) + " > " + refund_shell_quote(dest) +
					  " 2>/dev/null";
	if(try_cmd(cmd)) {
		return true;
	}
	cmd = "tar xzOf " + refund_shell_quote(archive) + " " + refund_shell_quote(member) + " > " +
		  refund_shell_quote(dest) + " 2>/dev/null";
	return try_cmd(cmd);
}

bool refund_try_extract_lib_member_aliased(const fs::path& archive, const std::string& prefix,
										   const std::string& suffix, const std::string& name_lower,
										   const fs::path& dest, bool fix_dat, bool fix_rent) {
	for(const std::string& alias : refund_history_aliases(name_lower)) {
		if(refund_try_extract_lib_member(archive, prefix + alias + suffix, dest)) {
			if(alias != name_lower) {
				mudlog(LOG_PLAYERS, "do_refund: extracted historical name %s as %s", alias.c_str(),
					   name_lower.c_str());
			}
			refund_fix_extracted_aliases(dest, name_lower, fix_dat, fix_rent);
			return true;
		}
	}
	return false;
}

bool refund_try_extract_rent_member(const fs::path& archive, const std::string& name_lower,
									const fs::path& dest) {
	std::string stem = name_lower;
	std::string suffix;
	const std::string aux = ".aux";
	const bool is_aux =
		stem.size() > aux.size() && stem.compare(stem.size() - aux.size(), aux.size(), aux) == 0;
	if(is_aux) {
		stem = stem.substr(0, stem.size() - aux.size());
		suffix = aux;
	}
	return refund_try_extract_lib_member_aliased(archive, "rent/", suffix, stem, dest, false,
												 !is_aux);
}

bool refund_promote_extracted(const fs::path& wanted, const std::string& name_lower,
							  const std::function<fs::path(const std::string&)>& path_for, bool fix_dat,
							  bool fix_rent) {
	const auto aliases = refund_history_aliases(name_lower);
	if(!refund_file_nonempty(wanted)) {
		for(const std::string& alias : aliases) {
			if(alias == name_lower) {
				continue;
			}
			const fs::path src = path_for(alias);
			std::error_code ec;
			if(!refund_file_nonempty(src)) {
				continue;
			}
			fs::create_directories(wanted.parent_path(), ec);
			fs::rename(src, wanted, ec);
			if(ec) {
				mudlog(LOG_SYSERR, "do_refund: cannot move historical %s -> %s: %s",
					   src.string().c_str(), wanted.string().c_str(), ec.message().c_str());
				return false;
			}
			mudlog(LOG_PLAYERS, "do_refund: moved historical extract %s -> %s",
				   src.string().c_str(), wanted.string().c_str());
			break;
		}
	}
	if(refund_file_nonempty(wanted)) {
		refund_fix_extracted_aliases(wanted, name_lower, fix_dat, fix_rent);
		return true;
	}
	return false;
}

std::optional<fs::path> refund_matching_pg_zip(const fs::path& rent_zip) {
	const std::string name = rent_zip.filename().string();
	if(name.size() < 5 || name.compare(0, 4, "rent") != 0) {
		return std::nullopt;
	}
	const fs::path pg = rent_zip.parent_path() / ("pg" + name.substr(4));
	std::error_code ec;
	if(fs::is_regular_file(pg, ec) && !ec) {
		return pg;
	}
	return std::nullopt;
}

std::optional<RefundAutoHit> refund_hit_from_zip(const fs::path& zip, const RefundRequest& request,
												   const fs::path& extract_path) {
	if(!refund_try_extract_rent_member(zip, request.name_lower, extract_path)) {
		return std::nullopt;
	}

	obj_file_u rent {};
	if(!legacy_load_rent_file_path(extract_path.string().c_str(), rent)) {
		mudlog(LOG_PLAYERS, "do_refund: auto skip unreadable rent in %s",
			   zip.filename().string().c_str());
		std::error_code ec;
		fs::remove(extract_path, ec);
		return std::nullopt;
	}

	const int equipped = refund_count_equipped(rent);
	mudlog(LOG_PLAYERS, "do_refund: auto candidate %s items=%d equipped=%d",
		   zip.filename().string().c_str(), rent.number, equipped);
	if(equipped <= 0) {
		std::error_code ec;
		fs::remove(extract_path, ec);
		return std::nullopt;
	}

	RefundAutoHit hit;
	hit.zip_path = zip;
	hit.extracted_rent = extract_path;
	hit.equipped = equipped;
	hit.total_items = rent.number;
	if(const auto key = refund_parse_rent_zip_sort_key(zip)) {
		hit.ymd = key->first;
		hit.hhmm = key->second;
	}
	return hit;
}

const RefundLastDressedRow* refund_lookup_last_dressed(const std::string& name_lower) {
	const auto* begin = std::begin(kRefundLastDressed);
	const auto* end = std::end(kRefundLastDressed);
	const auto it = std::lower_bound(
		begin, end, name_lower, [](const RefundLastDressedRow& row, const std::string& n) {
			return std::strcmp(row.name, n.c_str()) < 0;
		});
	if(it != end && name_lower == it->name) {
		return it;
	}
	return nullptr;
}

std::optional<RefundAutoHit> refund_find_auto_equip(const RefundRequest& request,
													const fs::path& temp_dir) {
	const fs::path extract_path = temp_dir / "lib" / "rent" / request.name_lower;

	const RefundLastDressedRow* row = refund_lookup_last_dressed(request.name_lower);
	if(!row) {
		for(const std::string& alias : refund_history_aliases(request.name_lower)) {
			row = refund_lookup_last_dressed(alias);
			if(row) {
				mudlog(LOG_PLAYERS, "do_refund: auto index via history %s -> %s", alias.c_str(),
					   row->zip_name);
				break;
			}
		}
	}
	if(row) {
		const fs::path zip = fs::path(BACKUP_DIR) / row->zip_name;
		mudlog(LOG_PLAYERS, "do_refund: auto index %s -> %s", request.name_lower.c_str(),
			   row->zip_name);
		if(const std::optional<RefundAutoHit> hit = refund_hit_from_zip(zip, request, extract_path)) {
			return hit;
		}
		mudlog(LOG_PLAYERS, "do_refund: auto index zip missing or empty, scanning");
	}

	const std::vector<fs::path> zips = refund_list_rent_zips_newest_first();
	if(zips.empty()) {
		return std::nullopt;
	}

	mudlog(LOG_PLAYERS, "do_refund: auto scanning %d rent zip(s) for %s",
		   static_cast<int>(zips.size()), request.name_lower.c_str());

	for(const fs::path& zip : zips) {
		if(const std::optional<RefundAutoHit> hit = refund_hit_from_zip(zip, request, extract_path)) {
			return hit;
		}
	}

	return std::nullopt;
}

std::string refund_stamp_string(int ymd, int hhmm) {
	if(ymd <= 0) {
		return "(data sconosciuta)";
	}
	std::ostringstream os;
	os << std::setfill('0') << std::setw(4) << (ymd / 10000) << '-' << std::setw(2)
	   << ((ymd / 100) % 100) << '-' << std::setw(2) << (ymd % 100) << ' ' << std::setw(2)
	   << (hhmm / 100) << ':' << std::setw(2) << (hhmm % 100);
	return os.str();
}

bool refund_apply_auto_equip(struct char_data* ch, const RefundRequest& request,
							 const RefundAutoHit& hit) {
	obj_file_u rent {};
	if(!legacy_load_rent_file_path(hit.extracted_rent.string().c_str(), rent)) {
		send_to_char("Ho trovato lo zip ma non riesco a leggere il rent estratto.\n\r", ch);
		return false;
	}

	const bool want_pg = refund_wants_pg(request.type_flags);
	const bool want_aux = refund_wants_achie(request.type_flags);
	const std::string stamp = refund_stamp_string(hit.ymd, hit.hhmm);

	bool eq_ok = false;
	if(toon_is_migrated_by_name(request.name.c_str()) && !want_pg) {
		if(!save_rent_mysql(request.name.c_str(), rent)) {
			send_to_char("Errore durante il restore MySQL dell'inventario.\n\r", ch);
			mudlog(LOG_SYSERR, "do_refund: auto save_rent_mysql failed for %s",
				   request.name.c_str());
			return false;
		}
		eq_ok = true;
	}
	else {
		eq_ok = refund_restore_from_path(hit.extracted_rent,
										   fs::path(RENT_DIR) / request.name_lower, "equipaggiamento",
										   ch, request.name, "Il file dell'equipaggiamento di ");
		if(eq_ok) {
			refund_reset_rent_arrears(request.name_lower);
		}
	}
	if(!eq_ok) {
		return false;
	}

	bool aux_ok = !want_aux;
	if(want_aux) {
		const fs::path aux_tmp =
			hit.extracted_rent.parent_path() / (request.name_lower + ".aux");
		if(refund_try_extract_rent_member(hit.zip_path, request.name_lower + ".aux", aux_tmp)) {
			aux_ok = refund_restore_from_path(
				aux_tmp, fs::path(RENT_DIR) / (request.name_lower + ".aux"), "achievements", ch,
				request.name, "Il file degli achievements di ");
		}
		else {
			send_to_char("Nessun .aux in questo backup rent; achievements non toccati.\n\r", ch);
			mudlog(LOG_PLAYERS, "do_refund: auto no .aux in %s for %s",
				   hit.zip_path.filename().string().c_str(), request.name.c_str());
			aux_ok = true;
		}
	}

	bool pg_ok = !want_pg;
	bool imported = false;
	if(want_pg) {
		const std::optional<fs::path> pg_zip = refund_matching_pg_zip(hit.zip_path);
		if(!pg_zip) {
			send_to_char("Nessun zip pg gemello (stessa data/ora); .dat non restaurato.\n\r", ch);
			mudlog(LOG_PLAYERS, "do_refund: auto missing pg zip sibling of %s",
				   hit.zip_path.filename().string().c_str());
			pg_ok = true;
		}
		else {
			const fs::path pg_tmp =
				hit.extracted_rent.parent_path().parent_path() / "players" /
				(request.name_lower + ".dat");
			if(!refund_try_extract_lib_member_aliased(*pg_zip, "players/", ".dat",
												  request.name_lower, pg_tmp, true, false)) {
				send_to_char("Ho il zip pg ma non il .dat del personaggio.\n\r", ch);
				mudlog(LOG_PLAYERS, "do_refund: auto no .dat in %s",
					   pg_zip->filename().string().c_str());
				pg_ok = true;
			}
			else {
				pg_ok = refund_restore_from_path(
					pg_tmp, fs::path(PLAYERS_DIR) / (request.name_lower + ".dat"),
					"dati del personaggio", ch, request.name,
					"Il file dei dati del personaggio di ");
			}
		}
	}

	if(eq_ok && want_pg && toon_is_migrated_by_name(request.name.c_str())) {
		const fs::path live_dat = fs::path(PLAYERS_DIR) / (request.name_lower + ".dat");
		std::error_code ec;
		if(fs::is_regular_file(live_dat, ec)) {
			LegacyImportReport rep {};
			if(legacy_import_character_mysql(request.name_lower.c_str(), rep)) {
				imported = true;
				send_to_char("MySQL (character_*) riallineato dal backup.\n\r", ch);
				mudlog(LOG_PLAYERS, "do_refund: auto legacyimport OK for %s: %s",
					   request.name.c_str(), rep.message.c_str());
			}
			else {
				send_to_char("Eq/file copiati ma import MySQL fallito; vedi log.\n\r", ch);
				mudlog(LOG_SYSERR, "do_refund: auto legacyimport failed for %s: %s",
					   request.name.c_str(), rep.message.c_str());
			}
		}
		else if(!save_rent_mysql(request.name.c_str(), rent)) {
			send_to_char("Eq su disco ok, ma MySQL inventario non aggiornato.\n\r", ch);
			return false;
		}
	}

	std::ostringstream msg;
	msg << "Refund auto OK: " << request.name << "  data $c0009" << stamp
		<< "$c0007  file $c0009" << hit.zip_path.filename().string() << "$c0007 (indossati="
		<< hit.equipped << ", oggetti=" << hit.total_items << ").\n\r";
	send_to_char(msg.str().c_str(), ch);

	std::ostringstream log;
	log << GET_NAME(ch) << " auto-refunded " << request.name << " from "
		<< hit.zip_path.filename().string() << " stamp=" << stamp << " eq=" << hit.equipped << '/'
		<< hit.total_items << " aux=" << (aux_ok ? "ok" : "fail") << " pg="
		<< (pg_ok ? "ok" : "fail") << " import=" << (imported ? "yes" : "no");
	mudlog(LOG_PLAYERS, "%s", log.str().c_str());
	return eq_ok;
}

} // namespace

// sintassi: refund nome_pg data(aaaammgg) orario(m/p/s) all/eq/pg/achie
//           refund nome_pg death [N [pg]]
//           refund nome_pg rent
//           refund nome_pg scrap [N N ...]
//           refund nome_pg auto [eq|all]
ACTION_FUNC(do_refund) {
	if(ch == nullptr || cmd == 0) {
		return;
	}

	RefundRequest request;
	if(!refund_parse_request(arg, ch, request)) {
		return;
	}

	if(!refund_verify_toon_exists(ch, request.name)) {
		return;
	}

	if(request.sql_direct) {
		refund_handle_sql(ch, request);
		return;
	}

	/* Backup e auto riscrivono file e DB del pg: col pg collegato il prossimo
	 * salvataggio li sovrascriverebbe. */
	{
		struct char_data* online = nullptr;
		if(refund_presence(request.name, online) != RefundPresence::Offline) {
			refund_send_must_quit(ch, "i refund da backup riscrivono file e DB del pg");
			mudlog(LOG_PLAYERS, "do_refund: backup refund refused, %s is connected",
				   request.name.c_str());
			return;
		}
	}

	if(request.auto_mode) {
		const char* god_name = GET_NAME(ch) != nullptr ? GET_NAME(ch) : "refund";
		const fs::path temp_dir = std::string(god_name) + "BackupAuto";
		std::error_code ec;
		fs::remove_all(temp_dir, ec);
		ec.clear();
		fs::create_directories(temp_dir, ec);
		if(ec) {
			mudlog(LOG_SYSERR, "do_refund: unable to create auto temp dir %s: %s",
				   temp_dir.string().c_str(), ec.message().c_str());
			send_to_char("Non riesco a creare la directory temporanea per il refund auto.\n\r", ch);
			return;
		}

		send_to_char("Cerco l'ultimo backup rent con equip indossato"
					 " (poi pg e .aux stessa data, se richiesti)...\n\r",
					 ch);
		const std::optional<RefundAutoHit> hit = refund_find_auto_equip(request, temp_dir);
		if(!hit) {
			send_to_char("Nessun backup rent con equip indossato (wear_pos>1) trovato.\n\r", ch);
			mudlog(LOG_PLAYERS, "do_refund: auto found no equipped rent for %s",
				   request.name.c_str());
			refund_cleanup_temp_dir(temp_dir);
			return;
		}

		const std::string stamp = refund_stamp_string(hit->ymd, hit->hhmm);
		std::ostringstream found;
		found << "Trovato: $c0009" << hit->zip_path.filename().string() << "$c0007  data $c0009"
			  << stamp << "$c0007 (indossati=" << hit->equipped << ", oggetti=" << hit->total_items
			  << "). Applico...\n\r";
		send_to_char(found.str().c_str(), ch);

		refund_apply_auto_equip(ch, request, *hit);
		refund_cleanup_temp_dir(temp_dir);
		return;
	}

	bool eq_restored_from_db = false;
	if(refund_wants_eq(request.type_flags)) {
		long long from_epoch = 0;
		long long to_epoch = 0;
		if(!refund_build_sql_window(request, from_epoch, to_epoch)) {
			mudlog(LOG_SYSERR, "do_refund: invalid SQL time window for %s (%s)",
				   request.name.c_str(), request.date.c_str());
		}
		else {
			std::string matched_cause;
			if(refund_restore_inventory_mysql(request.name.c_str(), from_epoch, to_epoch,
											  &matched_cause)) {
				eq_restored_from_db = true;
				mudlog(LOG_PLAYERS, "do_refund: SQL restore inventory OK for %s (cause=%s)",
					   request.name.c_str(), matched_cause.c_str());
				std::string msg = "Refund SQL inventario (";
				msg += matched_cause;
				msg += ") completato per la finestra richiesta.\n\r";
				send_to_char(msg.c_str(), ch);
			}
		}
	}

	const char* god_name = GET_NAME(ch) != nullptr ? GET_NAME(ch) : "refund";
	const fs::path temp_dir = std::string(god_name) + "Backup";
	std::error_code ec;
	fs::remove_all(temp_dir, ec);
	ec.clear();
	fs::create_directories(temp_dir, ec);
	if(ec) {
		mudlog(LOG_SYSERR, "do_refund: unable to create temp directory %s: %s",
			   temp_dir.string().c_str(), ec.message().c_str());
		send_to_char("Non riesco a creare la directory temporanea per il refund.\n\r", ch);
		return;
	}
	mudlog(LOG_PLAYERS, "do_refund: temp directory: %s", temp_dir.string().c_str());

	const bool need_rent_archive =
		refund_wants_rent_archive(request.type_flags) &&
		!(eq_restored_from_db && !refund_wants_achie(request.type_flags));
	if(need_rent_archive) {
		mudlog(LOG_PLAYERS, "do_refund: searching RENT/ACHIE backup files");
		const std::optional<fs::path> rent_archive = refund_find_backup_zip("rent", request);
		if(!rent_archive) {
			send_to_char("Non riesco a trovare il file di backup rent per questa data ed orario.\n\r", ch);
			refund_cleanup_temp_dir(temp_dir);
			return;
		}
		std::vector<std::string> rent_members;
		refund_collect_rent_members(request, rent_members);
		send_to_char("Ok. I files di rent sono stati copiati nella directory temporanea.\n\r", ch);
		if(!refund_extract_archive_selective(*rent_archive, temp_dir, "RENT", rent_members)) {
			send_to_char("Errore durante l'estrazione del backup rent.\n\r", ch);
			refund_cleanup_temp_dir(temp_dir);
			return;
		}
	}

	if(refund_wants_pg_archive(request.type_flags)) {
		mudlog(LOG_PLAYERS, "do_refund: searching PG backup files");
		const std::optional<fs::path> pg_archive = refund_find_backup_zip("pg", request);
		if(!pg_archive) {
			send_to_char("Non riesco a trovare il file di backup pg per questa data ed orario.\n\r", ch);
			refund_cleanup_temp_dir(temp_dir);
			return;
		}
		std::vector<std::string> pg_members;
		refund_collect_pg_members(request, pg_members);
		send_to_char("Ok. I files dei pg sono stati copiati nella directory temporanea.\n\r", ch);
		if(!refund_extract_archive_selective(*pg_archive, temp_dir, "PG", pg_members)) {
			send_to_char("Errore durante l'estrazione del backup pg.\n\r", ch);
			refund_cleanup_temp_dir(temp_dir);
			return;
		}
	}

	const fs::path rent_file = temp_dir / "lib" / "rent" / request.name_lower;
	const fs::path pg_file = temp_dir / "lib" / "players" / (request.name_lower + ".dat");
	const fs::path aux_file = temp_dir / "lib" / "rent" / (request.name_lower + ".aux");
	refund_promote_extracted(
		rent_file, request.name_lower,
		[&](const std::string& alias) { return temp_dir / "lib" / "rent" / alias; }, false, true);
	refund_promote_extracted(
		pg_file, request.name_lower,
		[&](const std::string& alias) { return temp_dir / "lib" / "players" / (alias + ".dat"); },
		true, false);
	refund_promote_extracted(
		aux_file, request.name_lower,
		[&](const std::string& alias) { return temp_dir / "lib" / "rent" / (alias + ".aux"); },
		false, false);

	bool ok = true;
	if(refund_wants_eq(request.type_flags) && !eq_restored_from_db) {
		const bool restored = refund_restore_from_path(
			rent_file, fs::path(RENT_DIR) / request.name_lower, "equipaggiamento", ch, request.name,
			"Il file dell'equipaggiamento di ");
		ok = restored && ok;
		if(restored) {
			refund_reset_rent_arrears(request.name_lower);
			mudlog(LOG_PLAYERS, "%s has refunded equipment's file on %s.",
				   GET_NAME(ch), request.name.c_str());
		}
	}

	if(refund_wants_pg(request.type_flags)) {
		const bool restored = refund_restore_from_path(
			pg_file, fs::path(PLAYERS_DIR) / (request.name_lower + ".dat"), "dati del personaggio", ch,
			request.name, "Il file dei dati del personaggio di ");
		ok = restored && ok;
		if(restored) {
			mudlog(LOG_PLAYERS, "%s has refunded data's file on %s.",
				   GET_NAME(ch), request.name.c_str());
		}
	}

	if(refund_wants_achie(request.type_flags)) {
		const bool restored = refund_restore_from_path(
			aux_file, fs::path(RENT_DIR) / (request.name_lower + ".aux"), "achievements", ch,
			request.name, "Il file degli achievements di ");
		ok = restored && ok;
		if(restored) {
			mudlog(LOG_PLAYERS, "%s has refunded achievements' file on %s.",
				   GET_NAME(ch), request.name.c_str());
		}
	}

	if(ok && IS_SET(request.type_flags, REFUND_ALL)) {
		std::string msg = "Il refund di ";
		msg += request.name;
		msg += " e' andato a buon fine, tutti i file sono stati copiati.\n\r";
		send_to_char(msg.c_str(), ch);
		mudlog(LOG_PLAYERS, "All the files are refunded on %s.", request.name.c_str());
	}

	refund_cleanup_temp_dir(temp_dir);

	return;
}

namespace {

struct EditPoolPending {
	std::string target_name;
	EditPoolField field = EditPoolField::Hp;
	bool on_over = false;
	bool is_refund = false; /* true: togliere over -> rimborso */
	int requested = 0;
	int applied = 0; /* signed: +aumenta listino, -diminuisce */
	int overflow = 0;
	long long cost_xp = 0;
	int cost_pq = 0;
	long long cost_gold = 0;
	bool free_edit = false; /* target >= DIO_MINORE: no addebito listino */
};

std::unordered_map<struct char_data*, EditPoolPending> g_editpool_pending;

[[nodiscard]] std::optional<EditPoolField> parse_edit_pool_field(
	std::string_view tok) {
	if(tok.empty()) {
		return std::nullopt;
	}
	std::string lower(tok);
	for(char& c : lower) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	const char* s = lower.c_str();
	if(is_abbrev(s, "hp") || is_abbrev(s, "hit") || is_abbrev(s, "hits")) {
		return EditPoolField::Hp;
	}
	if(is_abbrev(s, "mana")) {
		return EditPoolField::Mana;
	}
	if(is_abbrev(s, "move") || is_abbrev(s, "mov")) {
		return EditPoolField::Move;
	}
	if(is_abbrev(s, "hpregen") || is_abbrev(s, "hitregen") ||
	   is_abbrev(s, "hpr")) {
		return EditPoolField::HpRegen;
	}
	if(is_abbrev(s, "manaregen") || is_abbrev(s, "manar")) {
		return EditPoolField::ManaRegen;
	}
	if(is_abbrev(s, "moveregen") || is_abbrev(s, "movregen") ||
	   is_abbrev(s, "mover")) {
		return EditPoolField::MoveRegen;
	}
	if(is_abbrev(s, "spellfail") || is_abbrev(s, "fail") ||
	   is_abbrev(s, "sf")) {
		return EditPoolField::Spellfail;
	}
	if(is_abbrev(s, "dispel_bonus") || is_abbrev(s, "dispelbonus") ||
	   is_abbrev(s, "dispel") || lower == "db") {
		return EditPoolField::DispelBonus;
	}
	/* Resistenze: nome esatto (niente abbreviazioni, troppe collisioni). */
	for(std::size_t i = 0; i < kEditPoolResistTypes.size(); ++i) {
		const EditPoolResistType& rt = kEditPoolResistTypes[i];
		if(lower == rt.token || lower == rt.field || lower == rt.code) {
			return edit_pool_resist_field(i);
		}
	}
	return std::nullopt;
}

[[nodiscard]] const char* edit_pool_field_name(EditPoolField field) noexcept {
	if(const EditPoolResistType* rt = edit_pool_resist_type(field)) {
		return rt->field.data(); /* literal: terminato da NUL */
	}
	switch(field) {
	case EditPoolField::Hp:
		return "hp";
	case EditPoolField::Mana:
		return "mana";
	case EditPoolField::Move:
		return "move";
	case EditPoolField::HpRegen:
		return "hpregen";
	case EditPoolField::ManaRegen:
		return "manaregen";
	case EditPoolField::MoveRegen:
		return "moveregen";
	case EditPoolField::Spellfail:
		return "spellfail";
	case EditPoolField::DispelBonus:
		return "dispel_bonus";
	}
	return "?";
}

[[nodiscard]] sh_int& edit_pool_active_ref(struct char_data& ch, EditPoolField field) {
	if(const EditPoolResistType* rt = edit_pool_resist_type(field)) {
		const int slot = edit_pool_resist_slot(rt->bit);
		return ch.edit_resistance[static_cast<std::size_t>(std::max(0, slot))];
	}
	switch(field) {
	case EditPoolField::Hp:
		return ch.edit_pool.edit_hp;
	case EditPoolField::Mana:
		return ch.edit_pool.edit_mana;
	case EditPoolField::Move:
		return ch.edit_pool.edit_move;
	case EditPoolField::HpRegen:
		return ch.edit_pool.edit_hp_regen;
	case EditPoolField::ManaRegen:
		return ch.edit_pool.edit_mana_regen;
	case EditPoolField::MoveRegen:
		return ch.edit_pool.edit_move_regen;
	case EditPoolField::Spellfail:
		return ch.edit_spellfail;
	case EditPoolField::DispelBonus:
		return ch.overedit_dispel_bonus;
	}
	return ch.edit_pool.edit_hp;
}

[[nodiscard]] sh_int& edit_pool_over_ref(struct char_data& ch, EditPoolField field) {
	if(const EditPoolResistType* rt = edit_pool_resist_type(field)) {
		const int slot = edit_pool_resist_slot(rt->bit);
		return ch.overedit_resistance[static_cast<std::size_t>(std::max(0, slot))];
	}
	switch(field) {
	case EditPoolField::Hp:
		return ch.edit_pool.overedit_hp;
	case EditPoolField::Mana:
		return ch.edit_pool.overedit_mana;
	case EditPoolField::Move:
		return ch.edit_pool.overedit_move;
	case EditPoolField::HpRegen:
		return ch.edit_pool.overedit_hp_regen;
	case EditPoolField::ManaRegen:
		return ch.edit_pool.overedit_mana_regen;
	case EditPoolField::MoveRegen:
		return ch.edit_pool.overedit_move_regen;
	case EditPoolField::Spellfail:
		return ch.overedit_spellfail;
	case EditPoolField::DispelBonus:
		return ch.overedit_dispel_bonus;
	}
	return ch.edit_pool.overedit_hp;
}

[[nodiscard]] const char* editpool_listino_code(EditPoolField field) noexcept {
	if(const EditPoolResistType* rt = edit_pool_resist_type(field)) {
		return rt->code.data(); /* literal: terminato da NUL */
	}
	switch(field) {
	case EditPoolField::Hp:
		return "hit";
	case EditPoolField::Mana:
		return "mana";
	case EditPoolField::Move:
		return "move";
	case EditPoolField::HpRegen:
		return "hit_regen";
	case EditPoolField::ManaRegen:
		return "mana_regen";
	case EditPoolField::MoveRegen:
		return "move_regen";
	case EditPoolField::Spellfail:
		return "spellfail";
	case EditPoolField::DispelBonus:
		return "dispel_bonus";
	}
	return "hit";
}

/** Moltiplicatore listino mono/bi/tri (regole edit_listino). */
[[nodiscard]] double editpool_class_mult(struct char_data* vict) noexcept {
	if(vict == nullptr) {
		return 1.0;
	}
	return edit_listino_class_mult(HowManyClasses(vict));
}

} // namespace

/**
 * Costo sulle unita' applicate (il seed del listino e' il prezzo base = tabella / 1.5):
 * - il giocatore paga sempre base x artifact_mult (1.5) nell'editpool
 * - XP: (base x 1.5 x mult) / n_classi, scalati A OGNI classe
 *   (totale = valore x n_classi)
 * - rune: ceil(base x 1.5)  - mai x mult classi, mai /n_classi
 * mult: mono 1.0, bi kObjValueClassMultBi, tri kObjValueClassMultTri.
 */
std::pair<long, int> editpool_cost_for_units_n(EditPoolField field, int units,
											   int n_classes) {
	const EditListinoCost c = edit_listino_normal_cost(
		editpool_listino_code(field), units, n_classes);
	long xp = static_cast<long>(c.xp);
	if(c.xp > static_cast<long long>(std::numeric_limits<long>::max())) {
		xp = std::numeric_limits<long>::max();
	}
	return {std::max(0L, xp), std::max(0, c.rune)};
}

namespace {

/** Costo listino edit pool su vict (classi dal PG; nullptr -> mono). */
[[nodiscard]] std::pair<long, int>
editpool_cost_for_units(EditPoolField field, int units, struct char_data* vict) {
	int n_classes = 1;
	if(vict != nullptr) {
		n_classes = std::max(1, HowManyClasses(vict));
	}
	return editpool_cost_for_units_n(field, units, n_classes);
}

void send_editpool_usage(struct char_data* ch) {
	std::ostringstream os;
	os << "Uso:\n\r"
	   << "  editpool <nome>\n\r"
	   << "  editpool <nome> <campo> <n>          (n!=0, delta listino)\n\r"
	   << "  editpool <nome> over <campo> <n>     (+ over se cap>0; - rimborso)\n\r"
	   << "  editpool ok xp|rune|misto <xp%> <rune%>\n\r"
	   << "  editpool ok                          (solo se edit gratis, liv>=53)\n\r"
	   << "  editpool no\n\r"
	   << "Campi: hp mana move hpregen manaregen moveregen spellfail dispel_bonus\n\r"
	   << "       res_<tipo> (o solo <tipo>): resistenza, cap listino tipico 50;\n\r"
	   << "       drain/poison/charm: over fino a 50 (effettivo 100 = edit+over)\n\r"
	   << "Cap listino: hp " << edit_listino_cap_pc("hit")
	   << ", mana " << edit_listino_cap_pc("mana")
	   << ", move " << edit_listino_cap_pc("move")
	   << ", hpregen " << edit_listino_cap_pc("hit_regen")
	   << ", manaregen " << edit_listino_cap_pc("mana_regen")
	   << ", moveregen " << edit_listino_cap_pc("move_regen")
	   << ", spellfail " << edit_listino_cap_pc("spellfail")
	   << " (over " << edit_listino_over_cap("spellfail") << ")"
	   << ", dispel_bonus (over " << edit_listino_over_cap("dispel_bonus") << ").\n\r";
	os << "Resistenze in vendita:";
	bool any_res = false;
	for(const EditPoolResistType& rt : kEditPoolResistTypes) {
		if(!edit_pool_resist_on_sale(rt)) {
			continue;
		}
		any_res = true;
		const int cap = std::clamp(edit_listino_cap_pc(std::string(rt.code).c_str()), 0,
								   edit_pool_resist_pc_cap(rt.bit));
		const int oc = edit_listino_over_cap(std::string(rt.code).c_str());
		os << ' ' << rt.token << ' ' << cap;
		if(oc > 0) {
			os << "(over " << oc << ')';
		}
	}
	if(!any_res) {
		os << " nessuna (righe resist_* spente nel listino)";
	}
	os << ".\n\r";
	send_to_char(os.str().c_str(), ch);
}

void send_editpool_show(struct char_data* ch, struct char_data* vict) {
	const auto& p = vict->edit_pool;
	boost::format fmt(
		"$c0005Edit pool di $c0015%s$c0005 (migrated=%d):\n\r"
		"  hp        [$c0014%3d$c0005/$c0015%-3d$c0005] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]\n\r"
		"  mana      [$c0014%3d$c0005/$c0015%-3d$c0005] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]\n\r"
		"  move      [$c0014%3d$c0005/$c0015%-3d$c0005] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]\n\r"
		"  hpregen   [$c0014%3d$c0005/$c0015%-3d$c0005] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]\n\r"
		"  manaregen [$c0014%3d$c0005/$c0015%-3d$c0005] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]\n\r"
		"  moveregen [$c0014%3d$c0005/$c0015%-3d$c0005] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]\n\r"
		"  spellfail [$c0014%3d$c0005/$c0015%-3d$c0005] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]\n\r"
		"  dispel    [   -   ] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]\n\r"
		"$c0005Hit/Mana/Move attuali: $c0014%d$c0005/$c0015%d$c0005  "
		"$c0014%d$c0005/$c0015%d$c0005  $c0014%d$c0005/$c0015%d$c0007\n\r");
	fmt % GET_NAME(vict) % static_cast<int>(p.migrated) %
		p.edit_hp % edit_pool_field_cap(EditPoolField::Hp) % p.overedit_hp %
			edit_listino_over_cap("hit") %
		p.edit_mana % edit_pool_field_cap(EditPoolField::Mana) % p.overedit_mana %
			edit_listino_over_cap("mana") %
		p.edit_move % edit_pool_field_cap(EditPoolField::Move) % p.overedit_move %
			edit_listino_over_cap("move") %
		p.edit_hp_regen % edit_pool_field_cap(EditPoolField::HpRegen) %
			p.overedit_hp_regen % edit_listino_over_cap("hit_regen") %
		p.edit_mana_regen % edit_pool_field_cap(EditPoolField::ManaRegen) %
			p.overedit_mana_regen % edit_listino_over_cap("mana_regen") %
		p.edit_move_regen % edit_pool_field_cap(EditPoolField::MoveRegen) %
			p.overedit_move_regen % edit_listino_over_cap("move_regen") %
		vict->edit_spellfail % edit_pool_field_cap(EditPoolField::Spellfail) %
			vict->overedit_spellfail % edit_listino_over_cap("spellfail") %
		vict->overedit_dispel_bonus % edit_listino_over_cap("dispel_bonus") %
		GET_HIT(vict) % hit_limit(vict) %
		GET_MANA(vict) % mana_limit(vict) %
		GET_MOVE(vict) % move_limit(vict);
	send_to_char(fmt.str().c_str(), ch);

	/* Resistenze: tutte le editabili; Magiche su 2 gruppi (danni / status).
	 * Gruppi/etichette tipo da label/label_en (non immunity_names). */
	constexpr unsigned long kResistPhysical = IMM_BLUNT | IMM_PIERCE | IMM_SLASH;
	constexpr unsigned long kResistMagicDmg =
		IMM_FIRE | IMM_COLD | IMM_ELEC | IMM_ENERGY | IMM_ACID | IMM_RADIANT |
		IMM_PSYCHIC | IMM_THUNDER;
	constexpr unsigned long kResistMagicStatus = IMM_POISON | IMM_DRAIN;
	constexpr unsigned long kResistGrouped =
		kResistPhysical | kResistMagicDmg | kResistMagicStatus;
	const bool labels_it = wants_italian_labels(ch);
	std::ostringstream res;
	res << "$c0005Resistenze editpool:\n\r";
	const auto send_group = [&](const char* label, unsigned long mask, bool other) {
		res << "$c0005 " << label << ":\n\r";
		for(std::size_t i = 0; i < kEditPoolResistTypes.size(); ++i) {
			const EditPoolResistType& rt = kEditPoolResistTypes[i];
			if(!edit_pool_resist_editable(rt)) {
				continue; /* plus1..4 binari, sleep/nonmag: non editabili */
			}
			const bool in_mask = (rt.bit & mask) != 0u;
			if(other ? (rt.bit & kResistGrouped) != 0u : !in_mask) {
				continue;
			}
			const EditPoolField f = edit_pool_resist_field(i);
			const int edit = edit_pool_active_ref(*vict, f);
			const int over = edit_pool_over_ref(*vict, f);
			const int oc = edit_listino_over_cap(std::string(rt.code).c_str());
			boost::format row(
				"  %-14s %-12s[$c0014%3d$c0005/$c0015%-3d$c0005] $c0011over$c0005 [$c0011%3d$c0005/$c0015%-3d$c0005]"
				" effettiva $c0014%3d$c0005");
			row % edit_pool_resist_display_label(rt, labels_it,
												 wants_short_en_phys_labels(ch)) %
				rt.field % edit %
				edit_pool_field_cap(f) % over % oc %
				GetEffectiveResistance(vict, rt.bit);
			res << row.str();
			if(!edit_pool_resist_on_sale(rt)) {
				res << " $c0009(non in vendita)$c0005";
			}
			res << "\n\r";
		}
	};
	send_group("Fisiche", kResistPhysical, false);
	send_group("Magiche", kResistMagicDmg, false);
	send_group("Status", kResistMagicStatus, false);
	send_group("Altro", 0UL, true);
	res << "$c0007";
	send_to_char(res.str().c_str(), ch);
}

/**
 * Target editpool: PC in stanza con l'editor, non polato.
 * Scrive in err (se non null) il motivo del rifiuto.
 */
[[nodiscard]] struct char_data* editpool_find_target(struct char_data* ch,
													 const char* name,
													 std::string* err) {
	if(ch == nullptr || name == nullptr || !*name) {
		if(err != nullptr) {
			*err = "Nessun personaggio (PC) con quel nome in stanza.\n\r";
		}
		return nullptr;
	}

	struct char_data* found = get_char_room_vis(ch, name);
	if(found == nullptr) {
		struct char_data* elsewhere = get_char_vis(ch, name);
		if(elsewhere != nullptr) {
			if(IS_POLY(elsewhere)) {
				if(err != nullptr) {
					*err = "Il personaggio e' polato: deve tornare in forma "
						   "originale e stare in stanza con te.\n\r";
				}
				return nullptr;
			}
			if(!IS_NPC(elsewhere) && elsewhere->in_room != ch->in_room) {
				if(err != nullptr) {
					*err = "Il personaggio non e' in questa stanza.\n\r";
				}
				return nullptr;
			}
		}
		if(err != nullptr) {
			*err = "Nessun personaggio (PC) con quel nome in stanza.\n\r";
		}
		return nullptr;
	}

	if(IS_POLY(found)) {
		if(err != nullptr) {
			*err = "Il personaggio e' polato: deve tornare in forma originale.\n\r";
		}
		return nullptr;
	}
	if(IS_NPC(found)) {
		if(err != nullptr) {
			*err = "Nessun personaggio (PC) con quel nome in stanza.\n\r";
		}
		return nullptr;
	}
	return found;
}

void editpool_clear_pending(struct char_data* wiz) {
	g_editpool_pending.erase(wiz);
}

/** Overedit a costo fisso (xp + rune + oro): tutti tranne drain/poison/charm. */
[[nodiscard]] bool editpool_over_fixed_payment(const EditPoolPending& p) {
	return p.on_over && !edit_pool_over_is_flexible(p.field);
}

void editpool_send_confirm_hint(struct char_data* ch, const EditPoolPending& p) {
	if(editpool_over_fixed_payment(p) && (p.is_refund || !p.free_edit)) {
		send_to_char(
			p.is_refund
				? "Overedit a costo fisso: conferma rimborso con "
				  "$c0015editpool ok$c0007 (xp, rune e oro interi).\n\r"
				  "Annulla: $c0015editpool no$c0007\n\r"
				: "Overedit a costo fisso: conferma con $c0015editpool ok$c0007 "
				  "(si pagano xp, rune e oro insieme).\n\r"
				  "Annulla: $c0015editpool no$c0007\n\r",
			ch);
		return;
	}
	if(p.is_refund) {
		send_to_char(
			"Conferma rimborso: $c0015editpool ok xp$c0007 | "
			"$c0015editpool ok rune$c0007 | "
			"$c0015editpool ok misto <xp%> <rune%>$c0007 "
			"(%> devono fare 100).\n\r"
			"Annulla: $c0015editpool no$c0007\n\r",
			ch);
		return;
	}
	if(p.free_edit) {
		send_to_char(
			"Target >= 53: edit gratis. Conferma: $c0015editpool ok$c0007\n\r"
			"Annulla: $c0015editpool no$c0007\n\r",
			ch);
		return;
	}
	send_to_char(
		"Conferma pagamento: $c0015editpool ok xp$c0007 | "
		"$c0015editpool ok rune$c0007 | "
		"$c0015editpool ok misto <xp%> <rune%>$c0007 "
		"(%> devono fare 100).\n\r"
		"Annulla: $c0015editpool no$c0007\n\r",
		ch);
}

[[nodiscard]] bool editpool_apply_delta_to_pool(struct char_data* vict,
												const EditPoolPending& p) {
	sh_int& slot =
		p.on_over ? edit_pool_over_ref(*vict, p.field)
				  : edit_pool_active_ref(*vict, p.field);
	const int cur = static_cast<int>(slot);
	const int next = cur + p.applied;
	if(next < 0) {
		return false;
	}
	if(!p.on_over) {
		const int cap = edit_pool_field_cap(p.field);
		if(next > cap) {
			return false;
		}
	} else {
		const int cap = edit_listino_over_cap(editpool_listino_code(p.field));
		if(cap > 0 && next > cap) {
			return false;
		}
	}
	slot = static_cast<sh_int>(next);
	return true;
}

bool editpool_charge_or_refund(struct char_data* vict, const EditPoolPending& p,
							   int pct_xp, int pct_rune, bool refund,
							   long long* out_xp, int* out_pq, long long* out_gold) {
	if(out_xp != nullptr) {
		*out_xp = 0;
	}
	if(out_pq != nullptr) {
		*out_pq = 0;
	}
	if(out_gold != nullptr) {
		*out_gold = 0;
	}
	/* overedit: costo fisso (xp + rune + oro interi), nessuno split;
	 * eccezione drain/poison/charm: split xp/rune/misto come edit normale */
	const bool fixed_over = editpool_over_fixed_payment(p);
	if(!fixed_over &&
	   (pct_xp < 0 || pct_rune < 0 || pct_xp + pct_rune != 100)) {
		return false;
	}
	const long long xp_part =
		fixed_over ? p.cost_xp
				   : (p.cost_xp * static_cast<long long>(pct_xp)) / 100LL;
	const int pq_part = fixed_over ? p.cost_pq : (p.cost_pq * pct_rune) / 100;
	const long long gold_part = p.cost_gold; /* sempre intero, anche in over */

	if(refund) {
		if(xp_part > 0) {
			GET_EXP(vict) = static_cast<int>(
				std::min<long long>(MAX_XP,
									static_cast<long long>(GET_EXP(vict)) +
										xp_part));
		}
		if(pq_part > 0) {
			GET_RUNEDEI(vict) += pq_part;
		}
		if(gold_part > 0) {
			GET_GOLD(vict) = static_cast<int>(
				std::min<long long>(2000000000LL,
									static_cast<long long>(GET_GOLD(vict)) +
										gold_part));
		}
		if(out_xp != nullptr) {
			*out_xp = xp_part;
		}
		if(out_pq != nullptr) {
			*out_pq = pq_part;
		}
		if(out_gold != nullptr) {
			*out_gold = gold_part;
		}
		return true;
	}

	if(xp_part > static_cast<long long>(std::numeric_limits<int>::max())) {
		return false; /* transazione troppo grande per GET_EXP (int) */
	}
	/* editpool: il PG non scende mai sotto PRINCEEXP (400M) spendendo xp */
	if(xp_part > 0 &&
	   static_cast<long long>(GET_EXP(vict)) - xp_part <
		   static_cast<long long>(PRINCEEXP)) {
		return false;
	}
	if(pq_part > 0 && GET_RUNEDEI(vict) < pq_part) {
		return false;
	}
	if(gold_part > 0 &&
	   static_cast<long long>(GET_GOLD(vict)) < gold_part) {
		return false;
	}
	if(xp_part > 0) {
		GET_EXP(vict) -= static_cast<int>(xp_part);
	}
	if(pq_part > 0) {
		GET_RUNEDEI(vict) -= pq_part;
	}
	if(gold_part > 0) {
		GET_GOLD(vict) -= static_cast<int>(gold_part);
	}
	if(out_xp != nullptr) {
		*out_xp = xp_part;
	}
	if(out_pq != nullptr) {
		*out_pq = pq_part;
	}
	if(out_gold != nullptr) {
		*out_gold = gold_part;
	}
	return true;
}

/** Testo del costo effettivo: "pagati ...", "rimborsati ..." o "gratis". */
[[nodiscard]] static std::string editpool_cost_text(bool need_pay, bool refund,
													long long xp, int pq,
													long long gold, int n_classes) {
	if(!need_pay) {
		return "gratis";
	}
	std::ostringstream out;
	out << (refund ? "rimborsati " : "pagati ");
	bool any = false;
	if(xp > 0) {
		out << "$c0014" << format_thousands(xp) << "$c0007 xp"
			<< (n_classes > 1 ? " per ogni classe" : "");
		any = true;
	}
	if(pq > 0) {
		out << (any ? ", " : "") << "$c0014" << format_thousands(pq)
			<< "$c0007 rune";
		any = true;
	}
	if(gold > 0) {
		out << (any ? " e " : "") << "$c0014" << format_thousands(gold)
			<< "$c0007 oro";
		any = true;
	}
	if(!any) {
		out << "$c00140$c0007 xp";
	}
	return out.str();
}

void editpool_commit(struct char_data* wiz, EditPoolPending p, int pct_xp,
					 int pct_rune) {
	std::string err;
	struct char_data* vict =
		editpool_find_target(wiz, p.target_name.c_str(), &err);
	if(vict == nullptr) {
		send_to_char(err.empty()
						 ? "Il personaggio non e' piu' disponibile in stanza "
						   "(o e' polato).\n\r"
						 : err.c_str(),
					 wiz);
		editpool_clear_pending(wiz);
		return;
	}

	if(p.applied == 0) {
		send_to_char("Nessuna unita' da applicare.\n\r", wiz);
		editpool_clear_pending(wiz);
		return;
	}

	/* Over: prima l'edit normale deve essere al cap (cap_pc > 0;
	 * campi solo over come dispel_bonus, cap_pc 0, restano liberi). */
	if(p.on_over && p.applied > 0) {
		const int normal_cap = edit_listino_cap_pc(editpool_listino_code(p.field));
		const int normal_now = static_cast<int>(edit_pool_active_ref(*vict, p.field));
		if(normal_cap > 0 && normal_now < normal_cap) {
			std::ostringstream msg;
			if(vict == wiz) {
				msg << "Prima devi portare a " << normal_cap << " l'edit normale di "
					<< edit_pool_field_name(p.field)
					<< " prima di poter acquistare l'overedit (ora " << normal_now
					<< "/" << normal_cap << ").\n\r";
			} else {
				msg << GET_NAME(vict) << " deve prima avere l'edit normale di "
					<< edit_pool_field_name(p.field) << " a " << normal_cap
					<< " per l'overedit (ora " << normal_now << "/" << normal_cap
					<< ").\n\r";
			}
			send_to_char(msg.str().c_str(), wiz);
			editpool_clear_pending(wiz);
			return;
		}
	}

	const bool need_pay = p.is_refund || !p.free_edit;
	long long paid_xp = 0;
	int paid_pq = 0;
	long long paid_gold = 0;
	if(need_pay) {
		const long long xp_part =
			editpool_over_fixed_payment(p)
				? p.cost_xp
				: (p.cost_xp * static_cast<long long>(pct_xp)) / 100LL;
		if(!p.is_refund &&
		   xp_part > static_cast<long long>(std::numeric_limits<int>::max())) {
			send_to_char(
				"L'addebito in xp di questa operazione supera il massimo "
				"rappresentabile sul personaggio (int). Riduci il numero "
				"di slot e riprova.\n\r",
				wiz);
			return;
		}
		if(!p.is_refund && xp_part > 0 &&
		   static_cast<long long>(GET_EXP(vict)) - xp_part <
			   static_cast<long long>(PRINCEEXP)) {
			const long long spendable = std::max(
				0LL, static_cast<long long>(GET_EXP(vict)) -
						 static_cast<long long>(PRINCEEXP));
			std::ostringstream msg;
			msg << "XP insufficienti: con editpool il personaggio non puo' "
				   "scendere sotto "
				<< format_thousands(static_cast<long long>(PRINCEEXP))
				<< " xp (attuali " << format_thousands(GET_EXP(vict))
				<< ", spendibili " << format_thousands(spendable)
				<< ", richiesti " << format_thousands(xp_part) << ").\n\r";
			send_to_char(msg.str().c_str(), wiz);
			return;
		}
		if(!editpool_charge_or_refund(vict, p, pct_xp, pct_rune, p.is_refund,
									  &paid_xp, &paid_pq, &paid_gold)) {
			send_to_char(
				"Fondi insufficienti sul personaggio (xp, rune o oro, "
				"o percentuali non valide).\n\r",
				wiz);
			return;
		}
	}

	const char_edit_pool_data before = vict->edit_pool;
	const sh_int before_sf = vict->edit_spellfail;
	const sh_int before_over_sf = vict->overedit_spellfail;
	const sh_int before_over_db = vict->overedit_dispel_bonus;
	if(!editpool_apply_delta_to_pool(vict, p)) {
		send_to_char("Applicazione pool fallita (stato cambiato?).\n\r", wiz);
		editpool_clear_pending(wiz);
		return;
	}

	/* Pool sul PG: overview/portale richiedono migrated=1 (heal anche a caldo). */
	if(vict->edit_pool.migrated == 0) {
		vict->edit_pool.migrated = 1;
	}

	edit_pool_apply_to_char(vict);
	bool ok = edit_pool_persist_char(vict);
	const EditPoolResistType* res_type = edit_pool_resist_type(p.field);
	if(res_type != nullptr) {
		ok = edit_pool_persist_resistance(vict, res_type->bit) && ok;
	}
	save_char(vict, AUTO_RENT, 0);

	boost::format done(
		"$c0010Editpool$c0007 applicato su $c0015%s$c0007 %s%s: "
		"delta effettivo $c0014%+d$c0007 "
		"(richiesto %+d, scartati %d), %s. Persistenza MySQL: %s.\n\r");
	const std::string cost_text =
		editpool_cost_text(need_pay, p.is_refund, paid_xp, paid_pq, paid_gold,
						   std::max(1, HowManyClasses(vict)));
	done % GET_NAME(vict) % (p.on_over ? "over " : "") %
		edit_pool_field_name(p.field) % p.applied % p.requested % p.overflow %
		cost_text % (ok ? "ok" : "FALLITA");
	send_to_char(done.str().c_str(), wiz);

	if(vict != wiz) {
		boost::format note(
			"$c0011%s$c0007 ha aggiornato il tuo edit pool (%s%s %+d).\n\r");
		note % GET_NAME(wiz) % (p.on_over ? "over " : "") %
			edit_pool_field_name(p.field) % p.applied;
		send_to_char(note.str().c_str(), vict);
	}
	/* anche se vict == wiz: il PG deve sapere cosa ha pagato o riavuto */
	if(need_pay) {
		std::ostringstream paid;
		paid << (p.is_refund ? "Ti vengono restituiti " : "Hai pagato ");
		bool any = false;
		if(paid_xp > 0) {
			paid << "$c0014" << format_thousands(paid_xp)
				 << "$c0007 punti esperienza"
				 << (HowManyClasses(vict) > 1 ? " per ogni classe" : "");
			any = true;
		}
		if(paid_pq > 0) {
			paid << (any ? " e " : "") << "$c0014" << format_thousands(paid_pq)
				 << "$c0007 rune degli dei";
			any = true;
		}
		if(paid_gold > 0) {
			paid << (any ? " e " : "") << "$c0014" << format_thousands(paid_gold)
				 << "$c0007 monete d'oro";
			any = true;
		}
		if(!any) {
			paid << "nulla";
		}
		paid << ".\n\r";
		send_to_char(paid.str().c_str(), vict);
	}
	else if(vict != wiz) {
		send_to_char("La modifica non ti e' costata nulla.\n\r", vict);
	}

	{
		std::ostringstream log;
		log << GET_NAME(wiz) << " editpool commit " << GET_NAME(vict) << ' '
			<< (p.on_over ? "over " : "") << edit_pool_field_name(p.field)
			<< " applied=" << p.applied << " req=" << p.requested
			<< " overflow=" << p.overflow << " refund=" << p.is_refund
			<< " free=" << p.free_edit << " xp%=" << pct_xp
			<< " rune%=" << pct_rune << " cost_xp=" << p.cost_xp
			<< " cost_pq=" << p.cost_pq << " cost_gold=" << p.cost_gold
			<< " paid_xp=" << paid_xp << " paid_pq=" << paid_pq
			<< " paid_gold=" << paid_gold;
		if(!ok) {
			log << " persist=FAIL";
		}
		mudlog(LOG_PLAYERS, "%s", log.str().c_str());
		std::string detail =
			edit_pool_format_before_after(before, before_sf, before_over_sf, *vict,
										  before_over_db);
		if(res_type != nullptr) {
			const int now_active = edit_pool_active_ref(*vict, p.field);
			const int now_over = edit_pool_over_ref(*vict, p.field);
			const int was_active = p.on_over ? now_active : now_active - p.applied;
			const int was_over = p.on_over ? now_over - p.applied : now_over;
			std::ostringstream rd;
			rd << "; " << res_type->field << " " << was_active << '/' << was_over
			   << " -> " << now_active << '/' << now_over << " (edit/over)";
			detail += rd.str();
		}
		edit_pool_log_char(vict, wiz, nullptr, "editpool", log.str().c_str(),
						   detail.c_str());
	}

	editpool_clear_pending(wiz);
}

bool editpool_handle_ok_no(struct char_data* ch, const char* first,
						   const char* rest) {
	if(is_abbrev(first, "no") || is_abbrev(first, "annulla")) {
		if(g_editpool_pending.find(ch) == g_editpool_pending.end()) {
			send_to_char("Nessuna modifica editpool in sospeso.\n\r", ch);
			return true;
		}
		editpool_clear_pending(ch);
		send_to_char("Editpool annullato.\n\r", ch);
		return true;
	}
	if(!is_abbrev(first, "ok") && !is_abbrev(first, "conferma")) {
		return false;
	}

	const auto it = g_editpool_pending.find(ch);
	if(it == g_editpool_pending.end()) {
		send_to_char("Nessuna modifica editpool in sospeso.\n\r", ch);
		return true;
	}
	EditPoolPending p = it->second;

	char mode[MAX_INPUT_LENGTH];
	const char* r = one_argument(rest, mode);

	if(p.free_edit && !p.is_refund) {
		if(*mode && !is_abbrev(mode, "gratis") && !is_abbrev(mode, "free")) {
			/* ignoriamo metodo se gratis, ma ok senza args */
		}
		editpool_commit(ch, p, 0, 0);
		return true;
	}

	if(editpool_over_fixed_payment(p)) {
		/* overedit: costo fisso di listino, niente scelta xp/rune/misto */
		if(*mode) {
			send_to_char(
				"Overedit a costo fisso: il metodo di pagamento indicato "
				"viene ignorato.\n\r",
				ch);
		}
		editpool_commit(ch, p, 100, 0);
		return true;
	}

	if(!*mode) {
		send_to_char(
			"Specifica: editpool ok xp | editpool ok rune | "
			"editpool ok misto <xp%> <rune%>\n\r",
			ch);
		return true;
	}

	int pct_xp = 0;
	int pct_rune = 0;
	if(is_abbrev(mode, "xp") || is_abbrev(mode, "exp")) {
		pct_xp = 100;
		pct_rune = 0;
	}
	else if(is_abbrev(mode, "rune") || is_abbrev(mode, "pq") ||
			is_abbrev(mode, "runa")) {
		pct_xp = 0;
		pct_rune = 100;
	}
	else if(is_abbrev(mode, "misto") || is_abbrev(mode, "mix")) {
		char a[MAX_INPUT_LENGTH];
		char b[MAX_INPUT_LENGTH];
		r = one_argument(r, a);
		r = one_argument(r, b);
		if(!*a || !*b) {
			send_to_char("Uso: editpool ok misto <xp%> <rune%>\n\r", ch);
			return true;
		}
		int pa = 0;
		int pb = 0;
		const auto [p1, e1] = std::from_chars(a, a + std::strlen(a), pa);
		const auto [p2, e2] = std::from_chars(b, b + std::strlen(b), pb);
		(void)p1;
		(void)p2;
		if(e1 != std::errc{} || e2 != std::errc{}) {
			send_to_char("Percentuali non numeriche.\n\r", ch);
			return true;
		}
		if(pa < 0 || pb < 0 || pa + pb != 100) {
			send_to_char("Le percentuali devono essere >=0 e sommare 100.\n\r",
						 ch);
			return true;
		}
		pct_xp = pa;
		pct_rune = pb;
	}
	else {
		send_to_char("Metodo sconosciuto. Usa xp, rune o misto.\n\r", ch);
		return true;
	}

	editpool_commit(ch, p, pct_xp, pct_rune);
	return true;
}

} // namespace

ACTION_FUNC(do_editpool) {
	if(ch == nullptr || IS_NPC(ch)) {
		return;
	}
	if(GetMaxLevel(ch) < QUESTMASTER) {
		send_to_char("Non hai il livello per usare editpool.\n\r", ch);
		return;
	}

	char tok1[MAX_INPUT_LENGTH];
	arg = one_argument(arg, tok1);
	if(!*tok1) {
		send_editpool_usage(ch);
		return;
	}

	if(editpool_handle_ok_no(ch, tok1, arg)) {
		return;
	}

	std::string find_err;
	struct char_data* vict = editpool_find_target(ch, tok1, &find_err);
	if(vict == nullptr) {
		send_to_char(find_err.empty()
						 ? "Nessun personaggio (PC) con quel nome in stanza.\n\r"
						 : find_err.c_str(),
					 ch);
		return;
	}

	char tok2[MAX_INPUT_LENGTH];
	arg = one_argument(arg, tok2);
	if(!*tok2) {
		send_editpool_show(ch, vict);
		return;
	}

	bool on_over = false;
	std::string_view field_tok = tok2;
	if(is_abbrev(tok2, "over")) {
		on_over = true;
		arg = one_argument(arg, tok2);
		if(!*tok2) {
			send_editpool_usage(ch);
			return;
		}
		field_tok = tok2;
	}

	const auto field = parse_edit_pool_field(field_tok);
	if(!field) {
		send_to_char("Campo sconosciuto. Usa: hp mana move hpregen manaregen "
					 "moveregen spellfail dispel_bonus res_<tipo>\n\r",
					 ch);
		return;
	}
	if(const EditPoolResistType* rt = edit_pool_resist_type(*field)) {
		if(!edit_pool_resist_editable(*rt)) {
			boost::format ne("La resistenza %s non e' editabile sul personaggio.\n\r");
			ne % rt->token;
			send_to_char(ne.str().c_str(), ch);
			return;
		}
		/* Listino spento: il costo sarebbe 0, quindi niente vendita. */
		if(!edit_pool_resist_on_sale(*rt)) {
			boost::format off(
				"La resistenza %s non e' in vendita sul personaggio "
				"(riga listino %s spenta o senza on_pc).\n\r");
			off % rt->token % rt->code;
			send_to_char(off.str().c_str(), ch);
			return;
		}
	}

	char val_buf[MAX_INPUT_LENGTH];
	arg = one_argument(arg, val_buf);
	if(!*val_buf) {
		send_editpool_usage(ch);
		return;
	}

	int requested = 0;
	{
		const auto [ptr, ec] =
			std::from_chars(val_buf, val_buf + std::strlen(val_buf), requested);
		if(ec != std::errc{} || ptr == val_buf) {
			send_to_char("Valore non numerico.\n\r", ch);
			return;
		}
	}
	if(requested == 0) {
		send_to_char("Il valore deve essere diverso da 0.\n\r", ch);
		return;
	}
	/* --- over +N: acquisto solo se over_cap > 0 (spellfail, dispel_bonus, drain/poison/charm, …). */
	const char* listino_code = editpool_listino_code(*field);
	const int over_cap = edit_listino_over_cap(listino_code);
	/* Campi solo overedit (cap_pc=0, over_cap>0, es. dispel_bonus): instrada su over. */
	if(!on_over && (*field == EditPoolField::DispelBonus ||
				   (edit_pool_field_cap(*field) == 0 && over_cap > 0))) {
		on_over = true;
	}
	if(on_over && requested > 0 && over_cap <= 0) {
		const auto [xp, pq] = editpool_cost_for_units(*field, requested, vict);
		const bool multi_cls = HowManyClasses(vict) > 1;
		boost::format warn(
			"$c0011Inutile$c0007: aggiungere over su %s non da' bonus in gioco.\n\r"
			"Spesa teorica per %+d %s: $c0014%s$c0007 xp%s oppure "
			"$c0014%s$c0007 rune.\n\r"
			"Nessuna modifica applicata.\n\r");
		warn % edit_pool_field_name(*field) % requested %
			edit_pool_field_name(*field) % format_thousands(xp) %
			(multi_cls ? " per ogni classe" : "") % format_thousands(pq);
		send_to_char(warn.str().c_str(), ch);
		return;
	}

	EditPoolPending pend;
	pend.target_name = GET_NAME(vict) ? GET_NAME(vict) : "";
	pend.field = *field;
	pend.on_over = on_over;
	pend.requested = requested;
	pend.free_edit = GetMaxLevel(vict) >= DIO_MINORE;

	const int cur =
		on_over ? static_cast<int>(edit_pool_over_ref(*vict, *field))
				: static_cast<int>(
					  edit_pool_active_ref(*vict, *field));

	const EditListinoEntry* er = edit_listino_find(listino_code);
	int over_step = 1;
	int buy_step = 1;
	if(er != nullptr) {
		if(er->over_step > 0) {
			over_step = er->over_step;
		}
		if(er->buy_step > 0) {
			buy_step = er->buy_step;
		}
	}

	/* Over: prima l'edit normale deve essere al cap (cap_pc > 0;
	 * campi solo over come dispel_bonus, cap_pc 0, restano liberi). */
	if(on_over && requested > 0) {
		const int normal_cap = edit_listino_cap_pc(listino_code);
		const int normal_now = static_cast<int>(edit_pool_active_ref(*vict, *field));
		if(normal_cap > 0 && normal_now < normal_cap) {
			std::ostringstream msg;
			if(vict == ch) {
				msg << "Prima devi portare a " << normal_cap << " l'edit normale di "
					<< edit_pool_field_name(*field)
					<< " prima di poter acquistare l'overedit (ora " << normal_now
					<< "/" << normal_cap << ").\n\r";
			} else {
				msg << GET_NAME(vict) << " deve prima avere l'edit normale di "
					<< edit_pool_field_name(*field) << " a " << normal_cap
					<< " per l'overedit (ora " << normal_now << "/" << normal_cap
					<< ").\n\r";
			}
			send_to_char(msg.str().c_str(), ch);
			return;
		}
	}

	if(on_over && requested > 0) {
		pend.is_refund = false;
		const int room = std::max(0, over_cap - cur);
		int applied = std::min(requested, room);
		if(over_step > 1) {
			applied = (applied / over_step) * over_step;
		}
		pend.applied = applied;
		pend.overflow = requested - applied;
		if(applied == 0) {
			if(cur >= over_cap) {
				boost::format full(
					"Over %s gia' al cap (%d). Richiesti %+d, scartati %d.\n\r"
					"Nessuna modifica in sospeso.\n\r");
				full % edit_pool_field_name(*field) % over_cap % requested %
					requested;
				send_to_char(full.str().c_str(), ch);
			} else {
				boost::format st(
					"Over %s si acquista a slot da %d (ora %d/%d). "
					"Richiesti %+d, nulla da applicare.\n\r");
				st % edit_pool_field_name(*field) % over_step % cur % over_cap %
					requested;
				send_to_char(st.str().c_str(), ch);
			}
			return;
		}
	}
	else if(on_over) {
		/* over -N: rimborso per slot */
		pend.is_refund = true;
		int can_take = std::min(std::abs(requested), cur);
		if(over_step > 1) {
			can_take = (can_take / over_step) * over_step;
		}
		pend.applied = -can_take;
		pend.overflow = std::abs(requested) - can_take;
		if(pend.applied == 0) {
			if(cur == 0) {
				send_to_char("Over gia' a 0 su quel campo: nulla da togliere.\n\r",
							 ch);
			} else {
				boost::format st(
					"Over %s si rimborsa a slot da %d (ora %d). "
					"Richiesti %+d, nulla da togliere.\n\r");
				st % edit_pool_field_name(*field) % over_step % cur % requested;
				send_to_char(st.str().c_str(), ch);
			}
			return;
		}
	}
	else if(requested > 0) {
		pend.is_refund = false;
		const int cap = edit_pool_field_cap(*field);
		const int room = std::max(0, cap - cur);
		int applied = std::min(requested, room);
		if(buy_step > 1) {
			applied = (applied / buy_step) * buy_step;
		}
		pend.applied = applied;
		pend.overflow = requested - applied;
		if(applied == 0) {
			if(cur >= cap) {
				boost::format full(
					"Listino %s gia' al cap (%d). Richiesti %+d, scartati %d.\n\r"
					"Nessuna modifica in sospeso.\n\r");
				full % edit_pool_field_name(*field) % cap % requested % requested;
				send_to_char(full.str().c_str(), ch);
			} else {
				boost::format st(
					"Listino %s si acquista a slot da %d (ora %d/%d). "
					"Richiesti %+d, nulla da applicare.\n\r");
				st % edit_pool_field_name(*field) % buy_step % cur % cap %
					requested;
				send_to_char(st.str().c_str(), ch);
			}
			return;
		}
	}
	else {
		/* listino negativo */
		pend.is_refund = true;
		int can_take = std::min(std::abs(requested), cur);
		if(buy_step > 1) {
			can_take = (can_take / buy_step) * buy_step;
		}
		pend.applied = -can_take;
		pend.overflow = std::abs(requested) - can_take;
		if(pend.applied == 0) {
			if(cur == 0) {
				send_to_char("Listino gia' a 0 su quel campo: nulla da togliere.\n\r",
							 ch);
			} else {
				boost::format st(
					"Listino %s si rimborsa a slot da %d (ora %d). "
					"Richiesti %+d, nulla da togliere.\n\r");
				st % edit_pool_field_name(*field) % buy_step % cur % requested;
				send_to_char(st.str().c_str(), ch);
			}
			return;
		}
		pend.free_edit = false; /* rimborso anche se liv >= 53 */
	}

	const int n_cls = std::max(1, HowManyClasses(vict));
	long long xp = 0;
	int pq = 0;
	long long gold = 0;
	long long xp_total = 0;
	if(on_over) {
		const int a = cur;
		const int b = cur + pend.applied;
		const EditListinoCost c = edit_listino_over_cost(
			listino_code, std::min(a, b), std::max(a, b), n_cls);
		xp = c.xp;
		xp_total = c.xp_total;
		pq = c.rune;
		gold = c.gold;
	} else {
		const auto normal =
			editpool_cost_for_units(*field, std::abs(pend.applied), vict);
		xp = normal.first;
		pq = normal.second;
	}
	pend.cost_xp = xp;
	pend.cost_pq = pq;
	pend.cost_gold = gold;

	g_editpool_pending[ch] = pend;

	const int after = cur + pend.applied;
	const double mult = editpool_class_mult(vict);
	std::ostringstream prev;
	prev << "$c0005Anteprima editpool$c0007 $c0015" << GET_NAME(vict)
		 << "$c0007 " << (on_over ? "over " : "")
		 << edit_pool_field_name(*field) << ":\n\r"
		 << "  attuale $c0014" << cur << "$c0007 -> $c0014" << after
		 << "$c0007 (richiesto " << std::showpos << requested << std::noshowpos
		 << ", applicato " << std::showpos << pend.applied << std::noshowpos
		 << ", scartati " << pend.overflow << ")\n\r"
		 << "  classi=$c0014" << n_cls << "$c0007 mult=$c0014" << std::fixed
		 << std::setprecision(1) << mult << "x$c0007\n\r";
	if(const EditPoolResistType* rt = edit_pool_resist_type(*field)) {
		prev << "  resistenza effettiva ora $c0014"
			 << GetEffectiveResistance(vict, rt->bit)
			 << "$c0007 (razza+classe+eq+edit, poi tetto PG)\n\r";
	}
	if(on_over && edit_pool_over_is_flexible(*field)) {
		prev << "  over a slot: (base+(n-1)*base*inc/100) x artifact x class_mult;\n\r"
			 << "  rune=ceil(over_rune x artifact) a slot (no class); "
				"xp = totale / n classi, scalati a ogni classe.\n\r"
			 << "  spesa/rimborso (unita' applicate): $c0014"
			 << format_thousands(xp) << "$c0007 xp"
			 << (n_cls > 1 ? " per ogni classe" : "") << "  oppure  $c0014"
			 << format_thousands(pq) << "$c0007 rune";
		if(gold > 0) {
			prev << "  e $c0014" << format_thousands(gold) << "$c0007 oro";
		}
		prev << "\n\r";
		if(n_cls > 1 && xp_total > xp) {
			prev << "  totale xp listino (somma delle classi): $c0014"
				 << format_thousands(xp_total) << "$c0007\n\r";
		}
	} else if(on_over) {
		prev << "  over a slot: (base+(n-1)*base*inc/100) x artifact x class_mult;\n\r"
			 << "  rune=ceil(over_rune x artifact) a slot (no class); "
				"xp = totale / n classi, scalati a ogni classe; oro e rune no.\n\r"
			 << "  spesa/rimborso (addebito PG): $c0014" << format_thousands(xp)
			 << "$c0007 xp" << (n_cls > 1 ? " per ogni classe" : "")
			 << ", $c0014" << format_thousands(pq)
			 << "$c0007 rune e $c0014" << format_thousands(gold)
			 << "$c0007 oro\n\r";
		if(n_cls > 1 && xp_total > xp) {
			prev << "  totale xp listino (somma delle classi): $c0014"
				 << format_thousands(xp_total) << "$c0007\n\r";
		}
	} else {
		prev << "  (xp per classe = listino x1.5 x mult / n classi; "
				"rune = ceil(listino x1.5), mai x mult)\n\r"
			 << "  spesa/rimborso (unita' applicate): $c0014"
			 << format_thousands(xp) << "$c0007 xp"
			 << (n_cls > 1 ? " per ogni classe" : "") << "  oppure  $c0014"
			 << format_thousands(pq) << "$c0007 rune\n\r";
		if(n_cls > 1) {
			const EditListinoCost nc = edit_listino_normal_cost(
				listino_code, std::abs(pend.applied), n_cls);
			prev << "  totale xp (somma delle " << n_cls << " classi): $c0014"
				 << format_thousands(nc.xp_total) << "$c0007\n\r";
		}
	}
	send_to_char(prev.str().c_str(), ch);

	if(!pend.is_refund &&
	   xp > static_cast<long long>(std::numeric_limits<int>::max())) {
		send_to_char(
			"$c0011Attenzione$c0007: l'addebito xp supera il massimo "
			"per personaggio (int). Non si puo' confermare in un'unica "
			"operazione: riduci gli slot.\n\r",
			ch);
	}

	if(pend.overflow > 0 && requested > 0) {
		const int cap = on_over ? over_cap : edit_pool_field_cap(*field);
		boost::format ov(
			"$c0011Cap$c0007: sfori di %d (cap %d). L'eccesso viene scartato.\n\r");
		ov % pend.overflow % cap;
		send_to_char(ov.str().c_str(), ch);
	}

	if(pend.is_refund) {
		boost::format rf(
			"$c0011Rimborso$c0007: verranno restituite risorse per %+d unita'.\n\r");
		rf % std::abs(pend.applied);
		send_to_char(rf.str().c_str(), ch);
	}
	else if(pend.free_edit) {
		send_to_char(
			"$c0010Nota$c0007: target livello >= 53, edit listino gratis.\n\r",
			ch);
	}

	editpool_send_confirm_hint(ch, pend);
}


namespace {

void odust_usage(struct char_data* ch) {
	send_to_char(
		"Uso: odust <oggetto>\n\r"
		"     odust <oggetto> clear\n\r"
		"     odust <oggetto> <campo> <n>\n\r"
		"Campi: hp mana move hpregen manaregen moveregen spellfail\n\r"
		"<n> assoluto 0..50 (spellfail = bonus, come la polvere celeste).\n\r",
		ch);
}

void odust_show(struct char_data* ch, const struct obj_data* obj) {
	send_to_char((boost::format(
		"$c0005Polvere su $c0014%s$c0007:\n\r"
		"  DUSTED %s  hit %d mana %d move %d hregen %d mregen %d vregen %d "
		"spellfail %d\n\r")
		% obj->short_description
		% (IS_OBJ_STAT2(obj, ITEM2_DUSTED) ? "si" : "no")
		% obj->dust_hp % obj->dust_mana % obj->dust_move % obj->dust_hp_regen
		% obj->dust_mana_regen % obj->dust_move_regen % obj->dust_spellfail)
					 .str()
					 .c_str(),
				 ch);
}

void odust_finish(struct char_data* ch, struct obj_data* obj, const char* note) {
	if(obj->equipped_by) {
		affect_total(obj->equipped_by);
	}
#if USE_MYSQL
	if(obj->db_instance_id != 0) {
		object_instance_sync(obj, ch);
		object_instance_append_event(obj->db_instance_id, kObjInstEventPlayerDust,
									 note, nullptr, nullptr, ch);
	}
#else
	(void)ch;
	(void)note;
#endif
}

[[nodiscard]] int odust_parse_location(const char* tok) {
	if(!tok || !*tok) {
		return APPLY_NONE;
	}
	if(!str_cmp(tok, "hpregen") || !str_cmp(tok, "hitregen")) {
		return APPLY_HIT_REGEN;
	}
	if(!str_cmp(tok, "manaregen")) {
		return APPLY_MANA_REGEN;
	}
	if(!str_cmp(tok, "moveregen")) {
		return APPLY_MOVE_REGEN;
	}
	if(!str_cmp(tok, "spellfail") || !str_cmp(tok, "sfail")) {
		return APPLY_SPELLFAIL;
	}
	if(!str_cmp(tok, "hp") || !str_cmp(tok, "hit")) {
		return APPLY_HIT;
	}
	if(!str_cmp(tok, "mana")) {
		return APPLY_MANA;
	}
	if(!str_cmp(tok, "move")) {
		return APPLY_MOVE;
	}
	return APPLY_NONE;
}

} // namespace

ACTION_FUNC(do_odust) {
	if(ch == nullptr || IS_NPC(ch)) {
		return;
	}
	if(GetMaxLevel(ch) < QUESTMASTER) {
		send_to_char("Non hai il livello per usare odust.\n\r", ch);
		return;
	}

	char oname[MAX_INPUT_LENGTH];
	arg = one_argument(arg, oname);
	if(!*oname) {
		odust_usage(ch);
		return;
	}

	struct obj_data* obj = get_obj_vis_accessible(ch, oname);
	if(!obj) {
		send_to_char("Non vedo quell'oggetto.\n\r", ch);
		return;
	}

	char field[MAX_INPUT_LENGTH];
	arg = one_argument(arg, field);
	if(!*field) {
		odust_show(ch, obj);
		return;
	}

	if(!str_cmp(field, "clear")) {
		edit_pool_dust_clear(obj);
		odust_finish(ch, obj, "wiz clear");
		send_to_char("Polvere azzerata (affect e flag).\n\r", ch);
		odust_show(ch, obj);
		return;
	}

	char val_buf[MAX_INPUT_LENGTH];
	arg = one_argument(arg, val_buf);
	if(!*val_buf) {
		odust_usage(ch);
		return;
	}

	const int loc = odust_parse_location(field);
	if(loc == APPLY_NONE) {
		send_to_char("Campo sconosciuto.\n\r", ch);
		odust_usage(ch);
		return;
	}

	char* end = nullptr;
	const long n = std::strtol(val_buf, &end, 10);
	if(end == val_buf || *end != '\0' || n < 0 || n > 50) {
		send_to_char("Valore non valido (0..50).\n\r", ch);
		return;
	}

	if(!edit_pool_dust_set_absolute(obj, loc, static_cast<int>(n))) {
		send_to_char(
			"Non riesco ad applicare (slot affect pieni o campo invalido).\n\r",
			ch);
		return;
	}

	odust_finish(ch, obj, "wiz set");
	send_to_char("Polvere aggiornata.\n\r", ch);
	odust_show(ch, obj);
}

ACTION_FUNC(do_restore) {
	struct char_data* victim;
	char buf[MAX_INPUT_LENGTH];

	if(cmd == 0) {
		return;
	}

	only_argument(arg, buf);
	if(!*buf) {
		send_to_char("Who do you wish to restore?\n\r", ch);
	}
	else if(!(victim = get_char(buf))) {
		send_to_char("No-one by that name in the world.\n\r", ch);
	}
	else {
		GET_MANA(victim) = GET_MAX_MANA(victim);
		GET_HIT(victim) = GET_MAX_HIT(victim);
		GET_MOVE(victim) = GET_MAX_MOVE(victim);
		if(IS_NPC(victim)) {
			return;
		}

		if(victim->player.time.logon + victim->player.time.played < 0) {
			victim->player.time.logon = 0;
			victim->player.time.played = 0;
		}

		if(!IS_IMMORTAL(victim)) {
			GET_COND(victim,THIRST) = 24;
			GET_COND(victim,FULL) = 24;
		}
		else {
			GET_COND(victim,THIRST) = -1;
			GET_COND(victim,FULL) = -1;
			GET_COND(victim,DRUNK) = -1;
		}

		if(IS_DIO(victim)) {
			for(auto i = 0; i < MAX_SKILLS; i++) {
				victim->skills[i].learned = 100;
				victim->skills[i].special = 1; /* specialized */
				SET_BIT(victim->skills[i].flags, SKILL_KNOWN);
				victim->skills[i].nummem = 99; /* clear memorized */
			}
		}

		if(GetMaxLevel(victim) >= MAESTRO_DEL_CREATO) {
			victim->abilities.str_add = 100;
			victim->abilities.intel = 25;
			victim->abilities.wis = 25;
			victim->abilities.dex = 25;
			victim->abilities.str = 25;
			victim->abilities.con = 25;
			victim->abilities.chr = 25;
			victim->tmpabilities = victim->abilities;
		}

		/* this should give all immortals all classes and set   */
		/* all levels to the max level they are (i.e. 51 level warrior ) */

		if(GetMaxLevel(victim) > IMMORTALE) {
			for(auto i = 0; i < MAX_CLASS; i++) {
				if(GET_LEVEL(victim,i) < GetMaxLevel(victim)) {
					GET_LEVEL(victim,i) = GetMaxLevel(victim);
				}/* for */
			}
			for(unsigned long i = 1; i <= CLASS_PSI; i *= 2) {
				if(!HasClass(victim, i)) {
					victim->player.iClass += i;
				}
			} /* for */
		} /* > MAX_MORT */

		update_pos(victim);
		send_to_char("Done.\n\r", ch);
		if(IS_PC(ch) && CAN_SEE(victim, ch)) {
			if(GetMaxLevel(victim) < IMMORTALE)
				act(
					"La mano di $N ti sfiora appena.... le tue ferite si rimarginano.\n\r"
					"Una nuova forza scorre in te!", FALSE,
					victim, 0, ch, TO_CHAR);
			else {
				act("La mano di $N ti sfiora appena.....\n\r"
					"Ti senti cresciut$b,  piu' matur$b",
					FALSE, victim, 0, ch, TO_CHAR);
			}
		}

	}
}

ACTION_FUNC(do_noshout) {
	struct char_data* vict;
	struct obj_data* dummy;
	char buf[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, buf);

	if(!*buf)
		if(IS_SET(ch->specials.act, PLR_NOSHOUT)) {
			send_to_char("You can now hear shouts again.\n\r", ch);
			REMOVE_BIT(ch->specials.act, PLR_NOSHOUT);
		}
		else {
			send_to_char("From now on, you won't hear shouts.\n\r", ch);
			SET_BIT(ch->specials.act, PLR_NOSHOUT);
		}
	else if(!generic_find(arg, FIND_CHAR_WORLD, ch, &vict, &dummy)) {
		send_to_char("Couldn't find any such creature.\n\r", ch);
	}
	else if(IS_NPC(vict)) {
		send_to_char("Can't do that to a beast.\n\r", ch);
	}
	else if(GetMaxLevel(vict) >= GetMaxLevel(ch)) {
		act("$E might object to that.. better not.", 0, ch, 0, vict,
			TO_CHAR);
	}
	else if(IS_SET(vict->specials.act, PLR_NOSHOUT)
			&& (GetMaxLevel(ch) >= IMMORTALE)) {
		send_to_char("You can shout again.\n\r", vict);
		send_to_char("NOSHOUT removed.\n\r", ch);
		REMOVE_BIT(vict->specials.act, PLR_NOSHOUT);
	}
	else if(GetMaxLevel(ch) >= IMMORTALE) {
		send_to_char("The gods take away your ability to shout!\n\r", vict);
		send_to_char("NOSHOUT set.\n\r", ch);
		SET_BIT(vict->specials.act, PLR_NOSHOUT);
	}
	else {
		send_to_char("Sorry, you can't do that\n\r", ch);
	}
}

ACTION_FUNC(do_nohassle) {
	struct char_data* vict;
	struct obj_data* dummy;
	char buf[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, buf);

	if(!*buf) {
		if(IS_SET(ch->specials.act, PLR_NOHASSLE)) {
			send_to_char("You can now be hassled again.\n\r", ch);
			REMOVE_BIT(ch->specials.act, PLR_NOHASSLE);
		}
		else {
			send_to_char("From now on, you won't be hassled.\n\r", ch);
			SET_BIT(ch->specials.act, PLR_NOHASSLE);
		}
	}
	else if(!generic_find(arg, FIND_CHAR_WORLD, ch, &vict, &dummy)) {
		send_to_char("Couldn't find any such creature.\n\r", ch);
	}
	else if(IS_NPC(vict)) {
		send_to_char("Can't do that to a beast.\n\r", ch);
	}
	else if(GetMaxLevel(vict) > GetMaxLevel(ch)) {
		act("$E might object to that.. better not.", 0, ch, 0, vict,
			TO_CHAR);
	}
	else
		send_to_char(
			"The implementor won't let you set this on mortals...\n\r",
			ch);

}

ACTION_FUNC(do_stealth) {
	struct char_data* vict;
	struct obj_data* dummy;
	char buf[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, buf);

	if(!*buf) {

		if(IS_SET(ch->specials.act, PLR_STEALTH)) {
			send_to_char("STEALTH mode OFF.\n\r", ch);
			REMOVE_BIT(ch->specials.act, PLR_STEALTH);
		}
		else {
			send_to_char("STEALTH mode ON.\n\r", ch);
			SET_BIT(ch->specials.act, PLR_STEALTH);
		}
	}
	else if(!generic_find(arg, FIND_CHAR_WORLD, ch, &vict, &dummy)) {
		send_to_char("Couldn't find any such creature.\n\r", ch);
	}
	else if(IS_NPC(vict)) {
		send_to_char("Can't do that to a beast.\n\r", ch);
	}
	else if(GetMaxLevel(vict) > GetMaxLevel(ch)) {
		act("$E might object to that.. better not.", 0, ch, 0, vict,
			TO_CHAR);
	}
	else
		send_to_char(
			"The implementor won't let you set this on mortals...\n\r",
			ch);

}

void print_room(int rnum, struct room_data* rp, struct string_block* sb) {
	char buf[MAX_STRING_LENGTH];
	int dink, bits, scan;

	if((rp->sector_type < 0) || (rp->sector_type > 9)) {
		/* non-optimal */
		rp->sector_type = 0;
	}
	sprintf(buf, "%5ld %4d %-12s %s", rp->number, rnum,
			sector_types[rp->sector_type], (rp->name ? rp->name : "Empty"));
	strcat(buf, " [");

	dink = 0;
	for(bits = rp->room_flags, scan = 0; bits; scan++) {
		if(bits & (1 << scan)) {
			if(dink) {
				strcat(buf, " ");
			}
			strcat(buf, room_bits[scan]);
			dink = 1;
			bits ^= (1 << scan);
		}
	}
	strcat(buf, "]\n\r");
	append_to_string_block(sb, buf);
}

void print_death_room(int rnum, struct room_data* rp,
					  struct string_block* sb) {
	if(rp && rp->room_flags & DEATH) {
		print_room(rnum, rp, sb);
	}
}

void print_private_room(int rnum, struct room_data* rp,
						struct string_block* sb) {
	if(rp && rp->room_flags & PRIVATE) {
		print_room(rnum, rp, sb);
	}
}

struct show_room_zone_struct {
	int blank;
	int startblank, lastblank;
	int bottom, top;
	struct string_block* sb;
};

void show_room_zone(int rnum, struct room_data* rp,
					struct show_room_zone_struct* srzs) {
	char buf[MAX_STRING_LENGTH];

	if(!rp || rp->number < srzs->bottom || rp->number > srzs->top) {
		return;
	} /* optimize later*/

	if(srzs->blank && (srzs->lastblank + 1 != rp->number)) {
		sprintf(buf, "rooms %d-%d are blank\n\r", srzs->startblank,
				srzs->lastblank);
		append_to_string_block(srzs->sb, buf);
		srzs->blank = 0;
	}
	if(1 == sscanf(rp->name, "%d", &srzs->lastblank)
			&& srzs->lastblank == rp->number) {
		if(!srzs->blank) {
			srzs->startblank = srzs->lastblank;
			srzs->blank = 1;
		}
		return;
	}
	else if(srzs->blank) {
		sprintf(buf, "rooms %d-%d are blank\n\r", srzs->startblank,
				srzs->lastblank);
		append_to_string_block(srzs->sb, buf);
		srzs->blank = 0;
	}

	print_room(rnum, rp, srzs->sb);
}

ACTION_FUNC(do_show) {
	char keynome[512];
	int zone;
	char buf[MAX_STRING_LENGTH], zonenum[MAX_INPUT_LENGTH];
	struct index_data* which_i;
	int bottom = 0, top = 0, topi;
	struct string_block sb;

	if(IS_NPC(ch)) {
		return;
	}

	arg = one_argument(arg, buf);

	init_string_block(&sb);

	/* is_abbrev("", "zones") e' true: senza argomento mostra solo l'usage */
	if(!*buf) {
		append_to_string_block(&sb,
							   "Usage:\n\r"
							   "  show zones\n\r"
							   "  show (objects|mobiles) (zone#|name)\n\r"
							   "  show rare (only liv>=58)\n\r"
							   "  show rooms (zone#|death|private)\n\r"
							   "  show items (location/storage)\n\r"
							   "  show edits <name> [list]\n\r"
							   "  show db [n|name|owner]\n\r"
							   "  show db deleted [n|name|owner]\n\r"
							   "  show db history <n>\n\r"
							   "  show db history deleted <n>\n\r"
							   "  show loss <name> [detail|death] [days|time]\n\r");
		page_string_block(&sb, ch);
		destroy_string_block(&sb);
		return;
	}

	if(is_abbrev(buf, "zones")) {
		struct zone_data* zd;
		arg = one_argument(arg, keynome);

		append_to_string_block(&sb, "\n\r");
		append_to_string_block(&sb,
							   "# Zone   name                                "
							   "lifespan age     rooms     reset\n\r");

		for(zone = 0; zone <= top_of_zone_table; zone++) {
			const char* mode;
			zd = zone_table + zone;
			switch(zd->reset_mode) {
			case 0:
				mode = "never";
				break;
			case 1:
				mode = "ifempty";
				break;
			case 2:
				mode = "always";
				break;
			default:
				if(zd->reset_mode > 2) {
					if(IS_SET(zd->reset_mode, ZONE_ALWAYS)) {
						mode = "#always";
					}
					else if(IS_SET(zd->reset_mode, ZONE_EMPTY)) {
						mode = "#empty";
					}
					else {
						mode = "#never";
					}
				}
				else {
					mode = "!unknown!";
				}
			}
			sprintf(buf, "%3d %6d - %-30.30s %4dm %4dm %6d-%-6d %s\n\r",
					zone, zd->num, zd->name, zd->lifespan, zd->age,
					zd->bottom, zd->top, mode);
			append_to_string_block(&sb, buf);
		}
	}
	else if((is_abbrev(buf, "objects") && (which_i = obj_index)
			 && (topi = top_of_objt))
			|| (is_abbrev(buf, "mobiles") && (which_i = mob_index)
				&& (topi = top_of_mobt))) {
		int objn;
		struct index_data* oi;

		only_argument(arg, zonenum);
		zone = -1;
		if(sscanf(zonenum, "%i", &zone) == 1
				&& (zone < 0 || zone > top_of_zone_table)) {
			append_to_string_block(&sb,
								   "That is not a valid zone_number\n\r");
			return;
		}
		if(zone >= 0) {
			bottom = zone ? (zone_table[zone - 1].top + 1) : 0;
			top = zone_table[zone].top;
		}

		const bool showing_objects = (which_i == obj_index);
		if(showing_objects) {
			append_to_string_block(&sb, "VNUM  rnum count   db names\n\r");
		}
		else {
			append_to_string_block(&sb, "VNUM  rnum count names\n\r");
		}

		std::vector<int> match_vnums;
		std::vector<int> match_objn;
		for(objn = 0; objn < topi; objn++) {
			oi = which_i + objn;

			if((zone >= 0 && (oi->iVNum < bottom || oi->iVNum > top))
					|| (zone < 0 && !isname(zonenum, oi->name))) {
				continue;
			} /* optimize later*/
			match_vnums.push_back(oi->iVNum);
			match_objn.push_back(objn);
		}

		std::unordered_map<int, int> db_counts;
#if USE_MYSQL
		if(showing_objects) {
			mysql_inventory_counts_for_vnums(match_vnums, db_counts);
		}
#endif
		for(size_t i = 0; i < match_objn.size(); ++i) {
			oi = which_i + match_objn[i];
			if(showing_objects) {
				const int db_n = db_counts.count(oi->iVNum) ? db_counts[oi->iVNum] : 0;
				sprintf(buf, "%5d %4d %3d %4d  %s %s\n\r", oi->iVNum, match_objn[i],
						oi->number, db_n, oi->name,
						oi->pos == -1 ? "($c0009*$c0007)" : "");
			}
			else {
				sprintf(buf, "%5d %4d %3d  %s %s\n\r", oi->iVNum, match_objn[i],
						oi->number, oi->name,
						oi->pos == -1 ? "($c0009*$c0007)" : "");
			}
			append_to_string_block(&sb, buf);
		}
	}
	else if((is_abbrev(buf, "items") && (which_i = obj_index) && (topi = top_of_objt)))
	{
		int objn;
		struct index_data* oi;
		struct obj_data* obj;
		int vnum, i = 0, lp = 0;

		only_argument(arg, zonenum);

		if(strcmp(zonenum, "storage"))
		{
			for(i = 0; i < 20; i++)
			{
				if(is_abbrev(zonenum, wear_bits[i]))
				{
					break;
				}
			}
		}

		append_to_string_block(&sb, "VNUM  rnum count names\n\r");

		if(*zonenum)
		{
			for(objn = 0; objn < topi; objn++)
			{
				oi = which_i + objn;

				vnum = real_object(oi->iVNum);
				if(vnum > 0 && vnum < 99999 && oi->iVNum != 99999)
				{
					if(!strcmp(zonenum, "storage"))
					{
						if(oi->pos != -1)
						{
							continue;
						}
					}
					else
					{
						obj = read_object(oi->iVNum, VIRTUAL);
						if(!strcmp(zonenum, "lifeprot"))
						{
							lp = 0;
							for(i = 0; i < MAX_OBJ_AFFECT; i++)
							{
								if(obj->affected[i].location == APPLY_SPELL && IS_SET(obj->affected[i].modifier, AFF_LIFE_PROT))
								{
									lp = 1;
								}
							}
							if(lp == 0)
							{
								extract_obj(obj);
								continue;
							}
						}
						else if(!IS_SET(obj->obj_flags.wear_flags, (1 << i)))
						{
							extract_obj(obj);
							continue;
						}
						extract_obj(obj);
					}

					sprintf(buf, "%5d %4d %3d  %s %s %s\n\r", oi->iVNum, objn, oi->number, oi->name, oi->pos == -1 ? "($c0009*$c0007)" : "", lp == 1 ? "($c0014lp$c0007)" : "");
					append_to_string_block(&sb, buf);
				}
			}
		}
	}
	else if(is_abbrev(buf, "rooms")) {

		only_argument(arg, zonenum);

		append_to_string_block(&sb,
							   "VNUM  rnum type         name [BITS]\n\r");
		if(is_abbrev(zonenum, "death")) {
#if HASH
			hash_iterate(&room_db, reinterpret_cast<iterate_func>(print_death_room), &sb);
#else
			room_iterate(room_db,
						 reinterpret_cast<iterate_func>(print_death_room), &sb);
#endif

		}
		else if(is_abbrev(zonenum, "private")) {
#if HASH
			hash_iterate(&room_db, reinterpret_cast<iterate_func>(print_private_room), &sb);
#else
			room_iterate(room_db,
						 reinterpret_cast<iterate_func>(print_private_room),
						 &sb);
#endif

		}
		else if(sscanf(zonenum, "%i", &zone) != 1 || zone < 0
				|| zone > top_of_zone_table) {
			append_to_string_block(&sb,
								   "I need a zone number with this command\n\r");

		}
		else {
			struct show_room_zone_struct srzs;

			srzs.bottom = zone ? (zone_table[zone - 1].top + 1) : 0;
			srzs.top = zone_table[zone].top;

			srzs.blank = 0;
			srzs.sb = &sb;
#if HASH
			hash_iterate(&room_db, reinterpret_cast<iterate_func>(show_room_zone), &srzs);
#else
			room_iterate(room_db,
						 reinterpret_cast<iterate_func>(show_room_zone), &srzs);
#endif

			if(srzs.blank) {
				sprintf(buf, "rooms %d-%d are blank\n\r", srzs.startblank,
						srzs.lastblank);
				append_to_string_block(&sb, buf);
				srzs.blank = 0;
			}
		}
	}

	/*Acidus 2004-show rare*/
	else if(is_abbrev(buf, "rare")) {
		if(GetMaxLevel(ch) < MAESTRO_DEL_CREATO) {
			send_to_char("Non sei di livello sufficientemente alto.\n\r",
						 ch);
			return;
		}
		send_to_char("Lista oggetti rari e loro possessori.\n\r", ch);
		send_to_char(" \n\r", ch);
		mudlog(LOG_SYSERR, "%s ha iniziato do_show rare.", GET_NAME(ch));
		page_string(ch->desc, rarelist.c_str(), 0);
		mudlog(LOG_SYSERR, "Terminato do_show rare.");
		return;
	}
	else if(is_abbrev(buf, "loss") || is_abbrev(buf, "losses") ||
			is_abbrev(buf, "perdite")) {
#if USE_MYSQL
		char who[MAX_INPUT_LENGTH];
		char tok[MAX_INPUT_LENGTH];
		arg = one_argument(arg, who);
		ItemLossShowOpts loss_opts;
		while(arg && *arg) {
			arg = one_argument(arg, tok);
			if(!*tok) {
				break;
			}
			if(is_abbrev(tok, "detail") || is_abbrev(tok, "dettaglio") ||
			   is_abbrev(tok, "det")) {
				loss_opts.view = ItemLossShowView::Detail;
			}
			else if(is_abbrev(tok, "death") || is_abbrev(tok, "deaths") ||
					is_abbrev(tok, "morte") || is_abbrev(tok, "corpse")) {
				loss_opts.view = ItemLossShowView::Death;
			}
			else if(isdigit(static_cast<unsigned char>(*tok)) &&
					strchr(tok, ':') == nullptr && strchr(tok, '-') == nullptr) {
				loss_opts.days = atoi(tok);
			}
			else {
				loss_opts.at_filter = tok;
			}
		}
		if(!*who) {
			send_to_char(
				"Uso: show loss <nome> [detail|death] [giorni|orario]\n\r", ch);
		}
		else {
			character_item_loss_show(ch, who, loss_opts);
		}
#else
		send_to_char("MySQL non abilitato.\n\r", ch);
#endif
		destroy_string_block(&sb);
		return;
	}
	else if(is_abbrev(buf, "edits") || is_abbrev(buf, "edit")) {
#if USE_MYSQL
		char who[MAX_INPUT_LENGTH];
		char mode[MAX_INPUT_LENGTH];
		arg = one_argument(arg, who);
		only_argument(arg, mode);
		if(!*who) {
			send_to_char("Uso: show edits <nome> [list]\n\r", ch);
		}
		else {
			const bool with_list = *mode && is_abbrev(mode, "list");
			if(*mode && !with_list) {
				send_to_char("Uso: show edits <nome> [list]\n\r", ch);
			}
			else {
				object_instance_show_edit_totals(ch, who, with_list);
			}
		}
#else
		send_to_char("MySQL non abilitato.\n\r", ch);
#endif
		destroy_string_block(&sb);
		return;
	}
	else if(is_abbrev(buf, "db") || is_abbrev(buf, "instances") ||
			is_abbrev(buf, "instance")) {
#if USE_MYSQL
		char sub[MAX_INPUT_LENGTH];
		char rest[MAX_INPUT_LENGTH];
		arg = one_argument(arg, sub);
		only_argument(arg, rest);
		if(*sub && (!str_cmp(sub, "history") || !str_cmp(sub, "hist") ||
					!str_cmp(sub, "log"))) {
			char hist_key[MAX_INPUT_LENGTH];
			char hist_rest[MAX_INPUT_LENGTH];
			const char* harg = one_argument(rest, hist_key);
			only_argument(harg, hist_rest);
			bool deleted_list = false;
			const char* num = hist_key;
			if(*hist_key && (!str_cmp(hist_key, "deleted") || !str_cmp(hist_key, "del") ||
							 !str_cmp(hist_key, "delete") || !str_cmp(hist_key, "trash"))) {
				deleted_list = true;
				num = hist_rest;
			}
			if(!num || !*num || !isdigit(static_cast<unsigned char>(*num))) {
				send_to_char(
					"Uso: show db history <n>\n\r"
					"     show db history deleted <n>\n\r",
					ch);
			}
			else {
				const unsigned long long iid =
					object_instance_resolve_id(ch, num, deleted_list);
				if(iid != 0) {
					object_instance_show_history(ch, iid);
				}
			}
		}
		else if(*sub && (!str_cmp(sub, "deleted") || !str_cmp(sub, "del") ||
						 !str_cmp(sub, "delete") || !str_cmp(sub, "trash"))) {
			object_instance_show_list(ch, rest, true);
		}
		else {
			/* show db | show db <n|nome|owner> */
			object_instance_show_list(ch, sub, false);
		}
#else
		send_to_char("MySQL non abilitato.\n\r", ch);
#endif
		destroy_string_block(&sb);
		return;
	}

	else {
		append_to_string_block(&sb,
							   "Usage:\n\r"
							   "  show zones\n\r"
							   "  show (objects|mobiles) (zone#|name)\n\r"
							   "  show rare (only liv>=58)\n\r"
							   "  show rooms (zone#|death|private)\n\r"
							   "  show items (location/storage)\n\r"
							   "  show edits <name> [list]\n\r"
							   "  show db [n|name|owner]\n\r"
							   "  show db deleted [n|name|owner]\n\r"
							   "  show db history <n>\n\r"
							   "  show db history deleted <n>\n\r"
							   "  show loss <name> [detail|death] [days|time]\n\r");
	}
	page_string_block(&sb, ch);
	destroy_string_block(&sb);
}

ACTION_FUNC(do_debug) {
	char tmp[MAX_INPUT_LENGTH];
	int i;

	i = 0;
	one_argument(arg, tmp);
	i = atoi(tmp);

	if(i < 0 || i > 2) {
		send_to_char("valid values are 0, 1 and 2\n\r", ch);
	}
	else {
		sprintf(tmp, "Debug level set to %d. Probably not implemented\n\r",
				i);
		send_to_char(tmp, ch);
	}
}

ACTION_FUNC(do_invis) {
	char buf[MAX_INPUT_LENGTH];
	int level;

	if(!IS_PC(ch)) {
		return;
	}

	if(cmd == CMD_INVISIBLE && !IS_DIO_MINORE(ch)) {
		return;
	}

	if(cmd != CMD_INVISIBLE) {
		if(affected_by_spell(ch, SPELL_INVISIBLE)) {
			affect_from_char(ch, SPELL_INVISIBLE);
		}
		REMOVE_BIT(ch->specials.affected_by, AFF_INVISIBLE);
		ch->invis_level = 0;
		return;
	}

	one_argument(arg, buf);

	if(!buf[0] == '\0') {
		level = atoi(buf);
		if(level < 0) {
			level = 0;
		}
		if(level > GetMaxLevel(ch)) {
			level = GetMaxLevel(ch);
		}

		ch->invis_level = level;
		sprintf(buf, "Invis level set to %d.\n\r", level);
		send_to_char(buf, ch);

	}
	else

		if(ch->invis_level > 0) {
			ch->invis_level = 0;
			send_to_char("You are now totally visible.\n\r", ch);
		}
		else {
			ch->invis_level = DIO_MINORE;
			send_to_char("You are now invisible to all but gods.\n\r", ch);
		}

}

ACTION_FUNC(do_create) {
	int i, count, start, end;

	if(!IS_IMMORTAL(ch) || !IS_PC(ch)) {
		return;
	}

	count = sscanf(arg, "%d %d", &start, &end);
	if(count < 2) {
		send_to_char(" create <start> <end>\n\r", ch);
		return;
	}
	if(start > end) {
		send_to_char(" create <start> <end>\n\r", ch);
		return;
	}

	send_to_char("You form much order out of Chaos\n\r", ch);
	for(i = start; i <= end; i++) {
		if(!real_roomp(i)) {
			CreateOneRoom(i);
		}
	}

}

void CreateOneRoom(int loc_nr) {
	struct room_data* rp;

	char buf[256];

	allocate_room(loc_nr);
	rp = real_roomp(loc_nr);
	memset(rp, 0, sizeof(*rp));

	rp->number = loc_nr;
	if(top_of_zone_table >= 0) {
		int zone;

		for(zone = 0;
				rp->number > zone_table[zone].top
				&& zone <= top_of_zone_table; zone++)
			;
		if(zone > top_of_zone_table) {
			fprintf(stderr, "Room %ld is outside of any zone.\n",
					rp->number);
			zone--;
		}
		rp->zone = zone;
	}
	sprintf(buf, "%d", loc_nr);
	rp->name = (char*) strdup(buf);
	rp->description = (char*) strdup("Empty\n");
}

ACTION_FUNC(do_set_log) {
	char name[255];
	struct char_data* victim;
	struct obj_data* dummy;

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, name);
	if(!*name) {
		send_to_char("Usage:log <character>\n\r", ch);
		return;
	}

	if(!generic_find(arg, FIND_CHAR_WORLD, ch, &victim, &dummy)) {
		send_to_char("No such person in the world.\n\r", ch);
		return;
	}

	if(IS_NPC(victim)) {
		send_to_char("Victim is an NPC.\n\r", ch);
		return;
	}

	if(IS_AFFECTED2(victim, AFF2_LOG_ME)) {
		REMOVE_BIT(victim->specials.affected_by2, AFF2_LOG_ME);
		send_to_char("Log Bit Removed.\n\r", ch);
		return;
	}

	else {
		SET_BIT(victim->specials.affected_by2, AFF2_LOG_ME);
		send_to_char("Log Bit Set.\n\r", ch);
		return;
	}
}

void PulseMobiles(int cmd);

ACTION_FUNC(do_event) {
	int i;
	char buf[255];

	only_argument(arg, buf);
	if(IS_NPC(ch)) {
		return;
	}

	if(!*buf) {
		send_to_char("Event what? (event <mobnum>)\r\n", ch);
		return;
	}

	i = atoi(buf);

	PulseMobiles(i);
}

ACTION_FUNC(do_beep) {
	char buf[255], name[255];
	struct char_data* victim;
	struct obj_data* dummy;

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, name);
	if(!*name) {
		if(IS_SET(ch->specials.act, PLR_NOBEEP)) {
			send_to_char("Beep now ON.\n\r", ch);
			REMOVE_BIT(ch->specials.act, PLR_NOBEEP);
		}
		else {
			send_to_char("Beep now OFF.\n\r", ch);
			SET_BIT(ch->specials.act, PLR_NOBEEP);
		}
		return;
	}

	if(!generic_find(arg, FIND_CHAR_WORLD, ch, &victim, &dummy)) {
		send_to_char("No such person in the world.\n\r", ch);
		return;
	}

	if(IS_NPC(victim)) {
		send_to_char("Victim is an NPC.\n\r", ch);
		return;
	}

	if(IS_SET(victim->specials.act, PLR_NOBEEP)) {
		sprintf(buf, "%s can not be beeped right now.\n\r",
				GET_NAME(victim));
		send_to_char(buf, ch);
		return;
	}

	else {
		sprintf(buf, "%c%s is beeping you.\n\r", 7, GET_NAME(ch));
		send_to_char(buf, victim);
		sprintf(buf, "%s has been beeped.\n\r", GET_NAME(victim));
		send_to_char(buf, ch);
		return;
	}
}

ACTION_FUNC(do_cset) {
	char buf[1000], buf1[255], buf2[255], buf3[255], buf4[255];
	int i, radix;
	NODE* n;

	if(IS_NPC(ch)) {
		return;
	}
	arg = one_argument(arg, buf1);
	arg = one_argument(arg, buf2);
	arg = one_argument(arg, buf3);
	arg = one_argument(arg, buf4);

	i = atoi(buf4);

	if(!strcmp(buf1, "show")) {
		radix = HashTable[(int)(*buf2)];
		if(!radix_head[radix].next) {
			send_to_char("Spiacente, comando sconosciuto.\n\r", ch);
			return;
		}

		n = SearchForNodeByName(radix_head[radix].next, buf2, strlen(buf2));
		if(!n) {
			send_to_char("Spiacente, comando sconosciuto.\n\r", ch);
			return;
		}
		sprintf(buf,
				"Nome: %s\n\rPosizione minima: %d\n\rlivello minimo: %d\n\rNumero: %d\n\rLog Bit: %s\n\r",
				n->name, n->min_pos, n->min_level, n->number,
				(n->log ? "On" : "Off"));
		send_to_char(buf, ch);
		return;
	}

	else if(!strcmp(buf1, "set")) {
		radix = HashTable[(int)(*buf2)];
		if(!radix_head[radix].next) {
			send_to_char("Spiacente, comando sconosciuto.\n\r", ch);
			return;
		}

		n = SearchForNodeByName(radix_head[radix].next, buf2, strlen(buf2));
		if(!n) {
			send_to_char("Spiacente, comando sconosciuto.\n\r", ch);
			return;
		}

		if(n->min_level > GetMaxLevel(ch)) {
			send_to_char(
				"Non hai il potere per modificare il livello di questo comando.\n\r",
				ch);
			return;
		}

		if(!strcmp(buf3, "level")) {
			if(i < 0 || i > IMMENSO) {
				send_to_char("I livelli devono essere tra 0 e 60.\n\r", ch);
				return;
			}

			n->min_level = i;
			send_to_char("Livello modificato.\n\r", ch);
			return;
		}

		if(!strcmp(buf3, "position")) {
			if(i < 0 || i > 10) {
				send_to_char("La posizione deve essere tra 0 e 10.\n\r",
							 ch);
				return;
			}

			n->min_pos = i;
			send_to_char("Posizione modificata.\n\r", ch);
			return;
		}

	}

	else if(!strcmp(buf1, "log")) {
		radix = HashTable[(int)(*buf2)];
		if(!radix_head[radix].next) {
			send_to_char("Spiacente, comando sconosciuto.\n\r", ch);
			return;
		}

		n = SearchForNodeByName(radix_head[radix].next, buf2, strlen(buf2));
		if(!n) {
			send_to_char("Spiacente, comando sconosciuto.\n\r", ch);
			return;
		}

		if(n->log) {
			send_to_char("Log sul comando rimosso.\n\r", ch);
			n->log = 0;
			return;
		}
		else {
			send_to_char("Log sul comando settato.\n\r", ch);
			n->log = 1;
			return;
		}
	}
	send_to_char(
		"Usage: # <\"set\" | \"show\" | \"log\"> <cmd> <\"level\" | \"position\"> <level>\n\r",
		ch);
	return;
}

/* Stolen from Merc21 code. */

ACTION_FUNC(do_disconnect) {
	char tmp[255];
	struct descriptor_data* d;
	struct char_data* victim;

	if(IS_NPC(ch)) {
		return;
	}

	one_argument(arg, tmp);
	if(tmp[0] == '\0') {
		send_to_char("Disconnect whom?(discon <name>)\n\r", ch);
		return;
	}
	if(!(victim = get_char(tmp))) {
		send_to_char("No-one by that name in the world.\n\r", ch);
		return;
	}

	if(victim->desc == NULL) {
		act("$N doesn't have a descriptor.", 0, ch, 0, victim, TO_CHAR);
		return;
	}

	for(d = descriptor_list; d != NULL; d = d->next) {
		if(d == victim->desc) {
			close_socket(d);
			send_to_char("Ok.\n\r", ch);
			return;
		}
	}

	mudlog(LOG_ERROR, "Descriptor not found, do_disconnect");
	send_to_char("Descriptor not found!\n\r", ch);
	return;
}

/* From Merc21 Code, added by msw */
ACTION_FUNC(do_freeze) {
	char tmp[MAX_STRING_LENGTH];
	struct char_data* victim;

	if(IS_NPC(ch)) {
		return;
	}

	one_argument(arg, tmp);

	if(tmp[0] == '\0') {
		send_to_char("Freeze whom?(freeze <name>)\n\r", ch);
		return;
	}

	if(!(victim = get_char(tmp))) {
		send_to_char("No-one by that name in the world.\n\r", ch);
		return;
	}

	if(!IS_PC(victim) && !IS_SET(victim->specials.act, ACT_POLYSELF)) {
		send_to_char("Not on NPC's.\n\r", ch);
		return;
	}

	if(GetMaxLevel(victim) >= GetMaxLevel(ch)) {
		send_to_char("You can't freeze them!\n\r", ch);
		return;
	}
	else {
		if(IS_SET(victim->specials.act, PLR_FREEZE)) {
			REMOVE_BIT(victim->specials.act, PLR_FREEZE);
			send_to_char("You can play again.\n\r", victim);
			send_to_char("FREEZE removed.\n\r", ch);
		}
		else {
			SET_BIT(victim->specials.act, PLR_FREEZE);
			send_to_char("You can't do ANYthing!\n\r", victim);
			send_to_char("FREEZE set.\n\r", ch);
		}
		do_save(victim, "", 0);
		return;
	} /* higher than presons level */
}

/* Added by msw, to drain levels of morts/immos */

ACTION_FUNC(do_drainlevel) {
	char tmp[MAX_STRING_LENGTH];
	char buf[MAX_STRING_LENGTH];
	int numtolose, i;
	struct char_data* victim;

	if(!IS_PC(ch)) {
		return;
	}

	arg = one_argument(arg, tmp); /* victim name */
	sscanf(arg, "%d", &numtolose); /* levels to drain */

	if(tmp[0] == '\0') {
		send_to_char(
			"Drain levels from whom? (drain <name> <numbertodrain>)\n\r",
			ch);
		return;
	}

	if(!(victim = get_char(tmp))) {
		send_to_char("No-one by that name in the world.\n\r", ch);
		return;
	}

	if(IS_NPC(victim)) {
		send_to_char("Not on NPC's.\n\r", ch);
		return;
	}

	if(GetMaxLevel(victim) >= GetMaxLevel(ch)) {

		send_to_char("You can't drain them!!\n\r", ch);
		sprintf(buf, "%s tried to drain levels from you!\n\r",
				GET_NAME(ch));
		send_to_char(buf, victim);
		return;
	}
	else {

		/* do it here! */

		send_to_char(
			"You are struck by a black beam from above, it hurts!\rThe life force from your body fades and you feel yourself lose\rmemories of old times and battles.\rThe feeling fades and you shiver at a cold gust of wind.\n\r",
			victim);

		sprintf(buf, "You drain %d level(s) How Evil!\n\r", numtolose);
		send_to_char(buf, ch);

		for(i = 0; i < numtolose; i++) {
			if(GetMaxLevel(victim) <= 1) {
				i = numtolose;
				send_to_char(
					"\n\rTried to lower them below 1, can't do that.\n\r",
					ch);
			}
			else {   /* if GetmaxLevel */
				drop_level(victim, BestClassBIT(victim), TRUE);
				send_to_char(".", ch);
			} /* else GetMaxLevel */
		} /* for */

		/* all done, save the mess! */
		send_to_char("\n\rOk.\r\n", ch);
		do_save(victim, "", 0);
		return;
	}
}

ACTION_FUNC(do_god_interven) {
	char tmp[128];
	char buf[255];
	arg = one_argument(arg, tmp);

	if(!IS_PC(ch)) {
		return;
	}

	if(!*tmp) {
		send_to_char("Eh? What do you wanna intervene upon?\n\r", ch);
		send_to_char(
			"interven [type] (Type=portal,summon,astral,kill,logall,"
			"eclipse,dns,logmob)\n\r\n\r", ch);
		return;
	}

	if(!strcmp("eclipse", tmp)) {
		if(IS_SET(SystemFlags, SYS_ECLIPS)) {
			REMOVE_BIT(SystemFlags, SYS_ECLIPS);
			send_to_char(
				"You part the planets and the sun shines through!\n",
				ch);
			sprintf(buf,
					"The planets return to their normal orbit, slowly the "
					"light will returns as %s smiles.\n",
					GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "The world is enlightend");
		}
		else {
			SET_BIT(SystemFlags, SYS_ECLIPS);
			weather_info.sunlight = SUN_DARK;
			switch_light(SUN_DARK);
			send_to_char("You summon the planets and force an eclipse!\n",
						 ch);

			sprintf(buf, "The planets eclipse and hide the sun spreading "
					"darkness through out the land, as %s shouts!\n",
					GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "World has been darkened");
		}
	}
	else if(!strcmp("req", tmp)) {
		if(!IS_SET(SystemFlags, SYS_REQAPPROVE)) {
			SET_BIT(SystemFlags, SYS_REQAPPROVE);
			send_to_char("Newbie character approval required.\n\r", ch);
			mudlog(LOG_PLAYERS, "New character approval REQUIRED");
		}
		else {
			REMOVE_BIT(SystemFlags, SYS_REQAPPROVE);
			send_to_char("Newbie character approval REMOVED.\n\r", ch);
			mudlog(LOG_PLAYERS, "New character approval REMOVED");
		}
	}
	else if(!strcmp("color", tmp)) {
		if(!IS_SET(SystemFlags, SYS_NOANSI)) {
			SET_BIT(SystemFlags, SYS_NOANSI);
			send_to_char("Color codes disabled world wide.\n\r", ch);
			mudlog(LOG_PLAYERS, "Global colors disabled");
		}
		else {
			REMOVE_BIT(SystemFlags, SYS_NOANSI);
			send_to_char(
				"Color codes enabled for everyone that uses them.\n\r",
				ch);
			mudlog(LOG_PLAYERS, "Global colors enabled");
		}
	}
	else if(!strcmp("dns", tmp)) {
		if(IS_SET(SystemFlags, SYS_SKIPDNS)) {
			REMOVE_BIT(SystemFlags, SYS_SKIPDNS);
			send_to_char("Domain name searches enabled.\n\r", ch);
			mudlog(LOG_PLAYERS, "DNS Enabled");
		}
		else {
			SET_BIT(SystemFlags, SYS_SKIPDNS);
			send_to_char("Domain name searches Disabled.\n\r", ch);
			mudlog(LOG_PLAYERS, "DNS Disabled");
		}
	}
	else if(!strcmp("portal", tmp)) {
		if(IS_SET(SystemFlags, SYS_NOPORTAL)) {
			REMOVE_BIT(SystemFlags, SYS_NOPORTAL);
			send_to_char("You sort out the planes and allow portaling.\n",
						 ch);
			sprintf(buf, "%s sorts out the planes and allow portaling.\n",
					GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Portaling enabled");
		}
		else {
			SET_BIT(SystemFlags, SYS_NOPORTAL);
			send_to_char(
				"You scramble the planes to make portaling impossible.\n",
				ch);
			sprintf(buf,
					"%s scrambles the planes to make portaling impossible.\n",
					GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Portaling disabled");
		}
	}
	else if(!strcmp("astral", tmp)) {
		if(IS_SET(SystemFlags, SYS_NOASTRAL)) {
			REMOVE_BIT(SystemFlags, SYS_NOASTRAL);
			send_to_char("You shift the planes and allow astral travel.\n",
						 ch);
			sprintf(buf, "%s shifts the planes and allow astral travel.\n",
					GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Astral enabled");
		}
		else {
			SET_BIT(SystemFlags, SYS_NOASTRAL);
			send_to_char(
				"You shift the astral planes and make astral travel "
				"impossible.\n", ch);
			sprintf(buf,
					"%s shifts the astral planes and make astral travel "
					"impossible.\n", GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Astral disabled");
		}
	}
	else if(!strcmp("summon", tmp)) {
		if(IS_SET(SystemFlags, SYS_NOSUMMON)) {
			REMOVE_BIT(SystemFlags, SYS_NOSUMMON);
			send_to_char("You clear the fog to enable summons.\n", ch);
			sprintf(buf, "%s clears the fog to enable summons.\n",
					GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Summons enabled");
		}
		else {
			SET_BIT(SystemFlags, SYS_NOSUMMON);
			send_to_char("A magical fog spreads throughout the land making "
						 "summons impossible.\n", ch);
			sprintf(buf,
					"%s spreads a magical fog throughout the land making "
					"summons impossible.\n", GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Summons disabled");
		}
	}
	else if(!strcmp("kill", tmp)) {
		if(IS_SET(SystemFlags, SYS_NOKILL)) {
			REMOVE_BIT(SystemFlags, SYS_NOKILL);
			send_to_char(
				"You let the anger lose inside you and the people of the "
				"land fight.\n", ch);
			sprintf(buf, "%s lets the anger rise and the people of the "
					"land fight.\n", GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Killing enabled");
		}
		else {
			SET_BIT(SystemFlags, SYS_NOKILL);
			send_to_char(
				"You spread thoughts of peace throught the people of "
				"the land.\n", ch);
			sprintf(buf,
					"%s spreads thoughts of peace throught the people of "
					"the land.\n", GET_NAME(ch));
			send_to_all(buf);
			mudlog(LOG_PLAYERS, "Killing disabled");
		}
	}
	else if(!strcmp("logall", tmp)) {
		if(IS_SET(SystemFlags, SYS_LOGALL)) {
			REMOVE_BIT(SystemFlags, SYS_LOGALL);
			send_to_char(
				"You fire the scribe writting the history for poor "
				"workmanship.\n\r", ch);
			mudlog(LOG_PLAYERS, "Logging all disabled.");
		}
		else {
			SET_BIT(SystemFlags, SYS_LOGALL);
			send_to_char(
				"You hire a scribe to write the history of the world.\n\r",
				ch);
			mudlog(LOG_PLAYERS, "Logging all enabled");
		}
	}
	else if(!strcmp("logmob", tmp)) {
		if(IS_SET(SystemFlags, SYS_LOGMOB)) {
			REMOVE_BIT(SystemFlags, SYS_LOGMOB);
			send_to_char(
				"You fire the scribe writting the mobs' history for poor "
				"workmanship.\n\r", ch);
			mudlog(LOG_PLAYERS, "Logging mobs disabled.");
		}
		else {
			SET_BIT(SystemFlags, SYS_LOGMOB);
			send_to_char(
				"You hire a scribe to write the mobs' history.\n\r",
				ch);
			mudlog(LOG_PLAYERS, "Logging mobs enabled");
		}
	}
	else {
		send_to_char(
			"Godly powers you have, but how do you wanna use them?\n",
			ch);
	}
}

/*ACTION_FUNC(do_nuke) {  <-- Sirio - commento vecchia funzione per non perderne traccia
	struct char_data* victim;
	char buf[254], tmp[254];

	if(IS_NPC(ch)) {
		return;
	}

	arg = one_argument(arg, tmp);*/ /* victim name */

	/*if(tmp[0] == '\0') {
		send_to_char("Nuke whom?! (nuke <name>)\n\r", ch);
		return;
	}

	if(!(victim = get_char(tmp))) {
		send_to_char("No-one by that name in the world.\n\r", ch);
		return;
	}

	if(victim->in_room != ch->in_room) {
		send_to_char("That person is not in the same room as you.\n\r", ch);
		return;
	}

	if(IS_NPC(victim)) {
		send_to_char("Not on NPC's.\n\r", ch);
		return;
	}

	if(GetMaxLevel(victim) >= GetMaxLevel(ch)) {
		send_to_char("You can't nuke them!!\n\r", ch);
		sprintf(buf, "%s tried to nuke you!\n\r", GET_NAME(ch));
		send_to_char(buf, victim);
		return;
	}
	else {

		mudlog(LOG_PLAYERS, "%s just nuked %s!", GET_NAME(ch), GET_NAME(victim));
		act("$n calls forth the wrath of the gods and destroys $N!", FALSE, ch, 0, victim, TO_NOTVICT);
		act("$n reaches into $N and pulls out a fighting soul!", FALSE, ch, 0, victim, TO_NOTVICT);
		act("$N dies quickly without much a fight.", FALSE, ch, 0, victim, TO_NOTVICT);
		act("$n reaches into your chest and pulls your soul out, you die forever!", FALSE, ch, 0, victim, TO_VICT);
		act("You rip the heart and soul from $N condeming $M to instant death.", FALSE, ch, 0, victim, TO_CHAR);

		do_purge(ch, GET_NAME(victim), 0);
		Registered toon(GET_NAME(victim));
		toon.del();
		sprintf(buf, "rm -f %s/%s.*", PLAYERS_DIR, lower(GET_NAME(victim)));
		system(buf);
		mudlog(LOG_PLAYERS, buf);
		sprintf(buf, "rm -f %s/%s.dead", PLAYERS_DIR,
				lower(GET_NAME(victim)));
		system(buf);
		mudlog(LOG_PLAYERS, buf);
		sprintf(buf, "rm -f %s/%s.deaths", PLAYERS_DIR,
				lower(GET_NAME(victim)));
		system(buf);
		mudlog(LOG_PLAYERS, buf);
		sprintf(buf, "rm -f %s/%s.aux", RENT_DIR, lower(GET_NAME(victim)));
		system(buf);
		mudlog(LOG_PLAYERS, buf);
		sprintf(buf, "rm -f %s/%s", RENT_DIR, lower(GET_NAME(victim)));
		system(buf);
		mudlog(LOG_PLAYERS, buf);
		send_to_char("Nuked.\n\r", ch);
	}
}*/

ACTION_FUNC(do_nuke) { 		// SIrio - Riscritto nuke per usare il DB e prevenire incongruenze nel file .dat
	struct char_data* victim;
	char buf[254], tmp[254];

	if(IS_NPC(ch)) {
		return;
	}

	arg = one_argument(arg, tmp); /* victim name */

	if(tmp[0] == '\0') {
		send_to_char("Nuke whom?! (nuke <name>)\n\r", ch);
		return;
	}

	if(!(victim = get_char(tmp))) {
		send_to_char("No-one by that name in the world.\n\r", ch);
		return;
	}

	if(victim->in_room != ch->in_room) {
		send_to_char("That person is not in the same room as you.\n\r", ch);
		return;
	}

	if(IS_NPC(victim)) {
		send_to_char("Not on NPC's.\n\r", ch);
		return;
	}

	if(GetMaxLevel(victim) >= GetMaxLevel(ch)) {
		send_to_char("You can't nuke them!!\n\r", ch);
		sprintf(buf, "%s tried to nuke you!\n\r", GET_NAME(ch));
		send_to_char(buf, victim);
		return;
	}
	else {
        // Salvo il nome prima che 'victim' venga distrutto da do_purge
        char victim_name[80];
        strncpy(victim_name, GET_NAME(victim), sizeof(victim_name) - 1);
        victim_name[sizeof(victim_name) - 1] = '\0'; // Assicura terminazione nulla
		mudlog(LOG_PLAYERS, "%s just nuked %s!", GET_NAME(ch), victim_name);
        act("$n calls forth the wrath of the gods and destroys $N!", FALSE, ch, 0, victim, TO_NOTVICT);
		act("$n reaches into $N and pulls out a fighting soul!", FALSE, ch, 0, victim, TO_NOTVICT);
		act("$N dies quickly without much a fight.", FALSE, ch, 0, victim, TO_NOTVICT);
		act("$n reaches into your chest and pulls your soul out, you die forever!", FALSE, ch, 0, victim, TO_VICT);
		act("You rip the heart and soul from $N condeming $M to instant death.", FALSE, ch, 0, victim, TO_CHAR);

        // 1. Rimuove il personaggio dal mondo di gioco
		do_purge(ch, victim_name, 0);

        // 2. Blacklist DB (audit + blocco login); corpo PG resta in character_*
        try {
            toonPtr pg = Sql::getOne<toon>(toonQuery::name == string(victim_name));

            if(!pg || !pg->id) {
                send_to_char("Personaggio non trovato nel database (ma purgato dal gioco).\n\r", ch);
                mudlog(LOG_SYSERR, "do_nuke: %s purged from game but not found in DB.", victim_name);
            }
#if USE_MYSQL
            else if(toon_nuke_blacklist_add(Sql::getMysql(), pg->id, victim_name, GET_NAME(ch))) {
                send_to_char("Personaggio inserito in blacklist: non potra' piu' entrare.\n\r", ch);
            }
            else {
                send_to_char("ERRORE: blacklist non aggiornata (tabella assente o errore SQL).\n\r",
                             ch);
            }
#else
            else {
                send_to_char("Blacklist nuke richiede MySQL attivo.\n\r", ch);
            }
#endif
        }
        catch(const odb::exception& e) {
            mudlog(LOG_SYSERR, "do_nuke: ODB error: %s", e.what());
            send_to_char("Si e' verificato un errore critico con il database durante il nuke.\n\r", ch);
        }

        // 3. File legacy: rimossi per evitare login da .dat (dati restano su MySQL)

        // File .dat (per il login fallback)
		sprintf(buf, "rm -f %s/%s.dat", PLAYERS_DIR, lower(victim_name));
		system(buf);
		mudlog(LOG_PLAYERS, "Nuke (Cleanup): %s", buf);

        // File .dead (quello che hai visto)
		sprintf(buf, "rm -f %s/%s.dead", PLAYERS_DIR, lower(victim_name));
		system(buf);
		mudlog(LOG_PLAYERS, "Nuke (Cleanup): %s", buf);

        // File .deaths (presumibilmente esiste anche questo)
		sprintf(buf, "rm -f %s/%s.deaths", PLAYERS_DIR, lower(victim_name));
		system(buf);
		mudlog(LOG_PLAYERS, "Nuke (Cleanup): %s", buf);

        // 4. LOGICA RENT (MANTENUTA)
        // Manteniamo la cancellazione dei file di RENT (inventario)
		sprintf(buf, "rm -f %s/%s.aux", RENT_DIR, lower(victim_name));
		system(buf);
		mudlog(LOG_PLAYERS, "Nuke (Cleanup): %s", buf);
		sprintf(buf, "rm -f %s/%s", RENT_DIR, lower(victim_name));
		system(buf);
		mudlog(LOG_PLAYERS, "Nuke (Cleanup): %s", buf);

		send_to_char("Nuked.\n\r", ch);
	}
}

ACTION_FUNC(do_forgive) {
	char target[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	one_argument(arg, target);
	if(!*target) {
		send_to_char("Forgive whom? (forgive <name>)\n\r", ch);
		return;
	}

#if USE_MYSQL
	try {
		unsigned long long toon_id = 0;
		toonPtr pg = Sql::getOne<toon>(toonQuery::name == string(target));
		if(pg && pg->id) {
			toon_id = pg->id;
		}

		DB* db = Sql::getMysql();
		if(!toon_nuke_table_exists(db)) {
			send_to_char("Tabella blacklist assente sul database.\n\r", ch);
			return;
		}

		if(!toon_nuke_is_blocked(db, toon_id, target)) {
			send_to_char("Quel personaggio non risulta nella blacklist nuke.\n\r", ch);
			return;
		}

		if(toon_nuke_blacklist_remove(db, toon_id, target)) {
			const string msg = string("Hai perdonato ") + target +
							   ": puo' di nuovo tentare il login.\n\r";
			send_to_char(msg.c_str(), ch);
			mudlog(LOG_PLAYERS, "%s forgave %s (removed from nuke blacklist).", GET_NAME(ch),
				   target);
		}
		else {
			send_to_char("Errore nella rimozione dalla blacklist.\n\r", ch);
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "do_forgive: %s", e.what());
		send_to_char("Errore database durante il forgive.\n\r", ch);
	}
#else
	(void)target;
	send_to_char("Forgive richiede MySQL attivo.\n\r", ch);
#endif
}

ACTION_FUNC(do_force_rent) {
	char tmp[MAX_STRING_LENGTH];
	struct char_data* victim;

	if(!IS_PC(ch)) {
		return;
	}

	one_argument(arg, tmp);

	if(tmp[0] == '\0') {
		send_to_char("Force rent whom? (forcerent <name>|<alldead>)\n\r",
					 ch);
		return;
	}

	if(!strcmp(tmp, "alldead")) {
		for(victim = character_list; victim; victim = victim->next) {
			if(!IS_LINKDEAD(victim) && !IS_POLY(victim)) {
				continue;
			}
			if(GetMaxLevel(victim) >= GetMaxLevel(ch)) {
				if(CAN_SEE(ch, victim)) {
					send_to_char("You can't forcerent them!\n\r", ch);
				}
				continue;
			}
			forcerent_extract_player(victim);
		}
		send_to_char("Tutti i personaggi LD sono stati rentati.\n\r", ch);
		return;
	} /* alldead */

	if(!(victim = get_char(tmp))) {
		send_to_char("No-one by that name in the world.\n\r", ch);
		return;
	}

	if(IS_NPC(victim)) {
		send_to_char("Not on NPC's.\n\r", ch);
		return;
	}

	if(GetMaxLevel(victim) >= GetMaxLevel(ch)) {
		send_to_char("You can't forcerent them!\n\r", ch);
		return;
	}
	else {
		forcerent_extract_player(victim);
		send_to_char("Fatto.\n\r", ch);
		return;
	} /* higher than presons level */
}

/*void save_ghost_forcerent(struct char_data* ch)  <-- commentata per inserire la nuova funzione che scrive prima sul db
{
    struct char_file_u tmp_store;
    FILE* fl;
    char szFileName[200];

    if(!IS_SET(ch->specials.act,PLR_NEW_EQ))
    {
        SET_BIT(ch->specials.act,PLR_NEW_EQ);
    }

    char_to_store(ch, &tmp_store);
    tmp_store.load_room = AUTO_RENT;

    sprintf(szFileName, "%s/%s.dat", PLAYERS_DIR, lower(ch->player.name));
    if((fl = fopen(szFileName, "r+b")) == NULL)
    {
        if((fl = fopen(szFileName, "wb")) == NULL)
        {
            mudlog(LOG_ERROR, "Cannot create file %s for saving player.", szFileName);
            return;
        }
    }

    rewind(fl);
    fwrite(&tmp_store, sizeof(struct char_file_u), 1, fl);
    fclose(fl);

}*/

WizardCharLoadStatus wizard_load_char_store(const char* name, char_file_u& st)
{
	if(!name || !*name) {
		return WizardCharLoadStatus::NotFound;
	}

	bool block_file_fallback = false;

#if USE_MYSQL
	try {
		toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
		if(pg && pg->id) {
			DB* db = Sql::getMysql();
			if(toon_nuke_table_exists(db) && toon_nuke_is_blocked(db, pg->id, name)) {
				return WizardCharLoadStatus::Nuked;
			}
			if(toon_needs_migration(db, *pg)) {
				LegacyImportReport rep {};
				if(legacy_import_character_mysql(name, rep)) {
					mudlog(LOG_CONNECT, "wizard_load: lazy migration OK for %s (%s)", name,
						   rep.message.c_str());
					legacy_archive_migrated_player(name);
				}
				else {
					mudlog(LOG_SYSERR, "wizard_load: lazy migration FAILED for %s (%s)", name,
						   rep.message.c_str());
				}
			}
			if(toon_migration_sanity_check(db, *pg) && load_char_mysql(name, &st)) {
				mudlog(LOG_PLAYERS, "wizard_load: loaded %s from MySQL", name);
				return WizardCharLoadStatus::Ok;
			}
			if(toon_is_migrated(db, *pg)) {
				block_file_fallback = true;
				mudlog(LOG_SYSERR,
					   "wizard_load: MySQL load failed for migrated %s - no file fallback", name);
			}
			else {
				mudlog(LOG_SYSERR,
					   "wizard_load: MySQL load failed/sanity KO for %s, fallback to file", name);
			}
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "wizard_load: ODB error for %s: %s", name, e.what());
	}
#endif

	if(!block_file_fallback && load_char(name, &st)) {
		mudlog(LOG_PLAYERS, "wizard_load: loaded %s from file", name);
#if USE_MYSQL
		try {
			toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
			if(pg && pg->id) {
				if(!pg->title.empty()) {
					std::snprintf(st.title, sizeof(st.title), "%s", pg->title.c_str());
				}
			}
		}
		catch(const odb::exception& e) {
			mudlog(LOG_SYSERR, "wizard_load: toon sync on file load: %s", e.what());
		}
#endif
		return WizardCharLoadStatus::Ok;
	}

#if USE_MYSQL
	if(block_file_fallback) {
		return WizardCharLoadStatus::MysqlFailed;
	}
#endif
	return WizardCharLoadStatus::NotFound;
}

void save_ghost_forcerent(struct char_data* ch)
{
	struct char_file_u tmp_store;
	FILE* fl = nullptr;
	char szFileName[200];

	if(!IS_PC(ch)) {
		return;
	}

	if(!IS_SET(ch->specials.act, PLR_NEW_EQ)) {
		SET_BIT(ch->specials.act, PLR_NEW_EQ);
	}

	char_to_store(ch, &tmp_store);
	tmp_store.load_room = AUTO_RENT;
	/* la password non passa dal salvataggio (vedi db_update_toon_registry_tx) */
	tmp_store.pwd[0] = '\0';

	try {
		toonPtr pg = Sql::getOne<toon>(toonQuery::name == string(GET_NAME(ch)));
		if(!pg || !pg->id) {
			mudlog(LOG_SYSERR, "save_ghost_forcerent: toon not found in DB for %s",
				   GET_NAME(ch));
		}
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "save_ghost_forcerent: DB fetch error: %s", e.what());
	}

#if USE_MYSQL
	if(toon_is_migrated_by_name(GET_NAME(ch))) {
		if(!save_character_to_db(ch, &tmp_store, nullptr, CHAR_DB_SAVE_BODY_TOON)) {
			mudlog(LOG_SYSERR, "save_ghost_forcerent: save_character_to_db failed for %s",
				   GET_NAME(ch));
		}
		else {
			mudlog(LOG_SAVE, "save_ghost_forcerent: skip .dat for migrated %s", GET_NAME(ch));
		}
		return;
	}
#endif

	sprintf(szFileName, "%s/%s.dat", PLAYERS_DIR, lower(ch->player.name));
	if((fl = fopen(szFileName, "r+b")) == nullptr) {
		if((fl = fopen(szFileName, "wb")) == nullptr) {
			mudlog(LOG_ERROR, "Cannot create file %s for saving player.", szFileName);
			return;
		}
	}

	rewind(fl);
	fwrite(&tmp_store, sizeof(struct char_file_u), 1, fl);
	fclose(fl);
}

/*ACTION_FUNC(do_ghost) {
	char find_name[80];
	struct char_file_u tmp_store;
	struct char_data* tmp_ch, *vict;

	if(!IS_PC(ch)) {
		return;
	}

	one_argument(arg, find_name);

	if(find_name[0] == '\0') {
		send_to_char("Ghost play who?? (ghost <name>)\n\r", ch);
		return;
	}

	if((vict = get_char(find_name))) {
		send_to_char("Person is online, cannot control the living.\n\r",
					 ch);
		return;
	}

	if(load_char(find_name, &tmp_store)) {
		CREATE(tmp_ch, struct char_data, 1);
		clear_char(tmp_ch);
		store_to_char(&tmp_store, tmp_ch);
		reset_char(tmp_ch);
		load_char_objs(tmp_ch, TRUE);
		save_ghost_forcerent(tmp_ch);*/       // salvo il pg senza desc
//send_to_char("stop5\n\r",ch);
//return;
		/*save_char(tmp_ch, AUTO_RENT, 0);
		tmp_ch->next = character_list;
		character_list = tmp_ch;
		tmp_ch->specials.tick = plr_tick_count++;

		if(plr_tick_count == PLR_TICK_WRAP) {
			plr_tick_count = 0;
		}

		char_to_room(tmp_ch, ch->in_room);

		tmp_ch->desc = NULL;

		act("$n calls forth the soul of $N and they come.", FALSE, ch, 0,
			tmp_ch,
			TO_ROOM);
		act("The soul of $N rises forth from the mortal lands.", FALSE, ch,
			0, tmp_ch, TO_ROOM);

		act("You call forth the soul of $N.", FALSE, ch, 0, tmp_ch,
			TO_CHAR);
		send_to_char("Be sure to forcerent them when done!\n\r", ch);
	}
	else {
		send_to_char("That person does not exist.\n\r", ch);
	}
}*/

ACTION_FUNC(do_ghost) {		// ghost aggiornato per usare il DB
	char find_name[80];
	struct char_file_u tmp_store;
	struct char_data* tmp_ch, *vict;

	if(!IS_PC(ch)) {
		return;
	}

	one_argument(arg, find_name);

	if(find_name[0] == '\0') {
		send_to_char("Ghost play who?? (ghost <name>)\n\r", ch);
		return;
	}

	if((vict = get_char(find_name))) {
		send_to_char("Person is online, cannot control the living.\n\r",
					 ch);
		return;
	}

#if USE_MYSQL
	{
		const std::string ghost_name {find_name};
		const toonPtr pg = Sql::getOne<toon>(toonQuery::name == ghost_name);
		const unsigned long long toon_id = pg ? pg->id : 0ULL;
		if(edit_portal_session_blocks_login(Sql::getMysql(), toon_id, ghost_name.c_str())) {
			send_to_char("Quel PG ha una sessione attiva sul portale edit (o un salvataggio in corso): "
						 "riprova quando ha chiuso.\n\r", ch);
			mudlog(LOG_CHECK, "do_ghost: %s bloccato su %s (sessione/job portale edit)",
				   GET_NAME(ch), ghost_name.c_str());
			return;
		}
	}
#endif

	switch(wizard_load_char_store(find_name, tmp_store)) {
	case WizardCharLoadStatus::Nuked:
		send_to_char("Questo personaggio e' stato bandito e non puo' essere evocato.\n\r", ch);
		return;
	case WizardCharLoadStatus::MysqlFailed:
		send_to_char(
			"Impossibile caricare il corpo da MySQL (migrazione incompleta o dati mancanti).\n\r",
			ch);
		return;
	case WizardCharLoadStatus::NotFound:
		send_to_char("That person does not exist.\n\r", ch);
		return;
	case WizardCharLoadStatus::Ok:
		break;
	}

	CREATE(tmp_ch, struct char_data, 1);
	clear_char(tmp_ch);
	store_to_char(&tmp_store, tmp_ch);
	reset_char_and_load_objs(tmp_ch, TRUE);
	save_ghost_forcerent(tmp_ch);
	tmp_ch->next = character_list;
	character_list = tmp_ch;
	tmp_ch->specials.tick = plr_tick_count++;

	if(plr_tick_count == PLR_TICK_WRAP) {
		plr_tick_count = 0;
	}

	char_to_room(tmp_ch, ch->in_room);
	tmp_ch->desc = nullptr;

	act("$n calls forth the soul of $N and they come.", FALSE, ch, 0, tmp_ch, TO_ROOM);
	act("The soul of $N rises forth from the mortal lands.", FALSE, ch, 0, tmp_ch, TO_ROOM);
	act("You call forth the soul of $N.", FALSE, ch, 0, tmp_ch, TO_CHAR);
	send_to_char("Be sure to forcerent them when done!\n\r", ch);
}

ACTION_FUNC(do_repairinv) {
	char find_name[MAX_INPUT_LENGTH];
	char buf[MAX_STRING_LENGTH];

	if(!IS_PC(ch)) {
		return;
	}

	one_argument(arg, find_name);
	if(find_name[0] == '\0') {
		send_to_char("Uso: repairinv <nome-pg>\n\r", ch);
		return;
	}

	struct char_data* vict = get_char(find_name);
	if(vict != nullptr) {
		if(IS_NPC(vict)) {
			send_to_char("Non sui mob.\n\r", ch);
			return;
		}

		const int misplaced = inventory_repair_count_misplaced(vict);
		if(misplaced <= 0) {
			send_to_char("Inventario gia' a posto.\n\r", ch);
			return;
		}

		const int fixed = inventory_repair_fix_misplaced(vict, ch);
		std::snprintf(buf, sizeof(buf),
					  "Riparato inventario di %s: %d oggetto/i spostato/i (erano %d fuori posto).\n\r",
					  GET_NAME(vict), fixed, misplaced);
		send_to_char(buf, ch);
		if(vict != ch && vict->desc != nullptr) {
			std::snprintf(buf, sizeof(buf),
						  "Gli Dei hanno sistemato %d oggetto/i nel tuo inventario.\n\r", fixed);
			send_to_char(buf, vict);
		}
		return;
	}

	struct char_file_u tmp_store;
	switch(wizard_load_char_store(find_name, tmp_store)) {
	case WizardCharLoadStatus::Nuked:
		send_to_char("Questo personaggio e' stato bandito.\n\r", ch);
		return;
	case WizardCharLoadStatus::MysqlFailed:
		send_to_char(
			"Impossibile caricare il personaggio da MySQL (migrazione incompleta o dati mancanti).\n\r",
			ch);
		return;
	case WizardCharLoadStatus::NotFound:
		send_to_char("Personaggio inesistente.\n\r", ch);
		return;
	case WizardCharLoadStatus::Ok:
		break;
	}

	struct char_data* tmp_ch = nullptr;
	CREATE(tmp_ch, struct char_data, 1);
	clear_char(tmp_ch);
	store_to_char(&tmp_store, tmp_ch);
	tmp_ch->in_room = NOWHERE;
	tmp_ch->desc = nullptr;
	reset_char_and_load_objs(tmp_ch, TRUE);

	const int misplaced = inventory_repair_count_misplaced(tmp_ch);
	if(misplaced <= 0) {
		send_to_char("Inventario offline gia' a posto.\n\r", ch);
		inventory_repair_destroy_temp_char(tmp_ch);
		return;
	}

	const int fixed = inventory_repair_fix_misplaced(tmp_ch, ch);
	std::snprintf(buf, sizeof(buf),
				  "Riparato inventario offline di %s: %d oggetto/i spostato/i (erano %d fuori posto). "
				  "Salvato.\n\r",
				  find_name, fixed, misplaced);
	send_to_char(buf, ch);
	inventory_repair_destroy_temp_char(tmp_ch);
}

ACTION_FUNC(do_mforce) {
	struct char_data* vict;
	char buf[150];

	if(IS_NPC(ch) && (cmd != 0)) {
		return;
	}
	const auto [victimName, forceCmd] = chop_argument(arg, 99, 99);
	mudlog(LOG_ALWAYS, "%s -> %s = %s", arg, victimName.c_str(), forceCmd.c_str());

	if(victimName.empty() || forceCmd.empty()) {
		send_to_char("Who do you wish to force to do what?\n\r", ch);
	}
	else if(str_cmp("all", victimName.c_str())) {
		if(!(vict = get_char_vis(ch, victimName.c_str()))) {
			send_to_char("No-one by that name here..\n\r", ch);
		}
		else {
			if(IS_PC(vict)) {
				send_to_char("Oh no you don't!!\n\r", ch);
			}
			else {
				safe_sprintf(buf, "$n has forced you to '%s'.", forceCmd.c_str());
				act(buf, FALSE, ch, 0, vict, TO_VICT);
				send_to_char("Ok.\n\r", ch);
				command_interpreter(vict, forceCmd.c_str());
			}
		}
	}
	else {   /* force all */
		for(vict = real_roomp(ch->in_room)->people; vict;
				vict = vict->next_in_room) {
			if(vict != ch && !IS_PC(vict)) {
				sprintf(buf, "$n has forced you to '%s'.", forceCmd.c_str());
				act(buf, FALSE, ch, 0, vict, TO_VICT);
				command_interpreter(vict, forceCmd.c_str());
			}
		}
		send_to_char("Ok.\n\r", ch);
	}
}

/**
 * Clone dal prototipo con i nomi dell'originale (comportamento storico, usato
 * da CloneChar per le ombre dei PG e come base di clone_obj_full):
 * read_object del vnum e copia solo name/short/description.
 */
struct obj_data* clone_obj_proto(struct obj_data* obj) {
	struct obj_data* ocopy = NULL;

	if(obj->item_number >= 0) {
		ocopy = read_object(obj->item_number, REAL);
		if(ocopy == NULL) {
			return NULL;
		}
		/* clear */
		if(ocopy->name) {
			free(ocopy->name);
		}
		if(ocopy->short_description) {
			free(ocopy->short_description);
		}
		if(ocopy->description) {
			free(ocopy->description);
		}

		/* copy */
		if(obj->name) {
			ocopy->name = strdup(obj->name);
		}
		else {
			ocopy->name = NULL;
		}

		if(obj->short_description) {
			ocopy->short_description = strdup(obj->short_description);
		}
		else {
			ocopy->short_description = NULL;
		}

		if(obj->description) {
			ocopy->description = strdup(obj->description);
		}
		else {
			ocopy->description = NULL;
		}
	}

	return ocopy;
}

/**
 * Prototipo puro (cloneoriginal): read_object del vnum e basta, niente
 * stringhe ne' stato dell'originale. NULL se l'oggetto non ha prototipo.
 */
struct obj_data* clone_obj_pure(struct obj_data* obj) {
	if(obj == NULL || obj->item_number < 0) {
		return NULL;
	}
	return read_object(obj->item_number, REAL);
}

/* Nome storico: resta il clone dal prototipo (CloneChar in snew.cpp). */
struct obj_data* clone_obj(struct obj_data* obj) {
	return clone_obj_proto(obj);
}

/**
 * Clone con le modifiche: parte da clone_obj_proto (oggetto nuovo, in
 * object_list, contatori e ex_description del prototipo) e copia lo stato
 * editato dell'originale. Non copia: posizione e liste (in_room, carried_by,
 * equipped_by, in_obj, contains, next*, eq_pos), id MySQL e digest
 * (db_*_id, instance_digest: il clone e' un oggetto nuovo), timer (riparte
 * da quello del prototipo), iGeneric/pGeneric delle procedure speciali,
 * extra description e messaggi di wear proibito (restano del prototipo).
 */
struct obj_data* clone_obj_full(struct obj_data* obj) {
	struct obj_data* ocopy = clone_obj_proto(obj);
	if(ocopy == NULL) {
		return NULL;
	}

	if(ocopy->action_description) {
		free(ocopy->action_description);
		ocopy->action_description = NULL;
	}
	if(obj->action_description) {
		ocopy->action_description = strdup(obj->action_description);
	}

	const int proto_timer = ocopy->obj_flags.timer;
	ocopy->obj_flags = obj->obj_flags; /* tipo, wear, extra/extra2, bitvector, value, peso, costi */
	ocopy->obj_flags.timer = proto_timer;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		ocopy->affected[i] = obj->affected[i];
	}

	ocopy->char_vnum = obj->char_vnum;
	std::memcpy(ocopy->personal_owner, obj->personal_owner, sizeof(ocopy->personal_owner));
	ocopy->personal_owner[sizeof(ocopy->personal_owner) - 1] = '\0';
	ocopy->dust_hp = obj->dust_hp;
	ocopy->dust_mana = obj->dust_mana;
	ocopy->dust_move = obj->dust_move;
	ocopy->dust_hp_regen = obj->dust_hp_regen;
	ocopy->dust_mana_regen = obj->dust_mana_regen;
	ocopy->dust_move_regen = obj->dust_move_regen;
	ocopy->dust_spellfail = obj->dust_spellfail;

	/* Edit fuori dai limiti di zona: anche il clone non conta nel prototipo. */
	if(obj->zone_limit_exempt && !ocopy->zone_limit_exempt) {
		object_exclude_from_zone_limit(ocopy);
	}
	return ocopy;
}

/**
 * Somma degli APPLY a location loc che eq indossato e affect (spell) danno
 * al mob (o al PG): serve a riportare hit/mana/move/AC/hitroll/damroll al
 * valore base prima di rimettere l'eq clonato (equip_char li riapplica).
 * Usata anche da CloneChar (snew.cpp) per le ombre dei PG.
 */
long clone_mob_applied(const struct char_data* mob, int loc) {
	long tot = 0;
	for(int j = 0; j < MAX_WEAR; ++j) {
		const struct obj_data* eq = mob->equipment[j];
		if(eq == nullptr) {
			continue;
		}
		for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
			if(eq->affected[i].location == loc) {
				tot += eq->affected[i].modifier;
			}
		}
	}
	for(const struct affected_type* af = mob->affected; af != nullptr; af = af->next) {
		if(af->location == loc) {
			tot += af->modifier;
		}
	}
	return tot;
}

namespace {

using CloneObjFn = struct obj_data* (*)(struct obj_data*);

/**
 * Oggetti editati (flag EDIT, messo da oedit, osave db, editman): clone non
 * li clona. EDIT vince anche se l'oggetto e' PERSONAL o HAS-GEMS
 * (ITEM2_INSERT): quelli si clonano solo senza EDIT. cloneoriginal invece
 * parte dal prototipo puro, quindi non blocca e non salta niente.
 */
[[nodiscard]] bool clone_obj_is_edit(const struct obj_data* obj) {
	return obj != nullptr && IS_SET(obj->obj_flags.extra_flags2, ITEM2_EDIT);
}

/**
 * Clona il contenuto di obj dentro to, ricorsivo. Con skipped (clone) gli
 * oggetti editati vengono saltati, con quello che contengono, e contati;
 * senza (CloneChar, cloneoriginal) si clona tutto.
 */
void clone_container_with(struct obj_data* to, struct obj_data* obj, CloneObjFn fn,
						  int* skipped = nullptr) {
	for(struct obj_data* tmp = obj->contains; tmp; tmp = tmp->next_content) {
		if(skipped != nullptr && clone_obj_is_edit(tmp)) {
			++*skipped;
			continue;
		}
		struct obj_data* ocopy = fn(tmp);
		if(ocopy != NULL) {
			if(tmp->contains) {
				clone_container_with(ocopy, tmp, fn, skipped);
			}
			obj_to_obj(ocopy, to);
		}
	}
}

/**
 * Clone "nuovo" del mob: oltre alle stringhe copia le stat base modificate
 * rispetto al prototipo. Le stat che eq e spell alterano vengono depurate
 * con clone_mob_applied; abilities sono gia' la base (tmpabilities = effettive).
 */
void clone_mob_stats(struct char_data* mcopy, const struct char_data* mob) {
	auto base = [mob](long cur, std::initializer_list<int> locs) {
		long v = cur;
		for(int loc : locs) {
			v -= clone_mob_applied(mob, loc);
		}
		return v;
	};

	mcopy->abilities = mob->abilities;
	mcopy->tmpabilities = mob->abilities;

	mcopy->points.max_hit = static_cast<sh_int>(base(mob->points.max_hit, {APPLY_HIT}));
	mcopy->points.max_mana = static_cast<sh_int>(base(mob->points.max_mana, {APPLY_MANA}));
	mcopy->points.max_move = static_cast<sh_int>(base(mob->points.max_move, {APPLY_MOVE}));
	mcopy->points.hit = mcopy->points.max_hit;
	mcopy->points.mana = mcopy->points.max_mana;
	mcopy->points.move = mcopy->points.max_move;
	mcopy->points.armor = static_cast<sh_int>(base(mob->points.armor, {APPLY_AC}));
	mcopy->points.hitroll = static_cast<sbyte>(
		base(mob->points.hitroll, {APPLY_HITROLL, APPLY_HITNDAM, APPLY_HITNSP}));
	mcopy->points.damroll =
		static_cast<sbyte>(base(mob->points.damroll, {APPLY_DAMROLL, APPLY_HITNDAM}));
	mcopy->points.gold = mob->points.gold;
	mcopy->points.exp = mob->points.exp;

	for(int i = 0; i < ABS_MAX_CLASS; ++i) {
		mcopy->player.level[i] = mob->player.level[i];
	}
	mcopy->specials.act = mob->specials.act;
	SET_BIT(mcopy->specials.act, ACT_ISNPC);
	mcopy->specials.alignment = mob->specials.alignment;
	mcopy->specials.damnodice = mob->specials.damnodice;
	mcopy->specials.damsizedice = mob->specials.damsizedice;
}

void do_clone_mode(struct char_data* ch, const char* arg, bool full) {
	struct char_data* mob, *mcopy;
	struct obj_data* obj, *ocopy;
	char type[100], name[100], buf[100];
	int j, i, count, where;
	/* clone: copia con le modifiche; cloneoriginal: prototipo puro */
	const CloneObjFn clone_fn = full ? clone_obj_full : clone_obj_pure;
	const char* usage = full ? "uso: Clone <mob/obj> nome [count]\r\n"
							 : "uso: Cloneoriginal <mob/obj> nome [count]\r\n";
	const char* tag = full ? "" : " (originale)";
	int skipped_edit = 0; /* oggetti editati saltati in eq/inventario/contenitori */
	/* solo clone salta gli EDIT: cloneoriginal parte dal prototipo */
	int* const skip = full ? &skipped_edit : nullptr;

	if(IS_NPC(ch)) {
		return;
	}

	arg = one_argument(arg, type);
	if(!*type) {
		send_to_char(usage, ch);
		return;
	}
	arg = one_argument(arg, name);
	if(!*name) {
		send_to_char(usage, ch);
		return;
	}
	arg = one_argument(arg, buf);
	if(!*buf) {
		count = 1;
	}
	else {
		count = atoi(buf);
	}
	if(!count || (count > 20 && !IS_IMMENSO(ch))) {
		send_to_char("Il numero di cloni deve essere inferiore a 20.\r\n",
					 ch);
		return;
	}

	if(is_abbrev(type, "mobile")) {
		if((mob = get_char_room_vis(ch, name)) == 0) {
			send_to_char("Non riesci a trovare quella creatura.\r\n", ch);
			return;
		}
		if(IS_PC(mob)) {
			/* PG: ombra (CloneChar), uguale per clone e cloneoriginal */
			for(i = 0; i < count; i++) {
				if(CloneChar(mob, ch->in_room) == nullptr) {
					send_to_char("Non riesci a creare l'ombra.\r\n", ch);
					return;
				}
				act("$n crea l'ombra di $N!", FALSE, ch, 0, mob, TO_ROOM);
				act("Hai creato l'ombra di $N.", FALSE, ch, 0, mob, TO_CHAR);
			}
			return;
		}
		if(mob->nr < 0) {
			send_to_char("Non puoi clonarlo\r\n", ch);
			return;
		}
		for(i = 0; i < count; i++) {
			mcopy = read_mobile(mob->nr, REAL);
			if(mcopy == NULL) {
				return;
			}
			/* clone: nomi e descrizioni dell'originale; cloneoriginal: quelli
			 * del prototipo, come escono da read_mobile */
			if(full) {
				/* clear */
				if(mcopy->player.name) {
					free(mcopy->player.name);
				}
				if(mcopy->player.short_descr) {
					free(mcopy->player.short_descr);
				}
				if(mcopy->player.long_descr) {
					free(mcopy->player.long_descr);
				}
				if(mcopy->player.description) {
					free(mcopy->player.description);
				}

				/* copy */
				if(mob->player.name) {
					mcopy->player.name = strdup(mob->player.name);
				}
				else {
					mcopy->player.name = NULL;
				}

				if(mob->player.short_descr) {
					mcopy->player.short_descr = strdup(mob->player.short_descr);
				}
				else {
					mcopy->player.short_descr = NULL;
				}

				if(mob->player.long_descr) {
					mcopy->player.long_descr = strdup(mob->player.long_descr);
				}
				else {
					mcopy->player.long_descr = NULL;
				}

				if(mob->player.description) {
					mcopy->player.description = strdup(mob->player.description);
				}
				else {
					mcopy->player.description = NULL;
				}
			}

			/* clone nuovo: stat base del mob (prima dell'eq, che le riapplica) */
			if(full) {
				clone_mob_stats(mcopy, mob);
			}

			/* clone EQ equiped */
			for(j = 0; j < MAX_WEAR; j++) {
				if(mob->equipment[j]) {
					if(full && clone_obj_is_edit(mob->equipment[j])) {
						++skipped_edit;
						continue;
					}
					/* clone mob->equipment[j] */
					if((ocopy = clone_fn(mob->equipment[j])) != NULL) {
						if(mob->equipment[j]->contains) {
							clone_container_with(ocopy, mob->equipment[j], clone_fn, skip);
						}
						equip_char(mcopy, ocopy, j);
					}
				}
			}

			/* clone EQ carried */
			if(mob->carrying) {
				for(obj = mob->carrying; obj; obj = obj->next_content) {
					if(full && clone_obj_is_edit(obj)) {
						++skipped_edit;
						continue;
					}
					if((ocopy = clone_fn(obj)) != NULL) {
						if(obj->contains) {
							clone_container_with(ocopy, obj, clone_fn, skip);
						}
						/* move obj to cloned mobs carrying */
						obj_to_char(ocopy, mcopy);
					}
				} /* end for */
			}

			/* put */
			char_to_room(mcopy, ch->in_room);
			/* il nome e' quello del clone (con cloneoriginal: del prototipo) */
			act("$n ha clonato $N!", FALSE, ch, 0, mcopy, TO_ROOM);
			snprintf(buf, sizeof(buf), "Hai clonato $N%s.", tag);
			act(buf, FALSE, ch, 0, mcopy, TO_CHAR);
		} /* end mob clone for */

	}
	else if(is_abbrev(type, "object")) {
		if((obj = get_obj_in_list_vis(ch, name, ch->carrying))) {
			where = 1;
		}
		else if((obj = get_obj_in_list_vis(ch, name,
										   real_roomp(ch->in_room)->contents))) {
			where = 2;
		}
		else {
			send_to_char("Non riesci a trovare quell'oggetto.\r\n", ch);
			return;
		}
		if(obj->item_number < 0) {
			send_to_char("Non puoi clonarlo.\r\n", ch);
			return;
		}
		if(full && clone_obj_is_edit(obj)) {
			send_to_char("Non puoi clonare un oggetto editato.\r\n", ch);
			return;
		}
		if(GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) {
			switch(obj_index[obj->item_number].iVNum) {
			case 1600:
				send_to_char("Oh no! Basta ebony kris. C'e il kris d'ebano "
							 "ora!\n\r", ch);
				return;
			case 5311:
				send_to_char(
					"Oh no! Basta mercury's boots. Ci sono gli stivali di "
					"Mercurio ora!\n\r", ch);
				return;
			case 13702:
				send_to_char(
					"Oh no! Basta lion skin. C'e la pelle del Leone "
					"ora!\n\r", ch);
				return;
			}
		}
		for(i = 0; i < count; i++) {
			ocopy = clone_fn(obj);
			if(ocopy == NULL) {
				return;
			}
			if(obj->contains) {
				clone_container_with(ocopy, obj, clone_fn, skip);
			}
			/* put */
			if(where == 1) {
				obj_to_char(ocopy, ch);
			}
			else {
				obj_to_room(ocopy, ch->in_room);
			}
			act("$n ha clonato $p!", FALSE, ch, ocopy, 0, TO_ROOM);
			snprintf(buf, sizeof(buf), "Hai clonato $p%s.", tag);
			act(buf, FALSE, ch, ocopy, 0, TO_CHAR);
		}
	}
	else {
		send_to_char(usage, ch);
		return;
	}
	if(skipped_edit > 0) {
		snprintf(buf, sizeof(buf), "(%d %s non clonat%s)\r\n", skipped_edit,
				 skipped_edit == 1 ? "oggetto editato" : "oggetti editati",
				 skipped_edit == 1 ? "o" : "i");
		send_to_char(buf, ch);
	}
}

} // namespace

void clone_container_obj(struct obj_data* to, struct obj_data* obj) {
	clone_container_with(to, obj, clone_obj_proto);
}

void clone_container_obj_full(struct obj_data* to, struct obj_data* obj) {
	clone_container_with(to, obj, clone_obj_full);
}

/* clone: copia con le modifiche (oggetti, eq/inventario, stat base dei mob). */
ACTION_FUNC(do_clone) {
	do_clone_mode(ch, arg, true);
}

/* cloneoriginal: prototipo puro (oggetto, mob e il suo eq), EDIT compresi. */
ACTION_FUNC(do_cloneoriginal) {
	do_clone_mode(ch, arg, false);
}

ACTION_FUNC(do_viewfile) {
	char namefile[20];
	char bigbuf[32000];

	only_argument(arg, namefile);
	if(!strcmp(namefile, "bug")) {
		file_to_string(BUG_FILE, bigbuf);
	}
	else if(!strcmp(namefile, "idea")) {
		file_to_string(IDEA_FILE, bigbuf);
	}
	else if(!strcmp(namefile, "typo")) {
		file_to_string(TYPO_FILE, bigbuf);
	}
	else if(!strcmp(namefile, "motd")) {
		page_string(ch->desc, motd, 0);
		return;
	}
#if 0
	else if(!strcmp(namefile,"title")) {
		page_string(ch->desc,titlescreen,0);
		return;
	}
#endif
	else if(!strcmp(namefile, "wmotd")) {
		page_string(ch->desc, wmotd, 0);
		return;
	}
	else {
		send_to_char("Commands: view <bug|typo|idea|motd|wmotd>.\n\r", ch);
		return;
	}

	page_string(ch->desc, bigbuf, 1);
}

ACTION_FUNC(do_osave) {
	FILE* f;
	struct obj_data* obj;
	char oname[128], field[120], field2[120], buf[254];
	long vnum = -1, vnum2 = -1;

	if(IS_NPC(ch) || GetMaxLevel(ch) < IMMORTALE)
	{
		return;
	}

	arg = one_argument(arg, oname);
	if(!*oname)
	{
		send_to_char(
			"Osave <oggetto> <vnum> [vnum_originale]  - file objects/\n\r"
			"Osave <oggetto> db [base_vnum|procarea] [force|originale] - edit MySQL\n\r",
			ch);
		return;
	}

	if(!(obj = get_obj_vis_accessible(ch, oname)))
	{
		send_to_char("Hum, non ho idea di dove sia!\n\r", ch);
		return;
	}

	arg = one_argument(arg, field);
	if(!*field)
	{
		send_to_char(
			"Osave <oggetto> <vnum> [vnum_originale]  - file objects/\n\r"
			"Osave <oggetto> db [base_vnum|procarea] [force|originale] - edit MySQL\n\r",
			ch);
		return;
	}

#if USE_MYSQL
	if(!str_cmp(field, "db")) {
		char field3[120];
		arg = one_argument(arg, field2);
		arg = one_argument(arg, field3);
		int base_vnum = 0;
		const bool procarea_alias =
			(*field2 && (!str_cmp(field2, "procarea") || !str_cmp(field2, "premio")));
		if(procarea_alias) {
			base_vnum = object_instance_resolve_base_vnum(obj);
			if(base_vnum <= 0 && obj->item_number >= 0 &&
			   obj->item_number <= top_of_objt) {
				base_vnum = obj_index[obj->item_number].iVNum;
			}
			if(!procarea_obj_is_reward(obj)) {
				send_to_char(
					"Non sembra un premio procarea (65100-65559 / PROCAREA-REWARD).\n\r"
					"Usa: osave <obj> db <base_vnum>\n\r",
					ch);
				return;
			}
			if(base_vnum <= 0 || !procarea_is_reward_vnum(base_vnum)) {
				send_to_char(
					"Non riesco a dedurre il base_vnum procarea.\n\r"
					"Usa: osave <obj> db <651xx>\n\r",
					ch);
				return;
			}
			send_to_char(
				"Premio procarea: salvo snapshot con bonus rolled.\n\r"
				"Non usare osave su file 651xx (sovrascrive il prototipo condiviso).\n\r",
				ch);
		}
		else if(*field2) {
			base_vnum = atoi(field2);
			if(base_vnum < 1 || base_vnum > 99999) {
				send_to_char("base_vnum non valido.\n\r", ch);
				return;
			}
			if(base_vnum >= LOW_EDITED_ITEMS && base_vnum <= HIGH_EDITED_ITEMS) {
				send_to_char("base_vnum non puo' essere nel range edit 34k.\n\r", ch);
				return;
			}
			if(real_object(base_vnum) < 0) {
				send_to_char("Quel base_vnum non esiste nel database oggetti.\n\r", ch);
				return;
			}
		}
		else {
			base_vnum = object_instance_resolve_base_vnum(obj);
			if(base_vnum <= 0) {
				send_to_char(
					"Non riesco a dedurre il prototipo base. Usa: osave <obj> db <base_vnum>\n\r"
					"     osave <obj> db procarea   (premi Dimensione Effimera)\n\r"
					"     osave <obj> db <base> force  (aggiorna anche char_vnum)\n\r",
					ch);
				return;
			}
		}

		/* Opzionale: force | <vnum_originale> - aggiorna char_vnum (prototipo listino). */
		bool force_original = false;
		int original_vnum = 0;
		if(*field3) {
			if(!str_cmp(field3, "force") || !str_cmp(field3, "originale")) {
				force_original = true;
				original_vnum = base_vnum;
			}
			else {
				original_vnum = atoi(field3);
				if(original_vnum < 1 || original_vnum > 99999) {
					send_to_char(
						"vnum_originale non valido. Usa: force | <vnum>\n\r",
						ch);
					return;
				}
				if(original_vnum >= LOW_EDITED_ITEMS &&
				   original_vnum <= HIGH_EDITED_ITEMS) {
					send_to_char(
						"vnum_originale non puo' essere nel range edit 34k.\n\r",
						ch);
					return;
				}
				if(real_object(original_vnum) < 0) {
					send_to_char(
						"Quel vnum_originale non esiste nel database oggetti.\n\r",
						ch);
					return;
				}
				force_original = true;
			}
		}

		if(!object_instance_check_string_limits(obj, ch)) {
			send_to_char("Salvataggio annullato: accorcia name/short/description.\n\r", ch);
			return;
		}

		const int old_char_vnum = obj->char_vnum;
		if(force_original) {
			obj->char_vnum = original_vnum;
		}

		const bool updating = (obj->db_instance_id != 0);
		const unsigned long long id = object_instance_persist(obj, base_vnum, 0, ch);
		if(id == 0) {
			if(force_original) {
				obj->char_vnum = old_char_vnum;
			}
			send_to_char("Salvataggio edit MySQL fallito.\n\r", ch);
			return;
		}

		if(force_original) {
			obj->char_vnum = original_vnum;
		}
		else if(obj->char_vnum == 0 ||
				(obj->char_vnum >= LOW_EDITED_ITEMS &&
				 obj->char_vnum <= HIGH_EDITED_ITEMS)) {
			obj->char_vnum = base_vnum;
		}
		SET_BIT(obj->obj_flags.extra_flags2, ITEM2_EDIT);
		const int old_rnum = obj->item_number;
		const bool already_exempt = object_is_zone_limit_exempt(obj);
		const int base_rnum = real_object(base_vnum);
		if(base_rnum >= 0) {
			obj->item_number = base_rnum;
		}
		/* Escludi dal limited di zona; su rebind 34k->base rilascia lo slot old. */
		if(!already_exempt) {
			object_exclude_from_zone_limit(obj, old_rnum);
		}

		sprintf(buf, "Object %s saved as edit list#%u (base %d original %d)\n\r",
				obj->name, object_instance_active_list_num(id), base_vnum,
				obj->char_vnum);
		mudlog(LOG_PLAYERS, "%s", buf);
		sprintf(buf,
				"Ho salvato %s come edit lista #%u (base vnum %d, originale %d)%s.\n\r",
				obj->name, object_instance_active_list_num(id), base_vnum,
				obj->char_vnum, updating ? " [update]" : " [nuovo]");
		send_to_char(buf, ch);
		if(force_original && old_char_vnum != obj->char_vnum) {
			sprintf(buf, "char_vnum (originale) aggiornato: %d -> %d\n\r",
					old_char_vnum, obj->char_vnum);
			send_to_char(buf, ch);
		}
		if(procarea_is_reward_vnum(base_vnum) || procarea_obj_is_reward(obj)) {
			SET_BIT(obj->obj_flags.extra_flags2, ITEM2_PROCAREA_REWARD);
			send_to_char(
				"Premio procarea: escluso dall'edit pool (bonus rolled conservati).\n\r",
				ch);
		}
		if(obj->personal_owner[0] != '\0') {
			sprintf(buf, "Owner: %s\n\r", obj->personal_owner);
			send_to_char(buf, ch);
		}
		return;
	}
#endif

	arg = one_argument(arg, field2);
	if(!*field2)
	{
		send_to_char("Ok, il vnum originale non verra' cambiato.\n\r", ch);

		if(obj->char_vnum == 0)
		{
			sprintf(field2, "%d", (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0);
		}
	}

	vnum = atoi(field);
	if(vnum < 1 || vnum > 99999)
	{
		send_to_char("Il v-number non e' valido.\n\r", ch);
		return;
	}

	if(vnum >= LOW_EDITED_ITEMS && vnum <= HIGH_EDITED_ITEMS) {
		send_to_char(
			"WARNING: range 34k su file. Per gli edit preferisci 'osave <obj> db'.\n\r",
			ch);
	}

	if(procarea_is_reward_vnum(static_cast<int>(vnum))) {
		send_to_char(
			"Rifiutato: il vnum e' un prototipo premio procarea condiviso (651xx).\n\r"
			"Usa 'osave <obj> db procarea' o 'osave <obj> db <651xx>' per il loot rolled.\n\r",
			ch);
		return;
	}

	if(*field2)
	{
		vnum2 = atoi(field2);
		if(vnum2 < 1 || vnum2 > 99999)
		{
			send_to_char("Il secondo valore non e' corretto.\n\r", ch);
			return;
		}
	}
	else
	{
		vnum2 = obj->char_vnum;
	}

	/* check for valid VNUM in this zone */

	if(GetMaxLevel(ch) <= CREATORE && GET_ZONE(ch) == 0)
	{
		send_to_char("Mi dispiace ma non hai accesso a quella zona.\n\r", ch);
		return;
	}

	if(GetMaxLevel(ch) <= CREATORE)
	{
		long start, end;
		start = GET_ZONE(ch) ? (zone_table[GET_ZONE(ch) - 1].top + 1) : 0;
		end = zone_table[GET_ZONE(ch)].top;
		if(vnum > end)
		{
			send_to_char("Il v-number e' troppo grande per la zona che puoi modificare.\n\r", ch);
			return;
		}
		if(vnum < start) {
			send_to_char("Il v-number e' troppo piccolo per la zona che puoi modificare.\n\r", ch);
			return;
		}
	}

	if(!object_instance_check_string_limits(obj, ch)) {
		send_to_char(
			"Salvataggio su file annullato (stessi limiti del DB edit).\n\r",
			ch);
		return;
	}

	sprintf(buf, "objects/%ld", vnum);
	if((f = fopen(buf, "wt")) == NULL)
	{
		send_to_char("Non posso salvare l'oggetto... prova piu' tardi.\n\r", ch);
		return;
	}

//	write_obj_to_file(obj, f);
	write_obj_to_file(obj, f, vnum2);
	fclose(f);
	InvalidateWeaponProtoDiceCache(static_cast<int>(vnum));
	if(vnum2 > 0 && vnum2 != vnum) {
		InvalidateWeaponProtoDiceCache(static_cast<int>(vnum2));
	}

	/* check for valid VNUM period */
	if(real_object(vnum) != -1)
	{
		send_to_char("WARNING: il v-number e' gia' in uso, OVER-WRITING.\n\r", ch);
	}

	InsertObject(obj, vnum);

	sprintf(buf, "Object %s saved as vnum %ld\n\r", obj->name, vnum);
	mudlog(LOG_PLAYERS, buf);
	sprintf(buf, "Ho salvato %s con il vnum %ld (originale %ld).\n\r", obj->name, vnum, vnum2);
	send_to_char(buf, ch);
}

static void odelete_send_usage(char_data* ch) {
	send_to_char(
		"Uso:\n\r"
		"  odelete db <n|short|nome|owner>\n\r"
		"  odelete db <n> yes            (soft-delete edit -> lista cancellati)\n\r"
		"  odelete file <vnum>\n\r"
		"  odelete file <vnum> yes        (conferma: objects/<vnum> -> deleted/objects/)\n\r",
		ch);
}

static bool odelete_objects_file_exists(long vnum) {
	char path[256];
	struct stat st;
	snprintf(path, sizeof(path), "%s/%ld", OBJ_DIR, vnum);
	return (stat(path, &st) == 0 && S_ISREG(st.st_mode));
}

static void odelete_file_summary(char_data* ch, long vnum) {
	char path[256];
	char archived[280];
	char buf[512];
	struct stat st;

	snprintf(path, sizeof(path), "%s/%ld", OBJ_DIR, vnum);
	snprintf(archived, sizeof(archived), "%s/%ld", DELETED_OBJ_DIR, vnum);

	send_to_char("Riepilogo file objects/:\n\r", ch);
	snprintf(buf, sizeof(buf), "  Vnum: %ld\n\r  Path: %s\n\r", vnum, path);
	send_to_char(buf, ch);

	if(stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
		snprintf(buf, sizeof(buf), "  Size: %ld bytes\n\r",
				 static_cast<long>(st.st_size));
		send_to_char(buf, ch);
	}

	{
		struct stat arc_st;
		if(stat(archived, &arc_st) == 0) {
			snprintf(buf, sizeof(buf),
					 "  Esiste gia' %s (verra' archiviato come %ld.<timestamp>)\n\r",
					 archived, vnum);
			send_to_char(buf, ch);
		}
	}

	const int rnum = real_object(static_cast<int>(vnum));
	if(rnum >= 0 && obj_index[rnum].name) {
		snprintf(buf, sizeof(buf), "  Index keywords: %s\n\r",
				 obj_index[rnum].name);
		send_to_char(buf, ch);
		if(obj_index[rnum].pos != -1) {
			send_to_char(
				"  WARNING: questo vnum e' anche nel file oggetti mondo "
				"(non solo objects/).\n\r"
				"  odelete file rimuove solo il file esterno.\n\r",
				ch);
		}
	}
	else {
		send_to_char("  (nessuna entry in obj_index)\n\r", ch);
	}
}

ACTION_FUNC(do_odelete) {
	if(IS_NPC(ch) || GetMaxLevel(ch) < QUESTMASTER) {
		return;
	}

	char first[MAX_INPUT_LENGTH];
	char key[MAX_INPUT_LENGTH];
	char conf[MAX_INPUT_LENGTH];
	arg = one_argument(arg, first);
	arg = one_argument(arg, key);
	only_argument(arg, conf);

	if(!*first || !*key) {
		odelete_send_usage(ch);
		return;
	}

	const bool confirmed = (*conf && (!str_cmp(conf, "yes") || !str_cmp(conf, "si")));

	if(!str_cmp(first, "file")) {
		if(!isdigit(static_cast<unsigned char>(*key))) {
			send_to_char("Uso: odelete file <vnum> [yes]\n\r", ch);
			return;
		}
		const long vnum = strtol(key, nullptr, 10);
		if(vnum < 1 || vnum > 99999) {
			send_to_char("vnum non valido.\n\r", ch);
			return;
		}
		if(!odelete_objects_file_exists(vnum)) {
			send_to_char("Nessun file objects/<vnum> da cancellare.\n\r", ch);
			return;
		}

		odelete_file_summary(ch, vnum);

		if(confirmed) {
			std::string err;
			if(!archive_object_file(static_cast<int>(vnum), err)) {
				char buf[256];
				snprintf(buf, sizeof(buf), "Cancellazione fallita: %s\n\r",
						 err.c_str());
				send_to_char(buf, ch);
				return;
			}
			char buf[256];
			snprintf(buf, sizeof(buf),
					 "File objects/%ld spostato in %s/\n\r"
					 "oload di quel vnum fallira' finche' non ripristini il file "
					 "(o reboot senza file).\n\r",
					 vnum, DELETED_OBJ_DIR);
			send_to_char(buf, ch);
			mudlog(LOG_PLAYERS, "%s odelete file %ld (-> %s/)", GET_NAME(ch), vnum,
				   DELETED_OBJ_DIR);
			return;
		}

		send_to_char(
			"\n\r$c0009*** SEI SICURO? ***$c0007\n\r"
			"Il file in objects/ viene spostato in deleted/objects/ (non cancellato).\n\r"
			"Se esiste gia' lo stesso vnum in archive, viene salvato come "
			"<vnum>.<timestamp>.\n\r"
			"Per procedere ripeti ESATTAMENTE:\n\r",
			ch);
		{
			char buf[128];
			snprintf(buf, sizeof(buf), "  odelete file %ld yes\n\r", vnum);
			send_to_char(buf, ch);
		}
		return;
	}

	if(str_cmp(first, "db")) {
		odelete_send_usage(ch);
		return;
	}

#if !USE_MYSQL
	send_to_char("MySQL non abilitato.\n\r", ch);
	return;
#else
	if(confirmed) {
		if(!isdigit(static_cast<unsigned char>(*key))) {
			send_to_char(
				"Per confermare usa il numero lista: odelete db <n> yes\n\r", ch);
			return;
		}
		const unsigned long long iid = object_instance_resolve_id(ch, key, false);
		if(iid == 0) {
			return;
		}
		if(!object_instance_send_summary(ch, iid)) {
			return;
		}
		if(!object_instance_delete(iid, ch)) {
			send_to_char("Cancellazione fallita (gia' cancellata?).\n\r", ch);
			return;
		}
		char buf[220];
		const unsigned del_n = object_instance_deleted_list_num(iid);
		snprintf(buf, sizeof(buf),
				 "Edit spostato nella lista cancellati (#%u).\n\r"
				 "Affect + storico event conservati.\n\r"
				 "Inventori scollegati; copie online senza instance_id.\n\r"
				 "Vedi: show db deleted | show db history deleted %u\n\r",
				 del_n ? del_n : 0u, del_n ? del_n : 0u);
		send_to_char(buf, ch);
		mudlog(LOG_PLAYERS, "%s odelete db list#%s (pk %llu)", GET_NAME(ch), key,
			   static_cast<unsigned long long>(iid));
		return;
	}

	const unsigned long long iid = object_instance_resolve_id(ch, key);
	if(iid == 0) {
		return;
	}
	if(!object_instance_send_summary(ch, iid)) {
		return;
	}
	send_to_char(
		"\n\r$c0009*** SEI SICURO? ***$c0007\n\r"
		"Soft-delete: l'edit esce dalla lista attivi e va nei cancellati.\n\r"
		"I numeri di lista attivi si rinumerano (1..N); lo storico resta.\n\r"
		"Gli inventori perderanno il legame instance_id.\n\r"
		"Per procedere ripeti ESATTAMENTE:\n\r",
		ch);
	{
		char buf[128];
		const unsigned list_n = object_instance_active_list_num(iid);
		snprintf(buf, sizeof(buf), "  odelete db %u yes\n\r", list_n ? list_n : 0u);
		send_to_char(buf, ch);
	}
#endif
}

ACTION_FUNC(do_wreset) { // SALVO aggiunto comando wreset
	if(ch == nullptr || !IS_PC(ch)) {
		return;
	}

	mudlog(LOG_CHECK, "Command wreset run by %s on %d zones.", GET_NAME(ch),
		   top_of_zone_table + 1);
	int initialized = 0;
	int already = 0;
	for(int i = 0; i <= top_of_zone_table; ++i) {
		zone_data& zd = zone_table[i];
		if(zd.start != 0) {
			++already;
			continue;
		}
		zd.bottom = i != 0 ? zone_table[i - 1].top + 1 : 0;
		const std::string_view name = zd.name != nullptr ? zd.name : "?";
		mudlog(LOG_CHECK, "Performing GOD boot-time init of %d:%s (rooms %d-%d).",
			   zd.num, std::string(name), zd.bottom, zd.top);
		reset_zone(i);
		++initialized;
	}
	const std::string msg = "wreset ha inizializzato " + std::to_string(initialized) +
							" zone, " + std::to_string(already) + " gia' attive, su " +
							std::to_string(top_of_zone_table + 1) + ".\n\r";
	send_to_char(msg.c_str(), ch);
}

ACTION_FUNC(do_personalize)
{
	char arg1[MAX_INPUT_LENGTH];
	char arg2[MAX_INPUT_LENGTH];
	char arg3[MAX_INPUT_LENGTH];
	struct obj_data* obj;
	struct char_data* plr = nullptr;

	arg = one_argument(arg, arg1);
	arg = one_argument(arg, arg2);
	only_argument(arg, arg3);

	if(!*arg1 || !*arg2) {
		send_to_char(
			"\n\rSintassi:\n\r"
			"  personalize <oggetto> <nome_pg>\n\r"
			"  personalize <oggetto> <nome_pg> force\n\r"
			"  personalize <oggetto> none\n\r",
			ch);
		return;
	}

	if(!(obj = get_obj_in_list_vis(ch, arg1, ch->carrying))) {
		send_to_char("Non hai niente del genere con te...\n\r", ch);
		return;
	}

	auto strip_ed_keywords = [](struct obj_data* o) {
		if(!o || !o->name) {
			return;
		}
		const std::string stripped = object_instance_strip_ed_tokens(o->name);
		if(stripped.empty() || stripped == o->name) {
			return;
		}
		free(o->name);
		o->name = strdup(stripped.c_str());
	};

	auto sync_edit_db = [&](struct obj_data* o) {
#if USE_MYSQL
		if(!o || o->db_instance_id == 0) {
			return;
		}
		int base = object_instance_resolve_base_vnum(o);
		if(base <= 0) {
			base = (o->item_number >= 0) ? obj_index[o->item_number].iVNum : 0;
		}
		if(base > 0 && (base < LOW_EDITED_ITEMS || base > HIGH_EDITED_ITEMS)) {
			object_instance_persist(o, base, 0, ch, true);
		}
#else
		(void)o;
#endif
	};

	if(!str_cmp(arg2, "none") || !str_cmp(arg2, "nessuno") || !str_cmp(arg2, "clear")) {
		const bool had = (obj->personal_owner[0] != '\0') ||
						 IS_OBJ_STAT2(obj, ITEM2_PERSONAL) ||
						 !object_instance_extract_ed_owner(obj->name).empty();
		if(!had) {
			send_to_char("Questo oggetto non ha un proprietario.\n\r", ch);
			return;
		}
		obj->personal_owner[0] = '\0';
		REMOVE_BIT(obj->obj_flags.extra_flags2, ITEM2_PERSONAL);
		strip_ed_keywords(obj);
		sync_edit_db(obj);
		act("Rimuovi il proprietario da $p.", FALSE, ch, obj, 0, TO_CHAR);
		{
			const char* olabel =
				obj->short_description ? obj->short_description : "?";
			mudlog(LOG_PLAYERS, "%s personalize none on %s", GET_NAME(ch), olabel);
		}
		return;
	}

	const bool force = (*arg3 && (!str_cmp(arg3, "force") || !str_cmp(arg3, "forza")));

	plr = get_char_room_vis(ch, arg2);
	const char* owner_name = nullptr;
	if(plr) {
		if(IS_MOB(plr)) {
			send_to_char("Non puoi personalizzare gli oggetti per i mob!\n\r", ch);
			return;
		}
		owner_name = GET_NAME(plr);
	}
	else if(force) {
		/* Con force il nome puo' essere impostato anche se il PG non e' in stanza. */
		owner_name = arg2;
	}
	else {
		send_to_char(
			"Non c'e' nessuno con quel nome qui...\n\r"
			"Usa: personalize <oggetto> <nome> force  per forzare il cambio.\n\r",
			ch);
		return;
	}

	if(obj->personal_owner[0] != '\0' && !str_cmp(obj->personal_owner, owner_name)) {
		send_to_char("Quel nome e' gia' il proprietario dell'oggetto.\n\r", ch);
		return;
	}
	if(obj->personal_owner[0] == '\0') {
		const std::string ed = object_instance_extract_ed_owner(obj->name);
		if(!ed.empty() && !str_cmp(ed.c_str(), owner_name) && !force) {
			send_to_char("Quel nome e' gia' inciso sull'oggetto.\n\r", ch);
			return;
		}
	}

	const bool was_personal = IS_OBJ_STAT2(obj, ITEM2_PERSONAL);

	if(was_personal && !force) {
		send_to_char(
			"L'oggetto e' gia' PERSONAL. Usa: personalize <oggetto> <nome> force\n\r",
			ch);
		return;
	}

	strip_ed_keywords(obj);
	SET_BIT(obj->obj_flags.extra_flags2, ITEM2_PERSONAL);
	strncpy(obj->personal_owner, owner_name, sizeof(obj->personal_owner) - 1);
	obj->personal_owner[sizeof(obj->personal_owner) - 1] = '\0';
	sync_edit_db(obj);

	if(plr) {
		if(force && was_personal) {
			act("Forzi il proprietario di $p a $N.", FALSE, ch, obj, plr, TO_CHAR);
		}
		else {
			act("Personalizzi $p per $N.", FALSE, ch, obj, plr, TO_CHAR);
		}
		act("$n incide il nome di $N su $p!", TRUE, ch, obj, plr, TO_ROOM);
	}
	else {
		char buf[128];
		snprintf(buf, sizeof(buf), "Forzi il proprietario di %s a %s.\n\r",
				 obj->short_description ? obj->short_description : "oggetto",
				 owner_name);
		send_to_char(buf, ch);
	}
	{
		const char* olabel =
			obj->short_description ? obj->short_description : "?";
		const char* force_tag = force ? "force " : "";
		mudlog(LOG_PLAYERS, "%s personalize %s%s on %s -> %s", GET_NAME(ch),
			   force_tag, arg1, olabel, owner_name);
	}
}


ACTION_FUNC(do_find_original)
{
	constexpr int FINDORIG_TOP = 5;
	struct findorig_hit {
		int vnum = 0;
		int score = 0;
		std::string short_desc;
	};

	struct obj_data* obj;
	struct obj_data* obj_temp;
	struct extra_descr_data* desc, *desc_temp;
	char obj_key[MAX_INPUT_LENGTH], force[MAX_INPUT_LENGTH], buf[MAX_STRING_LENGTH];
	int iVNum, check, i, l, temp_vnum;
	findorig_hit best[FINDORIG_TOP];
	std::vector<int> bad_vnums;

	arg = one_argument(arg, obj_key);
	only_argument(arg, force);

	if(!*obj_key)
	{
		send_to_char(
			"Uso:\n\r"
			"  $c0015findoriginal <nome-oggetto>$c0007 [force]\n\r"
			"  $c0015findoriginal audit$c0007  - elenca prototipi illeggibili/rotti\n\r",
			ch);
		return;
	}

	auto try_load_quiet = [&](int vnum, struct obj_data** out) -> bool {
		*out = nullptr;
		fread_quiet_begin();
		*out = read_object(vnum, VIRTUAL);
		const int errs = fread_quiet_end();
		if(!*out || errs > 0) {
			if(*out) {
				extract_obj(*out);
				*out = nullptr;
			}
			return false;
		}
		return true;
	};

	/* Modalita' audit: scansiona tutto l'indice e riporta i prototipi rotti. */
	if(!strcasecmp(obj_key, "audit"))
	{
		send_to_char("Avvio audit prototipi oggetti (puo' richiedere un momento)...\n\r", ch);
		for(i = 0; i < top_of_objt; i++)
		{
			temp_vnum = obj_index[i].iVNum;
			if(temp_vnum == 99999)
			{
				continue; /* sentinel/omega, non un prototipo reale */
			}
			if(!try_load_quiet(temp_vnum, &obj_temp))
			{
				bad_vnums.push_back(temp_vnum);
				mudlog(LOG_ERROR, "findoriginal audit: prototipo illeggibile vnum %d",
					   temp_vnum);
			}
			else if(obj_temp)
			{
				extract_obj(obj_temp);
			}
		}

		if(bad_vnums.empty())
		{
			send_to_char("Audit completato: nessun prototipo illeggibile trovato.\n\r", ch);
		}
		else
		{
			std::string msg = "Audit completato: $c0009";
			msg += std::to_string(bad_vnums.size());
			msg += "$c0007 prototipi illeggibili:\n\r";
			for(size_t n = 0; n < bad_vnums.size(); n++)
			{
				msg += "  ";
				msg += std::to_string(bad_vnums[n]);
				if((n + 1) % 8 == 0 || n + 1 == bad_vnums.size())
				{
					msg += "\n\r";
				}
				else
				{
					msg += ", ";
				}
			}
			msg += "Controlla i file in $c0015objects/<vnum>$c0007 e il log (LERROR findoriginal audit).\n\r";
			send_to_char(msg.c_str(), ch);
		}
		return;
	}

	obj = get_obj_in_list_vis(ch, obj_key, ch->carrying);

	if(!obj)
	{
		sprintf(buf, "Non hai '%s' in inventario, guarda meglio!\n\r", obj_key);
		send_to_char(buf, ch);
		return;
	}

	iVNum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;

	if(obj->char_vnum != iVNum && obj->char_vnum != 0)
	{
		if(strcmp("force", force))
		{
			sprintf(buf, "Il vnum dell'oggetto originale di %s e' %d.\n\rSe vuoi forzare la ricerca digita $c0015findoriginal %s force$c0007.\n\r", obj->short_description, obj->char_vnum, obj_key);
			send_to_char(buf, ch);
			return;
		}
	}
	else if(obj->char_vnum == 0)
	{
		if(strcmp("force", force))
		{
			sprintf(buf, "%s e' un oggetto del database e non di un edit.\n\rSe vuoi forzare comunque la ricerca digita $c0015findoriginal %s force$c0007.", obj->short_description, obj_key);
			act(buf, TRUE, ch, NULL, NULL, TO_CHAR);
			return;
		}
	}

	auto insert_best = [&](int vnum, int score, const char* short_desc) {
		if(score <= 0) {
			return;
		}
		int pos = -1;
		for(int t = 0; t < FINDORIG_TOP; t++) {
			if(score > best[t].score) {
				pos = t;
				break;
			}
		}
		if(pos < 0) {
			return;
		}
		for(int t = FINDORIG_TOP - 1; t > pos; t--) {
			best[t] = best[t - 1];
		}
		best[pos].vnum = vnum;
		best[pos].score = score;
		best[pos].short_desc = short_desc ? short_desc : "";
	};

	for(i = 0; i < top_of_objt; i++)
	{
		temp_vnum = obj_index[i].iVNum;

		if(temp_vnum == iVNum || temp_vnum == 99999
		   || (temp_vnum >= LOW_EDITED_ITEMS && temp_vnum <= HIGH_EDITED_ITEMS))
		{
			continue;
		}

		if(!try_load_quiet(temp_vnum, &obj_temp))
		{
			bad_vnums.push_back(temp_vnum);
			mudlog(LOG_ERROR, "findoriginal: prototipo illeggibile vnum %d (saltato)",
				   temp_vnum);
			continue;
		}

		check = 0;

		/* Wear flags: segnale principale (prefiltro + score alto). */
		{
			const unsigned long wear_a = obj->obj_flags.wear_flags;
			const unsigned long wear_b = obj_temp->obj_flags.wear_flags;
			const unsigned long common = wear_a & wear_b;
			const unsigned long only_a = wear_a & ~wear_b;
			const unsigned long only_b = wear_b & ~wear_a;

			if(common == 0 && (wear_a != 0 || wear_b != 0))
			{
				extract_obj(obj_temp);
				continue;
			}

			if(wear_a == wear_b)
			{
				check += 50;
			}
			else
			{
				for(l = 0; l < 32; l++)
				{
					if(IS_SET(common, 1UL << l))
					{
						check += 4;
					}
					if(IS_SET(only_a, 1UL << l) || IS_SET(only_b, 1UL << l))
					{
						check -= 8;
					}
				}
			}
		}

		/* Extra description: di solito non modificate negli edit. */
		if(obj->ex_description && obj_temp->ex_description)
		{
			for(desc = obj->ex_description; desc; desc = desc->next)
			{
				if(!desc->keyword || !desc->description)
				{
					continue;
				}
				for(desc_temp = obj_temp->ex_description; desc_temp; desc_temp = desc_temp->next)
				{
					if(!desc_temp->keyword || !desc_temp->description)
					{
						continue;
					}
					if(!strcmp(desc->keyword, desc_temp->keyword)
					   && !strncmp(desc->description, desc_temp->description, 10))
					{
						check += 20;
						break;
					}
				}
			}
		}
		else if((obj->ex_description && !obj_temp->ex_description)
				|| (!obj->ex_description && obj_temp->ex_description))
		{
			check -= 10;
		}

		/* Sound / action_description: di solito non toccati. */
		if(obj->action_description && obj_temp->action_description)
		{
			if(!strncmp(obj->action_description, obj_temp->action_description, 15))
			{
				check += 25;
			}
		}
		else if((obj->action_description && !obj_temp->action_description)
				|| (!obj->action_description && obj_temp->action_description))
		{
			check -= 5;
		}

		/* Tipo e valori. */
		if(obj->obj_flags.type_flag == obj_temp->obj_flags.type_flag)
		{
			check += 2;

			switch(obj->obj_flags.type_flag)
			{
				case ITEM_LIGHT:
					if(obj->obj_flags.value[2] == obj_temp->obj_flags.value[2])
					{
						check += 2;
					}
					break;

				case ITEM_WAND:
				case ITEM_STAFF:
					for(l = 0; l < 4; l++)
					{
						if(obj->obj_flags.value[l] == obj_temp->obj_flags.value[l])
						{
							check++;
						}
					}
					break;

				case ITEM_WEAPON:
					for(l = 1; l < 4; l++)
					{
						if(obj->obj_flags.value[l] == obj_temp->obj_flags.value[l])
						{
							check += 2;
						}
					}
					break;

				case ITEM_FIREWEAPON:
					for(l = 0; l < 4; l++)
					{
						if(l == 2)
						{
							continue;
						}
						if(obj->obj_flags.value[l] == obj_temp->obj_flags.value[l])
						{
							check++;
						}
					}
					break;

				case ITEM_ARMOR:
					for(l = 0; l < 2; l++)
					{
						if(obj->obj_flags.value[l] == obj_temp->obj_flags.value[l])
						{
							check += 3;
						}
					}
					break;

				case ITEM_CONTAINER:
					for(l = 0; l < 3; l++)
					{
						if(obj->obj_flags.value[l] == obj_temp->obj_flags.value[l])
						{
							check++;
						}
					}
					break;

				case ITEM_KEY:
					if(obj->obj_flags.value[0] == obj_temp->obj_flags.value[0])
					{
						check += 2;
					}
					break;

				default:
					break;
			}
		}

		/* Extra flags: peso basso; rare/cost non contano (gli edit sono quasi sempre "rari"). */
		for(l = 0; l < 32; l++)
		{
			if(IS_SET(obj->obj_flags.extra_flags, 1UL << l)
			   && IS_SET(obj_temp->obj_flags.extra_flags, 1UL << l))
			{
				check++;
			}
		}

		if(obj->obj_flags.weight == obj_temp->obj_flags.weight)
		{
			check += 10;
		}

		if(obj->obj_flags.cost == obj_temp->obj_flags.cost)
		{
			check += 5;
		}

		if(obj->obj_flags.cost_per_day == obj_temp->obj_flags.cost_per_day)
		{
			check++;
		}

		for(l = 0; l < MAX_OBJ_AFFECT; l++)
		{
			if(obj->affected[l].location == obj_temp->affected[l].location
			   && obj->affected[l].location != APPLY_NONE)
			{
				check += 3;
				if(obj->affected[l].modifier == obj_temp->affected[l].modifier)
				{
					check += 2;
				}
			}
		}

		insert_best(temp_vnum, check,
					obj_temp->short_description ? obj_temp->short_description : "");
		extract_obj(obj_temp);
	}

	if(best[0].score > 0)
	{
		std::string msg = "\n\rOggetti piu' simili a ";
		msg += obj->short_description ? obj->short_description : "oggetto";
		msg += " (catalogo ";
		msg += std::to_string(iVNum);
		if(obj->char_vnum > 0)
		{
			msg += ", char_vnum ";
			msg += std::to_string(obj->char_vnum);
		}
		msg += "):\n\r";

		static const char* rank_color[FINDORIG_TOP] = {
			"$c0009", "$c0011", "$c0015", "$c0014", "$c0007"
		};

		for(int t = 0; t < FINDORIG_TOP && best[t].score > 0; t++)
		{
			msg += "  ";
			msg += std::to_string(t + 1);
			msg += ") ";
			msg += rank_color[t];
			msg += std::to_string(best[t].vnum);
			msg += "$c0007  score ";
			msg += std::to_string(best[t].score);
			msg += "  - ";
			msg += best[t].short_desc;
			msg += "\n\r";
		}
		send_to_char(msg.c_str(), ch);
	}
	else
	{
		sprintf(buf, "\n\rNon ho trovato nessun oggetto simile a %s.", obj->short_description);
		send_to_char(buf, ch);
	}

	if(!bad_vnums.empty())
	{
		std::string msg = "\n\r$c0009Attenzione:$c0007 ";
		msg += std::to_string(bad_vnums.size());
		msg += " prototipi illeggibili saltati durante la ricerca";
		if(bad_vnums.size() <= 20)
		{
			msg += ": ";
			for(size_t n = 0; n < bad_vnums.size(); n++)
			{
				if(n) {
					msg += ", ";
				}
				msg += std::to_string(bad_vnums[n]);
			}
		}
		msg += ".\n\rUsa $c0015findoriginal audit$c0007 per l'elenco completo.\n\r";
		send_to_char(msg.c_str(), ch);
	}
}

ACTION_FUNC(do_checktypos)
{
    if( !str_cmp( arg, "clear now" ) && IS_MAESTRO_DEL_CREATO(ch))
    {
        FILE *fp;

        if( !( fp = fopen( TYPO_FILE, "w" ) ) )
        {
            mudlog(LOG_ERROR,"%s:%s","do_checktypos",strerror(errno));
            return;
        }
        fclose( fp );
        send_to_char( "Il file dei typos e' stato cancellato.\r\n", ch );
        mudlog(LOG_PLAYERS, "%s ha cancellato il file dei typos.", GET_NAME(ch));
        return;
    }
    else if( !str_cmp( arg, "list" ) && IS_DIO(ch) )
    {
        int num = 0;
        char buf[MAX_STRING_LENGTH];
        FILE *fp;

        if( ( fp = fopen( TYPO_FILE, "r" ) ) != nullptr )
        {
            page_string(ch->desc, "\r\n", 1);
            while( !feof( fp ) )
            {
                while( num < ( MAX_STRING_LENGTH - 4 ) && ( buf[num] = fgetc( fp ) ) != EOF && buf[num] != '\n' && buf[num] != '\r' )
                    ++num;

                int c = fgetc( fp );
                if( ( c != '\n' && c != '\r' ) || c == buf[num] )
                    ungetc( c, fp );

                buf[num++] = '\r';
                buf[num++] = '\n';
                buf[num] = '\0';
                page_string(ch->desc, buf, 1);
                num = 0;
            }
            fclose( fp );
        }
        return;
    }
	else
	{
		send_to_char("Digita 'checktypos list' oppure 'checktypos clear now'.\n\r", ch);
		return;
	}
}

stringa_valore find_obj(struct char_data* ch, int vnumber, int count)
{
	struct obj_file_u st;
	struct old_obj_file_u old_st;
//	struct obj_file_u_old st_old;	future implementazioni
	struct char_file_u ch_st;
	FILE* pObjFile;
	DIR* dir;
	struct stringa_valore sb_count;
	int diff;
	struct obj_data* oggetto;
	string buf;

	sb_count.conteggio = count;

	if((dir = opendir(PLAYERS_DIR)) != NULL)
	{
		struct dirent* ent;
		while((ent = readdir(dir)) != NULL)
		{
			char szFileName[ 300];

			if(*ent->d_name == '.')
			{
				continue;
			}
			if(!strstr(ent->d_name,".dat"))
			{
				continue;
			}

			snprintf(szFileName, sizeof(szFileName)-1, "%s/%s", PLAYERS_DIR, ent->d_name);

			if(legacy_load_char_file_path(szFileName, ch_st))
			{
					// controllo se il ch_st e' in gioco, se e' in gioco passo al successivo
					if(get_char(lower(ch_st.name)) && !IS_NPC(get_char(lower(ch_st.name))))
					{
						continue;
					}

					snprintf(szFileName, sizeof(szFileName)-1, "%s/%s", RENT_DIR, lower(ch_st.name));
					if((pObjFile = fopen(szFileName, "r+b")) != NULL)
					{
						struct stat rentfile;
						stat(szFileName, &rentfile);
						if(rentfile.st_size > 0)
						{
							if(!IS_SET(ch_st.act,PLR_NEW_EQ))
							{
								int i;
								// carico i dati dei pg formato vecchio
								fread(old_st.owner, sizeof(old_st.owner), 1, pObjFile);
								fread(&old_st.gold_left, sizeof(old_st.gold_left), 1, pObjFile);
								fread(&old_st.total_cost, sizeof(old_st.total_cost), 1, pObjFile);
								fread(&old_st.last_update, sizeof(old_st.last_update), 1, pObjFile);
								fread(&old_st.minimum_stay, sizeof(old_st.minimum_stay), 1, pObjFile);
								fread(&old_st.number, sizeof(old_st.number), 1, pObjFile);
								for(i=0; i<old_st.number; i++)
								{
									fread(&old_st.objects[i], sizeof(struct old_obj_file_elem), 1, pObjFile);
								}
								// effettuo la ricerca dell'oggetto
								for(i = 0; i < old_st.number; i++)
								{
									if(old_st.objects[i].item_number == vnumber)
									{
										oggetto = read_object(vnumber, VIRTUAL);
										diff = strlen(oggetto->short_description) - strlen(ParseAnsiColors(0, oggetto->short_description));
										buf = "[%3d] %-" + std::to_string(55 + diff) + "s- rentato da %s\n\r";
										boost::format fmt(buf);
										fmt % sb_count.conteggio++ % oggetto->short_description % ch_st.name;
										sb_count.sb.append(fmt.str().c_str());
										fmt.clear();
										extract_obj(oggetto);
									}
								}
							}
							/* future implementazioni
							else if(!IS_SET(ch_st.act, PLR_EQ_HP))
							{
								int i;
								// carico i dati dei pg formato vecchio
								fread(st_old.owner, sizeof(st_old.owner), 1, pObjFile);
								fread(&st_old.gold_left, sizeof(st_old.gold_left), 1, pObjFile);
								fread(&st_old.total_cost, sizeof(st_old.total_cost), 1, pObjFile);
								fread(&st_old.last_update, sizeof(st_old.last_update), 1, pObjFile);
								fread(&st_old.minimum_stay, sizeof(st_old.minimum_stay), 1, pObjFile);
								fread(&st_old.number, sizeof(st_old.number), 1, pObjFile);
								for(i = 0; i < st_old.number; i++)
								{
									fread(&st_old.objects[i], sizeof(struct obj_file_elem_old), 1, pObjFile);
								}
								// effettuo la ricerca dell'oggetto
								for(i = 0; i < st_old.number; i++)
								{
									if(st_old.objects[i].item_number == vnumber)
									{
										oggetto = read_object(vnumber, VIRTUAL);
										diff = strlen(oggetto->short_description) - strlen(ParseAnsiColors(0, oggetto->short_description));
										buf = "[%3d] %-" + std::to_string(55 + diff) + "s- rentato da %s\n\r";
										boost::format fmt(buf);
										fmt % sb_count.conteggio++ % oggetto->short_description % ch_st.name;
										sb_count.sb.append(fmt.str().c_str());
										fmt.clear();
										extract_obj(oggetto);
									}
								}
							} fino a qui */
							else
							{
								int i;
								// carico i dati dei pg
								fread(st.owner, sizeof(st.owner), 1, pObjFile);
								fread(&st.gold_left, sizeof(st.gold_left), 1, pObjFile);
								fread(&st.total_cost, sizeof(st.total_cost), 1, pObjFile);
								fread(&st.last_update, sizeof(st.last_update), 1, pObjFile);
								fread(&st.minimum_stay, sizeof(st.minimum_stay), 1, pObjFile);
								fread(&st.number, sizeof(st.number), 1, pObjFile);
								for(i = 0; i < st.number; i++)
								{
									fread(&st.objects[i], sizeof(struct obj_file_elem), 1, pObjFile);
									legacy_fix_rent_vnum(st.objects[i]);
								}
								// effettuo la ricerca dell'oggetto
								for(i = 0; i < st.number; i++)
								{
									if(st.objects[i].item_number == vnumber)
									{
										oggetto = read_object(vnumber, VIRTUAL);
										diff = strlen(oggetto->short_description) - strlen(ParseAnsiColors(0, oggetto->short_description));
										buf = "[%3d] %-" + std::to_string(55 + diff) + "s- rentato da %s\n\r";
										boost::format fmt(buf);
										fmt % sb_count.conteggio++ % oggetto->short_description % ch_st.name;
										sb_count.sb.append(fmt.str().c_str());
										fmt.clear();
										extract_obj(oggetto);
									}
								}
							}
						}
						fclose(pObjFile);
					}
			}
		}
	}
#if USE_MYSQL
	{
		std::vector<std::pair<std::string, int>> mysql_owners;
		mysql_inventory_owners_for_vnum(static_cast<int>(vnumber), mysql_owners);
		if(!mysql_owners.empty()) {
			oggetto = read_object(vnumber, VIRTUAL);
			if(oggetto != nullptr) {
				diff = strlen(oggetto->short_description)
					   - strlen(ParseAnsiColors(0, oggetto->short_description));
				for(const auto& owner_qty : mysql_owners) {
					const std::string& owner = owner_qty.first;
					const int qty = owner_qty.second;
					struct char_data* online = get_char(owner.c_str());
					if(online != nullptr && !IS_NPC(online)) {
						continue; /* gia' in object_list se online */
					}
					for(int n = 0; n < qty; ++n) {
						buf = "[%3d] %-" + std::to_string(55 + diff)
							  + "s- rentato da %s [mysql]\n\r";
						boost::format fmt(buf);
						fmt % sb_count.conteggio++ % oggetto->short_description % owner;
						sb_count.sb.append(fmt.str().c_str());
						fmt.clear();
					}
				}
				extract_obj(oggetto);
			}
		}
	}
#endif
	return sb_count;
}


//FLYP 2004 Perdono
/*void do_perdono(struct char_data *ch, char *arg, int cmd)
 {
 struct char_data *killer;
 char buf[50], fub[100];
 struct affected_type af;

 argument=one_argument(arg,buf);

 if (get_char(buf))
 {
 killer = get_char(buf);
 if ( killer->has_killed==GET_NAME(ch) && CAN_SEE(ch, killer))
 {
 if ( IS_AFFECTED2((IS_POLY(killer)) ? killer->desc->original : killer,AFF2_PKILLER))
 {
 sprintf(fub, "%s sta perdonando %s", GET_NAME(ch), GET_NAME(killer));
 mudlog(LOG_PLAYERS, fub);
 REMOVE_BIT(killer->player.user_flags,MURDER_1);
 REMOVE_BIT(killer->specials.affected_by2,AFF2_PKILLER);
 send_to_char("Hai perdonato il tuo assassino (!?!)\n\r",ch);
 if (ch != killer)
 send_to_char("Sei stato perdonato, ora non sei piu' un assassino!!\n\r",killer);
 killer->has_killed="perdonato";
 }
 }

 }

 }
 */

/* ------------------------------------------------------------------
 * Cassette di sicurezza: comandi immortali vaultplan e vaultinfo.
 * Gli strumenti condivisi con le cassette (query, nomi, tabelle) sono
 * dichiarati in spec_bank.hpp (namespace vaultapi).
 * ------------------------------------------------------------------ */
#if USE_MYSQL
namespace {

using vaultapi::ArgSplit;
using vaultapi::SqlRows;
using vaultapi::TableCol;
using vaultapi::TableRow;
using vaultapi::VaultCtx;
using vaultapi::VaultPlan;
using vaultapi::VaultRow;
using vaultapi::fmt;
using vaultapi::group;
using vaultapi::iequals;
using vaultapi::kBankErr;
using vaultapi::kColCmd;
using vaultapi::kColHead;
using vaultapi::kColNum;
using vaultapi::kColTier;
using vaultapi::kColTitle;
using vaultapi::kVaultTiers;
using vaultapi::load_plan;
using vaultapi::load_vault;
using vaultapi::log_row;
using vaultapi::log_who;
using vaultapi::mode_name;
using vaultapi::monthly_due;
using vaultapi::months_owed;
using vaultapi::num;
using vaultapi::pad;
using vaultapi::paint;
using vaultapi::parse_ll;
using vaultapi::parse_tier;
using vaultapi::proto_of;
using vaultapi::proto_vault_allowed;
using vaultapi::proto_short_desc;
using vaultapi::scope_label;
using vaultapi::send_str;
using vaultapi::send_table;
using vaultapi::split_arg;
using vaultapi::stored_count;
using vaultapi::tier_name;
using vaultapi::to_ll;
using vaultapi::vexec;
using vaultapi::vsel;

} // namespace

/* ------------------------------------------------- comando wiz vaultplan */

namespace {

[[nodiscard]] int parse_scope_tok(const char* s) {
	if(!s || !*s) {
		return -1;
	}
	if(is_abbrev(s, "personale") || is_abbrev(s, "personal")) {
		return VAULT_SCOPE_PERSONAL;
	}
	if(is_abbrev(s, "account")) {
		return VAULT_SCOPE_ACCOUNT;
	}
	if(is_abbrev(s, "clan")) {
		return VAULT_SCOPE_CLAN;
	}
	return -1;
}

/* Campo editabile -> colonna vault_plan. */
[[nodiscard]] std::optional<std::string_view> plan_column(std::string_view f) {
	static constexpr struct {
		std::string_view name;
		std::string_view column;
	} kFields[] = {
		{"capacity", "capacity"},    {"unico", "price_once"},      {"affitto", "rent_month"},
		{"acquisto", "price_buy"},   {"canone", "fee_month"},      {"rune_unico", "runes_once"},
		{"rune_canone", "runes_buy"}, {"tassa", "deposit_fee"},
	};
	for(const auto& [name, column] : kFields) {
		if(iequals(f, name)) {
			return column;
		}
	}
	return std::nullopt;
}

void wiz_list(struct char_data* ch, int scope) {
	SqlRows rows;
	{
		odb::transaction t(Sql::getMysql()->begin());
		if(!vsel("SELECT scope, tier, capacity, price_once, rent_month, price_buy, fee_month, "
		         "runes_once, runes_buy, deposit_fee FROM vault_plan" +
		         (scope >= 0 ? " WHERE scope = " + std::to_string(scope) : std::string()) +
		         " ORDER BY scope, tier", rows)) {
			throw std::runtime_error("vaultplan: list failed");
		}
		t.commit();
	}
	static constexpr std::string_view kScopeTag[] = {"pers", "acct", "clan"};
	const std::vector<TableCol> cols = {
		{"Tipo", false, kColCmd},    {"Piano", false, kColTier},  {"Ogg.", true, kColHead},
		{"Unico", true, kColNum},    {"Affitto", true, kColNum},  {"Acquisto", true, kColNum},
		{"Canone", true, kColNum},   {"R.un", true, kColNum},     {"R.ca", true, kColNum},
		{"Tassa", true, kColNum},
	};
	std::vector<TableRow> table;
	int last_scope = -1;
	for(const auto& r : rows) {
		const int sc = static_cast<int>(to_ll(r[0]));
		if(last_scope >= 0 && sc != last_scope) {
			table.emplace_back(); /* separatore tra tipi */
		}
		last_scope = sc;
		TableRow row = {std::string((sc >= 0 && sc <= 2) ? kScopeTag[sc] : "?"),
		                std::string(tier_name(static_cast<int>(to_ll(r[1]))))};
		for(size_t k = 2; k <= 9; ++k) {
			row.push_back(group(to_ll(r[k])));
		}
		table.push_back(std::move(row));
	}
	send_str(ch, paint(kColTitle, "Listino cassette (vault_plan)") + "\n\r");
	if(!rows.empty()) {
		send_table(ch, cols, table, " ");
	}
	if(rows.empty()) {
		send_to_char("Nessuna riga in vault_plan.\n\r", ch);
	}
}

void wiz_usage(struct char_data* ch) {
	send_to_char(
		"Uso: configure vault list [personale|account|clan]\n\r"
		"     configure vault set <personale|account|clan> <1-5|piano> <campo> <valore>\n\r"
		"     configure vault reload\n\r"
		"(alias: vaultplan …)\n\r"
		"Campi: capacity unico affitto acquisto canone rune_unico rune_canone tassa\n\r"
		"Valori: cifre, punti migliaia o k/m (es. 50k, 1.500.000).\n\r"
		"(0 = formula non disponibile). Le modifiche valgono subito: il listino\n\r"
		"e' letto dal DB a ogni uso. reload crea le righe mancanti dal listino base.\n\r",
		ch);
}

} // namespace

ACTION_FUNC(do_vaultplan) {
	(void)cmd;
	if(ch == nullptr || IS_NPC(ch)) {
		return;
	}
	ArgSplit sp = split_arg(arg ? arg : "");
	const std::string sub = sp.first;
	sp = split_arg(sp.rest);
	const std::string a1 = sp.first;
	sp = split_arg(sp.rest);
	const std::string a2 = sp.first;
	sp = split_arg(sp.rest);
	const std::string a3 = sp.first;
	const std::string a4 = split_arg(sp.rest).first;
	try {
		const std::string_view sv = sub;
		if(sv.empty() || iequals(sv, "list")) {
			const int scope = a1[0] ? parse_scope_tok(a1.c_str()) : -1;
			if(a1[0] && scope < 0) {
				wiz_usage(ch);
				return;
			}
			wiz_list(ch, scope);
			return;
		}
		if(iequals(sv, "reload")) {
			unsigned long long before = 0;
			unsigned long long after = 0;
			{
				odb::transaction t(Sql::getMysql()->begin());
				t.tracer(logTracer);
				SqlRows r;
				if(!vsel("SELECT COUNT(*) FROM vault_plan", r) || r.empty()) {
					throw std::runtime_error("vaultplan: count failed");
				}
				before = static_cast<unsigned long long>(to_ll(r[0][0]));
				vault_plans_seed(Sql::getMysql());
				if(!vsel("SELECT COUNT(*) FROM vault_plan", r) || r.empty()) {
					throw std::runtime_error("vaultplan: count failed");
				}
				after = static_cast<unsigned long long>(to_ll(r[0][0]));
				t.commit();
			}
			send_str(ch, fmt("Listino ricaricato: %s righe create dal listino base, %s "
			                 "totali.\n\r", num(static_cast<long long>(after - before)),
			                 num(static_cast<long long>(after))));
			const char* const who = log_who(ch);
			const long long created = static_cast<long long>(after - before);
			const long long total = static_cast<long long>(after);
			mudlog(LOG_PLAYERS, "vaultplan reload: %s, righe create %lld, totali %lld", who,
			       created, total);
			return;
		}
		if(iequals(sv, "set")) {
			const int scope = parse_scope_tok(a1.c_str());
			const int tier = parse_tier(a2);
			const std::optional<std::string_view> col = plan_column(a3);
			const std::optional<long long> parsed = parse_ll(a4);
			if(a2[0] && tier == 0) {
				send_str(ch, fmt("Livello '%s' non valido: usa un numero da 1 a %d o un nome.\n\r",
				                 a2, kVaultTiers));
				return;
			}
			if(a4[0] && !parsed) {
				send_str(ch, fmt("Valore '%s' non valido: intero >= 0, punti migliaia o k/m.\n\r",
				                 a4));
				return;
			}
			if(scope < 0 || tier < 1 || !col || !parsed) {
				wiz_usage(ch);
				return;
			}
			const long long value = *parsed;
			const std::string column(*col);
			if(column == "deposit_fee" && scope != VAULT_SCOPE_PERSONAL && value > 0) {
				send_to_char("La tassa per oggetto esiste solo per la cassetta personale.\n\r", ch);
				return;
			}
			if(column == "capacity" && value < 1) {
				send_to_char("La capienza deve essere almeno 1.\n\r", ch);
				return;
			}
			unsigned long long n = 0;
			{
				odb::transaction t(Sql::getMysql()->begin());
				t.tracer(logTracer);
				n = vexec(std::string("UPDATE vault_plan SET ") + column + " = " +
				          std::to_string(value) + " WHERE scope = " + std::to_string(scope) +
				          " AND tier = " + std::to_string(tier));
				t.commit();
			}
			/* n == 0 anche se il valore era gia' quello: controlla l'esistenza. */
			send_str(ch, fmt("vault_plan %s %s: %s = %s%s\n\r", scope_label(scope),
			                 tier_name(tier), a3, num(value),
			                 n == 0 ? " (nessuna modifica: riga assente o valore uguale)" : ""));
			const char* const who = log_who(ch);
			const char* const colname = column.c_str();
			const char* const sc = scope_label(scope).data();
			const char* const tn = tier_name(tier).data();
			const long rows = static_cast<long>(n);
			mudlog(LOG_PLAYERS, "vaultplan set: %s, cassetta %s, piano %s, %s = %lld (righe %ld)",
			       who, sc, tn, colname, value, rows);
			return;
		}
		wiz_usage(ch);
	}
	catch(const std::exception& e) {
		const char* who = GET_NAME(ch) ? GET_NAME(ch) : "?";
		const char* what = e.what();
		mudlog(LOG_SYSERR, "vaultplan (%s): %s", who, what);
		send_to_char("Errore del database sul listino cassette.\n\r", ch);
	}
}

/* ------------------------------------------------- comando wiz vaultinfo */

namespace {

constexpr size_t kInfoMaxName = 20;       /* lunghezza massima del nome PG cercato */
constexpr long long kInfoLogDefault = 20; /* movimenti mostrati di default */
constexpr long long kInfoLogMax = 100;    /* massimo movimenti per richiesta */
constexpr long long kInfoMaxVnum = std::numeric_limits<int>::max(); /* vnum oggetto = int */
constexpr long long kInfoQtyMax = 1000;   /* massimo oggetti per give/take */
constexpr long long kInfoMaxDays = 3650;  /* massimo giorni per expire */

struct InfoToon {
	unsigned long long id = 0;
	unsigned long long owner_id = 0; /* account (toon.owner_id), 0 = nessuno */
	std::string name;
};

struct InfoVault {
	VaultRow row;
	std::optional<VaultPlan> plan;
	std::vector<std::pair<unsigned, long long>> items; /* vnum, quantita' */
	long long used = 0;     /* oggetti custoditi (somma delle quantita') */
	long long value = 0;    /* somma quantita' * cost del prototipo */
	long long no_proto = 0; /* oggetti il cui prototipo non esiste piu' */
};

/* Il nome finisce in una SELECT: solo lettere ASCII. */
[[nodiscard]] bool info_valid_name(std::string_view s) {
	return !s.empty() && s.size() <= kInfoMaxName &&
	       std::all_of(s.begin(), s.end(), [](char ch) {
		       return std::isalpha(static_cast<unsigned char>(ch)) != 0;
	       });
}

/* Parole intere (italiano o inglese), niente abbreviazioni; -1 se sconosciuto. */
[[nodiscard]] int info_scope_tok(std::string_view s) {
	if(iequals(s, "personale") || iequals(s, "personal")) {
		return static_cast<int>(VAULT_SCOPE_PERSONAL);
	}
	if(iequals(s, "account")) {
		return static_cast<int>(VAULT_SCOPE_ACCOUNT);
	}
	if(iequals(s, "clan")) {
		return static_cast<int>(VAULT_SCOPE_CLAN);
	}
	return -1;
}

[[nodiscard]] std::string_view info_scope_tag(int scope) {
	if(scope == static_cast<int>(VAULT_SCOPE_ACCOUNT)) {
		return "account";
	}
	if(scope == static_cast<int>(VAULT_SCOPE_CLAN)) {
		return "clan";
	}
	return "personale";
}

/* Toon per nome, case-insensitive, anche offline (solo SELECT, nella
 * transazione corrente). Errore SQL = eccezione. */
[[nodiscard]] std::optional<InfoToon> info_find_toon_tx(const std::string& name) {
	SqlRows r;
	if(!vsel("SELECT id, name, owner_id FROM toon WHERE LOWER(name) = LOWER('" + name +
	         "') LIMIT 1", r)) {
		throw std::runtime_error("vaultinfo: toon query failed");
	}
	if(r.empty()) {
		return std::nullopt;
	}
	InfoToon t;
	t.id = static_cast<unsigned long long>(to_ll(r[0][0]));
	t.name = r[0][1];
	t.owner_id = static_cast<unsigned long long>(to_ll(r[0][2]));
	return t;
}

/* Cassetta (riga, piano, oggetti, valore); nullopt se non esiste. */
[[nodiscard]] std::optional<InfoVault> info_load_vault_tx(int scope, unsigned long long owner_id) {
	VaultCtx c;
	c.scope = scope;
	c.owner_id = owner_id;
	const std::optional<VaultRow> vo = load_vault(c, false);
	if(!vo) {
		return std::nullopt;
	}
	InfoVault iv;
	iv.row = *vo;
	iv.plan = load_plan(scope, vo->tier);
	SqlRows rows;
	if(!vsel("SELECT item_number, quantity FROM vault_item WHERE vault_id = " +
	         std::to_string(vo->id) + " AND quantity > 0 ORDER BY item_number", rows)) {
		throw std::runtime_error("vaultinfo: items query failed");
	}
	for(const auto& r : rows) {
		const unsigned vnum = static_cast<unsigned>(to_ll(r[0]));
		const long long qty = to_ll(r[1]);
		iv.items.emplace_back(vnum, qty);
		iv.used += qty;
		const struct obj_data* proto = proto_of(vnum);
		if(proto != nullptr) {
			iv.value += qty * static_cast<long long>(proto->obj_flags.cost);
		}
		else {
			iv.no_proto += qty;
		}
	}
	return iv;
}

[[nodiscard]] std::string info_title(int scope) {
	return paint(kColTitle, fmt("Cassetta %s", info_scope_tag(scope)));
}

/* Riepilogo di una cassetta (o "nessuna cassetta"). */
void info_append_summary(std::string& out, int scope, const std::optional<InfoVault>& ov,
                         const std::string& missing_note) {
	out += info_title(scope) + "\n\r";
	if(!ov) {
		out += "  nessuna cassetta" + missing_note + "\n\r";
		return;
	}
	const InfoVault& iv = *ov;
	const VaultRow& v = iv.row;
	out += fmt("  Piano: %s (%s)\n\r", paint(kColTier, tier_name(v.tier)), mode_name(v.mode));
	const std::string cap = iv.plan ? group(iv.plan->capacity) : std::string("?");
	out += fmt("  Oggetti: %s / %s\n\r", paint(kColHead, group(iv.used)), cap);
	out += fmt("  Valore: %s monete (costo base dei prototipi)\n\r", num(iv.value));
	if(iv.no_proto > 0) {
		out += fmt("  Attenzione: %s oggetti senza prototipo, non contati nel valore.\n\r",
		           num(iv.no_proto));
	}
	const long long monthly = iv.plan ? monthly_due(v, *iv.plan) : 0;
	if(v.paid_until.empty()) {
		out += "  Scadenza: nessuna (formula senza canone)\n\r";
		return;
	}
	out += fmt("  Scadenza: %s", v.paid_until);
	if(monthly > 0) {
		out += fmt(", canone %s monete ogni 30 giorni", num(monthly));
	}
	out += "\n\r";
	if(v.overdue_secs >= 0) {
		const long long months = months_owed(v);
		const long long days = v.overdue_secs / 86400;
		out += paint(kBankErr, fmt("  IN ARRETRATO da %lld giorni: %lld mesi, %s monete dovute",
		                          days, months, group(months * monthly))) + "\n\r";
	}
}

/* Elenco oggetti di una cassetta: vnum, quantita', nome dal prototipo. */
void info_append_items(std::string& out, int scope, const std::optional<InfoVault>& ov) {
	if(!ov) {
		out += info_title(scope) + ": nessuna cassetta\n\r";
		return;
	}
	const InfoVault& iv = *ov;
	const std::string cap = iv.plan ? group(iv.plan->capacity) : std::string("?");
	out += info_title(scope) +
	       fmt(" - piano %s, oggetti %s / %s\n\r", tier_name(iv.row.tier), group(iv.used), cap);
	if(iv.items.empty()) {
		out += "  (vuota)\n\r";
		return;
	}
	out += paint(kColHead, pad("Vnum", 7, true) + "  " + pad("Qta", 8, true) + "  Oggetto") + "\n\r";
	for(const auto& [vnum, qty] : iv.items) {
		const unsigned v = vnum;
		const std::string name =
			(proto_of(v) != nullptr) ? proto_short_desc(v) : std::string("(prototipo mancante)");
		out += pad(std::to_string(v), 7, true) + "  " + pad(group(qty), 8, true) + "  " + name +
		       "\n\r";
	}
	out += fmt("  Totale: %s oggetti in %s tipi.\n\r", num(iv.used), num(iv.items.size()));
}

/* Una riga di vault_log in italiano (colonne: vedi la SELECT in do_vaultinfo). */
[[nodiscard]] std::string info_log_detail(const std::vector<std::string>& r) {
	const std::string& action = r[2];
	const unsigned vnum = static_cast<unsigned>(to_ll(r[3]));
	const long long qty = to_ll(r[4]);
	const long long amount = to_ll(r[5]);
	if(action == "deposit" || action == "withdraw") {
		const std::string name =
			(proto_of(vnum) != nullptr) ? proto_short_desc(vnum) : std::string("?");
		const std::string verb = (action == "deposit") ? "deposito" : "prelievo";
		return verb + " vnum " + std::to_string(vnum) + " (" + name + ") x" + group(qty);
	}
	if(action == "buy") {
		const int tier = static_cast<int>(qty / 10);
		const int mode = static_cast<int>(qty % 10);
		return fmt("acquisto piano %s, %s, %s monete", tier_name(tier), mode_name(mode),
		           group(amount));
	}
	if(action == "rent") {
		return fmt("canone: %s mesi, %s monete", group(qty), group(amount));
	}
	if(action == "fee") {
		return fmt("tassa di deposito: %s oggetti, %s monete", group(qty), group(amount));
	}
	if(action == "wiz_give" || action == "wiz_take") {
		const std::string name =
			(proto_of(vnum) != nullptr) ? proto_short_desc(vnum) : std::string("?");
		const std::string verb = (action == "wiz_give") ? "aggiunto" : "tolto";
		return "staff: " + verb + " vnum " + std::to_string(vnum) + " (" + name + ") x" +
		       group(qty);
	}
	if(action == "wiz_tier") {
		/* quantity = piano nuovo, amount = piano vecchio */
		return fmt("staff: piano %s -> %s", tier_name(static_cast<int>(amount)),
		           tier_name(static_cast<int>(qty)));
	}
	if(action == "wiz_expire") {
		return fmt("staff: scadenza impostata a %s giorni da ora", group(qty));
	}
	return fmt("%s vnum %u, qta %s, monete %s", action, vnum, group(qty), group(amount));
}

void info_usage(struct char_data* ch) {
	send_to_char(
		"Uso: vaultinfo <pg>\n\r"
		"     vaultinfo <pg> items [personale|account|clan]\n\r"
		"     vaultinfo <pg> log [n]\n\r"
		"     vaultinfo <pg> give <vnum> [qta] [tipo]\n\r"
		"     vaultinfo <pg> take <vnum> [qta] [tipo]\n\r"
		"     vaultinfo <pg> tier <1-5|piano> [tipo]\n\r"
		"     vaultinfo <pg> expire <giorni> [tipo]\n\r"
		"Il PG puo' essere anche offline. In log n va da 1 a 100 (default 20).\n\r"
		"Le prime tre forme sono di sola lettura; give, take, tier ed expire\n\r"
		"MODIFICANO la cassetta (qta da 1 a 1000, giorni da 0 a 3650). Il tipo\n\r"
		"(personale|account|clan) si puo' omettere solo se il PG ha una cassetta sola.\n\r"
		"I sottocomandi vanno scritti per intero.\n\r",
		ch);
}

enum class InfoEditKind { Give, Take, Tier, Expire };

/* Argomenti di give/take/tier/expire, gia' validati. */
struct InfoEdit {
	InfoEditKind kind = InfoEditKind::Give;
	unsigned vnum = 0;
	long long qty = 1;
	int tier = 0;
	long long days = 0;
	int scope_filter = -1; /* -1 = nessuno: vale l'unica cassetta del PG */
};

/* tok = [pg, sottocomando, argomenti...]. false = messaggio gia' inviato. */
[[nodiscard]] bool info_parse_edit(struct char_data* ch, const std::vector<std::string>& tok,
                                   InfoEdit& e) {
	size_t i = 2;
	if(e.kind == InfoEditKind::Give || e.kind == InfoEditKind::Take) {
		const std::optional<long long> v = parse_ll(tok[i]);
		if(!v || *v < 1 || *v > kInfoMaxVnum) {
			send_to_char("Vnum non valido: serve un numero positivo.\n\r", ch);
			return false;
		}
		e.vnum = static_cast<unsigned>(*v);
		++i;
		if(i < tok.size()) {
			const std::optional<long long> q = parse_ll(tok[i]);
			if(q) {
				if(*q < 1 || *q > kInfoQtyMax) {
					send_to_char("Quantita' non valida: da 1 a 1000.\n\r", ch);
					return false;
				}
				e.qty = *q;
				++i;
			}
		}
	}
	else if(e.kind == InfoEditKind::Tier) {
		e.tier = parse_tier(tok[i]);
		if(e.tier < 1) {
			send_str(ch, fmt("Piano '%s' non valido: usa un numero da 1 a %d o un nome "
			                 "(bronzo, argento, oro, platino, mithril).\n\r", tok[i], kVaultTiers));
			return false;
		}
		++i;
	}
	else {
		const std::optional<long long> d = parse_ll(tok[i]);
		if(!d || *d < 0 || *d > kInfoMaxDays) {
			send_to_char("Giorni non validi: serve un numero da 0 a 3650.\n\r", ch);
			return false;
		}
		e.days = *d;
		++i;
	}
	if(i < tok.size()) {
		e.scope_filter = info_scope_tok(tok[i]);
		if(e.scope_filter < 0) {
			send_str(ch, fmt("Argomento '%s' non valido: serve il tipo di cassetta "
			                 "(personale|account|clan); le quantita' sono solo numeri.\n\r",
			                 tok[i]));
			return false;
		}
		++i;
	}
	if(i < tok.size()) {
		info_usage(ch);
		return false;
	}
	return true;
}

/* Modifica una cassetta in UNA transazione (stesse primitive delle cassette):
 * la riga vault e' bloccata con FOR UPDATE, vault_log registra l'azione a
 * nome dello staff, i contatori dei limited si allineano solo dopo il commit.
 * Niente monete ne' rune al PG. Errori SQL = eccezione (la prende il chiamante). */
void info_edit(struct char_data* ch, const std::string& name, const InfoEdit& e) {
	const std::string staff_name = (GET_NAME(ch) != nullptr) ? std::string(GET_NAME(ch)) : std::string();
	if(!info_valid_name(staff_name)) {
		send_to_char("Non riesco a identificare il tuo personaggio nel database.\n\r", ch);
		return;
	}
	if(e.kind == InfoEditKind::Give) {
		/* Prima di qualunque scrittura (memoria soltanto: prototipo). */
		if(proto_of(e.vnum) == nullptr) {
			send_str(ch, fmt("Il vnum %s non esiste: nessun prototipo.\n\r", std::to_string(e.vnum)));
			return;
		}
		if(!proto_vault_allowed(e.vnum)) {
			send_to_char("Quell'oggetto non e' ammesso nelle cassette (manca ITEM2_VAULT).\n\r", ch);
			return;
		}
	}
	std::string pg_name;
	std::string reply;
	int scope = 0;
	int tier_now = 0;
	int tier_old = 0;
	int capacity = 0;
	long long used_after = 0;
	long long moved_qty = 0;
	long long days_set = 0;
	{
		odb::transaction t(Sql::getMysql()->begin());
		t.tracer(logTracer);
		const std::optional<InfoToon> pg = info_find_toon_tx(name);
		if(!pg) {
			send_str(ch, fmt("Nessun personaggio chiamato '%s' nel database.\n\r", name));
			return;
		}
		const std::optional<InfoToon> staff = info_find_toon_tx(staff_name);
		if(!staff) {
			send_to_char("Non trovo il tuo personaggio nel database.\n\r", ch);
			return;
		}
		pg_name = pg->name;

		/* Quale cassetta: quella indicata, oppure l'unica che esiste. */
		std::vector<std::pair<int, unsigned long long>> found;
		for(int sc = static_cast<int>(VAULT_SCOPE_PERSONAL);
		    sc <= static_cast<int>(VAULT_SCOPE_CLAN); ++sc) {
			if(e.scope_filter >= 0 && e.scope_filter != sc) {
				continue;
			}
			const unsigned long long owner =
				(sc == static_cast<int>(VAULT_SCOPE_ACCOUNT)) ? pg->owner_id : pg->id;
			if(owner == 0) {
				continue;
			}
			VaultCtx probe;
			probe.scope = sc;
			probe.owner_id = owner;
			if(load_vault(probe, false)) {
				found.emplace_back(sc, owner);
			}
		}
		if(found.empty()) {
			if(e.scope_filter >= 0) {
				send_str(ch, fmt("%s non ha nessuna cassetta %s.\n\r", pg_name,
				                 info_scope_tag(e.scope_filter)));
			}
			else {
				send_str(ch, fmt("%s non ha nessuna cassetta.\n\r", pg_name));
			}
			return;
		}
		if(found.size() > 1) {
			std::string tipi;
			for(const auto& f : found) {
				if(!tipi.empty()) {
					tipi += ", ";
				}
				tipi += info_scope_tag(f.first);
			}
			send_str(ch, fmt("%s ha piu' cassette (%s): specifica il tipo, ad esempio "
			                 "'vaultinfo %s ... personale'.\n\r", pg_name, tipi, pg_name));
			return;
		}
		VaultCtx c;
		c.scope = found[0].first;
		c.owner_id = found[0].second;
		c.actor_id = staff->id;
		scope = c.scope;
		const std::optional<VaultRow> vo = load_vault(c, true); /* FOR UPDATE */
		if(!vo) {
			send_to_char("La cassetta e' sparita mentre la leggevo: riprova.\n\r", ch);
			return;
		}
		const VaultRow& v = *vo;
		const std::optional<VaultPlan> plan = load_plan(c.scope, v.tier);
		if(!plan) {
			throw std::runtime_error("vaultinfo: plan missing");
		}
		tier_now = v.tier;
		tier_old = v.tier;
		capacity = plan->capacity;
		const long long cap = static_cast<long long>(plan->capacity);
		const long long used = stored_count(v.id);
		used_after = used;
		const std::string vault_id = std::to_string(v.id);
		const std::string item_id = std::to_string(e.vnum);
		const std::string label = std::string(info_scope_tag(c.scope));

		if(e.kind == InfoEditKind::Give) {
			if(used + e.qty > cap) {
				const long long left = std::max(0LL, cap - used);
				send_str(ch, fmt("Non c'e' posto: la cassetta %s di %s contiene %s oggetti su %s "
				                 "(ne entrano ancora %s, ne volevi aggiungere %s).\n\r", label,
				                 pg_name, num(used), num(cap), num(left), num(e.qty)));
				return;
			}
			vexec("INSERT INTO vault_item (vault_id, item_number, quantity) VALUES (" + vault_id +
			      "," + item_id + "," + std::to_string(e.qty) +
			      ") ON DUPLICATE KEY UPDATE quantity = quantity + " + std::to_string(e.qty));
			log_row(v.id, staff->id, "wiz_give", e.vnum, e.qty, 0);
			used_after = used + e.qty;
			moved_qty = e.qty;
			reply = fmt("Aggiunti %s x %s (vnum %s) alla cassetta %s di %s: ora %s / %s oggetti. "
			            "Nessun costo per il PG.\n\r", num(e.qty), proto_short_desc(e.vnum), item_id,
			            label, pg_name, num(used_after), num(cap));
		}
		else if(e.kind == InfoEditKind::Take) {
			SqlRows r;
			if(!vsel("SELECT quantity FROM vault_item WHERE vault_id = " + vault_id +
			         " AND item_number = " + item_id, r)) {
				throw std::runtime_error("vaultinfo: take query failed");
			}
			const long long have = r.empty() ? 0 : to_ll(r[0][0]);
			if(have < e.qty) {
				send_str(ch, fmt("Nella cassetta %s di %s ci sono solo %s oggetti con vnum %s, "
				                 "non puoi toglierne %s.\n\r", label, pg_name, num(have), item_id,
				                 num(e.qty)));
				return;
			}
			if(vexec("UPDATE vault_item SET quantity = quantity - " + std::to_string(e.qty) +
			         " WHERE vault_id = " + vault_id + " AND item_number = " + item_id +
			         " AND quantity >= " + std::to_string(e.qty)) != 1) {
				throw std::runtime_error("vaultinfo: take update failed");
			}
			vexec("DELETE FROM vault_item WHERE vault_id = " + vault_id + " AND quantity <= 0");
			log_row(v.id, staff->id, "wiz_take", e.vnum, e.qty, 0);
			used_after = used - e.qty;
			moved_qty = e.qty;
			reply = fmt("Tolti %s x %s (vnum %s) dalla cassetta %s di %s: ora %s / %s oggetti. "
			            "Gli oggetti spariscono dal mondo.\n\r", num(e.qty), proto_short_desc(e.vnum),
			            item_id, label, pg_name, num(used_after), num(cap));
		}
		else if(e.kind == InfoEditKind::Tier) {
			if(e.tier == v.tier) {
				send_str(ch, fmt("La cassetta %s di %s e' gia' al piano %s.\n\r", label, pg_name,
				                 tier_name(v.tier)));
				return;
			}
			const std::optional<VaultPlan> np = load_plan(c.scope, e.tier);
			if(!np) {
				send_str(ch, fmt("Il piano %s non esiste nel listino (vedi configure vault list).\n\r",
				                 tier_name(e.tier)));
				return;
			}
			if(used > static_cast<long long>(np->capacity)) {
				send_str(ch, fmt("Il piano %s ha capienza %s, ma la cassetta contiene gia' %s "
				                 "oggetti: non posso scendere.\n\r", tier_name(e.tier),
				                 num(np->capacity), num(used)));
				return;
			}
			vexec("UPDATE vault SET tier = " + std::to_string(e.tier) + " WHERE id = " + vault_id);
			log_row(v.id, staff->id, "wiz_tier", 0, e.tier, v.tier);
			tier_now = e.tier;
			capacity = np->capacity;
			reply = fmt("Cassetta %s di %s: piano %s -> %s (capienza %s). Scadenza e pagamenti "
			            "invariati, nessun addebito.\n\r", label, pg_name, tier_name(v.tier),
			            tier_name(e.tier), num(np->capacity));
		}
		else {
			if(v.mode != VAULT_PAY_RENT && v.mode != VAULT_PAY_BUYFEE) {
				send_str(ch, fmt("La cassetta %s di %s ha la formula '%s': non ha scadenza.\n\r",
				                 label, pg_name, mode_name(v.mode)));
				return;
			}
			vexec("UPDATE vault SET paid_until = DATE_ADD(NOW(), INTERVAL " +
			      std::to_string(e.days) + " DAY) WHERE id = " + vault_id);
			log_row(v.id, staff->id, "wiz_expire", 0, e.days, 0);
			days_set = e.days;
			const std::optional<VaultRow> nv = load_vault(c, false);
			const std::string until = nv ? nv->paid_until : std::string("?");
			const bool overdue = nv && nv->overdue_secs >= 0;
			reply = fmt("Cassetta %s di %s: scadenza impostata al %s (fra %s giorni).%s\n\r", label,
			            pg_name, until, num(e.days),
			            overdue ? " Ora e' in arretrato." : "");
		}
		t.commit();
	}

	/* Commit riuscito: ora i contatori dei limited (solo memoria). */
	if(e.kind == InfoEditKind::Give) {
		vault_acquire_limited({{static_cast<int>(e.vnum), e.qty}});
	}
	else if(e.kind == InfoEditKind::Take) {
		vault_release_limited({{static_cast<int>(e.vnum), e.qty}});
	}
	send_str(ch, reply);

	const char* const who = log_who(ch);
	const char* const target = pg_name.c_str();
	const char* const sc = info_scope_tag(scope).data();
	const char* const tn = tier_name(tier_now).data();
	const int vnum_i = static_cast<int>(e.vnum);
	if(e.kind == InfoEditKind::Give) {
		mudlog(LOG_PLAYERS, "vaultinfo give: %s, bersaglio %s, cassetta %s (%s), vnum %d, qta %lld, "
		       "oggetti %lld/%d", who, target, sc, tn, vnum_i, moved_qty, used_after, capacity);
	}
	else if(e.kind == InfoEditKind::Take) {
		mudlog(LOG_PLAYERS, "vaultinfo take: %s, bersaglio %s, cassetta %s (%s), vnum %d, qta %lld, "
		       "oggetti %lld/%d", who, target, sc, tn, vnum_i, moved_qty, used_after, capacity);
	}
	else if(e.kind == InfoEditKind::Tier) {
		const char* const old_tn = tier_name(tier_old).data();
		mudlog(LOG_PLAYERS, "vaultinfo tier: %s, bersaglio %s, cassetta %s, piano %s -> %s, "
		       "capienza %d", who, target, sc, old_tn, tn, capacity);
	}
	else {
		mudlog(LOG_PLAYERS, "vaultinfo expire: %s, bersaglio %s, cassetta %s (%s), giorni %lld",
		       who, target, sc, tn, days_set);
	}
}

} // namespace

ACTION_FUNC(do_vaultinfo) {
	(void)cmd;
	if(ch == nullptr || IS_NPC(ch)) {
		return;
	}
	std::vector<std::string> tok; /* pg, sottocomando, argomenti (al massimo 5 + 1 di troppo) */
	{
		ArgSplit sp = split_arg(arg ? arg : "");
		while(!sp.first.empty() && tok.size() < 6) {
			tok.push_back(sp.first);
			sp = split_arg(sp.rest);
		}
	}
	const std::string name = tok.empty() ? std::string() : tok[0];
	const std::string sub = tok.size() > 1 ? tok[1] : std::string();
	const std::string a3 = tok.size() > 2 ? tok[2] : std::string();

	const bool is_items = iequals(sub, "items");
	const bool is_log = iequals(sub, "log");
	InfoEdit edit;
	bool is_edit = true;
	if(iequals(sub, "give")) {
		edit.kind = InfoEditKind::Give;
	}
	else if(iequals(sub, "take")) {
		edit.kind = InfoEditKind::Take;
	}
	else if(iequals(sub, "tier")) {
		edit.kind = InfoEditKind::Tier;
	}
	else if(iequals(sub, "expire")) {
		edit.kind = InfoEditKind::Expire;
	}
	else {
		is_edit = false;
	}
	bool bad = name.empty() || tok.size() > 5 || (!sub.empty() && !is_items && !is_log && !is_edit);
	if(!bad && (is_items || is_log)) {
		bad = tok.size() > 3;
	}
	else if(!bad && is_edit) {
		const bool item_form = (edit.kind == InfoEditKind::Give || edit.kind == InfoEditKind::Take);
		bad = tok.size() < 3 || tok.size() > (item_form ? 5U : 4U);
	}
	if(bad) {
		info_usage(ch);
		return;
	}
	if(!info_valid_name(name)) {
		send_to_char("Nome di personaggio non valido: servono solo lettere.\n\r", ch);
		return;
	}
	if(is_edit && !info_parse_edit(ch, tok, edit)) {
		return;
	}
	int scope_filter = -1;
	long long log_n = kInfoLogDefault;
	if(is_items && !a3.empty()) {
		scope_filter = info_scope_tok(a3);
		if(scope_filter < 0) {
			info_usage(ch);
			return;
		}
	}
	if(is_log && !a3.empty()) {
		const std::optional<long long> n = parse_ll(a3);
		if(!n || *n < 1 || *n > kInfoLogMax) {
			send_to_char("Numero di movimenti non valido: da 1 a 100.\n\r", ch);
			return;
		}
		log_n = *n;
	}

	const char* const who = log_who(ch);
	const char* const target = name.c_str();
	const char* what = "riepilogo";
	if(is_items) {
		what = "items";
	}
	else if(is_log) {
		what = "log";
	}
	else if(is_edit) {
		what = "modifica";
		if(edit.kind == InfoEditKind::Give) {
			what = "give";
		}
		else if(edit.kind == InfoEditKind::Take) {
			what = "take";
		}
		else if(edit.kind == InfoEditKind::Tier) {
			what = "tier";
		}
		else {
			what = "expire";
		}
	}
	mudlog(LOG_PLAYERS, "vaultinfo: %s, bersaglio %s, %s", who, target, what);

	try {
		if(is_edit) {
			info_edit(ch, name, edit);
			return;
		}
		std::string out;
		{
			odb::transaction t(Sql::getMysql()->begin());
			t.tracer(logTracer);
			const std::optional<InfoToon> pg = info_find_toon_tx(name);
			if(!pg) {
				t.commit();
				send_str(ch, fmt("Nessun personaggio chiamato '%s' nel database.\n\r", name));
				return;
			}
			const int sc_pers = static_cast<int>(VAULT_SCOPE_PERSONAL);
			const int sc_acct = static_cast<int>(VAULT_SCOPE_ACCOUNT);
			const int sc_clan = static_cast<int>(VAULT_SCOPE_CLAN);
			if(is_log) {
				/* Personale e clan: owner = toon; account: owner = toon.owner_id. */
				std::string cond = "(v.scope = " + std::to_string(sc_pers) + " AND v.owner_id = " +
				                   std::to_string(pg->id) + ") OR (v.scope = " +
				                   std::to_string(sc_clan) + " AND v.owner_id = " +
				                   std::to_string(pg->id) + ")";
				if(pg->owner_id != 0) {
					cond += " OR (v.scope = " + std::to_string(sc_acct) + " AND v.owner_id = " +
					        std::to_string(pg->owner_id) + ")";
				}
				SqlRows rows;
				if(!vsel("SELECT v.scope, DATE_FORMAT(l.at, '%d/%m/%Y %H:%i'), l.action, "
				         "l.item_number, l.quantity, l.amount, IFNULL(t.name, '?') "
				         "FROM vault_log l INNER JOIN vault v ON v.id = l.vault_id "
				         "LEFT JOIN toon t ON t.id = l.toon_id WHERE " + cond +
				         " ORDER BY l.at DESC, l.id DESC LIMIT " + std::to_string(log_n), rows)) {
					throw std::runtime_error("vaultinfo: log query failed");
				}
				t.commit();
				out += paint(kColTitle, fmt("Ultimi movimenti cassette di %s (max %s)", pg->name,
				                            group(log_n))) + "\n\r";
				if(rows.empty()) {
					out += "  nessun movimento registrato\n\r";
				}
				size_t w_who = 3;
				for(const auto& r : rows) {
					w_who = std::max(w_who, r[6].size());
				}
				if(!rows.empty()) {
					out += paint(kColHead, pad("Data", 16, false) + "  " + pad("Tipo", 9, false) +
					                       "  " + pad("Chi", w_who, false) + "  Azione") + "\n\r";
				}
				for(const auto& r : rows) {
					const int sc = static_cast<int>(to_ll(r[0]));
					out += pad(r[1], 16, false) + "  " + pad(info_scope_tag(sc), 9, false) + "  " +
					       pad(r[6], w_who, false) + "  " + info_log_detail(r) + "\n\r";
				}
			}
			else {
				std::array<std::optional<InfoVault>, 3> vaults;
				vaults[0] = info_load_vault_tx(sc_pers, pg->id);
				if(pg->owner_id != 0) {
					vaults[1] = info_load_vault_tx(sc_acct, pg->owner_id);
				}
				vaults[2] = info_load_vault_tx(sc_clan, pg->id);
				t.commit();
				if(is_items) {
					out += paint(kColTitle, fmt("Oggetti in cassetta di %s", pg->name)) + "\n\r";
					for(int sc = sc_pers; sc <= sc_clan; ++sc) {
						if(scope_filter < 0 || scope_filter == sc) {
							info_append_items(out, sc, vaults[static_cast<size_t>(sc)]);
						}
					}
				}
				else {
					out += paint(kColTitle, fmt("Cassette di %s", pg->name)) +
					       fmt(" (toon #%s, account #%s)\n\r", std::to_string(pg->id),
					           std::to_string(pg->owner_id));
					const std::string acct_note = (pg->owner_id == 0)
						? std::string(" (il PG non e' collegato a un account)")
						: std::string();
					info_append_summary(out, sc_pers, vaults[0], "");
					info_append_summary(out, sc_acct, vaults[1], acct_note);
					info_append_summary(out, sc_clan, vaults[2],
					                    " (il PG non e' principe o non l'ha acquistata)");
				}
			}
		}
		page_string(ch->desc, out.c_str(), 1);
	}
	catch(const std::exception& e) {
		const char* const err = e.what();
		mudlog(LOG_SYSERR, "vaultinfo (%s): %s", who, err);
		send_to_char("Errore del database leggendo le cassette.\n\r", ch);
	}
}

#else /* !USE_MYSQL */

ACTION_FUNC(do_vaultplan) {
	(void)arg;
	(void)cmd;
	send_to_char("Il listino cassette richiede MySQL.\n\r", ch);
}

ACTION_FUNC(do_vaultinfo) {
	(void)arg;
	(void)cmd;
	send_to_char("Le cassette richiedono MySQL.\n\r", ch);
}

#endif /* USE_MYSQL */

} // namespace Alarmud
