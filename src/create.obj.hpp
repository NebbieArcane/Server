/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/***************************  System  include ************************************/
/***************************  Local    include ************************************/
#ifndef __CREATE_OBJ_HPP
#define __CREATE_OBJ_HPP
namespace Alarmud {
void ObjEdit(struct char_data* ch, const char* arg) ;
void do_oedit(struct char_data* ch, const char* argument, int cmd) ;
/** Libera lo snapshot "prima dell'edit" di oedit per ch (no-op se assente). */
void oedit_snapshot_clear(struct char_data* ch) ;
} // namespace Alarmud
#endif // __CREATE_OBJ_HPP
