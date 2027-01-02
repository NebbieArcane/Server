/* GENERATED FILE DO NOT TOUCH
 * Generated from /app/shutils/enums.json by code_generator.php */
/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#include "config.hpp"
#include <cstddef>
#include <string>
#include <string_view>
#include "boost/algorithm/string.hpp"
#include "autoenums.hpp"
namespace Alarmud {
namespace G {
e_apply encode_e_apply(std::string s,e_apply fallback) {
	boost::algorithm::to_upper(s);
	if (s == "APPLY_NONE") return APPLY_NONE;
	if (s == "APPLY_STR") return APPLY_STR;
	if (s == "APPLY_DEX") return APPLY_DEX;
	if (s == "APPLY_INT") return APPLY_INT;
	if (s == "APPLY_WIS") return APPLY_WIS;
	if (s == "APPLY_CON") return APPLY_CON;
	if (s == "APPLY_CHR") return APPLY_CHR;
	if (s == "APPLY_SEX") return APPLY_SEX;
	if (s == "APPLY_LEVEL") return APPLY_LEVEL;
	if (s == "APPLY_AGE") return APPLY_AGE;
	if (s == "APPLY_CHAR_WEIGHT") return APPLY_CHAR_WEIGHT;
	if (s == "APPLY_CHAR_HEIGHT") return APPLY_CHAR_HEIGHT;
	if (s == "APPLY_MANA") return APPLY_MANA;
	if (s == "APPLY_HIT") return APPLY_HIT;
	if (s == "APPLY_MOVE") return APPLY_MOVE;
	if (s == "APPLY_GOLD") return APPLY_GOLD;
	if (s == "APPLY_EXP") return APPLY_EXP;
	if (s == "APPLY_AC") return APPLY_AC;
	if (s == "APPLY_HITROLL") return APPLY_HITROLL;
	if (s == "APPLY_DAMROLL") return APPLY_DAMROLL;
	if (s == "APPLY_SAVING_PARA") return APPLY_SAVING_PARA;
	if (s == "APPLY_SAVING_ROD") return APPLY_SAVING_ROD;
	if (s == "APPLY_SAVING_PETRI") return APPLY_SAVING_PETRI;
	if (s == "APPLY_SAVING_BREATH") return APPLY_SAVING_BREATH;
	if (s == "APPLY_SAVING_SPELL") return APPLY_SAVING_SPELL;
	if (s == "APPLY_SAVE_ALL") return APPLY_SAVE_ALL;
	if (s == "APPLY_IMMUNE") return APPLY_IMMUNE;
	if (s == "APPLY_SUSC") return APPLY_SUSC;
	if (s == "APPLY_M_IMMUNE") return APPLY_M_IMMUNE;
	if (s == "APPLY_SPELL") return APPLY_SPELL;
	if (s == "APPLY_WEAPON_SPELL") return APPLY_WEAPON_SPELL;
	if (s == "APPLY_EAT_SPELL") return APPLY_EAT_SPELL;
	if (s == "APPLY_BACKSTAB") return APPLY_BACKSTAB;
	if (s == "APPLY_KICK") return APPLY_KICK;
	if (s == "APPLY_SNEAK") return APPLY_SNEAK;
	if (s == "APPLY_HIDE") return APPLY_HIDE;
	if (s == "APPLY_BASH") return APPLY_BASH;
	if (s == "APPLY_PICK") return APPLY_PICK;
	if (s == "APPLY_STEAL") return APPLY_STEAL;
	if (s == "APPLY_TRACK") return APPLY_TRACK;
	if (s == "APPLY_HITNDAM") return APPLY_HITNDAM;
	if (s == "APPLY_SPELLFAIL") return APPLY_SPELLFAIL;
	if (s == "APPLY_ATTACKS") return APPLY_ATTACKS;
	if (s == "APPLY_HASTE") return APPLY_HASTE;
	if (s == "APPLY_SLOW") return APPLY_SLOW;
	if (s == "APPLY_AFF2") return APPLY_AFF2;
	if (s == "APPLY_FIND_TRAPS") return APPLY_FIND_TRAPS;
	if (s == "APPLY_RIDE") return APPLY_RIDE;
	if (s == "APPLY_RACE_SLAYER") return APPLY_RACE_SLAYER;
	if (s == "APPLY_ALIGN_SLAYER") return APPLY_ALIGN_SLAYER;
	if (s == "APPLY_MANA_REGEN") return APPLY_MANA_REGEN;
	if (s == "APPLY_HIT_REGEN") return APPLY_HIT_REGEN;
	if (s == "APPLY_MOVE_REGEN") return APPLY_MOVE_REGEN;
	if (s == "APPLY_MOD_THIRST") return APPLY_MOD_THIRST;
	if (s == "APPLY_MOD_HUNGER") return APPLY_MOD_HUNGER;
	if (s == "APPLY_MOD_DRUNK") return APPLY_MOD_DRUNK;
	if (s == "APPLY_T_STR") return APPLY_T_STR;
	if (s == "APPLY_T_INT") return APPLY_T_INT;
	if (s == "APPLY_T_DEX") return APPLY_T_DEX;
	if (s == "APPLY_T_WIS") return APPLY_T_WIS;
	if (s == "APPLY_T_CON") return APPLY_T_CON;
	if (s == "APPLY_T_CHR") return APPLY_T_CHR;
	if (s == "APPLY_T_HPS") return APPLY_T_HPS;
	if (s == "APPLY_T_MOVE") return APPLY_T_MOVE;
	if (s == "APPLY_T_MANA") return APPLY_T_MANA;
	if (s == "APPLY_SPELLPOWER") return APPLY_SPELLPOWER;
	if (s == "APPLY_HITNSP") return APPLY_HITNSP;
	if (s == "APPLY_SKIP") return APPLY_SKIP;
	if (s == "APPLY_RESISTANCE") return APPLY_RESISTANCE;
	if (s == "APPLY_RES_FIRE") return APPLY_RES_FIRE;
	if (s == "APPLY_RES_COLD") return APPLY_RES_COLD;
	if (s == "APPLY_RES_LIGHTNING") return APPLY_RES_LIGHTNING;
	if (s == "APPLY_RES_FORCE") return APPLY_RES_FORCE;
	if (s == "APPLY_RES_BLUDGEONING") return APPLY_RES_BLUDGEONING;
	if (s == "APPLY_RES_PIERCING") return APPLY_RES_PIERCING;
	if (s == "APPLY_RES_SLASHING") return APPLY_RES_SLASHING;
	if (s == "APPLY_RES_ACID") return APPLY_RES_ACID;
	if (s == "APPLY_RES_POISON") return APPLY_RES_POISON;
	if (s == "APPLY_RES_NECROTIC") return APPLY_RES_NECROTIC;
	if (s == "APPLY_RES_SLEEP") return APPLY_RES_SLEEP;
	if (s == "APPLY_RES_CHARM") return APPLY_RES_CHARM;
	if (s == "APPLY_RES_HOLD") return APPLY_RES_HOLD;
	if (s == "APPLY_RES_NON_MAGIC") return APPLY_RES_NON_MAGIC;
	if (s == "APPLY_RES_PLUS1") return APPLY_RES_PLUS1;
	if (s == "APPLY_RES_PLUS2") return APPLY_RES_PLUS2;
	if (s == "APPLY_RES_PLUS3") return APPLY_RES_PLUS3;
	if (s == "APPLY_RES_PLUS4") return APPLY_RES_PLUS4;
	if (s == "APPLY_RES_RADIANT") return APPLY_RES_RADIANT;
	if (s == "APPLY_RES_PSYCHIC") return APPLY_RES_PSYCHIC;
	if (s == "APPLY_RES_THUNDER") return APPLY_RES_THUNDER;
	return fallback;
}

std::string translate(const e_apply e) {
	switch(e) {
	case APPLY_NONE:
		return "APPLY_NONE";
	case APPLY_STR:
		return "APPLY_STR";
	case APPLY_DEX:
		return "APPLY_DEX";
	case APPLY_INT:
		return "APPLY_INT";
	case APPLY_WIS:
		return "APPLY_WIS";
	case APPLY_CON:
		return "APPLY_CON";
	case APPLY_CHR:
		return "APPLY_CHR";
	case APPLY_SEX:
		return "APPLY_SEX";
	case APPLY_LEVEL:
		return "APPLY_LEVEL";
	case APPLY_AGE:
		return "APPLY_AGE";
	case APPLY_CHAR_WEIGHT:
		return "APPLY_CHAR_WEIGHT";
	case APPLY_CHAR_HEIGHT:
		return "APPLY_CHAR_HEIGHT";
	case APPLY_MANA:
		return "APPLY_MANA";
	case APPLY_HIT:
		return "APPLY_HIT";
	case APPLY_MOVE:
		return "APPLY_MOVE";
	case APPLY_GOLD:
		return "APPLY_GOLD";
	case APPLY_EXP:
		return "APPLY_EXP";
	case APPLY_AC:
		return "APPLY_AC";
	case APPLY_HITROLL:
		return "APPLY_HITROLL";
	case APPLY_DAMROLL:
		return "APPLY_DAMROLL";
	case APPLY_SAVING_PARA:
		return "APPLY_SAVING_PARA";
	case APPLY_SAVING_ROD:
		return "APPLY_SAVING_ROD";
	case APPLY_SAVING_PETRI:
		return "APPLY_SAVING_PETRI";
	case APPLY_SAVING_BREATH:
		return "APPLY_SAVING_BREATH";
	case APPLY_SAVING_SPELL:
		return "APPLY_SAVING_SPELL";
	case APPLY_SAVE_ALL:
		return "APPLY_SAVE_ALL";
	case APPLY_IMMUNE:
		return "APPLY_IMMUNE";
	case APPLY_SUSC:
		return "APPLY_SUSC";
	case APPLY_M_IMMUNE:
		return "APPLY_M_IMMUNE";
	case APPLY_SPELL:
		return "APPLY_SPELL";
	case APPLY_WEAPON_SPELL:
		return "APPLY_WEAPON_SPELL";
	case APPLY_EAT_SPELL:
		return "APPLY_EAT_SPELL";
	case APPLY_BACKSTAB:
		return "APPLY_BACKSTAB";
	case APPLY_KICK:
		return "APPLY_KICK";
	case APPLY_SNEAK:
		return "APPLY_SNEAK";
	case APPLY_HIDE:
		return "APPLY_HIDE";
	case APPLY_BASH:
		return "APPLY_BASH";
	case APPLY_PICK:
		return "APPLY_PICK";
	case APPLY_STEAL:
		return "APPLY_STEAL";
	case APPLY_TRACK:
		return "APPLY_TRACK";
	case APPLY_HITNDAM:
		return "APPLY_HITNDAM";
	case APPLY_SPELLFAIL:
		return "APPLY_SPELLFAIL";
	case APPLY_ATTACKS:
		return "APPLY_ATTACKS";
	case APPLY_HASTE:
		return "APPLY_HASTE";
	case APPLY_SLOW:
		return "APPLY_SLOW";
	case APPLY_AFF2:
		return "APPLY_AFF2";
	case APPLY_FIND_TRAPS:
		return "APPLY_FIND_TRAPS";
	case APPLY_RIDE:
		return "APPLY_RIDE";
	case APPLY_RACE_SLAYER:
		return "APPLY_RACE_SLAYER";
	case APPLY_ALIGN_SLAYER:
		return "APPLY_ALIGN_SLAYER";
	case APPLY_MANA_REGEN:
		return "APPLY_MANA_REGEN";
	case APPLY_HIT_REGEN:
		return "APPLY_HIT_REGEN";
	case APPLY_MOVE_REGEN:
		return "APPLY_MOVE_REGEN";
	case APPLY_MOD_THIRST:
		return "APPLY_MOD_THIRST";
	case APPLY_MOD_HUNGER:
		return "APPLY_MOD_HUNGER";
	case APPLY_MOD_DRUNK:
		return "APPLY_MOD_DRUNK";
	case APPLY_T_STR:
		return "APPLY_T_STR";
	case APPLY_T_INT:
		return "APPLY_T_INT";
	case APPLY_T_DEX:
		return "APPLY_T_DEX";
	case APPLY_T_WIS:
		return "APPLY_T_WIS";
	case APPLY_T_CON:
		return "APPLY_T_CON";
	case APPLY_T_CHR:
		return "APPLY_T_CHR";
	case APPLY_T_HPS:
		return "APPLY_T_HPS";
	case APPLY_T_MOVE:
		return "APPLY_T_MOVE";
	case APPLY_T_MANA:
		return "APPLY_T_MANA";
	case APPLY_SPELLPOWER:
		return "APPLY_SPELLPOWER";
	case APPLY_HITNSP:
		return "APPLY_HITNSP";
	case APPLY_SKIP:
		return "APPLY_SKIP";
	case APPLY_RESISTANCE:
		return "APPLY_RESISTANCE";
	case APPLY_RES_FIRE:
		return "APPLY_RES_FIRE";
	case APPLY_RES_COLD:
		return "APPLY_RES_COLD";
	case APPLY_RES_LIGHTNING:
		return "APPLY_RES_LIGHTNING";
	case APPLY_RES_FORCE:
		return "APPLY_RES_FORCE";
	case APPLY_RES_BLUDGEONING:
		return "APPLY_RES_BLUDGEONING";
	case APPLY_RES_PIERCING:
		return "APPLY_RES_PIERCING";
	case APPLY_RES_SLASHING:
		return "APPLY_RES_SLASHING";
	case APPLY_RES_ACID:
		return "APPLY_RES_ACID";
	case APPLY_RES_POISON:
		return "APPLY_RES_POISON";
	case APPLY_RES_NECROTIC:
		return "APPLY_RES_NECROTIC";
	case APPLY_RES_SLEEP:
		return "APPLY_RES_SLEEP";
	case APPLY_RES_CHARM:
		return "APPLY_RES_CHARM";
	case APPLY_RES_HOLD:
		return "APPLY_RES_HOLD";
	case APPLY_RES_NON_MAGIC:
		return "APPLY_RES_NON_MAGIC";
	case APPLY_RES_PLUS1:
		return "APPLY_RES_PLUS1";
	case APPLY_RES_PLUS2:
		return "APPLY_RES_PLUS2";
	case APPLY_RES_PLUS3:
		return "APPLY_RES_PLUS3";
	case APPLY_RES_PLUS4:
		return "APPLY_RES_PLUS4";
	case APPLY_RES_RADIANT:
		return "APPLY_RES_RADIANT";
	case APPLY_RES_PSYCHIC:
		return "APPLY_RES_PSYCHIC";
	case APPLY_RES_THUNDER:
		return "APPLY_RES_THUNDER";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_apply value) {
	switch(value) {
		case APPLY_NONE:
		case APPLY_STR:
		case APPLY_DEX:
		case APPLY_INT:
		case APPLY_WIS:
		case APPLY_CON:
		case APPLY_CHR:
		case APPLY_SEX:
		case APPLY_LEVEL:
		case APPLY_AGE:
		case APPLY_CHAR_WEIGHT:
		case APPLY_CHAR_HEIGHT:
		case APPLY_MANA:
		case APPLY_HIT:
		case APPLY_MOVE:
		case APPLY_GOLD:
		case APPLY_EXP:
		case APPLY_AC:
		case APPLY_HITROLL:
		case APPLY_DAMROLL:
		case APPLY_SAVING_PARA:
		case APPLY_SAVING_ROD:
		case APPLY_SAVING_PETRI:
		case APPLY_SAVING_BREATH:
		case APPLY_SAVING_SPELL:
		case APPLY_SAVE_ALL:
		case APPLY_IMMUNE:
		case APPLY_SUSC:
		case APPLY_M_IMMUNE:
		case APPLY_SPELL:
		case APPLY_WEAPON_SPELL:
		case APPLY_EAT_SPELL:
		case APPLY_BACKSTAB:
		case APPLY_KICK:
		case APPLY_SNEAK:
		case APPLY_HIDE:
		case APPLY_BASH:
		case APPLY_PICK:
		case APPLY_STEAL:
		case APPLY_TRACK:
		case APPLY_HITNDAM:
		case APPLY_SPELLFAIL:
		case APPLY_ATTACKS:
		case APPLY_HASTE:
		case APPLY_SLOW:
		case APPLY_AFF2:
		case APPLY_FIND_TRAPS:
		case APPLY_RIDE:
		case APPLY_RACE_SLAYER:
		case APPLY_ALIGN_SLAYER:
		case APPLY_MANA_REGEN:
		case APPLY_HIT_REGEN:
		case APPLY_MOVE_REGEN:
		case APPLY_MOD_THIRST:
		case APPLY_MOD_HUNGER:
		case APPLY_MOD_DRUNK:
		case APPLY_T_STR:
		case APPLY_T_INT:
		case APPLY_T_DEX:
		case APPLY_T_WIS:
		case APPLY_T_CON:
		case APPLY_T_CHR:
		case APPLY_T_HPS:
		case APPLY_T_MOVE:
		case APPLY_T_MANA:
		case APPLY_SPELLPOWER:
		case APPLY_HITNSP:
		case APPLY_SKIP:
		case APPLY_RESISTANCE:
		case APPLY_RES_FIRE:
		case APPLY_RES_COLD:
		case APPLY_RES_LIGHTNING:
		case APPLY_RES_FORCE:
		case APPLY_RES_BLUDGEONING:
		case APPLY_RES_PIERCING:
		case APPLY_RES_SLASHING:
		case APPLY_RES_ACID:
		case APPLY_RES_POISON:
		case APPLY_RES_NECROTIC:
		case APPLY_RES_SLEEP:
		case APPLY_RES_CHARM:
		case APPLY_RES_HOLD:
		case APPLY_RES_NON_MAGIC:
		case APPLY_RES_PLUS1:
		case APPLY_RES_PLUS2:
		case APPLY_RES_PLUS3:
		case APPLY_RES_PLUS4:
		case APPLY_RES_RADIANT:
		case APPLY_RES_PSYCHIC:
		case APPLY_RES_THUNDER:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_apply value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_class_index encode_e_class_index(std::string s,e_class_index fallback) {
	boost::algorithm::to_upper(s);
	if (s == "MAGE_LEVEL_IND") return MAGE_LEVEL_IND;
	if (s == "CLERIC_LEVEL_IND") return CLERIC_LEVEL_IND;
	if (s == "WARRIOR_LEVEL_IND") return WARRIOR_LEVEL_IND;
	if (s == "THIEF_LEVEL_IND") return THIEF_LEVEL_IND;
	if (s == "DRUID_LEVEL_IND") return DRUID_LEVEL_IND;
	if (s == "MONK_LEVEL_IND") return MONK_LEVEL_IND;
	if (s == "BARBARIAN_LEVEL_IND") return BARBARIAN_LEVEL_IND;
	if (s == "SORCERER_LEVEL_IND") return SORCERER_LEVEL_IND;
	if (s == "PALADIN_LEVEL_IND") return PALADIN_LEVEL_IND;
	if (s == "RANGER_LEVEL_IND") return RANGER_LEVEL_IND;
	if (s == "PSI_LEVEL_IND") return PSI_LEVEL_IND;
	return fallback;
}

std::string translate(const e_class_index e) {
	switch(e) {
	case MAGE_LEVEL_IND:
		return "MAGE_LEVEL_IND";
	case CLERIC_LEVEL_IND:
		return "CLERIC_LEVEL_IND";
	case WARRIOR_LEVEL_IND:
		return "WARRIOR_LEVEL_IND";
	case THIEF_LEVEL_IND:
		return "THIEF_LEVEL_IND";
	case DRUID_LEVEL_IND:
		return "DRUID_LEVEL_IND";
	case MONK_LEVEL_IND:
		return "MONK_LEVEL_IND";
	case BARBARIAN_LEVEL_IND:
		return "BARBARIAN_LEVEL_IND";
	case SORCERER_LEVEL_IND:
		return "SORCERER_LEVEL_IND";
	case PALADIN_LEVEL_IND:
		return "PALADIN_LEVEL_IND";
	case RANGER_LEVEL_IND:
		return "RANGER_LEVEL_IND";
	case PSI_LEVEL_IND:
		return "PSI_LEVEL_IND";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_class_index value) {
	switch(value) {
		case MAGE_LEVEL_IND:
		case CLERIC_LEVEL_IND:
		case WARRIOR_LEVEL_IND:
		case THIEF_LEVEL_IND:
		case DRUID_LEVEL_IND:
		case MONK_LEVEL_IND:
		case BARBARIAN_LEVEL_IND:
		case SORCERER_LEVEL_IND:
		case PALADIN_LEVEL_IND:
		case RANGER_LEVEL_IND:
		case PSI_LEVEL_IND:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_class_index value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_conditions encode_e_conditions(std::string s,e_conditions fallback) {
	boost::algorithm::to_upper(s);
	if (s == "DRUNK") return DRUNK;
	if (s == "FULL") return FULL;
	if (s == "THIRST") return THIRST;
	return fallback;
}

std::string translate(const e_conditions e) {
	switch(e) {
	case DRUNK:
		return "DRUNK";
	case FULL:
		return "FULL";
	case THIRST:
		return "THIRST";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_conditions value) {
	switch(value) {
		case DRUNK:
		case FULL:
		case THIRST:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_conditions value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_connection_types encode_e_connection_types(std::string s,e_connection_types fallback) {
	boost::algorithm::to_upper(s);
	if (s == "CON_PLYNG") return CON_PLYNG;
	if (s == "CON_NME") return CON_NME;
	if (s == "CON_NMECNF") return CON_NMECNF;
	if (s == "CON_PWDNRM") return CON_PWDNRM;
	if (s == "CON_PWDGET") return CON_PWDGET;
	if (s == "CON_PWDCNF") return CON_PWDCNF;
	if (s == "CON_QSEX") return CON_QSEX;
	if (s == "CON_RMOTD") return CON_RMOTD;
	if (s == "CON_SLCT") return CON_SLCT;
	if (s == "CON_EXDSCR") return CON_EXDSCR;
	if (s == "CON_QCLASS") return CON_QCLASS;
	if (s == "CON_LDEAD") return CON_LDEAD;
	if (s == "CON_PWDNEW") return CON_PWDNEW;
	if (s == "CON_PWDNCNF") return CON_PWDNCNF;
	if (s == "CON_WIZLOCK") return CON_WIZLOCK;
	if (s == "CON_QRACE") return CON_QRACE;
	if (s == "CON_RACPAR") return CON_RACPAR;
	if (s == "CON_AUTH") return CON_AUTH;
	if (s == "CON_CITY_CHOICE") return CON_CITY_CHOICE;
	if (s == "CON_STAT_LIST") return CON_STAT_LIST;
	if (s == "CON_QDELETE") return CON_QDELETE;
	if (s == "CON_QDELETE2") return CON_QDELETE2;
	if (s == "CON_STAT_LISTV") return CON_STAT_LISTV;
	if (s == "CON_WMOTD") return CON_WMOTD;
	if (s == "CON_EDITING") return CON_EDITING;
	if (s == "CON_DELETE_ME") return CON_DELETE_ME;
	if (s == "CON_CHECK_MAGE_TYPE") return CON_CHECK_MAGE_TYPE;
	if (s == "CON_OBJ_EDITING") return CON_OBJ_EDITING;
	if (s == "CON_MOB_EDITING") return CON_MOB_EDITING;
	if (s == "CON_RNEWD") return CON_RNEWD;
	if (s == "CON_HELPRACE") return CON_HELPRACE;
	if (s == "CON_ENDHELPRACE") return CON_ENDHELPRACE;
	if (s == "CON_HELPCLASS") return CON_HELPCLASS;
	if (s == "CON_ENDHELPCLASS") return CON_ENDHELPCLASS;
	if (s == "CON_HELPROLL") return CON_HELPROLL;
	if (s == "CON_QROLL") return CON_QROLL;
	if (s == "CON_CONF_ROLL") return CON_CONF_ROLL;
	if (s == "CON_EXTRA2") return CON_EXTRA2;
	if (s == "CON_OBJ_FORGING") return CON_OBJ_FORGING;
	if (s == "CON_ACCOUNT_NAME") return CON_ACCOUNT_NAME;
	if (s == "CON_ACCOUNT_PWD") return CON_ACCOUNT_PWD;
	if (s == "CON_ACCOUNT_TOON") return CON_ACCOUNT_TOON;
	if (s == "CON_REGISTER") return CON_REGISTER;
	if (s == "CON_PWDOK") return CON_PWDOK;
	return fallback;
}

std::string translate(const e_connection_types e) {
	switch(e) {
	case CON_PLYNG:
		return "CON_PLYNG";
	case CON_NME:
		return "CON_NME";
	case CON_NMECNF:
		return "CON_NMECNF";
	case CON_PWDNRM:
		return "CON_PWDNRM";
	case CON_PWDGET:
		return "CON_PWDGET";
	case CON_PWDCNF:
		return "CON_PWDCNF";
	case CON_QSEX:
		return "CON_QSEX";
	case CON_RMOTD:
		return "CON_RMOTD";
	case CON_SLCT:
		return "CON_SLCT";
	case CON_EXDSCR:
		return "CON_EXDSCR";
	case CON_QCLASS:
		return "CON_QCLASS";
	case CON_LDEAD:
		return "CON_LDEAD";
	case CON_PWDNEW:
		return "CON_PWDNEW";
	case CON_PWDNCNF:
		return "CON_PWDNCNF";
	case CON_WIZLOCK:
		return "CON_WIZLOCK";
	case CON_QRACE:
		return "CON_QRACE";
	case CON_RACPAR:
		return "CON_RACPAR";
	case CON_AUTH:
		return "CON_AUTH";
	case CON_CITY_CHOICE:
		return "CON_CITY_CHOICE";
	case CON_STAT_LIST:
		return "CON_STAT_LIST";
	case CON_QDELETE:
		return "CON_QDELETE";
	case CON_QDELETE2:
		return "CON_QDELETE2";
	case CON_STAT_LISTV:
		return "CON_STAT_LISTV";
	case CON_WMOTD:
		return "CON_WMOTD";
	case CON_EDITING:
		return "CON_EDITING";
	case CON_DELETE_ME:
		return "CON_DELETE_ME";
	case CON_CHECK_MAGE_TYPE:
		return "CON_CHECK_MAGE_TYPE";
	case CON_OBJ_EDITING:
		return "CON_OBJ_EDITING";
	case CON_MOB_EDITING:
		return "CON_MOB_EDITING";
	case CON_RNEWD:
		return "CON_RNEWD";
	case CON_HELPRACE:
		return "CON_HELPRACE";
	case CON_ENDHELPRACE:
		return "CON_ENDHELPRACE";
	case CON_HELPCLASS:
		return "CON_HELPCLASS";
	case CON_ENDHELPCLASS:
		return "CON_ENDHELPCLASS";
	case CON_HELPROLL:
		return "CON_HELPROLL";
	case CON_QROLL:
		return "CON_QROLL";
	case CON_CONF_ROLL:
		return "CON_CONF_ROLL";
	case CON_EXTRA2:
		return "CON_EXTRA2";
	case CON_OBJ_FORGING:
		return "CON_OBJ_FORGING";
	case CON_ACCOUNT_NAME:
		return "CON_ACCOUNT_NAME";
	case CON_ACCOUNT_PWD:
		return "CON_ACCOUNT_PWD";
	case CON_ACCOUNT_TOON:
		return "CON_ACCOUNT_TOON";
	case CON_REGISTER:
		return "CON_REGISTER";
	case CON_PWDOK:
		return "CON_PWDOK";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_connection_types value) {
	switch(value) {
		case CON_PLYNG:
		case CON_NME:
		case CON_NMECNF:
		case CON_PWDNRM:
		case CON_PWDGET:
		case CON_PWDCNF:
		case CON_QSEX:
		case CON_RMOTD:
		case CON_SLCT:
		case CON_EXDSCR:
		case CON_QCLASS:
		case CON_LDEAD:
		case CON_PWDNEW:
		case CON_PWDNCNF:
		case CON_WIZLOCK:
		case CON_QRACE:
		case CON_RACPAR:
		case CON_AUTH:
		case CON_CITY_CHOICE:
		case CON_STAT_LIST:
		case CON_QDELETE:
		case CON_QDELETE2:
		case CON_STAT_LISTV:
		case CON_WMOTD:
		case CON_EDITING:
		case CON_DELETE_ME:
		case CON_CHECK_MAGE_TYPE:
		case CON_OBJ_EDITING:
		case CON_MOB_EDITING:
		case CON_RNEWD:
		case CON_HELPRACE:
		case CON_ENDHELPRACE:
		case CON_HELPCLASS:
		case CON_ENDHELPCLASS:
		case CON_HELPROLL:
		case CON_QROLL:
		case CON_CONF_ROLL:
		case CON_EXTRA2:
		case CON_OBJ_FORGING:
		case CON_ACCOUNT_NAME:
		case CON_ACCOUNT_PWD:
		case CON_ACCOUNT_TOON:
		case CON_REGISTER:
		case CON_PWDOK:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_connection_types value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_damage_type encode_e_damage_type(std::string s,e_damage_type fallback) {
	boost::algorithm::to_upper(s);
	if (s == "NO_DAMAGE") return NO_DAMAGE;
	if (s == "FIRE_DAMAGE") return FIRE_DAMAGE;
	if (s == "COLD_DAMAGE") return COLD_DAMAGE;
	if (s == "ELEC_DAMAGE") return ELEC_DAMAGE;
	if (s == "BLOW_DAMAGE") return BLOW_DAMAGE;
	if (s == "ACID_DAMAGE") return ACID_DAMAGE;
	return fallback;
}

std::string translate(const e_damage_type e) {
	switch(e) {
	case NO_DAMAGE:
		return "NO_DAMAGE";
	case FIRE_DAMAGE:
		return "FIRE_DAMAGE";
	case COLD_DAMAGE:
		return "COLD_DAMAGE";
	case ELEC_DAMAGE:
		return "ELEC_DAMAGE";
	case BLOW_DAMAGE:
		return "BLOW_DAMAGE";
	case ACID_DAMAGE:
		return "ACID_DAMAGE";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_damage_type value) {
	switch(value) {
		case NO_DAMAGE:
		case FIRE_DAMAGE:
		case COLD_DAMAGE:
		case ELEC_DAMAGE:
		case BLOW_DAMAGE:
		case ACID_DAMAGE:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_damage_type value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_events encode_e_events(std::string s,e_events fallback) {
	boost::algorithm::to_upper(s);
	if (s == "EVENT_COMMAND") return EVENT_COMMAND;
	if (s == "EVENT_TICK") return EVENT_TICK;
	if (s == "EVENT_DEATH") return EVENT_DEATH;
	if (s == "EVENT_SUMMER") return EVENT_SUMMER;
	if (s == "EVENT_SPRING") return EVENT_SPRING;
	if (s == "EVENT_FALL") return EVENT_FALL;
	if (s == "EVENT_WINTER") return EVENT_WINTER;
	if (s == "EVENT_GATHER") return EVENT_GATHER;
	if (s == "EVENT_ATTACK") return EVENT_ATTACK;
	if (s == "EVENT_FOLLOW") return EVENT_FOLLOW;
	if (s == "EVENT_MONTH") return EVENT_MONTH;
	if (s == "EVENT_BIRTH") return EVENT_BIRTH;
	if (s == "EVENT_FAMINE") return EVENT_FAMINE;
	if (s == "EVENT_DWARVES_STRIKE") return EVENT_DWARVES_STRIKE;
	if (s == "EVENT_END_STRIKE") return EVENT_END_STRIKE;
	if (s == "EVENT_END_FAMINE") return EVENT_END_FAMINE;
	if (s == "EVENT_WEEK") return EVENT_WEEK;
	if (s == "EVENT_GOBLIN_RAID") return EVENT_GOBLIN_RAID;
	if (s == "EVENT_END_GOB_RAID") return EVENT_END_GOB_RAID;
	if (s == "EVENT_FIGHTING") return EVENT_FIGHTING;
	return fallback;
}

std::string translate(const e_events e) {
	switch(e) {
	case EVENT_COMMAND:
		return "EVENT_COMMAND";
	case EVENT_TICK:
		return "EVENT_TICK";
	case EVENT_DEATH:
		return "EVENT_DEATH";
	case EVENT_SUMMER:
		return "EVENT_SUMMER";
	case EVENT_SPRING:
		return "EVENT_SPRING";
	case EVENT_FALL:
		return "EVENT_FALL";
	case EVENT_WINTER:
		return "EVENT_WINTER";
	case EVENT_GATHER:
		return "EVENT_GATHER";
	case EVENT_ATTACK:
		return "EVENT_ATTACK";
	case EVENT_FOLLOW:
		return "EVENT_FOLLOW";
	case EVENT_MONTH:
		return "EVENT_MONTH";
	case EVENT_BIRTH:
		return "EVENT_BIRTH";
	case EVENT_FAMINE:
		return "EVENT_FAMINE";
	case EVENT_DWARVES_STRIKE:
		return "EVENT_DWARVES_STRIKE";
	case EVENT_END_STRIKE:
		return "EVENT_END_STRIKE";
	case EVENT_END_FAMINE:
		return "EVENT_END_FAMINE";
	case EVENT_WEEK:
		return "EVENT_WEEK";
	case EVENT_GOBLIN_RAID:
		return "EVENT_GOBLIN_RAID";
	case EVENT_END_GOB_RAID:
		return "EVENT_END_GOB_RAID";
	case EVENT_FIGHTING:
		return "EVENT_FIGHTING";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_events value) {
	switch(value) {
		case EVENT_COMMAND:
		case EVENT_TICK:
		case EVENT_DEATH:
		case EVENT_SUMMER:
		case EVENT_SPRING:
		case EVENT_FALL:
		case EVENT_WINTER:
		case EVENT_GATHER:
		case EVENT_ATTACK:
		case EVENT_FOLLOW:
		case EVENT_MONTH:
		case EVENT_BIRTH:
		case EVENT_FAMINE:
		case EVENT_DWARVES_STRIKE:
		case EVENT_END_STRIKE:
		case EVENT_END_FAMINE:
		case EVENT_WEEK:
		case EVENT_GOBLIN_RAID:
		case EVENT_END_GOB_RAID:
		case EVENT_FIGHTING:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_events value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_exit_dir encode_e_exit_dir(std::string s,e_exit_dir fallback) {
	boost::algorithm::to_upper(s);
	if (s == "NORTH") return NORTH;
	if (s == "EAST") return EAST;
	if (s == "SOUTH") return SOUTH;
	if (s == "WEST") return WEST;
	if (s == "UP") return UP;
	if (s == "DOWN") return DOWN;
	return fallback;
}

std::string translate(const e_exit_dir e) {
	switch(e) {
	case NORTH:
		return "NORTH";
	case EAST:
		return "EAST";
	case SOUTH:
		return "SOUTH";
	case WEST:
		return "WEST";
	case UP:
		return "UP";
	case DOWN:
		return "DOWN";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_exit_dir value) {
	switch(value) {
		case NORTH:
		case EAST:
		case SOUTH:
		case WEST:
		case UP:
		case DOWN:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_exit_dir value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_find_result encode_e_find_result(std::string s,e_find_result fallback) {
	boost::algorithm::to_upper(s);
	if (s == "FOUND_WATER") return FOUND_WATER;
	if (s == "FOUND_FOOD") return FOUND_FOOD;
	if (s == "FOUND_FOOD0") return FOUND_FOOD0;
	if (s == "FOUND_FOOD1") return FOUND_FOOD1;
	if (s == "FOUND_FOOD2") return FOUND_FOOD2;
	if (s == "FOUND_FOOD3") return FOUND_FOOD3;
	if (s == "FOUND_FOOD4") return FOUND_FOOD4;
	if (s == "FOUND_FOOD5") return FOUND_FOOD5;
	if (s == "FOUND_FOOD6") return FOUND_FOOD6;
	if (s == "FOUND_FOOD7") return FOUND_FOOD7;
	if (s == "FOUND_FOOD8") return FOUND_FOOD8;
	if (s == "FOUND_FOOD9") return FOUND_FOOD9;
	if (s == "FOUND_FOOD10") return FOUND_FOOD10;
	if (s == "FOUND_FOOD11") return FOUND_FOOD11;
	if (s == "FOUND_FOOD12") return FOUND_FOOD12;
	if (s == "FOUND_FOOD13") return FOUND_FOOD13;
	if (s == "FOUND_FOOD14") return FOUND_FOOD14;
	if (s == "FOUND_FOOD15") return FOUND_FOOD15;
	if (s == "FOUND_FOOD16") return FOUND_FOOD16;
	if (s == "FOUND_FOOD17") return FOUND_FOOD17;
	if (s == "FOUND_FOOD18") return FOUND_FOOD18;
	if (s == "FOUND_FOOD19") return FOUND_FOOD19;
	if (s == "FOUND_FOOD20") return FOUND_FOOD20;
	if (s == "FOUND_FOOD21") return FOUND_FOOD21;
	if (s == "FOUND_FOOD22") return FOUND_FOOD22;
	if (s == "FOUND_FOOD23") return FOUND_FOOD23;
	if (s == "FOUND_FOOD24") return FOUND_FOOD24;
	if (s == "FOUND_FOOD25") return FOUND_FOOD25;
	if (s == "FOUND_FOOD26") return FOUND_FOOD26;
	if (s == "FOUND_FOOD27") return FOUND_FOOD27;
	if (s == "FOUND_FOOD28") return FOUND_FOOD28;
	if (s == "FOUND_FOOD29") return FOUND_FOOD29;
	if (s == "FOUND_FOOD30") return FOUND_FOOD30;
	if (s == "FOUND_FOOD31") return FOUND_FOOD31;
	if (s == "FOUND_FOOD32") return FOUND_FOOD32;
	if (s == "FOUND_FOOD33") return FOUND_FOOD33;
	if (s == "FOUND_FOOD34") return FOUND_FOOD34;
	if (s == "FOUND_FOOD35") return FOUND_FOOD35;
	if (s == "FOUND_FOOD36") return FOUND_FOOD36;
	if (s == "FOUND_FOOD37") return FOUND_FOOD37;
	if (s == "FOUND_FOOD38") return FOUND_FOOD38;
	if (s == "FOUND_FOOD39") return FOUND_FOOD39;
	if (s == "FOUND_FOOD40") return FOUND_FOOD40;
	if (s == "FOUND_FOOD41") return FOUND_FOOD41;
	if (s == "FOUND_FOOD42") return FOUND_FOOD42;
	if (s == "FOUND_FOOD43") return FOUND_FOOD43;
	if (s == "FOUND_FOOD44") return FOUND_FOOD44;
	if (s == "FOUND_FOOD45") return FOUND_FOOD45;
	if (s == "FOUND_FOOD46") return FOUND_FOOD46;
	if (s == "FOUND_FOOD47") return FOUND_FOOD47;
	if (s == "FOUND_FOOD48") return FOUND_FOOD48;
	if (s == "FOUND_FOOD49") return FOUND_FOOD49;
	if (s == "FOUND_FOOD50") return FOUND_FOOD50;
	if (s == "FOUND_FOOD51") return FOUND_FOOD51;
	if (s == "FOUND_FOOD52") return FOUND_FOOD52;
	if (s == "FOUND_FOOD53") return FOUND_FOOD53;
	if (s == "FOUND_FOOD54") return FOUND_FOOD54;
	if (s == "FOUND_FOOD55") return FOUND_FOOD55;
	if (s == "FOUND_FOOD56") return FOUND_FOOD56;
	if (s == "FOUND_FOOD57") return FOUND_FOOD57;
	if (s == "FOUND_FOOD58") return FOUND_FOOD58;
	if (s == "FOUND_FOOD59") return FOUND_FOOD59;
	if (s == "FOUND_FOOD60") return FOUND_FOOD60;
	if (s == "FOUND_FOOD61") return FOUND_FOOD61;
	if (s == "FOUND_FOOD62") return FOUND_FOOD62;
	if (s == "FOUND_FOOD63") return FOUND_FOOD63;
	if (s == "FOUND_FOOD64") return FOUND_FOOD64;
	if (s == "FOUND_FOOD65") return FOUND_FOOD65;
	if (s == "FOUND_FOOD66") return FOUND_FOOD66;
	if (s == "FOUND_FOOD67") return FOUND_FOOD67;
	if (s == "FOUND_FOOD68") return FOUND_FOOD68;
	if (s == "FOUND_FOOD69") return FOUND_FOOD69;
	return fallback;
}

std::string translate(const e_find_result e) {
	switch(e) {
	case FOUND_WATER:
		return "FOUND_WATER";
	case FOUND_FOOD:
		return "FOUND_FOOD";
	case FOUND_FOOD0:
		return "FOUND_FOOD0";
	case FOUND_FOOD1:
		return "FOUND_FOOD1";
	case FOUND_FOOD2:
		return "FOUND_FOOD2";
	case FOUND_FOOD3:
		return "FOUND_FOOD3";
	case FOUND_FOOD4:
		return "FOUND_FOOD4";
	case FOUND_FOOD5:
		return "FOUND_FOOD5";
	case FOUND_FOOD6:
		return "FOUND_FOOD6";
	case FOUND_FOOD7:
		return "FOUND_FOOD7";
	case FOUND_FOOD8:
		return "FOUND_FOOD8";
	case FOUND_FOOD9:
		return "FOUND_FOOD9";
	case FOUND_FOOD10:
		return "FOUND_FOOD10";
	case FOUND_FOOD11:
		return "FOUND_FOOD11";
	case FOUND_FOOD12:
		return "FOUND_FOOD12";
	case FOUND_FOOD13:
		return "FOUND_FOOD13";
	case FOUND_FOOD14:
		return "FOUND_FOOD14";
	case FOUND_FOOD15:
		return "FOUND_FOOD15";
	case FOUND_FOOD16:
		return "FOUND_FOOD16";
	case FOUND_FOOD17:
		return "FOUND_FOOD17";
	case FOUND_FOOD18:
		return "FOUND_FOOD18";
	case FOUND_FOOD19:
		return "FOUND_FOOD19";
	case FOUND_FOOD20:
		return "FOUND_FOOD20";
	case FOUND_FOOD21:
		return "FOUND_FOOD21";
	case FOUND_FOOD22:
		return "FOUND_FOOD22";
	case FOUND_FOOD23:
		return "FOUND_FOOD23";
	case FOUND_FOOD24:
		return "FOUND_FOOD24";
	case FOUND_FOOD25:
		return "FOUND_FOOD25";
	case FOUND_FOOD26:
		return "FOUND_FOOD26";
	case FOUND_FOOD27:
		return "FOUND_FOOD27";
	case FOUND_FOOD28:
		return "FOUND_FOOD28";
	case FOUND_FOOD29:
		return "FOUND_FOOD29";
	case FOUND_FOOD30:
		return "FOUND_FOOD30";
	case FOUND_FOOD31:
		return "FOUND_FOOD31";
	case FOUND_FOOD32:
		return "FOUND_FOOD32";
	case FOUND_FOOD33:
		return "FOUND_FOOD33";
	case FOUND_FOOD34:
		return "FOUND_FOOD34";
	case FOUND_FOOD35:
		return "FOUND_FOOD35";
	case FOUND_FOOD36:
		return "FOUND_FOOD36";
	case FOUND_FOOD37:
		return "FOUND_FOOD37";
	case FOUND_FOOD38:
		return "FOUND_FOOD38";
	case FOUND_FOOD39:
		return "FOUND_FOOD39";
	case FOUND_FOOD40:
		return "FOUND_FOOD40";
	case FOUND_FOOD41:
		return "FOUND_FOOD41";
	case FOUND_FOOD42:
		return "FOUND_FOOD42";
	case FOUND_FOOD43:
		return "FOUND_FOOD43";
	case FOUND_FOOD44:
		return "FOUND_FOOD44";
	case FOUND_FOOD45:
		return "FOUND_FOOD45";
	case FOUND_FOOD46:
		return "FOUND_FOOD46";
	case FOUND_FOOD47:
		return "FOUND_FOOD47";
	case FOUND_FOOD48:
		return "FOUND_FOOD48";
	case FOUND_FOOD49:
		return "FOUND_FOOD49";
	case FOUND_FOOD50:
		return "FOUND_FOOD50";
	case FOUND_FOOD51:
		return "FOUND_FOOD51";
	case FOUND_FOOD52:
		return "FOUND_FOOD52";
	case FOUND_FOOD53:
		return "FOUND_FOOD53";
	case FOUND_FOOD54:
		return "FOUND_FOOD54";
	case FOUND_FOOD55:
		return "FOUND_FOOD55";
	case FOUND_FOOD56:
		return "FOUND_FOOD56";
	case FOUND_FOOD57:
		return "FOUND_FOOD57";
	case FOUND_FOOD58:
		return "FOUND_FOOD58";
	case FOUND_FOOD59:
		return "FOUND_FOOD59";
	case FOUND_FOOD60:
		return "FOUND_FOOD60";
	case FOUND_FOOD61:
		return "FOUND_FOOD61";
	case FOUND_FOOD62:
		return "FOUND_FOOD62";
	case FOUND_FOOD63:
		return "FOUND_FOOD63";
	case FOUND_FOOD64:
		return "FOUND_FOOD64";
	case FOUND_FOOD65:
		return "FOUND_FOOD65";
	case FOUND_FOOD66:
		return "FOUND_FOOD66";
	case FOUND_FOOD67:
		return "FOUND_FOOD67";
	case FOUND_FOOD68:
		return "FOUND_FOOD68";
	case FOUND_FOOD69:
		return "FOUND_FOOD69";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_find_result value) {
	switch(value) {
		case FOUND_WATER:
		case FOUND_FOOD:
		case FOUND_FOOD0:
		case FOUND_FOOD1:
		case FOUND_FOOD2:
		case FOUND_FOOD3:
		case FOUND_FOOD4:
		case FOUND_FOOD5:
		case FOUND_FOOD6:
		case FOUND_FOOD7:
		case FOUND_FOOD8:
		case FOUND_FOOD9:
		case FOUND_FOOD10:
		case FOUND_FOOD11:
		case FOUND_FOOD12:
		case FOUND_FOOD13:
		case FOUND_FOOD14:
		case FOUND_FOOD15:
		case FOUND_FOOD16:
		case FOUND_FOOD17:
		case FOUND_FOOD18:
		case FOUND_FOOD19:
		case FOUND_FOOD20:
		case FOUND_FOOD21:
		case FOUND_FOOD22:
		case FOUND_FOOD23:
		case FOUND_FOOD24:
		case FOUND_FOOD25:
		case FOUND_FOOD26:
		case FOUND_FOOD27:
		case FOUND_FOOD28:
		case FOUND_FOOD29:
		case FOUND_FOOD30:
		case FOUND_FOOD31:
		case FOUND_FOOD32:
		case FOUND_FOOD33:
		case FOUND_FOOD34:
		case FOUND_FOOD35:
		case FOUND_FOOD36:
		case FOUND_FOOD37:
		case FOUND_FOOD38:
		case FOUND_FOOD39:
		case FOUND_FOOD40:
		case FOUND_FOOD41:
		case FOUND_FOOD42:
		case FOUND_FOOD43:
		case FOUND_FOOD44:
		case FOUND_FOOD45:
		case FOUND_FOOD46:
		case FOUND_FOOD47:
		case FOUND_FOOD48:
		case FOUND_FOOD49:
		case FOUND_FOOD50:
		case FOUND_FOOD51:
		case FOUND_FOOD52:
		case FOUND_FOOD53:
		case FOUND_FOOD54:
		case FOUND_FOOD55:
		case FOUND_FOOD56:
		case FOUND_FOOD57:
		case FOUND_FOOD58:
		case FOUND_FOOD59:
		case FOUND_FOOD60:
		case FOUND_FOOD61:
		case FOUND_FOOD62:
		case FOUND_FOOD63:
		case FOUND_FOOD64:
		case FOUND_FOOD65:
		case FOUND_FOOD66:
		case FOUND_FOOD67:
		case FOUND_FOOD68:
		case FOUND_FOOD69:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_find_result value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_item_type encode_e_item_type(std::string s,e_item_type fallback) {
	boost::algorithm::to_upper(s);
	if (s == "ITEM_NONE") return ITEM_NONE;
	if (s == "ITEM_LIGHT") return ITEM_LIGHT;
	if (s == "ITEM_SCROLL") return ITEM_SCROLL;
	if (s == "ITEM_WAND") return ITEM_WAND;
	if (s == "ITEM_STAFF") return ITEM_STAFF;
	if (s == "ITEM_WEAPON") return ITEM_WEAPON;
	if (s == "ITEM_FIREWEAPON") return ITEM_FIREWEAPON;
	if (s == "ITEM_MISSILE") return ITEM_MISSILE;
	if (s == "ITEM_TREASURE") return ITEM_TREASURE;
	if (s == "ITEM_ARMOR") return ITEM_ARMOR;
	if (s == "ITEM_POTION") return ITEM_POTION;
	if (s == "ITEM_WORN") return ITEM_WORN;
	if (s == "ITEM_OTHER") return ITEM_OTHER;
	if (s == "ITEM_TRASH") return ITEM_TRASH;
	if (s == "ITEM_TRAP") return ITEM_TRAP;
	if (s == "ITEM_CONTAINER") return ITEM_CONTAINER;
	if (s == "ITEM_NOTE") return ITEM_NOTE;
	if (s == "ITEM_DRINKCON") return ITEM_DRINKCON;
	if (s == "ITEM_KEY") return ITEM_KEY;
	if (s == "ITEM_FOOD") return ITEM_FOOD;
	if (s == "ITEM_MONEY") return ITEM_MONEY;
	if (s == "ITEM_PEN") return ITEM_PEN;
	if (s == "ITEM_BOAT") return ITEM_BOAT;
	if (s == "ITEM_AUDIO") return ITEM_AUDIO;
	if (s == "ITEM_BOARD") return ITEM_BOARD;
	if (s == "ITEM_TREE") return ITEM_TREE;
	if (s == "ITEM_ROCK") return ITEM_ROCK;
	if (s == "ITEM_M_GEM") return ITEM_M_GEM;
	if (s == "ITEM_M_MINERAL") return ITEM_M_MINERAL;
	if (s == "ITEM_BAR") return ITEM_BAR;
	if (s == "ITEM_JEWEL") return ITEM_JEWEL;
	if (s == "ITEM_CLAN_SYMBOL") return ITEM_CLAN_SYMBOL;
	return fallback;
}

std::string translate(const e_item_type e) {
	switch(e) {
	case ITEM_NONE:
		return "ITEM_NONE";
	case ITEM_LIGHT:
		return "ITEM_LIGHT";
	case ITEM_SCROLL:
		return "ITEM_SCROLL";
	case ITEM_WAND:
		return "ITEM_WAND";
	case ITEM_STAFF:
		return "ITEM_STAFF";
	case ITEM_WEAPON:
		return "ITEM_WEAPON";
	case ITEM_FIREWEAPON:
		return "ITEM_FIREWEAPON";
	case ITEM_MISSILE:
		return "ITEM_MISSILE";
	case ITEM_TREASURE:
		return "ITEM_TREASURE";
	case ITEM_ARMOR:
		return "ITEM_ARMOR";
	case ITEM_POTION:
		return "ITEM_POTION";
	case ITEM_WORN:
		return "ITEM_WORN";
	case ITEM_OTHER:
		return "ITEM_OTHER";
	case ITEM_TRASH:
		return "ITEM_TRASH";
	case ITEM_TRAP:
		return "ITEM_TRAP";
	case ITEM_CONTAINER:
		return "ITEM_CONTAINER";
	case ITEM_NOTE:
		return "ITEM_NOTE";
	case ITEM_DRINKCON:
		return "ITEM_DRINKCON";
	case ITEM_KEY:
		return "ITEM_KEY";
	case ITEM_FOOD:
		return "ITEM_FOOD";
	case ITEM_MONEY:
		return "ITEM_MONEY";
	case ITEM_PEN:
		return "ITEM_PEN";
	case ITEM_BOAT:
		return "ITEM_BOAT";
	case ITEM_AUDIO:
		return "ITEM_AUDIO";
	case ITEM_BOARD:
		return "ITEM_BOARD";
	case ITEM_TREE:
		return "ITEM_TREE";
	case ITEM_ROCK:
		return "ITEM_ROCK";
	case ITEM_M_GEM:
		return "ITEM_M_GEM";
	case ITEM_M_MINERAL:
		return "ITEM_M_MINERAL";
	case ITEM_BAR:
		return "ITEM_BAR";
	case ITEM_JEWEL:
		return "ITEM_JEWEL";
	case ITEM_CLAN_SYMBOL:
		return "ITEM_CLAN_SYMBOL";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_item_type value) {
	switch(value) {
		case ITEM_NONE:
		case ITEM_LIGHT:
		case ITEM_SCROLL:
		case ITEM_WAND:
		case ITEM_STAFF:
		case ITEM_WEAPON:
		case ITEM_FIREWEAPON:
		case ITEM_MISSILE:
		case ITEM_TREASURE:
		case ITEM_ARMOR:
		case ITEM_POTION:
		case ITEM_WORN:
		case ITEM_OTHER:
		case ITEM_TRASH:
		case ITEM_TRAP:
		case ITEM_CONTAINER:
		case ITEM_NOTE:
		case ITEM_DRINKCON:
		case ITEM_KEY:
		case ITEM_FOOD:
		case ITEM_MONEY:
		case ITEM_PEN:
		case ITEM_BOAT:
		case ITEM_AUDIO:
		case ITEM_BOARD:
		case ITEM_TREE:
		case ITEM_ROCK:
		case ITEM_M_GEM:
		case ITEM_M_MINERAL:
		case ITEM_BAR:
		case ITEM_JEWEL:
		case ITEM_CLAN_SYMBOL:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_item_type value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_liquids encode_e_liquids(std::string s,e_liquids fallback) {
	boost::algorithm::to_upper(s);
	if (s == "LIQ_WATER") return LIQ_WATER;
	if (s == "LIQ_BEER") return LIQ_BEER;
	if (s == "LIQ_WINE") return LIQ_WINE;
	if (s == "LIQ_ALE") return LIQ_ALE;
	if (s == "LIQ_DARKALE") return LIQ_DARKALE;
	if (s == "LIQ_WHISKY") return LIQ_WHISKY;
	if (s == "LIQ_LEMONADE") return LIQ_LEMONADE;
	if (s == "LIQ_FIREBRT") return LIQ_FIREBRT;
	if (s == "LIQ_LOCALSPC") return LIQ_LOCALSPC;
	if (s == "LIQ_SLIME") return LIQ_SLIME;
	if (s == "LIQ_MILK") return LIQ_MILK;
	if (s == "LIQ_TEA") return LIQ_TEA;
	if (s == "LIQ_COFFE") return LIQ_COFFE;
	if (s == "LIQ_BLOOD") return LIQ_BLOOD;
	if (s == "LIQ_SALTWATER") return LIQ_SALTWATER;
	if (s == "LIQ_COKE") return LIQ_COKE;
	return fallback;
}

std::string translate(const e_liquids e) {
	switch(e) {
	case LIQ_WATER:
		return "LIQ_WATER";
	case LIQ_BEER:
		return "LIQ_BEER";
	case LIQ_WINE:
		return "LIQ_WINE";
	case LIQ_ALE:
		return "LIQ_ALE";
	case LIQ_DARKALE:
		return "LIQ_DARKALE";
	case LIQ_WHISKY:
		return "LIQ_WHISKY";
	case LIQ_LEMONADE:
		return "LIQ_LEMONADE";
	case LIQ_FIREBRT:
		return "LIQ_FIREBRT";
	case LIQ_LOCALSPC:
		return "LIQ_LOCALSPC";
	case LIQ_SLIME:
		return "LIQ_SLIME";
	case LIQ_MILK:
		return "LIQ_MILK";
	case LIQ_TEA:
		return "LIQ_TEA";
	case LIQ_COFFE:
		return "LIQ_COFFE";
	case LIQ_BLOOD:
		return "LIQ_BLOOD";
	case LIQ_SALTWATER:
		return "LIQ_SALTWATER";
	case LIQ_COKE:
		return "LIQ_COKE";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_liquids value) {
	switch(value) {
		case LIQ_WATER:
		case LIQ_BEER:
		case LIQ_WINE:
		case LIQ_ALE:
		case LIQ_DARKALE:
		case LIQ_WHISKY:
		case LIQ_LEMONADE:
		case LIQ_FIREBRT:
		case LIQ_LOCALSPC:
		case LIQ_SLIME:
		case LIQ_MILK:
		case LIQ_TEA:
		case LIQ_COFFE:
		case LIQ_BLOOD:
		case LIQ_SALTWATER:
		case LIQ_COKE:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_liquids value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_log_levels encode_e_log_levels(std::string s,e_log_levels fallback) {
	boost::algorithm::to_upper(s);
	if (s == "LOG_ALWAYS") return LOG_ALWAYS;
	if (s == "LOG_SYSERR") return LOG_SYSERR;
	if (s == "LOG_CHECK") return LOG_CHECK;
	if (s == "LOG_PLAYERS") return LOG_PLAYERS;
	if (s == "LOG_MOBILES") return LOG_MOBILES;
	if (s == "LOG_CONNECT") return LOG_CONNECT;
	if (s == "LOG_ERROR") return LOG_ERROR;
	if (s == "LOG_WHO") return LOG_WHO;
	if (s == "LOG_SAVE") return LOG_SAVE;
	if (s == "LOG_MAIL") return LOG_MAIL;
	if (s == "LOG_RANK") return LOG_RANK;
	if (s == "LOG_WORLD") return LOG_WORLD;
	if (s == "LOG_QUERY") return LOG_QUERY;
	return fallback;
}

std::string translate(const e_log_levels e) {
	switch(e) {
	case LOG_ALWAYS:
		return "LOG_ALWAYS";
	case LOG_SYSERR:
		return "LOG_SYSERR";
	case LOG_CHECK:
		return "LOG_CHECK";
	case LOG_PLAYERS:
		return "LOG_PLAYERS";
	case LOG_MOBILES:
		return "LOG_MOBILES";
	case LOG_CONNECT:
		return "LOG_CONNECT";
	case LOG_ERROR:
		return "LOG_ERROR";
	case LOG_WHO:
		return "LOG_WHO";
	case LOG_SAVE:
		return "LOG_SAVE";
	case LOG_MAIL:
		return "LOG_MAIL";
	case LOG_RANK:
		return "LOG_RANK";
	case LOG_WORLD:
		return "LOG_WORLD";
	case LOG_QUERY:
		return "LOG_QUERY";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_log_levels value) {
	switch(value) {
		case LOG_ALWAYS:
		case LOG_SYSERR:
		case LOG_CHECK:
		case LOG_PLAYERS:
		case LOG_MOBILES:
		case LOG_CONNECT:
		case LOG_ERROR:
		case LOG_WHO:
		case LOG_SAVE:
		case LOG_MAIL:
		case LOG_RANK:
		case LOG_WORLD:
		case LOG_QUERY:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_log_levels value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_opinion_op encode_e_opinion_op(std::string s,e_opinion_op fallback) {
	boost::algorithm::to_upper(s);
	if (s == "OP_NONE") return OP_NONE;
	if (s == "OP_SEX") return OP_SEX;
	if (s == "OP_RACE") return OP_RACE;
	if (s == "OP_CHAR") return OP_CHAR;
	if (s == "OP_CLASS") return OP_CLASS;
	if (s == "OP_EVIL") return OP_EVIL;
	if (s == "OP_GOOD") return OP_GOOD;
	if (s == "OP_VNUM") return OP_VNUM;
	return fallback;
}

std::string translate(const e_opinion_op e) {
	switch(e) {
	case OP_NONE:
		return "OP_NONE";
	case OP_SEX:
		return "OP_SEX";
	case OP_RACE:
		return "OP_RACE";
	case OP_CHAR:
		return "OP_CHAR";
	case OP_CLASS:
		return "OP_CLASS";
	case OP_EVIL:
		return "OP_EVIL";
	case OP_GOOD:
		return "OP_GOOD";
	case OP_VNUM:
		return "OP_VNUM";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_opinion_op value) {
	switch(value) {
		case OP_NONE:
		case OP_SEX:
		case OP_RACE:
		case OP_CHAR:
		case OP_CLASS:
		case OP_EVIL:
		case OP_GOOD:
		case OP_VNUM:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_opinion_op value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_positions encode_e_positions(std::string s,e_positions fallback) {
	boost::algorithm::to_upper(s);
	if (s == "POSITION_DEAD") return POSITION_DEAD;
	if (s == "POSITION_MORTALLYW") return POSITION_MORTALLYW;
	if (s == "POSITION_INCAP") return POSITION_INCAP;
	if (s == "POSITION_STUNNED") return POSITION_STUNNED;
	if (s == "POSITION_SLEEPING") return POSITION_SLEEPING;
	if (s == "POSITION_RESTING") return POSITION_RESTING;
	if (s == "POSITION_SITTING") return POSITION_SITTING;
	if (s == "POSITION_FIGHTING") return POSITION_FIGHTING;
	if (s == "POSITION_STANDING") return POSITION_STANDING;
	if (s == "POSITION_MOUNTED") return POSITION_MOUNTED;
	return fallback;
}

std::string translate(const e_positions e) {
	switch(e) {
	case POSITION_DEAD:
		return "POSITION_DEAD";
	case POSITION_MORTALLYW:
		return "POSITION_MORTALLYW";
	case POSITION_INCAP:
		return "POSITION_INCAP";
	case POSITION_STUNNED:
		return "POSITION_STUNNED";
	case POSITION_SLEEPING:
		return "POSITION_SLEEPING";
	case POSITION_RESTING:
		return "POSITION_RESTING";
	case POSITION_SITTING:
		return "POSITION_SITTING";
	case POSITION_FIGHTING:
		return "POSITION_FIGHTING";
	case POSITION_STANDING:
		return "POSITION_STANDING";
	case POSITION_MOUNTED:
		return "POSITION_MOUNTED";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_positions value) {
	switch(value) {
		case POSITION_DEAD:
		case POSITION_MORTALLYW:
		case POSITION_INCAP:
		case POSITION_STUNNED:
		case POSITION_SLEEPING:
		case POSITION_RESTING:
		case POSITION_SITTING:
		case POSITION_FIGHTING:
		case POSITION_STANDING:
		case POSITION_MOUNTED:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_positions value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_races encode_e_races(std::string s,e_races fallback) {
	boost::algorithm::to_upper(s);
	if (s == "RACE_HALFBREED") return RACE_HALFBREED;
	if (s == "RACE_HUMAN") return RACE_HUMAN;
	if (s == "RACE_ELVEN") return RACE_ELVEN;
	if (s == "RACE_DWARF") return RACE_DWARF;
	if (s == "RACE_HALFLING") return RACE_HALFLING;
	if (s == "RACE_GNOME") return RACE_GNOME;
	if (s == "RACE_REPTILE") return RACE_REPTILE;
	if (s == "RACE_SPECIAL") return RACE_SPECIAL;
	if (s == "RACE_LYCANTH") return RACE_LYCANTH;
	if (s == "RACE_DRAGON") return RACE_DRAGON;
	if (s == "RACE_UNDEAD") return RACE_UNDEAD;
	if (s == "RACE_ORC") return RACE_ORC;
	if (s == "RACE_INSECT") return RACE_INSECT;
	if (s == "RACE_ARACHNID") return RACE_ARACHNID;
	if (s == "RACE_DINOSAUR") return RACE_DINOSAUR;
	if (s == "RACE_FISH") return RACE_FISH;
	if (s == "RACE_BIRD") return RACE_BIRD;
	if (s == "RACE_GIANT") return RACE_GIANT;
	if (s == "RACE_PREDATOR") return RACE_PREDATOR;
	if (s == "RACE_PARASITE") return RACE_PARASITE;
	if (s == "RACE_SLIME") return RACE_SLIME;
	if (s == "RACE_DEMON") return RACE_DEMON;
	if (s == "RACE_SNAKE") return RACE_SNAKE;
	if (s == "RACE_HERBIV") return RACE_HERBIV;
	if (s == "RACE_TREE") return RACE_TREE;
	if (s == "RACE_VEGGIE") return RACE_VEGGIE;
	if (s == "RACE_ELEMENT") return RACE_ELEMENT;
	if (s == "RACE_PLANAR") return RACE_PLANAR;
	if (s == "RACE_DEVIL") return RACE_DEVIL;
	if (s == "RACE_GHOST") return RACE_GHOST;
	if (s == "RACE_GOBLIN") return RACE_GOBLIN;
	if (s == "RACE_TROLL") return RACE_TROLL;
	if (s == "RACE_VEGMAN") return RACE_VEGMAN;
	if (s == "RACE_MFLAYER") return RACE_MFLAYER;
	if (s == "RACE_PRIMATE") return RACE_PRIMATE;
	if (s == "RACE_ENFAN") return RACE_ENFAN;
	if (s == "RACE_DARK_ELF") return RACE_DARK_ELF;
	if (s == "RACE_GOLEM") return RACE_GOLEM;
	if (s == "RACE_SKEXIE") return RACE_SKEXIE;
	if (s == "RACE_TROGMAN") return RACE_TROGMAN;
	if (s == "RACE_PATRYN") return RACE_PATRYN;
	if (s == "RACE_LABRAT") return RACE_LABRAT;
	if (s == "RACE_SARTAN") return RACE_SARTAN;
	if (s == "RACE_TYTAN") return RACE_TYTAN;
	if (s == "RACE_SMURF") return RACE_SMURF;
	if (s == "RACE_ROO") return RACE_ROO;
	if (s == "RACE_HORSE") return RACE_HORSE;
	if (s == "RACE_DRAAGDIM") return RACE_DRAAGDIM;
	if (s == "RACE_ASTRAL") return RACE_ASTRAL;
	if (s == "RACE_GOD") return RACE_GOD;
	if (s == "RACE_GIANT_HILL") return RACE_GIANT_HILL;
	if (s == "RACE_GIANT_FROST") return RACE_GIANT_FROST;
	if (s == "RACE_GIANT_FIRE") return RACE_GIANT_FIRE;
	if (s == "RACE_GIANT_CLOUD") return RACE_GIANT_CLOUD;
	if (s == "RACE_GIANT_STORM") return RACE_GIANT_STORM;
	if (s == "RACE_GIANT_STONE") return RACE_GIANT_STONE;
	if (s == "RACE_DRAGON_RED") return RACE_DRAGON_RED;
	if (s == "RACE_DRAGON_BLACK") return RACE_DRAGON_BLACK;
	if (s == "RACE_DRAGON_GREEN") return RACE_DRAGON_GREEN;
	if (s == "RACE_DRAGON_WHITE") return RACE_DRAGON_WHITE;
	if (s == "RACE_DRAGON_BLUE") return RACE_DRAGON_BLUE;
	if (s == "RACE_DRAGON_SILVER") return RACE_DRAGON_SILVER;
	if (s == "RACE_DRAGON_GOLD") return RACE_DRAGON_GOLD;
	if (s == "RACE_DRAGON_BRONZE") return RACE_DRAGON_BRONZE;
	if (s == "RACE_DRAGON_COPPER") return RACE_DRAGON_COPPER;
	if (s == "RACE_DRAGON_BRASS") return RACE_DRAGON_BRASS;
	if (s == "RACE_UNDEAD_VAMPIRE") return RACE_UNDEAD_VAMPIRE;
	if (s == "RACE_UNDEAD_LICH") return RACE_UNDEAD_LICH;
	if (s == "RACE_UNDEAD_WIGHT") return RACE_UNDEAD_WIGHT;
	if (s == "RACE_UNDEAD_GHAST") return RACE_UNDEAD_GHAST;
	if (s == "RACE_UNDEAD_SPECTRE") return RACE_UNDEAD_SPECTRE;
	if (s == "RACE_UNDEAD_ZOMBIE") return RACE_UNDEAD_ZOMBIE;
	if (s == "RACE_UNDEAD_SKELETON") return RACE_UNDEAD_SKELETON;
	if (s == "RACE_UNDEAD_GHOUL") return RACE_UNDEAD_GHOUL;
	if (s == "RACE_HALF_ELVEN") return RACE_HALF_ELVEN;
	if (s == "RACE_HALF_OGRE") return RACE_HALF_OGRE;
	if (s == "RACE_HALF_ORC") return RACE_HALF_ORC;
	if (s == "RACE_HALF_GIANT") return RACE_HALF_GIANT;
	if (s == "RACE_LIZARDMAN") return RACE_LIZARDMAN;
	if (s == "RACE_DARK_DWARF") return RACE_DARK_DWARF;
	if (s == "RACE_DEEP_GNOME") return RACE_DEEP_GNOME;
	if (s == "RACE_GNOLL") return RACE_GNOLL;
	if (s == "RACE_GOLD_ELF") return RACE_GOLD_ELF;
	if (s == "RACE_WILD_ELF") return RACE_WILD_ELF;
	if (s == "RACE_SEA_ELF") return RACE_SEA_ELF;
	return fallback;
}

std::string translate(const e_races e) {
	switch(e) {
	case RACE_HALFBREED:
		return "RACE_HALFBREED";
	case RACE_HUMAN:
		return "RACE_HUMAN";
	case RACE_ELVEN:
		return "RACE_ELVEN";
	case RACE_DWARF:
		return "RACE_DWARF";
	case RACE_HALFLING:
		return "RACE_HALFLING";
	case RACE_GNOME:
		return "RACE_GNOME";
	case RACE_REPTILE:
		return "RACE_REPTILE";
	case RACE_SPECIAL:
		return "RACE_SPECIAL";
	case RACE_LYCANTH:
		return "RACE_LYCANTH";
	case RACE_DRAGON:
		return "RACE_DRAGON";
	case RACE_UNDEAD:
		return "RACE_UNDEAD";
	case RACE_ORC:
		return "RACE_ORC";
	case RACE_INSECT:
		return "RACE_INSECT";
	case RACE_ARACHNID:
		return "RACE_ARACHNID";
	case RACE_DINOSAUR:
		return "RACE_DINOSAUR";
	case RACE_FISH:
		return "RACE_FISH";
	case RACE_BIRD:
		return "RACE_BIRD";
	case RACE_GIANT:
		return "RACE_GIANT";
	case RACE_PREDATOR:
		return "RACE_PREDATOR";
	case RACE_PARASITE:
		return "RACE_PARASITE";
	case RACE_SLIME:
		return "RACE_SLIME";
	case RACE_DEMON:
		return "RACE_DEMON";
	case RACE_SNAKE:
		return "RACE_SNAKE";
	case RACE_HERBIV:
		return "RACE_HERBIV";
	case RACE_TREE:
		return "RACE_TREE";
	case RACE_VEGGIE:
		return "RACE_VEGGIE";
	case RACE_ELEMENT:
		return "RACE_ELEMENT";
	case RACE_PLANAR:
		return "RACE_PLANAR";
	case RACE_DEVIL:
		return "RACE_DEVIL";
	case RACE_GHOST:
		return "RACE_GHOST";
	case RACE_GOBLIN:
		return "RACE_GOBLIN";
	case RACE_TROLL:
		return "RACE_TROLL";
	case RACE_VEGMAN:
		return "RACE_VEGMAN";
	case RACE_MFLAYER:
		return "RACE_MFLAYER";
	case RACE_PRIMATE:
		return "RACE_PRIMATE";
	case RACE_ENFAN:
		return "RACE_ENFAN";
	case RACE_DARK_ELF:
		return "RACE_DARK_ELF";
	case RACE_GOLEM:
		return "RACE_GOLEM";
	case RACE_SKEXIE:
		return "RACE_SKEXIE";
	case RACE_TROGMAN:
		return "RACE_TROGMAN";
	case RACE_PATRYN:
		return "RACE_PATRYN";
	case RACE_LABRAT:
		return "RACE_LABRAT";
	case RACE_SARTAN:
		return "RACE_SARTAN";
	case RACE_TYTAN:
		return "RACE_TYTAN";
	case RACE_SMURF:
		return "RACE_SMURF";
	case RACE_ROO:
		return "RACE_ROO";
	case RACE_HORSE:
		return "RACE_HORSE";
	case RACE_DRAAGDIM:
		return "RACE_DRAAGDIM";
	case RACE_ASTRAL:
		return "RACE_ASTRAL";
	case RACE_GOD:
		return "RACE_GOD";
	case RACE_GIANT_HILL:
		return "RACE_GIANT_HILL";
	case RACE_GIANT_FROST:
		return "RACE_GIANT_FROST";
	case RACE_GIANT_FIRE:
		return "RACE_GIANT_FIRE";
	case RACE_GIANT_CLOUD:
		return "RACE_GIANT_CLOUD";
	case RACE_GIANT_STORM:
		return "RACE_GIANT_STORM";
	case RACE_GIANT_STONE:
		return "RACE_GIANT_STONE";
	case RACE_DRAGON_RED:
		return "RACE_DRAGON_RED";
	case RACE_DRAGON_BLACK:
		return "RACE_DRAGON_BLACK";
	case RACE_DRAGON_GREEN:
		return "RACE_DRAGON_GREEN";
	case RACE_DRAGON_WHITE:
		return "RACE_DRAGON_WHITE";
	case RACE_DRAGON_BLUE:
		return "RACE_DRAGON_BLUE";
	case RACE_DRAGON_SILVER:
		return "RACE_DRAGON_SILVER";
	case RACE_DRAGON_GOLD:
		return "RACE_DRAGON_GOLD";
	case RACE_DRAGON_BRONZE:
		return "RACE_DRAGON_BRONZE";
	case RACE_DRAGON_COPPER:
		return "RACE_DRAGON_COPPER";
	case RACE_DRAGON_BRASS:
		return "RACE_DRAGON_BRASS";
	case RACE_UNDEAD_VAMPIRE:
		return "RACE_UNDEAD_VAMPIRE";
	case RACE_UNDEAD_LICH:
		return "RACE_UNDEAD_LICH";
	case RACE_UNDEAD_WIGHT:
		return "RACE_UNDEAD_WIGHT";
	case RACE_UNDEAD_GHAST:
		return "RACE_UNDEAD_GHAST";
	case RACE_UNDEAD_SPECTRE:
		return "RACE_UNDEAD_SPECTRE";
	case RACE_UNDEAD_ZOMBIE:
		return "RACE_UNDEAD_ZOMBIE";
	case RACE_UNDEAD_SKELETON:
		return "RACE_UNDEAD_SKELETON";
	case RACE_UNDEAD_GHOUL:
		return "RACE_UNDEAD_GHOUL";
	case RACE_HALF_ELVEN:
		return "RACE_HALF_ELVEN";
	case RACE_HALF_OGRE:
		return "RACE_HALF_OGRE";
	case RACE_HALF_ORC:
		return "RACE_HALF_ORC";
	case RACE_HALF_GIANT:
		return "RACE_HALF_GIANT";
	case RACE_LIZARDMAN:
		return "RACE_LIZARDMAN";
	case RACE_DARK_DWARF:
		return "RACE_DARK_DWARF";
	case RACE_DEEP_GNOME:
		return "RACE_DEEP_GNOME";
	case RACE_GNOLL:
		return "RACE_GNOLL";
	case RACE_GOLD_ELF:
		return "RACE_GOLD_ELF";
	case RACE_WILD_ELF:
		return "RACE_WILD_ELF";
	case RACE_SEA_ELF:
		return "RACE_SEA_ELF";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_races value) {
	switch(value) {
		case RACE_HALFBREED:
		case RACE_HUMAN:
		case RACE_ELVEN:
		case RACE_DWARF:
		case RACE_HALFLING:
		case RACE_GNOME:
		case RACE_REPTILE:
		case RACE_SPECIAL:
		case RACE_LYCANTH:
		case RACE_DRAGON:
		case RACE_UNDEAD:
		case RACE_ORC:
		case RACE_INSECT:
		case RACE_ARACHNID:
		case RACE_DINOSAUR:
		case RACE_FISH:
		case RACE_BIRD:
		case RACE_GIANT:
		case RACE_PREDATOR:
		case RACE_PARASITE:
		case RACE_SLIME:
		case RACE_DEMON:
		case RACE_SNAKE:
		case RACE_HERBIV:
		case RACE_TREE:
		case RACE_VEGGIE:
		case RACE_ELEMENT:
		case RACE_PLANAR:
		case RACE_DEVIL:
		case RACE_GHOST:
		case RACE_GOBLIN:
		case RACE_TROLL:
		case RACE_VEGMAN:
		case RACE_MFLAYER:
		case RACE_PRIMATE:
		case RACE_ENFAN:
		case RACE_DARK_ELF:
		case RACE_GOLEM:
		case RACE_SKEXIE:
		case RACE_TROGMAN:
		case RACE_PATRYN:
		case RACE_LABRAT:
		case RACE_SARTAN:
		case RACE_TYTAN:
		case RACE_SMURF:
		case RACE_ROO:
		case RACE_HORSE:
		case RACE_DRAAGDIM:
		case RACE_ASTRAL:
		case RACE_GOD:
		case RACE_GIANT_HILL:
		case RACE_GIANT_FROST:
		case RACE_GIANT_FIRE:
		case RACE_GIANT_CLOUD:
		case RACE_GIANT_STORM:
		case RACE_GIANT_STONE:
		case RACE_DRAGON_RED:
		case RACE_DRAGON_BLACK:
		case RACE_DRAGON_GREEN:
		case RACE_DRAGON_WHITE:
		case RACE_DRAGON_BLUE:
		case RACE_DRAGON_SILVER:
		case RACE_DRAGON_GOLD:
		case RACE_DRAGON_BRONZE:
		case RACE_DRAGON_COPPER:
		case RACE_DRAGON_BRASS:
		case RACE_UNDEAD_VAMPIRE:
		case RACE_UNDEAD_LICH:
		case RACE_UNDEAD_WIGHT:
		case RACE_UNDEAD_GHAST:
		case RACE_UNDEAD_SPECTRE:
		case RACE_UNDEAD_ZOMBIE:
		case RACE_UNDEAD_SKELETON:
		case RACE_UNDEAD_GHOUL:
		case RACE_HALF_ELVEN:
		case RACE_HALF_OGRE:
		case RACE_HALF_ORC:
		case RACE_HALF_GIANT:
		case RACE_LIZARDMAN:
		case RACE_DARK_DWARF:
		case RACE_DEEP_GNOME:
		case RACE_GNOLL:
		case RACE_GOLD_ELF:
		case RACE_WILD_ELF:
		case RACE_SEA_ELF:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_races value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_seasons encode_e_seasons(std::string s,e_seasons fallback) {
	boost::algorithm::to_upper(s);
	if (s == "SEASON_WINTER") return SEASON_WINTER;
	if (s == "SEASON_SPRING") return SEASON_SPRING;
	if (s == "SEASON_SUMMER") return SEASON_SUMMER;
	if (s == "SEASON_FALL") return SEASON_FALL;
	return fallback;
}

std::string translate(const e_seasons e) {
	switch(e) {
	case SEASON_WINTER:
		return "SEASON_WINTER";
	case SEASON_SPRING:
		return "SEASON_SPRING";
	case SEASON_SUMMER:
		return "SEASON_SUMMER";
	case SEASON_FALL:
		return "SEASON_FALL";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_seasons value) {
	switch(value) {
		case SEASON_WINTER:
		case SEASON_SPRING:
		case SEASON_SUMMER:
		case SEASON_FALL:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_seasons value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_sector_types encode_e_sector_types(std::string s,e_sector_types fallback) {
	boost::algorithm::to_upper(s);
	if (s == "SECT_INSIDE") return SECT_INSIDE;
	if (s == "SECT_CITY") return SECT_CITY;
	if (s == "SECT_FIELD") return SECT_FIELD;
	if (s == "SECT_FOREST") return SECT_FOREST;
	if (s == "SECT_HILLS") return SECT_HILLS;
	if (s == "SECT_MOUNTAIN") return SECT_MOUNTAIN;
	if (s == "SECT_WATER_SWIM") return SECT_WATER_SWIM;
	if (s == "SECT_WATER_NOSWIM") return SECT_WATER_NOSWIM;
	if (s == "SECT_AIR") return SECT_AIR;
	if (s == "SECT_UNDERWATER") return SECT_UNDERWATER;
	if (s == "SECT_DESERT") return SECT_DESERT;
	if (s == "SECT_TREE") return SECT_TREE;
	if (s == "SECT_DARKCITY") return SECT_DARKCITY;
	return fallback;
}

std::string translate(const e_sector_types e) {
	switch(e) {
	case SECT_INSIDE:
		return "SECT_INSIDE";
	case SECT_CITY:
		return "SECT_CITY";
	case SECT_FIELD:
		return "SECT_FIELD";
	case SECT_FOREST:
		return "SECT_FOREST";
	case SECT_HILLS:
		return "SECT_HILLS";
	case SECT_MOUNTAIN:
		return "SECT_MOUNTAIN";
	case SECT_WATER_SWIM:
		return "SECT_WATER_SWIM";
	case SECT_WATER_NOSWIM:
		return "SECT_WATER_NOSWIM";
	case SECT_AIR:
		return "SECT_AIR";
	case SECT_UNDERWATER:
		return "SECT_UNDERWATER";
	case SECT_DESERT:
		return "SECT_DESERT";
	case SECT_TREE:
		return "SECT_TREE";
	case SECT_DARKCITY:
		return "SECT_DARKCITY";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_sector_types value) {
	switch(value) {
		case SECT_INSIDE:
		case SECT_CITY:
		case SECT_FIELD:
		case SECT_FOREST:
		case SECT_HILLS:
		case SECT_MOUNTAIN:
		case SECT_WATER_SWIM:
		case SECT_WATER_NOSWIM:
		case SECT_AIR:
		case SECT_UNDERWATER:
		case SECT_DESERT:
		case SECT_TREE:
		case SECT_DARKCITY:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_sector_types value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_sex encode_e_sex(std::string s,e_sex fallback) {
	boost::algorithm::to_upper(s);
	if (s == "SEX_NEUTRAL") return SEX_NEUTRAL;
	if (s == "SEX_MALE") return SEX_MALE;
	if (s == "SEX_FEMALE") return SEX_FEMALE;
	return fallback;
}

std::string translate(const e_sex e) {
	switch(e) {
	case SEX_NEUTRAL:
		return "SEX_NEUTRAL";
	case SEX_MALE:
		return "SEX_MALE";
	case SEX_FEMALE:
		return "SEX_FEMALE";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_sex value) {
	switch(value) {
		case SEX_NEUTRAL:
		case SEX_MALE:
		case SEX_FEMALE:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_sex value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_sky encode_e_sky(std::string s,e_sky fallback) {
	boost::algorithm::to_upper(s);
	if (s == "SKY_CLOUDLESS") return SKY_CLOUDLESS;
	if (s == "SKY_CLOUDY") return SKY_CLOUDY;
	if (s == "SKY_RAINING") return SKY_RAINING;
	if (s == "SKY_LIGHTNING") return SKY_LIGHTNING;
	return fallback;
}

std::string translate(const e_sky e) {
	switch(e) {
	case SKY_CLOUDLESS:
		return "SKY_CLOUDLESS";
	case SKY_CLOUDY:
		return "SKY_CLOUDY";
	case SKY_RAINING:
		return "SKY_RAINING";
	case SKY_LIGHTNING:
		return "SKY_LIGHTNING";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_sky value) {
	switch(value) {
		case SKY_CLOUDLESS:
		case SKY_CLOUDY:
		case SKY_RAINING:
		case SKY_LIGHTNING:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_sky value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_speaks encode_e_speaks(std::string s,e_speaks fallback) {
	boost::algorithm::to_upper(s);
	if (s == "SPEAK_NONE") return SPEAK_NONE;
	if (s == "SPEAK_COMMON") return SPEAK_COMMON;
	if (s == "SPEAK_ELVISH") return SPEAK_ELVISH;
	if (s == "SPEAK_HALFLING") return SPEAK_HALFLING;
	if (s == "SPEAK_DWARVISH") return SPEAK_DWARVISH;
	if (s == "SPEAK_ORCISH") return SPEAK_ORCISH;
	if (s == "SPEAK_GIANTISH") return SPEAK_GIANTISH;
	if (s == "SPEAK_OGRE") return SPEAK_OGRE;
	if (s == "SPEAK_GNOMISH") return SPEAK_GNOMISH;
	return fallback;
}

std::string translate(const e_speaks e) {
	switch(e) {
	case SPEAK_NONE:
		return "SPEAK_NONE";
	case SPEAK_COMMON:
		return "SPEAK_COMMON";
	case SPEAK_ELVISH:
		return "SPEAK_ELVISH";
	case SPEAK_HALFLING:
		return "SPEAK_HALFLING";
	case SPEAK_DWARVISH:
		return "SPEAK_DWARVISH";
	case SPEAK_ORCISH:
		return "SPEAK_ORCISH";
	case SPEAK_GIANTISH:
		return "SPEAK_GIANTISH";
	case SPEAK_OGRE:
		return "SPEAK_OGRE";
	case SPEAK_GNOMISH:
		return "SPEAK_GNOMISH";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_speaks value) {
	switch(value) {
		case SPEAK_NONE:
		case SPEAK_COMMON:
		case SPEAK_ELVISH:
		case SPEAK_HALFLING:
		case SPEAK_DWARVISH:
		case SPEAK_ORCISH:
		case SPEAK_GIANTISH:
		case SPEAK_OGRE:
		case SPEAK_GNOMISH:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_speaks value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_special_events encode_e_special_events(std::string s,e_special_events fallback) {
	boost::algorithm::to_upper(s);
	if (s == "DWARVES_STRIKE") return DWARVES_STRIKE;
	if (s == "FAMINE") return FAMINE;
	return fallback;
}

std::string translate(const e_special_events e) {
	switch(e) {
	case DWARVES_STRIKE:
		return "DWARVES_STRIKE";
	case FAMINE:
		return "FAMINE";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_special_events value) {
	switch(value) {
		case DWARVES_STRIKE:
		case FAMINE:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_special_events value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_sunlight encode_e_sunlight(std::string s,e_sunlight fallback) {
	boost::algorithm::to_upper(s);
	if (s == "SUN_DARK") return SUN_DARK;
	if (s == "SUN_RISE") return SUN_RISE;
	if (s == "SUN_LIGHT") return SUN_LIGHT;
	if (s == "SUN_SET") return SUN_SET;
	if (s == "MOON_SET") return MOON_SET;
	if (s == "MOON_RISE") return MOON_RISE;
	return fallback;
}

std::string translate(const e_sunlight e) {
	switch(e) {
	case SUN_DARK:
		return "SUN_DARK";
	case SUN_RISE:
		return "SUN_RISE";
	case SUN_LIGHT:
		return "SUN_LIGHT";
	case SUN_SET:
		return "SUN_SET";
	case MOON_SET:
		return "MOON_SET";
	case MOON_RISE:
		return "MOON_RISE";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_sunlight value) {
	switch(value) {
		case SUN_DARK:
		case SUN_RISE:
		case SUN_LIGHT:
		case SUN_SET:
		case MOON_SET:
		case MOON_RISE:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_sunlight value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_tan_result encode_e_tan_result(std::string s,e_tan_result fallback) {
	boost::algorithm::to_upper(s);
	if (s == "TAN_BAG") return TAN_BAG;
	if (s == "TAN_SHIELD") return TAN_SHIELD;
	if (s == "TAN_JACKET") return TAN_JACKET;
	if (s == "TAN_BOOTS") return TAN_BOOTS;
	if (s == "TAN_GLOVES") return TAN_GLOVES;
	if (s == "TAN_LEGGINGS") return TAN_LEGGINGS;
	if (s == "TAN_SLEEVES") return TAN_SLEEVES;
	if (s == "TAN_HELMET") return TAN_HELMET;
	if (s == "TAN_ARMOR") return TAN_ARMOR;
	return fallback;
}

std::string translate(const e_tan_result e) {
	switch(e) {
	case TAN_BAG:
		return "TAN_BAG";
	case TAN_SHIELD:
		return "TAN_SHIELD";
	case TAN_JACKET:
		return "TAN_JACKET";
	case TAN_BOOTS:
		return "TAN_BOOTS";
	case TAN_GLOVES:
		return "TAN_GLOVES";
	case TAN_LEGGINGS:
		return "TAN_LEGGINGS";
	case TAN_SLEEVES:
		return "TAN_SLEEVES";
	case TAN_HELMET:
		return "TAN_HELMET";
	case TAN_ARMOR:
		return "TAN_ARMOR";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_tan_result value) {
	switch(value) {
		case TAN_BAG:
		case TAN_SHIELD:
		case TAN_JACKET:
		case TAN_BOOTS:
		case TAN_GLOVES:
		case TAN_LEGGINGS:
		case TAN_SLEEVES:
		case TAN_HELMET:
		case TAN_ARMOR:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_tan_result value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
e_wear encode_e_wear(std::string s,e_wear fallback) {
	boost::algorithm::to_upper(s);
	if (s == "WEAR_LIGHT") return WEAR_LIGHT;
	if (s == "WEAR_FINGER_R") return WEAR_FINGER_R;
	if (s == "WEAR_FINGER_L") return WEAR_FINGER_L;
	if (s == "WEAR_NECK_1") return WEAR_NECK_1;
	if (s == "WEAR_NECK_2") return WEAR_NECK_2;
	if (s == "WEAR_BODY") return WEAR_BODY;
	if (s == "WEAR_HEAD") return WEAR_HEAD;
	if (s == "WEAR_LEGS") return WEAR_LEGS;
	if (s == "WEAR_FEET") return WEAR_FEET;
	if (s == "WEAR_HANDS") return WEAR_HANDS;
	if (s == "WEAR_ARMS") return WEAR_ARMS;
	if (s == "WEAR_SHIELD") return WEAR_SHIELD;
	if (s == "WEAR_ABOUT") return WEAR_ABOUT;
	if (s == "WEAR_WAISTE") return WEAR_WAISTE;
	if (s == "WEAR_WRIST_R") return WEAR_WRIST_R;
	if (s == "WEAR_WRIST_L") return WEAR_WRIST_L;
	if (s == "WIELD") return WIELD;
	if (s == "HOLD") return HOLD;
	if (s == "WEAR_BACK") return WEAR_BACK;
	if (s == "WEAR_EAR_R") return WEAR_EAR_R;
	if (s == "WEAR_EAR_L") return WEAR_EAR_L;
	if (s == "WEAR_EYES") return WEAR_EYES;
	if (s == "LOADED_WEAPON") return LOADED_WEAPON;
	if (s == "WEAR_CLAN_SYMBOL") return WEAR_CLAN_SYMBOL;
	return fallback;
}

std::string translate(const e_wear e) {
	switch(e) {
	case WEAR_LIGHT:
		return "WEAR_LIGHT";
	case WEAR_FINGER_R:
		return "WEAR_FINGER_R";
	case WEAR_FINGER_L:
		return "WEAR_FINGER_L";
	case WEAR_NECK_1:
		return "WEAR_NECK_1";
	case WEAR_NECK_2:
		return "WEAR_NECK_2";
	case WEAR_BODY:
		return "WEAR_BODY";
	case WEAR_HEAD:
		return "WEAR_HEAD";
	case WEAR_LEGS:
		return "WEAR_LEGS";
	case WEAR_FEET:
		return "WEAR_FEET";
	case WEAR_HANDS:
		return "WEAR_HANDS";
	case WEAR_ARMS:
		return "WEAR_ARMS";
	case WEAR_SHIELD:
		return "WEAR_SHIELD";
	case WEAR_ABOUT:
		return "WEAR_ABOUT";
	case WEAR_WAISTE:
		return "WEAR_WAISTE";
	case WEAR_WRIST_R:
		return "WEAR_WRIST_R";
	case WEAR_WRIST_L:
		return "WEAR_WRIST_L";
	case WIELD:
		return "WIELD";
	case HOLD:
		return "HOLD";
	case WEAR_BACK:
		return "WEAR_BACK";
	case WEAR_EAR_R:
		return "WEAR_EAR_R";
	case WEAR_EAR_L:
		return "WEAR_EAR_L";
	case WEAR_EYES:
		return "WEAR_EYES";
	case LOADED_WEAPON:
		return "LOADED_WEAPON";
	case WEAR_CLAN_SYMBOL:
		return "WEAR_CLAN_SYMBOL";
	default:
		return "UNKNOWN";
	}
}
bool enum_validate(const e_wear value) {
	switch(value) {
		case WEAR_LIGHT:
		case WEAR_FINGER_R:
		case WEAR_FINGER_L:
		case WEAR_NECK_1:
		case WEAR_NECK_2:
		case WEAR_BODY:
		case WEAR_HEAD:
		case WEAR_LEGS:
		case WEAR_FEET:
		case WEAR_HANDS:
		case WEAR_ARMS:
		case WEAR_SHIELD:
		case WEAR_ABOUT:
		case WEAR_WAISTE:
		case WEAR_WRIST_R:
		case WEAR_WRIST_L:
		case WIELD:
		case HOLD:
		case WEAR_BACK:
		case WEAR_EAR_R:
		case WEAR_EAR_L:
		case WEAR_EYES:
		case LOADED_WEAPON:
		case WEAR_CLAN_SYMBOL:
		return true;
		default:
		return false;
	}
}
std::ostream & operator<<(std::ostream &out,const e_wear value) {
	out << enum_to_int(value) << "(" << G::translate(value) << ")";
	return out;
}
} // namespace G
/* Etichette en/it generate da enums.json (sezione "labels"): non modificare a mano */
/* Tipo di oggetto: indice = valore ITEM_* (e_item_type) */
extern const char* item_types[];
extern const char* item_types_ita[];
const char* item_types[] = {
	"UNDEFINED",
	"LIGHT",
	"SCROLL",
	"WAND",
	"STAFF",
	"WEAPON",
	"FIRE WEAPON",
	"MISSILE",
	"TREASURE",
	"ARMOR",
	"POTION",
	"WORN",
	"OTHER",
	"TRASH",
	"TRAP",
	"CONTAINER",
	"NOTE",
	"LIQUID CONTAINER",
	"KEY",
	"FOOD",
	"MONEY",
	"PEN",
	"BOAT",
	"AUDIO",
	"BOARD",
	"TREE",
	"ROCK",
	"MINED GEM",
	"MINED MINERAL",
	"BAR",
	"JEWEL",
	"CLAN_SYMBOL",
	"\n"
};
const char* item_types_ita[] = {
	"NESSUNO",
	"LUCE",
	"PERGAMENA",
	"BACCHETTA",
	"BASTONE",
	"ARMA",
	"ARMA DA TIRO",
	"PROIETTILE",
	"TESORO",
	"ARMATURA",
	"POZIONE",
	"ABITO LOGORO",
	"ALTRO",
	"SPAZZATURA",
	"TRAPPOLA",
	"CONTENITORE",
	"APPUNTO",
	"CONTENITORE PER BEVANDE",
	"CHIAVE",
	"CIBO",
	"MONETE",
	"PENNA",
	"NAVE",
	"SUONO",
	"BACHECA",
	"ALBERO",
	"ROCCIA",
	"GEMMA",
	"MINERALE",
	"LINGOTTO",
	"GIOIELLO",
	"SIMBOLO CLAN",
	"\n"
};
/* Dove si indossa: indice = posizione del bit in wear_flags (e_item_wear) */
extern const char* wear_bits[];
extern const char* wear_bits_ita[];
const char* wear_bits[] = {
	"TAKE",
	"FINGER",
	"NECK",
	"BODY",
	"HEAD",
	"LEGS",
	"FEET",
	"HANDS",
	"ARMS",
	"SHIELD",
	"ABOUT",
	"WAIST",
	"WRIST",
	"WIELD",
	"HOLD",
	"THROW",
	"LIGHT-SOURCE",
	"BACK",
	"EARS",
	"EYES",
	"CLAN_SYMBOL",
	"\n"
};
const char* wear_bits_ita[] = {
	"PRENDI",
	"DITO",
	"COLLO",
	"CORPO",
	"TESTA",
	"GAMBE",
	"PIEDI",
	"MANI",
	"BRACCIA",
	"SCUDO",
	"MANTELLO",
	"VITA",
	"POLSO",
	"ARMA",
	"IN-MANO",
	"DA-LANCIO",
	"FONTE-LUCE",
	"SCHIENA",
	"ORECCHIE",
	"OCCHI",
	"SIMBOLO-CLAN",
	"\n"
};
/* Flag extra oggetto: indice = posizione del bit in extra_flags (e_item_flag) */
extern const char* extra_bits[];
extern const char* extra_bits_ita[];
const char* extra_bits[] = {
	"GLOW",
	"HUM",
	"METAL",
	"MINERAL",
	"ORGANIC",
	"INVISIBLE",
	"MAGIC",
	"NODROP",
	"BLESS",
	"ANTI-GOOD",
	"ANTI-EVIL",
	"ANTI-NEUTRAL",
	"ANTI-CLERIC",
	"ANTI-MAGE",
	"ANTI-THIEF",
	"ANTI-WARRIOR",
	"BRITTLE",
	"RESISTANT",
	"ARTIFACT",
	"ANTI-MEN",
	"ANTI-WOMEN",
	"ANTI-SUN",
	"ANTI-BARBARIAN",
	"ANTI-RANGER",
	"ANTI-PALADIN",
	"ANTI-PSIONIST",
	"ANTI-MONK",
	"ANTI-DRUID",
	"ONLY-CLASS",
	"DIG",
	"SCYTHE",
	"ANTI-SORCERER",
	"\n"
};
const char* extra_bits_ita[] = {
	"LUMINOSO",
	"RONZANTE",
	"METALLO",
	"MINERALE",
	"ORGANICO",
	"INVISIBILE",
	"MAGICO",
	"MALEDETTO",
	"BENEDETTO",
	"ANTI-BUONO",
	"ANTI-MALVAGIO",
	"ANTI-NEUTRALE",
	"ANTI-CHIERICO",
	"ANTI-MAGO",
	"ANTI-LADRO",
	"ANTI-GUERRIERO",
	"FRAGILE",
	"RESISTENTE",
	"ARTEFATTO",
	"ANTI-UOMINI",
	"ANTI-DONNE",
	"ANTI-SOLE",
	"ANTI-BARBARO",
	"ANTI-RANGER",
	"ANTI-PALADINO",
	"ANTI-PSIONICO",
	"ANTI-MONACO",
	"ANTI-DRUIDO",
	"SOLO-CLASSE",
	"SCAVA",
	"TAGLIA",
	"ANTI-STREGONE",
	"\n"
};
/* Flag extra2 oggetto: indice = posizione del bit in extra_flags2 (e_item2_flag) */
extern const char* extra_bits2[];
extern const char* extra_bits2_ita[];
const char* extra_bits2[] = {
	"QUEST-ITEM",
	"EDIT",
	"NO-LOCATE",
	"PERSONAL",
	"HAS-GEMS",
	"NO-PRINCE",
	"ONLY-PRINCE",
	"PROCAREA-REWARD",
	"DUSTED",
	"PAID-MALUS",
	"VAULT",
	"\n"
};
const char* extra_bits2_ita[] = {
	"OGGETTO-MISSIONE",
	"EDITATO",
	"NON-LOCALIZZABILE",
	"PERSONALE",
	"CON-GEMME",
	"NON-PRINCIPE",
	"SOLO-PRINCIPE",
	"RICOMPENSA-PROCAREA",
	"CON-POLVERE",
	"MALUS-PAGATO",
	"FORZIERE",
	"\n"
};
/* Affect su personaggio: indice = posizione del bit in affected_by (e_affected_by) */
extern const char* affected_bits[];
extern const char* affected_bits_ita[];
const char* affected_bits[] = {
	"BLIND",
	"INVISIBLE",
	"DETECT-EVIL",
	"DETECT-INVISIBLE",
	"DETECT-MAGIC",
	"SENCE-LIFE",
	"LIFE-PROT",
	"SANCTUARY",
	"DRAGON RIDE",
	"GROWTH",
	"CURSE",
	"FLYING",
	"POISON",
	"TREE TRAVEL",
	"PARALYSIS",
	"INFRAVISION",
	"WATER-BREATH",
	"SLEEP",
	"TRAVELLING",
	"SNEAK",
	"HIDE",
	"SILENCE",
	"CHARM",
	"FOLLOW",
	"PROTECT-FROM-EVIL",
	"TRUE SIGHT",
	"SCRYING",
	"FIRESHIELD",
	"GROUP",
	"TELEPATHY",
	"DARKNESS",
	"UNDEFINED",
	"\n"
};
const char* affected_bits_ita[] = {
	"ACCECATO",
	"INVISIBILE",
	"INDIVIDUAZIONE-MALE",
	"VEDERE-INVISIBILITA",
	"INDIVIDUAZIONE-MAGICO",
	"PERCEZIONE-VITA",
	"PROT-VITA",
	"SANTUARIO",
	"CAVALCA-DRAGHI",
	"CRESCITA",
	"MALEDIZIONE",
	"VOLO",
	"VELENO",
	"TRASLAZIONE-ARBOREA",
	"PARALISI",
	"INFRAVISIONE",
	"RESPIRA-SOTTACQUA",
	"SONNO",
	"VIAGGIO",
	"FURTIVITA",
	"NASCOSTO",
	"SILENZIO",
	"CHARME",
	"AL-SEGUITO",
	"PROT-DAL-MALE",
	"VISIONE-DEL-VERO",
	"SCRUTARE",
	"SCUDO-FUOCO",
	"GRUPPO",
	"TELEPATIA",
	"GLOBO-OSCURITA",
	"INDEFINITO",
	"\n"
};
/* Affect2 su personaggio: indice = posizione del bit in affected_by2 (e_affected_by2) */
extern const char* affected_bits2[];
extern const char* affected_bits2_ita[];
const char* affected_bits2[] = {
	"INVISIBLE-TO-ANIMALS",
	"HEAT-STUFF",
	"LOGGING",
	"BERSERK",
	"PARRY",
	"GROUP-ORDER",
	"AWAY-FROM-KEYBOARD",
	"PKILLED-SOMEONE",
	"DANGER-SENSE", // Montero 16-Sep-2018 - danger sense
	"QUEST",
	"\n"
};
const char* affected_bits2_ita[] = {
	"INVISIBILE-ANIMALI",
	"ARMATURA-ROVENTE",
	"REGISTRAZIONE",
	"IN-FURIA",
	"PARATA",
	"ORDINE-GRUPPO",
	"AFK",
	"PKILLER",
	"PERCEZIONE-PERICOLO",
	"MISSIONE",
	"\n"
};
/* Immunita/resistenze: indice = posizione del bit IMM_* (e_immunity_type) */
extern const char* immunity_names[];
extern const char* immunity_names_ita[];
const char* immunity_names[] = {
	"FIRE",
	"COLD",
	"LIGHTNING",
	"FORCE",
	"BLUDGEONING",
	"PIERCING",
	"SLASHING",
	"ACID",
	"POISON",
	"NECROTIC",
	"SLEEP",
	"CHARM",
	"HOLD",
	"NON-MAGIC",
	"+1",
	"+2",
	"+3",
	"+4",
	"RADIANT",
	"PSYCHIC",
	"THUNDER",
	"\n"
};
const char* immunity_names_ita[] = {
	"FUOCO",
	"FREDDO",
	"FULMINE",
	"FORZA",
	"IMPATTO",
	"PUNTA",
	"TAGLIO",
	"ACIDO",
	"VELENO",
	"NECROTICO",
	"SONNO",
	"CHARME",
	"PARALISI",
	"ARMI NON MAGICHE",
	"ARMI+1",
	"ARMI+2",
	"ARMI+3",
	"ARMI+4",
	"RADIANTE",
	"PSICHICO",
	"TUONO",
	"\n"
};
/* Apply degli oggetti: indice = valore APPLY_* (e_apply) */
extern const char* apply_types[];
extern const char* apply_types_ita[];
const char* apply_types[] = {
	"NONE",
	"STR",
	"DEX",
	"INT",
	"WIS",
	"CON",
	"CHR",
	"SEX",
	"LEVEL",
	"AGE",
	"CHAR_WEIGHT",
	"CHAR_HEIGHT",
	"MANA",
	"HIT",
	"MOVE",
	"GOLD",
	"EXP",
	"ARMOR",
	"HITROLL",
	"DAMROLL",
	"SAVING_PARA",
	"SAVING_ROD",
	"SAVING_PETRI",
	"SAVING_BREATH",
	"SAVING_SPELL",
	"SAVING_ALL",
	"RESISTANCE",
	"SUSCEPTIBILITY",
	"IMMUNITY",
	"SPELL AFFECT",
	"WEAPON SPELL",
	"EAT SPELL",
	"BACKSTAB",
	"KICK",
	"SNEAK",
	"HIDE",
	"BASH",
	"PICK",
	"STEAL",
	"TRACK",
	"HIT-N-DAM",
	"SPELLFAIL",
	"ATTACKS",
	"HASTE",
	"SLOW",
	"SPELL AFFECT 2",
	"FIND-TRAPS",
	"RIDE",
	"RACE-SLAYER",
	"ALIGN-SLAYER",
	"MANA-REGEN",
	"HIT-REGEN",
	"MOVE-REGEN",
	"MOD-THIRST",
	"MOD-HUNGER",
	"MOD-DRUNK",
	"T_STR",
	"T_INT",
	"T_DEX",
	"T_WIS",
	"T_CON",
	"T_CHR",
	"T_HPS",
	"T_MOVE",
	"T_MANA",
	"SPELLPOWER",
	"HIT-N-SP",
	"SKIP",
	"RESISTANCE",
	"RES-FIRE",
	"RES-COLD",
	"RES-LIGHTNING",
	"RES-FORCE",
	"RES-BLUDGEONING",
	"RES-PIERCING",
	"RES-SLASHING",
	"RES-ACID",
	"RES-POISON",
	"RES-NECROTIC",
	"RES-SLEEP",
	"RES-CHARM",
	"RES-HOLD",
	"RES-NON-MAGIC",
	"RES-+1",
	"RES-+2",
	"RES-+3",
	"RES-+4",
	"RES-RADIANT",
	"RES-PSYCHIC",
	"RES-THUNDER",
	"\n"
};
const char* apply_types_ita[] = {
	"NESSUNO",
	"FOR",
	"DES",
	"INT",
	"SAG",
	"COS",
	"CAR",
	"SESSO",
	"LIVELLO",
	"ETA'",
	"PESO",
	"ALTEZZA",
	"PUNTI MAGIA",
	"PUNTI FERITA",
	"PUNTI MOVIMENTO",
	"ORO",
	"EXP",
	"CA",
	"TIRO PER COLPIRE",
	"DANNO",
	"TS PARALISI",
	"TS BACCHETTE",
	"TS PIETRIFICAZIONE",
	"TS SOFFIO",
	"TS INCANTESIMI",
	"TS TUTTI",
	"RESISTENZA",
	"SUSCETTIBILITA'",
	"IMMUNITA'",
	"EFFETTO INCANTESIMO",
	"INCANTESIMO ARMA",
	"INCANTESIMO CIBO",
	"PUGNALATA ALLE SPALLE",
	"CALCIO",
	"FURTIVITA'",
	"NASCONDERSI",
	"SPALLATA",
	"SCASSINARE",
	"RUBARE",
	"TRACCIARE",
	"COLPIRE E DANNO",
	"FALLIMENTO MAGIA",
	"ATTACCHI",
	"ACCELERAZIONE",
	"RALLENTAMENTO",
	"EFFETTO INCANTESIMO 2",
	"TROVA TRAPPOLE",
	"CAVALCARE",
	"FLAGELLO RAZZA",
	"FLAGELLO ALLINEAMENTO",
	"RIGENERA PUNTI MAGIA",
	"RIGENERA PUNTI FERITA",
	"RIGENERA PUNTI MOVIMENTO",
	"SETE",
	"FAME",
	"UBRIACHEZZA",
	"T-FOR",
	"T-INT",
	"T-DES",
	"T-SAG",
	"T-COS",
	"T-CAR",
	"T-PUNTI FERITA",
	"T-PUNTI MOVIMENTO",
	"T-PUNTI MAGIA",
	"POTENZA MAGICA",
	"COLPIRE E POTENZA MAGICA",
	"IGNORATO",
	"RESISTENZA",
	"RES. FUOCO",
	"RES. FREDDO",
	"RES. FULMINE",
	"RES. FORZA",
	"RES. IMPATTO",
	"RES. PUNTA",
	"RES. TAGLIO",
	"RES. ACIDO",
	"RES. VELENO",
	"RES. NECROTICO",
	"RES. SONNO",
	"RES. CHARME",
	"RES. PARALISI",
	"RES. ARMI NON MAGICHE",
	"RES. ARMI+1",
	"RES. ARMI+2",
	"RES. ARMI+3",
	"RES. ARMI+4",
	"RES. RADIANTE",
	"RES. PSICHICO",
	"RES. TUONO",
	"\n"
};
/* Nomi spell/skill: indice 0-based = numero spell - 1 (i commenti N accanto alle voci sono il numero 1-based) */
extern const char* spells[];
extern const char* spells_ita[];
const char* spells[] = {
	"armor", /* 1 */
	"teleport",
	"bless",
	"blindness",
	"burning hands",
	"call lightning",
	"charm person",
	"chill touch",
	"clone",
	"colour spray",
	"control weather", /* 11 */
	"create food",
	"create water",
	"cure blind",
	"cure critic",
	"cure light",
	"curse",
	"detect evil",
	"detect invisibility",
	"detect magic",
	"detect poison", /* 21 */
	"dispel evil",
	"earthquake",
	"enchant weapon",
	"energy drain",
	"fireball",
	"harm",
	"heal",
	"invisibility",
	"lightning bolt",
	"locate object", /* 31 */
	"magic missile",
	"poison",
	"protection from evil",
	"remove curse",
	"sanctuary",
	"shocking grasp",
	"sleep",
	"strength",
	"summon",
	"ventriloquate", /* 41 */
	"word of recall",
	"remove poison",
	"sense life", /* 44 */
	/* RESERVED SKILLS */
	"sneak", /* 45 */
	"hide",
	"steal",
	"backstab",
	"pick",
	"kick", /* 50 */
	"bash",
	"rescue",
	/* NON-CASTABLE SPELLS (Scrolls/potions/wands/staffs) */
	"identify", /* 53 */
	"infravision",
	"cause light",
	"cause critical",
	"flamestrike",
	"dispel good",
	"weakness",
	"dispel magic",
	"knock",
	"know alignment",
	"animate dead",
	"paralyze",
	"remove paralysis",
	"fear",
	"acid blast", /* 67 */
	"water breath",
	"fly",
	"cone of cold", /* 70 */
	"meteor swarm",
	"ice storm",
	"shield",
	"monsum one",
	"monsum two",
	"monsum three",
	"monsum four",
	"monsum five",
	"monsum six",
	"monsum seven", /* 80 */
	"fireshield",
	"charm monster",
	"cure serious",
	"cause serious",
	"refresh",
	"second wind",
	"turn",
	"succor",
	"create light",
	"continual light", /* 90 */
	"calm",
	"stone skin",
	"conjure elemental",
	"true sight",
	"minor creation",
	"faerie fire",
	"faerie fog",
	"cacaodemon",
	"polymorph self",
	"mana", /* 100 */
	"astral walk",
	"resurrection",
	"heroes feast", /* 103 */
	"group fly",
	"breath",
	"web",
	"minor track",
	"major track",
	"golem",
	"find familiar", /* 110 */
	"changestaff",
	"holy word",
	"unholy word",
	"power word kill",
	"power word blind",
	"chain lightning",
	"scare",
	"aid",
	"command",
	"change form", /* 120 */
	"feeblemind",
	"shillelagh",
	"goodberry",
	"elemental blade",
	"animal growth",
	"insect growth",
	"creeping death",
	"commune",
	"animal summon one",
	"animal summon two", /* 130 */
	"animal summon three",
	"fire servant",
	"earth servant",
	"water servant",
	"wind servant",
	"reincarnate",
	"charm vegetable",
	"vegetable growth",
	"tree",
	"animate rock", /* 140 */
	"tree travel",
	"travelling",
	"animal friendship",
	"invis to animals",
	"slow poison",
	"entangle",
	"snare",
	"gust of wind",
	"barkskin",
	"sunray", /* 150 */
	"warp weapon",
	"heat stuff",
	"find traps",
	"firestorm",
	"haste",
	"slowness",
	"dust devil",
	"know monster",
	"transport via plant",
	"speak with plants", /* 160 */
	"silence",
	"sending",
	"teleport without error",
	"portal",
	"dragon ride",
	"mount",
	"", /* SPELL_NO_MESSAGE*/
	"minor heal",
	"mantra", /*SKILL_MANTRA*/
	"first aid", /* 170 */
	"sign language",
	"riding",
	"switch opponents",
	"dodge",
	"remove trap",
	"retreat",
	"quivering palm",
	"safe fall",
	"feign death",
	"hunt", /* 180 */
	"find trap",
	"spring leap",
	"disarm",
	"read magic",
	"evaluate",
	"spy",
	"doorbash",
	"swim",
	"necromancy",
	"vegetable lore", /* 190 */
	"demonology",
	"animal lore",
	"reptile lore",
	"people lore",
	"giant lore",
	"other lore", /* 196 */
	"disguise",
	"climb",
	"finger",
	"geyser", /* 200 SALVO descr */
	"mirror images",
	"tspy",
	"eavesdrop",
	"Parry",
	"miner", // ACIDUS 2003
	"green slime", /* SALVO descr */
	"berserk",
	"tan",
	"avoid back attack",
	"find food", /* 210 */
	"find water", /* 211 */
	"pray", /* spell Prayer, 212 */
	"memorizing",
	"bellow",
	"darkness",
	"minor invulnerability",
	"major invulnerability",
	"protection from drain",
	"protection from breath",
	"anti magic shell", /* anti magic shell */
	"doorway",
	"psi portal",
	"psi summon",
	"psi invisibility",
	"canibalize",
	"flame shroud",
	"aura sight",
	"great sight",
	"psionic blast",
	"hypnosis",
	"meditate",
	"scry",
	"adrenalize",
	"brew",
	"ration",
	"warcry",
	"blessing",
	"lay on hands",
	"heroic rescue",
	"dual wield",
	"psi shield",
	"protection from evil group",
	"prismatic spray",
	"incendiary cloud",
	"disintegrate",
	"language common",
	"language elvish",
	"language halfling",
	"language dwarvish",
	"language orcish",
	"language giantish",
	"language ogre",
	"language gnomish",
	"esp",
	"comprehend languages",
	"protection from fire",
	"protection from cold",
	"protection from energy",
	"protection from electricity",
	"enchant armor",
	"messenger",
	"protection fire breath",
	"protection frost breath",
	"protection electric breath",
	"protection acid breath",
	"protection gas breath",
	"wizardeye",
	"mind burn",
	"clairvoyance",
	"psionic danger sense",
	"psionic disintegrate",
	"telekinesis",
	"levitation",
	"cell adjustment",
	"chameleon",
	"psionic strength",
	"mind over body",
	"probability travel",
	"psionic teleport",
	"domination",
	"mind wipe",
	"psychic crush",
	"tower of iron will",
	"mindblank",
	"psychic impersonation",
	"ultra blast",
	"intensify",
	"spot",
	"immolation",
	"quest",
	"daimoku",
	"forge",
	"determine",
	"equilibrium",
	"!innate fly!", /* 295 INNATE_RACE_FLY */
	"!innate waterbreath!", /* 296 INNATE_RACE_WATERBREATH */
	"!innate infravision!", /* 297 INNATE_RACE_INFRAVISION */
	"!innate detect evil!", /* 298 INNATE_CLASS_DETECT_EVIL */
	"!innate prot evil!", /* 299 INNATE_CLASS_PROT_EVIL */
	"minor harm", /* 300 SPELL_MINOR_HARM */
	"manashield", /* 301 SPELL_MANASHIELD */
	"mind over matter", /* 302 SPELL_MIND_OVER_MATTER */
	"!ricordo hp!", /* 303 SPELL_RICORDO_HP (solo oggetti) */
	"!destino hp!", /* 304 SPELL_DESTINO_HP (solo oggetti) */
	"hilt smash", /* 305 SKILL_HILT_SMASH */
	"fury howl", /* 306 SKILL_FURY_HOWL */
	"pressure point", /* 307 SKILL_PRESSURE_POINT */
	"cheap shot", /* 308 SKILL_CHEAP_SHOT */
	"holy rebuke", /* 309 SPELL_HOLY_REBUKE */
	"tactical strike", /* 310 SKILL_TACTICAL_STRIKE */
	"spellshatter", /* 311 SPELL_SPELLSHATTER */
	"divine rebuke", /* 312 SPELL_DIVINE_REBUKE */
	"thornbind", /* 313 SPELL_THORNBIND */
	"mind spike", /* 314 SKILL_MIND_SPIKE */
	"protection from fire group", /* 315 SPELL_PROT_FIRE_GROUP */
	"protection from cold group", /* 316 SPELL_PROT_COLD_GROUP */
	"protection from energy group", /* 317 SPELL_PROT_ENERGY_GROUP */
	"protection from electricity group", /* 318 SPELL_PROT_ELEC_GROUP */
	"air bubble", /* 319 SPELL_AIR_BUBBLE */
	"ground by gravity", /* 320 SKILL_GROUND_GRAVITY */
	"\n"
};
const char* spells_ita[] = {
	"armatura magica",
	"teletrasporto",
	"benedizione",
	"cecita",
	"mani brucianti",
	"invocare il fulmine",
	"charme su persone",
	"tocco gelido",
	"clone",
	"spruzzo colorato",
	"controllare tempo atmosferico",
	"creare cibo",
	"creare acqua",
	"rimuovi cecita",
	"cura ferite critiche",
	"cura ferite leggere",
	"scagliare maledizione",
	"individuazione del male",
	"vedere invisibilita",
	"individuazione del magico",
	"individuazione del veleno",
	"dissolvi il male",
	"terremoto",
	"arma magica",
	"risucchio di energia",
	"palla di fuoco",
	"ferire",
	"guarigione",
	"invisibilita",
	"fulmine",
	"localizza oggetto",
	"dardo incantato",
	"veleno",
	"protezione dal male",
	"rimuovi maledizione",
	"santuario",
	"stretta folgorante",
	"sonno",
	"forza del toro",
	"evocazione",
	"ventriloquio",
	"parola del ritorno",
	"neutralizza veleno",
	"percezione della vita",
	"furtivita",
	"nascondersi",
	"rubare",
	"attacco furtivo",
	"scassinare serrature",
	"calcio",
	"spinta",
	"soccorrere",
	"identificare",
	"infravisione",
	"infliggi ferite leggere",
	"infliggi ferite critiche",
	"colpo infuocato",
	"dissolvi il bene",
	"debolezza",
	"dissolvi magie",
	"apertura",
	"rilevare allineamento",
	"animare morti",
	"paralisi",
	"rimuovi paralisi",
	"paura",
	"getto acido",
	"respirare sottacqua",
	"volare",
	"cono di freddo",
	"sciame di meteore",
	"tempesta di ghiaccio",
	"scudo",
	"evoca mostro I",
	"evoca mostro II",
	"evoca mostro III",
	"evoca mostro IV",
	"evoca mostro V",
	"evoca mostro VI",
	"evoca mostro VII",
	"scudo di fuoco",
	"charme sui mostri",
	"cura ferite gravi",
	"infliggi ferite gravi",
	"ristoro",
	"secondo fiato",
	"scacciare non morti",
	"rifugio",
	"luce",
	"fiamma perenne",
	"calmare emozioni",
	"pelle di pietra",
	"evoca elementale",
	"visione del vero",
	"creazione minore",
	"luminescenza",
	"nebbia fatata",
	"evocare demone",
	"autometamorfosi",
	"mana",
	"proiezione astrale",
	"resurrezione",
	"banchetto degli eroi",
	"volo di gruppo",
	"soffio",
	"ragnatela",
	"seguire tracce minore",
	"seguire tracce maggiore",
	"golem",
	"trova famiglio",
	"trasforma bastone",
	"parola sacra",
	"blasfemia",
	"parola del potere uccidere",
	"parola del potere accecare",
	"catena di fulmini",
	"spaventare",
	"aiuto",
	"comando",
	"cambiare forma",
	"demenza",
	"randello incantato",
	"bacche benefiche",
	"lama elementale",
	"crescita animale",
	"crescita degli insetti",
	"sciame mortale",
	"comunione",
	"richiamare animali I",
	"richiamare animali II",
	"richiamare animali III",
	"servo di fuoco",
	"servo di terra",
	"servo acquatico",
	"servo del vento",
	"reincarnazione",
	"charme su vegetale",
	"crescita vegetale",
	"forma arborea",
	"animare rocce",
	"traslazione arborea",
	"passo veloce",
	"amicizia con gli animali",
	"nascondersi agli animali",
	"ritarda veleno",
	"intralciare",
	"calappio",
	"folata di vento",
	"pelle di corteccia",
	"bagliore solare",
	"deformare arma",
	"riscaldare il metallo",
	"scopri trappole",
	"tempesta di fuoco",
	"velocita",
	"lentezza",
	"demoni di sabbia",
	"conosci mostro",
	"trasporto vegetale",
	"parlare con le piante",
	"silenzio",
	"inviare",
	"teletrasporto senza errore",
	"portale",
	"cavalca draghi",
	"cavalcatura",
	"",
	"guarigione minore",
	"mantra",
	"primo soccorso",
	"linguaggio dei segni",
	"cavalcare",
	"cambiare avversario",
	"schivare",
	"disinnescare trappole",
	"ritirata",
	"palmo tremante",
	"caduta morbida",
	"finta morte",
	"braccare",
	"trovare trappole",
	"balzo improvviso",
	"disarmare",
	"lettura del magico",
	"valutare",
	"spiare",
	"sfondare porte",
	"nuotare",
	"necromanzia",
	"conoscenza dei vegetali",
	"demonologia",
	"conoscenza degli animali",
	"conoscenza dei rettili",
	"conoscenza dei popoli",
	"conoscenza dei giganti",
	"altre conoscenze",
	"camuffare",
	"scalare",
	"colpo agli occhi",
	"getto bollente",
	"immagine speculare",
	"sentire rumori",
	"origliare",
	"parata",
	"minare",
	"melma verde",
	"furia berserker",
	"conciare pelli",
	"schivare prodigioso",
	"trova cibo",
	"trova acqua",
	"pregare",
	"memorizzare",
	"urlo",
	"oscurita",
	"globo minore di invulnerabilita",
	"globo maggiore di invulnerabilita",
	"protezione dalla necrosi",
	"protezione dal soffio",
	"campo anti-magia",
	"porta dimensionale",
	"portale psionico",
	"evocazione psionica",
	"invisibilita psionica",
	"cannibalizzare",
	"manto di fiamme",
	"visione delle aure",
	"visione potenziata",
	"deflagrazione psionica",
	"ipnosi",
	"meditare",
	"scrutare",
	"adrenalina",
	"preparare pozioni",
	"ricavare razioni",
	"grido di guerra",
	"benedire",
	"imposizione delle mani",
	"salvataggio eroico",
	"combattere con due armi",
	"scudo psionico",
	"protezione dal male di gruppo",
	"spruzzo prismatico",
	"nube incendiaria",
	"raggio disintegrante",
	"lingua comune",
	"lingua elfica",
	"lingua halfling",
	"lingua nanica",
	"lingua orchesca",
	"lingua dei giganti",
	"lingua degli ogre",
	"lingua gnomesca",
	"percezione extrasensoriale",
	"comprensione dei linguaggi",
	"protezione dal fuoco",
	"protezione dal freddo",
	"protezione dalla forza",
	"protezione dai fulmini",
	"incanta armatura",
	"inviare messaggio",
	"protezione dal soffio di fuoco",
	"protezione dal soffio gelido",
	"protezione dal soffio elettrico",
	"protezione dal soffio acido",
	"protezione dal soffio gassoso",
	"occhio arcano",
	"fiamme mentali",
	"chiaroveggenza",
	"sesto senso psionico",
	"disintegrazione psionica",
	"telecinesi",
	"levitazione",
	"alterazione cellulare",
	"camaleonte",
	"forza psionica",
	"dominio del corpo",
	"salto planare",
	"teletrasporto psionico",
	"dominare persone",
	"cancellazione mentale",
	"stritolamento psichico",
	"volonta di ferro",
	"vuoto mentale",
	"impersonificazione psichica",
	"deflagrazione suprema",
	"intensificare",
	"osservare",
	"immolazione",
	"missione",
	"daimoku",
	"forgiare",
	"determinare",
	"equilibrio",
	"!innato volo!",
	"!innato respira acqua!",
	"!innato infravisione!",
	"!innato rileva male!",
	"!innato prot male!",
	"ferita lacerante",
	"scudo di mana",
	"mente sulla materia",
	"!ricordo hp!",
	"!destino hp!",
	"colpo di elsa",
	"urlo selvaggio",
	"punto di pressione",
	"colpo sleale",
	"rimprovero sacro",
	"colpo tattico",
	"spezza incantesimi",
	"rimprovero divino",
	"laccio di spine",
	"spina mentale",
	"protezione dal fuoco di gruppo",
	"protezione dal freddo di gruppo",
	"protezione dalla forza di gruppo",
	"protezione dai fulmini di gruppo",
	"bolla d'aria",
	"ancora gravitazionale",
	"\n"
};
namespace {
/* Tabelle etichette (array terminati da "\n"). Il generatore accetta solo ASCII stampabile,
 * quindi l'output e' sempre UTF-8 valido; qui si fa solo l'escape JSON di " e \. */
void append_label_array(std::string& out, const char* const* table) {
	out += '[';
	for(std::size_t i = 0; std::string_view(table[i]) != "\n"; ++i) {
		if(i != 0) {
			out += ',';
		}
		out += '"';
		for(const char ch : std::string_view(table[i])) {
			if(ch == '"' || ch == '\\') {
				out += '\\';
			}
			out += ch;
		}
		out += '"';
	}
	out += ']';
}
} // namespace

std::string label_tables_json() {
	std::string out = "{";
	out += "\"item_types\":{\"kind\":\"index\",\"en\":";
	append_label_array(out, item_types);
	out += ",\"it\":";
	append_label_array(out, item_types_ita);
	out += "}";
	out += ",\"wear_bits\":{\"kind\":\"bit\",\"en\":";
	append_label_array(out, wear_bits);
	out += ",\"it\":";
	append_label_array(out, wear_bits_ita);
	out += "}";
	out += ",\"extra_bits\":{\"kind\":\"bit\",\"en\":";
	append_label_array(out, extra_bits);
	out += ",\"it\":";
	append_label_array(out, extra_bits_ita);
	out += "}";
	out += ",\"extra_bits2\":{\"kind\":\"bit\",\"en\":";
	append_label_array(out, extra_bits2);
	out += ",\"it\":";
	append_label_array(out, extra_bits2_ita);
	out += "}";
	out += ",\"affected_bits\":{\"kind\":\"bit\",\"en\":";
	append_label_array(out, affected_bits);
	out += ",\"it\":";
	append_label_array(out, affected_bits_ita);
	out += "}";
	out += ",\"affected_bits2\":{\"kind\":\"bit\",\"en\":";
	append_label_array(out, affected_bits2);
	out += ",\"it\":";
	append_label_array(out, affected_bits2_ita);
	out += "}";
	out += ",\"immunity_names\":{\"kind\":\"bit\",\"en\":";
	append_label_array(out, immunity_names);
	out += ",\"it\":";
	append_label_array(out, immunity_names_ita);
	out += "}";
	out += ",\"apply_types\":{\"kind\":\"index\",\"en\":";
	append_label_array(out, apply_types);
	out += ",\"it\":";
	append_label_array(out, apply_types_ita);
	out += "}";
	out += ",\"spells\":{\"kind\":\"index\",\"en\":";
	append_label_array(out, spells);
	out += ",\"it\":";
	append_label_array(out, spells_ita);
	out += "}";
	out += "}";
	return out;
}
}//namespace gates

