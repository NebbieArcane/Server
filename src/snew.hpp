/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef __SNEW
#define __SNEW 1
/***************************  System  include ************************************/
/***************************  Local    include ************************************/
#include "act.off.hpp"
#include "specass2.hpp"
#include "version.hpp"
#include "signals.hpp"
#include "utility.hpp"
#include <memory>
namespace Alarmud {

#define STR 0
#define INT 1
#define WIS 2
#define DEX 3
#define CON 4
#define CHR 5
#define MONK_MAX_RENT 20
/* Valori per GetTargetType */
#define gtt_FIRST 0
#define gtt_IS_NONE 0
#define gtt_IS_SELF 1
#define gtt_IS_ENEMY 2
#define gtt_IS_POLY 3
#define gtt_IS_PLAYER 4
#define gtt_IS_FRIEND 5
#define gtt_IS_SUPPORTED 6
#define gtt_IS_BODYGUARDED 7
#define gtt_IS_CLAN 8
#define gtt_LAST 8
#define MIN_EXP(ch) (titles[GetMaxClass(ch)][GET_AVE_LEVEL(ch)].exp)
#define Ansi_len(s) (strlen(ParseAnsiColors(FALSE,s)))
int GetTargetType(struct char_data* ch,struct char_data* target,int ostility);
void AlignMod(struct char_data* ch,struct char_data* victim,int cmd);
ACTION_FUNC(do_setalign);
void ActionAlignMod(struct char_data* ch,struct char_data* victimi,int ostility);
const char* GetTargetTypeString(int target);
int GetAverageLevel(struct char_data* ch);
char* HostName();
bool IsTest();
bool SetTest(bool test=true);
char* GetKey(char* db, char* chiave);
int PutKey(char* db,char* chiave, char* value);
void DelKey(char* db,char* chiave);
int GetStat(struct char_data* ch, int stat);
long StatCost(struct char_data* ch, int stat); // SALVO meglio se long
int MaxStat(struct char_data* ch,int stat);
int SetStat(struct char_data* ch,int stat,int value);
int GetNum(struct char_data* pMob,int pos);
int GetNumR(struct room_data* pRoom,int pos);
struct char_data* CloneChar(struct char_data* ch,long nroom);
/** Ombra di un PG creata da CloneChar (clone su un PG). */
bool IsPcShadow(const struct char_data* ch);
float GetCharBonusIndex(struct char_data* ch);
/** Moltiplicatore razziale procarea (1.0 = umano). */
float ProcAreaRacialFactor(struct char_data* ch);
/** Potenza di combattimento reale per procarea: Tenuta 60% (HP, resistenze
 *  effettive fisiche e magiche, dodge, sanctuary), Danno al round 40%
 *  (attacchi, dadi, damroll/spellpower, fireshield), sustain max +12%.
 *  Per lo slot WIELD conta l'arma impugnabile piu' forte tra mano, inventario e
 *  contenitori (potenza d'ingresso). */
float ProcAreaPowerIndex(struct char_data* ch);
/** Come ProcAreaPowerIndex, ma nello slot override_slot considera override_obj
 *  (anche nullptr = slot vuoto) invece di ch->equipment[override_slot]. Pura: non modifica ch.
 *  override_slot < 0 = nessuna sostituzione. Valuta solo l'equip indossato:
 *  non sostituisce WIELD con armi in inventario/borse (usata dal gate della caccia). */
float ProcAreaPowerIndexWithSlot(struct char_data* ch, int override_slot,
								 struct obj_data* override_obj);

/* Confronto fra equipaggiamenti (tetto della Dimensione Effimera): la formula
 * e' la stessa, ma calcolata sul PG reale pc con i suoi edit, senza spell e
 * senza l'equip che ha addosso, piu' l'equip indicato. body e' il corpo che
 * porta gli oggetti (diverso da pc quando e' in poly). */

/** Copia dell'equip: resta valida anche se i pezzi si rompono o spariscono. */
struct ProcGearSnapshot;
/** Equip indossato da body e armi impugnabili che trasporta. */
std::shared_ptr<const ProcGearSnapshot> ProcAreaSnapshotGear(struct char_data* body,
															 struct char_data* pc);
/** Potenza di pc con l'equip della copia; per WIELD vale l'arma piu' forte. */
float ProcAreaSnapshotPower(struct char_data* pc, const ProcGearSnapshot& snapshot);
/** Potenza di pc con l'equip indossato da body, con override_obj nello slot
 *  override_slot (override_slot < 0 = equip attuale). */
float ProcAreaWornPower(struct char_data* pc, struct char_data* body, int override_slot,
						struct obj_data* override_obj);
} // namespace Alarmud
#endif

