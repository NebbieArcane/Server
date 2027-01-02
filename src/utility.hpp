/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef __UTILITY_HPP
#define __UTILITY_HPP
/***************************  System  include ************************************/
#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <boost/lexical_cast.hpp>
/***************************  Local    include ************************************/
#include "autoenums.hpp"
#include "achievements.hpp"
namespace Alarmud {

bool isNullChar(struct char_data* ch);
/** true se ch e' un char ancora in vita (magic number valido). */
bool char_is_live(const char_data* ch);
/** Azzera quest_ref su ch e, se l'altro punta ancora a ch, anche sul partner. */
void unlink_quest_refs(char_data* ch);
int LoadZoneFile(FILE* fl, int zon);
/** Primi interi (al massimo max_count) di un testo separati da spazi, come
 *  sscanf(" %d %d ..."): si ferma al primo campo che non e' un intero. */
[[nodiscard]] std::vector<int> parse_leading_ints(std::string_view text, std::size_t max_count);
FILE* OpenZoneFile(struct char_data* c, int zone);
int SaveZoneFile(FILE* fp, int start_room, int end_room) ;
void mail_to_god(struct char_data* ch, const char* god, const char* message);


FILE* MakeZoneFile(struct char_data* c, int zone);
bool CheckPrac(int classe, int id, int liv);
struct time_info_data real_time_passed(time_t t2, time_t t1);
bool ThereIsPCInRoom(long lRoom);
bool CanSeePCInRoom(struct char_data* pMob);
int HowManyCanSeePCInRoom(struct char_data* pMob);
void fake_setup_dir(FILE* fl, long room, int dir);
char getall(char* name, char* newname);
char in_clan(struct char_data* ch1, struct char_data* ch2);
char in_group_internal(struct char_data* ch1, struct char_data* ch2, int strict);
char in_group_strict(struct char_data* ch1, struct char_data* ch2);
char in_group(struct char_data* ch1, struct char_data* ch2);
char* lower(const char* s);
char* replace(char* s, char vecchio, char nuovo);
int anti_barbarian_stuff(struct obj_data* obj_object);
int apply_soundproof(struct char_data* ch);
int apply_cast_soundproof(struct char_data* ch, int spl);
int CanFightEachOther(struct char_data* ch, struct char_data* ch2);
/** Se ch e' un PG polimorfato con originale raggiungibile, restituisce
 *  desc->original; altrimenti ch (PG, mob reali, poly senza originale). */
[[nodiscard]] struct char_data* real_pc(struct char_data* ch);
int CAN_SEE_OBJ(struct char_data* ch, struct obj_data* obj);
int CAN_SEE(struct char_data* s, struct char_data* o);
int CanSeeTrap(int num, struct char_data* ch);
int CheckEgoEquip(struct char_data* ch, struct obj_data* obj);
int CheckEgoGet(struct char_data* ch, struct obj_data* obj);
int CheckEgoGive(struct char_data* ch, struct char_data* vict, struct obj_data* obj);
int CheckForBlockedMove(struct char_data* ch, int cmd, const char* arg, int room, int dir, int iClass);
int CheckGetBarbarianOK(struct char_data* ch, struct obj_data* obj_object);
int CheckGiveBarbarianOK(struct char_data* ch, struct char_data* vict, struct obj_data* obj);
int check_nomagic(struct char_data* ch, const char* msg_ch, const char* msg_rm);
int check_nomind(struct char_data* ch, const char* msg_ch, const char* msg_rm);
int check_soundproof(struct char_data* ch);
int CountLims(struct obj_data* obj);
int ContaOggetti(struct obj_data* obj);
/** Conta obj + contenuto, senza next_content (un solo pezzo / borsa). */
int ContaOggettiAlbero(struct obj_data* obj);
/** Totale oggetti salvabili su inv + eq (nested). */
int ContaOggettiChar(struct char_data* ch);

/** Motivo soft-cap rent (MAX_OBJ_SAVE - INVENTORY_SOFT_CAP_MARGIN) su get/give. */
enum class SaveQuotaBlock : unsigned char {
	None = 0,
	CharFull,    /**< Il PG e' gia' al limite (anche un pezzo vuoto non entra). */
	ObjContents, /**< Il pezzo da solo entrerebbe, ma contenuto/depth no. */
};

/** Soft-cap rent: None / CharFull / ObjContents. */
SaveQuotaBlock char_save_quota_check(struct char_data* ch, struct obj_data* obj);
inline bool char_save_quota_blocks(struct char_data* ch, struct obj_data* obj) {
	return char_save_quota_check(ch, obj) != SaveQuotaBlock::None;
}
int DetermineExp(struct char_data* mob, int exp_flags);
int dice(int number, int size);
const char* zonename_by_room(int room);
int RandomRoomByLevel(int level, bool rescue_only, bool tree_ok);
/** Chiave d'area delle quest fisse: zona_runtime + QUEST_AREA_MUL * sotto-area.
 *  Le funzioni Quest* qui sotto accettano la chiave; una zona semplice (senza
 *  sotto-area) resta valida ed equivale alla prima riga della zona. */
constexpr int QUEST_AREA_MUL = 1000;
int QuestAreaKeyByVnum(int vnum);
bool QuestAreaRange(int area_key, int* lo_out, int* hi_out);
const char* QuestAreaName(int area_key);
bool QuestSameArea(int key_a, int key_b);
bool QuestRoomInArea(int vnum, int area_key);
/** Direzioni atlante da Il Crocevia all'ingresso dell'area (chiave d'area), o nullptr. */
const char* QuestAtlasRoute(int zone_idx);
/** Malus di banda al premio equip per zona (vicinanza+difficolta'); 0 se piena. */
int QuestZoneBandMalus(int zone_idx);
/** Tier ricompensa sacca a 3 livelli: 0 pieno (zone ardue), 2 facili, 1 resto. */
int QuestZoneRewardMalus(int zone_idx);
int EgoBladeSave(struct char_data* ch);
int EgoSave(struct char_data* ch);
int EqWBits(struct char_data* ch, const unsigned int bits);
int exist(char* s);
int exit_ok(struct room_direction_data* exit, struct room_data** rpp);
int fighting_in_room(int room_n);
int FindZone(int zone);
int follow_time(struct char_data* ch);
int getabunch(char* name, char* newname);
int GetApprox(int num, int perc);
int getFreeAffSlot(struct obj_data* obj);
int GetNewRace(struct char_file_u* s);
int GetSumRaceMaxLevInRoom(struct char_data* ch);
int HasHands(struct char_data* ch);
int HasObject(struct char_data* ch, int ob_num);
int HasWBits(struct char_data* ch, int bits);
int HowManyPCInRoom(long lRoom);
int HowManySpecials(struct char_data* ch);
int InvWBits(struct char_data* ch, int bits);
int IsAnimal(struct char_data* ch);
int IsBadSide(struct char_data* ch);
int IsDarkOutside(struct room_data* rp);
int IsDiabolic(struct char_data* ch);
int IsDragon(struct char_data* ch);
int IsExtraPlanar(struct char_data* ch);
int IsGiantish(struct char_data* ch);
int IsGiant(struct char_data* ch);
int IsGodly(struct char_data* ch);
int IsGoodSide(struct char_data* ch);
int IsHumanoid(struct char_data* ch);
int IS_LINKDEAD(struct char_data* ch);
int IsLycanthrope(struct char_data* ch);
int IsMagicSpell(int spell_num);
int IS_MURDER(struct char_data* ch);
int IsOnPmp(int room_nr);
int IsOther(struct char_data* ch);
int IsPerson(struct char_data* ch);
int IsReptile(struct char_data* ch);
int IsRideable(struct char_data* ch);
int IsRoomDistanceInRange(int nFirstRoom, int nSecondRoom, int nRange);
int IsSmall(struct char_data* ch);
int IsSpecialized(int sk_num);
int IS_STEALER(struct char_data* ch);
int IsUndead(struct char_data* ch);
int IS_UNDERGROUND(struct char_data* ch);
int IsVeggie(struct char_data* ch);
int ItemAlignClash(struct char_data* ch, struct obj_data* obj);
int ItemEgoClash(struct char_data* ch, struct obj_data* obj, int bon);
int LimObj(struct char_data* ch);
int MaxCanMemorize(struct char_data* ch, int spell);
int MaxChrForRace(struct char_data* ch);
int MaxConForRace(struct char_data* ch);
int MaxDexForRace(struct char_data* ch);
int MAX(int a, int b);
int MaxIntForRace(struct char_data* ch);
int MaxLimited(int lev);
int MAX_SPECIALS(struct char_data* ch);
int MaxStrForRace(struct char_data* ch);
int MaxWisForRace(struct char_data* ch);
int MEMORIZED(struct char_data* ch, int spl);
int MIN(int a, int b);
int MobCountInRoom(struct char_data* list);
int MobVnum(struct char_data* c);
int MountEgoCheck(struct char_data* ch, struct char_data* horse);
int NoSummon(struct char_data* ch);
bool MobCanSummonHere(struct char_data* ch);
bool BlockInstanceTravelSelf(struct char_data* ch, long room_nr);
bool BlockInstanceTravelSelf(struct char_data* ch, struct room_data* rp);
bool BlockInstanceTravelOther(struct char_data* ch, long room_nr);
bool BlockInstanceTravelOther(struct char_data* ch, struct room_data* rp);
bool BlockInstanceAstral(struct char_data* ch, long room_nr);
bool BlockInstanceAstral(struct char_data* ch, struct room_data* rp);
bool BlockOffPmpTravel(struct char_data* ch, int room_nr, bool other, bool english);
int number(int from, int to);
void init_game_rng();
int NumCharmedFollowersInRoom(struct char_data* ch);
int ObjVnum(struct obj_data* o);
int RecCompObjNum(struct obj_data* o, int obj_num);
int RideCheck(struct char_data* ch, int mod);
int room_of_object(struct obj_data* obj);
int scan_number(const char* text, int* rval);
int StandUp(struct char_data* ch);
int str_cmp2(const char* arg1, const char* arg2);
int str_cmp(const char* arg1, const char* arg2);
int strn_cmp(const char* arg1, const char* arg2, int n);
int too_many_followers(struct char_data* ch);
int WeaponImmune(struct char_data* ch);
struct char_data* char_holding(struct obj_data* obj);
struct char_data* FindMobDiffZoneSameRace(struct char_data* ch);
struct time_info_data age(struct char_data* ch);
unsigned int GetItemClassRestrictions(struct obj_data* obj);
unsigned IsImmune(struct char_data* ch, int bit);
unsigned IsResist(struct char_data* ch, int bit);
unsigned IsSusc(struct char_data* ch, int bit);
void age2(struct char_data* ch, struct time_info_data* g);
void age3(struct char_data* ch, struct time_info_data* g);
void CallForGuard(struct char_data* ch, struct char_data* vict, int lev, int area);
void CallForMobs(struct char_data* pChar, struct char_data* pVict, int iLevel, int iMobToCall);
void CleanZone(int zone);
void DevelopHatred(struct char_data* ch, struct char_data* v);
void DoNothing(void* pDummy);
bool inRange(int low, int high, int x);
void down_river(unsigned long pulse);
void FallOffMount(struct char_data* ch, struct char_data* h);
void FighterMove(struct char_data* ch);
void FORGET(struct char_data* ch, int spl);
void IncrementZoneNr(int nr);
void LearnFromMistake(struct char_data* ch, int sknum, int silent, int max);
void MakeNiftyAttack(struct char_data* ch);
void MonkMove(struct char_data* ch);
void* Mymalloc(long size);
void RecurseRoom(long lInRoom, int iLevel, int iMaxLevel, unsigned char* achVisitedRooms);
void RemAllAffects(struct char_data* ch);

/** set labels it: etichette display in italiano (default inglese). */
[[nodiscard]] bool wants_italian_labels(const struct char_data* ch);
/** Eccezione account (labels EN): BLUNT/PIERCE/SLASH al posto di BLUDGEONING/... */
[[nodiscard]] bool wants_short_en_phys_labels(const struct char_data* ch);
/** Puntatori alle tabelle Circle (compatibili con sprinttype/sprintbit). */
[[nodiscard]] const char** immunity_names_for(const struct char_data* ch);
[[nodiscard]] const char** item_types_for(const struct char_data* ch);
[[nodiscard]] const char** wear_bits_for(const struct char_data* ch);
[[nodiscard]] const char** extra_bits_for(const struct char_data* ch);
[[nodiscard]] const char** extra_bits2_for(const struct char_data* ch);
[[nodiscard]] const char** apply_types_for(const struct char_data* ch);
[[nodiscard]] const char** affected_bits_for(const struct char_data* ch);
[[nodiscard]] const char** affected_bits2_for(const struct char_data* ch);
[[nodiscard]] const char** spells_for(const struct char_data* ch);

void RestoreChar(struct char_data* ch);
void RiverPulseStuff(unsigned long pulse);
void RoomLoad(struct char_data* ch, int start, int end);
void RoomSave(struct char_data* ch, long start, long end);
void SetDefaultLang(struct char_data* ch);
void SetHunting(struct char_data* ch, struct char_data* tch);
void SetRacialStuff(struct char_data* mob);
void ApplyRaceChange(struct char_data* ch);
bool IsInnateAffectType(short type);
/* Durata sentinella per affect permanenti dei mob quest: affect_update non la
 * decrementa e non la rimuove. Nessuna formula di durata arriva a -100
 * (invisibilita' minimo -3, polymorph minimo -86). */
constexpr short kQuestMobPermanentDuration = -100;
bool HasInnateRaceFly(struct char_data* ch);
bool HasInnateRaceWaterBreath(struct char_data* ch);
bool HasInnateRaceInfravision(struct char_data* ch);
bool HasInnateClassDetectEvil(struct char_data* ch);
bool HasInnateClassProtEvil(struct char_data* ch);
bool HasActiveFly(struct char_data* ch);
bool HasActiveWaterBreath(struct char_data* ch);
bool HasActiveInfravision(struct char_data* ch);
bool HasActiveDetectEvil(struct char_data* ch);
bool HasActiveProtEvil(struct char_data* ch);
bool HasActiveSanctuary(struct char_data* ch);
void SyncInnateAffects(struct char_data* ch);
/** Alias di SyncImmunities (rebuild completo resistance[] + ponte bit). */
void ApplyRaceImmunities(char_data* ch);
void ApplyClassImmunities(char_data* ch);
void ApplyInnateImmunities(char_data* ch);
/** Salva immune/M_immune/susc in base_* e riempie base_resistance (load/create NPC). */
void CaptureImmunityBase(char_data* ch);
/**
 * NPC @race: toglie da base_* / base_resistance i bit di immunita' di razza.
 * SyncImmunities riapplica la razza corrente. No-op su PC/poly.
 */
void StripRaceImmunityBase(char_data* ch, int race);
/**
 * APPLY_RES_FIRE..APPLY_RES_THUNDER (69..89): slot oggetto con modifier = punti
 * di resistenza (-100..+100) per UN tipo; indice = posizione bit IMM_* (0..20).
 * Sommati in SyncImmunities insieme a APPLY_IMMUNE/M_IMMUNE/SUSC dell'eq.
 */
[[nodiscard]] inline constexpr bool IsApplyResLocation(int location) noexcept {
	return location >= APPLY_RES_FIRE && location <= APPLY_RES_THUNDER;
}
[[nodiscard]] inline constexpr int ApplyResIndexFromLocation(int location) noexcept {
	return IsApplyResLocation(location) ? location - APPLY_RES_FIRE : -1;
}
[[nodiscard]] inline constexpr int ApplyResLocationForIndex(int resist_index) noexcept {
	return (resist_index >= 0 && resist_index <= APPLY_RES_THUNDER - APPLY_RES_FIRE)
		? APPLY_RES_FIRE + resist_index : APPLY_NONE;
}
/** Medit: imposta base_resistance[index] (-100..+100), aggiorna base_* bit e Sync. */
void SetMobBaseResistance(char_data* ch, int resist_index, short value);
/** OR su ch dei soli APPLY_IMMUNE/M_IMMUNE/SUSC di obj (eq non indossato, es. golem). */
void OrObjectImmunities(char_data* ch, const obj_data* obj);
/** Golem: somma i punti APPLY_RES_<TIPO> di un pezzo non indossato a base_resistance.
 *  Da chiamare DOPO CaptureImmunityBase (che riscrive base_resistance dai bit). */
void AddObjectApplyResToBase(char_data* ch, const obj_data* obj);
/**
 * Ricostruisce resistance[] (-100..+100) poi il ponte bit immune/M_immune/susc.
 * Somma strati + clamp (cap PG/mob). PreProcDam usa GetEffectiveResistance.
 * L'editpool potra' sommare sopra in seguito.
 */
void SyncImmunities(char_data* ch);
/** Valore effettivo -100..+100 per un bit IMM_* (0 se bit non potenza di 2). */
[[nodiscard]] int GetEffectiveResistance(const char_data* ch, unsigned imm_bit) noexcept;
/**
 * Soglia armi magiche da resistance[]: -1 nessuno; 0 = nonmag; 1..4 = +N.
 * Conta solo immune vera (>=100). Resist (+50) sulle plus non conta.
 * Il livello piu' alto basta (immune +3 implica blocco fino a +3).
 */
[[nodiscard]] int GetWeaponImmunityLevel(const char_data* ch) noexcept;
/**
 * Soft clamp allineamento per classi che perdevano la classe uscendo dalla fascia:
 * paladino >= 350, ranger >= -350, druido in [-600, 600] (intersezione se multi).
 * Immortali/NPC: solo clamp globale ±1000. notify: messaggio se la fede trattiene.
 */
int set_alignment(struct char_data* ch, int value, bool notify = true);
/** Come set_alignment ma senza soft clamp di classe (wiz/creazione/copia). */
int set_alignment_raw(struct char_data* ch, int value);
int apply_alignment_delta(struct char_data* ch, int delta, bool notify = true);
/** true se value e' ammesso per le classi allineamento-sensibili di ch (PC mortale). */
[[nodiscard]] bool alignment_allowed_for_class(struct char_data* ch, int value);
/** Pulisce l'avviso clamp align del char (extract_char). */
void clear_align_clamp_warn(const struct char_data* ch);
void SpaceForSkills(struct char_data* ch);
void sprintbit(unsigned long vektor, const char* names[], char* result);
/** Come sprintbit, ma ritorna std::string (vuoto → "NOBITS"). Preferire per codice nuovo. */
std::string format_bit_names(unsigned long bits, const char* names[]);
/** Come sprintbit2 (due vettori di bit, es. extra_flags + extra_flags2), ritorna std::string. */
std::string format_bit_names2(unsigned long bits, const char* names[], unsigned long bits2, const char* names2[]);
/** Come sprinttype, ritorna std::string ("UNDEFINED" se fuori range). */
[[nodiscard]] std::string format_type_name(int type, const char* names[]);
void sprintbit2(unsigned long vektor, const char* names[], unsigned long vektor2, const char* names2[], char* result);
void sprinttype(int type, const char* names[], char* result);
int SpellpowerFromInt(const struct char_data* ch);
int SpellpowerTotal(const struct char_data* ch);
/*
 * APPLY_RESISTANCE: solo affect su char (non su oggetti), gestito in
 * SyncImmunities dopo il cap; affect_modify non lo tocca.
 *   bitvector = bit IMM_* dell'elemento (uno o piu')
 *   modifier >= 0 : buff = cap * kResistAffectCapScale + punti
 *                   (es. 65058 = 58 punti, tetto 65; cap 0 = tetto normale)
 *   modifier <  0 : debuff in punti, applicato per ultimo (floor -100)
 */
constexpr int kResistAffectCapScale = 1000;
/** Protezioni: base 45 + spellpower/2 (mono) o /3 (multi), tetto 65 / 60. */
constexpr int kProtectionResistBase = 45;
/** Protezioni di gruppo: stessa formula ma base 40 (stessi tetti 65 / 60). */
constexpr int kProtectionGroupResistBase = 40;
constexpr int kProtectionResistCapMono = 65;
constexpr int kProtectionResistCapMulti = 60;
[[nodiscard]] int ResistAffectEncodeBuff(int points, int cap);
[[nodiscard]] int ResistAffectPoints(int modifier);
[[nodiscard]] int ResistAffectCap(int modifier);
/** Modifier APPLY_RESISTANCE di una protezione lanciata da caster (calcolato al cast).
 *  base: 45 per le protezioni singole, 40 (kProtectionGroupResistBase) per quelle di gruppo. */
[[nodiscard]] int ProtectionResistModifier(struct char_data* caster,
										   int base = kProtectionResistBase);
/**
 * Tetto della resistenza necrotica di un PG sul danno: 50, 80 se la razza
 * e' immune al necrotico; una protezione dalla necrosi attiva lo alza fino
 * al suo tetto (60/65). Mai immune.
 */
[[nodiscard]] int NecroticPcDamageCap(const struct char_data* ch);
int SpellpowerMajorHealBonus(struct char_data* ch);
int SpellpowerMinorCureBonus(struct char_data* ch);
int SpellpowerOffensiveBonus(struct char_data* ch);
/** Come Offensive ma piu' debole (d5/d3/d2): spell ad area. */
int SpellpowerAoeBonus(struct char_data* ch);
int SpellpowerDispelLevelBonus(struct char_data* ch);
/** Seconda chance %; richiede vittima per soft/diff e high_level. */
int SpellpowerDispelPctBonus(struct char_data* ch, struct char_data* victim);
/** auto_dispel: fasce mono (un tiro/cast) oppure soglia livello per gli altri. */
bool DispelAffectSucceeded(struct char_data* ch, struct char_data* victim, bool auto_dispel);
/** False se entrambi i tiri (1o e 2o Spellpower) sono 0% e non c'e' auto_dispel. */
bool DispelHasAnyChance(struct char_data* ch, struct char_data* victim, bool auto_dispel);
bool AttackUsesSpellpower(int attacktype);
/** True per spell che colpiscono la stanza / multi-target (bonus AOE). */
bool AttackIsAreaSpell(int attacktype);
int ApplySpellpowerOffensive(struct char_data* ch, int dam, int attacktype, bool missile);

/**
 * Base + spellpower, poi save sul totale (meta' o zero).
 * Usare SpellpowerSuppressGuard prima di damage()/MissileDamage().
 */
int SpellDamageBeforeApply(struct char_data* ch, int base_dam, int attacktype,
						   bool victim_saved, bool zero_on_save = false);

/** While alive, ApplySpellpowerOffensive is a no-op (weapon-spell procs). */
struct SpellpowerSuppressGuard {
	SpellpowerSuppressGuard();
	~SpellpowerSuppressGuard();
	SpellpowerSuppressGuard(const SpellpowerSuppressGuard&) = delete;
	SpellpowerSuppressGuard& operator=(const SpellpowerSuppressGuard&) = delete;
};

void TeleportPulseStuff(unsigned long pulse);
struct time_info_data mud_time_passed(time_t t2, time_t t1);
void mud_time_passed2(time_t t2, time_t t1, struct time_info_data* t);
char RandomChar() ;
char RemColorString(char * buffer) ;
const char* RandomWord() ;
/** Numero con i punti delle migliaia per i giocatori (40781250 -> "40.781.250"). */
[[nodiscard]] std::string format_thousands(long long value);
/**
 * Importo: prima parola di s (spazi iniziali saltati), cifre con o senza
 * punti delle migliaia ("40781250" o "40.781.250"; dopo il primo gruppo
 * da 1-3 cifre, gruppi da 3). Suffisso opzionale k/K (=×1000) o m/M
 * (=×1.000.000), es. "300k", "2m", "1.500k". Segno meno opzionale ("-1").
 * nullopt se malformato o oltre long long.
 * Usato dai set di configure e dagli importi giocatore.
 */
[[nodiscard]] std::optional<long long> parse_amount(std::string_view s);
/** Come parse_amount ma nullopt anche se non sta in un int (oro, bet, ...). */
[[nodiscard]] std::optional<int> parse_amount_int(std::string_view s);
/** Come format_thousands ma allineato a destra su width colonne (tabelle). */
[[nodiscard]] std::string format_thousands_padded(long long value, std::size_t width);
template <typename T>
T tonumber(std::string source,T fallback) {
	try {
		return boost::lexical_cast<T>(source);
	}
	catch(...) {

	}
	return fallback;
}

} // namespace Alarmud
#endif
