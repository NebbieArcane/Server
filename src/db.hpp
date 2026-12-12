/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* AlarMUD
* $Id: db.h,v 1.2 2002/02/13 12:30:57 root Exp $
 * */
#ifndef __DB_HPP
#define __DB_HPP
/***************************  System  include ************************************/
#include <cstdio>
#include <cstdint>
#include <string>
#include <optional>
#include <array>
#include <vector>
/***************************  Local    include ************************************/
#include "hash.hpp"
#include "flags.hpp"
#if USE_MYSQL
#include <mysql/mysql.h>
#endif
#include "specialproc_other.hpp"
#include "specialproc_room.hpp"
namespace Alarmud {

struct char_data;
struct char_file_u;
struct obj_file_u;
struct inventory_flat_item;
struct inventory_mysql_row;
/* data files used by the game system */

#define WORLD_FILE        "myst.wld"     /* room definitions           */
#define MOB_FILE          "myst.mob"     /* monster prototypes         */
#define OBJ_FILE          "myst.obj"     /* object prototypes          */
#define ZONE_FILE         "myst.zon"   /* zone defs & command tables */
#define SHOP_FILE 		  "myst.shp"


// Dynamic path variables - initialized via init_paths()
extern std::string PAGES_DIR;
extern std::string POSEMESS_FILE;
extern std::string MESS_FILE;
extern std::string SOCMESS_FILE;
extern std::string LOGIN_FILE;
extern std::string CREDITS_FILE;
extern std::string NEWS_FILE;
extern std::string WIZNEWS_FILE;
extern std::string MOTD_FILE;
extern std::string WIZ_MOTD_FILE;
#define PLAYER_FILE       "players.dat"   /* the player database        */
#define PLAYERS_DIR       "players"
#define RENT_DIR          "rent"
#define TIME_FILE         "time"          /* game calendar information  */
#define IDEA_FILE         "ideas"         /* for the 'idea'-command     */
#define TYPO_FILE         "typos"         /*         'typo'             */
#define BUG_FILE          "bugs"          /*         'bug'              */
extern std::string HELP_KWRD_FILE;
extern std::string HELP_PAGE_FILE;
extern std::string WIZ_HELP_FILE;
extern std::string INFO_FILE;

// Function to initialize dynamic paths based on executable location
void init_paths(const char* argv0);
#define WIZLIST_FILE      "wizlist"       /* for WIZLIST                */
#define MAIL_FILE          "mud_mail"          /* */
#define DELETED_DIR       "deleted"
#define DELETED_RENT_DIR  "deletedRent"
#define DELETED_OBJ_DIR   "deleted/objects"

#define REAL 0
#define VIRTUAL 1
#define RENT_INACTIVE 2    /* delete the users rent files after 2 month */
#define NEW_ZONE_SYSTEM
#define killfile "killfile"
#define fread_number(FF)  fread_number_int(FF,__FILE__,__LINE__,curfile)
#define OBJ_DIR "objects"
#define MOB_DIR "mobiles"
// Refactored stuff
extern const long beginning_of_time;
extern int no_mail;
extern int top_of_scripts;
extern int top_of_world; /* ref to the top element of world */
#if HASH
extern struct hash_header room_db;
#else
extern struct room_data* room_db[WORLD_SIZE];
#endif
extern struct weather_data weather_info;
extern struct obj_data* object_list; /* the global linked list of obj's */
extern struct char_data* character_list; /* global l-list of chars          */

extern struct zone_data* zone_tabl;
extern int top_of_zone_table;
extern struct message_list fight_messages[MAX_MESSAGES]; /* fighting messages   */
extern struct player_index_element* player_table; /* index to player file   */
extern int top_of_p_table; /* ref to top of table             */
extern int top_of_p_file;
extern long total_bc;
extern long room_count;
extern long mob_count;
extern long obj_count;
/** Sottoinsieme di obj_count: object_instance edit (non simboli clan). */
extern long obj_count_edit;
/** Sottoinsieme di obj_count: simboli del clan in gioco. */
extern long obj_count_clan_symbol;
extern long total_mbc;
extern long total_obc;
extern int top_of_objt;
extern int top_of_mobt;
extern struct index_data* mob_index; /* index table for mobile file     */
extern struct index_data* obj_index; /* index table for object file     */
extern struct help_index_element* help_index;
extern struct help_index_element* wizhelp_index;
extern int top_of_wizhelpt;
extern int top_of_helpt;

extern struct NebbieQuest KnownObjQuest[MAX_QUEST_ACHIE];

extern FILE* mob_f; /* file containing mob prototypes  */
extern FILE* obj_f; /* obj prototypes                  */
extern FILE* help_fl; /* file for help texts (HELP <kwd>)*/
extern FILE* wizhelp_fl; /* file for wizhelp */



extern int mob_tick_count;
extern char wmotd[MAX_STRING_LENGTH];
extern char credits[MAX_STRING_LENGTH]; /* the Credits List                */
extern char news[MAX_STRING_LENGTH]; /* the news                        */
extern char wiznews[MAX_STRING_LENGTH]; /* wiz news                        */
extern char motd[MAX_STRING_LENGTH]; /* the messages of today           */
extern char help[MAX_STRING_LENGTH]; /* the main help page              */
extern char info[MAX_STRING_LENGTH]; /* the info text                   */
extern char wizlist[MAX_STRING_LENGTH * 2]; /* the wizlist                     */
extern char princelist[MAX_STRING_LENGTH * 2]; /* the princelist                  */
extern char immlist[MAX_STRING_LENGTH * 2]; /* the princelist                  */
extern std::string rarelist; /*Acidus 2004-show rare*/
extern char login[MAX_STRING_LENGTH];
// Old stuff
/* structure for the reset commands */
struct reset_com {
	char command;   /* current command                      */
	bool if_flag;   /* if TRUE: exe only if preceding exe'd */
	int arg1;       /*                                      */
	int arg2;       /* Arguments to the command             */
	int arg3;       /*                                      */
	int arg4;
	/* Posti dei reset (zone_slots::setup_zone, vedi zone_slots.hpp).
	 * Allocata con calloc/realloc: solo POD, 0 = valore di partenza.
	 * spawn_max: posti della riga M/C (per istanza del proprietario se la
	 * riga e' dipendente); owner_ref: indice+1 della riga del mob a cui
	 * appartiene nella catena if_flag (0 = nessuno); group_id: gruppo dei
	 * mob di una riga capo / C fuori catena (0 = nessuno). */
	int spawn_max;
	int owner_ref;
	std::uint64_t group_id;

	/*
	 *  Commands:              *
	 *  'M': Read a mobile     *
	 *  'O': Read an object    *
	 *  'G': Give obj to mob   *
	 *  'P': Put obj in obj    *
	 *  'G': Obj to char       *
	 *  'E': Obj to char equip *
	 *  'D': Set state of door *
	 */
};



/* zone definition structure. for the 'zone-table'   */
struct zone_data {
	char* name;             /* name of this zone                  */
	int num;                /* number of this zone                 */
	int lifespan;           /* how long between resets (minutes)  */
	int age;                /* current age of this zone (minutes) */
	int top;                /* upper limit for rooms in this zone */
	int bottom;             /* bottom limit for rooms in this zone */
	short start;            /* has this zone been reset yet?      */

	int reset_mode;         /* conditions for reset (see below)   */
	struct reset_com* cmd;  /* command table for reset                   */
	char races[50];  /* races that are tolerated here */
	float CurrTotGold, LastTotGold;
	float CurrToPCGold, LastToPCGold;

	/*
	 *  Reset mode:                              *
	 *  0: Don't reset, and don't update age.    *
	 *  1: Reset if no PC's are located in zone. *
	 *  2: Just reset.                           *
	 */
};
extern struct zone_data* zone_table; /* table of reset data */




/* element in monster and object index-tables   */
struct index_data {
	int iVNum;      /* virtual number of this mob/obj           */
	long pos;       /* file position of this field              */
	int number;     /* number of existing units of this mob/obj        */
	genericspecial_func func;
	/* special procedure for this mob/obj       */
	const char* specname;
	char* specparms;
	void* data;
	char* name;
	char* short_desc;
	char* long_desc;
};




/* for queueing zones for update   */
struct reset_q_element {
	int zone_to_reset;            /* ref to zone_data */
	struct reset_q_element* next;
};



/* structure for the update queue     */
struct reset_q_type {
	struct reset_q_element* head;
	struct reset_q_element* tail;
};

extern struct reset_q_type gReset_q;



struct player_index_element {
	char* name;
	int nr;
};


struct help_index_element {
	char* keyword;
	long pos;
	int title_color; /* 0..15 from "# 0014" header; default 15 */
};
extern struct time_info_data time_info;

#define ZONE_NEVER           0
#define ZONE_EMPTY           1
#define ZONE_ALWAYS          2
#define ZONE_ASTRAL          4
#define ZONE_DESERT          8
#define ZONE_ARCTIC         16
#define ZONE_UNDER_GROUND   32
int fwrite_string(FILE* fl, char* buf);
void fwrite_flag(FILE* pFile, unsigned long ulFlags);
void SaveTheWorld();
void boot_db();
void reset_time();
void update_time();
void build_player_index();
struct index_data* generate_indices(FILE* fl, int* top, int* sort_top, int* alloc_top, const char* dirname) ;
void cleanout_room(struct room_data* rp);
void completely_cleanout_room(struct room_data* rp);
void load_one_room(FILE* fl, struct room_data* rp);
void boot_world();
void boot_saved_zones();
void boot_saved_rooms();
void allocate_room(long room_number);
void setup_dir(FILE* fl, long room, int dir);
void renum_zone_table(int spec_zone);
void reload_files_and_scripts();
void boot_zones();
struct char_data* read_mobile(int nr, int type);
struct obj_data* read_object(int nr, int type);
void zone_update();
void reset_zone(int zone);
int is_empty(int zone_nr);
int load_char(const char* name, struct char_file_u* char_element);
int load_char_mysql(const char* name, struct char_file_u* char_element);
/** Bitmask per save_character_to_db (§4.1 cutover). */
constexpr unsigned CHAR_DB_SAVE_BODY = 1u;
constexpr unsigned CHAR_DB_SAVE_TOON = 2u;
constexpr unsigned CHAR_DB_SAVE_EXTRA = 4u;
constexpr unsigned CHAR_DB_SAVE_RENT = 8u;
constexpr unsigned CHAR_DB_SAVE_BODY_TOON = CHAR_DB_SAVE_BODY | CHAR_DB_SAVE_TOON;
constexpr unsigned CHAR_DB_SAVE_RENT_EXTRA = CHAR_DB_SAVE_EXTRA | CHAR_DB_SAVE_RENT;
constexpr unsigned CHAR_DB_SAVE_FULL = CHAR_DB_SAVE_BODY_TOON | CHAR_DB_SAVE_RENT_EXTRA;

struct char_data* save_char_resolve_pc(struct char_data* ch);

bool save_character_to_db(struct char_data* ch, const struct char_file_u* st,
						  const struct obj_file_u* rent, unsigned save_flags,
						  const std::vector<inventory_flat_item>* rent_flat = nullptr);
bool save_character_rent_incremental(struct char_data* ch, const struct obj_file_u* rent,
									 std::vector<inventory_flat_item>& flat);
/** Propagate flat.db_inventory_id → obj->db_inventory_id when obj is still live. */
void apply_flat_inventory_ids_to_live(std::vector<inventory_flat_item>& flat);
#if USE_MYSQL
void assign_db_inventory_ids_after_rent_save(DB* db, const std::string& toon_id,
											 std::vector<inventory_flat_item>& flat,
											 int object_count);
/** SELECT nella connessione della transazione ODB corrente (se aperta). Il
 *  chiamante libera out_res con mysql_free_result. */
bool mysql_query_select_tx(DB* db, const std::string& sql, MYSQL_RES*& out_res);
#endif
bool save_char_mysql_snapshot(struct char_data* ch, const struct char_file_u& st);
/* Storico HP per livello (character_level_hp): letto e scritto direttamente sul DB,
 * una riga alla volta. nullopt / false = riga o toon assente oppure errore DB (gia' nel log). */
struct LevelHpRow {
	int class_index;
	int level;
	int hp;
	int base_hp;
};
[[nodiscard]] std::optional<int> level_hp_db_get(struct char_data* ch, int class_index, int level);
/** INSERT di un livello mai avuto (hp = base_hp); toon assente o errore: solo log. */
void level_hp_db_insert(struct char_data* ch, int class_index, int level, int hp);
/** Tutte le righe del toon, o solo quelle con hp != base_hp. */
[[nodiscard]] std::optional<std::vector<LevelHpRow>> level_hp_db_rows(struct char_data* ch, bool only_changed);
/** UPDATE riga per riga (chiave primaria) delle sole righe passate, in una transazione. */
[[nodiscard]] bool level_hp_db_update_hp(struct char_data* ch, const std::vector<LevelHpRow>& rows);
/** Pg appena creato (toon gia' salvato): storico dei livelli iniziali dalla baseline
 *  (bonus razza compreso), INSERT IGNORE in blocco. false = toon assente o errore DB. */
[[nodiscard]] bool level_hp_db_seed_new(struct char_data* ch);
/** true se il toon ha almeno una riga (SELECT ... LIMIT 1); nullopt = toon assente o errore DB. */
[[nodiscard]] std::optional<bool> level_hp_db_has_rows(struct char_data* ch);
/** true se esiste almeno una riga con hp != base_hp (una SELECT ... LIMIT 1). */
[[nodiscard]] std::optional<bool> level_hp_db_any_differs(struct char_data* ch);
bool load_rent_mysql(const char* name, struct obj_file_u* rent,
					 unsigned long long* db_inventory_ids = nullptr);
bool inventory_parent_column_supported();
/** Inventario PG da character_inventory (senza richiedere character_rent). */
bool load_character_inventory_mysql(unsigned long long toon_id,
									std::vector<inventory_mysql_row>& rows);
bool try_load_rent_mysql_by_parent(const char* name, struct obj_file_u* rent,
								   unsigned long long* db_inventory_ids,
								   std::vector<inventory_mysql_row>& rows);
/** Soft-delete dell'inventario attivo. deleted_epoch > 0: deleted_on = FROM_UNIXTIME(epoch)
 *  (die() usa lo stesso istante della fotografia in character_death_history), 0 = NOW(). */
bool mark_inventory_deleted_mysql(const char* name, const char* cause, long long deleted_epoch = 0);
bool mark_scrapped_item_mysql(const char* name, const struct obj_data* obj);
bool refund_restore_inventory_mysql(const char* name, long long from_epoch, long long to_epoch,
									std::string* matched_cause = nullptr);

/* ---- Refund SQL per evento (refund nome death/rent/scrap) ---- */
/** Morti tenute nello storico (oggetti DEATH e character_death_history). */
constexpr int REFUND_DEATH_KEEP = 15;
/** Giorni di storico per SCRAP e MANUAL. */
constexpr int REFUND_SCRAP_DAYS = 30;
constexpr int REFUND_MANUAL_DAYS = 30;

/** Una morte dell'elenco di refund nome death (indice 0 = piu' recente). */
struct RefundDeathEvent {
	long long epoch = 0;              /* istante della morte (unix) */
	std::string from_time;            /* deleted_on minimo del batch DEATH ("" = nessun oggetto) */
	std::string to_time;              /* deleted_on massimo del batch DEATH */
	int item_count = 0;               /* righe DEATH ancora cancellate del batch */
	unsigned long long history_id = 0; /* character_death_history.id, 0 = niente fotografia */
	std::string killer;
	long room = 0;
	long long exp_before = 0;
	long long exp_after = -1;         /* -1 = non registrato */
	long long runes_before = 0;
	long long runes_after = -1;
	std::string levels_before;        /* "classe=livello;..." */
	std::string levels_after;
	bool pg_restored = false;         /* refund death N pg gia' fatto */
};

/** Una riga SCRAP dell'elenco di refund nome scrap (indice 0 = piu' recente). */
struct RefundScrapEntry {
	unsigned long long id = 0;
	long long epoch = 0;
	int vnum = 0;
	std::string short_desc;
	bool worn = false;
};

/** Cosa ripristinare: un batch per intervallo deleted_on oppure righe per id. */
struct RefundRestoreSpec {
	std::string cause;                     /* DEATH / RENT_EXPIRED / SCRAP */
	std::string from_time;                 /* con ids vuoto: deleted_on >= from_time */
	std::string to_time;                   /* con ids vuoto: deleted_on <= to_time */
	std::vector<unsigned long long> ids;   /* se non vuoto: solo queste righe */
	bool merge = false;                    /* salta i pezzi che il pg ha gia' (impronta) */
	bool online = false;                   /* pg in gioco: righe in inventario, wear_pos 0 */
};

/** Ultime REFUND_DEATH_KEEP morti del toon (oggetti DEATH + fotografie), piu' recente prima. */
bool refund_list_death_events_mysql(const char* name, std::vector<RefundDeathEvent>& out);
/** Righe SCRAP degli ultimi REFUND_SCRAP_DAYS giorni, piu' recente prima. */
bool refund_list_scrap_mysql(const char* name, std::vector<RefundScrapEntry>& out);
/** Ultimo batch RENT_EXPIRED del toon: intervallo deleted_on e numero di righe. */
bool refund_latest_rent_event_mysql(const char* name, std::string& from_time,
									std::string& to_time, int& item_count);
/** Riattiva le righe scelte (deleted = 0). Con spec.online le righe riattivate vanno in
 *  inventario (wear_pos 0, contenitore mancante = radice) e rows_out le contiene, con gli
 *  affect, pronte per obj_store_to_char_by_parent. false = errore o niente da fare. */
bool refund_restore_selection_mysql(const char* name, const RefundRestoreSpec& spec,
									long& restored_out,
									std::vector<inventory_mysql_row>& rows_out);
/** Rida' al pg (offline) quello che la morte history_id gli ha tolto: delta prima/dopo di
 *  character_stats, character_classes e spells_to_learn, storico HP per livello, HP/mana/move
 *  al massimo. Una sola volta per morte. message_out: esito in italiano per il dio. */
bool refund_restore_death_pg_mysql(const char* name, unsigned long long history_id,
								   const char* by_name, std::string& message_out);
/** die(): fotografia del pg prima della penalita' (riga nuova in character_death_history). */
void death_history_record_before_mysql(struct char_data* ch, struct char_data* killer,
									   int killed_by_type, long long died_epoch);
/** die(): stato dopo la penalita' (exp/livelli/stats) sulla riga della stessa morte. */
void death_history_record_after_mysql(struct char_data* ch, long long died_epoch);
/** Pulizia dello storico refund (boot e una volta al giorno, vedi db_purge):
 *  DEATH ultimi REFUND_DEATH_KEEP eventi per toon, RENT_EXPIRED solo l'ultimo,
 *  SCRAP/MANUAL oltre i giorni previsti, character_death_history ultime righe per toon. */
void refund_history_purge_mysql();
#if DEATH_FIX
void death_snapshot_save(const char* name, long saved_exp, long saved_at_epoch);
bool death_snapshot_load(const char* name, long& saved_exp, long& saved_at_epoch);
bool death_snapshot_sync_exp_mysql(const char* name, long saved_exp);
#endif
bool save_rent_mysql(const char* name, const struct obj_file_u& rent);
/** Vault: ore di retention dei movimenti deposit/withdraw in vault_log.
 *  Override: -DVAULT_TX_RETENTION_HOURS=N. Default: 168 (7 giorni). */
#ifndef VAULT_TX_RETENTION_HOURS
#define VAULT_TX_RETENTION_HOURS 168
#endif

/** Vault: nella transazione corrente rimuove le righe character_inventory
 *  (e affect) con questi id del toon. */
void vault_inventory_remove_rows_tx(const std::string& toon_id,
                                    const std::vector<unsigned long long>& ids);

/** Vault: nella transazione corrente inserisce una riga character_inventory
 *  (+ affect) per ogni oggetto, non ancora dato al PG. new_ids nello stesso
 *  ordine di objs. false = errore (la transazione va annullata). */
bool vault_inventory_add_rows_tx(struct char_data* ch, const std::string& toon_id,
                                 const std::vector<struct obj_data*>& objs,
                                 std::vector<unsigned long long>& new_ids);

void store_to_char(struct char_file_u* st, struct char_data* ch);
void char_to_store(struct char_data* ch, struct char_file_u* st);
int create_entry(char* name);
void save_char(struct char_data* ch, int load_room, int bonus);
/** Segna il PG (o l'originale se poly) da salvare: lo salva body_save_pulse, un PG per pulse. */
void mark_body_save_pending(struct char_data* ch);
/** Se il PG ha un salvataggio in sospeso lo esegue subito. */
void flush_body_save(struct char_data* ch);
/** Salva al massimo UN PG in sospeso (il piu' vecchio). Da chiamare a ogni pulse. */
void body_save_pulse();
/** Salva tutti i PG in sospeso (shutdown/reboot). */
void flush_all_pending_body_saves();
/** Salvataggio completo (body + inventario) dei PG linkdead: da chiamare allo shutdown. */
void save_linkdead_players();
/** Dimentica il digest body del PG (chi scrive character_* fuori da save_char). */
void body_digest_invalidate(const std::string& name);
/** Dimentica i digest body di tutti (scritture di cui non si conosce il PG). */
void body_digest_invalidate_all();
/** Commit editpool di una resistenza gia' scritta su character_resistance:
 *  aggiorna lo snapshot del save incrementale (niente riscrittura al save). */
void resist_edit_mark_persisted(const char* name, int slot, int edit, int over);
/** Scrittura offline di character_resistance (refund): sostituisce lo snapshot
 *  del save incrementale con lo stato DB. rows = {bit IMM_*, edit, over}, solo != 0. */
void resist_edit_persisted_store(const char* name,
								 const std::vector<std::array<int, 3>>& rows);
/* void save_char(struct char_data *ch, sh_int load_room); */
int compare(struct player_index_element* arg1, struct player_index_element
			*arg2);
long fread_number_int(FILE* pFile,const char* cmdfile,int cmdline,const char* infofile);
long fread_if_number(FILE* pFile);
/** Numero opzionale sulla stessa riga (solo spazi/tab; newline = assente). */
bool fread_optional_same_line(FILE* pFile, long* out);
char* fread_string(FILE* fl);
void fread_quiet_begin();
int fread_quiet_end();
int fread_is_quiet();
void free_char(struct char_data* ch);
void free_obj(struct obj_data* obj);
/**
 * Sposta objects/<vnum> in deleted/objects/ (crea le dir se mancano).
 * Se destinazione esiste: deleted/objects/<vnum>.<timestamp>.
 * Invalida la entry in obj_index. false + err se fallisce.
 */
bool archive_object_file(int vnum, std::string& err);
int file_to_string(const char* name, char* buf);
bool getFromDb(const char* name,const char* pwd, const char* title);
void ClearDeadBit(struct char_data* ch);
void restore_char_points_after_equip(struct char_data* ch, int hit, int mana,
									int move);
void reset_char_and_load_objs(struct char_data* ch, bool ghost);
void reset_char(struct char_data* ch);
void clear_char(struct char_data* ch);
void clear_object(struct obj_data* obj);
/** Legge campi oggetto da FILE gia' dopo la riga #vnum (edit/proto file). */
int read_obj_from_file(struct obj_data* obj, FILE* f);
void init_char(struct char_data* ch);
int real_mobile(int iVNum);
int real_object(int iVNum);
int ObjRoomCount(int nr, struct room_data* rp);
int MobRoomCount(int nr, struct room_data* rp);
void ReadTextZone(FILE* fl) ;
int CheckKillFile(int iVNum);
int str_len(char* buf);
ACTION_FUNC(reboot_text);
void InitScripts();
void ReloadRooms();
void FreeZone(int zone_nr);
void write_obj_to_file(struct obj_data* obj, FILE* f, long vnumber);
void InsertObject(struct obj_data* pObj, int nVNum);
void InsertMobile(struct char_data* pMob, int nVNum);
void Start_Auction();
ACTION_FUNC(do_WorldSave);
int NewMobMov (struct char_data* mob);

} // namespace Alarmud
#endif
