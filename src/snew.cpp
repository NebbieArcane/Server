/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*$Id: snew.c,v 1.3 2002/03/23 16:43:20 Thunder Exp $
*/
/***************************  System  include ************************************/
#include <algorithm>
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

struct ProcPowerWeights {
	float hitndam;
	float damroll;
	float spellpower;
	float hitroll;
	float hit;
	float mana;
	float ac;
	float save_all;
	float save_single;
	float spellfail;
	float mana_regen;
	float hit_regen;
	float move_regen;
	float stat;
};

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

[[nodiscard]] ProcPowerWeights procarea_power_weights(ProcPowerProfile profile) {
	switch(profile) {
	case ProcPowerProfile::Fighter:
		return { 22.0f, 18.0f, 14.0f, 8.0f, 5.0f, 2.0f, 6.0f, 8.0f, 3.0f, 0.0f,
				 6.0f, 6.5f, 2.0f, 3.0f };
	case ProcPowerProfile::Caster:
		return { 18.0f, 14.0f, 18.0f, 8.0f, 4.0f, 4.0f, 6.0f, 8.0f, 3.0f, 6.0f,
				 8.0f, 6.0f, 2.0f, 3.0f };
	case ProcPowerProfile::Hybrid:
		return { 20.0f, 16.0f, 16.0f, 8.0f, 4.5f, 3.0f, 6.0f, 8.0f, 3.0f, 5.0f,
				 7.0f, 6.5f, 2.0f, 3.0f };
	}
	return { 20.0f, 16.0f, 16.0f, 8.0f, 4.5f, 3.0f, 6.0f, 8.0f, 3.0f, 5.0f,
			 7.0f, 6.5f, 2.0f, 3.0f };
}

[[nodiscard]] float procarea_power_contrib(int location, int mod, const ProcPowerWeights& w,
										   bool caster_n) {
	switch(location) {
	case APPLY_NONE:
	case APPLY_CHAR_WEIGHT:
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
	case APPLY_GOLD:
	case APPLY_EXP:
	case APPLY_SEX:
	case APPLY_LEVEL:
	case APPLY_AGE:
	case APPLY_SUSC:
	case APPLY_SPELL:
	case APPLY_EAT_SPELL:
	case APPLY_FIND_TRAPS:
	case APPLY_BACKSTAB:
	case APPLY_PICK:
	case APPLY_STEAL:
	case APPLY_KICK:
	case APPLY_BASH:
	case APPLY_SNEAK:
	case APPLY_HIDE:
	case APPLY_TRACK:
	case APPLY_ATTACKS:
	case APPLY_HASTE:
	case APPLY_SLOW:
	case APPLY_SKIP:
		return 0.0f;
	case APPLY_STR:
	case APPLY_CON:
	case APPLY_DEX:
	case APPLY_INT:
	case APPLY_WIS:
	case APPLY_CHR:
		return static_cast<float>(mod) * w.stat;
	case APPLY_MANA:
		return static_cast<float>(mod) * w.mana;
	case APPLY_HIT:
		return static_cast<float>(mod) * w.hit;
	case APPLY_MOVE:
		return static_cast<float>(mod);
	case APPLY_AC:
		return std::abs(mod) * w.ac;
	case APPLY_HITROLL:
		return static_cast<float>(mod) * w.hitroll;
	case APPLY_DAMROLL:
		return static_cast<float>(mod) * w.damroll;
	case APPLY_SPELLPOWER:
		return static_cast<float>(mod) * w.spellpower;
	case APPLY_HITNSP:
	case APPLY_HITNDAM:
		return static_cast<float>(mod) * w.hitndam;
	case APPLY_SAVING_PARA:
	case APPLY_SAVING_ROD:
	case APPLY_SAVING_PETRI:
	case APPLY_SAVING_BREATH:
	case APPLY_SAVING_SPELL:
		return std::abs(mod) * w.save_single;
	case APPLY_SAVE_ALL:
		return std::abs(mod) * w.save_all;
	case APPLY_IMMUNE:
		return 12.0f;
	case APPLY_M_IMMUNE:
		return 20.0f;
	case APPLY_WEAPON_SPELL:
		return 20.0f;
	case APPLY_RACE_SLAYER:
	case APPLY_ALIGN_SLAYER:
		return 35.0f;
	case APPLY_SPELLFAIL:
		if(!caster_n || w.spellfail <= 0.0f) {
			return 0.0f;
		}
		return std::abs(mod) * w.spellfail;
	case APPLY_MANA_REGEN:
		return static_cast<float>(mod) * w.mana_regen;
	case APPLY_HIT_REGEN:
		return static_cast<float>(mod) * w.hit_regen;
	case APPLY_MOVE_REGEN:
		return static_cast<float>(mod) * w.move_regen;
	default:
		return 0.0f;
	}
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

float ProcAreaPowerIndexWithSlot(struct char_data* ch, int override_slot,
								 struct obj_data* override_obj) {
	if(ch == nullptr) {
		return 0.0f;
	}

	const ProcPowerProfile profile = procarea_power_profile(ch);
	const ProcPowerWeights weights = procarea_power_weights(profile);
	const bool caster_n = IS_CASTER_N(ch);

	float combat = 0.0f;
	float defense = 0.0f;
	float sustain = 0.0f;
	float immune_raw = 0.0f;
	float weapon_avg_dmg = 0.0f;

	for(int i = 0; i < MAX_WEAR; i++) {
		struct obj_data* item = (i == override_slot) ? override_obj : ch->equipment[i];
		if(item == nullptr) {
			continue;
		}
		if((i == WIELD || i == HOLD) && item->obj_flags.type_flag == ITEM_WEAPON) {
			const int num_dice = item->obj_flags.value[1];
			const int die_size = item->obj_flags.value[2];
			if(num_dice > 0 && die_size > 0) {
				weapon_avg_dmg += static_cast<float>(num_dice) *
								  static_cast<float>(die_size + 1) * 0.5f;
			}
		}
		for(int j = 0; j < MAX_OBJ_AFFECT; j++) {
			const int location = item->affected[j].location;
			const int mod = item->affected[j].modifier;
			if(location == APPLY_NONE && mod == 0) {
				continue;
			}

			const float value = procarea_power_contrib(location, mod, weights, caster_n);
			switch(location) {
			case APPLY_DAMROLL:
			case APPLY_HITROLL:
			case APPLY_HITNDAM:
			case APPLY_HITNSP:
			case APPLY_SPELLPOWER:
			case APPLY_HIT:
			case APPLY_STR:
			case APPLY_CON:
			case APPLY_DEX:
			case APPLY_INT:
			case APPLY_WIS:
			case APPLY_CHR:
				combat += value;
				break;
			case APPLY_AC:
			case APPLY_SAVE_ALL:
			case APPLY_SAVING_PARA:
			case APPLY_SAVING_ROD:
			case APPLY_SAVING_PETRI:
			case APPLY_SAVING_BREATH:
			case APPLY_SAVING_SPELL:
			case APPLY_RACE_SLAYER:
			case APPLY_ALIGN_SLAYER:
			case APPLY_WEAPON_SPELL:
				defense += value;
				break;
			case APPLY_IMMUNE:
			case APPLY_M_IMMUNE:
				immune_raw += value;
				break;
			case APPLY_MANA:
			case APPLY_MOVE:
			case APPLY_SPELLFAIL:
			case APPLY_MANA_REGEN:
			case APPLY_HIT_REGEN:
			case APPLY_MOVE_REGEN:
				sustain += value;
				break;
			default:
				break;
			}
		}
	}

	defense += std::min(static_cast<float>(PROCAREA_POWER_IMMUNE_CAP), immune_raw);
	const float base_index = combat + defense + sustain;
	/* Danno medio dei dadi arma: peso dimezzato sulle fasce basse, pieno sulle top (rampa continua). */
	constexpr float kWeaponDiceLowIdx = 2500.0f;
	constexpr float kWeaponDiceHighIdx = 7000.0f;
	float weapon_dice_factor = 0.5f;
	if(base_index >= kWeaponDiceHighIdx) {
		weapon_dice_factor = 1.0f;
	}
	else if(base_index > kWeaponDiceLowIdx) {
		weapon_dice_factor =
			0.5f + 0.5f * ((base_index - kWeaponDiceLowIdx) /
						   (kWeaponDiceHighIdx - kWeaponDiceLowIdx));
	}
	const float equip_index = base_index + weapon_avg_dmg * weights.damroll * weapon_dice_factor;
	return equip_index * procarea_racial_factor(ch);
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
