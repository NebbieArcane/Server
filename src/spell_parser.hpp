/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*
 * spell_parser.hpp
 *
 *  Created on: 14 feb 2018
 *      Author: giovanni
 *
 * Licensed Material - Property of Hex Keep s.r.l.
 * (c) Copyright Hex Keep s.r.l. 2012-2014
 */
/***************************  System  include ************************************/
/***************************  Local    include ************************************/
#ifndef SRC_SPELL_PARSER_HPP_
#define SRC_SPELL_PARSER_HPP_
#include <string>
#include "spells.hpp"
namespace Alarmud {

extern const char* spells[];
extern const char* spells_ita[];
extern struct spell_info_type spell_info[MAX_SPL_LIST];
/** Nome leggibile di uno spell (numero 1-based) per identify/stat: gli spell solo-oggetto
 * restano "!...!" in spells[] (non lanciabili ne' praccabili) ma qui hanno un nome vero. */
[[nodiscard]] std::string spell_display_name(int spell_num);
[[nodiscard]] std::string spell_display_name(int spell_num, bool italian);
/** Indice 0-based in spells[]/spells_ita[] (terminatore "\\n"). */
[[nodiscard]] const char* spell_list_name(int zero_based_index, bool italian);
/** Lista prac/maestro: EN solo nome; IT "calcio (kick)" se diverso dall'EN. */
[[nodiscard]] std::string spell_practice_label(int zero_based_index, bool italian);
/** Cerca nome spell/skill in EN poi IT (come old_search_block; ritorno 1-based). */
[[nodiscard]] int search_spell_name(const char* argument, int begin, int length,
									int mode);

/* spell_parser.cpp */
bool ImpSaveSpell(struct char_data* ch, sh_int save_type, int mod);
bool circle_follow(struct char_data* ch, struct char_data* victim);
int effective_save_spell(struct char_data* ch, sh_int save_type, bool* auto_save = nullptr);
bool saves_spell(struct char_data* ch, sh_int save_type);
void spellid(int nr, struct char_data* ch, int cl, int sl);
void spello(int nr, ubyte beat, ubyte pos, ubyte mlev, ubyte clev, ubyte dlev, ubyte slev, ubyte plev, ubyte rlev, ubyte ilev, ubyte mana, sh_int tar, spell_func, sh_int sf, sh_int align,
			sh_int ostile);
int SPELL_LEVEL(struct char_data* ch, int sn);
void SpellWearOffSoon(int s, struct char_data* ch);
int check_falling(struct char_data* ch);
void check_drowning(struct char_data* ch);
void check_decharm(struct char_data* ch);
void SpellWearOff(int s, struct char_data* ch);
int check_nature(struct char_data* i);
int CheckMulti(struct char_data* i);
void CheckSpecialties(struct char_data* ch, struct affected_type* af);
void affect_update(unsigned long pulse);
void stop_follower(struct char_data* ch);
void die_follower(struct char_data* ch);
void add_follower(struct char_data* ch, struct char_data* leader);
void say_spell(struct char_data* ch, int si);
char* skip_spaces(const char* string);
void do_cast(struct char_data* ch, const char* argument, int cmd);
void cast_air_bubble(byte level, struct char_data* ch, const char* arg, int type, struct char_data* tar_ch, struct obj_data* tar_obj);
/* Perche' scoppia la bolla d'aria */
enum class BubblePop { OpenAir, Pierced };
/* Toglie la bolla d'aria a ch, se ce l'ha, con i messaggi del caso. */
void pop_air_bubble(struct char_data* ch, BubblePop why);
/* true (con messaggio) se bere la bolla in fiala adesso sarebbe sprecato. */
bool air_bubble_potion_refusal(struct char_data* ch, const struct obj_data* potion);
void assign_spell_pointers(void);
void check_falling_obj(struct obj_data* obj, int room);
} // namespace Alarmud
#endif /* SRC_SPELL_PARSER_HPP_ */

