/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*AlarMUD*/
/* $Id: handler.c,v 1.2 2002/02/27 01:26:55 Thunder Exp $
 * */
/***************************  System  include ************************************/
#include <algorithm>
#include <cstring>
#include <strings.h>
#include <cstdio>
#include <cctype>
#include <cassert>
#include <cstdlib>
#include <cstdint>
#include <ctime>
#include <string>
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
#include "handler.hpp"
#include "act.info.hpp"
#include "act.obj.hpp"
#include "act.other.hpp"
#include "act.wizard.hpp"
#include "clan_symbol.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "editor_term.hpp"
#include "events.hpp"
#include "fight.hpp"
#include "interpreter.hpp"
#include "object_instance.hpp"
#include "mob.editor.hpp"
#include "utility.hpp"
#include "modify.hpp"
#include "opinion.hpp"
#include "reception.hpp"
#include "regen.hpp"
#include "spec_procs3.hpp"
#include "spell_parser.hpp"
#include "class_interrupt.hpp"
#include "procarea_exp.hpp"
#if USE_MYSQL
#include "toon_migration.hpp"
#endif

namespace Alarmud {



const char* fname(const char* namelist) {
#define ML 30
	static char holder[ML];
	int i=ML;
	char* point;

	if(namelist) {
		for(point = holder; isalpha(*namelist) && i ; i--,namelist++, point++) {
			*point = *namelist;
		}

		*point = '\0';
	}
	else {
		holder[ 0 ] = 0;
	}

	return(holder);
}


int split_string(char* str, const char* sep, char** argv)
/* str must be writable */
{
	char*        s;
	int        argc=0;
	SetLine(__FILE__,__LINE__);

	s = strtok(str, sep);
	SetLine(__FILE__,__LINE__);
	if(s) {
		SetLine(__FILE__,__LINE__);
		argv[argc++] = s;
		SetLine(__FILE__,__LINE__);
	}
	else {
		SetLine(__FILE__,__LINE__);
		*argv = str;
		SetLine(__FILE__,__LINE__);
		return 1;
	}
	SetLine(__FILE__,__LINE__);

	while((s = strtok(nullptr, sep))) {
		SetLine(__FILE__,__LINE__);
		argv[argc++] = s;
	}
	SetLine(__FILE__,__LINE__);
	return argc;
}

void reset_original_numattacks(struct char_data* ch) {

	int mklev;

	ch->mult_att = 1.0;

	if(HasClass(ch, CLASS_WARRIOR)  || HasClass(ch, CLASS_MONK) ||
			HasClass(ch,CLASS_BARBARIAN) || HasClass(ch, CLASS_PALADIN) ||
			HasClass(ch,CLASS_RANGER)) {

		if(HasClass(ch, CLASS_BARBARIAN)) {
			ch->mult_att+=(GET_LEVEL(ch, BARBARIAN_LEVEL_IND)*.05);
		}
		else if(HasClass(ch, CLASS_RANGER)) {
			ch->mult_att+=(GET_LEVEL(ch, RANGER_LEVEL_IND)*.05);
		}
		else if(HasClass(ch, CLASS_PALADIN)) {
			ch->mult_att+=(GET_LEVEL(ch, PALADIN_LEVEL_IND)*.05);
		}
		else if(HasClass(ch, CLASS_WARRIOR)) {
			ch->mult_att+=(GET_LEVEL(ch, WARRIOR_LEVEL_IND)*.05);
		}
		else {
			ch->mult_att+= (GET_LEVEL(ch, MONK_LEVEL_IND)/16.0);
			/* fix up damage stuff */
			mklev = GET_LEVEL(ch, MONK_LEVEL_IND) ; // Gaia 2001
			if(IS_SINGLE(ch)) {
				mklev++ ;
			}
			switch(mklev) {
			case 1:
			case 2:
			case 3:
				ch->specials.damnodice = 1;
				ch->specials.damsizedice = 3;
				break;
			case 4:
			case 5:
				ch->specials.damnodice = 1;
				ch->specials.damsizedice = 4;
				break;
			case 6:
			case 7:
			case 8:
			case 9:
			case 10:
			case 11:
				ch->specials.damnodice = 1;
				ch->specials.damsizedice = 6;
				break;
			case 12:
			case 13:
			case 14:
				ch->specials.damnodice = 2;
				ch->specials.damsizedice = 3;
				break;
			case 15:
			case 16:
			case 17:
			case 18:
			case 19:
				ch->specials.damnodice = 2;
				ch->specials.damsizedice = 4;
				break;
			case 20:
			case 21:
				ch->specials.damnodice = 3;
				ch->specials.damsizedice = 3;
				break;
			case 22:
			case 23:
			case 24:
			case 25:
			case 26:
				ch->specials.damnodice = 3;
				ch->specials.damsizedice = 4;
				break;
			case 27:
			case 28:
			case 29:
				ch->specials.damnodice = 4;
				ch->specials.damsizedice = 3;
				break;
			case 30:
			case 31:
			case 32:
			case 33:
			case 34:
				ch->specials.damnodice = 4;
				ch->specials.damsizedice = 4;
				break;
			case 35:
			case 36:
				ch->specials.damnodice = 4;
				ch->specials.damsizedice = 5;
				break;
			case 37:
			case 38:
			case 39:
			case 40:
			case 41:
				ch->specials.damnodice = 5;
				ch->specials.damsizedice = 4;
				break;
			case 42:
			case 43:
			case 44:
				ch->specials.damnodice = 6;
				ch->specials.damsizedice = 4;
				break;
			case 45:
			case 46:
			case 47:
			case 48:
			case 49:
				ch->specials.damnodice = 6;
				ch->specials.damsizedice = 5;
				break;
			case 50:
				ch->specials.damnodice = 8;
				ch->specials.damsizedice = 4;
				break; // Gaia 2001
			case 51:
				ch->specials.damnodice = 7;
				ch->specials.damsizedice = 5; // Gaia 2001
				break;
			case 52: // Gaia 2001
				ch->specials.damnodice = 8;
				ch->specials.damsizedice = 5;
				break;
			default:
				ch->specials.damnodice=1;
				ch->specials.damsizedice = 2;
				break;
			}
		}
	}
	else {
		ch->mult_att+=(GetMaxLevel(ch)*0.01);
		if(HasClass(ch,CLASS_CLERIC)) {
			ch->mult_att+=0.5;
		}
		if(HasClass(ch,CLASS_DRUID)) {
			ch->mult_att+=0.6;
		}
	}
	mudlog(LOG_PLAYERS,"%s: numatcks resetted to = %f",GET_NAME(ch),ch->mult_att);
}

/*****************************************************************************
 * Restituisce TRUE se str e' un nome della lista dei nomi in namelist.
 * Il nome in str deve essere completo, ossia niente abbreviazioni.
 * str puo' contenere piu' nomi in tal caso in namelist ci devono essere tutti
 * i nomi in str. Se str finisce con . in namelist ci devono essere solo i
 * nomi in str.
 * */

int isname(const char* str, const char* namelist) {
	char*        argv[100], *xargv[100];
	int        argc, xargc, i,j, exact;
	static char        buf[MAX_INPUT_LENGTH], names[MAX_INPUT_LENGTH], *s;
	char logbuf[255];
	SetStatus("isname");
	SetLine(__FILE__,__LINE__);
	if(!str || !namelist) {
		return(0);    /* Parm nulli. Torna falso*/
	}
	SetLine(__FILE__,__LINE__);
	if(strlen(str) > MAX_INPUT_LENGTH) {
		mudlog(LOG_SYSERR,"In isname: namelist too long: %s",namelist);
	}
	strncpy(buf, str,MAX_INPUT_LENGTH);
	buf[MAX_INPUT_LENGTH -1] = 0;
	SetLine(__FILE__,__LINE__);
	argc = split_string(buf, "- \t\n\r,", argv);
	SetLine(__FILE__,__LINE__);
	if(strlen(namelist) > MAX_INPUT_LENGTH) {
		mudlog(LOG_SYSERR,"In isname: namelist too long: %s",namelist);
	}
	strncpy(names, namelist,MAX_INPUT_LENGTH);
	names[MAX_INPUT_LENGTH -1] = 0;
	SetLine(__FILE__,__LINE__);
	xargc = split_string(names, "- \t\n\r,", xargv);
	SetLine(__FILE__,__LINE__);
	if(!argc) {
		return(0);
	}
	SetLine(__FILE__,__LINE__);
	s = argv[argc-1];
	SetLine(__FILE__,__LINE__);
	s += strlen(s);
	SetLine(__FILE__,__LINE__);
	if(*(--s) == '.') {
		SetLine(__FILE__,__LINE__);
		exact = 1;
		SetLine(__FILE__,__LINE__);
		*s = 0;
		SetLine(__FILE__,__LINE__);
	}
	else {
		SetLine(__FILE__,__LINE__);
		exact = 0;
	}
	/* the string has now been split into separate words with the '-'
	 replaced by string terminators.  pointers to the beginning of
	 each word are in argv */

	if(exact && argc != xargc) {
		return 0;
	}

	for(i=0; i<argc; i++) {
		for(j=0; j<xargc; j++) {
			SetLine(__FILE__,__LINE__);
			if(0==str_cmp(argv[i],xargv[j])) {
				SetLine(__FILE__,__LINE__);
				SetStatus(logbuf,"In");

				/*	    xargv[j] = nullptr; Fusse questo? */
				break;
			}
			SetLine(__FILE__,__LINE__);
		}
		if(j>=xargc) {
			return 0;
		}
	}
	SetLine(__FILE__,__LINE__);
	return 1;
}

/*****************************************************************************
 * Stessa cosa della procedura precedente solo che in str posso esserci delle
 * abbreviazioni.
 * */

int isname2(const char* str, const char* namelist) {
	char*  argv[100], *xargv[100];
	int   argc, xargc, i,j, exact;
	static char   buf[8000], names[8000], *s;
	SetLine(__FILE__,__LINE__);

	if(!str || !namelist) {
		return(0);    /* Parm nulli. Torna falso*/
	}
	SetLine(__FILE__,__LINE__);
	snprintf(buf, sizeof(buf), "%s", str);
	SetLine(__FILE__,__LINE__);
	argc = split_string(buf, "- \t\n\r,", argv);
	SetLine(__FILE__,__LINE__);

	snprintf(names, sizeof(names), "%s", namelist);
	SetLine(__FILE__,__LINE__);
	xargc = split_string(names, "- \t\n\r,", xargv);
	SetLine(__FILE__,__LINE__);

	s = argv[argc-1];
	SetLine(__FILE__,__LINE__);
	s += strlen(s);
	SetLine(__FILE__,__LINE__);
	if(*(--s) == '.') {
		SetLine(__FILE__,__LINE__);
		exact = 1;
		SetLine(__FILE__,__LINE__);
		*s = 0;
		SetLine(__FILE__,__LINE__);
	}
	else {
		SetLine(__FILE__,__LINE__);
		exact = 0;
		SetLine(__FILE__,__LINE__);
	}
	/* the string has now been split into separate words with the '-'
	 * replaced by string terminators.  pointers to the beginning of
	 * each word are in argv
	 */
	SetLine(__FILE__,__LINE__);

	if(exact && argc != xargc) {
		return FALSE;
	}
	SetLine(__FILE__,__LINE__);

	for(i=0; i < argc; i++) {
		SetLine(__FILE__,__LINE__);
		for(j = 0; j < xargc; j++) {
			SetLine(__FILE__,__LINE__);
			if(str_cmp2(argv[i], xargv[j]) == 0) {
				SetLine(__FILE__,__LINE__);
				xargv[j] = nullptr;
				SetLine(__FILE__,__LINE__);
				break;
			}
			SetLine(__FILE__,__LINE__);
		}
		SetLine(__FILE__,__LINE__);
		if(j>=xargc) {
			return FALSE;
		}
		SetLine(__FILE__,__LINE__);
	}
	SetLine(__FILE__,__LINE__);

	return TRUE;
}

void init_string_block(struct string_block* sb) {
	sb->data = static_cast<char*>(malloc(sb->size=128));
	*sb->data = '\0';
}

void append_to_string_block(struct string_block* sb, const char* str) {
	int        len;
	len = strlen(sb->data) + strlen(str) + 1;
	if(len > sb->size) {
		if(len > (sb->size*=2)) {
			sb->size = len;
		}
		sb->data = static_cast<char*>(realloc(sb->data, sb->size));
	}
	strcat(sb->data, str);
}

void page_string_block(struct string_block* sb, struct char_data* ch) {
	page_string(ch->desc, sb->data, 1);
}

void destroy_string_block(struct string_block* sb) {
	free(sb->data);
	sb->data = nullptr;
}

/* Legacy ubyte points.*_gain (@ ghit e simili): resta 0..255. */
#define SECURE_INCR(act,gain) act=(gain>0?MIN(255,act+gain):MAX(0,act+gain))
/* APPLY_*_REGEN su eq_regen (sh_int runtime, fuori char_point_data). */
constexpr int kEqRegenApplyMax = 1000;
#define SECURE_INCR_REGEN(act, gain)                                           \
	do {                                                                       \
		const int _n = static_cast<int>(act) + static_cast<int>(gain);         \
		(act) = static_cast<sh_int>((gain) > 0 ? MIN(kEqRegenApplyMax, _n)     \
											   : MAX(0, _n));                  \
	} while(0)

void affect_modify(struct char_data* ch,byte loc, long mod, long bitv,bool add) {
	int i;

	if(!ch) {
		return;
	}
	if(loc == APPLY_SKIP) {
		return;
	}
	if(loc >= E_APPLY_COUNT) {
		return;
	}
	/* APPLY_RESISTANCE: bitvector = elemento IMM_*, non bit AFF_*.
	 * Lo legge solo SyncImmunities (affect_total). */
	if(loc == APPLY_RESISTANCE) {
		return;
	}

	/* IMMUNE / SUSC / M_IMMUNE: niente SET/REMOVE qui.
	 * Li ricostruisce SyncImmunities (affect_total) da innate/base + eq + affect.
	 * AddAffects (golem) deve OR-are i bit oggetto e CaptureImmunityBase. */
	if(loc == APPLY_IMMUNE || loc == APPLY_SUSC || loc == APPLY_M_IMMUNE) {
		(void)add;
		(void)mod;
	}
	else if(loc == APPLY_SPELL) {
		if(add) {
			SET_BIT(ch->specials.affected_by, mod);
		}
		else {
			REMOVE_BIT(ch->specials.affected_by, mod);
		}
	}
	else if(loc == APPLY_WEAPON_SPELL) {
		return;
	}
	else if(loc == APPLY_AFF2) {
		if(add) {
			SET_BIT(ch->specials.affected_by2, bitv);
            SET_BIT(ch->specials.affected_by2, mod);
		}
		else {
			REMOVE_BIT(ch->specials.affected_by2, bitv);
            REMOVE_BIT(ch->specials.affected_by2, mod);
		}
		return;
	}
	else {
		if(add) {
			SET_BIT(ch->specials.affected_by, bitv);
		}
		else {
			REMOVE_BIT(ch->specials.affected_by, bitv);
			mod = -mod;
		}
	}


	/* APPLY_RES_<TIPO> sugli oggetti: il modifier sono punti di resistenza,
	 * sommati solo da SyncImmunities (affect_total). Il bitvector dell'oggetto
	 * e' gia' stato applicato sopra come per gli altri apply numerici. */
	if(IsApplyResLocation(loc)) {
		return;
	}

	switch(loc) {
	case APPLY_NONE:
	case APPLY_AFF2:
		break;

	case APPLY_STR: {
		int nTmpAdd = GET_ADD(ch);
		if(-mod > GET_STR(ch)) {
			mod = -GET_STR(ch);
		}
		GET_STR(ch) += mod;
		if(GET_STR(ch) > 18 && GET_STR(ch) > MaxStrForRace(ch)) {
			nTmpAdd += (GET_STR(ch) - 18) * 10;
		}
		while(nTmpAdd > 100 && GET_STR(ch) < MaxStrForRace(ch)) {
			GET_STR(ch) +=1;
			nTmpAdd -= 100;
		}
		if(nTmpAdd > 100) {
			nTmpAdd = 100;
		}
		if(GET_STR(ch) > MaxStrForRace(ch)) {
			GET_STR(ch) = MaxStrForRace(ch);
		}
		GET_ADD(ch) = (sbyte)nTmpAdd;   /* nTmpAdd dovrebbe essere fra 0 e 100 */
		break;
	}

	case APPLY_DEX:
		if((-mod) > GET_DEX(ch)) {
			mod = -GET_DEX(ch);
		}
		GET_DEX(ch) += mod;
		if(GET_DEX(ch) > MaxDexForRace(ch)) {
			GET_DEX(ch)=MaxDexForRace(ch);
		}
		break;

	case APPLY_INT:
		if((-mod) > GET_INT(ch)) {
			mod = -GET_INT(ch);
		}
		GET_INT(ch) += mod;
		if(GET_INT(ch) > MaxIntForRace(ch)) {
			GET_INT(ch) = MaxIntForRace(ch);
		}

		break;

	case APPLY_WIS:
		if((-mod) > GET_WIS(ch)) {
			mod = -GET_WIS(ch);
		}
		GET_WIS(ch) += mod;
		if(GET_WIS(ch) > MaxWisForRace(ch)) {
			GET_WIS(ch) = MaxWisForRace(ch);
		}

		break;

	case APPLY_CON:
		if((-mod) > GET_CON(ch)) {
			mod = -GET_CON(ch);
		}
		GET_CON(ch) += mod;
		if(GET_CON(ch) > MaxConForRace(ch)) {
			GET_CON(ch) =MaxConForRace(ch);
		}
		break;

	case APPLY_SEX:
		GET_SEX(ch) = (!(ch->player.sex-1))+1;
		break;

	case APPLY_CHR:
		if((-mod) > GET_CHR(ch)) {
			mod = -GET_CHR(ch);
		}
		GET_CHR(ch) += mod;
		if(GET_CHR(ch) > MaxChrForRace(ch)) {
			GET_CHR(ch) = MaxChrForRace(ch);
		}

		break;

	case APPLY_LEVEL:
		break;

	case APPLY_AGE:
		ch->player.time.birth -= SECS_PER_MUD_YEAR*mod;
		break;

	case APPLY_CHAR_WEIGHT:
		GET_WEIGHT(ch) += mod;
		break;

	case APPLY_CHAR_HEIGHT:
		GET_HEIGHT(ch) += mod;
		break;

	case APPLY_MANA:
		ch->points.max_mana+=mod;
		break;

	case APPLY_HIT:
		ch->points.max_hit+=mod;
		break;

	case APPLY_MOVE:
		ch->points.max_move+=mod;
		break;

	case APPLY_GOLD:
		break;


	case APPLY_EXP:
		break;

	case APPLY_AC:
		GET_AC(ch) += mod;
		break;

	case APPLY_HITROLL:
		GET_HITROLL(ch) += mod;
		break;

	case APPLY_DAMROLL:
		GET_DAMROLL(ch) += mod;
		break;

	case APPLY_SPELLPOWER:
		GET_EQ_SPELLPOWER(ch) += mod;
		break;

	case APPLY_HITNSP:
		GET_HITROLL(ch) += mod;
		GET_EQ_SPELLPOWER(ch) += mod;
		break;

	/* negatives make saving throws better */

	case APPLY_SAVING_PARA:
		ch->specials.apply_saving_throw[0] += mod;
		break;

	case APPLY_SAVING_ROD:
		ch->specials.apply_saving_throw[1] += mod;
		break;

	case APPLY_SAVING_PETRI:
		ch->specials.apply_saving_throw[2] += mod;
		break;

	case APPLY_SAVING_BREATH:
		ch->specials.apply_saving_throw[3] += mod;
		break;

	case APPLY_SAVING_SPELL:
		ch->specials.apply_saving_throw[4] += mod;
		break;

	case APPLY_SAVE_ALL: {
		for(i=0; i<=4; i++) {
			ch->specials.apply_saving_throw[i] += mod;
		}
	}
	break;
	case APPLY_IMMUNE:
		break;
	case APPLY_SUSC:
		break;
	case APPLY_M_IMMUNE:
		break;
	case APPLY_SPELL:
		break;
	case APPLY_HITNDAM:
		GET_HITROLL(ch) += mod;
		GET_DAMROLL(ch) += mod;
		break;
	case APPLY_WEAPON_SPELL:
	case APPLY_EAT_SPELL:
		break;
	case APPLY_BACKSTAB:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_BACKSTAB].learned+ mod) >=100) {
			ch->skills[SKILL_BACKSTAB].learned=100;
		}
		else {
			ch->skills[SKILL_BACKSTAB].learned += mod;
		}
		break;
	case APPLY_KICK:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_KICK].learned+ mod) >=100) {
			ch->skills[SKILL_KICK].learned=100;
		}
		else {
			ch->skills[SKILL_KICK].learned += mod;
		}
		break;
	case APPLY_SNEAK:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_SNEAK].learned+ mod) >=100) {
			ch->skills[SKILL_SNEAK].learned=100;
		}
		else {
			ch->skills[SKILL_SNEAK].learned += mod;
		}
		break;
	case APPLY_HIDE:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_HIDE].learned+ mod) >=100) {
			ch->skills[SKILL_HIDE].learned=100;
		}
		else {
			ch->skills[SKILL_HIDE].learned += mod;
		}
		break;
	case APPLY_BASH:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_BASH].learned+ mod) >=100) {
			ch->skills[SKILL_BASH].learned=100;
		}
		else {
			ch->skills[SKILL_BASH].learned += mod;
		}
		break;
	case APPLY_PICK:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_PICK_LOCK].learned+ mod) >=100) {
			ch->skills[SKILL_PICK_LOCK].learned=100;
		}
		else {
			ch->skills[SKILL_PICK_LOCK].learned += mod;
		}
		break;
	case APPLY_STEAL:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_STEAL].learned+ mod) >=100) {
			ch->skills[SKILL_STEAL].learned=100;
		}
		else {
			ch->skills[SKILL_STEAL].learned += mod;
		}
		break;
	case APPLY_TRACK:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_HUNT].learned+ mod) >=100) {
			ch->skills[SKILL_HUNT].learned=100;
		}
		else {
			ch->skills[SKILL_HUNT].learned += mod;
		}
		break;

	case APPLY_SPELLFAIL:
		ch->specials.spellfail += mod;
		break;

	case APPLY_HASTE:
		if(mod > 0) {
			ch->mult_att *= 2.0;
		}
		else if(mod < 0) {
			ch->mult_att /= 2.0;
		}
		break;

	case APPLY_SLOW:
		if(mod > 0) {
			ch->mult_att /= 2.0;
		}
		else if(mod < 0) {
			ch->mult_att *= 2.0;
		}
		break;

	case APPLY_ATTACKS:
		break;

	case APPLY_FIND_TRAPS:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_FIND_TRAP].learned+ mod) >=100) {
			ch->skills[SKILL_FIND_TRAP].learned=100;
		}
		else {
			ch->skills[SKILL_FIND_TRAP].learned += mod;
		}
		break;

	case APPLY_RIDE:
		if(!ch->skills) {
			return;
		}
		if((int)(ch->skills[SKILL_RIDE].learned+ mod) >=100) {
			ch->skills[SKILL_RIDE].learned=100;
		}
		else {
			ch->skills[SKILL_RIDE].learned += mod;
		}
		break;

	case APPLY_RACE_SLAYER:
	case APPLY_ALIGN_SLAYER:
		break;

	case APPLY_MANA_REGEN:
		/* Add solo su eq_regen; in remove scarica anche points.*_gain legacy
		 * (vecchio path ubyte) cosi' affect_total/save non doppia i bonus. */
		SECURE_INCR_REGEN(ch->eq_regen.mana, mod);
		if(mod < 0) {
			SECURE_INCR(ch->points.mana_gain, mod);
		}
		break;

	case APPLY_HIT_REGEN:
		SECURE_INCR_REGEN(ch->eq_regen.hit, mod);
		if(mod < 0) {
			SECURE_INCR(ch->points.hit_gain, mod);
		}
		break;

	case APPLY_MOVE_REGEN:
		SECURE_INCR_REGEN(ch->eq_regen.move, mod);
		if(mod < 0) {
			SECURE_INCR(ch->points.move_gain, mod);
		}
		break;


	/* set hunger/thirst/drunk to MOD value */

	case APPLY_MOD_THIRST:
		ch->specials.conditions[THIRST] = mod;
		break;
	case APPLY_MOD_HUNGER:
		ch->specials.conditions[FULL] =mod;
		break;
	case APPLY_MOD_DRUNK:
		ch->specials.conditions[DRUNK] =mod;
		break;


	/* set these attribs to the mod givin the attrib setting the VALUE,
	 * not mod */
	case APPLY_T_STR:
	case APPLY_T_INT:
	case APPLY_T_DEX:
	case APPLY_T_WIS:
	case APPLY_T_CON:
	case APPLY_T_CHR:
	case APPLY_T_HPS:
	case APPLY_T_MOVE:
	case APPLY_T_MANA:
		break;

	default:

		mudlog(LOG_SYSERR,
			   "Unknown apply adjust attempt for %s (handler.c, affect_modify).",
			   GET_NAME(ch));
		break;

	} /* switch */

}


/* True se l'equipaggiamento indossato concede AFF_INVISIBLE
 * (bitvector dell'oggetto o apply APPLY_SPELL con AFF_INVISIBLE). */
bool equipment_grants_invis(struct char_data* ch) {
	for(int i = 0; i < MAX_WEAR; i++) {
		struct obj_data* o = ch->equipment[i];
		if(!o) {
			continue;
		}
		if(IS_SET(o->obj_flags.bitvector, AFF_INVISIBLE)) {
			return true;
		}
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			if(o->affected[j].location == APPLY_SPELL &&
					IS_SET(o->affected[j].modifier, AFF_INVISIBLE)) {
				return true;
			}
		}
	}
	return false;
}

/* True se un affect attivo (es. SPELL_INVISIBLE, invis di gruppo) concede AFF_INVISIBLE. */
static bool affects_grant_invis(struct char_data* ch) {
	for(struct affected_type* af = ch->affected; af; af = af->next) {
		if(IS_SET(af->bitvector, AFF_INVISIBLE)) {
			return true;
		}
		if(af->location == APPLY_SPELL && IS_SET(af->modifier, AFF_INVISIBLE)) {
			return true;
		}
	}
	return false;
}

/* This updates a character by subtracting everything he is affected by */
/* restoring original abilities, and then affecting all again           */
void affect_total(struct char_data* ch) {
	struct affected_type* af;
	int i,j;
	if(!GET_NAME(ch)) {
		return;
	}


	if(!HasClass(ch, CLASS_MONK)) {
		GET_AC(ch) -= dex_app[(int)GET_DEX(ch) ].defensive;
	}

	for(i=0; i<MAX_WEAR; i++) {
		if(ch->equipment[i]) {
			for(j=0; j<MAX_OBJ_AFFECT; j++)
				affect_modify(ch, ch->equipment[i]->affected[j].location,
							  ch->equipment[i]->affected[j].modifier,
							  ch->equipment[i]->obj_flags.bitvector, FALSE);
			if(GET_ITEM_TYPE(ch->equipment[ i ]) == ITEM_ARMOR) {
				GET_AC(ch) += apply_ac(ch, i);
			}
		}
	}

	for(af = ch->affected; af; af=af->next)
		affect_modify(ch, af->location,  af->modifier, af->bitvector,
					  FALSE);

	ch->tmpabilities = ch->abilities;
	if(IS_PC(ch)) {
		// Il poly riparte dalla CA naturale della forma.
		GET_AC(ch) = IS_POLY(ch) ? ch->poly_base_ac : 100;
		if(HasClass(ch, CLASS_MONK)) {
			GET_AC(ch) -= MIN(150, (GET_LEVEL(ch, MONK_LEVEL_IND)*5));
		}
		/* Base 101; gli apply eq/spell vengono rimesi sotto. */
		ch->specials.spellfail = 101;
	}

	for(i=0; i<MAX_WEAR; i++) {
		if(ch->equipment[i]) {
			for(j=0; j<MAX_OBJ_AFFECT; j++)
				affect_modify(ch, ch->equipment[i]->affected[j].location,
							  ch->equipment[i]->affected[j].modifier,
							  ch->equipment[i]->obj_flags.bitvector, TRUE);
			if(GET_ITEM_TYPE(ch->equipment[ i ]) == ITEM_ARMOR) {
				GET_AC(ch) -= apply_ac(ch, i);
			}
		}
	}

	for(af = ch->affected; af; af=af->next)
		affect_modify(ch, af->location, af->modifier,
					  af->bitvector, TRUE);

	/* PC: rebuild immune/M_immune/susc from innate + eq + affects so that
	 * REMOVE_BIT on one source cannot wipe overlapping innate/other sources. */
	SyncImmunities(ch);

	/* In combattimento l'equipaggiamento non rimette AFF_INVISIBLE
	 * (evita "appare improvvisamente!" a ogni round, es. swap dual wield).
	 * Lo spell invisibility resta valido; stop_fighting() lo ripristina. */
	if(ch->specials.fighting && IS_SET(ch->specials.affected_by, AFF_INVISIBLE) &&
			equipment_grants_invis(ch) && !affects_grant_invis(ch)) {
		REMOVE_BIT(ch->specials.affected_by, AFF_INVISIBLE);
	}

	if(IS_PC(ch)) {
		/* Bonus editpool: valori positivi riducono lo spellfail (segno negativo).
		 * L'overedit spellfail da' bonus reale. */
		ch->specials.spellfail -= ch->edit_spellfail;
		ch->specials.spellfail -= ch->overedit_spellfail;
	}

	if(!HasClass(ch, CLASS_MONK)) {
		GET_AC(ch) += dex_app[(int)GET_DEX(ch) ].defensive;
	}
#if 1
	/* this I think worked, wanna test it without and see what happens */
	/* I think dex items cause this to wack peoples AC out... msw */

	/* Infatti i "dex items" creavano problemi. Ma la soluzione e' nel
	 * rimettere a 0 l'AC quando si tolgono tutti gli affect.
	 * Questo viene fatto in affect_total(). Benem
	 */

	const int ac_floor = procarea_is_procarea_victim(ch) ? -200 : -100;
	if(GET_AC(ch) < ac_floor) {
		GET_AC(ch) = ac_floor;
	}
	if(GET_AC(ch) > 100) {
		GET_AC(ch) = 100;
	}
#endif

	/* Make certain values are between 0..25, not < 0 and not > 25! */

	i = (IS_NPC(ch) || GetMaxLevel(ch) >= MAESTRO_DEI_CREATORI ? 25 :18);

	if(IS_NPC(ch) || IS_IMMORTAL(ch)) {
		GET_DEX(ch) = MAX(3,MIN(GET_DEX(ch), 25));
		GET_INT(ch) = MAX(3,MIN(GET_INT(ch), 25));
		GET_WIS(ch) = MAX(3,MIN(GET_WIS(ch), 25));
		GET_CON(ch) = MAX(3,MIN(GET_CON(ch), 25));
		GET_STR(ch) = MAX(3,GET_STR(ch));
		GET_CHR(ch) = MAX(3,MIN(GET_CHR(ch), 25));
	}
	else {
		GET_DEX(ch) = MAX(3,MIN(GET_DEX(ch), MaxDexForRace(ch)));
		GET_INT(ch) = MAX(3,MIN(GET_INT(ch), MaxIntForRace(ch)));
		GET_WIS(ch) = MAX(3,MIN(GET_WIS(ch), MaxWisForRace(ch)));
		GET_CON(ch) = MAX(3,MIN(GET_CON(ch), MaxConForRace(ch)));
		GET_STR(ch) = MAX(3,GET_STR(ch));
		GET_CHR(ch) = MAX(3,MIN(GET_CHR(ch), MaxChrForRace(ch)));
	}
	if(IS_NPC(ch) || GetMaxLevel(ch) >= MAESTRO_DEI_CREATORI) {
		GET_STR(ch) = MIN(GET_STR(ch), i);
	}
	else {
		if(GET_STR(ch) > 18) {
			i = GET_ADD(ch) + ((GET_STR(ch)-18)*10);
			GET_ADD(ch) = MIN(i, 100);
			if(GET_STR(ch) > MaxStrForRace(ch)) {
				GET_STR(ch) = MaxStrForRace(ch);
			}
		}
	}
	/* update regen rates (for age) */
	alter_hit(ch, 0);
	alter_mana(ch, 0);
	alter_move(ch, 0);
}

/* Insert an affect_type in a char_data structure
 * Automatically sets apropriate bits and apply's */
void affect_to_char(struct char_data* ch, struct affected_type* af) {
	struct affected_type* affected_alloc;


	CREATE(affected_alloc, struct affected_type, 1);

	*affected_alloc = *af;
	affected_alloc->next = ch->affected;
	ch->affected = affected_alloc;
	affect_modify(ch, af->location,af->modifier,af->bitvector, TRUE);
	affect_total(ch);

}



/* Remove an affected_type structure from a char (called when duration
						  * reaches zero). Pointer *af must never be NIL! Frees mem and calls
 * affect_location_apply                                                */

void affect_remove(struct char_data* ch, struct affected_type* af) {
	struct affected_type* hjp;

    if(!ch) {
        mudlog(LOG_SYSERR, "char %s doesn't exist in affect_remove function",
               GET_NAME(ch));
        return;
    }

	if(!ch->affected) {
		mudlog(LOG_SYSERR, "affect removed from char %s without affect",
			   GET_NAME(ch));
		return;
	}

	/* Curious to see if af is really non nullptr */
	if(!af) {
		mudlog(LOG_SYSERR, "af is NULL! in affect_remove()");
		return;
	}

	affect_modify(ch, af->location, af->modifier, af->bitvector, FALSE);


	/* remove structure *af from linked list */

	if(ch->affected == af) {
		/* remove head of list */
		ch->affected = af->next;
	}
	else {
		for(hjp = ch->affected; (hjp) && (hjp->next) && (hjp->next != af);
				hjp = hjp->next);

		if(hjp->next != af) {
			mudlog(LOG_SYSERR, "Could not locate affected_type in ch->affected. "
				   "(handler.c, affect_remove)");
			return;
		}
		hjp->next = af->next; /* skip the af element */
	}

	free(af);
	PushStatus("affect_total");
	affect_total(ch);
	PopStatus();
}

/* Call affect_remove with every spell of spelltype "skill" */
void affect_from_char(struct char_data* ch, short skill) {
	struct affected_type* hjp, *pNext;

	if(IsInnateAffectType(skill)) {
		return;
	}

	for(hjp = ch->affected; hjp; hjp = pNext) {
		pNext = hjp->next;
		if(hjp->type == skill) {
			affect_remove(ch, hjp);
		}
	}
}
/* Rimuove UNA spell di tipo skill */
void one_affect_from_char(struct char_data* ch, short skill) {
	struct affected_type* hjp, *pNext;

	for(hjp = ch->affected; hjp; hjp = pNext) {
		pNext = hjp->next;
		if(hjp->type == skill) {
			affect_remove(ch, hjp);
			return;
		}
	}
	return;
}



/* Return if a char is affected by a spell (SPELL_XXX), nullptr indicates
 *  not affected
 * */
int how_many_spell(struct char_data* ch, short skill) {
	struct affected_type* hjp;
	int howmany=0;
	for(hjp = ch->affected; hjp; hjp = hjp->next)
		if(hjp->type == skill) {
			howmany++;
		}

	return(howmany);
}


bool affected_by_spell(struct char_data* ch, short skill) {
	struct affected_type* hjp;

	for(hjp = ch->affected; hjp; hjp = hjp->next) {
		if(reinterpret_cast<uintptr_t>(hjp) < 1000) {
			mudlog(LOG_SYSERR,"Invalid affected address for %s",GET_NAME(ch));
			continue;
		}
		if(hjp->type == skill) {
			return(TRUE);
		}
	}
	return(FALSE);
}



void affect_join(struct char_data* ch, struct affected_type* af,
				 bool avg_dur, bool avg_mod) {
	struct affected_type* hjp, *pNext = nullptr;
	bool found = FALSE;

	for(hjp = ch->affected; !found && hjp; hjp = pNext) {
		pNext = hjp->next;
		if(hjp->type == af->type) {
			af->duration += hjp->duration;
			if(avg_dur) {
				af->duration /= 2;
			}

			af->modifier += hjp->modifier;
			if(avg_mod) {
				af->modifier /= 2;
			}

			affect_remove(ch, hjp);
			affect_to_char(ch, af);
			found = TRUE;
		}
	}
	if(!found) {
		affect_to_char(ch, af);
	}
}


/* move a player out of a room */
void char_from_room(struct char_data* ch) {
	struct char_data* i;
	struct room_data* rp;

	/* righe compatte del combattimento ancora in sospeso: escono finche'
	 * ch e' ancora nella stanza */
	compact_combat_forget(ch);

	if(ch->in_room == NOWHERE) {
		mudlog(LOG_SYSERR, "%s is in room NOWHERE (handler.c, char_from_room)",
			   GET_NAME_DESC(ch));
		return;
	}
	/* Alar: anticipato il check sulla validit� della stanza */
	rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		mudlog(LOG_SYSERR, "%s is not in a valid room %ld (char_from_room)",
			   GET_NAME_DESC(ch), ch->in_room);
		return;
	}
	if(ch->equipment[ WEAR_LIGHT ])
		if(ch->equipment[ WEAR_LIGHT ]->obj_flags.type_flag == ITEM_LIGHT)
			if(ch->equipment[ WEAR_LIGHT ]->obj_flags.value[ 2 ]) { /* Light is ON */
				rp->light--;
			}


	if(ch == rp->people) { /* head of list */
		rp->people = ch->next_in_room;
	}
	else {
		/* locate the previous element */
		for(i = rp->people; i && i->next_in_room != ch; i = i->next_in_room) ;
		if(i) {
			i->next_in_room = ch->next_in_room;
		}
		else
			mudlog(LOG_SYSERR, "%s was not in people list of his room %ld "
				   "(char_from_room)", GET_NAME_DESC(ch),
				   ch->in_room);
	}

	ch->in_room = NOWHERE;
	ch->next_in_room = 0;
}


/* place a character in a room */
void char_to_room(struct char_data* ch, long room) {
	struct room_data* rp;

	rp = real_roomp(room);
	if(!rp) {
		room = 0;
		rp = real_roomp(room);
		if(!rp) {
			mudlog(LOG_SYSERR,"Stanza zero inesistente");
			assert(false);
		}
	}
	ch->next_in_room = rp->people;
	rp->people = ch;
	ch->in_room = room;

	if(ch->equipment[ WEAR_LIGHT ]) {
		if(ch->equipment[ WEAR_LIGHT ]->obj_flags.type_flag == ITEM_LIGHT) {
			if(rp->sector_type != SECT_UNDERWATER || room_has_air_bubble(rp)) {
				if(ch->equipment[ WEAR_LIGHT ]->obj_flags.value[ 2 ]) {
					rp->light++; /* Light is ON */
					if(rp->light < 1) {
						rp->light = 1;
					}
				}
			}
			else {
				if(ch->equipment[ WEAR_LIGHT ]->obj_flags.value[ 2 ] > 0) {
					send_to_char("Your light source is extinguished instantyl!\n\r", ch);
					ch->equipment[ WEAR_LIGHT ]->obj_flags.value[ 2 ] = 0;
				}
				else {
					rp->light++;
					if(rp->light < 1) {
						rp->light = 1;
					}
				}
			}
		}
	}

	if(IS_SET(TELE_COUNT, rp->tele_mask) && rp->tele_cnt > 0) {
		/* this is a teleport countdown room */
		ch->nTeleCount = rp->tele_cnt;
	}

	if(IS_PC(ch)) {
		if(zone_table[ rp->zone ].start == 0) {
			mudlog(LOG_CHECK, "Zone inizializzata da %s.", GET_NAME_DESC(ch));
			/* start up the zone.  */
			reset_zone(rp->zone);
		}
		/* REQUIEM 2026: caccia fissa — unico collo di bottiglia per ogni
		 * ingresso stanza (camminata, portal, astral, tree, doorway, skill
		 * psioniche, goto): spawn preda all'ingresso zona o fail all'uscita. */
		QuestHuntOnEnterRoom(ch);
	}
}


/* give an object to a char   */
void obj_to_char(struct obj_data* object, struct char_data* ch) {
#if 1
	if(!object) {
		mudlog(LOG_SYSERR, "!object in obj_to_char!");
		return;
	}
	if(!ch) {
		mudlog(LOG_SYSERR, "!ch in obj_to_char for object <%s>, could be bogus "
			   "maximum for the obj in the zone file", object->name);
		return;
	}
#endif

	if(!(!object->in_obj && !object->carried_by && !object->equipped_by &&
			object->in_room == NOWHERE)) {
		/*  Probabilmente non e stata chiamata obj_from_char */
		/*  oppure e' stata chiamata da Oload, in questo caso obj_from_char
		    fa crashare il mud! Gaia 2001 */

		mudlog(LOG_SYSERR,
			   "Oggetto %s: per darlo a %s lo tolgo al proprietario.",
			   object->name,
			   GET_NAME(ch));
		obj_from_char(object);

	}


	if(ch->carrying) {
		object->next_content = ch->carrying;
	}
	else {
		object->next_content = 0;
	}

	ch->carrying = object;
	object->carried_by = ch;
	object->in_room = NOWHERE;
	object->equipped_by = 0;
	object->in_obj = 0;
	IS_CARRYING_W(ch) += GET_OBJ_WEIGHT(object);
	IS_CARRYING_N(ch)++;

}

void sync_char_carry_counts(struct char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	int count = 0;
	int weight = 0;
	for(struct obj_data* obj = ch->carrying; obj != nullptr; obj = obj->next_content) {
		++count;
		weight += GET_OBJ_WEIGHT(obj);
	}
#if EQPESANTE
	/* Stessa regola di equip_char: eq indossato pesa, zaino (WEAR_BACK) no. */
	for(int i = 0; i < MAX_WEAR; ++i) {
		if(ch->equipment[i] == nullptr || i == WEAR_BACK) {
			continue;
		}
		weight += GET_OBJ_WEIGHT(ch->equipment[i]);
	}
#endif
	if(count > 255) {
		mudlog(LOG_SYSERR, "sync_char_carry_counts: %s carrying %d items (cap 255)",
			   GET_NAME(ch), count);
		count = 255;
	}
	IS_CARRYING_N(ch) = static_cast<ubyte>(count);
	IS_CARRYING_W(ch) = weight;
}


/* Drop all carried/equipped objects before reloading rent (menu enter, refund). */
void purge_char_inventory(struct char_data* ch) {
	struct obj_data* obj;
	struct obj_data* next;

	if(!ch) {
		return;
	}

	for(obj = ch->carrying; obj; obj = next) {
		next = obj->next_content;
		obj_from_char(obj);
		extract_obj(obj);
	}

	for(int i = 0; i < MAX_WEAR; i++) {
		if(ch->equipment[i]) {
			extract_obj(unequip_char(ch, i));
		}
	}

	ch->player.oggetti = 0;
}

/* take an object from a char */
void obj_from_char(struct obj_data* object) {
	struct obj_data* tmp;

	if(!object) {
		mudlog(LOG_SYSERR, "object == NULL in obj_from_char (handler.c).");
		return;
	}


	if(!object->carried_by) {
		mudlog(LOG_SYSERR, "Object '%s' is not carried by anyone",
			   object->short_description);
		return;
	}

	if(!object->carried_by->carrying) {
		mudlog(LOG_SYSERR,
			   "The object->carried_by (of object %s) character is carrying "
			   "anything.", object->short_description);
		return;
	}

	if(object->in_obj || object->equipped_by) {
		mudlog(LOG_SYSERR, "Object %s in more than one place.",
			   object->short_description);
		return;
	}

	if(object->carried_by->carrying == object) {  /* head of list */
		object->carried_by->carrying = object->next_content;
	}
	else {
		for(tmp = object->carried_by->carrying;
				tmp && (tmp->next_content != object);
				tmp = tmp->next_content); /* locate previous */

		if(!tmp) {
			mudlog(LOG_SYSERR, "Couldn't find object %s on character %s",
				   object->short_description, GET_NAME_DESC(object->carried_by));
			return;
		}

		tmp->next_content = object->next_content;
	}

	IS_CARRYING_W(object->carried_by) -= GET_OBJ_WEIGHT(object);
	IS_CARRYING_N(object->carried_by)--;
	object->carried_by = 0;
	object->equipped_by = 0; /* should be unnecessary, but, why risk it */
	object->next_content = 0;
	object->in_obj = 0;
}



/* Return the effect of a piece of armor in position eq_pos */
int apply_ac(struct char_data* ch, int eq_pos) {
	assert(ch->equipment[eq_pos]);

	if(!(GET_ITEM_TYPE(ch->equipment[eq_pos]) == ITEM_ARMOR)) {
		return 0;
	}

	switch(eq_pos) {
	case WEAR_BODY:
		return (3*ch->equipment[eq_pos]->obj_flags.value[0]);  /* 30% */
	case WEAR_HEAD:
		return (2*ch->equipment[eq_pos]->obj_flags.value[0]);  /* 20% */
	case WEAR_LEGS:
		return (2*ch->equipment[eq_pos]->obj_flags.value[0]);  /* 20% */
	case WEAR_FEET:
		return (ch->equipment[eq_pos]->obj_flags.value[0]);    /* 10% */
	case WEAR_HANDS:
		return (ch->equipment[eq_pos]->obj_flags.value[0]);    /* 10% */
	case WEAR_ARMS:
		return (ch->equipment[eq_pos]->obj_flags.value[0]);    /* 10% */
	case WEAR_SHIELD:
		return (ch->equipment[eq_pos]->obj_flags.value[0]);    /* 10% */
	case WEAR_BACK:
		return (2*ch->equipment[eq_pos]->obj_flags.value[0]);  /* 20% */
	case WEAR_ABOUT:
		return (3*ch->equipment[eq_pos]->obj_flags.value[0]);  /* 30% */
	}
	return 0;
}



void equip_char(struct char_data* ch, struct obj_data* obj, int pos) {
#if 0
	int GoodBlade(struct char_data *ch, int cmd, char* arg,
				  struct obj_data *tobj, int type);
	int NeutralBlade(struct char_data *ch, int cmd, char* arg,
					 struct obj_data *tobj, int type);
#endif

	int j;

	if(pos < 0 || pos > MAX_WEAR) {
		mudlog(LOG_SYSERR, "pos < 0 || pos > MAX_WEAR (equip_char)");
		return;
	}
	if(ch->equipment[ pos ]) {
		mudlog(LOG_SYSERR, "ch->equipment[ %d ] of %s not empty (equip_char)", pos,
			   GET_NAME(ch));
		return;
	}
	if(obj == nullptr) {
		mudlog(LOG_SYSERR, "obj == NULL in (equip_char)");
		return;
	}
	assert(!obj->carried_by);
	assert(obj->in_room==NOWHERE) ;

	if(ch->in_room != NOWHERE) {

		/* no checks on super ego items, they do it already */
		if(obj->item_number >= 0 &&
				(obj_index[obj->item_number].func == reinterpret_cast<genericspecial_func>(EvilBlade) ||
				 obj_index[obj->item_number].func == reinterpret_cast<genericspecial_func>(NeutralBlade) ||
				 obj_index[obj->item_number].func == reinterpret_cast<genericspecial_func>(GoodBlade))) {
			/* do nothing */
		}
		else {
			if(!CheckEgoEquip(ch, obj)) {
				return;
			}
		}                         /* end item ego checks */


		if(!CheckGetBarbarianOK(ch,obj)) {
			if(ch->in_room != NOWHERE) {
				obj_to_room(obj, ch->in_room);
				do_save(ch,"",0);
			}
			else
				mudlog(LOG_SYSERR,
					   "Ch->in_room = NOWHERE on anti-barb item! (equip_char)");
			return;
		}

		if(IS_PC(ch) && ItemAlignClash(ch, obj) && (GetMaxLevel(ch) < MAESTRO_DEI_CREATORI)) {
			if(ch->in_room != NOWHERE) {
				act("You are zapped by $p and instantly drop it.", FALSE, ch, obj, 0,
					TO_CHAR);
				act("$n is zapped by $p and instantly drop it.",
					FALSE, ch, obj, 0, TO_ROOM);
				obj_to_room(obj, ch->in_room);
#if 0
				/*equip_char puo essere chiamata da do_save... meglio evitare
				 * 	  ricorsioni
				 * */
				do_save(ch,"",0);
#endif
				return;
			}
			else {
				mudlog(LOG_SYSERR,
					   "ch->in_room = NOWHERE when zapping eq char (equip_char)");
				assert(0);
			}
		}
	}
	if(IS_AFFECTED(ch, AFF_SNEAK) &&
			IsRestricted(obj, CLASS_THIEF)) {
		affect_from_char(ch, SKILL_SNEAK);
	}

	ch->equipment[pos] = obj;
	obj->equipped_by = ch;
	obj->eq_pos = pos;
#if EQPESANTE
	IS_CARRYING_W(obj->equipped_by) += GET_OBJ_WEIGHT(obj);
	if(pos == WEAR_BACK) {
		IS_CARRYING_W(obj->equipped_by) -= GET_OBJ_WEIGHT(obj);    // SALVO controllo se borsa per il peso
	}
#endif
	if(GET_ITEM_TYPE(obj) == ITEM_ARMOR) {
		GET_AC(ch) -= apply_ac(ch, pos);
	}

	for(j=0; j<MAX_OBJ_AFFECT; j++)
		affect_modify(ch, obj->affected[j].location,
					  obj->affected[j].modifier,
					  obj->obj_flags.bitvector, TRUE);

	if(GET_ITEM_TYPE(obj) == ITEM_WEAPON) {
		/* some nifty manuevering for strength */
		if(IS_NPC(ch) && !IS_SET(ch->specials.act, ACT_POLYSELF)) {
			GiveMinStrToWield(obj, ch);
		}
	}

	affect_total(ch);
}


int GiveMinStrToWield(struct obj_data* obj, struct char_data* ch) {
	int str=0;

	/*
	 * will have a problem with except. str, that i do not care to solve
	 */

	while(GET_OBJ_WEIGHT(obj) > str_app[STRENGTH_APPLY_INDEX(ch)].wield_w) {
		GET_STR(ch)++;
	}

	GET_RSTR(ch) = GET_STR(ch);

	return(str);

}

struct obj_data* unequip_char(struct char_data* ch, int pos) {
	int j;
	struct obj_data* obj;

	if(pos > MAX_WEAR || pos < 0) {
		mudlog(LOG_SYSERR, "pos > MAX_WEAR || pos < 0 in handler.c unequip");
		return nullptr;
	}

	assert(ch->equipment[pos]);

	obj = ch->equipment[pos];

	assert(!obj->in_obj && obj->in_room == NOWHERE && !obj->carried_by);

	if(GET_ITEM_TYPE(obj) == ITEM_ARMOR) {
		GET_AC(ch) += apply_ac(ch, pos);
	}

#if EQPESANTE
	IS_CARRYING_W(obj->equipped_by) -= GET_OBJ_WEIGHT(obj);
	if(pos == WEAR_BACK) {
		IS_CARRYING_W(obj->equipped_by) += GET_OBJ_WEIGHT(obj);    // SALVO controllo se borsa per il peso
	}
#endif
	/* Con EQPESANTE false il peso conta solo in inventorio (obj_to_char / obj_from_char). */
	ch->equipment[pos] = 0;
	obj->equipped_by = 0;
	obj->eq_pos = -1;

	for(j=0; j<MAX_OBJ_AFFECT; j++)
		affect_modify(ch, obj->affected[j].location,
					  obj->affected[j].modifier,
					  obj->obj_flags.bitvector, FALSE);

	affect_total(ch);

	return(obj);
}


int get_number(char** name) {

	int i;
	char* ppos;
	char number[MAX_INPUT_LENGTH];

	number[0] = 0;

	if((ppos = (char*)index(*name, '.')) && ppos[1]) {
		*ppos++ = '\0';
		snprintf(number, sizeof(number), "%s", *name);
		memmove(*name, ppos, strlen(ppos) + 1);

		for(i=0; *(number+i); i++)
			if(!isdigit(*(number+i))) {
				return(0);
			}

		return(atoi(number));
	}

	return(1);
}

[[nodiscard]] static bool obj_ed_token_is_owner(const char* keywords, const char* arg) {
	if(!keywords || !arg || !*arg) {
		return false;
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
			const size_t n = static_cast<size_t>(p - (start + 2));
			if(n > 0 && strncasecmp(start + 2, arg, n) == 0 && arg[n] == '\0') {
				return true;
			}
		}
	}
	return false;
}

bool obj_keyword_or_owner_match(const struct obj_data* obj, const char* arg,
								bool allow_prefix) {
	if(!obj || !arg || !*arg) {
		return false;
	}
	if(obj->name) {
		if(isname(arg, obj->name)) {
			return true;
		}
		if(allow_prefix && isname2(arg, obj->name)) {
			return true;
		}
	}
	if(clan_symbol_is_obj(obj)) {
		return false;
	}
	if(obj->personal_owner[0] != '\0' && !str_cmp(obj->personal_owner, arg)) {
		return true;
	}
	return obj_ed_token_is_owner(obj->name, arg);
}

/* Search a given list for an object, and return a pointer to that object */
struct obj_data* get_obj_in_list(const char* name, struct obj_data* list) {
	struct obj_data* i;
	int j, number;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;


	if(!(number = get_number(&tmp))) {
		return(0);
	}

	for(i = list, j = 1; i && (j <= number); i = i->next_content)
		if(obj_keyword_or_owner_match(i, tmp, false)) {
			if(j == number) {
				return(i);
			}
			j++;
		}

	for(i = list, j = 1; i && (j <= number); i = i->next_content)
		if(obj_keyword_or_owner_match(i, tmp, true)) {
			if(j == number) {
				return(i);
			}
			j++;
		}

	return(0);
}


/* Search a given list for an object number, and return a ptr to that obj */
struct obj_data* get_obj_in_list_num(int num, struct obj_data* list) {
	struct obj_data* i;

	for(i = list; i; i = i->next_content)
		if(i->item_number == num) {
			return(i);
		}

	return(0);
}




/*search the entire world for an object, and return a pointer  */
struct obj_data* get_obj(const char* name) {
	struct obj_data* i;
	int j, number;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;
	if(!(number = get_number(&tmp))) {
		return(0);
	}

	for(i = object_list, j = 1; i && (j <= number); i = i->next)
		if(obj_keyword_or_owner_match(i, tmp, false)) {
			if(j == number) {
				return(i);
			}
			j++;
		}

	for(i = object_list, j = 1; i && (j <= number); i = i->next)
		if(obj_keyword_or_owner_match(i, tmp, true)) {
			if(j == number) {
				return(i);
			}
			j++;
		}

	return(0);
}

/*search the entire world for an object number, and return a pointer  */
struct obj_data* get_obj_num(int nr) {
	struct obj_data* i;

	for(i = object_list; i; i = i->next)
		if(i->item_number == nr) {
			return(i);
		}

	return(0);
}




/* search a room for a char, and return a pointer if found..  */
struct char_data* get_char_room(const char* name, int room) {
	struct char_data* i;
	int j, number;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;
	if(!(number = get_number(&tmp))) {
		return(0);
	}

	for(i = real_roomp(room)->people, j = 1; i && (j <= number);
			i = i->next_in_room) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR, "Invalid char %s in room %d (ADDR: %p, magic: %d).",
				   GET_NAME_DESC(i), room, i, i->nMagicNumber);
		}
		if(isname(tmp, GET_NAME(i))) {
			if(j == number) {
				return(i);
			}
			j++;
		}
	}
	for(i = real_roomp(room)->people, j = 1;
			i && (j <= number); i = i->next_in_room) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR, "Invalid char %s in room %d (ADDR: %p, magic: %d).",
				   GET_NAME_DESC(i), room, i, i->nMagicNumber);
		}
		if(isname2(tmp, GET_NAME(i))) {
			if(j == number) {
				return(i);
			}
			j++;
		}
	}
	return nullptr;
}




/* search all over the world for a char, and return a pointer if found */
struct char_data* get_char(const char* name) {
	struct char_data* i;
	int j, number, nPosInList;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;
	if(!(number = get_number(&tmp))) {
		return(0);
	}

	for(i = character_list, j = 1, nPosInList = 0; i && j <= number;
			i = i->next, nPosInList++) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR,
				   "Invalid char %s in character_list (ADDR:%p, magic:%d, "
				   "pos:%d on %ld).", GET_NAME_DESC(i), i, i->nMagicNumber,
				   nPosInList, mob_count);
			raw_force_all("save");
			assert(0);
		}
		if(isname(tmp, GET_NAME(i)) || isname2(tmp, GET_NAME(i))) {
			if(j == number) {
				return(i);
			}
			j++;
		}
	}
	for(i = character_list, j = 1; i && j <= number; i = i->next) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR,
				   "Invalid char %s in character_list (ADDR: %p, magic: %d).",
				   GET_NAME_DESC(i), i, i->nMagicNumber);
		}
		if(isname2(tmp, GET_NAME(i))) {
			if(j == number) {
				return(i);
			}
			j++;
		}
	}
	return nullptr;
}



/* search all over the world for a char num, and return a pointer if found */
struct char_data* get_char_num(int nr) {
	struct char_data* i;
	int nPosInList;

	for(i = character_list, nPosInList = 0; i; i = i->next, nPosInList++) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR,
				   "Invalid char %s in character_list (ADDR:%p, magic:%d, "
				   "pos:%d on %ld).", GET_NAME_DESC(i), i, i->nMagicNumber,
				   nPosInList, mob_count);
			raw_force_all("save");
			assert(0);
		}
		if(i->nr == nr) {
			return(i);
		}
	}

	return(0);
}




/* put an object in a room */
namespace {
[[nodiscard]] const char* obj_name_or_q(const struct obj_data* object) {
	return (object && object->name) ? object->name : "?";
}

[[nodiscard]] long obj_vnum_safe(const struct obj_data* object) {
	if(object == nullptr) {
		return -1;
	}
	if(object->item_number < 0 || object->item_number >= top_of_objt) {
		return -1;
	}
	return obj_index[object->item_number].iVNum;
}

/* name nullptr o rnum oltre top: sospetto UAF / oggetto gia' freeato.
 * item_number < 0 resta valido (obj unici / non in index). */
[[nodiscard]] bool obj_looks_alive(const struct obj_data* object) {
	if(object == nullptr) {
		return false;
	}
	if(object->name == nullptr) {
		return false;
	}
	if(object->item_number >= top_of_objt) {
		return false;
	}
	return true;
}

void mudlog_obj_room_orphan(const char* where, long room,
							const struct obj_data* object) {
	mudlog(LOG_SYSERR,
		   "%s: no room %ld for %s (rnum=%d vnum=%ld ptr=%p "
		   "carried=%p equip=%p in_obj=%p)",
		   where,
		   room,
		   obj_name_or_q(object),
		   object ? object->item_number : -1,
		   obj_vnum_safe(object),
		   static_cast<const void*>(object),
		   object ? static_cast<const void*>(object->carried_by) : nullptr,
		   object ? static_cast<const void*>(object->equipped_by) : nullptr,
		   object ? static_cast<const void*>(object->in_obj) : nullptr);
}
} // namespace

void obj_to_room(struct obj_data* object, long room) {

	if(room == -1) {
		room = 4;
	}

	if(object == nullptr) {
		mudlog(LOG_SYSERR, "object == NULL in obj_to_room (handler.c).");
		return;
	}

	if(!obj_looks_alive(object)) {
		mudlog_obj_room_orphan("obj_to_room: refusing dead obj", room, object);
		return;
	}

	assert(!object->equipped_by && object->eq_pos == -1);

	struct room_data* rp = real_roomp(room);
	if(!rp) {
		mudlog_obj_room_orphan("obj_to_room (fallback-4)", room, object);
		room = 4;
		rp = real_roomp(room);
		if(!rp) {
			mudlog(LOG_SYSERR, "obj_to_room: fallback room 4 missing");
			return;
		}
	}

	if(object->in_room > NOWHERE) {
		obj_from_room(object);
	}

	object->next_content = rp->contents;
	rp->contents = object;
	object->in_room = room;
	object->carried_by = 0;
	object->equipped_by = 0; /* should be unnecessary */
	if(!IS_SET(rp->room_flags, DEATH) && IS_SET(rp->room_flags, SAVE_ROOM)) {
		save_room(room);
	}
}

void obj_to_room2(struct obj_data* object, long room) {

	if(room == -1) {
		room = 4;
	}

	if(object == nullptr) {
		mudlog(LOG_SYSERR, "object == NULL in obj_to_room2 (handler.c).");
		return;
	}

	if(!obj_looks_alive(object)) {
		mudlog_obj_room_orphan("obj_to_room2: refusing dead obj", room, object);
		return;
	}

	assert(!object->equipped_by && object->eq_pos == -1);

	struct room_data* rp = real_roomp(room);
	if(!rp) {
		mudlog_obj_room_orphan("obj_to_room2 (fallback-4)", room, object);
		room = 4;
		rp = real_roomp(room);
		if(!rp) {
			mudlog(LOG_SYSERR, "obj_to_room2: fallback room 4 missing");
			return;
		}
	}

	if(object->in_room > NOWHERE) {
		obj_from_room(object);
	}

	object->next_content = rp->contents;
	rp->contents = object;
	object->in_room = room;
	object->carried_by = 0;
	object->equipped_by = 0; /* should be unnecessary */
}


/* Take an object from a room */
void obj_from_room(struct obj_data* object) {
	struct obj_data* i;
	struct char_data* ch;

	/* remove object from room */
	if(!object) {
		return;
	}
	if(object->in_room <= NOWHERE) {
		if(object->carried_by || object->equipped_by) {
			if(object->carried_by) {
				ch=object->carried_by;
				obj_from_char(object);
			}
			else {
				ch=object->equipped_by;
				do_remove(ch, object->name ? object->name : "", 0);
			}

			mudlog(LOG_SYSERR,
				   "Object %s was taken from a char, instead of a room. Sorry for %s",
				   obj_name_or_q(object), GET_NAME(ch));
		}
		return;
	}

	struct room_data* rp = real_roomp(object->in_room);
	if(!rp) {
		mudlog_obj_room_orphan("obj_from_room", object->in_room, object);
		/* Non scrivere su memoria sospetta (UAF → heap smash / SIGABRT). */
		if(!obj_looks_alive(object)) {
			return;
		}
		object->in_room = NOWHERE;
		object->next_content = nullptr;
		return;
	}

	if(object == rp->contents) {   /* head of list */
		rp->contents = object->next_content;
	}

	else {   /* locate previous element in list */
		for(i = rp->contents; i &&
				i->next_content != object; i = i->next_content);

		if(i) {
			i->next_content = object->next_content;
		}
	}

	if(!IS_SET(rp->room_flags, DEATH) && IS_SET(rp->room_flags, SAVE_ROOM)) {
		save_room(object->in_room);
	}
	object->in_room = NOWHERE;
	object->next_content = nullptr;
}


/* put an object in an object (quaint)  */
void obj_to_obj(struct obj_data* obj, struct obj_data* obj_to) {
	struct obj_data* tmp_obj;

	if(obj == nullptr || obj_to == nullptr) {
		mudlog(LOG_SYSERR,
			   "obj == NULL || obj_to == NULL in obj_to_obj (handler.c).");
		return;
	}

	obj->next_content = obj_to->contains;
	obj_to->contains = obj;
	obj->in_obj = obj_to;
	if(obj->carried_by != nullptr || obj->equipped_by != nullptr)
		mudlog(LOG_SYSERR,
			   "obj->carried_by != NULL || obj->equipped_by != NULL in "
			   "obj_to_obj");
	/*
	 * (jdb)  hopefully this will fix the object problem
	 */
	obj->carried_by = 0;
	obj->equipped_by = 0;

#if 0
	for(tmp_obj = obj->in_obj; tmp_obj; tmp_obj = tmp_obj->in_obj) {
		GET_OBJ_WEIGHT(tmp_obj) += GET_OBJ_WEIGHT(obj);
	}
#else

	/* Subtract weight from containers container */
	for(tmp_obj = obj->in_obj; tmp_obj->in_obj; tmp_obj = tmp_obj->in_obj) {
		GET_OBJ_WEIGHT(tmp_obj) += GET_OBJ_WEIGHT(obj);
	}

	GET_OBJ_WEIGHT(tmp_obj) += GET_OBJ_WEIGHT(obj);

	/* Subtract weight from char that carries the object */
	if(tmp_obj->carried_by) {
		IS_CARRYING_W(tmp_obj->carried_by) += GET_OBJ_WEIGHT(obj);
	}
#endif


	if(obj_to->in_room != NOWHERE &&
			!IS_SET(real_roomp(obj_to->in_room)->room_flags, DEATH) &&
			IS_SET(real_roomp(obj_to->in_room)->room_flags, SAVE_ROOM)) {
		save_room(obj_to->in_room);
	}
}


/* remove an object from an object */
void obj_from_obj(struct obj_data* obj) {
	struct obj_data* tmp, *obj_from;

	if(obj->carried_by) {
		mudlog(LOG_SYSERR, "%s carried by %s in obj_from_obj\n", obj->name,
			   obj->carried_by->player.name);
	}
	if(obj->equipped_by) {
		mudlog(LOG_SYSERR, "%s equipped by %s in obj_from_obj\n", obj->name,
			   obj->equipped_by->player.name);
	}
	if(obj->in_room != NOWHERE) {
		mudlog(LOG_SYSERR, "%s in room %d in obj_from_obj\n", obj->name,
			   obj->in_room);
	}

	assert(!obj->carried_by && !obj->equipped_by && obj->in_room == NOWHERE);

	if(obj->in_obj) {
		obj_from = obj->in_obj;
		if(obj == obj_from->contains) {  /* head of list */
			obj_from->contains = obj->next_content;
		}
		else {
			for(tmp = obj_from->contains;
					tmp && (tmp->next_content != obj);
					tmp = tmp->next_content);  /* locate previous */

			if(!tmp) {
				mudlog(LOG_SYSERR, "Fatal error in object structures.");
				assert(0);
			}

			tmp->next_content = obj->next_content;
		}

		/* Subtract weight from containers container */
		for(tmp = obj->in_obj; tmp->in_obj; tmp = tmp->in_obj) {
			GET_OBJ_WEIGHT(tmp) -= GET_OBJ_WEIGHT(obj);
			if(GET_OBJ_WEIGHT(tmp) < 0) {
				GET_OBJ_WEIGHT(tmp) = 0;
			}
		}

		GET_OBJ_WEIGHT(tmp) -= GET_OBJ_WEIGHT(obj);
		if(GET_OBJ_WEIGHT(tmp) < 0) {
			GET_OBJ_WEIGHT(tmp) = 0;
		}

		/* Subtract weight from char that carries the object */
		if(tmp->carried_by) {
			IS_CARRYING_W(tmp->carried_by) -= GET_OBJ_WEIGHT(obj);
			if(IS_CARRYING_W(tmp->carried_by) < 0) {
				IS_CARRYING_W(tmp->carried_by) = 0;
			}
		}


		obj->in_obj = 0;
		obj->next_content = 0;

		if(obj_from->in_room != NOWHERE &&
				!IS_SET(real_roomp(obj_from->in_room)->room_flags, DEATH) &&
				IS_SET(real_roomp(obj_from->in_room)->room_flags, SAVE_ROOM)) {
			save_room(obj_from->in_room);
		}
	}
	else {
		mudlog(LOG_ERROR,"%s:%s","Trying to object from object when in no object.",strerror(errno));
		assert(0);
	}

}


/* Set all carried_by to point to new owner */
void object_list_new_owner(struct obj_data* list, struct char_data* ch) {
	if(list) {
		object_list_new_owner(list->contains, ch);
		object_list_new_owner(list->next_content, ch);
		list->carried_by = ch;
	}
}


namespace {
int g_extract_obj_quiet_depth = 0;

/** Oggetto legato a un PG: proprietario, istanza DB, quest, edit, gemmato o personale
 *  (il simbolo del clan ha il suo percorso). */
[[nodiscard]] bool extract_obj_is_pc_linked(const struct obj_data* obj) {
	if(clan_symbol_is_obj(obj)) {
		return false;
	}
	return obj->personal_owner[0] != '\0' || obj->db_instance_id != 0 ||
		   IS_OBJ_STAT2(obj, ITEM2_QUEST) || IS_OBJ_STAT2(obj, ITEM2_PERSONAL) ||
		   IS_OBJ_STAT2(obj, ITEM2_EDIT) || IS_OBJ_STAT2(obj, ITEM2_INSERT);
}

/** Una riga di log per ogni oggetto legato a un PG nell'albero estratto. */
void extract_obj_log_linked(const struct obj_data* obj, const std::string& where) {
	if(obj == nullptr) {
		return;
	}
	if(extract_obj_is_pc_linked(obj)) {
		const int vnum = (obj->item_number >= 0 && obj->item_number <= top_of_objt)
							 ? obj_index[obj->item_number].iVNum
							 : -1;
		mudlog(LOG_CHECK, "extract_obj: PC-linked %s (vnum %d, owner '%s', instance_id %llu) %s",
			   obj->short_description != nullptr ? obj->short_description : "?", vnum,
			   obj->personal_owner, static_cast<unsigned long long>(obj->db_instance_id),
			   where.c_str());
	}
	for(const struct obj_data* inner = obj->contains; inner != nullptr; inner = inner->next_content) {
		extract_obj_log_linked(inner, where);
	}
}

/** Segnala l'estrazione di un oggetto legato a un PG che sta in una stanza o addosso a
 *  un PG. Dentro un contenitore, o gia' staccato dal chiamante (MakeScrap, disintegrate,
 *  junk), non c'e' niente da dire: quei percorsi hanno la loro traccia. */
void extract_obj_audit(const struct obj_data* obj) {
	if(g_extract_obj_quiet_depth > 0 ||
	   (obj->contains == nullptr && !extract_obj_is_pc_linked(obj))) {
		return;
	}
	std::string where;
	if(obj->in_room != NOWHERE) {
		where = "lying in room " + std::to_string(obj->in_room);
	}
	else if(obj->carried_by != nullptr && IS_PC(obj->carried_by)) {
		where = std::string("carried by ") + GET_NAME(obj->carried_by);
	}
	else if(obj->equipped_by != nullptr && IS_PC(obj->equipped_by)) {
		where = std::string("equipped by ") + GET_NAME(obj->equipped_by);
	}
	else {
		return;
	}
	extract_obj_log_linked(obj, where);
}
} // namespace

ExtractObjQuietScope::ExtractObjQuietScope() {
	++g_extract_obj_quiet_depth;
}

ExtractObjQuietScope::~ExtractObjQuietScope() {
	--g_extract_obj_quiet_depth;
}

/* Extract an object from the world */
void extract_obj(struct obj_data* obj) {
	struct obj_data* temp1, *temp2;
	int i;

	if(obj == nullptr) {
		mudlog(LOG_SYSERR, "obj == NULL in extract_obj (handler.c)");
		return;
	}
	extract_obj_audit(obj);
	/* oedit, forgia, string obj, write su obj: chiusi prima del free. */
	EditorReleaseObj(obj);
	if(obj->in_room != NOWHERE) {
		obj_from_room(obj);
	}
	else if(obj->carried_by) {
		obj_from_char(obj);
	}
	else if(obj->equipped_by) {
		if(obj->eq_pos > -1) {
			/*
			 **  set players equipment slot to 0; that will avoid the garbage items.
			 */
			obj->equipped_by->equipment[(int)obj->eq_pos ] = 0;

		}
		else {
			mudlog(LOG_SYSERR, "Extract on equipped item %s in slot -1 of %s "
				   "in extract_obj (handler.c).",
				   obj->name, obj->equipped_by->player.name);

			for(i = 0; i < MAX_WEAR; i++)
				if(obj->equipped_by->equipment[ i ] == obj) {
					obj->equipped_by->equipment[ i ] = 0;
				}
		}
	}
	else if(obj->in_obj) {
		temp1 = obj->in_obj;
		if(temp1->contains == obj) { /* head of list */
			temp1->contains = obj->next_content;
		}
		else {
			for(temp2 = temp1->contains ; temp2 && (temp2->next_content != obj);
					temp2 = temp2->next_content);

			if(temp2) {
				temp2->next_content = obj->next_content;
			}
		}
	}

	for(; obj->contains; extract_obj(obj->contains));
	/* leaves nothing ! */

	if(object_list == obj) {       /* head of list */
		object_list = obj->next;
	}
	else {
		for(temp1 = object_list;
				temp1 && (temp1->next != obj);
				temp1 = temp1->next);

		if(temp1) {
			temp1->next = obj->next;
		}
		else {
			mudlog(LOG_SYSERR,
				   "Couldn't find object %s in object list in extract_obj "
				   "(handler.c).", obj->name);
			obj_count = 0;
			obj_count_edit = 0;
			obj_count_clan_symbol = 0;
			for(i = 0; i < top_of_objt; i++) {
				obj_index[ i ].number = 0;
			}
			for(temp1 = object_list; temp1; temp1 = temp1->next) {
				if(temp1->item_number < 0 || temp1->item_number >= top_of_objt) {
					continue;
				}
				obj_count++;
				if(object_is_zone_limit_exempt(temp1)) {
					if(clan_symbol_is_obj(temp1)) {
						obj_count_clan_symbol++;
					}
					else {
						obj_count_edit++;
					}
				}
				else {
					(obj_index[ temp1->item_number ].number)++;
				}
			}
			free_obj(obj);
			return;
		}
	}

	if(obj->item_number >= 0 && obj->item_number < top_of_objt) {
		if(object_is_zone_limit_exempt(obj)) {
			if(clan_symbol_is_obj(obj)) {
				if(obj_count_clan_symbol > 0) {
					obj_count_clan_symbol--;
				}
			}
			else if(obj_count_edit > 0) {
				obj_count_edit--;
			}
		}
		else {
			(obj_index[obj->item_number].number)--;
		}
		if(obj_count > 0) {
			obj_count--;
		}
	}
	free_obj(obj);

}

void update_object(struct obj_data* obj, int use) {

	if(obj->obj_flags.timer > 0)        {
		obj->obj_flags.timer -= use;
	}
	if(obj->contains) {
		update_object(obj->contains, use);
	}
	if(obj->next_content)
		if(obj->next_content != obj) {
			update_object(obj->next_content, use);
		}
}

void update_char_objects(struct char_data* ch) {

	int i;

	if(ch->equipment[WEAR_LIGHT])
		if(ch->equipment[WEAR_LIGHT]->obj_flags.type_flag == ITEM_LIGHT)
			if(ch->equipment[WEAR_LIGHT]->obj_flags.value[2] > 0) {
				(ch->equipment[WEAR_LIGHT]->obj_flags.value[2])--;
			}

	for(i = 0; i < MAX_WEAR; i++)
		if(ch->equipment[i]) {
			update_object(ch->equipment[i],2);
		}

	if(ch->carrying) {
		update_object(ch->carrying,1);
	}
}


void extract_char(struct char_data* ch) {
	extract_char_smarter(ch, NOWHERE);
}

namespace {

/* NPC in attesa di estrazione a fine heartbeat (extract_char_deferred). */
std::vector<struct char_data*> deferred_extractions;

/* Un char estratto per altra via non deve restare in coda: sarebbe un doppio free. */
void forget_deferred_extraction(const struct char_data* ch) {
	deferred_extractions.erase(
		std::remove(deferred_extractions.begin(), deferred_extractions.end(), ch),
		deferred_extractions.end());
}

} // namespace

bool char_pending_extract(const struct char_data* ch) {
	return std::find(deferred_extractions.cbegin(), deferred_extractions.cend(), ch) !=
		   deferred_extractions.cend();
}

void extract_char_deferred(struct char_data* ch) {
	if(!char_is_live(ch) || char_pending_extract(ch)) {
		return;
	}
	/* In coda prima di tutto: da qui ch e' intoccabile e non riparte a combattere. */
	deferred_extractions.push_back(ch);

	if(ch->specials.fighting) {
		stop_fighting(ch);
	}
	struct char_data* next = nullptr;
	for(struct char_data* k = combat_list; k != nullptr; k = next) {
		next = k->next_fighting;
		if(k->specials.fighting == ch) {
			stop_fighting(k);
		}
	}
	if(ch->followers || ch->master) {
		die_follower(ch);
	}
}

void flush_deferred_extractions() {
	while(!deferred_extractions.empty()) {
		struct char_data* const ch = deferred_extractions.back();
		deferred_extractions.pop_back();
		extract_char(ch);
	}
}

void CheckCharList() {
	int nPosInList;
	struct char_data* k;

	for(k = character_list, nPosInList = 0; k; k = k->next, nPosInList++) {
		if(k->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR,
				   "Invalid char %s in character_list. ADDR:%p, magic:%d, pos:%d "
				   "on %ld (ChakCHarList - handler.c).", GET_NAME_DESC(k), k,
				   k->nMagicNumber, nPosInList, mob_count);
		}
	}
}

/* Extract a ch completely from the world, and leave his stuff behind */

void extract_char_smarter(struct char_data* ch, long save_room,
						  bool skip_body_save) {
	struct char_data* k, *next_char;
	struct descriptor_data* t_desc;
	int l, was_in;

#ifndef NOEVENTS
	/* cancel point updates */
	for(int w = 0; w < 3; w++)
		if(GET_POINTS_EVENT(ch, w)) {
			event_cancel(GET_POINTS_EVENT(ch, w));
			GET_POINTS_EVENT(ch, w) = nullptr;
		}
#endif
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch == NULL in extract_char_smarter (handler.c)");
		return;
	}
	else if(ch->nMagicNumber != CHAR_VALID_MAGIC) {
		mudlog(LOG_SYSERR, "Invalid ch pointer in extract_char_smarter "
			   "(handler.c)");
		return;
	}
	forget_deferred_extraction(ch);
	/* visualizzazione compatta: nessuna voce deve puntare a ch dopo l'extract */
	compact_combat_forget(ch);


	mudlog(LOG_CHECK, "Extracting char %s (ADDR: %p, magic %d) room %d",
           GET_NAME_DESC(ch), ch, ch->nMagicNumber, (ch->in_room == NOWHERE ? 0 : real_roomp(ch->in_room)->number));

	clear_class_interrupt_cooldown(ch);
	clear_align_clamp_warn(ch);

	if(!IS_NPC(ch)) {
		edit_broker_on_char_extract(ch);
	}
	else {
		/* Mob incastonatore/broker: niente puntatori pendenti nelle mappe. */
		edit_broker_on_mob_extract(ch);
	}
	/* medit, string char e simili su ch: chiusi prima che ch venga liberato. */
	EditorReleaseChar(ch);

	if(!IS_NPC(ch) && !ch->desc) {
		for(t_desc = descriptor_list; t_desc; t_desc = t_desc->next)
			if(t_desc->original == ch) {
				force_return(t_desc->character, "", 0);
			}
	}

	if(ch->in_room == NOWHERE) {
		/* problem from linkdeath */
		mudlog(LOG_SYSERR, "%s is in NOWHERE (extract_char)",
			   GET_NAME_DESC(ch));
		char_to_room(ch, 4);  /* 4 == all purpose store */
	}

	if(ch->followers || ch->master) {
		die_follower(ch);
	}

	if(ch->desc) {
		/* Forget snooping */
		if(ch->desc->snoop.snooping && ch->desc->snoop.snooping->desc) {
			ch->desc->snoop.snooping->desc->snoop.snoop_by = 0;
		}

		if(ch->desc->snoop.snoop_by) {
			send_to_char("La tua vittima non e' piu' fra noi.\n\r",
						 ch->desc->snoop.snoop_by);
			if(ch->desc->snoop.snoop_by->desc) {
				ch->desc->snoop.snoop_by->desc->snoop.snooping = 0;
			}
		}

		ch->desc->snoop.snooping = ch->desc->snoop.snoop_by = 0;
	}

	/* quit/morte: PG livello < 58 → roba a terra; >=58 → save_obj in do_quit; mob come prima.
	 * I simboli del clan restano sul PG (sempre indossati) e vanno risalvati in rent. */
	const bool quit_drop_gear_to_room =
		IS_NPC(ch) || (IS_PC(ch) && GetMaxLevel(ch) < MAESTRO_DEL_CREATO);

	if(quit_drop_gear_to_room && ch->carrying) {
		struct obj_data* next_carry = nullptr;
		for(struct obj_data* obj = ch->carrying; obj; obj = next_carry) {
			next_carry = obj->next_content;
			if(!IS_NPC(ch) && clan_symbol_is_obj(obj)) {
				continue;
			}
			obj_from_char(obj);
			obj_to_room(obj, ch->in_room);
			check_falling_obj(obj, ch->in_room);
		}
	}

	if(ch->specials.fighting) {
		stop_fighting(ch);
	}
	else {
		purge_char_from_combat(ch);
	}

	for(k = combat_list; k ; k = next_char) {
		next_char = k->next_fighting;
		if(k->specials.fighting == ch) {
			stop_fighting(k);
		}
	}

	if(MOUNTED(ch)) {
		Dismount(ch, MOUNTED(ch), POSITION_STANDING);
	}

	if(RIDDEN(ch)) {
		Dismount(RIDDEN(ch), ch, POSITION_STANDING);
	}
	/* Must remove from room before removing the equipment! )++;
	*/
	was_in = ch->in_room;

	char_from_room(ch);

	/* clear equipment_list (a terra solo se livello < 58; simbolo del clan
	 * in inventario, non indossato: evita -HIT doppio in char_to_store) */
	if(quit_drop_gear_to_room) {
		for(l = 0; l < MAX_WEAR; l++) {
			if(ch->equipment[l]) {
				if(!IS_NPC(ch) && clan_symbol_is_obj(ch->equipment[l])) {
					obj_to_char(unequip_char(ch, l), ch);
					continue;
				}
				obj_to_room(unequip_char(ch, l), was_in);
			}
		}
	}

#if USE_MYSQL
	/* Dopo aver scaricato il resto, persisti eventuali simboli del clan rimasti. */
	if(!IS_NPC(ch) && IS_PC(ch) && toon_is_migrated_by_name(GET_NAME(ch)) &&
	   clan_symbol_char_holds_any(ch)) {
		do_save_rent(ch);
	}
#endif

    if(!IS_PC(ch) && ch->specials.eq_val_idx)
    {
        ch->specials.eq_val_idx = 0;
    }

    /* REQUIEM 2026: estrazione del PC (rent/quit/linkdeath/idle/cleanup) NON e'
     * un fallimento: estraggo solo l'eventuale preda orfana e slaccio i ref.
     * STATUS_QUEST resta (la quest riprende al rientro) o e' il cooldown di una
     * quest gia' completata. La MORTE fa fallire a parte, in raw_kill. */
    if(IS_PC(ch) && ch->specials.quest_ref != nullptr)
    {
        struct char_data* preda = ch->specials.quest_ref;
        unlink_quest_refs(ch);
        if(char_is_live(preda) && !IS_PC(preda))
        {
            extract_char_deferred(preda);
        }
    }

	if(IS_NPC(ch)) {
		for(k = character_list; k; k = k->next) {
			if(k->specials.hunting) {
				if(k->specials.hunting == ch) {
					if(IS_PC(k) && k->desc) {
						send_to_char("$c0012Hai perso la tua preda.$c0007\n\r", k);
					}
					k->specials.hunting = 0;
				}
			}

			if(Hates(k, ch)) {
				RemHated(k, ch);
			}

			if(Fears(k, ch)) {
				RemFeared(k, ch);
			}

			if(k->orig == ch) {
				k->orig = 0;
			}
		}
	}
	else {
		for(k = character_list; k; k = k->next) {
			if(k->specials.hunting) {
				if(k->specials.hunting == ch) {
					if(IS_PC(k) && k->desc) {
						send_to_char("$c0012Hai perso la tua preda.$c0007\n\r", k);
					}
					k->specials.hunting = 0;
				}
			}

			if(Hates(k, ch)) {
				ZeroHatred(k, ch);
			}

			if(Fears(k, ch)) {
				ZeroFeared(k, ch);
			}

			if(k->orig == ch) {
				k->orig = 0;
			}
		}
	}

	CheckCharList();

	/* pull the char from the list */
	if(ch == character_list) {
		character_list = ch->next;
	}
	else {
		int nPosInList;
		for(k = character_list, nPosInList = 0; k && k->next != ch;
				k = k->next, nPosInList++) {
			if(k->nMagicNumber != CHAR_VALID_MAGIC) {
				mudlog(LOG_SYSERR,
					   "Invalid char %s in character_list. ADDR:%p, magic:%d, pos:%d "
					   "on %ld (extract_char - handler.c).", GET_NAME_DESC(k), k,
					   k->nMagicNumber, nPosInList, mob_count);
				raw_force_all("save");
				assert(k->nMagicNumber == CHAR_VALID_MAGIC);
			}
		}
		if(k) {
			k->next = ch->next;
		}
		else {
			mudlog(LOG_SYSERR, "Character %s not found in character_list in "
				   "extract_char (handler.c).", GET_NAME_DESC(ch));
			raw_force_all("save");
			return;
		}
	}

	if(ch->specials.group_name) {
		free(ch->specials.group_name);
	}
	ch->specials.group_name = nullptr;

	GET_AC(ch) = 100;

	/* Body save: connessi e linkdead sullo stesso percorso. Prima il ramo LD
	 * salvava solo con pending != 0: morte da LD poteva perdere gli xp gia'
	 * scalati in RAM (zero_rent scrive solo rent/extra). */
	if(ch->desc && ch->desc->original) {
		do_return(ch, "", 0);
	}
	if(!IS_NPC(ch) && !skip_body_save) {
		const int room = save_room == NOWHERE ? AUTO_RENT : static_cast<int>(save_room);
#if USE_MYSQL
		if(toon_is_migrated_by_name(GET_NAME(ch))) {
			if(!save_migrated_pc_body_at_room(ch, room)) {
				mudlog(LOG_SYSERR,
					   "extract_char_smarter: save_migrated_pc_body_at_room failed for %s room %d%s",
					   GET_NAME(ch), room, ch->desc ? "" : " (linkdead)");
			}
		}
		else
#endif
		{
			save_char(ch, room, 0);
		}
	}
	else if(!IS_NPC(ch) && skip_body_save) {
		mudlog(LOG_SAVE,
			   "extract_char_smarter: skip body save for %s (already saved pre-strip)",
			   GET_NAME(ch));
	}


	t_desc = ch->desc;

	if(ch->term) {
		ScreenOff(ch);
		ch->term = 0;
	}

	/* Dopo free_char(ch) il puntatore non e' piu' leggibile: salvo prima
	 * cio' che serve piu' sotto. */
	const bool was_pc = IS_PC(ch);
	bool ch_freed = false;

	if(IS_NPC(ch)) {
		if(ch->nr > -1) { /* if mobile */
			mob_index[ ch->nr ].number--;
		}
		FreeHates(ch);
		FreeFears(ch);
		mob_count--;
		free_char(ch);
		ch_freed = true;
	}

	if(t_desc) {
		/* PG al menu: non e' in gioco; evita incantesimi/effetti su desc attivo */
		if(was_pc && !ch_freed) {
			ch->specials.rent_stripped = false;
			ch->desc = nullptr;
		}
		/* Mob/poly gia' liberato: d->character / d->original non devono restare pendenti. */
		if(ch_freed) {
			t_desc->character = nullptr;
			t_desc->original = nullptr;
		}
		SET_STATE(t_desc, CON_SLCT);
		/* Forza idle anche se era gia' CON_SLCT (SET_STATE non resetta
		 * se lo stato non cambia): evita fry immediato dopo rent/quit lungo. */
		t_desc->idle_since = time(nullptr);
		SEND_TO_Q(MENU, t_desc);
	}
	else if(was_pc && !ch_freed) {
		/* PC senza desc (forcerent, purge, extract linkdead): free obbligatorio.
		 * Prima restava orphan fuori da character_list → crash idle. */
		mudlog(LOG_CHECK,
			   "extract_char_smarter: freeing descriptor-less PC %s",
			   GET_NAME_DESC(ch));
		free_char(ch);
	}
}


/************************************************************************
* Here follows high-level versions of some earlier routines, ie functionst
* which incorporate the actual player-data.
*********************************************************************** */

struct char_data* get_char_near_room_vis(struct char_data* ch, const char* name, long next_room) {
	long store_room;
	struct char_data* i;

	store_room = ch->in_room;
	ch->in_room = next_room;
	i= get_char_room_vis(ch,name);
	ch->in_room = store_room;

	return(i);
}

struct char_data* get_char_room_vis(struct char_data* ch, const char* name) {
	struct char_data* i;
	int j, number;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;
	if(!(number = get_number(&tmp))) {
		return(0);
	}

	for(i = real_roomp(ch->in_room)->people, j = 1;
			i && j <= number; i = i->next_in_room) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR, "Invalid char %s in room %ld (ADDR: %p, magic: %d).",
				   GET_NAME_DESC(ch), ch->in_room, ch, ch->nMagicNumber);
		}
		if(isname(tmp, GET_NAME(i))) {
			if(CAN_SEE(ch, i)  || (!IS_PC(i) && affected_by_spell(i,STATUS_QUEST))) {
				if(j == number) {
					return(i);
				}
				j++;
			}
		}
	}
	for(i = real_roomp(ch->in_room)->people, j = 1;
			i && j <= number; i = i->next_in_room) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR, "Invalid char %s in room %ld (ADDR: %p, magic: %d).",
				   GET_NAME_DESC(ch), ch->in_room, ch, ch->nMagicNumber);
		}
		if(isname2(tmp, GET_NAME(i))) {
			if(CAN_SEE(ch, i) || (!IS_PC(i) && affected_by_spell(i,STATUS_QUEST))) {
				if(j == number) {
					return(i);
				}
				j++;
			}
		}
	}

	return(0);
}


/* get a character from anywhere in the world, doesn't care much about
   being in the same room... */
struct char_data* get_char_vis_world(struct char_data* ch, const char* name,int* count) {
	struct char_data* i;
	int j, number, nPosInList;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;
	if(!(number = get_number(&tmp))) {
		return nullptr;
	}

	j = count ? *count : 1;
	for(i = character_list, nPosInList = 0; i && j <= number;
			i = i->next, nPosInList++) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR,
				   "Invalid char %s in character_list (ADDR:%p, magic:%d, "
				   "pos:%d on %ld).", GET_NAME_DESC(i), i, i->nMagicNumber,
				   nPosInList, mob_count);
			raw_force_all("save");
			assert(0);
		}
		if(isname(tmp, GET_NAME(i))) {
			if(CAN_SEE(ch, i) || (!IS_PC(i) && affected_by_spell(i,STATUS_QUEST))) {
				if(j == number) {
					return(i);
				}
				j++;
			}
		}
	}
	j = count ? *count : 1;
	for(i = character_list; i && j <= number; i = i->next) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR,
				   "Invalid char %s in character_list (ADDR: %p, magic: %d).",
				   GET_NAME_DESC(i), i, i->nMagicNumber);
		}
		if(isname2(tmp, GET_NAME(i))) {
			if(CAN_SEE(ch, i) || (!IS_PC(ch) && affected_by_spell(ch,STATUS_QUEST))) {
				if(j == number) {
					return(i);
				}
				j++;
			}
		}
	}
	if(count) {
		*count = j;
	}
	return nullptr;
}


struct char_data* get_char_vis(struct char_data* ch, const char* name) {
	struct char_data* i;

	/* check location */
	if((i = get_char_room_vis(ch, name))) {
		return(i);
	}

	return get_char_vis_world(ch,name, nullptr);
}



struct obj_data* get_obj_in_list_vis(struct char_data* ch, const char* name,struct obj_data* list) {
	struct obj_data* i;
	int j, number;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;
	if(!(number = get_number(&tmp))) {
		return(0);
	}

	for(i = list, j = 1; i && (j <= number); i = i->next_content)
		if(obj_keyword_or_owner_match(i, tmp, false))
			if(CAN_SEE_OBJ(ch, i)) {
				if(j == number) {
					return(i);
				}
				j++;
			}

	for(i = list, j = 1; i && (j <= number); i = i->next_content)
		if(obj_keyword_or_owner_match(i, tmp, true))
			if(CAN_SEE_OBJ(ch, i)) {
				if(j == number) {
					return(i);
				}
				j++;
			}

	return(0);
}

struct obj_data* get_obj_vis_world(struct char_data* ch, const char* name,
								   int* count) {
	struct obj_data* i;
	int j, number;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;
	if(!(number = get_number(&tmp))) {
		return(0);
	}

	j = count ? *count : 1;

	/* ok.. no luck yet. scan the entire obj list   */
	for(i = object_list; i && (j <= number); i = i->next)
		if(obj_keyword_or_owner_match(i, tmp, false))
			if(CAN_SEE_OBJ(ch, i)) {
				if(j == number) {
					return(i);
				}
				j++;
			}

	j = count ? *count : 1;

	/* ok.. no luck yet. scan the entire obj list   */
	for(i = object_list; i && (j <= number); i = i->next)
		if(obj_keyword_or_owner_match(i, tmp, true))
			if(CAN_SEE_OBJ(ch, i)) {
				if(j == number) {
					return(i);
				}
				j++;
			}

	if(count) {
		*count = j;
	}

	return(0);
}

/*search the entire world for an object, and return a pointer  */
struct obj_data* get_obj_vis(struct char_data* ch, const char* name) {
	struct obj_data* i;

	/* scan items carried */
	if((i = get_obj_in_list_vis(ch, name, ch->carrying))) {
		return(i);
	}

	/* scan room */
	if((i = get_obj_in_list_vis(ch, name,
								real_roomp(ch->in_room)->contents))) {
		return(i);
	}

	return get_obj_vis_world(ch, name, nullptr);
}

struct obj_data* get_obj_vis_accessible(struct char_data* ch, const char* name) {
	struct obj_data* i;
	int j, number;
	char tmpname[MAX_INPUT_LENGTH];
	char* tmp;

	snprintf(tmpname, sizeof(tmpname), "%s", name);
	tmp = tmpname;
	if(!(number = get_number(&tmp))) {
		return(0);
	}

	/* scan items carried */
	for(i = ch->carrying, j=1; i && j<=number; i = i->next_content) {
		if(obj_keyword_or_owner_match(i, tmp, false) && CAN_SEE_OBJ(ch, i)) {
			if(j == number) {
				return(i);
			}
			else {
				j++;
			}
		}
	}
	for(i = real_roomp(ch->in_room)->contents; i && j<=number; i = i->next_content) {
		if(obj_keyword_or_owner_match(i, tmp, false) && CAN_SEE_OBJ(ch, i)) {
			if(j==number) {
				return(i);
			}
			else {
				j++;
			}
		}
	}
	/* scan items carried */
	for(i = ch->carrying, j=1; i && j<=number; i = i->next_content) {
		if(obj_keyword_or_owner_match(i, tmp, true) && CAN_SEE_OBJ(ch, i)) {
			if(j == number) {
				return(i);
			}
			else {
				j++;
			}
		}
	}
	for(i = real_roomp(ch->in_room)->contents; i && j<=number; i = i->next_content) {
		if(obj_keyword_or_owner_match(i, tmp, true) && CAN_SEE_OBJ(ch, i)) {
			if(j==number) {
				return(i);
			}
			else {
				j++;
			}
		}
	}
	return 0;
}




struct obj_data* create_money(int amount) {
	struct obj_data* obj;
	struct extra_descr_data* new_descr;
	char buf[80];

	/*  char *strdup(char *str); */

	if(amount < 0) {
		LPUSH;
		mudlog(LOG_SYSERR, "Try to create negative money. Changed to 1");
		amount=1;
	}

	CREATE(obj, struct obj_data, 1);
	clear_object(obj);

	CREATE(new_descr, struct extra_descr_data, 1);
	new_descr->nMagicNumber = EXDESC_VALID_MAGIC;

	if(amount == 1) {
		obj->name = strdup("coin gold");
		obj->short_description = strdup("a gold coin");
		obj->description = strdup("One miserable gold coin.");

		new_descr->keyword = strdup("coin gold");
		new_descr->description = strdup("One miserable gold coin.");
	}
	else {
		obj->name = strdup("coins gold");
		obj->short_description = strdup("gold coins");
		obj->description = strdup("A pile of gold coins.");

		new_descr->keyword = strdup("coins gold");
		if(amount < 10) {
			snprintf(buf, sizeof(buf), "There is %d coins.", amount);
			new_descr->description = strdup(buf);
		}
		else if(amount < 100) {
			snprintf(buf, sizeof(buf),"There is about %d coins", 10 * (amount / 10));
			new_descr->description = strdup(buf);
		}
		else if(amount < 1000) {
			snprintf(buf, sizeof(buf),"It looks like something round %d coins",100*(amount/100));
			new_descr->description = strdup(buf);
		}
		else if(amount < 100000) {
			const long long guess = 1000LL * ((amount / 1000) + number(0, (amount / 1000)));
			const std::string guess_txt = "You guess there is " + format_thousands(guess) + " coins";
			new_descr->description = strdup(guess_txt.c_str());
		}
		else {
			new_descr->description = strdup("There is A LOT of coins");
		}
	}

	new_descr->next = 0;
	obj->ex_description = new_descr;

	obj->obj_flags.type_flag = ITEM_MONEY;
	obj->obj_flags.wear_flags = ITEM_TAKE;
	obj->obj_flags.value[0] = amount;
	obj->obj_flags.cost = amount;
	obj->item_number = -1;

	obj->next = object_list;
	object_list = obj;

	return(obj);
}

void pers_obj(struct char_data* god, struct char_data* plr, struct obj_data* obj, int cmd)
{
    if(IS_OBJ_STAT2(obj, ITEM2_PERSONAL))
    {
        mudlog(LOG_PLAYERS,"pers_obj: can't personalize twice %s.", obj->short_description);
        return;
    }

    if(!plr || !GET_NAME(plr) || !obj) {
        return;
    }

    if(cmd == CMD_PERSONALIZE)
    {
        mudlog(LOG_PLAYERS,"CMD_PERSONALIZE: %s personalized %s[%d] on %s.", GET_NAME(god), obj->short_description, obj->item_number, GET_NAME(plr));
    }
    else if(cmd == CMD_GIVE)
    {
        mudlog(LOG_PLAYERS,"CMD_GIVE: %s personalized %s[%d] on %s.", GET_NAME(god), obj->short_description, obj->item_number, GET_NAME(plr));
    }
    else
    {
        mudlog(LOG_ERROR,"pers_obj: wrong command");
        return;
    }

    SET_BIT(obj->obj_flags.extra_flags2, ITEM2_PERSONAL);
	strncpy(obj->personal_owner, GET_NAME(plr), sizeof(obj->personal_owner) - 1);
	obj->personal_owner[sizeof(obj->personal_owner) - 1] = '\0';
	/* Runtime moderno: owner nel campo, keyword senza ED* (file via helper). */
	{
		const std::string stripped = object_instance_strip_ed_tokens(obj->name);
		if(obj->name && stripped != obj->name) {
			free(obj->name);
			obj->name = strdup(stripped.c_str());
		}
	}

    mudlog(LOG_PLAYERS, "%s personalized %s[%d] on %s (owner=%s).", GET_NAME(god),
		   obj->short_description, obj->item_number, GET_NAME(plr),
		   obj->personal_owner);
}

bool obj_owned_by(const struct obj_data* obj, const char* name) {
	if(!obj || !name || !*name) {
		return false;
	}
	if(obj->personal_owner[0] != '\0') {
		return !str_cmp(obj->personal_owner, name);
	}
	return obj_ed_token_is_owner(obj->name, name);
}

bool pers_on(struct char_data* ch, struct obj_data* obj)
{
	if(!ch || !obj || !GET_NAME(ch)) {
		return FALSE;
	}
	return obj_owned_by(obj, GET_NAME(ch));
}

std::string obj_keywords_for_legacy_file(const struct obj_data* obj) {
	if(!obj) {
		return {};
	}
	const std::string base = object_instance_strip_ed_tokens(obj->name);
	std::string owner;
	if(obj->personal_owner[0] != '\0') {
		owner = obj->personal_owner;
	}
	else {
		owner = object_instance_extract_ed_owner(obj->name);
	}
	if(owner.empty()) {
		if(!base.empty()) {
			return base;
		}
		return obj->name ? std::string(obj->name) : std::string();
	}
	if(base.empty()) {
		return std::string("ED") + owner;
	}
	return base + " ED" + owner;
}

void hydrate_personal_owner_from_ed(struct obj_data* obj, bool strip_ed) {
	if(!obj) {
		return;
	}
	if(obj->personal_owner[0] == '\0') {
		const std::string ed = object_instance_extract_ed_owner(obj->name);
		if(!ed.empty()) {
			strncpy(obj->personal_owner, ed.c_str(), sizeof(obj->personal_owner) - 1);
			obj->personal_owner[sizeof(obj->personal_owner) - 1] = '\0';
		}
	}
	if(!strip_ed || !obj->name) {
		return;
	}
	const std::string stripped = object_instance_strip_ed_tokens(obj->name);
	if(stripped == obj->name) {
		return;
	}
	free(obj->name);
	obj->name = strdup(stripped.c_str());
}


/* Generic Find, designed to find any object/character                    */
/* Calling :                                                              */
/*  *arg     is the sting containing the string to be searched for.       */
/*           This string doesn't have to be a single word, the routine    */
/*           extracts the next word itself.                               */
/*  bitv..   All those bits that you want to "search through".            */
/*           Bit found will be result of the function                     */
/*  *ch      This is the person that is trying to "find"                  */
/*  **tar_ch Will be nullptr if no character was found, otherwise points     */
/* **tar_obj Will be nullptr if no object was found, otherwise points        */
/*                                                                        */
/* The routine returns a pointer to the next word in *arg (just like the  */
/* one_argument routine).                                                 */

int generic_find(const char* arg, int bitvector, struct char_data* ch,struct char_data** tar_ch, struct obj_data** tar_obj) {
	int i;
	char name[256];
	bool found;

	found = FALSE;

	/* Eliminate spaces and "ignore" words */
	while(*arg && !found) {
		for(; *arg == ' '; arg++)   ;

		for(i=0; (name[i] = *(arg+i)) && (name[i]!=' '); i++)   ;
		name[i] = 0;
		arg+=i;
		if(search_block(name, ignoreKeywords, TRUE) > -1) {
			found = TRUE;
		}
	}

	if(!name[ 0 ]) {
		return(0);
	}

	*tar_ch  = 0;
	*tar_obj = 0;

	if(IS_SET(bitvector, FIND_CHAR_ROOM)) {
		/* Find person in room */
		if((*tar_ch = get_char_room_vis(ch, name))) {
			return(FIND_CHAR_ROOM);
		}
	}

	if(IS_SET(bitvector, FIND_CHAR_WORLD)) {
		if((*tar_ch = get_char_vis(ch, name))) {
			return(FIND_CHAR_WORLD);
		}
	}

	if(IS_SET(bitvector, FIND_OBJ_EQUIP)) {
		for(found = FALSE, i = 0; i < MAX_WEAR && !found; i++) {
			if(ch->equipment[i] && isname(name, ch->equipment[i]->name)) {
				*tar_obj = ch->equipment[i];
				found = TRUE;
			}
		}
		if(found) {
			return(FIND_OBJ_EQUIP);
		}
	}

	if(IS_SET(bitvector, FIND_OBJ_INV)) {
		if(IS_SET(bitvector, FIND_OBJ_ROOM)) {
			if((*tar_obj = get_obj_vis_accessible(ch, name))) {
				return(FIND_OBJ_INV);
			}
		}
		else {
			if((*tar_obj = get_obj_in_list_vis(ch, name, ch->carrying))) {
				return(FIND_OBJ_INV);
			}
		}
	}

	if(IS_SET(bitvector, FIND_OBJ_ROOM)) {
		if((*tar_obj = get_obj_in_list_vis(ch, name,
										   real_roomp(ch->in_room)->contents))) {
			return(FIND_OBJ_ROOM);
		}
	}

	if(IS_SET(bitvector, FIND_OBJ_WORLD)) {
		if((*tar_obj = get_obj_vis(ch, name))) {
			return(FIND_OBJ_WORLD);
		}
	}

	return(0);
}

void AddAffects(struct char_data* ch, struct obj_data* o) {
	int i;

	for(i=0; i<MAX_OBJ_AFFECT; i++) {
		if(o->affected[i].location != APPLY_NONE) {
			affect_modify(ch, o->affected[i].location,
						  o->affected[i].modifier,
						  o->obj_flags.bitvector, TRUE);
		}
		else {
			return;
		}
	}
}
} // namespace Alarmud
