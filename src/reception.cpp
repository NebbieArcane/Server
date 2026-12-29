/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/***************************  System  include ************************************/
#include <cstdio>
#include <cstdlib>
//#include <sys/ctime>
#include <ctime>
#include <dirent.h>
#include <cerrno>
#include <cstring>
#include <charconv>
#include <string_view>
#include <sys/stat.h>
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
#include <vector>
#include <algorithm>
#include <map>
#include <unordered_map>
#include <utility>
#include "reception.hpp"
#include "achievements.hpp"
#include "utility.hpp"
#include "object_instance.hpp"
#include "edit_pool.hpp"
#include "clan_symbol.hpp"
#include "legacy_loader.hpp"
#include "legacy_import.hpp"
#include "spec_procs2.hpp"
#include "act.other.hpp"
#include "act.social.hpp"
#include "act.wizard.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "handler.hpp"
#include "character_item_loss.hpp"
#include "inventory_overflow.hpp"
#include "spec_procs.hpp"
#include "version.hpp"
#include "vt_screen.hpp" /* vt_statusbar_set */
#if USE_MYSQL
#include "Sql.hpp"
#include "toon_migration.hpp"
#include "procarea_fatigue.hpp"
#include "procarea_records.hpp"
#include "odb/account-odb.hxx"
#include <odb/exception.hxx>
#include <odb/mysql/connection.hxx>
#include <mysql/mysql.h>
#include <sstream>
#include <string>
#include <unordered_set>
#endif

namespace Alarmud {


#define OBJ_SAVE_FILE "pcobjs.obj"
#define OBJ_FILE_FREE "\0\0\0"
#define IS_RENT 127

int cur_depth = 0;
int DontShow = 0;
static int RentItem=0;
/* ************************************************************************
* Routines used for the "Offer"                                           *
************************************************************************* */

void add_obj_cost(struct char_data* ch, struct char_data* re,
				  struct obj_data* obj, struct obj_cost* cost) {
	char buf[MAX_INPUT_LENGTH*2]; // SALVO aumento la lunghezza della stringa per il bug su offer

	int ItemType=0;
	/* Add cost for an item and it's contents, and next->contents */

	if(obj) {
		if(obj->item_number > -1 &&
				cost->ok && ItemEgoClash(ch, obj, 0) >= -10 &&
				obj->obj_flags.cost_per_day >= 0) {

			cost->total_cost += obj->obj_flags.cost_per_day;

			if(re && DontShow==0) {
				snprintf(buf,sizeof(buf)-1, "%-40s : %s%s%s monete %s\n\r",
						obj->short_description,
						obj->obj_flags.cost_per_day ? "$c0015" : "",
						format_thousands_padded(obj->obj_flags.cost_per_day, 9).c_str(),
						obj->obj_flags.cost_per_day ? "$c0007" : "",
						obj->obj_flags.cost>=LIM_ITEM_COST_MIN?"$c0001[RARO]$c0007":"");
				send_to_char(buf, ch);
			}
			ItemType=(GET_ITEM_TYPE(obj));
			switch(ItemType)
            {
                case ITEM_FOOD:
                case ITEM_DRINKCON:
                case ITEM_M_GEM:
                case ITEM_M_MINERAL:
                case ITEM_BAR:
                case ITEM_POTION:
                    RentItem--;
				/* FALLTHRU */

                default:
                    cost->no_carried++;
                    if(TANNED(obj))
                    {
                        RentItem--;
                    }
                    RentItem++;
                    break;
            }

			add_obj_cost(ch, re, obj->contains, cost);
			add_obj_cost(ch, re, obj->next_content, cost);
		}
		else if(cost->ok) {
			if(re) {
				act("$n ti dice 'Non posso tenere $p'",FALSE,re,obj,ch,TO_VICT);
				cost->ok = FALSE;
			}
			else {
#if NODUPLICATES
#else
				act("$p non puo' essere salvato.",FALSE,ch,obj,0,TO_CHAR);
#endif
				cost->ok = FALSE;

			}
		}
	}
}


/** Rari in post-order: prima il contenuto, poi il contenitore. Non segue i sibling. */
static void forcerent_collect_limited_tree(struct obj_data* obj,
		std::vector<struct obj_data*>& out) {
	if(!obj) {
		return;
	}
	for(struct obj_data* c = obj->contains; c; c = c->next_content) {
		forcerent_collect_limited_tree(c, out);
	}
	if(IS_RARE(obj)) {
		out.push_back(obj);
	}
}

/** I rari chiusi in un pezzo indossato, senza il pezzo stesso. */
static void forcerent_collect_limited_worn_contents(struct obj_data* worn,
		std::vector<struct obj_data*>& out) {
	if(!worn) {
		return;
	}
	for(struct obj_data* c = worn->contains; c; c = c->next_content) {
		forcerent_collect_limited_tree(c, out);
	}
}

/** Se il raro e' un contenitore, il resto torna in inventario. */
static void forcerent_spill_contents_to_char(struct char_data* ch, struct obj_data* obj) {
	if(!ch || !obj) {
		return;
	}
	while(obj->contains) {
		struct obj_data* inner = obj->contains;
		obj_from_obj(inner);
		obj_to_char(inner, ch);
	}
}

/** Stacca un raro dall'inventario o da un contenitore (non dagli slot indossati). */
static struct obj_data* forcerent_detach_limited(struct char_data* ch, struct obj_data* obj) {
	if(!ch || !obj) {
		return obj;
	}
	forcerent_spill_contents_to_char(ch, obj);
	if(obj->in_obj) {
		obj_from_obj(obj);
		return obj;
	}
	if(obj->carried_by) {
		obj_from_char(obj);
	}
	return obj;
}

static void forcerent_deposit_limited(struct char_data* ch,
		std::vector<struct obj_data*>& removed, const char* detail_ok, const char* detail_fail) {
	if(removed.empty()) {
		return;
	}
	const bool deposited = inventory_overflow_append(ch, removed);
	character_item_loss_log_list(ch, removed, kItemLossForcerentLimited,
								 deposited ? detail_ok : detail_fail);
	for(struct obj_data* obj : removed) {
		extract_obj(obj);
	}
}

/* forcerent can be:
 * 0 = normal rent
 * 1 = autorent
 * n = store
 * */
bool recep_offer(struct char_data* ch,  struct char_data* receptionist,
				 struct obj_cost* cost, int forcerent) {
	int i, limited_items=0, limited_items_carrying=0;
	char buf[MAX_INPUT_LENGTH];
	cost->total_cost = 100; /* Minimum cost */
	cost->no_carried = 0;
	cost->ok = TRUE; /* Use if any "-1" objects */

#if EGO
	/* Chiamata per il controllo dell'EGO dell'eq raro
	   per evitare che uno possa entrare e rentare
	   completamente indenne!
	   Gaia 2001 */

	if(IS_SET(ch->specials.act, ACT_POLYSELF) || (IS_PC(ch) && !EgoSave(ch))) {
		do_ego_eq_action(ch);
	}

#endif

	if(IS_AFFECTED2((IS_POLY(ch)) ? ch->desc->original : ch, AFF2_PKILLER)) {  // SALVO controllo pkiller
		if(receptionist) {
			snprintf(buf, sizeof(buf)-1, "$n tells you 'Sorry, but someone accused you of murder"
					"... so you better stay a little more!!");
			act(buf,FALSE,receptionist,0,ch,TO_VICT);
		}
		return(FALSE);
	}
	if(forcerent==1) {
		mudlog(LOG_PLAYERS, "%s is being force rented!", GET_NAME(ch));
	}
	RentItem=0;
	add_obj_cost(ch, receptionist, ch->carrying, cost);
	limited_items +=CountLims(ch->carrying);
	ch->player.oggetti = ContaOggetti(ch->carrying);
	for(i = 0; i<MAX_WEAR; i++) {
		add_obj_cost(ch, receptionist, ch->equipment[i], cost);
		limited_items +=CountLims(ch->equipment[i]);
		ch->player.oggetti += ContaOggetti(ch->equipment[i]);
	}

	if(!cost->ok) {
		return(FALSE);
	}


	if(cost->no_carried == 0) {
		if(receptionist)
			act("$n ti dice 'Ma se non hai niente con te!!!'", FALSE,
				receptionist, 0, ch, TO_VICT);
		return(FALSE);
	}


#if LIMITED_ITEMS
	if(limited_items > MaxLimited(GetMaxLevel(ch))|| limited_items_carrying) {
		if(receptionist) {
			snprintf(buf, sizeof(buf), "$n tells you 'Sorry, but I can't store more than %d "
					"limited items.",
					MaxLimited(GetMaxLevel(ch)));
			act(buf,FALSE,receptionist,0,ch,TO_VICT);
			return(FALSE);
		}

		/* auto renting a idle person, lets wack items they should not
		 * carry here! (limited items) */

		if(!receptionist && (forcerent==1)) {
			int need = limited_items - MaxLimited(GetMaxLevel(ch));
			std::vector<struct obj_data*> carry_lims;
			std::vector<struct obj_data*> worn_bag_lims;

			/* Inventario e contenuto dei contenitori, dal pezzo piu' interno. */
			for(struct obj_data* root = ch->carrying; root; root = root->next_content) {
				forcerent_collect_limited_tree(root, carry_lims);
			}
			/* Poi i rari chiusi nei contenitori indossati. L'eq indosso non si tocca. */
			for(i = 0; i < MAX_WEAR; i++) {
				forcerent_collect_limited_worn_contents(ch->equipment[i], worn_bag_lims);
			}

			if(!carry_lims.empty() && need > 0) {
				mudlog(LOG_PLAYERS,"Removing carried limited items from %s in force rent.",
					   GET_NAME(ch));
				std::vector<struct obj_data*> carry_removed;
				for(struct obj_data* obj : carry_lims) {
					if(need <= 0) {
						break;
					}
					struct obj_data* taken = forcerent_detach_limited(ch, obj);
					if(taken) {
						carry_removed.push_back(taken);
						need--;
					}
				}
				forcerent_deposit_limited(ch, carry_removed,
										  "carry -> Efesto", "carry extract");
			}

			if(!worn_bag_lims.empty() && need > 0) {
				mudlog(LOG_PLAYERS,"Removing limited items from worn containers of %s in force rent.",
					   GET_NAME(ch));
				std::vector<struct obj_data*> worn_bag_removed;
				for(struct obj_data* obj : worn_bag_lims) {
					if(need <= 0) {
						break;
					}
					struct obj_data* taken = forcerent_detach_limited(ch, obj);
					if(taken) {
						worn_bag_removed.push_back(taken);
						need--;
					}
				}
				forcerent_deposit_limited(ch, worn_bag_removed,
										  "equip -> Efesto", "equip extract");
			}

			if(need > 0) {
				mudlog(LOG_PLAYERS, "%s force rented and still had more limited "
					   "items than suppose to.", GET_NAME(ch));
			}
		} /* end remove limited on force rent */
	}
#endif


	if(cost->no_carried > MAX_OBJ_SAVE)
	{
		if(receptionist)
		{
			snprintf(buf, sizeof(buf)-1, "$n tells you 'Sorry, but I can't store more than %d items.", MAX_OBJ_SAVE);
			act(buf, FALSE, receptionist, 0, ch, TO_VICT);
		}
		else if(!IS_SET(ch->player.user_flags, WARNINGS_MODE_OFF))
		{
			snprintf(buf, sizeof(buf)-1, "$c5009WARNING$c0011 - $c0015Stai portando troppa roba con te,\n\r"
			"          $c0015verranno salvati solamente %d oggetti.", MAX_OBJ_SAVE);
			act(buf, FALSE, ch, 0, ch, TO_VICT);
		}
		return(FALSE);
	}

	if(!IS_IMMORTAL(ch) && HasClass(ch, CLASS_MONK)) {
		if(cost->no_carried > MONK_MAX_RENT+4980) {
			send_to_char("Your vows forbid you to carry more than 5000 items.\n\r", ch);
			return(FALSE);
		}
	}

#if NEW_RENT
	/* RENTAL COST ADJUSTMENT modificare qui e tutte le occorrenze RENTAL COST ADJ  per forzare rent a zero*/
	cost->total_cost = 0;
#else
#endif
#if ALAR_RENT
	int sconto=0;
	sconto=(RentItem/2)-15;
	if(RentItem>30) {
		sconto+=(RentItem/5);
	}
	if(RentItem>60) {
		sconto+=(RentItem/3);
	}
	if(RentItem>90) {
		sconto+=(RentItem/2);
	}
	if(RentItem>120) {
		sconto+=(RentItem/2);
	}
	if(RentItem>150) {
		sconto+=(RentItem/2);
	}
	if(RentItem>180) {
		sconto+=(RentItem/2);
	}
	sconto+=limited_items;
	cost->total_cost=(cost->total_cost)*(100+sconto)/100;
#endif

	if(receptionist) {
#if ALAR_RENT
		snprintf(buf, sizeof(buf)-1,"$n ti dice 'Hai con te %d oggett%c escluso le vettovaglie e materiali vari.'", RentItem,RentItem > 1 ? 'i' : RentItem == 0 ? 'i' : 'o');
		act(buf,FALSE,receptionist,0,ch,TO_VICT);
		snprintf(buf, sizeof(buf)-1,"$n ti dice 'Il che significa %s$c0007 del %d%%!'",
				sconto>0?"$c0001una maggiorazione":"$c0010uno sconto",
				abs(sconto));
#endif
		act(buf,FALSE,receptionist,0,ch,TO_VICT);
		snprintf(buf,sizeof(buf)-1,
				"$n ti dice 'Ti viene a costare $c0015%s$c0007 monete al giorno.'",
				format_thousands(cost->total_cost).c_str());
		act(buf,FALSE,receptionist,0,ch,TO_VICT);

		/* Controllo se sono in una rece di un castello e aggiusto il conto ***Flyp 20020214 *** */
		if(FindMobInRoomWithFunction(receptionist->in_room, reinterpret_cast<genericspecial_func>(creceptionist))) {
			cost->total_cost=(int)(cost->total_cost*0.8);
			snprintf(buf, sizeof(buf)-1, "$n ti dice 'Ma sei nel castello, quindi ti costa $c0015%s$c0007 monete al giorno.'",
					 format_thousands(cost->total_cost).c_str());
			act(buf,FALSE,receptionist,0,ch,TO_VICT);
		}

		if(forcerent>1) {
			forcerent=MAX(forcerent,20);
			cost->total_cost*=(forcerent/2);
			if(forcerent > 1000000) {
				GET_GOLD(ch)=-5000000;
				cost->total_cost=1000000;
				snprintf(buf,sizeof(buf)-1,"$n ti dice 'Poiche' hai barato... prenotando %d giorni, "
						"ci rimetti anche la camicia.",
						forcerent);
				mudlog(LOG_CHECK,"%s ci ha provato e ora ha %d coins.",GET_NAME(ch),GET_GOLD(ch));
			}
			else {
				snprintf(buf,sizeof(buf)-1,"$n ti dice 'Poiche' hai prenotato per %d giorni, "
						"$c0001 ti costa SUBITO$c0007 $c0015%s$c0007 monete.",
						forcerent, format_thousands(cost->total_cost).c_str());
			}
			act(buf,FALSE,receptionist,0,ch,TO_VICT);
		}

		/* just a bit on informative coding, wasted space... msw */

		if(limited_items <= 5)
			snprintf(buf, sizeof(buf)-1,"$n ti dice 'Hai %d oggetti rari.'",
					limited_items);
		else if(limited_items <= 8)
			snprintf(buf, sizeof(buf)-1,"$n ti dice 'Hum, hai %d oggetti rari, mica male.'",
					limited_items);
		else if(limited_items < 10)
			snprintf(buf, sizeof(buf)-1,"$n ti dice 'Hai %d oggetti rari. Cosa vuoi fare? Aprire un supermarket?'",
					limited_items);
		else if(limited_items >= 10)
			snprintf(buf, sizeof(buf)-1,"$n ti dice 'WOW! Hai %d oggetti rari. Pensi di essere sol$B a giocare?!?'",
					limited_items);

		act(buf,FALSE,receptionist,0,ch,TO_VICT);

		if(cost->total_cost > (unsigned int)GET_GOLD(ch)) {  // SALVO meglio unsigned
			act("$n ti dice 'Che oltretutto nemmeno ti puoi permettere.'",
				FALSE,receptionist,0,ch,TO_VICT);

			if(GetMaxLevel(ch) >=IMMORTALE) {
				act("$n ti dice 'Va beh... visto che sei Immortale... suppongo vada bene cosi'.",
					FALSE,receptionist,0,ch,TO_VICT);
				cost->total_cost = 0;
			}
		}

	} /* If receptionist */



	if(cost->total_cost > (unsigned int)GET_GOLD(ch)) {    // SALVO meglio unsigned
		if(forcerent==1) {
			mudlog(LOG_PLAYERS, "%s is being force rented and does not have gold!",
				   GET_NAME(ch));
		}
		return(FALSE);
	}
	else {
		if(forcerent>1) {
			mudlog(LOG_CHECK,"%s: autostoring %d days (%d coins)",GET_NAME(ch),
				   (forcerent*2),cost->total_cost);
			GET_GOLD(ch)-=cost->total_cost;
			cost->total_cost = 0;

		}
		return(TRUE);
	}
}



/* ************************************************************************
* General save/load routines                                              *
************************************************************************* */

void update_file(struct char_data* ch, struct obj_file_u* st,
				 std::vector<inventory_flat_item>* rent_flat) {
	FILE* fl;
	char buf[200];
	struct char_data*  k;
	/*
	 * write the aliases and bamfs:
	 */
#if 0
	if(IS_LINKDEAD(ch)) {
		mudlog(LOG_CHECK,"Can't save %s (linkdead)",GET_NAME(ch));
		return;
	}
#endif
	if(IS_POLY(ch)) {
		k=ch->desc->original;
	}
	else {
		k=ch;
	}
	PushStatus("update_file");
	snprintf(buf,sizeof(buf)-1, "%s/%s", RENT_DIR, lower(GET_NAME(k)));
	PushStatus("update_file1");

	PushStatus("update_file2");
#if USE_MYSQL
	if(!toon_is_migrated_by_name(GET_NAME(k))) {
		write_char_extra(k);
	}
#else
	write_char_extra(k);
#endif

#if USE_MYSQL
	if(toon_is_migrated_by_name(GET_NAME(k))) {
		std::strcpy(st->owner, GET_NAME(k));
#if INVENTORY_SAVE_INCREMENTAL
		std::vector<inventory_flat_item> empty_flat;
		std::vector<inventory_flat_item>& flat = (rent_flat != nullptr) ? *rent_flat : empty_flat;
		if(!save_character_rent_incremental(k, st, flat)) {
			mudlog(LOG_SYSERR,
				   "update_file: save_character_rent_incremental failed for %s, full fallback",
				   GET_NAME(k));
			if(!save_character_to_db(k, nullptr, st, CHAR_DB_SAVE_EXTRA | CHAR_DB_SAVE_RENT,
									 &flat)) {
				mudlog(LOG_SYSERR, "update_file: save_character_to_db failed for %s", GET_NAME(k));
			}
		}
#else
		if(!save_character_to_db(k, nullptr, st, CHAR_DB_SAVE_EXTRA | CHAR_DB_SAVE_RENT)) {
			mudlog(LOG_SYSERR, "update_file: save_character_to_db failed for %s", GET_NAME(k));
		}
#endif
		else {
			mudlog(LOG_SAVE, "update_file: skip rent/.aux file for migrated %s", GET_NAME(k));
		}
		PopStatus();
		PopStatus();
		PopStatus();
		return;
	}
#endif

	if(!(fl = fopen(buf, "w"))) {
		mudlog(LOG_ERROR,"%s:%s","saving PC's objects",strerror(errno));
		assert(0);
	}

	rewind(fl);
	strcpy(st->owner, GET_NAME(k));

	WriteObjs(fl, st);

	fclose(fl);

#if USE_MYSQL
	if(!save_rent_mysql(GET_NAME(k), *st)) {
		mudlog(LOG_SYSERR, "update_file: save_rent_mysql failed for %s", GET_NAME(k));
	}
#endif

	PopStatus();
	PopStatus();
	PopStatus();
}


/**************************************************************************
 * Routines used to load a characters equipment from disk
 **************************************************************************/

static void rent_load_obj_to_char(struct obj_data* object, struct char_data* ch) {
	if(object == nullptr || ch == nullptr) {
		return;
	}
	if(ch->carrying == nullptr) {
		ch->carrying = object;
	}
	else {
		struct obj_data* tail = ch->carrying;
		while(tail->next_content != nullptr) {
			tail = tail->next_content;
		}
		tail->next_content = object;
	}
	object->next_content = nullptr;
	object->carried_by = ch;
	object->in_room = NOWHERE;
	object->equipped_by = nullptr;
	object->in_obj = nullptr;
	IS_CARRYING_W(ch) += GET_OBJ_WEIGHT(object);
	IS_CARRYING_N(ch)++;
}

static void rent_load_obj_to_obj(struct obj_data* obj, struct obj_data* obj_to) {
	if(obj == nullptr || obj_to == nullptr) {
		return;
	}
	if(obj_to->contains == nullptr) {
		obj_to->contains = obj;
	}
	else {
		struct obj_data* tail = obj_to->contains;
		while(tail->next_content != nullptr) {
			tail = tail->next_content;
		}
		tail->next_content = obj;
	}
	obj->next_content = nullptr;
	obj->in_obj = obj_to;
	obj->carried_by = nullptr;
	obj->equipped_by = nullptr;

	struct obj_data* tmp_obj = obj->in_obj;
	for(; tmp_obj != nullptr && tmp_obj->in_obj != nullptr; tmp_obj = tmp_obj->in_obj) {
		GET_OBJ_WEIGHT(tmp_obj) += GET_OBJ_WEIGHT(obj);
	}
	if(tmp_obj != nullptr) {
		GET_OBJ_WEIGHT(tmp_obj) += GET_OBJ_WEIGHT(obj);
	}
	if(tmp_obj != nullptr && tmp_obj->carried_by != nullptr) {
		IS_CARRYING_W(tmp_obj->carried_by) += GET_OBJ_WEIGHT(obj);
	}
}

static const char* rent_obj_label(const struct obj_data* obj) {
	static const char kUnknown[] = "?";
	if(obj == nullptr) {
		return kUnknown;
	}
	if(obj->short_description && obj->short_description[0] != '\0') {
		return obj->short_description;
	}
	if(obj->name && obj->name[0] != '\0') {
		return obj->name;
	}
	return kUnknown;
}

static void rent_load_nested_obj(struct char_data* ch, struct obj_data* obj,
								 struct obj_data* parent, bool preserve_db_order) {
	if(parent == nullptr) {
		return;
	}
	if(inventory_obj_is_container(parent)) {
		if(preserve_db_order) {
			rent_load_obj_to_obj(obj, parent);
		}
		else {
			obj_to_obj(obj, parent);
		}
		return;
	}
	mudlog(LOG_SYSERR,
		   "Corrupted rent for %s: '%s' nested in non-container '%s'; moved to inventory",
		   GET_NAME(ch), rent_obj_label(obj), rent_obj_label(parent));
	if(preserve_db_order) {
		rent_load_obj_to_char(obj, ch);
	}
	else {
		obj_to_char(obj, ch);
	}
}

static void rent_equip_or_carry(struct char_data* ch, struct obj_data* obj, ubyte wearpos,
								bool worn_slots[MAX_WEAR + 1], bool preserve_db_order) {
	if(!wearpos) {
		if(preserve_db_order) {
			rent_load_obj_to_char(obj, ch);
		}
		else {
			obj_to_char(obj, ch);
		}
		return;
	}
	const int pos = static_cast<int>(wearpos) - 1;
	if(wearpos > MAX_WEAR || pos < 0 || pos >= MAX_WEAR || ch->equipment[pos] ||
	   worn_slots[wearpos]) {
		mudlog(LOG_PLAYERS,
			   "rent load: duplicate wear_pos for %s putting in inventory",
			   GET_NAME(ch));
		if(preserve_db_order) {
			rent_load_obj_to_char(obj, ch);
		}
		else {
			obj_to_char(obj, ch);
		}
		return;
	}
	equip_char(ch, obj, pos);
	worn_slots[wearpos] = true;
}

void obj_store_to_char(struct char_data* ch, struct obj_file_u* st,
					   const unsigned long long* db_inventory_ids) {
	struct obj_data* obj;
	struct obj_data* in_obj[64],*last_obj = NULL;
	int tmp_cur_depth=0;
	int i, j;
	bool worn_slots[MAX_WEAR + 1] {};
	const bool preserve_db_order = (db_inventory_ids != nullptr);

	void obj_to_char(struct obj_data *object, struct char_data *ch);

	for(i = 0; i < 64; i++) {
		in_obj[ i ] = NULL;
	}

	SetStatus(STATUS_OTCBEFORELOOP, NULL);

	for(i=0; i<st->number; i++) {
		SetStatus(STATUS_OTCREALOBJECT, NULL);

		if(st->objects[i].item_number <= 0) {
			continue;
		}
		SetStatus(STATUS_OTCREADOBJECT, NULL);
		obj = object_instance_load_stored(st->objects[i].item_number, 0);
		if(obj != NULL) {
#if LIMITED_ITEMS
				/* Se l' oggetto costa al rent, e' considerato raro, e percio' viene
				 * gia' contato nella procedura CountLimitedItems. Questo dovrebbe
				 * risolvere il problema degli oggetti rari che non ripoppano come
				 * dovrebbero. Gli edit/instance sono gia' esclusi dal contatore.
				 */
				if(obj->item_number >= 0 &&
						obj->obj_flags.cost >= LIM_ITEM_COST_MIN &&
						!object_is_zone_limit_exempt(obj)) {
					obj_index[ obj->item_number ].number--;
				}
#endif
				SetStatus(STATUS_OTCCOPYVALUE, NULL);

#if USE_MYSQL
				/* Instance apply gia' fatto in load_stored. Rent vince su
				 * values/flags/affect/testi (possesso PG). Clan symbol: solo
				 * instance (template condiviso). */
				if(obj->db_instance_id != 0 && clan_symbol_is_obj(obj)) {
					/* no overlay */
				}
				else
#endif
				{
				obj->obj_flags.value[0] = st->objects[i].value[0];
				obj->obj_flags.value[1] = st->objects[i].value[1];
				obj->obj_flags.value[2] = st->objects[i].value[2];
				obj->obj_flags.value[3] = st->objects[i].value[3];
				obj->obj_flags.extra_flags  = st->objects[i].extra_flags;
				if(IS_SET(ch->specials.act,PLR_NEW_EQ))
				{
					obj->obj_flags.extra_flags2 = st->objects[i].extra_flags2;
					if(IsQuestItem(obj)) 	// se l'oggetto e' un premio di una quest setto il bit
					{
						if(!IS_SET(obj->obj_flags.extra_flags2, ITEM2_QUEST))
						{
							SET_BIT(obj->obj_flags.extra_flags2, ITEM2_QUEST);
						}
					}
				}
				else
				{
					obj->obj_flags.extra_flags2 = 0;
				}
				obj->obj_flags.weight       = st->objects[i].weight;
				obj->obj_flags.timer        = st->objects[i].timer;
				obj->obj_flags.bitvector    = st->objects[i].bitvector;

				SetStatus(STATUS_OTCFREESTRING, NULL);

				if(obj->name) {
					free(obj->name);
				}
				if(obj->short_description) {
					free(obj->short_description);
				}
				if(obj->description) {
					free(obj->description);
				}

				SetStatus(STATUS_OTCALLOCSTRING, NULL);

				obj->name = (char*)malloc(strlen(st->objects[i].name)+1);
				obj->short_description = (char*)malloc(strlen(st->objects[i].sd)+1);
				obj->description = (char*)malloc(strlen(st->objects[i].desc)+1);

				SetStatus(STATUS_OTCCOPYSTRING, NULL);

				strcpy(obj->name, st->objects[i].name);
				strcpy(obj->short_description, st->objects[i].sd);
				strcpy(obj->description, st->objects[i].desc);

				hydrate_personal_owner_from_ed(obj, true);

				SetStatus(STATUS_OTCCOPYAFFECT, NULL);

				for(j=0; j<MAX_OBJ_AFFECT; j++) {
					obj->affected[j] = st->objects[i].affected[j];
				}
				} /* rent overlay (skip clan symbol instance) */

				(void)achie_reward_remap_obj(obj);

				SetStatus(STATUS_OTCBAGTREE, NULL);

				/* item restoring */
				if(st->objects[i].depth > 60) {
					mudlog(LOG_SYSERR, "weird! object have depth >60.");
					st->objects[i].depth = 0;
				}
				if(st->objects[i].depth && st->objects[i].wearpos) {
					mudlog(LOG_SYSERR,
						   "weird! object (%s) weared and in cointainer.",obj->name);
					st->objects[i].depth = st->objects[i].wearpos=0;
				}
				if(st->objects[i].depth > tmp_cur_depth) {
					if(st->objects[i].depth != tmp_cur_depth + 1) {
						mudlog(LOG_SYSERR, "weird! object depth changed from %d to %d",
							   tmp_cur_depth, st->objects[i].depth);
					}
					if(last_obj == NULL) {
						mudlog(LOG_SYSERR,
							   "weird! object depth > current depth but not last_obj in "
							   "obj_store_to_char (reception.c).");
					}

					in_obj[ tmp_cur_depth++ ] = last_obj;
				}
				else if(st->objects[i].depth<tmp_cur_depth) {
					tmp_cur_depth--;
				}
				if(st->objects[ i ].wearpos) {
					rent_equip_or_carry(ch, obj, st->objects[i].wearpos, worn_slots,
										preserve_db_order);
				}
				else if(tmp_cur_depth) {
					if(in_obj[ tmp_cur_depth - 1 ]) {
						rent_load_nested_obj(ch, obj, in_obj[tmp_cur_depth - 1],
											 preserve_db_order);
					}
					else
						mudlog(LOG_SYSERR,
							   "weird! in_obj[ tmp_cur_depth - 1 ] == NULL in "
							   "obj_store_to_char (reception.c).");
				}
				else {
					if(preserve_db_order) {
						rent_load_obj_to_char(obj, ch);
					}
					else {
						obj_to_char(obj, ch);
					}
				}
				if(db_inventory_ids && db_inventory_ids[i] != 0) {
					obj->db_inventory_id = db_inventory_ids[i];
				}
				last_obj = obj;
		}
		SetStatus(STATUS_OTCENDLOOP, NULL);
	}
	sync_char_carry_counts(ch);
	SetStatus(STATUS_OTCAFTERLOOP, NULL);
}

void obj_store_to_char_by_parent(struct char_data* ch,
								 const std::vector<inventory_mysql_row>& rows,
								 const unsigned long long* db_inventory_ids) {
	if(ch == nullptr || rows.empty()) {
		return;
	}

	std::unordered_map<unsigned long long, struct obj_data*> obj_by_id;
	std::unordered_map<unsigned long long, struct obj_data*> id_to_obj;
	bool worn_slots[MAX_WEAR + 1] {};
	struct obj_data* in_obj[64] {};
	struct obj_data* last_obj = nullptr;
	int tmp_cur_depth = 0;
	const bool preserve_db_order = (db_inventory_ids != nullptr);

	for(int i = 0; i < 64; ++i) {
		in_obj[i] = nullptr;
	}

	for(const inventory_mysql_row& row : rows) {
		if(row.id == 0 || row.list_index < 0 || row.list_index >= MAX_OBJ_SAVE) {
			continue;
		}
		if(row.elem.item_number <= 0) {
			continue;
		}
		struct obj_data* obj =
			object_instance_load_stored(row.elem.item_number, row.instance_id);
		if(obj == nullptr) {
			continue;
		}
#if LIMITED_ITEMS
		/* Gia' contati in CountLimitedItemsMysql al boot (come obj_store_to_char).
		 * Edit/instance: esclusi da object_exclude_from_zone_limit in materialize. */
		if(obj->item_number >= 0 &&
				obj->obj_flags.cost >= LIM_ITEM_COST_MIN &&
				!object_is_zone_limit_exempt(obj)) {
			obj_index[obj->item_number].number--;
		}
#endif

#if USE_MYSQL
		/* Instance apply gia' fatto in load_stored. Inventorio/rent vince su
		 * values/flags/affect/testi. Clan symbol: solo instance. */
		if(obj->db_instance_id != 0 && clan_symbol_is_obj(obj)) {
			/* no overlay */
		}
		else
#endif
		{
		obj->obj_flags.value[0] = row.elem.value[0];
		obj->obj_flags.value[1] = row.elem.value[1];
		obj->obj_flags.value[2] = row.elem.value[2];
		obj->obj_flags.value[3] = row.elem.value[3];
		obj->obj_flags.extra_flags = row.elem.extra_flags;
		/* Wear flags diversi dal prototipo (es. HOLD dei pugnali forgiati). Con istanza
		 * comandano quelli di object_instance, gia' applicati in load_stored. */
		if(row.wear_flags != -1 && obj->db_instance_id == 0) {
			obj->obj_flags.wear_flags = row.wear_flags;
		}
		if(IS_SET(ch->specials.act, PLR_NEW_EQ)) {
			obj->obj_flags.extra_flags2 = row.elem.extra_flags2;
		}
		else {
			obj->obj_flags.extra_flags2 = 0;
		}
		obj->obj_flags.weight = row.elem.weight;
		obj->obj_flags.timer = row.elem.timer;
		obj->obj_flags.bitvector = row.elem.bitvector;

		if(obj->name) {
			free(obj->name);
		}
		if(obj->short_description) {
			free(obj->short_description);
		}
		if(obj->description) {
			free(obj->description);
		}
		obj->name = (char*)malloc(strlen(row.elem.name) + 1);
		obj->short_description = (char*)malloc(strlen(row.elem.sd) + 1);
		obj->description = (char*)malloc(strlen(row.elem.desc) + 1);
		strcpy(obj->name, row.elem.name);
		strcpy(obj->short_description, row.elem.sd);
		strcpy(obj->description, row.elem.desc);
		hydrate_personal_owner_from_ed(obj, true);
		for(int j = 0; j < MAX_OBJ_AFFECT; ++j) {
			obj->affected[j] = row.elem.affected[j];
		}
		} /* rent overlay (skip clan symbol instance) */

		(void)achie_reward_remap_obj(obj);

		obj_by_id[row.id] = obj;
		id_to_obj[row.id] = obj;
		if(db_inventory_ids && db_inventory_ids[row.list_index] != 0) {
			obj->db_inventory_id = db_inventory_ids[row.list_index];
		}
		else {
			obj->db_inventory_id = row.id;
		}
	}

	for(const inventory_mysql_row& row : rows) {
		const auto it = obj_by_id.find(row.id);
		if(it == obj_by_id.end()) {
			continue;
		}
		struct obj_data* obj = it->second;

		int depth = static_cast<int>(row.elem.depth);
		ubyte wearpos = row.elem.wearpos;
		if(depth > 60) {
			depth = 0;
		}
		if(depth > 0 && wearpos) {
			mudlog(LOG_SYSERR,
				   "obj_store_to_char_by_parent: weird! object (%s) weared and in container.",
				   rent_obj_label(obj));
			depth = 0;
			wearpos = 0;
		}

		if(depth > tmp_cur_depth) {
			if(depth != tmp_cur_depth + 1) {
				mudlog(LOG_SYSERR, "obj_store_to_char_by_parent: weird depth change from %d to %d",
					   tmp_cur_depth, depth);
			}
			if(last_obj == nullptr) {
				mudlog(LOG_SYSERR,
					   "obj_store_to_char_by_parent: depth > current depth but no last_obj");
			}
			if(tmp_cur_depth >= 0 && tmp_cur_depth < 64) {
				in_obj[tmp_cur_depth++] = last_obj;
			}
		}
		else if(depth < tmp_cur_depth) {
			tmp_cur_depth--;
		}

		struct obj_data* parent_obj = nullptr;
		if(row.parent_inventory_id != 0) {
			const auto parent_it = id_to_obj.find(row.parent_inventory_id);
			if(parent_it != id_to_obj.end()) {
				parent_obj = parent_it->second;
			}
			else {
				mudlog(LOG_SYSERR,
					   "obj_store_to_char_by_parent: missing parent id %llu for %s (%s)",
					   static_cast<unsigned long long>(row.parent_inventory_id), GET_NAME(ch),
					   rent_obj_label(obj));
			}
		}
		if(parent_obj == nullptr && tmp_cur_depth > 0 && in_obj[tmp_cur_depth - 1] != nullptr) {
			parent_obj = in_obj[tmp_cur_depth - 1];
		}

		if(parent_obj != nullptr) {
			rent_load_nested_obj(ch, obj, parent_obj, preserve_db_order);
		}
		else if(wearpos) {
			rent_equip_or_carry(ch, obj, wearpos, worn_slots, preserve_db_order);
		}
		else if(preserve_db_order) {
			rent_load_obj_to_char(obj, ch);
		}
		else {
			obj_to_char(obj, ch);
		}
		last_obj = obj;
	}

	sync_char_carry_counts(ch);
}

void SetPersonOnSave(struct char_data* ch, struct obj_data* obj)
{
	if(!ch || !obj || !GET_NAME(ch)) {
		return;
	}

	strncpy(obj->personal_owner, GET_NAME(ch), sizeof(obj->personal_owner) - 1);
	obj->personal_owner[sizeof(obj->personal_owner) - 1] = '\0';

	/* Runtime: owner nel campo, keyword senza ED* (rent/file via helper). */
	{
		const std::string stripped = object_instance_strip_ed_tokens(obj->name);
		if(obj->name && stripped != obj->name) {
			free(obj->name);
			obj->name = strdup(stripped.c_str());
		}
	}

	if(!IS_OBJ_STAT2(obj, ITEM2_PERSONAL)) {
		SET_BIT(obj->obj_flags.extra_flags2, ITEM2_PERSONAL);
	}
#if USE_MYSQL
	if(obj->db_instance_id != 0 && !clan_symbol_is_obj(obj)) {
		const int base = object_instance_resolve_base_vnum(obj);
		if(base > 0) {
			object_instance_persist(obj, base, obj->db_instance_id, ch, true);
		}
	}
#endif
	mudlog(LOG_PLAYERS, "MUD: Personalized %s[%d] on %s.",
		   (obj->name ? obj->name : "?"), obj_index[obj->item_number].iVNum,
		   GET_NAME(ch));
}

void old_obj_store_to_char(struct char_data* ch, struct old_obj_file_u* st)
{
    struct obj_data* obj;
    struct obj_data* in_obj[64],*last_obj = NULL;
    int tmp_cur_depth=0;
    int i, j, iRealObjNumber;
	bool worn_slots[MAX_WEAR + 1] {};

    void obj_to_char(struct obj_data *object, struct char_data *ch);

    for(i = 0; i < 64; i++) {
        in_obj[ i ] = NULL;
    }

    SetStatus(STATUS_OTCBEFORELOOP, NULL);

    for(i=0; i<st->number; i++) {
        SetStatus(STATUS_OTCREALOBJECT, NULL);

        if(st->objects[i].item_number > 0 &&
            (iRealObjNumber = real_object(st->objects[i].item_number)) > -1) {
            SetStatus(STATUS_OTCREADOBJECT, NULL);
            if((obj = read_object(st->objects[i].item_number, VIRTUAL)) !=
                NULL) {
#if LIMITED_ITEMS
                /* Se l' oggetto costa al rent, e' considerato raro, e percio' viene
                 * gia' contato nella procedura CountLimitedItems. Questo dovrebbe
                 * risolvere il problema degli oggetti rari che non ripoppano come
                 * dovrebbero. Gli edit/instance sono gia' esclusi dal contatore.
                 */
                if(obj->item_number >= 0 &&
                    obj->obj_flags.cost >= LIM_ITEM_COST_MIN &&
                    !object_is_zone_limit_exempt(obj)) {
                    obj_index[ obj->item_number ].number--;
                }
#endif
                SetStatus(STATUS_OTCCOPYVALUE, NULL);

                obj->obj_flags.value[0] = st->objects[i].value[0];
                obj->obj_flags.value[1] = st->objects[i].value[1];
                obj->obj_flags.value[2] = st->objects[i].value[2];
                obj->obj_flags.value[3] = st->objects[i].value[3];
                obj->obj_flags.extra_flags  = st->objects[i].extra_flags;
                obj->obj_flags.extra_flags2 = 0;
                obj->obj_flags.weight       = st->objects[i].weight;
                obj->obj_flags.timer        = st->objects[i].timer;
                obj->obj_flags.bitvector    = st->objects[i].bitvector;

                SetStatus(STATUS_OTCFREESTRING, NULL);

                if(obj->name) {
                    free(obj->name);
                }
                if(obj->short_description) {
                    free(obj->short_description);
                }
                if(obj->description) {
                    free(obj->description);
                }

                SetStatus(STATUS_OTCALLOCSTRING, NULL);

                obj->name = (char*)malloc(strlen(st->objects[i].name)+1);
                obj->short_description = (char*)malloc(strlen(st->objects[i].sd)+1);
                obj->description = (char*)malloc(strlen(st->objects[i].desc)+1);

                SetStatus(STATUS_OTCCOPYSTRING, NULL);

                strcpy(obj->name, st->objects[i].name);
                strcpy(obj->short_description, st->objects[i].sd);
                strcpy(obj->description, st->objects[i].desc);

                hydrate_personal_owner_from_ed(obj, true);

                SetStatus(STATUS_OTCCOPYAFFECT, NULL);

                for(j=0; j<MAX_OBJ_AFFECT; j++) {
                    obj->affected[j] = st->objects[i].affected[j];
                }

                (void)achie_reward_remap_obj(obj);

                SetStatus(STATUS_OTCBAGTREE, NULL);

                /* item restoring */
                if(st->objects[i].depth > 60) {
                    mudlog(LOG_SYSERR, "weird! object have depth >60.");
                    st->objects[i].depth = 0;
                }
                if(st->objects[i].depth && st->objects[i].wearpos) {
                    mudlog(LOG_SYSERR,
                            "weird! object (%s) weared and in cointainer.",obj->name);
                    st->objects[i].depth = st->objects[i].wearpos=0;
                }
                if(st->objects[i].depth > tmp_cur_depth) {
                    if(st->objects[i].depth != tmp_cur_depth + 1) {
                        mudlog(LOG_SYSERR, "weird! object depth changed from %d to %d",
                                tmp_cur_depth, st->objects[i].depth);
                    }
                    if(last_obj == NULL) {
                        mudlog(LOG_SYSERR,
                                "weird! object depth > current depth but not last_obj in "
                                "old_obj_store_to_char (reception.c).");
                    }

                    in_obj[ tmp_cur_depth++ ] = last_obj;
                }
                else if(st->objects[i].depth<tmp_cur_depth) {
                    tmp_cur_depth--;
                }
                if(st->objects[ i ].wearpos) {
                    rent_equip_or_carry(ch, obj, st->objects[i].wearpos, worn_slots, false);
                }
                else if(tmp_cur_depth) {
                    if(in_obj[ tmp_cur_depth - 1 ]) {
                        rent_load_nested_obj(ch, obj, in_obj[tmp_cur_depth - 1], false);
                    }
                    else
                        mudlog(LOG_SYSERR,
                                "weird! in_obj[ tmp_cur_depth - 1 ] == NULL in "
                                "old_obj_store_to_char (reception.c).");
                }
                else {
                    obj_to_char(obj, ch);
                }
                last_obj = obj;
            }
        }
        SetStatus(STATUS_OTCENDLOOP, NULL);
    }
    SetStatus(STATUS_OTCAFTERLOOP, NULL);
}

// date  +%s --date='TZ="Europe/Rome" 00:00 today'
#define MUD_REBOOT_TIME 1516316400
void load_char_objs(struct char_data* ch, bool ghost) {
	if(ch != nullptr) {
		ch->specials.rent_stripped = false;
	}
	FILE* fl;
	bool found = FALSE;
	long timegold;
	struct obj_file_u st;
    struct old_obj_file_u old_st;
	char tbuf[200];
	/*
	 * load in aliases and poofs first
	 */

	snprintf(tbuf,199,"Reading %s.aux",GET_NAME(ch));
	SetStatus(tbuf);
	load_char_extra(ch);

	snprintf(tbuf,199,"Reading %s.aux done",GET_NAME(ch));
	SetStatus(tbuf);


	snprintf(tbuf, sizeof(tbuf)-1, "%s/%s",RENT_DIR, lower(ch->player.name));

	bool rent_from_db = false;
#if USE_MYSQL
	unsigned long long db_inventory_ids[MAX_OBJ_SAVE] {};
#endif
#if USE_MYSQL
	{
		const toonPtr pg =
			Sql::getOne<toon>(toonQuery::name == std::string(GET_NAME(ch)));
		if(pg && pg->id) {
			DB* db = Sql::getMysql();
			if(toon_is_migrated(db, *pg)) {
				if(load_rent_mysql(GET_NAME(ch), &st, db_inventory_ids)) {
					rent_from_db = true;
					mudlog(LOG_PLAYERS, "load_char_objs: rent from DB for %s (%d items)",
						   GET_NAME(ch), st.number);
				}
				else {
					/* PG migrato senza character_rent: inventario vuoto, non file legacy */
					st = obj_file_u {};
					std::snprintf(st.owner, sizeof(st.owner), "%s", GET_NAME(ch));
					st.last_update = static_cast<int>(time(nullptr));
					rent_from_db = true;
					mudlog(LOG_PLAYERS,
						   "load_char_objs: rent da DB (vuoto) per %s - niente fallback file",
						   GET_NAME(ch));
				}
			}
		}
	}
#endif

	if(!rent_from_db) {
		/* r+b is for Binary Reading/Writing */
		if(!(fl = fopen(tbuf, "r+b"))) {
			mudlog(LOG_PLAYERS, "Char has no equipment");
			return;
		}

		rewind(fl);

		if(IS_SET(ch->specials.act, PLR_NEW_EQ)) {
			if(!ReadObjs(fl, &st)) {
				mudlog(LOG_PLAYERS, "No objects found");
				snprintf(tbuf, 199, "File %s.aux chiuso", GET_NAME(ch));
				SetStatus(tbuf);
				fclose(fl);
				return;
			}
		}
		else {
			if(!ReadObjsOld(fl, &old_st)) {
				mudlog(LOG_PLAYERS, "No objects found");
				snprintf(tbuf, 199, "File %s.aux chiuso", GET_NAME(ch));
				SetStatus(tbuf);
				fclose(fl);
				return;
			}

			old_st_to_st(&old_st, &st);
		}
	}
	else {
		fl = nullptr;
	}

	if(str_cmp(st.owner, GET_NAME(ch)) != 0) {
		mudlog(LOG_ERROR,
			   "Bad item-file write. %s is losing his/her objects",GET_NAME(ch));
		if(fl) {
			fclose(fl);
		}
		return;
	}
	/* Nebbie was stopped for 2 years, here we make sure people are not naked.
	 * We fixed a mud epoch :)
	 */
	st.last_update=st.last_update > MUD_REBOOT_TIME?st.last_update:MUD_REBOOT_TIME;

	/*
	 * if the character has been out for 12 real hours, they are fully healed
	 * upon re-entry.  if they stay out for 24 full hours, all affects are
	 * removed, including bad ones.
	 */
	mudlog(LOG_CHECK, "  Last update %ld, time %ld.", st.last_update,
		   time(0));

	if(st.last_update + 12 * SECS_PER_REAL_HOUR < time(0)) {
		RestoreChar(ch);
	}

	if(st.last_update + 24 * SECS_PER_REAL_HOUR < time(0))
		//mudlog( LOG_CHECK, "aa");
	{
		RemAllAffects(ch);
	}

	if(ch->in_room == NOWHERE &&
			st.last_update + 1*SECS_PER_REAL_HOUR > time(0)) {
		/* you made it back from the crash in time, 1 hour grace period. */
		mudlog(LOG_PLAYERS, "%s reconnecting.", GET_NAME(ch));
		found = TRUE;
	}
	else {
		char buf[ 120 ];
		if(ch->in_room == NOWHERE) {
			mudlog(LOG_PLAYERS, "%s reconnecting after autorent", GET_NAME(ch));
		}

#if NEW_RENT
		timegold = long(0 * (double(time(0) - st.last_update) /
							 SECS_PER_REAL_DAY));
#else
		timegold = long(st.total_cost * (double(time(0) - st.last_update) /
										 SECS_PER_REAL_DAY));
#endif

		mudlog(LOG_PLAYERS, "Char ran up charges of %ld gold in rent", timegold);
		snprintf(buf,sizeof(buf)-1, "Il conto della pensione e' di %s monete.\n\r",
				 format_thousands(timegold).c_str());
		send_to_char(buf, ch);
		snprintf(buf, sizeof(buf)-1,"Il costo e' di %s monete al giorno.\n\r",
				 format_thousands(st.total_cost).c_str());   // Gaia 2001
		send_to_char(buf, ch); // Gaia 2001
		if(!ghost)	// nuovo Ghost
    {
      GET_GOLD(ch) -= timegold;
    }

#if BANK_RENT
        // rent con gold presi dalla banca: va testato, per ora lo tengo disattivo
        if(GET_GOLD(ch) < 0)
        {
            snprintf(buf, sizeof(buf)-1,"Dato che hai finito i soldi con te ho prelevato %s monete direttamente dal tuo conto in banca.\n\r",
					 format_thousands(-static_cast<long long>(GET_GOLD(ch))).c_str());
            send_to_char(buf, ch);

            GET_BANK(ch) += GET_GOLD(ch);

            if(GET_BANK(ch) < 0)
            {
                GET_GOLD(ch) = GET_BANK(ch);
                GET_BANK(ch) = 0;
            }
            else
            {
                GET_GOLD(ch) = 0;
            }
        }
#endif
		found = TRUE;
		/* inizia modifica Robin hood Gaia 2001*/
		constexpr int mega = 1000000;
		bool robin = false;
		if(GET_GOLD(ch) <= 3 * mega)
        {
			robin = (number(1, 1000) < 2);
		}
		else if(GET_GOLD(ch) <= 4 * mega)
        {
			robin = (number(1, 100) < 5);
		}
		else if(GET_GOLD(ch) <= 8 * mega)
        {
			robin = (number(1, 100) < 11);
		}
		else if(GET_GOLD(ch) <= 10 * mega)
        {
			robin = (number(1, 100) < 31);
		}
		else if(GET_GOLD(ch) <= 50 * mega)
        {
			robin = (number(1, 100) < 41);
		}
		else if(GET_GOLD(ch) <= 100 * mega)
        {
			robin = (number(1, 100) < 51);
		}
		else if(GET_GOLD(ch) <= 110 * mega)
        {
			robin = (number(1, 100) < 61);
		}
		else if(GET_GOLD(ch) <= 120 * mega)
        {
			robin = (number(1, 100) < 71);
		}
		else if(GET_GOLD(ch) <= 150 * mega)
        {
			robin = (number(1, 100) < 81);
		}
		else if(GET_GOLD(ch) <=  999 * mega)
        {
			robin = (number(1, 100) < 91);
		}
		else
        {
			robin = (number(1, 100) < 100);
		}
		if(robin)
        {
#if ROBIN_HOOD
            mudlog(LOG_PLAYERS, "Robin ruba a %s %d ", GET_NAME(ch),GET_GOLD(ch));
            GET_GOLD(ch)/=2;
            send_to_char("$c0009Mentre stavi riposando qualcuno si e' introdotto nella tua stanza ed ha rubato meta' dei tuoi soldi!!!\n\r$c0009Forse farti vedere con tutto quel denaro addosso non e' stata una buona idea...\n\r", ch);
#else
                send_to_char("$c0009$c0009Mentre stavi riposando qualcuno si e' introdotto nella tua stanza.\n\rForse farti vedere con tutto quel denaro addosso non e' stata una buona idea...\n\r\n\r$c0015Per fortuna non ha preso nessuna delle tue cose... almeno per questa volta...\n\r", ch);
#endif
		}
		/* termine modifica Robin hood */
		if(GET_GOLD(ch) < -5000) {
			mudlog(LOG_PLAYERS, "** %s badly ran out of money in rent **",
				   GET_NAME(ch));
			send_to_char("$c0011Hai finito i soldi. "
						 "La tua roba e' stata venduta!\n\r", ch);
			GET_GOLD(ch) = 0;
			found = FALSE;
		}

		if(GET_GOLD(ch) < 0) {
			mudlog(LOG_PLAYERS, "** %s ran out of money in rent **",
				   GET_NAME(ch));
			send_to_char("$c0011Occhio, amico... hai finito i soldi. "
						 "O ti dai da fare... o resti nudo!\n\r", ch);
			found = TRUE;
		}
	}

	if(fl) {
		fclose(fl);
	}

	if(found) {
		mudlog(LOG_CHECK, "Reading objects...");
		/* store_to_char ha gia' messo load_room in ch->in_room. Se restasse
		 * valorizzato, equip_char rifarebbe ego/align/barb e potrebbe
		 * scaricare pezzi in inventario: max HP sale dopo, current resta nudo
		 * (es. 392/688). L'eq era gia' indossata al rent: equippa senza quei
		 * check. Non toccare in_room prima: serve al calcolo del conto rent. */
		const long room_bak = ch->in_room;
		ch->in_room = NOWHERE;
		if(rent_from_db || IS_SET(ch->specials.act, PLR_NEW_EQ)) {
			mudlog(LOG_CHECK, "New Format Objects %s", GET_NAME(ch));
#if USE_MYSQL
			std::vector<inventory_mysql_row> parent_rows;
			if(rent_from_db &&
			   try_load_rent_mysql_by_parent(GET_NAME(ch), &st, db_inventory_ids, parent_rows)) {
				obj_store_to_char_by_parent(ch, parent_rows, db_inventory_ids);
			}
			else {
				obj_store_to_char(ch, &st, rent_from_db ? db_inventory_ids : nullptr);
			}
#else
			obj_store_to_char(ch, &st);
#endif
		}
		else {
			mudlog(LOG_CHECK, "Old Format Objects %s", GET_NAME(ch));
			old_obj_store_to_char(ch, &old_st);
			old_st_to_st(&old_st, &st);
		}
		ch->in_room = room_bak;
#if LIMITEEQALRIENTRO
		limited_items_carrying =CountLims(ch->carrying);
		if(limited_items_carrying && !IS_IMMORTALE(ch)) {
			send_to_char("$c0011Ci hai provato, ma ti avevo detto che non potevi portare con te oggetti\n\r rari oltre a quelli indossati... ora li hai persi!!!",ch);
			mudlog(LOG_PLAYERS,"Rimozione %d oggetti limited in inventario al rientro di %s.",
				   limited_items_carrying,GET_NAME(ch));
			for(tmp = ch->carrying; tmp; tmp = tmp_next_obj) {
				tmp_next_obj = tmp->next_content;
				if(tmp->obj_flags.cost >= LIM_ITEM_COST_MIN && limited_items_carrying) {
					obj_from_char(tmp);
					extract_obj(tmp); /* could just drop it in that room... */
					limited_items_carrying--;
				}
			}
		}
#endif
		edit_pool_migrate_char(ch);
		clan_symbol_enforce_single(ch);
	}
	else {
		mudlog(LOG_CHECK, "Zeroing objects...");
#if USE_MYSQL
		if(toon_is_migrated_by_name(GET_NAME(ch))) {
			if(!mark_inventory_deleted_mysql(GET_NAME(ch), "RENT_EXPIRED")) {
				mudlog(LOG_SYSERR,
					   "load_char_objs: mark_inventory_deleted_mysql(RENT_EXPIRED) failed for %s",
					   GET_NAME(ch));
			}
		}
#endif
		ZeroRent(GET_NAME(ch));
		edit_pool_migrate_char(ch);
		clan_symbol_enforce_single(ch);
	}

	/* Save char, to avoid strange data if crashing (PG migrati: solo al quit/rent).
	 * Ghost: pool/simbolo si applicano; il salvataggio lo fai tu con forcerent. */
	if(ghost) {
		mudlog(LOG_SAVE, "load_char_objs: skip post-load save for ghost %s",
			   GET_NAME(ch));
	}
#if USE_MYSQL
	else if(toon_is_migrated_by_name(GET_NAME(ch))) {
		mudlog(LOG_SAVE, "load_char_objs: skip post-load save for migrated %s",
			   GET_NAME(ch));
	}
#endif
	else {
		mudlog(LOG_CHECK, "Saving character...");
		save_char(ch, AUTO_RENT, 0);
	}
	AverageEqIndex(GetCharBonusIndex(ch));
	inventory_repair_notify_on_enter(ch);
}


int inventory_wear_flags_override(const struct obj_data* obj) {
	if(obj == nullptr || obj->db_instance_id != 0 || obj->item_number < 0 ||
	   obj->item_number >= top_of_objt) {
		return -1;
	}
	/* Cache per vnum: il prototipo si legge una volta sola (come weapon_proto_dice_sides). */
	static std::unordered_map<int, unsigned int> proto_wear_flags;
	const int vnum = obj_index[obj->item_number].iVNum;
	auto it = proto_wear_flags.find(vnum);
	if(it == proto_wear_flags.end()) {
		unsigned int proto_flags = 0;
		if(struct obj_data* proto = read_object(obj->item_number, REAL)) {
			proto_flags = proto->obj_flags.wear_flags;
			extract_obj(proto);
		}
		else {
			return -1; /* prototipo illeggibile: non si salva nulla, non si mette in cache */
		}
		it = proto_wear_flags.emplace(vnum, proto_flags).first;
	}
	const unsigned int cur = obj->obj_flags.wear_flags;
	return cur == it->second ? -1 : static_cast<int>(cur);
}

/* ************************************************************************
 * Routines used to save a characters equipment from disk                  *
 ************************************************************************* */

namespace {

std::vector<inventory_flat_item>* s_inventory_flat_collect = nullptr;
std::vector<int> s_inventory_parent_stack;

/**
 * Copia in array C a compile-time size: sempre NUL-terminated, tronca se serve.
 * string_view evita strlen su buffer non terminati e non accetta nullptr.
 */
template<std::size_t N>
void copy_fixed(char (&dest)[N], std::string_view src) noexcept {
	static_assert(N > 0, "copy_fixed: empty destination");
	const std::size_t n = std::min(src.size(), N - 1);
	if(n > 0) {
		std::copy_n(src.data(), n, dest);
	}
	dest[n] = '\0';
}

} // namespace

/* Puts object in store, at first item which has no -1 */
void put_obj_in_store(struct obj_data* obj, struct obj_file_u* st, struct char_data* ch) {
	int j;
	struct obj_file_elem* oe;

	if(st->number >= MAX_OBJ_SAVE) {
		mudlog(LOG_CHECK, "Trying to rent more than %d items. Ignored.",
			   st->number);
		return;
	}

	if(s_inventory_flat_collect != nullptr && obj != nullptr) {
		const int parent_list_index =
			s_inventory_parent_stack.empty() ? -1 : s_inventory_parent_stack.back();
		/* Verita' possesso = inventorio/rent del PG. object_instance si aggiorna
		 * solo dai path espliciti (osave/dust/derenta/broker/...). */
		s_inventory_flat_collect->push_back({obj, obj->db_inventory_id, obj->db_instance_id,
			st->number, parent_list_index,
			inventory_wear_flags_override(obj)});
	}

	oe = st->objects + st->number;

#if USE_MYSQL
	if(obj->db_instance_id != 0) {
		const int base = object_instance_resolve_base_vnum(obj);
		oe->item_number =
			base > 0 ? base
					 : (obj->item_number >= 0 ? obj_index[obj->item_number].iVNum : 0);
	}
	else
#endif
	{
		oe->item_number = obj->item_number >= 0 ?
						  obj_index[obj->item_number].iVNum : 0;
	}
	oe->value[0] = obj->obj_flags.value[0];
	oe->value[1] = obj->obj_flags.value[1];
	oe->value[2] = obj->obj_flags.value[2];
	oe->value[3] = obj->obj_flags.value[3];

	{
		const int vnum = obj_index[obj->item_number].iVNum;
		if(vnum >= LOW_EDITED_ITEMS && vnum <= HIGH_EDITED_ITEMS
		   && !pers_on(ch, obj)
		   && !IS_OBJ_STAT2(obj, ITEM2_PERSONAL)
		   && !is_castle_no_auto_personalize(vnum)) {
			SetPersonOnSave(ch, obj);
		}
	}

	oe->extra_flags = obj->obj_flags.extra_flags;
    oe->extra_flags2 = obj->obj_flags.extra_flags2;
	oe->weight  = obj->obj_flags.weight;
	oe->timer  = obj->obj_flags.timer;
	oe->bitvector  = obj->obj_flags.bitvector;

	if(obj->name) {
		copy_fixed(oe->name, obj_keywords_for_legacy_file(obj));
	}
	else {
		mudlog(LOG_SYSERR, "object %d has no name!",
			   (obj->item_number >= 0 ? obj_index[obj->item_number].iVNum : 0));
		oe->name[0] = '\0';
	}

	if(obj->short_description) {
		copy_fixed(oe->sd, obj->short_description);
	}
	else {
		mudlog(LOG_SYSERR, "object %d has no short description!",
			   (obj->item_number >= 0 ? obj_index[obj->item_number].iVNum : 0));
		oe->sd[0] = '\0';
	}
	if(obj->description) {
		copy_fixed(oe->desc, obj->description);
	}
	else {
		oe->desc[0] = '\0';
	}

	for(j = 0; j < MAX_OBJ_AFFECT; j++) {
		oe->affected[j] = obj->affected[j];
	}

	oe->depth = cur_depth;
	st->number++;
}

int contained_weight(struct obj_data* container) {
	struct obj_data* tmp;
	int   rval = 0;

	for(tmp = container->contains; tmp; tmp = tmp->next_content) {
		rval += GET_OBJ_WEIGHT(tmp);
	}
	return rval;
}

/* Destroy inventory after transferring it to "store inventory" */
#if 1
void obj_to_store(struct obj_data* obj, struct obj_file_u* st,
				  struct char_data* ch, int bDelete) {
	if(!obj) {
		return;
	}

	if(obj->obj_flags.timer < 0 && obj->obj_flags.timer != OBJ_NOTIMER) {
#if NODUPLICATES
#else
		if(ch != NULL) {
			snprintf(buf, sizeof(tbuf)-1,"You're told: '%s is just old junk, I'll throw it away for "
					"you.'\n\r", obj->short_description);
			send_to_char(buf, ch);
		}
#endif
	}
	else if(obj->obj_flags.cost_per_day < 0) {

#if NODUPLICATES
#else
		if(ch != NULL) {
			snprintf(buf, sizeof(tbuf)-1, "You're told: '%s is just old junk, I'll throw it away for "
					"you.'\n\r", obj->short_description);
			send_to_char(buf, ch);
		}
#endif
	}
	else if(obj->item_number != -1) {
		int weight = contained_weight(obj);

		GET_OBJ_WEIGHT(obj) -= weight;
		put_obj_in_store(obj, st, ch);
		GET_OBJ_WEIGHT(obj) += weight;

		const int obj_list_index = st->number - 1;
		if(obj->contains) {
			if(inventory_obj_is_container(obj)) {
				s_inventory_parent_stack.push_back(obj_list_index);
				cur_depth++;
				obj_to_store(obj->contains, st, ch, bDelete);
				cur_depth--;
				s_inventory_parent_stack.pop_back();
			}
			else {
				const int flat_vnum =
					obj->item_number >= 0 ? obj_index[obj->item_number].iVNum : -1;
				mudlog(LOG_SYSERR,
					   "obj_to_store: non-container '%s' (vnum %d) has contained items; saving them flat",
					   rent_obj_label(obj), flat_vnum);
				obj_to_store(obj->contains, st, ch, bDelete);
			}
		}
	}
	else if(obj->contains) {
		if(inventory_obj_is_container(obj)) {
			cur_depth++;
			obj_to_store(obj->contains, st, ch, bDelete);
			cur_depth--;
		}
		else {
			obj_to_store(obj->contains, st, ch, bDelete);
		}
	}
	obj_to_store(obj->next_content, st, ch, bDelete);

	/* and now we can destroy object */
	if(bDelete) {
		if(obj->in_obj) {
			obj_from_obj(obj);
		}
#if LIMITED_ITEMS
		/* Se lo oggetto e' raro, non ne deve essere decrementato il numero
		 * presente nel mondo. Questo dovrebbe risolvere il problema di alcuni
		 * oggetti rari che non ripoppano. Edit/instance: non riservano slot zona.
		 */
		if(obj->item_number >= 0 &&
				obj->obj_flags.cost >= LIM_ITEM_COST_MIN &&
				!object_is_zone_limit_exempt(obj)) {
			obj_index[ obj->item_number ].number++;
		}
#endif
		/* Rent, quit e forcerent estraggono di proposito: niente segnalazione. */
		ExtractObjQuietScope quiet_extract;
		extract_obj(obj);
	}
}
#else
void obj_to_store(struct obj_data* obj, struct obj_file_u* st,
				  struct char_data* ch, int bDelete) {
	static char buf[240];

	if(!obj) {
		return;
	}

	obj_to_store(obj->contains, st, ch, bDelete);
	obj_to_store(obj->next_content, st, ch, bDelete);

	if((obj->obj_flags.timer < 0) && (obj->obj_flags.timer != OBJ_NOTIMER)) {
#if NODUPLICATES
#else
		snprintf(buf, sizeof(tbuf)-1, "You're told: '%s is just old junk, I'll throw it away for you.'\n\r", obj->short_description);
		send_to_char(buf, ch);
#endif
	}
	else if(obj->obj_flags.cost_per_day < 0) {

#if NODUPLICATES
#else
		if(ch != NULL) {
			snprintf(buf,  sizeof(tbuf)-1,"You're told: '%s is just old junk, I'll throw it away for you.'\n\r", obj->short_description);
			send_to_char(buf, ch);
		}
#endif

		if(bDelete) {
			if(obj->in_obj) {
				obj_from_obj(obj);
			}
			extract_obj(obj);
		}
	}
	else if(obj->item_number == -1) {
		if(bDelete) {
			if(obj->in_obj) {
				obj_from_obj(obj);
			}
			extract_obj(obj);
		}
	}
	else {
		int weight = contained_weight(obj);
		GET_OBJ_WEIGHT(obj) -= weight;
		put_obj_in_store(obj, st, ch);
		GET_OBJ_WEIGHT(obj) += weight;
		if(bDelete) {
			if(obj->in_obj) {
				obj_from_obj(obj);
			}
			extract_obj(obj);
		}
	}
}


#endif



/* write the vital data of a player to the player file */
void fill_obj_file_u(struct char_data* ch, struct obj_cost* cost, struct obj_file_u* st,
					 int bDelete) {
	int i;

	st->number = 0;
#if BANK_RENT
	st->gold_left = GET_GOLD(ch) + GET_BANK(ch);
#else
	st->gold_left = GET_GOLD(ch);
#endif

	st->total_cost = cost->total_cost;
	st->last_update = time(0);
	st->minimum_stay = 0; /* XXX where does this belong? */

	cur_depth = 0;
	s_inventory_parent_stack.clear();

	for(i = 0; i < MAX_OBJ_SAVE; i++) {
		st->objects[i].wearpos = 0;
		st->objects[i].depth = 0;
	}

	for(i = 0; i < MAX_WEAR; i++) {
		if(ch->equipment[i]) {
			const int prima = st->number;
			if(prima < MAX_OBJ_SAVE) {
				st->objects[prima].wearpos = i + 1;
			}
			if(bDelete) {
				obj_to_store(unequip_char(ch, i), st, ch, bDelete);
			}
			else {
				obj_to_store(ch->equipment[i], st, ch, bDelete);
			}
			/* oggetto indossato non salvato: non lasciare wearpos al successivo */
			if(st->number == prima && prima < MAX_OBJ_SAVE) {
				st->objects[prima].wearpos = 0;
			}
		}
	}

	obj_to_store(ch->carrying, st, ch, bDelete);
	if(bDelete) {
		ch->carrying = 0;
	}
}

void collect_char_inventory_flat(struct char_data* ch, struct obj_cost* cost, struct obj_file_u* st,
								 std::vector<inventory_flat_item>* flat_out) {
	if(flat_out == nullptr) {
		fill_obj_file_u(ch, cost, st, 0);
		return;
	}
	flat_out->clear();
	s_inventory_flat_collect = flat_out;
	fill_obj_file_u(ch, cost, st, 0);
	s_inventory_flat_collect = nullptr;
}

void save_obj(struct char_data* ch, struct obj_cost* cost, int bDelete) {
	if(ch == nullptr) {
		return;
	}
	struct char_data* save_pc = save_char_resolve_pc(ch);
	if(ch->specials.rent_stripped || (save_pc != nullptr && save_pc->specials.rent_stripped)) {
		const char* who = (save_pc && GET_NAME(save_pc)) ? GET_NAME(save_pc) : (GET_NAME(ch) ? GET_NAME(ch) : "?");
		mudlog(LOG_SAVE, "save_obj: skip post-strip save for %s", who);
		return;
	}

	static struct obj_file_u st;
	std::vector<inventory_flat_item> rent_flat;
#if USE_MYSQL && INVENTORY_SAVE_INCREMENTAL
	const bool collect_rent_flat =
		save_pc != nullptr && toon_is_migrated_by_name(GET_NAME(save_pc));
	if(collect_rent_flat) {
		s_inventory_flat_collect = &rent_flat;
	}
#else
	const bool collect_rent_flat = false;
#endif

	mudlog(LOG_PLAYERS, "save_obj: %s", GET_NAME(ch));

#if USE_MYSQL && INVENTORY_SAVE_INCREMENTAL
	/* Rent/forcerent (bDelete): save to DB before extract_obj frees items; flat keeps
	 * db_inventory_id snapshot only - never dereference item.obj after strip. */
	if(collect_rent_flat && bDelete) {
		s_inventory_flat_collect = &rent_flat;
		fill_obj_file_u(ch, cost, &st, 0);
		s_inventory_flat_collect = nullptr;

		mudlog(LOG_PLAYERS, "Saving %d objects of %s:%d",
			   st.number, GET_NAME(ch), GET_GOLD(ch));

		update_file(ch, &st, &rent_flat);

		mudlog(LOG_PLAYERS, "Saved  %d objects of %s:%d",
			   st.number, GET_NAME(ch), GET_GOLD(ch));

		fill_obj_file_u(ch, cost, &st, 1);
		ch->specials.rent_stripped = true;
		if(save_pc != nullptr) {
			save_pc->specials.rent_stripped = true;
		}
		clear_inventory_save_pending(ch);
		if(save_pc != nullptr && save_pc != ch) {
			clear_inventory_save_pending(save_pc);
		}
		return;
	}
#endif

	fill_obj_file_u(ch, cost, &st, bDelete);

#if USE_MYSQL && INVENTORY_SAVE_INCREMENTAL
	s_inventory_flat_collect = nullptr;
#endif

	mudlog(LOG_PLAYERS, "Saving %d objects of %s:%d",
		   st.number, GET_NAME(ch), GET_GOLD(ch));

	update_file(ch, &st, collect_rent_flat ? &rent_flat : nullptr);
	mudlog(LOG_PLAYERS, "Saved  %d objects of %s:%d",
		   st.number, GET_NAME(ch), GET_GOLD(ch));
	if(bDelete) {
		ch->specials.rent_stripped = true;
		if(save_pc != nullptr) {
			save_pc->specials.rent_stripped = true;
		}
		clear_inventory_save_pending(ch);
		if(save_pc != nullptr && save_pc != ch) {
			clear_inventory_save_pending(save_pc);
		}
	}
}



/* ************************************************************************
* Boot: archivia file legacy PG migrati (rent / .aux / .dat)              *
************************************************************************* */

#if USE_MYSQL
namespace {

bool legacy_ensure_dir(const char* path) {
	struct stat st {};
	if(stat(path, &st) == 0) {
		return S_ISDIR(st.st_mode);
	}
	return mkdir(path, 0755) == 0 || errno == EEXIST;
}

bool legacy_archive_file(const char* src, const char* dest_dir) {
	if(src == nullptr || *src == '\0' || dest_dir == nullptr) {
		return false;
	}
	struct stat st {};
	if(stat(src, &st) != 0) {
		return false;
	}
	if(!legacy_ensure_dir(dest_dir)) {
		mudlog(LOG_SYSERR, "cleanup_migrated_legacy: cannot mkdir %s (%s)", dest_dir,
			   std::strerror(errno));
		return false;
	}
	const char* base = std::strrchr(src, '/');
	base = (base != nullptr) ? base + 1 : src;
	char dest[512];
	std::snprintf(dest, sizeof(dest), "%s/%s", dest_dir, base);
	if(stat(dest, &st) == 0) {
		std::snprintf(dest, sizeof(dest), "%s/%s.%ld", dest_dir, base,
					  static_cast<long>(time(nullptr)));
	}
	if(std::rename(src, dest) != 0) {
		mudlog(LOG_SYSERR, "cleanup_migrated_legacy: rename %s -> %s: %s", src, dest,
			   std::strerror(errno));
		return false;
	}
	mudlog(LOG_SAVE, "cleanup_migrated_legacy: archived %s -> %s", src, dest);
	return true;
}

bool legacy_mysql_select(DB* db, const std::string& sql, MYSQL_RES*& out_res) {
	out_res = nullptr;
	if(db == nullptr) {
		return false;
	}
	for(int attempt = 0; attempt < 2; ++attempt) {
		try {
			odb::connection_ptr cp(db->connection());
			auto& mc = static_cast<odb::mysql::connection&>(*cp);
			MYSQL* h = mc.handle();
			if(mysql_query(h, sql.c_str()) != 0) {
				mudlog(LOG_SYSERR, "cleanup_migrated_legacy: %s", mysql_error(h));
				return false;
			}
			out_res = mysql_store_result(h);
			return out_res != nullptr;
		}
		catch(const odb::exception& e) {
			const char* phase = (attempt == 0) ? " (will retry)" : " (giving up)";
			mudlog(LOG_SYSERR, "legacy_mysql_select: odb%s: %s", phase, e.what());
			if(attempt != 0) {
				return false;
			}
		}
	}
	return false;
}

std::unordered_set<std::string> g_boot_migrated_names;
bool g_boot_migrated_names_ready = false;

/** Una query al boot: LOWER(name) migrati con character_core + character_stats. */
bool boot_load_migrated_names(DB* db) {
	if(g_boot_migrated_names_ready) {
		return true;
	}
	g_boot_migrated_names_ready = true;
	g_boot_migrated_names.clear();
	if(db == nullptr) {
		return false;
	}

	const std::string sql =
		"SELECT LOWER(t.name) FROM toon t "
		"INNER JOIN character_core cc ON cc.toon_id = t.id "
		"INNER JOIN character_stats cs ON cs.toon_id = t.id "
		"WHERE t.migrated_at IS NOT NULL";

	MYSQL_RES* res = nullptr;
	if(!legacy_mysql_select(db, sql, res) || res == nullptr) {
		mudlog(LOG_CHECK, "boot_load_migrated_names: query failed or empty");
		return false;
	}

	MYSQL_ROW row;
	while((row = mysql_fetch_row(res)) != nullptr) {
		if(row[0] != nullptr && row[0][0] != '\0') {
			g_boot_migrated_names.insert(row[0]);
		}
	}
	mysql_free_result(res);

	mudlog(LOG_CHECK, "boot_load_migrated_names: %zu migrated PG cached",
		   g_boot_migrated_names.size());
	return true;
}

bool boot_is_migrated_name(const char* name) {
	if(name == nullptr || name[0] == '\0') {
		return false;
	}
	boot_load_migrated_names(Sql::getMysql());
	return g_boot_migrated_names.count(lower(name)) > 0;
}

} /* anonymous */

void legacy_archive_migrated_player(const char* name) {
	if(name == nullptr || *name == '\0') {
		return;
	}
	char dat[300];
	char rent[300];
	char aux[300];
	char players_archive[300];
	char rent_archive[300];
	std::snprintf(dat, sizeof(dat), "%s/%s.dat", PLAYERS_DIR, lower(name));
	std::snprintf(rent, sizeof(rent), "%s/%s", RENT_DIR, lower(name));
	std::snprintf(aux, sizeof(aux), "%s/%s.aux", RENT_DIR, lower(name));
	std::snprintf(players_archive, sizeof(players_archive), "%s/players", DELETED_DIR);
	std::snprintf(rent_archive, sizeof(rent_archive), "%s/rent", DELETED_DIR);
	legacy_ensure_dir(DELETED_DIR);
	legacy_archive_file(dat, players_archive);
	legacy_archive_file(rent, rent_archive);
	legacy_archive_file(aux, rent_archive);
}

void cleanup_migrated_legacy_files() {
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		mudlog(LOG_SYSERR, "cleanup_migrated_legacy: no database connection");
		return;
	}

	if(!boot_load_migrated_names(db)) {
		return;
	}

	int archived_players = 0;
	for(const std::string& name : g_boot_migrated_names) {
		legacy_archive_migrated_player(name.c_str());
		archived_players++;
	}

	mudlog(LOG_CHECK, "cleanup_migrated_legacy: processed %d migrated PG", archived_players);
}

/**
 * Prova lazy migrate di un PG da .dat gia' caricato.
 * @return true se migrato (o gia' migrato): il caller puo' saltare il path rent file.
 */
static bool try_lazy_migrate_from_dat(const char_file_u& ch_st, const char* ent_name,
									  const char* log_tag) {
	if(boot_is_migrated_name(ch_st.name)) {
		return true;
	}

	std::string file_base = lower(ch_st.name);
	if(file_base.empty() && ent_name != nullptr) {
		file_base = ent_name;
		const auto dot = file_base.rfind(".dat");
		if(dot != std::string::npos && dot + 4 == file_base.size()) {
			file_base.resize(dot);
		}
		for(char& c : file_base) {
			if(c >= 'A' && c <= 'Z') {
				c = static_cast<char>(c + ('a' - 'A'));
			}
		}
	}

	try {
		toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(ch_st.name));
		if((!pg || !pg->id) && !file_base.empty()) {
			pg = Sql::getOne<toon>(toonQuery::name == file_base);
		}
		if(!pg || !pg->id) {
			return false;
		}
		DB* db = Sql::getMysql();
		if(!toon_needs_migration(db, *pg)) {
			return false;
		}
		LegacyImportReport rep {};
		if(legacy_import_character_mysql(file_base.c_str(), rep)) {
			mudlog(LOG_CONNECT, "%s: lazy migration OK for %s (%s)", log_tag,
				   file_base.c_str(), rep.message.c_str());
			legacy_archive_migrated_player(ch_st.name);
			g_boot_migrated_names.insert(lower(ch_st.name));
			return true;
		}
		mudlog(LOG_SYSERR, "%s: lazy migration FAILED for %s (%s)", log_tag,
			   file_base.c_str(), rep.message.c_str());
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "%s: migration check %s: %s", log_tag, ch_st.name,
			   e.what());
	}
	return false;
}

void boot_migrate_pending_characters() {
	DIR* dir = opendir(PLAYERS_DIR);
	if(dir == nullptr) {
		mudlog(LOG_SYSERR, "boot_migrate_pending: cannot open %s", PLAYERS_DIR);
		return;
	}

	int scanned = 0;
	int imported = 0;
	int already = 0;
	struct dirent* ent;
	while((ent = readdir(dir)) != nullptr) {
		if(ent->d_name[0] == '.' || !strstr(ent->d_name, ".dat")) {
			continue;
		}
		char playerPath[300];
		snprintf(playerPath, sizeof(playerPath) - 1, "%s/%s", PLAYERS_DIR, ent->d_name);

		char_file_u ch_st {};
		if(!legacy_load_char_file_path(playerPath, ch_st)) {
			mudlog(LOG_ERROR, "boot_migrate_pending: Error reading file %s.",
				   playerPath);
			continue;
		}
		++scanned;

		if(boot_is_migrated_name(ch_st.name)) {
			++already;
			continue;
		}
		if(try_lazy_migrate_from_dat(ch_st, ent->d_name, "boot_migrate_pending")) {
			++imported;
		}
	}
	closedir(dir);

	mudlog(LOG_CHECK,
		   "boot_migrate_pending: scanned %d .dat, imported %d, already migrated %d",
		   scanned, imported, already);
}

#else /* !USE_MYSQL */

void cleanup_migrated_legacy_files() {}

void legacy_archive_migrated_player(const char* name) {
	(void)name;
}

void boot_migrate_pending_characters() {}

#endif /* USE_MYSQL */

/* ************************************************************************
* Routines used to update object file, upon boot time                     *
************************************************************************* */

void update_obj_file() {
    struct obj_file_u st;
    struct old_obj_file_u old_st;
    struct char_file_u ch_st;
    long days_passed;
    bool ok = FALSE;

    FILE* pObjFile;
    DIR* dir;

    if((dir = opendir(PLAYERS_DIR)) != NULL)
    {
        struct dirent* ent;
        while((ent = readdir(dir)) != NULL)
        {
            FILE* pCharFile;
            char playerPath[300];
            char rentPath[300];

            if(*ent->d_name == '.')
            {
                continue;
            }
            if(!strstr(ent->d_name,".dat"))
            {
                continue;
            }

            snprintf(playerPath, sizeof(playerPath)-1, "%s/%s", PLAYERS_DIR, ent->d_name);

            ok = FALSE;
            ch_st = {};
            /* Accetta .dat corti (pre-edit_pool, 3040) e pieni (3068). */
            if(!legacy_load_char_file_path(playerPath, ch_st)) {
                mudlog(LOG_ERROR, "Error reading file %s.", playerPath);
                continue;
            }

#if USE_MYSQL
            /* Gia' migrato o lazy migrate ora: salta path rent legacy. */
            if(try_lazy_migrate_from_dat(ch_st, ent->d_name, "update_obj_file")) {
                continue;
            }
#endif

            if((pCharFile = fopen(playerPath, "r+")) != NULL)
            {
                    snprintf(rentPath, sizeof(rentPath)-1, "%s/%s", RENT_DIR, lower(ch_st.name));
                    // r+b is for Binary Reading/Writing
                    if((pObjFile = fopen(rentPath, "r+b")) != NULL)
                    {
                        if(!IS_SET(ch_st.act,PLR_NEW_EQ))
                        {
                            if(!ReadObjsOld(pObjFile, &old_st))
                            {
                                ok = FALSE;
                            }
                            else
                            {
                                ok = TRUE;
                            }
                            old_st_to_st(&old_st, &st);
                        }
                        else
                        {
                            if(!ReadObjs(pObjFile, &st))
                            {
                                ok = FALSE;
                            }
                            else
                            {
                                ok = TRUE;
                            }
                        }

                        if(ok)
                        {
                            if(str_cmp(st.owner, ch_st.name) == 0)
                            {
                                mudlog(LOG_SAVE, " Processing %s.", st.owner);
                                days_passed = ((time(0) - st.last_update) / SECS_PER_REAL_DAY);

                                if(ch_st.load_room == AUTO_RENT)
                                {
                                    // this person was autorented
                                    ch_st.load_room = NOWHERE;
                                    st.last_update = time(0)+3600;  // one hour grace period

                                    mudlog(LOG_SAVE, "   Deautorenting %s", st.owner);

#if LIMITED_ITEMS
                                    CountLimitedItems(&st);
#endif
                                    rewind(pCharFile);
                                    fwrite(&ch_st, sizeof(ch_st), 1, pCharFile);

                                    rewind(pObjFile);
                                    if(!IS_SET(ch_st.act,PLR_NEW_EQ))
                                    {
                                        WriteObjsOld(pObjFile, &old_st);
                                    }
                                    else
                                    {
                                        WriteObjs(pObjFile, &st);
                                    }

                                }
                                else
                                { // if( ch_st.load_room == AUTO_RENT )
                                    if(days_passed > 0)
                                    {
#if NEW_RENT
                                        // RENTAL COST ADJUSTMENT
                                        st.total_cost = 0;
#endif
                                        if((st.total_cost * days_passed) > st.gold_left)
                                        {
                                            mudlog(LOG_PLAYERS, "Dumping %s from object file.", ch_st.name);
                                            mudlog(LOG_PLAYERS,"  Total cost: %d Days %ld Gold left %d", st.total_cost, days_passed, st.gold_left);
                                            ch_st.points.gold = 0;
#if BANK_RENT
                                            ch_st.points.bankgold = 0;  // metto anche i gold della banca a 0
#endif
                                            ch_st.load_room = NOWHERE;

                                            rewind(pCharFile);
                                            fwrite(&ch_st, sizeof(ch_st), 1, pCharFile);

                                            ZeroRent(ch_st.name);

                                        }
                                        else
                                        {
                                            mudlog(LOG_SAVE, "   Updating %s", st.owner);
#if 0
                                            st.gold_left -= st.total_cost * days_passed;
                                            st.last_update = time(0) - secs_lost;
#endif
                                            rewind(pObjFile);
                                            if(!IS_SET(ch_st.act,PLR_NEW_EQ))
                                            {
                                                WriteObjsOld(pObjFile, &old_st);
                                            }
                                            else
                                            {
                                                WriteObjs(pObjFile, &st);
                                            }
#if LIMITED_ITEMS
                                            CountLimitedItems(&st);
#endif
                                        }
                                    }
                                    else
                                    {

#if LIMITED_ITEMS
                                        CountLimitedItems(&st);
#endif
                                        mudlog(LOG_CHECK, "   same day update on %s", st.owner);

                                        rewind(pObjFile);
                                        if(!IS_SET(ch_st.act,PLR_NEW_EQ))
                                        {
                                            WriteObjsOld(pObjFile, &old_st);
                                        }
                                        else
                                        {
                                            WriteObjs(pObjFile, &st);
                                        }
                                    }
                                } // if( ch_st.load_room == AUTO_RENT ) else
                            }
                            else
                            {
                                mudlog(LOG_SYSERR, "Wrong person written into object file! (%s/%s)", st.owner, ch_st.name);
                                assert(0);
                            }
                        }
                        else
                        {
                            long rent_size = 0;
                            if(fseek(pObjFile, 0, SEEK_END) == 0) {
                                rent_size = ftell(pObjFile);
                            }
                            if(rent_size != 0) {
                                mudlog(LOG_SYSERR, "Unreadable rent file for %s", ch_st.name);
                            }
                        }
                        fclose(pObjFile);
                    } // rent file opened
                fclose(pCharFile);
            }
            else
            {
                mudlog(LOG_ERROR, "Error opening file %s.", playerPath);
            }
        } // Fine dei giocatori
        closedir(dir);
    }
    else
    {
        mudlog(LOG_ERROR, "Cannot open dir %s.", PLAYERS_DIR);
    }
}

void old_st_to_st(struct old_obj_file_u* old_st, struct obj_file_u* st)
{
    int i, j, iRealObjNumber;

    strcpy(st->owner, old_st->owner);
    st->gold_left       = old_st->gold_left;
    st->total_cost      = old_st->total_cost;
    st->last_update     = old_st->last_update;
    st->minimum_stay    = old_st->minimum_stay;
    st->number          = old_st->number;

    for(i = 0; i < old_st->number; i++)
    {
        if(old_st->objects[i].item_number > 0 &&
           (iRealObjNumber = real_object(old_st->objects[i].item_number)) > -1)
        {
            st->objects[i].item_number   = old_st->objects[i].item_number;
            st->objects[i].value[0]      = old_st->objects[i].value[0];
            st->objects[i].value[1]      = old_st->objects[i].value[1];
            st->objects[i].value[2]      = old_st->objects[i].value[2];
            st->objects[i].value[3]      = old_st->objects[i].value[3];
            st->objects[i].value[4]      = old_st->objects[i].value[4];
            st->objects[i].extra_flags   = old_st->objects[i].extra_flags;
            st->objects[i].extra_flags2  = 0;
            st->objects[i].weight        = old_st->objects[i].weight;
            st->objects[i].timer         = old_st->objects[i].timer;
            st->objects[i].bitvector     = old_st->objects[i].bitvector;

            strcpy(st->objects[i].name, old_st->objects[ i ].name);
            strcpy(st->objects[i].sd, old_st->objects[ i ].sd);
            strcpy(st->objects[i].desc, old_st->objects[ i ].desc);

            st->objects[i].wearpos       = old_st->objects[i].wearpos;
            st->objects[i].depth         = old_st->objects[i].depth;

            for(j=0; j<MAX_OBJ_AFFECT; j++)
            {
                st->objects[i].affected[j] = old_st->objects[i].affected[j];
            }
        }
    }
}

namespace {

/* Intero decimale da una stringa (colonna MySQL): nullptr, vuota, non
 * numerica o fuori intervallo = 0. */
[[nodiscard, maybe_unused]] int parse_int_or_zero(const char* s) {
	if(s == nullptr) {
		return 0;
	}
	const std::string_view v(s);
	int n = 0;
	const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), n);
	if(ec != std::errc() || ptr != v.data() + v.size()) {
		return 0;
	}
	return n;
}

/* Accoda a rarelist " " + "  %5d nome proprietario<suffisso>\n\r" (stesso
 * formato di prima, ma senza limite di lunghezza). nullptr -> "?". */
void rarelist_add(int vnum, const char* nome, const char* proprietario,
				  std::string_view suffisso) {
	const std::string num = std::to_string(vnum);
	rarelist += "   "; /* spazio iniziale + i due spazi del formato */
	if(num.size() < 5) {
		rarelist.append(5 - num.size(), ' ');
	}
	rarelist += num;
	rarelist += ' ';
	rarelist += (nome != nullptr) ? nome : "?";
	rarelist += ' ';
	rarelist += (proprietario != nullptr) ? proprietario : "?";
	rarelist += suffisso;
	rarelist += "\n\r";
}

} // namespace

void CountLimitedItems(struct obj_file_u* st) {
	int i;
	struct obj_data* obj;

	if(!st->owner[0]) {
		return;    /* don't count empty rent units */
	}

	for(i = 0; i < st->number; i++) {
		if(st->objects[ i ].item_number > 0) {
			/* eek.. read in the object, and then extract it.
			 (all this just to find rent cost.)  *sigh* */
			if((obj = object_instance_load_stored(st->objects[ i ].item_number, 0))) {
				/* if the cost is >= LIM_ITEM_COST_MIN, then mark before extractin.
				 * Edit/object_instance: non contano sul prototipo di zona. */
				if(obj->item_number >= 0 &&
						obj->obj_flags.cost >= LIM_ITEM_COST_MIN &&
						!object_is_zone_limit_exempt(obj)) {
					obj_index[ obj->item_number ].number++;

					/*Acidus 2004-show rare*/
					rarelist_add((obj->item_number >= 0 ? obj_index[obj->item_number].iVNum : 0),
								 obj->name, st->owner, std::string_view());

				}
				if(IsQuestItem(obj))
				{

				}
				extract_obj(obj);
			}
		}
	}
}

#if USE_MYSQL
void CountLimitedItemsMysql() {
#if !LIMITED_ITEMS
	return;
#else
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		mudlog(LOG_CHECK, "CountLimitedItemsMysql: no database connection");
		return;
	}

	/* Per-riga: con instance_id la rarita' e' object_instance.cost (non il prototipo base).
	 * Senza instance_id resta il cost del vnum in character_inventory.item_number. */
	auto run_query = [&](bool with_soft_delete) -> MYSQL_RES* {
		std::ostringstream sql;
		sql << "SELECT ci.item_number, ci.instance_id, LOWER(t.name), "
			   "oi.base_vnum, oi.cost, oi.obj_name "
			   "FROM character_inventory ci "
			   "INNER JOIN toon t ON t.id = ci.toon_id "
			   "LEFT JOIN object_instance oi ON oi.id = ci.instance_id "
			   "AND (oi.deleted = 0 OR oi.deleted IS NULL) "
			   "WHERE t.migrated_at IS NOT NULL ";
		if(with_soft_delete) {
			sql << "AND (ci.deleted = 0 OR ci.deleted IS NULL) ";
		}
		MYSQL_RES* res = nullptr;
		if(!legacy_mysql_select(db, sql.str(), res) || res == nullptr) {
			return nullptr;
		}
		return res;
	};

	MYSQL_RES* res = run_query(true);
	if(res == nullptr) {
		mudlog(LOG_CHECK,
			   "CountLimitedItemsMysql: soft-delete filter failed, retry without");
		res = run_query(false);
	}
	if(res == nullptr) {
		mudlog(LOG_SYSERR, "CountLimitedItemsMysql: query failed");
		return;
	}

	std::unordered_map<int, bool> proto_is_rare;
	std::unordered_map<int, std::string> proto_name;
	auto ensure_proto = [&](int vnum) -> bool {
		const auto it = proto_is_rare.find(vnum);
		if(it != proto_is_rare.end()) {
			return it->second;
		}
		struct obj_data* obj = read_object(vnum, VIRTUAL);
		if(obj == nullptr) {
			proto_is_rare[vnum] = false;
			return false;
		}
		const bool rare = (obj->item_number >= 0 &&
						   obj->obj_flags.cost >= LIM_ITEM_COST_MIN);
		proto_is_rare[vnum] = rare;
		proto_name[vnum] = obj->name != nullptr ? obj->name : "?";
		extract_obj(obj);
		return rare;
	};

	long long inventory_rows = 0;
	long long rare_added = 0;
	long long skipped_instance = 0;
	MYSQL_ROW row;
	while((row = mysql_fetch_row(res)) != nullptr) {
		const int item_vnum = parse_int_or_zero(row[0]);
		const unsigned long long instance_id =
			(row[1] != nullptr) ? strtoull(row[1], nullptr, 10) : 0ULL;
		const char* owner = (row[2] != nullptr && row[2][0] != '\0') ? row[2] : "?";
		++inventory_rows;

		if(instance_id != 0) {
			/* object_instance (edit/loot unico): non riserva slot sul prototipo. */
			++skipped_instance;
			continue;
		}
		if(item_vnum <= 0) {
			continue;
		}
		if(item_vnum >= LOW_EDITED_ITEMS && item_vnum <= HIGH_EDITED_ITEMS) {
			/* Legacy 34k gia' migrato → instance: skip. */
			struct obj_data* resolved =
				object_instance_load_stored(item_vnum, 0);
			if(resolved && resolved->db_instance_id != 0) {
				extract_obj(resolved);
				++skipped_instance;
				continue;
			}
			if(resolved) {
				extract_obj(resolved);
			}
		}
		if(!ensure_proto(item_vnum)) {
			continue;
		}
		const int rnum = real_object(item_vnum);
		if(rnum < 0) {
			continue;
		}
		obj_index[rnum].number++;
		++rare_added;

		const char* label =
			proto_name.count(item_vnum) ? proto_name[item_vnum].c_str() : "?";
		rarelist_add(item_vnum, label, owner, " [mysql]");
	}
	mysql_free_result(res);

	/* Cassette di sicurezza (personali, account, clan): vault_item (vnum +
	 * quantita'). Al deposito obj_to_store lascia il raro contato, al prelievo
	 * il vault lo scala di nuovo: al boot vanno quindi contati anche questi. */
	long long vault_rows = 0;
	long long vault_rare_added = 0;
	{
		MYSQL_RES* vres = nullptr;
		const std::string vsql =
			"SELECT vi.item_number, vi.quantity, "
			"CONCAT(ELT(v.scope + 1, 'pers', 'acct', 'clan'), ':', v.owner_id) "
			"FROM vault_item vi "
			"INNER JOIN vault v ON v.id = vi.vault_id "
			"WHERE vi.quantity > 0";
		if(!legacy_mysql_select(db, vsql, vres) || vres == nullptr) {
			mudlog(LOG_SYSERR, "CountLimitedItemsMysql: vault query failed");
		}
		else {
			while((row = mysql_fetch_row(vres)) != nullptr) {
				const int item_vnum = parse_int_or_zero(row[0]);
				const int quantity = parse_int_or_zero(row[1]);
				const char* owner =
					(row[2] != nullptr && row[2][0] != '\0') ? row[2] : "?";
				++vault_rows;
				if(item_vnum <= 0 || quantity <= 0) {
					continue;
				}
				if(!ensure_proto(item_vnum)) {
					continue;
				}
				const int rnum = real_object(item_vnum);
				if(rnum < 0) {
					continue;
				}
				obj_index[rnum].number += quantity;
				vault_rare_added += quantity;

				const char* label =
					proto_name.count(item_vnum) ? proto_name[item_vnum].c_str() : "?";
				const std::string vault_tag = " [vault x" + std::to_string(quantity) + "]";
				rarelist_add(item_vnum, label, owner, vault_tag);
			}
			mysql_free_result(vres);
		}
	}

	mudlog(LOG_CHECK,
		   "CountLimitedItemsMysql: %lld inventory rows scanned, +%lld rare "
		   "(skip %lld object_instance); vault %lld rows, +%lld rare",
		   inventory_rows, rare_added, skipped_instance, vault_rows,
		   vault_rare_added);
#endif /* LIMITED_ITEMS */
}

void mysql_inventory_counts_for_vnums(const std::vector<int>& vnums,
									 std::unordered_map<int, int>& out) {
	out.clear();
	if(vnums.empty()) {
		return;
	}
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return;
	}

	std::ostringstream in_list;
	bool first = true;
	for(int vnum : vnums) {
		if(vnum <= 0) {
			continue;
		}
		if(!first) {
			in_list << ',';
		}
		first = false;
		in_list << vnum;
	}
	if(first) {
		return;
	}

	auto run_query = [&](bool with_soft_delete) -> MYSQL_RES* {
		std::ostringstream sql;
		sql << "SELECT item_number, COUNT(*) FROM character_inventory "
			   "WHERE item_number IN ("
			<< in_list.str() << ") ";
		if(with_soft_delete) {
			sql << "AND (deleted = 0 OR deleted IS NULL) ";
		}
		sql << "GROUP BY item_number";
		MYSQL_RES* res = nullptr;
		if(!legacy_mysql_select(db, sql.str(), res) || res == nullptr) {
			return nullptr;
		}
		return res;
	};

	MYSQL_RES* res = run_query(true);
	if(res == nullptr) {
		res = run_query(false);
	}
	if(res == nullptr) {
		return;
	}

	MYSQL_ROW row;
	while((row = mysql_fetch_row(res)) != nullptr) {
		if(row[0] == nullptr || row[1] == nullptr) {
			continue;
		}
		const int vnum = std::atoi(row[0]);
		const int qty = std::atoi(row[1]);
		if(vnum > 0 && qty > 0) {
			out[vnum] = qty;
		}
	}
	mysql_free_result(res);
}

void mysql_inventory_owners_for_vnum(int vnum,
									std::vector<std::pair<std::string, int>>& out) {
	out.clear();
	if(vnum <= 0) {
		return;
	}
	DB* db = Sql::getMysql();
	if(db == nullptr) {
		return;
	}

	auto run_query = [&](bool with_soft_delete) -> MYSQL_RES* {
		std::ostringstream sql;
		sql << "SELECT LOWER(t.name), COUNT(*) "
			   "FROM character_inventory ci "
			   "INNER JOIN toon t ON t.id = ci.toon_id "
			   "WHERE t.migrated_at IS NOT NULL "
			   "AND ci.item_number = "
			<< vnum << " ";
		if(with_soft_delete) {
			sql << "AND (ci.deleted = 0 OR ci.deleted IS NULL) ";
		}
		sql << "GROUP BY LOWER(t.name) "
			   "ORDER BY LOWER(t.name)";
		MYSQL_RES* res = nullptr;
		if(!legacy_mysql_select(db, sql.str(), res) || res == nullptr) {
			return nullptr;
		}
		return res;
	};

	MYSQL_RES* res = run_query(true);
	if(res == nullptr) {
		res = run_query(false);
	}
	if(res == nullptr) {
		return;
	}

	MYSQL_ROW row;
	while((row = mysql_fetch_row(res)) != nullptr) {
		if(row[0] == nullptr || row[0][0] == '\0' || row[1] == nullptr) {
			continue;
		}
		const int qty = std::atoi(row[1]);
		if(qty > 0) {
			out.emplace_back(row[0], qty);
		}
	}
	mysql_free_result(res);
}
#endif /* USE_MYSQL */

void PrintLimitedItems() {
	int i;
	mudlog(LOG_CHECK, "Rare item rented:");
	mudlog(LOG_CHECK, "  VNUM  Amount  Name");
	for(i = 0; i < top_of_objt; i++) {
		if(obj_index[ i ].number > 0) {
/* sposto il tutto sul load zone del db.cpp
#if NICE_LIMITED
			obj_index[i].number/=2;
#endif */

			mudlog(LOG_SAVE, "  %5d [%5d] %s", obj_index[ i ].iVNum,
				   obj_index[i].number,
				   obj_index[i].name);
		}
	}
}


/* ************************************************************************
* Routine Receptionist                                                    *
************************************************************************* */

/* Salva hit/mana/move CON eq, prima che save_obj li strippi.
 * Non fare early-return su toon_is_migrated: quel check e' risultato flaky
 * (ODB migrated_at transient) e saltava il save lasciando solo il body nudo
 * in extract. */
void reception_save_migrated_body_before_extract(struct char_data* ch, int save_room) {
	/* start_room va impostata PRIMA del save: reception_finish_rent non
	 * risalva il body (skip_body_save), altrimenti non arriverebbe mai nel DB. */
	if(ch->specials.start_room != 2) { /* hell */
		ch->specials.start_room = decode_sh_room(save_room);
	}
	struct char_data* pc = save_char_resolve_pc(ch);
	if(!pc || !GET_NAME(pc)) {
		mudlog(LOG_SYSERR,
			   "reception: cannot resolve PC for body save before rent strip");
		return;
	}

	mudlog(LOG_SAVE, "reception: saving body for %s (room %d) before rent strip",
		   GET_NAME(pc), save_room);

#if USE_MYSQL
	if(toon_is_migrated_by_name(GET_NAME(pc))) {
		if(!save_migrated_pc_body_at_room(ch, save_room)) {
			mudlog(LOG_SYSERR,
				   "reception: save_migrated_pc_body_at_room failed for %s before extract",
				   GET_NAME(pc));
		}
		return;
	}
#endif
	save_char(ch, save_room, 0);
}

void reception_finish_rent(struct char_data* ch, int save_room) {
	/* Body gia' salvato in reception_save_migrated_body_before_extract (con eq).
	 * save_obj ha stripato l'eq: un secondo save qui riscriverebbe hit/mana/move
	 * "nudi". Skip sempre su questo path (non ricalcolare migrated). */
#if USE_MYSQL
	const bool skip_body_save = true;
#else
	const bool skip_body_save = false;
#endif
	mudlog(LOG_SAVE, "reception_finish_rent: extract skip_body_save=%d for %s",
		   (skip_body_save ? 1 : 0), GET_NAME(ch));
	extract_char_smarter(ch, save_room, skip_body_save);
	ch->in_room = save_room;
}


MOBSPECIAL_FUNC(receptionist) {
	struct obj_cost cost;
	struct char_data* recep = 0;
	struct char_data* temp_char;
	int save_room;
	sh_int action_tabel[9];
	unsigned long giorni = 0;

	if(!ch->desc) {
		return(FALSE);    /* You've forgot FALSE - NPC couldn't leave */
	}

	action_tabel[0] = 23;
	action_tabel[1] = 24;
	action_tabel[2] = 36;
	action_tabel[3] = 105;
	action_tabel[4] = 106;
	action_tabel[5] = 109;
	action_tabel[6] = 111;
	action_tabel[7] = 142;
	action_tabel[8] = 147;


	for(temp_char = real_roomp(ch->in_room)->people; (temp_char) && (!recep);
			temp_char = temp_char->next_in_room)
		if(IS_MOB(temp_char))
			if(mob_index[temp_char->nr].func == reinterpret_cast<genericspecial_func>(receptionist)) {
				recep = temp_char;
			}

	if(!recep) {
		mudlog(LOG_SYSERR, "No_receptionist.\n\r");
		assert(0);
	}

	if(IS_NPC(ch)) {
		return(FALSE);
	}

	if((cmd != CMD_RENT) && (cmd != CMD_OFFER) && (cmd != CMD_STORE)) {
		if(!cmd) {
			if(recep->specials.fighting) {
				return(citizen(recep,0,"",mob,type));
			}
		}
		if(!number(0, 30)) {
			do_action(recep, "", action_tabel[number(0,8)]);
		}
		return(FALSE);
	}

	if(!AWAKE(recep)) {
		act("$e isn't able to talk to you...", FALSE, recep, 0, ch, TO_VICT);
		return(TRUE);
	}

	if(!CAN_SEE(recep, ch)) {
		act("$n says, 'I just can't deal with people I can't see!'", FALSE,
			recep, 0, 0, TO_ROOM);
		act("$n bursts into tears", FALSE, recep, 0, 0, TO_ROOM);
		return(TRUE);
	}

	if(cmd == CMD_RENT) {
		/* Rent  */
		PushStatus("Command rent");
		DontShow=1;
		if(recep_offer(ch, recep, &cost,0)) {

			act("$n mette le tue cose nella cassaforte e ti accompagna in stanza.",
				FALSE, recep, 0, ch, TO_VICT);
			act("$n accompagna $N nella sua stanza.",FALSE, recep,0,ch,TO_NOTVICT);

			save_room = ch->in_room;
			reception_save_migrated_body_before_extract(ch, save_room);
			save_obj(ch, &cost,1);
			reception_finish_rent(ch, save_room);

		}

	}
	else if(cmd == CMD_OFFER) {
		/* Offer */
		PushStatus("Command offer");
		DontShow=0;
		recep_offer(ch, recep, &cost,1);
		act("$N gives $n an offer.", FALSE, ch, 0, recep, TO_ROOM);
	}
	else if(cmd==CMD_STORE) {
		PushStatus("Command store");
		if(!arg || !*arg) {
			giorni=0;
		}
		else {
			giorni=atoi(arg);
		}
		if(giorni<2) {
			act("$N ti dice 'Per quanti giorni?!?'",FALSE,ch,0,recep,TO_CHAR);
			PopStatus();
			return(TRUE);
		}
		DontShow=1;
		if(recep_offer(ch, recep, &cost,giorni)) {
			act("$n mette le tue cose nella cassaforte e ti accompagna in stanza.",
				FALSE, recep, 0, ch, TO_VICT);
			act("$n accompagna $N nella sua stanza.",FALSE, recep,0,ch,TO_NOTVICT);

			save_room = ch->in_room;
			reception_save_migrated_body_before_extract(ch, save_room);
			save_obj(ch, &cost,1);
			reception_finish_rent(ch, save_room);

		}


	}
	PopStatus();
	return(TRUE);
}

/* Procedura per le receptionist dei castelli *** Flyp 20020214 *** */
MOBSPECIAL_FUNC(creceptionist) {
	struct obj_cost cost;
	struct char_data* recep = 0;
	struct char_data* temp_char;
	int save_room;
	sh_int action_tabel[9];
	unsigned long giorni = 0;

	if(!ch->desc) {
		return(FALSE);    /* You've forgot FALSE - NPC couldn't leave */
	}

	action_tabel[0] = 23;
	action_tabel[1] = 24;
	action_tabel[2] = 36;
	action_tabel[3] = 105;
	action_tabel[4] = 106;
	action_tabel[5] = 109;
	action_tabel[6] = 111;
	action_tabel[7] = 142;
	action_tabel[8] = 147;


	for(temp_char = real_roomp(ch->in_room)->people; (temp_char) && (!recep);
			temp_char = temp_char->next_in_room)
		if(IS_MOB(temp_char))
			if(mob_index[temp_char->nr].func == reinterpret_cast<genericspecial_func>(creceptionist)) {
				recep = temp_char;
			}

	if(!recep) {
		mudlog(LOG_SYSERR, "No_receptionist.\n\r");
		assert(0);
	}

	if(IS_NPC(ch)) {
		return(FALSE);
	}

	if((cmd != CMD_RENT) && (cmd != CMD_OFFER) && (cmd != CMD_STORE)) {
		if(!cmd) {
			if(recep->specials.fighting) {
				return(citizen(recep,0,"",mob,type));
			}
		}
		if(!number(0, 30)) {
			do_action(recep, "", action_tabel[number(0,8)]);
		}
		return(FALSE);
	}

	if(!AWAKE(recep)) {
		act("$e isn't able to talk to you...", FALSE, recep, 0, ch, TO_VICT);
		return(TRUE);
	}

	if(!CAN_SEE(recep, ch)) {
		act("$n says, 'I just can't deal with people I can't see!'", FALSE,
			recep, 0, 0, TO_ROOM);
		act("$n bursts into tears", FALSE, recep, 0, 0, TO_ROOM);
		return(TRUE);
	}

	if(cmd == CMD_RENT) {
		/* Rent  */
		PushStatus("Command rent");
		DontShow=1;

		if(recep_offer(ch, recep, &cost,0)) {

			if(GetMaxLevel(ch)==PRINCIPE) {
				act("$n ti dice 'Buon riposo mio Principe'", FALSE, recep, 0, ch,TO_VICT);
			}
			else {
				act("$n ti dice 'Buon riposo!'", FALSE, recep, 0, ch, TO_VICT);
			}

			act("$n mette le tue cose nella cassaforte e ti accompagna in stanza.",
				FALSE, recep, 0, ch, TO_VICT);
			act("$n accompagna $N nella sua stanza.",FALSE, recep,0,ch,TO_NOTVICT);


			save_room = ch->in_room;
			reception_save_migrated_body_before_extract(ch, save_room);
			save_obj(ch, &cost,1);
			reception_finish_rent(ch, save_room);

		}

	}
	else if(cmd == CMD_OFFER) {
		/* Offer */
		PushStatus("Command offer");
		DontShow=0;
		recep_offer(ch, recep, &cost,1);
		act("$N gives $n an offer.", FALSE, ch, 0, recep, TO_ROOM);
	}
	else if(cmd==CMD_STORE) {
		PushStatus("Command store");
		if(!arg || !*arg) {
			giorni=0;
		}
		else {
			giorni=atoi(arg);
		}
		if(giorni<2) {
			act("$N ti dice 'Per quanti giorni?!?'",FALSE,ch,0,recep,TO_CHAR);
			PopStatus();
			return(TRUE);
		}
		DontShow=1;
		if(recep_offer(ch, recep, &cost,giorni)) {
			act("$n mette le tue cose nella cassaforte e ti accompagna in stanza.",
				FALSE, recep, 0, ch, TO_VICT);
			act("$n accompagna $N nella sua stanza.",FALSE, recep,0,ch,TO_NOTVICT);

			save_room = ch->in_room;
			reception_save_migrated_body_before_extract(ch, save_room);
			save_obj(ch, &cost,1);
			reception_finish_rent(ch, save_room);

		}


	}
	PopStatus();
	return(TRUE);
}

/*
    removes a player from the list of renters
*/

void zero_rent(struct char_data* ch) {

	if(IS_NPC(ch)) {
		return;
	}

	if(GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
		return;
	}

#if USE_MYSQL
	if(toon_is_migrated_by_name(GET_NAME(ch))) {
		struct obj_file_u st {};
		std::snprintf(st.owner, sizeof(st.owner), "%s", GET_NAME(ch));
		st.last_update = static_cast<int>(time(nullptr));
		save_character_to_db(ch, nullptr, &st, CHAR_DB_SAVE_EXTRA | CHAR_DB_SAVE_RENT);
		return;
	}
#endif

	ZeroRent(GET_NAME(ch));
    write_char_extra(ch);   //  salvo gli achievements su file alla morte

}

void ZeroRent(char* n) {
	FILE* fl;
	char buf[200];

	snprintf(buf, sizeof(buf)-1, "%s/%s", RENT_DIR, lower(n));

	if(!(fl = fopen(buf, "w"))) {
		mudlog(LOG_ERROR,"%s:%s","saving PC's objects",strerror(errno));
		assert(0);
	}

	fclose(fl);
	return;

}

int ReadObjs(FILE* fl, struct obj_file_u* st) {
	int i;

	if(feof(fl)) {
		return(FALSE);
	}

	const long start = std::ftell(fl);

	fread(st->owner, sizeof(st->owner), 1, fl);
	if(feof(fl)) {
		return(FALSE);
	}
	fread(&st->gold_left, sizeof(st->gold_left), 1, fl);
	if(feof(fl)) {
		return(FALSE);
	}
	fread(&st->total_cost, sizeof(st->total_cost), 1, fl);
	if(feof(fl)) {
		return(FALSE);
	}
	fread(&st->last_update, sizeof(st->last_update), 1, fl);
	if(feof(fl)) {
		return(FALSE);
	}
	fread(&st->minimum_stay, sizeof(st->minimum_stay), 1, fl);
	if(feof(fl)) {
		return(FALSE);
	}
	fread(&st->number, sizeof(st->number), 1, fl);
	if(feof(fl)) {
		return(FALSE);
	}
	mudlog(LOG_SAVE,"Letto %s %d %d %d %d %d",st->owner,
		   st->gold_left,st->total_cost,st->last_update,st->minimum_stay,st->number);
	if(st->number < 0 || st->number > MAX_OBJ_SAVE) {
		return(FALSE);
	}
	for(i=0; i<st->number; i++) {
		fread(&st->objects[i], sizeof(struct obj_file_elem), 1, fl);
		legacy_fix_rent_vnum(st->objects[i]);
	}

	/*
	 * Pre-extra_flags2 rents use 592-byte records. A file padded to 600*N can be
	 * fread as "new" successfully but with garbled objects from slot 1 on -
	 * fall back to old layout when the decode looks insane.
	 */
	if(!legacy_rent_inventory_looks_sane(*st) && start >= 0) {
		struct old_obj_file_u old_st {};
		if(std::fseek(fl, start, SEEK_SET) == 0 && ReadObjsOld(fl, &old_st)) {
			struct obj_file_u converted {};
			legacy_convert_old_rent_to_new(old_st, converted);
			if(legacy_rent_inventory_looks_sane(converted)) {
				mudlog(LOG_CHECK,
					   "ReadObjs: %s decoded as old rent layout (%d objs)",
					   st->owner, converted.number);
				*st = converted;
			}
		}
	}
	return TRUE;
}

int ReadObjsOld(FILE* fl, struct old_obj_file_u* st) {
    int i;

    if(feof(fl))
    {
        return(FALSE);
    }

    fread(st->owner, sizeof(st->owner), 1, fl);
    if(feof(fl)) {
        return(FALSE);
    }
    fread(&st->gold_left, sizeof(st->gold_left), 1, fl);
    if(feof(fl)) {
        return(FALSE);
    }
    fread(&st->total_cost, sizeof(st->total_cost), 1, fl);
    if(feof(fl)) {
        return(FALSE);
    }
    fread(&st->last_update, sizeof(st->last_update), 1, fl);
    if(feof(fl)) {
        return(FALSE);
    }
    fread(&st->minimum_stay, sizeof(st->minimum_stay), 1, fl);
    if(feof(fl)) {
        return(FALSE);
    }
    fread(&st->number, sizeof(st->number), 1, fl);
    if(feof(fl)) {
        return(FALSE);
    }
    mudlog(LOG_SAVE,"Letto_old %s %d %d %d %d %d",st->owner, st->gold_left,st->total_cost,st->last_update,st->minimum_stay,st->number);
    for(i=0; i<st->number; i++) {
            fread(&st->objects[i], sizeof(struct old_obj_file_elem), 1, fl);
    }
    return TRUE;
}

void WriteObjs(FILE* fl, struct obj_file_u* st) {
	int i;
	PushStatus("WriteObjs");
	fwrite(st->owner, sizeof(st->owner), 1, fl);
	fwrite(&st->gold_left, sizeof(st->gold_left), 1, fl);
#if NEW_RENT
	/* RENTAL COST ADJUSTMENT */
	st->total_cost = 0;
#endif
	fwrite(&st->total_cost, sizeof(st->total_cost), 1, fl);
	fwrite(&st->last_update, sizeof(st->last_update), 1, fl);
	fwrite(&st->minimum_stay, sizeof(st->minimum_stay), 1, fl);
	fwrite(&st->number, sizeof(st->number), 1, fl);
	for(i=0; i<st->number; i++) {
        fwrite(&st->objects[i], sizeof(struct obj_file_elem), 1, fl);
	}
	PopStatus();
}

void WriteObjsOld(FILE* fl, struct old_obj_file_u* st) {
    int i;
    PushStatus("WriteObjsOld");
    fwrite(st->owner, sizeof(st->owner), 1, fl);
    fwrite(&st->gold_left, sizeof(st->gold_left), 1, fl);
#if NEW_RENT
    /* RENTAL COST ADJUSTMENT */
    st->total_cost = 0;
#endif
    fwrite(&st->total_cost, sizeof(st->total_cost), 1, fl);
    fwrite(&st->last_update, sizeof(st->last_update), 1, fl);
    fwrite(&st->minimum_stay, sizeof(st->minimum_stay), 1, fl);
    fwrite(&st->number, sizeof(st->number), 1, fl);
    for(i=0; i<st->number; i++) {
        fwrite(&st->objects[i], sizeof(struct old_obj_file_elem), 1, fl);
    }
    PopStatus();
}

void apply_char_extra_entry(struct char_data* ch, const char* tag, const char* value) {
	char tmp[260];
	char line_buf[260];
	char* achie_n;
	char* achie_v;
	int n;

	if(!ch || !tag || !*tag || !value) {
		return;
	}

	if(!strcmp(tag, "out")) {
		do_bamfout(ch, const_cast<char*>(value), CMD_BAMFOUT);
	}
	else if(!strcmp(tag, "in")) {
		do_bamfin(ch, const_cast<char*>(value), CMD_BAMFIN);
	}
	else if(!strcmp(tag, "achie_racekill")) {
		std::snprintf(line_buf, sizeof(line_buf), "%s", value);
		achie_n = strtok(line_buf, "#");
		achie_v = strtok(nullptr, "\0");
		if(achie_n && achie_v) {
			n = atoi(achie_n);
			if(n >= 0 && n < MAX_RACE_ACHIE) {
				ch->specials.achievements[RACESLAYER_ACHIE][n] = atoi(achie_v);
			}
		}
	}
	else if(!strcmp(tag, "achie_bosskill")) {
		std::snprintf(line_buf, sizeof(line_buf), "%s", value);
		achie_n = strtok(line_buf, "#");
		achie_v = strtok(nullptr, "\0");
		if(achie_n && achie_v) {
			n = atoi(achie_n);
			if(n >= 0 && n < MAX_BOSS_ACHIE) {
				ch->specials.achievements[BOSSKILL_ACHIE][n] = atoi(achie_v);
			}
		}
	}
	else if(!strcmp(tag, "achie_class")) {
		std::snprintf(line_buf, sizeof(line_buf), "%s", value);
		achie_n = strtok(line_buf, "#");
		achie_v = strtok(nullptr, "\0");
		if(achie_n && achie_v) {
			n = atoi(achie_n);
			if(n >= 0 && n < MAX_CLASS_ACHIE) {
				ch->specials.achievements[CLASS_ACHIE][n] = atoi(achie_v);
			}
		}
	}
	else if(!strcmp(tag, "achie_quest")) {
		std::snprintf(line_buf, sizeof(line_buf), "%s", value);
		achie_n = strtok(line_buf, "#");
		achie_v = strtok(nullptr, "\0");
		if(achie_n && achie_v) {
			n = atoi(achie_n);
			if(n >= 0 && n < MAX_QUEST_ACHIE) {
				ch->specials.achievements[QUEST_ACHIE][n] = atoi(achie_v);
			}
		}
	}
	else if(!strcmp(tag, "achie_other")) {
		std::snprintf(line_buf, sizeof(line_buf), "%s", value);
		achie_n = strtok(line_buf, "#");
		achie_v = strtok(nullptr, "\0");
		if(achie_n && achie_v) {
			n = atoi(achie_n);
			if(n >= 0 && n < MAX_OTHER_ACHIE) {
				ch->specials.achievements[OTHER_ACHIE][n] = atoi(achie_v);
			}
		}
	}
	else if(!strcmp(tag, "mercy")) {
		std::snprintf(line_buf, sizeof(line_buf), "%s", value);
		achie_n = strtok(line_buf, "#");
		achie_v = strtok(nullptr, "\0");
		if(achie_n && achie_v) {
			n = atoi(achie_n);
			if(n >= 0 && n < MAX_QUEST_ACHIE) {
				ch->specials.mercy[n] = atoi(achie_v);
			}
		}
	}
	else if(!strcmp(tag, "procarea_ftg")) {
		int day = 0;
		int solo = 0;
		int group = 0;
		if(std::sscanf(value, "%d:%d:%d", &day, &solo, &group) == 3) {
			const int today = procarea_fatigue_day_id();
			if(day != today) {
				day = today;
				solo = 0;
				group = 0;
			}
			ch->specials.procarea_fatigue_day = day;
			ch->specials.procarea_fatigue_solo = std::max(0, solo);
			ch->specials.procarea_fatigue_group = std::max(0, group);
		}
	}
	else if(!strcmp(tag, "procarea_ftg_wk")) {
		int week = 0;
		int solo = 0;
		int group = 0;
		if(std::sscanf(value, "%d:%d:%d", &week, &solo, &group) == 3) {
			const int current = procarea_records_week_id();
			if(week != current) {
				week = current;
				solo = 0;
				group = 0;
			}
			ch->specials.procarea_fatigue_week = week;
			ch->specials.procarea_fatigue_solo_week = std::max(0, solo);
			ch->specials.procarea_fatigue_group_week = std::max(0, group);
		}
	}
	else if(!strcmp(tag, "procarea_rune_frg")) {
		ch->specials.procarea_rune_fragments = std::max(0, atoi(value));
	}
	else if(!strcmp(tag, "procarea_clr_tot")) {
		int solo = 0;
		int group = 0;
		if(std::sscanf(value, "%d:%d", &solo, &group) == 2) {
			ch->specials.procarea_clears_solo_total = std::max(0, solo);
			ch->specials.procarea_clears_group_total = std::max(0, group);
			procarea_clears_sync_achievements(ch);
		}
	}
	else if(!strcmp(tag, "procarea_clr_mo")) {
		int month = 0;
		int solo = 0;
		int group = 0;
		if(std::sscanf(value, "%d:%d:%d", &month, &solo, &group) == 3) {
			const int current = procarea_clears_month_id();
			if(month != current) {
				month = current;
				solo = 0;
				group = 0;
			}
			ch->specials.procarea_clears_month = month;
			ch->specials.procarea_clears_solo_month = std::max(0, solo);
			ch->specials.procarea_clears_group_month = std::max(0, group);
		}
	}
	else if(!strcmp(tag, "procarea_band_mx")) {
		int eff = 0;
		int tmpl = 0;
		if(std::sscanf(value, "%d:%d", &eff, &tmpl) == 2) {
			ch->specials.procarea_rec_best_eff_band = std::max(0, eff);
			ch->specials.procarea_rec_best_tmpl_band = std::max(0, tmpl);
		}
	}
	else if(!strcmp(tag, "procarea_pwr_mx")) {
		ch->specials.procarea_rec_best_power_centi = std::max(0, atoi(value));
	}
	else if(!strcmp(tag, "procarea_fast_dy")) {
		int day = 0;
		int sec = 0;
		int band = 0;
		int power = 0;
		if(std::sscanf(value, "%d:%d:%d:%d", &day, &sec, &band, &power) == 4) {
			ch->specials.procarea_rec_fast_day_id = day;
			ch->specials.procarea_rec_fast_day_sec = std::max(0, sec);
			ch->specials.procarea_rec_fast_day_band = std::max(0, band);
			ch->specials.procarea_rec_fast_day_power = std::max(0, power);
		} else if(std::sscanf(value, "%d:%d", &day, &sec) == 2) {
			ch->specials.procarea_rec_fast_day_id = day;
			ch->specials.procarea_rec_fast_day_sec = std::max(0, sec);
			ch->specials.procarea_rec_fast_day_band = 0;
			ch->specials.procarea_rec_fast_day_power = 0;
		}
	}
	else if(!strcmp(tag, "procarea_fast_wk")) {
		int week = 0;
		int sec = 0;
		int band = 0;
		int power = 0;
		if(std::sscanf(value, "%d:%d:%d:%d", &week, &sec, &band, &power) == 4) {
			ch->specials.procarea_rec_fast_week_id = week;
			ch->specials.procarea_rec_fast_week_sec = std::max(0, sec);
			ch->specials.procarea_rec_fast_week_band = std::max(0, band);
			ch->specials.procarea_rec_fast_week_power = std::max(0, power);
		} else if(std::sscanf(value, "%d:%d", &week, &sec) == 2) {
			ch->specials.procarea_rec_fast_week_id = week;
			ch->specials.procarea_rec_fast_week_sec = std::max(0, sec);
			ch->specials.procarea_rec_fast_week_band = 0;
			ch->specials.procarea_rec_fast_week_power = 0;
		}
	}
	else if(!strcmp(tag, "procarea_captain")) {
		ch->specials.procarea_rec_captain_clears = std::max(0, atoi(value));
	}
	else if(!strcmp(tag, "procarea_hoard_mx")) {
		ch->specials.procarea_rec_best_hoard = std::max(0, atoi(value));
	}
	else if(!strcmp(tag, "procarea_sigil_mx")) {
		ch->specials.procarea_rec_best_sigils = std::max(0, atoi(value));
	}
	else if(!strcmp(tag, "email")) {
		RECREATE(GET_EMAIL(ch), char, std::strlen(value) + 1);
		std::strcpy(GET_EMAIL(ch), replace(const_cast<char*>(value), '\n', '\0'));
	}
	else if(!strcmp(tag, "realname")) {
		RECREATE(GET_REALNAME(ch), char, std::strlen(value) + 1);
		std::strcpy(GET_REALNAME(ch), replace(const_cast<char*>(value), '\n', '\0'));
	}
	else if(!strcmp(tag, "principe")) {
		RECREATE(GET_PRINCE(ch), char, std::strlen(value) + 1);
		std::strcpy(GET_PRINCE(ch), replace(const_cast<char*>(value), '\n', '\0'));
	}
	else if(!strcmp(tag, "version")) {
		RECREATE(ch->specials.lastversion, char, std::strlen(value) + 1);
		std::strcpy(ch->specials.lastversion, replace(const_cast<char*>(value), '\n', '\0'));
	}
	else if(!strcmp(tag, "zone")) {
		GET_ZONE(ch) = atoi(value);
	}
	else if(!strcmp(tag, "prompt")) {
		std::snprintf(line_buf, sizeof(line_buf), "%s", value);
		if(char* nl = strchr(line_buf, '\n')) {
			*nl = '\0';
		}
		if(char* cr = strchr(line_buf, '\r')) {
			*cr = '\0';
		}
		do_set_prompt(ch, line_buf, 0);
	}
	else if(!strcmp(tag, "display_term") || !strcmp(tag, "display_client")) {
		/* display 0/1/2 scelto col comando, per terminali o client MUD:
		 * applicato all'ingresso in gioco (telnet_apply_auto_display) */
		const int slot = !strcmp(tag, "display_term") ? TERM_PREF_TERMINAL : TERM_PREF_CLIENT;
		const int mode = atoi(value);
		if(mode >= 0 && mode <= 2) {
			ch->term_pref_set[slot] = true;
			ch->term_pref[slot] = mode;
		}
	}
	else if(const std::string_view sbTag(tag);
			sbTag.size() == 10 && sbTag.compare(0, 9, "statusbar") == 0 &&
			sbTag[9] >= '1' && sbTag[9] <= '0' + VT_STATUSBAR_LINES) {
		/* statusbar1..4: modello della riga ("-" = nascosta), fino a fine riga */
		std::string tmpl(value);
		if(const std::size_t eol = tmpl.find_first_of("\r\n"); eol != std::string::npos) {
			tmpl.erase(eol);
		}
		vt_statusbar_set(ch, sbTag[9] - '1', tmpl.c_str());
	}
	else {
		n = atoi(tag);
		if(n >= 0 && n <= 9) {
			const char* alias_text = value;
			while(*alias_text == ' ' || *alias_text == '\t') {
				++alias_text;
			}
			std::snprintf(tmp, sizeof(tmp) - 1, "%d %s", n, alias_text);
			do_alias(ch, replace(tmp, '\n', '\0'), CMD_ALIAS);
		}
	}
}

void load_char_extra(struct char_data* ch) {
	FILE* fp;
	char buf[80];
	char line[260];
	char* p;
	char* s;
	char* chk;

	PushStatus("load char extra");

	/* display: si ridecide all'ingresso in gioco (telnet_apply_auto_display)
	 * anche se il PG torna dal menu con la stessa struttura in memoria; la
	 * preferenze salvate, se ci sono, le rimettono "display_term" e
	 * "display_client" */
	ch->term_manual = false;
	for(int slot = 0; slot < TERM_PREF_SLOTS; ++slot) {
		ch->term_pref_set[slot] = false;
		ch->term_pref[slot] = 0;
	}
	ch->term_applied = false;
	ch->term_conn = 0;
	ch->term_client_type = -1;
	ch->term_keep_set = false;

#if USE_MYSQL
	{
		const toonPtr pg =
			Sql::getOne<toon>(toonQuery::name == std::string(GET_NAME(ch)));
		if(pg && pg->id) {
			DB* db = Sql::getMysql();
			if(toon_is_migrated(db, *pg) && load_char_extra_mysql(GET_NAME(ch), ch)) {
				mudlog(LOG_PLAYERS, "load_char_extra: extra from DB for %s", GET_NAME(ch));
				PopStatus();
				return;
			}
		}
	}
#endif

	/* Cerca prima il file col nome in lower case */
	snprintf(buf, sizeof(buf) - 1, "%s/%s.aux", RENT_DIR, lower(GET_NAME(ch)));
	if((fp = fopen(buf, "r")) == NULL) {
		snprintf(buf, sizeof(buf) - 1, "%s/%s.aux", RENT_DIR, GET_NAME(ch));
		if((fp = fopen(buf, "r")) == NULL) {
			PopStatus();
			return;
		}
	}

	while(!feof(fp)) {
		chk = fgets(line, 260, fp);
		if(!chk) {
			break;
		}
		p = strtok(line, ":");
		s = strtok(nullptr, "\0");
		if(p && s) {
			apply_char_extra_entry(ch, p, s);
		}
	}
	fclose(fp);
	PopStatus();
}

void write_char_extra(struct char_data* ch) {
	FILE* fp;
	char buf[80];
	int i;
	PushStatus("write char extra");

#if USE_MYSQL
	if(toon_is_migrated_by_name(GET_NAME(ch))) {
		if(!save_character_to_db(ch, nullptr, nullptr, CHAR_DB_SAVE_EXTRA)) {
			mudlog(LOG_SYSERR, "write_char_extra: save_character_to_db failed for %s",
				   GET_NAME(ch));
		}
		else {
			mudlog(LOG_SAVE, "write_char_extra: skip .aux file for migrated %s",
				   GET_NAME(ch));
		}
		PopStatus();
		return;
	}
#endif

	snprintf(buf,sizeof(buf)-1, "%s/%s.aux", RENT_DIR, lower(GET_NAME(ch)));
	/*
	 * open the file.. read in the lines, use them as the aliases and
	 * poofin and outs, depending on tags:
	 *
	 * format:
	 *
	 * <id>:string
	 *
	 */

	if((fp = fopen(buf, "w")) == NULL) {
		PopStatus();
		return;  /* nothing to write */
	}

	if(IS_IMMORTAL(ch)) {
		if(ch->specials.poofin) {
			fprintf(fp, "in:%-s\n", ch->specials.poofin);
		}
		if(ch->specials.poofout) {
			fprintf(fp, "out:%-s\n", ch->specials.poofout);
		}
		fprintf(fp, "zone:%d\n", GET_ZONE(ch));
	}

    if(IS_SET(ch->specials.act,PLR_ACHIE))
    {
        for(i = 0; i < MAX_RACE_ACHIE; i++)
        {
            if(ch->specials.achievements[RACESLAYER_ACHIE][i] > 0)
                fprintf(fp, "achie_racekill:%d#%d\n", i, ch->specials.achievements[RACESLAYER_ACHIE][i]);
        }

        for(i = 0; i < MAX_BOSS_ACHIE; i++)
        {
            if(ch->specials.achievements[BOSSKILL_ACHIE][i] > 0)
                fprintf(fp, "achie_bosskill:%d#%d\n", i, ch->specials.achievements[BOSSKILL_ACHIE][i]);
        }

        for(i = 0; i < MAX_CLASS_ACHIE; i++)
        {
            if(ch->specials.achievements[CLASS_ACHIE][i] > 0)
                fprintf(fp, "achie_class:%d#%d\n", i, ch->specials.achievements[CLASS_ACHIE][i]);
        }

        for(i = 0; i < MAX_QUEST_ACHIE; i++)
        {
            if(ch->specials.achievements[QUEST_ACHIE][i] > 0)
                fprintf(fp, "achie_quest:%d#%d\n", i, ch->specials.achievements[QUEST_ACHIE][i]);
        }

        for(i = 0; i < MAX_OTHER_ACHIE; i++)
        {
            if(ch->specials.achievements[OTHER_ACHIE][i] > 0)
                fprintf(fp, "achie_other:%d#%d\n", i, ch->specials.achievements[OTHER_ACHIE][i]);
        }

		for(i = 0; i < MAX_QUEST_ACHIE; i++)
		{
			if(ch->specials.mercy[i] > 0)
			{
				fprintf(fp, "mercy:%d#%d\n", i, ch->specials.mercy[i]);
			}
		}
    }

	if(ch->specials.prompt) {
		fprintf(fp, "prompt:%s\n", ch->specials.prompt);
	}

	if(ch->specials.email) {
		fprintf(fp, "email:%s\n", ch->specials.email);
	}
	if(GET_PRINCE(ch)) {
		fprintf(fp, "principe:%s\n", GET_PRINCE(ch));
	}

	if(ch->specials.realname) {
		fprintf(fp, "realname:%s\n", ch->specials.realname);
	}

	fprintf(fp,"version:%s\n",version());

	if(ch->specials.A_list) {
		for(i=0; i<10; i++) {
			if(GET_ALIAS(ch, i)) {
				fprintf(fp, "%d: %s\n", i, replace(GET_ALIAS(ch, i),'\n','\0'));
			}
		}
	}
	fclose(fp);

#if USE_MYSQL
	if(!save_char_extra_mysql(GET_NAME(ch), ch)) {
		mudlog(LOG_SYSERR, "write_char_extra: save_char_extra_mysql failed for %s",
			   GET_NAME(ch));
	}
#endif

	PopStatus();
}

#if USE_MYSQL
namespace {

std::string extra_sql_escape(const char* s) {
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

std::string extra_sql_literal(const char* s) {
	if(!s) {
		return "''";
	}
	return "'" + extra_sql_escape(s) + "'";
}

std::string extra_pref_key(const char* tag, const char* value) {
	std::string key = tag ? tag : "";
	if(key == "achie_racekill" || key == "achie_bosskill" || key == "achie_class" ||
	   key == "achie_quest" || key == "achie_other" || key == "mercy") {
		const char* hash = value ? std::strchr(value, '#') : nullptr;
		if(hash && hash > value) {
			key.push_back('#');
			key.append(value, static_cast<std::size_t>(hash - value));
		}
	}
	if(key.size() > 32) {
		key.resize(32);
	}
	return key;
}

void extra_insert_pref(odb::database* db, unsigned long long toon_id, const char* tag,
					   const char* value) {
	if(!tag || !*tag || !value) {
		return;
	}
	std::string val = value;
	if(val.size() > 1024) {
		val.resize(1024);
	}
	const std::string key = extra_pref_key(tag, val.c_str());
	std::ostringstream sql;
	sql << "INSERT INTO character_prefs (toon_id, pref_key, pref_value) VALUES (" << toon_id
		<< ",'" << extra_sql_escape(key.c_str()) << "','" << extra_sql_escape(val.c_str())
		<< "') ON DUPLICATE KEY UPDATE pref_value = VALUES(pref_value)";
	db->execute(sql.str().c_str());
}

const char* extra_tag_from_pref_key(const std::string& key, std::string& tag_out) {
	const std::size_t hash = key.find('#');
	if(hash == std::string::npos) {
		tag_out = key;
		return tag_out.c_str();
	}
	const std::string base = key.substr(0, hash);
	if(base == "achie_racekill" || base == "achie_bosskill" || base == "achie_class" ||
	   base == "achie_quest" || base == "achie_other" || base == "mercy") {
		tag_out = base;
		return tag_out.c_str();
	}
	tag_out = key;
	return tag_out.c_str();
}

bool extra_mysql_query(DB* db, const std::string& sql, MYSQL_RES*& out_res) {
	out_res = nullptr;
	if(!db) {
		return false;
	}
	for(int attempt = 0; attempt < 2; ++attempt) {
		try {
			odb::connection_ptr cp(db->connection());
			auto& mc = static_cast<odb::mysql::connection&>(*cp);
			MYSQL* h = mc.handle();
			if(mysql_query(h, sql.c_str()) != 0) {
				mudlog(LOG_SYSERR, "char_extra_mysql query error: %s", mysql_error(h));
				return false;
			}
			out_res = mysql_store_result(h);
			return true;
		}
		catch(const odb::exception& e) {
			const char* phase = (attempt == 0) ? " (will retry)" : " (giving up)";
			mudlog(LOG_SYSERR, "extra_mysql_query: odb%s: %s", phase, e.what());
			if(attempt != 0) {
				return false;
			}
		}
	}
	return false;
}

[[nodiscard]] bool parse_row_int(const char* s, int& out) {
	if(s == nullptr) {
		return false;
	}
	const std::string_view v(s);
	const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), out);
	return ec == std::errc() && ptr == v.data() + v.size();
}

/* paid_level dalla tabella strutturata (i valori arrivano dai prefs); -1 = colonna appena
 * aggiunta o riga mai scritta: lo risolve achie_resolve_paid_levels senza pagare. */
void load_achie_paid_levels(DB* db, const std::string& toon_id, struct char_data* ch) {
	MYSQL_RES* res = nullptr;
	const std::string sql =
		"SELECT category, slot_index, paid_level FROM character_achievements WHERE toon_id = " + toon_id;
	if(extra_mysql_query(db, sql, res) && res) {
		MYSQL_ROW row;
		while((row = mysql_fetch_row(res)) != nullptr) {
			int category = 0;
			int slot = 0;
			int paid = 0;
			if(!parse_row_int(row[0], category) || !parse_row_int(row[1], slot) ||
			   !parse_row_int(row[2], paid)) {
				continue;
			}
			if(category < 0 || category >= MAX_ACHIE_CLASSES || slot < 0 || slot >= MAX_ACHIE_TYPE ||
			   paid < -1 || paid > 10) {
				continue;
			}
			ch->specials.achie_paid_level[category][slot] = paid;
		}
		mysql_free_result(res);
	}
	achie_resolve_paid_levels(ch);
}

} /* namespace */

bool load_char_extra_mysql(const char* name, struct char_data* ch) {
	if(!name || !*name || !ch) {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return false;
	}

	DB* db = Sql::getMysql();
	const std::string toon_id = std::to_string(pg->id);
	MYSQL_RES* res = nullptr;
	bool any = false;

	/* Solo character_prefs (come legacy_import). Non caricare anche achievements/
	 * aliases/mercy strutturati: il save dual-write li popola e riapplicare via
	 * prefs + tabelle causava doppio do_alias / double free. */
	const std::string prefs_sql =
		"SELECT pref_key, pref_value FROM character_prefs WHERE toon_id = " + toon_id;
	if(extra_mysql_query(db, prefs_sql, res) && res) {
		MYSQL_ROW row;
		std::string tag;
		while((row = mysql_fetch_row(res)) != nullptr) {
			if(!row[0] || !row[1]) {
				continue;
			}
			apply_char_extra_entry(ch, extra_tag_from_pref_key(row[0], tag), row[1]);
			any = true;
		}
		mysql_free_result(res);
	}
	load_achie_paid_levels(db, toon_id, ch);

	return any;
}

/* ------------------------------------------------------------------ *
 * Salvataggio extra incrementale (delta): invece di cancellare e         *
 * riscrivere tutto, si legge lo stato del DB (nella stessa transazione)  *
 * e si scrivono solo le righe nuove/cambiate, cancellando le sparite.    *
 * ------------------------------------------------------------------ */
namespace {

constexpr std::size_t kExtraBatch = 200; /* righe massime per istruzione SQL */

/* Cio' che oggi verrebbe scritto nelle 4 tabelle extra, tenuto in memoria. */
struct ExtraSnapshot {
	std::map<std::string, std::string> prefs;        /* pref_key -> pref_value */
	std::map<std::pair<int, int>, std::pair<int, int>> achievements; /* (category, slot_index) -> (value, paid_level) */
	std::map<int, std::string> aliases;              /* slot -> alias_text */
	std::map<int, int> mercy;                        /* quest_index -> value */
};

struct ExtraDeltaCount {
	int skipped = 0;
	int upserted = 0;
	int deleted = 0;
};

/* Stessa logica di extra_insert_pref (troncamenti compresi), ma sulla mappa. */
void extra_snap_pref(ExtraSnapshot& snap, const char* tag, const char* value) {
	if(!tag || !*tag || !value) {
		return;
	}
	std::string val = value;
	if(val.size() > 1024) {
		val.resize(1024);
	}
	snap.prefs[extra_pref_key(tag, val.c_str())] = val;
}

/* Intero decimale da una colonna MySQL: false se nullptr/non numerico. */
[[nodiscard]] bool extra_parse_int(const char* s, int& out) {
	if(s == nullptr) {
		return false;
	}
	const std::string_view v(s);
	int n = 0;
	const auto [ptr, ec] = std::from_chars(v.data(), v.data() + v.size(), n);
	if(ec != std::errc() || ptr != v.data() + v.size()) {
		return false;
	}
	out = n;
	return true;
}

void extra_snap_ach(ExtraSnapshot& snap, const struct char_data* ch, int category, int max_slot,
					const char* tag) {
	for(int i = 0; i < max_slot; ++i) {
		const int val = ch->specials.achievements[category][i];
		if(val <= 0) {
			continue;
		}
		const std::string pv = std::to_string(i) + '#' + std::to_string(val);
		extra_snap_pref(snap, tag, pv.c_str());
		snap.achievements[std::make_pair(category, i)] =
			std::make_pair(val, ch->specials.achie_paid_level[category][i]);
	}
}

/* Costruisce la fotografia in memoria. Ordine e mutazioni di ch->specials
 * (azzeramento fatica procarea scaduta ecc.) identici al vecchio codice. */
void extra_build_snapshot(ExtraSnapshot& snap, struct char_data* ch) {
	if(IS_IMMORTAL(ch)) {
		if(ch->specials.poofin) {
			extra_snap_pref(snap, "in", ch->specials.poofin);
		}
		if(ch->specials.poofout) {
			extra_snap_pref(snap, "out", ch->specials.poofout);
		}
		const std::string zone = std::to_string(GET_ZONE(ch));
		extra_snap_pref(snap, "zone", zone.c_str());
	}

	if(IS_SET(ch->specials.act, PLR_ACHIE)) {
		extra_snap_ach(snap, ch, RACESLAYER_ACHIE, MAX_RACE_ACHIE, "achie_racekill");
		extra_snap_ach(snap, ch, BOSSKILL_ACHIE, MAX_BOSS_ACHIE, "achie_bosskill");
		extra_snap_ach(snap, ch, CLASS_ACHIE, MAX_CLASS_ACHIE, "achie_class");
		extra_snap_ach(snap, ch, QUEST_ACHIE, MAX_QUEST_ACHIE, "achie_quest");
		extra_snap_ach(snap, ch, OTHER_ACHIE, MAX_OTHER_ACHIE, "achie_other");

		for(int i = 0; i < MAX_QUEST_ACHIE; ++i) {
			const int val = ch->specials.mercy[i];
			if(val <= 0) {
				continue;
			}
			const std::string pv = std::to_string(i) + '#' + std::to_string(val);
			extra_snap_pref(snap, "mercy", pv.c_str());
			snap.mercy[i] = val;
		}
	}

	if(ch->specials.prompt) {
		extra_snap_pref(snap, "prompt", ch->specials.prompt);
	}
	for(int i = 0; i < VT_STATUSBAR_LINES; ++i) {
		if(ch->specials.statusbar[i]) {
			const std::string tag = "statusbar" + std::to_string(i + 1);
			extra_snap_pref(snap, tag.c_str(), ch->specials.statusbar[i]);
		}
	}
	for(int slot = 0; slot < TERM_PREF_SLOTS; ++slot) {
		if(ch->term_pref_set[slot] && ch->term_pref[slot] >= 0 && ch->term_pref[slot] <= 2) {
			const std::string mode = std::to_string(ch->term_pref[slot]);
			extra_snap_pref(snap, slot == TERM_PREF_TERMINAL ? "display_term" : "display_client",
							mode.c_str());
		}
	}
	if(ch->specials.email) {
		extra_snap_pref(snap, "email", ch->specials.email);
	}
	if(GET_PRINCE(ch)) {
		extra_snap_pref(snap, "principe", GET_PRINCE(ch));
	}
	if(ch->specials.realname) {
		extra_snap_pref(snap, "realname", ch->specials.realname);
	}
	extra_snap_pref(snap, "version", version());

	if(IS_PC(ch) &&
	   (ch->specials.procarea_fatigue_solo > 0 || ch->specials.procarea_fatigue_group > 0)) {
		const int today = procarea_fatigue_day_id();
		if(ch->specials.procarea_fatigue_day != today) {
			ch->specials.procarea_fatigue_day = today;
			ch->specials.procarea_fatigue_solo = 0;
			ch->specials.procarea_fatigue_group = 0;
		}
		if(ch->specials.procarea_fatigue_solo > 0 || ch->specials.procarea_fatigue_group > 0) {
			const std::string pv = std::to_string(ch->specials.procarea_fatigue_day) + ':' +
								   std::to_string(ch->specials.procarea_fatigue_solo) + ':' +
								   std::to_string(ch->specials.procarea_fatigue_group);
			extra_snap_pref(snap, "procarea_ftg", pv.c_str());
		}
	}

	if(IS_PC(ch) && ch->specials.procarea_rune_fragments > 0) {
		const std::string pv = std::to_string(ch->specials.procarea_rune_fragments);
		extra_snap_pref(snap, "procarea_rune_frg", pv.c_str());
	}

	if(IS_PC(ch) && (ch->specials.procarea_clears_solo_total > 0 ||
					 ch->specials.procarea_clears_group_total > 0)) {
		const std::string pv = std::to_string(ch->specials.procarea_clears_solo_total) + ':' +
							   std::to_string(ch->specials.procarea_clears_group_total);
		extra_snap_pref(snap, "procarea_clr_tot", pv.c_str());
	}

	if(IS_PC(ch) &&
	   (ch->specials.procarea_clears_solo_month > 0 || ch->specials.procarea_clears_group_month > 0)) {
		const int month = procarea_clears_month_id();
		if(ch->specials.procarea_clears_month != month) {
			ch->specials.procarea_clears_month = month;
			ch->specials.procarea_clears_solo_month = 0;
			ch->specials.procarea_clears_group_month = 0;
		}
		if(ch->specials.procarea_clears_solo_month > 0 || ch->specials.procarea_clears_group_month > 0) {
			const std::string pv = std::to_string(ch->specials.procarea_clears_month) + ':' +
								   std::to_string(ch->specials.procarea_clears_solo_month) + ':' +
								   std::to_string(ch->specials.procarea_clears_group_month);
			extra_snap_pref(snap, "procarea_clr_mo", pv.c_str());
		}
	}

	if(IS_PC(ch) &&
	   (ch->specials.procarea_fatigue_solo_week > 0 || ch->specials.procarea_fatigue_group_week > 0)) {
		const int week = procarea_records_week_id();
		if(ch->specials.procarea_fatigue_week != week) {
			ch->specials.procarea_fatigue_week = week;
			ch->specials.procarea_fatigue_solo_week = 0;
			ch->specials.procarea_fatigue_group_week = 0;
		}
		if(ch->specials.procarea_fatigue_solo_week > 0 || ch->specials.procarea_fatigue_group_week > 0) {
			const std::string pv = std::to_string(ch->specials.procarea_fatigue_week) + ':' +
								   std::to_string(ch->specials.procarea_fatigue_solo_week) + ':' +
								   std::to_string(ch->specials.procarea_fatigue_group_week);
			extra_snap_pref(snap, "procarea_ftg_wk", pv.c_str());
		}
	}

	if(IS_PC(ch) && ch->specials.procarea_rec_best_eff_band > 0) {
		const std::string pv = std::to_string(ch->specials.procarea_rec_best_eff_band) + ':' +
							   std::to_string(ch->specials.procarea_rec_best_tmpl_band);
		extra_snap_pref(snap, "procarea_band_mx", pv.c_str());
	}
	if(IS_PC(ch) && ch->specials.procarea_rec_best_power_centi > 0) {
		const std::string pv = std::to_string(ch->specials.procarea_rec_best_power_centi);
		extra_snap_pref(snap, "procarea_pwr_mx", pv.c_str());
	}
	if(IS_PC(ch) && ch->specials.procarea_rec_fast_day_sec > 0) {
		const std::string pv = std::to_string(ch->specials.procarea_rec_fast_day_id) + ':' +
							   std::to_string(ch->specials.procarea_rec_fast_day_sec) + ':' +
							   std::to_string(ch->specials.procarea_rec_fast_day_band) + ':' +
							   std::to_string(ch->specials.procarea_rec_fast_day_power);
		extra_snap_pref(snap, "procarea_fast_dy", pv.c_str());
	}
	if(IS_PC(ch) && ch->specials.procarea_rec_fast_week_sec > 0) {
		const std::string pv = std::to_string(ch->specials.procarea_rec_fast_week_id) + ':' +
							   std::to_string(ch->specials.procarea_rec_fast_week_sec) + ':' +
							   std::to_string(ch->specials.procarea_rec_fast_week_band) + ':' +
							   std::to_string(ch->specials.procarea_rec_fast_week_power);
		extra_snap_pref(snap, "procarea_fast_wk", pv.c_str());
	}
	if(IS_PC(ch) && ch->specials.procarea_rec_captain_clears > 0) {
		const std::string pv = std::to_string(ch->specials.procarea_rec_captain_clears);
		extra_snap_pref(snap, "procarea_captain", pv.c_str());
	}
	if(IS_PC(ch) && ch->specials.procarea_rec_best_hoard > 0) {
		const std::string pv = std::to_string(ch->specials.procarea_rec_best_hoard);
		extra_snap_pref(snap, "procarea_hoard_mx", pv.c_str());
	}
	if(IS_PC(ch) && ch->specials.procarea_rec_best_sigils > 0) {
		const std::string pv = std::to_string(ch->specials.procarea_rec_best_sigils);
		extra_snap_pref(snap, "procarea_sigil_mx", pv.c_str());
	}

	if(ch->specials.A_list) {
		for(int i = 0; i < 10; ++i) {
			if(!GET_ALIAS(ch, i)) {
				continue;
			}
			const std::string slot = std::to_string(i);
			extra_snap_pref(snap, slot.c_str(), GET_ALIAS(ch, i));
			snap.aliases[i] = GET_ALIAS(ch, i);
		}
	}
}

/* Sincronizza UNA tabella extra del toon con la fotografia `want`:
 *  1) una SELECT (stessa transazione/connessione delle scritture);
 *  2) DELETE mirato delle chiavi presenti nel DB e non in `want`;
 *  3) INSERT ... ON DUPLICATE KEY UPDATE delle righe nuove o cambiate;
 *  le righe identiche non vengono toccate.
 * Se la SELECT fallisce (o una riga non e' interpretabile) si ricade sul vecchio
 * comportamento sicuro: DELETE totale del toon e reinserimento di tutto.
 *  - select_cols: colonne della SELECT (ordine usato da `parse`)
 *  - del_prefix : "DELETE FROM t WHERE toon_id = N AND <chiave> IN (" (la ')' la chiude la funzione)
 *  - parse      : bool(MYSQL_ROW, K&, V&)
 *  - del_item   : std::string(const K&) -> elemento della lista IN
 *  - ins_row    : std::string(const K&, const V&) -> "(toon_id, ..., valore)"  */
template <typename K, typename V, typename ParseFn, typename DelFn, typename RowFn>
void extra_sync_table(DB* db, const std::string& toon_id_str, const char* table,
					  const char* select_cols, const std::string& del_prefix,
					  const std::string& ins_prefix, const char* ins_suffix,
					  const std::map<K, V>& want, ParseFn parse, DelFn del_item, RowFn ins_row,
					  ExtraDeltaCount& cnt) {
	std::map<K, V> have;
	bool loaded = false;
	MYSQL_RES* res = nullptr;
	const std::string select_sql = std::string("SELECT ") + select_cols + " FROM " + table +
								   " WHERE toon_id = " + toon_id_str;
	if(mysql_query_select_tx(db, select_sql, res) && res) {
		loaded = true;
		MYSQL_ROW row;
		while((row = mysql_fetch_row(res)) != nullptr) {
			K k{};
			V v{};
			if(!parse(row, k, v)) {
				loaded = false;
				break;
			}
			have[k] = v;
		}
		mysql_free_result(res);
	}
	if(!loaded) {
		have.clear();
		db->execute((std::string("DELETE FROM ") + table + " WHERE toon_id = " + toon_id_str).c_str());
	}

	std::vector<std::string> dels;
	for(const auto& kv : have) {
		if(want.find(kv.first) == want.end()) {
			dels.push_back(del_item(kv.first));
		}
	}
	for(std::size_t off = 0; off < dels.size(); off += kExtraBatch) {
		const std::size_t end = std::min(off + kExtraBatch, dels.size());
		std::string sql = del_prefix;
		for(std::size_t i = off; i < end; ++i) {
			if(i > off) {
				sql.push_back(',');
			}
			sql += dels[i];
		}
		sql.push_back(')');
		db->execute(sql.c_str());
	}
	cnt.deleted += static_cast<int>(dels.size());

	std::vector<std::string> rows;
	for(const auto& kv : want) {
		const auto it = have.find(kv.first);
		if(it != have.end() && it->second == kv.second) {
			++cnt.skipped;
			continue;
		}
		rows.push_back(ins_row(kv.first, kv.second));
	}
	for(std::size_t off = 0; off < rows.size(); off += kExtraBatch) {
		const std::size_t end = std::min(off + kExtraBatch, rows.size());
		std::string sql = ins_prefix;
		for(std::size_t i = off; i < end; ++i) {
			if(i > off) {
				sql.push_back(',');
			}
			sql += rows[i];
		}
		sql += ins_suffix;
		db->execute(sql.c_str());
	}
	cnt.upserted += static_cast<int>(rows.size());
}

void extra_sync_all(DB* db, const std::string& toon_id_str, const ExtraSnapshot& snap) {
	ExtraDeltaCount c_pref;
	ExtraDeltaCount c_ach;
	ExtraDeltaCount c_ali;
	ExtraDeltaCount c_mer;

	extra_sync_table<std::string, std::string>(
		db, toon_id_str, "character_prefs", "pref_key, pref_value",
		"DELETE FROM character_prefs WHERE toon_id = " + toon_id_str + " AND pref_key IN (",
		"INSERT INTO character_prefs (toon_id, pref_key, pref_value) VALUES ",
		" ON DUPLICATE KEY UPDATE pref_value = VALUES(pref_value)", snap.prefs,
		[](MYSQL_ROW row, std::string& k, std::string& v) {
			if(!row[0] || !row[1]) {
				return false;
			}
			k = row[0];
			v = row[1];
			return true;
		},
		[](const std::string& k) { return extra_sql_literal(k.c_str()); },
		[&toon_id_str](const std::string& k, const std::string& v) {
			return "(" + toon_id_str + "," + extra_sql_literal(k.c_str()) + "," +
				   extra_sql_literal(v.c_str()) + ")";
		},
		c_pref);

	extra_sync_table<std::pair<int, int>, std::pair<int, int>>(
		db, toon_id_str, "character_achievements", "category, slot_index, value, paid_level",
		"DELETE FROM character_achievements WHERE toon_id = " + toon_id_str +
			" AND (category, slot_index) IN (",
		"INSERT INTO character_achievements (toon_id, category, slot_index, value, paid_level) VALUES ",
		" ON DUPLICATE KEY UPDATE value = VALUES(value), paid_level = VALUES(paid_level)", snap.achievements,
		[](MYSQL_ROW row, std::pair<int, int>& k, std::pair<int, int>& v) {
			return extra_parse_int(row[0], k.first) && extra_parse_int(row[1], k.second) &&
				   extra_parse_int(row[2], v.first) && extra_parse_int(row[3], v.second);
		},
		[](const std::pair<int, int>& k) {
			return "(" + std::to_string(k.first) + "," + std::to_string(k.second) + ")";
		},
		[&toon_id_str](const std::pair<int, int>& k, const std::pair<int, int>& v) {
			return "(" + toon_id_str + "," + std::to_string(k.first) + "," +
				   std::to_string(k.second) + "," + std::to_string(v.first) + "," +
				   std::to_string(v.second) + ")";
		},
		c_ach);

	extra_sync_table<int, std::string>(
		db, toon_id_str, "character_aliases", "slot, alias_text",
		"DELETE FROM character_aliases WHERE toon_id = " + toon_id_str + " AND slot IN (",
		"INSERT INTO character_aliases (toon_id, slot, alias_text) VALUES ",
		" ON DUPLICATE KEY UPDATE alias_text = VALUES(alias_text)", snap.aliases,
		[](MYSQL_ROW row, int& k, std::string& v) {
			if(!row[1]) {
				return false;
			}
			v = row[1];
			return extra_parse_int(row[0], k);
		},
		[](int k) { return std::to_string(k); },
		[&toon_id_str](int k, const std::string& v) {
			return "(" + toon_id_str + "," + std::to_string(k) + "," +
				   extra_sql_literal(v.c_str()) + ")";
		},
		c_ali);

	extra_sync_table<int, int>(
		db, toon_id_str, "character_mercy", "quest_index, value",
		"DELETE FROM character_mercy WHERE toon_id = " + toon_id_str + " AND quest_index IN (",
		"INSERT INTO character_mercy (toon_id, quest_index, value) VALUES ",
		" ON DUPLICATE KEY UPDATE value = VALUES(value)", snap.mercy,
		[](MYSQL_ROW row, int& k, int& v) {
			return extra_parse_int(row[0], k) && extra_parse_int(row[1], v);
		},
		[](int k) { return std::to_string(k); },
		[&toon_id_str](int k, int v) {
			return "(" + toon_id_str + "," + std::to_string(k) + "," + std::to_string(v) + ")";
		},
		c_mer);

	mudlog(LOG_SAVE,
		   "save_char_extra_mysql_tx: toon_id %s prefs skipped=%d upserted=%d deleted=%d "
		   "ach skipped=%d upserted=%d deleted=%d",
		   toon_id_str.c_str(), c_pref.skipped, c_pref.upserted, c_pref.deleted, c_ach.skipped,
		   c_ach.upserted, c_ach.deleted);
	mudlog(LOG_SAVE,
		   "save_char_extra_mysql_tx: toon_id %s alias skipped=%d upserted=%d deleted=%d "
		   "mercy skipped=%d upserted=%d deleted=%d",
		   toon_id_str.c_str(), c_ali.skipped, c_ali.upserted, c_ali.deleted, c_mer.skipped,
		   c_mer.upserted, c_mer.deleted);
}

} /* namespace */

/* Salvataggio incrementale: vedi extra_sync_table. Firma e transazione del
 * chiamante invariate (tutti e 3 i chiamanti hanno gia' una odb::transaction). */
void save_char_extra_mysql_tx(::odb::database* db, unsigned long long toon_id, struct char_data* ch) {
	const std::string toon_id_str = std::to_string(toon_id);
	ExtraSnapshot snap;
	extra_build_snapshot(snap, ch);
	extra_sync_all(db, toon_id_str, snap);
}

bool procarea_fatigue_load_mysql(const char* name, int& day_id, int& solo_clears,
								 int& group_clears) {
	if(name == nullptr || *name == '\0') {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return false;
	}

	DB* db = Sql::getMysql();
	const std::string sql =
		"SELECT pref_value FROM character_prefs WHERE toon_id = " + std::to_string(pg->id) +
		" AND pref_key = 'procarea_ftg' LIMIT 1";
	MYSQL_RES* res = nullptr;
	if(!extra_mysql_query(db, sql, res) || res == nullptr) {
		return false;
	}

	bool found = false;
	if(MYSQL_ROW row = mysql_fetch_row(res); row != nullptr && row[0] != nullptr) {
		int day = 0;
		int solo = 0;
		int group = 0;
		if(std::sscanf(row[0], "%d:%d:%d", &day, &solo, &group) == 3) {
			day_id = day;
			solo_clears = std::max(0, solo);
			group_clears = std::max(0, group);
			found = true;
		}
	}
	mysql_free_result(res);
	return found;
}

void procarea_fatigue_save_mysql(const char* name, int day_id, int solo_clears, int group_clears) {
	if(name == nullptr || *name == '\0') {
		return;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "procarea_fatigue_save_mysql: missing toon for %s", name);
		return;
	}

	char vbuf[48];
	std::snprintf(vbuf, sizeof(vbuf), "%d:%d:%d", day_id, std::max(0, solo_clears),
				   std::max(0, group_clears));

	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		extra_insert_pref(db, pg->id, "procarea_ftg", vbuf);
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "procarea_fatigue_save_mysql(%s): %s", name, e.what());
	}
}

bool procarea_fatigue_week_load_mysql(const char* name, int& week_id, int& solo_clears,
									  int& group_clears) {
	if(name == nullptr || *name == '\0') {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return false;
	}

	DB* db = Sql::getMysql();
	const std::string sql =
		"SELECT pref_value FROM character_prefs WHERE toon_id = " + std::to_string(pg->id) +
		" AND pref_key = 'procarea_ftg_wk' LIMIT 1";
	MYSQL_RES* res = nullptr;
	if(!extra_mysql_query(db, sql, res) || res == nullptr) {
		return false;
	}

	bool found = false;
	if(MYSQL_ROW row = mysql_fetch_row(res); row != nullptr && row[0] != nullptr) {
		int week = 0;
		int solo = 0;
		int group = 0;
		if(std::sscanf(row[0], "%d:%d:%d", &week, &solo, &group) == 3) {
			week_id = week;
			solo_clears = std::max(0, solo);
			group_clears = std::max(0, group);
			found = true;
		}
	}
	mysql_free_result(res);
	return found;
}

void procarea_fatigue_week_save_mysql(const char* name, int week_id, int solo_clears,
									  int group_clears) {
	if(name == nullptr || *name == '\0') {
		return;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "procarea_fatigue_week_save_mysql: missing toon for %s", name);
		return;
	}

	char vbuf[48];
	std::snprintf(vbuf, sizeof(vbuf), "%d:%d:%d", week_id, std::max(0, solo_clears),
				   std::max(0, group_clears));

	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		extra_insert_pref(db, pg->id, "procarea_ftg_wk", vbuf);
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "procarea_fatigue_week_save_mysql(%s): %s", name, e.what());
	}
}

bool procarea_rune_fragments_load_mysql(const char* name, int& fragments) {
	if(name == nullptr || *name == '\0') {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return false;
	}

	DB* db = Sql::getMysql();
	const std::string sql =
		"SELECT pref_value FROM character_prefs WHERE toon_id = " + std::to_string(pg->id) +
		" AND pref_key = 'procarea_rune_frg' LIMIT 1";
	MYSQL_RES* res = nullptr;
	if(!extra_mysql_query(db, sql, res) || res == nullptr) {
		return false;
	}

	bool found = false;
	if(MYSQL_ROW row = mysql_fetch_row(res); row != nullptr && row[0] != nullptr) {
		fragments = std::max(0, atoi(row[0]));
		found = true;
	}
	mysql_free_result(res);
	return found;
}

void procarea_rune_fragments_save_mysql(const char* name, int fragments) {
	if(name == nullptr || *name == '\0') {
		return;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "procarea_rune_fragments_save_mysql: missing toon for %s", name);
		return;
	}

	char vbuf[16];
	std::snprintf(vbuf, sizeof(vbuf), "%d", std::max(0, fragments));

	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		extra_insert_pref(db, pg->id, "procarea_rune_frg", vbuf);
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "procarea_rune_fragments_save_mysql(%s): %s", name, e.what());
	}
}

bool procarea_clears_totals_load_mysql(const char* name, int& solo_total, int& group_total) {
	if(name == nullptr || *name == '\0') {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return false;
	}

	DB* db = Sql::getMysql();
	const std::string sql =
		"SELECT pref_value FROM character_prefs WHERE toon_id = " + std::to_string(pg->id) +
		" AND pref_key = 'procarea_clr_tot' LIMIT 1";
	MYSQL_RES* res = nullptr;
	if(!extra_mysql_query(db, sql, res) || res == nullptr) {
		return false;
	}

	bool found = false;
	if(MYSQL_ROW row = mysql_fetch_row(res); row != nullptr && row[0] != nullptr) {
		int solo = 0;
		int group = 0;
		if(std::sscanf(row[0], "%d:%d", &solo, &group) == 2) {
			solo_total = std::max(0, solo);
			group_total = std::max(0, group);
			found = true;
		}
	}
	mysql_free_result(res);
	return found;
}

void procarea_clears_totals_save_mysql(const char* name, int solo_total, int group_total) {
	if(name == nullptr || *name == '\0') {
		return;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "procarea_clears_totals_save_mysql: missing toon for %s", name);
		return;
	}

	char vbuf[48];
	std::snprintf(vbuf, sizeof(vbuf), "%d:%d", std::max(0, solo_total),
				   std::max(0, group_total));

	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		extra_insert_pref(db, pg->id, "procarea_clr_tot", vbuf);
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "procarea_clears_totals_save_mysql(%s): %s", name, e.what());
	}
}

bool procarea_clears_month_load_mysql(const char* name, int& month_id, int& solo_clears,
									  int& group_clears) {
	if(name == nullptr || *name == '\0') {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		return false;
	}

	DB* db = Sql::getMysql();
	const std::string sql =
		"SELECT pref_value FROM character_prefs WHERE toon_id = " + std::to_string(pg->id) +
		" AND pref_key = 'procarea_clr_mo' LIMIT 1";
	MYSQL_RES* res = nullptr;
	if(!extra_mysql_query(db, sql, res) || res == nullptr) {
		return false;
	}

	bool found = false;
	if(MYSQL_ROW row = mysql_fetch_row(res); row != nullptr && row[0] != nullptr) {
		int month = 0;
		int solo = 0;
		int group = 0;
		if(std::sscanf(row[0], "%d:%d:%d", &month, &solo, &group) == 3) {
			month_id = month;
			solo_clears = std::max(0, solo);
			group_clears = std::max(0, group);
			found = true;
		}
	}
	mysql_free_result(res);
	return found;
}

void procarea_clears_month_save_mysql(const char* name, int month_id, int solo_clears,
									  int group_clears) {
	if(name == nullptr || *name == '\0') {
		return;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "procarea_clears_month_save_mysql: missing toon for %s", name);
		return;
	}

	char vbuf[48];
	std::snprintf(vbuf, sizeof(vbuf), "%d:%d:%d", month_id, std::max(0, solo_clears),
				   std::max(0, group_clears));

	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		extra_insert_pref(db, pg->id, "procarea_clr_mo", vbuf);
		t.commit();
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "procarea_clears_month_save_mysql(%s): %s", name, e.what());
	}
}

bool save_char_extra_mysql(const char* name, struct char_data* ch) {
	if(!name || !*name || !ch) {
		return false;
	}

	const toonPtr pg = Sql::getOne<toon>(toonQuery::name == std::string(name));
	if(!pg || !pg->id) {
		mudlog(LOG_SYSERR, "save_char_extra_mysql: missing toon for %s", name);
		return false;
	}

	try {
		DB* db = Sql::getMysql();
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		save_char_extra_mysql_tx(db, pg->id, ch);
		t.commit();
		return true;
	}
	catch(const odb::exception& e) {
		mudlog(LOG_SYSERR, "save_char_extra_mysql: %s", e.what());
		return false;
	}
}
#endif /* USE_MYSQL */


void obj_store_to_room(int room, struct obj_file_u* st) {
	struct obj_data* obj = NULL;
	struct obj_data* in_obj[ 64 ];
	struct obj_data* last_obj = NULL;
	int tmp_cur_depth = 0;
	int i, j;


	for(i = 0; i < st->number; i++) {
		if(st->objects[ i ].item_number <= 0) {
			continue;
		}
		obj = object_instance_load_stored(st->objects[ i ].item_number, 0);
		if(obj == nullptr) {
			continue;
		}
#if USE_MYSQL
		if(obj->db_instance_id == 0)
#endif
		{
			obj->obj_flags.value[ 0 ] = st->objects[ i ].value[ 0 ];
			obj->obj_flags.value[ 1 ] = st->objects[ i ].value[ 1 ];
			obj->obj_flags.value[ 2 ] = st->objects[ i ].value[ 2 ];
			obj->obj_flags.value[ 3 ] = st->objects[ i ].value[ 3 ];
			obj->obj_flags.extra_flags = st->objects[ i ].extra_flags;
            obj->obj_flags.extra_flags2 = st->objects[ i ].extra_flags2;
			obj->obj_flags.weight       = st->objects[ i ].weight;
			obj->obj_flags.timer        = st->objects[ i ].timer;
			obj->obj_flags.bitvector    = st->objects[ i ].bitvector;

			if(obj->name) {
				free(obj->name);
			}
			if(obj->short_description) {
				free(obj->short_description);
			}
			if(obj->description) {
				free(obj->description);
			}

			obj->name = (char*)malloc(strlen(st->objects[ i ].name) + 1);
			obj->short_description = (char*)malloc(strlen(st->objects[ i ].sd) +
												   1);
			obj->description = (char*)malloc(strlen(st->objects[ i ].desc) + 1);

			strcpy(obj->name, st->objects[ i ].name);
			strcpy(obj->short_description, st->objects[ i ].sd);
			strcpy(obj->description, st->objects[ i ].desc);

			hydrate_personal_owner_from_ed(obj, true);

			for(j = 0; j < MAX_OBJ_AFFECT; j++) {
				obj->affected[ j ] = st->objects[ i ].affected[ j ];
			}
		}

			(void)achie_reward_remap_obj(obj);

			/* item restoring */
			if(st->objects[i].depth > 60) {
				mudlog(LOG_SYSERR, "Object have depth >60 in obj_store_to_room.\r\n");
				st->objects[i].depth = 0;
			}
			if(st->objects[i].depth > tmp_cur_depth) {
				if(st->objects[i].depth != tmp_cur_depth + 1) {
					mudlog(LOG_SYSERR, "weird! object depth changed from %d to %d",
						   tmp_cur_depth, st->objects[i].depth);
				}
				in_obj[ tmp_cur_depth ] = last_obj;
				tmp_cur_depth++;
			}
			else if(st->objects[i].depth < tmp_cur_depth) {
				tmp_cur_depth--;
			}
			if(tmp_cur_depth) {
				obj_to_obj(obj, in_obj[ tmp_cur_depth - 1 ]);
			}
			else {
				obj_to_room2(obj, room);
			}
			last_obj = obj;
	}
}

void load_room_objs(int room) {
	FILE* fl;
	struct obj_file_u st;
	char buf[200];

	snprintf(buf, sizeof(buf)-1, "world/%d", room);
	mudlog(LOG_CHECK,"loading saved room: %s",buf);

	if((fl = fopen(buf, "r+b")) != NULL) {
		rewind(fl);

		if(ReadObjs(fl, &st)) {
			obj_store_to_room(room, &st);
		}

		fclose(fl);
		/*save_room( room );*/
	}
}

void save_room(int room) {
	struct obj_file_u st;
	struct obj_data* obj;
	struct room_data* rm = 0;
	char buf[255];
	FILE* f1 = 0;

	rm = real_roomp(room);

	obj = rm->contents;
	snprintf(buf, sizeof(buf)-1, "world/%d", room);
	st.number = 0;

	if(obj) {
		f1 = fopen(buf, "w");

		if(f1) {
			rewind(f1);
			obj_to_store(obj, &st, NULL, 0);

			if(st.number > 50) {
				st.number = 50;
			}

			snprintf(buf, sizeof(buf)-1, "Room %d", room);
			strcpy(st.owner, buf);
			st.gold_left = 0;
			st.total_cost = 0;
			st.last_update = 0;
			st.minimum_stay = 0;
			WriteObjs(f1, &st);
			fclose(f1);
		}
	}
}

bool IsQuestItem(struct obj_data* obj)
{
	int i, j, iVNum;

	iVNum = (obj->item_number >= 0) ? obj_index[obj->item_number].iVNum : 0;

	for (j = 0; j < MAX_QUEST_ACHIE; j++)
	{
		for(i = 0; QuestNebbie[j][i].quest_item != -1; i++)
		{
			if(iVNum == QuestNebbie[j][i].quest_item || obj->char_vnum == QuestNebbie[j][i].quest_item)
			{
				if(KnownObjQuest[j].known[i] != TRUE)
				{
					KnownObjQuest[j].known[i] = TRUE;
				}
				return TRUE;
			}
		}
	}
	return FALSE;
}

} // namespace Alarmud
