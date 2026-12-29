/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* account.hpp - ODB persistence model for nebbie database tables.
 *
 * Schema reference: nebbie_stru.sql
 * */
#ifndef SRC_ODB_ACCOUNT_HPP_
#define SRC_ODB_ACCOUNT_HPP_

#include <cstddef>
#include <ctime>
#include <string>

#include <boost/date_time/posix_time/conversion.hpp>
#include <boost/date_time/posix_time/posix_time_types.hpp>
#include <odb/core.hxx>
#include <odb/nullable.hxx>

namespace Alarmud {

enum class inventory_deleted_for {
  DEATH,
  RENT_EXPIRED,
  NUKE,
  TRAP,
  MANUAL,
  SCRAP
};

/** Soft-delete su character_inventory_overflow (claim / scadenza 7g / …). */
enum class overflow_deleted_for {
  CLAIMED,
  OVERFLOW_EXPIRE,
  NUKE,
  MANUAL,
  SCRAP
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_achievements_key {
  unsigned long long toon_id;
  unsigned char category;
  unsigned short slot_index;
};

class character_achievements {
public:
  character_achievements_key key;
  int value;
  signed char paid_level; /* -1 = da inizializzare */
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_affects_key {
  unsigned long long toon_id;
  unsigned char slot;
};

class character_affects {
public:
  character_affects_key key;
  short type;
  short duration;
  int modifier;
  int location;
  int bitvector;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_aliases_key {
  unsigned long long toon_id;
  unsigned char slot;
};

class character_aliases {
public:
  character_aliases_key key;
  std::string alias_text;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_classes_key {
  unsigned long long toon_id;
  unsigned char class_index;
};

class character_classes {
public:
  character_classes_key key;
  unsigned char level;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_level_hp_key {
  unsigned long long toon_id;
  unsigned char class_index;
  unsigned char level;
};

/* HP guadagnati per (classe, livello); righe sopra il livello attuale = livelli persi. */
class character_level_hp {
public:
  character_level_hp_key key;
  short hp;
  short base_hp;
};

class character_core {
public:
  unsigned long long toon_id;
  odb::nullable<std::string> description;
  int class_primary;
  unsigned char sex;
  int race;
  unsigned int birth;
  int played;
  unsigned int last_logon;
  unsigned int weight;
  unsigned int height;
  short hometown;
  bool talks_0;
  bool talks_1;
  bool talks_2;
  int speaks;
  int user_flags;
  int extra_flags;
  int age_modifier;
  std::string authcode;
  short wimpy_level;
  int load_room; /* vnum vero (il .dat resta sh_int codificato) */
  int start_room;
  unsigned char spells_to_learn;
  int alignment;
  unsigned int act;
  unsigned int affected_by;
  unsigned int affected_by2;
  signed char condition_drunk;
  signed char condition_full;
  signed char condition_thirst;
  short save_throw_0;
  short save_throw_1;
  short save_throw_2;
  short save_throw_3;
  short save_throw_4;
  short save_throw_5;
  short save_throw_6;
  short save_throw_7;
  int combat_view; /* COMBAT per categoria (combat_view.hpp); model v15 */
  boost::posix_time::ptime updated_at;
};

class character_death_snapshot {
public:
  unsigned long long toon_id;
  int saved_exp;
  unsigned int saved_at;
  boost::posix_time::ptime updated_at;
};

/**
 * Fotografia del pg a ogni morte (refund nome death N pg): una riga per morte.
 * died_at = deleted_on degli oggetti DEATH della stessa morte.
 * levels_*: "classe=livello;..."; stats_*: "colonna=valore;..."
 * (character_stats + spells_to_learn). Accesso runtime via SQL in db.cpp.
 */
class character_death_history {
public:
  unsigned long long id;
  unsigned long long toon_id;
  boost::posix_time::ptime died_at;
  std::string killer;
  int killed_by_type;
  int room;
  long long exp_before;
  odb::nullable<long long> exp_after;
  int runes_before;
  odb::nullable<int> runes_after;
  std::string levels_before;
  odb::nullable<std::string> levels_after;
  std::string stats_before;
  odb::nullable<std::string> stats_after;
  odb::nullable<std::string> level_hp;
  /** Resistenze editpool prima della morte: "bit:edit:over;..." (accesso SQL). */
  odb::nullable<std::string> resist_before;
  odb::nullable<boost::posix_time::ptime> pg_restored_at;
  odb::nullable<std::string> pg_restored_by;
};

class character_inventory {
public:
  unsigned long long id;
  unsigned long long toon_id;
  unsigned short list_index;
  unsigned int item_number;
  int value0;
  int value1;
  int value2;
  int value3;
  int extra_flags;
  int extra_flags2;
  int weight;
  int timer;
  unsigned int bitvector;
  std::string obj_name;
  std::string short_desc;
  std::string description;
  unsigned char wear_pos;
  unsigned char depth;
  odb::nullable<unsigned long long> parent_inventory_id;
  /** FK object_instance.id; null = legacy (solo item_number / edit vnum). */
  odb::nullable<unsigned long long> instance_id;
  /** Wear flags se diversi dal prototipo; -1 = quelli del prototipo (model v15). */
  int wear_flags;
  bool deleted;
  odb::nullable<boost::posix_time::ptime> deleted_on;
  odb::nullable<inventory_deleted_for> deleted_for;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_inventory_affect_key {
  unsigned long long inventory_id;
  unsigned char affect_slot;
};

class character_inventory_affect {
public:
  character_inventory_affect_key key;
  short location;
  int modifier;
};

/**
 * Eccesso inventorio oltre MAX_OBJ_SAVE (LD/forcerent/checkpoint).
 * Stesso payload di character_inventory; claim/expire via soft-delete.
 */
class character_inventory_overflow {
public:
  unsigned long long id;
  unsigned long long toon_id;
  unsigned short list_index;
  unsigned int item_number;
  int value0;
  int value1;
  int value2;
  int value3;
  int extra_flags;
  int extra_flags2;
  int weight;
  int timer;
  unsigned int bitvector;
  /** Persistiti al deposito: fee claim senza dipendere da obj_index[].data lazy. -1 = sconosciuto. */
  short type_flag;
  int cost;
  std::string obj_name;
  std::string short_desc;
  std::string description;
  unsigned char wear_pos;
  unsigned char depth;
  odb::nullable<unsigned long long> parent_overflow_id;
  odb::nullable<unsigned long long> instance_id;
  boost::posix_time::ptime created_on;
  bool deleted;
  odb::nullable<boost::posix_time::ptime> deleted_on;
  odb::nullable<overflow_deleted_for> deleted_for;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_inventory_overflow_affect_key {
  unsigned long long overflow_id;
  unsigned char affect_slot;
};

class character_inventory_overflow_affect {
public:
  character_inventory_overflow_affect_key key;
  short location;
  int modifier;
};

/** Eq editato senza vnum mondo 34k: prototipo base + override. */
class object_instance {
public:
  unsigned long long id;
  unsigned int base_vnum;
  odb::nullable<unsigned int> char_vnum;
  unsigned char type_flag;
  unsigned int wear_flags;
  int extra_flags;
  int extra_flags2;
  int weight;
  int cost;
  int cost_per_day;
  int timer;
  unsigned int bitvector;
  int value0;
  int value1;
  int value2;
  int value3;
  std::string obj_name;
  std::string short_desc;
  std::string description;
  odb::nullable<std::string> action_desc;
  odb::nullable<unsigned long long> owner_toon_id;
  odb::nullable<std::string> owner_name;
  odb::nullable<unsigned long long> created_by_toon_id;
  odb::nullable<std::string> created_by_name;
  odb::nullable<unsigned long long> updated_by_toon_id;
  odb::nullable<std::string> updated_by_name;
  odb::nullable<unsigned int> legacy_edit_vnum;
  /** Origine edit: procarea_loot, god_edit, clan_symbol, … (null = legacy). */
  odb::nullable<std::string> source;
  /** Polvere achievement (APPLY pool); non accreditata come edit. */
  short dust_hp;
  short dust_mana;
  short dust_move;
  short dust_hp_regen;
  short dust_mana_regen;
  short dust_move_regen;
  short dust_spellfail;
  bool deleted;
  odb::nullable<boost::posix_time::ptime> deleted_on;
  boost::posix_time::ptime created_at;
  boost::posix_time::ptime updated_at;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct object_instance_affect_key {
  unsigned long long instance_id;
  unsigned char affect_slot;
};

class object_instance_affect {
public:
  object_instance_affect_key key;
  short location;
  int modifier;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct object_instance_extradesc_key {
  unsigned long long instance_id;
  unsigned char slot;
};

/** Extra description (blocchi E) per-instance; non quelle del proto. */
class object_instance_extradesc {
public:
  object_instance_extradesc_key key;
  std::string keyword;
  std::string description;
};

/** Storico modifiche istanza (leggere sempre l'ultima per at DESC). */
class object_instance_event {
public:
  unsigned long long id;
  unsigned long long instance_id;
  boost::posix_time::ptime at;
  odb::nullable<unsigned long long> actor_toon_id;
  odb::nullable<std::string> actor_name;
  std::string kind;
  odb::nullable<std::string> note;
  /** Diff strutturato (create/update); TEXT. Preferito in show history. */
  odb::nullable<std::string> detail;
};

/**
 * Audit perdita oggetti dal PG (drop/steal/junk/…; kind stringa aperta).
 * Non e' inventorio: solo storico. Indice (toon_id, at).
 */
class character_item_loss {
public:
  unsigned long long id;
  boost::posix_time::ptime at;
  unsigned long long toon_id;
  /** Snapshot nome al momento della perdita (query senza join). */
  odb::nullable<std::string> toon_name;
  std::string kind;
  unsigned int item_number;
  odb::nullable<unsigned long long> instance_id;
  std::string short_desc;
  odb::nullable<long long> room_vnum;
  odb::nullable<std::string> detail;
};

/**
 * Storico modifiche all'edit pool del PG (character_stats: campi edit_ e overedit_).
 * Append-only, nessuna FK su toon (sopravvive al nuke). Indici (toon_id, at)
 * e (kind, at).
 */
class edit_pool_event {
public:
  unsigned long long id;
  boost::posix_time::ptime at;
  unsigned long long toon_id;
  /** Snapshot nome al momento dell'evento (query senza join). */
  odb::nullable<std::string> toon_name;
  odb::nullable<unsigned long long> actor_toon_id;
  odb::nullable<std::string> actor_name;
  std::string kind;
  odb::nullable<std::string> note;
  /** Snapshot before/after dei 12 campi (tag hit=/mana=/… edit/over). TEXT. */
  odb::nullable<std::string> detail;
};

/* ---- Cassette (vault*): listino + deposito vnum/qty; accesso via raw SQL. ---- */

#ifdef ODB_COMPILER
#pragma db value
#endif
struct vault_plan_key {
  unsigned char scope;
  unsigned char tier;
};

class vault_plan {
public:
  vault_plan_key key;
  int capacity;
  long long price_once;
  long long rent_month;
  long long price_buy;
  long long fee_month;
  int runes_once;
  int runes_buy;
  long long deposit_fee;
};

class vault {
public:
  unsigned long long id;
  unsigned char scope;
  unsigned long long owner_id;
  odb::nullable<unsigned long long> toon_id;
  odb::nullable<unsigned long long> user_id;
  unsigned char tier;
  unsigned char pay_mode;
  odb::nullable<boost::posix_time::ptime> paid_until;
  boost::posix_time::ptime created_at;
  boost::posix_time::ptime updated_at;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct vault_item_key {
  unsigned long long vault_id;
  unsigned int item_number;
};

class vault_item {
public:
  vault_item_key key;
  int quantity;
  boost::posix_time::ptime updated_at;
};

class vault_log {
public:
  unsigned long long id;
  unsigned long long vault_id;
  unsigned long long toon_id;
  unsigned int item_number;
  int quantity;
  std::string action;
  long long amount;
  boost::posix_time::ptime at;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_mercy_key {
  unsigned long long toon_id;
  unsigned short quest_index;
};

class character_mercy {
public:
  character_mercy_key key;
  int value;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_prefs_key {
  unsigned long long toon_id;
  std::string pref_key;
};

class character_prefs {
public:
  character_prefs_key key;
  std::string pref_value;
};

/** Config densita'/premi Dimensione Effimera (chiave/valore, WIZ + boot). */
class procarea_balance {
public:
  std::string conf_key;
  std::string conf_value;
  boost::posix_time::ptime updated_at;
};

/** Config dispel / spellpower seconda chance (chiave/valore, WIZ + boot). Schema 15. */
class spell_balance {
public:
  std::string conf_key;
  std::string conf_value;
  boost::posix_time::ptime updated_at;
};

/** Listino unico edit (oggetti + PG). Schema 15, tabella edit_listino. */
class edit_listino {
public:
  std::string code;
  std::string label;
  std::string category;
  long long xp;
  int rune_num;
  int rune_den;
  short sign;
  int cap_obj;
  int step;
  unsigned char on_obj;
  unsigned char on_pc;
  int cap_pc;
  std::string cap_group;
  int over_cap;
  int over_step;
  int over_rune;
  long long over_xp;
  long long over_gold;
  int over_inc_pct;
  int apply_loc;
  unsigned long long apply_bit;
  short resist_equiv;
  std::string resist_code;
  short buy_step;
  unsigned char enabled;
  unsigned char mud_supported;
  boost::posix_time::ptime updated_at;
};

/** Regole globali del listino unico (frazioni num/den). Schema 15. */
class edit_listino_rules {
public:
  std::string conf_key;
  int num;
  int den;
  boost::posix_time::ptime updated_at;
};

/** Etichette dei gruppi di cap (es. dam_sp). Schema 15. */
class edit_listino_cap_group {
public:
  std::string code;
  std::string label;
  boost::posix_time::ptime updated_at;
};

/** Prezzi derent/disincanta (chiave/valore, WIZ + boot). Schema 15. */
class service_balance {
public:
  std::string conf_key;
  std::string conf_value;
  boost::posix_time::ptime updated_at;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_quest_progress_key {
  unsigned long long toon_id;
  unsigned short quest_index;
  unsigned char mob_slot;
};

class character_quest_progress {
public:
  character_quest_progress_key key;
  int mob_vnum;
};

class character_rent {
public:
  unsigned long long toon_id;
  int gold_left;
  int total_cost;
  unsigned int last_update;
  int minimum_stay;
  int object_count;
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_resistance_key {
  unsigned long long toon_id;
  unsigned int damage_type;
};

class character_resistance {
public:
  character_resistance_key key;
  short edit_value;     /* editpool PG */
  short overedit_value; /* editpool PG, over */
};

#ifdef ODB_COMPILER
#pragma db value
#endif
struct character_skills_key {
  unsigned long long toon_id;
  unsigned short skill_id;
};

class character_skills {
public:
  character_skills_key key;
  unsigned char learned;
  signed char flags;
  signed char special;
  signed char nummem;
};

class character_stats {
public:
  unsigned long long toon_id;
  signed char str;
  signed char str_add;
  signed char intel;
  signed char wis;
  signed char dex;
  signed char con;
  signed char chr;
  signed char extra;
  signed char extra2;
  short mana;
  short max_mana;
  unsigned char mana_gain;
  short hit;
  short max_hit;
  unsigned char hit_gain;
  short move;
  short max_move;
  unsigned char move_gain;
  unsigned short p_rune_dei;
  short points_extra1;
  short points_extra2;
  unsigned char points_extra3;
  short armor;
  int gold;
  int bank_gold;
  int exp;
  int true_exp;
  int extra_dual;
  signed char hitroll;
  signed char damroll;
  signed char libero;
  unsigned int odb_migration_probe;
  short edit_hp;
  short edit_mana;
  short edit_move;
  short edit_hp_regen;
  short edit_mana_regen;
  short edit_move_regen;
  short overedit_hp;
  short overedit_mana;
  short overedit_move;
  short overedit_hp_regen;
  short overedit_mana_regen;
  short overedit_move_regen;
  short edit_spellfail;
  short overedit_spellfail;
  short overedit_dispel_bonus;
  unsigned char edit_pool_migrated;
};

class registered {
public:
  std::string name;
  odb::nullable<std::string> realname;
  odb::nullable<std::string> god;
  odb::nullable<std::string> email1;
  odb::nullable<std::string> email2;
  odb::nullable<std::string> note;
};

class toonExtra {
public:
  unsigned long long id;
  std::string field;
  std::string value;
};

class toonRent {
public:
  unsigned long long id;
  unsigned long long vnum;
  std::string effects;
  bool bank;
};

class toon {
public:
  toon()
      : id(0), name(""), password(""), title(""), level(0),
        lastlogin(boost::posix_time::not_a_date_time), lasthost(""),
        owner_id(0), migrated_at(), schema_version(0) {}

  toon(const char *name, const char *password = "invalid",
       const char *title = "")
      : id(0), name(name), password(password), title(title), level(0),
        lastlogin(boost::posix_time::not_a_date_time), lasthost(""),
        owner_id(0), migrated_at(), schema_version(0) {}

  unsigned long long id;
  std::string name;
  std::string password;
  std::string title;
  unsigned short level;
  boost::posix_time::ptime lastlogin;
  std::string lasthost;
  unsigned long long owner_id;
  /** Cutover gate - colonne su MySQL, non mappate ODB (vedi toon_migration +
   * nebbie_stru.sql). */
  odb::nullable<boost::posix_time::ptime> migrated_at;
  unsigned short schema_version;
};

class toon_nuke_blacklist {
public:
  unsigned long long id;
  unsigned long long toon_id;
  std::string toon_name;
  boost::posix_time::ptime nuked_at;
  std::string nuked_by;
};

/* Storico rinomine PG (comando rename). */
class toon_name_history {
public:
  unsigned long long id;
  unsigned long long toon_id;
  std::string old_name;
  std::string new_name;
  boost::posix_time::ptime renamed_at;
  odb::nullable<std::string> renamed_by;
};

/* user.ptr: accesso devel (devaccess). TINYINT, non solo 0/1. */
namespace DevAccess {
constexpr unsigned char Never = 0;   /* mai autorizzato */
constexpr unsigned char On = 1;      /* attualmente abilitato */
constexpr unsigned char Revoked = 2; /* disabilitato ma era ON */
} /* namespace DevAccess */

class user {
public:
  unsigned long long id;
  std::string nickname;
  std::string email;
  boost::posix_time::ptime registered;
  std::string password;
  unsigned short level;
  odb::nullable<std::string> backup_email;
  unsigned char ptr;
  std::string choosen;
  bool authorized;

  user()
      : id(0), nickname(""), email(""),
        registered(boost::posix_time::from_time_t(time(nullptr))), password(""),
        level(0), backup_email(), ptr(DevAccess::Never), choosen(""),
        authorized(false) {}

  user(const std::string &nickname, const std::string &email,
       const std::string &password = "")
      : id(0), nickname(nickname), email(email),
        registered(boost::posix_time::from_time_t(time(nullptr))),
        password(password), level(0), backup_email(), ptr(DevAccess::Never),
        choosen(""), authorized(false) {}
};

#ifdef ODB_COMPILER
#pragma db view object(user)
#endif
class userCount {
public:
#ifdef ODB_COMPILER
#pragma db column("count(" + user::id + ")")
#endif
  std::size_t count;
};

class legacy {
public:
  std::string name;
  std::string realname;
  std::string email1;
  std::string email2;
};

#ifdef ODB_COMPILER
#pragma db view type("v_character_summary")
#endif
class v_character_summary {
public:
  unsigned long long toon_id;
  std::string toon_name;
  unsigned long long account_id;
  std::string account_email;
  std::string title;
  unsigned short toon_best_level;
  int race;
  int alignment;
  short hit;
  short max_hit;
  int gold;
  int exp;
};

#ifdef ODB_COMPILER
#pragma db model version(1, 1, closed)
#pragma db model version(1, 2, closed)
#pragma db model version(1, 3, closed)
#pragma db model version(1, 4, closed)
#pragma db model version(1, 5, closed)
#pragma db model version(1, 6, closed)
#pragma db model version(1, 7, closed)
#pragma db model version(1, 8, closed)
#pragma db model version(1, 9, closed)
#pragma db model version(1, 10, closed)
#pragma db model version(1, 11, closed)
#pragma db model version(1, 12, closed)
#pragma db model version(1, 13, closed)
#pragma db model version(1, 14, closed)
#pragma db model version(1, 15, closed)
#pragma db model version(1, 16, closed)
#pragma db model version(1, 17, open)

#pragma db object(character_achievements) session(false)
#pragma db member(character_achievements::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_achievements_key::toon_id) not_null
#pragma db member(character_achievements_key::category) not_null
#pragma db member(character_achievements_key::slot_index) not_null
#pragma db member(character_achievements::value) not_null default(0)
#pragma db member(character_achievements::paid_level) not_null default(-1)

#pragma db object(character_affects) session(false)
#pragma db member(character_affects::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_affects_key::toon_id) not_null
#pragma db member(character_affects_key::slot) not_null
#pragma db member(character_affects::type) not_null default(0)
#pragma db member(character_affects::duration) not_null default(0)
#pragma db member(character_affects::modifier) not_null default(0)
#pragma db member(character_affects::location) not_null default(0)
#pragma db member(character_affects::bitvector) not_null default(0)

#pragma db object(character_aliases) session(false)
#pragma db member(character_aliases::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_aliases_key::toon_id) not_null
#pragma db member(character_aliases_key::slot) not_null
#pragma db member(character_aliases::alias_text) type("varchar(512)") not_null

#pragma db object(character_classes) session(false)
#pragma db member(character_classes::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_classes_key::toon_id) not_null
#pragma db member(character_classes_key::class_index) not_null
#pragma db member(character_classes::level) not_null default(0)

#pragma db object(character_level_hp) session(false)
#pragma db member(character_level_hp::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_level_hp_key::toon_id) not_null
#pragma db member(character_level_hp_key::class_index) not_null
#pragma db member(character_level_hp_key::level) not_null
#pragma db member(character_level_hp::hp) not_null default(0)
#pragma db member(character_level_hp::base_hp) not_null default(0)

#pragma db object(character_core) session(false)
#pragma db member(character_core::toon_id) id not_null
#pragma db member(character_core::description) type("varchar(240)") null
#pragma db member(character_core::class_primary) not_null default(0)
#pragma db member(character_core::sex) not_null default(0)
#pragma db member(character_core::race) not_null default(0)
#pragma db member(character_core::birth) not_null default(0)
#pragma db member(character_core::played) not_null default(0)
#pragma db member(character_core::last_logon) not_null default(0)
#pragma db member(character_core::weight) not_null default(0)
#pragma db member(character_core::height) not_null default(0)
#pragma db member(character_core::hometown) not_null default(0)
#pragma db member(character_core::talks_0) not_null default(0)
#pragma db member(character_core::talks_1) not_null default(0)
#pragma db member(character_core::talks_2) not_null default(0)
#pragma db member(character_core::speaks) not_null default(0)
#pragma db member(character_core::user_flags) not_null default(0)
#pragma db member(character_core::extra_flags) not_null default(0)
#pragma db member(character_core::age_modifier) not_null default(0)
#pragma db member(character_core::authcode) type("varchar(7)")                 \
    not_null default("")
#pragma db member(character_core::wimpy_level) not_null default(0)
#pragma db member(character_core::load_room) not_null default(0)
#pragma db member(character_core::start_room) not_null default(0)
#pragma db member(character_core::spells_to_learn) not_null default(0)
#pragma db member(character_core::alignment) not_null default(0)
#pragma db member(character_core::act) not_null default(0)
#pragma db member(character_core::affected_by) not_null default(0)
#pragma db member(character_core::affected_by2) not_null default(0)
#pragma db member(character_core::condition_drunk) not_null default(0)
#pragma db member(character_core::condition_full) not_null default(0)
#pragma db member(character_core::condition_thirst) not_null default(0)
#pragma db member(character_core::save_throw_0) not_null default(0)
#pragma db member(character_core::save_throw_1) not_null default(0)
#pragma db member(character_core::save_throw_2) not_null default(0)
#pragma db member(character_core::save_throw_3) not_null default(0)
#pragma db member(character_core::save_throw_4) not_null default(0)
#pragma db member(character_core::save_throw_5) not_null default(0)
#pragma db member(character_core::save_throw_6) not_null default(0)
#pragma db member(character_core::save_throw_7) not_null default(0)
#pragma db member(character_core::combat_view) not_null default(0)
#pragma db member(character_core::updated_at) type("TIMESTAMP") not_null

#pragma db object(character_death_snapshot) session(false)
#pragma db member(character_death_snapshot::toon_id) id not_null
#pragma db member(character_death_snapshot::saved_exp) not_null
#pragma db member(character_death_snapshot::saved_at) not_null
#pragma db member(character_death_snapshot::updated_at) type("DATETIME")       \
    not_null

#pragma db object(character_death_history) session(false)
#pragma db member(character_death_history::id) id auto
#pragma db member(character_death_history::toon_id) not_null
#pragma db member(character_death_history::died_at) type("DATETIME") not_null
#pragma db member(character_death_history::killer) type("varchar(128)")        \
    not_null default("")
#pragma db member(character_death_history::killed_by_type) not_null default(0)
#pragma db member(character_death_history::room) not_null default(0)
#pragma db member(character_death_history::exp_before) not_null default(0)
#pragma db member(character_death_history::exp_after) null
#pragma db member(character_death_history::runes_before) not_null default(0)
#pragma db member(character_death_history::runes_after) null
#pragma db member(character_death_history::levels_before) type("varchar(128)") \
    not_null default("")
#pragma db member(character_death_history::levels_after) type("varchar(128)")  \
    null
#pragma db member(character_death_history::stats_before) type("TEXT") not_null
#pragma db member(character_death_history::stats_after) type("TEXT") null
#pragma db member(character_death_history::level_hp) type("TEXT") null
#pragma db member(character_death_history::resist_before) type("TEXT") null
#pragma db member(character_death_history::pg_restored_at) type("DATETIME")    \
    null
#pragma db member(character_death_history::pg_restored_by) type("varchar(32)") \
    null
#pragma db index(character_death_history::"idx_death_history_toon_died")      \
    members(toon_id, died_at)

#pragma db object(character_inventory) session(false)
#pragma db member(character_inventory::id) id auto
#pragma db member(character_inventory::toon_id) not_null index
#pragma db member(character_inventory::list_index) not_null
#pragma db member(character_inventory::item_number) not_null default(0)
#pragma db member(character_inventory::value0) not_null default(0)
#pragma db member(character_inventory::value1) not_null default(0)
#pragma db member(character_inventory::value2) not_null default(0)
#pragma db member(character_inventory::value3) not_null default(0)
#pragma db member(character_inventory::extra_flags) not_null default(0)
#pragma db member(character_inventory::extra_flags2) not_null default(0)
#pragma db member(character_inventory::weight) not_null default(0)
#pragma db member(character_inventory::timer) not_null default(0)
#pragma db member(character_inventory::bitvector) not_null default(0)
#pragma db member(character_inventory::obj_name) type("varchar(128)")          \
    not_null default("")
#pragma db member(character_inventory::short_desc) type("varchar(128)")        \
    not_null default("")
#pragma db member(character_inventory::description) type("varchar(256)")       \
    not_null default("")
#pragma db member(character_inventory::wear_pos) not_null default(0)
#pragma db member(character_inventory::depth) not_null default(0)
#pragma db member(character_inventory::parent_inventory_id) null index
#pragma db member(character_inventory::instance_id) null
#pragma db member(character_inventory::wear_flags) not_null default(-1)
#pragma db member(character_inventory::deleted) not_null default(0)
#pragma db member(character_inventory::deleted_on) type("DATETIME") null
#pragma db member(character_inventory::deleted_for)                            \
    type("ENUM('DEATH','RENT_EXPIRED','NUKE','TRAP','MANUAL','SCRAP')") null
#pragma db index(character_inventory::"idx_inventory_parent")               \
    members(parent_inventory_id)
#pragma db index(character_inventory::"idx_inventory_instance")                \
    members(instance_id)
#pragma db index(character_inventory::"idx_inventory_toon_active")             \
    members(toon_id, deleted, list_index)
#pragma db index(character_inventory::"idx_inventory_toon_deleted_on")         \
    members(toon_id, deleted_on)
#pragma db index(character_inventory::"idx_inventory_toon_deleted_for")        \
    members(toon_id, deleted_for)

#pragma db object(character_inventory_affect) session(false)
#pragma db member(character_inventory_affect::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_inventory_affect_key::inventory_id) not_null
#pragma db member(character_inventory_affect_key::affect_slot) not_null
#pragma db member(character_inventory_affect::location) not_null default(0)
#pragma db member(character_inventory_affect::modifier) not_null default(0)

#pragma db object(character_inventory_overflow) session(false)
#pragma db member(character_inventory_overflow::id) id auto
#pragma db member(character_inventory_overflow::toon_id) not_null index
#pragma db member(character_inventory_overflow::list_index) not_null default(0)
#pragma db member(character_inventory_overflow::item_number) not_null default(0)
#pragma db member(character_inventory_overflow::value0) not_null default(0)
#pragma db member(character_inventory_overflow::value1) not_null default(0)
#pragma db member(character_inventory_overflow::value2) not_null default(0)
#pragma db member(character_inventory_overflow::value3) not_null default(0)
#pragma db member(character_inventory_overflow::extra_flags) not_null default(0)
#pragma db member(character_inventory_overflow::extra_flags2) not_null default(0)
#pragma db member(character_inventory_overflow::weight) not_null default(0)
#pragma db member(character_inventory_overflow::timer) not_null default(0)
#pragma db member(character_inventory_overflow::bitvector) not_null default(0)
#pragma db member(character_inventory_overflow::type_flag) not_null default(-1)
#pragma db member(character_inventory_overflow::cost) not_null default(0)
#pragma db member(character_inventory_overflow::obj_name) type("varchar(128)") \
    not_null default("")
#pragma db member(character_inventory_overflow::short_desc) type("varchar(128)") \
    not_null default("")
#pragma db member(character_inventory_overflow::description) type("varchar(256)") \
    not_null default("")
#pragma db member(character_inventory_overflow::wear_pos) not_null default(0)
#pragma db member(character_inventory_overflow::depth) not_null default(0)
#pragma db member(character_inventory_overflow::parent_overflow_id) null index
#pragma db member(character_inventory_overflow::instance_id) null
#pragma db member(character_inventory_overflow::created_on) type("DATETIME") not_null
#pragma db member(character_inventory_overflow::deleted) not_null default(0)
#pragma db member(character_inventory_overflow::deleted_on) type("DATETIME") null
#pragma db member(character_inventory_overflow::deleted_for)                  \
    type("ENUM('CLAIMED','OVERFLOW_EXPIRE','NUKE','MANUAL','SCRAP')") null
#pragma db index(character_inventory_overflow::"idx_overflow_toon_active")    \
    members(toon_id, deleted, list_index)
#pragma db index(character_inventory_overflow::"idx_overflow_toon_created")   \
    members(toon_id, created_on)
#pragma db index(character_inventory_overflow::"idx_overflow_instance")       \
    members(instance_id)
#pragma db index(character_inventory_overflow::"idx_overflow_parent")         \
    members(parent_overflow_id)

#pragma db object(character_inventory_overflow_affect) session(false)
#pragma db member(character_inventory_overflow_affect::key) id column("")
#pragma db member(character_inventory_overflow_affect_key::overflow_id) not_null
#pragma db member(character_inventory_overflow_affect_key::affect_slot) not_null
#pragma db member(character_inventory_overflow_affect::location) not_null default(0)
#pragma db member(character_inventory_overflow_affect::modifier) not_null default(0)

#pragma db object(object_instance) session(false)
#pragma db member(object_instance::id) id auto
#pragma db member(object_instance::base_vnum) not_null
#pragma db member(object_instance::char_vnum) null
#pragma db member(object_instance::type_flag) not_null default(0)
#pragma db member(object_instance::wear_flags) not_null default(0)
#pragma db member(object_instance::extra_flags) not_null default(0)
#pragma db member(object_instance::extra_flags2) not_null default(0)
#pragma db member(object_instance::weight) not_null default(0)
#pragma db member(object_instance::cost) not_null default(0)
#pragma db member(object_instance::cost_per_day) not_null default(0)
#pragma db member(object_instance::timer) not_null default(0)
#pragma db member(object_instance::bitvector) not_null default(0)
#pragma db member(object_instance::value0) not_null default(0)
#pragma db member(object_instance::value1) not_null default(0)
#pragma db member(object_instance::value2) not_null default(0)
#pragma db member(object_instance::value3) not_null default(0)
#pragma db member(object_instance::obj_name) type("varchar(128)") not_null     \
    default("")
#pragma db member(object_instance::short_desc) type("varchar(128)") not_null  \
    default("")
#pragma db member(object_instance::description) type("varchar(256)") not_null \
    default("")
#pragma db member(object_instance::action_desc) type("varchar(256)") null
#pragma db member(object_instance::owner_toon_id) null
#pragma db member(object_instance::owner_name) type("varchar(32)") null
#pragma db member(object_instance::created_by_toon_id) null
#pragma db member(object_instance::created_by_name) type("varchar(32)") null
#pragma db member(object_instance::updated_by_toon_id) null
#pragma db member(object_instance::updated_by_name) type("varchar(32)") null
#pragma db member(object_instance::legacy_edit_vnum) null
#pragma db member(object_instance::source) type("varchar(32)") null
#pragma db member(object_instance::dust_hp) not_null default(0)
#pragma db member(object_instance::dust_mana) not_null default(0)
#pragma db member(object_instance::dust_move) not_null default(0)
#pragma db member(object_instance::dust_hp_regen) not_null default(0)
#pragma db member(object_instance::dust_mana_regen) not_null default(0)
#pragma db member(object_instance::dust_move_regen) not_null default(0)
#pragma db member(object_instance::dust_spellfail) not_null default(0)
#pragma db member(object_instance::deleted) not_null default(0)
#pragma db member(object_instance::deleted_on) type("TIMESTAMP") null
#pragma db member(object_instance::created_at) type("TIMESTAMP") not_null
#pragma db member(object_instance::updated_at) type("TIMESTAMP") not_null
#pragma db index(object_instance::"idx_object_instance_base") members(base_vnum)
#pragma db index(object_instance::"idx_object_instance_legacy")                \
    members(legacy_edit_vnum)
#pragma db index(object_instance::"idx_object_instance_owner")                 \
    members(owner_toon_id)
#pragma db index(object_instance::"idx_object_instance_owner_name")            \
    members(owner_name)
#pragma db index(object_instance::"idx_object_instance_deleted")               \
    members(deleted, id)
#pragma db index(object_instance::"idx_object_instance_source")                \
    members(source)

#pragma db object(object_instance_affect) session(false)
#pragma db member(object_instance_affect::key) id
#pragma db member(object_instance_affect_key::instance_id) not_null
#pragma db member(object_instance_affect_key::affect_slot) not_null
#pragma db member(object_instance_affect::location) not_null default(0)
#pragma db member(object_instance_affect::modifier) not_null default(0)

#pragma db object(object_instance_extradesc) session(false)
#pragma db member(object_instance_extradesc::key) id
#pragma db member(object_instance_extradesc_key::instance_id) not_null
#pragma db member(object_instance_extradesc_key::slot) not_null
#pragma db member(object_instance_extradesc::keyword) type("varchar(255)") not_null
#pragma db member(object_instance_extradesc::description) type("TEXT") not_null

#pragma db object(object_instance_event) session(false)
#pragma db member(object_instance_event::id) id auto
#pragma db member(object_instance_event::instance_id) not_null index
#pragma db member(object_instance_event::at) type("TIMESTAMP") not_null
#pragma db member(object_instance_event::actor_toon_id) null
#pragma db member(object_instance_event::actor_name) type("varchar(32)") null
#pragma db member(object_instance_event::kind) type("varchar(32)") not_null
#pragma db member(object_instance_event::note) type("varchar(256)") null
#pragma db member(object_instance_event::detail) type("TEXT") null
#pragma db index(object_instance_event::"idx_object_instance_event_at")        \
    members(instance_id, at)

#pragma db object(character_item_loss) session(false)
#pragma db member(character_item_loss::id) id auto
#pragma db member(character_item_loss::at) type("TIMESTAMP") not_null
#pragma db member(character_item_loss::toon_id) not_null index
#pragma db member(character_item_loss::toon_name) type("varchar(32)") null
#pragma db member(character_item_loss::kind) type("varchar(32)") not_null
#pragma db member(character_item_loss::item_number) not_null default(0)
#pragma db member(character_item_loss::instance_id) null
#pragma db member(character_item_loss::short_desc) type("varchar(128)")       \
    not_null default("")
#pragma db member(character_item_loss::room_vnum) null
#pragma db member(character_item_loss::detail) type("varchar(256)") null
#pragma db index(character_item_loss::"idx_item_loss_toon_at") members(toon_id, at)
#pragma db index(character_item_loss::"idx_item_loss_instance") members(instance_id)

#pragma db object(edit_pool_event) session(false)
#pragma db member(edit_pool_event::id) id auto
#pragma db member(edit_pool_event::at) type("TIMESTAMP") not_null
#pragma db member(edit_pool_event::toon_id) not_null index
#pragma db member(edit_pool_event::toon_name) type("varchar(32)") null
#pragma db member(edit_pool_event::actor_toon_id) null
#pragma db member(edit_pool_event::actor_name) type("varchar(32)") null
#pragma db member(edit_pool_event::kind) type("varchar(32)") not_null
#pragma db member(edit_pool_event::note) type("varchar(256)") null
#pragma db member(edit_pool_event::detail) type("TEXT") null
#pragma db index(edit_pool_event::"idx_edit_pool_event_toon_at") members(toon_id, at)
#pragma db index(edit_pool_event::"idx_edit_pool_event_kind_at") members(kind, at)

#pragma db object(vault_plan) session(false)
#pragma db member(vault_plan::key) id column("")
#pragma db member(vault_plan_key::scope) not_null
#pragma db member(vault_plan_key::tier) not_null
#pragma db member(vault_plan::capacity) not_null
#pragma db member(vault_plan::price_once) not_null default(0)
#pragma db member(vault_plan::rent_month) not_null default(0)
#pragma db member(vault_plan::price_buy) not_null default(0)
#pragma db member(vault_plan::fee_month) not_null default(0)
#pragma db member(vault_plan::runes_once) not_null default(0)
#pragma db member(vault_plan::runes_buy) not_null default(0)
#pragma db member(vault_plan::deposit_fee) not_null default(0)

#pragma db object(vault) session(false)
#pragma db member(vault::id) id auto
#pragma db member(vault::scope) not_null
#pragma db member(vault::owner_id) not_null
#pragma db member(vault::toon_id) null
#pragma db member(vault::user_id) null
#pragma db member(vault::tier) not_null
#pragma db member(vault::pay_mode) not_null
#pragma db member(vault::paid_until) type("DATETIME") null
#pragma db member(vault::created_at) type("TIMESTAMP") not_null \
	options("DEFAULT CURRENT_TIMESTAMP")
#pragma db member(vault::updated_at) type("TIMESTAMP") not_null \
	options("DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP")
#pragma db index(vault::"uq_vault_owner") unique members(scope, owner_id)
#pragma db index(vault::"idx_vault_toon") members(toon_id)
#pragma db index(vault::"idx_vault_user") members(user_id)

#pragma db object(vault_item) session(false)
#pragma db member(vault_item::key) id column("")
#pragma db member(vault_item_key::vault_id) not_null
#pragma db member(vault_item_key::item_number) not_null
#pragma db member(vault_item::quantity) not_null default(0)
#pragma db member(vault_item::updated_at) type("TIMESTAMP") not_null \
	options("DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP")

#pragma db object(vault_log) session(false)
#pragma db member(vault_log::id) id auto
#pragma db member(vault_log::vault_id) not_null
#pragma db member(vault_log::toon_id) not_null
#pragma db member(vault_log::item_number) not_null default(0)
#pragma db member(vault_log::quantity) not_null default(0)
#pragma db member(vault_log::action) type("varchar(16)") not_null
#pragma db member(vault_log::amount) not_null default(0)
#pragma db member(vault_log::at) type("TIMESTAMP") not_null
#pragma db index(vault_log::"idx_vault_log_vault_at") members(vault_id, at)

#pragma db object(character_mercy) session(false)
#pragma db member(character_mercy::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_mercy_key::toon_id) not_null
#pragma db member(character_mercy_key::quest_index) not_null
#pragma db member(character_mercy::value) not_null default(0)

#pragma db object(character_prefs) session(false)
#pragma db member(character_prefs::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_prefs_key::toon_id) not_null
#pragma db member(character_prefs_key::pref_key) type("varchar(32)") not_null
#pragma db member(character_prefs::pref_value) type("varchar(1024)") not_null

#pragma db object(procarea_balance) session(false)
#pragma db member(procarea_balance::conf_key) id type("varchar(64)") not_null
#pragma db member(procarea_balance::conf_value) type("varchar(64)") not_null
#pragma db member(procarea_balance::updated_at) type("TIMESTAMP") not_null

#pragma db object(spell_balance) session(false)
#pragma db member(spell_balance::conf_key) id type("varchar(64)") not_null
#pragma db member(spell_balance::conf_value) type("varchar(64)") not_null
#pragma db member(spell_balance::updated_at) type("TIMESTAMP") not_null

#pragma db object(edit_listino) session(false)
#pragma db member(edit_listino::code) id type("varchar(64)") not_null
#pragma db member(edit_listino::label) type("varchar(128)") not_null
#pragma db member(edit_listino::category) type("varchar(32)") not_null
#pragma db member(edit_listino::xp) not_null default(0)
#pragma db member(edit_listino::rune_num) not_null default(0)
#pragma db member(edit_listino::rune_den) not_null default(1)
#pragma db member(edit_listino::sign) not_null default(1)
#pragma db member(edit_listino::cap_obj) not_null default(0)
#pragma db member(edit_listino::step) not_null default(1)
#pragma db member(edit_listino::on_obj) not_null default(0)
#pragma db member(edit_listino::on_pc) not_null default(0)
#pragma db member(edit_listino::cap_pc) not_null default(0)
#pragma db member(edit_listino::cap_group) type("varchar(32)") not_null default("")
#pragma db member(edit_listino::over_cap) not_null default(0)
#pragma db member(edit_listino::over_step) not_null default(0)
#pragma db member(edit_listino::over_rune) not_null default(0)
#pragma db member(edit_listino::over_xp) not_null default(0)
#pragma db member(edit_listino::over_gold) not_null default(0)
#pragma db member(edit_listino::over_inc_pct) not_null default(0)
#pragma db member(edit_listino::apply_loc) not_null default(0)
#pragma db member(edit_listino::apply_bit) not_null default(0)
#pragma db member(edit_listino::resist_equiv) not_null default(0)
#pragma db member(edit_listino::resist_code) type("varchar(64)") not_null default("")
#pragma db member(edit_listino::buy_step) type("SMALLINT") not_null default(1)
#pragma db member(edit_listino::enabled) type("TINYINT UNSIGNED") not_null default(0)
#pragma db member(edit_listino::mud_supported) type("TINYINT UNSIGNED") not_null default(0)
#pragma db member(edit_listino::updated_at) type("TIMESTAMP") not_null

#pragma db object(edit_listino_rules) session(false)
#pragma db member(edit_listino_rules::conf_key) id type("varchar(64)") not_null
#pragma db member(edit_listino_rules::num) not_null default(0)
#pragma db member(edit_listino_rules::den) not_null default(1)
#pragma db member(edit_listino_rules::updated_at) type("TIMESTAMP") not_null

#pragma db object(edit_listino_cap_group) session(false)
#pragma db member(edit_listino_cap_group::code) id type("varchar(32)") not_null
#pragma db member(edit_listino_cap_group::label) type("varchar(128)") not_null
#pragma db member(edit_listino_cap_group::updated_at) type("TIMESTAMP") not_null

#pragma db object(service_balance) session(false)
#pragma db member(service_balance::conf_key) id type("varchar(64)") not_null
#pragma db member(service_balance::conf_value) type("varchar(64)") not_null
#pragma db member(service_balance::updated_at) type("TIMESTAMP") not_null

#pragma db object(character_quest_progress) session(false)
#pragma db member(character_quest_progress::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_quest_progress_key::toon_id) not_null
#pragma db member(character_quest_progress_key::quest_index) not_null
#pragma db member(character_quest_progress_key::mob_slot) not_null
#pragma db member(character_quest_progress::mob_vnum) not_null default(0)

#pragma db object(character_rent) session(false)
#pragma db member(character_rent::toon_id) id not_null
#pragma db member(character_rent::gold_left) not_null default(0)
#pragma db member(character_rent::total_cost) not_null default(0)
#pragma db member(character_rent::last_update) not_null default(0)
#pragma db member(character_rent::minimum_stay) not_null default(0)
#pragma db member(character_rent::object_count) not_null default(0)

#pragma db object(character_resistance) session(false)
#pragma db member(character_resistance::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_resistance_key::toon_id) not_null
#pragma db member(character_resistance_key::damage_type) not_null
#pragma db member(character_resistance::edit_value) not_null default(0)
#pragma db member(character_resistance::overedit_value) not_null default(0)

#pragma db object(character_skills) session(false)
#pragma db member(character_skills::key) id column("") /* colonne senza prefisso key_: raw SQL */
#pragma db member(character_skills_key::toon_id) not_null
#pragma db member(character_skills_key::skill_id) not_null
#pragma db member(character_skills::learned) not_null default(0)
#pragma db member(character_skills::flags) not_null default(0)
#pragma db member(character_skills::special) not_null default(0)
#pragma db member(character_skills::nummem) not_null default(0)

#pragma db object(character_stats) session(false)
#pragma db member(character_stats::toon_id) id not_null
#pragma db member(character_stats::str) not_null default(0)
#pragma db member(character_stats::str_add) not_null default(0)
#pragma db member(character_stats::intel) not_null default(0)
#pragma db member(character_stats::wis) not_null default(0)
#pragma db member(character_stats::dex) not_null default(0)
#pragma db member(character_stats::con) not_null default(0)
#pragma db member(character_stats::chr) not_null default(0)
#pragma db member(character_stats::extra) not_null default(0)
#pragma db member(character_stats::extra2) not_null default(0)
#pragma db member(character_stats::mana) not_null default(0)
#pragma db member(character_stats::max_mana) not_null default(0)
#pragma db member(character_stats::mana_gain) not_null default(0)
#pragma db member(character_stats::hit) not_null default(0)
#pragma db member(character_stats::max_hit) not_null default(0)
#pragma db member(character_stats::hit_gain) not_null default(0)
#pragma db member(character_stats::move) not_null default(0)
#pragma db member(character_stats::max_move) not_null default(0)
#pragma db member(character_stats::move_gain) not_null default(0)
#pragma db member(character_stats::p_rune_dei) not_null default(0)
#pragma db member(character_stats::points_extra1) not_null default(0)
#pragma db member(character_stats::points_extra2) not_null default(0)
#pragma db member(character_stats::points_extra3) not_null default(0)
#pragma db member(character_stats::armor) not_null default(100)
#pragma db member(character_stats::gold) not_null default(0)
#pragma db member(character_stats::bank_gold) not_null default(0)
#pragma db member(character_stats::exp) not_null default(0)
#pragma db member(character_stats::true_exp) not_null default(0)
#pragma db member(character_stats::extra_dual) not_null default(0)
#pragma db member(character_stats::hitroll) not_null default(0)
#pragma db member(character_stats::damroll) not_null default(0)
#pragma db member(character_stats::libero) not_null default(0)
#pragma db member(character_stats::odb_migration_probe) not_null default(0)
#pragma db member(character_stats::edit_hp) not_null default(0)
#pragma db member(character_stats::edit_mana) not_null default(0)
#pragma db member(character_stats::edit_move) not_null default(0)
#pragma db member(character_stats::edit_hp_regen) not_null default(0)
#pragma db member(character_stats::edit_mana_regen) not_null default(0)
#pragma db member(character_stats::edit_move_regen) not_null default(0)
#pragma db member(character_stats::overedit_hp) not_null default(0)
#pragma db member(character_stats::overedit_mana) not_null default(0)
#pragma db member(character_stats::overedit_move) not_null default(0)
#pragma db member(character_stats::overedit_hp_regen) not_null default(0)
#pragma db member(character_stats::overedit_mana_regen) not_null default(0)
#pragma db member(character_stats::overedit_move_regen) not_null default(0)
#pragma db member(character_stats::edit_spellfail) not_null default(0)
#pragma db member(character_stats::overedit_spellfail) not_null default(0)
#pragma db member(character_stats::overedit_dispel_bonus) not_null default(0)
#pragma db member(character_stats::edit_pool_migrated) not_null default(0)

#pragma db object(registered) session(false)
#pragma db member(registered::name) id type("varchar(64)") not_null
#pragma db member(registered::realname) type("varchar(256)") null
#pragma db member(registered::god) type("varchar(64)") null
#pragma db member(registered::email1) type("varchar(256)") null index
#pragma db member(registered::email2) type("varchar(256)") null index
#pragma db member(registered::note) type("varchar(512)") null

#pragma db object(toon)
#pragma db member(toon::id) id auto
#pragma db member(toon::name) type("varchar(32)") not_null unique
#pragma db member(toon::password) type("varchar(128)") not_null
#pragma db member(toon::title) type("varchar(128)") not_null
#pragma db member(toon::level) not_null default(0)
#pragma db member(toon::lastlogin) type("DATETIME") null
#pragma db member(toon::lasthost) type("varchar(255)") not_null default("")
#pragma db member(toon::owner_id) not_null index
#pragma db member(toon::migrated_at) transient
#pragma db member(toon::schema_version) transient

#pragma db object(toonExtra)
#pragma db member(toonExtra::id) id auto
#pragma db member(toonExtra::field) type("varchar(32)") not_null
#pragma db member(toonExtra::value) type("varchar(1024)") not_null
#pragma db index(toonExtra::"idfield") members(id, field)

#pragma db object(toonRent)
#pragma db member(toonRent::id) id auto
#pragma db member(toonRent::vnum) not_null
#pragma db member(toonRent::effects) type("varchar(10240)") not_null
#pragma db member(toonRent::bank) not_null

#pragma db object(toon_nuke_blacklist) session(false)
#pragma db member(toon_nuke_blacklist::id) id auto
#pragma db member(toon_nuke_blacklist::toon_id) not_null unique
#pragma db member(toon_nuke_blacklist::toon_name) type("varchar(32)")          \
    not_null index
#pragma db member(toon_nuke_blacklist::nuked_at) type("DATETIME") not_null
#pragma db member(toon_nuke_blacklist::nuked_by) type("varchar(32)") not_null

#pragma db object(toon_name_history) session(false)
#pragma db member(toon_name_history::id) id auto
#pragma db member(toon_name_history::toon_id) not_null
#pragma db member(toon_name_history::old_name) type("varchar(32)") not_null
#pragma db member(toon_name_history::new_name) type("varchar(32)") not_null
#pragma db member(toon_name_history::renamed_at) type("DATETIME") not_null \
	options("DEFAULT CURRENT_TIMESTAMP")
#pragma db member(toon_name_history::renamed_by) type("varchar(32)") null
#pragma db index(toon_name_history::"idx_toon_name_history_toon_id") \
	members(toon_id)
#pragma db index(toon_name_history::"idx_toon_name_history_old_name") \
	members(old_name)

#pragma db object(user) session(false)
#pragma db member(user::id) id auto
#pragma db member(user::nickname) type("VARCHAR(255)") not_null
#pragma db member(user::email) type("VARCHAR(255)") not_null unique
#pragma db member(user::registered) type("DATETIME") null
#pragma db member(user::password) type("VARCHAR(128)") not_null
#pragma db member(user::level) not_null default(0)
#pragma db member(user::backup_email) type("VARCHAR(255)") null
#pragma db member(user::ptr) type("TINYINT(1)") not_null default(0)
#pragma db member(user::choosen) transient
#pragma db member(user::authorized) transient

#pragma db object(legacy)
#pragma db member(legacy::name) id type("varchar(32)") not_null
#pragma db member(legacy::realname) type("varchar(255)") not_null
#pragma db member(legacy::email1) type("varchar(255)") not_null
#pragma db member(legacy::email2) type("varchar(255)") not_null
#endif

} /* namespace Alarmud */

#endif /* SRC_ODB_ACCOUNT_HPP_ */
