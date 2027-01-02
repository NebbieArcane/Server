/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef __SPEC_NEBBIEARCANE_HPP
#define __SPEC_NEBBIEARCANE_HPP
/***************************  System  include ************************************/
/***************************  Local    include ************************************/
namespace Alarmud {
/* Nebbie Arcane: Thanatos, Signora Bambole, Nightmare, BossKill, LibroEroi. */
/* Skeleton fase 0: implementazioni ancora nei file storici; da spostare qui. */

MOBSPECIAL_FUNC(BiosKaiThanatos);
MOBSPECIAL_FUNC(Vampire_Summoner);
MOBSPECIAL_FUNC(bambola);
MOBSPECIAL_FUNC(Nightmare);
MOBSPECIAL_FUNC(BossKill);
/** Rune a chi ha ucciso ch e a tutto il suo gruppo, premio intero a testa. */
bool PayBossRunes(struct char_data* ch, int premio);
OBJSPECIAL_FUNC(LibroEroi);
} // namespace Alarmud
#endif // __SPEC_NEBBIEARCANE_HPP
