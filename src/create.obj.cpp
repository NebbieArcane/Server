/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/***************************  System  include ************************************/
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cstddef>
#include <limits>
#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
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
#include "create.obj.hpp"
#include "comm.hpp"
#include "interpreter.hpp"
#include "handler.hpp"
#include "modify.hpp"
#include "utility.hpp"
#include "vt100c.hpp"
#include "editor_term.hpp"
#include "specialproc_other.hpp" /* OtherSpecialProcEntry */
#include "procarea.hpp"
#include "db.hpp"
#include "object_instance.hpp"
#include "spell_parser.hpp"
#include "edit_pool.hpp"
#include "edit_listino.hpp"
#include "obj_value.hpp"
#include "vt_screen.hpp"

namespace Alarmud {

#define OBJ_MAIN_MENU         0
#define CHANGE_OBJ_NAME       1
#define CHANGE_OBJ_SHORT      2
#define CHANGE_OBJ_DESC       3
#define CHANGE_OBJ_TYPE       4
#define CHANGE_OBJ_WEAR       5
#define CHANGE_OBJ_FLAGS      6
#define CHANGE_OBJ_WEIGHT     7
#define CHANGE_OBJ_VALUE      8
#define CHANGE_OBJ_COST       9
#define CHANGE_OBJ_AFFECTS   10
#define CHANGE_OBJ_AFFECT1   11
#define CHANGE_OBJ_AFFECT2   12
#define CHANGE_OBJ_AFFECT3   13
#define CHANGE_OBJ_AFFECT4   14
#define CHANGE_AFFECT1_MOD   15
#define CHANGE_AFFECT2_MOD   16
#define CHANGE_AFFECT3_MOD   17
#define CHANGE_AFFECT4_MOD   18
#define CHANGE_OBJ_VALUES    19
#define CHANGE_OBJ_VALUE1    20
#define CHANGE_OBJ_VALUE2    21
#define CHANGE_OBJ_VALUE3    22
#define CHANGE_OBJ_VALUE4    23
#define OBJ_HIT_RETURN       24

#define CHANGE_OBJ_AFFECT5   25
#define CHANGE_AFFECT5_MOD   26
#define CHANGE_OBJ_TYPE2     27
#define CHANGE_OBJ_SPECIAL   28

#define ENTER_CHECK        1

namespace {

/* Dichiarazioni interne anticipate: usate da do_oedit/ObjEdit
 * e tra loro prima della definizione. */
/* invalid_count > 0: tra il menu e il prompt avvisa che la scelta non era
 * tra 1 e invalid_count (EditorBitMenuInvalid). */
void UpdateObjMenu(struct char_data* ch, int invalid_count = 0);
void ChangeObjSpecial(struct char_data* ch, const char* arg, int type);
void ChangeObjName(struct char_data* ch, const char* arg, int type);
void ChangeObjShort(struct char_data* ch, const char* arg, int type);
void ChangeObjDesc(struct char_data* ch, const char* arg, int type);
void ChangeObjType(struct char_data* ch, const char* arg, int type);
void ChangeObjWeight(struct char_data* ch, const char* arg, int type);
void ChangeObjCost(struct char_data* ch, const char* arg, int type);
void ObjHitReturn(struct char_data* ch, const char* arg, int type);
void ChangeObjPrice(struct char_data* ch, const char* arg, int type);
void ChangeObjAffects(struct char_data* ch, const char* arg, int type);
void ChangeObjAffect(struct char_data* ch, const char* arg, int type);
void ChangeAffectMod(struct char_data* ch, const char* arg, int type);
void ChangeObjValues(struct char_data* ch, const char* arg, int type);
void ChangeObjValue(struct char_data* ch, const char* arg, int type);
std::string ObjValuePrompt(const struct obj_data* obj, int value);

static const char* ObjApplyTypeName(int location, bool italian = false) {
	const char** names = italian ? apply_types_ita : apply_types;
	if(location >= APPLY_NONE && location < APPLY_SKIP &&
			names[location] != nullptr && names[location][0] != '\n') {
		return names[location];
	}
	return "UNKNOWN";
}

/** Bit mutuamente esclusivi: solo i livelli +1..+4 delle tabelle immunity. */
static unsigned long ObjApplyBitExclusive(int location) {
	if(location == APPLY_IMMUNE || location == APPLY_SUSC || location == APPLY_M_IMMUNE) {
		return EditorImmunityLevelMask();
	}
	return 0UL;
}

/** Modificatore leggibile: nomi dei bit per gli apply a bitmask, "nessuno" se 0. */
static std::string ObjApplyModText(int location, long mod, bool italian = false) {
	if(ApplyModifierBitNames(location, italian) != nullptr) {
		return (mod == 0) ? std::string("nessuno")
						  : FormatApplyModifierText(location, mod, italian);
	}
	return std::to_string(mod);
}

static std::string FormatObjAffectSummary(int location, int modifier,
										  bool italian = false) {
	if(location == APPLY_NONE && modifier == 0) {
		return "NONE";
	}
	if(ApplyModifierBitNames(location, italian) != nullptr) {
		return std::string(ObjApplyTypeName(location, italian)) + " " +
			   ObjApplyModText(location, modifier, italian);
	}
	if(modifier >= 0) {
		return std::string(ObjApplyTypeName(location, italian)) + " +" +
			   std::to_string(modifier);
	}
	return std::string(ObjApplyTypeName(location, italian)) + " " +
		   std::to_string(modifier);
}

static const char* kBitMenuNote =
	"Numero = attiva/disattiva il bit. Invio a vuoto = conferma.\n\r";
static const char* kBitMenuNoteExclusive =
	"Numero = attiva/disattiva il bit. Invio a vuoto = conferma.\n\r"
	"I livelli +1, +2, +3 e +4 si escludono a vicenda: attivarne uno disattiva gli altri.\n\r";

/** Mostra il menu a bit del modificatore dell'affect (nessun nuovo stato CON_*). */
static void ObjShowAffectBitMenu(struct char_data* ch, int affect, int location, int modifier) {
	const bool italian = wants_italian_labels(ch);
	const char** names = ApplyModifierBitNames(location, italian);
	if(names == nullptr) {
		return;
	}
	const std::string title = "Affect #" + std::to_string(affect) + " " +
							  ObjApplyTypeName(location, italian) + " - bit:";
	EditorShowBitMenu(ch, title.c_str(), static_cast<unsigned long>(static_cast<unsigned>(modifier)),
					  names,
					  ObjApplyBitExclusive(location) != 0UL ? kBitMenuNoteExclusive
															: kBitMenuNote);
}

static void ObjSendAffectBitPrompt(struct char_data* ch, int affect, int location) {
	const bool italian = wants_italian_labels(ch);
	const std::string prompt =
		"\n\rAffect #" + std::to_string(affect) + " " +
		ObjApplyTypeName(location, italian) +
		" - Numero per attivare/disattivare, invio per confermare: ";
	EditorPrompt(ch, prompt.c_str());
}

static void SendObjAffectSlotList(struct char_data* ch) {
	struct obj_data* obj = ch->specials.objedit;
	const bool italian = wants_italian_labels(ch);
	for(int i = 0; i < MAX_OBJ_AFFECT; i++) {
		const std::string line = " " + std::to_string(i + 1) + ") " +
			FormatObjAffectSummary(obj->affected[i].location,
								   obj->affected[i].modifier, italian) + "\n\r";
		send_to_char(line.c_str(), ch);
	}
}

/* ------------------------------------------------------------------------
 * Tabella dei value degli oggetti (oedit voce 11 "Object values").
 * Per ogni tipo di oggetto e per ognuno dei 4 value: etichetta breve, testo
 * di aiuto e tipo di input. Lista, decodifica, report, prompt e parsing
 * leggono tutti da qui (ObjValueSpecFor).
 * ------------------------------------------------------------------------ */
enum class ObjValueKind {
	Number, /* intero in [min, max] */
	Choice, /* scelta da una lista: names (numero = indice) oppure items */
	Bits,   /* menu a bit, nomi da ObjValueBitNames */
	Spell   /* spell esistente; -1 = nessuna se allow_none; i numeri di skill diventano 1 */
};

/** Voce numerata di una lista di scelta con numeri espliciti. */
struct ObjValueItem {
	int number;
	const char* label;
};

struct ObjValueSpec {
	ObjValueKind kind;
	const char* label;               /* etichetta breve ("" = nessuna) */
	const char* help;                /* aiuto mostrato sopra il prompt, senza \n\r iniziali */
	int min;                         /* Number */
	int max;                         /* Number */
	const char* const* names;        /* Choice: tabella nomi terminata da "\n" */
	const ObjValueItem* items;       /* Choice: voci esplicite (alternativa a names) */
	int nitems;
	bool strict;                     /* Choice: accetta solo i valori della lista */
	bool allow_none;                 /* Spell: accetta -1 = nessuna spell */
};

constexpr int kObjValueIntMin = std::numeric_limits<int>::min();
constexpr int kObjValueIntMax = std::numeric_limits<int>::max();
constexpr const char* kObjValueUnusedHelp = "Value not used for this item type.";

constexpr ObjValueSpec VNum(const char* label, const char* help,
							int min = kObjValueIntMin, int max = kObjValueIntMax) {
	return {ObjValueKind::Number, label, help, min, max, nullptr, nullptr, 0, false, false};
}
constexpr ObjValueSpec VUnused(const char* help = kObjValueUnusedHelp) {
	return VNum("unused", help);
}
constexpr ObjValueSpec VSpell(const char* label, const char* help, bool allow_none = false) {
	return {ObjValueKind::Spell, label, help, allow_none ? -1 : 1, kObjValueIntMax,
			nullptr, nullptr, 0, false, allow_none};
}
constexpr ObjValueSpec VBits(const char* label) {
	return {ObjValueKind::Bits, label, "", 0, 0, nullptr, nullptr, 0, false, false};
}
constexpr ObjValueSpec VNames(const char* label, const char* help,
							  const char* const* names) {
	return {ObjValueKind::Choice, label, help, 0, 0, names, nullptr, 0, true, false};
}
constexpr ObjValueSpec VItems(const char* label, const char* help,
							  const ObjValueItem* items, int n) {
	return {ObjValueKind::Choice, label, help, kObjValueIntMin, kObjValueIntMax,
			nullptr, items, n, false, false};
}

/* Tipo di attacco della trappola: codici del messaggio di danno (non una
 * tabella contigua), quindi si accetta anche un numero fuori elenco. */
const ObjValueItem kTrapAttackItems[] = {
	{10, "blasted"},  {26, "seared"},  {67, "corroded"}, {327, "frozen"},
	{331, "pounded"}, {332, "pierced"}, {333, "sliced"},  {-2, "teleport"},
	{-3, "sleep"},    {-4, "poison"},
};
constexpr int kTrapAttackCount =
	static_cast<int>(sizeof(kTrapAttackItems) / sizeof(kTrapAttackItems[0]));

struct ObjTypeValues {
	int type_flag;
	ObjValueSpec v[4];
};

const ObjTypeValues kObjValueRows[] = {
	{ITEM_LIGHT, {
		VNum("colour (not used)", "Value1 is the colour (not used by the code)."),
		VNum("type (not used)", "Value2 is the type (not used by the code)."),
		VNum("hours (-1 = infinite)",
			 "Value3 is the number of hours the light source will last.\n\r"
			 "-1 = infinite (no flame, works underwater), 0 = burned out."),
		VUnused()}},
	{ITEM_SCROLL, {
		VNum("level", "Value1 is the level of casting this scroll casts."),
		VSpell("spell 1", "Value2 is the first spell this scroll casts."),
		VSpell("spell 2", "Value3 is the second spell this scroll casts (-1 = none).", true),
		VSpell("spell 3", "Value4 is the third spell this scroll casts (-1 = none).", true)}},
	{ITEM_POTION, {
		VNum("level", "Value1 is the level of the spells this potion casts."),
		VSpell("spell 1", "Value2 is the first spell this potion casts."),
		VSpell("spell 2", "Value3 is the second spell this potion casts (-1 = none).", true),
		VSpell("spell 3", "Value4 is the third spell this potion casts (-1 = none).", true)}},
	{ITEM_WAND, {
		VNum("level", "Value1 is the level of casting this wand casts."),
		VNum("max charges",
			 "Value2 is the max number of charges (shop price scales with Value3/Value2)."),
		VNum("charges left", "Value3 is the number of charges the wand has left."),
		VSpell("spell", "Value4 is the spell the wand casts.")}},
	{ITEM_STAFF, {
		VNum("level", "Value1 is the level of casting this staff casts."),
		VNum("max charges",
			 "Value2 is the max number of charges (shop price scales with Value3/Value2)."),
		VNum("charges left", "Value3 is the number of charges the staff has left."),
		VSpell("spell", "Value4 is the spell the staff casts.")}},
	{ITEM_WEAPON, {
		VNum("reserved", "Value1 is reserved for now."),
		VNum("dice count", "Value2 is the number of times the damage dice is rolled."),
		VNum("dice sides", "Value3 is the number of sides the damage dice has."),
		VNames("damage type", "Value4 is the type of weapon damage.", aszWeaponType)}},
	{ITEM_FIREWEAPON, {
		VNum("strength required", "Value1 is the strength required to draw."),
		VNum("max range (not used)",
			 "Value2 is the max range [in rooms] (not used by the code:\n\r"
			 "range comes from strength, plus Value3)."),
		VNum("bonus range", "Value3 is the bonus range [in rooms]."),
		VNum("missile type",
			 "Value4 is the type of missile (must match the Value4 of missile).")}},
	{ITEM_MISSILE, {
		VNum("break chance", "Value1 is the % chance that the missile will break.", 0, 100),
		VNum("dice count", "Value2 is the number of times the damage die is rolled."),
		VNum("dice sides", "Value3 is the number of sides on the damage die."),
		VNum("missile type",
			 "Value4 is the type of missile\n\r"
			 "(must match the Value4 of the fire weapon).")}},
	{ITEM_ARMOR, {
		VNum("AC apply", "Value1 is the Armor Class Apply."),
		VNum("full strength", "Value2 is the Full Strengh of the armor."),
		VUnused(),
		VUnused()}},
	{ITEM_TRAP, {
		VBits("trigger flags"),
		VItems("damage type", "Value2 is the attack type of the trap.",
			   kTrapAttackItems, kTrapAttackCount),
		VNum("level", "Value3 is the trap level (damage is 3 x level)."),
		VNum("charges", "Value4 are the number of trap charges left.")}},
	{ITEM_CONTAINER, {
		VNum("max weight",
			 "Value1 is the max weight (container + contents) that can fit."),
		VBits("lock flags"),
		VNum("key vnum (-1 = none)",
			 "Value3 is the vnum of the key that opens it (-1 = no key)."),
		VNum("corpse",
			 "Value4 determines whether the container is a corpse (1=yes, 0=no).", 0, 1)}},
	{ITEM_DRINKCON, {
		VNum("capacity", "Value1 is the amount of fluid the container can hold."),
		VNum("fluid left", "Value2 is the amount of fluid left."),
		VNames("liquid", "Value3 is the type of liquid in the container.", drinks),
		VBits("flags (1=poison 2=endless)")}},
	{ITEM_KEY, {
		VNum("keytype (not used)",
			 "Value1 is the keytype (not used by the code:\n\r"
			 "doors and containers check the key vnum)."),
		VUnused(), VUnused(), VUnused()}},
	{ITEM_FOOD, {
		VNum("fullness", "Value1 is how full you get from eating the food."),
		VUnused(), VUnused(),
		VNum("poisoned", "Value4 is whether the food is poisoned (1=yes, 0=no).", 0, 1)}},
	{ITEM_MONEY, {
		VNum("coins", "Value1 is the number of coins."),
		VUnused(), VUnused(), VUnused()}},
	{ITEM_AUDIO, {
		VNum("sound interval (pulses)",
			 "Value1 is how often the object plays its sound, in pulses\n\r"
			 "(4 pulses = 1 second, checked every 4 seconds, 1 in 3 chance).\n\r"
			 "0 = never. The sound is the action description."),
		VUnused(), VUnused(), VUnused()}},
	{ITEM_CLAN_SYMBOL, {
		VNum("prince toon_id",
			 "Value1 (V0) is the prince toon_id (MySQL toon.id) for the clan."),
		VUnused("Value not used for clan symbols (leave 0)."),
		VUnused("Value not used for clan symbols (leave 0)."),
		VUnused("Value not used for clan symbols (leave 0).")}},
};

/* Tipi senza value: stessa riga "unused" per tutti e quattro. */
const int kObjUnusedTypes[] = {
	ITEM_NONE, ITEM_TREASURE, ITEM_WORN, ITEM_OTHER, ITEM_TRASH, ITEM_NOTE,
	ITEM_PEN, ITEM_BOAT, ITEM_BOARD, ITEM_TREE, ITEM_ROCK, ITEM_M_GEM,
	ITEM_M_MINERAL, ITEM_BAR, ITEM_JEWEL,
};

/** Riga della tabella per (tipo, value 0..3). Tipo sconosciuto o idx fuori
 *  range: nessuna etichetta, "Value not used for this item type.". */
const ObjValueSpec& ObjValueSpecFor(int type_flag, int idx) {
	static const ObjValueSpec kUnused = VUnused();
	static const ObjValueSpec kUnknown = VNum("", kObjValueUnusedHelp);
	if(idx < 0 || idx > 3) {
		return kUnknown;
	}
	for(const ObjTypeValues& row : kObjValueRows) {
		if(row.type_flag == type_flag) {
			return row.v[idx];
		}
	}
	for(const int t : kObjUnusedTypes) {
		if(t == type_flag) {
			return kUnused;
		}
	}
	return kUnknown;
}

/** Nomi dei bit del value (nullptr se la riga non e' un menu a bit). */
const char** ObjValueBits(int type_flag, int idx) {
	if(ObjValueSpecFor(type_flag, idx).kind != ObjValueKind::Bits) {
		return nullptr;
	}
	return ObjValueBitNames(type_flag, idx);
}

/** text senza i codici colore "$cNNNN" (le colonne dei menu li contano). */
std::string ObjStripColourCodes(const char* text) {
	const std::string_view in = text != nullptr ? text : "";
	std::string out;
	out.reserve(in.size());
	for(std::size_t i = 0; i < in.size();) {
		if(in[i] == '$' && i + 6 <= in.size() && in[i + 1] == 'c' &&
				std::isdigit(static_cast<unsigned char>(in[i + 2])) &&
				std::isdigit(static_cast<unsigned char>(in[i + 3])) &&
				std::isdigit(static_cast<unsigned char>(in[i + 4])) &&
				std::isdigit(static_cast<unsigned char>(in[i + 5]))) {
			i += 6;
			continue;
		}
		out += in[i++];
	}
	return out;
}

/** Voci di una scelta, nell'ordine della tabella (names: numero = indice).
 *  labels tiene le etichette senza colori; items le referenzia: tenerli vivi
 *  insieme finche' il menu non e' stato mostrato. */
void ObjValueChoiceItems(const ObjValueSpec& spec, std::vector<std::string>& labels,
						 std::vector<EditorChoiceItem>& items) {
	std::vector<int> numbers;
	if(spec.names != nullptr) {
		const int n = EditorCountNames(spec.names);
		for(int i = 0; i < n; i++) {
			numbers.push_back(i);
			labels.push_back(ObjStripColourCodes(spec.names[i]));
		}
	}
	else if(spec.items != nullptr) {
		for(int i = 0; i < spec.nitems; i++) {
			numbers.push_back(spec.items[i].number);
			labels.push_back(ObjStripColourCodes(spec.items[i].label));
		}
	}
	items.reserve(numbers.size());
	for(std::size_t i = 0; i < numbers.size(); i++) {
		items.push_back(EditorChoiceItem{numbers[i], labels[i].c_str()});
	}
}

/** Intervallo accettato da una riga: numero, spell o scelta stretta. */
void ObjValueRange(const ObjValueSpec& spec, int* min, int* max) {
	if(spec.kind == ObjValueKind::Choice && spec.strict) {
		*min = 0;
		*max = std::max(0, EditorCountNames(spec.names) - 1);
		return;
	}
	*min = spec.min;
	*max = spec.max;
}

/** Numeri di skill (non di spell): sugli slot spell diventano 1. */
bool ObjValueIsSkillNumber(int n) {
	return (n >= 45 && n <= 52) || (n >= 120 && n <= 127) ||
		   (n >= 129 && n <= 163) || (n >= 180 && n <= 187);
}

/** Quanti nomi ci sono in spells[] (spell 1-based, come spell_display_name). */
int ObjValueSpellTableCount() {
	int count = 0;
	while(spells[count] != nullptr && spells[count][0] != '\n') {
		++count;
	}
	return count;
}

/** Nome visibile definito, non vuoto, non interno ("!...") e non UNDEFINED(N). */
bool ObjValueSpellHasName(int n) {
	const std::string name = spell_display_name(n);
	if(name.empty() || name[0] == '!') {
		return false;
	}
	return name.compare(0, 10, "UNDEFINED(") != 0;
}

/** Spell utilizzabile su un oggetto: nome definito e spell_pointer in spell_info. */
bool ObjValueIsExistingSpell(int n) {
	if(!ObjValueSpellHasName(n) || n <= 0 || n >= MAX_SPL_LIST) {
		return false;
	}
	return spell_info[n].spell_pointer != nullptr;
}

/** true se n e' accettabile per questo slot (prima del controllo skill -> 1). */
bool ObjValueSpellAllowed(int n, bool allow_none) {
	if(allow_none && n == -1) {
		return true;
	}
	if(ObjValueIsSkillNumber(n)) {
		return true;
	}
	return ObjValueIsExistingSpell(n);
}

constexpr int kObjSpellListMax = 32; /* 16 righe x 2 colonne, come lo schermo VT100 */

/** Voci il cui nome visibile inizia con prefix (case-insensitive).
 *  include_skills: anche i numeri di skill, per risolvere un nome come "sneak". */
void ObjValueCollectSpells(std::string_view prefix, bool include_skills,
						   std::vector<std::string>& labels,
						   std::vector<int>& numbers) {
	const std::string pref(prefix);
	const int count = ObjValueSpellTableCount();
	for(int i = 1; i <= count; i++) {
		const bool ok = include_skills
							? (ObjValueIsExistingSpell(i) || ObjValueIsSkillNumber(i))
							: ObjValueIsExistingSpell(i);
		if(!ok) {
			continue;
		}
		const std::string name_en = spell_display_name(i, false);
		const std::string name_it = spell_display_name(i, true);
		if(!pref.empty() &&
		   !is_abbrev(pref.c_str(), name_en.c_str()) &&
		   !is_abbrev(pref.c_str(), name_it.c_str())) {
			continue;
		}
		numbers.push_back(i);
		/* Editor: preferisci EN per matching stabile; display gestito dal caller. */
		labels.push_back(name_en);
	}
}

void ObjValueMakeSpellItems(const std::vector<std::string>& labels,
							const std::vector<int>& numbers,
							std::vector<EditorChoiceItem>& items) {
	items.reserve(numbers.size());
	for(std::size_t i = 0; i < numbers.size(); i++) {
		items.push_back(EditorChoiceItem{numbers[i], labels[i].c_str()});
	}
}

void ObjShowSpellMatches(struct char_data* ch, const char* title,
						 const std::vector<EditorChoiceItem>& items) {
	EditorShowChoiceMenuItems(ch, title, items.data(),
							  static_cast<int>(items.size()),
							  EditorChoiceLayout{2, 4, 20});
}

void ObjValueSpellUsage(struct char_data* ch, bool allow_none) {
	EditorSend(ch,
			   "Inserisci il numero o il nome della spell (inizio del nome, senza "
			   "distinzione tra maiuscole e minuscole).\n\r"
			   "? seguito da un prefisso elenca le spell che iniziano cosi' "
			   "(esempio: ?fire).\n\r");
	if(allow_none) {
		EditorSend(ch, "-1 = nessuna spell.\n\r");
	}
}

void ObjValueSpellInvalid(struct char_data* ch, const struct obj_data* obj, int value,
						  bool allow_none) {
	if(allow_none) {
		send_to_char("Valore non valido: inserisci il numero o il nome di una spell "
					 "esistente, oppure -1 per nessuna spell.\n\r",
					 ch);
	}
	else {
		send_to_char("Valore non valido: inserisci il numero o il nome di una spell "
					 "esistente.\n\r",
					 ch);
	}
	EditorPrompt(ch, ObjValuePrompt(obj, value).c_str());
}

void ObjValueSpellReprompt(struct char_data* ch, const struct obj_data* obj, int value) {
	EditorGoto(ch, 21, 1);
	EditorPrompt(ch, ObjValuePrompt(obj, value).c_str());
}

/** Parsing dell'input di uno slot Spell. true = valore scritto e stato cambiato. */
bool ObjParseSpellArg(struct char_data* ch, struct obj_data* obj, int value,
					  const ObjValueSpec& spec, const char* arg) {
	const std::string_view in = EditorTrimArg(arg);
	if(in.empty()) {
		return false; /* il chiamante torna al menu principale */
	}

	const bool allow_none = spec.allow_none;
	const std::string text(in);

	if(text[0] == '?') {
		const std::string_view rest = EditorTrimArg(text.c_str() + 1);
		if(rest.empty()) {
			ObjValueSpellUsage(ch, allow_none);
			EditorPrompt(ch, ObjValuePrompt(obj, value).c_str());
			return false;
		}
		std::vector<std::string> labels;
		std::vector<int> numbers;
		ObjValueCollectSpells(rest, false, labels, numbers);
		if(numbers.empty()) {
			EditorSend(ch, std::string("Nessuna spell inizia con \"") + std::string(rest) +
							   "\".\n\r");
			EditorPrompt(ch, ObjValuePrompt(obj, value).c_str());
			return false;
		}
		if(static_cast<int>(numbers.size()) > kObjSpellListMax) {
			EditorSend(ch,
					   "Troppe corrispondenze (" + std::to_string(numbers.size()) +
						   "). Affina il prefisso (esempio: ?fire).\n\r");
			EditorPrompt(ch, ObjValuePrompt(obj, value).c_str());
			return false;
		}
		std::vector<EditorChoiceItem> items;
		ObjValueMakeSpellItems(labels, numbers, items);
		const std::string title = std::string("\n\rSpell che iniziano con \"") +
								  std::string(rest) + "\":";
		ObjShowSpellMatches(ch, title.c_str(), items);
		ObjValueSpellReprompt(ch, obj, value);
		return false;
	}

	int update = 0;
	const EditorBitMenuParse as_number = EditorParseIntArg(text.c_str(), &update);
	if(as_number == EditorBitMenuParse::Valid) {
		if(!ObjValueSpellAllowed(update, allow_none)) {
			ObjValueSpellInvalid(ch, obj, value, allow_none);
			return false;
		}
		if(ObjValueIsSkillNumber(update)) {
			send_to_char("You must use a spell number, not a skill!\n\r"
						 "Setting modifier to 1 (armor spell).\n\r",
						 ch);
			obj->obj_flags.value[value] = 1;
			ch->specials.oedit = OBJ_HIT_RETURN;
			ObjHitReturn(ch, "", ENTER_CHECK);
			return true;
		}
		obj->obj_flags.value[value] = update;
		ch->specials.oedit = CHANGE_OBJ_VALUES;
		ChangeObjValues(ch, "", ENTER_CHECK);
		return true;
	}

	/* Nome o prefisso, case-insensitive (come is_abbrev / old_search_block). */
	std::vector<std::string> labels;
	std::vector<int> numbers;
	ObjValueCollectSpells(text, true, labels, numbers);
	int chosen = 0;
	int exact = 0;
	int nexact = 0;
	for(std::size_t i = 0; i < labels.size(); i++) {
		/* match esatto: stessa lunghezza e prefisso case-insensitive (is_abbrev). */
		if(text.size() == labels[i].size() &&
				is_abbrev(text.c_str(), labels[i].c_str())) {
			exact = numbers[i];
			++nexact;
		}
	}
	if(nexact == 1) {
		chosen = exact;
	}
	else if(numbers.size() == 1) {
		chosen = numbers[0];
	}
	else if(numbers.empty() || static_cast<int>(numbers.size()) > kObjSpellListMax) {
		if(numbers.size() > static_cast<std::size_t>(kObjSpellListMax)) {
			EditorSend(ch,
					   "Troppe corrispondenze (" + std::to_string(numbers.size()) +
						   "). Affina il nome o usa il numero.\n\r");
			EditorPrompt(ch, ObjValuePrompt(obj, value).c_str());
		}
		else {
			ObjValueSpellInvalid(ch, obj, value, allow_none);
		}
		return false;
	}
	else {
		std::vector<EditorChoiceItem> items;
		ObjValueMakeSpellItems(labels, numbers, items);
		ObjShowSpellMatches(ch, "\n\rPrefisso ambiguo, corrispondenze:", items);
		send_to_char("Prefisso ambiguo: indica un nome piu' preciso o il numero.\n\r", ch);
		ObjValueSpellReprompt(ch, obj, value);
		return false;
	}

	/* Un nome di spell valida si accetta anche se il numero cade in un
	 * intervallo "skill" storico; il blocco skill -> 1 resta sui numeri e
	 * sui nomi che sono solo skill (niente spell_pointer). */
	if(ObjValueIsExistingSpell(chosen)) {
		obj->obj_flags.value[value] = chosen;
		ch->specials.oedit = CHANGE_OBJ_VALUES;
		ChangeObjValues(ch, "", ENTER_CHECK);
		return true;
	}
	if(ObjValueIsSkillNumber(chosen)) {
		send_to_char("You must use a spell number, not a skill!\n\r"
					 "Setting modifier to 1 (armor spell).\n\r",
					 ch);
		obj->obj_flags.value[value] = 1;
		ch->specials.oedit = OBJ_HIT_RETURN;
		ObjHitReturn(ch, "", ENTER_CHECK);
		return true;
	}
	ObjValueSpellInvalid(ch, obj, value, allow_none);
	return false;
}

static const char* ObjValueLabel(int type_flag, int idx) {
	return ObjValueSpecFor(type_flag, idx).label;
}

static const char* ObjLookupTypeName(int type, const char* const* names) {
	if(names == nullptr || type < 0) {
		return nullptr;
	}
	for(int i = 0; names[i] != nullptr && names[i][0] != '\n'; i++) {
		if(i == type) {
			return names[i];
		}
	}
	return nullptr;
}

/** " (decodifica)" di un value (bit, scelta, spell); "" se non c'e'. */
static std::string FormatObjValueDecoded(int type_flag, int idx, int value,
										 bool italian = false) {
	const ObjValueSpec& spec = ObjValueSpecFor(type_flag, idx);
	switch(spec.kind) {
	case ObjValueKind::Bits:
		if(const char** bit_names = ObjValueBits(type_flag, idx)) {
			if(value != 0) {
				return " (" + FormatBitNamesFromMod(value, bit_names) + ")";
			}
		}
		return std::string();
	case ObjValueKind::Spell:
		/* Spell 1-based come in spell_info[]: stesso nome di identify. */
		if(spec.allow_none && value == -1) {
			return " (none)";
		}
		if(value >= 1) {
			return " (" + spell_display_name(value, italian) + ")";
		}
		return std::string();
	case ObjValueKind::Choice:
		if(spec.names != nullptr) {
			const char* name = ObjLookupTypeName(value, spec.names);
			if(name != nullptr && name[0] != '\0') {
				return std::string(" (") + name + ")";
			}
		}
		else {
			for(int i = 0; i < spec.nitems; i++) {
				if(spec.items[i].number == value) {
					return std::string(" (") + spec.items[i].label + ")";
				}
			}
		}
		return std::string();
	case ObjValueKind::Number:
		break;
	}
	return std::string();
}



/** Menu a bit per i value-flag (trap, lock, liquid). */
static void ObjShowValueBitMenu(struct char_data* ch, int type_flag, int idx) {
	const char** names = ObjValueBits(type_flag, idx);
	if(names == nullptr) {
		return;
	}
	const std::string title = "Object value #" + std::to_string(idx + 1) + " (" +
							  ObjValueLabel(type_flag, idx) + "):";
	EditorShowBitMenu(ch, title.c_str(),
					  static_cast<unsigned long>(
						  static_cast<unsigned>(ch->specials.objedit->obj_flags.value[idx])),
					  names, kBitMenuNote);
}

const char* obj_edit_menu = "    1) Name                    2) Short description\n\r"
							"    3) Description             4) Type\n\r"
							"    5) Wear positions          6) Extra flags\n\r"
							"    7) Weight                  8) Value\n\r"
							"    9) Rent cost              10) Extra affects\n\r"
							"   11) Object values          12) Special\n\r"
							"   $c000913) Modifiche vs prototipo e costo edit pool$c0007\n\r\n\r";

void ChangeObjFlags(struct char_data* ch, const char* arg, int type) {
	int update = 0;
	unsigned long check = 0;
	/* extra_bits (32) + extra_bits2 fino a VAULT (11) = 43 voci menu. */
	static constexpr int kExtraFlagMenuCount = 43;
	EditorBitMenuParse parsed = EditorBitMenuParse::Empty;

	if(type != ENTER_CHECK) {
		parsed = EditorParseBitMenuArg(arg, kExtraFlagMenuCount, &update);
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}
	}

	if(type != ENTER_CHECK && parsed == EditorBitMenuParse::Valid) {
		check = (update < 32) ? (1UL << update) : (1UL << (update - 32));
        if(update<32)
        {
            if(IS_SET(ch->specials.objedit->obj_flags.extra_flags, check)) {
                REMOVE_BIT(ch->specials.objedit->obj_flags.extra_flags, check);
            }
            else
            {
                SET_BIT(ch->specials.objedit->obj_flags.extra_flags, check);
            }
        }
        else
        {
                if(IS_SET(ch->specials.objedit->obj_flags.extra_flags2, check)) {
                    REMOVE_BIT(ch->specials.objedit->obj_flags.extra_flags2, check);
                }
                else
            {
				if(check == ITEM2_PERSONAL) {
					struct obj_data* o = ch->specials.objedit;
					const bool has_owner =
						(o->personal_owner[0] != '\0') ||
						!object_instance_extract_ed_owner(o->name).empty();
					if(!has_owner) {
						send_to_char(
							"PERSONAL richiede un proprietario. Usa: "
							"personalize <oggetto> <nome_pg>\n\r",
							ch);
					}
					else {
						SET_BIT(ch->specials.objedit->obj_flags.extra_flags2, check);
					}
				}
				else {
					SET_BIT(ch->specials.objedit->obj_flags.extra_flags2, check);
				}
            }
        }
	}

	{
		const EditorBitWord words[] = {
			{static_cast<unsigned long>(ch->specials.objedit->obj_flags.extra_flags), extra_bits, 32},
			{static_cast<unsigned long>(ch->specials.objedit->obj_flags.extra_flags2), extra_bits2,
			 kExtraFlagMenuCount - 32},
		};
		EditorShowBitMenuWords(ch, "Object Extra Flags:", words, 2, nullptr, true);
	}
	if(parsed == EditorBitMenuParse::Invalid) {
		EditorBitMenuInvalid(ch, kExtraFlagMenuCount);
	}
	EditorPrompt(ch, "Select the number to toggle, <C/R> to return to main menu.\n\r--> ");
}



void ChangeObjWear(struct char_data* ch, const char* arg, int type) {
	int update = 0;
	constexpr int kWearToggleCount = 20;
	EditorBitMenuParse parsed = EditorBitMenuParse::Empty;

	if(type != ENTER_CHECK) {
		parsed = EditorParseBitMenuArg(arg, kWearToggleCount, &update);
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}
		if(parsed == EditorBitMenuParse::Valid) {
			ch->specials.objedit->obj_flags.wear_flags = static_cast<unsigned int>(
				EditorToggleBit(ch->specials.objedit->obj_flags.wear_flags, 1UL << update));
		}
	}

	{
		const EditorBitWord words[] = {
			{static_cast<unsigned long>(ch->specials.objedit->obj_flags.wear_flags), wear_bits, kWearToggleCount},
		};
		EditorShowBitMenuWords(ch, "Object Wear Flags:", words, 1, nullptr, true);
	}
	if(parsed == EditorBitMenuParse::Invalid) {
		EditorBitMenuInvalid(ch, kWearToggleCount);
	}
	EditorPrompt(ch, "Select the number to toggle, <C/R> to return to main menu.\n\r--> ");
}


struct ObjPoolCostRow {
	EditPoolField field;
	const char* label;
};

constexpr ObjPoolCostRow kObjPoolCostRows[] = {
	{EditPoolField::Hp, "hp"},
	{EditPoolField::Mana, "mana"},
	{EditPoolField::Move, "move"},
	{EditPoolField::HpRegen, "hpregen"},
	{EditPoolField::ManaRegen, "manaregen"},
	{EditPoolField::MoveRegen, "moveregen"},
};

int ObjPoolUnits(const struct char_edit_pool_data& d, EditPoolField field) {
	switch(field) {
	case EditPoolField::Hp:
		return d.edit_hp;
	case EditPoolField::Mana:
		return d.edit_mana;
	case EditPoolField::Move:
		return d.edit_move;
	case EditPoolField::HpRegen:
		return d.edit_hp_regen;
	case EditPoolField::ManaRegen:
		return d.edit_mana_regen;
	case EditPoolField::MoveRegen:
		return d.edit_move_regen;
	case EditPoolField::Spellfail:
	case EditPoolField::DispelBonus:
		return 0;
	}
	return 0;
}

bool ObjStrDiffers(const char* a, const char* b) {
	return std::strcmp(a ? a : "", b ? b : "") != 0;
}

/**
 * Stato dell'oggetto all'ingresso in oedit (copia leggera, nessun obj_data
 * in object_list). obj serve solo per il confronto di puntatori: non viene
 * mai dereferenziato.
 */
struct ObjEditSnapshot {
	const struct obj_data* obj = nullptr;
	std::string name;
	std::string short_desc;
	std::string description;
	struct obj_flag_data flags {};
	struct obj_affected_type affected[MAX_OBJ_AFFECT] {};
};

/* Uno snapshot per immortale in oedit; tolto da oedit_snapshot_clear. */
std::unordered_map<const struct char_data*, ObjEditSnapshot> g_oedit_snapshots;

void ObjEditSnapshotTake(const struct char_data* ch, const struct obj_data* obj) {
	ObjEditSnapshot snap;
	snap.obj = obj;
	snap.name = obj->name ? obj->name : "";
	snap.short_desc = obj->short_description ? obj->short_description : "";
	snap.description = obj->description ? obj->description : "";
	snap.flags = obj->obj_flags;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		snap.affected[i] = obj->affected[i];
	}
	g_oedit_snapshots[ch] = std::move(snap);
}

std::map<int, long> ObjAffectsByLocation(const struct obj_affected_type* affs) {
	std::map<int, long> m;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		if(affs[i].location != APPLY_NONE) {
			m[affs[i].location] += affs[i].modifier;
		}
	}
	return m;
}

void ObjAppendBitDelta(std::string& out, unsigned long now, unsigned long before,
					   const char* names[], const char* label) {
	const unsigned long added = now & ~before;
	const unsigned long removed = before & ~now;
	if(added != 0) {
		out += std::string("  + ") + label + ": " + format_bit_names(added, names) +
			   " (aggiunto)\n\r";
	}
	if(removed != 0) {
		out += std::string("  - ") + label + ": " + format_bit_names(removed, names) +
			   " (rimosso)\n\r";
	}
}

/**
 * Peso, costi e value con le etichette del menu di oedit (7 Weight, 8 Value,
 * 9 Rent cost, 11 Object values numerati 1-4 come nel sottomenu, con la
 * decodifica di spell/arma/liquido). Usato da sessione e prototipo.
 */
void ObjAppendScalarDiff(std::string& out, const struct obj_flag_data& a,
						 const struct obj_flag_data& b) {
	if(a.weight != b.weight) {
		out += "  weight: " + std::to_string(a.weight) + " -> " + std::to_string(b.weight) +
			   "\n\r";
	}
	if(a.cost != b.cost) {
		out += "  value (cost): " + std::to_string(a.cost) + " -> " +
			   std::to_string(b.cost) + "\n\r";
	}
	if(a.cost_per_day != b.cost_per_day) {
		out += "  rent cost: " + std::to_string(a.cost_per_day) + " -> " +
			   std::to_string(b.cost_per_day) + "\n\r";
	}
	for(int i = 0; i < 4; ++i) {
		if(a.value[i] == b.value[i]) {
			continue;
		}
		const char* label = ObjValueLabel(b.type_flag, i);
		out += "  value " + std::to_string(i + 1);
		if(label[0] != '\0') {
			out += std::string(" (") + label + ")";
		}
		out += ": " + std::to_string(a.value[i]) +
			   FormatObjValueDecoded(a.type_flag, i, a.value[i]) + " -> " +
			   std::to_string(b.value[i]) +
			   FormatObjValueDecoded(b.type_flag, i, b.value[i]) + "\n\r";
	}
}

/**
 * Toglie dal testo di DescribeStructuralDiff (condiviso con stat) le righe
 * di peso/costi/value, che il report di oedit rifa' con ObjAppendScalarDiff.
 */
std::string ObjStripScalarLines(const std::string& changes) {
	static const char* const kPrefixes[] = {"  weight:", "  cost:", "  cost_per_day:",
											"  value["};
	std::string out;
	std::size_t pos = 0;
	while(pos < changes.size()) {
		std::size_t end = changes.find("\n\r", pos);
		end = (end == std::string::npos) ? changes.size() : end + 2;
		const std::string line = changes.substr(pos, end - pos);
		bool drop = false;
		for(const char* pre : kPrefixes) {
			if(line.compare(0, std::strlen(pre), pre) == 0) {
				drop = true;
				break;
			}
		}
		if(!drop) {
			out += line;
		}
		pos = end;
	}
	return out;
}

/** Righe "vecchio -> nuovo" tra lo snapshot e l'oggetto attuale (vuoto se uguali). */
std::string ObjEditSessionDiff(const ObjEditSnapshot& snap, const struct obj_data* obj) {
	std::string out;
	const struct obj_flag_data& a = snap.flags;
	const struct obj_flag_data& b = obj->obj_flags;

	if(ObjStrDiffers(snap.name.c_str(), obj->name)) {
		out += "  name: " + snap.name + " -> " + (obj->name ? obj->name : "") + "\n\r";
	}
	if(ObjStrDiffers(snap.short_desc.c_str(), obj->short_description)) {
		out += "  short: " + snap.short_desc + " -> " +
			   (obj->short_description ? obj->short_description : "") + "\n\r";
	}
	if(ObjStrDiffers(snap.description.c_str(), obj->description)) {
		out += "  description cambiata\n\r";
	}
	if(a.type_flag != b.type_flag) {
		out += "  type: " + format_type_name(a.type_flag, item_types) + " -> " +
			   format_type_name(b.type_flag, item_types) + "\n\r";
	}
	ObjAppendBitDelta(out, b.wear_flags, a.wear_flags, wear_bits, "wear");
	ObjAppendBitDelta(out, b.extra_flags, a.extra_flags, extra_bits, "extra");
	/* ITEM2_EDIT lo mette oedit stesso all'ingresso: non e' una modifica. */
	ObjAppendBitDelta(out, b.extra_flags2 & ~static_cast<unsigned>(ITEM2_EDIT),
					  a.extra_flags2 & ~static_cast<unsigned>(ITEM2_EDIT),
					  extra_bits2, "extra2");
	ObjAppendBitDelta(out, b.bitvector, a.bitvector, affected_bits, "affect bits");
	ObjAppendScalarDiff(out, a, b);

	/* Affect per location (non per slot: togliendone uno gli altri scalano). */
	const std::map<int, long> before = ObjAffectsByLocation(snap.affected);
	const std::map<int, long> now = ObjAffectsByLocation(obj->affected);
	for(const auto& [loc, mod] : now) {
		const auto it = before.find(loc);
		if(it == before.end()) {
			out += std::string("  + ") + ObjApplyTypeName(loc) + " by " +
				   ObjApplyModText(loc, mod) + " (aggiunto)\n\r";
		}
		else if(it->second != mod) {
			out += std::string("  ") + ObjApplyTypeName(loc) + " " +
				   ObjApplyModText(loc, it->second) + " -> " + ObjApplyModText(loc, mod) +
				   "\n\r";
		}
	}
	for(const auto& [loc, mod] : before) {
		if(now.find(loc) == now.end()) {
			out += std::string("  - ") + ObjApplyTypeName(loc) + " by " +
				   ObjApplyModText(loc, mod) + " (rimosso)\n\r";
		}
	}
	return out;
}

/**
 * Riga "Listino oggetto (come stat)" (xp listino e, solo se presenti, costi
 * derent/affitto) piu' la riga "Listino: N MegaXP oppure M rune" del
 * pagamento alternativo, con il dettaglio per APPLY quando sono piu' di uno.
 * Le rune derent sono il costo d'affitto (cost_per_day), non le rune del listino.
 */
void ObjAppendListinoLine(std::string& out, const ObjEditAnalysis& analysis) {
	const ExpValue& diff = analysis.diff;
	if(diff.valore > 0 || diff.derent > 0 || diff.rune > 0) {
		out += "$c0005Listino oggetto (come stat)$c0007: ";
		if(diff.valore > 0) {
			const int n = analysis.owner_classes;
			if(n > 1) {
				const long per = ApplyListinoXpClassSplit(diff.valore, n);
				out += "$c0014" + format_thousands(per) +
					   "$c0007 xp per ogni classe (totale $c0014" +
					   format_thousands(diff.valore) + "$c0007)";
			}
			else {
				out += "$c0014" + format_thousands(diff.valore) + "$c0007 xp";
			}
		}
		else {
			out += "$c00140$c0007 xp";
		}
		if(diff.derent > 0 || diff.rune > 0) {
			out += ", affitto (derent): $c0014" + format_thousands(diff.derent) +
				   "$c0007 xp, $c0014" + format_thousands(diff.rune) +
				   "$c0007 rune";
		}
		out += "\n\r";
	}
	out += FormatListinoAlternativeLines(analysis, true);
}

/**
 * Costo edit pool (listino editpool, classi dell'owner) per le unita' in units.
 * Positivi: costo xp oppure rune, cap se l'owner e' online. Negativi: mostrati
 * con neg_label, senza rimborso. Appende a out; nulla se tutte le unita' sono 0
 * (lo gestisce il chiamante).
 */
void ObjAppendPoolCost(std::string& out, const struct char_edit_pool_data& units_by_field,
					   const std::string& owner_name, int owner_classes,
					   const char* title, const char* neg_label) {
	const int n_classes = std::max(1, owner_classes);
	const double mult = n_classes >= 3   ? kObjValueClassMultTri
						: n_classes == 2 ? kObjValueClassMultBi
										 : 1.0;
	struct char_data* owner =
		owner_name.empty() ? nullptr : get_char(owner_name.c_str());
	if(owner != nullptr && IS_NPC(owner)) {
		owner = nullptr;
	}

	if(owner_name.empty()) {
		out += std::string("$c0005") + title +
			   "$c0007 (nessun owner ED*/personal, "
			   "classi=$c00141$c0007 mult=$c00141.0x$c0007):\n\r";
	}
	else {
		out += std::string("$c0005") + title + "$c0007 per $c0015" + owner_name +
			   "$c0007 (classi=$c0014" + std::to_string(n_classes) +
			   "$c0007 mult=$c0014" + EditorFixed(mult, 1) + "x$c0007" +
			   (owner_classes > 0 ? "" : ", classi non risolte") + "):\n\r";
	}

	long long tot_xp = 0;
	long long tot_pq = 0;
	for(const auto& row : kObjPoolCostRows) {
		const int units = ObjPoolUnits(units_by_field, row.field);
		if(units == 0) {
			continue;
		}
		if(units < 0) {
			out += "  " + EditorPadRight(row.label, 10) + " " +
				   EditorPadLeft(EditorSignedInt(units), 5) + ": " + neg_label + "\n\r";
			continue;
		}
		const auto [xp, pq] = editpool_cost_for_units_n(row.field, units, n_classes);
		tot_xp += xp;
		tot_pq += pq;
		out += "  " + EditorPadRight(row.label, 10) + " " +
			   EditorPadLeft(EditorSignedInt(units), 5) + ": $c0014";
		out += format_thousands(xp) + "$c0007 xp" +
			   (n_classes > 1 ? " per ogni classe" : "") + "  oppure  $c0014" +
			   format_thousands(pq) + "$c0007 rune\n\r";
		if(owner != nullptr) {
			const int cap = edit_pool_field_cap(row.field);
			int cur = 0;
			switch(row.field) {
			case EditPoolField::Hp:
				cur = owner->edit_pool.edit_hp;
				break;
			case EditPoolField::Mana:
				cur = owner->edit_pool.edit_mana;
				break;
			case EditPoolField::Move:
				cur = owner->edit_pool.edit_move;
				break;
			case EditPoolField::HpRegen:
				cur = owner->edit_pool.edit_hp_regen;
				break;
			case EditPoolField::ManaRegen:
				cur = owner->edit_pool.edit_mana_regen;
				break;
			case EditPoolField::MoveRegen:
				cur = owner->edit_pool.edit_move_regen;
				break;
			case EditPoolField::Spellfail:
				cur = owner->edit_spellfail;
				break;
			case EditPoolField::DispelBonus:
				cur = 0;
				break;
			}
			const int room = std::max(0, cap - cur);
			if(units > room) {
				out += std::string("  $c0011Cap$c0007: listino ") + row.label + " a " +
					   std::to_string(cur) + "/" + std::to_string(cap) + ", " +
					   std::to_string(units - room) +
					   " unita' oltre il cap (finiscono in over, nessun bonus).\n\r";
			}
		}
	}
	out += "  Totale: $c0014" + format_thousands(tot_xp) + "$c0007 xp" +
		   (n_classes > 1 ? " per ogni classe" : "") + "  oppure  $c0014" +
		   format_thousands(tot_pq) + "$c0007 rune\n\r";
	if(owner != nullptr && GetMaxLevel(owner) >= DIO_MINORE) {
		out += "$c0010Nota$c0007: owner livello >= 53, edit listino gratis.\n\r";
	}
}

/**
 * Costo delle sole modifiche di questa sessione (snapshot -> ora): unita'
 * pool = somma APPLY attuale - somma APPLY allo snapshot (polvere uguale,
 * si annulla); listino come stat con lo snapshot come baseline.
 * La baseline e' un obj_data temporaneo sullo stack: niente object_list,
 * niente stringhe, niente da liberare.
 */
std::string ObjEditSessionCost(const ObjEditSnapshot& snap, struct obj_data* obj) {
	std::string out;
	if(procarea_obj_is_reward(obj)) {
		out += "Costo sessione: premio procarea, escluso dall'edit pool.\n\r";
		return out;
	}

	struct obj_data before {};
	before.item_number = -1;
	before.in_room = NOWHERE;
	before.obj_flags = snap.flags;
	for(int i = 0; i < MAX_OBJ_AFFECT; ++i) {
		before.affected[i] = snap.affected[i];
	}
	before.dust_hp = obj->dust_hp;
	before.dust_mana = obj->dust_mana;
	before.dust_move = obj->dust_move;
	before.dust_hp_regen = obj->dust_hp_regen;
	before.dust_mana_regen = obj->dust_mana_regen;
	before.dust_move_regen = obj->dust_move_regen;
	before.dust_spellfail = obj->dust_spellfail;

	struct char_edit_pool_data now_u {};
	struct char_edit_pool_data before_u {};
	edit_pool_accumulate_obj_delta(obj, nullptr, &now_u);
	edit_pool_accumulate_obj_delta(&before, nullptr, &before_u);
	struct char_edit_pool_data delta {};
	delta.edit_hp = static_cast<sh_int>(now_u.edit_hp - before_u.edit_hp);
	delta.edit_mana = static_cast<sh_int>(now_u.edit_mana - before_u.edit_mana);
	delta.edit_move = static_cast<sh_int>(now_u.edit_move - before_u.edit_move);
	delta.edit_hp_regen = static_cast<sh_int>(now_u.edit_hp_regen - before_u.edit_hp_regen);
	delta.edit_mana_regen =
		static_cast<sh_int>(now_u.edit_mana_regen - before_u.edit_mana_regen);
	delta.edit_move_regen =
		static_cast<sh_int>(now_u.edit_move_regen - before_u.edit_move_regen);

	bool pool_any = false;
	for(const auto& row : kObjPoolCostRows) {
		if(ObjPoolUnits(delta, row.field) != 0) {
			pool_any = true;
		}
	}

	/* Listino e owner (classi): snapshot come baseline, ITEM2_EDIT neutro. */
	const auto saved_flags2 = obj->obj_flags.extra_flags2;
	if(!IS_SET(before.obj_flags.extra_flags2, ITEM2_EDIT)) {
		REMOVE_BIT(obj->obj_flags.extra_flags2, ITEM2_EDIT);
	}
	const ObjEditAnalysis sess = AnalyzeObjEditAgainst(obj, &before, false);
	obj->obj_flags.extra_flags2 = saved_flags2;

	const bool listino_any = sess.diff.valore > 0 || sess.diff.rune > 0;
	if(!pool_any && !listino_any) {
		out += "Costo sessione: 0.\n\r";
		return out;
	}
	ObjAppendListinoLine(out, sess);
	if(pool_any) {
		ObjAppendPoolCost(out, delta, sess.owner_name, sess.owner_classes,
						  "Costo sessione edit pool", "in meno, nessun rimborso");
	}
	else {
		out += "Costo sessione edit pool: 0.\n\r";
	}
	return out;
}

} // namespace

void oedit_snapshot_clear(struct char_data* ch) {
	if(ch != nullptr) {
		g_oedit_snapshots.erase(ch);
	}
}

namespace {

/**
 * Modifiche dell'oggetto in oedit rispetto al prototipo e costo che gli APPLY
 * hp/mana/move/regen avrebbero sull'edit pool del PG (stesso listino di
 * editpool). Usato dal menu 13 e all'uscita da oedit.
 */
static void SendObjEditDiffReportBody(struct char_data* ch, struct obj_data* obj) {
	if(ch == nullptr || obj == nullptr) {
		return;
	}
	{
		/* oedit tiene solo il puntatore: se nel frattempo l'oggetto e' stato
		 * estratto (purge, decay) non va toccato. */
		const struct obj_data* o = object_list;
		while(o != nullptr && o != obj) {
			o = o->next;
		}
		if(o == nullptr) {
			send_to_char("L'oggetto non esiste piu': niente confronto.\n\r", ch);
			return;
		}
	}
	{
		/* Sessione: snapshot preso da do_oedit su questo stesso oggetto. */
		const auto it = g_oedit_snapshots.find(ch);
		if(it == g_oedit_snapshots.end() || it->second.obj != obj) {
			send_to_char("$c0005Modifiche in questa sessione$c0007: snapshot non "
						 "disponibile.\n\r",
						 ch);
		}
		else {
			const std::string session = ObjEditSessionDiff(it->second, obj);
			if(session.empty()) {
				send_to_char("Nessuna modifica in questa sessione.\n\r", ch);
			}
			else {
				const std::string sec =
					"$c0005Modifiche in questa sessione$c0007:$c0014\n\r" + session +
					"$c0007";
				send_to_char(sec.c_str(), ch);
			}
			send_to_char(ObjEditSessionCost(it->second, obj).c_str(), ch);
		}
	}
	std::string out;

	if(procarea_obj_is_reward(obj)) {
		out += "$c0005Premio procarea$c0007: escluso dall'edit pool, confronto con "
			   "la baseline di creazione.\n\r";
		if(obj->db_instance_id == 0) {
			out += "Nessuna baseline: salva prima con 'osave <obj> db procarea'.\n\r";
		}
		else {
			const ObjEditAnalysis staff = AnalyzeProcareaStaffEdit(obj);
			if(staff.changes.empty()) {
				out += "L'oggetto e' identico alla baseline di creazione.\n\r";
			}
			else {
				out += "$c0005Modifiche vs baseline$c0007:$c0014\n\r";
				out += staff.changes;
				out += "$c0007";
			}
		}
		send_to_char(out.c_str(), ch);
		return;
	}

	struct obj_data* proto = edit_pool_load_proto_tmp(obj);
	ObjEditAnalysis edit;
	struct char_edit_pool_data pool_delta {};
	std::string text_changes;
	int proto_vnum = 0;

	if(proto != nullptr) {
		proto_vnum = (proto->item_number >= 0) ? obj_index[proto->item_number].iVNum : 0;
		/* ITEM2_EDIT lo mette oedit stesso all'ingresso: non e' una modifica. */
		const auto saved_flags2 = obj->obj_flags.extra_flags2;
		if(!IS_SET(proto->obj_flags.extra_flags2, ITEM2_EDIT)) {
			REMOVE_BIT(obj->obj_flags.extra_flags2, ITEM2_EDIT);
		}
		edit = AnalyzeObjEditAgainst(obj, proto, false);
		obj->obj_flags.extra_flags2 = saved_flags2;
		/* peso/costi/value con le stesse etichette della sezione sessione */
		edit.changes = ObjStripScalarLines(edit.changes);
		ObjAppendScalarDiff(text_changes, proto->obj_flags, obj->obj_flags);

		if(ObjStrDiffers(obj->name, proto->name)) {
			text_changes += std::string("  name: ") + (proto->name ? proto->name : "") +
							" -> " + (obj->name ? obj->name : "") + "\n\r";
		}
		if(ObjStrDiffers(obj->short_description, proto->short_description)) {
			text_changes += std::string("  short: ") +
							(proto->short_description ? proto->short_description : "") +
							" -> " +
							(obj->short_description ? obj->short_description : "") +
							"\n\r";
		}
		if(ObjStrDiffers(obj->description, proto->description)) {
			text_changes += "  description cambiata\n\r";
		}
	}
	edit_pool_accumulate_obj_delta(obj, proto, &pool_delta);
	if(proto != nullptr) {
		extract_obj(proto);
		proto = nullptr;
	}

	bool pool_any = false;
	for(const auto& row : kObjPoolCostRows) {
		if(ObjPoolUnits(pool_delta, row.field) != 0) {
			pool_any = true;
		}
	}

	if(proto_vnum <= 0) {
		const int cur_vnum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : -1;
		out += "$c0011Prototipo non disponibile$c0007 (vnum " + std::to_string(cur_vnum) +
			   ", char_vnum " + std::to_string(obj->char_vnum) + "): niente confronto.\n\r";
		if(pool_any) {
			out += "Edit pool: tutti gli APPLY hp/mana/move/regen contano come edit.\n\r";
		}
	}
	else if(edit.changes.empty() && text_changes.empty() && !pool_any) {
		EditorSend(ch, "L'oggetto e' identico al prototipo (vnum $c0014" +
					   std::to_string(proto_vnum) + "$c0007).\n\r");
		if(!edit.listino_flags.empty()) {
			send_to_char(edit.listino_flags.c_str(), ch);
		}
		return;
	}
	else {
		out += "$c0005Modifiche vs prototipo$c0007 (vnum $c0014" + std::to_string(proto_vnum) +
			   "$c0007):$c0014\n\r";
		out += text_changes;
		out += edit.changes;
		out += "$c0007";
		ObjAppendListinoLine(out, edit);
		out += edit.listino_flags;
	}

	if(!pool_any) {
		out += "Edit pool: nessuna modifica a hp/mana/move/regen, costo 0.\n\r";
		send_to_char(out.c_str(), ch);
		return;
	}

	ObjAppendPoolCost(out, pool_delta, edit.owner_name, edit.owner_classes,
					  "Costo edit pool", "sotto il prototipo, nessun rimborso");
	out += "Nota: hp/mana/move/regen stanno sul PG; per addebitare usa "
		   "editpool <nome> <campo> <n>.\n\r";
	send_to_char(out.c_str(), ch);
}

/* Report + 4 righe vuote finali (qualunque ramo), per staccarlo dalla
 * descrizione della stanza che segue all'uscita da oedit. Solo display 0/1:
 * in display 2 la stanza sta nel pannello in alto, non nello scroll. */
static void SendObjEditDiffReport(struct char_data* ch, struct obj_data* obj) {
	if(ch == nullptr) {
		return;
	}
	SendObjEditDiffReportBody(ch, obj);
	if(!vt_pane_active(ch)) {
		send_to_char("\n\r\n\r\n\r\n\r", ch);
	}
}


} // namespace


ACTION_FUNC(do_oedit) {
	struct obj_data* obj;

	if(IS_NPC(ch)) {
		return;
	}

	if((IS_NPC(ch)) || (GetMaxLevel(ch)<DIO)) {
		return;
	}

	if(!ch->desc) { /* someone is forced to do something. can be bad! */
		return;    /* the ch->desc->str field will cause problems... */
	}

	if(GetMaxLevel(ch) < DIO &&
			!IS_SET(ch->player.user_flags,CAN_OBJ_EDIT)) {
		send_to_char("Mi dispiace, ma non hai l'autorizzazione per modificare gli oggetti.\n\r",ch);
		return;
	}

	const std::string name = EditorFirstArgLower(arg);
	if(name.empty()) {
		send_to_char("Quale oggetto vuoi modificare?\n\r", ch);
		return;
	}

	if(!(obj = (struct obj_data*)get_obj_vis_accessible(ch, name.c_str())))         {
		send_to_char("Questo oggetto non e' qui!\n\r",ch);
		return;
	}

	{
		if(procarea_obj_is_reward(obj) && obj->db_instance_id == 0) {
			send_to_char(
				"Premio procarea: salva prima con 'osave <obj> db procarea'\n\r"
				"(o 'osave <obj> db <651xx>') per conservare i bonus rolled.\n\r",
				ch);
		}
	}

#if 0
	if(obj_index[obj->item_number].data == NULL) {
		read_object_to_memory(obj_index[obj->item_number].iVNum);
	}

	ch->specials.objedit=obj_index[obj->item_number].data;
#else
	ch->specials.objedit=obj;
#endif
	/* Prima di ITEM2_EDIT: stato di partenza per "Modifiche in questa sessione". */
	ObjEditSnapshotTake(ch, obj);

	ch->specials.oedit = OBJ_MAIN_MENU;
	SET_STATE(ch->desc, CON_OBJ_EDITING);

    if(!IS_SET(ch->specials.objedit->obj_flags.extra_flags2, ITEM2_EDIT))
    {
        SET_BIT(ch->specials.objedit->obj_flags.extra_flags2, ITEM2_EDIT);
    }

	act("$n inizia a $c0009p$c0010l$c0011a$c0012$c0013s$c0014m$c0009a$c0010r$c0011e$c0007 la materia.", FALSE, ch, 0, 0, TO_ROOM);
	GET_POS(ch)=POSITION_SLEEPING;

	/*    if(GetMaxLevel(ch)<ROLORD)
	      ch->specials.objedit->mortal_can_use=FALSE;
	      */

	UpdateObjMenu(ch);
}


namespace {

void UpdateObjMenu(struct char_data* ch, int invalid_count) {
	struct obj_data* obj;

	obj = ch->specials.objedit;

	EditorClear(ch);
	EditorGoto(ch, 1, 1);
	EditorSend(ch, std::string("Object Name: ") + EditorStr(obj->name));
    if(ch->term != VT100)
    {
        send_to_char("\n\r", ch);
    }
	EditorGoto(ch, 3, 1);
	send_to_char("\n\rMenu:\n\r", ch);
	send_to_char(obj_edit_menu, ch);
	if(invalid_count > 0) {
		EditorBitMenuInvalid(ch, invalid_count);
	}
	EditorPrompt(ch, "--> ");
}


} // namespace


void ObjEdit(struct char_data* ch, const char* arg) {
	if(ch->specials.oedit == OBJ_MAIN_MENU) {
		if(!*arg || *arg == '\n') {
			SET_STATE(ch->desc, CON_PLYNG);
			act("$n smette di $c0009p$c0010l$c0011a$c0012$c0013s$c0014m$c0009a$c0010r$c0011e$c0007 la materia.", FALSE, ch, 0, 0, TO_ROOM);
			GET_POS(ch)=POSITION_STANDING;
			send_to_char("\n\r", ch);
			SendObjEditDiffReport(ch, ch->specials.objedit);
			oedit_snapshot_clear(ch);
			return;
		}
		/* 0 o soli spazi: menu ridisegnato come prima; testo o numero fuori
		 * menu: menu ridisegnato con l'avviso. */
		int choice = 0;
		if(EditorParseIntRange(arg, 0, 13, &choice) == EditorBitMenuParse::Invalid) {
			UpdateObjMenu(ch, 13);
			return;
		}
		switch(choice) {
		case 0:
			UpdateObjMenu(ch);
			return;
		case 1:
			ch->specials.oedit = CHANGE_OBJ_NAME;
			ChangeObjName(ch, "", ENTER_CHECK);
			return;
		case 2:
			ch->specials.oedit = CHANGE_OBJ_SHORT;
			ChangeObjShort(ch, "", ENTER_CHECK);
			return;
		case 3:
			ch->specials.oedit = CHANGE_OBJ_DESC;
			ChangeObjDesc(ch, "", ENTER_CHECK);
			return;
		case 4:
			ch->specials.oedit = CHANGE_OBJ_TYPE;
			ChangeObjType(ch, "", ENTER_CHECK);
			return;
		case 5:
			ch->specials.oedit = CHANGE_OBJ_WEAR;
			ChangeObjWear(ch, "", ENTER_CHECK);
			return;
		case 6:
			ch->specials.oedit = CHANGE_OBJ_FLAGS;
			ChangeObjFlags(ch, "", ENTER_CHECK);
			return;
		case 7:
			ch->specials.oedit = CHANGE_OBJ_WEIGHT;
			ChangeObjWeight(ch, "", ENTER_CHECK);
			return;
		case 8:
			ch->specials.oedit = CHANGE_OBJ_VALUE;
			ChangeObjPrice(ch, "", ENTER_CHECK);
			return;
		case 9:
			ch->specials.oedit = CHANGE_OBJ_COST;
			ChangeObjCost(ch, "", ENTER_CHECK);
			return;
		case 10:
			ch->specials.oedit = CHANGE_OBJ_AFFECTS;
			ChangeObjAffects(ch, "", ENTER_CHECK);
			return;
		case 11:
			ch->specials.oedit = CHANGE_OBJ_VALUES;
			ChangeObjValues(ch, "", ENTER_CHECK);
			return;
        case 12:
            ch->specials.oedit = CHANGE_OBJ_SPECIAL;
            ChangeObjSpecial(ch, "", ENTER_CHECK);
            return;
		case 13:
			EditorClear(ch);
			SendObjEditDiffReport(ch, ch->specials.objedit);
			ch->specials.oedit = OBJ_HIT_RETURN;
			ObjHitReturn(ch, "", ENTER_CHECK);
			return;
		default:
			UpdateObjMenu(ch);
			return;
		}
	}

	switch(ch->specials.oedit) {
	case CHANGE_OBJ_NAME:
		ChangeObjName(ch, arg, 0);
		return;
	case CHANGE_OBJ_SHORT:
		ChangeObjShort(ch, arg, 0);
		return;
	case CHANGE_OBJ_DESC:
		ChangeObjDesc(ch, arg, 0);
		return;
	case CHANGE_OBJ_WEAR:
		ChangeObjWear(ch, arg, 0);
		return;
	case CHANGE_OBJ_TYPE:
    case CHANGE_OBJ_TYPE2:
		ChangeObjType(ch, arg, 0);
		return;
	case CHANGE_OBJ_FLAGS:
		ChangeObjFlags(ch, arg, 0);
		return;
	case CHANGE_OBJ_WEIGHT:
		ChangeObjWeight(ch, arg, 0);
		return;
	case CHANGE_OBJ_VALUE:
		ChangeObjPrice(ch, arg, 0);
		return;
	case CHANGE_OBJ_COST:
		ChangeObjCost(ch, arg, 0);
		return;
	case CHANGE_OBJ_AFFECTS:
		ChangeObjAffects(ch, arg, 0);
		return;
	case CHANGE_OBJ_AFFECT1:
	case CHANGE_OBJ_AFFECT2:
	case CHANGE_OBJ_AFFECT3:
	case CHANGE_OBJ_AFFECT4:
	case CHANGE_OBJ_AFFECT5:
		ChangeObjAffect(ch, arg, 0);
		return;
	case CHANGE_AFFECT1_MOD:
	case CHANGE_AFFECT2_MOD:
	case CHANGE_AFFECT3_MOD:
	case CHANGE_AFFECT4_MOD:
	case CHANGE_AFFECT5_MOD:
		ChangeAffectMod(ch,arg,0);
		return;
	case CHANGE_OBJ_VALUES:
		ChangeObjValues(ch, arg, 0);
		return;
	case CHANGE_OBJ_VALUE1:
	case CHANGE_OBJ_VALUE2:
	case CHANGE_OBJ_VALUE3:
	case CHANGE_OBJ_VALUE4:
		ChangeObjValue(ch, arg, 0);
		return;
	case OBJ_HIT_RETURN:
		ObjHitReturn(ch, arg, 0);
		return;
    case CHANGE_OBJ_SPECIAL:
        ChangeObjSpecial(ch, arg, 0);
        return;
	default:
		mudlog(LOG_ERROR, "Got to bad spot in ObjEdit");
		return;
	}
}

namespace {

void ChangeObjSpecial(struct char_data* ch, const char* arg, int type) {
	struct obj_data* const obj = ch->specials.objedit;
	const char* const prompt =
		"\n\r\n\rNew Obj Special (name, parameters), type 'none' for no-special: ";

	if(type != ENTER_CHECK) {
		EditorSpecialChoice choice;
		const std::vector<EditorSpecialRef> table = EditorSpecialRefsOther(SpecialProcKind::Obj);
		switch(EditorParseSpecialArg(ch, arg, prompt, &choice, table.data(),
								   static_cast<int>(table.size()),
								   "Questa procedura e' per i mob, non per gli oggetti.")) {
		case EditorSpecialParse::Handled:
			return;
		case EditorSpecialParse::Empty:
			break;
		case EditorSpecialParse::None:
			obj_index[obj->item_number].func         = NULL;
			obj_index[obj->item_number].specname     = NULL;
			obj_index[obj->item_number].specparms    = NULL;
			break;
		case EditorSpecialParse::Assign: {
			const auto* e = static_cast<const OtherSpecialProcEntry*>(choice.data);
			obj_index[obj->item_number].func         = e->proc;
			obj_index[obj->item_number].specname     = e->nome;
			obj_index[obj->item_number].specparms    = strdup(choice.parms.c_str());
			break;
		}
		}
		ch->specials.oedit = OBJ_MAIN_MENU;
		UpdateObjMenu(ch);
		return;
	}

	EditorShowSpecial(ch, "Obj", obj_index[obj->item_number].specname,
					  obj_index[obj->item_number].specparms, prompt);
}

void ChangeObjName(struct char_data* ch, const char* arg, int type) {
	struct obj_data* obj;

	if(type != ENTER_CHECK)
		if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}

	obj=ch->specials.objedit;
	if(type != ENTER_CHECK) {
		if(obj->name) {
			free(obj->name);
		}
		obj->name = (char*)strdup(arg);
		ch->specials.oedit = OBJ_MAIN_MENU;
		UpdateObjMenu(ch);
		return;
	}

	EditorClear(ch);

	EditorSend(ch, std::string("Current Object Name: ") + EditorStr(obj->name));
	EditorPrompt(ch, "\n\r\n\rNew Object Name: ");

	return;
}

void ChangeObjShort(struct char_data* ch, const char* arg, int type) {
	struct obj_data* obj;

	if(type != ENTER_CHECK)
		if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}

	obj=ch->specials.objedit;
	if(type != ENTER_CHECK) {
		if(obj->short_description) {
			free(obj->short_description);
		}
		obj->short_description = (char*)strdup(arg);
		ch->specials.oedit = OBJ_MAIN_MENU;
		UpdateObjMenu(ch);
		return;
	}

	EditorClear(ch);

	EditorSend(ch, std::string("Current Object Short Description: ") + EditorStr(obj->short_description));
	EditorPrompt(ch, "\n\r\n\rNew Object Short Description: ");

	return;
}

void ChangeObjDesc(struct char_data* ch, const char* arg, int type) {
	struct obj_data* obj;

	if(type != ENTER_CHECK)
		if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}

	obj=ch->specials.objedit;
	if(type != ENTER_CHECK) {
		if(obj->description) {
			free(obj->description);
		}
		obj->description = (char*)strdup(arg);
		ch->specials.oedit = OBJ_MAIN_MENU;
		UpdateObjMenu(ch);
		return;
	}

	EditorClear(ch);

	EditorSend(ch, std::string("Current Object Description: ") + EditorStr(obj->description));
	EditorPrompt(ch, "\n\r\n\rNew Object Description: ");

	return;
}


void ChangeObjType(struct char_data* ch, const char* arg, int type) {
	int update = 0;
	struct obj_data* obj;
	EditorBitMenuParse parsed = EditorBitMenuParse::Empty;

	if(type != ENTER_CHECK) {
		if(ch->specials.oedit == CHANGE_OBJ_TYPE) {
			parsed = EditorParseBitMenuArg(arg, E_ITEM_TYPE_COUNT, &update);
			if(parsed == EditorBitMenuParse::Empty) {
				ch->specials.oedit = OBJ_MAIN_MENU;
				UpdateObjMenu(ch);
				return;
			}
		}
		else if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}
	}

	obj = ch->specials.objedit;

	if(type != ENTER_CHECK)
	{
		switch(ch->specials.oedit)
		{
			case CHANGE_OBJ_TYPE:
				if(parsed == EditorBitMenuParse::Valid)
				{
					ch->specials.objedit->obj_flags.type_flag = update;
					if(ch->specials.objedit->obj_flags.type_flag == ITEM_AUDIO)
					{
						send_to_char("\n\rCurrent Sound:\n\r", ch);
						send_to_char(ch->specials.objedit->action_description, ch);
						send_to_char("\n\r\n\rNew Sound:\n\r", ch);
						ch->specials.oedit = CHANGE_OBJ_TYPE2;
					}
					else
					{
						ch->specials.oedit = OBJ_MAIN_MENU;
						UpdateObjMenu(ch);
					}
					return;
				}
				/* Non valido: si ridisegna il menu con l'avviso, qui sotto. */
				break;
			case CHANGE_OBJ_TYPE2:
				if(type != ENTER_CHECK)
				{
					if(obj->action_description)
					{
						free(obj->action_description);
					}
				}
				obj->action_description = (char*)strdup(arg);
				send_to_char("\n\r\n\rDone, sound assigned.\n\rRemember to change Object Value1 to a number greater than 0.\n\r", ch);
				ch->specials.oedit = OBJ_MAIN_MENU;
				UpdateObjMenu(ch);
				return;
		}
	}

	const std::string title = std::string("Object Type: ") +
		item_types[(int)(ch->specials.objedit->obj_flags.type_flag)];
	EditorShowChoiceMenu(ch, title.c_str(), item_types, E_ITEM_TYPE_COUNT,
						 EditorChoiceLayout{2, 4, 20});
	if(parsed == EditorBitMenuParse::Invalid)
	{
		EditorBitMenuInvalid(ch, E_ITEM_TYPE_COUNT);
	}
	EditorPrompt(ch, "Select the number to set to, <C/R> to return to main menu.\n\r--> ");
}

void ChangeObjWeight(struct char_data* ch, const char* arg, int type) {
	struct obj_data* obj;
	int change = 0;
	const char* const prompt = "\n\r\n\rNew Object Weight: ";

	if(type != ENTER_CHECK)
		if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}

	obj=ch->specials.objedit;
	if(type != ENTER_CHECK) {
		const EditorBitMenuParse parsed = EditorParseIntRange(
			arg, 0, std::numeric_limits<int>::max(), &change);
		if(parsed == EditorBitMenuParse::Invalid) {
			EditorValueRangeInvalid(ch, 0, std::numeric_limits<int>::max(), prompt);
			return;
		}
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}
		obj->obj_flags.weight = change;
		ch->specials.oedit = OBJ_MAIN_MENU;
		UpdateObjMenu(ch);
		return;
	}

	EditorClear(ch);

	EditorSend(ch, "Current Object Weight: " + std::to_string(obj->obj_flags.weight));
	EditorPrompt(ch, prompt);

	return;
}


void ChangeObjCost(struct char_data* ch, const char* arg, int type) {
	struct obj_data* obj;
	int change = 0;
	const char* const prompt = "\n\r\n\rNew Object Rental Cost Per Day: ";

	if(type != ENTER_CHECK)
		if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}

	obj=ch->specials.objedit;
	if(type != ENTER_CHECK) {
		const EditorBitMenuParse parsed = EditorParseIntRange(
			arg, 0, std::numeric_limits<int>::max(), &change);
		if(parsed == EditorBitMenuParse::Invalid) {
			EditorValueRangeInvalid(ch, 0, std::numeric_limits<int>::max(), prompt);
			return;
		}
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}
		obj->obj_flags.cost_per_day = change;
		ch->specials.oedit = OBJ_MAIN_MENU;
		UpdateObjMenu(ch);
		return;
	}

	EditorClear(ch);

	EditorSend(ch, "Current Object Rental Cost Per Day: " + std::to_string(obj->obj_flags.cost_per_day));
	EditorPrompt(ch, prompt);

	return;
}

void ObjHitReturn(struct char_data* ch, const char* arg, int type) {

	if(type != ENTER_CHECK) {
		ch->specials.oedit = OBJ_MAIN_MENU;
		UpdateObjMenu(ch);
		return;
	}

	EditorPrompt(ch, "\n\rHit return: ");

	return;
}


void ChangeObjPrice(struct char_data* ch, const char* arg, int type) {
	struct obj_data* obj;
	int change = 0;
	const char* const prompt = "\n\r\n\rNew Object Value: ";

	if(type != ENTER_CHECK)
		if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}

	obj=ch->specials.objedit;
	if(type != ENTER_CHECK) {
		const EditorBitMenuParse parsed = EditorParseIntRange(
			arg, 0, std::numeric_limits<int>::max(), &change);
		if(parsed == EditorBitMenuParse::Invalid) {
			EditorValueRangeInvalid(ch, 0, std::numeric_limits<int>::max(), prompt);
			return;
		}
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}
		obj->obj_flags.cost = change;
		ch->specials.oedit = OBJ_MAIN_MENU;
		UpdateObjMenu(ch);
		return;
	}

	EditorClear(ch);

	EditorSend(ch, "Current Object Value: " + std::to_string(obj->obj_flags.cost));
	EditorPrompt(ch, prompt);

	return;
}

void ChangeObjAffects(struct char_data* ch, const char* arg, int type) {
	int update = 0;
	int invalid_count = 0;

	if(type != ENTER_CHECK) {
		if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}

		/* 0 o soli spazi: lista ridisegnata; testo o numero fuori lista:
		 * lista ridisegnata con l'avviso. */
		const EditorBitMenuParse parsed = EditorParseIntRange(arg, 0, 5, &update);
		if(parsed == EditorBitMenuParse::Invalid) {
			invalid_count = 5;
			update = 0;
		}
		else if(parsed == EditorBitMenuParse::Empty) {
			update = 0;
		}

		switch(update) {
		case 0:
			break;
		case 1:
			ch->specials.oedit = CHANGE_OBJ_AFFECT1;
			ChangeObjAffect(ch, "", ENTER_CHECK);
			return;
			break;
		case 2:
			ch->specials.oedit = CHANGE_OBJ_AFFECT2;
			ChangeObjAffect(ch, "", ENTER_CHECK);
			return;
			break;
		case 3:
			ch->specials.oedit = CHANGE_OBJ_AFFECT3;
			ChangeObjAffect(ch, "", ENTER_CHECK);
			return;
			break;
		case 4:
			ch->specials.oedit = CHANGE_OBJ_AFFECT4;
			ChangeObjAffect(ch, "", ENTER_CHECK);
			return;
			break;
		case 5:
			ch->specials.oedit = CHANGE_OBJ_AFFECT5;
			ChangeObjAffect(ch, "", ENTER_CHECK);
			return;
			break;
		}

	}


	EditorClear(ch);
	SendObjAffectSlotList(ch);
	if(invalid_count > 0) {
		EditorBitMenuInvalid(ch, invalid_count);
	}
	EditorPrompt(ch, "\n\rChange object affect #(1-5) --> ");
	return;
}

void ChangeObjAffect(struct char_data* ch, const char* arg, int type) {
	int update = 0, affect = 1;
	bool bit_mode = false;
	EditorBitMenuParse parsed = EditorBitMenuParse::Empty;

	switch(ch->specials.oedit) {
	case CHANGE_OBJ_AFFECT1:
		affect = 1;
		break;
	case CHANGE_OBJ_AFFECT2:
		affect = 2;
		break;
	case CHANGE_OBJ_AFFECT3:
		affect = 3;
		break;
	case CHANGE_OBJ_AFFECT4:
		affect = 4;
		break;
	case CHANGE_OBJ_AFFECT5:
		affect = 5;
		break;
	}

	/* Le voci mostrate sono APPLY_SKIP meno le 9 degli APPLY_T_*: i numeri
	 * dopo APPLY_MOD_DRUNK saltano quel blocco (+9 sul valore salvato). */
	const int apply_choice_count = APPLY_SKIP - 9;

	if(type != ENTER_CHECK) {
		parsed = EditorParseBitMenuArg(arg, apply_choice_count, &update);
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}
	}

	if(type != ENTER_CHECK && parsed == EditorBitMenuParse::Valid) {
		if(update > APPLY_MOD_DRUNK)
		{
			update += 9;
		}
		ch->specials.objedit->affected[affect-1].location=update;
		ch->specials.objedit->affected[affect-1].modifier=0;

		switch(affect)
		{
			case 1:
				ch->specials.oedit = CHANGE_AFFECT1_MOD;
				break;

			case 2:
				ch->specials.oedit = CHANGE_AFFECT2_MOD;
				break;

			case 3:
				ch->specials.oedit = CHANGE_AFFECT3_MOD;
				break;

			case 4:
				ch->specials.oedit = CHANGE_AFFECT4_MOD;
				break;

			case 5:
				ch->specials.oedit = CHANGE_AFFECT5_MOD;
				break;
		}
		EditorClear(ch);
		switch(update)
		{
			case APPLY_NONE:
			case APPLY_SKIP:
				break;

			case APPLY_AFF2:
			case APPLY_IMMUNE:
			case APPLY_SUSC:
			case APPLY_M_IMMUNE:
			case APPLY_SPELL:
			case APPLY_ALIGN_SLAYER:
				bit_mode = true;
				ObjShowAffectBitMenu(ch, affect, update,
									 ch->specials.objedit->affected[affect-1].modifier);
				break;

			case APPLY_STR:
			case APPLY_DEX:
			case APPLY_INT:
			case APPLY_WIS:
			case APPLY_CON:
			case APPLY_CHR:
			case APPLY_ATTACKS:
			case APPLY_LEVEL:
			case APPLY_AGE:
			case APPLY_CHAR_WEIGHT:
			case APPLY_CHAR_HEIGHT:
			case APPLY_MANA:
			case APPLY_HIT:
			case APPLY_MOVE:
			case APPLY_GOLD:
			case APPLY_EXP:
			case APPLY_HITROLL:
			case APPLY_DAMROLL:
			case APPLY_HITNDAM:
			case APPLY_SPELLPOWER:
			case APPLY_HITNSP:
			case APPLY_SPELLFAIL:
				send_to_char("\n\rNote: Modifier will make field go up modifier number of points.\n\r",ch);
				send_to_char("      Positive modifier will make field go up, negative modifier will make\n\r      field go down.\n\r",ch);
				break;

			case APPLY_SEX:
				send_to_char("\n\rNote: Modifier will change characters sex by adding.\n\r      0=neutral, 1=male, 2=female\n\r",ch);
				break;

			case APPLY_SAVING_PARA:
			case APPLY_SAVING_ROD:
			case APPLY_SAVING_PETRI:
			case APPLY_SAVING_BREATH:
			case APPLY_SAVING_SPELL:
			case APPLY_SAVE_ALL:
			case APPLY_AC:
				send_to_char("\n\rNote: Modifier will make field go up modifier number of points.\n\r",ch);
				send_to_char("      Positive modifier will make field go up, negative modifier will make\n\r      field go down.\n\r",ch);
				send_to_char("      $c0015Negative values are BETTER.$c0007\n\r", ch);
				send_to_char("      $c0015AC: si vende a slot di -10, cap -40 a pezzo "
							 "(es. -10, -20, -30, -40).$c0007\n\r",
							 ch);
			break;

			case APPLY_WEAPON_SPELL:
			case APPLY_EAT_SPELL:
				send_to_char("\n\rNote: Modifier will be a spell # which you can get from the allspells.\n\r",ch);
				break;

			case APPLY_BACKSTAB:
			case APPLY_KICK:
			case APPLY_SNEAK:
			case APPLY_HIDE:
			case APPLY_BASH:
			case APPLY_PICK:
			case APPLY_STEAL:
			case APPLY_TRACK:
			case APPLY_FIND_TRAPS:
			case APPLY_RIDE:
				send_to_char("\n\rNote: Modifier will affect % learned of skill.\n\r",ch);
				send_to_char("      Positive values will increase the % learned making the char less likely\n\r      to fail while negative numbers will do the opposite.\n\r",ch);
				break;

			case APPLY_HASTE:
				send_to_char("\n\rNota: Valori positivi = num. attacchi guadagnati, i negativi saranno ignorati.\n\r", ch);
				break;

			case APPLY_SLOW:
				send_to_char("\n\rNote: Positive modifier will halve attacks number, negative will double.\n\r", ch);
				break;

			case APPLY_RACE_SLAYER:
				send_to_char("\n\rNote: Modifier is the race number (see help races)\n\r", ch);
				break;

			case APPLY_MANA_REGEN:
			case APPLY_HIT_REGEN:
			case APPLY_MOVE_REGEN:
				send_to_char("\n\rNote: Modifier will add the point regained from char affected by object.\n\r", ch);
				break;

			case APPLY_MOD_THIRST:
			case APPLY_MOD_HUNGER:
			case APPLY_MOD_DRUNK:
				send_to_char("\n\rNote: Set thirst/hunger/drunk of char to modifier.\n\r", ch);
				break;
		}

		if(bit_mode) {
			ObjSendAffectBitPrompt(ch, affect, update);
		}
		else {
			const bool italian = wants_italian_labels(ch);
			const std::string prompt =
				"\n\r\n\rAffect #" + std::to_string(affect) + " " +
				ObjApplyTypeName(update, italian) +
				" - Enter new Modifier (return for 0): ";
			EditorPrompt(ch, prompt.c_str());
		}
		ChangeAffectMod(ch,"",ENTER_CHECK);
		return;
	}

	{
		/* Numeri mostrati: 1..56 per i primi, 57.. dopo il blocco APPLY_T_*. */
		const bool italian = wants_italian_labels(ch);
		const char** apply_names = italian ? apply_types_ita : apply_types;
		std::vector<EditorChoiceItem> items;
		items.reserve(static_cast<std::size_t>(apply_choice_count));
		for(int i = 0; i < APPLY_SKIP; i++)
		{
			if(i >= APPLY_T_STR && i <= APPLY_T_MANA)
			{
				continue;
			}
			items.push_back(EditorChoiceItem{i > APPLY_T_MANA ? i - 8 : i + 1,
											 apply_names[i]});
		}
		EditorShowChoiceMenuItems(ch, nullptr, items.data(),
								  static_cast<int>(items.size()),
								  EditorChoiceLayout{3, 1, 21});
	}
	if(parsed == EditorBitMenuParse::Invalid)
	{
		EditorBitMenuInvalid(ch, apply_choice_count);
	}

	{
		const bool italian = wants_italian_labels(ch);
		const std::string current = FormatObjAffectSummary(
			ch->specials.objedit->affected[affect - 1].location,
			ch->specials.objedit->affected[affect - 1].modifier, italian);
		const std::string prompt =
			"Affect #" + std::to_string(affect) + " (current: " + current +
			") - Select the apply number or hit enter for the main menu.\n\r--> ";
		EditorPrompt(ch, prompt.c_str());
	}
}

void ChangeAffectMod(struct char_data* ch, const char* arg, int type) {
	signed long update;
	int affect = 1;
	bool skill=FALSE;

	switch(ch->specials.oedit) {
	case CHANGE_AFFECT1_MOD:
		affect = 1;
		break;
	case CHANGE_AFFECT2_MOD:
		affect = 2;
		break;
	case CHANGE_AFFECT3_MOD:
		affect = 3;
		break;
	case CHANGE_AFFECT4_MOD:
		affect = 4;
		break;
	case CHANGE_AFFECT5_MOD:
		affect = 5;
		break;
	}

	if(type == ENTER_CHECK) {
		return;
	}

	{
		const int bit_loc = ch->specials.objedit->affected[affect-1].location;
		const char** bit_names =
			ApplyModifierBitNames(bit_loc, wants_italian_labels(ch));
		if(bit_names != nullptr) {
			/* Invio a vuoto: conferma il valore gia' costruito coi toggle. */
			int bit_index = 0;
			const int nbits = EditorCountNames(bit_names);
			const EditorBitMenuParse parsed = EditorParseBitMenuArg(arg, nbits, &bit_index);
			if(parsed == EditorBitMenuParse::Empty) {
				ch->specials.oedit = CHANGE_OBJ_AFFECTS;
				ChangeObjAffects(ch, "", ENTER_CHECK);
				return;
			}
			std::string err;
			if(parsed == EditorBitMenuParse::Valid) {
				const unsigned long bit = 1UL << bit_index;
				const unsigned long cur = static_cast<unsigned long>(
					static_cast<unsigned>(ch->specials.objedit->affected[affect-1].modifier));
				const int next = static_cast<int>(static_cast<unsigned>(
					EditorToggleBit(cur, bit, ObjApplyBitExclusive(bit_loc))));
				if(edit_listino_accept_obj_mod(ch->specials.objedit, affect - 1, next, err)) {
					ch->specials.objedit->affected[affect-1].modifier = next;
				}
			}
			/* Prima il menu (in VT100 pulisce lo schermo), poi avviso/errore, poi il prompt. */
			ObjShowAffectBitMenu(ch, affect, bit_loc,
								 ch->specials.objedit->affected[affect-1].modifier);
			if(!err.empty()) {
				send_to_char(err.c_str(), ch);
			}
			if(parsed == EditorBitMenuParse::Invalid) {
				EditorBitMenuInvalid(ch, nbits);
			}
			ObjSendAffectBitPrompt(ch, affect, bit_loc);
			return;
		}
	}

	{
		int parsed_mod = 0;
		const int vmin = std::numeric_limits<int>::min();
		const int vmax = std::numeric_limits<int>::max();
		const EditorBitMenuParse ip = EditorParseIntRange(arg, vmin, vmax, &parsed_mod);
		if(ip == EditorBitMenuParse::Invalid) {
			const bool italian = wants_italian_labels(ch);
			const std::string prompt =
				"\n\r\n\rAffect #" + std::to_string(affect) + " " +
				ObjApplyTypeName(ch->specials.objedit->affected[affect-1].location,
								 italian) +
				" - Enter new Modifier (return for 0): ";
			EditorValueRangeInvalid(ch, vmin, vmax, prompt.c_str());
			return;
		}
		/* Invio vuoto = 0, come il prompt "return for 0". */
		update = (ip == EditorBitMenuParse::Valid) ? parsed_mod : 0;
	}

	std::string listino_warn;
	if(!edit_listino_accept_obj_mod(ch->specials.objedit, affect - 1,
									static_cast<int>(update), listino_warn)) {
		send_to_char(listino_warn.c_str(), ch);
		return;
	}

#if 0
	if(update>32000) {
		update=0;
	}

	if(ch->specials.objedit->affected[affect-1].location== APPLY_WEAPON_SPELL ||
			ch->specials.objedit->affected[affect-1].location== APPLY_EAT_SPELL) {
		if(update>=45 && update<=52) {
			skill=TRUE;
		}
		if(update>=120 && update<=127) {
			skill=TRUE;
		}
		if(update>=129 && update<=163) {
			skill=TRUE;
		}
		if(update>=180 && update<=187) {
			skill=TRUE;
		}
		if(skill==TRUE) {
			send_to_char("You must use a spell, not a skill!\n\r"
						 "Setting modifier to 1 (armor spell).\n\r",ch);
			update=1;
		}
	}
#endif

	ch->specials.objedit->affected[affect-1].modifier=update;

	if(skill==TRUE) {
		ch->specials.oedit =  OBJ_HIT_RETURN;
		ObjHitReturn(ch, "", ENTER_CHECK);
		if(!listino_warn.empty()) {
			send_to_char(listino_warn.c_str(), ch);
		}
		return;
	}

	ch->specials.oedit =  CHANGE_OBJ_AFFECTS;
	ChangeObjAffects(ch, "", ENTER_CHECK);
	if(!listino_warn.empty()) {
		send_to_char(listino_warn.c_str(), ch);
	}
	return;
}


void ChangeObjValues(struct char_data* ch, const char* arg, int type) {
	int update = 0;
	int invalid_count = 0;

	if(type != ENTER_CHECK) {
		if(!*arg || (*arg == '\n')) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}

		/* 0 o soli spazi: lista ridisegnata; testo o numero fuori lista:
		 * lista ridisegnata con l'avviso. */
		const EditorBitMenuParse parsed = EditorParseIntRange(arg, 0, 4, &update);
		if(parsed == EditorBitMenuParse::Invalid) {
			invalid_count = 4;
			update = 0;
		}
		else if(parsed == EditorBitMenuParse::Empty) {
			update = 0;
		}

		switch(update) {
		case 0:
			break;
		case 1:
			ch->specials.oedit = CHANGE_OBJ_VALUE1;
			ChangeObjValue(ch, "", ENTER_CHECK);
			return;
			break;
		case 2:
			ch->specials.oedit = CHANGE_OBJ_VALUE2;
			ChangeObjValue(ch, "", ENTER_CHECK);
			return;
			break;
		case 3:
			ch->specials.oedit = CHANGE_OBJ_VALUE3;
			ChangeObjValue(ch, "", ENTER_CHECK);
			return;
			break;
		case 4:
			ch->specials.oedit = CHANGE_OBJ_VALUE4;
			ChangeObjValue(ch, "", ENTER_CHECK);
			return;
			break;
		}

	}


	EditorClear(ch);
	{
		const int typ = ch->specials.objedit->obj_flags.type_flag;
		const bool italian = wants_italian_labels(ch);
		for(int i = 0; i < 4; i++) {
			const int val = ch->specials.objedit->obj_flags.value[i];
			const char* label = ObjValueLabel(typ, i);
			const std::string decoded = FormatObjValueDecoded(typ, i, val, italian);
			std::string line = " " + std::to_string(i + 1) + ") ";
			if(label[0] == '\0' && decoded.empty()) {
				line += std::to_string(val);
			}
			else {
				line += EditorPadRight(std::to_string(val), 8) + " " + label + decoded;
			}
			line += "\n\r";
			EditorSend(ch, line);
		}
	}
	if(invalid_count > 0) {
		EditorBitMenuInvalid(ch, invalid_count);
	}
	EditorPrompt(ch, "\n\rChange object value #(1-4) --> ");
	return;
}


/* "Object value #N (etichetta) - Enter the new value (last value was V)." */
std::string ObjValuePrompt(const struct obj_data* obj, int value) {
	const char* label = ObjValueLabel(obj->obj_flags.type_flag, value);
	std::string prompt = "Object value #" + std::to_string(value + 1);
	if(label[0] != '\0') {
		prompt += std::string(" (") + label + ")";
	}
	prompt += " - Enter the new value (last value was " +
			  std::to_string(obj->obj_flags.value[ value ]) + ").\n\r--> ";
	return prompt;
}

/** Aiuto del value: testo della tabella e, per le scelte, la lista numerata
 *  (EditorShowChoiceMenuItems). Niente prompt: lo mette il chiamante. */
void ObjShowValueHelp(struct char_data* ch, const ObjValueSpec& spec) {
	const std::string text = std::string("\n\r") + spec.help;
	if(spec.kind == ObjValueKind::Choice) {
		std::vector<std::string> labels;
		std::vector<EditorChoiceItem> items;
		ObjValueChoiceItems(spec, labels, items);
		/* VT100: titolo alla riga 2, voci dalla 4; lineare: titolo + elenco. */
		EditorShowChoiceMenuItems(ch, ch->term == VT100 ? text.c_str() : spec.help,
								  items.data(), static_cast<int>(items.size()),
								  EditorChoiceLayout{2, 4, 20});
		return;
	}
	EditorClear(ch);
	EditorSend(ch, text);
	if(spec.kind == ObjValueKind::Spell) {
		EditorSend(ch,
				   "\n\rInserisci il numero o il nome della spell. ? spiega l'uso, "
				   "?prefisso elenca le spell.\n\r");
	}
}

void ChangeObjValue(struct char_data* ch, const char* arg, int type) {
	int value = 0;
	int update = 0;

	switch(ch->specials.oedit) {
	case CHANGE_OBJ_VALUE1:
		value = 0;
		break;
	case CHANGE_OBJ_VALUE2:
		value = 1;
		break;
	case CHANGE_OBJ_VALUE3:
		value = 2;
		break;
	case CHANGE_OBJ_VALUE4:
		value = 3;
		break;
	}

	struct obj_data* const obj = ch->specials.objedit;
	const int type_flag = obj->obj_flags.type_flag;
	const ObjValueSpec& spec = ObjValueSpecFor(type_flag, value);

	if(const char** value_bit_names = ObjValueBits(type_flag, value)) {
		if(type == ENTER_CHECK) {
			ObjShowValueBitMenu(ch, type_flag, value);
			EditorPrompt(ch, "--> ");
			return;
		}
		/* Invio a vuoto: conferma e torna alla lista dei value. */
		int bit_index = 0;
		const int nbits = EditorCountNames(value_bit_names);
		const EditorBitMenuParse parsed = EditorParseBitMenuArg(arg, nbits, &bit_index);
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.oedit = CHANGE_OBJ_VALUES;
			ChangeObjValues(ch, "", ENTER_CHECK);
			return;
		}
		if(parsed == EditorBitMenuParse::Valid) {
			const unsigned long bit = 1UL << bit_index;
			const unsigned long cur = static_cast<unsigned long>(
				static_cast<unsigned>(obj->obj_flags.value[value]));
			obj->obj_flags.value[value] = static_cast<int>(
				static_cast<unsigned>(EditorToggleBit(cur, bit, 0UL)));
		}
		ObjShowValueBitMenu(ch, type_flag, value);
		if(parsed == EditorBitMenuParse::Invalid) {
			EditorBitMenuInvalid(ch, nbits);
		}
		EditorPrompt(ch, "--> ");
		return;
	}

	if(type != ENTER_CHECK) {
		if(spec.kind == ObjValueKind::Spell) {
			if(EditorTrimArg(arg).empty()) {
				ch->specials.oedit = OBJ_MAIN_MENU;
				UpdateObjMenu(ch);
				return;
			}
			ObjParseSpellArg(ch, obj, value, spec, arg);
			return;
		}

		int vmin = 0;
		int vmax = 0;
		ObjValueRange(spec, &vmin, &vmax);
		const EditorBitMenuParse parsed = EditorParseIntRange(arg, vmin, vmax, &update);
		if(parsed == EditorBitMenuParse::Empty) {
			ch->specials.oedit = OBJ_MAIN_MENU;
			UpdateObjMenu(ch);
			return;
		}
		if(parsed == EditorBitMenuParse::Invalid) {
			const std::string prompt = ObjValuePrompt(obj, value);
			if(spec.kind == ObjValueKind::Choice) {
				/* Scelta: prima la lista, poi l'avviso, poi il prompt. */
				ObjShowValueHelp(ch, spec);
				EditorValueRangeInvalid(ch, vmin, vmax, nullptr);
				EditorGoto(ch, 21, 1);
				EditorPrompt(ch, prompt.c_str());
				return;
			}
			EditorValueRangeInvalid(ch, vmin, vmax, prompt.c_str());
			return;
		}

		obj->obj_flags.value[value] = update;
		ch->specials.oedit = CHANGE_OBJ_VALUES;
		ChangeObjValues(ch, "", ENTER_CHECK);
		return;
	}

	ObjShowValueHelp(ch, spec);
	EditorGoto(ch, 21, 1);
	EditorPrompt(ch, ObjValuePrompt(obj, value).c_str());
}



} // namespace

} // namespace Alarmud
