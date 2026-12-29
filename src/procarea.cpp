/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utils.hpp"
#include "hash.hpp"
#include "db.hpp"
#include "handler.hpp"
#include "act.comm.hpp"
#include "act.info.hpp"
#include "act.move.hpp"
#include "comm.hpp"
#include "editor_term.hpp"
#include "interpreter.hpp"
#include "spec_procs3.hpp"
#include "procarea.hpp"
#include "procarea_balance.hpp"
#include "procarea_internal.hpp"
#include "procarea_fatigue.hpp"
#include "procarea_records.hpp"
#include "spells.hpp"
#include "procarea_rune_fragments.hpp"
#include "fight.hpp"
#include "snew.hpp"
#include "utility.hpp"
#include "maximums.hpp"
#include "multiclass.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cerrno>
#include <sys/stat.h>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <vector>
namespace Alarmud {

#include "procarea_solo_kit.inc"

using procarea_internal::ProcAreaInstance;
using procarea_internal::ProcMobKind;

char_data* procarea_real_pc(char_data* ch) {
	if(ch == nullptr) {
		return nullptr;
	}
	if(IS_POLY(ch) && ch->desc != nullptr && ch->desc->original != nullptr) {
		return ch->desc->original;
	}
	if(!IS_PC(ch)) {
		return nullptr;
	}
	return ch;
}

const char_data* procarea_real_pc(const char_data* ch) {
	return procarea_real_pc(const_cast<char_data*>(ch));
}

char_data* procarea_get_pc_by_name(const char* name) {
	if(name == nullptr || *name == '\0') {
		return nullptr;
	}

	char_data* poly_match = nullptr;
	for(char_data* i = character_list; i != nullptr; i = i->next) {
		if(i->nMagicNumber != CHAR_VALID_MAGIC || !IS_PC(i)) {
			continue;
		}
		const char* iname = GET_NAME(i);
		if(iname == nullptr || *iname == '\0') {
			continue;
		}
		if(!isname(name, iname) && !isname2(name, iname)) {
			continue;
		}
		if(IS_POLY(i)) {
			if(poly_match == nullptr) {
				poly_match = i;
			}
			continue;
		}
		/* Corpo reale: preferito rispetto al poly in testa a character_list. */
		return i;
	}

	if(poly_match != nullptr && poly_match->desc != nullptr &&
	   poly_match->desc->original != nullptr && IS_PC(poly_match->desc->original)) {
		return poly_match->desc->original;
	}
	return poly_match;
}

namespace procarea_internal {

std::vector<ProcAreaInstance> g_instances;
int g_next_instance_id = 1;

[[nodiscard]] ProcAreaInstance* find_instance(int instance_id) {
	for(ProcAreaInstance& inst : g_instances) {
		if(inst.id == instance_id) {
			return &inst;
		}
	}
	return nullptr;
}

[[nodiscard]] ProcAreaInstance* find_instance_by_vnum(long vnum) {
	const long instance_id = procarea_vnum_to_instance(vnum);
	if(instance_id < 0) {
		return nullptr;
	}
	return find_instance(static_cast<int>(instance_id));
}

int assign_zone(long vnum) {
	if(top_of_zone_table < 0) {
		return 0;
	}

	int zone = 0;
	for(; vnum > zone_table[zone].top && zone <= top_of_zone_table; ++zone) {
		;
	}
	if(zone > top_of_zone_table) {
		zone = top_of_zone_table;
	}
	return zone;
}
static struct reset_com* procarea_empty_zone_reset() {
	struct reset_com* cmd = nullptr;
	CREATE(cmd, struct reset_com, 1);
	cmd->command = 'S';
	return cmd;
}

static void procarea_init_boot_zone(int idx, int num, const char* name, int top, int lifespan,
									int reset_mode) {
	struct zone_data* z = &zone_table[idx];
	z->num = num;
	z->name = strdup(name);
	z->top = top;
	z->lifespan = lifespan;
	z->reset_mode = reset_mode;
	z->bottom = -1;
	z->age = 0;
	z->start = 0;
	z->cmd = procarea_empty_zone_reset();
	memset(z->races, 0, sizeof(z->races));
	z->CurrTotGold = 0.0f;
	z->LastTotGold = 0.0f;
	z->CurrToPCGold = 0.0f;
	z->LastToPCGold = 0.0f;
}

static void procarea_boot_zone_impl() {
	if(zone_table == nullptr || top_of_zone_table < 0) {
		mudlog(LOG_SYSERR, "procarea_boot_zone: zone table missing");
		return;
	}

	for(int i = 0; i <= top_of_zone_table; ++i) {
		if(zone_table[i].num == PROCAREA_ZONE_NUM && zone_table[i].top == PROCAREA_ZONE_TOP) {
			mudlog(LOG_CHECK, "procarea_boot_zone: zone #%d already installed", PROCAREA_ZONE_NUM);
			return;
		}
	}

	int buffer_idx = -1;
	for(int i = top_of_zone_table; i >= 0; --i) {
		if(zone_table[i].num == PROCAREA_LAST_AREA_ZONE_NUM) {
			buffer_idx = i;
			break;
		}
	}
	if(buffer_idx < 0) {
		mudlog(LOG_SYSERR, "procarea_boot_zone: zone #%d (last_area) not found",
			   PROCAREA_LAST_AREA_ZONE_NUM);
		return;
	}
	if(buffer_idx != top_of_zone_table) {
		mudlog(LOG_SYSERR,
			   "procarea_boot_zone: last_area at index %d, expected last index %d", buffer_idx,
			   top_of_zone_table);
		return;
	}
	if(zone_table[buffer_idx].top < PROCAREA_ZONE_BUFFER_TOP) {
		mudlog(LOG_SYSERR, "procarea_boot_zone: last_area top %d too low (need >= %d)",
			   zone_table[buffer_idx].top, PROCAREA_ZONE_BUFFER_TOP);
		return;
	}

	zone_table[buffer_idx].top = PROCAREA_ZONE_BUFFER_TOP;

	const int antro_idx = buffer_idx + 1;
	const int pin_idx = buffer_idx + 2;
	const int new_capacity = pin_idx + 10;
	zone_table = static_cast<struct zone_data*>(
		realloc(zone_table, static_cast<size_t>(new_capacity) * sizeof(struct zone_data)));
	if(zone_table == nullptr) {
		mudlog(LOG_SYSERR, "procarea_boot_zone: realloc failed");
		return;
	}

	procarea_init_boot_zone(antro_idx, PROCAREA_ZONE_NUM, "Dimensione Effimera", PROCAREA_ZONE_TOP, 60,
							ZONE_ASTRAL);
	procarea_init_boot_zone(pin_idx, PROCAREA_LAST_AREA_ZONE_NUM, "last_area", PROCAREA_ZONE_PIN, 60,
							ZONE_NEVER);

	top_of_zone_table = pin_idx;

	mudlog(LOG_CHECK,
		   "procarea_boot_zone: #%d buffer top=%d, #%d antro %ld-%d (astral), #%d pin=%d",
		   PROCAREA_LAST_AREA_ZONE_NUM, PROCAREA_ZONE_BUFFER_TOP, PROCAREA_ZONE_NUM,
		   PROCAREA_VNUM_BASE, PROCAREA_ZONE_TOP, PROCAREA_LAST_AREA_ZONE_NUM, PROCAREA_ZONE_PIN);
}
/** Oggetto legato a un PG (proprietario, istanza DB, quest, edit, gemmato o personale).
 *  I premi dell'istanza restano fuori: nascono e muoiono con la dimensione. */
static bool procarea_obj_is_pc_linked(const struct obj_data* obj) {
	if(obj == nullptr || procarea_obj_is_reward(obj)) {
		return false;
	}
	return obj->personal_owner[0] != '\0' || obj->db_instance_id != 0 ||
		   IS_OBJ_STAT2(obj, ITEM2_QUEST) || IS_OBJ_STAT2(obj, ITEM2_PERSONAL) ||
		   IS_OBJ_STAT2(obj, ITEM2_EDIT) || IS_OBJ_STAT2(obj, ITEM2_INSERT);
}

/** L'oggetto o qualcosa che contiene e' legato a un PG. */
static bool procarea_tree_has_pc_linked(const struct obj_data* obj) {
	if(obj == nullptr) {
		return false;
	}
	if(procarea_obj_is_pc_linked(obj)) {
		return true;
	}
	for(const struct obj_data* inner = obj->contains; inner != nullptr; inner = inner->next_content) {
		if(procarea_tree_has_pc_linked(inner)) {
			return true;
		}
	}
	return false;
}

/** Una riga di log per ogni oggetto legato a un PG nell'albero (contenuto compreso). */
static void procarea_log_pc_linked_tree(const struct obj_data* obj, long room_vnum,
										std::string_view action) {
	if(obj == nullptr) {
		return;
	}
	if(procarea_obj_is_pc_linked(obj)) {
		const int vnum = (obj->item_number >= 0 && obj->item_number <= top_of_objt)
							 ? obj_index[obj->item_number].iVNum
							 : -1;
		const std::string action_text(action);
		mudlog(LOG_CHECK,
			   "procarea: instance teardown %s %s (vnum %d) room %ld owner '%s' instance_id %llu",
			   action_text.c_str(), obj->short_description != nullptr ? obj->short_description : "?",
			   vnum, room_vnum, obj->personal_owner,
			   static_cast<unsigned long long>(obj->db_instance_id));
	}
	for(const struct obj_data* inner = obj->contains; inner != nullptr; inner = inner->next_content) {
		procarea_log_pc_linked_tree(inner, room_vnum, action);
	}
}

static void procarea_clear_room_contents(struct room_data* rp) {
	if(rp == nullptr) {
		return;
	}

	while(rp->people != nullptr) {
		struct char_data* ch = rp->people;
		char_from_room(ch);
		if(IS_PC(ch)) {
			char_to_room(ch, 3001);
		}
		else {
			extract_char(ch);
		}
	}

	while(rp->contents != nullptr) {
		struct obj_data* obj = rp->contents;
		obj_from_room(obj);
		if(procarea_tree_has_pc_linked(obj)) {
			/* Cadaveri dei PG: gia' portati al tempio alla morte, qui si estraggono
			 * come prima (ma lasciano la traccia nel log). */
			const bool pc_corpse = IS_CORPSE(obj) && obj->oldfilename[0] != '\0';
			if(!pc_corpse && real_roomp(PROCAREA_DARKSTAR_TEMPLE) != nullptr) {
				procarea_log_pc_linked_tree(obj, rp->number, "moving to temple");
				obj_to_room(obj, PROCAREA_DARKSTAR_TEMPLE);
				continue;
			}
			procarea_log_pc_linked_tree(obj, rp->number, "extracting");
		}
		extract_obj(obj);
	}
}

static void procarea_destroy_room(long vnum) {
	struct room_data* rp = real_roomp(vnum);
	if(rp == nullptr) {
		return;
	}

	/* redit sulla stanza: chiuso prima che il builder venga spostato a 3001. */
	EditorReleaseRoom(rp);
	procarea_clear_room_contents(rp);
	cleanout_room(rp);
#if HASH
	hash_remove(&Alarmud::room_db, vnum);
	free(rp);
#else
	room_remove(Alarmud::room_db, vnum);
#endif
}

void destroy_rooms(const std::vector<long>& room_vnums) {
	for(long vnum : room_vnums) {
		procarea_destroy_room(vnum);
	}
}

} // namespace procarea_internal

static bool procarea_instance_has_players(const ProcAreaInstance& inst) {
	for(long vnum : inst.room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(struct char_data* ch = rp->people; ch != nullptr; ch = ch->next_in_room) {
			if(IS_PC(ch)) {
				return true;
			}
		}
	}
	return false;
}

static void procarea_clear_timer_sync(ProcAreaInstance& inst) {
	const bool has = procarea_instance_has_players(inst);
	const time_t now = time(nullptr);
	if(has) {
		if(inst.clear_active_since == 0) {
			inst.clear_active_since = now;
		}
	} else if(inst.clear_active_since != 0) {
		inst.clear_active_sec +=
			static_cast<int>(std::max<time_t>(now - inst.clear_active_since, 0));
		inst.clear_active_since = 0;
	}
}

namespace {

static void procarea_capture_pc_reentry_on_death(char_data* ch);
static void procarea_restore_pc_reentries(const std::vector<char_data*>& group);

struct ProcFountainVeil {
	bool spirit_dismissed = false;
	time_t spirit_dismissed_at = 0;
	bool active = false;
	time_t opened_at = 0;
	time_t expires_at = 0;
};

static ProcFountainVeil g_fountain_veil {};
static constexpr int kFountainVeilLifetimeSec = 60;
/** Dopo un pull senza push, lo spirito della Dea torna dopo questo tempo.
 *  Quando il velo si dissolve (scadenza o ingresso di un gruppo) torna subito. */
static constexpr int kFountainSpiritReturnSec = 180;

/** Vortici solitari aperti, uno per PG (nome -> momento di apertura).
 *  Prima era un singolo vortice globale: due PG alla fontana si sovrascrivevano. */
static std::unordered_map<std::string, time_t> g_solo_vortices {};
/** Scade se nessuno entra; scompare subito all'ingresso. */
static constexpr int kSoloVortexLifetimeSec = 45;


[[nodiscard]] static char_data* procarea_group_leader(char_data* ch);

/** Equip indossato prima dell'ultimo poly, per nome del PG. Molte forme non
 *  possono indossare nulla: senza, chi entra cosi' perderebbe il diritto
 *  all'equip che porta con se'. */
static std::unordered_map<std::string, std::shared_ptr<const ProcGearSnapshot>> g_pre_poly_gear {};

using ProcGearSets = std::vector<std::shared_ptr<const ProcGearSnapshot>>;

/** Equip con cui body si presenta: quello indossato e, da poly, anche quello
 *  che aveva addosso prima di trasformarsi. */
[[nodiscard]] static ProcGearSets procarea_gear_sets(char_data* body) {
	ProcGearSets sets;
	char_data* pc = procarea_real_pc(body);
	if(pc == nullptr || GET_NAME(pc) == nullptr) {
		return sets;
	}
	sets.push_back(ProcAreaSnapshotGear(body, pc));
	if(pc != body) {
		const auto it = g_pre_poly_gear.find(GET_NAME(pc));
		if(it != g_pre_poly_gear.end()) {
			sets.push_back(it->second);
		}
	}
	return sets;
}

/** Potenza del PG reale con il migliore fra questi equip. */
[[nodiscard]] static float procarea_gear_sets_power(char_data* pc, const ProcGearSets& sets) {
	float best = 0.0f;
	for(const std::shared_ptr<const ProcGearSnapshot>& set : sets) {
		best = std::max(best, ProcAreaSnapshotPower(pc, *set));
	}
	return best;
}

/** Potenza che decide la difficolta'. Da poly vale almeno quella del PG reale
 *  con il suo equip, altrimenti trasformarsi abbasserebbe la dimensione. */
[[nodiscard]] static float procarea_difficulty_power(char_data* member) {
	float power = ProcAreaPowerIndex(member);
	char_data* pc = procarea_real_pc(member);
	if(pc != nullptr && pc != member) {
		power = std::max(power, procarea_gear_sets_power(pc, procarea_gear_sets(member)));
	}
	return power;
}

/** PG melee/basher: boss e trappole in solitaria possono avere ACT_MAGIC_USER.
 *  Cleric e' caster (non basher): in solo prende boss/trap/adds come gli altri non-basher. */
[[nodiscard]] static bool procarea_solo_owner_is_basher(char_data* ch) {
	return ch != nullptr && IS_PC(ch) &&
		   HasClass(ch, CLASS_WARRIOR | CLASS_BARBARIAN | CLASS_PALADIN | CLASS_RANGER |
						  CLASS_MONK);
}

/** Sentiero solitario: nessun compagno di gruppo (AFF_GROUP) in piazza con te. */
[[nodiscard]] static bool procarea_solo_entry_eligible(char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return false;
	}
	if(!IS_AFFECTED(ch, AFF_GROUP)) {
		return true;
	}
	char_data* leader = procarea_group_leader(ch);
	if(leader == nullptr) {
		return true;
	}
	const long room = ch->in_room;
	if(leader != ch && leader->in_room == room) {
		return false;
	}
	for(follow_type* fol = leader->followers; fol != nullptr; fol = fol->next) {
		char_data* member = fol->follower;
		if(member != nullptr && member != ch && IS_PC(member) &&
		   IS_AFFECTED(member, AFF_GROUP) && member->in_room == room) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] static const char* procarea_solo_entry_reject_reason(char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return "non puoi attraversare il vortice adesso.";
	}
	if(!IS_AFFECTED(ch, AFF_GROUP)) {
		return nullptr;
	}
	char_data* leader = procarea_group_leader(ch);
	if(leader == nullptr) {
		return nullptr;
	}
	const long room = ch->in_room;
	if(leader != ch && leader->in_room == room) {
		return "il capogruppo e' ancora in piazza con te.";
	}
	for(follow_type* fol = leader->followers; fol != nullptr; fol = fol->next) {
		char_data* member = fol->follower;
		if(member != nullptr && member != ch && IS_PC(member) &&
		   IS_AFFECTED(member, AFF_GROUP) && member->in_room == room) {
			return "un compagno di gruppo e' ancora in piazza con te.";
		}
	}
	return nullptr;
}

[[nodiscard]] static bool procarea_resolve_solo_entry(char_data* ch, float& eq_index,
													  int& max_level) {
	eq_index = 0.0f;
	max_level = 0;
	if(ch == nullptr || !IS_PC(ch)) {
		return false;
	}
	if(GetMaxLevel(ch) < PROCAREA_MIN_LEVEL) {
		return false;
	}
	eq_index = procarea_difficulty_power(ch);
	max_level = std::min(GetMaxLevel(ch), PROCAREA_PC_MAX_LEVEL);
	return true;
}


[[nodiscard]] static char_data* procarea_group_leader(char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return ch;
	}
	char_data* leader = ch;
	while(leader->master != nullptr && IS_PC(leader->master) &&
		  IS_AFFECTED(leader->master, AFF_GROUP)) {
		leader = leader->master;
	}
	return leader;
}

[[nodiscard]] static bool procarea_party_member_ready(char_data* member, long room) {
	return member != nullptr && IS_PC(member) && member->in_room == room &&
		   GET_POS(member) >= POSITION_STANDING && member->specials.fighting == nullptr;
}

static void procarea_party_add_unique(std::vector<char_data*>& party, char_data* member,
									  long room) {
	if(!procarea_party_member_ready(member, room)) {
		return;
	}
	if(std::find(party.begin(), party.end(), member) != party.end()) {
		return;
	}
	party.push_back(member);
}

[[nodiscard]] static std::vector<char_data*> procarea_party_in_room(char_data* ch) {
	std::vector<char_data*> party;
	if(ch == nullptr || !IS_PC(ch)) {
		return party;
	}
	const long room = ch->in_room;
	if(!IS_AFFECTED(ch, AFF_GROUP)) {
		procarea_party_add_unique(party, ch, room);
		for(follow_type* fol = ch->followers; fol != nullptr; fol = fol->next) {
			procarea_party_add_unique(party, fol->follower, room);
		}
		return party;
	}

	char_data* leader = procarea_group_leader(ch);
	procarea_party_add_unique(party, leader, room);
	for(follow_type* fol = leader->followers; fol != nullptr; fol = fol->next) {
		char_data* member = fol->follower;
		if(member != nullptr && IS_PC(member) && IS_AFFECTED(member, AFF_GROUP)) {
			procarea_party_add_unique(party, member, room);
		}
	}
	return party;
}

[[nodiscard]] static float procarea_group_equipment_index(
	const std::vector<char_data*>& group) {
	if(group.empty()) {
		return 0.0f;
	}
	float sum = 0.0f;
	for(char_data* member : group) {
		sum += GetCharBonusIndex(member);
	}
	return sum / static_cast<float>(group.size());
}

[[nodiscard]] static float procarea_group_power_index(const std::vector<char_data*>& group) {
	if(group.empty()) {
		return 0.0f;
	}
	float sum = 0.0f;
	float peak = 0.0f;
	for(char_data* member : group) {
		const float power = procarea_difficulty_power(member);
		sum += power;
		peak = std::max(peak, power);
	}
	const float avg = sum / static_cast<float>(group.size());
	return PROCAREA_GROUP_POWER_AVG_WEIGHT * avg + PROCAREA_GROUP_POWER_MAX_WEIGHT * peak;
}

[[nodiscard]] static int procarea_legacy_template_band(float eq_index) {
	if(eq_index < 2500.0f) {
		return 0;
	}
	if(eq_index < 4500.0f) {
		return 1;
	}
	if(eq_index < 6500.0f) {
		return 2;
	}
	if(eq_index < 8500.0f) {
		return 3;
	}
	if(eq_index < 10500.0f) {
		return 4;
	}
	return 5;
}

static void procarea_log_index_comparison(const char* context, const char* name,
										  float legacy_eq, float power_index) {
	const char* who = (name != nullptr && *name != '\0') ? name : "?";
	const int legacy_band = procarea_legacy_template_band(legacy_eq) + 1;
	const int power_band =
		procarea_internal::template_band_from_power(power_index) + 1;
	const int effective_band =
		procarea_internal::effective_band_from_power(power_index) + 1;
	mudlog(LOG_CHECK,
		   "procarea %s '%s': legacy eq %.0f (band %d) -> power %.0f (fascia %d, effettiva %d)",
		   context, who, legacy_eq, legacy_band, power_index, power_band, effective_band);
}

[[nodiscard]] static const char* procarea_log_pc_name(char_data* ch) {
	if(ch == nullptr) {
		return "?";
	}
	const char* name = GET_NAME(ch);
	return (name != nullptr && *name != '\0') ? name : "?";
}

static void procarea_log_instance_action(char_data* ch, const char* verb,
										 const ProcAreaInstance* inst, const char* extra = nullptr) {
	std::ostringstream os;
	os << "procarea: " << verb << " '" << procarea_log_pc_name(ch) << "' room "
	   << (ch != nullptr ? ch->in_room : 0L);
	if(inst != nullptr) {
		os << " instance #" << inst->id << " (" << (inst->solo_mode ? "solo" : "group")
		   << ", entrance " << inst->entrance_vnum << ")";
	}
	if(extra != nullptr && *extra != '\0') {
		os << ' ' << extra;
	}
	mudlog(LOG_CHECK, os.str().c_str());
}

[[nodiscard]] static char_data* procarea_immortal_notify_recipient(descriptor_data* desc) {
	if(desc == nullptr || desc->connected) {
		return nullptr;
	}
	if(desc->original != nullptr && IS_IMMORTALE(desc->original)) {
		return desc->original;
	}
	if(desc->character != nullptr && IS_IMMORTALE(desc->character)) {
		return desc->character;
	}
	return nullptr;
}

static void procarea_notify_immortals_index_comparison(const char* context, const char* owner,
													   float legacy_eq, float power_index) {
	const int nominal = procarea_internal::template_band_from_power(power_index) + 1;
	const int effective = procarea_internal::effective_band_from_power(power_index) + 1;
	std::ostringstream msg;
	msg << "[debug procarea]";
	if(context != nullptr && *context != '\0') {
		msg << ' ' << context;
	}
	if(owner != nullptr && *owner != '\0') {
		msg << " '" << owner << '\'';
	}
	msg << ": legacy eq " << std::fixed << std::setprecision(0) << legacy_eq << " (band "
		<< (procarea_legacy_template_band(legacy_eq) + 1) << ") -> potenza " << power_index
		<< " (fascia " << nominal << '/' << PROCAREA_TEMPLATE_BANDS;
	if(effective != nominal) {
		msg << ", effettiva " << effective;
	}
	msg << ")\n\r";
	const std::string text = msg.str();
	for(descriptor_data* desc = descriptor_list; desc != nullptr; desc = desc->next) {
		if(char_data* recipient = procarea_immortal_notify_recipient(desc); recipient != nullptr) {
			send_to_char(text.c_str(), recipient);
		}
	}
}

[[nodiscard]] static int procarea_group_max_level(const std::vector<char_data*>& group) {
	int max_level = 0;
	for(char_data* member : group) {
		if(member == nullptr) {
			continue;
		}
		max_level = std::max(max_level,
							 std::min(GetMaxLevel(member), PROCAREA_PC_MAX_LEVEL));
	}
	return max_level;
}


[[nodiscard]] static bool procarea_group_can_enter(const std::vector<char_data*>& group) {
	if(group.empty()) {
		return false;
	}
	for(char_data* member : group) {
		if(GetMaxLevel(member) < PROCAREA_MIN_LEVEL) {
			return false;
		}
	}
	return true;
}

[[nodiscard]] static bool procarea_resolve_entry(char_data* ch, float& group_eq_index) {
	group_eq_index = 0.0f;
	const std::vector<char_data*> party = procarea_party_in_room(ch);
	if(!procarea_group_can_enter(party)) {
		return false;
	}
	group_eq_index = procarea_group_power_index(party);
	return true;
}

static void procarea_destroy_instance(int instance_id) {
	ProcAreaInstance* inst = procarea_internal::find_instance(instance_id);
	if(inst == nullptr) {
		return;
	}

	procarea_internal::release_hireling(*inst, false);

	const std::vector<long> rooms = inst->room_vnums;
	procarea_clear_timer_sync(*inst);
	procarea_records_flush_deferred();
	if(inst->exit_portal_open) {
		procarea_records_on_instance_end(*inst);
	}
	procarea_internal::clear_world_links(*inst);
	procarea_internal::destroy_rooms(rooms);

	const auto it = std::find_if(procarea_internal::g_instances.begin(), procarea_internal::g_instances.end(),
								 [instance_id](const ProcAreaInstance& candidate) {
									 return candidate.id == instance_id;
								 });
	if(it != procarea_internal::g_instances.end()) {
		procarea_internal::g_instances.erase(it);
	}

	mudlog(LOG_CHECK, "procarea: destroyed instance %d", instance_id);
}

[[nodiscard]] static int procarea_clear_active_seconds(ProcAreaInstance& inst) {
	procarea_clear_timer_sync(inst);
	int total = inst.clear_active_sec;
	if(inst.clear_active_since != 0) {
		total += static_cast<int>(time(nullptr) - inst.clear_active_since);
	}
	return std::max(1, total);
}

static void procarea_clear_timer_on_room_change(long from_vnum, long to_vnum) {
	if(procarea_is_generated_room(from_vnum)) {
		procarea_touch_instance_activity(from_vnum);
	}
	if(procarea_is_generated_room(to_vnum)) {
		procarea_touch_instance_activity(to_vnum);
	}
}

static void procarea_maybe_clear_reentry_grace(ProcAreaInstance& inst) {
	if(inst.member_saved_load_room.empty()) {
		inst.reentry_grace_until = 0;
	}
}

static void procarea_clear_expired_reentry_saves(ProcAreaInstance& inst, time_t now) {
	if(inst.member_saved_load_room.empty()) {
		return;
	}
	if(inst.reentry_grace_until != 0 && now >= inst.reentry_grace_until) {
		inst.member_saved_load_room.clear();
		inst.member_saved_start_room.clear();
		inst.member_saved_hometown.clear();
		inst.reentry_grace_until = 0;
		mudlog(LOG_CHECK,
			   "procarea: instance %d re-entry grace expired, cleared pending saves",
			   inst.id);
	}
}

[[nodiscard]] static bool procarea_instance_blocks_stale_cleanup(const ProcAreaInstance& inst,
																 time_t now) {
	if(inst.member_saved_load_room.empty()) {
		return false;
	}
	return inst.reentry_grace_until != 0 && now < inst.reentry_grace_until;
}

static void procarea_touch_instance(int instance_id) {
	ProcAreaInstance* inst = procarea_internal::find_instance(instance_id);
	if(inst != nullptr) {
		inst->last_activity = time(nullptr);
	}
}

[[nodiscard]] static const char* procarea_instance_owner_key(struct char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return nullptr;
	}
	if(ch->master != nullptr && IS_PC(ch->master)) {
		return GET_NAME(ch->master);
	}
	return GET_NAME(ch);
}

[[nodiscard]] static bool procarea_instance_has_member(const ProcAreaInstance& inst,
													   const char* name) {
	if(name == nullptr || *name == '\0') {
		return false;
	}
	for(const std::string& member : inst.member_names) {
		if(member == name) {
			return true;
		}
	}
	return false;
}

[[nodiscard]] static std::string procarea_entry_power_key(char_data* member) {
	char_data* real = procarea_real_pc(member);
	const char* name = real != nullptr ? GET_NAME(real) : GET_NAME(member);
	if(name == nullptr) {
		return {};
	}
	return std::string(name);
}

/** Registra l'equip d'ingresso del PG solo la prima volta: rientri o pezzi
 *  tolti dentro non cambiano la base del tetto wear. */
static void procarea_record_entry_gear(ProcAreaInstance& inst, char_data* member) {
	if(member == nullptr || !IS_PC(member)) {
		return;
	}
	const std::string key = procarea_entry_power_key(member);
	if(key.empty() || inst.entry_gear_by_pc.find(key) != inst.entry_gear_by_pc.end()) {
		return;
	}
	inst.entry_gear_by_pc.emplace(key, procarea_gear_sets(member));
}

static void procarea_record_instance_members(ProcAreaInstance& inst,
											 const std::vector<char_data*>& group) {
	for(char_data* member : group) {
		if(member == nullptr || !IS_PC(member)) {
			continue;
		}
		const char* name = GET_NAME(member);
		if(name == nullptr || *name == '\0') {
			continue;
		}
		if(!procarea_instance_has_member(inst, name)) {
			inst.member_names.emplace_back(name);
		}
		procarea_record_entry_gear(inst, member);
	}
}

[[nodiscard]] static procarea_internal::ProcAreaInstance* procarea_find_instance_for_ch(struct char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return nullptr;
	}
	const char* const self = GET_NAME(ch);
	const char* const owner_key = procarea_instance_owner_key(ch);
	for(ProcAreaInstance& inst : procarea_internal::g_instances) {
		if(owner_key != nullptr && inst.owner_name == owner_key) {
			return &inst;
		}
		if(procarea_instance_has_member(inst, self)) {
			return &inst;
		}
	}
	if(IS_AFFECTED(ch, AFF_GROUP)) {
		char_data* leader = procarea_group_leader(ch);
		const char* leader_name = GET_NAME(leader);
		if(leader_name != nullptr && *leader_name != '\0') {
			for(ProcAreaInstance& inst : procarea_internal::g_instances) {
				if(inst.owner_name == leader_name) {
					return &inst;
				}
			}
		}
	}
	return nullptr;
}


/** Margine sull'equip d'ingresso, in punti potenza. */
static constexpr float kProcEntryGearSlack = 75.0f;

/** Vero se l'equip indossato da body (con obj nello slot slot; slot < 0 = equip
 *  attuale) vale al massimo quanto quello d'ingresso + margine. I due equip sono
 *  misurati ora, sullo stesso PG reale: edit compresi, spell e forma esclusi.
 *  Senza record d'ingresso passa. value e limit servono per il messaggio. */
[[nodiscard]] static bool procarea_entry_gear_allows(const ProcAreaInstance& inst, char_data* body,
													 int slot, struct obj_data* obj, float& value,
													 float& limit) {
	char_data* pc = procarea_real_pc(body);
	if(pc == nullptr) {
		return true;
	}
	const auto it = inst.entry_gear_by_pc.find(procarea_entry_power_key(body));
	if(it == inst.entry_gear_by_pc.end()) {
		return true;
	}
	limit = procarea_gear_sets_power(pc, it->second) + kProcEntryGearSlack;
	value = ProcAreaWornPower(pc, body, slot, obj);
	return value <= limit;
}

/** Controllo al rientro nella dimensione, in solitaria e in gruppo. */
[[nodiscard]] static bool procarea_guard_instance_entry(char_data* ch, long dest) {
	if(ch == nullptr || !IS_PC(ch) || real_roomp(dest) == nullptr) {
		return true;
	}
	const ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(dest);
	if(inst == nullptr || procarea_internal::find_instance_by_vnum(ch->in_room) == inst) {
		return true;
	}
	float value = 0.0f;
	float limit = 0.0f;
	if(procarea_entry_gear_allows(*inst, ch, -1, nullptr, value, limit)) {
		return true;
	}
	std::ostringstream os;
	os << "La dimensione rifiuta il passaggio: quello che indossi supera l'equipaggiamento "
		  "d'ingresso ("
	   << static_cast<int>(std::lround(value)) << " / " << static_cast<int>(std::lround(limit))
	   << ").\n\r"
	   << "Cambiati e riprova.\n\r";
	send_to_char(os.str().c_str(), ch);
	procarea_log_instance_action(ch, "entry gear denied", inst, "gear above entry");
	return false;
}

[[nodiscard]] static bool procarea_teleport_char(struct char_data* ch, long dest,
												 bool announce_departure) {
	if(ch == nullptr || real_roomp(dest) == nullptr) {
		return false;
	}

	if(!procarea_guard_instance_entry(ch, dest)) {
		return false;
	}

	if(announce_departure) {
		act("$n scompare in un vortice di nebbia.", TRUE, ch, nullptr, nullptr, TO_ROOM);
	}

	if(ch->specials.fighting) {
		stop_fighting(ch);
	}

	const long from_vnum = ch->in_room;
	if(procarea_is_generated_room(from_vnum) &&
	   (!procarea_is_generated_room(dest) ||
		procarea_vnum_to_instance(from_vnum) != procarea_vnum_to_instance(dest))) {
		ProcAreaInstance* left = procarea_internal::find_instance_by_vnum(from_vnum);
		if(left != nullptr && left->solo_mode && left->hireling != nullptr) {
			char_data* real = procarea_real_pc(ch);
			const char* nm = real != nullptr ? GET_NAME(real) : GET_NAME(ch);
			if(nm != nullptr && !str_cmp(nm, left->owner_name.c_str())) {
				procarea_internal::release_hireling(*left, false);
			}
		}
	}
	char_from_room(ch);
	char_to_room(ch, dest);
	procarea_clear_timer_on_room_change(from_vnum, dest);
	act("$n emerge dalla nebbia.", TRUE, ch, nullptr, nullptr, TO_ROOM);
	do_look(ch, "", CMD_LOOK);
	return true;
}

static bool procarea_teleport_solo(char_data* ch, long dest) {
	if(ch == nullptr || real_roomp(dest) == nullptr) {
		return false;
	}
	if(!procarea_guard_instance_entry(ch, dest)) {
		return false;
	}
	act("$n viene risucchiat$b da un vortice effimero sopra la fontana.", TRUE, ch, nullptr, nullptr,
		TO_ROOM);
	return procarea_teleport_char(ch, dest, false);
}

static bool procarea_teleport_party(const std::vector<char_data*>& party, long dest) {
	bool any = false;
	for(size_t i = 0; i < party.size(); ++i) {
		if(procarea_teleport_char(party[i], dest, i == 0)) {
			any = true;
		}
	}
	return any;
}

static bool procarea_teleport_group(char_data* ch, long dest) {
	return procarea_teleport_party(procarea_party_in_room(ch), dest);
}

static void procarea_send_fountain_plaza(const char* msg) {
	struct room_data* plaza = real_roomp(PROCAREA_FOUNTAIN_ROOM);
	if(plaza == nullptr || msg == nullptr) {
		return;
	}
	for(char_data* person = plaza->people; person != nullptr; person = person->next_in_room) {
		if(IS_PC(person) && person->desc != nullptr) {
			send_to_char(msg, person);
		}
	}
}

static void procarea_restore_fountain_spirit(bool announce) {
	if(!g_fountain_veil.spirit_dismissed) {
		return;
	}
	g_fountain_veil.spirit_dismissed = false;
	g_fountain_veil.spirit_dismissed_at = 0;

	if(!announce) {
		return;
	}

	procarea_send_fountain_plaza(
		"\n\r$c0010Un filo di luce livida ricade sul bordo della fontana:\n\r"
		"lo spirito della $c0014Dea DarkStar$c0010 riprende a vegliare sul bacino,\n\r"
		"muto ed immobile.$c0007\n\r\n\r");
}

static void procarea_dissolve_fountain_veil(bool announce) {
	if(!g_fountain_veil.active) {
		return;
	}
	g_fountain_veil.active = false;
	g_fountain_veil.opened_at = 0;
	g_fountain_veil.expires_at = 0;

	if(announce) {
		procarea_send_fountain_plaza(
			"\n\r$c0010Un sibilo lontano attraversa la piazza:\n\r"
			"la bruma viene risucchiata verso il centro, come marea al rovescio.$c0007\n\r");
		procarea_send_fountain_plaza(
			"$c0010Il vortice $c0014implode$c0010 in un battito\n\r"
			"d'ali d'acqua silenzioso.$c0007\n\r");
		procarea_send_fountain_plaza(
			"$c0010La Fontana della Vita ricompare al suo posto,\n\r"
			"lucida ed immobile... come se la nebbia non fosse mai passata.$c0007\n\r");
	}

	procarea_restore_fountain_spirit(announce);
}

static void procarea_dismiss_fountain_spirit(struct char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return;
	}

	if(procarea_internal::find_instance_by_vnum(ch->in_room) != nullptr) {
		send_to_char("Sei gia' oltre il velo del mondo.\n\r", ch);
		return;
	}

	if(ch->specials.fighting) {
		send_to_char("Non puoi disturbare la fontana mentre combatti.\n\r", ch);
		return;
	}

	if(g_fountain_veil.spirit_dismissed) {
		send_to_char(
			"Non c'e' piu' nulla da strappare al bacino:\n\r"
			"lo spirito della Dea e' gia' lontano.\n\r",
			ch);
		return;
	}

	if(g_fountain_veil.active) {
		send_to_char("La nebbia turbinante rende impossibile raggiungere lo spirito.\n\r", ch);
		return;
	}

	const time_t now = time(nullptr);
	g_fountain_veil.spirit_dismissed = true;
	g_fountain_veil.spirit_dismissed_at = now;

	send_to_char(
		"Ti aggrappi al bordo scivoloso e $c0014tira$c0007:\n\r"
		"l'acqua si incupisce, come se qualcuno respirasse sotto la pietra.\n\r",
		ch);
	send_to_char(
		"Una figura eterea si stacca dalla schiuma...\n\r"
		"$c0014DarkStar Luce Oscura$c0007 ti fissa un istante,\n\r"
		"poi viene risucchiata verso l'alto.\n\r",
		ch);
	act("$n tira con forza la Fontana della Vita.", TRUE, ch, nullptr, nullptr, TO_ROOM);

	procarea_send_fountain_plaza(
		"\n\r$c0010La Fontana della Vita vibra:\n\r"
		"un'aura di $c0014luce oscura$c0010 si stacca dal centro del bacino,\n\r"
		"sospesa tra cielo ed acqua.$c0007\n\r");
	procarea_send_fountain_plaza(
		"$c0010Per un attimo la $c0014Dea DarkStar$c0010 sembra volersi opporre...\n\r"
		"poi lo spirito svanisce nel cielo di Myst,\n\r"
		"lasciando l'acqua limpida e muta.$c0007\n\r");
	procarea_send_fountain_plaza(
		"$c0015Il presidio divino e' caduto.$c0010\n\r"
		"Ora la fontana obbedisce solo a chi osa spingerla.$c0007\n\r");
}

static void procarea_invoke_fountain_veil(struct char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return;
	}

	if(procarea_internal::find_instance_by_vnum(ch->in_room) != nullptr) {
		send_to_char("Sei gia' oltre il velo del mondo.\n\r", ch);
		return;
	}

	if(ch->specials.fighting) {
		send_to_char("Non puoi convocare la nebbia mentre combatti.\n\r", ch);
		return;
	}

	if(!g_solo_vortices.empty()) {
		send_to_char(
			"Un vortice solitario turbinando sopra l'acqua\n\r"
			"impedisce alla nebbia di radunarsi.\n\r",
			ch);
		return;
	}

	if(!g_fountain_veil.spirit_dismissed) {
		send_to_char(
			"L'acqua resiste, ancora protetta da un residuo divino.\n\r"
			"Allontana prima lo spirito della Dea $c0014tirando via la fontana$c0007.\n\r",
			ch);
		return;
	}

	const time_t now = time(nullptr);
	if(g_fountain_veil.active) {
		/* Nessun rinnovo: il velo scade comunque dopo kFountainVeilLifetimeSec. */
		send_to_char(
			"La nebbia risponde al tuo tocco e si infittisce,\n\r"
			"turbinando piu' bassa intorno al bacino.\n\r",
			ch);
		act("$n sfiora ancora la fontana: il velo di bruma si addensa.", TRUE, ch, nullptr, nullptr,
			TO_ROOM);
		return;
	}

	g_fountain_veil.active = true;
	g_fountain_veil.opened_at = now;
	g_fountain_veil.expires_at = now + kFountainVeilLifetimeSec;

	send_to_char(
		"Appoggi le mani sulla pietra fredda:\n\r"
		"sotto l'acqua qualcosa $c0014trema$c0007,\n\r"
		"come un respiro trattenuto da secoli.\n\r",
		ch);
	send_to_char(
		"Un rantolo sommerso risponde alla tua spinta...\n\r"
		"e il mondo sembra inclinarsi verso il basso.\n\r",
		ch);
	act("$n preme contro la Fontana della Vita.", TRUE, ch, nullptr, nullptr, TO_ROOM);

	procarea_send_fountain_plaza(
		"\n\r$c0010Gocce si staccano dal bordo della fontana\n\r"
		"e svaniscono in vapore prima di toccare il selciato.$c0007\n\r");
	procarea_send_fountain_plaza(
		"$c0010$c0014Un velo di nebbia argentata$c0010 si alza dal bacino,\n\r"
		"lambisce le statue e ammorbidisce i contorni dei palazzi.$c0007\n\r");
	procarea_send_fountain_plaza(
		"$c0010Per un istante la fontana sembra $c0014dissolversi$c0010 nel nulla;\n\r"
		"al suo posto danza un turbine di bruma silente,\n\r"
		"largo quanto la piazza.$c0007\n\r");
	procarea_send_fountain_plaza(
		"$c0015I rumori di Myst si affievoliscono.$c0010\n\r"
		"Resta solo un sussurro d'acqua\n\r"
		"ed un gelido invito ad entrare nella $c0014nebbia$c0010.$c0007\n\r");
}

[[nodiscard]] static bool procarea_solo_vortex_open_for(const char* name) {
	if(name == nullptr || *name == '\0') {
		return false;
	}
	return g_solo_vortices.find(name) != g_solo_vortices.end();
}

static void procarea_clear_solo_vortex(struct char_data* ch, bool announce) {
	const char* name = ch != nullptr ? GET_NAME(ch) : nullptr;
	if(name == nullptr || *name == '\0') {
		return;
	}
	if(g_solo_vortices.erase(name) == 0) {
		return;
	}
	if(announce) {
		procarea_send_fountain_plaza(
			"\n\r$c0010Il vortice solitario si spegne:\n\r"
			"resta solo il riflesso della fontana.$c0007\n\r");
	}
}

static void procarea_invoke_solo_vortex(struct char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return;
	}

	if(procarea_internal::find_instance_by_vnum(ch->in_room) != nullptr) {
		send_to_char("Sei gia' oltre il velo del mondo.\n\r", ch);
		return;
	}

	if(ch->specials.fighting) {
		send_to_char("Non puoi sfiorare la fontana mentre combatti.\n\r", ch);
		return;
	}

	if(ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		return;
	}

	if(!procarea_solo_entry_eligible(ch)) {
		const char* reason = procarea_solo_entry_reject_reason(ch);
		procarea_log_instance_action(ch, "solo vortex touch rejected", nullptr,
									 reason != nullptr ? reason : "not eligible");
		if(reason != nullptr) {
			std::ostringstream os;
			os << "Il sentiero solitario si rifiuta: " << reason << "\n\r";
			send_to_char(os.str().c_str(), ch);
		} else {
			send_to_char("Il sentiero solitario si rifiuta: non puoi entrare adesso.\n\r", ch);
		}
		return;
	}

	ProcAreaInstance* existing = procarea_find_instance_for_ch(ch);
	if(existing != nullptr && !existing->solo_mode) {
		procarea_log_instance_action(ch, "solo vortex touch rejected", existing,
									 "has group instance");
		send_to_char(
			"Hai gia' una Dimensione Effimera di gruppo.\n\r"
			"Usa $c0014enter nebbia$c0007 per rientrare.\n\r",
			ch);
		return;
	}

	/* Il velo di gruppo blocca solo le nuove solitarie: chi ha gia' un'istanza
	 * solo deve poter rientrare anche se un altro PG ha spinto la fontana. */
	if(g_fountain_veil.active && existing == nullptr) {
		procarea_log_instance_action(ch, "solo vortex touch rejected", nullptr,
									 "group veil active");
		send_to_char(
			"Il velo di nebbia di gruppo avvolge la fontana.\n\r"
			"Attendi che si dissolva, oppure $c0014entra nella nebbia$c0007.\n\r",
			ch);
		return;
	}

	const char* name = GET_NAME(ch);
	if(name == nullptr || *name == '\0') {
		return;
	}

	g_solo_vortices[name] = time(nullptr);

	if(existing != nullptr && existing->solo_mode) {
		procarea_log_instance_action(ch, "solo vortex opened for re-entry", existing, nullptr);
	} else {
		procarea_log_instance_action(ch, "solo vortex opened for new entry", nullptr, nullptr);
	}

	send_to_char(
		"Appoggi le dita sull'acqua gelida:\n\r"
		"la fontana risponde solo a te, come ad un nome pronunciato a voce bassa.\n\r",
		ch);
	send_to_char(
		"Sul bacino si apre un $c0014vortice stretto$c0007, effimero e silente.\n\r"
		"Una voce rimbomba nella tua testa,\n\r"
		"ti sta incitando: $c0014entra nel vortice$c0007.\n\r",
		ch);
	act("$n sfiora la Fontana della Vita: un vortice silente le cresce sopra.", TRUE, ch, nullptr,
		nullptr, TO_ROOM);
}

static void procarea_enter_via_solo_vortex(struct char_data* ch) {
	if(!IS_PC(ch)) {
		return;
	}

	if(procarea_internal::find_instance_by_vnum(ch->in_room) != nullptr) {
		send_to_char("Sei gia' dentro una Dimensione Effimera.\n\r", ch);
		return;
	}

	if(ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		send_to_char(
			"Il vortice solitario si apre solo davanti alla Fontana della Vita.\n\r",
			ch);
		return;
	}

	if(ch->specials.fighting) {
		send_to_char("Non puoi entrare nel vortice mentre combatti.\n\r", ch);
		return;
	}

	if(!procarea_solo_entry_eligible(ch)) {
		const char* reason = procarea_solo_entry_reject_reason(ch);
		if(reason != nullptr) {
			std::ostringstream os;
			os << "Il vortice si chiude: " << reason << "\n\r";
			send_to_char(os.str().c_str(), ch);
		} else {
			send_to_char("Il vortice si chiude: non puoi entrare adesso.\n\r", ch);
		}
		procarea_log_instance_action(ch, "solo vortex enter rejected", nullptr,
									 reason != nullptr ? reason : "not eligible");
		procarea_clear_solo_vortex(ch, false);
		return;
	}

	const char* name = GET_NAME(ch);
	if(name == nullptr || *name == '\0') {
		return;
	}

	ProcAreaInstance* existing = procarea_find_instance_for_ch(ch);
	if(existing != nullptr) {
		if(!existing->solo_mode) {
			send_to_char(
				"La nebbia di gruppo ti lega a un'altra dimensione.\n\r"
				"$c0014Entra nella nebbia$c0007 per tornarci.\n\r",
				ch);
			return;
		}
		if(existing->entrance_vnum <= 0 || real_roomp(existing->entrance_vnum) == nullptr) {
			procarea_log_instance_action(ch, "solo vortex re-entry failed", existing,
									   "entrance room missing");
			send_to_char("La tua Dimensione Solitaria non risponde piu'.\n\r", ch);
			return;
		}
		if(!procarea_solo_vortex_open_for(name)) {
			procarea_log_instance_action(ch, "solo vortex re-entry blocked", existing,
									   "vortex not open (touch fontana first)");
			send_to_char(
				"Prima devi richiamare il vortice, ti basta $c0014toccare la fontana$c0007.\n\r",
				ch);
			return;
		}
		procarea_record_instance_members(*existing, { ch });
		if(!procarea_guard_instance_entry(ch, existing->entrance_vnum)) {
			return;
		}
		procarea_log_instance_action(ch, "solo vortex re-entry", existing, nullptr);
		send_to_char(
			"Il vortice ti riconosce e ti risucchia di nuovo nel sentiero solitario.\n\r",
			ch);
		procarea_clear_solo_vortex(ch, true);
		if(!procarea_teleport_solo(ch, existing->entrance_vnum)) {
			return;
		}
		if(!existing->crystal_resolved) {
			procarea_send_crystal_entrance_brief(ch);
		}
		procarea_restore_pc_reentries({ ch });
		procarea_touch_instance(existing->id);
		return;
	}

	if(!procarea_solo_vortex_open_for(name)) {
		if(g_fountain_veil.active) {
			procarea_log_instance_action(ch, "solo vortex new entry blocked", nullptr,
										 "vortex not open, group veil active");
			send_to_char(
				"Non c'e' alcun vortice che ti appartenga:\n\r"
				"il velo di nebbia di gruppo avvolge la fontana e non lo lascia aprire.\n\r"
				"Attendi che si dissolva, oppure $c0014entra nella nebbia$c0007.\n\r",
				ch);
			return;
		}
		procarea_log_instance_action(ch, "solo vortex new entry blocked", nullptr,
									 "vortex not open (touch fontana first)");
		send_to_char(
			"Non c'e' alcun vortice che ti appartenga.\n\r"
			"$c0014Tocca la fontana$c0007 per aprirlo.\n\r",
			ch);
		return;
	}

	float eq_index = 0.0f;
	int max_level = 0;
	if(!procarea_resolve_solo_entry(ch, eq_index, max_level)) {
		send_to_char("Il vortice non riconosce la tua essenza.\n\r", ch);
		procarea_clear_solo_vortex(ch, false);
		return;
	}
	const auto kit = procarea_internal::procarea_solo_kit_profile(ch, eq_index);
	const float legacy_eq = GetCharBonusIndex(ch);
	procarea_log_index_comparison("solo entry", name, legacy_eq, eq_index);
	procarea_notify_immortals_index_comparison("solo entry", name, legacy_eq, eq_index);
	{
		std::ostringstream kit_log;
		kit_log << "kit=" << kit.label << " tough=" << std::fixed << std::setprecision(2)
				<< kit.toughness_mult << " none=" << kit.corridor_none_mult
				<< " caster=" << kit.caster_keep_mult << " beholder=" << kit.beholder_mult;
		procarea_log_instance_action(ch, "solo vortex new entry requested", nullptr,
									 kit_log.str().c_str());
	}

	long entrance = 0;
	const int entry_max_hit = std::max(1, GET_MAX_HIT(ch));
	const int instance_id = procarea_internal::create_instance(
		eq_index, max_level, PROCAREA_FOUNTAIN_ROOM, entrance, name, true, 1,
		procarea_solo_owner_is_basher(ch), entry_max_hit, kit.toughness_mult,
		kit.corridor_none_mult, kit.caster_keep_mult, kit.label);
	if(instance_id < 0 || entrance <= 0) {
		send_to_char(
			"Il vortice trema e si spezza:\n\r"
			"l'aldila' rifiuta di aprirsi. Riprova tra poco.\n\r",
			ch);
		procarea_clear_solo_vortex(ch, false);
		return;
	}

	if(ProcAreaInstance* inst = procarea_internal::find_instance(instance_id); inst != nullptr) {
		procarea_record_instance_members(*inst, { ch });
		procarea_log_instance_action(ch, "solo vortex new entry", inst, nullptr);
	}

	procarea_send_fountain_plaza(
		"\n\r$c0010Il vortice solitario implode in un battito\n\r"
		"e la piazza torna immobile.$c0007\n\r");

	send_to_char(
		"Un solo passo dentro l'acqua...\n\r"
		"il mondo si stringe attorno a te, come un corridoio di specchi.\n\r",
		ch);
	std::ostringstream enter_msg;
	enter_msg << "$c0010Ti attende una $c0014Dimensione Solitaria$c0007 (potenza "
			  << std::fixed << std::setprecision(0) << eq_index << ").\n\r";
	send_to_char(enter_msg.str().c_str(), ch);

	procarea_clear_solo_vortex(ch, false);
	procarea_send_crystal_entry_spacing(ch);
	procarea_teleport_solo(ch, entrance);
	procarea_send_crystal_entrance_brief(ch);
	procarea_touch_instance(instance_id);
}

static void procarea_enter_via_veil(struct char_data* ch) {
	if(!IS_PC(ch)) {
		return;
	}

	if(procarea_internal::find_instance_by_vnum(ch->in_room) != nullptr) {
		send_to_char("Sei gia' dentro una Dimensione Effimera.\n\r", ch);
		return;
	}

	if(ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		send_to_char(
			"Il velo si apre solo davanti alla Fontana della Vita,\n\r"
			"in Piazza delle Nebbie.\n\r",
			ch);
		return;
	}

	if(!g_fountain_veil.spirit_dismissed) {
		send_to_char(
			"Una luce gelida ancora custodisce il bacino:\n\r"
			"devi prima allontanare lo spirito della Dea DarkStar\n\r"
			"$c0014tirando via la fontana$c0007.\n\r",
			ch);
		return;
	}

	if(!g_fountain_veil.active) {
		send_to_char(
			"Non c'e' alcun velo di nebbia da attraversare.\n\r"
			"Evocalo, ti basta spingere la fontana per farlo apparire.\n\r",
			ch);
		return;
	}

	if(ch->specials.fighting) {
		send_to_char("Non puoi entrare nella nebbia mentre combatti.\n\r", ch);
		return;
	}

	const std::vector<char_data*> party = procarea_party_in_room(ch);
	if(party.empty()) {
		send_to_char("Non sei pront$b per attraversare la nebbia.\n\r", ch);
		return;
	}

	if(IS_AFFECTED(ch, AFF_GROUP)) {
		char_data* leader = procarea_group_leader(ch);
		if(leader == nullptr || leader->in_room != PROCAREA_FOUNTAIN_ROOM) {
			send_to_char(
				"Il capogruppo deve essere in Piazza delle Nebbie con il gruppo.\n\r",
				ch);
			return;
		}
	}

	ProcAreaInstance* existing = procarea_find_instance_for_ch(ch);
	if(existing != nullptr) {
		if(existing->solo_mode) {
			send_to_char(
				"Hai una Dimensione Solitaria aperta.\n\r"
				"Sfiora la fontana ed $c0014entra nel vortice$c0007 per rientrare.\n\r",
				ch);
			return;
		}
		if(existing->entrance_vnum <= 0 || real_roomp(existing->entrance_vnum) == nullptr) {
			send_to_char("La Dimensione Effimera del gruppo non risponde piu'.\n\r", ch);
			return;
		}
		procarea_record_instance_members(*existing, party);
		/* Chi indossa piu' di quanto aveva all'ingresso resta fuori; se restano
		 * fuori tutti il velo non si consuma. */
		std::vector<char_data*> admitted;
		for(char_data* member : party) {
			if(procarea_guard_instance_entry(member, existing->entrance_vnum)) {
				admitted.push_back(member);
			}
		}
		if(admitted.empty()) {
			return;
		}
		procarea_log_instance_action(ch, "nebbia re-entry", existing, nullptr);
		for(char_data* member : admitted) {
			send_to_char(
				"La nebbia si riapre sul sentiero gia' aperto dal tuo gruppo:\n\r"
				"ti richiama dentro la Dimensione Effimera.\n\r",
				member);
		}
		act("$n ed il suo gruppo vengono risucchiati di nuovo nel vortice di nebbia.", TRUE,
			admitted[0], nullptr, nullptr, TO_ROOM);
		procarea_dissolve_fountain_veil(true);
		procarea_teleport_party(admitted, existing->entrance_vnum);
		procarea_restore_pc_reentries(admitted);
		if(!existing->crystal_resolved) {
			for(char_data* member : admitted) {
				procarea_send_crystal_entrance_brief(member);
			}
		}
		procarea_internal::sync_party_power_scale(*existing);
		procarea_touch_instance(existing->id);
		return;
	}

	const float legacy_eq = procarea_group_equipment_index(party);
	float group_eq_index = 0.0f;
	if(!procarea_resolve_entry(ch, group_eq_index)) {
		send_to_char(
			"La nebbia si rifiuta di riconoscere il gruppo:\n\r"
			"qualcuno non e' pronto, o non e' adatto.\n\r",
			ch);
		return;
	}
	char_data* owner_ch = IS_AFFECTED(ch, AFF_GROUP) ? procarea_group_leader(ch) : ch;
	const char* owner = owner_ch != nullptr ? GET_NAME(owner_ch) : GET_NAME(ch);
	procarea_log_index_comparison("group entry", owner, legacy_eq, group_eq_index);
	procarea_notify_immortals_index_comparison("group entry", owner, legacy_eq, group_eq_index);
	const int group_max_level = procarea_group_max_level(party);
	const int party_size = static_cast<int>(party.size());
	long entrance = 0;
	const int instance_id = procarea_internal::create_instance(group_eq_index, group_max_level,
													 PROCAREA_FOUNTAIN_ROOM, entrance, owner,
													 false, party_size);
	if(instance_id < 0 || entrance <= 0) {
		send_to_char(
			"La bruma trema, poi si spezza:\n\r"
			"l'aldila' rifiuta di aprirsi. Riprova tra poco.\n\r",
			ch);
		return;
	}

	if(ProcAreaInstance* inst = procarea_internal::find_instance(instance_id); inst != nullptr) {
		procarea_record_instance_members(*inst, party);
		procarea_log_instance_action(ch, "nebbia new entry", inst, nullptr);
	}

	procarea_send_fountain_plaza(
		"\n\r$c0010Il vortice $c0014si contrae$c0010 su se stesso\n\r"
		"con un suono di vetro sott'acqua.$c0007\n\r");

	for(char_data* member : party) {
		send_to_char(
			"Fai un passo... un solo passo...\n\r"
			"e la nebbia ti ruba il peso del corpo, la voce, persino il nome.\n\r",
			member);
		send_to_char(
			"Senti scale di ghiaccio sotto i piedi che non esistono,\n\r"
			"corridoi che si piegano come alghe al fondo di un mare dimenticato.\n\r",
			member);
		std::ostringstream enter_msg;
		enter_msg << "$c0010Oltre il velo attende una Dimensione Effimera$c0007 (potenza gruppo "
				  << std::fixed << std::setprecision(0) << group_eq_index << ").\n\r";
		send_to_char(enter_msg.str().c_str(), member);
	}

	if(!party.empty()) {
		act("$n ed il suo gruppo vengono risucchiati nel vortice di nebbia.", TRUE, party[0], nullptr,
			nullptr, TO_ROOM);
	}

	procarea_dissolve_fountain_veil(true);
	for(char_data* member : party) {
		procarea_send_crystal_entry_spacing(member);
	}
	procarea_teleport_party(party, entrance);
	procarea_restore_pc_reentries(party);
	for(char_data* member : party) {
		procarea_send_crystal_entrance_brief(member);
	}
	if(ProcAreaInstance* inst = procarea_internal::find_instance(instance_id); inst != nullptr) {
		procarea_internal::sync_party_power_scale(*inst);
	}
	procarea_touch_instance(instance_id);
}

static void procarea_tick_fountain_veil() {
	const time_t now = time(nullptr);
	bool vortex_expired = false;
	for(auto it = g_solo_vortices.begin(); it != g_solo_vortices.end();) {
		if(now > it->second + kSoloVortexLifetimeSec) {
			it = g_solo_vortices.erase(it);
			vortex_expired = true;
		} else {
			++it;
		}
	}
	if(vortex_expired) {
		procarea_send_fountain_plaza(
			"\n\r$c0010Il vortice solitario si spegne:\n\r"
			"resta solo il riflesso della fontana.$c0007\n\r");
	}
	if(g_fountain_veil.active && now > g_fountain_veil.expires_at) {
		procarea_send_fountain_plaza(
			"\n\r$c0010La nebbia si stanca:\n\r"
			"filamenti di bruma si distaccano dal vortice\n\r"
			"e svaniscono nel cielo di Myst.$c0007\n\r");
		procarea_dissolve_fountain_veil(true);
		return;
	}

	if(g_fountain_veil.spirit_dismissed && !g_fountain_veil.active &&
	   g_fountain_veil.spirit_dismissed_at > 0 &&
	   now > g_fountain_veil.spirit_dismissed_at + kFountainSpiritReturnSec) {
		procarea_restore_fountain_spirit(true);
	}
}

static void procarea_leave_via_portal(struct char_data* ch) {
	ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(ch->in_room);
	if(inst == nullptr) {
		send_to_char("Non sei in una Dimensione Effimera.\n\r", ch);
		return;
	}

	if(!inst->exit_portal_open) {
		send_to_char(
			"Devi ancora ripulire la Dimensione Effimera: il portale di ritorno non e' aperto.\n\r",
			ch);
		return;
	}

	if(ch->in_room != inst->boss_vnum) {
		send_to_char("Devi raggiungere la sala finale dove si e' aperto il portale.\n\r", ch);
		return;
	}

	const long dest =
		inst->return_room > 0 ? inst->return_room : PROCAREA_FOUNTAIN_ROOM;
	const std::vector<char_data*> group = procarea_party_in_room(ch);
	for(char_data* member : group) {
		send_to_char(
			"Attraversi il portale: un soffio gelido\n\r"
			"ti restituisce alla Piazza delle Nebbie.\n\r",
			member);
	}
	if(dest == PROCAREA_FOUNTAIN_ROOM) {
		for(char_data* member : group) {
			send_to_char(
				"La Fontana della Vita scintilla al sole, indifferente...\n\r"
				"come se non avesse mai chiuso occhio.\n\r",
				member);
		}
	}
	procarea_teleport_group(ch, dest);
	procarea_touch_instance(inst->id);
	procarea_maybe_destroy(inst->id);
}

[[nodiscard]] static bool procarea_prayer_requests_aid(const char* prayer) {
	if(prayer == nullptr || *prayer == '\0') {
		return false;
	}
	std::array<char, MAX_INPUT_LENGTH> lowered{};
	strncpy(lowered.data(), prayer, lowered.size() - 1);
	lowered[lowered.size() - 1] = '\0';
	for(char& c : lowered) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return strstr(lowered.data(), "aiuto") != nullptr;
}

[[nodiscard]] static bool procarea_prayer_requests_temple(const char* prayer) {
	if(prayer == nullptr || *prayer == '\0') {
		return false;
	}
	std::array<char, MAX_INPUT_LENGTH> lowered{};
	strncpy(lowered.data(), prayer, lowered.size() - 1);
	lowered[lowered.size() - 1] = '\0';
	for(char& c : lowered) {
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	}
	return strstr(lowered.data(), "tempio") != nullptr;
}

[[nodiscard]] static bool procarea_can_request_darkstar_aid(struct char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return false;
	}
	if(procarea_internal::find_instance_by_vnum(ch->in_room) != nullptr) {
		return true;
	}
	if(ch->in_room == PROCAREA_FOUNTAIN_ROOM) {
		return true;
	}
	if(ch->in_room == PROCAREA_DARKSTAR_TEMPLE && procarea_find_instance_for_ch(ch) != nullptr) {
		return true;
	}
	return false;
}

static std::unordered_map<std::string, time_t> g_procarea_darkstar_exit_until;

[[nodiscard]] static bool procarea_darkstar_exit_on_cooldown(char_data* ch, int& seconds_left) {
	seconds_left = 0;
	if(ch == nullptr || !IS_PC(ch)) {
		return false;
	}
	const char* name = GET_NAME(ch);
	if(name == nullptr || *name == '\0') {
		return false;
	}
	const auto it = g_procarea_darkstar_exit_until.find(name);
	if(it == g_procarea_darkstar_exit_until.end()) {
		return false;
	}
	const time_t now = time(nullptr);
	if(now >= it->second) {
		g_procarea_darkstar_exit_until.erase(it);
		return false;
	}
	seconds_left = static_cast<int>(it->second - now);
	return true;
}

static void procarea_mark_darkstar_exit_cooldown(const std::vector<char_data*>& group) {
	const time_t until = time(nullptr) + PROCAREA_DARKSTAR_EXIT_COOLDOWN_SEC;
	for(char_data* member : group) {
		if(member == nullptr || !IS_PC(member)) {
			continue;
		}
		const char* name = GET_NAME(member);
		if(name == nullptr || *name == '\0') {
			continue;
		}
		g_procarea_darkstar_exit_until[name] = until;
	}
}

[[nodiscard]] static bool procarea_group_darkstar_exit_blocked(const std::vector<char_data*>& group,
															  char_data*& blocked_member,
															  int& seconds_left) {
	for(char_data* member : group) {
		int left = 0;
		if(procarea_darkstar_exit_on_cooldown(member, left)) {
			blocked_member = member;
			seconds_left = left;
			return true;
		}
	}
	return false;
}

/** Messaggio TO_ROOM: accordo sesso ($b) se un solo PG, plurale "li" se gruppo. */
static void procarea_act_darkstar_mist_carry(char_data* lead, size_t party_size, bool to_temple) {
	if(lead == nullptr) {
		return;
	}
	if(to_temple) {
		if(party_size <= 1) {
			act("$n invoca DarkStar: la nebbia l$b avvolge e l$b conduce al tempio.", TRUE, lead,
				nullptr, nullptr, TO_ROOM);
		} else {
			act("$n invoca DarkStar: la nebbia li avvolge e li conduce al tempio.", TRUE, lead,
				nullptr, nullptr, TO_ROOM);
		}
		return;
	}
	if(party_size <= 1) {
		act("$n invoca DarkStar: la nebbia l$b risucchia di nuovo nella Dimensione Effimera.", TRUE,
			lead, nullptr, nullptr, TO_ROOM);
	} else {
		act("$n invoca DarkStar: la nebbia li risucchia di nuovo nella Dimensione Effimera.", TRUE,
			lead, nullptr, nullptr, TO_ROOM);
	}
}

static bool procarea_darkstar_aid_impl(struct char_data* ch, const char* prayer) {
	if(ch == nullptr || prayer == nullptr || !IS_PC(ch)) {
		return false;
	}
	if(!procarea_prayer_requests_aid(prayer)) {
		return false;
	}
	if(!procarea_can_request_darkstar_aid(ch)) {
		procarea_log_instance_action(
			ch, "darkstar prayer denied",
			procarea_find_instance_for_ch(ch),
			"wrong location (need instance, piazza, or temple with active instance)");
		send_to_char(
			"La preghiera si perde nel vento: DarkStar ti ascolta solo\n\r"
			"dalle Dimensioni Effimere o dalla Piazza delle Nebbie.\n\r",
			ch);
		return true;
	}
	if(real_roomp(PROCAREA_DARKSTAR_TEMPLE) == nullptr) {
		send_to_char("Il tempio di DarkStar non risponde.\n\r", ch);
		return true;
	}

	if(ch->specials.fighting) {
		send_to_char("Non puoi invocare DarkStar mentre combatti.\n\r", ch);
		return true;
	}

	const std::vector<char_data*> group = procarea_party_in_room(ch);
	if(group.empty()) {
		procarea_log_instance_action(ch, "darkstar prayer ignored", nullptr, "empty party");
		return true;
	}

	ProcAreaInstance* const in_inst = procarea_internal::find_instance_by_vnum(ch->in_room);
	if(in_inst != nullptr) {
		char_data* blocked = nullptr;
		int seconds_left = 0;
		if(procarea_group_darkstar_exit_blocked(group, blocked, seconds_left)) {
			std::ostringstream log_msg;
			log_msg << "procarea: darkstar exit blocked '" << procarea_log_pc_name(ch)
					<< "' room " << ch->in_room << " instance #" << in_inst->id << " ("
					<< (in_inst->solo_mode ? "solo" : "group") << ") cooldown "
					<< seconds_left << 's';
			mudlog(LOG_CHECK, log_msg.str().c_str());
			const int minutes = (seconds_left + 59) / 60;
			if(blocked == ch) {
				std::ostringstream os;
				os << "DarkStar ti ha gia' condotto al tempio: attendi ancora "
				   << minutes << " minut" << (minutes == 1 ? "o" : "i")
				   << " prima di invocarla di nuovo per uscire.\n\r";
				send_to_char(os.str().c_str(), ch);
			} else {
				std::ostringstream os;
				os << GET_NAME(blocked)
				   << " ha gia' invocato DarkStar di recente: il gruppo deve attendere ancora "
				   << minutes << " minut" << (minutes == 1 ? "o" : "i") << ".\n\r";
				send_to_char(os.str().c_str(), ch);
			}
			return true;
		}
		procarea_log_instance_action(ch, "darkstar exit to temple", in_inst, nullptr);
		/* Come rientro/rifugio: mist TO_ROOM nella stanza di partenza, poi teleporto. */
		if(!group.empty()) {
			procarea_act_darkstar_mist_carry(group[0], group.size(), true);
		}
		if(!procarea_teleport_group(ch, PROCAREA_DARKSTAR_TEMPLE)) {
			send_to_char(
				"La nebbia di DarkStar trema e fallisce: non riesci a lasciare\n\r"
				"la Dimensione Effimera in questo momento.\n\r",
				ch);
			return true;
		}
		for(char_data* member : group) {
			if(member == nullptr) {
				continue;
			}
			if(procarea_is_generated_room(member->in_room)) {
				send_to_char(
					"Qualcosa ti trattiene ancora oltre il velo: riprova tra poco.\n\r",
					member);
				continue;
			}
			send_to_char(
				"$c0014DarkStar Luce Oscura$c0007 distende un velo di nebbia argentea:\n\r"
				"la foresta del suo tempio ti accoglie.\n\r",
				member);
		}
		procarea_mark_darkstar_exit_cooldown(group);
		procarea_touch_instance(in_inst->id);
		return true;
	}

	ProcAreaInstance* const return_inst = procarea_find_instance_for_ch(ch);
	if(return_inst != nullptr &&
	   (ch->in_room == PROCAREA_FOUNTAIN_ROOM || ch->in_room == PROCAREA_DARKSTAR_TEMPLE)) {
		if(return_inst->entrance_vnum <= 0 ||
		   real_roomp(return_inst->entrance_vnum) == nullptr) {
			procarea_log_instance_action(ch, "darkstar re-entry failed", return_inst,
									   "entrance room missing");
			send_to_char("La Dimensione Effimera non risponde piu' alla preghiera.\n\r", ch);
			return true;
		}
		procarea_record_instance_members(*return_inst, group);
		if(return_inst->solo_mode) {
			for(char_data* member : group) {
				if(member == nullptr) {
					continue;
				}
				if(!procarea_guard_instance_entry(member, return_inst->entrance_vnum)) {
					return true;
				}
			}
		}
		procarea_log_instance_action(ch, "darkstar re-entry", return_inst, nullptr);
		for(size_t i = 0; i < group.size(); ++i) {
			send_to_char(
				"$c0014DarkStar Luce Oscura$c0007 apre un varco nella nebbia:\n\r"
				"ti richiama dentro la Dimensione Effimera.\n\r",
				group[i]);
		}
		if(!group.empty()) {
			procarea_act_darkstar_mist_carry(group[0], group.size(), false);
		}
		if(!procarea_teleport_group(ch, return_inst->entrance_vnum)) {
			return true;
		}
		procarea_restore_pc_reentries(group);
		procarea_touch_instance(return_inst->id);
		return true;
	}

	for(size_t i = 0; i < group.size(); ++i) {
		send_to_char(
			"$c0014DarkStar Luce Oscura$c0007 distende un velo di nebbia argentea:\n\r"
			"la foresta del suo tempio ti accoglie.\n\r",
			group[i]);
	}
	if(!group.empty()) {
		procarea_act_darkstar_mist_carry(group[0], group.size(), true);
	}
	{
		std::ostringstream detail;
		detail << "no linked instance (" << procarea_internal::g_instances.size()
			   << " active)";
		procarea_log_instance_action(ch, "darkstar refuge to temple", nullptr, detail.str().c_str());
	}
	procarea_teleport_group(ch, PROCAREA_DARKSTAR_TEMPLE);
	return true;
}

static void procarea_on_mob_death_impl(struct char_data* victim) {
	if(victim == nullptr || !IS_NPC(victim)) {
		return;
	}

	ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(victim->in_room);
	if(inst == nullptr) {
		return;
	}

	inst->last_activity = time(nullptr);

	if(procarea_internal::is_hireling_mob(victim)) {
		if(inst->hireling == victim) {
			inst->hireling = nullptr;
		}
		inst->hireling_dead = true;
		return;
	}

	procarea_rune_fragments_on_mob_death(victim, *inst);
	procarea_records_on_mob_death(victim, *inst);

	if(victim->commandp == static_cast<int>(ProcMobKind::Boss)) {
		const int treasure_tier = procarea_fatigue_treasure_tier_for_instance(*inst);
		inst->treasure_fatigue_tier = treasure_tier;
		if(!inst->treasure_vnums.empty()) {
			procarea_internal::break_treasure_seals(*inst, victim);
		}
		procarea_fatigue_on_boss_killed(*inst, treasure_tier);
		procarea_records_on_boss_killed(*inst, procarea_clear_active_seconds(*inst));
	}

	if(inst->exit_portal_open) {
		return;
	}

	if(procarea_internal::count_mobs(*inst) != 1) {
		return;
	}

	procarea_internal::open_exit_portal(*inst);
}

static void procarea_link_rooms_one_way(long from_vnum, int dir, long to_vnum,
										const char* keyword, const char* description) {
	struct room_data* const from = real_roomp(from_vnum);
	if(from == nullptr || dir < 0 || dir > 5) {
		return;
	}

	if(!from->dir_option[dir]) {
		CREATE(from->dir_option[dir], struct room_direction_data, 1);
		from->dir_option[dir]->general_description =
			strdup(description != nullptr ? description : "");
		from->dir_option[dir]->keyword = strdup(keyword != nullptr ? keyword : "");
		from->dir_option[dir]->exit_info = 0;
		from->dir_option[dir]->key = -1;
		from->dir_option[dir]->open_cmd = -1;
	}
	from->dir_option[dir]->to_room = to_vnum;
}

static void procarea_ensure_darkstar_temple_on_world_plane() {
	struct room_data* temple = real_roomp(PROCAREA_DARKSTAR_TEMPLE);
	struct room_data* plaza = real_roomp(PROCAREA_FOUNTAIN_ROOM);
	if(temple == nullptr || plaza == nullptr) {
		return;
	}
	if(temple->zone != plaza->zone) {
		mudlog(LOG_CHECK,
			   "procarea: DarkStar temple zone %d -> plaza zone %d (world plane)",
			   temple->zone, plaza->zone);
		temple->zone = plaza->zone;
	}
	if(IS_SET(temple->room_flags, INSTANCE)) {
		REMOVE_BIT(temple->room_flags, INSTANCE);
		mudlog(LOG_CHECK, "procarea: cleared INSTANCE flag from DarkStar temple");
	}
}

static void procarea_boot_darkstar_temple_impl() {
	if(real_roomp(PROCAREA_DARKSTAR_TEMPLE) != nullptr) {
		mudlog(LOG_CHECK,
			   "procarea: DarkStar temple %ld already exists (world file?); skipping boot create",
			   PROCAREA_DARKSTAR_TEMPLE);
		procarea_ensure_darkstar_temple_on_world_plane();
		return;
	}
	if(real_roomp(PROCAREA_FOUNTAIN_ROOM) == nullptr) {
		mudlog(LOG_SYSERR,
			   "procarea: cannot create DarkStar temple: fountain square %ld missing",
			   PROCAREA_FOUNTAIN_ROOM);
		return;
	}

	allocate_room(PROCAREA_DARKSTAR_TEMPLE);
	struct room_data* rp = real_roomp(PROCAREA_DARKSTAR_TEMPLE);
	if(rp == nullptr) {
		mudlog(LOG_SYSERR, "procarea: allocate_room(%ld) failed for DarkStar temple",
			   PROCAREA_DARKSTAR_TEMPLE);
		return;
	}

	memset(rp, 0, sizeof(*rp));
	rp->number = PROCAREA_DARKSTAR_TEMPLE;
	/* Stessa zona della piazza: tempio = mondo normale (doorway/portal ok). */
	rp->zone = real_roomp(PROCAREA_FOUNTAIN_ROOM)->zone;
	rp->sector_type = SECT_FOREST;
	rp->room_flags = static_cast<long>(NO_MOB | PEACEFUL | INDOORS | BRIGHT);
	rp->light = 1;
	rp->name = strdup("Il Tempio di DarkStar");
	rp->description = strdup(
		"Il sentiero si perde tra cipressi e nebbia fitta; lungo il cammino\n"
		"torce d'argento fissate ai tronchi gettano una luce fredda e costante.\n"
		"La radura circolare accoglie un tempio di pietra scura e argento ornato\n"
		"da simboli della Dea DarkStar; bracieri e torce ai quattro angoli\n"
		"tengono l'oscurita' lontana anche quando la notte avvolge la foresta.\n"
		"L'incenso e l'umido della foresta si mescolano.\n"
		"Qui la Dea accoglie i caduti oltre il velo delle Dimensioni Effimere.\n"
		"Verso est, oltre gli alberi, scorge la luce della citta'.\n");

	procarea_link_rooms_one_way(PROCAREA_DARKSTAR_TEMPLE, 1, PROCAREA_FOUNTAIN_ROOM,
								"La Piazza delle Nebbie",
								"Un varco tra i tronchi lascia intravedere la piazza e la fontana.\n");

	mudlog(LOG_CHECK, "procarea: created DarkStar temple (vnum %ld) east exit to square %ld",
		   PROCAREA_DARKSTAR_TEMPLE, PROCAREA_FOUNTAIN_ROOM);
	procarea_ensure_darkstar_temple_on_world_plane();
}

[[nodiscard]] static bool procarea_is_valid_saved_reentry(long room) {
	return room > 0 && room != PROCAREA_DARKSTAR_TEMPLE &&
		   procarea_internal::find_instance_by_vnum(room) == nullptr;
}

[[nodiscard]] static bool procarea_is_valid_saved_hometown(int hometown) {
	return hometown > 0 && hometown != PROCAREA_DARKSTAR_TEMPLE;
}

static bool procarea_read_pc_reentry_from_store(const char* name, long& load_room,
												int& start_room, int& hometown) {
	if(name == nullptr || *name == '\0') {
		return false;
	}
	char_file_u st {};
	bool ok = false;
#if USE_MYSQL
	ok = load_char_mysql(name, &st) != FALSE;
#endif
	if(!ok) {
		ok = load_char(name, &st) != FALSE;
	}
	if(!ok) {
		return false;
	}
	load_room = decode_sh_room(st.load_room);
	start_room = decode_sh_room(st.startroom);
	hometown = st.hometown;
	return procarea_is_valid_saved_reentry(load_room);
}

static void procarea_capture_pc_reentry_on_death(char_data* ch) {
	if(ch == nullptr || ch->nMagicNumber != CHAR_VALID_MAGIC || !IS_PC(ch) ||
	   procarea_internal::find_instance_by_vnum(ch->in_room) == nullptr) {
		return;
	}
	ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(ch->in_room);
	if(inst == nullptr) {
		return;
	}
	if(inst->solo_mode) {
		procarea_internal::release_hireling(*inst, false);
	}
	const char* name = GET_NAME(ch);
	if(name == nullptr || *name == '\0') {
		return;
	}

	long load_room = 0;
	int start_room = ch->specials.start_room;
	int hometown = ch->player.hometown;
	if(!procarea_read_pc_reentry_from_store(name, load_room, start_room, hometown)) {
		if(procarea_is_valid_saved_reentry(inst->return_room)) {
			load_room = inst->return_room;
		} else {
			return;
		}
	}
	if(!procarea_is_valid_saved_hometown(hometown) &&
	   procarea_is_valid_saved_hometown(ch->player.hometown)) {
		hometown = ch->player.hometown;
	}

	inst->member_saved_load_room[name] = load_room;
	inst->member_saved_start_room[name] = start_room;
	if(procarea_is_valid_saved_hometown(hometown)) {
		inst->member_saved_hometown[name] = hometown;
	}
	const time_t now = time(nullptr);
	inst->last_activity = now;
	inst->reentry_grace_until = now + PROCAREA_REENTRY_GRACE_SEC;
	{
		std::ostringstream log_msg;
		log_msg << "procarea: death re-entry saved '" << name << "' room " << ch->in_room
				<< " instance #" << inst->id << " (" << (inst->solo_mode ? "solo" : "group")
				<< ") load_room " << load_room;
		if(procarea_is_valid_saved_hometown(hometown)) {
			log_msg << " hometown " << hometown;
		}
		mudlog(LOG_CHECK, log_msg.str().c_str());
	}
}

static void procarea_restore_pc_reentry(char_data* ch) {
	if(ch == nullptr || !IS_PC(ch)) {
		return;
	}
	ProcAreaInstance* inst = procarea_find_instance_for_ch(ch);
	if(inst == nullptr) {
		return;
	}
	const char* name = GET_NAME(ch);
	if(name == nullptr || *name == '\0') {
		return;
	}

	const auto load_it = inst->member_saved_load_room.find(name);
	if(load_it == inst->member_saved_load_room.end()) {
		return;
	}
	const long load_room = load_it->second;
	if(!procarea_is_valid_saved_reentry(load_room)) {
		inst->member_saved_load_room.erase(load_it);
		inst->member_saved_start_room.erase(name);
		inst->member_saved_hometown.erase(name);
		return;
	}

	int start_room = ch->specials.start_room;
	if(const auto start_it = inst->member_saved_start_room.find(name);
	   start_it != inst->member_saved_start_room.end()) {
		start_room = start_it->second;
	}
	if(ch->specials.start_room != 2) {
		ch->specials.start_room = start_room;
	}
	if(const auto home_it = inst->member_saved_hometown.find(name);
	   home_it != inst->member_saved_hometown.end() &&
	   procarea_is_valid_saved_hometown(home_it->second)) {
		ch->player.hometown = home_it->second;
	}
	if(ch->desc != nullptr) {
		save_char(ch, static_cast<int>(load_room), 0);
	}

	inst->member_saved_load_room.erase(load_it);
	inst->member_saved_start_room.erase(name);
	inst->member_saved_hometown.erase(name);
	procarea_maybe_clear_reentry_grace(*inst);
}

static void procarea_restore_pc_reentries(const std::vector<char_data*>& group) {
	for(char_data* member : group) {
		procarea_restore_pc_reentry(member);
	}
}

static void procarea_fixup_pc_hometown_after_temple_login_impl(char_data* ch) {
	if(ch == nullptr || !IS_PC(ch) || ch->in_room != PROCAREA_DARKSTAR_TEMPLE) {
		return;
	}

	ProcAreaInstance* inst = procarea_find_instance_for_ch(ch);
	if(inst == nullptr) {
		return;
	}
	const char* name = GET_NAME(ch);
	if(name == nullptr || *name == '\0') {
		return;
	}

	const auto home_it = inst->member_saved_hometown.find(name);
	if(home_it == inst->member_saved_hometown.end() ||
	   !procarea_is_valid_saved_hometown(home_it->second)) {
		return;
	}
	if(ch->player.hometown == home_it->second) {
		return;
	}

	ch->player.hometown = home_it->second;
	if(ch->desc != nullptr) {
		save_char(ch, static_cast<int>(ch->in_room), 0);
	}
}


} // namespace

long procarea_vnum_to_instance(long vnum) {
	if(vnum < PROCAREA_VNUM_BASE) {
		return -1;
	}
	const long offset = vnum - PROCAREA_VNUM_BASE;
	const long instance_id = offset / PROCAREA_SLOTS_PER_INSTANCE + 1;
	const long slot = offset % PROCAREA_SLOTS_PER_INSTANCE;
	if(instance_id < 1 || slot < 0 || slot >= PROCAREA_SLOTS_PER_INSTANCE) {
		return -1;
	}
	return instance_id;
}

bool procarea_is_generated_room(long vnum) {
	struct room_data* rp = real_roomp(vnum);
	if(rp != nullptr && IS_SET(rp->room_flags, INSTANCE)) {
		return true;
	}
	return procarea_internal::find_instance_by_vnum(vnum) != nullptr;
}

int procarea_dispel_chance_bonus(const char_data* victim) {
	if(victim == nullptr || !IS_NPC(victim) || IS_POLY(victim) ||
	   procarea_is_hireling_mob(victim)) {
		return 0;
	}
	const ProcAreaInstance* inst =
		procarea_internal::find_instance_by_vnum(victim->in_room);
	if(inst == nullptr || !inst->crystal_resolved) {
		return 0;
	}
	return procarea_crystal_balance(static_cast<int>(inst->crystal_tier)).dispel_pct;
}

void procarea_touch_instance_activity(long vnum) {
	if(!procarea_is_generated_room(vnum)) {
		return;
	}
	ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(vnum);
	if(inst == nullptr) {
		return;
	}
	inst->last_activity = time(nullptr);
	procarea_clear_timer_sync(*inst);
}

void procarea_note_pre_poly_gear(char_data* pc) {
	if(pc == nullptr || IS_NPC(pc) || GET_NAME(pc) == nullptr) {
		return;
	}
	g_pre_poly_gear[GET_NAME(pc)] = ProcAreaSnapshotGear(pc, pc);
}

bool procarea_instance_wear_slot_allowed(char_data* ch, struct obj_data* obj, int pos) {
	if(ch == nullptr || obj == nullptr || !IS_PC(ch)) {
		return true;
	}
	/* Gate caccia (quest fisse): stesso tetto di potenza, ma in zone normali. */
	if(QuestHuntWearSlotDenied(ch, obj, pos)) {
		return false;
	}
	if(ch->in_room < 0 || !procarea_is_generated_room(ch->in_room)) {
		return true;
	}
	ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(ch->in_room);
	if(inst == nullptr) {
		return true;
	}

	/* PG senza record (es. immortale entrato con goto): fissa la base adesso. */
	procarea_record_entry_gear(*inst, ch);
	float value = 0.0f;
	float limit = 0.0f;
	if(procarea_entry_gear_allows(*inst, ch, pos, obj, value, limit)) {
		return true;
	}

	const char* const desc = obj->short_description != nullptr ? obj->short_description : "questo oggetto";
	std::ostringstream os;
	os << "Nella Dimensione Effimera " << desc
	   << " porterebbe il tuo equipaggiamento oltre quello d'ingresso ("
	   << static_cast<int>(std::lround(value)) << " / "
	   << static_cast<int>(std::lround(limit)) << ").\n\r";
	send_to_char(os.str().c_str(), ch);
	return false;
}

void procarea_boot_zone() {
	procarea_internal::procarea_boot_zone_impl();
}

void procarea_boot_darkstar_temple() {
	procarea_boot_darkstar_temple_impl();
}

void procarea_boot_reward_shields() {
	procarea_internal::boot_reward_shields_impl();
}

void procarea_boot_reward_gear() {
	procarea_internal::boot_reward_gear_impl();
}

long procarea_reward_gear_vnum(ProcRewardGearSlot slot, int band, int sub_variant) {
	return procarea_internal::reward_gear_vnum(slot, band, sub_variant);
}

struct obj_data* procarea_mint_quest_reward(struct char_data* ch, int qtype, int band_malus, const char* reward_name) {
	return procarea_internal::mint_quest_reward(ch, qtype, band_malus, reward_name);
}

bool procarea_obj_is_reward(const struct obj_data* obj) {
	if(obj == nullptr) {
		return false;
	}
	if(IS_OBJ_STAT2(obj, ITEM2_PROCAREA_REWARD)) {
		return true;
	}
	if(obj->char_vnum > 0 && procarea_is_reward_vnum(obj->char_vnum)) {
		return true;
	}
	if(obj->item_number >= 0 && obj->item_number <= top_of_objt) {
		const int cur = obj_index[obj->item_number].iVNum;
		if(procarea_is_reward_vnum(cur)) {
			return true;
		}
	}
	return false;
}

void procarea_roll_reward_weapon(struct obj_data* obj, int template_band,
								 bool instance_has_ranger) {
	procarea_internal::roll_reward_weapon_impl(obj, template_band, instance_has_ranger);
}

void procarea_relocate_pc_corpse_to_temple(struct char_data* ch, struct obj_data* corpse) {
	if(ch == nullptr || corpse == nullptr || IS_NPC(ch)) {
		return;
	}
	if(ch->nMagicNumber != CHAR_VALID_MAGIC) {
		return;
	}
	const char* const pc_name = GET_NAME(ch);
	if(pc_name == nullptr || *pc_name == '\0') {
		return;
	}
	if(!procarea_is_generated_room(ch->in_room)) {
		return;
	}
	procarea_capture_pc_reentry_on_death(ch);
	ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(ch->in_room);
	if(inst != nullptr) {
		std::ostringstream log_msg;
		log_msg << "procarea: corpse relocated '" << procarea_log_pc_name(ch) << "' from room "
				<< ch->in_room << " instance #" << inst->id << " ("
				<< (inst->solo_mode ? "solo" : "group") << ") to temple";
		mudlog(LOG_CHECK, log_msg.str().c_str());
	}
	if(real_roomp(PROCAREA_DARKSTAR_TEMPLE) == nullptr) {
		return;
	}
	obj_from_room(corpse);
	obj_to_room(corpse, PROCAREA_DARKSTAR_TEMPLE);
	send_to_char(
		"$c0014DarkStar$c0007 raccoglie il tuo corpo e lo depone nel Tempio nella foresta.\n\r",
		ch);
}

bool procarea_try_darkstar_aid(struct char_data* ch, const char* prayer) {
	return procarea_darkstar_aid_impl(ch, prayer);
}

int procarea_darkstar_aid_cooldown_seconds(struct char_data* ch) {
	int seconds_left = 0;
	return procarea_darkstar_exit_on_cooldown(ch, seconds_left) ? seconds_left : 0;
}

bool procarea_try_darkstar_temple_visit(struct char_data* ch, const char* prayer) {
	if(ch == nullptr || prayer == nullptr || !IS_PC(ch)) {
		return false;
	}
	if(!procarea_prayer_requests_temple(prayer)) {
		return false;
	}

	if(procarea_internal::find_instance_by_vnum(ch->in_room) != nullptr) {
		send_to_char(
			"Dalla Dimensione Effimera usa $c0014pray darkstar aiuto$c0007 per il tempio.\n\r",
			ch);
		return true;
	}

	if(procarea_find_instance_for_ch(ch) != nullptr) {
		send_to_char(
			"$c0014DarkStar$c0007 non apre il tempio con questa preghiera\n\r"
			"mentre una Dimensione Effimera e' ancora legata a te.\n\r"
			"Se sei caduto in dimensione, il tuo corpo e' gia' al Tempio di DarkStar.\n\r"
			"Dalla Piazza delle Nebbie usa $c0014enter fontana$c0007 per tornarci.\n\r"
			"Per rientrare nella dimensione: $c0014pray darkstar aiuto$c0007.\n\r",
			ch);
		return true;
	}

	if(ch->specials.fighting) {
		send_to_char("Non puoi invocare DarkStar mentre combatti.\n\r", ch);
		return true;
	}

	if(real_roomp(PROCAREA_DARKSTAR_TEMPLE) == nullptr) {
		send_to_char("Il tempio di DarkStar non risponde.\n\r", ch);
		return true;
	}

	if(ch->in_room == PROCAREA_DARKSTAR_TEMPLE) {
		send_to_char("Sei gia' nel tempio di DarkStar.\n\r", ch);
		return true;
	}

	if(ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		send_to_char(
			"DarkStar apre il sentiero al tempio solo dalla Piazza delle Nebbie.\n\r",
			ch);
		return true;
	}

	const std::vector<char_data*> group = procarea_party_in_room(ch);
	if(group.empty()) {
		procarea_log_instance_action(ch, "darkstar temple visit ignored", nullptr, "empty party");
		return true;
	}

	for(char_data* member : group) {
		if(member == nullptr) {
			continue;
		}
		send_to_char(
			"$c0014DarkStar Luce Oscura$c0007 distende un velo di nebbia argentea:\n\r"
			"la foresta del suo tempio ti accoglie.\n\r",
			member);
	}
	procarea_act_darkstar_mist_carry(group[0], group.size(), true);
	procarea_log_instance_action(ch, "darkstar temple visit", nullptr, "no active instance");
	procarea_teleport_group(ch, PROCAREA_DARKSTAR_TEMPLE);
	return true;
}

void procarea_fixup_pc_hometown_after_temple_login(char_data* ch) {
	procarea_fixup_pc_hometown_after_temple_login_impl(ch);
}

void procarea_on_mob_death(struct char_data* victim) {
	procarea_on_mob_death_impl(victim);
}

void procarea_abort_pending_crystal(int instance_id) {
	ProcAreaInstance* inst = procarea_internal::find_instance(instance_id);
	if(inst == nullptr || inst->crystal_resolved) {
		return;
	}

	const long dest =
		inst->return_room > 0 ? inst->return_room : PROCAREA_FOUNTAIN_ROOM;
	std::vector<char_data*> pcs;
	for(long vnum : inst->room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(struct char_data* ch = rp->people; ch != nullptr; ch = ch->next_in_room) {
			if(IS_PC(ch)) {
				pcs.push_back(ch);
			}
		}
	}

	for(char_data* ch : pcs) {
		send_to_char(
			"\n\r$c0010I cristalli si spengono.$c0007 La nebbia ti rigetta in piazza:\n\r"
			"nessuno ha sintonizzato la dimensione in tempo.\n\r",
			ch);
		if(ch->specials.fighting) {
			stop_fighting(ch);
		}
		const long from_vnum = ch->in_room;
		char_from_room(ch);
		char_to_room(ch, dest);
		procarea_clear_timer_on_room_change(from_vnum, dest);
		procarea_send_crystal_entry_spacing(ch);
		do_look(ch, "", CMD_LOOK);
	}

	mudlog(LOG_CHECK, "procarea: crystal choice timeout, aborted instance %d", instance_id);
	procarea_destroy_instance(instance_id);
}

void procarea_maybe_destroy(long instance_id) {
	ProcAreaInstance* inst = procarea_internal::find_instance(static_cast<int>(instance_id));
	if(inst == nullptr) {
		return;
	}
	if(!procarea_instance_has_players(*inst)) {
		procarea_destroy_instance(static_cast<int>(instance_id));
	}
}

void procarea_tick_cleanup() {
	procarea_tick_crystal_timeouts();
	const time_t now = time(nullptr);
	std::vector<int> stale;
	stale.reserve(procarea_internal::g_instances.size());

	for(const ProcAreaInstance& inst : procarea_internal::g_instances) {
		if(procarea_instance_has_players(inst)) {
			continue;
		}
		ProcAreaInstance* mutable_inst =
			procarea_internal::find_instance(inst.id);
		if(mutable_inst != nullptr) {
			procarea_clear_expired_reentry_saves(*mutable_inst, now);
		}
		if(procarea_instance_blocks_stale_cleanup(inst, now)) {
			continue;
		}
		if((now - inst.last_activity) > PROCAREA_STALE_IDLE_SEC) {
			stale.push_back(inst.id);
		}
	}

	for(int instance_id : stale) {
		mudlog(LOG_CHECK,
			   "procarea: stale cleanup destroying instance %d (idle >%ds)",
			   instance_id, PROCAREA_STALE_IDLE_SEC);
		procarea_destroy_instance(instance_id);
	}
	procarea_tick_fountain_veil();
}

[[nodiscard]] static bool procarea_is_immortal_auditor(char_data* ch) {
	return ch != nullptr && IS_PC(ch) && GetMaxLevel(ch) >= 56;
}

[[nodiscard]] static bool procarea_ch_inside_instance(char_data* ch, const ProcAreaInstance& inst) {
	if(ch == nullptr) {
		return false;
	}
	const ProcAreaInstance* here = procarea_internal::find_instance_by_vnum(ch->in_room);
	return here != nullptr && here->id == inst.id;
}

static void procarea_append_mobs_by_kind(std::ostringstream& info, const ProcAreaInstance& inst,
										 ProcMobKind kind, const char* label) {
	bool any = false;
	for(long vnum : inst.room_vnums) {
		struct room_data* rp = real_roomp(vnum);
		if(rp == nullptr) {
			continue;
		}
		for(struct char_data* mob = rp->people; mob != nullptr; mob = mob->next_in_room) {
			if(!IS_NPC(mob) || IS_SET(mob->specials.act, ACT_POLYSELF)) {
				continue;
			}
			if(mob->commandp != static_cast<int>(kind)) {
				continue;
			}
			if(!any) {
				info << label;
				any = true;
			} else {
				info << ", ";
			}
			const char* name =
				(mob->player.short_descr != nullptr && mob->player.short_descr[0] != '\0') ?
					mob->player.short_descr :
					"(senza nome)";
			info << name << " [" << vnum << "]";
		}
	}
	if(!any) {
		info << label << "nessuno";
	}
	info << "\n\r";
}

static void procarea_append_fatigue_immortal_info(std::ostringstream& info,
												  const ProcAreaInstance& inst) {
	const int today = procarea_fatigue_day_id();
	info << "Affaticamento (giorno " << today << ", reset a mezzanotte locale):\n\r";

	const int locked_tier = inst.treasure_fatigue_tier;
	const int predicted_tier = procarea_fatigue_treasure_tier_for_instance(inst);
	const int tier = inst.boss_key_dropped ? locked_tier : predicted_tier;
	const int gear_pct = procarea_fatigue_gear_drop_pct(1, tier);
	const int gold_pct = procarea_fatigue_gold_drop_pct(tier);

	info << "  Fascia tesoro: " << tier;
	if(inst.boss_key_dropped) {
		info << " (fissata al custode)";
	} else {
		info << " (prevista pre-custode)";
	}
	info << " | premio al primo cumulo " << gear_pct << "% | oro " << gold_pct << "%\n\r";

	if(!inst.solo_mode) {
		const float effective = procarea_fatigue_group_effective_clears_for_instance(inst);
		info << "  Clear di gruppo effettive: " << std::fixed << std::setprecision(1) << effective
			 << " (80% media + 20% picco)\n\r";
	}

	std::unordered_set<std::string> names;
	auto track = [&](const char* name) {
		if(name != nullptr && *name != '\0') {
			names.insert(name);
		}
	};
	track(inst.owner_name.c_str());
	for(const std::string& member : inst.member_names) {
		track(member.c_str());
	}
	if(names.empty()) {
		info << "  Nessun PG registrato sull'istanza.\n\r";
		return;
	}

	for(const std::string& name : names) {
		const int solo = procarea_fatigue_solo_clears_for_name(name.c_str());
		const int group = procarea_fatigue_group_clears_for_name(name.c_str());
		const int solo_tier = procarea_fatigue_tier_for_name(name, true);
		const int group_tier = procarea_fatigue_tier_for_name(name, false);
		info << "  " << name << ": solo " << solo << " (fascia " << solo_tier << ") | gruppo "
			 << group << " (fascia " << group_tier << ")";
		if(!inst.owner_name.empty() && name == inst.owner_name) {
			info << " [capo]";
		}
		info << "\n\r";
	}
}

static void procarea_send_dimension_immortal_info(char_data* ch, const ProcAreaInstance& inst) {
	if(ch == nullptr) {
		return;
	}

	std::ostringstream info;
	info << "$c0011--- Vista immortale ---$c0007\n\r";
	procarea_append_mobs_by_kind(info, inst, ProcMobKind::Boss, "Custode: ");
	procarea_append_mobs_by_kind(info, inst, ProcMobKind::Trap, "Trappole: ");

	if(inst.treasure_vnums.empty()) {
		info << "Tesori: nessuna stanza tesoro.\n\r";
	} else {
		info << "Stanze tesoro:\n\r";
		for(long vnum : inst.treasure_vnums) {
			struct room_data* rp = real_roomp(vnum);
			const char* room_name = (rp != nullptr && rp->name != nullptr) ? rp->name : "?";
			const bool claimed = inst.treasure_claimed.count(vnum) != 0;
			info << " - " << room_name << " [" << vnum << "]";
			if(claimed) {
				info << " (aperto)";
			} else if(!inst.boss_key_dropped) {
				info << " (sigillo attivo)";
			} else {
				info << " (sbloccato)";
			}
			info << "\n\r";

			if(rp == nullptr) {
				continue;
			}
			bool guards = false;
			for(struct char_data* mob = rp->people; mob != nullptr; mob = mob->next_in_room) {
				if(!IS_NPC(mob) || IS_SET(mob->specials.act, ACT_POLYSELF)) {
					continue;
				}
				if(!guards) {
					info << "      guardie: ";
					guards = true;
				} else {
					info << ", ";
				}
				const char* name =
					(mob->player.short_descr != nullptr && mob->player.short_descr[0] != '\0') ?
						mob->player.short_descr :
						"(senza nome)";
				info << name;
			}
			if(guards) {
				info << "\n\r";
			}
		}
	}

	info << "Ingresso [" << inst.entrance_vnum << "] | sala finale [" << inst.boss_vnum << "]\n\r";
	procarea_append_fatigue_immortal_info(info, inst);
	send_to_char(info.str().c_str(), ch);
}

[[nodiscard]] static const char* procarea_loot_fortune_phrase(int tier) {
	switch(std::clamp(tier, 0, PROCAREA_FATIGUE_TIER_COUNT - 1)) {
	case 0:
		return "un'eccezionale ricchezza";
	case 1:
		return "una buona fortuna";
	case 2:
		return "una discreta fortuna";
	case 3:
		return "una modesta fortuna";
	case 4:
		return "delle scarse ricompense";
	default:
		return "delle pessime ricompense";
	}
}

[[nodiscard]] static const char* procarea_hoard_discovery_phrase(int hoards, int rooms) {
	if(hoards <= 0) {
		return "non percepisci alcun cumulo sigillato";
	}
	const int explorable = std::max(1, rooms - 2);
	if(hoards >= 4 || hoards * 100 >= explorable * 12) {
		return "piu' sentieri odorano d'oro sigillato; scovare un cumulo ti sembra facile";
	}
	if(hoards >= 2 || hoards * 100 >= explorable * 6) {
		return "da qualche ramo laterale arriva un flebile profumo di metallo sigillato";
	}
	if(hoards == 1) {
		return "un solo cumulo sembra celato da qualche parte - esplora i rami laterali";
	}
	return "scovare un cumulo richiedera' pazienza";
}

static void procarea_append_treasure_prognosis(std::ostringstream& info,
											   const ProcAreaInstance& inst) {
	if(inst.treasure_vnums.empty()) {
		return;
	}

	const int hoards = static_cast<int>(inst.treasure_vnums.size());
	const int rooms = static_cast<int>(inst.room_vnums.size());
	const int tier = inst.boss_key_dropped ? inst.treasure_fatigue_tier
										   : procarea_fatigue_treasure_tier_for_instance(inst);
	const char* loot_fortune = procarea_loot_fortune_phrase(tier);
	const char* discovery = procarea_hoard_discovery_phrase(hoards, rooms);

	if(inst.boss_key_dropped) {
		info << "Con la caduta del custode percepisci che il bottino lascera' $c0010" << loot_fortune
			 << "$c0007.\n\r";
	} else {
		info << "Un brivido effimero ti attraversa: oltre il custode il bottino promette $c0010"
			 << loot_fortune << "$c0007";
		if(tier >= 4) {
			info << "; l'affaticamento di oggi ne smorza il lustro";
		}
		info << ".\n\r";
	}

	info << "Nell'aria si cela";
	if(hoards == 1) {
		info << " almeno un cumulo sigillato";
	} else {
		info << "no almeno " << hoards << " cumuli sigillati";
	}
	info << "; " << discovery << ".\n\r";
}

static void procarea_append_treasure_status(std::ostringstream& info,
											const ProcAreaInstance& inst) {
	if(inst.treasure_vnums.empty()) {
		return;
	}

	const int total = static_cast<int>(inst.treasure_vnums.size());
	int unclaimed = 0;
	for(long vnum : inst.treasure_vnums) {
		if(inst.treasure_claimed.find(vnum) == inst.treasure_claimed.end()) {
			++unclaimed;
		}
	}

	info << "Tesori: ";
	if(inst.boss_key_dropped) {
		info << total << (total == 1 ? " cumulo" : " cumuli");
		if(unclaimed > 0) {
			info << ", " << unclaimed
				 << (unclaimed == 1 ? " non ancora aperto" : " non ancora aperti");
		}
		info << " | $c0010bottino rilasciato$c0007; raccogli il bottino a terra nelle stanze tesoro.\n\r";
	} else {
		info << total << (total == 1 ? " cumulo sigillato" : " cumuli sigillati");
		info << " | sigilli attivi finche' vive il custode della dimensione.\n\r";
	}
}

static void procarea_append_hireling_status(std::ostringstream& info,
											const ProcAreaInstance& inst, char_data* ch);

static void procarea_send_dimension_info(char_data* ch, const ProcAreaInstance& inst) {
	if(ch == nullptr) {
		return;
	}

	const bool inside = procarea_ch_inside_instance(ch, inst);
	const char* theme_label = procarea_internal::theme_set(inst.theme_id).label;
	const int mobs_left = procarea_internal::count_mobs(inst);
	const int band = std::clamp(inst.template_band, 0, PROCAREA_TEMPLATE_BANDS - 1);
	const int effective_band =
		std::clamp(inst.effective_band, 0, PROCAREA_TEMPLATE_BANDS - 1);

	std::ostringstream info;
	info << "$c0014=== Dimensione Effimera #" << inst.id;
	if(inst.solo_mode) {
		info << " (solitaria)";
	}
	info << " ===$c0007\n\r";
	info << "Tema: " << theme_label;
	if(inst.solo_mode) {
		info << " | potenza personale ";
	} else {
		info << " | potenza gruppo ";
	}
	info << std::fixed << std::setprecision(0) << inst.group_eq_index
		 << " | fascia " << (band + 1) << "/" << PROCAREA_TEMPLATE_BANDS;
	if(effective_band != band) {
		info << " (effettiva " << (effective_band + 1) << ")";
	}
	info << "\n\r";
	if(inst.entry_xp_mult < 0.999f) {
		info << "XP custodi: x" << std::setprecision(2) << inst.entry_xp_mult
			 << " (potenza impressa molto sotto il livello)\n\r";
	}
	if(inst.crystal_resolved) {
		static const char* const kCrystalLabels[] = { "Verde", "Blu", "Rosso", "Arancione", "Fucsia" };
		const int tier_idx = static_cast<int>(inst.crystal_tier);
		const char* label = (tier_idx >= 0 && tier_idx < PROCAREA_CRYSTAL_COUNT) ?
								kCrystalLabels[tier_idx] :
								"?";
		info << "Cristallo: " << label << " (mob x" << std::setprecision(2) << inst.crystal_mob_mult
			 << ", frammenti x" << inst.crystal_frag_mult
			 << ", dispel +" << procarea_crystal_balance(tier_idx).dispel_pct << "%)\n\r";
	}
	if(inst.solo_mode) {
		info << "Modalita': solitaria | esploratore: " << inst.owner_name << " | stanze: "
			 << inst.room_vnums.size() << "\n\r";
	} else {
		info << "Stanze: " << inst.room_vnums.size() << " | capogruppo: " << inst.owner_name
			 << " | membri: " << inst.member_names.size() << "\n\r";
	}

	if(!inst.member_names.empty() && !inst.solo_mode) {
		info << "Gruppo: ";
		for(std::size_t i = 0; i < inst.member_names.size(); ++i) {
			if(i > 0) {
				info << ", ";
			}
			info << inst.member_names[i];
		}
		info << "\n\r";
	}

	if(!inst.crystal_resolved) {
		/* Prima della scelta la dimensione non e' ancora formata: niente nemici,
		 * uscita o tesori, solo l'invito a scegliere la difficolta'. */
		const long left = std::max<long>(
			0L, static_cast<long>(inst.created_at) + PROCAREA_CRYSTAL_CHOICE_TIMEOUT_SEC -
					static_cast<long>(time(nullptr)));
		info << "Cristallo: $c0010non ancora scelto$c0007\n\r";
		if(inst.solo_mode) {
			info << "Scegli la difficolta': nella sala d'ingresso ";
		} else {
			info << "Il capogruppo deve scegliere la difficolta': nella sala d'ingresso ";
		}
		info << "$c0014tocca$c0007 un cristallo tra $c0010verde$c0007, $c0012blu$c0007, "
				"$c0009rosso$c0007, $c0011arancione$c0007 e $c1013fucsia$c0007.\n\r"
			 << "Restano " << left << " secondi, poi i cristalli si spengono e la nebbia "
			 << (inst.solo_mode ? "ti riporta" : "vi riporta") << " in piazza.\n\r";
		if(inst.solo_mode && procarea_hireling_config().enabled) {
			procarea_append_hireling_status(info, inst, ch);
		}
		send_to_char(info.str().c_str(), ch);
		return;
	}

	if(inside) {
		if(ch->in_room == inst.boss_vnum) {
			info << "Sei nella $c0014sala finale$c0007.\n\r";
		} else if(inst.entrance_vnum > 0 && ch->in_room == inst.entrance_vnum) {
			info << "Sei all'$c0014ingresso$c0007 della dimensione.\n\r";
		}
	} else if(!procarea_is_immortal_auditor(ch)) {
		info << "Sei $c0013fuori$c0007 dalla dimensione: $c0014pray darkstar aiuto$c0007 per rientrare.\n\r";
	}

	info << "Nemici rimasti: " << mobs_left;
	if(inst.exit_portal_open) {
		info << " | $c0010portale di ritorno APERTO$c0007";
	} else if(mobs_left > 0) {
		info << " | elimina tutti i nemici per aprire il portale";
	}
	info << "\n\r";

	if(inst.exit_portal_open) {
		info << "Uscita: raggiungi la sala finale ed usa $c0014enter portale$c0007"
				" (o $c0014dimensione esci$c0007).\n\r";
	} else {
		info << "Uscita: il portale si aprira' nella sala finale quando la dimensione sara' ripulita.\n\r";
	}

	procarea_append_treasure_prognosis(info, inst);
	procarea_append_treasure_status(info, inst);

	info << "Ripiego: $c0014pray darkstar aiuto$c0007 (tempio o rientro).\n\r";
	if(inst.solo_mode && procarea_hireling_config().enabled) {
		procarea_append_hireling_status(info, inst, ch);
	}
	send_to_char(info.str().c_str(), ch);
}

[[nodiscard]] static int procarea_hireling_owner_level(const ProcAreaInstance& inst,
													   char_data* fallback) {
	if(!inst.owner_name.empty()) {
		if(char_data* owner = procarea_get_pc_by_name(inst.owner_name.c_str());
		   owner != nullptr) {
			return std::clamp(GetMaxLevel(owner), PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
		}
	}
	if(fallback != nullptr) {
		char_data* real = procarea_real_pc(fallback);
		if(real == nullptr) {
			real = fallback;
		}
		return std::clamp(GetMaxLevel(real), PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
	}
	return std::clamp(inst.group_max_level, PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
}

static void procarea_append_hireling_cost_line(std::ostringstream& os,
											   const procarea_internal::ProcHirelingCost& cost) {
	if(cost.fragments > 0) {
		os << "$c0014" << cost.fragments << "$c0007 frammenti";
		if(cost.gold > 0) {
			os << " e ";
		}
	}
	if(cost.gold > 0 || cost.fragments <= 0) {
		os << "$c0014" << cost.gold << "$c0007 monete";
	}
}

static void procarea_append_hireling_status(std::ostringstream& info,
											const ProcAreaInstance& inst, char_data* ch) {
	const int next_n = inst.hireling_hires + 1;
	const int penalty = procarea_internal::hireling_reward_penalty(inst);
	const int level = procarea_hireling_owner_level(inst, ch);
	const procarea_internal::ProcHirelingCost cost =
		procarea_internal::hireling_next_cost(inst, level);
	info << "Scorta: $c0014assolda tank$c0007 | $c0014assolda curatore$c0007"
			" (senza argomento: costi e penalita').\n\r";
	if(inst.hireling != nullptr && inst.hireling->nMagicNumber == CHAR_VALID_MAGIC &&
	   procarea_internal::is_hireling_mob(inst.hireling)) {
		info << "Scorta attiva: $c0010"
			 << procarea_internal::hireling_role_label(inst.hireling_role) << "$c0007.\n\r";
	} else if(inst.hireling_dead) {
		info << "Scorta caduta";
		if(procarea_hireling_config().rebuy) {
			info << ": puoi riassoldarne un'altra";
		}
		info << ".\n\r";
	}
	info << "Acquisti scorta: " << inst.hireling_hires
		 << " | prossimo (#" << next_n << "): ";
	procarea_append_hireling_cost_line(info, cost);
	info << ".\n\r";
	info << "Penalita' fascia oggetti tesoro: ";
	if(penalty > 0) {
		info << "$c0009-" << penalty << "$c0007";
	} else {
		info << "0";
	}
	info << " (frammenti invariati; cap -3).\n\r";
}

[[nodiscard]] static procarea_internal::ProcHirelingRole
procarea_parse_hireling_role(std::string_view token) {
	if(procarea_internal::cmd_is(token, { "tank" })) {
		return procarea_internal::ProcHirelingRole::Tank;
	}
	if(procarea_internal::cmd_is(token, { "curatore", "healer", "chierico", "cleric" })) {
		return procarea_internal::ProcHirelingRole::Curator;
	}
	return procarea_internal::ProcHirelingRole::None;
}

static void procarea_send_assolda_syntax(char_data* ch, const ProcAreaInstance& inst,
										 char_data* real) {
	const int level = procarea_hireling_owner_level(inst, real);
	const procarea_internal::ProcHirelingCost cost =
		procarea_internal::hireling_next_cost(inst, level);
	const int penalty = procarea_internal::hireling_reward_penalty(inst);
	const int next_n = inst.hireling_hires + 1;
	std::ostringstream os;
	os << "Sintassi: $c0014assolda tank$c0007 oppure $c0014assolda curatore$c0007.\n\r"
	   << "Tank: ti protegge, rescue, e colpisce. Curatore: sanctuary, heal, cure e rimozioni, senza tankare.\n\r"
	   << "Prossimo acquisto (#" << next_n << "): ";
	procarea_append_hireling_cost_line(os, cost);
	os << ".\n\r"
	   << "Penalita' attuale fascia oggetti tesoro: ";
	if(penalty > 0) {
		os << "$c0009-" << penalty << "$c0007";
	} else {
		os << "0";
	}
	os << " (dopo questo acquisto: $c0009-"
	   << std::min(inst.hireling_hires + 1, 3)
	   << "$c0007). I frammenti di runa non subiscono la penalita'.\n\r";
	if(cost.fragments > 0) {
		os << "Se i frammenti non bastano, spezzi rune intere ("
		   << procarea_fragments_per_rune()
		   << " frammenti ciascuna; il resto resta nei frammenti).\n\r";
	}
	send_to_char(os.str().c_str(), ch);
}

static void procarea_try_assolda(char_data* ch, std::string_view role_arg) {
	if(ch == nullptr || !IS_PC(ch)) {
		return;
	}
	const ProcHirelingConfig& cfg = procarea_hireling_config();
	if(!cfg.enabled) {
		send_to_char("Qui nessuno offre scorte in questo momento.\n\r", ch);
		return;
	}

	ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(ch->in_room);
	if(inst == nullptr || !inst->solo_mode) {
		send_to_char("Puoi assoldare una scorta solo nella Dimensione Effimera in solitaria.\n\r",
					 ch);
		return;
	}

	char_data* real = procarea_real_pc(ch);
	if(real == nullptr) {
		real = ch;
	}
	const char* nm = GET_NAME(real);
	if(nm == nullptr || str_cmp(nm, inst->owner_name.c_str())) {
		send_to_char("Solo l'esploratore della run puo' assoldare una scorta.\n\r", ch);
		return;
	}

	if(!IS_IMMORTALE(real)) {
		if(!cfg.allow_multi && HowManyClasses(real) != 1) {
			send_to_char("Solo i monoclasse possono assoldare una scorta.\n\r", ch);
			return;
		}
		if(!HasClass(real, static_cast<int>(cfg.class_mask))) {
			send_to_char("La tua classe non e' ammessa ad assoldare una scorta.\n\r", ch);
			return;
		}
	}

	if(role_arg.empty()) {
		procarea_send_assolda_syntax(ch, *inst, real);
		return;
	}

	const procarea_internal::ProcHirelingRole role = procarea_parse_hireling_role(role_arg);
	if(role == procarea_internal::ProcHirelingRole::None) {
		procarea_send_assolda_syntax(ch, *inst, real);
		return;
	}

	if(inst->hireling != nullptr &&
	   inst->hireling->nMagicNumber == CHAR_VALID_MAGIC &&
	   procarea_internal::is_hireling_mob(inst->hireling)) {
		send_to_char("Hai gia' una scorta al tuo fianco.\n\r", ch);
		return;
	}
	if(inst->hireling_dead && !cfg.rebuy) {
		send_to_char(
			"La tua scorta e' caduta: in questa run non puoi assoldarne un'altra.\n\r",
			ch);
		return;
	}

	const int level = std::clamp(GetMaxLevel(real), PROCAREA_MIN_LEVEL, PROCAREA_PC_MAX_LEVEL);
	const procarea_internal::ProcHirelingCost cost =
		procarea_internal::hireling_next_cost(*inst, level);
	const int cost_frag = cost.fragments;
	const int cost_gold = cost.gold;

	const int have_frag = procarea_rune_fragments_get(real);
	const int have_gold = GET_GOLD(real);
	const int have_runes = static_cast<int>(GET_RUNEDEI(real));
	const int per_rune = std::max(1, procarea_fragments_per_rune());

	// Se i frammenti non bastano, spezza rune intere (resto = frammenti in eccesso).
	int runes_to_break = 0;
	if(cost_frag > 0 && have_frag < cost_frag) {
		const int need = cost_frag - have_frag;
		runes_to_break = (need + per_rune - 1) / per_rune;
	}

	if(have_gold < cost_gold || have_runes < runes_to_break) {
		std::ostringstream os;
		os << "Ti servono ";
		procarea_append_hireling_cost_line(os, cost);
		os << " (hai " << have_frag << " frammenti, " << have_runes << " rune e " << have_gold
		   << " monete).\n\r";
		if(cost_frag > 0 && have_frag < cost_frag && have_runes < runes_to_break) {
			os << "Puoi spezzare rune intere in " << per_rune
			   << " frammenti ciascuna (il resto resta nei frammenti).\n\r";
		}
		send_to_char(os.str().c_str(), ch);
		return;
	}

	if(inst->entry_max_hit <= 0) {
		inst->entry_max_hit = std::max(1, GET_MAX_HIT(real));
	}

	char_data* mob = procarea_internal::spawn_hireling(*inst, ch, role);
	if(mob == nullptr) {
		send_to_char("La Dimensione rifiuta la chiamata: riprova piu' tardi.\n\r", ch);
		return;
	}

	if(runes_to_break > 0) {
		GET_RUNEDEI(real) =
			static_cast<ush_int>(static_cast<int>(GET_RUNEDEI(real)) - runes_to_break);
		(void)procarea_rune_fragments_add(real, runes_to_break * per_rune);
	}
	int frag_left = have_frag;
	if(cost_frag > 0) {
		frag_left = procarea_rune_fragments_add(real, -cost_frag);
	}
	if(cost_gold > 0) {
		GET_GOLD(real) -= cost_gold;
	}
	++inst->hireling_hires;
	const int penalty = procarea_internal::hireling_reward_penalty(*inst);

	std::ostringstream ok;
	ok << "$c0010Assoldi " << (mob->player.short_descr != nullptr ? mob->player.short_descr : "una scorta")
	   << "$c0007 come $c0014" << procarea_internal::hireling_role_label(role) << "$c0007 per ";
	procarea_append_hireling_cost_line(ok, cost);
	ok << ".\n\r"
	   << "Penalita' fascia oggetti tesoro: ";
	if(penalty > 0) {
		ok << "$c0009-" << penalty << "$c0007";
	} else {
		ok << "0";
	}
	ok << " (i frammenti di runa restano invariati).\n\r";
	if(runes_to_break > 0) {
		ok << "Spezzi " << runes_to_break
		   << (runes_to_break == 1 ? " runa" : " rune")
		   << " degli Dei in frammenti; resto: $c0014" << frag_left
		   << "$c0007 frammenti.\n\r";
	}
	send_to_char(ok.str().c_str(), ch);
	act("$n assolda $N come scorta.", TRUE, ch, nullptr, mob, TO_ROOM);
	mudlog(LOG_CHECK,
		   "procarea: %s assolda hireling instance %d role=%s hires=%d frag=%d gold=%d "
		   "runes_broken=%d frag_left=%d penalty=%d",
		   GET_NAME(real), inst->id, procarea_internal::hireling_role_label(role),
		   inst->hireling_hires, cost_frag, cost_gold, runes_to_break, frag_left, penalty);
}

ACTION_FUNC(do_assolda) {
	if(!IS_PC(ch)) {
		return;
	}
	std::array<char, MAX_INPUT_LENGTH> buf{};
	one_argument(arg != nullptr ? arg : "", buf.data());
	procarea_try_assolda(ch, buf.data());
}

ACTION_FUNC(do_antro) {
	if(!IS_PC(ch)) {
		return;
	}

	std::array<char, MAX_INPUT_LENGTH> buf{};
	const char* rest = one_argument(arg, buf.data());
	const std::string_view subcmd = buf.data();

	if(procarea_try_balance_wiz_command(ch, buf.data(), rest)) {
		return;
	}

	if(subcmd.empty() || procarea_internal::cmd_is(subcmd, { "entra", "enter" })) {
		send_to_char(
			"$c0014=== Dimensione Effimera ===$c0007\n\r"
			"In $c0014Piazza delle Nebbie$c0007 (Fontana della Vita):\n\r"
			"  $c0010Gruppo:$c0007\n\r"
			"  1) $c0014pull fontana$c0007 - allontana lo spirito di DarkStar\n\r"
			"  2) $c0014push fontana$c0007 - evoca il velo di nebbia\n\r"
			"  3) $c0014enter nebbia$c0007 - entra con tutto il gruppo in piazza\n\r"
			"  $c0010Solitario:$c0007 (senza compagni di gruppo in piazza)\n\r"
			"  1) $c0014touch fontana$c0007 - apre un vortice personale\n\r"
			"  2) $c0014entra nel vortice$c0007 - entra subito (il vortice scompare)\n\r"
			"Equipaggiamento: dentro puoi cambiarlo liberamente, ma la tua potenza non puo'\n\r"
			"superare di oltre 75 punti quella impressa al tuo primo ingresso.\n\r"
			"Dentro o con istanza attiva:\n\r"
			"  $c0014dimensione info$c0007 - stato, nemici, tesori, portale\n\r"
			"  $c0014assolda$c0007 - in solitaria: $c0014assolda tank$c0007 o $c0014assolda curatore$c0007\n\r"
			"               (senza argomento: costi e penalita' fascia premi)\n\r"
			"  $c0014topinstances$c0007 - classifiche (today/monthly/lifetime/record)\n\r"
			"  $c0014dimensione record$c0007 - i tuoi record personali\n\r"
			"  $c0014enter fontana$c0007 - al tempio dalla piazza (anche con istanza attiva)\n\r"
			"  $c0014pray darkstar aiuto$c0007 - tempio di rifugio o rientro\n\r"
			"  $c0014pray darkstar tempio$c0007 - al tempio dalla piazza (solo senza istanza attiva)\n\r"
			"  Tempio DarkStar: $c0014pray darkstar converti$c0007 - frammenti -> runa degli Dei\n\r"
			"Sala finale (portale aperto):\n\r"
			"  $c0014enter portale$c0007 oppure $c0014dimensione esci$c0007\n\r"
			"Tesoro: abbatti il custode della dimensione - i cumuli si aprono e il bottino cade a terra\n\r"
			"nelle stanze del tesoro; raccoglilo prima di uscire.\n\r",
			ch);
		if(procarea_is_immortal_auditor(ch)) {
			send_to_char(
				"\n\r$c0011Immortali:$c0007 $c0014configure dimensione densita|premi|"
				"livelli|kit|scorta$c0007 (config runtime, solo istanze nuove; "
				"alias: dimensione densita|…)\n\r",
				ch);
		}
		return;
	}

	if(procarea_internal::cmd_is(subcmd, { "esci", "exit", "leave" })) {
		procarea_leave_via_portal(ch);
		return;
	}

	if(procarea_internal::cmd_is(subcmd, { "info", "status" })) {
		if(procarea_is_immortal_auditor(ch)) {
			if(procarea_internal::g_instances.empty()) {
				send_to_char("Nessuna Dimensione Effimera attiva.\n\r", ch);
				return;
			}
			if(procarea_internal::g_instances.size() > 1) {
				std::ostringstream header;
				header << "$c0011Dimensioni attive: " << procarea_internal::g_instances.size() << "$c0007\n\r";
				send_to_char(header.str().c_str(), ch);
			}
			for(const ProcAreaInstance& inst : procarea_internal::g_instances) {
				procarea_send_dimension_info(ch, inst);
				procarea_send_dimension_immortal_info(ch, inst);
				if(&inst != &procarea_internal::g_instances.back()) {
					send_to_char("\n\r", ch);
				}
			}
			return;
		}

		ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(ch->in_room);
		if(inst == nullptr) {
			inst = procarea_find_instance_for_ch(ch);
		}
		if(inst == nullptr) {
			send_to_char(
				"Non hai una Dimensione Effimera attiva.\n\r"
				"Gruppo: pull/push/enter nebbia - solitario: touch fontana/entra nel vortice.\n\r",
				ch);
			return;
		}
		procarea_send_dimension_info(ch, *inst);
		return;
	}

	if(procarea_internal::cmd_is(subcmd, { "record", "records" })) {
		procarea_send_personal_records(ch);
		return;
	}

	send_to_char(
		"Uso: $c0014dimensione$c0007 (help) | $c0014dimensione info$c0007 | "
		"$c0014dimensione record$c0007 | $c0014dimensione esci$c0007 (sala finale)\n\r"
		"Immortali: $c0014configure dimensione densita|premi|livelli|kit|scorta$c0007\n\r"
		"Piazza gruppo: pull -> push -> enter nebbia | solitario: touch fontana -> entra nel vortice\n\r"
		"Ingresso: il capogruppo $c0014tocca$c0007 un cristallo (verde/blu/rosso/arancione/fucsia) entro 90s\n\r",
		ch);
}

ROOMSPECIAL_FUNC(procarea_portal) {
	if(type != EVENT_COMMAND || cmd != CMD_ENTER) {
		return FALSE;
	}

	std::array<char, MAX_INPUT_LENGTH> buf{};
	one_argument(arg, buf.data());
	return procarea_try_enter_nebbia(ch, buf.data()) ? TRUE : FALSE;
}

ROOMSPECIAL_FUNC(procarea_boss_exit) {
	if(type != EVENT_COMMAND || cmd != CMD_ENTER) {
		return FALSE;
	}

	ProcAreaInstance* inst = procarea_internal::find_instance_by_vnum(room->number);
	if(inst == nullptr || !inst->exit_portal_open) {
		return FALSE;
	}

	std::array<char, MAX_INPUT_LENGTH> buf{};
	one_argument(arg, buf.data());
	const std::string_view target = buf.data();
	if(!target.empty() && !procarea_internal::cmd_is(target, { "portale", "commiato" })) {
		return FALSE;
	}

	procarea_leave_via_portal(ch);
	return TRUE;
}

ROOMSPECIAL_FUNC(procarea_treasure) {
	if(type != EVENT_COMMAND) {
		return FALSE;
	}
	if(ch == nullptr || room == nullptr || real_roomp(room->number) == nullptr) {
		return FALSE;
	}
	if(cmd != CMD_OPEN && cmd != CMD_UNLOCK) {
		return FALSE;
	}

	std::array<char, MAX_INPUT_LENGTH> buf{};
	one_argument(arg, buf.data());
	return procarea_internal::try_open_treasure(ch, room, buf.data()) ? TRUE : FALSE;
}

ROOMSPECIAL_FUNC(procarea_entrance) {
	if(type != EVENT_COMMAND || cmd != CMD_TOUCH) {
		return FALSE;
	}
	if(ch == nullptr || room == nullptr) {
		return FALSE;
	}
	return procarea_try_crystal_touch(ch, arg) ? TRUE : FALSE;
}

ROOMSPECIAL_FUNC(procarea_t1_portal) {
	return procarea_portal(ch, cmd, arg, room, type);
}

ROOMSPECIAL_FUNC(procarea_t1_exit) {
	return procarea_boss_exit(ch, cmd, arg, room, type);
}

[[nodiscard]] static bool procarea_is_fountain_target(const char* token) {
	return token != nullptr && token[0] != '\0' &&
		   procarea_internal::cmd_is(token, { "fontana", "fountain", "vita" });
}

bool procarea_try_pull_fountain(struct char_data* ch, const char* arg) {
	if(ch == nullptr || arg == nullptr || ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		return false;
	}

	std::array<char, MAX_INPUT_LENGTH> target {};
	one_argument(arg, target.data());
	if(!procarea_is_fountain_target(target.data())) {
		return false;
	}

	procarea_dismiss_fountain_spirit(ch);
	return true;
}

bool procarea_try_push_fountain(struct char_data* ch, const char* arg) {
	if(ch == nullptr || arg == nullptr || ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		return false;
	}

	std::array<char, MAX_INPUT_LENGTH> target {};
	one_argument(arg, target.data());
	if(target[0] == '\0') {
		return false;
	}
	if(!procarea_is_fountain_target(target.data())) {
		return false;
	}

	procarea_invoke_fountain_veil(ch);
	return true;
}

bool procarea_try_enter_nebbia(struct char_data* ch, const char* arg) {
	if(ch == nullptr || arg == nullptr || ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		return false;
	}

	std::array<char, MAX_INPUT_LENGTH> target {};
	one_argument(arg, target.data());
	if(target[0] == '\0' ||
	   !procarea_internal::cmd_is(target.data(), { "nebbia", "bruma", "velo" })) {
		return false;
	}

	procarea_enter_via_veil(ch);
	return true;
}

bool procarea_try_touch_solo_fountain(struct char_data* ch, const char* arg) {
	if(ch == nullptr || arg == nullptr || ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		return false;
	}

	std::array<char, MAX_INPUT_LENGTH> target {};
	one_argument(arg, target.data());
	if(!procarea_is_fountain_target(target.data())) {
		return false;
	}

	procarea_invoke_solo_vortex(ch);
	return true;
}

bool procarea_try_enter_vortice(struct char_data* ch, const char* arg) {
	if(ch == nullptr || arg == nullptr || ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		return false;
	}

	std::array<char, MAX_INPUT_LENGTH> target {};
	one_argument(arg, target.data());
	if(target[0] == '\0' ||
	   !procarea_internal::cmd_is(target.data(), { "vortice", "vortex", "turbinio" })) {
		return false;
	}

	procarea_enter_via_solo_vortex(ch);
	return true;
}

bool procarea_try_enter_fontana(struct char_data* ch, const char* arg) {
	if(ch == nullptr || arg == nullptr || ch->in_room != PROCAREA_FOUNTAIN_ROOM) {
		return false;
	}

	std::array<char, MAX_INPUT_LENGTH> target {};
	one_argument(arg, target.data());
	if(!procarea_is_fountain_target(target.data())) {
		return false;
	}

	if(!IS_PC(ch)) {
		return false;
	}

	if(ch->specials.fighting) {
		send_to_char("Non puoi disturbare la fontana mentre combatti.\n\r", ch);
		return true;
	}

	if(GET_POS(ch) < POSITION_STANDING) {
		send_to_char("Devi essere in piedi per affidarti alla fontana.\n\r", ch);
		return true;
	}

	if(real_roomp(PROCAREA_DARKSTAR_TEMPLE) == nullptr) {
		send_to_char("Il tempio di DarkStar non risponde.\n\r", ch);
		return true;
	}

	send_to_char(
		"$c0014DarkStar Luce Oscura$c0007 distende un velo di nebbia argentea:\n\r"
		"la foresta del suo tempio ti accoglie.\n\r",
		ch);
	act("$n si china sulla Fontana della Vita: la nebbia l$b avvolge e l$b conduce al tempio.",
		TRUE, ch, nullptr, nullptr, TO_ROOM);

	procarea_log_instance_action(ch, "fontana temple enter",
								 procarea_find_instance_for_ch(ch), nullptr);
	if(!procarea_teleport_char(ch, PROCAREA_DARKSTAR_TEMPLE, false)) {
		send_to_char(
			"La nebbia di DarkStar trema e fallisce: non riesci a raggiungere\n\r"
			"il tempio in questo momento.\n\r",
			ch);
		return true;
	}
	return true;
}

int procarea_mob_iVNum(const char_data* mob) {
	if(mob == nullptr || !IS_NPC(mob)) {
		return 0;
	}
	if(mob->nr >= 0 && mob->nr <= top_of_mobt) {
		return mob_index[mob->nr].iVNum;
	}
	return mob->generic;
}

} // namespace Alarmud
