/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* $Id: comm.c,v 1.1.1.1 2002/02/13 11:14:53 root Exp $
*** AlarMUD        comm.c main communication routines. Based on DIKU and
***                       SillyMUD.
*/
/***************************  System  include
 * ************************************/
#include <arpa/telnet.h>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <initializer_list>
#include <netdb.h>
#include <netinet/in.h>
#include <pwd.h>
#include <string>
#include <string_view>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <algorithm>
#include <unordered_map>
#include <vector>
/***************************  General include
 * ************************************/
#include "autoenums.hpp"
#include "config.hpp"
#include "constants.hpp"
#include "flags.hpp"
#include "logging.hpp"
#include "structs.hpp"
#include "typedefs.hpp"
#include "utils.hpp"

/***************************  Local    include
 * ************************************/
#include "act.info.hpp"
#include "act.move.hpp"
#include "act.other.hpp"
#include "act.wizard.hpp"
#include "ansi_parser.hpp"
#include "auction.hpp"
#include "comm.hpp"
#include "maximums.hpp"
#include "create.hpp"
#include "create.mob.hpp"
#include "create.obj.hpp"
#include "editor_term.hpp"
#include "cmdid.hpp"
#include "db.hpp"
#include "events.hpp"
#include "fight.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "db_purge.hpp"
#include "inventory_overflow.hpp"
#include "edit_portal.hpp"
#include "mobact.hpp"
#include "modify.hpp"
#include "mob.editor.hpp"
#include "procarea.hpp"
#include "server_text.hpp"
#include "signals.hpp"
#include "skills.hpp"
#include "snew.hpp"
#include "spell_parser.hpp"
#include "telnet_ttype.hpp"
#include "vt_screen.hpp"
#include "utility.hpp"
#include "vt100c.hpp"
#include "weather.hpp"

namespace Alarmud {
using std::chrono::duration_cast;
using std::chrono::microseconds;
using std::chrono::steady_clock;
using std::chrono::time_point;

#define PIDFILE "myst.pid"
/* Idle fuori gioco: menu/edit/creazione. Login/auth usa MAXIDLELOGINTIME. */
#define MAXIDLESTARTTIME 250
/* Idle stati login/account/password (secondi wall-clock). */
#define MAXIDLELOGINTIME 60
/* Max descriptor non-CON_PLYNG dallo stesso host (scanner/burst). */
#define MAX_NONPLAYING_PER_HOST 3
#define MAX_CONNECTS 1024 /* max number of descriptors (connections) */
/* THIS IS SYSTEM DEPENDANT, use 64 is not sure! */

#define MUDUSER "root"
#define DFLT_PORT 4000 /* default port */
#define MAX_NAME_LENGTH 15
#define MAX_HOSTNAME 256

#define STATE(d) ((d)->connected)

void descriptor_set_connected(struct descriptor_data* d,
							  e_connection_types state) {
	if(d == nullptr) {
		return;
	}
	if(d->connected == state) {
		return;
	}
	const e_connection_types old_state = d->connected;
	d->connected = state;
	d->idle_since = time(nullptr);
	/* Ingresso in gioco (login, nuovo PG, riconnessione): display automatico
	 * dal client rilevato via TTYPE, una volta per connessione. All'uscita
	 * da oedit/medit/redit (qualunque uscita passa di qui) in VT100 rimette
	 * regione di scroll e barra, che l'editor ha cancellato
	 * (vedi telnet_on_enter_playing). */
	if(state == CON_PLYNG) {
		telnet_on_enter_playing(d, IsEditorState(old_state));
		/* uscita dall'editor: look a fine comando (vedi game loop), perche'
		 * oedit/medit rimettono POSITION_STANDING solo dopo SET_STATE */
		if(IsEditorState(old_state)) {
			d->screen.look_pending = true;
		}
	}
	else if(IsEditorState(state) && !IsEditorState(old_state)) {
		vt_enter_editor(d); /* display 2: regione di scroll come display 1 */
	}
}

/** Stati auth/login: idle corto (MAXIDLELOGINTIME). Non include menu,
 *  creazione PG, oedit/medit (restano MAXIDLESTARTTIME). */
[[nodiscard]] static bool is_login_idle_state(e_connection_types st) {
	switch(st) {
	case CON_NME:
	case CON_NMECNF:
	case CON_PWDNRM:
	case CON_PWDGET:
	case CON_PWDCNF:
	case CON_PWDNEW:
	case CON_PWDNCNF:
	case CON_PWDOK:
	case CON_ACCOUNT_NAME:
	case CON_ACCOUNT_PWD:
	case CON_ACCOUNT_TOON:
	case CON_REGISTER:
	case CON_WIZLOCK:
		return true;
	default:
		return false;
	}
}

/** Quanti descriptor non-in-gioco dallo stesso host (case-insensitive). */
[[nodiscard]] static int count_nonplaying_same_host(const char* host) {
	if(host == nullptr || *host == '\0') {
		return 0;
	}
	int n = 0;
	for(struct descriptor_data* d = descriptor_list; d; d = d->next) {
		if(d->connected == CON_PLYNG) {
			continue;
		}
		if(strcasecmp(d->host, host) == 0) {
			++n;
		}
	}
	return n;
}

unsigned long pulse;
struct descriptor_data *descriptor_list, *next_to_process;
struct txt_block *bufpool = 0; /* pool of large output buffers */
int buf_largecount;            /* # of large buffers which exist */
int buf_overflows;             /* # of overflows of output */
int buf_switches;              /* # of switches from small to large buf */

/* int slow_nameserver = FALSE; */

int slow_death = 0;       /* Shut her down, Martha, she's sucking mud */
int mudshutdown = 0;      /* clean shutdown */
int rebootgame = 0;       /* reboot the game after a shutdown */
bool no_specials = false; /* Suppress ass. of special routines */
long Uptime;              /* time that the game has been up */

int maxdesc, avail_descs;
volatile std::sig_atomic_t tics = 0; /* for extern checkpointing */
int PORT = 0;

uint64_t aTimeCheck[PULSE_MOBILE];
uint16_t NumTimeCheck =
    0; /* indice anello per aTimeCheck[] (modulo PULSE_MOBILE) */

struct affected_type *Check_hjp, *Check_old_af;
struct char_data *Check_c;
char *Check_p = NULL;

void str2ansi(char *p2, const char *p1, int start, int stop) {
  int i, j;

  if ((start > stop) || (start < 0)) {
    p2[0] = '\0'; /* null terminate string */
  } else {
    if (start == stop) { /* will copy only 1 char at pos=start */
      p2[0] = p1[start];
      p2[1] = '\0';
    } else {
      j = 0;

      /* start or (start-1) depends on start index */
      /* if starting index for arrays is 0 then use start */
      /* if starting index for arrays is 1 then use start-1 */

      for (i = start; i <= stop; i++) {
        p2[j++] = p1[i];
      }
      p2[j] = '\0'; /* null terminate the string */
    }
  }
}

char *ParseAnsiColors(int UsingAnsi, const char *txt) {
  static char buf[MAX_STRING_LENGTH] = "";
  char tmp[20];

  int f = 0;

  buf[0] = 0;
  for (int l = 0; *txt;) {
    /* Ogni giro aggiunge al massimo una sequenza ANSI (12 byte) o 1 carattere;
     * lascia spazio per il reset finale. Oltre: tronca, non sforare il buffer. */
    if (l > MAX_STRING_LENGTH - 32) {
      break;
    }
    if (*txt == '\\' && *(txt + 1) == '$') {
      txt += 2;
      buf[l++] = '$';
    } else if (*txt == '$' &&
               (toupper(*(txt + 1)) == 'C' ||
                (*(txt + 1) == '$' && toupper(*(txt + 2)) == 'C'))) {
      if (*(txt + 1) == '$') {
        txt += 3;
      } else {
        txt += 2;
      }
      str2ansi(tmp, txt, 0, 3);

      /* if using ANSI */
      if (UsingAnsi) {
        const char *seq = ansi_parse(tmp);
        if (seq) {
          strcat(buf, seq);
        }
      } else
      /* if not using ANSI   */
      {
        strcat(buf, "");
      }

      txt += 4;
      l = strlen(buf);
      f++;
    } else {
      buf[l++] = *txt++;
    }
    buf[l] = 0;
  }
  if (f && UsingAnsi) {
    const char *reset = ansi_parse("0007");
    if (reset) {
      strcat(buf, reset);
    }
  }

  return buf;
}

/* *********************************************************************
 *  main game loop and related stuff                                       *
 ********************************************************************* */

// int __main ()
//{
//   return(1);
// }

/* jdb code - added to try to handle all the different ways the connections
   can die, and try to keep these 'invalid' sockets from getting to select
*/

void close_socket_fd(int desc) {
  struct descriptor_data *d;

#if defined(LOG_DEBUG)
  mudlog(LOG_CHECK, "begin close_socket_fd");
#endif

  for (d = descriptor_list; d; d = d->next) {
    if (d->descriptor == desc) {
      close_socket(d);
    }
  }

#if defined(LOG_DEBUG)
  mudlog(LOG_CHECK, "end close_socket_fd");
#endif
}

int run(int port, const char *dir) {
#ifdef env_release
  boost::format fmt("Release: Starting %s rel %s ");
#elif defined(env_master)
  boost::format fmt("Master: Starting %s rel %s ");
#elif defined(env_devel)
  boost::format fmt("Devel: Starting %s rel %s ");
#elif defined(env_vagrant)
  boost::format fmt("Vagrant: Starting %s rel %s ");
#else
  boost::format fmt("Local: Starting %s rel %s ");
#endif
  fmt % version() % release();
  mudlog(LOG_ALWAYS, fmt.str().c_str());
#ifndef env_vagrant
  slackNotify(fmt.str().c_str(), ":european_castle:");
#endif

  mudlog(LOG_ALWAYS, "Compiled on %s", compilazione());

  mudlog(LOG_ALWAYS, "Pulse:%-10s%-10s%-10s%-10s%-10s%-10s", "zone", "river",
         "teleport", "violence", "mobile", "tick");
  mudlog(LOG_ALWAYS, "Value:%10d%10d%10d%10d%10d%10d", PULSE_ZONE, PULSE_RIVER,
         PULSE_TELEPORT, PULSE_VIOLENCE, PULSE_MOBILE,
         (PULSE_PER_SEC * SECS_PER_MUD_HOUR));
  mudlog(LOG_ALWAYS, "Reading data from ./%s", dir);
  mudlog(LOG_ALWAYS, "Test mode: %s", (IsTest() ? "ON" : "off"));
  printFlags();
  Uptime = time(0);

  mudlog(LOG_ALWAYS, "Running game on port %d.", port);
  mudlog(LOG_ALWAYS, "Using %s as data directory.", dir);
  mudlog(LOG_ALWAYS, "Pid: %d", getpid());
  mudlog(LOG_ALWAYS, "Host: %s", HostName());
  /* scrive il proprio pid in 'dir' */
  FILE *fd;
  fd = fopen(PIDFILE, "w");
  if (fd) {
    fprintf(fd, "%d", getpid());
    fclose(fd);
  }

  init_game_rng();
  WizLock = FALSE;

  run_the_game(port);
  return (0);
}

/* Init sockets, run game, and cleanup sockets */
void run_the_game(int port) {
  int s;
  descriptor_list = NULL;
  mudlog(LOG_CHECK, "Opening mother connection.");
  s = init_socket(port);
  mudlog(LOG_CHECK, "Signal trapping.");
  signal_setup();
  event_init();
  boot_db();
  edit_portal_init(); /* API portale: parte solo se configurata, mai bloccante */
  LOG_FATAL("Verbosity 1: LSYSERR LSERVICE error level enabled");
  LOG_ALERT("Verbosity 2: LERROR LCONNECT error level also enabled");
  LOG_WARN("Verbosity 3: LCHECK error level also enabled");
  LOG_INFO("Verbosity 4: LPLAYERS LMOBILES error level also enabled");
  LOG_TRACE("Verbosity 5: LSAVE,LMAIL,LRANK error level also enabled");
  LOG_DBG("Verbosity 6: LWHO error level also enabled");
  PORT = port;
  mudlog(LOG_ALWAYS, "Entering game loop on port %d", PORT);
  game_loop(s);
  close_sockets(s);
  edit_portal_shutdown(); /* join thread API: altrimenti myst resta vivo dopo exit */
  if (rebootgame) {
    mudlog(LOG_ALWAYS, "Rebooting.");
  }
  mudlog(LOG_ALWAYS, "Normal termination of game.");
}

/* Accept new connects, relay commands, and call 'heartbeat-functs' */
void game_loop(int s) {
  fd_set input_set, output_set, exc_set;

  char comm[MAX_INPUT_LENGTH];
  char promptbuf[255];
  struct descriptor_data *point, *next_point;
  for (uint i = 0; i < sizeof(aTimeCheck) / sizeof(aTimeCheck[0]); i++) {
    aTimeCheck[i] = OPT_USEC;
  }

  maxdesc = s;

  /* !! Change if more needed !! */
  avail_descs = getdtablesize() - 2; /* never used, pointless? */
  std::chrono::time_point<steady_clock, steady_clock::duration> next_tick =
      steady_clock::now();
  /* Main loop */
  while (!mudshutdown) {
    /*
     * After a long block (I/O hang, stop, host freeze) next_tick stays in the
     * past and sleep_until returns immediately: the loop spins at full CPU
     * "catching up" pulses, and login idle (wait--) hits Timeout in ms.
     * Skip catch-up beyond a small lag budget; lost ticks are preferable.
     */
    {
      const auto now = steady_clock::now();
      constexpr auto kMaxCatchUp = std::chrono::seconds(2);
      if(next_tick + kMaxCatchUp < now) {
        const auto lag_ms =
            std::chrono::duration_cast<std::chrono::milliseconds>(now - next_tick)
                .count();
        mudlog(LOG_CHECK, "game loop: skipped catch-up after %dms lag",
               static_cast<int>(lag_ms > 2147483647LL ? 2147483647LL : lag_ms));
        next_tick = now;
      }
    }
    next_tick += microseconds(
        OPT_USEC); // In caso di lag, il tick successivo avviene prima
    FD_ZERO(&input_set);
    FD_ZERO(&output_set);
    FD_ZERO(&exc_set);

    FD_SET(s, &input_set);
    /* Attivo il selettore della mother connection */
    for (point = descriptor_list; point; point = point->next)
    /* Attivo i descrittori per tutti i player connessi */
    {
      FD_SET(point->descriptor, &input_set);
      FD_SET(point->descriptor, &exc_set);
      FD_SET(point->descriptor, &output_set);

      if (maxdesc < point->descriptor) {
        maxdesc = point->descriptor;
      }
      /* Mi porto in maxdesc il numero piu' alto di descrittore */
    }

    /**
     * Select called with null time do not block
     */
    static timeval null_time({0, 0});
    if (select(maxdesc + 1, &input_set, &output_set, &exc_set, &null_time) <
        0) {
      mudlog(LOG_ERROR, "Select poll: %s", strerror(errno));
      /* one of the descriptors is broken... */
      for (point = descriptor_list; point; point = next_point) {
        next_point = point->next;
        write_to_descriptor(point->descriptor, "\n\r");
      }
    }
    /*
     * Nessuna attesa qui: l'attesa del pulse avviene a fine ciclo, cosi'
     * l'input letto dal select sopra viene eseguito subito. Prima c'era un
     * secondo sleep_until in questo punto, che faceva aspettare ogni comando
     * un pulse in piu' (latenza 250-500ms invece di 0-250ms).
     */

    /* Respond to whatever might be happening */
    /* New connection? */
    if (FD_ISSET(s, &input_set)) {
      mudlog(LOG_CONNECT, "New connection started");
      if (new_descriptor(s) < 0) {
        mudlog(LOG_CONNECT, "Error on select:%s", strerror(errno));
      }
      mudlog(LOG_CONNECT, "Connection established");
    }

    /* kick out the freaky folks */
    /* Se ci sono eccezioni sul descrittore lo chiude */
    for (point = descriptor_list; point; point = next_point) {
      next_point = point->next;
      if (FD_ISSET(point->descriptor, &exc_set)) {
        FD_CLR(point->descriptor, &input_set);
        FD_CLR(point->descriptor, &output_set);
        close_socket(point);
      }
    }
    // Reading from ready descriptors
    for (point = descriptor_list; point; point = next_point) {
      next_point = point->next;
      if (FD_ISSET(point->descriptor, &input_set))
        if (process_input(point) < 0) {
          close_socket(point);
        }
    }

    /* process_commands; */
    for (point = descriptor_list; point; point = next_to_process) {
      next_to_process = point->next;
      if (point->connected == CON_PLYNG) {
        /* aggiorno il contatore delle posizioni
         * */
        GET_TEMPO_IN(point->character, GET_POS(point->character))++;
      } else {
        const int idle_limit =
            is_login_idle_state(point->connected) ? MAXIDLELOGINTIME
                                                 : MAXIDLESTARTTIME;
        if ((time(nullptr) - point->idle_since) > idle_limit) {
          // Was not doing anything useful, probably waiting at initial prompt
          mudlog(LOG_CHECK, "Fried dummy connection from [HOST:%s] (idle>%d)",
                 point->host, idle_limit);
          write_to_descriptor(point->descriptor, "Timeout!\n\r");
          if (point->connected == CON_EDITING ||
              point->connected == CON_OBJ_EDITING ||
              point->connected == CON_MOB_EDITING) {
            write_to_descriptor(point->descriptor,
                                "Smetti di plasmare la materia.\n\r");
            oedit_snapshot_clear(point->character);
            act("$n smette di "
                "$c0009p$c0010l$c0011a$c0012$c0013s$c0014m$c0009a$c0010r$"
                "c0011e$c0007 la materia.",
                FALSE, point->character, 0, 0, TO_ROOM);
            SET_STATE(point, CON_PLYNG);
            GET_POS(point->character) = POSITION_STANDING;
          } else
            close_socket(point);
        }
      }
      const long long wait_after = static_cast<long long>(point->wait) - 1LL;
      point->wait = static_cast<int>(wait_after);
      if ((wait_after <= 0LL) && get_from_q(&point->input, comm)) {
        if (point->character && point->connected == CON_PLYNG &&
            point->character->specials.was_in_room != NOWHERE) {
          point->character->specials.was_in_room = NOWHERE;
          act("$n e' rientrat$b.", TRUE, point->character, 0, 0, TO_ROOM);
        }
        if (point->connected != CON_PLYNG) {
          point->idle_since = time(nullptr);
        }
        point->wait = 1;
        if (point->character) {
          point->character->specials.timer = 0;
        }
        point->prompt_mode = 1;
        if (point->str) {
          string_add(point, comm);
        } else if (point->connected == CON_PLYNG && !point->showstr_point) {
          command_interpreter(point->character, comm);
        } else if (point->showstr_point) {
          show_string(point, comm);
        } else if (point->connected == CON_EDITING) {
          RoomEdit(point->character, comm);
        } else if (point->connected == CON_OBJ_EDITING) {
          ObjEdit(point->character, comm);
        } else if (point->connected == CON_MOB_EDITING) {
          MobEdit(point->character, comm);
        } else if (point->connected == CON_OBJ_FORGING) {
          ForgeString(point->character, comm, 0);
        } else {
          nanny(point, comm);
        }
      }
    }

    /* uscita da redit/oedit/medit: la stanza si rivede al posto del menu
     * (display 1 dall'alto, display 2 nel pannello) */
    for (point = descriptor_list; point; point = point->next) {
      if (point->screen.look_pending) {
        point->screen.look_pending = false;
        if (point->connected == CON_PLYNG && point->character != nullptr) {
          do_look(point->character, "", CMD_LOOK);
        }
      }
    }

    /* riepilogo uccisioni del pulse: una riga invece di una per mob */
    for (point = descriptor_list; point; point = point->next) {
      if (point->character) {
        flush_kill_summary(point->character);
      }
    }
    clear_kill_summaries(); /* scarta voci di PG estratti/senza link */
    /* dopo le righe xp (riepilogo, achievement, premi): promozioni a Principe */
    flush_prince_promotions();

    /* either they are out of the game */
    /* or they want a prompt.          */
    for (point = descriptor_list; point; point = next_point) {
      next_point = point->next;

#if not BLOCK_WRITE
      if (FD_ISSET(point->descriptor, &output_set) && point->output.head)
#else
      if (FD_ISSET(point->descriptor, &output_set) && *(point->output)) {
#endif
        if (process_output(point) < 0) {
          close_socket(point);
        }

        else {
          point->prompt_mode = 1;
        }
    }
  }

  /* give the people some prompts  */
  for (point = descriptor_list; point; point = point->next) {
    if (point->prompt_mode) {
      /* display 2: pannello della stanza aggiornato prima del prompt */
      vt_before_prompt(point);
      if (point->str) {
        write_to_descriptor(point->descriptor, "> ");
      } else if (point->showstr_point)
        write_to_descriptor(point->descriptor,
                            point->connected == CON_PLYNG
                                ? "[Batti INVIO per continuare/Q per uscire] "
                                : "[Batti INVIO] ");
      else if (point->connected == CON_PLYNG) {
        if (point->character->term == VT100) {
          /* statusbar in fondo: ridisegna solo le righe cambiate */
          vt_status_update(point);
          sprintf(promptbuf, "> ");
        } else {
          construct_prompt(promptbuf, point->character);
        }
        write_to_descriptor(
            point->descriptor,
            ParseAnsiColors(
                IS_SET(point->character->player.user_flags, USE_ANSI),
                promptbuf));
      }
      /*
       * Telnet Go Ahead dopo il prompt: segnala al client (Mudlet, ecc.) che
       * il prompt e' completo. Serve per i trigger sul prompt e per la misura
       * del lag lato client.
       */
      /*
       * Anche dentro oedit/medit/redit: Mudlet tiene in sospeso le righe
       * senza newline finche' non arriva GA o un \n. Telnet ignora il GA.
       */
      if (point->str || point->showstr_point ||
          point->connected == CON_PLYNG ||
          IsEditorState(point->connected)) {
        static const char go_ahead[] = {static_cast<char>(IAC),
                                        static_cast<char>(GA), '\0'};
        write_to_descriptor(point->descriptor, go_ahead);
      }
      point->prompt_mode = 0;
    }
  }

  /* handle heartbeat stuff */
  /* Note: pulse now changes every 1/4 sec  */

  pulse++;
  event_process();
  edit_portal_process_pending(); /* snapshot PG online + check worker */
  inventory_save_pulse(pulse);
  inventory_overflow_checkpoint_pulse(pulse);
  body_save_pulse(); /* al massimo un PG per pulse (gain_exp rimandati) */

  if (!(pulse % PULSE_ZONE)) {
    zone_update();
    check_reboot();
    procarea_tick_cleanup();
    refund_history_purge_tick(); /* storico refund: una volta al giorno */
  }

  if (!(pulse % PULSE_MAXUSAGE)) {
    update_max_usage();
  }

  if (!(pulse % PULSE_RIVER)) {
    RiverPulseStuff(pulse);
  }

  if (!(pulse % PULSE_TELEPORT)) {
    TeleportPulseStuff(pulse);
  }

  if (!(pulse % PULSE_VIOLENCE)) {
    check_mobile_activity(pulse);
    perform_violence(pulse);
  }
#if ENABLE_AUCTION
  if (!(pulse % (PULSE_AUCTION))) {
    auction_update();
  }
#endif
  if (!(pulse % (SECS_PER_MUD_HOUR * PULSE_PER_SEC))) {
    weather_and_time(1);
    affect_update(pulse); /* things have been sped up by combining */
    if (time_info.hours == 1) {
      update_time();
    }
  }

  if (!(pulse % PULSE_EQ)) { /* ogni 5 minuti registra il valore dell'eq */
    buglog(LOG_CHECK, "Valore medio eq in gioco: %f", AverageEqIndex(-1));
  }

  tics = tics + 1; /* tics since last checkpoint signal */
  process_pending_signals();
  /**
   * Changed timing out select with thread_sleep as a first step to a
   * multithuread version We could at least move the non playing sockets to
   * their own thread Also moved to the end of the loop
   */
  microseconds lag(1);
  do {
    std::this_thread::sleep_until(next_tick);
    lag = duration_cast<microseconds>(steady_clock::now() - next_tick);
  } while (lag.count() < 0);
  /* check out the time */
  aTimeCheck[NumTimeCheck % PULSE_MOBILE] = lag.count() + OPT_USEC;
  NumTimeCheck++;

} /* main loop ebd */
}

/* ******************************************************************
 * general utility stuff for local use                              *
 ****************************************************************** */

int get_from_q(struct txt_q *queue, char *dest) {
  struct txt_block *tmp;

  /* Q empty? */
  if (!queue) {
    return (0);
  }
  if (!queue->head) {
    return (0);
  }

  if (!dest) {
    mudlog(LOG_SYSERR, "Sending message to null destination.");
    return (0);
  }

  tmp = queue->head;

  if (dest && queue->head->text) {
    strcpy(dest, queue->head->text);
  }

  queue->head = queue->head->next;

  free(tmp->text);

  free(tmp);

  return (1);
}

void write_to_q(char *txt, struct txt_q *queue) {
  struct txt_block *pNew;
  char tbuf[256];
  int strl;

  if (!queue) {
    mudlog(LOG_ERROR, "Output message to non-existant queue");
    return;
  }

  CREATE(pNew, struct txt_block, 1);
  strl = strlen(txt);
  if (strl < 0 || strl > 45000) {
    mudlog(LOG_ERROR,
           "strlen returned bogus length in write_to_q, string was:");
    for (strl = 0; strl < 120; strl++) {
      tbuf[strl] = txt[strl];
    }
    tbuf[strl] = 0;

    mudlog(LOG_CHECK, tbuf);

    free(pNew);
    return;
  }
  pNew->text = (char *)strdup(txt);
  pNew->next = NULL;

  /* Q empty? */
  if (!queue->head) {
    queue->head = queue->tail = pNew;
  } else {
    queue->tail->next = pNew;
    queue->tail = pNew;
  }
}

#if BLOCK_WRITE
namespace {
int output_batch_depth = 0;

/** Scrive subito nel buffer del descrittore (small -> large -> spill). */
void write_to_output_now(const char* txt, descriptor_data* t) {
  /* buffer grande pieno: accoda nello spill, fino a un limite */
  if (t->bufptr < 0) {
    constexpr std::size_t max_spill = 256 * 1024;
    if (t->overflow_spill.size() < max_spill) {
      t->overflow_spill.append(txt);
      if (t->overflow_spill.size() >= max_spill) {
        t->overflow_spill.append(
            "\n\r[Troppa roba tutta insieme, parte dei messaggi e' andata persa.]\n\r");
        mudlog(LOG_ERROR, "write_to_output: spill pieno, output troncato");
      }
    }
    return;
  }

  const std::size_t size = std::strlen(txt);
  const std::size_t used = std::strlen(t->output);

  if (t->bufspace >= size) {
    std::memcpy(t->output + used, txt, size + 1);
    t->bufspace -= static_cast<unsigned int>(size);
    t->bufptr = static_cast<int>(used + size);
    return;
  }

  /* gia' sul buffer grande, o non basta nemmeno quello: il resto va nello spill */
  if (t->large_outbuf || size + used > LARGE_BUFSIZE) {
    t->bufptr = -1;
    buf_overflows++;
    t->overflow_spill.assign(txt);
    return;
  }

  buf_switches++;
  if (bufpool) {
    t->large_outbuf = bufpool;
    bufpool = bufpool->next;
  } else {
    CREATE(t->large_outbuf, struct txt_block, 1);
    CREATE(t->large_outbuf->text, char, LARGE_BUFSIZE);
    buf_largecount++;
  }

  std::memcpy(t->large_outbuf->text, t->output, used);
  std::memcpy(t->large_outbuf->text + used, txt, size + 1);
  t->output = t->large_outbuf->text;
  t->bufspace = static_cast<unsigned int>(LARGE_BUFSIZE - 1 - used - size);
  t->bufptr = static_cast<int>(used + size);
}

/** Riga raggruppabile: finisce con \n\r e ha del testo. */
[[nodiscard]] bool batchable_line(const std::string& line) {
  return line.size() > 2 && line.compare(line.size() - 2, 2, "\n\r") == 0;
}

/** Lunghezza della sequenza ANSI (ESC[...m) che inizia in pos, 0 se non c'e'. */
[[nodiscard]] std::size_t ansi_sequence_length(const std::string& text, std::size_t pos) {
  if (pos + 1 >= text.size() || text[pos] != '\033' || text[pos + 1] != '[') {
    return 0;
  }
  const std::size_t end = text.find('m', pos + 2);
  if (end == std::string::npos) {
    return 0;
  }
  return end - pos + 1;
}

/**
 * Rimette insieme i pezzi accodati e li divide in righe. ParseAnsiColors
 * aggiunge il reset colore DOPO il \n\r (e act() manda un "$c0007" a parte):
 * quei reset vengono spostati prima del \n\r della riga a cui appartengono,
 * cosi' le righe colorate finiscono con \n\r e possono essere raggruppate.
 * Solo i reset: il primo colore diverso apre la riga dopo e resta li'
 * (altrimenti il (xN) di coalesce_batch prenderebbe il colore della riga dopo).
 */
[[nodiscard]] std::vector<std::string> split_batch_lines(const std::vector<std::string>& chunks) {
  std::string all;
  for (const std::string& chunk : chunks) {
    all += chunk;
  }
  /* Stesso reset che appende ParseAnsiColors; vuoto con SYS_NOANSI. */
  const char* reset_seq = ansi_parse("0007");
  const std::string reset = reset_seq != nullptr ? reset_seq : "";
  std::vector<std::string> lines;
  std::size_t pos = 0;
  while (pos < all.size()) {
    const std::size_t eol = all.find("\n\r", pos);
    if (eol == std::string::npos) {
      lines.push_back(all.substr(pos));
      break;
    }
    std::size_t next = eol + 2;
    std::string trailing;
    while (!reset.empty() && all.compare(next, reset.size(), reset) == 0) {
      trailing += reset;
      next += reset.size();
    }
    lines.push_back(all.substr(pos, eol - pos) + trailing + "\n\r");
    pos = next;
  }
  return lines;
}

/** Testo visibile, senza sequenze ANSI. */
[[nodiscard]] std::string strip_ansi(const std::string& text) {
  std::string visible;
  visible.reserve(text.size());
  for (std::size_t i = 0; i < text.size();) {
    const std::size_t len = ansi_sequence_length(text, i);
    if (len > 0) {
      i += len;
    }
    else {
      visible += text[i];
      ++i;
    }
  }
  return visible;
}

/**
 * Cerca l'ultimo "[numero]" (il danno mostrato agli immortali). Le sequenze
 * ANSI tipo ESC[1;33m non chiudono con ']' e quindi non vengono prese.
 */
[[nodiscard]] bool find_damage_tag(const std::string& line, std::size_t& open, std::size_t& close, long& value) {
  std::size_t pos = line.rfind(']');
  while (pos != std::string::npos && pos > 0) {
    std::size_t start = pos;
    while (start > 0 && std::isdigit(static_cast<unsigned char>(line[start - 1]))) {
      --start;
    }
    if (start < pos && pos - start <= 9 && start > 0 && line[start - 1] == '[') {
      open = start - 1;
      close = pos;
      value = std::stol(line.substr(start, pos - start));
      return true;
    }
    pos = line.rfind(']', pos - 1);
  }
  return false;
}

/**
 * Cerca l'ultimo contatore "N/M" (progressi degli achievement) nel testo
 * visibile; begin/end delimitano N.
 */
[[nodiscard]] bool find_progress_counter(const std::string& visible, std::size_t& begin, std::size_t& end) {
  std::size_t slash = visible.rfind('/');
  while (slash != std::string::npos && slash > 0) {
    const bool digit_after = slash + 1 < visible.size() &&
                             std::isdigit(static_cast<unsigned char>(visible[slash + 1]));
    std::size_t start = slash;
    while (start > 0 && std::isdigit(static_cast<unsigned char>(visible[start - 1]))) {
      --start;
    }
    if (digit_after && start < slash && slash - start <= 9) {
      begin = start;
      end = slash;
      return true;
    }
    slash = visible.rfind('/', slash - 1);
  }
  return false;
}

/** true se il testo visibile e' vuoto o solo spazi/a capo: righe vuote mai raggruppate. */
[[nodiscard]] bool blank_text(const std::string& visible) {
  return std::all_of(visible.begin(), visible.end(),
                     [](unsigned char c) { return std::isspace(c) != 0; });
}

struct BatchEntry {
  std::string text;
  int count = 0;
  bool has_tag = false;
  bool has_counter = false;
  std::size_t tag_open = 0;
  std::size_t tag_close = 0;
  long min_value = 0;
  long max_value = 0;
};

/** Chiave di raggruppamento: testo visibile con danno e contatore neutralizzati. */
[[nodiscard]] std::string batch_key(const std::string& line, bool& counter) {
  std::string key = strip_ansi(line);
  std::size_t begin = 0;
  std::size_t end = 0;
  counter = find_progress_counter(key, begin, end);
  if (counter) {
    key.replace(begin, end - begin, "#");
  }
  std::size_t open = 0;
  std::size_t close = 0;
  long value = 0;
  if (find_damage_tag(key, open, close, value)) {
    key.replace(open, close - open + 1, "[#]");
  }
  return key;
}

/**
 * Righe uguali (a parte il danno) diventano una sola con (xN) e [min-max];
 * le righe di progresso "N/M" tengono l'ultimo valore con (+N).
 */
[[nodiscard]] std::vector<std::string> coalesce_batch(const std::vector<std::string>& lines) {
  std::vector<BatchEntry> entries;
  std::unordered_map<std::string, std::size_t> by_key;

  for (const std::string& line : lines) {
    if (!batchable_line(line)) {
      BatchEntry entry;
      entry.text = line;
      entry.count = 1;
      entries.push_back(entry);
      continue;
    }
    bool counter = false;
    const std::string key = batch_key(line, counter);
    if (blank_text(key)) {
      BatchEntry entry;
      entry.text = line;
      entry.count = 1;
      entries.push_back(entry);
      continue;
    }
    std::size_t open = 0;
    std::size_t close = 0;
    long value = 0;
    const bool tagged = !counter && find_damage_tag(line, open, close, value);

    const auto found = by_key.find(key);
    if (found == by_key.end()) {
      BatchEntry entry;
      entry.text = line;
      entry.count = 1;
      entry.has_counter = counter;
      entry.has_tag = tagged;
      entry.tag_open = open;
      entry.tag_close = close;
      entry.min_value = value;
      entry.max_value = value;
      by_key.emplace(key, entries.size());
      entries.push_back(entry);
      continue;
    }
    BatchEntry& entry = entries[found->second];
    ++entry.count;
    if (entry.has_counter) {
      entry.text = line; /* vince l'ultimo valore */
    }
    else if (tagged) {
      entry.min_value = std::min(entry.min_value, value);
      entry.max_value = std::max(entry.max_value, value);
    }
  }

  std::vector<std::string> out;
  out.reserve(entries.size());
  for (BatchEntry& entry : entries) {
    if (entry.count > 1) {
      if (entry.has_counter) {
        entry.text.insert(entry.text.size() - 2, " (+" + std::to_string(entry.count) + ")");
      }
      else {
        if (entry.has_tag && entry.min_value != entry.max_value) {
          entry.text.replace(entry.tag_open, entry.tag_close - entry.tag_open + 1,
                             "[" + std::to_string(entry.min_value) + "-" +
                                 std::to_string(entry.max_value) + "]");
        }
        entry.text.insert(entry.text.size() - 2, " (x" + std::to_string(entry.count) + ")");
      }
    }
    out.push_back(entry.text);
  }
  return out;
}
} // namespace

void write_to_output(const char* txt, struct descriptor_data* t) {
  if (txt == nullptr || t == nullptr) {
    return;
  }
  /* output catturato per la paginazione (stat): lo spedisce page_string */
  if (t->page_capture != nullptr) {
    t->page_capture->append(txt);
    return;
  }
  /* righe di movimento dei mob in sospeso (pulse dei mob): partono prima
   * di questo messaggio, cosi' "arriva" precede "ti attacca" */
  if (mob_move_batch_has(t)) {
    /* copia: txt puo' essere il buffer statico di ParseAnsiColors, che il
     * flush riusa per le righe dei mob */
    const std::string keep(txt);
    mob_move_batch_flush(t);
    write_to_output(keep.c_str(), t);
    return;
  }
  if (output_batch_depth > 0) {
    t->batch_lines.emplace_back(txt);
    return;
  }
  write_to_output_now(txt, t);
}

void begin_output_batch() {
  ++output_batch_depth;
}

void end_output_batch() {
  if (output_batch_depth <= 0) {
    mudlog(LOG_SYSERR, "end_output_batch senza begin_output_batch");
    return;
  }
  output_batch_depth -= 1;
  if (output_batch_depth != 0) {
    return;
  }
  for (descriptor_data* d = descriptor_list; d != nullptr; d = d->next) {
    if (d->batch_lines.empty()) {
      continue;
    }
    std::vector<std::string> chunks;
    chunks.swap(d->batch_lines);
    for (const std::string& line : coalesce_batch(split_batch_lines(chunks))) {
      write_to_output_now(line.c_str(), d);
    }
  }
}
#endif

/**
 * Returns a - b as timeval
 */
struct timeval timediff(struct timeval *a, struct timeval *b) {
  struct timeval rslt;

  rslt.tv_usec = a->tv_usec;
  rslt.tv_sec = a->tv_sec;
  if (rslt.tv_usec > b->tv_usec) {
    rslt.tv_usec -= b->tv_usec;
  } else {
    rslt.tv_usec = rslt.tv_usec + 1000000 - b->tv_usec;
    if (rslt.tv_sec > 0) {
      --rslt.tv_sec;
    } else {
      rslt.tv_usec = 0;
      rslt.tv_sec = 0;
    }
  }
  if (rslt.tv_sec >= b->tv_sec) {
    rslt.tv_sec -= b->tv_sec;
  } else {
    rslt.tv_usec = 0;
    rslt.tv_sec = 0;
  }
  return rslt;
}

#if not BLOCK_WRITE
/* Empty the queues before closing connection */
void flush_queues(struct descriptor_data *d) {
  char dummy[MAX_STRING_LENGTH];

  while (get_from_q(&d->output, dummy))
    ;

  while (get_from_q(&d->input, dummy))
    ;
}
#else
void flush_queues(struct descriptor_data *d) {
  char buf2[MAX_STRING_LENGTH];

  if (d->large_outbuf) {

    d->large_outbuf->next = bufpool;

    bufpool = d->large_outbuf;
  }

  while (get_from_q(&d->input, buf2))
    ;
}
#endif

/* ******************************************************************
 *  socket handling                                                 *
 ****************************************************************** */

int init_socket(int port) {
  int s;
  int bReuse = 1;
  char hostname[MAX_HOSTNAME + 1];
  struct sockaddr_in sa;
  struct hostent *hp;

#if !defined(CYGWIN)
  bzero(&sa, sizeof(struct sockaddr_in));
  gethostname(hostname, MAX_HOSTNAME);

  hp = gethostbyname(hostname);
  if (hp == NULL) {
    mudlog(LOG_ERROR, "%s:%s", "gethostbyname", strerror(errno));
    exit(1);
  }
#endif

  sa.sin_family = AF_INET; /* hp->h_addrtype; */
  sa.sin_addr.s_addr = htonl(INADDR_ANY);
  sa.sin_port = htons(port);
  s = socket(AF_INET, SOCK_STREAM, 0);
  if (s < 0) {
    mudlog(LOG_ERROR, "%s:%s", "Init-socket", strerror(errno));
    exit(1);
  }
  if (setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &bReuse, sizeof(bReuse)) < 0) {
    mudlog(LOG_ERROR, "%s:%s", "setsockopt REUSEADDR", strerror(errno));
    exit(1);
  }

#if NETBSD
  if (bind(s, (struct sockaddr *)&sa, sizeof(sa)) < 0)
#else
  if (bind(s, &sa, sizeof(sa), 0) < 0)
#endif
  {
    mudlog(LOG_ERROR, "%s:%s", "bind", strerror(errno));
    close(s);
    exit(1);
  }

  listen(s, 5);
  return (s);
}

int new_connection(int s) {
  struct sockaddr_in isa;
#ifdef sun
  struct sockaddr peer;
  char buf[100];
#endif
#ifdef CYGWIN
  int i;
#else
  unsigned int i;
#endif
  int t;

  i = sizeof(isa);
#if 0
	getsockname(s, &isa, &i);
#endif

  nonblock(s);

  if ((t = accept(s, (struct sockaddr *)&isa, &i)) < 0) {
    mudlog(LOG_ERROR, "%s:%s", "Accept", strerror(errno));
    return (-1);
  }
  nonblock(t);

#ifdef sun

  i = sizeof(peer);
  if (!getpeername(t, &peer, &i)) {
    *(peer.sa_data + 49) = '\0';
    mudlog(LOG_CONNECT, "New connection from addr [HOSTREV:%s].", peer.sa_data);
  }

#endif

  return (t);
}

static int count_descriptor_list(void) {
  int n = 0;
  for (struct descriptor_data *d = descriptor_list; d; d = d->next) {
    ++n;
  }
  return n;
}

static void close_login_only_descriptors(void) {
  for (struct descriptor_data *d = descriptor_list; d;) {
    struct descriptor_data *next = d->next;
    if (!d->character) {
      close_socket(d);
    }
    d = next;
  }
}

int new_descriptor(int s) {

  int desc;
#ifdef CYGWIN
  unsigned int i;
  int size;
#else
  unsigned int size, i;
#endif
  struct hostent *from;
  struct sockaddr_in sock;
  char buf[200];

  if ((desc = new_connection(s)) < 0) {
    return (-1);
  }

  /* Limite connessioni: conta le sessioni MUD, non il numero del file
   * descriptor. */
  int connections = count_descriptor_list();
  if (connections >= MAX_CONNECTS - 1) {
    close_login_only_descriptors();
    connections = count_descriptor_list();
  }
  if (connections >= MAX_CONNECTS) {
    sprintf(buf,
            "Mi dispiace... Il gioco e' pieno (# connessioni %d). "
            "Riprova piu' tardi.\n\r",
            connections);
    write_to_descriptor(desc, buf);
    close(desc);
    return (0);
  }

  if (desc > maxdesc) {
    maxdesc = desc;
  }

  struct descriptor_data *newd = new descriptor_data();
  // CREATE(newd, struct descriptor_data, 1);

  if (!newd) {
    sprintf(buf, "Mi dispiace... Non posso lasciarti entrare adesso. "
                 "Riprova piu' tardi.\n\r");
    write_to_descriptor(desc, buf);
    close(desc);
    close_login_only_descriptors();
    return (0);
  }

  /* find info */
  size = sizeof(sock);

  if (getpeername(desc, (struct sockaddr *)&sock, &size) < 0) {
    mudlog(LOG_ERROR, "%s:%s", "getpeername", strerror(errno));
    *newd->host = '\0';
  } else if (IS_SET(SystemFlags, SYS_SKIPDNS) ||
             !(from = gethostbyaddr((char *)&sock.sin_addr,
                                    sizeof(sock.sin_addr), AF_INET))) {
    i = sock.sin_addr.s_addr;
    sprintf(newd->host, "%d.%d.%d.%d", (i & 0xFF000000) >> 24,
            (i & 0x00FF0000) >> 16, (i & 0x0000FF00) >> 8, (i & 0x000000FF));
  } else {
    strncpy(newd->host, from->h_name, 49);
    *(newd->host + 49) = '\0';
  }

  /* Limite burst/scanner: max N sessioni fuori gioco dallo stesso host.
   * I PG in CON_PLYNG non contano. */
  if(*newd->host &&
	 count_nonplaying_same_host(newd->host) >= MAX_NONPLAYING_PER_HOST) {
	mudlog(LOG_CONNECT,
		   "Login limit: too many non-playing from [HOST:%s] (max %d)",
		   newd->host, MAX_NONPLAYING_PER_HOST);
	write_to_descriptor(
		desc, "Troppe connessioni da questo indirizzo. Riprova piu' tardi.\n\r");
	close(desc);
	delete newd;
	return 0;
  }

  /* end newer code */

  /* init desc data */
  newd->descriptor = desc;
  SET_STATE(newd, CON_NME);
  newd->wait = -1;
  /* idle_since aggiornato da SET_STATE (CON_PLYNG -> CON_NME). */
  newd->prompt_mode = 0;
  *newd->buf = '\0';
  newd->str = nullptr;
  newd->showstr_head = nullptr;
  newd->showstr_point = nullptr;
  *newd->last_input = '\0';
  mudlog(LOG_CONNECT, "New connection from addr [HOST:%s]: %d: %d (wait: %d)",
         newd->host, desc, maxdesc, newd->wait);
#if not BLOCK_WRITE
  newd->output.head = NULL;
#else
  newd->output = newd->small_outbuf;
  *(newd->output) = '\0';
  newd->bufspace = SMALL_BUFSIZE - 1;
  newd->large_outbuf = NULL;
#endif
  newd->input.head = NULL;
  newd->next = descriptor_list;
  newd->character = NULL;
  newd->original = NULL;
  newd->snoop.snooping = NULL;
  newd->snoop.snoop_by = NULL;

  /* prepend to list */

  descriptor_list = newd;

  /* Chiede al client chi e' (TTYPE/MTTS): serve a scegliere il display */
  telnet_start_negotiation(newd);

  SEND_TO_Q(login, newd);
  SEND_TO_Q(ParseAnsiColors(
                TRUE, "$c0007"
                      "$c0011Inserisci l'$c0012email del tuo account su "
                      "http://www.nebbiearcane.it$c0011 o il $c0004nome$c0011 "
                      "di un personaggio.\r\n"
                      "Se non hai o non ricordi il codice di accesso (diverso "
                      "dalla password del sito) vai su "
                      "\r\nhttp://www.nebbiearcane.it/mudcode\r\n e crealo.\r\n"
                      "$c0007Email o nome del personaggio su Nebbie Arcane? "),
            newd);

  return (0);
}

#if not BLOCK_WRITE
int process_output(struct descriptor_data *t) {
  char i[MAX_STRING_LENGTH + MAX_STRING_LENGTH];

  if (!t->prompt_mode && !t->connected &&
      telnet_client_type(t, nullptr) != 0)
    if (write_to_descriptor(t->descriptor, "\n\r") < 0) {
      return (-1);
    }

  /* Cycle thru output queue */
  while (get_from_q(&t->output, i)) {
    if ((t->snoop.snoop_by) && (t->snoop.snoop_by->desc)) {
      SEND_TO_Q("% ", t->snoop.snoop_by->desc);
      SEND_TO_Q(i, t->snoop.snoop_by->desc);
    }
    if (write_to_descriptor(t->descriptor, i)) {
      return (-1);
    }
  }

  if (!t->connected && !(t->character && !IS_NPC(t->character) &&
                         IS_SET(t->character->specials.act, PLR_COMPACT)))
    if (write_to_descriptor(t->descriptor, "\n\r") < 0) {
      return (-1);
    }

  return (1);
}
#else

/* SEARCH HERE */
int process_output(struct descriptor_data* t) {
  /* display 1: cambio stanza -> pulizia dello scroll PRIMA di tutto
   * l'output accodato, cosi' i messaggi dello stesso pulse ("Fuggi!")
   * restano visibili sopra la nuova stanza */
  const std::string screen_prefix = vt_take_output_prefix(t);
  /* in gioco, senza prompt in corso: si va a capo prima del testo
   * (i client MUD come Mudlet vanno gia' a capo sul Telnet GA del prompt) */
  std::string text;
  if (!t->prompt_mode && !t->connected && screen_prefix.empty() &&
      telnet_client_type(t, nullptr) != 0) {
    text = "\n\r";
  }
  text += t->output;

  const bool compact = t->connected || (t->character && !IS_NPC(t->character) &&
                                        IS_SET(t->character->specials.act, PLR_COMPACT));
  const std::string line_end = compact ? "" : "\n\r";

  /* overflow: dopo il buffer grande va lo spill, poi il fine riga */
  std::string tail;
  if (t->bufptr < 0) {
    tail.swap(t->overflow_spill);
  }
  tail += line_end;

  if (write_to_descriptor(t->descriptor, (screen_prefix + text + tail).c_str()) < 0) {
    return -1;
  }

  if (t->snoop.snoop_by) {
    SEND_TO_Q(("% " + text + line_end).c_str(), t->snoop.snoop_by->desc);
  }

  /* if we were using a large buffer, put the large buffer on the buffer
     pool and switch back to the small one */
  if (t->large_outbuf) {
    t->large_outbuf->next = bufpool;
    bufpool = t->large_outbuf;
    t->large_outbuf = nullptr;
    t->output = t->small_outbuf;
  }

  /* reset total bufspace back to that of a small buffer */
  t->bufspace = SMALL_BUFSIZE - 1;
  t->bufptr = 0;
  *(t->output) = '\0';

  return 1;
}

#endif

#if 1 /* reset to use this code, lets see if it helps */
int write_to_descriptor(int desc, const char *txt) {
  int sofar, thisround, total;

  total = strlen(txt);
  sofar = 0;

  do {
    thisround = write(desc, txt + sofar, total - sofar);
    if (thisround < 0) {
      if (errno == EWOULDBLOCK) {
        break;
      }
      mudlog(LOG_ERROR, "%s:%s", "Write to socket", strerror(errno));
      /*
       * lets see if this stops it from crashing close_socket_fd(desc);
       * arioch
       */
      return (-1);
    }
    sofar += thisround;
  } while (sofar < total);

  return (0);
}
#else
/* merc code */
#define UMIN(a, b) ((a) < (b) ? (a) : (b))
int write_to_descriptor(int desc, char *txt) {
  int iStart;
  int nWrite;
  int nBlock, length;
  char buf[256];

  length = strlen(txt);

  for (iStart = 0; iStart < length; iStart += nWrite) {
    nBlock = UMIN(length - iStart, 4096);
    if ((nWrite = write(desc, txt + iStart, nBlock)) < 0) {
      if (errno == EWOULDBLOCK) {
        break;
      }
      mudlog(LOG_ERROR,
             "<#=%d> had a error (%d) in write to descriptor "
             "(Broken Pipe?)",
             desc, errno);
      mudlog(LOG_ERROR, "%s:%s", "Write_to_descriptor", strerror(errno));
      /* close_socket_fd(desc); */
      return (-1);
    }
  }

  return (0);
}

#endif

/* SEARCH HERE */
int process_input(struct descriptor_data *t) {
  int sofar, thisround, begin, squelch, i, k, flag;
  char tmp[MAX_INPUT_LENGTH + 2], buffer[MAX_INPUT_LENGTH + 60];
  static char raw[MAX_STRING_LENGTH]; /* byte grezzi dal socket, con IAC */

  sofar = 0;
  flag = 0;
  begin = strlen(t->buf);

  /* Read in some stuff */
  do {
    if ((thisround = read(t->descriptor, raw,
                          MAX_STRING_LENGTH - (begin + sofar) - 1)) > 0) {
      /* Toglie i comandi telnet (risposte TTYPE, DO ECHO, ...) e i NUL:
       * in t->buf restano solo i dati utente. Le sequenze spezzate fra due
       * read() restano nello stato del parser sul descrittore. */
      sofar += static_cast<int>(telnet_filter_input(
          t, raw, static_cast<std::size_t>(thisround), t->buf + begin + sofar));
    } else {
      if (thisround < 0) {
        if (errno != EWOULDBLOCK) {
          mudlog(LOG_ERROR, "%s:%s", "Read1 - ERROR", strerror(errno));
          return (-1);
        } else {
          break;
        }
      } else {
        mudlog(LOG_CONNECT, "EOF encountered on socket read.");
        return (-1);
      }
    }
    /* sofar == 0: letti solo comandi telnet, si continua a leggere */
  } while (sofar == 0 || !ISNEWL(*(t->buf + begin + sofar - 1)));

  *(t->buf + begin + sofar) = 0;

  /* if no newline is contained in input, return without proc'ing */
  for (i = begin; !ISNEWL(*(t->buf + i)); i++)
    if (!*(t->buf + i)) {
      return (0);
    }

  /* input contains 1 or more newlines; process the stuff */
  for (i = 0, k = 0; *(t->buf + i);) {
    if (!ISNEWL(*(t->buf + i)) && !(flag = (k >= (MAX_INPUT_LENGTH - 2)))) {
      if (*(t->buf + i) == '\b') { /* backspace */
        if (k) {                   /* more than one char ? */
          if (*(tmp + --k) == '$') {
            k--;
          }
          i++;
        } else {
          i++; /* no or just one char.. Skip backsp */
        }
      } else if (isascii(*(t->buf + i)) && isprint(*(t->buf + i))) {
        /*
         * trans char, double for '$' (printf)
         */
        if ((*(tmp + k) = *(t->buf + i)) == '$') {
          *(tmp + ++k) = '$';
        }
        k++;
        i++;
      } else {
        i++;
      }
    } else {
      *(tmp + k) = 0;
      if (*tmp == '!') {
        strcpy(tmp, t->last_input);
      } else {
        strcpy(t->last_input, tmp);
      }

      write_to_q(tmp, &t->input);

      if ((t->snoop.snoop_by) && (t->snoop.snoop_by->desc)) {
        SEND_TO_Q("% ", t->snoop.snoop_by->desc);
        SEND_TO_Q(tmp, t->snoop.snoop_by->desc);
        SEND_TO_Q("\n\r", t->snoop.snoop_by->desc);
      }

      if (flag) {
        sprintf(buffer, "Line too long. Truncated to:\n\r%s\n\r", tmp);
        if (write_to_descriptor(t->descriptor, buffer) < 0) {
          return (-1);
        }

        /* skip the rest of the line */
        for (; !ISNEWL(*(t->buf + i)); i++)
          ;
      }

      /* find end of entry */
      for (; ISNEWL(*(t->buf + i)); i++)
        ;

      /* squelch the entry from the buffer */
      for (squelch = 0;; squelch++)
        if ((*(t->buf + squelch) = *(t->buf + i + squelch)) == '\0') {
          break;
        }
      k = 0;
      i = 0;
    }
  }
  return (1);
}

void close_sockets(int s) {
  mudlog(LOG_CHECK, "Closing all sockets.");
  flush_all_pending_inventory_saves();
  flush_all_pending_body_saves();
  save_linkdead_players(); /* close_socket salva solo chi ha un descriptor */

  while (descriptor_list) {
    close_socket(descriptor_list);
  }
  close(s);
}

void close_socket(struct descriptor_data *d) {
  if (!d) {
    return;
  }

  close(d->descriptor);

  flush_queues(d);

  /* Editor multi-riga aperti (body news, description rinomina): libera i
   * buffer e stacca d->str prima che d venga cancellato. */
  server_text_on_descriptor_close(d);
  edit_broker_on_descriptor_close(d);
  EditorAbortText(d);
  mob_move_batch_drop(d); /* righe di movimento mob in sospeso per d */

  if (d->descriptor == maxdesc) {
    --maxdesc;
  }

  /* Forget snooping */
  if (d->snoop.snooping) {
    d->snoop.snooping->desc->snoop.snoop_by = 0;
  }

  if (d->snoop.snoop_by) {
    send_to_char("La tua vittima non e' piu' fra noi.\n\r", d->snoop.snoop_by);
    d->snoop.snoop_by->desc->snoop.snooping = 0;
  }

  if (d->character) {
    /* oedit non riprende al reconnect: lo snapshot "prima dell'edit" va via */
    oedit_snapshot_clear(d->character);
    if (d->connected == CON_EDITING || d->connected == CON_OBJ_EDITING ||
        d->connected == CON_MOB_EDITING) {
      SET_STATE(d, CON_PLYNG);
      GET_POS(d->character) = POSITION_STANDING;
    }
    if (d->connected == CON_PLYNG) {
      /* LD: persist 200+overflow, pezzi restano in RAM (riconnessione). */
      InventoryOverflowHold ov_hold;
      const bool ov_ok =
          inventory_overflow_begin_persist(d->character, ov_hold);
      do_save(d->character, "", 0);
      if (ov_ok) {
        inventory_overflow_finish_persist(ov_hold, true);
      }
      act("$n ha perso il senso della realta'.", TRUE, d->character, 0, 0,
          TO_ROOM);
      mudlog(LOG_CONNECT, "Closing link to: %s.", GET_NAME(d->character));
      if (IS_NPC(d->character)) {
        /* poly, or switched god */
        if (d->character->desc) {
          if (IS_POLY(d->character) &&
              GET_POS(d->character) == POSITION_FIGHTING) {
            stop_fighting(d->character);
          }
          do_return(d->character, "", 1);
          mudlog(LOG_CONNECT, "%s e' linkdead", GET_NAME(d->character));
        }
      }
      d->character->desc = 0;
      mudlog(LOG_CONNECT, "%s descriptor set to 0", GET_NAME(d->character));

      if (!IS_AFFECTED(d->character, AFF_CHARM)) {
        if (d->character->master) {
          stop_follower(d->character);
        }
      }
      d->character->invis_level = IMMORTALE;

    } else {
      free_char(d->character);
    }
  } else {
    mudlog(LOG_CONNECT, "Losing descriptor without char.");
  }

  if (next_to_process == d) { /* to avoid crashing the process loop */
    next_to_process = next_to_process->next;
  }

  if (d == descriptor_list) { /* this is the head of the list */
    descriptor_list = descriptor_list->next;
  } else { /* This is somewhere inside the list */
    struct descriptor_data *tmp;
    /* Locate the previous element */
    for (tmp = descriptor_list; (tmp) && (tmp->next) != d; tmp = tmp->next)
      ;

    if (tmp) {
      tmp->next = d->next;
    } else {
      /* not sure where this gets fried, but it keeps poping up now and
       * then, let me know if you figure it out. msw */
      mudlog(LOG_SYSERR, "Descriptor out of list for:");
      /* Work around: esco senza ripulire d
       * non e' bello... ma tanto ci crasha sopra
       * */
      return;
      /* I know that when a new user cuts link in the login process the
       * first time it will get here, how to stop it I do not know
       * end bug */
    }

  } /* end inside the list */

  if (d) {
    if (d->connected == CON_PLYNG) {

      if (d->showstr_head) {
        free(d->showstr_head);
        d->showstr_head = 0;
      }
    }
    delete (d);
  }
  d = nullptr;
}

#if defined(LINUX)

void nonblock(int s) {
  int nFlags;

  nFlags = fcntl(s, F_GETFL);
  nFlags |= O_NONBLOCK;
  if (fcntl(s, F_SETFL, nFlags) < 0) {
    mudlog(LOG_ERROR, "%s:%s",
           "Fatal error executing nonblock (comm.c,strerror(errno))");
  }
  return;
}

#else

void nonblock(int s) {
  if (fcntl(s, F_SETFL, FNDELAY) == -1) {
    mudlog(LOG_ERROR, "%s:%s", "Noblock", strerror(errno));
    assert(0);
  }
}

#endif

/******************************************************************
 *        Public routines for system-to-player-communication          *
 **************************************************************** */

void send_to_char(const char *messg, struct char_data *ch) {
  if (ch)
    if (ch->desc && messg)
      SEND_TO_Q(ParseAnsiColors(IS_SET(ch->player.user_flags, USE_ANSI), messg),
                ch->desc);
}

namespace {

/* Codici colore Alarmud: $c00NN (stesso schema usato altrove nel mud). */
std::string ansi_color_token(int color) {
  std::string token = "$c00";
  if(color <= 9) {
    token += '0';
  }
  token += std::to_string(color);
  return token;
}

/* Nome come lo vede viewer (allineato a $n/$N in act via PERS). */
const char* seen_name_for(struct char_data* who, struct char_data* viewer) {
  if(!who || !viewer) {
    return "qualcuno";
  }
  return PERS(who, viewer);
}

} // namespace

void send_multiline_quote(struct char_data* viewer, struct char_data* speaker,
                          std::string_view bridge,
                          std::initializer_list<std::string_view> lines,
                          int body_color) {
  if(!viewer || !speaker || lines.size() == 0) {
    return;
  }
  const std::string name = seen_name_for(speaker, viewer);
  const std::string bridge_str(bridge);
  /* Indent allineato al testo: lunghezza visibile del nome (senza $cXXXX)
   * + bridge (apice incluso). ParseAnsiColors(0, ...) strippa i colori. */
  const size_t name_vis = std::strlen(ParseAnsiColors(0, name.c_str()));
  const std::string pad(name_vis + bridge_str.size(), ' ');

  std::string out = ansi_color_token(body_color);
  out += name;
  out += ansi_color_token(7);          /* ti dice / dice + ' di apertura */
  out += bridge_str;
  out += ansi_color_token(body_color); /* testo parlato */

  bool first = true;
  for(const std::string_view line : lines) {
    if(!first) {
      out += "\n\r";
      out += pad;
    }
    out.append(line.data(), line.size());
    first = false;
  }
  out += ansi_color_token(7);          /* ' di chiusura */
  out += "'";
  out += "\n\r";
  send_to_char(out.c_str(), viewer);
}

void say_multiline_to_char(struct char_data* ch, struct char_data* speaker,
                           std::initializer_list<std::string_view> lines) {
  send_multiline_quote(ch, speaker, " ti dice: '", lines, 11);
}

void say_multiline_to_room(struct char_data* speaker,
                           std::initializer_list<std::string_view> lines) {
  if(!speaker) {
    return;
  }
  struct room_data* rp = real_roomp(speaker->in_room);
  if(!rp) {
    return;
  }
  for(struct char_data* to = rp->people; to; to = to->next_in_room) {
    if(to == speaker) {
      continue;
    }
    send_multiline_quote(to, speaker, " dice '", lines, 10);
  }
}

void save_all() {
  struct descriptor_data *i;

  for (i = descriptor_list; i; i = i->next)
    if (i->character) {
      save_char(i->character, AUTO_RENT, 0);
    }
}

void send_to_all(const char *messg) {
  struct descriptor_data *i;

  if (messg)
    for (i = descriptor_list; i; i = i->next)
      if (!i->connected)
        SEND_TO_Q(ParseAnsiColors(
                      IS_SET(i->character->player.user_flags, USE_ANSI), messg),
                  i);
}

/* manda un pessaggio a tutti escluso ch */
void send_to_all_not_ch(struct char_data *ch, const char *messg) {
  struct descriptor_data *i;

  if (messg)
    for (i = descriptor_list; i; i = i->next)
      if (!i->connected) {
        if (i->character != ch)
          SEND_TO_Q(
              ParseAnsiColors(IS_SET(i->character->player.user_flags, USE_ANSI),
                              messg),
              i);
      }
}

void send_to_outdoor(const char *messg) {
  struct descriptor_data *i;

  if (messg)
    for (i = descriptor_list; i; i = i->next)
      if (!i->connected)
        if (OUTSIDE(i->character))
          SEND_TO_Q(
              ParseAnsiColors(IS_SET(i->character->player.user_flags, USE_ANSI),
                              messg),
              i);
}

void send_to_desert(const char *messg) {
  struct descriptor_data *i;
  struct room_data *rp;

  if (messg) {
    for (i = descriptor_list; i; i = i->next) {
      if (!i->connected) {
        if (OUTSIDE(i->character)) {
#if 1
          if ((rp = real_roomp(i->character->in_room)) != NULL) {
            if (IS_SET(zone_table[rp->zone].reset_mode, ZONE_DESERT) ||
                rp->sector_type == SECT_DESERT) {
              SEND_TO_Q(
                  ParseAnsiColors(
                      IS_SET(i->character->player.user_flags, USE_ANSI), messg),
                  i);
            }
          }
#else
          if (IS_SET(RM_FLAGS(i->character->in_room), DESERTIC))
            SEND_TO_Q(
                ParseAnsiColors(
                    IS_SET(i->character->player.user_flags, USE_ANSI), messg),
                i);
#endif
        }
      }
    }
  }
}

void send_to_out_other(const char *messg) {
  struct descriptor_data *i;
  struct room_data *rp;

  if (messg) {
    for (i = descriptor_list; i; i = i->next) {
      if (!i->connected) {
        if (OUTSIDE(i->character)) {
          if ((rp = real_roomp(i->character->in_room)) != NULL) {
            if (!IS_SET(zone_table[rp->zone].reset_mode, ZONE_DESERT) &&
                !IS_SET(zone_table[rp->zone].reset_mode, ZONE_ARCTIC) &&
                rp->sector_type != SECT_DESERT) {
              SEND_TO_Q(
                  ParseAnsiColors(
                      IS_SET(i->character->player.user_flags, USE_ANSI), messg),
                  i);
            }
          }
        }
      }
    }
  }
}

void send_to_arctic(const char *messg) {
  struct descriptor_data *i;
  struct room_data *rp;

  if (messg) {
    for (i = descriptor_list; i; i = i->next) {
      if (!i->connected) {
        if (OUTSIDE(i->character)) {
          if ((rp = real_roomp(i->character->in_room)) != NULL) {
            if (IS_SET(zone_table[rp->zone].reset_mode, ZONE_ARCTIC)) {
              SEND_TO_Q(
                  ParseAnsiColors(
                      IS_SET(i->character->player.user_flags, USE_ANSI), messg),
                  i);
            }
          }
        }
      }
    }
  }
}

void send_to_except(const char *messg, struct char_data *ch) {
  struct descriptor_data *i;

  if (messg)
    for (i = descriptor_list; i; i = i->next)
      if (ch->desc != i && !i->connected)
        SEND_TO_Q(ParseAnsiColors(
                      IS_SET(i->character->player.user_flags, USE_ANSI), messg),
                  i);
}

void send_to_zone(const char *messg, struct char_data *ch) {
  struct descriptor_data *i;

  if (messg)
    for (i = descriptor_list; i; i = i->next)
      if (ch->desc != i && !i->connected)
        if (real_roomp(i->character->in_room)->zone ==
            real_roomp(ch->in_room)->zone)
          SEND_TO_Q(
              ParseAnsiColors(IS_SET(i->character->player.user_flags, USE_ANSI),
                              messg),
              i);
}

/* chi sta usando redit/oedit/medit non riceve i messaggi della stanza:
 * finirebbero in mezzo al menu dell'editor. send_to_char e i TO_CHAR passano. */
static bool room_msg_to(const struct descriptor_data *d) {
  return d != nullptr && !IsEditorState(d->connected);
}

void send_to_room(const char *messg, int room) {
  struct char_data *i;
  char buf[MAX_STRING_LENGTH];

  if (messg)
    for (i = real_roomp(room)->people; i; i = i->next_in_room)
      if (room_msg_to(i->desc))
        SEND_TO_Q(
            ParseAnsiColors(IS_SET(i->player.user_flags, USE_ANSI), messg),
            i->desc);

  if (!IS_SET(real_roomp(room)->room_flags, SILENCE)) {
    for (i = real_roomp(room)->listeners; i; i = i->next_listener) {
      if (room_msg_to(i->desc)) {
        sprintf(buf, "Origli: %s", messg);
        SEND_TO_Q(ParseAnsiColors(IS_SET(i->player.user_flags, USE_ANSI), buf),
                  i->desc);
      }
    }
  }
}

void send_to_room_except(const char *messg, int room, struct char_data *ch) {
  struct char_data *i;

  if (messg)
    for (i = real_roomp(room)->people; i; i = i->next_in_room)
      if (i != ch && room_msg_to(i->desc))
        SEND_TO_Q(
            ParseAnsiColors(IS_SET(i->player.user_flags, USE_ANSI), messg),
            i->desc);
}

void send_to_room_except_two(const char *messg, int room, struct char_data *ch1,
                             struct char_data *ch2) {
  struct char_data *i;

  if (messg)
    for (i = real_roomp(room)->people; i; i = i->next_in_room)
      if (i != ch1 && i != ch2 && room_msg_to(i->desc))
        SEND_TO_Q(
            ParseAnsiColors(IS_SET(i->player.user_flags, USE_ANSI), messg),
            i->desc);
}

/* higher-level communication */

/* ACT */
void actall(const char *s1, const char *s2, const char *s3,
            struct char_data *ch, struct char_data *vc) {
  char buf[1024];
  sprintf(buf, "%s $N", s1);
  act(buf, FALSE, ch, 0, vc, TO_CHAR);
  sprintf(buf, "$n %s", s2);
  act(buf, FALSE, ch, 0, vc, TO_VICT);
  sprintf(buf, "$n %s $N", s3);
  act(buf, FALSE, ch, 0, vc, TO_NOTVICT);
  return;
}

namespace {

/*
 * Se *p punta a $cNNNN o $$cNNNN (escape tipico dei file oggetto / rename),
 * avanza oltre il codice e torna true. Allineato a ParseAnsiColors.
 */
bool act_skip_one_color(char*& p) {
  if(p == nullptr || p[0] != '$') {
    return false;
  }
  char* q = p + 1;
  if(*q == '$') {
    ++q;
  }
  if(*q != 'c' && *q != 'C') {
    return false;
  }
  ++q;
  if(!std::isdigit(static_cast<unsigned char>(q[0])) ||
     !std::isdigit(static_cast<unsigned char>(q[1])) ||
     !std::isdigit(static_cast<unsigned char>(q[2])) ||
     !std::isdigit(static_cast<unsigned char>(q[3]))) {
    return false;
  }
  p = q + 4;
  return true;
}

void act_skip_colors(char*& p) {
  while(act_skip_one_color(p)) {
  }
}

/* Prossimo carattere "visibile" (salta $cNNNN). nullptr a fine stringa. */
char* act_next_visible(char* p) {
  if(p == nullptr) {
    return nullptr;
  }
  act_skip_colors(p);
  return (*p != '\0') ? p : nullptr;
}

/**
 * Se subito prima di name_start c'e' " di " e il nome inizia con articolo
 * determinativo, fonde: di la -> della, di lo -> dello, di il -> del,
 * di l' -> dell', di i -> dei, di gli -> degli, di le -> delle.
 * un/una/uno restano invariati. Ritorna il nuovo fine del nome in buf.
 */
char* fuse_di_leading_article(char* buf, char* name_start, char* name_end) {
  if(buf == nullptr || name_start == nullptr || name_end == nullptr ||
	 name_start < buf + 4 || name_end < name_start) {
	return name_end;
  }
  if(name_start[-1] != ' ' ||
	 std::tolower(static_cast<unsigned char>(name_start[-2])) != 'i' ||
	 std::tolower(static_cast<unsigned char>(name_start[-3])) != 'd' ||
	 name_start[-4] != ' ') {
	return name_end;
  }

  struct ArtMap {
	std::string_view art;
	std::string_view fused; /* sostituisce "di " + art (senza lo spazio prima di di) */
  };
  static constexpr ArtMap kMap[] = {
	  {"gli ", "degli "},
	  {"la ", "della "},
	  {"lo ", "dello "},
	  {"le ", "delle "},
	  {"il ", "del "},
	  {"i ", "dei "},
	  {"l'", "dell'"},
  };

  for(const ArtMap& m : kMap) {
	char* p = name_start;
	bool match = true;
	for(const char want : m.art) {
	  p = act_next_visible(p);
	  if(p == nullptr || p >= name_end ||
		 std::tolower(static_cast<unsigned char>(*p)) !=
			 static_cast<unsigned char>(want)) {
		match = false;
		break;
	  }
	  ++p;
	}
	if(!match) {
	  continue;
	}

	/* Riscrivi da 'd' di "di ": fused + resto del nome dopo l'articolo. */
	char* write = name_start - 3;
	const std::size_t rest_len = static_cast<std::size_t>(name_end - p);
	static char rest_buf[MAX_STRING_LENGTH];
	if(rest_len >= sizeof(rest_buf)) {
	  return name_end;
	}
	std::memcpy(rest_buf, p, rest_len);
	std::memcpy(write, m.fused.data(), m.fused.size());
	write += m.fused.size();
	std::memcpy(write, rest_buf, rest_len);
	write += rest_len;
	*write = '\0';
	return write;
  }
  return name_end;
}

} // namespace

/*
 * Se il testo visibile inizia con un articolo IT/EN, abbassa le lettere
 * dell'articolo in loco (i $cNNNN in mezzo all'articolo vengono saltati).
 * CAP() in act() ripristina la maiuscola a inizio riga.
 * Usabile anche fuori da act() quando si inserisce una short_desc a meta' frase.
 */
const char* act_lower_leading_article(const char* name) {
  if(name == nullptr || *name == '\0') {
    return name != nullptr ? name : "";
  }
  static char buf[MAX_STRING_LENGTH];
  std::snprintf(buf, sizeof(buf), "%s", name);

  /* Ordine: match piu' lunghi prima (una/uno/gli/the/an prima di un/a). */
  static constexpr std::string_view kArticles[] = {
      "uno ", "una ", "gli ", "the ", "an ", "un ", "il ", "lo ", "la ", "le ",
      "un'", "l'", "i ", "a ",
  };

  for(const std::string_view art : kArticles) {
    char* p = buf;
    bool match = true;
    for(const char want : art) {
      p = act_next_visible(p);
      if(p == nullptr ||
         std::tolower(static_cast<unsigned char>(*p)) !=
             static_cast<unsigned char>(want)) {
        match = false;
        break;
      }
      ++p;
    }
    if(!match) {
      continue;
    }

    /* Match: ri-scorri e abbassa solo le lettere dell'articolo. */
    p = buf;
    for(const char want : art) {
      p = act_next_visible(p);
      if(p == nullptr) {
        break;
      }
      if(want != ' ' && want != '\'') {
        *p = static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
      }
      ++p;
    }
    break;
  }
  return buf;
}

void ParseAct(const char *str, struct char_data *ch, struct char_data *to,
              void *vict_obj, struct obj_data *obj, char *buf)

{
  char *strp;
  char *point;
  const char *i;
  char tmp[5];

  for (strp = const_cast<char *>(str), point = buf;;) {
    if (*strp == '$') {
      switch (*(++strp)) {
      case 'n':
        i = act_lower_leading_article(PERS(ch, to));
        break;
      case 'N':
        if (vict_obj != NULL) {
          i = act_lower_leading_article(PERS((struct char_data *)vict_obj, to));
        } else {
          mudlog(LOG_SYSERR, "$N e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'b':
        i = SSLF(ch);
        break;
      case 'B':
        if (vict_obj != NULL) {
          i = SSLF((struct char_data *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$B e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'd':
        i = LEGLI(ch);
        break;
      case 'D':
        if (vict_obj != NULL) {
          i = LEGLI((struct char_data *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$D e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'l':
        i = LUILEI(ch);
        break;
      case 'L':
        if (vict_obj != NULL) {
          i = LUILEI((struct char_data *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$L e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'm':
        i = HMHR(ch);
        break;
      case 'M':
        if (vict_obj != NULL) {
          i = HMHR((struct char_data *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$M e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 's':
        i = HSHR(ch);
        break;
      case 'S':
        if (vict_obj != NULL) {
          i = HSHR((struct char_data *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$S e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'u':
        i = UNUNA(ch);
        break;
      case 'U':
        if (vict_obj != NULL) {
          i = UNUNA((struct char_data *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$U e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'e':
        i = HSSH(ch);
        break;
      case 'E':
        if (vict_obj != NULL) {
          i = HSSH((struct char_data *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$E e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'o':
        if (obj != NULL) {
          i = OBJN(obj, to);
        } else {
          mudlog(LOG_SYSERR, "$o e obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'O':
        if (vict_obj != NULL) {
          i = OBJN((struct obj_data *)vict_obj, to);
        } else {
          mudlog(LOG_SYSERR, "$O e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'p':
        if (obj != NULL) {
          i = act_lower_leading_article(OBJS(obj, to));
        } else {
          mudlog(LOG_SYSERR, "$p e obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'P':
        if (vict_obj != NULL) {
          i = act_lower_leading_article(OBJS((struct obj_data *)vict_obj, to));
        } else {
          mudlog(LOG_SYSERR, "$P e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'a':
        if (obj != NULL) {
          i = SANA(obj);
        } else {
          mudlog(LOG_SYSERR, "$a e obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'A':
        if (vict_obj != NULL) {
          i = SANA((struct obj_data *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$A e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'T':
        if (vict_obj != NULL) {
          i = (char *)vict_obj;
        } else {
          mudlog(LOG_SYSERR, "$T e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case 'F':
        if (vict_obj != NULL) {
          i = fname((char *)vict_obj);
        } else {
          mudlog(LOG_SYSERR, "$F e vict_obj == NULL in act(comm.c)");
          i = "";
        }
        break;
      case '$':
        i = "$";
        break;
      default:
        tmp[0] = '$';
        tmp[1] = *strp;
        tmp[2] = '\0';
        i = tmp;
        break;
      }

      if (point && i) {
        char* name_start = point;
        while ((*point = *(i++)) != 0) {
          ++point;
        }
        /* "di la signora" -> "della signora" (solo $n/$N/$p/$P). */
        if(*strp == 'n' || *strp == 'N' || *strp == 'p' || *strp == 'P') {
          point = fuse_di_leading_article(buf, name_start, point);
        }

        ++strp;
      }
    } else if (!(*(point++) = *(strp++))) {
      break;
    }
  }
  *(--point) = '\n';
  *(++point) = '\r';
  *(++point) = '\0';
}
/* Come act(), ma la riga va a un solo destinatario 'to', con gli stessi
 * controlli che act() fa per TO_CHAR/TO_VICT/TO_NOTVICT (descrittore, editor,
 * visibilita', sonno). Serve a chi sceglie persona per persona chi riceve la
 * riga (visualizzazione compatta del combattimento). */
void act_to_one(const char *str, int hide_invisible, struct char_data *ch,
                struct obj_data *obj, void *vict_obj, struct char_data *to,
                const char *prefix) {
  char buf[MAX_STRING_LENGTH];

  if (ch == NULL || to == NULL || !str || !*str) {
    return;
  }
  if (ch->in_room <= -1 || ch->in_room > 99999) {
    return;
  }
  if (!to->desc || (to != ch && !room_msg_to(to->desc))) {
    return;
  }
  if ((hide_invisible && !CAN_SEE(to, ch)) || GET_POS(to) <= POSITION_SLEEPING) {
    return;
  }
  ParseAct(str, ch, to, vict_obj, obj, buf);
  if (buf[1] == '$')
    buf[7] = UPPER(buf[7]);
  else if (buf[0] == '$')
    buf[6] = UPPER(buf[6]);
  else
    CAP(buf);
  if (prefix != nullptr && *prefix) {
    /* prefisso dopo CAP(): la riga resta con la maiuscola dopo "(6x) " */
    std::string line(prefix);
    line += buf;
    send_to_char(line.c_str(), to);
  } else {
    send_to_char(buf, to);
  }
  send_to_char("$c0007", to);
}

void act(const char *str, int hide_invisible, struct char_data *ch,
         struct obj_data *obj, void *vict_obj, int type) {
  struct char_data *to, *z;
  char buf[MAX_STRING_LENGTH];

  if (ch == NULL) {
    mudlog(LOG_SYSERR, "ch == NULL in act (comm.c). str == %s", str);
    return;
  }

  if (!str) {
    return;
  }
  if (!*str) {
    return;
  }

  if (ch->in_room <= -1 || ch->in_room > 99999) {
    return; /* can't do it. in room -1 */
  }

  if (type == TO_VICT) {
    to = static_cast<struct char_data *>(vict_obj);
  } else if (type == TO_CHAR) {
    to = ch;
  } else {
    to = real_roomp(ch->in_room)->people;
  }

  for (; to; to = to->next_in_room) {
    if (to->desc && (type == TO_CHAR || room_msg_to(to->desc)) &&
        (!hide_invisible || CAN_SEE(to, ch)) &&
        GET_POS(to) > POSITION_SLEEPING &&
        ((type == TO_CHAR && to == ch) ||
         (type == TO_VICT && to == (struct char_data *)vict_obj) ||
         (type == TO_ROOM && to != ch) ||
         (type == TO_NOTVICT && to != (struct char_data *)vict_obj &&
          to != ch))) {

      ParseAct(str, ch, to, vict_obj, obj, buf);
      if (buf[1] == '$')
        buf[7] = UPPER(buf[7]);
      else if (buf[0] == '$')
        buf[6] = UPPER(buf[6]);
      else
        CAP(buf);
      send_to_char(buf, to);
      send_to_char("$c0007", to);
    }

    if ((type == TO_VICT) || (type == TO_CHAR)) {
      return;
    }
  }

  if (type == TO_ROOM) {
    if (!IS_SET(real_roomp(ch->in_room)->room_flags, SILENCE)) {
      for (z = real_roomp(ch->in_room)->listeners; z; z = z->next_listener) {
        if (z->desc) {
          ParseAct(str, ch, z, vict_obj, obj, buf);
          send_to_char("Origli: ", z);
          send_to_char(buf, z);
        }
      }
    }
  }
}

void raw_force_all(const char *to_force)

{
  struct descriptor_data *i;
  char buf[400];

  for (i = descriptor_list; i; i = i->next) {
    if (i->connected == CON_PLYNG) {
      sprintf(buf, "Qualcuno ha eseguito per te il comando '%s'.\n\r",
              to_force);
      send_to_char(buf, i->character);
      command_interpreter(i->character, to_force);
    }
  }
}

int _affected_by_s(struct char_data *ch, int skill) {
  struct affected_type *hjp;
  int fs = 0, fa = 0;

  switch (skill) {
  case SPELL_FIRESHIELD:
    if (IS_AFFECTED(ch, AFF_FIRESHIELD)) {
      fa = 1;
    }
    break;
  case SPELL_SANCTUARY:
    if (IS_AFFECTED(ch, AFF_SANCTUARY)) {
      fa = 1;
    }
    break;
  case SPELL_INVISIBLE:
    if (IS_AFFECTED(ch, AFF_INVISIBLE)) {
      fa = 1;
    }
    break;
  case SPELL_TRUE_SIGHT:
    if (IS_AFFECTED(ch, AFF_TRUE_SIGHT)) {
      fa = 1;
    }
    break;
  case SPELL_PROT_ENERGY_DRAIN:
    if (IS_SET(ch->immune, IMM_DRAIN) || IS_SET(ch->M_immune, IMM_DRAIN)) {
      fa = 1;
    }
    break;
  case SPELL_GLOBE_DARKNESS:
    if (IS_AFFECTED(ch, AFF_GLOBE_DARKNESS)) {
      fa = 1;
    }
    break;
  case SKILL_DANGER_SENSE:
    if (IS_AFFECTED2(ch, AFF2_DANGER_SENSE)) {
      fa = 1;
    }
    break;
  }
  if (ch->affected)
    for (hjp = ch->affected; hjp; hjp = hjp->next)
      if (hjp->type == skill) {
        fs = (hjp->duration + 1); /* in case it's 0 */
      }

  if (!fa && !fs) {
    return -1;
  } else if (fa && !fs) {
    return 999;
  } else {
    return fs - 1;
  }
}

void construct_prompt(char *outbuf, struct char_data *ch) {
  struct room_data *rm;
  struct char_data *tmp = 0;
  char tbuf[255];
  const char *pr_scan;
  const char *mask;
  long l, exp, texp;
  int i, s_flag = 0;
  int IsSupporting = 0;
  struct char_data *victim = NULL;

  if (ch == NULL) {
    mudlog(LOG_SYSERR, "ch == NULL in construct_prompt");
    return;
  }
  if (outbuf == NULL) {
    mudlog(LOG_SYSERR, "output == NULL in construct_prompt");
    return;
  }

  *outbuf = 0;

  if (ch->desc && ch->desc->original) {
    mask = ch->desc->original->specials.prompt;
  } else {
    mask = ch->specials.prompt;
  }

  if (mask == NULL) {
    /* use default prompts */
    if (IS_DIO(ch)) {
      mask = "%N R%R [%iI/%iN/%iS]>> ";
    } else {
      mask = "%N H%h M%m V%v X%x %S %c/%C>> ";
    }
  }
  if (!ch->specials.fighting && ch->specials.supporting &&
      (victim = get_char_room_vis(ch, ch->specials.supporting)) &&
      victim->specials.fighting) {
    /* Per il comando support. */
    IsSupporting = 1;
    ch->specials.fighting = victim->specials.fighting;
  }

  for (pr_scan = mask; *pr_scan; pr_scan++) {
    if (*pr_scan == '%') {
      if (*(++pr_scan) == '%') {
        tbuf[0] = '%';
        tbuf[1] = 0;
      } else {
        switch (*pr_scan) {
        /* stats for character */
        case 'N':
        case 'n':
          sprintf(tbuf, "%s", ch->player.name);
          break;
        case 'H':
          sprintf(tbuf, "%d", GET_MAX_HIT(ch));
          break;
        case 'h':
          sprintf(tbuf, "%d", GET_HIT(ch));
          break;
        case 'M':
          sprintf(tbuf, "%d", GET_MAX_MANA(ch));
          break;
        case 'm':
          sprintf(tbuf, "%d", GET_MANA(ch));
          break;
        case 'V':
          sprintf(tbuf, "%d", GET_MAX_MOVE(ch));
          break;
        case 'v':
          sprintf(tbuf, "%d", GET_MOVE(ch));
          break;
        case 'G':
          std::snprintf(tbuf, sizeof(tbuf), "%s", format_thousands(GET_BANK(ch)).c_str());
          break;
        case 'g':
          std::snprintf(tbuf, sizeof(tbuf), "%s", format_thousands(GET_GOLD(ch)).c_str());
          break;
        case 'X': /* xp stuff */
          std::snprintf(tbuf, sizeof(tbuf), "%s", format_thousands(GET_EXP(ch)).c_str());
          break;
        case 'x': /* xp left to level (any level, btw..) */
          if IS_SET (ch->specials.act, ACT_POLYSELF)
          /* per i polymorfati devo usare i massimi razziali del
           * personaggio originale
           * */
          {
            tmp = ch->desc->original;
          }
          if (!tmp) {
            tmp = ch;
          }
#define DUMMYVALUE 999999999
          for (l = 1, i = 0, texp = exp = DUMMYVALUE; i <= PSI_LEVEL_IND;
               i++, l <<= 1) {
            if (HasClass(ch, l)) {
              if (GET_LEVEL(ch, i) < RacialMax[GET_RACE(tmp)][i])
                texp = (titles[i][GET_LEVEL(ch, i) + 1].exp) - GET_EXP(ch);
              if (texp < exp) {
                exp = texp;
              }
            }
          }
          if (exp == DUMMYVALUE) {
            exp = (PRINCEEXP - GET_EXP(ch));
          }
          std::snprintf(tbuf, sizeof(tbuf), "%s", format_thousands(exp).c_str());
          break;
        case 'C': /* mob condition */
          if (ch->specials.fighting) {
            i = (100 * GET_HIT(ch->specials.fighting)) /
                GET_MAX_HIT(ch->specials.fighting);
            if (i >= 100) {
              strcpy(tbuf, "$c0010eccellente$c0007");
            } else if (i >= 80) {
              if (GET_SEX(ch->specials.fighting) == SEX_FEMALE)
                strcpy(tbuf, "$c0002graffiata$c0007");
              else
                strcpy(tbuf, "$c0002graffiato$c0007");
            } else if (i >= 60) {
              if (GET_SEX(ch->specials.fighting) == SEX_FEMALE)
                strcpy(tbuf, "$c0011tagliata$c0007");
              else
                strcpy(tbuf, "$c0011tagliato$c0007");
            } else if (i >= 40) {
              if (GET_SEX(ch->specials.fighting) == SEX_FEMALE)
                strcpy(tbuf, "$c0013ferita$c0007");
              else
                strcpy(tbuf, "$c0013ferito$c0007");
            } else if (i >= 20) {
              strcpy(tbuf, "$c0009sanguinante$c0007");
            } else if (i >= 0) {
              if (GET_SEX(ch->specials.fighting) == SEX_FEMALE)
                strcpy(tbuf, "$c0001squarciata$c0007");
              else
                strcpy(tbuf, "$c0001squarciato$c0007");
            } else {
              strcpy(tbuf, "$c0008morente$c0007");
            }
          } else {
            strcpy(tbuf, "*");
          }
          break;
        case 'c': /* tank condition */
          if (ch->specials.fighting &&
              ch->specials.fighting->specials.fighting) {
            i = (100 * GET_HIT(ch->specials.fighting->specials.fighting)) /
                GET_MAX_HIT(ch->specials.fighting->specials.fighting);
            if (i >= 100) {
              strcpy(tbuf, "eccellente");
            } else if (i >= 80) {
              if (GET_SEX(ch->specials.fighting->specials.fighting) ==
                  SEX_FEMALE)
                strcpy(tbuf, "$c0002graffiata$c0007");
              else
                strcpy(tbuf, "$c0002graffiato$c0007");
            } else if (i >= 60) {
              if (GET_SEX(ch->specials.fighting->specials.fighting) ==
                  SEX_FEMALE)
                strcpy(tbuf, "$c0011tagliata$c0007");
              else
                strcpy(tbuf, "$c0011tagliato$c0007");
            } else if (i >= 40) {
              if (GET_SEX(ch->specials.fighting->specials.fighting) ==
                  SEX_FEMALE)
                strcpy(tbuf, "$c0013ferita$c0007");
              else
                strcpy(tbuf, "$c0013ferito$c0007");
            } else if (i >= 20) {
              strcpy(tbuf, "$c0009sanguinante$c0007");
            } else if (i >= 0) {
              if (GET_SEX(ch->specials.fighting->specials.fighting) ==
                  SEX_FEMALE)
                strcpy(tbuf, "$c0001squarciata$c0007");
              else
                strcpy(tbuf, "$c0001squarciato$c0007");
            } else {
              strcpy(tbuf, "$c0008morente$c0007");
            }
          } else {
            strcpy(tbuf, "*");
          }
          break;
          break;
        case 'T': /* mob name */
          if (ch->specials.fighting) {
            one_argument(GET_NAME(ch->specials.fighting), tbuf);
          } else {
            strcpy(tbuf, "*");
          }
          break;
        case 't': /* tank name */
          if (ch->specials.fighting &&
              ch->specials.fighting->specials.fighting) {
            strcpy(tbuf, GET_NAME(ch->specials.fighting->specials.fighting));
          } else {
            strcpy(tbuf, "*");
          }
          break;
        case 's':
          s_flag = 1;
          /* FALLTHRU */
        case 'S': /* affected spells */
          *tbuf = 0;

          // Parentesi affette da darkness
          if ((i = _affected_by_s(ch, SPELL_GLOBE_DARKNESS)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0008[$c0007" : "$c5008[$c0007");
          } else {
            strcat(tbuf, "[");
          }

          if ((i = _affected_by_s(ch, SPELL_POLY_SELF)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0013P$c0007" : "$c0005p$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          if ((i = _affected_by_s(ch, SPELL_CHANGE_FORM)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0010P$c0007" : "$c0002p$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          if ((i = _affected_by_s(ch, SPELL_TREE)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0011P$c0007" : "$c0003p$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          if ((i = _affected_by_s(ch, SPELL_FIRESHIELD)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0009F$c0007" : "$c0001f$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          if ((i = _affected_by_s(ch, SPELL_SANCTUARY)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0015S$c0007" : "s");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          if ((i = _affected_by_s(ch, SPELL_INVISIBLE)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0011I$c0007" : "$c0003i$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          if ((i = _affected_by_s(ch, SPELL_TRUE_SIGHT)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0014T$c0007" : "$c0006t$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          if ((i = _affected_by_s(ch, SPELL_MIRROR_IMAGES)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0013M$c0007" : "$c0005m$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          {
            /* Necrotico: colore in base alla resistenza effettiva
             * (<50 grigio, 50-99 verde scuro, 100 verde acceso maiuscola). */
            const int drain_r = GetEffectiveResistance(ch, IMM_DRAIN);
            if (_affected_by_s(ch, SPELL_PROT_ENERGY_DRAIN) != -1 || drain_r > 0) {
              if (drain_r >= 100) {
                strcat(tbuf, "$c0010D$c0007");
              } else if (drain_r >= 50) {
                strcat(tbuf, "$c0002d$c0007");
              } else {
                strcat(tbuf, "$c0008d$c0007");
              }
            } else if (s_flag) {
              strcat(tbuf, "-");
            }
          }
          if ((i = _affected_by_s(ch, SPELL_ANTI_MAGIC_SHELL)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0012A$c0007" : "$c0004a$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }
          if ((i = _affected_by_s(ch, STATUS_QUEST)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0010Q$c0007" : "$c0002q$c0007");
          } else if (s_flag) {
            strcat(tbuf, "-");
          }

          // Parentesi affette da darkness
          if ((i = _affected_by_s(ch, SPELL_GLOBE_DARKNESS)) != -1) {
            strcat(tbuf, (i > 1) ? "$c0008]$c0007" : "$c5008]$c0007");
          } else {
            strcat(tbuf, "]");
          }

          break;

        case 'R': /* room number for immortals */
          if (IS_DIO(ch)) {
            rm = real_roomp(ch->in_room);
            if (!rm) {
              char_to_room(ch, 0);
              rm = real_roomp(ch->in_room);
            }
            sprintf(tbuf, "%ld", rm->number);
          } else {
            *tbuf = 0;
          }
          break;
        case 'i': /* immortal stuff going */
          pr_scan++;
          if (!IS_DIO(ch)) {
            *tbuf = 0;
            break;
          }
          switch (*pr_scan) {
          case 'I': /* invisible status */
            sprintf(tbuf, "%d", ch->invis_level);
            break;
          case 'S': /* stealth mode */
            strcpy(tbuf, IS_SET(ch->specials.act, PLR_STEALTH) ? "On" : "Off");
            break;
          case 'N': /* snoop name */
            if (ch->desc->snoop.snooping) {
              strcpy(tbuf, ch->desc->snoop.snooping->player.name);
            } else {
              *tbuf = 0;
            }
            break;
          default:
            *tbuf = 0;
            break;
          }
          break;
        default:
          *tbuf = 0;
          break;
        }
      }
    } else { /* end of if ch=='%'  */
      tbuf[0] = *pr_scan;
      tbuf[1] = 0;
    }
    strcat(outbuf, tbuf);
  } /* fine del for */
  if (IsSupporting) {
    /* se questo flag e' attivo ch->specials.fighting e' stato impostato
     * in questa routine. Lo riannullo */
    ch->specials.fighting = NULL;
  }
}
void UpdateScreen(struct char_data *ch, int update) {
  (void)update; /* la statusbar confronta le righe da sola */
  if (ch == nullptr || ch->desc == nullptr || ch->size <= 0) {
    return;
  }
  vt_status_update(ch->desc);
}

/*
 * Disegna lo schermo VT100: regione di scroll, separatore e barra in fondo,
 * e in display 2 il pannello della stanza in alto (vedi vt_screen.hpp).
 * Usata da display 1/2, resize, resize NAWS e uscita dagli editor.
 */
void InitScreen(struct char_data *ch) {
  if (ch == nullptr || ch->desc == nullptr) {
    return;
  }
  /* dimensioni dalla finestra del client (NAWS), se le ha mandate */
  telnet_sync_screen_size(ch);
  ch->desc->screen.initialized = true;
  std::string out = VT_HOMECLR;
  out += vt_csi_margins(vt_scroll_top(ch), vt_scroll_bottom(ch));
  out += vt_csi_pos(vt_separator_row(ch), 1);
  out += vt_separator(ch);

  ch->last.mana = GET_MANA(ch);
  ch->last.mmana = GET_MAX_MANA(ch);
  ch->last.hit = GET_HIT(ch);
  ch->last.mhit = GET_MAX_HIT(ch);
  ch->last.move = GET_MOVE(ch);
  ch->last.mmove = GET_MAX_MOVE(ch);
  ch->last.exp = GET_EXP(ch);
  ch->last.gold = GET_GOLD(ch);

  /* statusbar: schermo pulito, si ridisegnano tutte le righe */
  ch->desc->screen.status_drawn.clear();
  out += vt_status_sequence(ch);

  if (vt_pane_active(ch)) {
    vt_pane_refresh(ch);
    out += vt_pane_sequence(ch);
  }
  /* cursore all'inizio della regione che scorre */
  out += vt_csi_pos(vt_scroll_top(ch), 1);
  /* niente send_to_char: il pannello e' gia' passato da ParseAnsiColors */
  write_to_output(out.c_str(), ch->desc);
}

int update_max_usage(void) {
  static int max_usage = 0;
  int sockets_playing = 0;
  struct descriptor_data *d;

  for (d = descriptor_list; d; d = d->next)
    if (!d->connected) {
      sockets_playing++;
    }

  if (sockets_playing > max_usage) {
    max_usage = sockets_playing;
    const std::string msg =
        "Nuovo massimo di giocatori dal reboot: " + std::to_string(max_usage);
    if (PORT == RELEASE_PORT) {
      slackNotify(msg.c_str(),
                  max_usage >= 10 ? ":champagne:" : ":information_desk_person:");
    }
    mudlog(LOG_PLAYERS, "%s", msg.c_str());
  }

  return max_usage;
}
} // namespace Alarmud
