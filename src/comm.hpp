/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/*$Id: comm.h,v 1.2 2002/02/13 12:30:57 root Exp $
*/
#ifndef __COMM_HPP
#define __COMM_HPP
/***************************  System  include ************************************/
#include <csignal>
#include <initializer_list>
#include <string>
#include <string_view>
/***************************  Local    include ************************************/
namespace Alarmud {
#define TO_ROOM    0
#define TO_VICT    1
#define TO_NOTVICT 2
#define TO_CHAR    3
#if not BLOCK_WRITE
#define SEND_TO_Q(messg, desc)  write_to_q((messg), &(desc)->output)
#else
#define SEND_TO_Q(messg, desc)  write_to_output((messg), desc)
#endif
#define FLUSH_TO_Q(messg,desc) write_to_descriptor(desc->descriptor,messg)


#define PLAYER_AUTH 0
#define DFLT_DIR		"lib"				/* default data directory     */

extern struct descriptor_data* descriptor_list;
extern struct descriptor_data* next_to_process;
extern uint16_t NumTimeCheck; /* indice anello per campioni aTimeCheck (modulo PULSE_MOBILE) */
extern uint64_t aTimeCheck[ PULSE_MOBILE ];
extern unsigned long pulse;
extern bool no_specials;
extern int slow_death;     /* Shut her down, Martha, she's sucking mud */
extern int mudshutdown;       /* clean shutdown */
extern int rebootgame;         /* reboot the game after a shutdown */
extern bool no_specials;    /* Suppress ass. of special routines */
extern long Uptime;            /* time that the game has been up */
extern volatile std::sig_atomic_t tics;
extern int PORT;

void InitScreen(struct char_data* ch) ;
void ParseAct(const char* str, struct char_data* ch, struct char_data* to, void* vict_obj, struct obj_data* obj, char* buf);
char* ParseAnsiColors(int UsingAnsi, const char* txt) ;
void UpdateScreen(struct char_data* ch, int update) ;
int _affected_by_s(struct char_data* ch, int skill) ;
void act(const char* str, int hide_invisible, struct char_data* ch,struct obj_data* obj, void* vict_obj, int type);
/** Come act() ma per il solo destinatario to (stessi controlli di TO_VICT/TO_NOTVICT).
 *  prefix (se non vuoto) va davanti alla riga gia' composta e con la maiuscola,
 *  es. "(6x) " nella visualizzazione compatta del combattimento. */
void act_to_one(const char* str, int hide_invisible, struct char_data* ch, struct obj_data* obj, void* vict_obj, struct char_data* to,
                const char* prefix = nullptr);
/** Abbassa l'articolo iniziale IT/EN (come $n/$p in act). Buffer statico. */
[[nodiscard]] const char* act_lower_leading_article(const char* name);
void actall(const char* s1, const char* s2, const char* s3,	struct char_data* ch, struct char_data* vc);
void close_socket(struct descriptor_data* d) ;
void close_socket_fd(int desc) ;
void close_sockets(int s) ;
void coma(int s) ;
void construct_prompt(std::string& outbuf, struct char_data* ch);
void flush_queues(struct descriptor_data* d) ;
void game_loop(int s) ;
int get_from_q(struct txt_q* queue, char* dest) ;
int init_socket(int port) ;
int run(int argc, const char* argv) ;
int new_connection(int s) ;
int new_descriptor(int s) ;
void nonblock(int s) ;
int process_input(struct descriptor_data* t) ;
int process_output(struct descriptor_data* t) ;
void raw_force_all(const char* to_force);
void run_the_game(int port) ;
void save_all() ;
void send_to_all(const char* messg) ;
void send_to_all_not_ch(struct char_data* ch, const char* messg) ;
void send_to_arctic(const char* messg) ;
void send_to_char(const char* messg, struct char_data* ch) ;
void send_to_desert(const char* messg) ;
void send_to_except(const char* messg, struct char_data* ch) ;
void send_to_out_other(const char* messg) ;
void send_to_outdoor(const char* messg) ;
void send_to_room(const char* messg, int room) ;
void send_to_room_except(const char* messg, int room, struct char_data* ch) ;
void send_to_room_except_two(const char* messg, int room, struct char_data* ch1, struct char_data* ch2);
void send_to_zone(const char* messg, struct char_data* ch) ;
void str2ansi(char* p2, const char* p1, int start, int stop) ;
struct timeval timediff(struct timeval* a, struct timeval* b) ;
int update_max_usage(void) ;
int write_to_descriptor(int desc, const char* txt) ;
void write_to_output(const char* txt, struct descriptor_data* t) ;
/**
 * Batch dell'output: tra begin e end le righe vanno accodate per descrittore;
 * alla fine quelle uguali (danno a parte) escono una volta sola con (xN).
 */
void begin_output_batch();
void end_output_batch();
class OutputBatch {
public:
	OutputBatch() { begin_output_batch(); }
	~OutputBatch() { end_output_batch(); }
	OutputBatch(const OutputBatch&) = delete;
	OutputBatch& operator=(const OutputBatch&) = delete;
};
void write_to_q(char* txt, struct txt_q* queue) ;

/*
 * Discorsi multi-riga allineati sotto le virgolette, indipendenti dal nome del mob.
 *
 * Esempio (bridge = " ti dice: '"):
 *   La statua di Anxur ti dice: 'Prima riga,
 *                                seconda riga.'
 *
 * Colori: nome e testo parlato in body_color; bridge (es. " ti dice: '" / " dice '")
 * e apice di chiusura in $c0007, cosi' la cornice resta neutra.
 *
 * Il padding delle righe successive e' strlen(nome + bridge) senza codici colore,
 * cosi' cambia automaticamente se il mob ha un nome piu' corto o lungo.
 *
 * bridge: testo fisso dopo il nome, deve includere l'apertura virgolette, es.
 *   " ti dice: '"   (verso un PG)
 *   " dice '"       (alla stanza)
 *
 * lines: pezzi del discorso SENZA le virgolette esterne; possono contenere
 *   codici $c00XX. body_color: colore del blocco (es. 11 giallo, 10 verde).
 *
 * Non usa act(): scrive con send_to_char per controllare indent e a capo.
 */
void send_multiline_quote(struct char_data* viewer, struct char_data* speaker,
						  std::string_view bridge,
						  std::initializer_list<std::string_view> lines,
						  int body_color);

/* Wrapper: speaker "ti dice: '" a un solo destinatario (colore 11). */
void say_multiline_to_char(struct char_data* ch, struct char_data* speaker,
						   std::initializer_list<std::string_view> lines);

/* Wrapper: speaker "dice '" a tutti in stanza tranne se stesso (colore 10). */
void say_multiline_to_room(struct char_data* speaker,
						   std::initializer_list<std::string_view> lines);

} // namespace Alarmud
#endif

