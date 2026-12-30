/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
/***************************  System  include ************************************/
/***************************  Local    include ************************************/
#ifndef __HANDLER_HPP
#define __HANDLER_HPP
namespace Alarmud {

#define FIND_CHAR_ROOM     1
#define FIND_CHAR_WORLD    2
#define FIND_OBJ_INV       4
#define FIND_OBJ_ROOM      8
#define FIND_OBJ_WORLD    16
#define FIND_OBJ_EQUIP    32

void AddAffects(struct char_data* ch, struct obj_data* o) ;
void CheckCharList() ;
int GiveMinStrToWield(struct obj_data* obj, struct char_data* ch) ;
void affect_from_char(struct char_data* ch, short skill) ;
void affect_join(struct char_data* ch, struct affected_type* af, bool avg_dur, bool avg_mod);
void affect_modify(struct char_data* ch,byte loc, long mod, long bitv,bool add) ;
void affect_remove(struct char_data* ch, struct affected_type* af) ;
void affect_to_char(struct char_data* ch, struct affected_type* af) ;
void affect_total(struct char_data* ch) ;
bool affected_by_spell(struct char_data* ch, short skill) ;
void append_to_string_block(struct string_block* sb, const char* str) ;
int apply_ac(struct char_data* ch, int eq_pos) ;
void char_from_room(struct char_data* ch) ;
void char_to_room(struct char_data* ch, long room) ;
struct obj_data* create_money(int amount) ;
void destroy_string_block(struct string_block* sb) ;
void equip_char(struct char_data* ch, struct obj_data* obj, int pos) ;
void extract_char(struct char_data* ch) ;
/** @p skip_body_save: se true non riscrive body/.dat (es. rent migrato gia' salvato pre-strip). */
void extract_char_smarter(struct char_data* ch, long save_room,
						  bool skip_body_save = false);
/** Estrazione rinviata, solo per NPC che possono essere ancora sullo stack (la preda
 *  di quest che uccide il questante). Chiude subito combattimenti e seguito; il char
 *  resta in memoria, intoccabile e inattivo, fino a flush_deferred_extractions(). */
void extract_char_deferred(struct char_data* ch);
/** true se ch e' in coda per extract_char_deferred. */
[[nodiscard]] bool char_pending_extract(const struct char_data* ch);
/** Estrae i char in coda. Chiamare solo fuori da ogni ciclo su char e stanze. */
void flush_deferred_extractions();
void extract_obj(struct obj_data* obj) ;

/** Finche' esiste, extract_obj non segnala gli oggetti legati ai PG: serve ai percorsi
 *  che estraggono di proposito (rent, quit, forcerent). */
class ExtractObjQuietScope {
  public:
	ExtractObjQuietScope();
	~ExtractObjQuietScope();
	ExtractObjQuietScope(const ExtractObjQuietScope&) = delete;
	ExtractObjQuietScope& operator=(const ExtractObjQuietScope&) = delete;
};
const char* fname(const char* namelist) ;
int generic_find(const char* arg, int bitvector, struct char_data* ch,struct char_data** tar_ch, struct obj_data** tar_obj) ;
struct char_data* get_char(const char* name) ;
struct char_data* get_char_near_room_vis(struct char_data* ch,const char* name, long next_room) ;
struct char_data* get_char_num(int nr) ;
struct char_data* get_char_room(const char* name, int room) ;
struct char_data* get_char_room_vis(struct char_data* ch, const char* name) ;
struct char_data* get_char_vis(struct char_data* ch, const char* name) ;
struct char_data* get_char_vis_world(struct char_data* ch, const char* name,int* count) ;
int get_number(char** name) ;
struct obj_data* get_obj(const char* name) ;
struct obj_data* get_obj_in_list(const char* name, struct obj_data* list) ;
struct obj_data* get_obj_in_list_num(int num, struct obj_data* list) ;
struct obj_data* get_obj_in_list_vis(struct char_data* ch, const char* name,struct obj_data* list) ;
struct obj_data* get_obj_num(int nr) ;
struct obj_data* get_obj_vis(struct char_data* ch, const char* name) ;
struct obj_data* get_obj_vis_accessible(struct char_data* ch, const char* name) ;
struct obj_data* get_obj_vis_world(struct char_data* ch, const char* name,int* count);
int how_many_spell(struct char_data* ch, short skill) ;
void init_string_block(struct string_block* sb) ;
void reset_original_numattacks(struct char_data* ch) ;
int isname(const char* str, const char* namelist) ;
int isname2(const char* str, const char* namelist) ;
void obj_from_char(struct obj_data* object) ;
void obj_from_obj(struct obj_data* obj) ;
void obj_from_room(struct obj_data* object) ;
void obj_to_char(struct obj_data* object, struct char_data* ch) ;
void sync_char_carry_counts(struct char_data* ch) ;
void obj_to_obj(struct obj_data* obj, struct obj_data* obj_to) ;
void obj_to_room(struct obj_data* object, long room) ;
void obj_to_room2(struct obj_data* object, long room) ;
void object_list_new_owner(struct obj_data* list, struct char_data* ch) ;
void one_affect_from_char(struct char_data* ch, short skill) ;
void page_string_block(struct string_block* sb, struct char_data* ch) ;
void pers_obj(struct char_data* god, struct char_data* plr, struct obj_data* obj, int cmd) ;
bool pers_on(struct char_data* ch, struct obj_data* obj);
/** true se personal_owner o token ED* coincide con name (case-insensitive via str_cmp/ED). */
bool obj_owned_by(const struct obj_data* obj, const char* name);
/**
 * Keyword per objects/rent legacy: strip ED*, poi se c'e' owner
 * (personal_owner o ED* nel name) appende un solo " EDOwner".
 * Non muta obj. Usare in write_obj_to_file / put_obj_in_store.
 */
std::string obj_keywords_for_legacy_file(const struct obj_data* obj);
/**
 * Se personal_owner vuoto e c'e' ED* nelle keyword -> copia owner.
 * Se strip_ed, rimuove i token ED* da obj->name (contratto runtime moderno).
 */
void hydrate_personal_owner_from_ed(struct obj_data* obj, bool strip_ed = true);
/** Keyword su obj->name, oppure owner (personal_owner / ED*). Mai sul simbolo casata. */
bool obj_keyword_or_owner_match(const struct obj_data* obj, const char* arg,
								 bool allow_prefix);
int split_string(char* str, const char* sep, char** argv);
struct obj_data* unequip_char(struct char_data* ch, int pos) ;
void purge_char_inventory(struct char_data* ch) ;
void update_char_objects(struct char_data* ch) ;
void update_object(struct obj_data* obj, int use) ;
} // namespace Alarmud
#endif // _HANDLER_HPP

