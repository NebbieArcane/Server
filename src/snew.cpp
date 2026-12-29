/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*$Id: snew.c,v 1.3 2002/03/23 16:43:20 Thunder Exp $
*/
/***************************  System  include ************************************/
#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>
#include <cstdlib>
#include <cstdio>
#include <unistd.h>
#include <cstring>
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
#include "act.wizard.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "maximums.hpp"   /* mana_limit, move_limit, hit_limit */
#include "snew.hpp"
#include "procarea.hpp"
#include "utility.hpp"
#include "spells.hpp"
#include "act.obj_wear.hpp"
#include "clan_symbol.hpp"
#include "multiclass.hpp"
#include "spec_obj.hpp"
namespace Alarmud {
#define KEYLIB "keydir"
#define BUFLEN 128
bool TestMode=false;
char hname[128];
char* ggdup(const char* s) {
	char* p=NULL;
	if(s) {
		p=(char*)calloc(strlen(s)+1,sizeof(char));
		if(p) {
			strcpy(p,s);
		}
	}
	return(p);

}

char* HostName() {
	if(!*hname) {
		gethostname(hname,127);
	}
	return hname;
}
bool IsTest() {
	return TestMode ;
}
bool SetTest(bool value) {
	TestMode=value;
	return TestMode;
}


char* GetKey(char* db,char* chiave) {
	char buf[BUFLEN];
	FILE* ft;
	sprintf(buf,"%s/%s%s",KEYLIB,lower(db),lower(chiave));
	if((ft=fopen(buf,"r"))) {
		fclose(ft);
		return(ggdup(lower(buf)));
	}
	else {
		return (char*)NULL;
	}
}
int PutKey(char* db,char* chiave, char* value) {
	char buf[BUFLEN];
	int rc=1;
	FILE* ft;
	sprintf(buf,"%s/%s%s",KEYLIB,lower(db),lower(chiave));
	if((ft=fopen(buf,"w"))) {
		rc=fputs(lower(value),ft);
	}
	fclose(ft);
	return(rc>=0);
}
void DelKey(char* db,char* chiave) {
	char buf[BUFLEN];
	sprintf(buf,"%s/%s%s",KEYLIB,lower(db),lower(chiave));
	unlink(buf);
	return;
}
int GetStat(struct char_data* ch, int stat) {
	switch(stat) {
	case STR:
		return(GET_RSTR(ch));
	case INT:
		return(GET_RINT(ch));
	case WIS:
		return(GET_RWIS(ch));
	case DEX:
		return(GET_RDEX(ch));
	case CON:
		return(GET_RCON(ch));
	case CHR:
		return(GET_RCHR(ch));
	default:
		mudlog(LOG_SYSERR,"Bogus stat in get stat %d on %s",stat,GET_NAME(ch));
	}
	return 0;
}

long StatCost(struct char_data* ch, int stat) // SALVO meglio se long, modificate anche righe sotto
/* Calcola il costo. */
{
	int vecchia=0;
	long xpcost=0L;
	vecchia=GetStat(ch,stat);
	switch(vecchia) {
	case 25:
		xpcost+=10L; //125
		/* FALLTHRU */
	/* no break */
	case 24:
		xpcost+=10L; //115
		/* FALLTHRU */
	/* no break */
	case 23:
		xpcost+=10L; //105
		/* FALLTHRU */
	/* no break */
	case 22:
		xpcost+=10L; //95
		/* FALLTHRU */
	/* no break */
	case 21:
		xpcost+=10L; //85
		/* FALLTHRU */
	/* no break */
	case 20:
		xpcost+=10L; //75
		/* FALLTHRU */
	/* no break */
	case 19:
		xpcost+=10L; //65
		/* FALLTHRU */
	/* no break */
	case 18:
		xpcost+=10L; //55
		/* FALLTHRU */
	/* no break */
	case 17:
		xpcost+=10L; //45
		/* FALLTHRU */
	/* no break */
	case 16:
		xpcost+=5L;  //35
		/* FALLTHRU */
	/* no break */
	case 15:
		xpcost+=5L;  //30
		/* FALLTHRU */
	/* no break */
	case 14:
		xpcost+=5L;  //25
		/* FALLTHRU */
	/* no break */
	case 13:
		xpcost+=4L;  //20
		/* FALLTHRU */
	/* no break */
	case 12:
		xpcost+=3L;  //16
		/* FALLTHRU */
	/* no break */
	case 11:
		xpcost+=2L;  //13
		/* FALLTHRU */
	/* no break */
	case 10:
		xpcost+=1L;  //11
	/* no break */
		/* FALLTHRU */
	default:
		xpcost+=10L; //10
	}

	switch((long)(GetMaxLevel(ch)/10)) {
	case 0:
		xpcost*=2500;
		break;
	case 1:
		xpcost*=6800;
		break;
	case 2:
		xpcost*=35000;
		break;
	case 3:
		xpcost*=93000;
		break;
	case 4:
		xpcost*=400000;
		break;
	case 5:
		xpcost*=500000;
		break;
	default:
		xpcost*=500000;
		break;
	}
	//xpcost*=(long)(GetMaxLevel(ch)/10);
	return xpcost;
}

int MaxStat(struct char_data* ch,int stat) {
	switch(stat) {
	case STR:
		return(MaxStrForRace(ch));
	case INT:
		return(MaxIntForRace(ch));
	case WIS:
		return(MaxWisForRace(ch));
	case DEX:
		return(MaxDexForRace(ch));
	case CON:
		return(MaxConForRace(ch));
	case CHR:
		return(MaxChrForRace(ch));
	default:
		return(0);
	}
	return(0);
}


int SetStat(struct char_data* ch,int stat,int value)
/* Modifica la real stat, tenendo conto dei massimi razziali
 **/
{
	int nuova=0;
	int xpcost=1;
	nuova=value;
	if(nuova>MaxStat(ch,stat)) {
		return(0);
	}

	switch(stat) {
	case STR :
		GET_RSTR(ch)=nuova;
		break;
	case INT :
		GET_RINT(ch)=nuova;
		break;
	case WIS :
		GET_RWIS(ch)=nuova;
		break;
	case DEX :
		GET_RDEX(ch)=nuova;
		break;
	case CON :
		GET_RCON(ch)=nuova;
		break;
	case CHR :
		GET_RCHR(ch)=nuova;
		break;
	default:
		mudlog(LOG_SYSERR,"Bogus stat in set stat %d on %s",stat,GET_NAME(ch));
		xpcost=0;
	}
	return xpcost;
}

int GetTargetType(struct char_data* ch,struct char_data* target,int ostility) {
	struct char_data* t = target;
	char* name=nullptr;
	int tt=gtt_IS_NONE;
	if(!ch || !t) {
		return(tt);
	}
	if(ch == t) {
		return(gtt_IS_SELF);
	}
	if(in_group(ch,t)) {
		tt=gtt_IS_FRIEND;
	}
	else if(IS_POLY(t)) {
		tt=gtt_IS_POLY;
	}
	else if(IS_PC(t)) {
		tt=gtt_IS_PLAYER;
	}
	if(IS_NPC(t)) {
		name=t->player.short_descr;
	}
	else {
		name=t->player.name;
	}
	if(name) {
		if(ch->specials.supporting && *ch->specials.supporting) {
			if(!(strcasecmp(ch->specials.supporting,name))) {
				tt=gtt_IS_SUPPORTED;
			}
		}

		if(ch->specials.bodyguarding && *ch->specials.bodyguarding) {
			if(!(strcasecmp(ch->specials.bodyguarding,name))) {
				tt=gtt_IS_BODYGUARDED;
			}
		}
	}
	if(in_clan(ch,t)) {
		tt=gtt_IS_CLAN;
	}
	if(ch->specials.fighting && ch->specials.fighting==t) {
		if(tt < gtt_IS_FRIEND) {
			tt=gtt_IS_ENEMY;
		}
		else {
			tt=gtt_IS_PLAYER;
		}
	}
	return(tt);
}
int modifier[]= {
	1,
	0,
	1,
	1,
	3,
	5,
	8,
	10,
	30,
	30
};
const char* targets[]= {
	"none",
	"self",
	"enemy",
	"poly",
	"player",
	"friend",
	"supported",
	"bodyguarded",
	"clan",
	"ullalla!"
};
void AlignMod(struct char_data* ch,struct char_data* victim,int ostility) {
	long   alignmod;
	long targettype;
	long ftargettype=0;
	struct char_data* fighted;
	if(!ch) {
		return;
	}
	if(!IS_PC(ch)) {
		return;
	}
	if(!victim) {
		victim=ch;
	}
	fighted=victim->specials.fighting;

	if(ch == victim) {
		return;    /* ACIDUS 2003 le skill su se stessi non cambiano align */
	}

	if(ch != victim) {
		targettype=GetTargetType(ch,victim,ostility);
		ftargettype=GetTargetType(ch,fighted,ostility);
	}
	else {
		targettype=gtt_IS_SELF;
		ftargettype=gtt_IS_SELF;
	}
	if(victim and victim->nMagicNumber!= CHAR_VALID_MAGIC) {
		return;
	}
	if(fighted and fighted->nMagicNumber!= CHAR_VALID_MAGIC) {
		return;
	}
	if(ch and ch->nMagicNumber!= CHAR_VALID_MAGIC) {
		return;
	}

	/* Verifica eventuale necessita' di inversione
	 * L'inversione viene valutata solo se ostility < 0
	 * In caso di azioni aggressive conta sempre il target reale
	 * */
	if(ostility >0) {
		ftargettype=targettype;
	}
	if(ftargettype>targettype) {

		/* Sto facendo qualcosa a qualcuno che combatte contro un personaggio
		 * cui sono legato da vincoli superiori.
		 * Inverto l'ostilita' e uso ftargettype
		 * */
		ostility=-ostility;
		targettype=ftargettype;
	}
	else if(targettype>ftargettype) {
		/* Sto facendo qualcosa a qualcuno che combatte contro un personaggio
		 * cui sono legato da vincoli di amicizia inferiori
		 * Aggiusto targettype - se due personaggi nel mio gruppo combattono
		 * fra loro non est facile decidere chi aiutare
		 * */
		targettype-=ftargettype;
		targettype=MAX(targettype,0); /* Non deve mai diventare 0 */
	}
	else {
		/* Sono legato ai due indifferentemente
		 * Questa branca c'e' solo per poter mettere il commento
		 * */
	}

	if(ostility < 0) {
		alignmod=ostility;
	}
	else {
		alignmod=modifier[targettype]*((ostility>0)?+1:-1);
	}
	/*   alignmod+=ostility;*/
	if(!alignmod) {
		return;
	}
	if(targettype > gtt_IS_NONE) {
		if(number(1,3)==2) {
			if(alignmod<0) {
				send_to_char("Ti senti meritevole\n",ch);
			}
			else {
				send_to_char("Ti senti una Jena\n",ch);
			}
		}
	}

#ifdef NEW_ALIGN
	apply_alignment_delta(ch, -alignmod);
#endif
	mudlog(LOG_CHECK,"Char: %s alignmod by %5d",GET_NAME(ch),-alignmod);
}
void ActionAlignMod(struct char_data* ch,struct char_data* victim,int cmd) {
	int ostility=0;
	switch(cmd) {

	case CMD_BACKSTAB:
		ostility=5;
		mudlog(LOG_CHECK,"Act: backstab ostility=%d",ostility);
		break;
	case CMD_RESCUE:
		ostility=-5;
		mudlog(LOG_CHECK,"Act: rescue ostility=%d",ostility);
		break;
	case CMD_DISARM:
		ostility=10;
		mudlog(LOG_CHECK,"Act: disarm ostility=%d",ostility);
		break;
	case CMD_BASH:
		ostility=1;
		mudlog(LOG_CHECK,"Act: bash ostility=%d",ostility);
		break;
	case CMD_KICK:
		ostility=-1;
		mudlog(LOG_CHECK,"Act: kick ostility=%d",ostility);
		break;
	case CMD_FINGER:
		ostility=5;
		mudlog(LOG_CHECK,"Act: finger ostility=%d",ostility);
		break;
	default:
		ostility=0;
		break;
	}

	AlignMod(ch,victim,ostility);

}

const char* GetTargetTypeString(int target) {
	if(target > gtt_LAST) {
		target=0;
	}
	return(targets[target]);
}

int GetNum(struct char_data* pMob,int pos) {
	const char* p;
	char appo[256];
	for(p=GET_SPEC_PARM(pMob); pos>0; pos--) {
		p=one_argument(p,appo);
	}
	return(atoi(appo));
}
int GetNumR(struct room_data* pRoom,int pos) {
	const char* p;
	char appo[256];
	for(p=real_roomp(pRoom->number)->specparms; pos>0; pos--) {
		p=one_argument(p,appo);
	}
	return(atoi(appo));
}


struct char_data* CloneChar(struct char_data* ch, long nroom) {

	int i,j;
	struct char_data* mob;
	struct obj_data* ocopy;
	char buf[512];

	CREATE(mob, struct char_data, 1);

	if(!mob) {
		mudlog(LOG_SYSERR, "Cannot create mob?! clonechar");
		return nullptr;
	}

	clear_char(mob);

	mob->specials.last_direction = -1;  /* this is a fix for wander */

	/***** String data *** */
	/* nome e "ombra" come keyword: si bersaglia in tutti e due i modi; short
	 * e long senza il titolo (e i suoi colori); long con "\n\r" finale
	 * come le long dei mob letti da file (fread_string) */
	const char* const pcName = GET_NAME(ch) ? GET_NAME(ch) : "";
	snprintf(buf, sizeof(buf), "%s ombra", pcName);
	mob->player.name = strdup(buf);
	snprintf(buf, sizeof(buf), "l'ombra di %s", pcName);
	mob->player.short_descr = strdup(buf);
	snprintf(buf, sizeof(buf), "L'ombra di %s e' qui.\n\r", pcName);
	mob->player.long_descr = strdup(buf);
	snprintf(buf, sizeof(buf), "Sembra l'ombra di %s\n", pcName);
	mob->player.description = strdup(buf);
	/* il titolo resta; un PG senza titolo non manda in crash strdup */
	mob->player.title = strdup(ch->player.title ? ch->player.title : "");

	/* *** Numeric data *** */

	mob->mult_att = ch->mult_att;
	mob->specials.spellfail = ch->specials.spellfail;

	SET_BIT(mob->specials.act, ACT_ISNPC);

	mob->specials.affected_by = ch->specials.affected_by;;

	mob->specials.alignment = ch->specials.alignment*-1;

	mob->player.iClass =ch->player.iClass;
	for(i=0; i<ABS_MAX_CLASS; i++) {
		(mob)->player.level[(i)]=(ch)->player.level[i];
	}

	mob->abilities   =  ch->abilities;


	mob->points=ch->points;
	mob->points.max_hit=ch->points.hit*10;
	mob->points.hit=mob->points.max_hit;
	/* points del PG include gia' eq e spell: l'eq clonato sotto (equip_char)
	 * riapplica i suoi APPLY, le spell non passano all'ombra. Si parte dal
	 * valore base, al netto del contributo di eq e spell del PG. */
	mob->points.armor = static_cast<sh_int>(ch->points.armor - clone_mob_applied(ch, APPLY_AC));
	mob->points.hitroll = static_cast<sbyte>(ch->points.hitroll -
						  clone_mob_applied(ch, APPLY_HITROLL) -
						  clone_mob_applied(ch, APPLY_HITNDAM) -
						  clone_mob_applied(ch, APPLY_HITNSP));
	mob->points.damroll = static_cast<sbyte>(ch->points.damroll -
						  clone_mob_applied(ch, APPLY_DAMROLL) -
						  clone_mob_applied(ch, APPLY_HITNDAM));
	/* mana e move: per un NPC il massimo e' points.max_mana/max_move (per
	 * l'ombra vedi IsPcShadow in mana_limit); per il PG invece quei campi
	 * sono solo il bonus. Base = massimo reale del PG meno eq e spell. */
	mob->points.max_mana = static_cast<sh_int>(mana_limit(ch) - clone_mob_applied(ch, APPLY_MANA));
	mob->points.max_move = static_cast<sh_int>(move_limit(ch) - clone_mob_applied(ch, APPLY_MOVE));
	mob->specials.position = POSITION_STANDING;

	mob->specials.default_pos = POSITION_STANDING;
	mob->player.sex = ch->player.sex;
	mob->immune = ch->immune;
	mob->M_immune = ch->M_immune;
	mob->susc = ch->susc;
	/* L'ombra e' NPC: SyncImmunities (eq clone, SetRacialStuff) rilegge solo
	 * base_resistance e non somma gli edit del PG. Porta in base le resistenze
	 * comprate dal PG; razza, classe ed eq li riapplica Sync. */
	if(IS_PC(ch)) {
		for(std::size_t i = 0; i < mob->base_resistance.size(); ++i) {
			const int edits = static_cast<int>(ch->edit_resistance[i]) +
				static_cast<int>(ch->overedit_resistance[i]);
			SetMobBaseResistance(mob, static_cast<int>(i), static_cast<short>(edits));
		}
	}
	mob->player.time = ch->player.time;

	for(i = 0; i < 3; i++) {
		GET_COND(mob, i) = -1;
	}

	for(i = 0; i < 5; i++)
		mob->specials.apply_saving_throw[i] =
			MAX(20-50, 2);
	mob->points.gold = 0;
	GET_EXP(mob) = (long)GET_EXP(ch)/100;
	GET_RACE(mob) = GET_RACE(ch);
	mob->player.weight = ch->player.weight;

	mob->player.height = ch->player.height;
	/* danno a mani nude: livello d2; il damroll resta quello base del PG */
	mob->specials.damnodice = GetMaxLevel(mob);
	mob->specials.damsizedice = 2;


	mob->tmpabilities = mob->abilities;

	for(i = 0; i < MAX_WEAR; i++) { /* Initialisering Ok */
		mob->equipment[i] = 0;
	}
	/* clone EQ equiped */
	for(j=0; j<MAX_WEAR; j++) {
		if(ch->equipment[j]) {
			/* clone mob->equipment[j] */
			if((ocopy = (struct obj_data*)clone_obj(ch->equipment[j])) != NULL) {
				if(ch->equipment[j]->contains) {
					clone_container_obj(ocopy,ch->equipment[j]);
				}
				equip_char(mob,ocopy,j);
			}
		}
	}
	/* l'eq ha riapplicato i suoi APPLY: massimi mai negativi, ombra piena */
	if(mob->points.max_mana < 0) {
		mob->points.max_mana = 0;
	}
	if(mob->points.max_move < 0) {
		mob->points.max_move = 0;
	}
	mob->nr = -1; /* prima dei limit: IsPcShadow guarda nr */
	mob->points.hit = static_cast<sh_int>(hit_limit(mob));
	mob->points.mana = static_cast<sh_int>(mana_limit(mob));
	mob->points.move = static_cast<sh_int>(move_limit(mob));

	mob->generic = 0;
	mob->commandp = 0;
	mob->commandp2 = 0;
	mob->waitp = 0;


	/* insert in list */

	mob->next = character_list;
	character_list = mob;


	/* set up things that all members of the race have */
	SetRacialStuff(mob);

	/* set up distributed movement system */

	mob->specials.tick = mob_tick_count++;

	if(mob_tick_count == TICK_WRAP_COUNT) {
		mob_tick_count=0;
	}
	mob_count++;
	char_to_room(mob,nroom);
	mudlog(LOG_CHECK,
		   "CLoned %s (ADDR: %p, magic %d, next %p, #mobs %ld).",
		   GET_NAME(mob), mob, mob->nMagicNumber, mob->next, mob_count);
	return(mob);
}
bool IsPcShadow(const struct char_data* ch) {
	/* CloneChar: NPC senza prototipo (nr -1) col titolo del PG; i mob da
	 * file (read_mobile) e quelli procarea hanno player.title NULL */
	return ch != nullptr && IS_NPC(ch) && ch->nr < 0 && ch->player.title != nullptr;
}

#define iif(p1,p2,p3)   (p1?p2:p3)
float GetCharBonusIndex(struct char_data* ch) {
	/* Calcola un indice in base al valore dell'equipaggiamento
	 * */
	long i;
	long j;
	long mod=0;
	long thismod=0;
	float indice=0.0;
	char buf[256];
	struct obj_data* item=NULL;
	for(i=0; i<MAX_WEAR; i++) {
		thismod=0;
		item=ch->equipment[i];
		if(item) {
			for(j=0; j<MAX_OBJ_AFFECT; j++) {
				const int loc = item->affected[j].location;
				if(loc < 0 || loc >= E_APPLY_COUNT) {
					continue;
				}

				mod=item->affected[j].modifier;
				sprinttype(loc,apply_types,buf);
				switch(loc) {

				/* File da Xanathon
				Per il resto credo questi valori siano quelli che reputo piu' opportuni:)
				Resta comunque aperta la questione di quanto sia la soglia di valore
				generale per gli eventuali bonus e malus sugli xp: per come era tarato
				sinora il mud io avrei detto statisticamente intorno a un indice di 1500, ma
				con le modifiche apportate non saprei, bisognerebbe tu lo montassi e mi
				dessi qualche giorno per fare le verifiche.
				E poi a quanto dovrebbe essere la "fluttuazione" degli xp? una prima soglia
				del 25% e una seconda del 50% o e' forse troppo?
				*/

				case APPLY_NONE:

				case APPLY_CHAR_WEIGHT :
				case APPLY_CHAR_HEIGHT:

				case APPLY_AFF2:
				case APPLY_RIDE:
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
					break;
				case APPLY_STR:
					thismod+=mod*iif(IS_FIGHTER(ch),5,3);
					break;
				case APPLY_CON:
					thismod+=mod*iif(IS_FIGHTER(ch),8,5);
					break;
				case APPLY_DEX:
					thismod+=mod*iif(IS_THIEF(ch),10,8);
					break;
				case APPLY_INT:
					thismod+=mod*iif(IS_CASTER(ch),10,7);
					break;
				case APPLY_WIS:
					thismod+=mod*iif(IS_CASTER(ch),10,7);
					break;
				case APPLY_CHR:
					thismod+=mod*2;
					break;
				case APPLY_SEX:
					break;
				case APPLY_LEVEL:
					thismod+=mod*10;
					break;
				case APPLY_AGE:
					thismod-=mod*2;
					break;
				case APPLY_MANA:
					thismod+=mod*iif(IS_CASTER(ch),3,1);
					break;
				case APPLY_HIT:
					thismod+=mod*iif(IS_FIGHTER(ch),8,6);
					break;
				case APPLY_MOVE:
					thismod+=mod*1;
					break;
				case APPLY_GOLD:
					break;
				case APPLY_AC:
					thismod-=mod*2;
					break;
				case APPLY_HITROLL:
					thismod+=mod*iif(IS_FIGHTER(ch),10,8);
					break;
				case APPLY_DAMROLL:
					thismod+=mod*iif(IS_FIGHTER(ch),20,15);
					break;
				case APPLY_SPELLPOWER:
					thismod+=mod*iif(IS_CASTER(ch),20,15);
					break;
				case APPLY_HITNSP:
					thismod+=mod*iif(IS_FIGHTER(ch),10,8);
					thismod+=mod*iif(IS_CASTER(ch),20,15);
					break;
				case APPLY_SAVING_PARA:
					thismod+=mod*2;
					break;
				case APPLY_SAVING_ROD:
					thismod+=mod*2;
					break;
				case APPLY_SAVING_PETRI:
					thismod+=mod*2;
					break;
				case APPLY_SAVING_BREATH:
					thismod+=mod*2;
					break;
				case APPLY_SAVING_SPELL:
					thismod+=mod*2;
					break;
				case APPLY_SAVE_ALL:
					thismod-=mod*5;
					break;
				case APPLY_IMMUNE:
					thismod+=100;
					break;
				case APPLY_SUSC:
					thismod-=100;
					break;
				case APPLY_M_IMMUNE:
					thismod+=150;
					break;
				case APPLY_SPELL:
					thismod+=1;
					break;
				case APPLY_WEAPON_SPELL:
					thismod+=15;
					break;
				case APPLY_EAT_SPELL:
					thismod+=1;
					break;
				case APPLY_FIND_TRAPS:
				case APPLY_BACKSTAB:
				case APPLY_PICK:
				case APPLY_STEAL:
					thismod+=mod*iif(IS_THIEF(ch),5,0);
					break;
				case APPLY_KICK:
					thismod+=mod*iif(IS_SPY(ch),8,2);
					break;
				case APPLY_BASH:
					thismod+=mod*iif(IS_FIGHTER(ch),10,2);
					break;
				case APPLY_SNEAK:
					thismod+=mod*iif(IS_SPY(ch),5,20);
					break;
				case APPLY_HIDE:
					thismod+=mod*iif(IS_SPY(ch),5,20);
					break;
				case APPLY_TRACK:
					thismod+=5;
					break;
				case APPLY_HITNDAM:
					thismod+=mod*iif(IS_FIGHTER(ch),30,23);
					break;
				case APPLY_SPELLFAIL:
					thismod-=mod*iif(IS_CASTER(ch),5,1);
					break;
				case APPLY_ATTACKS:
				case APPLY_HASTE:
					thismod+=mod*iif(IS_FIGHTER(ch),10,5);
					break;
				case APPLY_SLOW:
					thismod-=mod*iif(IS_FIGHTER(ch),10,2);
					break;
				case APPLY_RACE_SLAYER:
					thismod-=iif(IS_FIGHTER(ch),100,60);
					break;
				case APPLY_ALIGN_SLAYER:
					thismod-=iif(IS_FIGHTER(ch),100,60);
					break;
				case APPLY_MANA_REGEN:
					thismod+=mod*iif(IS_CASTER(ch),10,1);
					break;
				case APPLY_HIT_REGEN:
					thismod+=mod*iif(IS_FIGHTER(ch),8,5);
					break;
				case APPLY_MOVE_REGEN:
					thismod+=mod*3;
					break;
				}
			}
			indice+=thismod;
		}
	}
	return indice;
}

namespace {

enum class ProcPowerProfile { Fighter, Caster, Hybrid };

[[nodiscard]] ProcPowerProfile procarea_power_profile(struct char_data* ch) {
	if(IS_CASTER_N(ch)) {
		return ProcPowerProfile::Caster;
	}
	if(IS_MELEE(ch)) {
		return ProcPowerProfile::Fighter;
	}
	if(IS_CASTER(ch) && IS_FIGHTER(ch)) {
		return ProcPowerProfile::Hybrid;
	}
	if(IS_CASTER(ch)) {
		return ProcPowerProfile::Caster;
	}
	if(IS_FIGHTER(ch)) {
		return ProcPowerProfile::Fighter;
	}
	return ProcPowerProfile::Hybrid;
}


[[nodiscard]] float procarea_racial_factor(struct char_data* ch) {
	if(ch == nullptr || IS_NPC(ch)) {
		return 1.0f;
	}

	const ProcPowerProfile profile = procarea_power_profile(ch);

	switch(GET_RACE(ch)) {
	case RACE_TROLL:
		return 1.27f;
	case RACE_DEMON:
		return 1.14f;
	case RACE_HALF_GIANT:
		return 1.11f;
	case RACE_DWARF:
		return 1.08f;
	case RACE_WILD_ELF:
		return 1.07f;
	case RACE_HALFLING:
		return 1.06f;
	case RACE_HALF_OGRE:
		return 1.06f;
	case RACE_DARK_DWARF:
		return 1.06f;
	case RACE_ELVEN:
		return 1.05f;
	case RACE_SEA_ELF:
		return 1.04f;
	case RACE_HALF_ORC:
		return 1.03f;
	case RACE_GNOME:
		return 1.03f;
	case RACE_ORC:
		return 1.02f;
	case RACE_DARK_ELF:
		return 1.01f;
	case RACE_HUMAN:
	case RACE_HALF_ELVEN:
	case RACE_DEEP_GNOME:
		return 1.00f;
	case RACE_GOLD_ELF:
		switch(profile) {
		case ProcPowerProfile::Fighter:
			return 0.94f;
		case ProcPowerProfile::Caster:
			return 1.07f;
		case ProcPowerProfile::Hybrid:
			return 1.00f;
		}
		return 1.00f;
	case RACE_GOBLIN:
		return 0.97f;
	default:
		return 1.00f;
	}
}

} // namespace

float ProcAreaRacialFactor(struct char_data* ch) {
	return procarea_racial_factor(ch);
}

/** Slot equipaggiato visto dal calcolo: override_obj sostituisce lo slot
 *  override_slot (nullptr = slot vuoto). override_slot < 0 = equip attuale. */
[[nodiscard]] struct obj_data* procarea_slot_item(struct char_data* ch, int slot,
												 int override_slot,
												 struct obj_data* override_obj) {
	if(slot == override_slot) {
		return override_obj;
	}
	return ch->equipment[slot];
}

[[nodiscard]] bool procarea_item_is_weapon(const struct obj_data* obj) {
	return obj != nullptr && obj->obj_flags.type_flag == ITEM_WEAPON;
}

/** Differenza di un apply fra la vista slot e l'equip attuale. */
[[nodiscard]] int procarea_eq_apply_delta(struct char_data* ch, int location,
										  int override_slot, struct obj_data* override_obj) {
	if(override_slot < 0 || override_slot >= MAX_WEAR) {
		return 0;
	}
	int delta = 0;
	if(override_obj != nullptr) {
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			if(override_obj->affected[j].location == location) {
				delta += override_obj->affected[j].modifier;
			}
		}
	}
	const struct obj_data* cur = ch->equipment[override_slot];
	if(cur != nullptr) {
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			if(cur->affected[j].location == location) {
				delta -= cur->affected[j].modifier;
			}
		}
	}
	return delta;
}

/** Punti resistenza dati da un apply di oggetto/affect. */
void procarea_resist_add_apply(std::array<int, kMaxResistTypes>& pts, int location, int mod) {
	int add = 0;
	if(location == APPLY_IMMUNE) {
		add = 50;
	}
	else if(location == APPLY_M_IMMUNE) {
		add = 100;
	}
	else if(location == APPLY_SUSC) {
		add = -100;
	}
	else if(IsApplyResLocation(location)) {
		const int idx = ApplyResIndexFromLocation(location);
		if(idx >= 0 && idx < kMaxResistTypes) {
			pts[static_cast<std::size_t>(idx)] += std::clamp(mod, -100, 100);
		}
		return;
	}
	else {
		return;
	}
	const unsigned bits = static_cast<unsigned>(mod);
	for(std::size_t i = 0; i < pts.size(); i++) {
		if((bits & (1u << static_cast<unsigned>(i))) != 0u) {
			pts[i] += add;
		}
	}
}

[[nodiscard]] bool procarea_legacy_protection(const affected_type& af) {
	if(af.location != APPLY_IMMUNE) {
		return false;
	}
	switch(af.type) {
	case SPELL_STONE_SKIN:
	case SPELL_BARKSKIN:
	case SPELL_PROT_FIRE:
	case SPELL_PROT_COLD:
	case SPELL_PROT_ENERGY:
	case SPELL_PROT_ELEC:
	case SPELL_PROT_ENERGY_DRAIN:
		return true;
	default:
		return false;
	}
}

/** Resistenza innata di razza sui bit usati dalla formula (fisici, magici, hold). */
[[nodiscard]] int procarea_race_resist(int race, unsigned bit) {
	switch(race) {
	case RACE_DEMON:
		return bit == IMM_FIRE ? 100 : 0;
	case RACE_GIANT_FROST:
	case RACE_DRAGON_WHITE:
		if(bit == IMM_COLD) {
			return 100;
		}
		return bit == IMM_FIRE ? -100 : 0;
	case RACE_GIANT_FIRE:
	case RACE_DRAGON_RED:
		if(bit == IMM_FIRE) {
			return 100;
		}
		return bit == IMM_COLD ? -100 : 0;
	case RACE_GIANT_CLOUD:
		return bit == IMM_ACID ? -100 : 0;
	case RACE_GIANT_STORM:
	case RACE_DRAGON_BLUE:
	case RACE_DRAGON_BRASS:
		return bit == IMM_ELEC ? 100 : 0;
	case RACE_GIANT_STONE:
		return bit == IMM_PIERCE ? 100 : 0;
	case RACE_DRAGON_BLACK:
		return bit == IMM_ACID ? 100 : 0;
	case RACE_DRAGON_SILVER:
	case RACE_DRAGON_GOLD:
		return bit == IMM_ENERGY ? 100 : 0;
	case RACE_DRAGON_BRONZE:
		if(bit == IMM_COLD) {
			return 100;
		}
		return bit == IMM_ACID ? 100 : 0;
	case RACE_DRAGON_COPPER:
		return bit == IMM_FIRE ? 100 : 0;
	default:
		return 0;
	}
}

/** Equip visto dal calcolo di potenza: un puntatore per slot, nullptr = vuoto. */
using ProcGear = std::array<const struct obj_data*, MAX_WEAR>;

[[nodiscard]] ProcGear procarea_slot_gear(struct char_data* ch, int override_slot,
										  struct obj_data* override_obj) {
	ProcGear gear {};
	for(int i = 0; i < MAX_WEAR; i++) {
		gear[i] = procarea_slot_item(ch, i, override_slot, override_obj);
	}
	return gear;
}

/** Resistenza per un bit prima di buff/debuff temporanei: razza, classe,
 *  eq/affect (gia' sommati in eq), editpool e cap PG. hi = cap superiore. */
[[nodiscard]] int procarea_base_resistance(struct char_data* ch, unsigned bit,
										   const ProcGear& gear,
										   const struct affected_type* affects, int& hi) {
	hi = 100;
	std::size_t index = 0;
	for(unsigned b = bit; b > 1u; b >>= 1) {
		index++;
	}
	if(bit == 0u || index >= static_cast<std::size_t>(kMaxResistTypes)) {
		return 0;
	}

	const int race_v = procarea_race_resist(GET_RACE(ch), bit);
	int class_v = 0;
	if(HasClass(ch, CLASS_MONK) && bit == IMM_HOLD && GET_LEVEL(ch, MONK_LEVEL_IND) >= 11) {
		class_v = 100;
	}

	std::array<int, kMaxResistTypes> eq {};
	for(const struct obj_data* item : gear) {
		if(item == nullptr) {
			continue;
		}
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			procarea_resist_add_apply(eq, item->affected[j].location, item->affected[j].modifier);
		}
	}
	for(const affected_type* af = affects; af != nullptr; af = af->next) {
		if(procarea_legacy_protection(*af)) {
			continue;
		}
		procarea_resist_add_apply(eq, af->location, af->modifier);
	}

	int edits = 0;
	if(IS_PC(ch)) {
		edits = static_cast<int>(ch->edit_resistance[index]) +
				static_cast<int>(ch->overedit_resistance[index]);
	}
	const int proto = (IS_NPC(ch) && !IS_SET(ch->specials.act, ACT_POLYSELF))
		? static_cast<int>(ch->base_resistance[index]) : 0;
	const int sum = race_v + class_v + proto + eq[index] + edits;

	if(IS_PC(ch)) {
		hi = 50;
		if(race_v == 100) {
			hi = 80;
		}
		if(class_v >= 100) {
			hi = 100;
		}
	}
	return std::clamp(sum, -100, hi);
}

/**
 * Resistenza effettiva (-100..+100) per un bit, con la stessa somma a strati di
 * SyncImmunities (razza, classe, eq/affect, editpool, cap PG, buff/debuff),
 * ma sulla vista slot. Senza sostituzione usa GetEffectiveResistance.
 */
[[nodiscard]] int procarea_slot_resistance(struct char_data* ch, unsigned bit,
										   int override_slot, struct obj_data* override_obj) {
	if(override_slot < 0 || override_slot >= MAX_WEAR) {
		return GetEffectiveResistance(ch, bit);
	}

	int hi = 100;
	const int base = procarea_base_resistance(
		ch, bit, procarea_slot_gear(ch, override_slot, override_obj), ch->affected, hi);

	int best = base;
	int debuff = 0;
	for(const affected_type* af = ch->affected; af != nullptr; af = af->next) {
		int points = 0;
		int cap = 0;
		if(af->location == APPLY_RESISTANCE) {
			if((static_cast<unsigned>(af->bitvector) & bit) == 0u) {
				continue;
			}
			if(af->modifier < 0) {
				debuff += af->modifier;
				continue;
			}
			points = ResistAffectPoints(af->modifier);
			cap = ResistAffectCap(af->modifier);
			if(cap <= 0) {
				cap = hi;
			}
		}
		else if(procarea_legacy_protection(*af)) {
			if((static_cast<unsigned>(af->modifier) & bit) == 0u) {
				continue;
			}
			points = kProtectionResistBase;
			cap = kProtectionResistCapMulti;
		}
		else {
			continue;
		}
		cap = std::min(cap, 100);
		const int r = base < 0 ? std::min(base + points, cap)
							   : std::max(base, std::min(points, cap));
		best = std::max(best, r);
	}
	return std::clamp(best + debuff, -100, 100);
}

/** Attacchi base per round come reset_original_numattacks, haste (lancio MU/SO
 *  >= 40 o eq) se non immune a hold, e penalita' del monaco che impugna. */
[[nodiscard]] double procarea_attacks_per_round(struct char_data* ch, const ProcGear& gear,
											  bool immune_hold) {
	double attacks = 1.0;
	if(HasClass(ch, CLASS_WARRIOR) || HasClass(ch, CLASS_MONK) ||
			HasClass(ch, CLASS_BARBARIAN) || HasClass(ch, CLASS_PALADIN) ||
			HasClass(ch, CLASS_RANGER)) {
		if(HasClass(ch, CLASS_BARBARIAN)) {
			attacks += static_cast<double>(GET_LEVEL(ch, BARBARIAN_LEVEL_IND)) * 0.05;
		}
		else if(HasClass(ch, CLASS_RANGER)) {
			attacks += static_cast<double>(GET_LEVEL(ch, RANGER_LEVEL_IND)) * 0.05;
		}
		else if(HasClass(ch, CLASS_PALADIN)) {
			attacks += static_cast<double>(GET_LEVEL(ch, PALADIN_LEVEL_IND)) * 0.05;
		}
		else if(HasClass(ch, CLASS_WARRIOR)) {
			attacks += static_cast<double>(GET_LEVEL(ch, WARRIOR_LEVEL_IND)) * 0.05;
		}
		else {
			attacks += static_cast<double>(GET_LEVEL(ch, MONK_LEVEL_IND)) / 16.0;
		}
	}
	else {
		attacks += static_cast<double>(GetMaxLevel(ch)) * 0.01;
		if(HasClass(ch, CLASS_CLERIC)) {
			attacks += 0.5;
		}
		if(HasClass(ch, CLASS_DRUID)) {
			attacks += 0.6;
		}
	}

	const struct obj_data* wield = gear[WIELD];
	const struct obj_data* hold = gear[HOLD];

	if(HasClass(ch, CLASS_MONK)) {
		if(wield != nullptr || gear[LOADED_WEAPON] != nullptr) {
			return 1.0;
		}
		if(procarea_item_is_weapon(hold)) {
			return 1.01;
		}
	}

	bool haste = false;
	for(int i = 0; i < MAX_WEAR && !haste; i++) {
		const struct obj_data* item = gear[i];
		if(item == nullptr) {
			continue;
		}
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			if(item->affected[j].location == APPLY_HASTE && item->affected[j].modifier > 0) {
				haste = true;
				break;
			}
		}
	}
	if((HasClass(ch, CLASS_MAGIC_USER) && GET_LEVEL(ch, MAGE_LEVEL_IND) >= 40) ||
			(HasClass(ch, CLASS_SORCERER) && GET_LEVEL(ch, SORCERER_LEVEL_IND) >= 40)) {
		haste = true;
	}
	if(haste && !immune_hold) {
		attacks *= 2.0;
	}
	return attacks;
}

/** Danno medio dei dadi a mani nude del monaco (tabella di reset_original_numattacks). */
[[nodiscard]] double procarea_monk_dice_avg(struct char_data* ch) {
	int mklev = GET_LEVEL(ch, MONK_LEVEL_IND);
	if(HowManyClasses(ch) == 1) {
		mklev++;
	}
	int nd = 1;
	int sd = 2;
	if(mklev >= 1 && mklev <= 3) {
		sd = 3;
	}
	else if(mklev >= 4 && mklev <= 5) {
		sd = 4;
	}
	else if(mklev >= 6 && mklev <= 11) {
		sd = 6;
	}
	else if(mklev >= 12 && mklev <= 14) {
		nd = 2;
		sd = 3;
	}
	else if(mklev >= 15 && mklev <= 19) {
		nd = 2;
		sd = 4;
	}
	else if(mklev >= 20 && mklev <= 21) {
		nd = 3;
		sd = 3;
	}
	else if(mklev >= 22 && mklev <= 26) {
		nd = 3;
		sd = 4;
	}
	else if(mklev >= 27 && mklev <= 29) {
		nd = 4;
		sd = 3;
	}
	else if(mklev >= 30 && mklev <= 34) {
		nd = 4;
		sd = 4;
	}
	else if(mklev >= 35 && mklev <= 36) {
		nd = 4;
		sd = 5;
	}
	else if(mklev >= 37 && mklev <= 41) {
		nd = 5;
		sd = 4;
	}
	else if(mklev >= 42 && mklev <= 44) {
		nd = 6;
		sd = 4;
	}
	else if(mklev >= 45 && mklev <= 49) {
		nd = 6;
		sd = 5;
	}
	else if(mklev == 50) {
		nd = 8;
		sd = 4;
	}
	else if(mklev == 51) {
		nd = 7;
		sd = 5;
	}
	else if(mklev >= 52) {
		nd = 8;
		sd = 5;
	}
	return static_cast<double>(nd) * static_cast<double>(sd + 1) * 0.5;
}

[[nodiscard]] double procarea_weapon_dice_avg(const struct obj_data* obj) {
	if(!procarea_item_is_weapon(obj)) {
		return 0.0;
	}
	const int nd = obj->obj_flags.value[1];
	const int sd = obj->obj_flags.value[2];
	if(nd <= 0 || sd <= 0) {
		return 0.0;
	}
	return static_cast<double>(nd) * static_cast<double>(sd + 1) * 0.5;
}

/** AC come affect_total: base 100 (poly: CA della forma), bonus monaco, armature
 *  (apply_ac), APPLY_AC di eq e affect, difesa da destrezza se non monaco. */
[[nodiscard]] double procarea_gear_ac(struct char_data* ch, const ProcGear& gear,
									  const struct affected_type* affects, int dexterity) {
	double ac = IS_POLY(ch) ? static_cast<double>(ch->poly_base_ac) : 100.0;
	const bool monk = HasClass(ch, CLASS_MONK);
	if(monk) {
		ac -= static_cast<double>(std::min(150, GET_LEVEL(ch, MONK_LEVEL_IND) * 5));
	}
	for(int i = 0; i < MAX_WEAR; i++) {
		const struct obj_data* item = gear[i];
		if(item == nullptr) {
			continue;
		}
		if(item->obj_flags.type_flag == ITEM_ARMOR) {
			const double v = static_cast<double>(item->obj_flags.value[0]);
			switch(i) {
			case WEAR_BODY:
			case WEAR_ABOUT:
				ac -= 3.0 * v;
				break;
			case WEAR_HEAD:
			case WEAR_LEGS:
			case WEAR_BACK:
				ac -= 2.0 * v;
				break;
			case WEAR_FEET:
			case WEAR_HANDS:
			case WEAR_ARMS:
			case WEAR_SHIELD:
				ac -= v;
				break;
			default:
				break;
			}
		}
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			if(item->affected[j].location == APPLY_AC) {
				ac += static_cast<double>(item->affected[j].modifier);
			}
		}
	}
	for(const affected_type* af = affects; af != nullptr; af = af->next) {
		if(af->location == APPLY_AC) {
			ac += static_cast<double>(af->modifier);
		}
	}
	if(!monk) {
		const int dex = std::clamp(dexterity, 0, 25);
		ac += static_cast<double>(dex_app[dex].defensive);
	}
	return ac;
}

/** Riferimenti fissi della simulazione approvata: Tenuta di Pandora e danno
 *  al round di Vaevictis, calcolati con questa stessa formula sul dump. */
constexpr double kProcPowerRefTenuta = 2889.9701242509755;
constexpr double kProcPowerRefDamage = 576.0;

/** Potenza di combattimento reale del PG (Dimensione Effimera), formula
 *  della simulazione approvata.
 *  Danno al round: max(mischia, magia), fireshield +20%.
 *  Tenuta: HP / frazione di danno subito (resistenze fisiche e magiche,
 *  magiche al 40% per i basher WA/BA/PA/RA/MK, 13% per gli altri), dodge del
 *  monaco, sanctuary (CL >= 26) +18%, AC.
 *  Sustain da bonus mana, regen mana, regen HP e spellfail, peso max +12%.
 *  score = (60 * Tenuta / kProcPowerRefTenuta + 40 * Danno / kProcPowerRefDamage)
 *          * (1 + 0.12 * sustain) * 150.
 *  in = valori del PG con l'equip da valutare; resist(bit) = resistenza. */
struct ProcPowerInput {
	ProcGear gear {};
	int str_index = 0;
	int damroll = 0;
	int spellpower = 0;
	double ac = 100.0;
	int max_hit = 1;
	int mana_bonus = 0;
	int mana_regen = 0;
	int hp_regen = 0;
	int spellfail = 0;
};

template<typename Resist>
[[nodiscard]] float procarea_power_score(struct char_data* ch, const ProcPowerInput& in,
										 const Resist& resist) {
	const bool monk = HasClass(ch, CLASS_MONK);
	const struct obj_data* wield = in.gear[WIELD];
	const struct obj_data* hold = in.gear[HOLD];

	const double attacks = procarea_attacks_per_round(ch, in.gear, resist(IMM_HOLD) >= 100);

	const double flat = static_cast<double>(str_app[in.str_index].todam) +
		static_cast<double>(in.damroll);

	double melee = 0.0;
	if(monk && wield == nullptr) {
		melee = attacks * (procarea_monk_dice_avg(ch) + flat);
	}
	else {
		const double dph = (procarea_item_is_weapon(wield) ? procarea_weapon_dice_avg(wield) : 1.0) + flat;
		const double dual = (procarea_item_is_weapon(hold) && !monk) ? 0.85 : 0.0;
		melee = attacks * dph + dual * (procarea_weapon_dice_avg(hold) + flat);
	}

	const double sp = static_cast<double>(in.spellpower);
	const int ncls = HowManyClasses(ch);
	const double off = sp * (ncls == 1 ? 4.5 : (ncls == 2 ? 3.0 : 2.0));
	double spell = 0.0;
	if(HasClass(ch, CLASS_MAGIC_USER) || HasClass(ch, CLASS_SORCERER)) {
		/* Danno magia al round: lag medio MU/SO ~2 round (meteor swarm 24 beats, fireball 36). */
		spell = (4.0 * static_cast<double>(GetMaxLevel(ch)) + off) / 2.0;
	}
	else if(HasClass(ch, CLASS_CLERIC) || HasClass(ch, CLASS_DRUID)) {
		/* Danno magia al round: lag medio CL/DR ~2.5 round (harm/flamestrike 36 beats, sunray 12). */
		spell = (27.0 + off) / 2.5;
	}

	double dmg = std::max(melee, spell);
	const bool fireshield =
		(HasClass(ch, CLASS_MAGIC_USER) && GET_LEVEL(ch, MAGE_LEVEL_IND) >= 40) ||
		(HasClass(ch, CLASS_SORCERER) && GET_LEVEL(ch, SORCERER_LEVEL_IND) >= 40) ||
		(HasClass(ch, CLASS_CLERIC) && GET_LEVEL(ch, CLERIC_LEVEL_IND) >= 45) ||
		(HasClass(ch, CLASS_DRUID) && GET_LEVEL(ch, DRUID_LEVEL_IND) >= 48);
	if(fireshield) {
		dmg *= 1.20;
	}

	const auto taken_one = [](int res) {
		return std::max(0.0, 1.0 - static_cast<double>(res) / 100.0);
	};
	const double ptaken = (taken_one(resist(IMM_BLUNT)) + taken_one(resist(IMM_SLASH)) +
		taken_one(resist(IMM_PIERCE))) / 3.0;
	const double mtaken = (taken_one(resist(IMM_FIRE)) + taken_one(resist(IMM_COLD)) +
		taken_one(resist(IMM_ELEC)) + taken_one(resist(IMM_ENERGY)) +
		taken_one(resist(IMM_ACID))) / 5.0;
	const bool basher = HasClass(ch, CLASS_WARRIOR) || HasClass(ch, CLASS_BARBARIAN) ||
		HasClass(ch, CLASS_PALADIN) || HasClass(ch, CLASS_RANGER) || monk;
	const double share = basher ? 0.40 : 0.13;
	const double taken = std::max(0.05, (1.0 - share) * ptaken + share * mtaken);

	double md = 0.0;
	if(monk && ch->skills != nullptr && ch->skills[SKILL_DODGE].learned > 0) {
		const double dodge = static_cast<double>(ch->skills[SKILL_DODGE].learned);
		md = std::min(1.0, dodge / 101.0) *
			std::min(1.0, dodge * static_cast<double>(GET_LEVEL(ch, MONK_LEVEL_IND)) / 20000.0);
	}
	const double sanc_mult = (HasClass(ch, CLASS_CLERIC) && GET_LEVEL(ch, CLERIC_LEVEL_IND) >= 26) ? 1.18 : 1.0;
	const double ac10 = std::max(-10.0, in.ac / 10.0);
	const double acf = 1.0 - ac10 * 0.015;
	const double hp = static_cast<double>(std::max(1, in.max_hit));
	const double tenuta = (hp / taken) / std::max(0.05, 1.0 - md) * sanc_mult * acf;

	const double mana_bonus = static_cast<double>(in.mana_bonus);
	const double mana_regen = static_cast<double>(in.mana_regen);
	const double hp_regen = static_cast<double>(in.hp_regen);
	const double spellfail = static_cast<double>(in.spellfail);
	const auto frac = [](double v, double d) {
		return std::min(1.0, std::max(0.0, v) / d);
	};
	const double sus = frac(mana_bonus, 1300.0) * 0.4 + frac(mana_regen, 320.0) * 0.3 +
		frac(hp_regen, 260.0) * 0.2 + frac(-spellfail, 300.0) * 0.1;

	const double tp = 60.0 * tenuta / kProcPowerRefTenuta;
	const double dp = 40.0 * dmg / kProcPowerRefDamage;
	const long score = std::lround((tp + dp) * (1.0 + 0.12 * sus) * 150.0);
	return static_cast<float>(std::max(0L, score));
}

/** Potenza dai valori attuali del PG (buff compresi), con lo slot sostituito. */
float ProcAreaPowerIndexWithSlot(struct char_data* ch, int override_slot,
								 struct obj_data* override_obj) {
	if(ch == nullptr) {
		return 0.0f;
	}
	const auto delta = [&](int location) {
		return procarea_eq_apply_delta(ch, location, override_slot, override_obj);
	};

	ProcPowerInput in;
	in.gear = procarea_slot_gear(ch, override_slot, override_obj);

	const int str_delta = delta(APPLY_STR);
	in.str_index = STRENGTH_APPLY_INDEX(ch);
	if(str_delta != 0) {
		const int new_str = static_cast<int>(GET_STR(ch)) + str_delta;
		if(GET_ADD(ch) == 0 || GET_STR(ch) != 18 || new_str != 18) {
			in.str_index = std::clamp(new_str, 0, 25);
		}
	}
	in.damroll = GET_DAMROLL(ch) + delta(APPLY_DAMROLL) + delta(APPLY_HITNDAM);

	const int int_delta = delta(APPLY_INT);
	const int intel = static_cast<int>(GET_INT(ch));
	const int sp_int_delta = std::max(0, intel + int_delta - SPELLPOWER_INT_BASELINE) -
		std::max(0, intel - SPELLPOWER_INT_BASELINE);
	in.spellpower = SpellpowerTotal(ch) + sp_int_delta + delta(APPLY_SPELLPOWER) +
		delta(APPLY_HITNSP);

	in.ac = procarea_gear_ac(ch, in.gear, ch->affected, static_cast<int>(GET_DEX(ch)));
	in.max_hit = GET_MAX_HIT(ch) + delta(APPLY_HIT);
	in.mana_bonus = ch->points.max_mana + ch->edit_pool.edit_mana + delta(APPLY_MANA);
	in.mana_regen = ch->eq_regen.mana + ch->edit_pool.edit_mana_regen + delta(APPLY_MANA_REGEN);
	in.hp_regen = ch->eq_regen.hit + ch->edit_pool.edit_hp_regen + delta(APPLY_HIT_REGEN);
	in.spellfail = ch->specials.spellfail + delta(APPLY_SPELLFAIL);

	return procarea_power_score(ch, in, [&](unsigned bit) {
		return procarea_slot_resistance(ch, bit, override_slot, override_obj);
	});
}

/** Somma di un apply sull'equip da valutare. */
[[nodiscard]] int procarea_gear_apply(const ProcGear& gear, int location) {
	int sum = 0;
	for(const struct obj_data* item : gear) {
		if(item == nullptr) {
			continue;
		}
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			if(item->affected[j].location == location) {
				sum += item->affected[j].modifier;
			}
		}
	}
	return sum;
}

/** Quanto di un apply il PG riceve adesso da equip indossato e spell attive. */
[[nodiscard]] int procarea_current_apply(struct char_data* pc, int location) {
	int sum = procarea_gear_apply(procarea_slot_gear(pc, -1, nullptr), location);
	for(const affected_type* af = pc->affected; af != nullptr; af = af->next) {
		if(af->location == location) {
			sum += af->modifier;
		}
	}
	return sum;
}

/** Forza, intelligenza e destrezza naturali piu' l'equip, con le stesse regole
 *  e gli stessi limiti di affect_modify / affect_total. */
struct ProcGearStats {
	int str_index;
	int intel;
	int dex;
};

[[nodiscard]] ProcGearStats procarea_gear_stats(struct char_data* pc, const ProcGear& gear) {
	int str = static_cast<int>(GET_RSTR(pc));
	int add = static_cast<int>(GET_RADD(pc));
	int intel = static_cast<int>(GET_RINT(pc));
	int dex = static_cast<int>(GET_RDEX(pc));
	const int max_str = MaxStrForRace(pc);
	const int max_int = MaxIntForRace(pc);
	const int max_dex = MaxDexForRace(pc);

	for(const struct obj_data* item : gear) {
		if(item == nullptr) {
			continue;
		}
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			const int mod = item->affected[j].modifier;
			switch(item->affected[j].location) {
			case APPLY_STR:
				str = std::max(0, str + mod);
				if(str > 18 && str > max_str) {
					add += (str - 18) * 10;
				}
				while(add > 100 && str < max_str) {
					str++;
					add -= 100;
				}
				add = std::min(add, 100);
				str = std::min(str, max_str);
				break;
			case APPLY_INT:
				intel = std::min(std::max(0, intel + mod), max_int);
				break;
			case APPLY_DEX:
				dex = std::min(std::max(0, dex + mod), max_dex);
				break;
			default:
				break;
			}
		}
	}

	const bool immortal = IS_IMMORTAL(pc);
	intel = std::max(3, std::min(intel, immortal ? 25 : max_int));
	dex = std::max(3, std::min(dex, immortal ? 25 : max_dex));
	str = std::max(3, str);
	if(GetMaxLevel(pc) >= MAESTRO_DEI_CREATORI) {
		str = std::min(str, 25);
	}
	else if(str > 18) {
		add = std::min(add + (str - 18) * 10, 100);
		str = std::min(str, max_str);
	}

	int str_index = std::clamp(str, 0, 25);
	if(str == 18 && add > 0) {
		str_index = add <= 50 ? 26 : add <= 75 ? 27 : add <= 90 ? 28 : add <= 99 ? 29 : 30;
	}
	return { str_index, intel, dex };
}

/** Potenza del PG reale con i suoi edit e il solo equip indicato: senza spell e
 *  senza l'equip che ha addosso adesso. */
[[nodiscard]] float procarea_bare_power(struct char_data* pc, const ProcGear& gear) {
	const ProcGearStats stats = procarea_gear_stats(pc, gear);
	const auto item = [&](int location) {
		return procarea_gear_apply(gear, location);
	};
	/* Valore attuale meno equip e spell, piu' l'equip da valutare. */
	const auto rebased = [&](int current, int location) {
		return current - procarea_current_apply(pc, location) + item(location);
	};

	ProcPowerInput in;
	in.gear = gear;
	in.str_index = stats.str_index;
	in.damroll = rebased(GET_DAMROLL(pc), APPLY_DAMROLL) - procarea_current_apply(pc, APPLY_HITNDAM) +
		item(APPLY_HITNDAM);
	in.spellpower = static_cast<int>(GET_BASE_SPELLPOWER(pc)) +
		std::max(0, stats.intel - SPELLPOWER_INT_BASELINE) + item(APPLY_SPELLPOWER) +
		item(APPLY_HITNSP);
	in.ac = procarea_gear_ac(pc, gear, nullptr, stats.dex);
	in.max_hit = rebased(GET_MAX_HIT(pc), APPLY_HIT);
	in.mana_bonus = rebased(pc->points.max_mana, APPLY_MANA) + pc->edit_pool.edit_mana;
	/* eq_regen e spellfail vengono solo da eq e spell: si ricostruiscono. */
	in.mana_regen = std::clamp(item(APPLY_MANA_REGEN), 0, 1000) + pc->edit_pool.edit_mana_regen;
	in.hp_regen = std::clamp(item(APPLY_HIT_REGEN), 0, 1000) + pc->edit_pool.edit_hp_regen;
	in.spellfail = 101 + item(APPLY_SPELLFAIL) - pc->edit_spellfail - pc->overedit_spellfail;

	return procarea_power_score(pc, in, [&](unsigned bit) {
		int hi = 100;
		return procarea_base_resistance(pc, bit, gear, nullptr, hi);
	});
}

/** Profondita' massima nella ricerca delle armi dentro borse/contenitori. */
constexpr int kProcAreaWeaponSearchMaxDepth = 8;

/** Vero se l'oggetto e' una delle lame ego speciali, che in equip_char saltano
 *  il controllo ego. */
[[nodiscard]] bool procarea_is_ego_blade(const struct obj_data* obj) {
	if(obj->item_number < 0) {
		return false;
	}
	const genericspecial_func func = obj_index[obj->item_number].func;
	return func == reinterpret_cast<genericspecial_func>(EvilBlade) ||
		   func == reinterpret_cast<genericspecial_func>(NeutralBlade) ||
		   func == reinterpret_cast<genericspecial_func>(GoodBlade);
}

/** Versione silenziosa e deterministica di CheckEgoEquip: ItemEgoClash sottrae
 *  number(0, 2), qui si usa il caso migliore (0), cosi' l'arma conta se il PG
 *  puo' riuscire a impugnarla e l'indice non oscilla tra una chiamata e l'altra. */
[[nodiscard]] bool procarea_ego_may_equip(struct char_data* ch, struct obj_data* obj) {
#if EGO
	if(procarea_is_ego_blade(obj) || GetMaxLevel(ch) >= MAESTRO_DEI_CREATORI) {
		return true;
	}
	int obj_ego = obj->obj_flags.cost;
	if(obj->obj_flags.type_flag == ITEM_KEY ||
			obj->obj_flags.type_flag == ITEM_SCROLL ||
			obj->obj_flags.type_flag == ITEM_POTION ||
			obj->obj_flags.type_flag == ITEM_TREASURE ||
			obj->obj_flags.type_flag == ITEM_MONEY) {
		return true;
	}
	if(obj_ego < MIN_COST_ITEM_EGO && obj_ego >= 0) {
		return true;
	}
	if(obj_ego < 0) {
		obj_ego = 50000;
	}
	obj_ego /= 500;
	if(IS_OBJ_STAT(obj, ITEM_ANTI_GOOD) || IS_OBJ_STAT(obj, ITEM_ANTI_EVIL)) {
		if(IS_NEUTRAL(ch)) {
			obj_ego += obj_ego / 4;
		}
	}
	int p_ego = 10000;
	if(IS_PC(ch)) {
		p_ego = GetMaxLevel(ch) + HowManyClasses(ch);
		if(p_ego > 40) {
			p_ego = 588 + (p_ego - 40) * 2;
		}
		else if(p_ego > 30) {
			p_ego *= p_ego - 29;
		}
		else if(p_ego > 20) {
			p_ego += p_ego - 20;
		}
	}
	int tmp = (p_ego * ((GET_INT(ch) + GET_WIS(ch)) / 2 - 12)) / 10;
	tmp = MAX(0, tmp);
	if(p_ego > 20 && tmp > 0) {
		tmp *= GET_HIT(ch);
		tmp /= GET_MAX_HIT(ch);
	}
	return p_ego + tmp - obj_ego >= 0;
#else
	static_cast<void>(ch);
	static_cast<void>(obj);
	return true;
#endif
}

/** Vero se ch potrebbe impugnare obj nello slot WIELD (wield/wear keyword 12),
 *  con gli stessi vincoli di wear() ed equip_char() ma senza alcun messaggio
 *  e senza modificare PG o oggetto. */
[[nodiscard]] bool procarea_weapon_wieldable(struct char_data* ch, struct obj_data* obj) {
	if(ch == nullptr || obj == nullptr) {
		return false;
	}
	if(GET_ITEM_TYPE(obj) != ITEM_WEAPON || !CAN_WEAR(obj, ITEM_WIELD)) {
		return false;
	}

	/* wear(): per i poly classe e principe si controllano sul PG originale. */
	struct char_data* tch = ch;
	if(IS_POLY(ch) && ch->desc != nullptr && ch->desc->original != nullptr) {
		tch = ch->desc->original;
	}

	if(!clan_symbol_is_obj(obj) && IS_OBJ_STAT2(obj, ITEM2_PERSONAL) &&
			!IS_IMMORTAL(ch) && !pers_on(ch, obj)) {
		return false;
	}
	if(IS_OBJ_STAT2(obj, ITEM2_NO_PRINCE) && IS_PRINCE(tch) && !IS_IMMORTAL(ch)) {
		return false;
	}
	if(IS_OBJ_STAT2(obj, ITEM2_ONLY_PRINCE) && !IS_PRINCE(tch) && !IS_IMMORTAL(ch)) {
		return false;
	}

	if(!IS_IMMORTAL(ch) && IS_PC(ch)) {
		int bit_mask = static_cast<int>(GetItemClassRestrictions(obj));
		if(IS_SET(obj->obj_flags.extra_flags, ITEM_ONLY_CLASS)) {
			if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_MAGE)) {
				bit_mask |= CLASS_SORCERER;
			}
			if(!OnlyClass(tch, bit_mask)) {
				return false;
			}
		}
		else if(IsRestricted(obj, tch->player.iClass)) {
			return false;
		}
	}

	if(anti_barbarian_stuff(obj) && GET_LEVEL(ch, BARBARIAN_LEVEL_IND) != 0 &&
			GetMaxLevel(ch) < IMMORTALE && IS_PC(ch)) {
		return false;
	}
	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_MEN) && GET_SEX(ch) != SEX_FEMALE) {
		return false;
	}
	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_WOMEN) && GET_SEX(ch) != SEX_MALE) {
		return false;
	}
	if(!IsHumanoid(ch)) {
		return false;
	}

	/* Peso: una mano, oppure due mani (sotto 3/2 del peso a una mano). Scudo o
	 * mano secondaria occupati non contano: si possono liberare con remove. */
	const int wield_w = str_app[STRENGTH_APPLY_INDEX(ch)].wield_w;
	if(GET_OBJ_WEIGHT(obj) > wield_w && GET_OBJ_WEIGHT(obj) >= (3 * wield_w) / 2) {
		return false;
	}

	/* equip_char(): allineamento. */
	if(IS_PC(ch) && ItemAlignClash(ch, obj) && GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) {
		return false;
	}
	return procarea_ego_may_equip(ch, obj);
}

/** Scorre una lista di oggetti (e ricorsivamente i contenitori) cercando
 *  l'arma impugnabile che porta ProcAreaPowerIndexWithSlot(ch, WIELD, arma)
 *  al valore piu' alto. */
void procarea_scan_best_weapon(struct char_data* ch, struct obj_data* list, int depth,
							   float& best) {
	if(depth > kProcAreaWeaponSearchMaxDepth) {
		return;
	}
	for(struct obj_data* obj = list; obj != nullptr; obj = obj->next_content) {
		if(procarea_weapon_wieldable(ch, obj)) {
			best = std::max(best, ProcAreaPowerIndexWithSlot(ch, WIELD, obj));
		}
		if(GET_ITEM_TYPE(obj) == ITEM_CONTAINER && obj->contains != nullptr) {
			procarea_scan_best_weapon(ch, obj->contains, depth + 1, best);
		}
	}
}

/** Potenza d'ingresso: come l'equip indossato, ma lo slot WIELD vale l'arma
 *  impugnabile piu' forte tra quella in mano, l'inventario e i contenitori
 *  trasportati o indossati. Un'arma con malus netti non abbassa mai il valore. */
float ProcAreaPowerIndex(struct char_data* ch) {
	float best = ProcAreaPowerIndexWithSlot(ch, -1, nullptr);
	if(ch == nullptr) {
		return best;
	}
	procarea_scan_best_weapon(ch, ch->carrying, 0, best);
	for(int i = 0; i < MAX_WEAR; i++) {
		struct obj_data* worn = ch->equipment[i];
		if(worn != nullptr && worn->contains != nullptr) {
			procarea_scan_best_weapon(ch, worn->contains, 1, best);
		}
	}
	return best;
}

struct ProcGearSnapshot {
	std::array<struct obj_data, MAX_WEAR> items {};
	std::array<bool, MAX_WEAR> used {};
	std::vector<struct obj_data> weapons;
};

/** Copia dei soli dati che la formula di potenza legge. */
[[nodiscard]] struct obj_data procarea_copy_item(const struct obj_data& source) {
	struct obj_data copy {};
	copy.obj_flags = source.obj_flags;
	std::copy(std::begin(source.affected), std::end(source.affected), std::begin(copy.affected));
	return copy;
}

/** Come procarea_scan_best_weapon, ma copia le armi impugnabili. Da poly conta
 *  anche cio' che puo' impugnare il PG reale una volta tornato in forma. */
void procarea_copy_weapons(struct char_data* body, struct char_data* pc, struct obj_data* list,
						   int depth, ProcGearSnapshot& snapshot) {
	if(depth > kProcAreaWeaponSearchMaxDepth) {
		return;
	}
	for(struct obj_data* obj = list; obj != nullptr; obj = obj->next_content) {
		if(procarea_weapon_wieldable(body, obj) ||
				(pc != body && procarea_weapon_wieldable(pc, obj))) {
			snapshot.weapons.push_back(procarea_copy_item(*obj));
		}
		if(GET_ITEM_TYPE(obj) == ITEM_CONTAINER && obj->contains != nullptr) {
			procarea_copy_weapons(body, pc, obj->contains, depth + 1, snapshot);
		}
	}
}

std::shared_ptr<const ProcGearSnapshot> ProcAreaSnapshotGear(struct char_data* body,
															 struct char_data* pc) {
	auto snapshot = std::make_shared<ProcGearSnapshot>();
	if(body == nullptr || pc == nullptr) {
		return snapshot;
	}
	for(int i = 0; i < MAX_WEAR; i++) {
		struct obj_data* worn = body->equipment[i];
		if(worn == nullptr) {
			continue;
		}
		snapshot->items[i] = procarea_copy_item(*worn);
		snapshot->used[i] = true;
		if(worn->contains != nullptr) {
			procarea_copy_weapons(body, pc, worn->contains, 1, *snapshot);
		}
	}
	procarea_copy_weapons(body, pc, body->carrying, 0, *snapshot);
	return snapshot;
}

float ProcAreaSnapshotPower(struct char_data* pc, const ProcGearSnapshot& snapshot) {
	if(pc == nullptr) {
		return 0.0f;
	}
	ProcGear gear {};
	for(int i = 0; i < MAX_WEAR; i++) {
		if(snapshot.used[i]) {
			gear[i] = &snapshot.items[i];
		}
	}
	float best = procarea_bare_power(pc, gear);
	for(const struct obj_data& weapon : snapshot.weapons) {
		ProcGear with_weapon = gear;
		with_weapon[WIELD] = &weapon;
		best = std::max(best, procarea_bare_power(pc, with_weapon));
	}
	return best;
}

float ProcAreaWornPower(struct char_data* pc, struct char_data* body, int override_slot,
						struct obj_data* override_obj) {
	if(pc == nullptr || body == nullptr) {
		return 0.0f;
	}
	return procarea_bare_power(pc, procarea_slot_gear(body, override_slot, override_obj));
}

ACTION_FUNC(do_setalign) {
	long oldalign;
	long gold;
	gold=MAX(0,(GetMaxLevel(ch)-1) * 20000 * HowManyClasses(ch));
	if(GET_EXP(ch)< gold) {
		send_to_char("Non hai abbastanza esperienza per cambiare align\n\r",ch);
		send_to_char("Gli allineamenti possibili sono solo Evil, Neutral e Good\n\r",ch);
	}
	else {
		oldalign=GET_ALIGNMENT(ch);
		int requested = 0;
		bool ok = true;
		if(!strcasecmp(arg,"evil")) {
			requested = -1000;
		}
		else if(!strcasecmp(arg,"neutral")) {
			requested = 0;
		}
		else if(!strcasecmp(arg,"good")) {
			requested = 1000;
		}
		else {
			send_to_char("Gli allineamenti possibili sono solo Evil, Neutral e Good\n\r",ch);
			ok = false;
		}
		if(ok) {
			if(!alignment_allowed_for_class(ch, requested)) {
				send_to_char("La tua classe non ti permette quell'allineamento.\n\r", ch);
			}
			else if(oldalign != set_alignment(ch, requested, false)) {
				GET_EXP(ch)-=gold;
			}
		}
	}
	return;
}


} // namespace Alarmud
