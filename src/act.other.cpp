/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*AlarMUD*/
/* $Id: act.other.c,v 1.5 2002/03/11 11:33:34 Thunder Exp $
 *
 */
/***************************  System  include ************************************/
#include <algorithm>
#include <iterator>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include <boost/algorithm/string.hpp>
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
#include "act.other.hpp"
#include "act.comm.hpp"
#include "act.info.hpp"
#include "act.move.hpp"
#include "act.obj.hpp"
#include "act.off.hpp"
#include "act.other.hpp"
#include "act.wizard.hpp"
#include "ansi_parser.hpp"
#include "clan_symbol.hpp"
#include "character_item_loss.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "inventory_overflow.hpp"
#include "edit_pool.hpp"
#include "fight.hpp"
#include "fight.hpp"
#include "combat_view.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "mail.hpp"
#include "maximums.hpp"
#include "mob.editor.hpp"
#include "modify.hpp"
#include "multiclass.hpp"
#include "nilmys.hpp"
#include "opinion.hpp"
#include "reception.hpp"
#include "procarea_fatigue.hpp"
#include "regen.hpp"
#include "toon_migration.hpp"
#include "snew.hpp"
#include "snew.hpp"
#include "spec_procs.hpp"
#include "spell_parser.hpp"
#include "magicutils.hpp"
#include "utility.hpp"
namespace Alarmud {

struct char_data* find_poly_original_pc(struct char_data* mob) {
	if(!IS_POLY(mob)) {
		return nullptr;
	}
	if(mob->desc && mob->desc->original) {
		return mob->desc->original;
	}
	/* Descriptor ancora sul poly anche se mob->desc e' gia' stato azzerato. */
	for(struct descriptor_data* d = descriptor_list; d; d = d->next) {
		if(d->character == mob && d->original != nullptr) {
			return d->original;
		}
	}
	/* Il nome e' unico: un PC non-poly con lo stesso nome e' l'originale.
	 * Parcheggiato in room 3 (poly), NOWHERE, o in room 1 se l'idle l'ha gia'
	 * mandato nel nulla mentre il poly esisteva ancora. */
	for(struct char_data* k = character_list; k; k = k->next) {
		if(!IS_PC(k) || IS_POLY(k) || k == mob || !GET_NAME(k) || !GET_NAME(mob)) {
			continue;
		}
		if(str_cmp(GET_NAME(k), GET_NAME(mob)) != 0) {
			continue;
		}
		if(k->in_room == 3 || k->in_room == 1 || k->in_room == NOWHERE) {
			return k;
		}
		/* Stesso nome ma in una stanza "viva": stato incoerente, non lo agganciamo. */
		mudlog(LOG_SYSERR,
			   "find_poly_original_pc: %s has a same-name PC in room %d (not limbo), not used",
			   GET_NAME(mob), static_cast<int>(k->in_room));
	}
	return nullptr;
}

/** Poly senza originale con descriptor ancora attaccato: lo manda al menu e
 *  scollega il mob, cosi' l'extract successivo non lascia d->character pendente. */
static void orphan_poly_detach_descriptors(struct char_data* mob) {
	for(struct descriptor_data* d = descriptor_list; d; d = d->next) {
		if(d->character != mob) {
			continue;
		}
		d->character = nullptr;
		d->original = nullptr;
		SET_STATE(d, CON_SLCT);
		d->idle_since = time(nullptr);
		SEND_TO_Q(MENU, d);
		mudlog(LOG_SYSERR, "orphan poly %s: descriptor sent to menu (no original)",
			   GET_NAME_DESC(mob));
	}
	mob->desc = nullptr;
}

/*
 * Poly -> PG vero senza passare dal descriptor (linkdead / idle / forcerent / morte).
 * Se non trova l'originale NON estrae il mob: lo stacca dai descriptor e lo
 * restituisce com'e' (IS_POLY ancora vero); il chiamante decide (die lo lascia
 * morire come mob, idle/forcerent lo estraggono).
 */
struct char_data* linkdead_unpoly(struct char_data* mob, bool extract_mob) {
	if(!IS_POLY(mob)) {
		return mob;
	}

	struct char_data* per = find_poly_original_pc(mob);
	if(!per) {
		mudlog(LOG_SYSERR, "linkdead_unpoly: no original for %s", GET_NAME(mob));
		orphan_poly_detach_descriptors(mob);
		return mob;
	}

	/* Combattimento: come unpoly_before_death, i nemici passano sul PG vero. */
	struct char_data* const was_fighting = mob->specials.fighting;
	std::vector<struct char_data*> fighters;
	for(struct char_data* f = combat_list; f; f = f->next_fighting) {
		if(f->specials.fighting == mob && f != per) {
			fighters.push_back(f);
		}
	}

	const sh_int room = (mob->in_room != NOWHERE) ? mob->in_room : per->in_room;
	if(per->in_room != NOWHERE) {
		char_from_room(per);
	}
	if(room != NOWHERE) {
		char_to_room(per, room);
	}

	SwitchStuff(mob, per);
	SyncInnateAffects(per);
	/* SwitchStuff scarica l'eq in inventario: ri-indossa il simbolo. */
	clan_symbol_enforce_single(per);
	per->specials.timer = mob->specials.timer;

	StopAllFightingWith(mob);
	purge_char_from_combat(mob);
	remap_hostility_from_to(mob, per);
	retarget_combat_to(per, was_fighting, fighters);

	/* Descriptor sul PG vero PRIMA di extract_char(mob): altrimenti
	 * d->character / body_save_carrier restano sul char_data liberato. */
	for(struct descriptor_data* d = descriptor_list; d; d = d->next) {
		if(d->character != mob) {
			continue;
		}
		d->character = per;
		if(d->original == per) {
			d->original = nullptr;
		}
		if(per->desc == nullptr) {
			per->desc = d;
		}
	}
	mob->desc = nullptr;

	if(extract_mob) {
		extract_char(mob);
	}
	return per;
}

/** Tutti gli oggetti in un albero contains (per audit item-loss). */
static void forcerent_collect_tree(struct obj_data* obj, std::vector<struct obj_data*>& out) {
	for(; obj; obj = obj->next_content) {
		out.push_back(obj);
		if(obj->contains) {
			forcerent_collect_tree(obj->contains, out);
		}
	}
}

/** No-rent da staccare dal PG (cost_per_day < 0). Non scende nei contains
 *  del no-rent: il contenitore va a terra intero. */
static void forcerent_collect_norent_drops(struct obj_data* obj,
										  std::vector<struct obj_data*>& out) {
	for(; obj; obj = obj->next_content) {
		if(obj->obj_flags.cost_per_day < 0) {
			out.push_back(obj);
			continue;
		}
		if(obj->contains) {
			forcerent_collect_norent_drops(obj->contains, out);
		}
	}
}

/** Prima del recep_offer: i no-rent fanno fallire tutta l'offerta e wipeavano EQ.
 *  Qui li togliamo, li logghiamo (contenitore + contenuto) e li lasciamo in room 4. */
static void forcerent_drop_norent_to_room4(struct char_data* ch) {
	std::vector<struct obj_data*> drops;
	forcerent_collect_norent_drops(ch->carrying, drops);
	for(int i = 0; i < MAX_WEAR; ++i) {
		struct obj_data* worn = ch->equipment[i];
		if(!worn) {
			continue;
		}
		if(worn->obj_flags.cost_per_day < 0) {
			drops.push_back(worn);
		}
		else if(worn->contains) {
			forcerent_collect_norent_drops(worn->contains, drops);
		}
	}
	if(drops.empty()) {
		return;
	}

	std::vector<struct obj_data*> audited;
	for(struct obj_data* obj : drops) {
		audited.push_back(obj);
		if(obj && obj->contains) {
			forcerent_collect_tree(obj->contains, audited);
		}
	}
	character_item_loss_log_list(ch, audited, kItemLossForcerentNorent, "room 4");
	mudlog(LOG_PLAYERS,
		   "forcerent: dropping %zu no-rent item(s) (%zu audited) to room 4 for %s",
		   drops.size(), audited.size(), GET_NAME(ch));

	for(struct obj_data* obj : drops) {
		if(!obj) {
			continue;
		}
		if(obj->equipped_by) {
			obj = unequip_char(ch, obj->eq_pos);
		}
		else if(obj->in_obj) {
			obj_from_obj(obj);
		}
		else if(obj->carried_by) {
			obj_from_char(obj);
		}
		obj_to_room(obj, ch->in_room);
	}
}

void forcerent_extract_player(struct char_data* victim) {
	struct obj_cost cost {};
	struct char_data* target = linkdead_unpoly(victim, true);

	if(IS_POLY(target)) {
		/* Originale non trovato: niente body da salvare (e nessuna xp inventata).
		 * Il poly e' gia' scollegato dai descriptor: lo togliamo dal mondo. */
		mudlog(LOG_SYSERR, "forcerent_extract_player: orphan poly %s extracted without save",
			   GET_NAME_DESC(target));
		extract_char(target);
		return;
	}
	if(!IS_PC(target)) {
		return;
	}

	if(target->in_room != NOWHERE) {
		char_from_room(target);
	}
	char_to_room(target, 4);

	mudlog(LOG_CHECK, "forcerent_extract_player: %s", GET_NAME(target));

	if(target->desc) {
		close_socket(target->desc);
	}
	target->desc = 0;

	forcerent_drop_norent_to_room4(target);

	/* Eccesso in overflow DB; pezzi staccati solo durante save, poi extract
	 * (sessione mondo finita → listino mob al prossimo login). */
	InventoryOverflowHold ov_hold;
	const bool ov_ok = inventory_overflow_begin_persist(target, ov_hold);

	if(recep_offer(target, nullptr, &cost, 1)) {
		cost.total_cost = 100;
		save_forcerent_player(target, &cost);
	}
	else {
		mudlog(LOG_PLAYERS,
			   "%s had a failed recep_offer, they are losing EQ!",
			   GET_NAME(target));
		save_ghost_forcerent(target);
	}
	if(ov_ok) {
		inventory_overflow_finish_persist(ov_hold, false);
	}
	extract_char(target);
}

ACTION_FUNC(do_gain) {

}

ACTION_FUNC(do_guard) {
	if(!IS_NPC(ch) || IS_SET(ch->specials.act, ACT_POLYSELF)) {
		send_to_char("Sorry. you can't just put your brain on autopilot!\n\r",ch);
		return;
	}

	for(; isspace(*arg); arg++);

	if(!*arg) {
		if(IS_SET(ch->specials.act, ACT_GUARDIAN)) {
			act("$n relaxes.", FALSE, ch, 0, 0, TO_ROOM);
			send_to_char("You relax.\n\r",ch);
			REMOVE_BIT(ch->specials.act, ACT_GUARDIAN);
		}
		else {
			SET_BIT(ch->specials.act, ACT_GUARDIAN);
			act("$n alertly watches you.", FALSE, ch, 0, ch->master, TO_VICT);
			act("$n alertly watches $N.", FALSE, ch, 0, ch->master, TO_NOTVICT);
			send_to_char("You snap to attention\n\r", ch);
		}
	}
	else {
		if(!str_cmp(arg,"on")) {
			if(!IS_SET(ch->specials.act, ACT_GUARDIAN)) {
				SET_BIT(ch->specials.act, ACT_GUARDIAN);
				act("$n alertly watches you.", FALSE, ch, 0, ch->master, TO_VICT);
				act("$n alertly watches $N.", FALSE, ch, 0, ch->master, TO_NOTVICT);
				send_to_char("You snap to attention\n\r", ch);
			}
		}
		else if(!str_cmp(arg,"off")) {
			if(IS_SET(ch->specials.act, ACT_GUARDIAN)) {
				act("$n relaxes.", FALSE, ch, 0, 0, TO_ROOM);
				send_to_char("You relax.\n\r",ch);
				REMOVE_BIT(ch->specials.act, ACT_GUARDIAN);
			}
		}
	}

	return;
}


ACTION_FUNC(do_junk) {
	char tmp[100], buf[100], newarg[100];
	struct obj_data* tmp_object;
	int num, p, count, value = 0, value2 = 0;

	/*
	 *   get object name & verify
	 */

	only_argument(arg, tmp);
	if(*tmp) {
		if(getall(tmp,newarg) != 0) {
			num = -1;
			strcpy(tmp,newarg);
		}
		else if((p = getabunch(tmp,newarg)) != 0) {
			num = p;
			strcpy(tmp,newarg);
		}
		else {
			num = 1;
		}
	}
	else {
		send_to_char("Cosa vuoi gettare via?\n\r",ch);
		return;
	}
	count = 0;
	while(num != 0) {
		tmp_object = get_obj_in_list_vis(ch, tmp, ch->carrying);
		if(tmp_object)
        {
            if((IS_OBJ_STAT2(tmp_object,ITEM2_EDIT) || IS_OBJ_STAT2(tmp_object,ITEM2_PERSONAL)) && !IS_DIO(ch))
            {
                act("Non puoi gettare via $p, c'e' inciso il nome di qualcuno!",FALSE, ch, tmp_object, 0, TO_CHAR);
                return ;
            }

			if(IS_OBJ_STAT(tmp_object,ITEM_NODROP)  && !IS_IMMORTAL(ch)) {
				send_to_char
				("Non puoi farlo, una $c0009maledizione$c0007 te lo impedisce!\n\r", ch);
				return;
			}
#if EGO
			/* if it is a limited items check if the PC EGO is strong enough
			   Gaia 2001 */
			if(IS_RARE(tmp_object) && !EgoSave(ch)) {
				act("Gettare via $p??? Non ci pensare nemmeno!",FALSE, ch, tmp_object, 0, TO_CHAR);
				return ;
			}
#endif
			value+=(MIN(1000,MAX(tmp_object->obj_flags.cost/4,1)));
			value2+=(tmp_object->obj_flags.cost>=(LIM_ITEM_COST_MIN+10000)?
					 tmp_object->obj_flags.cost:0);
			character_item_loss_log(ch, tmp_object, kItemLossJunk);
			obj_from_char(tmp_object);
			extract_obj(tmp_object);
			if(num > 0) {
				num--;
			}
			count++;
		}
		else {
			num = 0;
		}
	}
	if(count > 1) {
		sprintf(buf, "Butti tra i rifiuti %s (%d).\n\r", arg, count);
		act(buf, 1, ch, 0, 0, TO_CHAR);
		sprintf(buf, "$n butta nei rifiuti %s (%d).\n\r", arg, count);
		act(buf, 1, ch, 0, 0, TO_ROOM);
	}
	else if(count == 1) {
		sprintf(buf, "Butti tra i rifiuti %s.\n\r", arg);
		act(buf, 1, ch, 0, 0, TO_CHAR);
		sprintf(buf, "$n butta nei rifiuti %s.\n\r", arg);
		act(buf, 1, ch, 0, 0, TO_ROOM);
	}
	else {
		send_to_char("Non hai niente del genere!\n\r", ch);
	}

	value /= 2;

	if(value) {
		act("Sei stat$b ricompensat$b.",
			FALSE, ch, 0, 0, TO_CHAR);

		if(GetMaxLevel(ch) < 3) {
			gain_exp(ch, MIN(100,value));
		}
		else {
			GET_GOLD(ch) += value;
		}
	}
	if(value2) {
		act("Rinunciare ai beni terreni ti fa progredire nel tuo cammino.",
			FALSE, ch, 0, 0, TO_CHAR);
		gain_exp(ch, (value2*number(10,30))/10);

		p = count;
	// Junk Achievement
		while(count > 0)
		{
			if(IS_POLY(ch))
			{
				ch->desc->original->specials.achievements[OTHER_ACHIE][ACHIE_JUNK] += 1;
				if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
				{
					SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
				}
			}
			else
			{
				ch->specials.achievements[OTHER_ACHIE][ACHIE_JUNK] += 1;
				if(!IS_SET(ch->specials.act,PLR_ACHIE))
				{
					SET_BIT(ch->specials.act, PLR_ACHIE);
				}
			}
			CheckAchie(ch, ACHIE_JUNK, OTHER_ACHIE, p);

			count--;
		}
		if(p > 1)
		{
			CheckAchie(ch, ACHIE_JUNK, OTHER_ACHIE, -1);
		}
	}
	return;
}

ACTION_FUNC(do_destroy)
{
    char tmp[100], buf[200];
    struct obj_data* tmp_object;
    int value=0,value2=0;

    if(!IS_PC(ch))
    {
        send_to_char("Non puoi farlo, sei solo un mob!\n\r",ch);
        return;
    }

    one_argument(arg, tmp);

    if(*tmp)
    {
        tmp_object = get_obj_in_list_vis(ch, tmp, ch->carrying);

        if(tmp_object)
        {
            int val = 0;
            bool check = TRUE;

            if(ch->lastpkill)
            {
                val = 1;
                if(obj_owned_by(tmp_object, ch->lastpkill))
                {
                    val = 2;
                }
            }
            if(pers_on(ch, tmp_object))
            {
                val = 3;
            }

            if((!IS_OBJ_STAT2(tmp_object,ITEM2_EDIT) && !IS_OBJ_STAT2(tmp_object, ITEM2_PERSONAL)) && !IS_DIO(ch))
            {
                act("Non puoi distruggere $p! Prova a buttarlo via!",FALSE, ch, tmp_object, 0, TO_CHAR);
                return;
            }

            if(val == 0)
            {
                sprintf(buf, "Non puoi distruggere $p! Non e' di tua proprieta'!");
                check = FALSE;
            }
            if(val == 1)
            {
                sprintf(buf, "Non puoi distruggere $p! Non hai ucciso il suo proprietario!");
                check = FALSE;
            }
            if(val == 2 && !IS_AFFECTED2(ch,AFF2_PKILLER))
            {
                sprintf(buf, "Non puoi distruggere $p! E' passato troppo tempo da quando hai ucciso %s!",ch->lastpkill);
                check = FALSE;
            }

            if(!IS_DIO(ch) && !check)
            {
                act(buf,FALSE, ch, tmp_object, 0, TO_CHAR);
                return;
            }

            if(IS_OBJ_STAT(tmp_object,ITEM_NODROP) && !IS_IMMORTAL(ch))
            {
                send_to_char("Non puoi farlo, una $c0009maledizione$c0007 te lo impedisce!\n\r", ch);
                return;
            }
#if EGO
            if(IS_RARE(tmp_object) && !EgoSave(ch))
            {
                act("Vuoi distruggere $p??? Non ci pensare nemmeno!",FALSE, ch, tmp_object, 0, TO_CHAR);
                return;
            }
#endif
            value+=(MIN(100000,MAX(tmp_object->obj_flags.cost/4,1)));
            value2+=(tmp_object->obj_flags.cost>=LIM_ITEM_COST_MIN ? tmp_object->obj_flags.cost : 0);
            mudlog(LOG_PLAYERS,"%s destroy %s [owner was %s]",GET_NAME(ch), tmp_object->short_description, (ch->lastpkill ? ch->lastpkill : "no one"));
            character_item_loss_log(ch, tmp_object, kItemLossDestroy);
            obj_from_char(tmp_object);
            extract_obj(tmp_object);
        }

        if(value > 0)
        {
            sprintf(buf, "Distruggi %s.\n\r", arg);
            act(buf, 1, ch, 0, 0, TO_CHAR);
            sprintf(buf, "$n distrugge %s.\n\r", arg);
            act(buf, 1, ch, 0, 0, TO_ROOM);
        }
        else
        {
            send_to_char("Cosa vuoi distruggere?\n\r",ch);
            return;
        }
    }
    else
    {
        send_to_char("Cosa vuoi distruggere?\n\r",ch);
        return;
    }

    value /= 2;

    if(value)
    {
        act("Sei stat$b ricompensat$b.", FALSE, ch, 0, 0, TO_CHAR);

        if(GetMaxLevel(ch) < 3)
        {
            gain_exp(ch, MIN(100,value));
        }
        else
        {
            GET_GOLD(ch) += value;
        }
    }
    if(value2)
    {
        act("Distruggere l'equipaggiamento dei tuoi avversari ti fa progredire nel tuo cammino!", FALSE, ch, 0, 0, TO_CHAR);
        gain_exp(ch, (value2*number(10,30))/10);
    }
    return;
}

ACTION_FUNC(do_qui) {
	send_to_char("You have to write quit - no less, to quit!\n\r",ch);
	return;
}

ACTION_FUNC(do_set_prompt) {
	static struct def_prompt {
		int n;
		const char* pr;
	} prompts[] = {
		{1, "Nebbie Arcane>> "},
		{2, "H%h V%v>> "},
		{3, "H%h M%m V%v>> "},
		{4, "H%h/%H V%v/%V>> "},
		{5, "H%h/%H M%m/%M V%v/%V>> "},
		{6, "H%h V%v C%C>> "},
		{7, "H%h M%m V%v C%C>> "},
		{8, "H%h V%v C%C %S>> "},
		{9, "%N H%h M%m V%v X%x %S %c/%C>> "},
		{40,"R%R>> "},
		{41,"R%R [%iS/%iN/%iI]>> "},
		{0,NULL}
	};
	char buf[512];
	int i,n;


	if(IS_NPC(ch)) {
		if(IS_SET(ch->specials.act, ACT_POLYSELF)) {
			send_to_char("Puoi farlo solo nella tua forma originale.\n\r", ch);
		}
		return;
	}


	for(; isspace(*arg); arg++);

	if(*arg) {
		if((n=atoi(arg))!=0) {
			if(n>39 && !IS_IMMORTAL(ch)) {
				send_to_char("Eh?\r\n",ch);
				return;
			}
			for(i=0; prompts[i].pr; i++) {

				if(prompts[i].n==n) {
					if(ch->specials.prompt) {
						free(ch->specials.prompt);
					}
					ch->specials.prompt = strdup(prompts[i].pr);
					return;
				}
			}

			send_to_char("Invalid prompt number\n\r",ch);
		}
		else {
			if(ch->specials.prompt) {
				free(ch->specials.prompt);
			}
			ch->specials.prompt = strdup(arg);
		}
	}
	else {
		sprintf(buf,"Your current prompt is : %s\n\r",ch->specials.prompt);
		send_to_char(buf,ch);
	}

}



ACTION_FUNC(do_title) {
	char buf[512];


	if(IS_NPC(ch) || !ch->desc) {
		return;
	}
	string argument(arg);
	boost::trim_left(argument);
	if(argument.length()>80) {
		send_to_char("Line too long, truncated\n", ch);
		free(ch->player.title);
	}
	if (argument.length()<5) {
		send_to_char("Line too short, title not changed\n", ch);
	}
	else {
		ch->player.title = strdup(argument.substr(0,80).c_str());
		toonPtr pg=Sql::getOne<toon>(toonQuery::name==string(GET_NAME(ch)));
		pg->title=argument.substr(0,80);
		Sql::update(*pg);
	}
	sprintf(buf, "Il tuo titolo adesso e' : <%s>\n\r", ch->player.title);
	send_to_char(buf, ch);


}

ACTION_FUNC(do_quit) {

	if(!ch->desc || IS_AFFECTED(ch, AFF_CHARM)) {
		return;
	}

	if(IS_POLY(ch)) {
		send_to_char(
			"Se vuoi abbandonare il gioco, fallo nella tua forma originale!\n\r", ch);
		return;
	}

	if(IS_NPC(ch)) {
		return;
	}

	if(GET_POS(ch) == POSITION_FIGHTING) {
		send_to_char("No way! You are fighting.\n\r", ch);
		return;
	}

	procarea_flush_deferred_for(ch);
	flush_inventory_save(ch);

	if(GET_POS(ch) < POSITION_STUNNED) {
		send_to_char("You die before your time!\n\r", ch);
		mudlog(LOG_PLAYERS, "%s dies via quit.", GET_NAME(ch));
		die(ch, 0, NULL);
		return;
	}

	act("Goodbye, friend.. Come back soon!", FALSE, ch, 0, 0, TO_CHAR);
	act("$n has left the game.", TRUE, ch,0,0,TO_ROOM);
	if(GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
		/* Immortale 58+: conserva equip in pensione (file o MySQL), niente drop a terra */
		struct obj_cost cost {};
		cost.total_cost = 0;
		cost.no_carried = 0;
		save_obj(ch, &cost, 1);
		write_char_extra(ch);
	}
	else {
		zero_rent(ch);
	}
	extract_char(ch); /* Char is saved in extract char */
}



namespace {

bool save_pc_valid(struct char_data* ch) {
	if(ch == nullptr) {
		return false;
	}
	if(ch->nMagicNumber != CHAR_VALID_MAGIC) {
		return false;
	}
	if(IS_NPC(ch) && !IS_SET(ch->specials.act, ACT_POLYSELF)) {
		return false;
	}
	return true;
}

/** Equip con restrizione di classe indossato da chi usa sneak con quella classe. */
bool sneak_blocked_by_class_gear(struct char_data* ch) {
	if(ch == nullptr) {
		return false;
	}
	return (HasClass(ch, CLASS_THIEF) && EqWBits(ch, ITEM_ANTI_THIEF)) ||
	       (HasClass(ch, CLASS_RANGER) && EqWBits(ch, ITEM_ANTI_RANGER)) ||
	       (HasClass(ch, CLASS_MONK) && EqWBits(ch, ITEM_ANTI_MONK));
}

struct char_data* save_poly_original(struct char_data* ch) {
	if(!IS_POLY(ch) || !ch->desc) {
		return nullptr;
	}
	return ch->desc->original;
}

void save_poly_swap_inventory(struct char_data* ch, struct char_data* tmp,
							  struct obj_data** saved_carry,
							  struct obj_data* saved_eq[MAX_WEAR]) {
	*saved_carry = tmp->carrying;
	tmp->carrying = ch->carrying;
	for(int i = 0; i < MAX_WEAR; i++) {
		saved_eq[i] = tmp->equipment[i];
		tmp->equipment[i] = ch->equipment[i];
	}
	if(!IS_IMMORTAL(tmp)) {
		GET_EXP(tmp) = GET_EXP(ch); /* come SwitchStuff: mai xp del mob a un immortale */
	}
	GET_GOLD(tmp) = GET_GOLD(ch);
	GET_ALIGNMENT(tmp) = GET_ALIGNMENT(ch);
}

void save_poly_restore_inventory(struct char_data* ch, struct char_data* tmp,
								 struct obj_data* saved_carry,
								 struct obj_data* saved_eq[MAX_WEAR]) {
	tmp->carrying = saved_carry;
	for(int i = 0; i < MAX_WEAR; i++) {
		tmp->equipment[i] = saved_eq[i];
		if(ch->equipment[i] && ch->equipment[i]->in_room != -1) {
			struct obj_data* o = ch->equipment[i];
			ch->equipment[i] = nullptr;
			obj_from_room(o);
			equip_char(ch, o, i);
		}
	}
}

void fill_inventory_snapshot(struct char_data* ch, struct obj_file_u* rent,
							 std::vector<inventory_flat_item>* flat_out = nullptr) {
	struct obj_cost cost {};
	struct char_data* tmp = save_poly_original(ch);
	struct obj_data* saved_carry = nullptr;
	struct obj_data* saved_eq[MAX_WEAR] {};
	struct char_data* target = ch;

	if(tmp) {
		save_poly_swap_inventory(ch, tmp, &saved_carry, saved_eq);
		target = tmp;
	}

	recep_offer(target, nullptr, &cost, 0);
	collect_char_inventory_flat(target, &cost, rent, flat_out);

	if(tmp) {
		save_poly_restore_inventory(ch, tmp, saved_carry, saved_eq);
	}
}

#if USE_MYSQL
bool player_is_migrated_for_save(struct char_data* ch) {
	struct char_data* pc = save_char_resolve_pc(ch);
	if(!pc || !GET_NAME(pc)) {
		return false;
	}
	return toon_is_migrated_by_name(GET_NAME(pc));
}
#endif

void save_inventory_legacy(struct char_data* ch) {
	struct obj_cost cost {};
	struct char_data* tmp = save_poly_original(ch);
	struct obj_data* saved_carry = nullptr;
	struct obj_data* saved_eq[MAX_WEAR] {};
	struct char_data* target = ch;

	if(tmp) {
		save_poly_swap_inventory(ch, tmp, &saved_carry, saved_eq);
		target = tmp;
	}

	recep_offer(target, nullptr, &cost, 0);
	save_obj(target, &cost, 0);

	if(tmp) {
		save_poly_restore_inventory(ch, tmp, saved_carry, saved_eq);
	}
}

} // namespace

bool build_char_file_for_save(struct char_data* ch, struct char_file_u* st) {
	if(!IS_PC(ch)) {
		return false;
	}

	struct char_data* body = save_char_resolve_pc(ch);
	if(!body) {
		return false;
	}

	char_to_store(body, st);
	st->load_room = AUTO_RENT;

	/* la password non passa dal salvataggio (vedi db_update_toon_registry_tx) */
	st->pwd[0] = '\0';

	return true;
}

bool save_migrated_pc_body_at_room(struct char_data* ch, int load_room) {
	struct char_file_u body {};
	if(!build_char_file_for_save(ch, &body)) {
		return false;
	}
	body.load_room = encode_sh_room(load_room);
	return save_character_to_db(ch, &body, nullptr, CHAR_DB_SAVE_BODY_TOON);
}

void do_save_rent(struct char_data* ch, bool spill_overflow) {
	if(!save_pc_valid(ch)) {
		return;
	}
	struct char_data* strip_pc = save_char_resolve_pc(ch);
	if(ch->specials.rent_stripped || (strip_pc != nullptr && strip_pc->specials.rent_stripped)) {
		const char* who = (strip_pc && GET_NAME(strip_pc)) ? GET_NAME(strip_pc) : (GET_NAME(ch) ? GET_NAME(ch) : "?");
		mudlog(LOG_SAVE, "do_save_rent: skip post-strip save for %s", who);
		return;
	}

#if USE_MYSQL
	InventoryOverflowHold ov_hold;
	bool ov_ok = false;
	if(spill_overflow && player_is_migrated_for_save(ch) &&
	   ContaOggettiChar(ch) > MAX_OBJ_SAVE) {
		/* Stessa priorita' di LD/checkpoint: piano → overflow DB → rent ≤200. */
		ov_ok = inventory_overflow_begin_persist(ch, ov_hold);
	}
	if(player_is_migrated_for_save(ch)) {
		struct obj_file_u rent {};
		struct char_data* pc = save_char_resolve_pc(ch);
		const char* who = (pc && GET_NAME(pc)) ? GET_NAME(pc) : "?";
#if INVENTORY_SAVE_INCREMENTAL
		std::vector<inventory_flat_item> flat;
		fill_inventory_snapshot(ch, &rent, &flat);
		if(!save_character_rent_incremental(ch, &rent, flat)) {
			mudlog(LOG_SYSERR, "do_save_rent: save_character_rent_incremental failed for %s",
				   who);
			if(!save_character_to_db(ch, nullptr, &rent, CHAR_DB_SAVE_RENT_EXTRA, &flat)) {
				mudlog(LOG_SYSERR, "do_save_rent: save_character_to_db failed for %s", who);
			}
		}
#else
		fill_inventory_snapshot(ch, &rent);
		if(!save_character_to_db(ch, nullptr, &rent, CHAR_DB_SAVE_RENT_EXTRA)) {
			mudlog(LOG_SYSERR, "do_save_rent: save_character_to_db failed for %s", who);
		}
#endif
		if(ov_ok) {
			inventory_overflow_finish_persist(ov_hold, true);
		}
		return;
	}
	if(ov_ok) {
		inventory_overflow_finish_persist(ov_hold, true);
	}
#endif

	save_inventory_legacy(ch);
}

void refresh_inventory_db_ids_after_rent_save(struct char_data* ch, odb::database* db,
											const std::string& toon_id) {
#if USE_MYSQL && INVENTORY_SAVE_INCREMENTAL
	if(!save_pc_valid(ch) || !IS_PC(ch) || db == nullptr) {
		return;
	}
	struct obj_file_u rent {};
	std::vector<inventory_flat_item> flat;
	fill_inventory_snapshot(ch, &rent, &flat);
	if(flat.empty()) {
		return;
	}
	const int object_count = std::clamp(rent.number, 0, static_cast<int>(MAX_OBJ_SAVE));
	assign_db_inventory_ids_after_rent_save(db, toon_id, flat, object_count);
#else
	(void)ch;
	(void)db;
	(void)toon_id;
#endif
}

void save_forcerent_player(struct char_data* ch, struct obj_cost* cost) {
	if(!save_pc_valid(ch) || !IS_PC(ch) || cost == nullptr) {
		return;
	}

	clear_inventory_save_pending(ch);

#if USE_MYSQL
	if(player_is_migrated_for_save(ch)) {
		if(!IS_SET(ch->specials.act, PLR_NEW_EQ)) {
			SET_BIT(ch->specials.act, PLR_NEW_EQ);
		}

		struct char_data* tmp = save_poly_original(ch);
		struct obj_data* saved_carry = nullptr;
		struct obj_data* saved_eq[MAX_WEAR] {};
		struct char_data* target = ch;

		if(tmp) {
			save_poly_swap_inventory(ch, tmp, &saved_carry, saved_eq);
			target = tmp;
		}

		struct obj_file_u rent {};
		struct char_data* pc = save_char_resolve_pc(ch);
		const char* who = (pc && GET_NAME(pc)) ? GET_NAME(pc) : GET_NAME(ch);
		const char* who_name = (who && who[0]) ? who : "?";
		auto mark_forcerent_stripped = [&]() {
			ch->specials.rent_stripped = true;
			clear_inventory_save_pending(ch);
			if(target != nullptr && target != ch) {
				target->specials.rent_stripped = true;
				clear_inventory_save_pending(target);
			}
		};

#if INVENTORY_SAVE_INCREMENTAL
		std::vector<inventory_flat_item> flat;
		collect_char_inventory_flat(target, cost, &rent, &flat);
		if(who) {
			std::strcpy(rent.owner, who);
		}

		struct char_file_u body {};
		if(!build_char_file_for_save(ch, &body)) {
			mudlog(LOG_SYSERR,
				   "save_forcerent: build_char_file_for_save failed for %s, split fallback",
				   who_name);
			fill_obj_file_u(target, cost, &rent, 1);
			if(tmp) {
				save_poly_restore_inventory(ch, tmp, saved_carry, saved_eq);
			}
			if(!save_character_to_db(ch, nullptr, &rent, CHAR_DB_SAVE_RENT_EXTRA, &flat)) {
				mudlog(LOG_SYSERR, "save_forcerent: rent-only fallback failed for %s",
					   who_name);
			}
			save_ghost_forcerent(ch);
			mark_forcerent_stripped();
			return;
		}

		bool saved_ok = save_character_to_db(ch, &body, nullptr, CHAR_DB_SAVE_BODY_TOON);
		if(saved_ok) {
			saved_ok = save_character_rent_incremental(ch, &rent, flat);
		}
		fill_obj_file_u(target, cost, &rent, 1);
		if(tmp) {
			save_poly_restore_inventory(ch, tmp, saved_carry, saved_eq);
		}
		mark_forcerent_stripped();
		if(!saved_ok) {
			mudlog(LOG_SYSERR, "save_forcerent: incremental save failed for %s", who_name);
		}
		else {
			mudlog(LOG_SAVE, "save_forcerent: incremental for migrated %s", who_name);
		}
#else
		fill_obj_file_u(target, cost, &rent, 1);

		if(tmp) {
			save_poly_restore_inventory(ch, tmp, saved_carry, saved_eq);
		}

		if(who) {
			std::strcpy(rent.owner, who);
		}

		struct char_file_u body {};
		if(!build_char_file_for_save(ch, &body)) {
			mudlog(LOG_SYSERR,
				   "save_forcerent: build_char_file_for_save failed for %s, split fallback",
				   who_name);
			if(!save_character_to_db(ch, nullptr, &rent, CHAR_DB_SAVE_RENT_EXTRA)) {
				mudlog(LOG_SYSERR, "save_forcerent: rent-only fallback failed for %s",
					   who_name);
			}
			save_ghost_forcerent(ch);
			mark_forcerent_stripped();
			return;
		}

		if(!save_character_to_db(ch, &body, &rent, CHAR_DB_SAVE_FULL)) {
			mudlog(LOG_SYSERR, "save_forcerent: save_character_to_db failed for %s",
				   who_name);
		}
		else {
			mudlog(LOG_SAVE, "save_forcerent: unified for migrated %s", who_name);
		}
		mark_forcerent_stripped();
#endif
		return;
	}
#endif

	save_obj(ch, cost, 1);
	save_ghost_forcerent(ch);
}

void clear_inventory_save_pending(struct char_data* ch) {
	if(ch) {
		ch->inventory_save_due_pulse = 0;
	}
}

void flush_inventory_save(struct char_data* ch) {
	if(!ch || !IS_PC(ch) || ch->inventory_save_due_pulse == 0) {
		return;
	}
	ch->inventory_save_due_pulse = 0;
	do_save_rent(ch);
}

void save_inventory_transfer(struct char_data* from, struct char_data* to) {
	for(struct char_data* ch : {from, to}) {
		if(!ch || !IS_PC(ch)) {
			continue;
		}
		clear_inventory_save_pending(ch);
		do_save_rent(ch);
	}
}

void flush_all_pending_inventory_saves() {
	for(struct char_data* ch = character_list; ch; ch = ch->next) {
		if(IS_PC(ch) && ch->inventory_save_due_pulse != 0) {
			flush_inventory_save(ch);
		}
	}
}

void inventory_save_pulse(unsigned long now_pulse) {
	for(struct char_data* ch = character_list; ch; ch = ch->next) {
		if(!IS_PC(ch) || ch->inventory_save_due_pulse == 0) {
			continue;
		}
		if(ch->inventory_save_due_pulse <= now_pulse) {
			flush_inventory_save(ch);
		}
	}
}

void schedule_inventory_save(struct char_data* ch) {
	if(!save_pc_valid(ch) || !IS_PC(ch)) {
		return;
	}
	struct char_data* strip_pc = save_char_resolve_pc(ch);
	if(ch->specials.rent_stripped || (strip_pc != nullptr && strip_pc->specials.rent_stripped)) {
		return;
	}
#if INVENTORY_SAVE_DEBOUNCE
	ch->inventory_save_due_pulse = pulse + static_cast<unsigned long>(INVENTORY_SAVE_DEBOUNCE_SEC) *
											   PULSE_PER_SEC;
#else
	do_save_rent(ch);
#endif
}

ACTION_FUNC(do_save) {
	struct obj_cost cost;
	struct char_data* tmp;
	struct obj_data* tl;
	struct obj_data* teq[MAX_WEAR], *o;
	char buf[256];
	int i;

	if(ch == NULL) {
		mudlog(LOG_SYSERR, "ch == NULL in do_save (act.other.c)");
		return;
	}
	if(!save_pc_valid(ch)) {
		if(ch->nMagicNumber != CHAR_VALID_MAGIC) {
			mudlog(LOG_SYSERR, "Invalid character in do_save (act.other.c)");
		}
		return;
	}
	struct char_data* strip_pc = save_char_resolve_pc(ch);
	if(ch->specials.rent_stripped || (strip_pc != nullptr && strip_pc->specials.rent_stripped)) {
		const char* who = (strip_pc && GET_NAME(strip_pc)) ? GET_NAME(strip_pc) : (GET_NAME(ch) ? GET_NAME(ch) : "?");
		mudlog(LOG_SAVE, "do_save: skip post-strip save for %s", who);
		return;
	}
	clear_inventory_save_pending(ch);
	arg=one_argument(arg,buf);
	if(IS_MAESTRO_DEL_CREATO(ch) && *buf) {
		do_passwd(ch,buf,CMD_SAVE);
		return;
	}

#if USE_MYSQL
	if(player_is_migrated_for_save(ch)) {
		/* Solo se ancora >200: LD/linkdead hanno gia' fatto begin (Conta <=200). */
		InventoryOverflowHold ov_hold;
		const bool ov_ok = ContaOggettiChar(ch) > MAX_OBJ_SAVE &&
						   inventory_overflow_begin_persist(ch, ov_hold);
		struct obj_file_u rent {};
		struct char_file_u body {};
		struct char_data* pc = save_char_resolve_pc(ch);
		const char* who = (pc && GET_NAME(pc)) ? GET_NAME(pc) : "?";
#if INVENTORY_SAVE_INCREMENTAL
		std::vector<inventory_flat_item> flat;
		fill_inventory_snapshot(ch, &rent, &flat);
		/* Body/toon senza wipe inventorio; rent via path incrementale (+ writeback id). */
		if(build_char_file_for_save(ch, &body)) {
			if(!save_character_to_db(ch, &body, nullptr, CHAR_DB_SAVE_BODY_TOON)) {
				mudlog(LOG_SYSERR, "do_save: save body/toon failed for %s", who);
			}
		}
		else {
			mudlog(LOG_SYSERR,
				   "do_save: build_char_file_for_save failed for %s, rent-only",
				   who);
		}
		if(!save_character_rent_incremental(ch, &rent, flat)) {
			mudlog(LOG_SYSERR,
				   "do_save: save_character_rent_incremental failed for %s, full rent fallback",
				   who);
			if(!save_character_to_db(ch, nullptr, &rent, CHAR_DB_SAVE_RENT_EXTRA, &flat)) {
				mudlog(LOG_SYSERR, "do_save: rent fallback failed for %s", who);
			}
		}
#else
		fill_inventory_snapshot(ch, &rent);
		if(!build_char_file_for_save(ch, &body)) {
			mudlog(LOG_SYSERR,
				   "do_save: build_char_file_for_save failed for %s, rent-only fallback",
				   who);
			if(!save_character_to_db(ch, nullptr, &rent, CHAR_DB_SAVE_RENT_EXTRA)) {
				mudlog(LOG_SYSERR, "do_save: rent-only fallback failed for %s", who);
			}
		}
		else if(!save_character_to_db(ch, &body, &rent, CHAR_DB_SAVE_FULL)) {
			mudlog(LOG_SYSERR, "do_save: save_character_to_db failed for %s", who);
		}
#endif
		if(ov_ok) {
			inventory_overflow_finish_persist(ov_hold, true);
		}
		if(cmd == CMD_SAVE) {
			send_to_char("Salvato.\n\r", ch);
		}
		mudlog(LOG_CHECK, "do_save ended.");
		return;
	}
#endif

	if(IS_POLY(ch)) {
		/*
		 * Polymorphed
		 * swap stuff, and equipment
		 */
		tmp=0;
		if(ch->desc) {
			tmp = ch->desc->original;    /* tmp = the original characer */
		}

		if(!tmp) {
			mudlog(LOG_SYSERR, "do_save ended (!tmp).");
			return;
		}
		mudlog(LOG_SAVE,"E' un poly: chiamato per %s, agisco su %s",
			   GET_NAME(ch),
			   GET_NAME(tmp));

		tl = tmp->carrying;
		/*
		 * there is a bug with this:  When you save, the alignment thing is
		 * checked, to see if you are supposed to be wearing what you are.
		 * If your stuff gets kicked off your body, it will end up in room #3, on
		 * the floor, and in the inventory of the polymorphed monster.
		 * This is a "bad" thing.  So, to fix it, each item in the inventory is
		 * checked.  if it is in a room, it is moved from the room, back to the
		 * correct inventory slot.
		 */
		tmp->carrying = ch->carrying;
		for(i = 0; i < MAX_WEAR; i++) {
			/* move all the mobs eq to the ch */
			teq[ i ] = tmp->equipment[ i ];
			tmp->equipment[ i ] = ch->equipment[ i ];
		}
		if(!IS_IMMORTAL(tmp)) {
			GET_EXP(tmp) = GET_EXP(ch); /* come SwitchStuff: mai xp del mob a un immortale */
		}
		GET_GOLD(tmp) = GET_GOLD(ch);
		GET_ALIGNMENT(tmp) = GET_ALIGNMENT(ch);
		mudlog(LOG_SAVE,"recep_offer su %s",
			   GET_NAME(tmp));
		recep_offer(tmp, NULL, &cost, 0);
		mudlog(LOG_SAVE,"save_obj su %s",
			   GET_NAME(tmp));
		save_obj(tmp, &cost, 0);
		mudlog(LOG_SAVE,"save_char su %s",
			   GET_NAME(ch));
		/* Fangala, trovato il bug del polymorph!
		 * save_char controlla per i poly, e salva il char originale, su
		 * cui noi abbiamo appena ricaricato tutto l'eq del poly
		 * SENZA applicargli le correzioni.
		 * save_char le rimuove..... ed ecco spiegato il busillis.
		 * SPostando la save_char a dopo il ripristino dell'eq dovrebbe
		 * risolversi il problema.
		 * */
		/*save_char( ch, AUTO_RENT );  */

		tmp->carrying = tl;

		for(i = 0; i < MAX_WEAR; i++) {
			tmp->equipment[ i ] = teq[ i ];
			if(ch->equipment[ i ] && ch->equipment[ i ]->in_room != -1) {
				o = ch->equipment[ i ];
				ch->equipment[ i ] = 0;
				obj_from_room(o);
				equip_char(ch, o, i);    /* equip the correct slot */
			}
		}

		save_char(ch, AUTO_RENT, 0);


	}
	else {
		recep_offer(ch, NULL, &cost, 0);
		save_obj(ch, &cost, 0);
		save_char(ch, AUTO_RENT, 0);
	}
	if(cmd == CMD_SAVE)
		send_to_char("Salvato.\n\r",
					 ch);
	mudlog(LOG_CHECK, "do_save ended.");
}


ACTION_FUNC(do_not_here) {
	send_to_char("Mi dispiace, ma non puoi farlo qui!\n\r",ch);
}


ACTION_FUNC(do_sneak) {
	if(ch == nullptr) {
		mudlog(LOG_SYSERR, "ch==nullptr in do_sneak (act.other.cpp)");
		return;
	}

	if(IS_AFFECTED(ch, AFF_SNEAK)) {
		affect_from_char(ch, SKILL_SNEAK);
		if(IS_AFFECTED(ch, AFF_HIDE)) {
			REMOVE_BIT(ch->specials.affected_by, AFF_HIDE);
		}
		send_to_char("Occhio... ti sentono!\n\r", ch);
		return;
	}

	if(!ch->skills || !IS_SET(ch->skills[SKILL_SNEAK].flags, SKILL_KNOWN)) {
		send_to_char("Non sei addestrato a muoverti in silenzio!\n\r", ch);
		return;
	}

	if(HasClass(ch, CLASS_RANGER) && !OUTSIDE(ch)) {
		send_to_char("Devi farlo all'aperto!\n\r", ch);
		return;
	}

	if(MOUNTED(ch)) {
		send_to_char("Gia'... mentre sei a cavallo?\n\r", ch);
		return;
	}

	if(!IS_AFFECTED(ch, AFF_SILENCE)) {
		if(sneak_blocked_by_class_gear(ch)) {
			send_to_char("Dura muoversi silenziosamente con tutta quella ferraglia addosso!\n\r", ch);
			return;
		}
		if(HasWBits(ch, ITEM_HUM)) {
			send_to_char("Ottimo... ronzi come un calabrone e vorresti muoverti in silenzio?\n\r",
						 ch);
			return;
		}
	}

	send_to_char("Ok, cercherai di muoverti in silenzio per un po'.\n\r", ch);

	if(!ch->skills) {
		return;
	}

	int percent = number(1, 101); /* 101% = fallimento completo */
	if(IS_AFFECTED(ch, AFF_SILENCE)) {
		percent = std::min(1, percent - 35);
	}

	const int chance =
		std::min(100, static_cast<int>(ch->skills[SKILL_SNEAK].learned)) +
		dex_app_skill[static_cast<int>(GET_DEX(ch))].sneak;
	if(percent > chance) {
		LearnFromMistake(ch, SKILL_SNEAK, 1, 90);
		WAIT_STATE(ch, PULSE_VIOLENCE);
		return;
	}

	affected_type af{};
	af.type = SKILL_SNEAK;
	af.duration = GET_LEVEL(ch, BestThiefClass(ch));
	af.modifier = 0;
	af.location = APPLY_NONE;
	af.bitvector = AFF_SNEAK;
	affect_to_char(ch, &af);
	WAIT_STATE(ch, PULSE_VIOLENCE);
}

ACTION_FUNC(do_tspy) {
	struct affected_type af;

	if(affected_by_spell(ch, SKILL_TSPY)) {
		affect_from_char(ch, SKILL_TSPY);
		send_to_char("Smetti di origliare.\n\r", ch);
		return;
	}

	if(!ch->skills || !IS_SET(ch->skills[SKILL_TSPY].flags, SKILL_KNOWN)) {
		send_to_char("Sei un pessimo ascoltatore!\n\r", ch);
		return;
	}

	if(MOUNTED(ch)) {
		send_to_char("Yeah... right... while mounted\n\r", ch);
		return;
	}

	send_to_char("Cerchi di origliare le conversazioni nella stanza.\n\r", ch);

	af.type = SKILL_TSPY;
	if IS_DIO_MINORE(ch) {
		af.duration = GET_LEVEL(ch, BestThiefClass(ch));
	}
	else {
		af.duration = GET_LEVEL(ch, BestThiefClass(ch)) / (IS_SINGLE(ch) ? 1 : 10);
	}
	af.modifier = 0;
	af.location = APPLY_NONE;
	af.bitvector = 0;
	affect_to_char(ch, &af);
	WAIT_STATE(ch, PULSE_VIOLENCE);
}



ACTION_FUNC(do_hide) {
	byte percent;



	if(IS_AFFECTED(ch, AFF_HIDE)) {
		REMOVE_BIT(ch->specials.affected_by, AFF_HIDE);
	}

	if(!HasClass(ch, CLASS_THIEF|CLASS_MONK|CLASS_BARBARIAN|CLASS_RANGER)
			/**** SALVO skills prince
			    vvvvvvvvvvvvvvvvv ****/
			&& !IS_PRINCE(ch)) {
		send_to_char("You're not trained to hide!\n\r", ch);
		return;
	}

	if(!HasClass(ch,CLASS_BARBARIAN|CLASS_RANGER)) {
		send_to_char("You attempt to hide in the shadows.\n\r", ch);
	}
	else {
		send_to_char("You attempt to camouflage yourself.\n\r",ch);
	}

	if(HasClass(ch, CLASS_BARBARIAN|CLASS_RANGER) && !OUTSIDE(ch)) {
		send_to_char("You must do this outdoors.\n\r",ch);
		return;
	}

	if(MOUNTED(ch)) {
		send_to_char("Yeah... right... while mounted\n\r", ch);
		return;
	}


	percent=number(1,101); /* 101% is a complete failure */

	if(!ch->skills) {
		return;
	}

	if(percent > MIN(100, ch->skills[SKILL_HIDE].learned) +
			dex_app_skill[ static_cast<int>(GET_DEX(ch)) ].hide) {
		LearnFromMistake(ch, SKILL_HIDE, 1, 90);
		WAIT_STATE(ch, PULSE_VIOLENCE*1);
		return;
	}

	SET_BIT(ch->specials.affected_by, AFF_HIDE);
	WAIT_STATE(ch, PULSE_VIOLENCE*1);

}


ACTION_FUNC(do_steal) {
	struct char_data* victim;
	struct obj_data* obj;
	char victim_name[240];
	char obj_name[240];
	char buf[240];
	int percent;
	int gold, eq_pos;
	bool ohoh = FALSE;

	if(!ch->skills) {
		return;
	}

	if(check_peaceful(ch, "Non in questa stanza di pace!\n\r") &&
			!IS_DIO(ch)) {
		return;
	}


	arg = one_argument(arg, obj_name);
	only_argument(arg, victim_name);

	if(!HasClass(ch, CLASS_THIEF)) {
		send_to_char("Non sei un ladro!\n\r", ch);
		return;
	}

	if(MOUNTED(ch)) {
		send_to_char("Si, si, certo, mentre sei a cavallo...\n\r", ch);
		return;
	}

	if(!(victim = get_char_room_vis(ch, victim_name))) {
		send_to_char("Rubare cosa da chi?\n\r", ch);
		return;
	}
	else if(victim == ch) {
		send_to_char("Dai, su, e' abbastanza stupida la cosa!\n\r", ch);
		return;
	}



	/* Blocco minimo (do_steal non rifattorizzata): rifiuti prima del lag; pg immortale = fallimento. */
	if(!IS_DIO(ch) && combat_denied_notify(ch, victim, SKILL_STEAL)) {
		return;
	}
	if(!IS_IMMORTAL(ch) && victim_is_immortal_pc(victim)) {
		immortal_pc_fail_messages(ch, victim, ImmortalPcSkill::Steal);
		mudlog(LOG_PLAYERS, "%s tried to steal from GOD %s", GET_NAME(ch),
			   GET_NAME(victim));
		WAIT_STATE(ch, PULSE_VIOLENCE*2);
		return;
	}

	if((GetMaxLevel(ch) < CHUMP) && (IS_PC(victim))) {
		send_to_char("Due to misuse of steal, you can't steal from other players\n\r", ch);
		send_to_char("unless you are at least chump level. \n\r", ch);
		return;
	}
	if(!IS_PKILLER(ch) && IS_PC(victim)&& !IS_DIO(ch)) {
		send_to_char("Devi essere un pkiller per rubare ad un altro giocatore\n\r",ch);
		return;
	}

	WAIT_STATE(ch, PULSE_VIOLENCE*2);  /* they're gonna have to wait. */

	if((!victim->desc) && (!IS_NPC(victim))) {
		return;
	}

	/* 101% is a complete failure */
	percent  = number(1, 101) - dex_app_skill[static_cast<int>(GET_DEX(ch))].p_pocket;
	percent += dex_app_skill[static_cast<int>(GET_DEX(victim))].p_pocket;
	percent -= GetMaxLevel(ch);
	percent += GET_AVE_LEVEL(victim);

	if(GET_POS(victim) < POSITION_SLEEPING || GetMaxLevel(ch) >=MAESTRO_DEI_CREATORI) {
		percent = -1;    /* ALWAYS SUCCESS */
	}

	if(GetMaxLevel(victim)>MAX_MORT && GetMaxLevel(ch)<MAESTRO_DEI_CREATORI) {
		percent = 101;    /* Failure */
	}

	if(str_cmp(obj_name, "coins") && str_cmp(obj_name,"gold")) {

		if(!(obj = get_obj_in_list_vis(victim, obj_name, victim->carrying))) {

			for(eq_pos = 0; (eq_pos < MAX_WEAR); eq_pos++)
				if(victim->equipment[eq_pos] &&
						(isname(obj_name, victim->equipment[eq_pos]->name)) &&
						CAN_SEE_OBJ(ch,victim->equipment[eq_pos])) {
					obj = victim->equipment[eq_pos];
					break;
				}

			if(!obj) {
				act("$E non ha questo oggetto.",FALSE,ch,0,victim,TO_CHAR);
				return;
			}
			else if(clan_symbol_is_obj(obj) && !IS_IMMORTAL(ch)) {
				send_to_char(
					"Non puoi rubare un simbolo del clan.\n\r", ch);
				return;
			}
			else {   /* It is equipment */
				if((GET_POS(victim) > POSITION_SLEEPING)) {
					send_to_char("Rubare equipaggiamento ora? Impossibile!\n\r", ch);
					return;
				}
				else {
					act("You unequip $p and steal it.",FALSE, ch, obj,0, TO_CHAR);
					act("$n steals $p from $N.",TRUE,ch,obj,victim,TO_NOTVICT);
					character_item_loss_log(victim, obj, kItemLossSteal,
											"by " + item_loss_pc_name(ch));
					obj_to_char(unequip_char(victim, eq_pos), ch);
#if NODUPLICATES
					save_inventory_transfer(ch, victim);
#endif
					if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch)) {
						apply_alignment_delta(ch, -20);
					}

                    if(HasClass(ch, CLASS_THIEF) && IS_PC(ch))
                    {
                        if(IS_POLY(ch))
                        {
                            ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_3] += 1;
                            if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                                SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                        }
                        else
                        {
                            ch->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_3] += 1;
                            if(!IS_SET(ch->specials.act,PLR_ACHIE))
                                SET_BIT(ch->specials.act, PLR_ACHIE);
                        }

                        CheckAchie(ch, ACHIE_THIEF_3, CLASS_ACHIE);
                    }

				}
			}
		}
		else {
			/* obj found in inventory */

			if(clan_symbol_is_obj(obj) && !IS_IMMORTAL(ch)) {
				send_to_char(
					"Non puoi rubare un simbolo del clan.\n\r", ch);
				return;
			}

			if(IS_OBJ_STAT(obj,ITEM_NODROP) && !IS_IMMORTAL(ch)) {
				send_to_char("Non riesci a rubare quella cosa... probabilmente e' maledetta!\n\r", ch);
			}

			if(!CheckEgoGet(ch, obj)) {
				return;
			}
#if EGO

			if(obj->obj_flags.cost >= LIM_ITEM_COST_MIN  && !EgoSave(ch)) {
				act("Provi a rubare $p, ma poi cambi idea.",FALSE, ch, obj,0, TO_CHAR);
				return;
			}
			/* Gli oggetti rari vanno con chi ha piu' carisma! Gaia 2001 */
			if(obj->obj_flags.cost >= LIM_ITEM_COST_MIN) {
				percent += (GET_CHR(victim)- GET_CHR(ch))*5 ;
			}

#endif

			percent += GET_OBJ_WEIGHT(obj); /* Make heavy harder */

			if(AWAKE(victim) &&
					percent > MIN(100, ch->skills[SKILL_STEAL].learned)) {
				ohoh = TRUE;
				act("Yikes, you fumbled!", FALSE, ch,0,0,TO_CHAR);
				LearnFromMistake(ch, SKILL_STEAL, 0, 90);
				SET_BIT(ch->player.user_flags,STOLE_1);
				act("$n ha tentato di rubarti qualche cosa!",FALSE,ch,0,victim,TO_VICT);
				act("$n ha tentato di rubare qualche cosa a $N.", TRUE, ch, 0, victim, TO_NOTVICT);
			}
			else {
				/* Steal the item */
				if((IS_CARRYING_N(ch) + 1 < CAN_CARRY_N(ch))) {
					if((IS_CARRYING_W(ch) + GET_OBJ_WEIGHT(obj)) < CAN_CARRY_W(ch)) {
						character_item_loss_log(victim, obj, kItemLossSteal,
												"by " + item_loss_pc_name(ch));
						obj_from_char(obj);
						obj_to_char(obj, ch);
						send_to_char("Preso!\n\r", ch);
#if NODUPLICATES
						save_inventory_transfer(ch, victim);
#endif
						if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch)) {
							apply_alignment_delta(ch, -20);
						}

                        if(HasClass(ch, CLASS_THIEF) && IS_PC(ch))
                        {
                            if(IS_POLY(ch))
                            {
                                ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_3] += 1;
                                if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                                    SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                            }
                            else
                            {
                                ch->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_3] += 1;
                                if(!IS_SET(ch->specials.act,PLR_ACHIE))
                                    SET_BIT(ch->specials.act, PLR_ACHIE);
                            }

                            CheckAchie(ch, ACHIE_THIEF_3, CLASS_ACHIE);
                        }

					}
					else {
						send_to_char("You cannot carry that much.\n\r", ch);
					}
				}
				else {
					send_to_char("You cannot carry that much.\n\r", ch);
				}
			}
		}
	}
	else {
		/* Steal some coins */
		if(AWAKE(victim) && (percent > ch->skills[SKILL_STEAL].learned)) {
			ohoh = TRUE;
			act("Oops..", FALSE, ch,0,0,TO_CHAR);
			if(ch->skills[SKILL_STEAL].learned < 90) {
				act("Even though you were caught, you realize your mistake and promise to remember.",FALSE, ch, 0, 0, TO_CHAR);
				ch->skills[SKILL_STEAL].learned++;
				if(ch->skills[SKILL_STEAL].learned >= 90) {
					send_to_char("You are now learned in this skill!\n\r", ch);
				}
			}
			act("You discover that $n has $s hands in your wallet.",FALSE,ch,0,victim,TO_VICT);
			act("$n tries to steal gold from $N.",TRUE, ch, 0, victim, TO_NOTVICT);
		}
		else {
			/* Steal some gold coins */
			gold = static_cast<int>((GET_GOLD(victim)*number(1,10))/100);
			gold = MIN(number(5000,10000), gold);
			if(gold > 0) {
				GET_GOLD(ch) += gold;
				GET_GOLD(victim) -= gold;
				send_to_char(("Bingo! You got " + format_thousands(gold) + " gold coins.\n\r").c_str(), ch);
				if(IS_PC(ch) && IS_PC(victim) && !IS_IMMORTAL(ch)) {
					apply_alignment_delta(ch, -20);
				}

                if(HasClass(ch, CLASS_THIEF) && IS_PC(ch))
                {
                    if(IS_POLY(ch))
                    {
                        ch->desc->original->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_3] += 1;
                        if(!IS_SET(ch->desc->original->specials.act,PLR_ACHIE))
                            SET_BIT(ch->desc->original->specials.act, PLR_ACHIE);
                    }
                    else
                    {
                        ch->specials.achievements[CLASS_ACHIE][ACHIE_THIEF_3] += 1;
                        if(!IS_SET(ch->specials.act,PLR_ACHIE))
                            SET_BIT(ch->specials.act, PLR_ACHIE);
                    }

                    CheckAchie(ch, ACHIE_THIEF_3, CLASS_ACHIE);
                }
			}
			else {
				send_to_char("You couldn't get any gold...\n\r", ch);
			}
		}
	}

	if(ohoh && IS_NPC(victim) && AWAKE(victim)) {
		if(IS_SET(victim->specials.act, ACT_NICE_THIEF)) {
			sprintf(buf, "%s is a bloody thief.", GET_NAME(ch));
			do_shout(victim, buf, 0);
			do_say(victim, "Don't you ever do that again!", 0);
		}
		else {
			if(CAN_SEE(victim, ch)) {
				hit(victim, ch, TYPE_UNDEFINED);
			}
			else if(number(0,1)) {
				hit(victim, ch, TYPE_UNDEFINED);
			}
		}
	}
}

/* Larghezze fisse per le righe di do_practice (come %-Ns / %Nd di printf). */
static std::string practice_pad_right(std::string_view text, std::size_t width) {
	std::string out(text);
	if(out.size() < width) {
		out.append(width - out.size(), ' ');
	}
	return out;
}

static std::string practice_pad_left(std::string_view text, std::size_t width) {
	std::string out(text);
	if(out.size() < width) {
		out.insert(0, width - out.size(), ' ');
	}
	return out;
}

ACTION_FUNC(do_practice) {
	std::string buf;
	std::string buffer;
	int i,max;


	const bool labels_it = wants_italian_labels(ch);

	if(cmd != CMD_PRACTICE) {
		return;
	}

	if(!ch->skills) {
		return;
	}

	for(; isspace(*arg); arg++);

	if(!arg) {
		send_to_char("You need to supply a class for that.",ch);
		return;
	}

	switch(*arg) {
	case 'w':
	case 'W':
	case 'f':
	case 'F': {
		if(!HasClass(ch, CLASS_WARRIOR)) {
			send_to_char("Scommetto che pensi di essere un guerriero.\n\r", ch);
			return;
		}
		send_to_char("Conosci le seguenti abilita':\n\r", ch);
		for(i = 0; *spells[i] != '\n' && i < MAX_SPL_LIST; i++)
			if(CheckPrac(CLASS_WARRIOR,i+1,GetMaxLevel(ch)) && ch->skills[i+1].learned &&  // SALVO uso la nuova funz
					IS_SET(ch->skills[ i + 1 ].flags, SKILL_KNOWN)) {
				buf = practice_pad_right(spell_practice_label(i, labels_it), 70) + " " + how_good(ch->skills[i+1].learned);
				if(IsSpecialized(ch->skills[i+1].special)) {
					buf += " (special)";
				}
				buf += " \n\r";
				if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
					break;
				}
				buffer += buf;
				buffer += "\r";
			}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 't':
	case 'T': {

		if(!HasClass(ch, CLASS_THIEF)) {
			send_to_char("Scommetto che pensi di essere un ladro.\n\r", ch);
			return;
		}
		send_to_char("Conosci le seguenti abilita':\n\r", ch);
		for(i=0; *spells[i] != '\n' && i < MAX_SPL_LIST; i++)
			if(CheckPrac(CLASS_THIEF,i+1,GetMaxLevel(ch)) && ch->skills[i+1].learned  // SALVO uso la nuova funz
					&& IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
				buf = practice_pad_right(spell_practice_label(i, labels_it), 70) + " " + how_good(ch->skills[i+1].learned);
				if(IsSpecialized(ch->skills[i+1].special)) {
					buf += " (special)";
				}
				buf += " \n\r";
				if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
					break;
				}
				buffer += buf;
				buffer += "\r";
			}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;
	case 'M':
	case 'm': {
		if(!HasClass(ch, CLASS_MAGIC_USER)) {
			send_to_char("Scommetto che pensi di essere un mago.\n\r", ch);
			return;
		}
		send_to_char("Il tuo libro contiene i seguenti incantesimi:\n\r", ch);
		for(max=1; max<=GET_LEVEL(ch,MAGE_LEVEL_IND); max++) { // SALVO corretto max deve partire da 1
			for(i=0; *spells[i] != '\n'; i++) {
				if(spell_info[i+1].spell_pointer &&
						spell_info[i+1].min_level_magic == max &&
						IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
					buf = "[" + practice_pad_left(std::to_string(static_cast<int>(spell_info[i+1].min_level_magic)), 2) + "] " +
							practice_pad_right(spell_practice_label(i, labels_it), 70) + " " +
							practice_pad_right(how_good(ch->skills[i+1].learned), 13);
					if(IsSpecialized(ch->skills[ i + 1 ].special)) {
						buf += " (special)";
					}
					buf += " \n\r";
					if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
						break;
					}
					buffer += buf;
					buffer += "\r";
				}
			}
			if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
				break;
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'S':
	case 's': {
		if(!HasClass(ch, CLASS_SORCERER)) {
			send_to_char("Scommetto che pensi di essere uno stregone.\n\r", ch);
			return;
		}
		buf = "Puoi memorizzare un incantesimo " + std::to_string(MaxCanMemorize(ch,0)) +
			" volte, per un totale di " + std::to_string(TotalMaxCanMem(ch)) +
			" incantesimi memorizzati.\n\r";
		send_to_char(buf.c_str(),ch);
		buf = "Hai attualmente " + std::to_string(TotalMemorized(ch)) +
			" incantesimi memorizzati.\n\r";
		send_to_char(buf.c_str(),ch);
		send_to_char("Il tuo libro contiene i seguenti incantesimi:\n\r", ch);
		for(max=1; max<=GET_LEVEL(ch,SORCERER_LEVEL_IND); max++) { // SALVO corretto max deve partire da 1
			for(i=0; *spells[i] != '\n'; i++) {
				if(spell_info[i+1].spell_pointer &&
						spell_info[i+1].min_level_sorcerer == max &&
						IS_SET(ch->skills[i+1].flags,SKILL_KNOWN) &&
						IS_SET(ch->skills[i+1].flags,SKILL_KNOWN_SORCERER)) {
					buf = "[" + practice_pad_left(std::to_string(static_cast<int>(spell_info[i+1].min_level_sorcerer)), 2) + "] " +
							practice_pad_right(spell_practice_label(i, labels_it), 70) + " " +
							practice_pad_right(how_good(ch->skills[i+1].learned), 13);
					if(IsSpecialized(ch->skills[i+1].special)) {
						buf += " (special)";
					}
					if(MEMORIZED(ch,i+1)) {
						buf += " x" + std::to_string(ch->skills[i+1].nummem);
					}
					buf += " \n\r";
					if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
						break;
					}
					buffer += buf;
					buffer += "\r";
				}
			}
			if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
				break;
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'C':
	case 'c': {
		if(!HasClass(ch, CLASS_CLERIC)) {
			send_to_char("Scommetto che pensi di essere un chierico.\n\r", ch);
			return;
		}
		send_to_char("Puoi tentare i seguenti incantesimi:\n\r", ch);
		for(max=1; max<=GET_LEVEL(ch,CLERIC_LEVEL_IND); max++) { // SALVO corretto max deve partire da 1
			for(i=0; *spells[i] != '\n'; i++) {
				if(spell_info[i+1].spell_pointer &&
						(spell_info[i+1].min_level_cleric==max)
						&& IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
					buf = "[" + practice_pad_left(std::to_string(static_cast<int>(spell_info[i+1].min_level_cleric)), 2) + "] " +
							practice_pad_right(spell_practice_label(i, labels_it), 70) + " " +
							practice_pad_right(how_good(ch->skills[i+1].learned), 13);
					if(IsSpecialized(ch->skills[i+1].special)) {
						buf += " (special)";
					}
					if(MEMORIZED(ch,i+1)) {
						buf += " (memorized)";
					}
					buf += " \n\r";
					if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
						break;
					}
					buffer += buf;
					buffer += "\r";
				}
			}
			if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
				break;
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'D':
	case 'd': {
		if(!HasClass(ch, CLASS_DRUID)) {
			send_to_char("Scommetto che pensi di essere un druido.\n\r", ch);
			return;
		}
		send_to_char("Puoi tentare uno dei senguenti incantesimi:\n\r", ch);
		for(max=1; max<=GET_LEVEL(ch,DRUID_LEVEL_IND); max++) { // SALVO corretto max deve partire da 1
			for(i=0; *spells[i] != '\n'; i++) {
				if(spell_info[i+1].spell_pointer &&
						(spell_info[i+1].min_level_druid==max)
						&& IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
					buf = "[" + practice_pad_left(std::to_string(static_cast<int>(spell_info[i+1].min_level_druid)), 2) + "] " +
							practice_pad_right(spell_practice_label(i, labels_it), 70) + " " +
							practice_pad_right(how_good(ch->skills[i+1].learned), 13);
					if(IsSpecialized(ch->skills[i+1].special)) {
						buf += " (special)";
					}
					buf += " \n\r";
					if(buf.size()+buffer.size() > MAX_STRING_LENGTH-2) {
						break;
					}
					buffer += buf;
					buffer += "\r";
				}
			}
			if(buf.size()+buffer.size() > MAX_STRING_LENGTH-2) {
				break;
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'K':
	case 'k': {
		if(!HasClass(ch, CLASS_MONK)) {
			send_to_char("Scommetto che pensi di essere un monaco.\n\r", ch);
			return;
		}

		send_to_char("Conosci le seguenti abilita':\n\r", ch);
		for(i=0; *spells[i] != '\n' && i < MAX_SPL_LIST; i++) {
			if(CheckPrac(CLASS_MONK,i+1,GetMaxLevel(ch)) && ch->skills[i+1].learned  // SALVO uso la nuova funz
					&& IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
				buf = practice_pad_right(spell_practice_label(i, labels_it), 70) + " " +
						practice_pad_right(how_good(ch->skills[i+1].learned), 13);
				if(IsSpecialized(ch->skills[i+1].special)) {
					buf += " (special)";
				}
				buf += " \n\r";
				if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
					break;
				}
				buffer += buf;
				buffer += "\r";
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'b':
	case 'B': {
		if(!HasClass(ch, CLASS_BARBARIAN)) {
			send_to_char("Scommetto che pensi di essere un barbaro.\n\r", ch);
			return;
		}
		send_to_char("Conosci le seguenti abilita':\n\r", ch);
		for(i=0; *spells[i] != '\n' && i < MAX_SPL_LIST; i++) {
			if(CheckPrac(CLASS_BARBARIAN,i+1,GetMaxLevel(ch)) && ch->skills[i+1].learned  // SALVO uso la nuova funz
					&& IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
				buf = practice_pad_right(spell_practice_label(i, labels_it), 70) + " " + how_good(ch->skills[i+1].learned);
				if(IsSpecialized(ch->skills[i+1].special)) {
					buf += " (special)";
				}
				buf += " \n\r";
				if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
					break;
				}
				buffer += buf;
				buffer += "\r";
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'R':
	case 'r': {
		if(!HasClass(ch, CLASS_RANGER)) {
			send_to_char("Scommetto che pensi di essere un ranger.\n\r", ch);
			return;
		}

		send_to_char("Conosci le seguenti abilita':\n\r", ch);
		for(max=1; max<=GET_LEVEL(ch,RANGER_LEVEL_IND); max++) { // SALVO corretto max deve partire da 1
			for(i=0; *spells[i] != '\n' && i < MAX_SPL_LIST; i++) {
				if(ch->skills[i+1].learned && (spell_info[i+1].min_level_ranger==max)
						&& IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
					buf = "[" + practice_pad_left(std::to_string(static_cast<int>(spell_info[i+1].min_level_ranger)), 2) + "] " +
							practice_pad_right(spell_practice_label(i, labels_it), 70) + " " +
							practice_pad_right(how_good(ch->skills[i+1].learned), 13);
					if(IsSpecialized(ch->skills[i+1].special)) {
						buf += " (special)";
					}
					buf += " \n\r";
					if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
						break;
					}
					buffer += buf;
					buffer += "\r";
				}
			}
			if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
				break;
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'i':
	case 'I': {
		if(!HasClass(ch, CLASS_PSI)) {
			send_to_char("Scommetto che credi di essere uno psionico.\n\r", ch);
			return;
		}

		send_to_char("Conosci le seguenti abilita':\n\r", ch);
		for(max=1; max<=GET_LEVEL(ch,PSI_LEVEL_IND); max++) { // SALVO corretto max deve partire da 1
			for(i=0; *spells[i] != '\n' && i < MAX_SPL_LIST; i++) {
				if(ch->skills[i+1].learned && (spell_info[i+1].min_level_psi==max) &&
						IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
					buf = "[" + practice_pad_left(std::to_string(static_cast<int>(spell_info[i+1].min_level_psi)), 2) + "] " +
							practice_pad_right(spell_practice_label(i, labels_it), 70) + " " +
							practice_pad_right(how_good(ch->skills[i+1].learned), 13);
					if(IsSpecialized(ch->skills[i+1].special)) {
						buf += " (special)";
					}
					buf += " \n\r";
					if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
						break;
					}
					buffer += buf;
					buffer += "\r";
				}
			}
			if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
				break;
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'P':
	case 'p': {
		if(!HasClass(ch, CLASS_PALADIN)) {
			send_to_char("Scommetto che credi di essere un paladino.\n\r", ch);
			return;
		}

		send_to_char("Conosci le seguenti abilita':\n\r", ch);
		for(max=1; max<=GET_LEVEL(ch,PALADIN_LEVEL_IND); max++) { // SALVO corretto max deve partire da 1
			for(i=0; *spells[i] != '\n' && i < MAX_SPL_LIST; i++) {
				if(ch->skills[i+1].learned && (spell_info[i+1].min_level_paladin==max)
						&& IS_SET(ch->skills[i+1].flags,SKILL_KNOWN)) {
					buf = "[" + practice_pad_left(std::to_string(static_cast<int>(spell_info[i+1].min_level_paladin)), 2) + "] " +
							practice_pad_right(spell_practice_label(i, labels_it), 70) + " " +
							practice_pad_right(how_good(ch->skills[i+1].learned), 13);
					if(IsSpecialized(ch->skills[i+1].special)) {
						buf += " (special)";
					}
					buf += " \n\r";
					if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
						break;
					}
					buffer += buf;
					buffer += "\r";
				}
			}
			if(buf.size()+buffer.size() > (MAX_STRING_LENGTH*2)-2) {
				break;
			}
		}
		page_string(ch->desc, buffer.c_str(), 1);
		return;
	}
	break;

	case 'a': // SALVO implemenento il prac A
	case 'A': {
		send_to_char("Conosci anche le seguenti abilita':\n\r", ch);
		for(i = 0; *spells[i] != '\n' && i < MAX_SPL_LIST; i++) {
			if(ch->skills[i+1].learned) {
				if(!CheckPrac(0,i+1,GetMaxLevel(ch))) {
					if(IS_SET(ch->player.iClass, CLASS_DRUID) && CheckPrac(CLASS_DRUID,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_WARRIOR) && CheckPrac(CLASS_WARRIOR,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_THIEF) && CheckPrac(CLASS_THIEF,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_BARBARIAN) && CheckPrac(CLASS_BARBARIAN,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_MONK) && CheckPrac(CLASS_MONK,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_MAGIC_USER) && CheckPrac(CLASS_MAGIC_USER,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_SORCERER) && CheckPrac(CLASS_SORCERER,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_CLERIC) && CheckPrac(CLASS_CLERIC,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_PALADIN) && CheckPrac(CLASS_PALADIN,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_RANGER) && CheckPrac(CLASS_RANGER,i+1,GetMaxLevel(ch))) {
						continue;
					}
					if(IS_SET(ch->player.iClass,CLASS_PSI) && CheckPrac(CLASS_PSI,i+1,GetMaxLevel(ch))) {
						continue;
					}
				}
				else if(!IS_PRINCE(ch) && CheckPrac(0,i+1,GetMaxLevel(ch))) {
					continue;
				}
				buf = practice_pad_right(spell_practice_label(i, labels_it), 70) + " " + how_good(ch->skills[i+1].learned);
				if(IsSpecialized(ch->skills[i+1].special)) {
					buf += " (special)";
				}
				buf += " \n\r";
				send_to_char(buf.c_str(),ch);
			}
		}
		return;
	}
	break;
	default:
		send_to_char("Quale classe??? oppure { a } per le altre conoscenze.\n\r", ch);
	}

	send_to_char("Vai dal tuo guildmaster per imparare quello che non conosci.\n\r", ch);

}







ACTION_FUNC(do_idea) {
	FILE* fl;
	char str[MAX_INPUT_LENGTH+20];

	if(IS_NPC(ch))        {
		send_to_char("Monsters can't have ideas - Go away.\n\r", ch);
		return;
	}

	/* skip whites */
	for(; isspace(*arg); arg++);

	if(!*arg)        {
		send_to_char
		("That doesn't sound like a good idea to me.. Sorry.\n\r",ch);
		return;
	}
	if(!(fl = fopen(IDEA_FILE, "a")))        {
		mudlog(LOG_ERROR,"%s:%s","do_idea",strerror(errno));
		send_to_char("Could not open the idea-file.\n\r", ch);
		return;
	}

	sprintf(str, "**%s: %s\n", GET_NAME(ch), arg);

	fputs(str, fl);
	fclose(fl);
	send_to_char("Ok. Thanks.\n\r", ch);
}


ACTION_FUNC(do_idea_new)
{
    if (IS_NPC(ch))
        send_to_char("Sei un MOSTRO! Ma se vuoi, scrivi il tuo suggerimento su www.nebbiearcane.it/forum/forum/first-forum :-)\n\r", ch);
    else
        send_to_char("Scrivi la tua idea su www.nebbiearcane.it/forum/forum/first-forum \n\rGrazie!\n\r", ch);
}



/* rirpristinato il comando typo, con 'checktypos' e' ora possibile vedere il file */
ACTION_FUNC(do_typo)
{
	FILE* fl;
	char str[MAX_INPUT_LENGTH+20];

	if(IS_NPC(ch))
    {
		send_to_char("I mostri non possono farlo!!!\n\r", ch);
		return;
	}

	/* skip whites */
	for(; isspace(*arg); arg++);

	if(!*arg)
    {
		send_to_char("Prego? Cosa volevi dire?\n\r",         ch);
		return;
	}

	if(!(fl = fopen(TYPO_FILE, "a")))
    {
		mudlog(LOG_ERROR,"%s:%s","do_typo",strerror(errno));
		send_to_char("Qualcosa e' andato storto, contatta gli Dei.\n\r", ch);
		return;
	}

	sprintf(str, "**%s[%d]: %s\n",
			GET_NAME(ch), ch->in_room, arg);
	fputs(str, fl);
	fclose(fl);

	send_to_char("Ok. Grazie.\n\r", ch);

    mail_to_god(ch, "Tethys", "Ti ha segnalato un typo, digita '$c0009checktypos list$c0007' per vederlo!\n\r\n\r");
    mail_to_god(ch, "Requiem", "Ti ha segnalato un typo, digita '$c0009checktypos list$c0007' per vederlo!\n\r\n\r");
    mail_to_god(ch, "Croneh", "Ti ha segnalato un typo, digita '$c0009checktypos list$c0007' per vederlo!\n\r\n\r");

    mudlog(LOG_PLAYERS,"%s reports a typo to the Gods.", GET_NAME(ch));
}

ACTION_FUNC(do_bug) {
	FILE* fl;
	char str[MAX_INPUT_LENGTH+20];
	/*
	 *       if (IS_NPC(ch))        {
	 *               send_to_char("You are a monster! Bug off!\n\r", ch);
	 *               return;
	 *       }
	 * */
	/* skip whites */
	for(; isspace(*arg); arg++);

	if(!*arg)        {
		send_to_char("Pardon?\n\r",ch);
		return;
	}
	if(!(fl = fopen(BUG_FILE, "a")))        {
		mudlog(LOG_ERROR,"%s:%s","do_bug",strerror(errno));
		send_to_char("Could not open the bug-file.\n\r", ch);
		return;
	}

	sprintf(str, "**%s[%d]: %s\n",
			GET_NAME(ch), ch->in_room, arg);
	fputs(str, fl);
	fclose(fl);
	send_to_char("Non sempre riesco a leggere i bug.\n\rPer cose urgenti scrivetemi a alar@aspide.it. Grazie!", ch);
}

ACTION_FUNC(do_bug_new)
{
    if (IS_NPC(ch))
        send_to_char("Sei un MOSTRO! Ma se vuoi, segnala il problema su www.nebbiearcane.it/forum/forum/bugs :-)\n\r", ch);
    else
        send_to_char("Segnalaci il problema su www.nebbiearcane.it/forum/forum/bugs \n\rGrazie!\n\r", ch);
}

ACTION_FUNC(do_brief) {
	if(IS_NPC(ch)) {
		if(IS_SET(ch->specials.act, ACT_POLYSELF)) {
			send_to_char("Puoi farlo solo nella tua forma originale.\n\r", ch);
		}
		return;
	}

	if(IS_SET(ch->specials.act, PLR_BRIEF)) {
		send_to_char("Brief mode off.\n\r", ch);
		REMOVE_BIT(ch->specials.act, PLR_BRIEF);
	}
	else {
		send_to_char("Brief mode on.\n\r", ch);
		SET_BIT(ch->specials.act, PLR_BRIEF);
	}
}


ACTION_FUNC(do_compact) {
	if(IS_NPC(ch)) {
		return;
	}

	if(IS_SET(ch->specials.act, PLR_COMPACT))        {
		send_to_char("You are now in the uncompacted mode.\n\r", ch);
		REMOVE_BIT(ch->specials.act, PLR_COMPACT);
	}
	else        {
		send_to_char("You are now in compact mode.\n\r", ch);
		SET_BIT(ch->specials.act, PLR_COMPACT);
	}
}


char* Condition(struct char_data* ch) {
	int   c;
	static char buf[100];
	static char* p;
#if 0
	float a, b, t;

	a = (float)GET_HIT(ch);
	b = (float)GET_MAX_HIT(ch);

	t = a / b;
#endif
	c = (100 * GET_HIT(ch)) / GET_MAX_HIT(ch);

	strcpy(buf, how_good(c));
	p = buf;
	return(p);

}

char* Tiredness(struct char_data* ch) {
	int   c;
	static char buf[100];
	static char* p;
#if 0
	float a, b, t;

	a = (float)GET_MOVE(ch);
	b = (float)GET_MAX_MOVE(ch);

	t = a / b;
#endif
	c = (100 * GET_MOVE(ch)) / GET_MAX_MOVE(ch);

	strcpy(buf, how_good(c));
	p = buf;
	return(p);

}
ACTION_FUNC(do_group) {
	char name[256], buf[256];
	struct char_data* victim, *k;
	struct follow_type* f;
	bool found;

	const char* rand_groupname[] = {
		"I predatori delle Nebbie",
		"Il clan mcLeod",
		"I camminatori",
		"Gli straccioni di Xannie",
		"I rinnegati di Alar",
		"I seguaci di Darkstar",
		"I cacciatori di Draghi",
        "I defunti di LadyOfPain",
        "I buggati di Requiem",
        "I devoti della Luna di Isildur",
        "Le fotomonelle di Flyp",
        "I fumatori di pipa di Jethro",
        "Gli infortunati di Denethor",
        "I connessi di Ryltar",
        "Le $c0008Ombre$c0007"
	};

	const int nMaxGroupName = 14;

	only_argument(arg, name);

	if(!*name) {
		if(!IS_AFFECTED(ch, AFF_GROUP)) {
			send_to_char("But you are a member of no group?!\n\r", ch);
		}
		else {
			if(ch->specials.group_name) {
				sprintf(buf,"$c0015Your group \"%s\" consists of:", ch->specials.group_name);
			}
			else if(ch->master && ch->master->specials.group_name) {
				sprintf(buf,"$c0015Your group \"%s\" consists of:", ch->master->specials.group_name);
			}
			else {
				sprintf(buf,"$c0015Your group consists of:");
			}
			act(buf,FALSE,ch,0,0,TO_CHAR);
			if(ch->master) {
				k = ch->master;
			}
			else {
				k = ch;
			}

			if(IS_AFFECTED(k, AFF_GROUP) &&
					GET_MAX_HIT(k) >0 &&
					GET_MAX_MANA(k) >0 &&
					GET_MAX_MOVE(k) >0) {
				sprintf(buf, "$c0014    %-15s $c0011(Head of group) $c0006HP:%2.0f%% MANA:%2.0f%% MV:%2.0f%%",
						fname(k->player.name),
						(static_cast<float>(GET_HIT(k)) / static_cast<int>(GET_MAX_HIT(k))) * 100.0+0.5,
						(static_cast<float>(GET_MANA(k))/ static_cast<int>(GET_MAX_MANA(k))) * 100.0+0.5,
						(static_cast<float>(GET_MOVE(k))/ static_cast<int>(GET_MAX_MOVE(k))) * 100.0+0.5
					   );
				act(buf,FALSE,ch, 0, k, TO_CHAR);

			}

			for(f=k->followers; f; f=f->next) {
				if(IS_AFFECTED(f->follower, AFF_GROUP) &&
						GET_MAX_HIT(f->follower) >0 &&
						GET_MAX_MANA(f->follower) >0 &&
						GET_MAX_MOVE(f->follower) >0) {
					sprintf(buf, "$c0014    %-15s             $c0011%s $c0006HP:%2.0f%% MANA:%2.0f%% MV:%2.0f%%",
							fname(f->follower->player.name),
							(IS_AFFECTED2(f->follower,AFF2_CON_ORDER))?"(O)":"   ",
							((float)GET_HIT(f->follower) /(int)GET_MAX_HIT(f->follower)) *100.0+0.5,
							((float)GET_MANA(f->follower)/(int)GET_MAX_MANA(f->follower)) * 100.0+0.5,
							((float)GET_MOVE(f->follower)/(int)GET_MAX_MOVE(f->follower)) * 100.0+0.5);
					act(buf,FALSE,ch, 0, f->follower, TO_CHAR);
				}
			}
		}

		return;
	}

	if(!(victim = get_char_room_vis(ch, name))) {
		send_to_char("No one here by that name.\n\r", ch);
	}
	else {

		if(ch->master) {
			act("You can not enroll group members without being head of a group.",
				FALSE, ch, 0, 0, TO_CHAR);
			return;
		}

		found = FALSE;

		if(victim == ch) {
			found = TRUE;
		}
		else {
			for(f=ch->followers; f; f=f->next) {
				if(f->follower == victim) {
					found = TRUE;
					break;
				}
			}
		}

		if(found) {
			if(IS_AFFECTED(victim, AFF_GROUP)) {
				act("$n has been kicked out of $N's group!", FALSE, victim, 0, ch, TO_ROOM);
				act("You are no longer a member of $N's group!", FALSE, victim, 0, ch, TO_CHAR);
				REMOVE_BIT(victim->specials.affected_by, AFF_GROUP);
				REMOVE_BIT(victim->specials.affected_by2, AFF2_CON_ORDER);
			}
			else {
				if(IS_IMMORTAL(victim) && !IS_IMMORTAL(ch)) {
					act("You really don't want $N in your group.", FALSE, ch, 0, victim, TO_CHAR);
					return;
				}
				if(IS_IMMORTAL(ch) && !IS_IMMORTAL(victim)) {
					act("Now now.  That would be CHEATING!",FALSE,ch,0,0,TO_CHAR);
					return;
				}
				act("$n is now a member of $N's group.",
					FALSE, victim, 0, ch, TO_ROOM);
				act("You are now a member of $N's group.",
					FALSE, victim, 0, ch, TO_CHAR);
				SET_BIT(victim->specials.affected_by, AFF_GROUP);
				REMOVE_BIT(victim->specials.affected_by2, AFF2_CON_ORDER);
				SET_BIT(ch->specials.affected_by, AFF_GROUP);
				REMOVE_BIT(ch->specials.affected_by2, AFF2_CON_ORDER);

				/* set group name if not one */
				if(!ch->master && !ch->specials.group_name && ch->followers) {
					int gnum=number(0, nMaxGroupName);
					ch->specials.group_name = strdup(rand_groupname[ gnum ]);
					sprintf(buf,"You form <%s> adventuring group!",rand_groupname[gnum]);
					act(buf,FALSE,ch,0,0,TO_CHAR);
				}
			}
		}
		else {
			act("$N must follow you, to enter the group",
				FALSE, ch, 0, victim, TO_CHAR);
		}
	}
}

ACTION_FUNC(do_group_name) {
	int count;
	struct follow_type* f;

	/* check to see if this person is the master */
	if(ch->master || !IS_AFFECTED(ch, AFF_GROUP)) {
		send_to_char("You aren't the master of a group.\n\r", ch);
		return;
	}
	/* check to see at least 2 pcs in group      */
	for(count=0,f=ch->followers; f; f=f->next) {
		if(IS_AFFECTED(f->follower, AFF_GROUP) && IS_PC(f->follower)) {
			count++;
		}
	}
	if(count < 1) {
		send_to_char("You can't have a group with just one player!\n\r", ch);
		return;
	}
	/* free the old ch->specials.group_name           */
	if(ch->specials.group_name) {
		free(ch->specials.group_name);
	}
	/* set ch->specials.group_name to the argument    */
	for(; *arg==' '; arg++);
	send_to_char("\n\rSetting your group name to :", ch);
	send_to_char(arg, ch);
	send_to_char("\n\r",ch);
	ch->specials.group_name = strdup(arg);

}

namespace {

/* Oggetto con la pergamena della memoria o la pozione del destino in un qualsiasi slot. */
[[nodiscard]] bool obj_has_level_hp_spell(const struct obj_data* obj) {
	return std::any_of(std::begin(obj->obj_flags.value), std::end(obj->obj_flags.value),
					   [](int v) { return v == SPELL_RICORDO_HP || v == SPELL_DESTINO_HP; });
}

/*
 * Mob e pg polimorfati non possono usarli; l'oggetto deve essere personale (ITEM2_PERSONAL)
 * di chi lo usa (pers_on su chi beve o recita, immortali compresi, anche su bersaglio altrui).
 * Rifiuto: niente effetto, l'oggetto resta.
 */
[[nodiscard]] bool level_hp_item_blocked(struct char_data* ch, struct obj_data* obj) {
	if(!obj_has_level_hp_spell(obj)) {
		return false;
	}
	if(IS_NPC(ch) || IS_POLY(ch)) {
		act("$p resta muta fra le tue mani: la sua magia riconosce solo il tuo vero corpo.",
			FALSE, ch, obj, nullptr, TO_CHAR);
		return true;
	}
	if(!IS_OBJ_STAT2(obj, ITEM2_PERSONAL)) {
		act("$p non porta il nome di nessuno: la sua magia dorme e non si sveglia per te.",
			FALSE, ch, obj, nullptr, TO_CHAR);
		return true;
	}
	if(!pers_on(ch, obj)) {
		act("$p porta il nome di qualcun altro: la sua magia non risponde alla tua voce.",
			FALSE, ch, obj, nullptr, TO_CHAR);
		return true;
	}
	return false;
}

/* Pozione del destino senza storico leggibile (DB giu' o nessuna riga): l'oggetto resta. */
[[nodiscard]] bool destino_potion_unready(struct char_data* ch, const struct obj_data* obj) {
	if(std::none_of(std::begin(obj->obj_flags.value), std::end(obj->obj_flags.value),
					[](int v) { return v == SPELL_DESTINO_HP; })) {
		return false;
	}
	if(level_hp_db_has_rows(ch).value_or(false)) {
		return false;
	}
	mudlog(LOG_CHECK, "do_quaff: pozione del destino rifiutata a %s (storico assente o errore DB)", GET_NAME(ch));
	send_to_char("La pozione ribolle ma non si lascia bere, riprova piu' tardi.\n\r", ch);
	return true;
}

} // namespace

ACTION_FUNC(do_quaff) {
	char buf[MAX_INPUT_LENGTH];
	struct obj_data* temp;
	int i;
	bool equipped;

	equipped = FALSE;

	only_argument(arg,buf);

	if(!(temp = get_obj_in_list_vis(ch,buf,ch->carrying))) {
		temp = ch->equipment[HOLD];
		equipped = TRUE;
		if((temp==0) || !isname(buf, temp->name)) {
			act("You do not have that item.",FALSE,ch,0,0,TO_CHAR);
			return;
		}
	}
	/* Blocco minimo (do_quaff non rifattorizzata, niente compilazione). */
	if(level_hp_item_blocked(ch, temp) || destino_potion_unready(ch, temp)) {
		return;
	}

	if(temp->obj_flags.type_flag!=ITEM_POTION) {
		act("You can only quaff potions.",FALSE,ch,0,0,TO_CHAR);
		return;
	}
	if(air_bubble_potion_refusal(ch, temp)) {
		return;
	}

	/* globo anti-magia: non riesci a berla (niente consumo, pancia, lag) */
	if(anti_magic_shields(ch, ch)) {
		act("Il tuo globo $c0012anti-magia$c0007 respinge $p: non riesci a berla.",
			FALSE, ch, temp, 0, TO_CHAR);
		act("Il globo $c0012anti-magia$c0007 di $n respinge $p.",
			TRUE, ch, temp, 0, TO_ROOM);
		return;
	}

	if(!IS_IMMORTAL(ch)) {
		if(GET_COND(ch,FULL)>23) {
			act("Your stomach can't contain anymore!",FALSE,ch,0,0,TO_CHAR);
			return;
		}
		else {
			GET_COND(ch, FULL)+=1;
		}
	}

	/*  my stuff */
	if(ch->specials.fighting) {
		const long long roll = static_cast<long long>(number(1, 20));
		bool drop_potion = false;
		if(equipped) {
			drop_potion = roll > static_cast<long long>(ch->abilities.dex);
		}
		else {
			if(ch->abilities.dex <= 4) {
				drop_potion = true;
			}
			else {
				drop_potion = roll > static_cast<long long>(ch->abilities.dex - 4);
			}
		}
		if(drop_potion) {
			act("$n is jolted and drops $p!  It shatters!",
				TRUE, ch, temp, 0, TO_ROOM);
			act("You arm is jolted and $p flies from your hand, *SMASH*",
				TRUE, ch, temp, 0, TO_CHAR);
			if(equipped) {
				temp = unequip_char(ch, HOLD);
			}
			extract_obj(temp);
			return;
		}
	}

	act("$n quaffs $p.", TRUE, ch, temp, 0, TO_ROOM);
	act("You quaff $p which dissolves.",FALSE, ch, temp,0, TO_CHAR);
	{
		const OutputBatch batch; /* righe uguali raggruppate (xN) */
		for(i=1; i<4; i++) {
			if(temp->obj_flags.value[i] >= 1) {
				((*spell_info[temp->obj_flags.value[i]].spell_pointer)(static_cast<byte>(temp->obj_flags.value[0]), ch, "", SPELL_TYPE_POTION, ch, temp));
			}
		}
	}
	if(equipped) {
		temp = unequip_char(ch, HOLD);
	}

	extract_obj(temp);

	WAIT_STATE(ch, PULSE_VIOLENCE);

}


ACTION_FUNC(do_recite) {
	char buf[MAX_INPUT_LENGTH];
	struct obj_data* scroll, *obj;
	struct char_data* victim;
	int i, bits;
	bool equipped;

	equipped = FALSE;
	obj = 0;
	victim = 0;

	if(!ch->skills) {
		return;
	}

	arg = one_argument(arg,buf);

	if(!(scroll = get_obj_in_list_vis(ch,buf,ch->carrying))) {
		scroll = ch->equipment[HOLD];
		equipped = TRUE;
		if((scroll==0) || !isname(buf, scroll->name)) {
			act("You do not have that item.",FALSE,ch,0,0,TO_CHAR);
			return;
		}
	}

	if(scroll->obj_flags.type_flag!=ITEM_SCROLL) {
		act("Recite is normally used for scrolls.",FALSE,ch,0,0,TO_CHAR);
		return;
	}
	/* Blocco minimo (do_recite non rifattorizzata, niente compilazione). */
	if(level_hp_item_blocked(ch, scroll)) {
		return;
	}

	if(*arg) {
		bits = generic_find(arg, FIND_OBJ_INV | FIND_OBJ_ROOM |
							FIND_OBJ_EQUIP | FIND_CHAR_ROOM, ch, &victim, &obj);
		if(bits == 0) {
			send_to_char("No such thing around to recite the scroll on.\n\r", ch);
			return;
		}
	}
	else {
		victim = ch;
	}

	if(!HasClass(ch, CLASS_MAGIC_USER) &&
			!HasClass(ch, CLASS_CLERIC) &&
			!HasClass(ch, CLASS_SORCERER)) {
		if(number(1,95) > ch->skills[SKILL_READ_MAGIC].learned ||
				ch->skills[SKILL_READ_MAGIC].learned == 0) {
			WAIT_STATE(ch, PULSE_VIOLENCE*3);
			send_to_char("After several seconds of study, your head hurts trying "
						 "to understand.\n\r", ch);
			return;
		}
	}

	/* Pergamena della memoria: i mortali solo su se stessi, gli immortali anche su un
	 * altro pg. Rifiuto o nulla da cambiare: la pergamena non si consuma.
	 * Solo questo blocco: do_recite non e' rifattorizzata (niente compilazione). */
	if(scroll->obj_flags.value[0] > 0 &&
			(scroll->obj_flags.value[1] == SPELL_RICORDO_HP || scroll->obj_flags.value[2] == SPELL_RICORDO_HP ||
			 scroll->obj_flags.value[3] == SPELL_RICORDO_HP)) {
		if(victim != ch && !IS_IMMORTAL(ch)) {
			act("Le rune di $p restano spente: questa memoria parla solo a chi la legge.",
				FALSE, ch, scroll, nullptr, TO_CHAR);
			return;
		}
		if(victim == nullptr || IS_NPC(victim)) {
			act("Le rune di $p non trovano nessun ricordo da risvegliare li'.",
				FALSE, ch, scroll, nullptr, TO_CHAR);
			return;
		}
		if(level_hp_matches_base(victim)) {
			if(victim == ch) {
				act("Scorri le rune di $p, ma restano spente: il tuo corpo ricorda gia' tutto, tienila per tempi peggiori.",
					FALSE, ch, scroll, nullptr, TO_CHAR);
			}
			else {
				act("Le rune di $p restano spente: $N ricorda gia' tutto, non serve sprecarla.",
					FALSE, ch, scroll, victim, TO_CHAR);
			}
			return;
		}
	}

	/* Blocco minimo (do_recite): bersaglio intoccabile per una magia violenta, la pergamena resta. */
	if(victim != nullptr && victim != ch) {
		for(int s = 1; s < 4; ++s) {
			const int sp = scroll->obj_flags.value[s];
			if(sp >= 1 && IS_SET(spell_info[sp].targets, TAR_VIOLENT)) {
				if(combat_denied_notify(ch, victim, sp) || immortal_pc_denied_notify(ch, victim)) {
					return;
				}
				break;
			}
		}
	}
	act("$n recites $p.", TRUE, ch, scroll, 0, TO_ROOM);
	act("You recite $p which bursts into flame.",FALSE,ch,scroll,0,TO_CHAR);

	for(i = 1; i < 4; i++) {
		if(scroll->obj_flags.value[0] > 0) {
			/* spells for casting */
			if(scroll->obj_flags.value[i] >= 1) {
				if(IS_SET(spell_info[scroll->obj_flags.value[i]].targets,
						  TAR_VIOLENT) &&
						check_peaceful(ch, "Impolite magic is banned here.")) {
					continue;
				}

				if(check_nomagic(ch,"The magic is blocked by unknown forces.\n\r",
								 "The magic dissolves powerlessly")) {
					continue;
				}

				void (*pSpellFunc)(byte, struct char_data*, const char*, int,
								   struct char_data*, struct obj_data*);
				pSpellFunc = spell_info[scroll->obj_flags.value[i]].spell_pointer;

				if(pSpellFunc) {
					const OutputBatch batch; /* righe uguali raggruppate (xN) */
					(*pSpellFunc)(static_cast<byte>(scroll->obj_flags.value[0]), ch, "",
								  SPELL_TYPE_SCROLL, victim, obj);
				}
				else
					send_to_char("Questa pergamena non sembra sortire alcun effetto.",
								 ch);
			}
		}
		else {
			/* this is a learning scroll */
			//if (scroll->obj_flags.value[0] < -30)  /* max learning is 30% */
			//  scroll->obj_flags.value[0] = -30;

			if(scroll->obj_flags.value[i] > 0) {
				/* positive learning */
				if(ch->skills) {
					if((ch->skills[scroll->obj_flags.value[i]].learned -
							scroll->obj_flags.value[0]) <= 95)
						ch->skills[scroll->obj_flags.value[i]].learned +=
							(-scroll->obj_flags.value[0]);
				}
			}
			else {
				/* negative learning (cursed */
				if(scroll->obj_flags.value[i] < 0) {
					/* 0 = blank */
					if(ch->skills) {
						if(ch->skills[-scroll->obj_flags.value[i]].learned > 0)
							ch->skills[-scroll->obj_flags.value[i]].learned +=
								scroll->obj_flags.value[0];
						ch->skills[-scroll->obj_flags.value[i]].learned =
							MAX(0, ch->skills[scroll->obj_flags.value[i]].learned);
					}
				}
			}
		}
	}
	if(equipped) {
		scroll = unequip_char(ch, HOLD);
	}

	extract_obj(scroll);

}



ACTION_FUNC(do_use) {
	char buf[MAX_INPUT_LENGTH];
	struct char_data* tmp_char;
	struct obj_data* tmp_object, *stick;

	int bits, vnum = 0;

	arg = one_argument(arg,buf);

	if(ch->equipment[HOLD] == 0 ||
			!isname(buf, ch->equipment[HOLD]->name)) {

		act("You do not hold that item in your hand.",FALSE,ch,0,0,TO_CHAR);

		return;
	}

#if 0
	if(!IS_PC(ch) && ch->master) {
		act("$n looks confused, and shrugs helplessly", FALSE, ch, 0, 0, TO_ROOM);
		return;
	}
#endif

	if(RIDDEN(ch)) {
		return;
	}

	stick = ch->equipment[HOLD];

	if(stick->obj_flags.type_flag == ITEM_STAFF)  {

		act("$n taps $p three times on the ground.",TRUE, ch, stick, 0,TO_ROOM);
		act("You tap $p three times on the ground.",FALSE,ch, stick, 0,TO_CHAR);
		if(stick->obj_flags.value[2] > 0) {   /* Is there any charges left? */
			/* Blocco minimo (do_use, bastone): magia violenta, pace, intoccabili e
			 * PK/consenso prima di spendere la carica. */
			const int staff_spl = stick->obj_flags.value[3];
			if(IS_SET(spell_info[staff_spl].targets, TAR_VIOLENT)) {
				if(check_peaceful(ch, "C'e' troppa pace qui per usare magie ostili.\n\r")) {
					return;
				}
				bool staff_skipped = false;
				bool staff_target = false;
				for(char_data* u = real_roomp(ch->in_room)->people; u != nullptr; u = u->next_in_room) {
					if(u == ch || in_group(ch, u)) {
						continue;
					}
					if(area_target_untouchable(ch, u) || combat_is_denied(ch, u, staff_spl)) {
						staff_skipped = true;
					}
					else {
						staff_target = true;
					}
				}
				if(staff_skipped && !staff_target) {
					area_skip_notice(ch, true);
					area_no_target_notice(ch);
					return;
				}
			}
			stick->obj_flags.value[2]--;

			if(check_nomagic(ch,"The magic is blocked by unknown forces.",
							 "The magic is blocked by unknown forces.")) {
				return;
			}

			{
				const StaffSpellScope staff_spell(staff_spl);
				const OutputBatch batch; /* righe uguali raggruppate (xN) */
				((*spell_info[staff_spl].spell_pointer)
				 (static_cast<byte>(stick->obj_flags.value[0]), ch, "", SPELL_TYPE_STAFF, nullptr, nullptr));
			}
			WAIT_STATE(ch, PULSE_VIOLENCE);
		}
		else {
			send_to_char("The staff seems powerless.\n\r", ch);
		}
	}
	else if(stick->obj_flags.type_flag == ITEM_WAND) {

		bits = generic_find(arg, FIND_CHAR_ROOM | FIND_OBJ_INV |
							FIND_OBJ_ROOM | FIND_OBJ_EQUIP, ch, &tmp_char, &tmp_object);

		if(bits) {
			struct spell_info_type*        spellp;

			spellp = spell_info + (stick->obj_flags.value[3]);

			if(bits == FIND_CHAR_ROOM) {
				act("$n point $p at $N.", TRUE, ch, stick, tmp_char, TO_ROOM);
				act("You point $p at $N.",FALSE,ch, stick, tmp_char, TO_CHAR);
			}
			else {
				act("$n point $p at $P.", TRUE, ch, stick, tmp_object, TO_ROOM);
				act("You point $p at $P.",FALSE,ch, stick, tmp_object, TO_CHAR);
			}

			if(IS_SET(spellp->targets, TAR_VIOLENT) &&
					check_peaceful(ch, "Impolite magic is banned here.")) {
				return;
			}
			/* Blocco minimo (do_use, bacchetta): bersaglio intoccabile, la carica resta. */
			if(bits == FIND_CHAR_ROOM && tmp_char != nullptr && tmp_char != ch &&
					IS_SET(spellp->targets, TAR_VIOLENT) &&
					(combat_denied_notify(ch, tmp_char, stick->obj_flags.value[3]) ||
					 immortal_pc_denied_notify(ch, tmp_char))) {
				return;
			}

			if(stick->obj_flags.value[2] > 0) {
				/* Is there any charges left? */
				stick->obj_flags.value[2]--;

				if(check_nomagic(ch, "The magic is blocked by unknown forces.",
								 "The magic is blocked by unknown forces.")) {
					return;
				}

				{
					const OutputBatch batch; /* righe uguali raggruppate (xN) */
					((*spellp->spell_pointer)(static_cast<byte>(stick->obj_flags.value[0]), ch, "",
											  SPELL_TYPE_WAND, tmp_char, tmp_object));
				}
				WAIT_STATE(ch, PULSE_VIOLENCE);
			}
			else {
				send_to_char("The wand seems powerless.\n\r", ch);
			}
		}
		else {
			send_to_char("What should the wand be pointed at?\n\r", ch);
		}
	}
    else if(stick->obj_flags.type_flag == ITEM_TREASURE &&
            is_achie_dust_vnum(
                (vnum = (stick->item_number >= 0) ? obj_index[stick->item_number].iVNum
                                                 : 0)))
    {
        string sbch, sbroom;
        char risultato[255];
        int percent, bonus = 1, i;
        bool found = FALSE;

        tmp_object = get_obj_in_list_vis(ch, arg, ch->carrying);

        if(tmp_object)
        {
            if(IS_RARE(tmp_object))
            {
                act("Non puoi spargere la polvere su $p.", FALSE, ch, tmp_object, 0, TO_CHAR);
                return;
            }

            if(!pers_on(ch, stick))
            {
                act("Non puoi spargere $p da nessuna parte, non e' tua!", FALSE, ch, stick, 0, TO_CHAR);
                return;
            }

            if(IS_OBJ_STAT2(tmp_object, ITEM2_PERSONAL) && !pers_on(ch, tmp_object))
            {
                act("Non puoi farlo, $p non ti appartiene!", FALSE, ch, tmp_object, 0, TO_CHAR);
                return;
            }

            boost::format fmt("%s $p su %s.\n\r");
            fmt % "Spargi" % tmp_object->short_description;
            sbch.append(fmt.str().c_str());
            fmt.clear();
            fmt % "$n sparge" % tmp_object->short_description;
            sbroom.append(fmt.str().c_str());
            fmt.clear();

            percent = number(1, 100);
            if(IS_PRINCE(ch))
            {
                percent += 1;
            }

            if(percent >= 95)
            {
                bonus += 1;
                sprintf(risultato, "Una $c0011luce dorata$c0007 si diffonde tutto intorno per poi venir risucchiata dentro %s.\n\r", tmp_object->short_description);
            }
            else if(percent >= 100)
            {
                bonus += 1;
                sprintf(risultato, "Una $c0015cascata di luce$c0007 scende su %s.\n\r", tmp_object->short_description);
            }
            else
            {
                sprintf(risultato, "Un'intensa $c0015luce$c0007 avvolge %s per un attimo per poi spengersi.\n\r", tmp_object->short_description);
            }

            sbch.append(risultato);
            sbroom.append(risultato);

            for(i = 0; i < MAX_OBJ_AFFECT; i++)
            {
                if(tmp_object->affected[i].location == stick->affected[0].location)
                {
                    if(stick->affected[0].location == APPLY_SPELLFAIL)
                    {
                        tmp_object->affected[i].modifier -= bonus;
                    }
                    else
                    {
                        tmp_object->affected[i].modifier += bonus;
                    }
                    found = TRUE;
                    break;
                }
            }

            if(!found)
            {
                for(i = 0; i < MAX_OBJ_AFFECT; i++)
                {
                    if(tmp_object->affected[i].location == APPLY_NONE)
                    {
                        tmp_object->affected[i].location = stick->affected[0].location;
                        if(stick->affected[0].location == APPLY_SPELLFAIL)
                        {
                            tmp_object->affected[i].modifier -= bonus;
                        }
                        else
                        {
                            tmp_object->affected[i].modifier += bonus;
                        }
                        found = TRUE;
                        break;
                    }
                }
            }

            if(!found)
            {
                act("Non puoi spargere questo tipo di polvere su $p!", FALSE, ch, tmp_object, 0, TO_CHAR);
                return;
            }

            edit_pool_note_player_dust(tmp_object, ch, stick->affected[0].location, bonus);

            act(sbch.c_str(), FALSE, ch, stick, 0, TO_CHAR);
            act(sbroom.c_str(),TRUE ,ch, stick, 0, TO_ROOM);
            if(!pers_on(ch, tmp_object))
            {
                SetPersonOnSave(ch, tmp_object);
            }
            unequip_char(ch, HOLD);
            extract_obj(stick);
        }
        else
        {
            act("Non hai niente del genere con te! Su cosa vuoi spargere $p?", FALSE, ch, stick, 0, TO_CHAR);
            return;
        }
    }
    else if((vnum = (stick->item_number >= 0) ? obj_index[stick->item_number].iVNum : 0) == NILMYS_FLASK)
    {
        struct obj_data* arkhat_equip;
        struct char_data* Arkhat;
        int r_num = 0, wait_ch = 0, wait_party = 0, rune;

        arg = one_argument(arg, buf);

        if(!strcmp("punta", buf))
        {
            switch(ch->in_room)
            {
                case 9115:
                {
                    if(!IS_SET(stick->iGeneric, NILMYS_PORTAL_ONE))
                    {
                        act("\n\r$c0011Cospargi con cura, ma anche con un certo ribrezzo, il liquido sulla punta rituale,\n\r$c0011cercando di coprire interamente la figura.", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0011$n$c0011 cosparge con cura il liquido di $p$c0011 sulla punta rituale.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        stick->iGeneric += NILMYS_PORTAL_ONE;
                        wait_ch = 3;
                        wait_party = 2;
                    }
                    else
                    {
                        act("\n\r$c0010Ti avvicini punta rituale e ti rendi conto che un liquido viscoso la copre interamente.\n\r", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0010$n$c0011 si avvicina alla punta rituale, ma subito dopo fa un passo indietro.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        wait_ch = 2;
                        wait_party = 1;
												return;
                    }
                }
                    break;

                case 9116:
                {
                    if(!IS_SET(stick->iGeneric, NILMYS_PORTAL_TWO))
                    {
                        act("\n\r$c0011Cospargi con cura, ma anche con un certo ribrezzo, il liquido sulla punta rituale,\n\r$c0011cercando di coprire interamente la figura.", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0011$n$c0011 cosparge con cura il liquido di $p$c0011 sulla punta rituale.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        stick->iGeneric += NILMYS_PORTAL_TWO;
                        wait_ch = 3;
                        wait_party = 2;
                    }
                    else
                    {
                        act("\n\r$c0010Ti avvicini punta rituale e ti rendi conto che un liquido viscoso la copre interamente.\n\r", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0010$n$c0011 si avvicina alla punta rituale, ma subito dopo fa un passo indietro.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        wait_ch = 2;
                        wait_party = 1;
												return;
                    }
                }
                    break;

                case 9117:
                {
                    if(!IS_SET(stick->iGeneric, NILMYS_PORTAL_THREE))
                    {
                        act("\n\r$c0011Cospargi con cura, ma anche con un certo ribrezzo, il liquido sulla punta rituale,\n\r$c0011cercando di coprire interamente la figura.", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0011$n$c0011 cosparge con cura il liquido di $p$c0011 sulla punta rituale.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        stick->iGeneric += NILMYS_PORTAL_THREE;
                        wait_ch = 3;
                        wait_party = 2;
                    }
                    else
                    {
                        act("\n\r$c0010Ti avvicini punta rituale e ti rendi conto che un liquido viscoso la copre interamente.\n\r", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0010$n$c0011 si avvicina alla punta rituale, ma subito dopo fa un passo indietro.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        wait_ch = 2;
                        wait_party = 1;
												return;
                    }
                }
                    break;

                case 9118:
                {
                    if(!IS_SET(stick->iGeneric, NILMYS_PORTAL_FOUR))
                    {
                        act("\n\r$c0011Cospargi con cura, ma anche con un certo ribrezzo, il liquido sulla punta rituale,\n\r$c0011cercando di coprire interamente la figura.", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0011$n$c0011 cosparge con cura il liquido di $p$c0011 sulla punta rituale.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        stick->iGeneric += NILMYS_PORTAL_FOUR;
                        wait_ch = 3;
                        wait_party = 2;
                    }
                    else
                    {
                        act("\n\r$c0010Ti avvicini punta rituale e ti rendi conto che un liquido viscoso la copre interamente.\n\r", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0010$n$c0011 si avvicina alla punta rituale, ma subito dopo fa un passo indietro.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        wait_ch = 2;
                        wait_party = 1;
												return;
                    }
                }
                    break;

                case 9119:
                {
                    if(!IS_SET(stick->iGeneric, NILMYS_PORTAL_FIVE))
                    {
                        act("\n\r$c0011Cospargi con cura, ma anche con un certo ribrezzo, il liquido sulla punta rituale,\n\r$c0011cercando di coprire interamente la figura.", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0011$n$c0011 cosparge con cura il liquido di $p$c0011 sulla punta rituale.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        stick->iGeneric += NILMYS_PORTAL_FIVE;
                        wait_ch = 3;
                        wait_party = 2;
                    }
                    else
                    {
                        act("\n\r$c0010Ti avvicini punta rituale e ti rendi conto che un liquido viscoso la copre interamente.\n\r", FALSE, ch, NULL, NULL, TO_CHAR);
                        act("\n\r$c0010$n$c0011 si avvicina alla punta rituale, ma subito dopo fa un passo indietro.\n\r", FALSE, ch, stick, NULL, TO_ROOM);
                        wait_ch = 2;
                        wait_party = 1;
												return;
                    }
                }
                    break;

                default:
                    act("Non vedi nessuna punta qui.", FALSE, ch, NULL, NULL, TO_CHAR);
                    return;
                    break;
            }

            // lagghiamo chi usa l'ampolla e il party per evitare furbate
            for(tmp_char = real_roomp(ch->in_room)->people; tmp_char; tmp_char = tmp_char->next_in_room)
            {
                if(tmp_char == ch)
                {
                    WAIT_STATE(ch, PULSE_VIOLENCE * wait_ch);
                }
                else if(tmp_char && is_same_group(ch, tmp_char))
                {
                    WAIT_STATE(tmp_char, PULSE_VIOLENCE * wait_party);
                }
            }

            if(stick->iGeneric == NILMYS_PORTAL_ONE + NILMYS_PORTAL_TWO + NILMYS_PORTAL_THREE + NILMYS_PORTAL_FOUR + NILMYS_PORTAL_FIVE)
            {
                rune = number(1, 3);

                for(tmp_char = real_roomp(ch->in_room)->people; tmp_char; tmp_char = tmp_char->next_in_room)
                {
                    if(IS_PC(tmp_char))
                    {
                        if(tmp_char == ch)
                        {
                            ch->generic = 10;
                            ch->commandp = rune;
                        }
                        else if(tmp_char && (is_same_group(ch, tmp_char) || ch->master == tmp_char->master || ch->master == tmp_char || ch == tmp_char->master))
                        {
                            tmp_char->generic = 10;
                            tmp_char->commandp = rune;
                        }
                    }
                }

                send_to_all("\n\r\n\r");
                send_to_all("$c0008La voce di $c0013Arkhat$c0008, il Dio Divoratore, tuona:\n\r");
                send_to_all("$c0008 'Ho aspettato centinaia di vite mortali per potermi manifestare in questo mondo.$c0007\n\r");
                send_to_all("$c0008  Inutile insetto hai compiuto il tuo ultimo errore.'\n\r");
                send_to_all("\n\r\n\r");

                if((Arkhat = read_mobile(real_mobile(ARKHAT_GOD), REAL)))
                {
                    char_to_room(Arkhat, ARKHAT_GOD_ROOM);

                    r_num = real_object(LOST_SOUL_EQ);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, WEAR_NECK_1);

                    r_num = real_object(LOST_SOUL_EQ);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, WEAR_BODY);

                    r_num = real_object(LOST_SOUL_EQ);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, WEAR_HEAD);

                    r_num = real_object(LOST_SOUL_EQ);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, WEAR_FEET);

                    r_num = real_object(LOST_SOUL_EQ);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, WEAR_ARMS);

                    r_num = real_object(LOST_SOUL_EQ);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, WEAR_ABOUT);

                    r_num = real_object(LOST_SOUL_EQ);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, WEAR_BACK);

                    r_num = real_object(LOST_SOUL_EQ);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, WEAR_EYES);

                    r_num = real_object(NILNYS_VICTORY_KEY);
                    arkhat_equip = read_object(r_num, REAL);
                    obj_to_char(arkhat_equip, Arkhat);
                    obj_from_char(arkhat_equip);
                    equip_char(Arkhat, arkhat_equip, HOLD);

                    send_to_zone("$c0015[$c0013Arkhat$c0007, il Dio Divoratore$c0015] dice '$c0009ORA CHE SONO LIBERO NESSUNO HA PIU' SPERANZA!$c0015'\n\r\n\r", Arkhat);
                    send_to_zone("$c0015[$c0013Arkhat$c0007, il Dio Divoratore$c0015] dice '$c0009ADESSO MORIRETE!$c0015'\n\r\n\r", Arkhat);
                    return;
                }
            }
        }
        else
        {
            act("Su cosa vuoi usare $p?", FALSE, ch, stick, NULL, TO_CHAR);
            return;
        }
    }
    else if((vnum = (stick->item_number >= 0) ? obj_index[stick->item_number].iVNum : 0) == NILMYS_BLEEDER)
    {
        struct char_data* iskra;

        if(stick->iGeneric == 1)
        {
            act("Hai gia' prelevato abbastanza $c0009sangue$c0007 dalla povera Iskra!", FALSE, ch, NULL, NULL, TO_CHAR);
            return;
        }

        arg = one_argument(arg, buf);

        if(!strcmp("iskra", buf))
        {
            iskra = 0;

            for(tmp_char = real_roomp(ch->in_room)->people; (!iskra) && (tmp_char); tmp_char = tmp_char->next_in_room)
            {
                if(IS_MOB(tmp_char))
                {
                    if(mob_index[tmp_char->nr].iVNum == ISKRA_STANISLAV)
                    {
                        iskra = tmp_char;
                    }
                }
            }

            if(!iskra)
            {
                act("$N non e' qui!", FALSE, ch, NULL, iskra, TO_CHAR);
                return;
            }

            act("$c0008Inserisci lo strano marchingegno nel braccio della giovane Iskra e ne prelevi il $c0009sangue$c0008.\n\r$c0008Lei, coraggiosamente, emette solo un flebile gemito.", FALSE, ch, NULL, NULL, TO_CHAR);
            act("$c0008$n inserisci lo strano marchingegno nel braccio della giovane Iskra prelevandole del $c0009sangue$c0008.\n\r$c0008Lei, coraggiosamente, emette solo un flebile gemito.", FALSE, ch, NULL, iskra, TO_NOTVICT);
            act("$c0008$n inserisce uno strano marchingegno nel tuo braccio ed iniza a prelevare il tuo $c0009sangue$c0008.\n\r$c0008Emetti un flebile gemito per il dolore.", FALSE, ch, NULL, iskra, TO_VICT);

            //  assegno al salassatore il valore di 1 su IGeneric
            stick->iGeneric = 1;
        }
        else
        {
            act("Su chi vuoi usare $p?", FALSE, ch, stick, NULL, TO_CHAR);
            return;
        }
    }
	else {
		send_to_char("Use is normally only for wand's and staff's.\n\r", ch);
	}
}

ACTION_FUNC(do_plr_noshout) {
	char buf[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, buf);

	if(!*buf) {
		if(IS_SET(ch->specials.act, PLR_DEAF)) {
			send_to_char("You can now hear shouts again.\n\r", ch);
			REMOVE_BIT(ch->specials.act, PLR_DEAF);
		}
		else {
			send_to_char("From now on, you won't hear shouts.\n\r", ch);
			SET_BIT(ch->specials.act, PLR_DEAF);
		}
	}
	else {
		send_to_char("Only the gods can shut up someone else. \n\r",ch);
	}

}

ACTION_FUNC(do_plr_nogossip) {
	char buf[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, buf);

	if(!*buf) {
		if(IS_SET(ch->specials.act, PLR_NOGOSSIP)) {
			send_to_char("You can now hear gossips again.\n\r", ch);
			REMOVE_BIT(ch->specials.act, PLR_NOGOSSIP);
		}
		else {
			send_to_char("From now on, you won't hear gossips.\n\r", ch);
			SET_BIT(ch->specials.act, PLR_NOGOSSIP);
		}
	}
	else {
		send_to_char("Only the gods can no gossip someone else. \n\r",ch);
	}

}

ACTION_FUNC(do_plr_noauction) {
	char buf[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, buf);

	if(!*buf) {
		if(IS_SET(ch->specials.act, PLR_NOAUCTION)) {
			send_to_char("You can now hear auctions again.\n\r", ch);
			REMOVE_BIT(ch->specials.act, PLR_NOAUCTION);
		}
		else {
			send_to_char("From now on, you won't hear auctions.\n\r", ch);
			SET_BIT(ch->specials.act, PLR_NOAUCTION);
		}
	}
	else {
		send_to_char("Only the gods can no auction someone else. \n\r",ch);
	}

}

ACTION_FUNC(do_plr_notell) {
	char buf[MAX_INPUT_LENGTH];

	if(IS_NPC(ch)) {
		return;
	}

	only_argument(arg, buf);

	if(!*buf) {
		if(IS_SET(ch->specials.act, PLR_NOTELL)) {
			send_to_char("You can now hear tells again.\n\r", ch);
			REMOVE_BIT(ch->specials.act, PLR_NOTELL);
		}
		else {
			send_to_char("From now on, you won't hear tells.\n\r", ch);
			SET_BIT(ch->specials.act, PLR_NOTELL);
		}
	}
	else {
		send_to_char("Only the gods can notell up someone else. \n\r",ch);
	}

}


ACTION_FUNC(do_alias) {
	char buf[512], buf2[512];
	char* p, *p2;
	int i, num;

	if(cmd == CMD_ALIAS) {
		for(; *arg==' '; arg++);
		if(!*arg) {   /* print list of current aliases */
			if(ch->specials.A_list) {
				for(i=0; i<MAX_ALIAS; i++) {
					if(ch->specials.A_list->com[i]) {
						sprintf(buf,"[%d] %s\n\r",i, ch->specials.A_list->com[i]);
						send_to_char(buf,ch);
					}
				}
			}
			else {
				send_to_char("You have no aliases defined!\n\r", ch);
				return;
			}
		}
		else {    /* assign a particular alias */
			if(!ch->specials.A_list) {
				ch->specials.A_list = (Alias*)malloc(sizeof(Alias));
				for(i=0; i<MAX_ALIAS; i++) {
					ch->specials.A_list->com[i] = (char*)0;
				}
			}
			strcpy(buf, arg);
			p = strtok(buf," ");
			num = atoi(p);
			if(num < 0 || num >= MAX_ALIAS) {
				send_to_char("Numero alias non ammesso \n\r",
							 ch);
				return;
			}
			if(GET_ALIAS(ch,num)) {
				free(GET_ALIAS(ch, num));
				GET_ALIAS(ch, num) = 0;
			}
			/*
			  testing
			*/
			p = strtok(NULL," ");  /* get the command string */
			if(!p) {
				send_to_char("Need to supply a command to alias budee\n\r",ch);
				return;
			}
			p2 = strtok(p," ");  /* check the command, make sure its not an alias
                              */
			if(!p2) {
				send_to_char("Hmmmmm\n\r", ch);
				return;
			}
			if(*p2 >= '0' && *p2 <= '9') {
				send_to_char("Can't use an alias inside an alias\n\r", ch);
				return;
			}
			if(strncmp(p2,"alias",strlen(p2))==0) {
				send_to_char("Can't use the word 'alias' in an alias\n\r", ch);
				return;
			}
			/*
			   verified.. now the copy.
			*/
			if(strlen(p) <= 80) {
				strcpy(buf2, arg);  /* have to rebuild, because buf is full of
                               nulls */
				p = strchr(buf2,' ');
				p++;
				ch->specials.A_list->com[num] = (char*)malloc(strlen(p)+1);
				strcpy(ch->specials.A_list->com[num], p);
			}
			else {
				send_to_char("alias must be less than 80 chars, lost\n\r", ch);
				return;
			}
		}
	}
	else {     /* execute this alias */
		num = cmd - 260;  /* 260 = alias */
		if(num >= 10) {
			num = 0;
		}
		if(ch->specials.A_list) {
			if(GET_ALIAS(ch, num)) {
				strcpy(buf, GET_ALIAS(ch, num));
				if(*arg) {
					std::string alias_cmd = buf;
					alias_cmd += " ";
					alias_cmd += arg;
					send_to_char(alias_cmd.c_str(), ch);
					command_interpreter(ch, alias_cmd.c_str());
				}
				else {
					command_interpreter(ch, buf);
				}
			}
		}
	}
}

void Dismount(struct char_data* ch, struct char_data* h, int pos) {

	MOUNTED(ch) = 0;
	RIDDEN(h) = 0;
	GET_POS(ch) = abs(pos);

	check_falling(ch);

}

ACTION_FUNC(do_mount) {
	char name[MAX_INPUT_LENGTH];
	int check;
	struct char_data* horse;

	if(ch->player.oggetti > MAX_OBJ_SAVE - INVENTORY_SOFT_CAP_MARGIN)
	{
		send_to_char("Stai trasportando troppa roba con te, nessuna cavalcatura reggerebbe tutto quel peso!\n\r", ch);
		return;
	}

//	send_to_char("Nebbie non e' piu' il posto adatto ai fantini!\n\r", ch);
//	return;

	if(cmd == CMD_MOUNT || cmd == CMD_RIDE) {
		only_argument(arg, name);

		if(!(horse = get_char_room_vis(ch, name))) {
			send_to_char("Mount what?\n\r", ch);
			return;
		}

		if(!IsHumanoid(ch)) {
			send_to_char("You can't ride things!\n\r", ch);
			return;
		}

		if(IsRideable(horse)) {

			if(GET_POS(horse) < POSITION_STANDING) {
				send_to_char("Your mount must be standing\n\r", ch);
				return;
			}

			if(RIDDEN(horse)) {
				send_to_char("Already ridden.\n\r", ch);
				return;
			}
			else if(MOUNTED(ch)) {
				send_to_char("Already riding.\n\r", ch);
				return;
			}

			check = MountEgoCheck(ch, horse);
			if(check > 5) {
				act("$N snarls and attacks!",
					FALSE, ch, 0, horse, TO_CHAR);
				act("as $n tries to mount $N, $N attacks $n!",
					FALSE, ch, 0, horse, TO_NOTVICT);
				WAIT_STATE(ch, PULSE_VIOLENCE); // mount
				hit(horse, ch, TYPE_UNDEFINED);
				return;
			}
			else if(check > -1) {
				act("$N moves out of the way, you fall on your butt",
					FALSE, ch, 0, horse, TO_CHAR);
				act("as $n tries to mount $N, $N moves out of the way",
					FALSE, ch, 0, horse, TO_NOTVICT);
				WAIT_STATE(ch, PULSE_VIOLENCE); // mount
				GET_POS(ch) = POSITION_SITTING;
				return;
			}


			if(RideCheck(ch, 50)) {
				act("You hop on $N's back", FALSE, ch, 0, horse, TO_CHAR);
				act("$n hops on $N's back", FALSE, ch, 0, horse, TO_NOTVICT);
				act("$n hops on your back!", FALSE, ch, 0, horse, TO_VICT);
				MOUNTED(ch) = horse;
				RIDDEN(horse) = ch;
				GET_POS(ch) = POSITION_MOUNTED;
				REMOVE_BIT(ch->specials.affected_by, AFF_SNEAK);
			}
			else {
				act("You try to ride $N, but falls on $s butt",
					FALSE, ch, 0, horse, TO_CHAR);
				act("$n tries to ride $N, but falls on $s butt",
					FALSE, ch, 0, horse, TO_NOTVICT);
				act("$n tries to ride you, but falls on $s butt",
					FALSE, ch, 0, horse, TO_VICT);
				GET_POS(ch) = POSITION_SITTING;
				WAIT_STATE(ch, PULSE_VIOLENCE*2); // mount
			}
		}
		else {
			send_to_char("You can't ride that!\n\r", ch);
			return;
		}
	}
	else if(cmd == CMD_DISMOUNT) {
		horse = MOUNTED(ch);

		act("You dismount from $N", FALSE, ch, 0, horse, TO_CHAR);
		act("$n dismounts from $N", FALSE, ch, 0, horse, TO_NOTVICT);
		act("$n dismounts from you", FALSE, ch, 0, horse, TO_VICT);
		Dismount(ch, MOUNTED(ch), POSITION_STANDING);
		return;
	}

}

int CanMemorize(struct char_data* ch) {
	int nMax=0;
	nMax = int_app[(int)GET_INT(ch) ].memorize +
		   GET_LEVEL(ch, SORCERER_LEVEL_IND) / 8;
	nMax = (int)(nMax / (1.0 + (HowManyClasses(ch) - 1) / 2.0));
	return(nMax);
}

int CheckContempMemorize(struct char_data* pChar) {
	struct affected_type* pAf;
	int nCount = 0;

	for(pAf = pChar->affected; pAf; pAf = pAf->next)
		if(pAf->type == SKILL_MEMORIZE) {
			nCount+=(1+pAf->bitvector);
		}

	if(nCount && nCount >= CanMemorize(pChar)) {
		return FALSE;
	}
	else {
		return TRUE;
	}

}

ACTION_FUNC(do_memorize) {

	int spl,qend;
	short int duration;
	struct affected_type af;
	const char* argument=arg;

	if(!IS_PC(ch)) {
		return;
	}

	if(!IsHumanoid(ch)) {
		send_to_char("Mi dispiace ma non hai la forma giusta.\n\r",ch);
		return;
	}

	if(!IS_IMMORTAL(ch)) {
		if(BestMagicClass(ch) == WARRIOR_LEVEL_IND ||
				BestMagicClass(ch) == BARBARIAN_LEVEL_IND) {
			send_to_char("Credo che sia meglio che tu combatta...\n\r", ch);
			return;
		}
		else if(BestMagicClass(ch) == THIEF_LEVEL_IND) {
			send_to_char("Credo che sia meglio che tu vada a rubare...\n\r", ch);
			return;
		}
		else if(BestMagicClass(ch) == MONK_LEVEL_IND) {
			send_to_char("Credo che sia meglio che tu vada a meditare...\n\r", ch);
			return;
		}
		else if(BestMagicClass(ch) == MAGE_LEVEL_IND) {
			send_to_char("Questo non e' il tuo modo di lanciare incantesimi...\n\r",
						 ch);
			return;
		}
		else if(BestMagicClass(ch) ==DRUID_LEVEL_IND) {
			send_to_char("Questo non e' il tuo modo di lanciare incantesimi...\n\r",
						 ch);
			return;
		}
		else if(BestMagicClass(ch) ==CLERIC_LEVEL_IND) {
			send_to_char("Questo non e' il tuo modo di lanciare incantesimi...\n\r",
						 ch);
			return;
		}
	}


	argument = skip_spaces(argument);

	if(!(CheckContempMemorize(ch)) && *argument) {
		act("Non riesci a imparare tutti questi incantesimi contemporaneamente.",
			FALSE, ch, 0, 0, TO_CHAR);
		return;
	}

	/* If there is no chars in argument */
	if(!(*argument)) {
		char buf[ MAX_STRING_LENGTH * 2 ], temp[ 20 ];
		int i;
		struct string_block sb;

		sprintf(buf, "Puoi memorizzare lo stesso incantesimo fino a $c0011%d"
				"$c0007 volt%c.\n\r"
				"In tutto puoi memorizzare $c0011%d$c0007 incantesimi ("
				"$c0011%d$c0007 per volta).\n\r",
				MaxCanMemorize(ch, 0),
				MaxCanMemorize(ch, 0) == 1 ? 'a' : 'e',
				TotalMaxCanMem(ch),
				CanMemorize(ch));
		send_to_char(buf, ch);
		sprintf(buf, "Attualmente hai $c0011%d$c0007 incantesim%c "
				"memorizzat%c.\n\r\n\r",
				TotalMemorized(ch),
				TotalMemorized(ch) == 1 ? 'o' : 'i',
				TotalMemorized(ch) == 1 ? 'o' : 'i');
		send_to_char(buf, ch);
		send_to_char("Il tuo libro contiene i seguenti incantesimi:\n\r", ch);

		init_string_block(&sb);

		for(i = 0; *spells[ i ] != '\n'; i++) {
			if(spell_info[ i + 1 ].spell_pointer &&
					spell_info[ i + 1 ].min_level_sorcerer <=
					GET_LEVEL(ch, SORCERER_LEVEL_IND) &&
					IS_SET(ch->skills[ i + 1 ].flags, SKILL_KNOWN) &&
					IS_SET(ch->skills[ i + 1 ].flags, SKILL_KNOWN_SORCERER)
					&& MEMORIZED(ch,i+1)) {
				sprintf(buf, "[%3d] %27s %14s",
						spell_info[ i + 1 ].min_level_sorcerer,
						spell_list_name(i, wants_italian_labels(ch)),
						how_good(ch->skills[ i + 1 ].learned));
				if(MEMORIZED(ch, i + 1)) {
					sprintf(temp, " x%d", ch->skills[ i + 1 ].nummem);
					strcat(buf,temp);
				}
				if(IsSpecialized(ch->skills[ i + 1 ].special)) {
					strcat(buf," (special)");
				}
				strcat(buf, " \n\r");

				append_to_string_block(&sb, buf);
			}
		}
		append_to_string_block(&sb, "\n\r");
		page_string_block(&sb, ch);
		destroy_string_block(&sb);

		return;
	}

	if(GET_POS(ch) > POSITION_SITTING) {
		do_rest(ch,"rest",CMD_REST);

		if(affected_by_spell(ch, SKILL_MEMORIZE)) {
			SpellWearOff(SKILL_MEMORIZE, ch);
			affect_from_char(ch, SKILL_MEMORIZE);
		}
	}

	if(*argument != '\'') {
		send_to_char("Gli incantesimi vanno circondati dal simbolo sacro: '\n\r",
					 ch);
		return;
	}

	for(qend = 1; *(argument + qend) && (*(argument + qend) != '\'') ; qend++);
	//{ *(argument + qend) = LOWER( *(argument + qend) ); }

	if(*(argument + qend) != '\'') {
		send_to_char("Gli incantesimi vanno circondati dal simbolo sacro: '\n\r",
					 ch);
		return;
	}

	spl = search_spell_name(argument, 1, qend-1, 0);

	if(!spl || !ch->skills[spl].learned) {  // SALVO metto il controllo sugli allenamenti
		send_to_char("Sfogli il tuo libro ma non trovi questo incantesimo.\n\r",
					 ch);
		return;
	}

	if(!ch->skills) {
		return;
	}

	if(spl > 0 && spl < MAX_SKILLS && spell_info[ spl ].spell_pointer) {
		if(!IS_IMMORTAL(ch)) {
			if(spell_info[ spl ].min_level_sorcerer >
					GET_LEVEL(ch, SORCERER_LEVEL_IND)) {
                act("Non sei cosi' brav$b da poter usare questo incantesimo!", FALSE, ch, 0, 0, TO_CHAR);
				return;
			}
		}

		/* Non-Sorcerer spell, cleric/druid or something else */
		if(spell_info[ spl ].min_level_sorcerer == 0 || !IS_SET(ch->skills[spl].flags, SKILL_KNOWN_SORCERER)) {    // SALVO altro controllo sulla conoscenza
			send_to_char("Non hai le giuste abilita' per usare questo "
						 "incantesimo.\n\r", ch);
			return;
		}

		/* made it, lets memorize the spell! */

		if(ch->skills[ spl ].nummem < 0) {  /* should not happen */
			ch->skills[ spl ].nummem = 0;
		}

		if(spell_info[ spl ].min_level_magic <= 40) {
			duration = 0;    /* Un'ora virtuale */
		}
		else if(spell_info[ spl ].min_level_magic <= 45) {
			duration = 1;    /* Due ore virtuali */
		}
		else {
			duration = 2;    /* Tre ore virtuali */
		}

		if(duration == 2) { // SALVO riduco le ore di memo per tutti max 2 virtuali
			duration =1;
		}

		if(!affected_by_spell(ch, SKILL_MEMORIZE))
			act("$n sfoglia il suo libro ed inizia a leggere e meditare.",
				TRUE, ch, 0, 0, TO_ROOM);

		af.type = SKILL_MEMORIZE;
		af.duration = 0;
		af.modifier = spl;                 /**/
		af.location = APPLY_SKIP;
		af.bitvector = duration;
		affect_to_char(ch, &af);

		send_to_char("Sfogli il tuo libro ed inizi a leggere e meditare.\n\r",
					 ch);
	}

	return;
} /* end memorize */

int TotalMaxCanMem(struct char_data* ch) {
	int i;

	if(OnlyClass(ch, CLASS_SORCERER)) {
		i = GET_LEVEL(ch, SORCERER_LEVEL_IND);
	}
	else        /* Multis get less spells */
		i = (int)(GET_LEVEL(ch, SORCERER_LEVEL_IND) /
				  HowManyClasses(ch) * 0.5);

	i += (int)int_app[(int)GET_INT(ch) ].learn / 2;
	return(i);
}

/* total amount of spells memorized */
int TotalMemorized(struct char_data* ch) {
	int i, ii = 0;
	for(i = 0; i < MAX_SKILLS; i++) {
		if(ch->skills[ i ].nummem &&
				IS_SET(ch->skills[ i ].flags, SKILL_KNOWN_SORCERER)) {
			ii += ch->skills[ i ].nummem;
		}
	}

	return(ii);
}

void check_memorize(struct char_data* ch, struct affected_type* af) {
	if(af->type == SKILL_MEMORIZE) {
		if(ch->skills[ af->modifier ].nummem >= MaxCanMemorize(ch, af->modifier)) {
			send_to_char("Non puoi memorizzare ancora questo incantesimo.\n\r",
						 ch);
			return;
		}

		if(TotalMemorized(ch) >= TotalMaxCanMem(ch)) {
			send_to_char("La tua mente non riesce a memorizzare altri "
						 "incantesimi!\n\r", ch);
			return;
		}
		if(GET_POS_PREV(ch) != POSITION_RESTING &&
				GET_TEMPO_IN(ch,POSITION_RESTING)<(PULSE_TICK/3)) { // SALVO riduco il tempo di timeout del memo
			send_to_char("Non sei stato seduto nemmeno il tempo di aprire il libro...\n\r", ch);
			return;
		}
		ch->skills[ af->modifier ].nummem += 1;
	}
}

ACTION_FUNC(do_set_afk) {
	if(!ch) {
		return;
	}
	if(IS_NPC(ch) && !IS_SET(ch->specials.act, ACT_POLYSELF)) {
		return;
	}

	act("$c0006$n quietly goes Away From Keyboard.", TRUE, ch, 0, 0, TO_ROOM);
	act("$c0006You quietly go AFK.", TRUE, ch, 0, 0, TO_CHAR);
	SET_BIT(ch->specials.affected_by2, AFF2_AFK);
	return;
}

#define RACE_WAR_MIN_LEVEL 31
/* this is the level a user can turn race war ON */
namespace {

std::string SetFlagOnOffColored(bool on) {
	return on ? "$c0010ON$c0007" : "$c0007OFF$c0007";
}

/* Colori fuori da setw cosi' le colonne restano allineate. */
void AppendSetFlagRow(std::ostringstream& os, const char* name, const char* values,
					  const std::string& state) {
	os << "  $c0013" << std::left << std::setw(14) << name << "$c0007  "
	   << std::setw(28) << values << "  $c0011[$c0007" << state << "$c0011]$c0007\n\r";
}

const char* SetGroupNameState(struct char_data* ch) {
	if(ch->specials.group_name && ch->specials.group_name[0] != '\0') {
		return ch->specials.group_name;
	}
	if(ch->master && ch->master->specials.group_name &&
	   ch->master->specials.group_name[0] != '\0') {
		return ch->master->specials.group_name;
	}
	return "(nessuno)";
}

std::string SetTextStateColored(const char* text, bool set) {
	std::ostringstream os;
	os << (set ? "$c0015" : "$c0007") << text << "$c0007";
	return os.str();
}

void send_set_flags_listing(struct char_data* ch) {
	const bool emailSet = ch->specials.email && ch->specials.email[0] != '\0';
	const bool realnameSet =
		ch->specials.realname && ch->specials.realname[0] != '\0';
	const char* email = emailSet ? ch->specials.email : "(non impostata)";
	const char* realname = realnameSet ? ch->specials.realname : "(non impostato)";
	const bool warningsOn = !IS_SET(ch->player.user_flags, WARNINGS_MODE_OFF);
	const bool whoShow = IS_SET(ch->player.user_flags, SHOW_CLASSES);
	const bool pkillOn = IS_SET(ch->player.user_flags, RACE_WAR);
	const char* groupName = SetGroupNameState(ch);
	const bool groupSet = strcmp(groupName, "(nessuno)") != 0;

	std::ostringstream os;
	os << "\n\r"
	   << "$c0015Opzioni set$c0007 (valori e $c0011stato attuale$c0007):\n\r";
	AppendSetFlagRow(os, "achie", "on/off",
					 SetFlagOnOffColored(IS_SET(ch->player.user_flags, ACHIE_MODE)));
	AppendSetFlagRow(os, "ansi", "on/off",
					 SetFlagOnOffColored(IS_SET(ch->player.user_flags, USE_ANSI)));
	AppendSetFlagRow(os, "autoexits", "on/off",
					 SetFlagOnOffColored(IS_SET(ch->player.user_flags, SHOW_EXITS)));
	AppendSetFlagRow(os, "dispel", "on/off",
					 SetFlagOnOffColored(IS_SET(ch->player.user_flags, ACCEPT_DISPEL)));
	AppendSetFlagRow(os, "email", "<indirizzo>", SetTextStateColored(email, emailSet));
	AppendSetFlagRow(os, "group name", "<nome gruppo>",
					 SetTextStateColored(groupName, groupSet));
	AppendSetFlagRow(os, "labels", "it/en",
					 wants_italian_labels(ch) ? "$c0010IT$c0007" : "$c0007EN$c0007");
	AppendSetFlagRow(os, "pause", "on/off",
					 SetFlagOnOffColored(IS_SET(ch->player.user_flags, USE_PAGING)));
	{
		std::ostringstream pkillState;
		pkillState << SetFlagOnOffColored(pkillOn) << "$c0007; irrev., liv>="
				   << RACE_WAR_MIN_LEVEL << "$c0007";
		AppendSetFlagRow(os, "pkill", "on/enable", pkillState.str());
	}
	{
		const char* pwpState = "$c0007OFF$c0007";
		if(IS_SET(ch->player.user_flags, PWP_ALL_MODE)) {
			pwpState = "$c0010ALL$c0007";
		}
		else if(IS_SET(ch->player.user_flags, PWP_MODE)) {
			pwpState = "$c0010ON$c0007";
		}
		AppendSetFlagRow(os, "pwp", "on/all/off", pwpState);
	}
	AppendSetFlagRow(os, "realname", "<nome reale>",
					 SetTextStateColored(realname, realnameSet));
	// Da polimorfati il titolo e' quello del PG originale.
	struct char_data* const who = real_pc(ch);
	if(IS_PRINCE(who) || IS_IMMORTAL(who)) {
		const bool showNew =
			IS_IMMORTAL(who) || IS_SET(ch->player.user_flags, SHOW_ATTR_NEW);
		/* Come on/off: slash in colonna valori; NEW/OLD colorati nello stato. */
		AppendSetFlagRow(os, "show", "new/old",
						 showNew ? "$c0010NEW$c0007" : "$c0007OLD$c0007");
	}
	AppendSetFlagRow(os, "warnings", "on/off", SetFlagOnOffColored(warningsOn));
	AppendSetFlagRow(os, "who", "showclasses/hideclasses",
					 SetTextStateColored(whoShow ? "showclasses" : "hideclasses",
										 whoShow));
	os << "\n\r"
	   << "labels: resistenze, tipi, apply, extra/wear bit, nomi skill/spell IT|EN "
		  "(titoli sempre IT).\n\r"
	   << "warnings: avviso se porti troppi oggetti (limite rent); vale per tutti.\n\r"
	   << "\n\r"
	   << "$c0011Nota$c0007: info-bar VT100 = comando $c0013DISPLAY$c0007 (non set).\n\r";
	send_to_char(os.str().c_str(), ch);
}

/* 1 = on, 0 = off, -1 = non riconosciuto */
int ParseSetOnOff(const char* field) {
	if(field == nullptr || field[0] == '\0') {
		return -1;
	}
	if(!strcasecmp(field, "on") || !strcasecmp(field, "enable") ||
	   !strcasecmp(field, "yes") || !strcasecmp(field, "si")) {
		return 1;
	}
	if(!strcasecmp(field, "off") || !strcasecmp(field, "disable") ||
	   !strcasecmp(field, "no")) {
		return 0;
	}
	return -1;
}

void ApplyUserFlagBit(struct char_data* ch, unsigned long bit, bool on,
					  const char* msg_on, const char* msg_off) {
	if(on) {
		SET_BIT(ch->player.user_flags, bit);
		send_to_char(msg_on, ch);
	}
	else {
		if(IS_SET(ch->player.user_flags, bit)) {
			REMOVE_BIT(ch->player.user_flags, bit);
		}
		send_to_char(msg_off, ch);
	}
}

void HandleSetOnOffOption(struct char_data* ch, const char* field, unsigned long bit,
						  bool inverted, const char* help, const char* usage,
						  const char* msg_on, const char* msg_off) {
	if(field == nullptr || field[0] == '\0') {
		send_to_char(help, ch);
		return;
	}
	const int parsed = ParseSetOnOff(field);
	if(parsed < 0) {
		send_to_char(usage, ch);
		return;
	}
	const bool want_on = (parsed == 1);
	if(inverted) {
		/* warnings: bit WARNINGS_MODE_OFF e' attivo quando gli avvisi sono OFF */
		if(want_on) {
			if(IS_SET(ch->player.user_flags, bit)) {
				REMOVE_BIT(ch->player.user_flags, bit);
			}
			send_to_char(msg_on, ch);
		}
		else {
			SET_BIT(ch->player.user_flags, bit);
			send_to_char(msg_off, ch);
		}
	}
	else {
		ApplyUserFlagBit(ch, bit, want_on, msg_on, msg_off);
	}
}

void HandleSetStringField(struct char_data* ch, char*& storage, const char* value,
						  const char* msg_set, const char* msg_clear,
						  const char* msg_already_clear) {
	if(value != nullptr && value[0] != '\0') {
		if(storage) {
			free(storage);
		}
		storage = strdup(value);
		send_to_char(msg_set, ch);
		return;
	}
	if(storage) {
		free(storage);
		storage = nullptr;
		send_to_char(msg_clear, ch);
	}
	else {
		send_to_char(msg_already_clear, ch);
	}
}

void HandleSetWho(struct char_data* ch, const char* field) {
	if(field == nullptr || field[0] == '\0') {
		send_to_char(
			"Usa 'set who showclasses/hideclasses'\n\r"
			"Mostra o nasconde le tue classi agli altri giocatori.\n\r"
			"Con hideclasses, al gain il title non viene modificato.\n\r",
			ch);
		return;
	}
	if(!strcasecmp(field, "showclasses") || !strcasecmp(field, "show")) {
		SET_BIT(ch->player.user_flags, SHOW_CLASSES);
		send_to_char("Adesso tutti possono leggere le tue classi nel WHO!\n\r", ch);
		return;
	}
	if(!strcasecmp(field, "hideclasses") || !strcasecmp(field, "hide")) {
		if(IS_SET(ch->player.user_flags, SHOW_CLASSES)) {
			REMOVE_BIT(ch->player.user_flags, SHOW_CLASSES);
		}
		send_to_char("Adesso le tue classi non appaiono nel WHO!\n\r", ch);
		return;
	}
	send_to_char("Uso: set who showclasses/hideclasses\n\r", ch);
}

void HandleSetPkill(struct char_data* ch, const char* field) {
	if(field == nullptr || field[0] == '\0') {
		send_to_char(
			"Usa 'set pkill enable'\n\r"
			"RICORDA: una volta abilitato il players killing non puoi piu' tornare indietro!\n\r"
			"Assicurati di aver letto l'help sul PLAYERS KILLING.\n\r",
			ch);
		return;
	}
	{
		const int parsed = ParseSetOnOff(field);
		if(parsed != 1) {
			if(parsed == 0) {
				send_to_char("Il players killing non si puo' disattivare.\n\r", ch);
			}
			else {
				send_to_char("Leggi l'help sul PLAYERS KILLING.\n\r", ch);
			}
			return;
		}
	}
	if(GetMaxLevel(ch) < RACE_WAR_MIN_LEVEL) {
		std::ostringstream os;
		os << "Devi essere almeno al livello " << RACE_WAR_MIN_LEVEL
		   << " per abilitare il players killing.\n\r";
		send_to_char(os.str().c_str(), ch);
		return;
	}
	if(IS_SET(ch->player.user_flags, RACE_WAR)) {
		send_to_char("Hai gia' abilitato il players killing.\n\r", ch);
		return;
	}
	SET_BIT(ch->player.user_flags, RACE_WAR);
	send_to_char("PUOI ESSERE ATTACCATO DAGLI ALTRI GIOCATORI!\n\r", ch);
}

void HandleSetGroup(struct char_data* ch, const char* field, const char* rest) {
	if(field == nullptr || field[0] == '\0') {
		send_to_char("Usa: set group name <nome>  oppure  set group order\n\r", ch);
		return;
	}
	if(!strcasecmp(field, "name")) {
		do_group_name(ch, rest ? rest : "", 0);
		return;
	}
	if(!strcasecmp(field, "order")) {
		if(IS_SET(ch->specials.affected_by2, AFF2_CON_ORDER)) {
			act("Non accetti piu' ordini da nessuno!!.", FALSE, ch, 0, 0, TO_CHAR);
			act("$n non accetta piu' ordini dal boss!", FALSE, ch, 0, 0, TO_ROOM);
			REMOVE_BIT(ch->specials.affected_by2, AFF2_CON_ORDER);
		}
		else if(!ch->master) {
			act("Puoi gia' accettare ordini da te stesso.", FALSE, ch, 0, 0, TO_CHAR);
		}
		else {
			act("Mi spiace, ma non mi sembra divertente stare seduto davanti al "
				"video mentre un altro gioca per te!",
				FALSE, ch, 0, 0, TO_CHAR);
			act("$N vorrebbe far giocare il boss al suo posto...."
				"ma non e' possibile!",
				FALSE, ch->master, 0, ch, TO_CHAR);
		}
		return;
	}
	send_to_char("Comando group sconosciuto. Usa: set group name|order\n\r", ch);
}

} /* namespace */

ACTION_FUNC(do_set_flags) {
	char type[255];
	char field[255];
	if(!ch) {
		return;
	}

	arg = one_argument(arg, type);

	if(!*type) {
		send_set_flags_listing(ch);
		return;
	}

	/* email/realname: resto riga (anche vuoto = cancella). */
	if(!strcmp(type, "email") || !strcmp(type, "realname")) {
		while(*arg == ' ') {
			++arg;
		}
		if(!strcmp(type, "email")) {
			HandleSetStringField(ch, ch->specials.email, arg,
								 "Indirizzo email impostato.\n\r",
								 "Indirizzo email cancellato.\n\r",
								 "Nessun indirizzo email da cancellare.\n\r");
		}
		else {
			HandleSetStringField(ch, ch->specials.realname, arg,
								 "Nome reale impostato.\n\r",
								 "Nome reale cancellato.\n\r",
								 "Nessun nome reale da cancellare.\n\r");
		}
		return;
	}

	arg = OneArgumentNoFill(arg, field);

	if(!strcmp(type, "achie")) {
		HandleSetOnOffOption(
			ch, field, ACHIE_MODE, false,
			"Usa 'set achie on/off'\n\r"
			"Mostra il progresso dell'achievement appena incrementato.\n\r",
			"Uso: set achie on/off\n\r",
			"Adesso ti verra' mostrato l'achievement che hai appena incrementato.\n\r",
			"Adesso non ti verra' mostrato l'achievement che hai appena incrementato.\n\r");
		return;
	}
	if(!strcmp(type, "pwp")) {
		if(field[0] == '\0') {
			send_to_char(
				"Usa 'set pwp on/all/off'\n\r"
				"on : mostra il valore esatto solo dei tuoi danni e delle tue cure.\n\r"
				"all: mostra il valore esatto di tutti i danni e le cure visibili nella stanza.\n\r"
				"off: non mostra i valori numerici.\n\r",
				ch);
			return;
		}
		if(!strcasecmp(field, "all") || !strcasecmp(field, "tutti")) {
			SET_BIT(ch->player.user_flags, PWP_MODE);
			SET_BIT(ch->player.user_flags, PWP_ALL_MODE);
			send_to_char(
				"Adesso tutti i danni e le cure visibili nella stanza verranno affiancati dal valore esatto.\n\r",
				ch);
			return;
		}
		const int parsed = ParseSetOnOff(field);
		if(parsed == 1) {
			SET_BIT(ch->player.user_flags, PWP_MODE);
			if(IS_SET(ch->player.user_flags, PWP_ALL_MODE)) {
				REMOVE_BIT(ch->player.user_flags, PWP_ALL_MODE);
			}
			send_to_char(
				"Adesso i tuoi danni e le tue cure verranno affiancati dal valore esatto.\n\r",
				ch);
			return;
		}
		if(parsed == 0) {
			if(IS_SET(ch->player.user_flags, PWP_MODE)) {
				REMOVE_BIT(ch->player.user_flags, PWP_MODE);
			}
			if(IS_SET(ch->player.user_flags, PWP_ALL_MODE)) {
				REMOVE_BIT(ch->player.user_flags, PWP_ALL_MODE);
			}
			send_to_char(
				"Adesso il valore esatto di ciascun attacco e cura non verra' mostrato.\n\r",
				ch);
			return;
		}
		send_to_char("Uso: set pwp on/all/off\n\r", ch);
		return;
	}
	if(!strcmp(type, "labels")) {
		if(field[0] == '\0') {
			send_to_char(
				"Usa 'set labels it/en'\n\r"
				"it: nomi (resistenze, tipi oggetto, apply) in italiano MAIUSCOLO.\n\r"
				"en: nomi in inglese (default). I titoli restano in italiano.\n\r",
				ch);
			return;
		}
		if(!strcasecmp(field, "it") || !strcasecmp(field, "ita") ||
		   !strcasecmp(field, "italian") || !strcasecmp(field, "italiano")) {
			SET_BIT(ch->player.user_flags, SHOW_LABELS_IT);
			send_to_char(
				"Nomi di resistenze e tipi oggetto in italiano.\n\r",
				ch);
			return;
		}
		if(!strcasecmp(field, "en") || !strcasecmp(field, "eng") ||
		   !strcasecmp(field, "english") || !strcasecmp(field, "inglese")) {
			if(IS_SET(ch->player.user_flags, SHOW_LABELS_IT)) {
				REMOVE_BIT(ch->player.user_flags, SHOW_LABELS_IT);
			}
			send_to_char(
				"Nomi di resistenze e tipi oggetto in inglese.\n\r",
				ch);
			return;
		}
		send_to_char("Uso: set labels it/en\n\r", ch);
		return;
	}
	if(!strcmp(type, "show")) {
		// Da polimorfati il titolo e' quello del PG originale.
		struct char_data* const who = real_pc(ch);
		if(IS_IMMORTAL(who)) {
			send_to_char(
				"Gli immortali vedono sempre attribute in forma numerica.\n\r",
				ch);
			return;
		}
		if(!IS_PRINCE(who)) {
			send_to_char(
				"Solo i principi possono usare 'set show new/old'.\n\r", ch);
			return;
		}
		if(field[0] == '\0') {
			send_to_char(
				"Usa 'set show new/old'\n\r"
				"new: in attribute i bonus e le resistenze con i valori numerici.\n\r"
				"old: attribute classico solo descrittivo.\n\r",
				ch);
			return;
		}
		if(!strcasecmp(field, "new")) {
			SET_BIT(ch->player.user_flags, SHOW_ATTR_NEW);
			send_to_char(
				"Attribute mostrera' i valori numerici (bonus e resistenze).\n\r",
				ch);
			return;
		}
		if(!strcasecmp(field, "old")) {
			if(IS_SET(ch->player.user_flags, SHOW_ATTR_NEW)) {
				REMOVE_BIT(ch->player.user_flags, SHOW_ATTR_NEW);
			}
			send_to_char("Attribute torna alla forma classica.\n\r", ch);
			return;
		}
		send_to_char("Uso: set show new/old\n\r", ch);
		return;
	}
	if(!strcmp(type, "warnings")) {
		HandleSetOnOffOption(
			ch, field, WARNINGS_MODE_OFF, true,
			"Usa 'set warnings on/off'\n\r"
			"Attiva o disattiva gli avvisi (es. troppi oggetti oltre il limite rent).\n\r",
			"Uso: set warnings on/off\n\r",
			"Da ora in poi potrai ricevere avvisi.\n\r",
			"Da ora in poi non riceverai piu' nessun tipo di avviso.\n\r");
		return;
	}
	if(!strcmp(type, "ansi")) {
		HandleSetOnOffOption(
			ch, field, USE_ANSI, false,
			"Usa 'set ansi on/off'\n\r"
			"Attiva o disattiva i colori ANSI.\n\r",
			"Uso: set ansi on/off\n\r",
			"Colori ANSI attivati.\n\r",
			"Colori ANSI disattivati.\n\r");
		return;
	}
	if(!strcmp(type, "pause")) {
		HandleSetOnOffOption(
			ch, field, USE_PAGING, false,
			"Usa 'set pause on/off'\n\r"
			"Pausa a fine pagina (paging).\n\r",
			"Uso: set pause on/off\n\r",
			"Pausa a fine pagina attivata.\n\r",
			"Pausa a fine pagina disattivata.\n\r");
		return;
	}
	if(!strcmp(type, "autoexits")) {
		HandleSetOnOffOption(
			ch, field, SHOW_EXITS, false,
			"Usa 'set autoexits on/off'\n\r"
			"Mostra automaticamente le uscite nella stanza.\n\r",
			"Uso: set autoexits on/off\n\r",
			"Visualizzazione automatica uscite attivata.\n\r",
			"Visualizzazione automatica uscite disattivata.\n\r");
		return;
	}
	if(!strcmp(type, "dispel")) {
		HandleSetOnOffOption(
			ch, field, ACCEPT_DISPEL, false,
			"Usa 'set dispel on/off'\n\r"
			"Permette agli altri giocatori di lanciare dispel magic su di te anche sotto la soglia del players killing.\n\r",
			"Uso: set dispel on/off\n\r",
			"Ora gli altri giocatori possono dissolvere le tue magie.\n\r",
			"Gli altri giocatori non possono piu' dissolvere le tue magie.\n\r");
		return;
	}
	if(!strcmp(type, "who")) {
		HandleSetWho(ch, field);
		return;
	}
	if(!strcmp(type, "pkill")) {
		HandleSetPkill(ch, field);
		return;
	}
	if(!strcmp(type, "group")) {
		HandleSetGroup(ch, field, arg);
		return;
	}
	if(!strcmp(type, "color")) {
		if(field[0] == '\0') {
			send_to_char("Usa: set color <codice>  (vedi help COLORI)\n\r", ch);
			return;
		}
		char buf[128];
		sprintf(buf, "%sCambio colori dello schermo!", ansi_parse(field));
		act(buf, FALSE, ch, 0, 0, TO_CHAR);
		return;
	}

	send_to_char("Opzione sconosciuta. Digita set per la lista.\n\r", ch);
}

/* COMBAT: come si vedono i messaggi dei colpi (vedi fight.cpp e
 * combat_view.hpp). Le opzioni stanno in player.combat_view, per categoria:
 *   mine   i tuoi colpi        taken  i colpi che subisci
 *   group  il tuo gruppo       mobs   tutti gli altri (mob sul gruppo...)
 * Per categoria: full|compact|hidden, misses on|off, weaponspell on|off
 * (taken al massimo compact). In piu' "mobs stack" (raggruppa i mob uguali)
 * e "summary" (riepilogo del gruppo a fine round), i preset solo|group|raid
 * e le vecchie scorciatoie compact|weaponspell|misses su tutte e quattro. */
namespace {

struct CombatViewWho {
	const char* word;
	combat_view::Category cat;
	const char* label;   /* gia' allineata con i puntini */
};

constexpr CombatViewWho kCombatViewWho[] = {
	{"mine",  combat_view::Category::Mine,  "I tuoi colpi ........"},
	{"taken", combat_view::Category::Taken, "Colpi subiti ........"},
	{"group", combat_view::Category::Group, "Il tuo gruppo ......."},
	{"mobs",  combat_view::Category::Mobs,  "I mob sul gruppo ...."},
};

/* Parola fra le scelte: esatta, oppure abbreviazione di una sola.
 * -1 = nessuna, -2 = ambigua. */
int combat_view_match(const char* arg, const char* const* words, int n) {
	if(arg == nullptr || *arg == '\0') {
		return -1;
	}
	int found = -1;
	for(int i = 0; i < n; ++i) {
		if(!strcasecmp(arg, words[i])) {
			return i;
		}
		if(is_abbrev(arg, words[i])) {
			found = found == -1 ? i : -2;
		}
	}
	return found;
}

const char* combat_view_mode_name(combat_view::Mode m) {
	switch(m) {
	case combat_view::Mode::Compact:
		return "compatto";
	case combat_view::Mode::Hidden:
		return "nascosto";
	case combat_view::Mode::Full:
		break;
	}
	return "completo";
}

/* Colori come la tabella di SET: titolo $c0015, nomi $c0014/$c0013,
 * completo/si verde, compatto giallo, nascosto/no rosso. */
const char* combat_view_mode_color(combat_view::Mode m) {
	switch(m) {
	case combat_view::Mode::Compact:
		return "$c0011";
	case combat_view::Mode::Hidden:
		return "$c0009";
	case combat_view::Mode::Full:
		break;
	}
	return "$c0010";
}

const char* combat_view_yes_no(bool yes) {
	return yes ? "$c0010si$c0007" : "$c0009no$c0007";
}

std::string combat_view_table(int v) {
	std::ostringstream os;
	os << "$c0015Visualizzazione del combattimento$c0007:\n\r";
	for(const auto& w : kCombatViewWho) {
		const combat_view::Mode m = combat_view::mode(v, w.cat);
		/* padding sul testo semplice, i colori intorno */
		std::ostringstream name;
		name << std::left << std::setw(9) << combat_view_mode_name(m);
		os << "  $c0014" << w.label << "$c0007 "
		   << combat_view_mode_color(m) << name.str() << "$c0007"
		   << "  mancati: " << combat_view_yes_no(!combat_view::no_miss(v, w.cat))
		   << "   inc. arma: " << combat_view_yes_no(!combat_view::no_weapon_spell(v, w.cat))
		   << "\n\r";
	}
	os << "  $c0014Raggruppa mob uguali$c0007: " << combat_view_yes_no(combat_view::stack(v))
	   << "     $c0014Riepilogo gruppo$c0007: " << combat_view_yes_no(combat_view::summary(v))
	   << "\n\r";
	return os.str();
}

/* Uso: parole del comando $c0013, scelte e segnaposto $c0008. */
constexpr const char* kCombatViewUsage =
	"$c0015Uso$c0007: $c0013combat$c0007 $c0008<mine|taken|group|mobs> <full|compact|hidden>$c0007\n\r"
	"     $c0013combat$c0007 $c0008<mine|taken|group|mobs>$c0007 $c0013misses$c0007|$c0013weaponspell$c0007 $c0008[on|off]$c0007\n\r"
	"     $c0013combat mobs stack$c0007 $c0008[on|off]$c0007    $c0013combat summary$c0007 $c0008[on|off]$c0007\n\r"
	"     $c0013combat preset$c0007 $c0008solo|group|raid$c0007\n\r"
	"     $c0013combat compact$c0007|$c0013weaponspell$c0007|$c0013misses$c0007 $c0008[on|off]$c0007  (tutte le categorie)\n\r"
	"Vedi $c0013help combat$c0007.\n\r";

/* on/off esplicito, oppure inverte current. false = valore sbagliato. */
bool combat_view_onoff(const char* value, bool current, bool& out) {
	if(value == nullptr || *value == '\0') {
		out = !current;
		return true;
	}
	const int parsed = ParseSetOnOff(value);
	if(parsed < 0) {
		return false;
	}
	out = parsed == 1;
	return true;
}

int combat_view_preset(int v, const char* name, bool& ok) {
	using combat_view::Category;
	using combat_view::Mode;
	static const char* const kPresets[] = {"solo", "group", "raid"};
	const int p = combat_view_match(name, kPresets, 3);
	ok = p >= 0;
	if(!ok) {
		return v;
	}
	/* mancati e incantesimi d'arma restano come sono */
	Mode modes[4] = {Mode::Compact, Mode::Compact, Mode::Hidden, Mode::Compact}; /* solo */
	bool summary_on = false;
	if(p == 1) {        /* group */
		modes[0] = Mode::Full;
		modes[2] = Mode::Compact;
	}
	else if(p == 2) {   /* raid */
		modes[2] = Mode::Hidden;
		modes[3] = Mode::Hidden;
		summary_on = true;
	}
	for(int i = 0; i < combat_view::kCategories; ++i) {
		v = combat_view::with_mode(v, static_cast<Category>(i), modes[i]);
	}
	v &= ~combat_view::kNoStackBit;   /* raggruppa i mob uguali */
	v = summary_on ? (v | combat_view::kSummaryBit) : (v & ~combat_view::kSummaryBit);
	return v;
}

} // namespace

ACTION_FUNC(do_combat_view) {
	char option[255];
	char second[255];
	char third[255];
	(void)cmd;
	if(!ch || !ch->desc) {
		return;
	}
	/* in switch/poly l'opzione resta sul pg */
	struct char_data* who = ch->desc->original ? ch->desc->original : ch;
	int v = who->player.combat_view;

	arg = one_argument(arg, option);
	if(!*option) {
		const std::string out = combat_view_table(v) + kCombatViewUsage;
		send_to_char(out.c_str(), ch);
		return;
	}
	arg = one_argument(arg, second);
	one_argument(arg, third);

	static const char* const kTop[] = {
		"mine", "taken", "group", "mobs", "summary", "preset", "compact", "weaponspell", "misses"
	};
	const int top = combat_view_match(option, kTop, 9);
	if(top == -2) {
		send_to_char("$c0009Opzione ambigua$c0007, scrivi qualche lettera in piu'.\n\r", ch);
		return;
	}
	if(top < 0) {
		send_to_char(kCombatViewUsage, ch);
		return;
	}

	if(top <= 3) {
		/* categoria */
		const CombatViewWho& w = kCombatViewWho[top];
		static const char* const kWhat[] = {"full", "compact", "hidden", "misses", "weaponspell", "stack"};
		const int what = combat_view_match(second, kWhat, 6);
		if(what < 0) {
			send_to_char(kCombatViewUsage, ch);
			return;
		}
		if(what <= 2) {
			if(*third) {
				send_to_char(kCombatViewUsage, ch);
				return;
			}
			const auto m = static_cast<combat_view::Mode>(what);
			if(w.cat == combat_view::Category::Taken && m == combat_view::Mode::Hidden) {
				send_to_char("$c0009I colpi che subisci non si possono nascondere$c0007: al massimo $c0011compatti$c0007.\n\r", ch);
				return;
			}
			v = combat_view::with_mode(v, w.cat, m);
		}
		else if(what == 5) {
			if(w.cat != combat_view::Category::Mobs) {
				send_to_char("$c0009Il raggruppamento vale solo per i mob$c0007: $c0013combat mobs stack$c0007 $c0008on|off$c0007.\n\r", ch);
				return;
			}
			bool on = false;
			if(!combat_view_onoff(third, combat_view::stack(v), on)) {
				send_to_char(kCombatViewUsage, ch);
				return;
			}
			v = on ? (v & ~combat_view::kNoStackBit) : (v | combat_view::kNoStackBit);
		}
		else {
			const bool misses = what == 3;
			const int bit = misses ? combat_view::kNoMissBit : combat_view::kNoWeaponSpellBit;
			const bool shown = misses ? !combat_view::no_miss(v, w.cat)
							   : !combat_view::no_weapon_spell(v, w.cat);
			bool on = false;
			if(!combat_view_onoff(third, shown, on)) {
				send_to_char(kCombatViewUsage, ch);
				return;
			}
			v = combat_view::with_flag(v, w.cat, bit, !on);
		}
	}
	else if(top == 4) {
		/* summary */
		bool on = false;
		if(!combat_view_onoff(second, combat_view::summary(v), on)) {
			send_to_char(kCombatViewUsage, ch);
			return;
		}
		v = on ? (v | combat_view::kSummaryBit) : (v & ~combat_view::kSummaryBit);
	}
	else if(top == 5) {
		/* preset */
		bool ok = false;
		v = combat_view_preset(v, second, ok);
		if(!ok) {
			send_to_char("$c0009Preset sconosciuto$c0007: $c0013solo$c0007, $c0013group$c0007 o $c0013raid$c0007.\n\r", ch);
			return;
		}
	}
	else {
		/* vecchie scorciatoie: tutte e quattro le categorie */
		bool current = false;
		if(top == 6) {
			current = combat_view::mode(v, combat_view::Category::Mine) == combat_view::Mode::Compact;
		}
		else if(top == 7) {
			current = !combat_view::no_weapon_spell(v, combat_view::Category::Mine);
		}
		else {
			current = !combat_view::no_miss(v, combat_view::Category::Mine);
		}
		bool on = false;
		if(!combat_view_onoff(second, current, on)) {
			send_to_char(kCombatViewUsage, ch);
			return;
		}
		for(int i = 0; i < combat_view::kCategories; ++i) {
			const auto c = static_cast<combat_view::Category>(i);
			if(top == 6) {
				v = combat_view::with_mode(v, c, on ? combat_view::Mode::Compact : combat_view::Mode::Full);
			}
			else {
				v = combat_view::with_flag(v, c, top == 7 ? combat_view::kNoWeaponSpellBit
										   : combat_view::kNoMissBit, !on);
			}
		}
	}

	who->player.combat_view = v;
	const std::string out = std::string("$c0010Impostazione aggiornata.$c0007\n\r") + combat_view_table(v);
	send_to_char(out.c_str(), ch);
}

ACTION_FUNC(do_whois) {
	char name[128],buf[254];
	struct char_data* finger;

	arg= one_argument(arg,name);

	if(!*name) {
		send_to_char("Finger whom?!?!\n\r",ch);
		return;
	}

	if(!(finger=get_char(name))) {
		send_to_char("No person by that name\n\r",ch);
	}
	else {
		if(CAN_SEE(ch,finger)&& IS_PC(finger)) {

			act("$c0001$N's finger stats:\n\r",FALSE,ch,0,finger,TO_CHAR);
			sprintf(buf,"$c0005Email       : $c0011%s\n\r"
					"$c0005In real life: $c0011%s$c0007",
					finger->specials.email,finger->specials.realname);
			act(buf,FALSE,ch,0,0,TO_CHAR);
		} /* end cansee */
		else {
			send_to_char("No person by that name\n\r",ch);
		}
	} /* end found finger'e */

}

void do_ego_eq_action(struct char_data* ch) {
	struct obj_data* obj ;

	for(int j = 0; j < MAX_WEAR; j++) {
		if(ch->equipment[j] && ch->equipment[j]->item_number>=0) {
			obj = ch->equipment[j];
			parse_eq_action(ch, obj);
		}
	}
}
void parse_eq_action(struct char_data* ch, struct obj_data* obj) {
	if(obj->contains) {
		parse_eq_action(ch, obj->contains);
	}
	if(obj->next_content) {
		parse_eq_action(ch, obj->next_content);
	}
	ck_eq_action(ch, obj);
}

void ck_eq_action(struct char_data* ch, struct obj_data* obj) {
	int keyword=0;
	int gone=0;
	int j = 0 ;
	struct char_data* tmp_ch ;
	struct obj_data* tmp_obj ;
	struct room_data* ch_room ;

	ch_room = real_roomp(ch->in_room);

	if(IS_RARE(obj) && !EgoSave(ch)) {

		if(obj->carried_by) {
			/* Se l'align non e' quello giusto l'oggetto se ne va */
			if(ItemAlignClash(ch, obj)) {
				obj_from_char(obj);
				obj_to_room(obj,ch->in_room);
				check_falling_obj(obj, ch->in_room);
				gone = 1;
			}
			/* Altrimenti cerca di essere indossato */
			else if(number(0,1)) {
				const ObjWearInfer wearSlot =
				    obj_infer_wear(obj->obj_flags.wear_flags, obj->obj_flags.type_flag);
				keyword = wearSlot.keyword;
				j = wearSlot.equipPos;

				if(keyword != kObjWearKeywordNone) {
					if(j >= 0 && ch->equipment[j]) {
						tmp_obj = unequip_char(ch,j) ;
						if(tmp_obj) {
							obj_to_char(tmp_obj, ch);
						}
						if(number(0,1)) {
							act("Smetti di usare $p.",FALSE,ch,tmp_obj,0,TO_CHAR);
							act("$n smette di usare $p.",TRUE,ch,tmp_obj,0,TO_ROOM);
						}
						else if(number(0,2)) {
							act("Smetti di usare $p e lo getti in terra.",FALSE,ch,tmp_obj,0,TO_CHAR);
							act("$n smette di usare $p e lo getta in terra.",TRUE,ch,tmp_obj,0,TO_ROOM);
							obj_from_char(tmp_obj);
							obj_to_room(tmp_obj, ch->in_room);
							check_falling_obj(tmp_obj, ch->in_room);
						}
						else {
							act("Smetti di usare $p e lo getti via.",FALSE,ch,tmp_obj,0,TO_CHAR);
							act("$n smette di usare $p e lo getta via.",TRUE,ch,tmp_obj,0,TO_ROOM);
							obj_from_char(tmp_obj);
							extract_obj(tmp_obj);
						}
					}
					wear(ch, obj, keyword);
				}
			}
			/* Altrimenti guarda se c'e' qualcuno con un carisma decente in giro */
			else {
				mudlog(LOG_CHECK, "%s is looking for a better guy",
					   obj->name);
				for(tmp_ch = ch_room->people; tmp_ch; tmp_ch = tmp_ch->next_in_room) {
					if(GET_CHR(tmp_ch) > GET_CHR(ch) &&
							GetMaxLevel(tmp_ch) >= GetMaxLevel(ch)) {
						obj_from_char(obj);
						obj_to_char(obj, tmp_ch);
						mudlog(LOG_CHECK, "%s liked very much %s",
							   obj->name, GET_NAME(tmp_ch));
						gone = 1 ;
					}
				}
				/* Altrimenti se ne va sconsolato... */
				if(!gone && !number(0,2)) {
					obj_from_char(obj);
					obj_to_room(obj, ch->in_room);
					check_falling_obj(obj, ch->in_room);
					mudlog(LOG_CHECK, "%s has gone..",
						   obj->name);
				}
			}
		}

		else if(obj->in_obj) {
			if(!number(0,2)) {
				tmp_obj = obj->in_obj ;
				act("$p improvvisamente si lacera!",TRUE,ch,tmp_obj,0,TO_CHAR);
				MakeScrap(ch, NULL, tmp_obj) ;
			}
		}

		else if(obj->equipped_by) {
			if(GET_ITEM_TYPE(obj) == ITEM_WEAPON) {
				if(GET_POS(ch) == POSITION_SLEEPING) {
					act("Una botta in testa ti sveglia all'improvviso!",FALSE,ch,obj,0,TO_CHAR);
					act("$p improvvisamente sobbalza e colpisce in testa $n.",TRUE,ch,obj,0,TO_ROOM);
					GET_POS(ch) = POSITION_SITTING;
				}
				else if(GET_POS(ch) == POSITION_SITTING || GET_POS(ch) == POSITION_RESTING) {
					act("$p ti punge con impazienza il sedere e ti costringe ad alzarti.",FALSE,ch,obj,0,TO_CHAR);
					act("$p colpisce ripetutamente $n per farlo alzare.",TRUE,ch,obj,0,TO_ROOM);
					GET_POS(ch) = POSITION_STANDING;
				}
				else if(GET_POS(ch) == POSITION_STANDING) {
					for(tmp_ch = ch_room->people; tmp_ch; tmp_ch = tmp_ch->next_in_room) {
						if(ItemAlignClash(tmp_ch, obj)) {
							act("$p si muove nelle tue mani senza controllo!!",FALSE,ch,obj,0,TO_CHAR);
							act("$p salta alla gola di $N.",TRUE,ch,obj,tmp_ch,TO_ROOM);
							do_hit(ch,tmp_ch->player.name, 0);
						}
					}
				}
				else if(number(0,1) && ch->specials.fighting
						&& ItemAlignClash(ch->specials.fighting, obj)) {
					if(!IS_SET(ch->specials.affected_by2,AFF2_BERSERK)) {
						mudlog(LOG_CHECK, "trying to berserk because of item ");
						act("BANZAI!!! Morte agli infedeli!!!",FALSE,ch,obj,0,TO_CHAR);
						act("$n sembra preso da una incontrollabile furia omicida!",TRUE,ch,obj,NULL,TO_ROOM);
						SET_BIT(ch->specials.affected_by2,AFF2_BERSERK);
					}
				}
			}
			else if(!number(0,4)) {
				obj_to_char(unequip_char(ch, obj->eq_pos), ch);
			}
		}
		else {
			mudlog(LOG_SYSERR, "Object %s carried by %s but not equip or carried or in bag"
				   , obj->name, GET_NAME(ch));
			act("Dove diavolo e' $p? (Segnala la cosa ad un coder per piacere :-))", FALSE, ch, obj, NULL, TO_CHAR);
		}

	}
}

ACTION_FUNC(do_insert)
{
	incastona_from_command(ch, arg, nullptr);
}


} // namespace Alarmud
