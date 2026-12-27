/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* AlarMUD
 * DaleMUD v2.0        Released 2/1994
 * See license.doc for distribution terms.   DaleMUD is based on DIKUMUD
 * $Id: act.move.c,v 2.1 2002/03/24 21:36:40 Thunder Exp $
 */
/***************************  System  include ************************************/
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cctype>
#include <array>
#include <vector>
#include <sstream>
#include <string>
#include <string_view>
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
#include "act.move.hpp"
#include "str_ci.hpp"        // str_istarts_with
#include "mud_color.hpp"     // split_mud_color_edges, capitalize_mud_text
#include "act.info.hpp"
#include "act.off.hpp"       // for clearpath_move
#include "act.other.hpp"
#include "editor_term.hpp"
#include "cmdid.hpp"         // for CMD_DIG, CMD_SCYTHE, CMD_LIFT, CMD_PULL
#include "comm.hpp"
#include "config.hpp"        // for FALSE, TRUE
#include "db.hpp"            // for index_data
#include "fight.hpp"
#include "handler.hpp"       // for fname, generic_find, char_from_room, cha...
#include "interpreter.hpp"   // for one_argument, only_argument, search_block
#include "multiclass.hpp"
#include "procarea.hpp"
#include "regen.hpp"
#include "signals.hpp"       // for SetStatus
#include "skills.hpp"
#include "spell_parser.hpp"  // for SpellWearOff, stop_follower, add_follower
#include "spells.hpp"        // for SKILL_MEDITATE, SKILL_MEMORIZE, SKILL_PI...
#include "trap.hpp"          // for CheckForMoveTrap
#include "utility.hpp"       // for exit_ok, FallOffMount, LearnFromMistake
#include "spec_procs3.hpp"   // REQUIEM 2026: QuestHuntWalkBlocked (quest di caccia)
#include "vt_screen.hpp"     // display 2: uscite gia' nel pannello

namespace Alarmud {

namespace {

const char* move_actor_label(struct char_data* ch) {
	if(ch == nullptr) {
		return "?";
	}
	if(IS_NPC(ch)) {
		if(ch->player.short_descr != nullptr && ch->player.short_descr[0] != '\0') {
			return ch->player.short_descr;
		}
		return (GET_NAME(ch) != nullptr) ? GET_NAME(ch) : "?";
	}
	return (GET_NAME(ch) != nullptr) ? GET_NAME(ch) : "?";
}

/** Per messaggi di gruppo/arrivo: toglie articolo iniziale ("l'arconte", "Un goblin" -> "arconte"/"goblin"). */
std::string move_strip_leading_article(const char* label) {
	if(label == nullptr || label[0] == '\0') {
		return "?";
	}
	std::string_view sv(label);
	/* Forme piu' lunghe prima; l'/un' senza spazio (apostrofo ASCII). */
	static constexpr std::string_view kArticles[] = {
	    "uno ", "una ", "un'", "un ", "il ", "lo ", "la ", "gli ", "le ", "i ", "l'",
	    "the ", "an ", "a ",
	};
	for(const std::string_view art : kArticles) {
		if(sv.size() <= art.size()) {
			continue;
		}
		bool match = true;
		for(std::size_t i = 0; i < art.size(); ++i) {
			if(std::tolower(static_cast<unsigned char>(sv[i])) !=
			   static_cast<unsigned char>(art[i])) {
				match = false;
				break;
			}
		}
		if(match) {
			sv.remove_prefix(art.size());
			break;
		}
	}
	return std::string(sv);
}

const char* move_italian_count_word(int count) {
	switch(count) {
	case 2:
		return "due";
	case 3:
		return "tre";
	case 4:
		return "quattro";
	case 5:
		return "cinque";
	case 6:
		return "sei";
	case 7:
		return "sette";
	case 8:
		return "otto";
	case 9:
		return "nove";
	case 10:
		return "dieci";
	default:
		return nullptr;
	}
}

std::string move_to_lower_ascii(std::string word) {
	for(char& c : word) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return word;
}

bool move_is_space(char c) {
	return std::isspace(static_cast<unsigned char>(c)) != 0;
}

bool move_ends_with(std::string_view s, std::string_view suffix) {
	return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool move_starts_with(std::string_view s, std::string_view prefix) {
	return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

template <std::size_t N>
bool move_list_contains(const std::array<std::string_view, N>& list, std::string_view word) {
	return std::find(list.begin(), list.end(), word) != list.end();
}

/** Testo senza codici colore e, per ogni carattere visibile, la sua posizione nel testo grezzo. */
struct MoveVisibleMap {
	std::string text;
	std::vector<std::size_t> at;
};

MoveVisibleMap move_visible_map(std::string_view raw) {
	MoveVisibleMap v;
	for(std::size_t i = 0; i < raw.size();) {
		if(const std::size_t n = mud_color_code_len(raw, i)) {
			i += n;
			continue;
		}
		v.at.push_back(i);
		v.text.push_back(raw[i++]);
	}
	return v;
}

/** Posizione grezza subito dopo il carattere visibile k-1 (0 se k == 0). */
std::size_t move_raw_after_visible(const MoveVisibleMap& v, std::size_t k) {
	return k == 0 ? 0 : v.at[k - 1] + 1;
}

/** Sostituisce le lettere visibili di rawTok con newVis, lasciando i codici colore al loro posto.
 *  Il prefisso comune (senza distinguere maiuscole) resta dov'e'; il resto viene sostituito
 *  in corrispondenza del primo carattere cambiato. */
std::string move_rebuild_token(std::string_view rawTok, std::string_view newVis) {
	const MoveVisibleMap v = move_visible_map(rawTok);
	std::size_t p = 0;
	while(p < v.text.size() && p < newVis.size() &&
	      std::tolower(static_cast<unsigned char>(v.text[p])) == std::tolower(static_cast<unsigned char>(newVis[p]))) {
		++p;
	}
	std::string out;
	std::size_t vi = 0;
	bool inserted = false;
	for(std::size_t i = 0; i < rawTok.size();) {
		if(const std::size_t n = mud_color_code_len(rawTok, i)) {
			out.append(rawTok.substr(i, n));
			i += n;
			continue;
		}
		if(vi < p) {
			out.push_back(newVis[vi]);
		}
		else if(!inserted) {
			out.append(newVis.substr(p));
			inserted = true;
		}
		++vi;
		++i;
	}
	if(!inserted) {
		out.append(newVis.substr(p));
	}
	return out;
}

/** Divide raw in tratti alternati di parole e spazi (i codici colore restano nel tratto in cui si trovano). */
struct MoveRawPart {
	bool space;
	std::string text;
};

std::vector<MoveRawPart> move_raw_tokens(std::string_view raw) {
	std::vector<MoveRawPart> parts;
	std::string buf;
	bool haveKind = false;
	bool kind = false;
	for(std::size_t i = 0; i < raw.size();) {
		if(const std::size_t n = mud_color_code_len(raw, i)) {
			buf.append(raw.substr(i, n));
			i += n;
			continue;
		}
		const bool sp = move_is_space(raw[i]);
		if(!haveKind) {
			kind = sp;
			haveKind = true;
		}
		if(sp != kind) {
			parts.push_back({kind, buf});
			buf.clear();
			kind = sp;
		}
		buf.push_back(raw[i++]);
	}
	if(!buf.empty()) {
		parts.push_back({kind, buf});
	}
	return parts;
}

constexpr std::array<std::string_view, 54> kMovePreps = {
    "di",   "del",  "dello", "della", "dei",   "degli", "delle", "dal",  "dallo", "dalla", "dai",  "dagli",
    "dalle", "da",  "dell",  "a",     "al",    "allo",  "alla",  "ai",   "agli",  "alle",  "con",  "in",
    "nel",  "nello", "nella", "nei",  "negli", "nelle", "su",    "sul",  "sullo", "sulla", "sui",  "sugli",
    "sulle", "per", "of",    "che",   "senza", "fra",   "tra",   "come", "ed",    "e",     "ad",
    "col",  "coi",  "cogli", "collo", "sulla", "tra",   "fra",
};

constexpr std::array<std::string_view, 9> kMovePrepPrefixes = {
    "d'", "dell'", "all'", "dall'", "nell'", "sull'", "coll'", "agl'", "degl'",
};

bool move_is_prep_token(std::string_view rawTok) {
	const std::string l = move_to_lower_ascii(move_visible_map(rawTok).text);
	if(move_list_contains(kMovePreps, l)) {
		return true;
	}
	return std::any_of(kMovePrepPrefixes.begin(), kMovePrepPrefixes.end(),
	                   [&l](std::string_view p) { return move_starts_with(l, p); });
}

/** Articolo interno (nome proprio + epiteto): "Hassan il torturatore", "Coco the Cockatrice". */
bool move_is_internal_article(std::string_view rawTok) {
	const std::string l = move_to_lower_ascii(move_visible_map(rawTok).text);
	return l == "il" || l == "la" || l == "lo" || l == "the" || move_starts_with(l, "l'");
}

constexpr std::array<std::string_view, 19> kMoveTitles = {
    "re",    "king",   "queen",   "lord",  "lady",   "sir",  "regina", "principe", "principessa", "prince",
    "princess", "conte", "dottor", "capitan", "cardinal", "brother", "madam", "miss", "padre",
};

/** Nomi comuni che nelle aree compaiono senza articolo iniziale (nomi propri esclusi). */
constexpr std::array<std::string_view, 106> kMoveBareCommon = {
    "arpia",      "avvoltoio",   "bigliettaio", "birraio",     "carro",      "cavallo",     "commensale",
    "condor",     "coniatore",   "contadino",   "criminale",   "dragorco",   "druido",      "facchino",
    "fattorino",  "foca",        "ghepardo",    "golem",       "guardian",   "iena",        "istruttore",
    "leone",      "locandiere",  "macchinista", "magazziniere", "minatore",  "monaco",      "mulo",
    "nana",       "nano",        "ombra",       "orafo",       "orchestra",  "orchetto",    "orsogufo",
    "pachiderma", "pantera",     "poltergeist", "prestigiatore", "prigioniero", "psicotalpa", "ratto",
    "recluta",    "ricercatore", "secondino",   "sentinella",  "sergente",   "servitore",   "servo",
    "soldato",    "squilibrato", "stalliere",   "tagliatore",  "tesoriere",  "torturatore", "treant",
    "civetta",    "hobgoblin",   "ladro",       "warrior",     "wizard",     "cleric",      "naga",
    "bestigor",   "mandragora",  "tremito",     "anfisbena",   "orrore",      "automata",
    "abitatore",  "anguilla",    "anima",       "animale",     "bibliotecario", "cacciatore", "calamaro",
    "campione",   "cespuglio",   "cinghiale",   "demone",      "donna",      "drago",       "elementale",
    "fuoco",      "gigante",     "grosso",      "guardia",     "guardiano",  "lupo",        "mamma",
    "mercante",   "muffa",       "mummia",      "narvalo",     "nebbia",     "orco",        "pesce",
    "piovra",     "protoplasma", "sostanza",    "serpente",    "spettro",    "scheletro",   "troll",
    "custode",    "comandante",
};

constexpr std::array<std::string_view, 26> kMoveBareCommon2 = {
    "capo",   "guerriero", "ragno",  "studente", "pellegrino", "fulmine", "minotauro", "gran", "mastro",
    "verme",  "artiglio",  "coda",   "scaglia",  "soffio",     "hill",    "your",      "ice",  "cave",
    "lesser", "umber",     "mob",    "papa'",    "mad",        "baron",   "dottor",    "bimbo",
};

/** Fra i nomi comuni senza articolo, quelli inglesi (plurale in -s). */
constexpr std::array<std::string_view, 14> kMoveBareEnglish = {
    "condor", "guardian", "poltergeist", "treant", "hobgoblin", "warrior", "wizard", "cleric",
    "bestigor", "hill", "your", "ice", "cave", "lesser",
};

bool move_is_bare_common(std::string_view w) {
	return move_list_contains(kMoveBareCommon, w) || move_list_contains(kMoveBareCommon2, w);
}

constexpr std::array<std::string_view, 40> kMoveInvariableIt = {
    "re",     "golem",  "zombie", "enfan",  "ninja",  "cobra", "gorilla", "puma",   "panda",
    "boa",    "lama",   "boia",   "koala",  "ogre",   "gargoyle", "banshee", "paria", "yeti",
    "hobbit", "goblin", "troll",  "blu",    "viola",  "rosa",  "automata", "millepiedi",
    "molto",  "poco",   "troppo", "quasi",  "sempre", "ancora", "appena", "meno",
    "piu",    "piu'",   "non",    "ben",    "bene",   "male",
};

constexpr std::array<std::string_view, 7> kMoveMascAToI = {
    "fantasma", "pigiama", "problema", "sistema", "poema", "diagramma", "scisma",
};

constexpr std::array<std::string_view, 8> kMoveMascAToIExact = {
    "scriba", "eremita", "oplita", "ginnasta", "mozabita", "pachiderma", "protoplasma", "paria",
};

bool move_is_vowel(char c) {
	return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
}

/** Plurale italiano di una parola (gia' senza punteggiatura finale). fem = articolo femminile. */
std::string move_italian_plural_word(std::string_view word, bool fem) {
	const std::string lw = move_to_lower_ascii(std::string(word));
	if(lw.size() < 2) {
		return lw;
	}
	if(move_list_contains(kMoveInvariableIt, lw)) {
		return lw;
	}
	if(lw.find('-') != std::string::npos) {
		std::string out;
		std::size_t start = 0;
		while(true) {
			const std::size_t dash = lw.find('-', start);
			const std::string_view part = std::string_view(lw).substr(start, dash == std::string::npos ? std::string::npos : dash - start);
			out += move_italian_plural_word(part, fem);
			if(dash == std::string::npos) {
				break;
			}
			out.push_back('-');
			start = dash + 1;
		}
		return out;
	}
	const char last = lw.back();
	const char prev = lw[lw.size() - 2];
	if(lw == "ala") {
		return "ali";
	}
	if(lw == "bue") {
		return "buoi";
	}
	if(lw == "paio") {
		return "paia";
	}
	if(lw == "uomo") {
		return "uomini";
	}
	if(lw == "dio") {
		return "dei";
	}
	if(lw.size() > 5 && move_ends_with(lw, "mente")) {
		return lw; /* avverbi: "completamente" */
	}
	if(move_ends_with(lw, "ista")) {
		return lw.substr(0, lw.size() - 1) + (fem ? "e" : "i");
	}
	if(!fem && (move_list_contains(kMoveMascAToIExact, lw) ||
	            (move_ends_with(lw, "cida") && !move_ends_with(lw, "acida")) || move_ends_with(lw, "iatra"))) {
		return lw.substr(0, lw.size() - 1) + "i";
	}
	if(!fem && move_list_contains(kMoveMascAToI, lw)) {
		return lw.substr(0, lw.size() - 1) + "i";
	}
	if(lw == "antico") {
		return "antichi";
	}
	if(move_ends_with(lw, "monaco") || move_ends_with(lw, "demoniaco")) {
		return lw.substr(0, lw.size() - 2) + "ci";
	}
	if(move_ends_with(lw, "cia") || move_ends_with(lw, "gia")) {
		const char before = lw.size() >= 4 ? lw[lw.size() - 4] : '\0';
		if(before != '\0' && !move_is_vowel(before)) {
			return lw.substr(0, lw.size() - 2) + "e"; /* roccia -> rocce */
		}
		return lw.substr(0, lw.size() - 1) + "e"; /* camicia -> camicie */
	}
	if(last == 'a' && (prev == 'c' || prev == 'g')) {
		return lw.substr(0, lw.size() - 1) + "he";
	}
	if(last == 'o' && prev == 'c') {
		if(lw.size() >= 3 && lw[lw.size() - 3] == 'i') {
			return lw.substr(0, lw.size() - 1) + "i";
		}
		return lw.substr(0, lw.size() - 1) + "hi";
	}
	if(last == 'o' && prev == 'g') {
		return lw.substr(0, lw.size() - 1) + "hi";
	}
	if(last == 'o' && prev == 'i') {
		if(lw == "zio") {
			return "zii";
		}
		return lw.substr(0, lw.size() - 1); /* vecchio -> vecchi */
	}
	if(last == 'o') {
		return lw.substr(0, lw.size() - 1) + "i";
	}
	if(last == 'a') {
		return lw.substr(0, lw.size() - 1) + "e";
	}
	if(last == 'e') {
		if(lw.size() <= 2 || move_ends_with(lw, "ie")) {
			return lw;
		}
		return lw.substr(0, lw.size() - 1) + "i";
	}
	return lw;
}

constexpr std::array<std::string_view, 7> kMoveEngNotMen = {
    "human", "shaman", "talisman", "ottoman", "roman", "german", "norman",
};

std::string move_english_plural_simple(const std::string& lw) {
	if(lw == "sheep" || lw == "fish" || lw == "deer" || lw == "species" || lw == "series") {
		return lw;
	}
	if(lw == "man") {
		return "men";
	}
	if(lw == "woman") {
		return "women";
	}
	if(lw == "child") {
		return "children";
	}
	if(lw == "elf") {
		return "elves";
	}
	if(lw == "wolf" || (lw.size() > 4 && move_ends_with(lw, "wolf"))) {
		return lw.substr(0, lw.size() - 4) + "wolves";
	}
	if(lw == "dwarf") {
		return "dwarves";
	}
	if(lw == "mouse") {
		return "mice";
	}
	if(lw == "thief") {
		return "thieves";
	}
	if(lw == "person") {
		return "people";
	}
	if(lw.size() > 5 && move_ends_with(lw, "woman")) {
		return lw.substr(0, lw.size() - 5) + "women";
	}
	if(lw.size() > 3 && move_ends_with(lw, "man") && !move_list_contains(kMoveEngNotMen, lw)) {
		return lw.substr(0, lw.size() - 3) + "men";
	}
	if(lw.size() < 2) {
		return lw.empty() ? lw : lw + "s";
	}
	const char last = lw.back();
	const char prev = lw[lw.size() - 2];
	if(last == 'y' && !move_is_vowel(prev)) {
		return lw.substr(0, lw.size() - 1) + "ies";
	}
	if(move_ends_with(lw, "ss") || move_ends_with(lw, "sh") || move_ends_with(lw, "ch") || last == 'x' ||
	   last == 'z' || last == 's') {
		return lw + "es";
	}
	return lw + "s";
}

/** Plurale inglese; nei nomi con trattino pluralizza la parte dopo l'ultimo '-'. */
std::string move_english_plural_word(std::string_view word) {
	const std::string lw = move_to_lower_ascii(std::string(word));
	const std::size_t dash = lw.rfind('-');
	if(dash != std::string::npos) {
		return lw.substr(0, dash + 1) + move_english_plural_simple(lw.substr(dash + 1));
	}
	return move_english_plural_simple(lw);
}

struct MoveSplitTail {
	std::string body;
	std::string tail;
};

/** Stacca dalla fine un eventuale " [quest]" (anche con codici colore dentro) e la punteggiatura . ! ? */
MoveSplitTail move_detach_trailing(const std::string& core) {
	const MoveVisibleMap v = move_visible_map(core);
	const std::string& vis = v.text;
	const std::size_t end = vis.size();
	std::size_t tailStart = end;
	std::size_t e = end;
	while(e > 0 && move_is_space(vis[e - 1])) {
		--e;
	}
	if(e >= 7 && move_to_lower_ascii(vis.substr(e - 7, 7)) == "[quest]") {
		const std::size_t s = e - 7;
		std::size_t s2 = s;
		while(s2 > 0 && move_is_space(vis[s2 - 1])) {
			--s2;
		}
		if(s2 < s) {
			tailStart = s2;
			e = s2;
		}
	}
	std::size_t p = e;
	while(p > 0 && (vis[p - 1] == '.' || vis[p - 1] == '!' || vis[p - 1] == '?')) {
		--p;
	}
	if(p < e) {
		tailStart = p;
	}
	if(tailStart == end) {
		return {core, std::string()};
	}
	const std::size_t cut = move_raw_after_visible(v, tailStart);
	return {core.substr(0, cut), core.substr(cut)};
}

enum class MovePluralMode { English, AlreadyPlural, Italian, NoArticle };

struct MoveClassified {
	MovePluralMode mode;
	std::string rest;
	bool fem;
};

MoveClassified move_classify_article(const std::string& body) {
	const MoveVisibleMap v = move_visible_map(body);
	const std::string& vis = v.text;
	std::size_t lead = 0;
	while(lead < vis.size() && move_is_space(vis[lead])) {
		++lead;
	}
	const std::string_view tail = std::string_view(vis).substr(lead);
	const auto cutAfter = [&](std::size_t visibleLen) {
		std::string r = body.substr(move_raw_after_visible(v, lead + visibleLen));
		const MoveVisibleMap rv = move_visible_map(r);
		std::size_t s = 0;
		while(s < rv.text.size() && move_is_space(rv.text[s])) {
			++s;
		}
		if(s > 0) {
			r = r.substr(move_raw_after_visible(rv, s));
		}
		return r;
	};
	const auto matches = [&tail](std::string_view art) {
		return tail.size() > art.size() && move_to_lower_ascii(std::string(tail.substr(0, art.size()))) == art;
	};
	for(const std::string_view art : {std::string_view("the "), std::string_view("an "), std::string_view("a ")}) {
		if(matches(art)) {
			return {MovePluralMode::English, cutAfter(art.size()), false};
		}
	}
	for(const std::string_view art : {std::string_view("gli "), std::string_view("le "), std::string_view("i ")}) {
		if(matches(art)) {
			return {MovePluralMode::AlreadyPlural, cutAfter(art.size()), false};
		}
	}
	struct ItalianArticle {
		std::string_view art;
		bool fem;
	};
	constexpr std::array<ItalianArticle, 8> kItalianArticles = {{
	    {"uno ", false}, {"una ", true}, {"un'", true}, {"un ", false},
	    {"il ", false},  {"lo ", false}, {"la ", true}, {"l'", false},
	}};
	for(const ItalianArticle& a : kItalianArticles) {
		if(matches(a.art)) {
			return {MovePluralMode::Italian, cutAfter(a.art.size()), a.fem};
		}
	}
	return {MovePluralMode::NoArticle, body.substr(move_raw_after_visible(v, lead)), false};
}

/** Plurale del nome del mob (senza il numero davanti), codici colore ai bordi gia' tolti. */
std::string move_pluralize_core(const std::string& core) {
	const MoveSplitTail dt = move_detach_trailing(core);
	MoveClassified c = move_classify_article(dt.body);
	if(c.mode == MovePluralMode::AlreadyPlural) {
		return c.rest + dt.tail;
	}
	const std::vector<MoveRawPart> parts = move_raw_tokens(c.rest);
	std::vector<std::size_t> tokIdx;
	for(std::size_t i = 0; i < parts.size(); ++i) {
		if(!parts[i].space) {
			tokIdx.push_back(i);
		}
	}
	if(tokIdx.empty()) {
		return c.rest + dt.tail;
	}
	std::vector<std::string> words;
	for(const std::size_t i : tokIdx) {
		words.push_back(move_visible_map(parts[i].text).text);
	}
	const auto stripPunct = [](std::string w) {
		while(!w.empty() && (w.back() == '.' || w.back() == '!' || w.back() == '?')) {
			w.pop_back();
		}
		return w;
	};
	if(c.mode == MovePluralMode::NoArticle) {
		const std::string visRest = move_visible_map(c.rest).text;
		bool internalArticle = false;
		for(std::size_t j = 1; j < tokIdx.size(); ++j) {
			if(move_is_internal_article(parts[tokIdx[j]].text)) {
				internalArticle = true;
			}
		}
		const std::string first = move_to_lower_ascii(stripPunct(words[0]));
		if(visRest.find(',') != std::string::npos || internalArticle || move_list_contains(kMoveTitles, first) ||
		   first == "mad" || first == "baron" || !move_is_bare_common(first)) {
			return c.rest + dt.tail;
		}
	}
	/* testa: fino alla prima preposizione (esclusa) o alla prima parola con virgola (inclusa) */
	std::size_t stop = tokIdx.size();
	for(std::size_t j = 0; j < tokIdx.size(); ++j) {
		if(j > 0 && move_is_prep_token(parts[tokIdx[j]].text)) {
			stop = j;
			break;
		}
		/* in inglese la virgola separa aggettivi ("The giant, purple sand worm"):
		 * il nome da pluralizzare viene dopo, quindi non ferma la testa */
		if(c.mode != MovePluralMode::English && words[j].find(',') != std::string::npos) {
			stop = j + 1;
			break;
		}
	}
	if(stop == 0) {
		return c.rest + dt.tail;
	}
	if(c.mode == MovePluralMode::English && stop >= 2 && stop < tokIdx.size()) {
		const std::string lwPrev = move_to_lower_ascii(stripPunct(words[stop - 1]));
		if(lwPrev == "covered" || lwPrev == "dressed" || lwPrev == "clad" || lwPrev == "wrapped" || lwPrev == "armed") {
			--stop;
		}
	}
	if(c.mode == MovePluralMode::NoArticle) {
		const std::string first = move_to_lower_ascii(stripPunct(words[0]));
		if(!move_list_contains(kMoveBareEnglish, first) && first != "umber") {
			c.mode = MovePluralMode::Italian;
		}
		else {
			const std::string lwLast = move_to_lower_ascii(stripPunct(words[stop - 1]));
			const char lastCh = lwLast.empty() ? '\0' : lwLast.back();
			c.mode = (lastCh == 'o' || lastCh == 'a' || lastCh == 'e' || lastCh == 'i') ? MovePluralMode::Italian
			                                                                        : MovePluralMode::English;
		}
	}
	const std::size_t stopPart = tokIdx[stop - 1];
	std::string out;
	for(std::size_t pi = 0; pi < parts.size(); ++pi) {
		const MoveRawPart& part = parts[pi];
		if(part.space || pi > stopPart) {
			out += part.text;
			continue;
		}
		const std::size_t j = static_cast<std::size_t>(std::find(tokIdx.begin(), tokIdx.end(), pi) - tokIdx.begin());
		if(c.mode == MovePluralMode::English && j != stop - 1) {
			out += part.text;
			continue;
		}
		const MoveVisibleMap tv = move_visible_map(part.text);
		std::size_t kend = tv.text.size();
		while(kend > 0 && (tv.text[kend - 1] == '.' || tv.text[kend - 1] == '!' || tv.text[kend - 1] == '?' ||
		                   tv.text[kend - 1] == ',')) {
			--kend;
		}
		if(kend == 0) {
			out += part.text;
			continue;
		}
		const std::size_t cut = move_raw_after_visible(tv, kend);
		const std::string coreRaw = part.text.substr(0, cut);
		const std::string punctRaw = part.text.substr(cut);
		const std::string cv = tv.text.substr(0, kend);
		const std::string nv = c.mode == MovePluralMode::English ? move_english_plural_word(cv)
		                                                         : move_italian_plural_word(cv, c.fem);
		out += move_rebuild_token(coreRaw, nv) + punctRaw;
	}
	return out + dt.tail;
}

/** true se lo short_descr comincia con un articolo italiano ("una lucertola",
 *  "il goblin", "l'arconte"): il nome e' italiano anche se e' una parola sola. */
bool move_has_italian_article(const char* label) {
	if(label == nullptr) {
		return false;
	}
	static constexpr std::array<std::string_view, 11> kItalian{
	    "uno ", "una ", "un'", "un ", "il ", "lo ", "la ", "gli ", "le ", "i ", "l'",
	};
	const std::string_view lab(label);
	/* serve qualcosa dopo l'articolo */
	return std::any_of(kItalian.begin(), kItalian.end(), [lab](std::string_view art) {
		return lab.size() > art.size() && str_istarts_with(lab, art);
	});
}


/** Es. total=4, "un avventuriero perduto" -> "Quattro avventurieri perduti". */
std::string move_group_counted_label(struct char_data* ch, int total) {
	/* i codici colore ai bordi ("$c0008un pipistrello$c0007") vanno tolti prima
	 * di guardare articolo e plurale, poi riattaccati attorno al risultato */
	const MudColorEdges edges = split_mud_color_edges(move_actor_label(ch));
	const std::string core(edges.core);
	const std::string base = move_strip_leading_article(core.c_str());
	if(total <= 1) {
		return std::string(edges.prefix) + base + std::string(edges.suffix);
	}
	std::ostringstream os;
	std::string countPart;
	if(const char* const word = move_italian_count_word(total)) {
		countPart = word;
	}
	else {
		countPart = std::to_string(total);
	}
	if(!countPart.empty()) {
		countPart[0] = static_cast<char>(UPPER(countPart[0]));
	}
	if(IS_NPC(ch) && total >= 2) {
		const char* const color = (total >= 4) ? "$c0009" : "$c0011";
		countPart = std::string(color) + countPart + "$c0007";
	}
	os << countPart << ' ' << edges.prefix
	   << move_pluralize_core(core) << edges.suffix;
	return os.str();
}

/** NPC visibile: "Un hill giant" invece di "A hill giant" (usa UNUNA + short_descr senza articolo). */
std::string move_npc_subject_label(struct char_data* ch) {
	if(ch == nullptr) {
		return "?";
	}
	if(!IS_NPC(ch)) {
		return (ch->player.name != nullptr) ? ch->player.name : "?";
	}
	const MudColorEdges edges = split_mud_color_edges(move_actor_label(ch));
	const std::string core(edges.core);
	std::string out(edges.prefix);
	if(move_has_italian_article(core.c_str())) {
		/* articolo gia' giusto nello short_descr ("una lucertola"): non usare
		 * UNUNA, che dipende dal sesso del mob e darebbe "Un lucertola" */
		out += core;
	}
	else {
		std::ostringstream os;
		os << UNUNA(ch) << ' ' << move_strip_leading_article(core.c_str());
		out += os.str();
	}
	out += edges.suffix;
	capitalize_mud_text(out);
	return out;
}

std::string move_npc_pers_label(struct char_data* ch, struct char_data* observer) {
	if(ch == nullptr) {
		return "?";
	}
	if(observer != nullptr && !CAN_SEE(observer, ch)) {
		return "qualcuno";
	}
	if(!IS_NPC(ch)) {
		return (ch->player.name != nullptr) ? ch->player.name : "?";
	}
	return move_npc_subject_label(ch);
}

void move_capitalize_message(std::string& msg) {
	capitalize_mud_text(msg);
}

std::string move_format_departure(struct char_data* ch, int dir, int total) {
	const char* const dirTxt = dirsTo[dir];
	std::ostringstream os;

	if(total > 1) {
		const std::string groupLabel = move_group_counted_label(ch, total);
		if(IS_AFFECTED(ch, AFF_FLYING)) {
			os << groupLabel << " volano " << dirTxt << ".\r\n";
		}
		else {
			os << groupLabel << " vanno " << dirTxt << ".\r\n";
		}
		return os.str();
	}

	const std::string actor = IS_NPC(ch) ? move_npc_subject_label(ch) : std::string(move_actor_label(ch));
	if(IS_NPC(ch)) {
		if(MOUNTED(ch)) {
			os << actor << " va " << dirTxt << ", cavalcando " << MOUNTED(ch)->player.short_descr
			   << "\r\n";
		}
		else if(IS_AFFECTED(ch, AFF_FLYING)) {
			os << actor << " vola " << dirTxt << ".\r\n";
		}
		else {
			os << actor << " va " << dirTxt << ".\r\n";
		}
	}
	else {
		if(MOUNTED(ch)) {
			os << actor << " va " << dirTxt << ", cavalcando " << MOUNTED(ch)->player.short_descr
			   << ".\r\n";
		}
		else if(IS_AFFECTED(ch, AFF_FLYING)) {
			os << actor << " vola " << dirTxt << ".\r\n";
		}
		else {
			os << actor << " va " << dirTxt << ".\r\n";
		}
	}
	return os.str();
}

std::string move_format_arrival(struct char_data* ch, int dir, int total, struct char_data* observer) {
	std::ostringstream os;
	if(dir < 6) {
		const char* const fromDir = dirsFrom[rev_dir[dir]];
		if(total == 1) {
			if(MOUNTED(ch)) {
				os << move_npc_pers_label(ch, observer) << " arriva " << fromDir << ", cavalcando "
				   << move_npc_pers_label(MOUNTED(ch), observer) << ".\r\n";
			}
			else if(IS_AFFECTED(ch, AFF_FLYING)) {
				os << move_npc_pers_label(ch, observer) << " arriva volando " << fromDir << ".\r\n";
			}
			else {
				os << move_npc_pers_label(ch, observer) << " arriva " << fromDir << ".\r\n";
			}
		}
		else {
			const std::string groupLabel =
			    IS_NPC(ch) ? move_group_counted_label(ch, total) : std::string(PERS(ch, observer));
			if(IS_AFFECTED(ch, AFF_FLYING)) {
				os << groupLabel << " arrivano volando " << fromDir << ".\r\n";
			}
			else {
				os << groupLabel << " arrivano " << fromDir << ".\r\n";
			}
		}
	}
	else {
		if(total == 1) {
			if(MOUNTED(ch)) {
				os << "Arriva " << move_npc_pers_label(ch, observer) << " cavalcando "
				   << move_npc_pers_label(MOUNTED(ch), observer) << ".\r\n";
			}
			else if(IS_AFFECTED(ch, AFF_FLYING)) {
				os << "Arriva " << move_npc_pers_label(ch, observer) << " volando.\r\n";
			}
			else {
				os << "Arriva " << move_npc_pers_label(ch, observer) << ".\r\n";
			}
		}
		else {
			const std::string groupLabel =
			    IS_NPC(ch) ? move_group_counted_label(ch, total) : std::string(PERS(ch, observer));
			if(IS_AFFECTED(ch, AFF_FLYING)) {
				os << "Arrivano " << groupLabel << " volando.\r\n";
			}
			else {
				os << "Arrivano " << groupLabel << ".\r\n";
			}
		}
	}
	return os.str();
}

void move_show_look_and_exits(struct char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	do_look(ch, "\0", 15);
	/* display 2: le uscite sono gia' nel pannello della stanza */
	if(IS_SET(ch->player.user_flags, SHOW_EXITS) && !vt_room_text_in_pane(ch)) {
		act("$c0015-----------------", FALSE, ch, nullptr, nullptr, TO_CHAR);
		do_exits(ch, "", 8);
		act("$c0015-----------------", FALSE, ch, nullptr, nullptr, TO_CHAR);
	}
}

bool move_observer_sees_departure(struct char_data* mover, struct char_data* observer) {
	return mover != nullptr && observer != nullptr && mover != observer && AWAKE(observer) &&
	       CAN_SEE(observer, mover) &&
	       (!IS_AFFECTED(mover, AFF_SNEAK) || IS_IMMORTAL(observer));
}

bool move_observer_sees_arrival(struct char_data* mover, struct char_data* observer) {
	return mover != nullptr && observer != nullptr && mover != observer && AWAKE(observer) &&
	       CAN_SEE(observer, mover) &&
	       (!IS_AFFECTED(mover, AFF_SNEAK) || IS_IMMORTAL(observer));
}

bool move_should_announce(struct char_data* mover) {
	return !IS_AFFECTED(mover, AFF_SILENCE) || number(0, 2);
}

/*
 * Raggruppamento dei mob che vagano da soli. Nel pulse dei mob
 * (TeleportPulseStuff) i mob identici (stesso nr e short_descr, come
 * AddToCharHeap) che partono dalla stessa stanza nella stessa direzione,
 * volando o no allo stesso modo, diventano una riga contata per ogni
 * osservatore: "Tre lamie vanno a sud." / "Due lamie arrivano da nord.".
 * Le righe restano in sospeso per descrittore e partono a fine pulse, o
 * prima di qualunque altro messaggio per lo stesso descrittore (vedi
 * write_to_output), cosi' l'ordine resta giusto ("arriva" prima di
 * "ti attacca"). Ogni riga e' gia' calcolata per quell'osservatore, quindi
 * chi non vede un mob non lo conta e non serve tenere puntatori ai mob.
 */
struct PendingMobMove {
	struct descriptor_data* desc;
	bool departure;
	int nr;
	std::string sdesc;
	int room;
	int dir;
	bool flying;
	bool ansi;
	int count;
	std::string msg;
};

int g_mob_move_batch_depth = 0;
std::vector<PendingMobMove> g_mob_move_pending;

void mob_move_batch_add(struct descriptor_data* desc, bool departure, struct char_data* mover,
						struct char_data* observer, int room, int dir) {
	const bool flying = IS_AFFECTED(mover, AFF_FLYING);
	for(PendingMobMove& p : g_mob_move_pending) {
		if(p.desc == desc && p.departure == departure && p.nr == mover->nr && p.room == room &&
				p.dir == dir && p.flying == flying && p.sdesc == mover->player.short_descr) {
			p.count += 1;
			p.msg = departure ? move_format_departure(mover, dir, p.count)
					: move_format_arrival(mover, dir, p.count, observer);
			move_capitalize_message(p.msg);
			return;
		}
	}
	PendingMobMove p{desc, departure, mover->nr, mover->player.short_descr, room, dir, flying,
					 IS_SET(observer->player.user_flags, USE_ANSI) != 0, 1, std::string()};
	p.msg = departure ? move_format_departure(mover, dir, 1)
			: move_format_arrival(mover, dir, 1, observer);
	move_capitalize_message(p.msg);
	g_mob_move_pending.push_back(std::move(p));
}

/** Mob da solo nel pulse dei mob: messaggi in sospeso invece che subito.
 *  false se il movimento va mostrato come prima (PG, cavalcature, ecc.). */
bool mob_move_batch_try(struct char_data* ch, int dir, int was_in) {
	if(g_mob_move_batch_depth <= 0 || ch == nullptr || ch->nMagicNumber != CHAR_VALID_MAGIC ||
			!IS_NPC(ch) || ch->desc != nullptr || ch->nr < 0 ||
			ch->player.short_descr == nullptr || MOUNTED(ch) || RIDDEN(ch) || dir < 0 || dir > 5) {
		return false;
	}
	struct room_data* const wasRoom = real_roomp(was_in);
	struct room_data* const hereRoom = real_roomp(ch->in_room);
	if(wasRoom == nullptr || hereRoom == nullptr) {
		return false;
	}
	for(struct char_data* observer = wasRoom->people; observer != nullptr;
		observer = observer->next_in_room) {
		if(observer->desc == nullptr || IsEditorState(observer->desc->connected) ||
				!move_observer_sees_departure(ch, observer) ||
				!move_should_announce(ch)) {
			continue;
		}
		mob_move_batch_add(observer->desc, true, ch, observer, was_in, dir);
	}
	for(struct char_data* observer = hereRoom->people; observer != nullptr;
		observer = observer->next_in_room) {
		if(observer->desc == nullptr || IsEditorState(observer->desc->connected) ||
				!move_observer_sees_arrival(ch, observer) ||
				!move_should_announce(ch)) {
			continue;
		}
		mob_move_batch_add(observer->desc, false, ch, observer, ch->in_room, dir);
	}
	return true;
}

void move_display_group_batch(struct char_data* heap[kMoveGroupHeapMax], int top, int totals[kMoveGroupHeapMax],
                              int dir, int was_in) {
	for(int i = 0; i < top; ++i) {
		if(heap[i] != nullptr) {
			DisplayGroupMove(heap[i], dir, was_in, totals[i]);
		}
	}
}

char door_gender_vowel(struct room_direction_data* exitp) {
	return (exitp != nullptr && IS_SET(exitp->exit_info, EX_MALE)) ? 'o' : 'a';
}

const char* door_art_indef(struct room_direction_data* exitp) {
	return (exitp != nullptr && IS_SET(exitp->exit_info, EX_MALE)) ? "un" : "una";
}

const char* door_art_def(struct room_direction_data* exitp) {
	return (exitp != nullptr && IS_SET(exitp->exit_info, EX_MALE)) ? "il" : "la";
}

const char* door_art_def_cap(struct room_direction_data* exitp) {
	return (exitp != nullptr && IS_SET(exitp->exit_info, EX_MALE)) ? "Il" : "La";
}

const char* door_fname_or(struct room_direction_data* exitp, const char* fallback) {
	if(exitp != nullptr && exitp->keyword != nullptr) {
		return fname(exitp->keyword);
	}
	return fallback;
}

bool door_type_matches_exit(const char* type, struct room_direction_data* exitp) {
	if(type == nullptr || exitp == nullptr || !IS_SET(exitp->exit_info, EX_ISDOOR)) {
		return false;
	}
	if(exitp->keyword != nullptr) {
		return isname(type, exitp->keyword) != 0;
	}
	return !IS_SET(exitp->exit_info, EX_SECRET) || std::string_view(type) == "secret";
}

struct DoorCmdNames {
	const char* thirdPerson = nullptr;
	const char* secondPerson = nullptr;
	const char* infinitive = nullptr;
};

DoorCmdNames door_cmd_names(int cmd) {
	switch(cmd) {
	case CMD_PULL:
		return {"tira", "tiri", "tirare"};
	case CMD_TWIST:
		return {"svita", "sviti", "svitare"};
	case CMD_TURN:
		return {"gira", "giri", "girare"};
	case CMD_LIFT:
		return {"solleva", "sollevi", "sollevare"};
	case CMD_PUSH:
		return {"spinge", "spingi", "spingere"};
	case CMD_DIG:
		return {"scava", "scavi", "scavare"};
	case CMD_SCYTHE:
		return {"taglia", "tagli", "tagliare"};
	default:
		return {};
	}
}

void door_open_other_side(struct char_data* ch, struct room_direction_data* exitp, int dir,
                          bool rawVariant) {
	if(ch == nullptr || exitp == nullptr) {
		return;
	}
	struct room_data* rp = nullptr;
	if(!exit_ok(exitp, &rp) || rp == nullptr) {
		return;
	}
	struct room_direction_data* const back = rp->dir_option[rev_dir[dir]];
	if(back == nullptr || back->to_room != ch->in_room) {
		return;
	}
	REMOVE_BIT(back->exit_info, EX_CLOSED);
	if(IS_SET(back->exit_info, EX_SECRET)) {
		send_to_room(rawVariant ? "Un passaggio e' stato aperto dall'altro lato.\n\r"
		                        : "Un passaggio segreto e' stato aperto dall'altro lato.\n\r",
		             exitp->to_room);
		return;
	}
	if(back->keyword != nullptr) {
		std::ostringstream os;
		os << door_art_def_cap(back) << ' ' << fname(back->keyword) << " e' apert"
		   << door_gender_vowel(back) << " dall'altro lato.\n\r";
		send_to_room(os.str().c_str(), exitp->to_room);
	}
	else {
		send_to_room("La porta e' aperta dall'altro lato.\n\r", exitp->to_room);
	}
}

void door_close_other_side(struct char_data* ch, struct room_direction_data* exitp, int door) {
	if(ch == nullptr || exitp == nullptr) {
		return;
	}
	struct room_data* rp = nullptr;
	if(!exit_ok(exitp, &rp) || rp == nullptr) {
		return;
	}
	struct room_direction_data* const back = rp->dir_option[rev_dir[door]];
	if(back == nullptr || back->to_room != ch->in_room) {
		return;
	}
	SET_BIT(back->exit_info, EX_CLOSED);
	if(back->keyword != nullptr && !IS_SET(back->exit_info, EX_SECRET)) {
		std::ostringstream os;
		os << door_art_def_cap(back) << ' ' << back->keyword << ' ' << dirsTo[rev_dir[door]]
		   << " si chiude silenziosamente.\n\r";
		send_to_room(os.str().c_str(), exitp->to_room);
	}
	else if(back->keyword == nullptr) {
		std::ostringstream os;
		os << "La porta " << dirsTo[rev_dir[door]] << " si chiude silenziosamente.\n\r";
		send_to_room(os.str().c_str(), exitp->to_room);
	}
}

bool char_has_item_extra_flag(struct char_data* ch, unsigned long flag) {
	if(ch == nullptr) {
		return false;
	}
	struct obj_data* const held = ch->equipment[HOLD];
	if(held != nullptr && IS_SET(held->obj_flags.extra_flags, flag)) {
		return true;
	}
	struct obj_data* const wielded = ch->equipment[WIELD];
	return wielded != nullptr && IS_SET(wielded->obj_flags.extra_flags, flag);
}

} // namespace

void begin_mob_move_batch() {
	++g_mob_move_batch_depth;
}

void end_mob_move_batch() {
	if(g_mob_move_batch_depth <= 0) {
		mudlog(LOG_SYSERR, "end_mob_move_batch senza begin_mob_move_batch");
		return;
	}
	if(g_mob_move_batch_depth != 1) {
		g_mob_move_batch_depth = g_mob_move_batch_depth - 1;
		return;
	}
	g_mob_move_batch_depth = 0;
	/* ogni flush toglie le righe del suo descrittore: si riparte dalla prima */
	while(!g_mob_move_pending.empty()) {
		mob_move_batch_flush(g_mob_move_pending.front().desc);
	}
}

bool mob_move_batch_has(const struct descriptor_data* d) {
	if(g_mob_move_pending.empty()) {
		return false;
	}
	for(const PendingMobMove& p : g_mob_move_pending) {
		if(p.desc == d) {
			return true;
		}
	}
	return false;
}

void mob_move_batch_flush(struct descriptor_data* d) {
	std::vector<PendingMobMove> mine;
	for(auto it = g_mob_move_pending.begin(); it != g_mob_move_pending.end();) {
		if(it->desc == d) {
			mine.push_back(std::move(*it));
			it = g_mob_move_pending.erase(it);
		}
		else {
			++it;
		}
	}
	/* tolte prima di scrivere: write_to_output non le ritrova (niente ricorsione) */
	for(const PendingMobMove& p : mine) {
		write_to_output(ParseAnsiColors(p.ansi, p.msg.c_str()), d);
	}
}

void mob_move_batch_drop(const struct descriptor_data* d) {
	g_mob_move_pending.erase(
		std::remove_if(g_mob_move_pending.begin(), g_mob_move_pending.end(),
					   [d](const PendingMobMove& p) {
						   return p.desc == d;
					   }),
		g_mob_move_pending.end());
}

void NotLegalMove(struct char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	send_to_char("Non puoi andare da quella parte...\n\r", ch);
}

int ValidMove(struct char_data* ch, int cmd) {
	struct room_direction_data* exitp;

	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in ValidMove (act.move.cpp)");
		return FALSE;
	}

	exitp = EXIT(ch, cmd);

	if(affected_by_spell(ch, SPELL_WEB)) {
		if(!saves_spell(ch, SAVING_PARA)) {
			send_to_char("Sei intrappolato in una ragnatela appiccicosa!\n\r",
						 ch);
			send_to_char("I tuoi sforzi non fanno altro che intrappolarti "
						 "maggiormente!\n\r", ch);
			WAIT_STATE(ch, PULSE_VIOLENCE*5); // web
			if(!IS_PC(ch))
				/* Deve essere azzerato. Quindi non va bene chiamare
				 * alter_move(ch,0);
				 * */
			{
				GET_MOVE(ch) = 0;
			}
			return (FALSE);
		}
		else {
			WAIT_STATE(ch, PULSE_VIOLENCE); // web
			GET_MOVE(ch) -= 50;
			alter_move(ch, 0);
			send_to_char(
				"Ti liberi facilmente dalla ragnatela appiccicosa!\n\r",
				ch);
		}
	}

	if(MOUNTED(ch)) {
		if(GET_POS(MOUNTED(ch)) < POSITION_FIGHTING) {
			send_to_char("La tua cavalcatura deve stare in piedi.\n\r", ch);
			return (FALSE);
		}
		if(ch->in_room != MOUNTED(ch)->in_room) {
			Dismount(ch, MOUNTED(ch), POSITION_STANDING);
		}
	}
#if 0
	if(RIDDEN(ch)) {
		if(ch->in_room != RIDDEN(ch)->in_room) {
			Dismount(RIDDEN(ch), ch, POSITION_STANDING);
		}
	}
#endif

	if(!exit_ok(exitp, nullptr)) {
		/* Se il numero di stanza in quella direzione e' 0 e c'e' una descrizione
		 * per l'uscita, allora mostra la descrizione.
		 * */
		if(exitp && exitp->to_room == 0 && exitp->general_description
				&& *exitp->general_description) {
			send_to_char(exitp->general_description, ch);
		}
		else {
			NotLegalMove(ch);
		}
		return (FALSE);
	}
	else if(IS_SET(exitp->exit_info, EX_CLOSED)) {
		if(exitp->keyword) {
			if(!IS_SET(exitp->exit_info, EX_SECRET)
					&& (std::string_view(fname(exitp->keyword)) != "secret")) {
				std::ostringstream closedMsg;
				closedMsg << "La " << fname(exitp->keyword) << " e' chius"
				          << (IS_SET(exitp->exit_info, EX_MALE) ? 'o' : 'a') << ".\n\r";
				send_to_char(closedMsg.str().c_str(), ch);
				return (FALSE);
			}
			else {
				NotLegalMove(ch);
				return (FALSE);
			}
		}
		else {
			NotLegalMove(ch);
			return (FALSE);
		}
	}
	else if(IS_SET(exitp->exit_info, EX_CLIMB) &&
			!IS_AFFECTED(ch, AFF_FLYING)) {
		send_to_char(
			"Mi spiace, ma puoi andare da quella parte solo volando od "
			"arrampicandoti!\n\r", ch);
		return FALSE;
	}
	else {
		struct room_data* const rp = real_roomp(exitp->to_room);
		if(rp == nullptr) {
			mudlog(LOG_SYSERR, "ValidMove: real_roomp null per stanza %d", exitp->to_room);
			NotLegalMove(ch);
			return FALSE;
		}
		if(IS_SET(rp->room_flags, TUNNEL)) {
			if(MobCountInRoom(rp->people) >= rp->moblim && !IS_IMMORTAL(ch)) {
				send_to_char("Mi spiace, ma non c'e' abbastanza spazio.\n\r",
							 ch);
				return (FALSE);
			}
		}
		if(IS_SET(rp->room_flags, PRIVATE)) {
			if(MobCountInRoom(rp->people) > 2 && !IS_IMMORTAL(ch)) {
				send_to_char("Mi spiace, ma il luogo e' privato.\n\r", ch);
				return (FALSE);
			}
		}
		if(IS_SET(rp->room_flags, INDOORS)) {
			if(MOUNTED(ch)) {
				send_to_char(
					"La tua cavalcatura si rifiuta di entrare in un luogo "
					"chiuso.\n\r", ch);
				return (FALSE);
			}
		}
		/* Added for Pkillers, they cannot enter peaceful rooms
		 Gaia 2001  */
		if(IS_AFFECTED2((IS_POLY(ch)) ? ch->desc->original : ch,
						AFF2_PKILLER) && // SALVO controllo se polato
				IS_SET(rp->room_flags, PEACEFUL)) {
			send_to_char(
				"Una forza arcana ti impedisce di andare in quella direzione. \n\r",
				ch);
			return (FALSE);
		}
		if(IS_SET(rp->room_flags, DEATH)) {
			if(MOUNTED(ch)) {
				send_to_char(
					"La tua cavalcatura si rifiuta di andare da quella "
					"parte.\n\r", ch);
				return (FALSE);
			}
		}
		return (TRUE);
	}
}

int RawMove(struct char_data* ch, int dir, int bCheckSpecial) {
	int need_movement, new_r;
	struct obj_data* obj;
	bool has_boat;
	struct room_data* from_here, *to_here;

	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in RawMove (act.move.cpp)");
		return FALSE;
	}

	SetStatus("RawMove started.", nullptr, ch);
	if(bCheckSpecial) {
		SetStatus("Calling special in RawMove");
		if(special(ch, dir + 1, ""))
			/* Check for special routines(North is 1)*/
		{
			SetStatus("return 1 in RawMove");

			return (FALSE);
		}
	}

	SetStatus("Calling ValidMove in RawMove");
	if(!ValidMove(ch, dir)) {
		SetStatus("return 2 in RawMove");
		return (FALSE);
	}

	SetStatus("Checking charmed in RawMove");

	if(IS_AFFECTED(ch, AFF_CHARM) && ch->master != nullptr &&
	   ch->in_room == ch->master->in_room) {
		act("$n scoppia a piangere.", FALSE, ch, nullptr, nullptr, TO_ROOM);
		act("Scoppi a piangere al pensiero di lasciare $N.", FALSE, ch, nullptr, ch->master,
		    TO_CHAR);

		SetStatus("return 3 in RawMove");

		return (FALSE);
	}

	SetStatus("Find rooms in RawMove");
	from_here = real_roomp(ch->in_room);
	if(from_here == nullptr) {
		mudlog(LOG_SYSERR, "RawMove: from_here null per %s", GET_NAME_DESC(ch));
		return FALSE;
	}
	struct room_direction_data* const dirExit = from_here->dir_option[dir];
	if(dirExit == nullptr) {
		mudlog(LOG_SYSERR, "RawMove: dir_option null dir=%d per %s", dir, GET_NAME_DESC(ch));
		return FALSE;
	}
	new_r = dirExit->to_room;
	to_here = real_roomp(new_r);

	if(to_here == nullptr) {
		SetStatus("Moving in room 0 in RawMove");
		char_from_room(ch);
		char_to_room(ch, 0);

		send_to_char(
		    "Il terreno si scioglie sotto i tuoi piedi come tu cadi nel "
		    "turbinante caos.\n\r",
		    ch);
		move_show_look_and_exits(ch);
		SetStatus("return 4 in RawMove");
		return TRUE;
	}

	if(IS_IMMORTAL(ch) && IS_SET(ch->specials.act, PLR_NOHASSLE) && (!MOUNTED(ch))) {
		SetStatus("Moving immortal in RawMove");
		char_from_room(ch);
		char_to_room(ch, new_r);
		move_show_look_and_exits(ch);
		SetStatus("return 5 in RawMove");
		return (TRUE);
	}

	/*
	 nail the unlucky with traps. It seems that traps
	 could sometimes crash the mud... I eliminate traps
	 effects for NPC'S Gaia 2001  */

	if(!MOUNTED(ch)) {
		SetStatus("CheckingForMovetrap in RawMove");
		/* Only PCs are affected by traps Gaia 2001
		 if (CheckForMoveTrap(ch, dir))  */

		if(!IS_NPC(ch) && CheckForMoveTrap(ch, dir)) {
			SetStatus("return 6 in RawMove");
			return (FALSE);
		}
	}
	else {
		SetStatus("CheckForMoveTrap while mounted in RawMove");

		/* Only PCs are affected by traps Gaia 2001
		 if (CheckForMoveTrap(MOUNTED(ch), dir))  */

		if(!IS_NPC(ch) && CheckForMoveTrap(MOUNTED(ch), dir)) {
			SetStatus("return 7 in RawMove");
			return (FALSE);
		}
	}

	SetStatus("Find need_movement in RawMove");
	if(IS_AFFECTED(ch, AFF_FLYING)) {
		need_movement = 1;
		if(IS_SET(to_here->room_flags, INDOORS)) {
			need_movement += 2;
		}
	}
	else if(IS_AFFECTED(ch, AFF_TRAVELLING) &&
			!IS_SET(from_here->room_flags, INDOORS)) {
		need_movement = 1;
	}
	else {
		need_movement = (movement_loss[from_here->sector_type]
						 + movement_loss[to_here->sector_type]) / 2;
	}


	/*
	 **   Movement in water_nowswim
	 */

	if((from_here->sector_type == SECT_WATER_NOSWIM)
			|| (to_here->sector_type == SECT_WATER_NOSWIM)) {

		if(!IS_AFFECTED(ch, AFF_FLYING)) {
			if(MOUNTED(ch)) {
				if(!IS_AFFECTED(MOUNTED(ch), AFF_WATERBREATH) &&
						!IS_AFFECTED(MOUNTED(ch), AFF_FLYING)) {
					send_to_char(
						"La tua cavalcatura ha bisogno di saper volare o "
						"nuotare per andare\n\rin quella direzione.\n\r",
						ch);
					SetStatus("return 8 in RawMove");
					return (FALSE);
				}
			}
			else {
				has_boat = FALSE;
				/* See if char is carrying a boat */
				for(obj = ch->carrying; obj; obj = obj->next_content)
					if(obj->obj_flags.type_flag == ITEM_BOAT) {
						has_boat = TRUE;
					}
				if(IS_IMMORTAL(ch) && IS_SET(ch->specials.act, PLR_NOHASSLE)) {
					has_boat = TRUE;
				}
				if(!has_boat && !IS_AFFECTED(ch, AFF_WATERBREATH)) {
					send_to_char(
						"Hai bisogno di una barca per andare in quella "
						"direzione.\n\r", ch);
					SetStatus("return 9 in RawMove");
					return (FALSE);
				}
				if(has_boat) {
					need_movement = 1;
				}
			}
		}

	}

	/*
	 * Movement in SECT_AIR
	 */
	if((from_here->sector_type == SECT_AIR)
			|| (to_here->sector_type == SECT_AIR)) {
		if(!IS_AFFECTED(ch, AFF_FLYING)) {
			if((!MOUNTED(ch) || !IS_AFFECTED(MOUNTED(ch), AFF_FLYING))) {
				send_to_char(
					"Hai bisogno di volare per andare da quella parte!\n\r",
					ch);
				SetStatus("return 10 in RawMove");
				return (FALSE);
			}
		}
	}

	/*
	 * Movement in SECT_UNDERWATER
	 */
	if(from_here->sector_type == SECT_UNDERWATER
			|| to_here->sector_type == SECT_UNDERWATER) {
		if(!IS_AFFECTED(ch, AFF_WATERBREATH)) {
			send_to_char("Dovresti avere le branchie per andare da quella "
						 "parte!\n\r", ch);
			SetStatus("return 11 in RawMove");
			return (FALSE);
		}

		if(MOUNTED(ch)) {
			if(!IS_AFFECTED(MOUNTED(ch), AFF_WATERBREATH)) {
				send_to_char(
					"La tua cavalcatura dovrebbe avere le branchie per "
					"andare da quella parte!\n\r", ch);
				SetStatus("return 12 in RawMove");
				return (FALSE);
			}
		}
	}

	if((from_here->sector_type == SECT_TREE)
			|| (to_here->sector_type == SECT_TREE)) {
		if(!IS_AFFECTED(ch, AFF_TREE_TRAVEL)) {
			send_to_char("Vuoi camminare attraverso agli alberi?\n\r", ch);
			SetStatus("return 13 in RawMove");
			return (FALSE);
		}
		if(MOUNTED(ch)) {
			if(!IS_AFFECTED(MOUNTED(ch), AFF_TREE_TRAVEL)) {
				send_to_char(
					"La tua cavalcatura non puo' camminare attraverso gli "
					"alberi!\n\r", ch);
				SetStatus("return 14 in RawMove");
				return (FALSE);
			}
		}
	}

	if(!MOUNTED(ch)) {
		if(GET_MOVE(ch) < need_movement) {
			act("Sei esaust$b.", FALSE, ch, nullptr, ch, TO_CHAR);
			SetStatus("return 15 in RawMove");
			return (FALSE);
		}
	}
	else if(GET_MOVE(MOUNTED(ch)) < need_movement) {
		send_to_char("La tua cavalcatura e' esausta.\n\r", ch);
		SetStatus("return 16 in RawMove");
		return (FALSE);
	}

	/* REQUIEM 2026: caccia a piedi — se il passo uscirebbe dalla zona della
	 * preda, il primo tentativo viene ignorato con un avviso (prima di spendere
	 * movimento); il successivo passa e char_to_room fara' fallire la quest. */
	if(QuestHuntWalkBlocked(ch, new_r)) {
		SetStatus("return quest-hunt leave-warn in RawMove");
		return (FALSE);
	}

	SetStatus("Loosing movement in RawMove");
	if(!IS_IMMORTAL(ch) || MOUNTED(ch)) {
		if(IS_NPC(ch)) {
			GET_MOVE(ch) -= 1;
			alter_move(ch, 0);
		}
		else {
			if(MOUNTED(ch)) {
				GET_MOVE(MOUNTED(ch)) -= need_movement;
				alter_move(ch, 0);
			}
			else {
				GET_MOVE(ch) -= need_movement;
				alter_move(ch, 0);
			}
		}
	}

	if(MOUNTED(ch)) {
		SetStatus("Moving while mounted in RawMove");
		char_from_room(ch);
		char_to_room(ch, new_r);
		char_from_room(MOUNTED(ch));
		char_to_room(MOUNTED(ch), new_r);
		if(IS_PC(ch)) {
			procarea_touch_instance_activity(new_r);
		}
	}
	else {
		SetStatus("Moving in RawMove");
		char_from_room(ch);
		char_to_room(ch, new_r);
		if(IS_PC(ch)) {
			procarea_touch_instance_activity(new_r);
		}
	}
	SetStatus("Looking in RawMove");
	move_show_look_and_exits(ch);

	if(IS_SET(to_here->room_flags, DEATH) && !IS_IMMORTAL(ch)) {
		SetStatus("Death room in RawMove");
		if(MOUNTED(ch)) {
			NailThisSucker(MOUNTED(ch));
		}
		NailThisSucker(ch);

		SetStatus("return 17 in RawMove");
		return (FALSE);
	}

	/* Antro del Leviatano: la bolla d'aria scoppia a contatto con l'aria aperta.
	 * Se chi la porta entra in una stanza non-underwater, l'incantesimo si dissolve. */
	if(affected_by_spell(ch, SPELL_AIR_BUBBLE) && to_here->sector_type != SECT_UNDERWATER) {
		send_to_char("La tua bolla magica svanisce al contatto con l'aria aperta.\n\r", ch);
		act("La bolla d'aria attorno a $n svanisce al contatto con l'aria aperta.",
			TRUE, ch, nullptr, nullptr, TO_ROOM);
		affect_from_char(ch, SPELL_AIR_BUBBLE);
	}

	/* Ingresso/uscita zona per la caccia: ora gestiti centralmente in
	 * char_to_room (coprono tutti i trasferimenti, non solo la camminata). */

	/*
	 **  do something with track
	 */

	SetStatus("Checking for tracking in RawMove");
	if(IS_NPC(ch)) {
		if(ch->specials.hunting) {
			if(IS_SET(ch->specials.act, ACT_HUNTING) && ch->desc) {
				WAIT_STATE(ch, PULSE_VIOLENCE);
			} // NPC track
		}
	}
	else {
		if(ch->specials.hunting) {
			if(IS_SET(ch->specials.act, PLR_HUNTING)) {
				send_to_char("Stai cercando un traccia\n\r", ch);
				WAIT_STATE(ch, PULSE_VIOLENCE);
			}
		}
	}
	SetStatus("last return in RawMove");
	return (TRUE);

}
int MoveOne(struct char_data* ch, int dir, int bCheckSpecial) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in MoveOne (act.move.cpp)");
		return FALSE;
	}

	const int was_in = ch->in_room;
	if(!RawMove(ch, dir, bCheckSpecial)) {
		return FALSE;
	}
	/* mob che vaga da solo nel pulse dei mob: riga raggruppata a fine pulse */
	if(mob_move_batch_try(ch, dir, was_in)) {
		return TRUE;
	}
	DisplayOneMove(ch, dir, was_in);
	return TRUE;
}
void MoveGroup(struct char_data* ch, int dir) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in MoveGroup (act.move.cpp)");
		return;
	}

	const int was_in = ch->in_room;
	if(!RawMove(ch, dir, TRUE)) {
		SetStatus("return in MoveGroup");
		return;
	}

	struct char_data* heap[kMoveGroupHeapMax];
	int totals[kMoveGroupHeapMax];
	int top = 0;

	if(!AddToCharHeap(heap, &top, totals, ch)) {
		DisplayOneMove(ch, dir, was_in);
	}
	SetStatus("Checking followers in MoveGroup");

	for(struct follow_type* k = ch->followers; k != nullptr;) {
		struct follow_type* const next_dude = k->next;
		struct char_data* const follower = k->follower;
		k = next_dude;

		if(follower == nullptr) {
			continue;
		}
		if(was_in != follower->in_room || GET_POS(follower) < POSITION_STANDING) {
			continue;
		}

		act("Segui $N.", FALSE, follower, nullptr, ch, TO_CHAR);
		if(follower->followers != nullptr) {
			MoveGroup(follower, dir);
		}
		else if(RawMove(follower, dir, TRUE)) {
			if(!AddToCharHeap(heap, &top, totals, follower)) {
				DisplayOneMove(follower, dir, was_in);
			}
		}
	}

	move_display_group_batch(heap, top, totals, dir, was_in);
	SetStatus("return in MoveGroup");
}

void DisplayOneMove(struct char_data* ch, int dir, int was_in) {
	if(ch == nullptr) {
		return;
	}
	DisplayMove(ch, dir, was_in, 1);
}

void DisplayGroupMove(struct char_data* ch, int dir, int was_in, int total) {
	if(ch == nullptr) {
		return;
	}
	DisplayMove(ch, dir, was_in, total);
}

ACTION_FUNC(do_move) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_move (act.move.cpp)");
		return;
	}

	SetStatus("do_move started", GET_NAME_DESC(ch), ch);

	if(RIDDEN(ch)) {
		struct char_data* const mount = RIDDEN(ch);
		if(RideCheck(mount, 0)) {
			do_move(mount, arg, cmd);
			SetStatus("Returning from move 1", nullptr);
			return;
		}
		FallOffMount(mount, ch);
		Dismount(mount, ch, POSITION_SITTING);
	}

	const int dir = cmd - 1;

	if(ch->attackers > 1) {
		send_to_char("C'e' troppa gente intorno, non hai spazio per fuggire!\n\r", ch);
		SetStatus("Returning from move 2", nullptr);
		return;
	}

	if(ch->followers == nullptr) {
		MoveOne(ch, dir, TRUE);
	}
	else {
		MoveGroup(ch, dir);
	}
	SetStatus("Returning from move 3", nullptr);
}

/*
 * MoveOne and MoveGroup print messages.  Raw move sends success or failure.
 */

void DisplayMove(struct char_data* ch, int dir, int was_in, int total) {
	if(ch == nullptr || ch->nMagicNumber != CHAR_VALID_MAGIC) {
		return;
	}

	struct room_data* const wasRoom = real_roomp(was_in);
	struct room_data* const hereRoom = real_roomp(ch->in_room);
	if(wasRoom == nullptr || hereRoom == nullptr) {
		mudlog(LOG_SYSERR, "DisplayMove: stanza nulla was=%d here=%d", was_in, ch->in_room);
		return;
	}

	const std::string departureMsg = move_format_departure(ch, dir, total);
	for(struct char_data* observer = wasRoom->people; observer != nullptr;
	    observer = observer->next_in_room) {
		if(!move_observer_sees_departure(ch, observer) || !move_should_announce(ch)) {
			continue;
		}
		std::string msg = departureMsg;
		move_capitalize_message(msg);
		send_to_char(msg.c_str(), observer);
	}

	for(struct char_data* observer = hereRoom->people; observer != nullptr;
	    observer = observer->next_in_room) {
		if(!move_observer_sees_arrival(ch, observer) || !move_should_announce(ch)) {
			continue;
		}
		std::string msg = move_format_arrival(ch, dir, total, observer);
		move_capitalize_message(msg);
		send_to_char(msg.c_str(), observer);
	}
}

int AddToCharHeap(struct char_data* heap[kMoveGroupHeapMax], int* top, int totals[kMoveGroupHeapMax],
				  struct char_data* k) {
	if(top == nullptr || k == nullptr) {
		return FALSE;
	}
	if(*top >= kMoveGroupHeapMax) {
		mudlog(LOG_SYSERR, "AddToCharHeap: heap pieno (%d)", kMoveGroupHeapMax);
		return FALSE;
	}

	if(IS_NPC(k)) {
		for(int i = 0; i < *top; ++i) {
			struct char_data* const rep = heap[i];
			if(rep == nullptr || !IS_NPC(rep) || k->nr != rep->nr) {
				continue;
			}
			if(k->player.short_descr == nullptr || rep->player.short_descr == nullptr) {
				continue;
			}
			if(std::string_view(k->player.short_descr) == rep->player.short_descr) {
				totals[i] += 1;
				return TRUE;
			}
		}
	}

	heap[*top] = k;
	totals[*top] = 1;
	*top += 1;
	return TRUE;
}

int find_door(struct char_data* ch, char* type, char* dir) {
	if(ch == nullptr || type == nullptr || dir == nullptr) {
		return -1;
	}

	struct room_direction_data* exitp = nullptr;

	if(*dir != '\0') {
		const int door = search_block(dir, dirs, FALSE);
		if(door == -1) {
			std::ostringstream os;
			os << '\'' << dir << "' non e' una direzione.\n\r";
			send_to_char(os.str().c_str(), ch);
			return -1;
		}
		exitp = EXIT(ch, door);
		if(door_type_matches_exit(type, exitp)) {
			return door;
		}
		std::ostringstream os;
		os << "Non vedo " << type << ' ' << dirsTo[door] << ".\n\r";
		send_to_char(os.str().c_str(), ch);
		return -1;
	}

	const int doorByDir = search_block(type, dirs, FALSE);
	if(doorByDir != -1) {
		exitp = EXIT(ch, doorByDir);
		if(exitp != nullptr && IS_SET(exitp->exit_info, EX_ISDOOR) &&
		   !IS_SET(exitp->exit_info, EX_SECRET)) {
			return doorByDir;
		}
		std::ostringstream os;
		os << "Non vedi porte " << dirsTo[doorByDir] << ".\n\r";
		send_to_char(os.str().c_str(), ch);
		return -1;
	}

	for(int door = 0; door <= 5; door++) {
		exitp = EXIT(ch, door);
		if(door_type_matches_exit(type, exitp)) {
			return door;
		}
	}

	std::ostringstream os;
	os << "Non vedo " << type << " qui.\n\r";
	send_to_char(os.str().c_str(), ch);
	return -1;
}

/* remove all necessary bits and send messages */
void open_door(struct char_data* ch, int dir) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in open_door (act.move.cpp)");
		return;
	}

	struct room_data* const rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		mudlog(LOG_SYSERR, "open_door: rp null per %s", GET_NAME_DESC(ch));
		return;
	}

	struct room_direction_data* const exitp = rp->dir_option[dir];
	if(exitp == nullptr) {
		mudlog(LOG_SYSERR, "open_door: exit null dir=%d per %s", dir, GET_NAME_DESC(ch));
		return;
	}

	REMOVE_BIT(exitp->exit_info, EX_CLOSED);
	if(exitp->keyword != nullptr) {
		if(!IS_SET(exitp->exit_info, EX_SECRET)) {
			std::ostringstream os;
			os << "$n apre " << door_art_indef(exitp) << ' ' << fname(exitp->keyword) << '.';
			act(os.str().c_str(), FALSE, ch, nullptr, nullptr, TO_ROOM);
		}
		else {
			act("$n rivela un passaggio segreto!", FALSE, ch, nullptr, nullptr, TO_ROOM);
		}
	}
	else {
		act("$n apre la porta.", FALSE, ch, nullptr, nullptr, TO_ROOM);
	}

	door_open_other_side(ch, exitp, dir, false);
}

void raw_open_door(struct char_data* ch, int dir) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in raw_open_door (act.move.cpp)");
		return;
	}

	struct room_data* const rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		mudlog(LOG_SYSERR, "raw_open_door: rp null per %s", GET_NAME_DESC(ch));
		return;
	}

	struct room_direction_data* const exitp = rp->dir_option[dir];
	if(exitp == nullptr) {
		mudlog(LOG_SYSERR, "raw_open_door: exit null dir=%d per %s", dir, GET_NAME_DESC(ch));
		return;
	}

	REMOVE_BIT(exitp->exit_info, EX_CLOSED);
	door_open_other_side(ch, exitp, dir, true);
}

int canDig(struct char_data* ch) {
	return char_has_item_extra_flag(ch, ITEM_DIG) ? TRUE : FALSE;
}

int canScythe(struct char_data* ch) {
	return char_has_item_extra_flag(ch, ITEM_SCYTHE) ? TRUE : FALSE;
}

ACTION_FUNC(do_open_exit) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_open_exit (act.move.cpp)");
		return;
	}

	const DoorCmdNames names = door_cmd_names(cmd);
	if(names.infinitive == nullptr) {
		mudlog(LOG_ERROR, "Invalid cmd number (%d) in do_open_exit (act.move.cpp)", cmd);
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> type{};
	std::array<char, MAX_INPUT_LENGTH> dir{};
	argument_interpreter(arg, type.data(), dir.data());

	if(type[0] == '\0') {
		if(cmd == CMD_DIG) {
			do_miner(ch);
			return;
		}
		std::string prompt = std::string("Che cosa vuoi ") + names.infinitive + "?\r\n";
		move_capitalize_message(prompt);
		send_to_char(prompt.c_str(), ch);
		return;
	}

	const int door = find_door(ch, type.data(), dir.data());
	if(door < 0) {
		return;
	}

	struct room_direction_data* const exitp = EXIT(ch, door);
	if(exitp == nullptr) {
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_ISDOOR)) {
		send_to_char("Ho paura che questo sia impossibile.\n\r", ch);
		return;
	}
	if(exitp->open_cmd == -1 || cmd != exitp->open_cmd) {
		send_to_char("No-no! Fallo da qualche altra parte, per favore...\n\r", ch);
		return;
	}

	if(!IS_SET(exitp->exit_info, EX_CLOSED)) {
		if(cmd == CMD_DIG || cmd == CMD_SCYTHE) {
			switch(cmd) {
			case CMD_DIG:
				act("E' inutile scavare ancora.", FALSE, ch, nullptr, nullptr, TO_CHAR);
				break;
			case CMD_SCYTHE:
				act("Non c'e' piu' nulla da tagliare.", FALSE, ch, nullptr, nullptr, TO_CHAR);
				break;
			default:
				mudlog(LOG_ERROR, "Impossible error with cmd = %d in do_open_exit", cmd);
				break;
			}
			return;
		}

		SET_BIT(exitp->exit_info, EX_CLOSED);
		if(IS_SET(exitp->exit_info, EX_SECRET)) {
			std::ostringstream roomOs;
			roomOs << "$n chiude un passaggio segreto " << dirsTo[door] << '.';
			act(roomOs.str().c_str(), FALSE, ch, nullptr, nullptr, TO_ROOM);
		}
		else {
			std::ostringstream roomOs;
			roomOs << "$n " << names.thirdPerson << ' ' << door_art_def(exitp)
			       << " $F e chiude il passaggio " << dirsTo[door] << '.';
			act(roomOs.str().c_str(), FALSE, ch, nullptr, exitp->keyword, TO_ROOM);
		}
		std::ostringstream selfOs;
		selfOs << names.secondPerson << ' ' << door_art_def(exitp) << ' '
		       << door_fname_or(exitp, "passaggio") << " e chiudi il passaggio " << dirsTo[door]
		       << ".\r\n";
		std::string selfMsg = selfOs.str();
		move_capitalize_message(selfMsg);
		send_to_char(selfMsg.c_str(), ch);

		struct room_data* rp = nullptr;
		if(exit_ok(exitp, &rp) && rp != nullptr) {
			struct room_direction_data* const back = rp->dir_option[rev_dir[door]];
			if(back != nullptr && back->to_room == ch->in_room) {
				SET_BIT(back->exit_info, EX_CLOSED);
			}
		}
		return;
	}

	const bool canOperate = (cmd == CMD_DIG && (canDig(ch) || IS_SET(exitp->exit_info, EX_SECRET))) ||
	                        (cmd == CMD_SCYTHE && canScythe(ch)) ||
	                        (cmd != CMD_DIG && cmd != CMD_SCYTHE);
	if(!canOperate) {
		act("Forse usando l'attrezzo adatto...", FALSE, ch, nullptr, nullptr, TO_CHAR);
		if(!IS_SET(exitp->exit_info, EX_SECRET)) {
			std::ostringstream roomOs;
			roomOs << "$n prova a " << names.infinitive << ' ' << door_art_indef(exitp)
			       << " $F a mani nude.";
			act(roomOs.str().c_str(), FALSE, ch, nullptr, exitp->keyword, TO_ROOM);
		}
		return;
	}

	raw_open_door(ch, door);
	if(IS_SET(exitp->exit_info, EX_SECRET)) {
		std::ostringstream roomOs;
		roomOs << "$n apre un passaggio " << dirsTo[door] << '.';
		act(roomOs.str().c_str(), FALSE, ch, nullptr, nullptr, TO_ROOM);
	}
	else {
		std::ostringstream roomOs;
		roomOs << "$n " << names.thirdPerson << ' ' << door_art_def(exitp)
		       << " $F ed apre un passaggio " << dirsTo[door] << '.';
		act(roomOs.str().c_str(), FALSE, ch, nullptr, exitp->keyword, TO_ROOM);
	}
	std::ostringstream selfOs;
	selfOs << names.secondPerson << ' ' << door_art_def(exitp) << ' '
	       << door_fname_or(exitp, "passaggio") << " ed apri un passaggio " << dirsTo[door]
	       << ".\r\n";
	std::string selfMsg = selfOs.str();
	move_capitalize_message(selfMsg);
	send_to_char(selfMsg.c_str(), ch);
}

ACTION_FUNC(do_open) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_open (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> type{};
	std::array<char, MAX_INPUT_LENGTH> dir{};
	struct obj_data* obj = nullptr;
	struct char_data* victim = nullptr;
	struct room_direction_data* exitp = nullptr;

	argument_interpreter(arg, type.data(), dir.data());

	if(type[0] == '\0') {
		send_to_char("Cosa vuoi aprire?\n\r", ch);
		return;
	}

	if(generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM, ch, &victim, &obj)) {
		if(obj->obj_flags.type_flag != ITEM_CONTAINER) {
			send_to_char("Non e' un contenitore.\n\r", ch);
		}
		else if(!IS_SET(obj->obj_flags.value[1], CONT_CLOSED)) {
			send_to_char("Di nuovo?!?\n\r", ch);
		}
		else if(!IS_SET(obj->obj_flags.value[1], CONT_CLOSEABLE)) {
			send_to_char("Non puoi farlo.\n\r", ch);
		}
		else if(IS_SET(obj->obj_flags.value[1], CONT_LOCKED)) {
			send_to_char("Sembra chiuso a chiave.\n\r", ch);
		}
		else {
			REMOVE_BIT(obj->obj_flags.value[1], CONT_CLOSED);
			act("Apri $p.", FALSE, ch, obj, nullptr, TO_CHAR);
			act("$n apre $p.", FALSE, ch, obj, nullptr, TO_ROOM);
		}
		return;
	}

	const int door = find_door(ch, type.data(), dir.data());
	if(door < 0) {
		return;
	}

	exitp = EXIT(ch, door);
	if(exitp == nullptr) {
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_ISDOOR)) {
		send_to_char("Ho paura che questo sia impossibile.\n\r", ch);
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_CLOSED)) {
		std::ostringstream os;
		os << "E' gia' apert" << door_gender_vowel(exitp) << "!\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}
	if(IS_SET(exitp->exit_info, EX_LOCKED)) {
		std::ostringstream os;
		os << "Sembra chius" << door_gender_vowel(exitp) << " a chiave!\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}
	if(exitp->open_cmd == -1 || exitp->open_cmd == cmd) {
		open_door(ch, door);
		std::ostringstream os;
		os << "Apri " << door_art_indef(exitp) << ' ' << door_fname_or(exitp, "porta") << '.';
		send_to_char(os.str().c_str(), ch);
		return;
	}
	{
		const char cap = IS_SET(exitp->exit_info, EX_MALE) ? 'O' : 'A';
		std::ostringstream os;
		os << "Non puoi APRIRL" << cap << "!\n\r";
		send_to_char(os.str().c_str(), ch);
	}
}

ACTION_FUNC(do_close) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_close (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> type{};
	std::array<char, MAX_INPUT_LENGTH> dir{};
	struct obj_data* obj = nullptr;
	struct char_data* victim = nullptr;

	argument_interpreter(arg, type.data(), dir.data());

	if(type[0] == '\0') {
		send_to_char("Cosa vuoi chiudere?\n\r", ch);
		return;
	}

	if(generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM, ch, &victim, &obj)) {
		if(obj->obj_flags.type_flag != ITEM_CONTAINER) {
			send_to_char("Non e' un contenitore.\n\r", ch);
		}
		else if(IS_SET(obj->obj_flags.value[1], CONT_CLOSED)) {
			send_to_char("Di nuovo?!?!\n\r", ch);
		}
		else if(!IS_SET(obj->obj_flags.value[1], CONT_CLOSEABLE)) {
			send_to_char("Questo e' impossibile.\n\r", ch);
		}
		else {
			SET_BIT(obj->obj_flags.value[1], CONT_CLOSED);
			send_to_char("Ok.\n\r", ch);
			act("$n chiude $p.", FALSE, ch, obj, nullptr, TO_ROOM);
		}
		return;
	}

	const int door = find_door(ch, type.data(), dir.data());
	if(door < 0) {
		send_to_char("Non posso chiudere niente del genere.\n\r", ch);
		return;
	}

	struct room_direction_data* const exitp = EXIT(ch, door);
	if(exitp == nullptr) {
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_ISDOOR)) {
		send_to_char("Questo e' assurdo.\n\r", ch);
		return;
	}
	if(IS_SET(exitp->exit_info, EX_CLOSED)) {
		std::ostringstream os;
		os << "E' gia' chius" << door_gender_vowel(exitp) << "!\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}
	if(exitp->open_cmd != -1) {
		const char cap = IS_SET(exitp->exit_info, EX_MALE) ? 'O' : 'A';
		std::ostringstream os;
		os << "Non puoi CHIUDERL" << cap << "!\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}

	SET_BIT(exitp->exit_info, EX_CLOSED);
	if(exitp->keyword != nullptr) {
		if(!IS_SET(exitp->exit_info, EX_SECRET)) {
			std::ostringstream roomOs;
			roomOs << "$n chiude " << door_art_indef(exitp) << ' ' << fname(exitp->keyword)
			       << ' ' << dirsTo[door] << '.';
			act(roomOs.str().c_str(), FALSE, ch, nullptr, nullptr, TO_ROOM);
		}
		else {
			act("$n chiude un passaggio segreto.", FALSE, ch, nullptr, nullptr, TO_ROOM);
		}
	}
	else {
		std::ostringstream roomOs;
		roomOs << "$n chiude la porta " << dirsTo[door] << '.';
		act(roomOs.str().c_str(), FALSE, ch, nullptr, nullptr, TO_ROOM);
	}
	{
		std::ostringstream selfOs;
		selfOs << "Chiudi " << door_art_indef(exitp) << ' ' << door_fname_or(exitp, "porta") << '.';
		send_to_char(selfOs.str().c_str(), ch);
	}
	door_close_other_side(ch, exitp, door);
}

int has_key(struct char_data* ch, int key) {
	if(ch == nullptr) {
		return 0;
	}
	for(struct obj_data* o = ch->carrying; o != nullptr; o = o->next_content) {
		if(o->item_number >= 0 && obj_index[o->item_number].iVNum == key) {
			return 1;
		}
	}
	if(ch->equipment[HOLD] != nullptr && ch->equipment[HOLD]->item_number >= 0 &&
	   obj_index[ch->equipment[HOLD]->item_number].iVNum == key) {
		return 1;
	}
	return 0;
}

void raw_unlock_door(struct char_data* ch, struct room_direction_data* exitp, int door) {
	if(ch == nullptr || exitp == nullptr) {
		return;
	}
	REMOVE_BIT(exitp->exit_info, EX_LOCKED);
	struct room_data* const rp = real_roomp(exitp->to_room);
	if(rp == nullptr) {
		mudlog(LOG_ERROR, "Inconsistent door locks in rooms %ld->%ld", ch->in_room,
		       exitp->to_room);
		return;
	}
	struct room_direction_data* const back = rp->dir_option[rev_dir[door]];
	if(back != nullptr && back->to_room == ch->in_room) {
		REMOVE_BIT(back->exit_info, EX_LOCKED);
	}
	else {
		mudlog(LOG_ERROR, "Inconsistent door locks in rooms %ld->%ld", ch->in_room,
		       exitp->to_room);
	}
}

void raw_lock_door(struct char_data* ch, struct room_direction_data* exitp, int door) {
	if(ch == nullptr || exitp == nullptr) {
		return;
	}
	SET_BIT(exitp->exit_info, EX_LOCKED);
	struct room_data* const rp = real_roomp(exitp->to_room);
	if(rp == nullptr) {
		mudlog(LOG_ERROR, "Inconsistent door locks in rooms %ld->%ld", ch->in_room,
		       exitp->to_room);
		return;
	}
	struct room_direction_data* const back = rp->dir_option[rev_dir[door]];
	if(back != nullptr && back->to_room == ch->in_room) {
		SET_BIT(back->exit_info, EX_LOCKED);
	}
	else {
		mudlog(LOG_ERROR, "Inconsistent door locks in rooms %ld->%ld", ch->in_room,
		       exitp->to_room);
	}
}

ACTION_FUNC(do_lock) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_lock (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> type{};
	std::array<char, MAX_INPUT_LENGTH> dir{};
	struct room_direction_data* exitp = nullptr;
	struct obj_data* obj = nullptr;
	struct char_data* victim = nullptr;

	argument_interpreter(arg, type.data(), dir.data());

	if(type[0] == '\0') {
		send_to_char("Cosa vuoi chiudere a chiave?\n\r", ch);
		return;
	}

	if(generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM, ch, &victim, &obj)) {
		if(obj->obj_flags.type_flag != ITEM_CONTAINER) {
			send_to_char("Non e' un contenitore.\n\r", ch);
		}
		else if(!IS_SET(obj->obj_flags.value[1], CONT_CLOSED)) {
			std::ostringstream os;
			os << "Devi prima chiudere " << obj->short_description << "!\n\r";
			send_to_char(os.str().c_str(), ch);
		}
		else if(obj->obj_flags.value[2] < 0) {
			send_to_char("Questa cosa non puo' essere chiusa a chiave.\n\r", ch);
		}
		else if(!has_key(ch, obj->obj_flags.value[2])) {
			send_to_char("Sembra che tu non abbia la chiave giusta.\n\r", ch);
		}
		else if(IS_SET(obj->obj_flags.value[1], CONT_LOCKED)) {
			send_to_char("Ancora? Quante mandate di chiave vuoi dare?!?\n\r", ch);
		}
		else {
			SET_BIT(obj->obj_flags.value[1], CONT_LOCKED);
			send_to_char("*Cluck*\n\r", ch);
			act("$n chiude a chiave $p.", FALSE, ch, obj, nullptr, TO_ROOM);
		}
		return;
	}

	const int door = find_door(ch, type.data(), dir.data());
	if(door < 0) {
		return;
	}

	exitp = EXIT(ch, door);
	if(exitp == nullptr) {
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_ISDOOR)) {
		send_to_char("Questo e' assurdo.\n\r", ch);
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_CLOSED)) {
		std::ostringstream os;
		os << "Prima devi chiudere " << door_art_def(exitp) << ' ';
		if(exitp->keyword != nullptr) {
			os << exitp->keyword;
		}
		os << ".\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}
	if(exitp->key < 0) {
		send_to_char("Non sembra esserci nessuna toppa per la chiave.\n\r", ch);
		return;
	}
	if(!has_key(ch, exitp->key)) {
		send_to_char("Non hai la chiave giusta.\n\r", ch);
		return;
	}
	if(IS_SET(exitp->exit_info, EX_LOCKED)) {
		std::ostringstream os;
		os << (exitp->keyword != nullptr ? exitp->keyword : "La porta") << " e' gia' chius"
		   << door_gender_vowel(exitp) << " a chiave.\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}

	if(exitp->keyword != nullptr && std::string_view(fname(exitp->keyword)) != "secret") {
		std::ostringstream roomOs;
		roomOs << "$n chiude a chiave " << door_art_def(exitp) << " $F.";
		act(roomOs.str().c_str(), FALSE, ch, nullptr, exitp->keyword, TO_ROOM);
	}
	else {
		act("$n chiude a chiave la porta.", FALSE, ch, nullptr, nullptr, TO_ROOM);
	}
	send_to_char("*Click*\n\r", ch);
	raw_lock_door(ch, exitp, door);
}

ACTION_FUNC(do_unlock) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_unlock (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> type{};
	std::array<char, MAX_INPUT_LENGTH> dir{};
	struct room_direction_data* exitp = nullptr;
	struct obj_data* obj = nullptr;
	struct char_data* victim = nullptr;

	argument_interpreter(arg, type.data(), dir.data());

	if(type[0] == '\0') {
		send_to_char("Che cosa vuoi aprire?\n\r", ch);
		return;
	}

	if(generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM, ch, &victim, &obj)) {
		if(obj->obj_flags.type_flag != ITEM_CONTAINER) {
			send_to_char("Non e' un contenitore.\n\r", ch);
		}
		else if(obj->obj_flags.value[2] < 0) {
			send_to_char("Non ti sembra di trovare un buco per la chiave.\n\r", ch);
		}
		else if(!has_key(ch, obj->obj_flags.value[2])) {
			send_to_char("Non hai la chiave giusta.\n\r", ch);
		}
		else if(!IS_SET(obj->obj_flags.value[1], CONT_LOCKED)) {
			std::ostringstream os;
			os << "Per aprire " << obj->short_description << " non serve nessuna chiave.\n\r";
			send_to_char(os.str().c_str(), ch);
		}
		else {
			REMOVE_BIT(obj->obj_flags.value[1], CONT_LOCKED);
			send_to_char("*Click*\n\r", ch);
			act("$n apre $p.", FALSE, ch, obj, nullptr, TO_ROOM);
		}
		return;
	}

	const int door = find_door(ch, type.data(), dir.data());
	if(door < 0) {
		return;
	}

	exitp = EXIT(ch, door);
	if(exitp == nullptr) {
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_ISDOOR)) {
		send_to_char("Questo e' assurdo.\n\r", ch);
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_CLOSED)) {
		send_to_char("Ma se non e' nemmeno chiusa!\n\r", ch);
		return;
	}
	if(exitp->key < 0) {
		send_to_char("Non ti sembra di vedere buchi per la chiave.\n\r", ch);
		return;
	}
	if(!has_key(ch, exitp->key)) {
		send_to_char("Non hai la chiave giusta.\n\r", ch);
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_LOCKED)) {
		std::ostringstream os;
		os << (exitp->keyword != nullptr ? exitp->keyword : "La porta") << " non e' chius"
		   << door_gender_vowel(exitp) << " a chiave, dopotutto...\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}

	if(exitp->keyword != nullptr && std::string_view(fname(exitp->keyword)) != "secret") {
		std::ostringstream roomOs;
		roomOs << "$n apre " << door_art_def(exitp) << " $F.";
		act(roomOs.str().c_str(), FALSE, ch, nullptr, exitp->keyword, TO_ROOM);
	}
	else {
		act("$n sblocca la porta.", FALSE, ch, nullptr, nullptr, TO_ROOM);
	}
	send_to_char("*Click*\n\r", ch);
	raw_unlock_door(ch, exitp, door);
}

ACTION_FUNC(do_pick) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_pick (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> type{};
	std::array<char, MAX_INPUT_LENGTH> dir{};
	struct room_direction_data* exitp = nullptr;
	struct obj_data* obj = nullptr;
	struct char_data* victim = nullptr;

	argument_interpreter(arg, type.data(), dir.data());

	const byte percent = number(1, 101);

	if(ch->skills == nullptr) {
		act("Non sei riuscit$b a forzare la serratura.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		return;
	}

	if(!HasClass(ch, CLASS_THIEF) && !HasClass(ch, CLASS_MONK)) {
		std::ostringstream os;
		os << "Non sei un" << (GET_SEX(ch) == SEX_FEMALE ? "a" : "") << " ladr"
		   << (GET_SEX(ch) == SEX_FEMALE ? "a" : "o") << "!\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}

	if(percent > MIN(100, ch->skills[SKILL_PICK_LOCK].learned)) {
		act("Non sei riuscit$b a forzare la serratura.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		LearnFromMistake(ch, SKILL_PICK_LOCK, 0, 90);
		WAIT_STATE(ch, PULSE_VIOLENCE * 4);
		return;
	}

	if(type[0] == '\0') {
		send_to_char("Che cosa vuoi forzare?\n\r", ch);
		return;
	}

	if(generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM, ch, &victim, &obj)) {
		if(obj->obj_flags.type_flag != ITEM_CONTAINER) {
			send_to_char("Non e' un contenitore.\n\r", ch);
		}
		else if(!IS_SET(obj->obj_flags.value[1], CONT_CLOSED)) {
			send_to_char("Questo contenitore non e' chiuso!\n\r", ch);
		}
		else if(obj->obj_flags.value[2] < 0) {
			send_to_char("Non sembra esserci una serratura.\n\r", ch);
		}
		else if(!IS_SET(obj->obj_flags.value[1], CONT_LOCKED)) {
			std::ostringstream os;
			os << "Non serve a niente scassinare " << obj->short_description << "!\n\r";
			send_to_char(os.str().c_str(), ch);
		}
		else if(IS_SET(obj->obj_flags.value[1], CONT_PICKPROOF)) {
			send_to_char("Non mi pare che tu possa forzare QUESTA serratura.\n\r", ch);
		}
		else {
			REMOVE_BIT(obj->obj_flags.value[1], CONT_LOCKED);
			send_to_char("*Click*\n\r", ch);
			act("$n ha ragione di $p.", FALSE, ch, obj, nullptr, TO_ROOM);
		}
		return;
	}

	const int door = find_door(ch, type.data(), dir.data());
	if(door < 0) {
		return;
	}

	exitp = EXIT(ch, door);
	if(exitp == nullptr) {
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_ISDOOR)) {
		send_to_char("Questo e' assurdo.\n\r", ch);
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_CLOSED)) {
		send_to_char("Hai appena realizzato che la porta e' aperta.\n\r", ch);
		return;
	}
	if(exitp->key < 0) {
		send_to_char("Non ci sono serrature da forzare.\n\r", ch);
		return;
	}
	if(!IS_SET(exitp->exit_info, EX_LOCKED)) {
		send_to_char("Oh... non e' chiusa a chiave.\n\r", ch);
		return;
	}
	if(IS_SET(exitp->exit_info, EX_PICKPROOF)) {
		send_to_char("Non mi pare che tu possa forzare QUESTA serratura.\n\r", ch);
		return;
	}

	if(exitp->keyword != nullptr) {
		std::ostringstream roomOs;
		roomOs << "$n forza abilmente la serratura di " << door_art_indef(exitp) << " $F.";
		act(roomOs.str().c_str(), FALSE, ch, nullptr, exitp->keyword, TO_ROOM);
	}
	else {
		act("$n forza la serratura.", TRUE, ch, nullptr, nullptr, TO_ROOM);
	}
	send_to_char("La serratura cede velocemente alla tua abilita'.\n\r", ch);
	raw_unlock_door(ch, exitp, door);
}

ACTION_FUNC(do_enter) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_enter (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> buf{};
	one_argument(arg, buf.data());

	if(buf[0] != '\0') {
		for(int door = 0; door <= 5; ++door) {
			struct room_direction_data* const exitp = EXIT(ch, door);
			if(exit_ok(exitp, nullptr) && exitp->keyword != nullptr &&
			   isname(buf.data(), exitp->keyword) != 0) {
				do_move(ch, "", ++door);
				return;
			}
		}
		std::ostringstream os;
		os << "Non vedo " << buf.data() << " qui.\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}

	if(IS_SET(real_roomp(ch->in_room)->room_flags, INDOORS)) {
		send_to_char("Sei gia' all'interno.\n\r", ch);
		return;
	}

	for(int door = 0; door <= 5; ++door) {
		struct room_data* rp = nullptr;
		struct room_direction_data* const exitp = EXIT(ch, door);
		if(exit_ok(exitp, &rp) && !IS_SET(exitp->exit_info, EX_CLOSED) &&
		   IS_SET(rp->room_flags, INDOORS)) {
			do_move(ch, "", ++door);
			return;
		}
	}
	send_to_char("Non c'e' nulla in cui entrare.\n\r", ch);
}

ACTION_FUNC(do_leave) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_leave (act.move.cpp)");
		return;
	}

	if(!IS_SET(RM_FLAGS(ch->in_room), INDOORS)) {
		send_to_char("Sei gia' all'aperto, dove vuoi andare?\n\r", ch);
		return;
	}

	for(int door = 0; door <= 5; ++door) {
		struct room_data* rp = nullptr;
		struct room_direction_data* const exitp = EXIT(ch, door);
		if(exit_ok(exitp, &rp) && !IS_SET(exitp->exit_info, EX_CLOSED) &&
		   !IS_SET(rp->room_flags, INDOORS)) {
			do_move(ch, "", ++door);
			return;
		}
	}
	send_to_char("Non vedo uscite verso l'esterno.\n\r", ch);
}

ACTION_FUNC(do_stand) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_stand (act.move.cpp)");
		return;
	}

	if(affected_by_spell(ch, SKILL_MEMORIZE)) {
		affect_from_char(ch, SKILL_MEMORIZE);
		SpellWearOff(SKILL_MEMORIZE, ch);
	}
	if(affected_by_spell(ch, SKILL_MEDITATE)) {
		affect_from_char(ch, SKILL_MEDITATE);
		SpellWearOff(SKILL_MEDITATE, ch);
	}

	switch(GET_POS(ch)) {
	case POSITION_STANDING:
		act("Sei gia' in piedi.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_SITTING:
		act("Ti alzi.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n si alza in piedi.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_STANDING;
		break;
	case POSITION_RESTING:
		act("Smetti di riposare e ti alzi.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n smette di riposare e si alza in piedi.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_STANDING;
		break;
	case POSITION_SLEEPING:
		act("Dovresti svegliarti, prima!", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_FIGHTING:
		act("Pensavi di poter combattere da sedut$b?", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_MOUNTED:
		send_to_char("Non mentre cavalchi!\n\r", ch);
		break;
	default:
		act("Smetti di fluttare e posi i piedi in terra.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n smette di fluttuare e posa i piedi in terra.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		break;
	}
}

ACTION_FUNC(do_sit) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_sit (act.move.cpp)");
		return;
	}

	switch(GET_POS(ch)) {
	case POSITION_STANDING:
		act("Ti siedi.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n si siede.", FALSE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_SITTING;
		break;
	case POSITION_SITTING:
		act("Sei gia' sedut$b.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_RESTING:
		act("Smetti di riposare e ti siedi.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n smette di riposare.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_SITTING;
		break;
	case POSITION_SLEEPING:
		act("Non credi che dovresti svegliarti, prima?", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_FIGHTING:
		act("Sederti mentre combatti ? Ma sei matt$b?", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_MOUNTED:
		send_to_char("Non mentre cavalchi!\n\r", ch);
		break;
	default:
		act("Smetti di fluttuare e ti siedi.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n smette di fluttuare e si siede.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_SITTING;
		break;
	}
}

ACTION_FUNC(do_rest) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_rest (act.move.cpp)");
		return;
	}

	switch(GET_POS(ch)) {
	case POSITION_STANDING:
		act("Ti fermi a riposare le stanche membra.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n si ferma a riposare.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_RESTING;
		break;
	case POSITION_SITTING:
		act("Ti fermi a riposare le stanche membra.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n si ferma a riposare.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_RESTING;
		break;
	case POSITION_RESTING:
		act("Stai gia' riposando.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_SLEEPING:
		act("Prima dovresti svegliarti.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_FIGHTING:
		act("Riposarti mentre combatti? Ma sei matt$b?", FALSE, ch, nullptr, nullptr, TO_CHAR);
		break;
	case POSITION_MOUNTED:
		send_to_char("Non mentre monti!\n\r", ch);
		break;
	default:
		act("Smetti di fluttuare e ti fermi a riposare le stanche membra.", FALSE, ch, nullptr, nullptr,
		    TO_CHAR);
		act("$n smette di fluttuare e si ferma a riposare.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_RESTING;
		break;
	}
}

ACTION_FUNC(do_sleep) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_sleep (act.move.cpp)");
		return;
	}

	switch(GET_POS(ch)) {
	case POSITION_STANDING:
	case POSITION_SITTING:
	case POSITION_RESTING:
		send_to_char("Ti metti a dormire.\n\r", ch);
		act("$n si sdraia e si addormenta.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_SLEEPING;
		break;
	case POSITION_SLEEPING:
		send_to_char("Stai gia' dormendo.\n\r", ch);
		break;
	case POSITION_FIGHTING:
		send_to_char("Pensi che dormire risolva i tuoi problemi?\n\r", ch);
		break;
	case POSITION_MOUNTED:
		send_to_char("Non mentre cavalchi!\n\r", ch);
		break;
	default:
		act("Smetti di fluttuare e ti addormenti.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		act("$n smette di fluttuare e si addormenta.", TRUE, ch, nullptr, nullptr, TO_ROOM);
		GET_POS(ch) = POSITION_SLEEPING;
		break;
	}
}

ACTION_FUNC(do_wake) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_wake (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> target{};
	one_argument(arg, target.data());

	if(target[0] != '\0') {
		if(GET_POS(ch) == POSITION_SLEEPING) {
			act("Non puoi svegliare la gente se tu stess$b stai dormendo!", FALSE, ch, nullptr, nullptr,
			    TO_CHAR);
			return;
		}

		struct char_data* const victim = get_char_room_vis(ch, target.data());
		if(victim == nullptr) {
			send_to_char("Non mi sembra che quella persona sia qui.\n\r", ch);
			return;
		}
		if(victim == ch) {
			act("Se vuoi svegliare te stess$b scrivi semplicemente 'wake'", FALSE, ch, nullptr, nullptr,
			    TO_CHAR);
			return;
		}

		if(GET_POS(victim) == POSITION_SLEEPING) {
			if(IS_AFFECTED(victim, AFF_SLEEP)) {
				act("Non puoi svegliare $N!", FALSE, ch, nullptr, victim, TO_CHAR);
			}
			else {
				act("Hai svegliato $N.", FALSE, ch, nullptr, victim, TO_CHAR);
				GET_POS(victim) = POSITION_SITTING;
				act("$n ti sveglia.", FALSE, ch, nullptr, victim, TO_VICT);
				act("$n ha svegliato $N.", TRUE, ch, nullptr, victim, TO_NOTVICT);
			}
			return;
		}
		if(GET_POS(victim) == POSITION_STUNNED) {
			act("$N e' svenut$B.", FALSE, ch, nullptr, victim, TO_CHAR);
			return;
		}
		if(GET_POS(victim) < POSITION_STUNNED) {
			act("$N e' ridott$B proprio male. Non sembra cosciente.", FALSE, ch, nullptr, victim, TO_CHAR);
			return;
		}
		act("$N e' gia' svegli$B.", FALSE, ch, nullptr, victim, TO_CHAR);
		return;
	}

	if(IS_AFFECTED(ch, AFF_SLEEP)) {
		send_to_char("Non riesci a svegliarti!\n\r", ch);
		return;
	}
	if(GET_POS(ch) > POSITION_SLEEPING) {
		act("Sei gia' svegli$b...", FALSE, ch, nullptr, nullptr, TO_CHAR);
		return;
	}
	act("Ti sei svegliat$b.", FALSE, ch, nullptr, nullptr, TO_CHAR);
	act("$n si e' svegliat$b.", TRUE, ch, nullptr, nullptr, TO_ROOM);
	GET_POS(ch) = POSITION_SITTING;
}

ACTION_FUNC(do_follow) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_follow (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> name{};
	only_argument(arg, name.data());

	if(name[0] == '\0') {
		send_to_char("Chi e' che vuoi seguire?\n\r", ch);
		return;
	}

	struct char_data* const leader = get_char_room_vis(ch, name.data());
	if(leader == nullptr) {
		send_to_char("Non vedo nessuno con quel nome qui!\n\r", ch);
		return;
	}

	if(IS_AFFECTED(ch, AFF_CHARM) && ch->master != nullptr) {
		act("Il tuo unico desiderio e' seguire $N!", FALSE, ch, nullptr, ch->master, TO_CHAR);
		return;
	}

	if(leader == ch) {
		if(ch->master == nullptr) {
			send_to_char("Non stai seguendo nessuno.\n\r", ch);
			return;
		}
		stop_follower(ch);
		return;
	}

	if(circle_follow(ch, leader)) {
		act("Mi spiace, ma quello segue quell'altro, quell'altro segue te...", FALSE, ch, nullptr, nullptr,
		    TO_CHAR);
		return;
	}
	if(ch->master != nullptr) {
		stop_follower(ch);
	}
	if(IS_AFFECTED(ch, AFF_GROUP)) {
		REMOVE_BIT(ch->specials.affected_by, AFF_GROUP);
	}
	add_follower(ch, leader);
}

ACTION_FUNC(do_run) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_run (act.move.cpp)");
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> buff{};
	only_argument(arg, buff.data());

	if(buff[0] == '\0') {
		send_to_char("In quale direzione vuoi correre?\n\r", ch);
		return;
	}

	const int keyno = search_block(buff.data(), exitKeywords, FALSE);
	if(keyno == -1) {
		act("Mi spiace ma quella non e' una direzione in cui correre.", FALSE, ch, nullptr, nullptr,
		    TO_CHAR);
		return;
	}

	if(GET_MOVE(ch) <= 20) {
		act("Sei troppo stanc$b per correre in questo momento.", FALSE, ch, nullptr, nullptr, TO_CHAR);
		return;
	}

	if(IS_AFFECTED(ch, AFF_CHARM) && ch->master != nullptr && ch->in_room == ch->master->in_room) {
		act("$n scoppia a piangere.", FALSE, ch, nullptr, nullptr, TO_ROOM);
		act("Scoppi a piangere al pensare di corrare via da $N.", FALSE, ch, nullptr, ch->master, TO_CHAR);
		return;
	}

	if(!CAN_GO(ch, keyno)) {
		send_to_char("Non ti pare il caso di correre in quella direzione.\n\r", ch);
		return;
	}
	if(!clearpath_move(ch, ch->in_room, keyno)) {
		send_to_char("Correre in quella direzione e' inutile.\n\r", ch);
		return;
	}

	struct room_direction_data* const exitdata = real_roomp(ch->in_room)->dir_option[keyno];
	if(exitdata == nullptr || exitdata->to_room == ch->in_room) {
		send_to_char("Correre in quella direzione e' inutile.\n\r", ch);
		return;
	}

	struct char_data* const pkCheck = IS_POLY(ch) ? ch->desc->original : ch;
	if(IS_AFFECTED2(pkCheck, AFF2_PKILLER) && IS_SET(EXIT(ch, keyno)->to_room, PEACEFUL)) {
		send_to_char("Una forza arcana ti impedisce di correre verso quella direzione.", ch);
		return;
	}

	send_to_char("Alzi i tacchi e corri piu' forte che puoi!\n\r", ch);
	act("Improvvisamente $n alza i tacchi e corre piu' veloce che puo'!", FALSE, ch, nullptr, nullptr,
	    TO_ROOM);

	int was_in = ch->in_room;
	while(CAN_GO(ch, keyno) && GET_MOVE(ch) > 20 && RawMove(ch, keyno, TRUE)) {
		DisplayOneMove(ch, keyno, was_in);
		GET_MOVE(ch) -= 1;
		was_in = ch->in_room;
	}
	alter_move(ch, 0);

	if(GET_MOVE(ch) > 25) {
		if(ch->nMagicNumber == CHAR_VALID_MAGIC) {
			act("$n rallenta fino a fermarsi, con il fiatone per la corsa.", FALSE, ch, nullptr, nullptr,
			    TO_ROOM);
		}
		send_to_char("Mi spiace, ma non riesci a correre ulteriormente.\n\r", ch);
	}
	else {
		if(ch->nMagicNumber == CHAR_VALID_MAGIC) {
			act("$n rallenta fino a fermarsi, esaust$b per la corsa.", FALSE, ch, nullptr, nullptr,
			    TO_ROOM);
		}
		act("Sei troppo esaust$b per correre ancora.", FALSE, ch, nullptr, nullptr, TO_CHAR);
	}
}
} // namespace Alarmud

