/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#ifndef __SPECIALPROC_HPP
#define __SPECIALPROC_HPP
/***************************  System  include ************************************/
/***************************  Local    include ************************************/
#include "typedefs.hpp"
namespace Alarmud {
/** Chi puo' usare la procedura in medit/oedit. Both: entrambi, o tipo incerto. */
enum class SpecialProcKind {
	Mob,
	Obj,
	Both
};

struct OtherSpecialProcEntry {
	const char* nome;
	genericspecial_func proc;
	SpecialProcKind kind;
};
extern struct OtherSpecialProcEntry otherproc[];
} // namespace Alarmud
#endif /* __SPECIALPROC_HPP */

