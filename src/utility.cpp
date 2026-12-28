/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
//  Original intial comments
/* AlarMUD */
/* $Id: utility.c,v 1.2 2002/03/11 11:33:34 Thunder Exp $
 * */
/***************************  System  include ************************************/
#include <malloc.h>
#include <cstring>
#include <cctype>
#include <charconv>
#include <optional>
#include <string_view>
#include <system_error>
#include <ctime>
#include <sys/file.h>
#include <cstdlib>
#include <unistd.h>
#include <cstdarg>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <random>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
/***************************  General include ************************************/
#include "config.hpp"
#include "typedefs.hpp"
#include "flags.hpp"
#include "autoenums.hpp"
#include "structs.hpp"
#include "logging.hpp"
#include "constants.hpp"
#include "utils.hpp"
/***************************  Local    include ************************************/
#include "utility.hpp"
#include "edit_pool.hpp"
#include "dispel_balance.hpp"
#include "act.info.hpp"
#include "act.move.hpp"
#include "act.off.hpp"
#include "act.other.hpp"
#include "aree.hpp"
#include "comm.hpp"
#include "db.hpp"
#include "fight.hpp"
#include "handler.hpp"
#include "interpreter.hpp"
#include "magic2.hpp"
#include "phase_boss.hpp"
#include "spec_mount_olymp.hpp"
#include "mobact.hpp"
#include "modify.hpp"
#include "opinion.hpp"
#include "reception.hpp"
#include "skills.hpp"
#include "sound.hpp"
#include "spell_parser.hpp"
#include "spells.hpp"
#include "trap.hpp"
#include "weather.hpp"
#include "procarea.hpp"
#include "zone_slots.hpp"
#include "mud_color.hpp"

namespace Alarmud {

const char* zonename_by_room(int room) {

    struct zone_data* zd;
    int zone;

    const char* zonename[]= {
        "Scratch zone for static game",     /*   0 Scratch zone for static game */
        "il Limbo",                         /*   1 Limbo */
        "le Strade Carovaniere",            /*   2 Strade Carovaniere (ex Strade di Myst) */
        "la Scuola",                        /*   3 Scuola */
        "l'Isola dell'Oblio",               /*   4 Doom Island */
        "il Trono di Thanatos",             /*   5 Il trono di Thanatos */
        "l'Area di Cueball",                /*   6 Cueball's Area */
        "il Luogo dell'Agguato",            /*   7 The ambush */
        "ai Piedi dell'Albero Colossale",   /*   8 The colossal tree */
        "free",                             /*   9 Free 600 */
        "i Rifugi Oscuri",                  /*  10 I Rifugi Oscuri [Maenon] */
        "Asgaard",                          /*  11 Asgaard */
        "la Contea",                        /*  12 Contea by Rakir */
        "la Loggia Bianca",                 /*  13 La Loggia Bianca */
        "polymorph & change form",          /*  14 Polymorph & Change Form */
        "la Scacchiera",                    /*  15 Scacchiera [Jethro] */
        "la Torre della Magia",             /*  16 The High Tower of Sorcerery */
        "il Monastero dei Monaci",          /*  17 The monastry */
        "il Circo",                         /*  18 Circo */
        "la Giungla del Culto",             /*  19 Jungle's of Chult (by Celestian) */
        "la Piramide del Serpente",         /*  20 Jungle Top Pyramid (by Celestian) */
        "le sale dei Preti Tatuati",        /*  21 Lower Pyramid (by Celestian) */
        "free",                             /*  22 Free 2100 */
        "il Piano Astrale",                 /*  23 Astral Zone (by Celestian) */
        "le terre di Emerald",              /*  24 Le Terre di Emeral */
        "la Capitale delle Nebbie",         /*  25 Myst */
        "free",                             /*  26 Free 3100 */
        "il Fiume di Midgaard",             /*  27 River of Midgaard Empty */
        "il Palazzo dei Principi",          /*  28 Palazzo dei Principi */
        "il Territorio di Ator",            /*  29 Ator's Area */
        "un Incrocio ad Oriente",           /*  30 Eastern road crossing (small) */
        "la Dimora ed Arena di Felix",      /*  31 Felix's Arena and Houses */
        "le Miniere di Moria",              /*  32 Moria level 1-2 */
        "le Miniere di Moria",              /*  33 Moria level 3-4 */
        "la Capitale dei Nani",             /*  34 BofGorRak */
        "Kamash Darrul",                    /*  35 Kamash Darrul */
        "la Piana della Battaglia",         /*  36 La piana della Battaglia */
        "la Rocca di Quainor",              /*  37 Rocca di Quainor */
        "il Borgo di Imrryr",               /*  38 Borgo di Imrryr */
        "la Foresta di Gwyldan",            /*  39 Foresta di Gwyldan */
        "il Grande Deserto dell'Est",       /*  40 The Great Eastern Desert */
        "la Citta' dei Drow",               /*  41 drow city */
        "il Monolito",                      /*  42 Alien Fiend Quarters */
        "Vecchia Thalos",                   /*  43 Old Thalos */
        "la Grande Piramide",               /*  44 La grande piramide */
        "una Pista Battuta",                /*  45 pista battuta */
        "il Villaggio Pigmeo",              /*  46 acquitrino (aree/acq: villaggio pigmeo) */
        "le Rovine Tolteche",               /*  47 Villaggio dei pigmei (aree/ama-3: Labirinto Tolteco) */
        "il Deserto Dipinto",               /*  48 Il deserto dipinto */
        "le Colline di Brea",               /*  49 Le Colline di Brea */
        "la Palude di Bloslum",             /*  50 Palude di Bloslum */
        "Lorien",                           /*  51 Lorien */
        "il Regno dei Sogni",               /*  52 Hypnos */
        "l'Oscura Boscaglia",               /*  53 L'Oscura Boscaglia */
        "il Regno degli Elfi",              /*  54 Rhyana (by Alun) */
        "la Fortezza Sotterranea di Kar",   /*  55 La Fortezza Sotterranea di KarrHurgon */
        "Prydain",                          /*  56 Prydain */
        "l'Avamposto dei Dannati",          /*  57 L'Avamposto dei Dannati */
        "Artica",                           /*  58 Arctica */
        "il Regno dei Morti",               /*  59 Realm of the Dead (one room) */
        "le Fogne",                         /*  60 Fogne */
        "la Profondita' delle Fogne",       /*  61 Fogne 2, la vendetta */
        "il Labirinto nelle Fogne",         /*  62 Labirinto nelle fogne */
        "i Tunnels",                        /*  63 I tunnels */
        "la Scogliera",                     /*  64 la scogliera */
        "il Regno dei Norreni",             /*  65 Nastrond */
        "Utgard",                           /*  66 Utgard */
        "dove tutto ha Inizio",             /*  67 Accademia */
        "la Tenuta dei Redferne",           /*  68 Redferne's Residence */
        "la Banca",                         /*  69 Banca */
        "l'Ingresso di Bosco Cet",          /*  70 Bosco Cet parte 1 [Croneh] */
        "Bosco Cet",                        /*  71 Bosco Cet parte 2 [Croneh] */
        "il Cuore di Bosco Cet",            /*  72 Bosco Cet parte 3 [Croneh] */
        "il Canyon del Drago di Pietra",    /*  73 Il canyon del drago di pietra. */
        "l'Oscura Birreria",                /*  74 L'Oscura birreria */
        "la Torre Fantasma",                /*  75 La Torre Fantasma */
        "la Citta' Perduta di Nilmys",      /*  76 La citta' perduta di Nilmys */
        "la Quest di Nilmys",               /*  77 Nilmys Quest [Tethys] */
        "La fossa di Nilmys",               /*  78 Nilmys Quest End[NON spostare] */
        "la Casa dei Giganti delle Colline",/*  79 Hill Giant Smial */
        "il Crepaccio di Ghiaccio",         /*  80 Frost giant Rift */
        "il Regno del Gelo",                /*  81 Frost giant rift level 2 */
        "la Foresta dei Ragni",             /*  82 La Foresta dei Ragni [Crowen] */
        "QuestFisse",                       /*  83 QuestFisse */
        "la Citta' di Brea",                /*  84 Citta'_di_Brea [Tethys] */
        "free",                             /*  85 free 9900 */
        "il Labirinto del Tempio",          /*  86 Il labirinto del tempio */
        "il Maniero di Lord Python",        /*  87 Castle Python */
        "zona case",                        /*  88 Zona Case */
        "Nuova Thalos",                     /*  89 New Thalos */
        "l'Antica Grecia",                  /*  90 Graecia */
        "le Fatiche di Ercole",             /*  91 Labors of Hercules */
        "la Foresta Aguzza",                /*  92 Spooky forest */
        "l'Ade",                            /*  93 Ade */
        "il Monte Olimpo",                  /*  94 Monte Olimpo */
        "le Avventure Elleniche",           /*  95 Graecian Quest */
        "il Monte Olimpo",                  /*  96 Monte Olimpo */
        "la Foresta di Rhowyn",             /*  97 Forest of Rhowyn */
        "free",                             /*  98 Free 14000 */
        "le Terre Meridionali",             /*  99 Southern Lands */
        "gli Avamposti",                    /* 100 Avamposti */
        "le Terre dei Troll",               /* 101 Terre dei Troll */
        "free",                             /* 102 free 15600 */
        "il Palazzo degli Skexie",          /* 103 Skexie palace */
        "le Montagne Orientali",            /* 104 Eastern Mountains */
        "il Villaggio degli Tzigani",       /* 105 villaggio tzigano */
        "una Cava Subacquea",               /* 106 Undercaves 1 */
        "Draconia",                         /* 107 Draconia */
        "free",                             /* 108 Free 16400-16599 */
        "la Torre dell'Hoeur",              /* 109 The hoeur */
        "Il Sentiero nella Valle",          /* 110 Valley Trail 2 (small, empty) */
        "Asgard2",                          /* 111 Asgard2 */
        "la Citta' dei Licantropi",         /* 112 Licantropia */
        "la Montagna Piuma Bianca",         /* 113 White Plume Mountain */
        "free",                             /* 114 Free 17100 */
        "le Caverne della Fenice",          /* 115 Le caverne della fenice */
        "Imrryr",                           /* 116 Imrryr */
        "free",                             /* 117 Free 17400-17999 */
        "Mordilnia",                        /* 118 Mordilnia */
        "Highlander",                       /* 119 Highlander */
        "il Castello di Warlock",           /* 120 Invisible Kingdom [Lorelai] */
        "il Fiume di Nebbia",               /* 121 FogRiver by Rakir */
        "la Scala di Seta",                 /* 122 Scala di Seta */
        "free",                             /* 123 Free_18700 */
        "free",                             /* 124 Free_18800 */
        "free",                             /* 125 Free_18900 */
        "la Sala della Tortura Aliena",     /* 126 Alien's Torture Keep */
        "il Castello dei Mistamere",        /* 127 Castle Mistamere */
        "free",                             /* 128 Free 19350 */
        "free",                             /* 129 free_19400 */
        "miner",                            /* 130 Miner     [Lorelai] */
        "la Zona Vulcanica",                /* 131 Zona Vulcanica [Crowen] */
        "Xarah",                            /* 132 Xarah [Crowen] */
        "Guaracanos",                       /* 133 Guaracanos - Grotte dei Giganti [Acidus] */
        "la Foresta dei Delrean",           /* 134 Guaracanos - foresta delrean [Acidus] */
        "il Regno dei Ragni",               /* 135 Arachnos */
        "free",                             /* 136 Free 20100 */
        "la Strada di Ershteep",            /* 137 La strada di Ershteep e la citta' di Orshingal. */
        "una Strada Antica",                /* 138 Tor Ancient Road */
        "le Cave dei Trogloditi",           /* 139 Troglodyte Caves */
        "l'Avamposto abbandonato di Rhyodin",/* 140 Abandoned Rhyodin Outpost */
        "free",                             /* 141 Free 21300-21799 */
        "Sauria",                           /* 142 Sauria */
        "free",                             /* 143 Free 21900 */
        "la Foresta Elfica",                /* 144 The Elven Forest */
        "free",                             /* 145 Free 22700 */
        "l'Accademia di Magia",             /* 146 L'Accademia di magia */
        "free",                             /* 147 Free 24100-24699 */
        "le Catacombe di Myst",             /* 148 Le Catacombe di Myst [Crowen] */
        "l'Abisso",                         /* 149 The Abyss */
        "il Territorio di Sinistrad",       /* 150 Sinistrad's Area */
        "free",                             /* 151 Free 25600 */
        "Darkenwood",                       /* 152 Tyr's Zone */
        "free",                             /* 153 Free_27299 */
        "la Grotta del Solitario",          /* 154 La Grotta del Solitario */
        "la Rupe Rossa",                    /* 155 La Rupe Rossa */
        "la Terra di Sotto",                /* 156 La Terra di Sotto [Jethro] */
        "Droll Gleinas",                    /* 157 Droll Gleinas */
        "il Maniero dei Draghi",            /* 158 Il Maniero dei Draghi [Knorr] */
        "l' Arena del Drago",               /* 159 L' Arena del Drago [Knorr] */
        "free",                             /* 160 Free 27800-29999 */
        "Ravenloft",                        /* 161 Ravenloft (by Celestian) */
        "free",                             /* 162 Free 31800 */
        "Atlantide",                        /* 163 Atlantide */
        "le Torri dell'Apocalisse",         /* 164 Apocalisse */
        "free",                             /* 165 Zona libera 32200 - 32499 */
        "il Municipio della Capitale",      /* 166 Il Municipio */
        "free",                             /* 167 Free 32600-32799 */
        "la Foresta Incantata",             /* 168 foresta incantata */
        "il Tempio degli Eroi",             /* 169 Tempio degli Eroi */
        "i Castelli dei Principi",          /* 170 Castelli dei Principi */
        "free",                             /* 171 free_35000 */
        "Il Regno di Sauron",               /* 172 Staff */
        "Mordor",                           /* 173 Mordor */
        "last_area",                        /* 174 last_area */
    };

    for(zone = 0; zone <= top_of_zone_table; zone++) {
        zd = zone_table + zone;
        if(room >= zd->bottom && room <= zd->top && zonename[zone] != nullptr) {
            return(zonename[zone]);
        }
    }
    return "un posto che non esiste [Errore]";
}

/* REQUIEM 2026: zone bersaglio delle quest fisse, curate dalle aree reali e
 * ordinate per difficolta' (minlvl = mediana del livello dei mob della zona).
 * rescue_ok: zona scelta esplicitamente come adatta al salvataggio (lista curata,
 * non piu' per mediana). Caccia e ricerca usano tutte le zone, il salvataggio solo
 * quelle con rescue_ok. Escluse: zone
 * senza mob, aree sicure/citta'/gilda/case e instance/evento. */
struct quest_zone_type {
    int   da_vnum;
    int   a_vnum;
    short minlvl;
    bool  rescue_ok;
};

static const struct quest_zone_type quest_zones[] = {
    {  7000,  7099,  1, false },  /* Fogne (max 5) */
    {  3900,  4099,  1, false },  /* Moria 1-2 (max 8) */
    { 21100, 21199,  1, false },  /* Tor Ancient Road (max 60) */
    {    50,   190,  1, true  },  /* Le strade di Myst */
    {  4100,  4199,  2, false },  /* Moria 3-4 (max 60) */
    {  9200,  9399,  3, false },  /* Hill Giant Smial (max 30) */
    { 21200, 21268,  4, false },  /* Troglodyte (max 22) */
    {  5100,  5189,  4, false },  /* drow city (max 25) */
    { 22600, 22699,  4, false },  /* Elven Forest (max 55) */
    {  1700,  1799,  4, false },  /* Monastero (max 61) */
    {  7200,  7399,  6, false },  /* Labirinto fogne (max 14) */
    {  5800,  5899,  6, false },  /* Colline Brea (max 20) */
    {  1100,  1199,  6, true  },  /* Contea (max 21) */
    {  4900,  4999,  6, false },  /* Foresta Gwyldan (max 25) */
    { 11000, 11099,  6, false },  /* Castle Python (max 25) */
    {  5000,  5099,  6, false },  /* Great Eastern Desert (max 50) */
    {  1400,  1499,  6, true  },  /* Scacchiera (max 51) */
    {  5300,  5399,  8, false },  /* Grande Piramide (max 33) */
    { 15800, 15999,  8, false },  /* Skexie palace (max 50) */
    {  6222,  6499,  8, true  },  /* Rhyana (max 52) */
    {  1800,  1899,  9, true  },  /* Circo (max 19) */
    { 17000, 17099, 10, false },  /* White Plume Mtn (max 30) */
    {  1900,  1943, 10, false },  /* Jungle Chult (max 40) */
    { 16000, 16099, 10, false },  /* Eastern Mountains (max 50) */
    { 16100, 16199, 10, true  },  /* Tzigano (max 50) */
    { 18000, 18299, 10, true  },  /* Mordilnia (max 51) */
    { 13300, 13699, 10, true  },  /* New Thalos (max 55) */
    {  7400,  7499, 12, false },  /* Tunnels (max 14) */
    { 16900, 16999, 12, true  },  /* Licantropia (max 25) */
    {  6800,  6899, 12, false },  /* Arctica (max 28) */
    { 20000, 20099, 14, false },  /* Arachnos (max 50) */
    { 18600, 18699, 15, false },  /* Scala di Seta (max 25) */
    {  7500,  7599, 15, false },  /* Scogliera (max 40) */
    { 13700, 13713, 15, true  },  /* Graecia (max 50) */
    { 15500, 15599, 15, false },  /* Terre Troll (max 50) */
    {  9600,  9699, 15, false },  /* Foresta Ragni (max 51) */
    {  6600,  6699, 15, false },  /* Prydain (max 60) */
    {  5700,  5799, 16, false },  /* Deserto dipinto (max 51) */
    {  1944,  1999, 18, false },  /* Jungle Pyramid Top (max 42) */
    {  8100,  8199, 18, true  },  /* Bosco Cet 1 (max 50) */
    { 13900, 13999, 20, false },  /* Forest Rhowyn (max 20) */
    {  6700,  6799, 20, false },  /* Avamposto Dannati (max 28) */
    { 27350, 27399, 20, false },  /* Rupe Rossa (max 30) */
    { 27400, 27499, 20, false },  /* Terra di Sotto (max 35) */
    { 13728, 13754, 20, false },  /* Spooky Forest (max 40) */
    {  6000,  6099, 20, false },  /* Lorien (max 51) */
    {  9800,  9899, 20, false },  /* Citta Brea (max 51) */
    {  5200,  5299, 20, false },  /* Old Thalos (max 54) */
    { 37100, 37399, 21, false },  /* Mordor (max 60) */
    { 13714, 13727, 22, false },  /* Labors Hercules (max 40) */
    { 17300, 17399, 22, true  },  /* Imrryr (max 51) */
    {  5900,  5999, 22, true  },  /* Palude Bloslum (max 52) */
    {  4200,  4499, 22, true  },  /* BofGorRak (max 60) */
    { 32800, 32899, 23, true  },  /* Foresta Incantata (max 50) */
    { 24700, 24799, 24, false },  /* Catacombe Myst (max 37) */
    {   900,   998, 24, false },  /* Rifugi Oscuri (max 52) */
    {  5400,  5499, 25, false },  /* pista battuta (max 35) */
    {  4700,  4799, 25, true  },  /* Rocca Quainor (max 50) */
    {  8400,  8499, 25, false },  /* Canyon drago pietra (max 55) */
    { 21000, 21099, 25, false },  /* Ershteep (max 55) */
    {  3300,  3399, 26, false },  /* Palazzo Principi (max 52) */
    { 13755, 13779, 27, false },  /* Ade (max 42) */
    {  4600,  4699, 27, false },  /* Piana Battaglia (max 51) */
    {  2800,  2899, 28, false },  /* Emerald (max 51) */
    { 21800, 21899, 28, false },  /* Sauria (max 51) */
    {  6200,  6221, 29, false },  /* Oscura Boscaglia (max 38) */
    {  7600,  7699, 30, false },  /* Nastrond (max 39) */
    { 18500, 18599, 30, false },  /* FogRiver (max 55) */
    {  3400,  3499, 30, false },  /* Ator (max 60) */
    { 19800, 19899, 34, false },  /* Guaracanos Grotte (max 45) */
    { 27500, 27599, 34, true  },  /* Droll Gleinas (max 50) */
    {  7700,  7799, 35, false },  /* Utgard (max 35) */
    {  5500,  5599, 35, false },  /* acquitrino (max 40) */
    {  6100,  6199, 35, false },  /* Hypnos (max 51) */
    { 24800, 25099, 35, false },  /* Abyss (max 59) */
    { 24000, 24099, 36, true  },  /* Accademia di magia (max 61) */
    {  5600,  5699, 39, false },  /* Villaggio pigmei (max 51) */
    { 16600, 16699, 45, false },  /* Hoeur (max 60) */
};

/* Stanza casuale in una zona bersaglio adatta al livello. rescue_only limita al
 * pool basse-medie (salvataggio); la caccia usa tutte le zone. -1 se nulla. */
int RandomRoomByLevel(int level, bool rescue_only) {
    const int NZ = static_cast<int>(sizeof(quest_zones) / sizeof(quest_zones[0]));

    /* zone eleggibili: entro il livello e, per il salvataggio, basse-medie */
    int eligible[128];
    int ne = 0;
    for(int i = 0; i < NZ && ne < 128; i++) {
        if(rescue_only && !quest_zones[i].rescue_ok) {
            continue;
        }
        if(quest_zones[i].minlvl <= level) {
            eligible[ne++] = i;
        }
    }
    /* fallback: nessuna entro livello -> la piu' facile del pool richiesto
     * (la tabella e' ordinata per minlvl crescente) */
    if(ne == 0) {
        for(int i = 0; i < NZ; i++) {
            if(rescue_only && !quest_zones[i].rescue_ok) {
                continue;
            }
            eligible[ne++] = i;
            break;
        }
    }
    if(ne == 0) {
        return -1;
    }

    /* alcune zone eleggibili, dentro ognuna alcune stanze valide (anti-hang) */
    for(int zt = 0; zt < 40; zt++) {
        const struct quest_zone_type& z = quest_zones[eligible[number(0, ne - 1)]];
        for(int rt = 0; rt < 40; rt++) {
            const int r = number(z.da_vnum, z.a_vnum);
            struct room_data* rp = real_roomp(r);
            if(rp && !IS_SET(rp->room_flags, NO_MOB|DEATH|PRIVATE|PEACEFUL)
               && rp->sector_type != SECT_UNDERWATER) {
                return r;
            }
        }
    }
    return -1;
}

/* ---- Atlante delle nebbie: direzioni da Il Crocevia (room 3087) all'ingresso
 * di ogni zona. Chiave = indice zona runtime (aree.index), come QuestDescZone.
 * Rigenerabile con tools/gen_atlas_routes.py; le rotte curate stanno negli
 * OVERRIDES dello script. Rotta vuota o zona assente -> nessuna mappa (il
 * chiamante ripiega sul nome area). "...da qui non si riesce piu' a leggere"
 * marca un cammino che incrocia un'uscita secret. ---- */
struct quest_route_type {
    int         zone;
    const char* route;
};

static const struct quest_route_type quest_routes[] = {
    {   2, "1e o 1w" },  /* Strade Carovaniere (ingresso lato est o ovest) */
    {  10, "21w s w s w n 2w s 3w s" },  /* Rifugi Oscuri (max 52) */
    {  12, "4w 1n 1w 1s" },  /* Contea (max 21) */
    {  15, "5n 3w 1u" },  /* Scacchiera (max 51) */
    {  17, "9w 2n 2w n 2e n" },  /* Monastero (max 61) */
    {  18, "5n 1w 3n" },  /* Circo (max 19) */
    {  19, "9w 2n 2w n e n" },  /* Jungle Chult (max 40) */
    {  20, "9w 2n 2w n e n 3e n w n" },  /* Jungle Pyramid Top (max 42) */
    {  24, "4w n w 2n 5e" },  /* Emerald (max 51) */
    {  28, "12w 2s 2w s 2e s 3e 3s 6e 2n w s" },  /* Palazzo Principi (max 52) */
    {  29, "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 5s" },  /* Ator (max 60) */
    {  32, "8e 3n" },  /* Moria 1-2 (max 8) */
    {  33, "8e 8n 2w n 3w d" },  /* Moria 3-4 (max 60) */
    {  34, "11e n 2e 3n e 4n 4w n e n w n" },  /* BofGorRak (max 60) */
    {  36, "11e s" },  /* Piana Battaglia (max 51) */
    {  37, "16w 3s 4w s e" },  /* Rocca Quainor (max 50) */
    {  39, "5s w" },  /* Foresta Gwyldan (max 25) */
    {  40, "11e n 2e 3n e n 5e s 2e s 2e s 8e 2s 5w 4s e" },  /* Great Eastern Desert (max 50) */
    {  41, "11e n 2e 3n e n 5e s 2e s 2e s 8e 2s 5w 4s 3e n d n 2d" },  /* drow city (max 25) */
    {  43, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 6s w s 2w 3s w" },  /* Old Thalos (max 54) */
    {  44, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 5s w u" },  /* Grande Piramide (max 33) */
    {  45, "7s e 14s w 10s 4w 2s w 6s 2e s w 5s 2e s 2w 4s e 2s" },  /* pista battuta (max 35) */
    {  46, "7s e 14s w 10s 4w 2s w 6s 2e s w 5s 2e s 2w 4s e 5s e 2n e 3s 2w 2s 3e s" },  /* acquitrino (max 40) */
    {  47, "7s e 14s w 10s 4w 2s w 6s 2e s w 5s 2e s 2w 4s e 5s e 2n e 3s e 2n e n 4e n e 5s d" },  /* Villaggio pigmei (max 51) */
    {  48, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 3s 2e s" },  /* Deserto dipinto (max 51) */
    {  49, "4w n w" },  /* Colline Brea (max 20) */
    {  50, "7s e 14s w 10s 4w 2s w 6s 2e s w 2s w" },  /* Palude Bloslum (max 52) */
    {  51, "9w" },  /* Lorien (max 51) */
    {  52, "21w s w s w n 2w s w" },  /* Hypnos (max 51) */
    {  53, "12w 2s 2w s e" },  /* Oscura Boscaglia (max 38) */
    {  54, "4w 5n 2w 1n" },  /* Rhyana (max 52) */
    {  56, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 12e 4n" },  /* Prydain (max 60) */
    {  57, "7s e 14s w n" },  /* Avamposto Dannati (max 28) */
    {  58, "4w 11n" },  /* Arctica (max 28) */
    {  60, "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 3s 3e d" },  /* Fogne (max 5) */
    {  62, "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 3s 3e d w d n d" },  /* Labirinto fogne (max 14) */
    {  63, "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 3s 3e d w d 2w d" },  /* Tunnels (max 14) */
    {  64, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 12e 3n e s" },  /* Scogliera (max 40) */
    {  65, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 12e 3n e s ...la mappa si interrompe" },  /* Nastrond (max 39) */
    {  66, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 12e 3n e s ...la mappa si interrompe" },  /* Utgard (max 35) */
    {  70, "4w 1n 1w 4n" },  /* Bosco Cet 1 (max 50) */
    {  73, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 3s 3e n 2e n ...la mappa si interrompe" },  /* Canyon drago pietra (max 55) */
    {  79, "8e 10n 2e 3n" },  /* Hill Giant Smial (max 30) */
    {  82, "7s e s w" },  /* Foresta Ragni (max 51) */
    {  84, "4w n w 11n w" },  /* Citta Brea (max 51) */
    {  87, "8e s 2e 2s" },  /* Castle Python (max 25) */
    {  89, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 3e" },  /* New Thalos (max 55) */
    {  90, "21w 1s 1w 1s 1w 1n 2w 1s 6w" },  /* Graecia (max 50) */
    {  91, "21w s w s w n 2w s 6w 5n 2w" },  /* Labors Hercules (max 40) */
    {  92, "21w s w s w n 2w s 6w 3n e" },  /* Spooky Forest (max 40) */
    {  93, "21w s w s w n 2w s 6w 3n 2e n" },  /* Ade (max 42) */
    {  97, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 4e u 3n 2e d 5n" },  /* Forest Rhowyn (max 20) */
    { 101, "4w 18n w n d" },  /* Terre Troll (max 50) */
    { 103, "7s e 14s w 7s 8w 8n 2w 3d" },  /* Skexie palace (max 50) */
    { 104, "9e" },  /* Eastern Mountains (max 50) */
    { 105, "11e 1n 2e 3n 1e 1n 5e 1s 3e" },  /* Tzigano (max 50) */
    { 109, "21w s w s w n 2w s 6w 3n 3w s 3w s 3w s" },  /* Hoeur (max 60) */
    { 112, "7s 1e 14s 1w 10s 1w 4s 1e 6s 1e 9s" },  /* Licantropia (max 25) */
    { 113, "21w s w s w n 2w s 6w 3n 3e 2n e n e 2n e" },  /* White Plume Mtn (max 30) */
    { 116, "7s 1e 14s 1w 10s 4w 2s 1w 6s 2e 1s 1w 2s 1e" },  /* Imrryr (max 51) */
    { 118, "7s 1e 9s" },  /* Mordilnia (max 51) */
    { 121, "21w s w s w n 2w s 6w 3n 2e s" },  /* FogRiver (max 55) */
    { 122, "5n 3w 1u ...la mappa si interrompe" },  /* Scala di Seta (max 25) */
    { 133, "21w s w s w n 2w s 6w s" },  /* Guaracanos Grotte (max 45) */
    { 135, "7s e s 5w s w s e s" },  /* Arachnos (max 50) */
    { 137, "7s e 14s w 10s 4w 2s 4w n" },  /* Ershteep (max 55) */
    { 138, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 3s e s" },  /* Tor Ancient Road (max 60) */
    { 139, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e s 4e u 3s 3e 2s 2e 7s" },  /* Troglodyte (max 22) */
    { 142, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 4e u 3n 2e d 7n e 5n 4w s" },  /* Sauria (max 51) */
    { 144, "12w n" },  /* Elven Forest (max 55) */
    { 146, "9e 1n" },  /* Accademia di magia (max 61) */
    { 148, "12w 2s 2w s 2e s 3e 3s 6e 2n 2w n 3e 5s e 2s e" },  /* Catacombe Myst (max 37) */
    { 149, "21w s w s w n 2w s 6w 3n 2e n d n" },  /* Abyss (max 59) */
    { 155, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 4e u 3n 2e d 7n e 5n 3e 3n 2e 7s" },  /* Rupe Rossa (max 30) */
    { 156, "11e n 2e 3n e n 5e s 2e s 2e s 8e s 4e n 4e u 3n 2e d 7n e 5n 3e 4n e d" },  /* Terra di Sotto (max 35) */
    { 157, "11e 1n 1e 2n 1w 3n" },  /* Droll Gleinas (max 50) */
    { 168, "7s 1e 14s 1w 10s 4w 2s 1w 6s 2e 1s 1w 3s" },  /* Foresta Incantata (max 50) */
    { 173, "7s e 14s w 7s 8w 8s 3e n 3u" },  /* Mordor (max 60) */
};

/* Direzioni dell'atlante per l'indice zona dato, o nullptr se la zona non e'
 * in tabella o non e' raggiungibile a piedi. */
const char* QuestAtlasRoute(int zone_idx) {
    const int NR = static_cast<int>(sizeof(quest_routes) / sizeof(quest_routes[0]));
    for(int i = 0; i < NR; i++) {
        if(quest_routes[i].zone == zone_idx) {
            return (quest_routes[i].route[0] != '\0') ? quest_routes[i].route : nullptr;
        }
    }
    return nullptr;
}

/* Malus di banda al premio equip per zona bersaglio: zone vicine al Crocevia e di
 * bassa difficolta' danno un tier piu' basso (distanza + max-livello combinati,
 * baked offline). Zone non elencate: 0. */
struct QuestBandMalus { int zone; int malus; };
static const QuestBandMalus quest_band_malus[] = {
    {   2, 2 },  /* Le strade di Myst */
    {  12, 2 },  /* Contea */
    {  15, 1 },  /* Scacchiera */
    {  18, 2 },  /* Circo */
    {  19, 1 },  /* Jungle Chult */
    {  20, 1 },  /* Jungle Pyramid Top */
    {  24, 1 },  /* Emerald */
    {  28, 1 },  /* Palazzo Principi */
    {  32, 2 },  /* Moria 1-2 */
    {  37, 1 },  /* Rocca Quainor */
    {  39, 2 },  /* Foresta Gwyldan */
    {  49, 2 },  /* Colline Brea */
    {  51, 1 },  /* Lorien */
    {  53, 1 },  /* Oscura Boscaglia */
    {  57, 1 },  /* Avamposto Dannati */
    {  58, 1 },  /* Arctica */
    {  60, 1 },  /* Fogne */
    {  62, 1 },  /* Labirinto fogne */
    {  63, 1 },  /* Tunnels */
    {  70, 1 },  /* Bosco Cet 1 */
    {  79, 1 },  /* Hill Giant Smial */
    {  82, 1 },  /* Foresta Ragni */
    {  84, 1 },  /* Citta Brea */
    {  87, 2 },  /* Castle Python */
    {  91, 1 },  /* Labors Hercules */
    {  92, 1 },  /* Spooky Forest */
    { 104, 1 },  /* Eastern Mountains */
    { 105, 1 },  /* Tzigano */
    { 112, 1 },  /* Licantropia */
    { 113, 1 },  /* White Plume Mtn */
    { 118, 1 },  /* Mordilnia */
    { 122, 2 },  /* Scala di Seta */
    { 135, 1 },  /* Arachnos */
    { 146, 1 },  /* Accademia di magia */
    { 157, 1 },  /* Droll Gleinas */
};

int QuestZoneBandMalus(int zone_idx) {
    const int NR = static_cast<int>(sizeof(quest_band_malus) / sizeof(quest_band_malus[0]));
    for(int i = 0; i < NR; i++) {
        if(quest_band_malus[i].zone == zone_idx) {
            return quest_band_malus[i].malus;
        }
    }
    return 0;
}

/* Tier di ricompensa equip (sacca) per zona bersaglio, 3 livelli:
 *   Tier 1 (malus 0, valore pieno): zone remote/ardue selezionate sotto;
 *   Tier 3 (malus 2): zone vicine/facili (quelle gia' in quest_band_malus);
 *   Tier 2 (malus 1): tutte le altre (es. Hypnos).
 * Solo la sacca usa questo; il premio parley resta su QuestZoneBandMalus. */
static const int quest_reward_full_zones[] = {
     40,  /* Great Eastern Desert */
     41,  /* Citta' dei Drow */
     43,  /* Old Thalos */
     44,  /* Grande Piramide */
     47,  /* Rovine Tolteche */
     50,  /* Palude Bloslum */
     65,  /* Nastrond */
     66,  /* Utgard */
     73,  /* Canyon del Drago di Pietra */
    101,  /* Terre Troll */
    109,  /* Hoeur */
    116,  /* Imrryr */
    133,  /* Guaracanos Grotte */
    173,  /* Mordor */
};
/* Fascia fissa -1 (Tier 2): zone scorporate dalla vecchia fascia -1; le altre
 * zone non full e non qui scendono di un'ulteriore banda (ex -1 -> -2, ex -2 -> -3). */
static const int quest_reward_keep_minus1_zones[] = {
     10,  /* Rifugi Oscuri */
     36,  /* Piana Battaglia */
     46,  /* Villaggio Pigmeo */
     48,  /* Deserto Dipinto */
     64,  /* Scogliera */
    139,  /* Troglodyte */
    142,  /* Sauria */
    149,  /* Abyss */
};
/* Tier 4 (-3 bande): le zone piu' vicine/facili. */
static const int quest_reward_minus3_zones[] = {
      2,  /* Strade Carovaniere */
     12,  /* Contea */
     18,  /* Circo */
     32,  /* Moria 1-2 */
     39,  /* Foresta Gwyldan */
     49,  /* Colline Brea */
     87,  /* Castle Python */
    122,  /* Scala di Seta */
};
int QuestZoneRewardMalus(int zone_idx) {
    const int NF = static_cast<int>(sizeof(quest_reward_full_zones) / sizeof(quest_reward_full_zones[0]));
    for(int i = 0; i < NF; i++) {
        if(quest_reward_full_zones[i] == zone_idx) {
            return 0;  /* Tier 1: valore pieno */
        }
    }
    const int NK = static_cast<int>(sizeof(quest_reward_keep_minus1_zones) / sizeof(quest_reward_keep_minus1_zones[0]));
    for(int i = 0; i < NK; i++) {
        if(quest_reward_keep_minus1_zones[i] == zone_idx) {
            return 1;  /* Tier 2: -1 fisso */
        }
    }
    const int NM = static_cast<int>(sizeof(quest_reward_minus3_zones) / sizeof(quest_reward_minus3_zones[0]));
    for(int i = 0; i < NM; i++) {
        if(quest_reward_minus3_zones[i] == zone_idx) {
            return 3;  /* Tier 4: -3 */
        }
    }
    return 2;  /* Tier 3: -2 (tutte le altre) */
}

extern void store_mail(char* to, char* from, char* message_pointer);

void mail_to_god(struct char_data* ch, const char* god, const char* message)
{
    struct char_data* temp_char = ch;

    temp_char->desc->name = strdup(god);
    temp_char->desc->showstr_head = strdup(message);
    store_mail( temp_char->desc->name, GET_NAME(ch), temp_char->desc->showstr_head);
}

int EgoBladeSave(struct char_data* ch) {
	int total;

	if(GetMaxLevel(ch) <= 10) {
		return(FALSE);
	}
	total = (GetMaxLevel(ch) + GET_STR(ch) + GET_CON(ch));
	if(GET_HIT(ch) == 0) {
		return(FALSE);
	}
	total = total - (GET_MAX_HIT(ch) / GET_HIT(ch));
	if(number(1,101) > total) {
		return(FALSE);
	}
	else {
		return(TRUE);
	}
}

/* Added by Gaia 2001 for limited items EGO */

int EgoSave(struct char_data* ch) {
#ifdef EGO_RARE


	int total=0;
	int nlim=0;
	int LimObj(struct char_data *ch);

	if(GetMaxLevel(ch) <= 15) {
		return(FALSE);
	}
	nlim = LimObj(ch) ;

	if(nlim <= 1) {
		return(TRUE);
	}

	total = GetMaxLevel(ch) + GET_CHR(ch)*3 ;
	if(IS_PRINCE(ch)) {
		total +=50 ;
	}
	if(HasClass(ch, CLASS_MAGIC_USER|CLASS_SORCERER)) {
		total +=20 ;
	}
	if(GET_RACE(ch) == RACE_HALFLING) {
		total += 50 ;
	}
	else if(GET_RACE(ch) == RACE_DWARF || GET_RACE(ch) == RACE_DARK_DWARF
		   ) {
		total += 30 ;
	}
	else if(GET_RACE(ch) == RACE_TROLL) {
		total -= 40 ;
	}
	else if(GET_RACE(ch) == RACE_HALF_GIANT) {
		total -= 20 ;
	}

	total -= 25*(nlim - 1);

	mudlog(LOG_CHECK, "Total limited %d percent %d", nlim,
		   total);

	if(total > 50) {
		return(TRUE);
	}
	else if(total < 1) {
		return(FALSE);
	}
	else if(number(1,51) > total) {
		return(FALSE);
	}
	else {
		return(TRUE);
	}
#else
	return(TRUE) ;
#endif
}

int MIN(int a, int b) {
	return a < b ? a:b;
}


int MAX(int a, int b) {
	return a > b ? a:b;
}

unsigned int GetItemClassRestrictions(struct obj_data* obj) {
	unsigned  int total=0;

	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_MAGE)) {
		total += CLASS_MAGIC_USER;
	}
	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_THIEF)) {
		total += CLASS_THIEF;
	}
	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_FIGHTER)) {
		total += CLASS_WARRIOR;
	}
	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_CLERIC)) {
		total += CLASS_CLERIC;
	}

	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_BARBARIAN)) {
		total += CLASS_BARBARIAN;
	}

	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_RANGER)) {
		total += CLASS_RANGER;
	}

	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_PALADIN)) {
		total += CLASS_PALADIN;
	}

	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_PSI)) {
		total += CLASS_PSI;
	}

	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_MONK)) {
		total += CLASS_MONK;
	}

	if(IS_SET(obj->obj_flags.extra_flags, ITEM_ANTI_DRUID)) {
		total += CLASS_DRUID;
	}

	if(IS_SET(obj->obj_flags.extra_flags,  ITEM_ANTI_SORCERER)) {
		total += CLASS_SORCERER;
	}
	return(total);

}

bool isNullChar(struct char_data* ch) {
	if(ch == nullptr || GET_NAME(ch) == nullptr) {
		return TRUE;
	}
	else {
		return FALSE;
	}
}

bool char_is_live(const char_data* ch) {
	return ch != nullptr && ch->nMagicNumber == CHAR_VALID_MAGIC;
}

void unlink_quest_refs(char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	char_data* other = ch->specials.quest_ref;
	ch->specials.quest_ref = nullptr;
	if(char_is_live(other) && other->specials.quest_ref == ch) {
		other->specials.quest_ref = nullptr;
	}
}



int CAN_SEE(struct char_data* s, struct char_data* o) {
	int iSLev = GetMaxLevel(s);
	struct room_data* pRoomS;
	struct room_data* pRoomO;
	struct affected_type* aff;
	int s_inv=0;
	int o_inv=0;
	if(!o || s->in_room < 0 || o->in_room < 0) {
		return(FALSE);
	}
	if(s == o) {
		return(TRUE);
	}

	if(o->invis_level > iSLev) {
		return FALSE;
	}

	if(!IS_NPC(s) && iSLev >= IMMORTALE) {
		return(TRUE);
	}

	if((IS_AFFECTED(s, AFF_BLIND) && !HasClass(s,CLASS_PSI)
			&&!IS_AFFECTED(s,AFF_TRUE_SIGHT))
			|| IS_AFFECTED(o, AFF_HIDE)) {
		return(FALSE);
	}

	if(IS_AFFECTED(s, AFF_TRUE_SIGHT) && !IS_AFFECTED(o,AFF_INVISIBLE)) {
		return(TRUE);
	}

	if(IS_AFFECTED(o, AFF_INVISIBLE) || IS_AFFECTED(s,AFF_BLIND)) {
		if(IS_IMMORTAL(o)) {
			return(FALSE);
		}
		if(IS_AFFECTED(s, AFF_DETECT_INVISIBLE) ||
				IS_AFFECTED(s,AFF_TRUE_SIGHT)) {
			for(aff = s->affected; aff ; aff = aff->next) {
				if((aff->type==SPELL_DETECT_INVISIBLE ||
						aff->type==SPELL_TRUE_SIGHT)
						&& aff->location==APPLY_NONE) {
					s_inv=MAX(aff->modifier,s_inv);
				}

			}
			for(aff = o->affected; aff ; aff = aff->next) {
				if(aff->type==SPELL_INVISIBLE&& aff->location==APPLY_NONE) {
					o_inv=aff->modifier;
					break;
				}

			}
			if(s_inv==0) {
				s_inv=MIN(GetMaxLevel(s)+5,45);
			}
			return((o_inv-s_inv)<6);
		} /*is affected det_invisible*/
		return(FALSE);
	}

	pRoomS = real_roomp(s->in_room);
	pRoomO = real_roomp(o->in_room);
	if(pRoomS and pRoomO) {

		if((IS_DARK_P(pRoomS) || IS_DARK_P(pRoomO)) &&
				!IS_AFFECTED(s, AFF_INFRAVISION) &&
				!IS_AFFECTED(s, AFF_SCRYING) && !(GET_RACE(s)==RACE_DARK_ELF)) {
			return(FALSE);
		}
	}
	if(IS_AFFECTED2(o, AFF2_ANIMAL_INVIS) && IsAnimal(s)) {
		return(FALSE);
	}

	return(TRUE);
}

int CAN_SEE_OBJ(struct char_data* ch, struct obj_data* obj) {
	int num=0;

	if(IS_IMMORTAL(ch)) {
		return(1);
	}



	/* changed the act.info.c, hope this works on traps INSIDE chests etc.. */
	/* msw */

	if((ITEM_TYPE(obj) == ITEM_TRAP) && (GET_TRAP_CHARGES(obj) > 0)) {
		num = number(1,101);
		if(CanSeeTrap(num,ch)) {
			return(TRUE);
		}
		else {
			return(FALSE);
		}
	} /* not a trap */

	if(IS_AFFECTED(ch, AFF_TRUE_SIGHT) || IS_AFFECTED(ch, AFF_SCRYING)) {
		return(1);
	}

	if(IS_AFFECTED(ch, AFF_BLIND)) {
		return(0);
	}

	if((long)(obj->equipped_by)==(long)(ch)) {
		return(1);
	}

	if(IS_DARK_P(real_roomp(ch->in_room)) &&
			!IS_AFFECTED(ch, AFF_SCRYING) &&
			!IS_OBJ_STAT(obj, ITEM_GLOW) &&
			GET_RACE(ch)!=RACE_DARK_ELF) {
		return(0);
	}


	if(!IS_AFFECTED(ch, AFF_DETECT_INVISIBLE) &&
			IS_OBJ_STAT(obj, ITEM_INVISIBLE)) {
		return(0);
	}
	if(obj->equipped_by &&
			affected_by_spell(obj->equipped_by, SPELL_GLOBE_DARKNESS) &&
			!IS_OBJ_STAT(obj,ITEM_GLOW) &&
			(!IS_OBJ_STAT(obj,ITEM_MAGIC) || !IS_AFFECTED(ch,AFF_DETECT_MAGIC))
	  ) {
		return(0);
	}
	return(1);
}

int exit_ok(struct room_direction_data* exit, struct room_data** rpp) {
	struct room_data* rp;

	if(rpp == nullptr) {
		rpp = &rp;
	}
	if(!exit || exit->to_room <= 0) {
		*rpp = nullptr;
		return FALSE;
	}
	*rpp = real_roomp(exit->to_room);
	return (*rpp != nullptr);
}

int MobVnum(struct char_data* c) {
	if(c == nullptr || !IS_NPC(c)) {
		return 0;
	}
	if(c->nr >= 0 && c->nr <= top_of_mobt) {
		return mob_index[c->nr].iVNum;
	}
	return c->generic;
}

int ObjVnum(struct obj_data* o) {
	if(o->item_number >= 0) {
		return(obj_index[o->item_number].iVNum);
	}
	else {
		return(-1);
	}
}


void Zwrite(FILE* fp, char cmd, int tf, int arg1, int arg2, int arg3,
			int arg4, char* desc) {
	char buf[ 256 ], buf2[ 256 ];

	switch(cmd) {
	case 'O':
		std::snprintf(buf, sizeof(buf), "%c %d %d %d %d %d", cmd, tf, arg1, arg2, arg3, arg4);
		break;
	case 'M':
	case 'C':
	case 'E':
	case 'P':
	case 'D':
		std::snprintf(buf, sizeof(buf), "%c %d %d %d %d", cmd, tf, arg1, arg2, arg3);
		break;
	default:
		std::snprintf(buf, sizeof(buf), "%c %d %d %d", cmd, tf, arg1, arg2);
		break;
	}

	if(*desc) {
		std::snprintf(buf2, sizeof(buf2), "%.200s   ; %.40s\n", buf, desc);
	}
	else {
		std::snprintf(buf2, sizeof(buf2), "%.250s\n", buf);
	}
	fputs(buf2, fp);
}

void RecZwriteObj(FILE* fp, struct obj_data* o) {
	struct obj_data* t;

	if(ITEM_TYPE(o) == ITEM_CONTAINER) {
		for(t = o->contains; t; t=t->next_content) {
			if(t->item_number >= 0) {
				Zwrite(fp, 'P', 1, ObjVnum(t), obj_index[t->item_number].number,
					   ObjVnum(o), 0, t->short_description);
				RecZwriteObj(fp, t);
			}
		}
	}
	else {
		return;
	}
}


int SaveZoneFile(FILE* fp, int start_room, int end_room) {
	struct char_data* p;
	struct obj_data* o;
	struct room_data* room;
	char cmd, buf[80];
	int i, j, arg1, arg2, arg3, arg4;


	for(i = start_room; i<=end_room; i++) {
		room = real_roomp(i);
		if(room) {
			/*
			 *  first write out monsters
			 */
			for(p = room->people; p; p = p->next_in_room) {
				if(IS_MOB(p)) {
					cmd = 'M';
					arg1 = MobVnum(p);
					arg2 = mob_index[p->nr].number;
					arg3 = i;
					Zwrite(fp, cmd, 0, arg1, arg2, arg3, 0, p->player.short_descr);
					for(j = 0; j<MAX_WEAR; j++) {
						if(p->equipment[j]) {
							if(p->equipment[j]->item_number >= 0) {
								cmd = 'E';
								arg1 = ObjVnum(p->equipment[j]);
								arg2 = obj_index[p->equipment[j]->item_number].number;
								arg3 = j;
								snprintf(buf, sizeof(buf), "%s", p->equipment[j]->short_description);
								Zwrite(fp, cmd,1,arg1, arg2, arg3, 0,
									   buf);
								RecZwriteObj(fp, p->equipment[j]);
							}
						}
					}
					for(o = p->carrying; o; o=o->next_content) {
						if(o->item_number >= 0) {
							cmd = 'G';
							arg1 = ObjVnum(o);
							arg2 = obj_index[o->item_number].number;
							arg3 = 0;
							snprintf(buf, sizeof(buf), "%s", o->short_description);
							Zwrite(fp, cmd, 1, arg1, arg2, arg3, 0, buf);
							RecZwriteObj(fp, o);
						}
					}
				}
			}
			/*
			 *  write out objects in rooms
			 */
			for(o = room->contents; o; o= o->next_content) {
				if(o->item_number >= 0) {
					cmd = 'O';
					arg1 = ObjVnum(o);
					arg2 = obj_index[o->item_number].number;
					arg3 = i;
					arg4 = ObjRoomCount(o->item_number, room);
					snprintf(buf, sizeof(buf), "%s", o->short_description);
					Zwrite(fp, cmd, 0, arg1, arg2, arg3, arg4, buf);
					RecZwriteObj(fp, o);
				}
			}
			/*
			 *  lastly.. doors
			 */

			for(j = 0; j < 6; j++) {
				/*
				 *  if there is an door type exit, write it.
				 */
				if(room->dir_option[j]) {
					/* is a door */
					if(room->dir_option[j]->exit_info) {
						cmd = 'D';
						arg1 = i ;
						arg2 = j;
						arg3 = 0;
						if(IS_SET(room->dir_option[j]->exit_info, EX_CLOSED)) {
							arg3 = 1;
						}
						if(IS_SET(room->dir_option[j]->exit_info, EX_LOCKED)) {
							arg3 = 2;
						}
						Zwrite(fp, cmd, 0, arg1, arg2, arg3, 0, room->name);
					}
				}
			}
		}
	}
	fprintf(fp,"S\n");
	return 1;
}


std::vector<int> parse_leading_ints(std::string_view text, const std::size_t max_count) {
	constexpr std::string_view kBlanks = " \t\r\n\v\f";
	std::vector<int> values;
	while(values.size() < max_count) {
		const std::size_t first = text.find_first_not_of(kBlanks);
		if(first == std::string_view::npos) {
			break;
		}
		text.remove_prefix(first);
		if(text.front() == '+') { /* come %d */
			text.remove_prefix(1);
		}
		int value = 0;
		const std::from_chars_result res =
			std::from_chars(text.data(), text.data() + text.size(), value);
		if(res.ec != std::errc()) {
			break;
		}
		values.push_back(value);
		text.remove_prefix(static_cast<std::size_t>(res.ptr - text.data()));
	}
	return values;
}

namespace {

/** Una riga del file zona, senza '\n'; false a fine file. */
[[nodiscard]] bool read_zone_line(FILE* const fl, std::string& line) {
	line.clear();
	for(int c = std::fgetc(fl); c != EOF; c = std::fgetc(fl)) {
		if(c == '\n') {
			return true;
		}
		line.push_back(static_cast<char>(c));
	}
	return !line.empty();
}

/** Comandi con il terzo argomento (stanza, posizione, contenitore...). */
[[nodiscard]] bool zone_cmd_has_arg3(const char command) {
	return std::string_view("MOCEPD").find(command) != std::string_view::npos;
}

/** Comandi con il sesto campo facoltativo: tetto per stanza. */
[[nodiscard]] bool zone_cmd_has_arg4(const char command) {
	return std::string_view("MOC").find(command) != std::string_view::npos;
}

} // namespace

int LoadZoneFile(FILE* fl, int zon) {
	zone_data& zone = zone_table[zon];
	if(zone.cmd != nullptr) {
		/* i gruppi dei punti di spawn puntano a questa tabella */
		zone_slots::forget_zone(zon);
		std::free(zone.cmd);
		zone.cmd = nullptr;
	}

	/* una riga per comando: "<c> if_flag arg1 arg2 [arg3] [arg4] commento" */
	std::vector<reset_com> cmds;
	std::string line;
	while(read_zone_line(fl, line)) {
		std::string_view text(line);
		const std::size_t first = text.find_first_not_of(" \t\r\v\f");
		if(first == std::string_view::npos) {
			continue;
		}
		text.remove_prefix(first);
		const char command = text.front();
		if(command == 'S') {
			break;
		}
		if(command == '*') {
			continue;
		}
		text.remove_prefix(1);
		const bool has_arg3 = zone_cmd_has_arg3(command);
		const bool has_arg4 = has_arg3 && zone_cmd_has_arg4(command);
		const std::size_t wanted = 3 + (has_arg3 ? 1 : 0) + (has_arg4 ? 1 : 0);
		const std::vector<int> args = parse_leading_ints(text, wanted);
		const auto arg_at = [&args](const std::size_t i) { return i < args.size() ? args[i] : 0; };

		reset_com cmd{};
		cmd.command = command;
		cmd.if_flag = arg_at(0) != 0;
		cmd.arg1 = arg_at(1);
		cmd.arg2 = arg_at(2);
		cmd.arg3 = has_arg3 ? arg_at(3) : 0;
		cmd.arg4 = has_arg4 ? arg_at(4) : 0;
		cmds.push_back(cmd);
	}
	reset_com terminator{};
	terminator.command = 'S';
	cmds.push_back(terminator);

	/* la tabella resta di calloc: altrove si libera con free() */
	void* const table = std::calloc(cmds.size(), sizeof(reset_com));
	if(table == nullptr) {
		mudlog(LOG_SYSERR, "%s", "LoadZoneFile: out of memory for the reset command table");
		return 0;
	}
	std::memcpy(table, cmds.data(), cmds.size() * sizeof(reset_com));
	zone.cmd = static_cast<reset_com*>(table);
	return 1;
}

namespace {
/** Cadavere di un PC: corpo (IS_CORPSE) con il nome del proprietario in oldfilename. */
[[nodiscard]] bool is_pc_corpse(const obj_data* obj) {
	return IS_CORPSE(obj) && obj->oldfilename[0] != '\0';
}

/** NPC legato a un PC: pet, charmato o seguace con master PC, o cavalcatura montata da un PC. */
[[nodiscard]] bool is_pc_owned_npc(const char_data* vict) {
	const char_data* const master = vict->master;
	const char_data* const rider = vict->specials.ridden_by;
	return (master != nullptr && IS_PC(master)) || (rider != nullptr && IS_PC(rider));
}
} // namespace

void CleanZone(const int zone) {
	if(zone < 0 || zone > top_of_zone_table) {
		return;
	}
	const int first_room = zone != 0 ? zone_table[zone - 1].top + 1 : 0;
	const int last_room = zone_table[zone].top;

	for(int room = first_room; room <= last_room; ++room) {
		room_data* rp = real_roomp(room);
		if(rp == nullptr) {
			continue;
		}

		for(char_data* vict = rp->people; vict != nullptr;) {
			char_data* const next = vict->next_in_room;
			if(IS_NPC(vict) && !IS_SET(vict->specials.act, ACT_POLYSELF)) {
				if(!is_pc_owned_npc(vict)) {
					extract_char(vict);
				}
			}
			else {
				send_to_char("\r\n\r\n$c0013Venti vorticosi di Caos rimodellano la realta' intorno a te!$c0007\r\n\r\n", vict);
			}
			vict = next;
		}

		for(obj_data* obj = rp->contents; obj != nullptr;) {
			obj_data* const next = obj->next_content;
			if(!is_pc_corpse(obj)) {
				extract_obj(obj);
			}
			obj = next;
		}
	}
}


int FindZone(int zone) {
	int i;
	for(i=0; i<=top_of_zone_table; i++)
		if(zone_table[i].num==zone) {
			break;
		}
	if(zone_table[i].num!=zone) {
		return(-1);
	}
	else {
		return i;
	}
}

FILE* MakeZoneFile(struct char_data* c, int zone) {
	char buf[256];
	FILE* fp;

	snprintf(buf, sizeof(buf), "zones/%d.zon", zone);

	if((fp = fopen(buf, "wt")) != nullptr) {
		return(fp);
	}
	else {
		return(0);
	}

}

FILE* OpenZoneFile(struct char_data* c, int zone) {
	char buf[256];
	FILE* fp;

	snprintf(buf, sizeof(buf), "zones/%d.zon", zone);

	if((fp = fopen(buf, "rt")) != nullptr) {
		return(fp);
	}
	else {
		return(0);
	}
}

int WeaponImmune(struct char_data* ch) {
	return GetWeaponImmunityLevel(ch) >= 0 ? TRUE : FALSE;
}

void apply_wait_state(struct char_data* ch, int cycle) {
	if(!ch || phase_boss_resists_crowd_control(ch)) {
		return;
	}
#if not LAG_MOBILES
	if(ch->desc) {
		ch->desc->wait = (GetMaxLevel(ch) >= DEMIGOD) ? 0 : cycle;
	}
#else
	if(ch->desc) {
		ch->desc->wait = (GetMaxLevel(ch) >= DEMIGOD) ? 0 : cycle;
	}
	else {
		ch->specials.tick_to_lag = cycle;
	}
#endif
}

unsigned IsImmune(struct char_data* ch, int bit) {
	return(IS_SET(bit, ch->M_immune));
}

unsigned IsResist(struct char_data* ch, int bit) {
	return(IS_SET(bit, ch->immune));
}

unsigned IsSusc(struct char_data* ch, int bit) {
	return(IS_SET(bit, ch->susc));
}

/* creates a random number in interval [from;to] */
namespace {
std::mt19937 g_rng;

std::mt19937 make_seeded_rng() {
	std::random_device rd;
	const auto t = static_cast<unsigned>(std::time(nullptr));
	std::seed_seq seq{rd(), rd(), rd(), rd(), t, t >> 8};
	return std::mt19937(seq);
}
} // namespace

void init_game_rng() {
	g_rng = make_seeded_rng();
}

int number(int from, int to) {
	if(from > to) {
		std::swap(from, to);
	}
	if(from == to) {
		return from;
	}
	std::uniform_int_distribution<int> dist(from, to);
	return dist(g_rng);
}

/* simulates dice roll */
int dice(int number, int size) {
	int sum = 0;

	if(number <= 0) {
		return 0;
	}
	if(size <= 0) {
		size = 1;
	}

	std::uniform_int_distribution<int> dist(1, size);
	for(int r = 1; r <= number; r++) {
		sum += dist(g_rng);
	}
	return sum;
}

int scan_number(const char* text, int* rval) {
	int        length;
	if(1!=sscanf(text, " %i %n", rval, &length)) {
		return 0;
	}
	if(text[length] != 0) {
		return 0;
	}
	return 1;
}


/* returns: 0 if equal, 1 if arg1 > arg2, -1 if arg1 < arg2  */
/* scan 'till found different or end of both                 */
int str_cmp(const char* arg1, const char* arg2) {
	int n;
	if(!arg2 || !arg1) {
		return(1);
	}
	n=strcasecmp(arg1,arg2);
	return(n);
}


/**************************************************************************
 * Questa, al contrario della precedente, prende i considerazione solo
 * x caratteri nel confronto. Dove x e la lunghezza di arg1.
 * Quindi le due stringhe 'pip' e 'pippo' sono considerate uguali.
 */
int str_cmp2(const char* arg1, const char* arg2) {
	if(!arg2 || !arg1 || strlen(arg1) == 0) {
		return 1;
	}
	return(strncasecmp(arg1,arg2,strlen(arg1)));
}

/* returns: 0 if equal, 1 if arg1 > arg2, -1 if arg1 < arg2  */
/* scan 'till found different, end of both, or n reached     */
int strn_cmp(const char* arg1, const char* arg2, int n) {
	return(strncasecmp(arg1,arg2,n));

}

void sprintbit(unsigned long vektor, const char* names[], char* result) {
	long nr;

	*result = '\0';

	for(nr=0; vektor; vektor>>=1) {
		if(IS_SET(1, vektor)) {
			if(*names[nr] != '\n') {
				strcat(result,names[nr]);
				strcat(result," ");
			}
			else {
				strcat(result,"UNDEFINED");
				strcat(result," ");
			}
		}
		if(*names[nr] != '\n') {
			nr++;
		}
	}

	if(!*result) {
		strcat(result, "NOBITS");
	}
}

std::string format_bit_names(unsigned long bits, const char* names[]) {
	if(names == nullptr) {
		return "NOBITS";
	}
	std::string result;
	long nr = 0;
	for(; bits; bits >>= 1) {
		if(IS_SET(1, bits)) {
			if(!result.empty()) {
				result += ' ';
			}
			if(*names[nr] != '\n') {
				result += names[nr];
			}
			else {
				result += "UNDEFINED";
			}
		}
		if(*names[nr] != '\n') {
			++nr;
		}
	}
	return result.empty() ? "NOBITS" : result;
}

namespace {
void append_bit_names(std::string& out, unsigned long bits, const char* names[]) {
	if(names == nullptr) {
		return;
	}
	long nr = 0;
	for(; bits; bits >>= 1) {
		if(IS_SET(1, bits)) {
			if(!out.empty()) {
				out += ' ';
			}
			out += (*names[nr] != '\n') ? names[nr] : "UNDEFINED";
		}
		if(*names[nr] != '\n') {
			++nr;
		}
	}
}
} // namespace

std::string format_bit_names2(unsigned long bits, const char* names[], unsigned long bits2, const char* names2[]) {
	std::string result;
	append_bit_names(result, bits, names);
	append_bit_names(result, bits2, names2);
	return result.empty() ? "NOBITS" : result;
}

[[nodiscard]] std::string format_type_name(int type, const char* names[]) {
	if(names == nullptr || type < 0) {
		return "UNDEFINED";
	}
	for(int nr = 0; *names[nr] != '\n'; ++nr) {
		if(nr == type) {
			return names[nr];
		}
	}
	return "UNDEFINED";
}

    /* sprintbit2: show extra_flags and extra_flags2 bits on objects */
void sprintbit2(unsigned long vektor, const char* names[], unsigned long vektor2, const char* names2[], char* result)
{
    long nr;
    *result = '\0';

    for(nr=0; vektor; vektor>>=1) {
        if(IS_SET(1, vektor)) {
            if(*names[nr] != '\n') {
                strcat(result,names[nr]);
                strcat(result," ");
            }
            else {
                strcat(result,"UNDEFINED");
                strcat(result," ");
            }
        }
        if(*names[nr] != '\n') {
            nr++;
        }
    }

    for(nr=0; vektor2; vektor2>>=1) {
        if(IS_SET(1, vektor2)) {
            if(*names2[nr] != '\n') {
                strcat(result,names2[nr]);
                strcat(result," ");
            }
            else {
                strcat(result,"UNDEFINED");
                strcat(result," ");
            }
        }
        if(*names2[nr] != '\n') {
            nr++;
        }
    }

    if(!*result) {
        strcat(result, "NOBITS");
    }
}

void sprinttype(int type, const char* names[], char* result) {
	int nr;

	for(nr=0; (*names[nr]!='\n'); nr++);
	if(type >= 0 && type < nr) {
		strcpy(result,names[type]);
	}
	else {
		strcpy(result,"UNDEFINED");
	}
}


/* Calculate the REAL time passed over the last t2-t1 centuries (secs) */
struct time_info_data real_time_passed(time_t t2, time_t t1) {
	long secs;
	struct time_info_data now;

	secs = (long)(t2 - t1);

	now.hours = (secs/SECS_PER_REAL_HOUR) % 24;  /* 0..23 hours */
	secs -= SECS_PER_REAL_HOUR*now.hours;

	now.day = (secs/SECS_PER_REAL_DAY);          /* 0..34 days  */
	secs -= SECS_PER_REAL_DAY*now.day;

	now.month = -1;
	now.year  = -1;

	return now;
}




/* Calculate the MUD time passed over the last t2-t1 centuries (secs) */
struct time_info_data mud_time_passed(time_t t2, time_t t1) {
	long secs, monthsecs, daysecs, hoursecs;
	struct time_info_data now;

	/* eld (6-9-93) -- Hopefully, this will fix the negative month, day, etc.  */
	/*                 problems...                                             */

	if(t2 >= t1) {
		secs = (long)(t2 - t1);

		now.year = secs/SECS_PER_MUD_YEAR;

		monthsecs = secs % SECS_PER_MUD_YEAR;
		now.month = monthsecs/SECS_PER_MUD_MONTH;

		daysecs = monthsecs % SECS_PER_MUD_MONTH;
		now.day = daysecs/SECS_PER_MUD_DAY;

		hoursecs = daysecs % SECS_PER_MUD_DAY;
		now.hours = hoursecs/SECS_PER_MUD_HOUR;
	}
	else {
		secs = (long)(t1 - t2);

		now.year = secs/SECS_PER_MUD_YEAR;

		monthsecs = secs % SECS_PER_MUD_YEAR;
		now.month = monthsecs/SECS_PER_MUD_MONTH;

		daysecs = monthsecs % SECS_PER_MUD_MONTH;
		now.day = daysecs/SECS_PER_MUD_DAY;

		hoursecs = daysecs % SECS_PER_MUD_DAY;
		now.hours = hoursecs/SECS_PER_MUD_HOUR;

		if(now.hours) {
			now.hours = 24 - now.hours;
			now.day = now.day + 1;
		}
		if(now.day) {
			now.day = 35 - now.day;
			now.month = now.month + 1;
		}
		if(now.month) {
			now.month = 17 - now.month;
			now.year = now.year + 1;
		}
		if(now.year) {
			now.year = -now.year;
		}
	}
	return(now);

}

void mud_time_passed2(time_t t2, time_t t1, struct time_info_data* t) {
	long secs, monthsecs, daysecs, hoursecs;

	/* eld (6-9-93) -- Hopefully, this will fix the negative month, day, etc.  */
	/*                 problems...                                             */


	if(t2 >= t1) {
		secs = (long)(t2 - t1);

		t->year = secs/SECS_PER_MUD_YEAR;

		monthsecs = secs % SECS_PER_MUD_YEAR;
		t->month = monthsecs/SECS_PER_MUD_MONTH;

		daysecs = monthsecs % SECS_PER_MUD_MONTH;
		t->day = daysecs/SECS_PER_MUD_DAY;

		hoursecs = daysecs % SECS_PER_MUD_DAY;
		t->hours = hoursecs/SECS_PER_MUD_HOUR;
	}
	else {

		secs = (long)(t1 - t2);

		t->year = secs/SECS_PER_MUD_YEAR;

		monthsecs = secs % SECS_PER_MUD_YEAR;
		t->month = monthsecs/SECS_PER_MUD_MONTH;

		daysecs = monthsecs % SECS_PER_MUD_MONTH;
		t->day = daysecs/SECS_PER_MUD_DAY;

		hoursecs = daysecs % SECS_PER_MUD_DAY;
		t->hours = hoursecs/SECS_PER_MUD_HOUR;

		if(t->hours) {
			t->hours = 24 - t->hours;
			t->day = t->day + 1;
		}
		if(t->day) {
			t->day = 35 - t->day;
			t->month = t->month + 1;
		}
		if(t->month) {
			t->month = 17 - t->month;
			t->year = t->year + 1;
		}
		if(t->year) {
			t->year = -t->year;
		}
	}
}


void age2(struct char_data* ch, struct time_info_data* g) {

	mud_time_passed2(time(0),ch->player.time.birth, g);
	g->ayear=g->year;
	g->year += 17;   /* All players start at 17 */
	g->ayear=g->year; /* QUi resta l'eta' anagrafica */
	g->year = MAX(17,g->ayear+ch->AgeModifier); /* Qui l'eta' effettiva */

	/* I principi non invecchiavano oltre un certo limite, poi abbiamo esteso questa procedura a tutti */
//if (IS_PRINCE(ch))
//{
	g->year=(MIN(g->year,50));
	g->ayear=g->year;
//}



}
void age3(struct char_data* ch, struct time_info_data* g) {
	/* Riporta l'eta' incrementata secondo la  razza
	 * modifica solo estetica. In tutte le routine dove l'eta' viene usata
	 * si continua ad usare age2
	 * */
	age2(ch, g);

	switch(GET_RACE(ch)) {
	case RACE_ELVEN:
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
	case RACE_SEA_ELF:
	case RACE_DARK_ELF:
		g->ayear+=240;
		g->year+=240;
		break;
	case RACE_DWARF:
	case RACE_DARK_DWARF:
		g->ayear+=150;
		g->year+=150;
		break;
	case RACE_HALFLING:
	case RACE_HALF_ELVEN:
		g->ayear+=70;
		g->year+=70;
		break;
	}
}

struct time_info_data age(struct char_data* ch) {
	struct time_info_data player_age;

	player_age = mud_time_passed(time(0),ch->player.time.birth);

	player_age.year += 17;   /* All players start at 17 */

	return(player_age);
}


char in_group(struct char_data* ch1, struct char_data* ch2) {
	bool rt=FALSE;
	PushStatus("In_group");
	rt=in_group_internal(ch1,ch2,FALSE);
	PopStatus();
	return(rt);
}
char in_group_strict(struct char_data* ch1, struct char_data* ch2) {
	bool rt=FALSE;
	PushStatus("In_group_strict");
	rt=in_group_internal(ch1,ch2,TRUE);
	PopStatus();
	return(rt);
}

char in_group_internal(struct char_data* ch1, struct char_data* ch2, int strict) {

	/*
	 *  possibilities:
	 *  1.  char is char2's master
	 *  2.  char2 is char's master
	 *  3.  char and char2 follow same.
	 *  4.  char rides char2
	 *  5.. char2 rides char
	 *
	 *   otherwise not true.
	 *
	 */
	if(!strict && in_clan(ch1,ch2)) {
		return(TRUE);
	}

	if(ch1 == ch2) {
		return(TRUE);
	}

	if((!ch1) || (!ch2)) {
		return(FALSE);
	}

	if((!ch1->master) && (!ch2->master)) {
		return(FALSE);
	}

	if(ch1==ch2->master) {
		return(TRUE);
	}

	if((ch1->master == ch2) && IS_AFFECTED(ch1,AFF_GROUP)) {
		return(TRUE);
	}

	if(ch1->master == ch2->master) {
		return(TRUE);
	}

	if(MOUNTED(ch1) == ch2 || RIDDEN(ch1) == ch2) {
		return(TRUE);
	}

	return(FALSE);
}

char in_clan(struct char_data* ch1, struct char_data* ch2) {

	/*
	 *  possibilities:
	 *  1.  char is char2's prince
	 *  2.  char2 is char's prince
	 *  3.  char and char2 have same prince.
	 *
	 *   otherwise not true.
	 *
	 */
	if(!IS_PC(ch1) || !(IS_PC(ch2))) {
		return(FALSE);
	}

	if(ch1 == ch2) {
		return(TRUE);
	}

	if((!ch1) || (!ch2)) {
		return(FALSE);
	}

	if((!HAS_PRINCE(ch1)) && (!HAS_PRINCE(ch2))) {
		return(FALSE);
	}

	if(IS_VASSALLOOF(ch1,GET_NAME(ch2))) {
		return(TRUE);
	}

	if(IS_VASSALLOOF(ch2,GET_NAME(ch1))) {
		return(TRUE);
	}

	if((!HAS_PRINCE(ch1)) || (!HAS_PRINCE(ch2))) {
		return(FALSE);
	}

	if(!strcasecmp(GET_PRINCE(ch1),GET_PRINCE(ch2))) {
		return(TRUE);
	}


	return(FALSE);
}


/*
* more new procedures
*/


/*
*  these two procedures give the player the ability to buy 2*bread
*  or put all.bread in bag, or put 2*bread in bag...
*/

char getall(char* name, char* newname) {
	char arg[ 41 ], tmpname[ 81 ], otname[ 81 ];
	char prd;

	arg[0] = '\0';
	tmpname[0] = '\0';
	otname[0] = '\0';

	sscanf(name, "%80s ", otname);     /* reads up to first space */

	if(strlen(otname) < 5) {
		return FALSE;
	}

	sscanf(otname,"%3s%c%80s", arg, &prd, tmpname);

	if(prd != '.') {
		return FALSE;
	}
	if(*tmpname == 0) {
		return FALSE;
	}
	if(strcmp(arg, "all")) {
		return FALSE;
	}

	while(*name != '.') {
		name++;
	}

	name++;

	for(; (*newname = *name) != 0; name++,newname++);

	return TRUE;
}


int getabunch(char* name, char*  newname) {
	int num=0;
	char tmpname[80];

	tmpname[0] = 0;
	sscanf(name,"%d*%s",&num,tmpname);
	if(tmpname[0] == '\0') {
		return(FALSE);
	}
	if(num < 1) {
		return(FALSE);
	}
	if(num>9) {
		num = 9;
	}

	while(*name != '*') {
		name++;
	}

	name++;

	for(; (*newname = *name) != 0; name++,newname++);

	return(num);

}


int DetermineExp(struct char_data* mob, int exp_flags) {
	/* Un intervento qui si riflette su TUTTI i mob */

	int base;
	int phit;
	int sab;

	if(exp_flags > 400) {
		mudlog(LOG_ERROR, "Exp flags on %s are > 400 (%d)", GET_NAME(mob),
			   exp_flags);
	}

	/*
	 * reads in the monster, and adds the flags together
	 * for simplicity, 1 exceptional ability is 2 special abilities
	 */

	if(GetMaxLevel(mob) < 0) {
		return(1);
	}

	switch(GetMaxLevel(mob)) {

	case 0:
		base = 1;
		phit = 1;
		sab =  1;
		break;

	case 1:
		base = 8;
		phit = 2;
		sab =  2;
		break;

	case 2:
		base = 12;
		phit = 2;
		sab =  3;
		break;

	case 3:
		base = 17;
		phit = 3;
		sab =  4;
		break;

	case 4:
		base = 23;
		phit = 3;
		sab =  6;
		break;

	case 5:
		base = 30;
		phit = 3;
		sab =  7;
		break;

	case 6:
		base = 37;
		phit = 3;
		sab =  9;
		break;

	case 7:
		base = 47;
		phit = 4;
		sab =  12;
		break;

	case 8:
		base = 57;
		phit = 4;
		sab  = 14;
		break;

	case 9:
		base = 70;
		phit = 4;
		sab  = 17;
		break;

	case 10:
		base = 84;
		phit  = 4;
		sab   = 21;
		break;

	case 11:
		base = 101;
		phit  = 5;
		sab   = 25;
		break;

	case 12:
		base = 122;
		phit  = 5;
		sab   = 30;
		break;

	case 13:
		base = 146;
		phit  = 5;
		sab   = 36;
		break;

	case 14:
		base = 175;
		phit  = 6;
		sab   = 44;
		break;

	case 15:
		base = 209;
		phit  = 6;
		sab   = 52;
		break;

	case 16:
		base = 251;
		phit  = 6;
		sab   = 63;
		break;

	case 17:
		base = 301;
		phit  = 7;
		sab   = 75;
		break;

	case 18:
		base = 362;
		phit  = 7;
		sab   = 90;
		break;

	case 19:
		base = 435;
		phit  = 8;
		sab   = 109;
		break;

	case 20:
		base = 524;
		phit  = 8;
		sab   = 131;
		break;

	case 21:
		base = 632;
		phit  = 9;
		sab   =  158;
		break;

	case 22:
		base = 762;
		phit  = 9;
		sab   = 190;
		break;

	case 23:
		base = 919;
		phit  = 10;
		sab   = 230;
		break;

	case 24:
		base = 1110;
		phit  = 10;
		sab   = 277;
		break;

	case 25:
		base = 1339;
		phit  = 11;
		sab   = 335;
		break;

	case 26:
		base = 1617;
		phit  = 12;
		sab   = 404;
		break;

	case 27:
		base = 1951;
		phit  = 12;
		sab   = 488;
		break;

	case 28:
		base = 2354;
		phit  = 13;
		sab   = 588;
		break;

	case 29:
		base = 2838;
		phit  = 14;
		sab   = 710;
		break;

	case 30:
		base = 3421;
		phit  = 15;
		sab   = 855;
		break;

	case 31:
		base = 4120;
		phit  = 16;
		sab   = 1030;
		break;

	case 32:
		base = 4960;
		phit  = 17;
		sab   = 1240;
		break;

	case 33:
		base = 5968;
		phit  = 18;
		sab   = 1492;
		break;

	case 34:
		base = 7175;
		phit = 19;
		sab  = 1794;
		break;

	case 35:
		base = 8621;
		phit  = 21;
		sab   = 2155;
		break;

	case 36:
		base = 10351;
		phit  = 22;
		sab   = 2588;
		break;

	case 37:
		base = 12422;
		phit  = 23;
		sab   = 3105;
		break;

	case 38:
		base = 14897;
		phit  = 25;
		sab   = 3724;
		break;

	case 39:
		base = 17857;
		phit = 26;
		sab  = 4464;
		break;

	case 40:
		base = 21394;
		phit  = 28;
		sab   = 5348;
		break;

	case 41:
		base = 25619;
		phit = 29;
		sab  = 6405;
		break;

	case 42:
		base = 30666;
		phit  = 31;
		sab   = 7666;
		break;

	case 43:
		base = 36692;
		phit = 33;
		sab  = 9173;
		break;

	case 44:
		base = 43889;
		phit  = 35;
		sab   = 10975;
		break;

	case 45:
		base = 52482;
		phit = 37;
		sab  = 13121;
		break;

	case 46:
		base = 62742;
		phit = 40;
		sab  = 15685;
		break;

	case 47:
		base = 74992;
		phit = 42;
		sab  = 18748;
		break;

	case 48:
		base = 89618;
		phit = 45;
		sab  = 22405;
		break;

	case 49:
		base = 107084;
		phit = 47;
		sab  = 26771;
		break;

	case 50:
		base = 127942;
		phit = 50;
		sab  = 31985;
		break;

	case 51:
		base = 150000;
		phit = 53;
		sab  = 37500;
		break;

	case 52:
		base = 170000;
		phit = 55;
		sab  = 42500;
		break;

	case 53:
		base = 190000;
		phit = 57;
		sab  = 47500;
		break;

	case 54:
		base = 210000;
		phit = 59;
		sab  = 52500;
		break;

	case 55:
		base = 230000;
		phit = 61;
		sab  = 57500;
		break;

	case 56:
		base = 250000;
		phit = 63;
		sab  = 62500;
		break;

	case 57:
		base = 275000;
		phit = 65;
		sab  = 68750;
		break;

	case 58:
		base = 300000;
		phit = 67;
		sab  = 75000;
		break;

	case 59:
		base = 325000;
		phit = 69;
		sab  = 71250;
		break;

	default:
		base = 350000;
		phit = 70;
		sab  = 87500;
		break;
	}

	return(base + (phit * GET_HIT(mob)) + (sab * exp_flags));
}

void down_river(unsigned long localPulse) {
	struct char_data* ch, *tmp;
	struct obj_data* obj_object, *next_obj;
	int rd;
	int _or;
	char buf[80];
	struct room_data* rp;

	for(ch = character_list; ch; ch = tmp) {
		tmp = ch->next;
		if(!IS_NPC(ch)) {
			if(ch->in_room != NOWHERE) {
				if(real_roomp(ch->in_room)->sector_type == SECT_WATER_NOSWIM) {
					if((real_roomp(ch->in_room))->river_speed > 0) {
						if((localPulse % (real_roomp(ch->in_room))->river_speed)==0) {
							if((real_roomp(ch->in_room))->river_dir <= 5 &&
									(real_roomp(ch->in_room))->river_dir >= 0) {
								rd = (real_roomp(ch->in_room))->river_dir;
								for(obj_object = (real_roomp(ch->in_room))->contents;
										obj_object; obj_object = next_obj) {
									next_obj = obj_object->next_content;
									if((real_roomp(ch->in_room))->dir_option[rd]) {
										obj_from_room(obj_object);
										obj_to_room(obj_object,
													(real_roomp(ch->in_room))->dir_option[rd]->to_room);
									}
								}
								/*
								 * flyers don't get moved
								 */
								if(!IS_AFFECTED(ch,AFF_FLYING) && !MOUNTED(ch)) {
									rp = real_roomp(ch->in_room);
									if(rp && rp->dir_option[rd] &&
											rp->dir_option[rd]->to_room &&
											(EXIT(ch, rd)->to_room != NOWHERE)) {
										if(ch->specials.fighting) {
											stop_fighting(ch);
										}
										if(IS_IMMORTAL(ch) &&
												IS_SET(ch->specials.act, PLR_NOHASSLE)) {
											send_to_char("L'acqua ti scorre intorno.\n\r", ch);
										}
										else {
											snprintf(buf, sizeof(buf),
													"La corrente ti trascina %s...\n\r",
													dirsTo[ rd ]);
											send_to_char(buf,ch);
											if(RIDDEN(ch)) {
												send_to_char(buf,RIDDEN(ch));
											}

											_or = ch->in_room;
											char_from_room(ch);
											if(RIDDEN(ch)) {
												char_from_room(RIDDEN(ch));
												char_to_room(RIDDEN(ch),
															 (real_roomp(_or))->dir_option[rd]->to_room);
											}
											char_to_room(ch,
														 (real_roomp(_or))->dir_option[rd]->to_room);

											do_look(ch, "\0",15);
											if(RIDDEN(ch)) {
												do_look(RIDDEN(ch), "\0",15);
											}
										}
										if(IS_SET(RM_FLAGS(ch->in_room), DEATH) &&
												GetMaxLevel(ch) < IMMORTALE) {
											if(RIDDEN(ch)) {
												NailThisSucker(RIDDEN(ch));
											}
											NailThisSucker(ch);
										}
									}
								}
							}
						}
					}
				}
			}
		}
	}
}


void RoomSave(struct char_data* ch, long start, long end) {
	char fn[80], temp[2048], dots[500];
	int rstart, rend, i, j, k, x;
	struct extra_descr_data* exptr;
	FILE* fp;
	struct room_data*     rp;
	struct room_direction_data*   rdd;

	rstart = start;
	rend = end;

	if(((rstart <= -1) || (rend <= -1)) ||
			((rstart > WORLD_SIZE) || (rend > WORLD_SIZE))) {
		send_to_char("I don't know those room #s.  make sure they are all\n\r",ch);
		send_to_char("contiguous.\n\r",ch);
		return;
	}

	send_to_char("Saving\n",ch);
	dots[0] = '\0';

	for(i=rstart; i<=rend; i++) {
		rp = real_roomp(i);
		if(rp==nullptr) {
			continue;
		}

		snprintf(fn, sizeof(fn), "rooms/%d", i);

		if((fp = fopen(fn,"w")) == nullptr) {
			send_to_char("Can't write to disk now..try later \n\r",ch);
			return;
		}

		strncat(dots, ".", sizeof(dots) - strlen(dots) - 1);

		/*
		 * strip ^Ms from description
		 */
		x = 0;

		if(!rp->description) {
			CREATE(rp->description, char, 8);
			strcpy(rp->description, "Empty");
		}

		for(k = 0; k <= (long)strlen(rp->description); k++) {
			if(rp->description[k] != 13) {
				temp[x++] = rp->description[k];
			}
		}
		temp[x] = '\0';

		if(temp[0] == '\0') {
			snprintf(temp, sizeof(temp), "%s", "Empty");
		}

		fprintf(fp,"#%ld\n%s~\n%s~\n",rp->number,rp->name, temp);
		if(!rp->tele_targ) {
			fprintf(fp,"%ld %ld %ld",rp->zone, rp->room_flags, rp->sector_type);
		}
		else {
			if(!IS_SET(TELE_COUNT, rp->tele_mask)) {
				fprintf(fp, "%ld %ld -1 %d %d %d %ld", rp->zone, rp->room_flags,
						rp->tele_time, rp->tele_targ,
						rp->tele_mask, rp->sector_type);
			}
			else {
				fprintf(fp, "%ld %ld -1 %d %d %d %d %ld", rp->zone, rp->room_flags,
						rp->tele_time, rp->tele_targ,
						rp->tele_mask, rp->tele_cnt, rp->sector_type);
			}
		}
		if(rp->sector_type == SECT_WATER_NOSWIM) {
			fprintf(fp," %d %d",rp->river_speed,rp->river_dir);
		}

		if(rp->room_flags & TUNNEL) {
			fprintf(fp, " %d ", (int)rp->moblim);
		}

		fprintf(fp,"\n");

		for(j=0; j<6; j++) {
			rdd = rp->dir_option[j];
			if(rdd) {
				fprintf(fp,"D%d\n",j);

				if(rdd->general_description && *rdd->general_description) {
					if(strlen(rdd->general_description) > 0) {
						temp[0] = '\0';
						x = 0;

						for(k = 0; k <= (long)strlen(rdd->general_description); k++) {
							if(rdd->general_description[k] != 13) {
								temp[x++] = rdd->general_description[k];
							}
						}
						temp[x] = '\0';

						fprintf(fp,"%s~\n", temp);
					}
					else {
						fprintf(fp,"~\n");
					}
				}
				else {
					fprintf(fp,"~\n");
				}

				if(rdd->keyword) {
					if(strlen(rdd->keyword)>0) {
						fprintf(fp, "%s~\n",rdd->keyword);
					}
					else {
						fprintf(fp, "~\n");
					}
				}
				else {
					fprintf(fp, "~\n");
				}

				fprintf(fp,"%ld ", rdd->exit_info);
				fprintf(fp,"%ld ", rdd->key);
				fprintf(fp,"%ld ", rdd->to_room);
				fprintf(fp,"%ld", rdd->open_cmd);
				fprintf(fp,"\n");
			}
		}

		/*
		 * extra descriptions..
		 */

		for(exptr = rp->ex_description; exptr; exptr = exptr->next) {
			x = 0;

			if(exptr->description) {
				for(k = 0; k <= (long)strlen(exptr->description); k++) {
					if(exptr->description[k] != 13) {
						temp[x++] = exptr->description[k];
					}
				}
				temp[x] = '\0';

				fprintf(fp,"E\n%s~\n%s~\n", exptr->keyword, temp);
			}
		}

		fprintf(fp,"S\n");
		fclose(fp);
	}

	send_to_char(dots, ch);
	send_to_char("\n\rDone\n\r",ch);
}


void RoomLoad(struct char_data* ch, int start, int end) {
	FILE* fp;
	int vnum, found = TRUE;
	char buf[80];
	struct room_data* rp;


	send_to_char("Searching and loading rooms\n\r",ch);

	for(vnum=start; vnum<=end; vnum++) {

		snprintf(buf, sizeof(buf), "rooms/%d", vnum);
		if((fp = fopen(buf,"r")) == nullptr) {
			found = FALSE;
			send_to_char(".",ch);
			continue;
		}
		fscanf(fp,"#%*d\n");
		if((rp=real_roomp(vnum)) == 0) {   /* empty room */
			rp = static_cast<struct room_data*>(malloc(sizeof(struct room_data)));
			if(rp)
#ifdef CYGWIN
				bzero(reinterpret_cast<char*>(rp), sizeof(struct room_data));
#else
				bzero(rp, sizeof(struct room_data));
#endif
#if HASH
			/* this still does not work and needs work by someone */
			room_enter(&room_db, vnum, rp);
#else
			room_enter(room_db, vnum, rp);
#endif
			send_to_char("+",ch);
		}
		else {
			if(rp->people) {
				act("$n reaches down and scrambles reality.", FALSE, ch, nullptr,
					rp->people, TO_ROOM);
			}
			cleanout_room(rp);
			send_to_char("-",ch);
		}

		rp->number = vnum;
		load_one_room(fp, rp);
		fclose(fp);
	}

	if(!found) {
		send_to_char("\n\rThe room number(s) that you specified could not all be found.\n\r",ch);
	}
	else {
		send_to_char("\n\rDone.\n\r",ch);
	}

}



void fake_setup_dir(FILE* fl, long room, int dir) {
	int tmp;
	char* temp;

	temp = fread_string(fl); /* descr */
	if(temp) {
		free(temp);
	}
	temp = fread_string(fl); /* key */
	if(temp) {
		free(temp);
	}

	fscanf(fl, " %d ", &tmp);
	fscanf(fl, " %d ", &tmp);
	fscanf(fl, " %d ", &tmp);
}


int IsHumanoid(struct char_data* ch) {
	/* these are all very arbitrary */

	switch(GET_RACE(ch)) {
	case RACE_HUMAN:
	case RACE_GNOME:
	case RACE_DEEP_GNOME:
	case RACE_ELVEN:
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
	case RACE_SEA_ELF:
	case RACE_DWARF:
	case RACE_DARK_DWARF:
	case RACE_HALFLING:
	case RACE_ORC:
	case RACE_LYCANTH:
	case RACE_UNDEAD:
	case RACE_UNDEAD_VAMPIRE :
	case RACE_UNDEAD_LICH    :
	case RACE_UNDEAD_WIGHT   :
	case RACE_UNDEAD_GHAST   :
	case RACE_UNDEAD_SPECTRE :
	case RACE_UNDEAD_ZOMBIE  :
	case RACE_UNDEAD_SKELETON :
	case RACE_UNDEAD_GHOUL    :
	case RACE_GIANT:
	case RACE_GIANT_HILL   :
	case RACE_GIANT_FROST  :
	case RACE_GIANT_FIRE   :
	case RACE_GIANT_CLOUD  :
	case RACE_GIANT_STORM  :
	case RACE_GIANT_STONE  :
	case RACE_GOBLIN:
	case RACE_DEVIL:
	case RACE_TROLL:
	case RACE_VEGMAN:
	case RACE_MFLAYER:
	case RACE_ENFAN:
	case RACE_PATRYN:
	case RACE_SARTAN:
	case RACE_ROO:
	case RACE_SMURF:
	case RACE_TROGMAN:
	case RACE_LIZARDMAN:
	case RACE_SKEXIE:
	case RACE_TYTAN:
	case RACE_DARK_ELF:
	case RACE_GOLEM:
	case RACE_DEMON:
	case RACE_DRAAGDIM:
	case RACE_ASTRAL:
	case RACE_GOD:
	case RACE_HALF_ELVEN:
	case RACE_HALF_ORC:
	case RACE_HALF_OGRE:
	case RACE_HALF_GIANT:
	case RACE_GNOLL:
		return(TRUE);
		break;

	default:
		return(FALSE);
		break;
	}

}

int IsRideable(struct char_data* ch) {
	if(IS_NPC(ch) && !IS_PC(ch)) {
		switch(GET_RACE(ch)) {
		case RACE_HORSE:
		case RACE_DRAGON:
		case RACE_DRAGON_RED    :
		case RACE_DRAGON_BLACK  :
		case RACE_DRAGON_GREEN  :
		case RACE_DRAGON_WHITE  :
		case RACE_DRAGON_BLUE   :
		case RACE_DRAGON_SILVER :
		case RACE_DRAGON_GOLD   :
		case RACE_DRAGON_BRONZE :
		case RACE_DRAGON_COPPER :
		case RACE_DRAGON_BRASS  :
			return(TRUE);
			break;
		default:
			return(FALSE);
			break;
		}
	}
	else {
		return(FALSE);
	}
}

int IsAnimal(struct char_data* ch) {

	switch(GET_RACE(ch)) {
	case RACE_PREDATOR:
	case RACE_FISH:
	case RACE_BIRD:
	case RACE_HERBIV:
	case RACE_REPTILE:
	case RACE_LABRAT:
	case RACE_ROO:
	case RACE_INSECT:
	case RACE_ARACHNID:
		return(TRUE);
		break;
	default:
		return(FALSE);
		break;
	}

}

int IsVeggie(struct char_data* ch) {

	switch(GET_RACE(ch)) {
	case RACE_PARASITE:
	case RACE_SLIME:
	case RACE_TREE:
	case RACE_VEGGIE:
	case RACE_VEGMAN:
		return(TRUE);
		break;
	default:
		return(FALSE);
		break;
	}

}

int IsUndead(struct char_data* ch) {

	switch(GET_RACE(ch)) {
	case RACE_UNDEAD:
	case RACE_GHOST:
	case RACE_UNDEAD_VAMPIRE :
	case RACE_UNDEAD_LICH    :
	case RACE_UNDEAD_WIGHT   :
	case RACE_UNDEAD_GHAST   :
	case RACE_UNDEAD_SPECTRE :
	case RACE_UNDEAD_ZOMBIE  :
	case RACE_UNDEAD_SKELETON :
	case RACE_UNDEAD_GHOUL    :

		return(TRUE);
		break;
	default:
		return(FALSE);
		break;
	}

}

int IsLycanthrope(struct char_data* ch) {
	switch(GET_RACE(ch)) {
	case RACE_LYCANTH:
		return(TRUE);
		break;
	default:
		return(FALSE);
		break;
	}

}

int IsDiabolic(struct char_data* ch) {

	switch(GET_RACE(ch)) {
	case RACE_DEMON:
	case RACE_DEVIL:
		return(TRUE);
		break;
	default:
		return(FALSE);
		break;
	}

}

int IsReptile(struct char_data* ch) {
	switch(GET_RACE(ch)) {
	case RACE_REPTILE:
	case RACE_DRAGON:
	case RACE_DRAGON_RED    :
	case RACE_DRAGON_BLACK  :
	case RACE_DRAGON_GREEN  :
	case RACE_DRAGON_WHITE  :
	case RACE_DRAGON_BLUE   :
	case RACE_DRAGON_SILVER :
	case RACE_DRAGON_GOLD   :
	case RACE_DRAGON_BRONZE :
	case RACE_DRAGON_COPPER :
	case RACE_DRAGON_BRASS  :
	case RACE_DINOSAUR:
	case RACE_SNAKE:
	case RACE_TROGMAN:
	case RACE_LIZARDMAN:
	case RACE_SKEXIE:
		return(TRUE);
		break;
	default:
		return(FALSE);
		break;
	}
}

int HasHands(struct char_data* ch) {

	if(IsHumanoid(ch)) {
		return(TRUE);
	}
	if(IsUndead(ch)) {
		return(TRUE);
	}
	if(IsLycanthrope(ch)) {
		return(TRUE);
	}
	if(IsDiabolic(ch)) {
		return(TRUE);
	}
	if(GET_RACE(ch) == RACE_GOLEM) {
		return(TRUE);
	}
	return(FALSE);
}

int IsPerson(struct char_data* ch) {

	switch(GET_RACE(ch)) {
	case RACE_HUMAN:
	case RACE_ELVEN:
	case RACE_DARK_ELF:
	case RACE_DWARF:
	case RACE_DARK_DWARF:
	case RACE_HALFLING:
	case RACE_GNOME:
	case RACE_DEEP_GNOME:
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
	case RACE_SEA_ELF:
	case RACE_GOBLIN:
	case RACE_ORC:
	case RACE_TROLL:
		return(TRUE);
		break;

	default:
		return(FALSE);
		break;

	}
}

int IsGiantish(struct char_data* ch) {
	switch(GET_RACE(ch)) {
	case RACE_ENFAN:
	case RACE_GOBLIN:  /* giantish for con's only... */
	case RACE_ORC:

	case RACE_GIANT:
	case RACE_GIANT_HILL   :
	case RACE_GIANT_FROST  :
	case RACE_GIANT_FIRE   :
	case RACE_GIANT_CLOUD  :
	case RACE_GIANT_STORM  :
	case RACE_GIANT_STONE  :
	case RACE_TYTAN:
	case RACE_TROLL:
	case RACE_DRAAGDIM:

	case RACE_HALF_ORC:
	case RACE_HALF_OGRE:
	case RACE_HALF_GIANT:
		return(TRUE);
	default:
		return(FALSE);
		break;
	}
}

int IsSmall(struct char_data* ch) {
	switch(GET_RACE(ch)) {
	case RACE_SMURF:
	case RACE_GNOME:
	case RACE_HALFLING:
	case RACE_GOBLIN:
	case RACE_ENFAN:
	case RACE_DEEP_GNOME:
		return(TRUE);
	default:
		return(FALSE);
	}
}

int IsGiant(struct char_data* ch) {
	switch(GET_RACE(ch)) {
	case RACE_GIANT:
	case RACE_GIANT_HILL   :
	case RACE_GIANT_FROST  :
	case RACE_GIANT_FIRE   :
	case RACE_GIANT_CLOUD  :
	case RACE_GIANT_STORM  :
	case RACE_GIANT_STONE  :
	case RACE_HALF_GIANT        :
	case RACE_TYTAN:
	case RACE_GOD:
		return(TRUE);
	case RACE_TROLL:
		return((number(1,100)>20));
	default:
		/*if (IS_SET(ch->specials.act, ACT_HUGE))
		  return(TRUE);
		else*/
		return(FALSE);
	}
}

int IsExtraPlanar(struct char_data* ch) {
	switch(GET_RACE(ch)) {
	case RACE_DEMON:
	case RACE_DEVIL:
	case RACE_PLANAR:
	case RACE_ELEMENT:
	case RACE_ASTRAL:
	case RACE_GOD:
		return(TRUE);
		break;
	default:
		return(FALSE);
		break;
	}
}

int IsOther(struct char_data* ch) {

	switch(GET_RACE(ch)) {
	case RACE_MFLAYER:
	case RACE_SPECIAL:
	case RACE_GOLEM:
	case RACE_ELEMENT:
	case RACE_PLANAR:
	case RACE_LYCANTH:
		return(TRUE);
	default:
		return(FALSE);
		break;
	}
}

int IsGodly(struct char_data* ch) {
	if(GET_RACE(ch) == RACE_GOD) {
		return(TRUE);
	}
	if(GET_RACE(ch) == RACE_DEMON || GET_RACE(ch) == RACE_DEVIL)
		if(GetMaxLevel(ch) >= 45) {
			return(TRUE);
		}

	return FALSE;
}


int IsDragon(struct char_data* ch) {
	switch(GET_RACE(ch)) {
	case RACE_DRAGON:
	case RACE_DRAGON_RED    :
	case RACE_DRAGON_BLACK  :
	case RACE_DRAGON_GREEN  :
	case RACE_DRAGON_WHITE  :
	case RACE_DRAGON_BLUE   :
	case RACE_DRAGON_SILVER :
	case RACE_DRAGON_GOLD   :
	case RACE_DRAGON_BRONZE :
	case RACE_DRAGON_COPPER :
	case RACE_DRAGON_BRASS  :
		return(TRUE);
		break;
	default:
		return(FALSE);
		break;
	}
}

void SetHunting(struct char_data* ch, struct char_data* tch) {
	int persist, dist;

#if NOTRACK
	return;
#endif

	if(!ch || !tch) {
		mudlog(LOG_SYSERR, "!ch || !tch in SetHunting");
		return;
	}

	/* Dei Olimpo: restano in sala, non inseguono dopo flee. */
	if(IS_NPC(ch) && ch->nr >= 0
			&& is_olympian_god_vnum(mob_index[ch->nr].iVNum)) {
		return;
	}

	persist =  GetMaxLevel(ch);
	persist *= (int) GET_ALIGNMENT(ch) / 100;

	if(persist < 0) {
		persist = -persist;
	}

	dist = GET_ALIGNMENT(tch) - GET_ALIGNMENT(ch);
	dist = (dist > 0) ? dist : -dist;
	if(Hates(ch, tch)) {
		dist *=2;
	}

	SET_BIT(ch->specials.act, ACT_HUNTING);
	ch->specials.hunting = tch;
	ch->hunt_dist = dist;
	ch->persist = persist;
	ch->old_room = ch->in_room;
#if 0
	if(GetMaxLevel(tch) >= IMMORTAL) {
		snprintf(buf, sizeof(buf), ">>%s is hunting you from %s\n\r",
				(ch->player.short_descr[0]?ch->player.short_descr:"(null)"),
				(real_roomp(ch->in_room)->name[0]?real_roomp(ch->in_room)->name:"(null)"));
		send_to_char(buf, tch);
	}
#endif

}


void CallForGuard(struct char_data* ch, struct char_data* vict, int lev,
				  int area) {
	struct char_data* i;
	int type1, type2;

	switch(area) {
	case MIDGAARD:
		type1 = 3060;
		type2 = 3069;
		break;
	case NEWTHALOS:
		type1 = 3661;
		type2 = 3682;
		break;
	case TROGCAVES:
		type1 = 21114;
		type2 = 21118;
		break;
	case OUTPOST:
		type1 = 21138;
		type2 = 21139;
		break;

	case PRYDAIN:
		type1 = 6606;
		type2 = 6614;
		break;

	default:
		type1 = 3060;
		type2 = 3069;
		break;
	}


	if(lev == 0) {
		lev = 3;
	}

	for(i = character_list; i && lev>0; i = i->next) {
		if(IS_MOB(i) && i != ch) {
			if(!i->specials.fighting) {
				if(mob_index[i->nr].iVNum == type1) {
					if(number(1,6) == 1) {
						if(!IS_SET(i->specials.act, ACT_HUNTING)) {
							if(vict) {
								SetHunting(i, vict);
								lev--;
							}
						}
					}
				}
				else if(mob_index[i->nr].iVNum == type2) {
					if(number(1,6) == 1) {
						if(!IS_SET(i->specials.act, ACT_HUNTING)) {
							if(vict) {
								SetHunting(i, vict);
								lev-=2;
							}
						}
					}
				}
			}
		}
	}
}

void CallForMobs(struct char_data* pChar, struct char_data* pVict,
				 int iLevel, int iMobToCall) {
	struct char_data* pMobToCall;


	for(pMobToCall = character_list; pMobToCall && iLevel > 0;
			pMobToCall = pMobToCall->next) {
		if(IS_MOB(pMobToCall) && pMobToCall != pChar) {
			if(!pMobToCall->specials.fighting) {
				if(mob_index[pMobToCall->nr].iVNum == iMobToCall) {
					if(number(1, 3) == 1) {
						if(!IS_SET(pMobToCall->specials.act, ACT_HUNTING)) {
							if(pVict) {
								SetHunting(pMobToCall, pVict);
								iLevel--;
							}
						}
					}
				}
			}
		}
	}
}

int StandUp(struct char_data* ch) {
	if(GET_POS(ch) < POSITION_FIGHTING &&
			GET_POS(ch) > POSITION_STUNNED && !ch->desc) {
		if(ch->points.hit > (ch->points.max_hit / 2)) {
			act("$n si alza velocemente.", 1, ch,0,0,TO_ROOM);
		}
		else if(ch->points.hit > (ch->points.max_hit / 6)) {
			act("$n si alza lentamente.", 1, ch,0,0,TO_ROOM);
		}
		else {
			act("$n si alza con fatica.", 1, ch,0,0,TO_ROOM);
		}
		GET_POS(ch) = POSITION_STANDING;
		return TRUE;
	}
	return FALSE;
}


void MakeNiftyAttack(struct char_data* ch) {
	int num;


	if(!ch->skills) {
		SpaceForSkills(ch);
		return;
	}

	if(!ch || !ch->skills) {
		mudlog(LOG_SYSERR, "!ch or !ch->skills in MakeNiftyAttack() in "
			   "MakeNiftyAttack (utility.c)");
		return;
	}
	if(!ch->specials.fighting) {
		return;
	}

	num = number(1,4);
	if(num <= 2) {
		if(!ch->skills[SKILL_BASH].learned) {
			ch->skills[SKILL_BASH].learned = 10 + GetMaxLevel(ch)*4;
		}
		do_bash(ch, GET_NAME(ch->specials.fighting), 0);
	}
	else if(num == 3) {
		if(ch->specials.fighting->equipment[WIELD]) {
			if(!ch->skills[SKILL_DISARM].learned) {
				ch->skills[SKILL_DISARM].learned = 10 + GetMaxLevel(ch)*4;
			}
			do_disarm(ch, GET_NAME(ch->specials.fighting), 0);
		}
		else {
			if(!ch->skills[SKILL_KICK].learned) {
				ch->skills[SKILL_KICK].learned = 10 + GetMaxLevel(ch)*4;
			}
			do_kick(ch, GET_NAME(ch->specials.fighting), 0);
		}
	}
	else {
		if(!ch->skills[SKILL_KICK].learned) {
			ch->skills[SKILL_KICK].learned = 10 + GetMaxLevel(ch)*4;
		}
		do_kick(ch, GET_NAME(ch->specials.fighting), 0);
	}

}


void FighterMove(struct char_data* ch) {
	struct char_data* pFriend;

	if(!ch->skills) {
		SET_BIT(ch->player.iClass, CLASS_WARRIOR);
		SpaceForSkills(ch);
	}

	if(ch->specials.fighting) {
		pFriend = ch->specials.fighting->specials.fighting;
		if(pFriend == nullptr || pFriend == ch) {
			MakeNiftyAttack(ch);
		}
		else {
			/* rescue on a 1 or 2, other on a 3 or 4 */
			if((IS_AFFECTED(ch, AFF_CHARM) && ch->master == pFriend &&
					GET_MAX_HIT(ch) / 4 < GET_HIT(ch) &&
					GET_MAX_HIT(ch->master) / 2 > GET_HIT(ch->master)) ||
					(GET_RACE(pFriend) == GET_RACE(ch) &&
					 GET_HIT(pFriend) < GET_HIT(ch))) {
				if(!ch->skills[SKILL_RESCUE].learned) {
					ch->skills[SKILL_RESCUE].learned = GetMaxLevel(ch)*3+30;
				}
				do_rescue(ch, GET_NAME(pFriend), 0);
			}
			else {
				MakeNiftyAttack(ch);
			}
		}
	}
	else {
		return;
	}
}



void MonkMove(struct char_data* ch) {

	if(!ch->skills) {
		SpaceForSkills(ch);
		ch->skills[SKILL_DODGE].learned = GetMaxLevel(ch)+50;
		SET_BIT(ch->player.iClass, CLASS_MONK);
	}

	if(!ch->specials.fighting) {
		return;
	}

	if(GET_POS(ch) < POSITION_FIGHTING) {
		if(!ch->skills[SKILL_SPRING_LEAP].learned) {
			ch->skills[SKILL_SPRING_LEAP].learned = (GetMaxLevel(ch)*3)/2+25;
		}
		do_springleap(ch, GET_NAME(ch->specials.fighting), 0);
		return;
	}
	else {
		char buf[100];

		/* Commented out as a temporary fix to monks fleeing challenges. */
		/* Was easier than rooting around in the spec_proc for the monk */
		/* challenge for it, which is proobably what should be done. */
		/* jdb - was commented back in with the change to use
		   command_interpreter */

		if(GET_HIT(ch) < GET_MAX_HIT(ch)/20) {
			if(!ch->skills[SKILL_RETREAT].learned) {
				ch->skills[SKILL_RETREAT].learned = GetMaxLevel(ch)*2+10;
			}
			snprintf(buf, sizeof(buf), "%s", "flee");
			command_interpreter(ch, buf);
			return;
		}
		else {
			if(GetMaxLevel(ch)>30 && !number(0,4)) {
				if(GetMaxLevel(ch->specials.fighting) <= GetMaxLevel(ch)) {
					if(GET_MAX_HIT(ch->specials.fighting) < 2*GET_MAX_HIT(ch)) {
						if((!affected_by_spell(ch->specials.fighting, SKILL_QUIV_PALM)) &&
								(!affected_by_spell(ch, SKILL_QUIV_PALM)) &&
								ch->in_room == 551) {
							if(ch->specials.fighting->skills[SKILL_QUIV_PALM].learned &&
									ch->in_room == 551) {
								if(!ch->skills[SKILL_QUIV_PALM].learned && ch->in_room == 551) {
									ch->skills[SKILL_QUIV_PALM].learned = GetMaxLevel(ch)*2-5;
								}
								do_quivering_palm(ch, GET_NAME(ch->specials.fighting), 0);
								return;
							}
						}
					}
				}
			}
			if(ch->specials.fighting->equipment[WIELD]) {
				if(!ch->skills[SKILL_DISARM].learned) {
					ch->skills[SKILL_DISARM].learned = (GetMaxLevel(ch)*3)/2+25;
				}
				do_disarm(ch, GET_NAME(ch->specials.fighting), 0);
				return;
			}
			if(!ch->skills[SKILL_KICK].learned) {
				ch->skills[SKILL_KICK].learned = (GetMaxLevel(ch)*3)/2+25;
			}
			do_kick(ch, GET_NAME(ch->specials.fighting), 0);
		}
	}
}

void DevelopHatred(struct char_data* ch, struct char_data* v) {
	int diff, patience, var;

	if(Hates(ch, v)) {
		return;
	}

	if(ch == v) {
		return;
	}

	diff = GET_ALIGNMENT(ch) - GET_ALIGNMENT(v);
	if(diff < 0) {
		diff = -diff;
	}

	diff /= 20;

	if(GET_MAX_HIT(ch)) {
		patience = (100 * GET_HIT(ch)) / GET_MAX_HIT(ch);
	}
	else {
		patience = 10;
	}

	var = number(1,40) - 20;

	if(patience+var < diff) {
		AddHated(ch, v);
	}

}

int HasObject(struct char_data* ch, int ob_num) {
	int j, found;
	struct obj_data* i;

	/*
	 * equipment too
	 */

	found = 0;

	for(j=0; j<MAX_WEAR; j++)
		if(ch->equipment[j]) {
			found += RecCompObjNum(ch->equipment[j], ob_num);
		}

	if(found > 0) {
		return(TRUE);
	}

	/* carrying  */
	for(i = ch->carrying; i; i = i->next_content) {
		found += RecCompObjNum(i, ob_num);
	}

	if(found > 0) {
		return(TRUE);
	}
	else {
		return(FALSE);
	}
}


int room_of_object(struct obj_data* obj) {
	if(obj->in_room != NOWHERE) {
		return obj->in_room;
	}
	else if(obj->carried_by) {
		return obj->carried_by->in_room;
	}
	else if(obj->equipped_by) {
		return obj->equipped_by->in_room;
	}
	else if(obj->in_obj) {
		return room_of_object(obj->in_obj);
	}
	else {
		return NOWHERE;
	}
}

struct char_data* char_holding(struct obj_data* obj) {
	if(obj->in_room != NOWHERE) {
		return nullptr;
	}
	else if(obj->carried_by) {
		return obj->carried_by;
	}
	else if(obj->equipped_by) {
		return obj->equipped_by;
	}
	else if(obj->in_obj) {
		return char_holding(obj->in_obj);
	}
	else {
		return nullptr;
	}
}


int RecCompObjNum(struct obj_data* o, int obj_num) {

	int total=0;
	struct obj_data* i;

	if(o->item_number >= 0 && obj_index[o->item_number].iVNum == obj_num) {
		total = 1;
	}

	if(ITEM_TYPE(o) == ITEM_CONTAINER) {
		for(i = o->contains; i; i = i->next_content) {
			total += RecCompObjNum(i, obj_num);
		}
	}
	return(total);

}

void RestoreChar(struct char_data* ch) {

	GET_MANA(ch) = GET_MAX_MANA(ch);
	GET_HIT(ch) = GET_MAX_HIT(ch);
	GET_MOVE(ch) = GET_MAX_MOVE(ch);
	if(GetMaxLevel(ch) < IMMORTALE) {
		GET_COND(ch,THIRST) = 24;
		GET_COND(ch,FULL) = 24;
	}
	else {
		GET_COND(ch,THIRST) = -1;
		GET_COND(ch,FULL) = -1;
	}

}


void RemAllAffects(struct char_data* ch) {
	spell_dispel_magic(MAESTRO_DEI_CREATORI,ch,ch,0);

}

bool wants_italian_labels(const struct char_data* ch) {
	return ch != nullptr && IS_PC(ch) &&
		   IS_SET(ch->player.user_flags, SHOW_LABELS_IT);
}

bool wants_short_en_phys_labels(const struct char_data* ch) {
	/* Solo con labels EN: account storico che preferisce i token corti. */
	if(ch == nullptr || !IS_PC(ch) || wants_italian_labels(ch) ||
	   ch->desc == nullptr) {
		return false;
	}
	const std::string& email = ch->desc->AccountData.email;
	return strcasecmp(email.c_str(), "wizmorgan@gmail.com") == 0;
}

namespace {

/* Copia di immunity_names con BLUNT/PIERCE/SLASH (eccezione account EN). */
const char* immunity_names_short_phys[] = {
	"FIRE",
	"COLD",
	"LIGHTNING",
	"FORCE",
	"BLUNT",
	"PIERCE",
	"SLASH",
	"ACID",
	"POISON",
	"NECROTIC",
	"SLEEP",
	"CHARM",
	"HOLD",
	"NON-MAGIC",
	"+1",
	"+2",
	"+3",
	"+4",
	"RADIANT",
	"PSYCHIC",
	"THUNDER",
	"\n"
};

} // namespace

const char** immunity_names_for(const struct char_data* ch) {
	if(wants_italian_labels(ch)) {
		return immunity_names_ita;
	}
	if(wants_short_en_phys_labels(ch)) {
		return immunity_names_short_phys;
	}
	return immunity_names;
}

const char** item_types_for(const struct char_data* ch) {
	return wants_italian_labels(ch) ? item_types_ita : item_types;
}

const char** wear_bits_for(const struct char_data* ch) {
	return wants_italian_labels(ch) ? wear_bits_ita : wear_bits;
}

const char** extra_bits_for(const struct char_data* ch) {
	return wants_italian_labels(ch) ? extra_bits_ita : extra_bits;
}

const char** extra_bits2_for(const struct char_data* ch) {
	return wants_italian_labels(ch) ? extra_bits2_ita : extra_bits2;
}

const char** apply_types_for(const struct char_data* ch) {
	return wants_italian_labels(ch) ? apply_types_ita : apply_types;
}

const char** affected_bits_for(const struct char_data* ch) {
	return wants_italian_labels(ch) ? affected_bits_ita : affected_bits;
}

const char** affected_bits2_for(const struct char_data* ch) {
	return wants_italian_labels(ch) ? affected_bits2_ita : affected_bits2;
}

const char** spells_for(const struct char_data* ch) {
	return wants_italian_labels(ch) ? spells_ita : spells;
}

int CheckForBlockedMove
(struct char_data* ch, int cmd, const char* arg, int room, int dir, int iClass) {

	char buf[256], buf2[256];

	if(cmd>6 || cmd<1) {
		return(FALSE);
	}

	snprintf(buf, sizeof(buf), "%s", "The guard humiliates you, and block your way.\n\r");
	snprintf(buf2, sizeof(buf2), "%s", "The guard humiliates $n, and blocks $s way.");

	if((IS_NPC(ch) && (IS_POLICE(ch))) || (GetMaxLevel(ch) >= DIO) ||
			(IS_AFFECTED(ch, AFF_SNEAK))) {
		return(FALSE);
	}


	if((ch->in_room == room) && (cmd == dir+1)) {
		if(!HasClass(ch,iClass))  {
			act(buf2, FALSE, ch, 0, 0, TO_ROOM);
			send_to_char(buf, ch);
			return TRUE;
		}
	}
	return FALSE;

}


void TeleportPulseStuff(unsigned long localPulse) {
	struct char_data* ch;
	struct char_data* next;
	int tick, tm;
	struct room_data* rp, *dest;
	struct obj_data* obj_object, *temp_obj;
	struct room_data* apTeleportRoom[ 1000 ];
	int iMaxTeleportRoom = 0;

	tm = localPulse % PULSE_MOBILE;    /* this is dependent on P_M = 3*P_T */

	if(tm == 0) {
		tick = 0;
	}
	else if(tm == PULSE_TELEPORT) {
		tick = 1;
	}
	else if(tm == PULSE_TELEPORT*2) {
		tick = 2;
	}
	else {
		mudlog(LOG_SYSERR,
			   "TeleportPulseStuff called with pulse not %% of PULSE_MOBILE.");
		tick = 3;
	}

	/* i mob identici che vagano insieme in questo giro diventano una riga
	 * contata ("Tre lamie vanno a sud."), vedi act.move.cpp */
	begin_mob_move_batch();
	for(ch = character_list; ch; ch = next) {
		next = ch->next;
		if(IS_NPC(ch)) {
			if(ch->specials.tick == tick && !ch->specials.fighting &&
					!ch->specials.tick_to_lag) {
				mobile_activity(ch);
			}
		}
	}
	end_mob_move_batch();

	/* Non posso tenere uniti i due loop, perche' dopo mobile_activity ch
	 * potrebbe non essere piu' valido */
	for(ch = character_list; ch; ch = next) {
		next = ch->next;
		rp = real_roomp(ch->in_room);
		if(rp &&
				rp->tele_targ > 0 &&
				rp->tele_targ != rp->number &&
				rp->tele_time > 0 &&
				(localPulse % rp->tele_time)==0) {
			if(IS_SET(rp->tele_mask, TELE_COUNT) && rp->tele_cnt > 0) {
				ch->nTeleCount--;
				if(ch->nTeleCount) {
					continue;
				}
			}

			dest = real_roomp(rp->tele_targ);
			if(!dest) {
				mudlog(LOG_ERROR, "invalid tele_targ of room %ld", ch->in_room);
				continue;
			}

			/* Qui c'e' un problema: Se la stanza di destinazione e' un altra
			 * Teleport e c'e' un personaggio non ancora incontrato nel loop, ma
			 * che deve essere trasportato, gli oggetti viaggeranno anche con
			 * l'altro personaggio. */
			obj_object = rp->contents;
			while(obj_object) {
				temp_obj = obj_object->next_content;
				obj_from_room(obj_object);
				obj_to_room(obj_object, rp->tele_targ);
				obj_object = temp_obj;
			}

			char_from_room(ch);   /* the list of people in the room has changed */
			char_to_room(ch, rp->tele_targ);

			if(IS_SET(TELE_LOOK, rp->tele_mask) && IS_PC(ch)) {
				do_look(ch, "\0", 0);
			}

			if(IS_SET(dest->room_flags, DEATH) && !IS_IMMORTAL(ch)) {
				if(!IS_PC(ch)) {
					mudlog(LOG_ERROR, "%s hit a death trap.", ch->player.short_descr);
				}
				NailThisSucker(ch);
				continue;
			}
			if(dest->sector_type == SECT_AIR) {
				check_falling(ch);
			}

			apTeleportRoom[ iMaxTeleportRoom ] = rp;
			iMaxTeleportRoom++;
		}
	}

	while(iMaxTeleportRoom) {
		iMaxTeleportRoom--;
		rp = apTeleportRoom[ iMaxTeleportRoom ];

		if(IS_SET(TELE_RANDOM, rp->tele_mask)) {
			rp->tele_time = number(1, 10) * PULSE_TELEPORT;
		}
	}
}

void RiverPulseStuff(unsigned long localPulse) {
	struct descriptor_data* i;
	struct char_data* ch;
	struct char_data* tmp;
	struct obj_data* obj_object;
	struct obj_data* next_obj;
	int rd, _or;
	char buf[80], buffer[100];
	struct room_data* rp;

	for(i = descriptor_list; i; i=i->next) {
		if(!i->connected) {
			ch = i->character;

			if(IS_PC(ch) || RIDDEN(ch)) {
				if(ch->in_room != NOWHERE) {
					if((real_roomp(ch->in_room)->sector_type == SECT_WATER_NOSWIM) ||
							(real_roomp(ch->in_room)->sector_type == SECT_UNDERWATER)) {

						if((real_roomp(ch->in_room))->river_speed > 0) {
							if((localPulse % (real_roomp(ch->in_room))->river_speed)==0) {
								if(((real_roomp(ch->in_room))->river_dir<=5)&&
										((real_roomp(ch->in_room))->river_dir>=0)) {
									rd = (real_roomp(ch->in_room))->river_dir;
									for(obj_object = (real_roomp(ch->in_room))->contents;
											obj_object; obj_object = next_obj) {
										next_obj = obj_object->next_content;
										if((real_roomp(ch->in_room))->dir_option[rd]) {
											obj_from_room(obj_object);
											obj_to_room(obj_object,
														(real_roomp(ch->in_room))->dir_option[rd]->to_room);
										}
									}
									/*
									 * flyers dont get moved
									 */
									if(IS_IMMORTAL(ch) &&
											IS_SET(ch->specials.act, PLR_NOHASSLE)) {
										send_to_char("The waters swirl and eddy about you.\n\r",
													 ch);
									}
									else {
										if(!IS_AFFECTED(ch,AFF_FLYING) ||
												(real_roomp(ch->in_room)->sector_type ==
												 SECT_UNDERWATER)) {
											if(!MOUNTED(ch)) {
												rp = real_roomp(ch->in_room);
												if(rp && rp->dir_option[rd] &&
														rp->dir_option[rd]->to_room &&
														(EXIT(ch, rd)->to_room != NOWHERE)) {
													if(ch->specials.fighting) {
														stop_fighting(ch);
													}
													snprintf(buf, sizeof(buf), "La corrente ti porta %s...\n\r",
															dirsTo[ rd ]);
													send_to_char(buf,ch);
													if(RIDDEN(ch)) {
														send_to_char(buf,RIDDEN(ch));
													}
													_or = ch->in_room;
													char_from_room(ch);
													if(RIDDEN(ch)) {
														char_from_room(RIDDEN(ch));
														char_to_room(RIDDEN(ch),
																	 (real_roomp(_or))->dir_option[rd]->to_room);
													}
													char_to_room(ch,
																 (real_roomp(_or))->dir_option[rd]->to_room);
													do_look(ch, "\0",15);
													if(RIDDEN(ch)) {
														do_look(RIDDEN(ch), "\0",15);
													}


													if(IS_SET(RM_FLAGS(ch->in_room), DEATH) &&
															GetMaxLevel(ch) < IMMORTALE) {
														NailThisSucker(ch);
														if(RIDDEN(ch)) {
															NailThisSucker(RIDDEN(ch));
														}
													}
												}
											}
										}
									}                /* end of else for is_immort() */
								}
							}
						}
					}
				}
			}
		}
	} /* end for descriptor */



	if(!number(0,4)) {
		for(ch = character_list; ch; ch = tmp) {
			tmp = ch->next;

			/*
			 *   mobiles
			 */
			if(!IS_PC(ch) && !ch->specials.fighting && ch->player.sounds &&
					number(0,5) == 0) {
				if(ch->specials.default_pos > POSITION_SLEEPING) {
					if(GET_POS(ch) > POSITION_SLEEPING) {
						/*
						 *  Make the sound;
						 */
						MakeNoise(ch->in_room, ch->player.sounds,
								  ch->player.distant_snds);
					}
					else if(GET_POS(ch) == POSITION_SLEEPING) {
						/*
						 * snore
						 */
						snprintf(buffer, sizeof(buffer), "%s russa sonoramente.\n\r",
								ch->player.short_descr);
						MakeNoise(ch->in_room, buffer,
								  "Qualcuno russa sonoramente qui vicino.\n\r");
					}
				}
				else if(GET_POS(ch) == ch->specials.default_pos) {
					/*
					* Make the sound
					*/
					MakeNoise(ch->in_room, ch->player.sounds, ch->player.distant_snds);
				}
			}
		}
	}

	struct obj_data* pObj, *pNextObj;
	for(pObj = object_list; pObj ; pObj = pNextObj) {
		pNextObj = pObj->next; /* Next in object list */

		/* Sound objects */
		if(ITEM_TYPE(pObj) == ITEM_AUDIO) {
			if((pObj->obj_flags.value[0] &&
					(localPulse % pObj->obj_flags.value[0]) == 0) && !number(0, 2)) {
				long lRoom = RecGetObjRoom(pObj);

				/* broadcast to room */

				if(pObj->action_description) {
					MakeNoise(lRoom, pObj->action_description,
							  pObj->action_description);
				}
			}
		}
		else {
			if(pObj->item_number >= 0 && obj_index[ pObj->item_number ].func) {
				(*obj_index[ pObj->item_number].func)(nullptr, localPulse, nullptr, pObj,
													  EVENT_TICK);
			}
		}
	}
}

/*
**  Apply soundproof is for ch making noise
*/
int apply_soundproof(struct char_data* ch) {
	struct room_data* rp;

	if(IS_AFFECTED(ch, AFF_SILENCE)) {
		send_to_char("Sei silenziato! Non puoi emettere suoni!\n\r", ch);
		return(TRUE);
	}

	rp = real_roomp(ch->in_room);

	if(!rp) {
		return(FALSE);
	}

	if(IS_SET(rp->room_flags, SILENCE)) {
		send_to_char("Qui dentro non riesci a sentire nemmeno la tua voce!\n\r",
					 ch);
		return(TRUE);   /* for shouts, emotes, etc */
	}

	if(rp->sector_type == SECT_UNDERWATER) {
		send_to_char("Parlare sott'acqua ? Scherzi ?\n\r", ch);
		return(TRUE);
	}
	return(FALSE);

}

/*
**  check_soundproof is for others making noise
*/
int check_soundproof(struct char_data* ch) {
	struct room_data* rp;

	if(IS_AFFECTED(ch, AFF_SILENCE)) {
		return(TRUE);
	}

	rp = real_roomp(ch->in_room);

	if(!rp) {
		return(FALSE);
	}

	if(IS_SET(rp->room_flags, SILENCE)) {
		return(TRUE);   /* for shouts, emotes, etc */
	}
	if(rp->sector_type == SECT_UNDERWATER) {
		return(TRUE);
	}

	return(FALSE);
}

int MobCountInRoom(struct char_data* list) {
	int i;
	struct char_data* tmp;

	for(i=0, tmp = list; tmp; tmp = tmp->next_in_room, i++)
		;

	return(i);

}

void* Mymalloc(long size) {
	if(size < 1) {
		fprintf(stderr, "attempt to malloc negative memory - %ld\n", size);
		assert(0);
	}
	return(malloc(size));
}

void SpaceForSkills(struct char_data* ch) {

	/*
	 * create space for the skills for some mobile or character.
	 */


	ch->skills = static_cast<struct char_skill_data*>(calloc(MAX_SKILLS,
				 sizeof(struct char_skill_data)));

	assert(ch->skills != nullptr);

}

int CountLims(struct obj_data* obj) {
	int total=0;

	if(!obj) {
		return(0);
	}

	if(obj->contains) {
		total += CountLims(obj->contains);
	}
	if(obj->next_content) {
		total += CountLims(obj->next_content);
	}
	/* rimettiamo il cost e togliamo il cost_per_day */
	if(obj->obj_flags.cost >= LIM_ITEM_COST_MIN) {
		total += 1;
	}
	return(total);
}

int ContaOggetti(struct obj_data* obj) {
	int total=0;

	if(!obj) {
		return(0);
	}

	if(obj->contains) {
		total += ContaOggetti(obj->contains);
	}
	if(obj->next_content) {
		total += ContaOggetti(obj->next_content);
	}

	total++;

	return(total);
}

int ContaOggettiAlbero(struct obj_data* obj) {
	if(!obj) {
		return 0;
	}
	/* ContaOggetti sul contenuto cammina la lista next_content dei figli. */
	return 1 + ContaOggetti(obj->contains);
}

int ContaOggettiChar(struct char_data* ch) {
	if(!ch) {
		return 0;
	}
	int total = ContaOggetti(ch->carrying);
	for(int i = 0; i < MAX_WEAR; ++i) {
		if(ch->equipment[i]) {
			total += ContaOggettiAlbero(ch->equipment[i]);
		}
	}
	return total;
}

namespace {

bool obj_is_already_on_char(struct obj_data* obj, struct char_data* ch) {
	if(!obj || !ch) {
		return false;
	}
	struct obj_data* top = obj;
	while(top->in_obj) {
		top = top->in_obj;
	}
	return top->carried_by == ch || top->equipped_by == ch;
}

} // namespace

SaveQuotaBlock char_save_quota_check(struct char_data* ch, struct obj_data* obj) {
	if(!ch || !obj || IS_NPC(ch) || IS_IMMORTAL(ch)) {
		return SaveQuotaBlock::None;
	}
	/* Le pile di monete diventano gold e non restano nel rent. */
	if(obj->obj_flags.type_flag == ITEM_MONEY) {
		return SaveQuotaBlock::None;
	}
	/* Gia' nell'albero del PG (es. get dalla propria borsa): il totale non cresce. */
	if(obj_is_already_on_char(obj, ch)) {
		return SaveQuotaBlock::None;
	}
	constexpr int soft_cap = MAX_OBJ_SAVE - INVENTORY_SOFT_CAP_MARGIN;
	const int have = ContaOggettiChar(ch);
	const int add = ContaOggettiAlbero(obj);
	if(have >= soft_cap) {
		return SaveQuotaBlock::CharFull;
	}
	/* room >= 1: niente have+N (strict-overflow con -Werror). */
	const int room = soft_cap - have;
	if(add <= room) {
		return SaveQuotaBlock::None;
	}
	/* Un pezzo "vuoto" entrerebbe: e' il contenuto/depth a sforare. */
	if(add > 1) {
		return SaveQuotaBlock::ObjContents;
	}
	return SaveQuotaBlock::CharFull;
}

int LimObj(struct char_data* ch) {  // Gaia 2001
	int i,tot=0;

	if(!ch) {
		return(0);
	}

	tot += CountLims(ch->carrying) ;
	for(i=0; i < MAX_WEAR; i++) {
		tot += CountLims(ch->equipment[i]);
	}
	return(tot);
}


char* lower(const char* s) {
	static char c[1000];
	static char* p;
	int i=0;

	strncpy(c, s,999);
	c[999]='\0';

	while(c[i]) {
		if(c[i] < 'a' && c[i] >= 'A' && c[i] <= 'Z') {
			c[i] = (char)(int)c[i]+32;
		}
		i++;
	}
	p = c;
	return(p);
}
char* replace(char* s,char vecchio,char nuovo) {
	static char c[1000];
	static char* p;
	int i=0;

	strncpy(c, s,999);
	c[999]='\0';
	while(c[i]) {
		if(c[i] == vecchio) {
			c[i] = nuovo;
		}
		i++;
	}
	p = c;
	return(p);
}

int getFreeAffSlot(struct obj_data* obj) {
	int i;

	for(i=0; i < MAX_OBJ_AFFECT; i++)
		if(obj->affected[i].location == APPLY_NONE) {
			return(i);
		}

	assert(0);
	return -1;
}

#include "innate_tables.inc"

namespace {

constexpr sh_int kInnateAffectDuration = -1;

void innate_affect_remove(struct char_data* ch, sh_int type) {
	if(ch == nullptr) {
		return;
	}
	for(struct affected_type* hjp = ch->affected, *pNext; hjp; hjp = pNext) {
		pNext = hjp->next;
		if(hjp->type == type) {
			affect_remove(ch, hjp);
		}
	}
}

void sync_innate_affect(struct char_data* ch, sh_int type, long bitvector, bool wanted) {
	if(ch == nullptr) {
		return;
	}
	const bool has = affected_by_spell(ch, type);
	if(wanted && !has) {
		struct affected_type af{};
		af.type = type;
		af.duration = kInnateAffectDuration;
		af.modifier = 0;
		af.location = APPLY_NONE;
		af.bitvector = bitvector;
		affect_to_char(ch, &af);
	}
	else if(!wanted && has) {
		innate_affect_remove(ch, type);
	}
}

void sync_race_innate_affects(struct char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	const int race = GET_RACE(ch);
	for(const sh_int type : kRaceInnateAffectTypes) {
		long bitvector = 0;
		const bool wanted = race_has_innate_affect(race, type, &bitvector);
		sync_innate_affect(ch, type, bitvector, wanted);
	}
}

void sync_class_innate_affects(struct char_data* ch) {
	if(ch == nullptr) {
		return;
	}

	bool lost_detect_evil = false;
	bool lost_prot_evil = false;

	for(const auto& row : kClassInnateAffects) {
		const bool wanted =
			HasClass(ch, row.class_bits) &&
			(!row.pc_only || IS_PC(ch)) &&
			GET_ALIGNMENT(ch) >= row.min_alignment;
		const bool had = affected_by_spell(ch, row.affect_type);
		sync_innate_affect(ch, row.affect_type, row.bitvector, wanted);
		if(had && !wanted) {
			if(row.bitvector == AFF_DETECT_EVIL) {
				lost_detect_evil = true;
			}
			if(row.bitvector == AFF_PROTECT_FROM_EVIL) {
				lost_prot_evil = true;
			}
		}
	}

	/* Se cade l'aura innata, togli il bit AFF solo se non resta uno spell. */
	if(lost_detect_evil && IS_PC(ch) &&
	   !affected_by_spell(ch, SPELL_DETECT_EVIL)) {
		REMOVE_BIT(ch->specials.affected_by, AFF_DETECT_EVIL);
	}
	if(lost_prot_evil && IS_PC(ch) &&
	   !affected_by_spell(ch, SPELL_PROTECT_FROM_EVIL) &&
	   !affected_by_spell(ch, SPELL_PROT_FROM_EVIL_GROUP)) {
		REMOVE_BIT(ch->specials.affected_by, AFF_PROTECT_FROM_EVIL);
	}
}

} // namespace

bool IsInnateAffectType(sh_int type) {
	return type >= INNATE_AFFECT_FIRST && type <= INNATE_AFFECT_LAST;
}

bool HasInnateRaceFly(struct char_data* ch) {
	return ch != nullptr && affected_by_spell(ch, INNATE_RACE_FLY);
}

bool HasInnateRaceWaterBreath(struct char_data* ch) {
	return ch != nullptr && affected_by_spell(ch, INNATE_RACE_WATERBREATH);
}

bool HasInnateRaceInfravision(struct char_data* ch) {
	return ch != nullptr && affected_by_spell(ch, INNATE_RACE_INFRAVISION);
}

bool HasInnateClassDetectEvil(struct char_data* ch) {
	return ch != nullptr && affected_by_spell(ch, INNATE_CLASS_DETECT_EVIL);
}

bool HasInnateClassProtEvil(struct char_data* ch) {
	return ch != nullptr && affected_by_spell(ch, INNATE_CLASS_PROT_EVIL);
}

bool HasActiveDetectEvil(struct char_data* ch) {
	return ch != nullptr && (IS_AFFECTED(ch, AFF_DETECT_EVIL) ||
		   affected_by_spell(ch, SPELL_DETECT_EVIL) ||
		   HasInnateClassDetectEvil(ch));
}

bool HasActiveProtEvil(struct char_data* ch) {
	return ch != nullptr && (IS_AFFECTED(ch, AFF_PROTECT_FROM_EVIL) ||
		   affected_by_spell(ch, SPELL_PROTECT_FROM_EVIL) ||
		   affected_by_spell(ch, SPELL_PROT_FROM_EVIL_GROUP) ||
		   HasInnateClassProtEvil(ch));
}

bool HasActiveSanctuary(struct char_data* ch) {
	return ch != nullptr && (IS_AFFECTED(ch, AFF_SANCTUARY) ||
		   affected_by_spell(ch, SPELL_SANCTUARY));
}

bool HasActiveFly(struct char_data* ch) {
	return ch != nullptr && (IS_AFFECTED(ch, AFF_FLYING) ||
		   affected_by_spell(ch, SPELL_FLY) ||
		   HasInnateRaceFly(ch));
}

bool HasActiveWaterBreath(struct char_data* ch) {
	return ch != nullptr && (IS_AFFECTED(ch, AFF_WATERBREATH) ||
		   affected_by_spell(ch, SPELL_WATER_BREATH) ||
		   HasInnateRaceWaterBreath(ch));
}

bool HasActiveInfravision(struct char_data* ch) {
	return ch != nullptr && (IS_AFFECTED(ch, AFF_INFRAVISION) ||
		   affected_by_spell(ch, SPELL_INFRAVISION) ||
		   HasInnateRaceInfravision(ch));
}

namespace {
constexpr int kAlignAbsMin = -1000;
constexpr int kAlignAbsMax = 1000;
constexpr int kPaladinAlignFloor = 350;
constexpr int kRangerAlignFloor = -350;
constexpr int kDruidAlignFloor = -600;
constexpr int kDruidAlignCeil = 600;

/** Snapshot toon lv 57-60 (DB locale); sex: 1 maschio, 2 femmina. */
struct AlignPatron {
	const char* name;
	int alignment;
	int sex;
};

constexpr AlignPatron kAlignPatrons[] = {
	{"Alar", -1000, SEX_MALE},
	{"Acidus", 1000, SEX_MALE},
	{"Requiem", 1000, SEX_MALE},
	{"Urhar", 1000, SEX_MALE},
	{"Isildur", 0, SEX_MALE},
	{"Flyp", 0, SEX_FEMALE},
	{"Denethor", -1000, SEX_MALE},
	{"Ryltar", -1000, SEX_MALE},
	{"Croneh", -1000, SEX_FEMALE},
	{"LadyOfPain", 1000, SEX_FEMALE},
	{"Tethys", 1000, SEX_FEMALE},
	{"Hephaistos", 0, SEX_MALE},
	{"Nihil", 0, SEX_MALE},
	{"Thunder", -1000, SEX_MALE},
	{"Sirio", -1000, SEX_MALE},
	{"Gaia", -1000, SEX_FEMALE},
	{"Priamo", -1000, SEX_MALE},
	{"Crowen", -1000, SEX_MALE},
};

[[nodiscard]] bool alignment_class_band(char_data* ch, int& lo, int& hi) {
	lo = kAlignAbsMin;
	hi = kAlignAbsMax;
	if(ch == nullptr || !IS_PC(ch) || IS_IMMORTAL(ch)) {
		return false;
	}
	bool any = false;
	if(HasClass(ch, CLASS_PALADIN)) {
		lo = MAX(lo, kPaladinAlignFloor);
		any = true;
	}
	if(HasClass(ch, CLASS_RANGER)) {
		lo = MAX(lo, kRangerAlignFloor);
		any = true;
	}
	if(HasClass(ch, CLASS_DRUID)) {
		lo = MAX(lo, kDruidAlignFloor);
		hi = MIN(hi, kDruidAlignCeil);
		any = true;
	}
	if(lo > hi) {
		hi = lo;
	}
	return any;
}

[[nodiscard]] const AlignPatron* pick_align_patron(bool want_evil) {
	const AlignPatron* picks[sizeof(kAlignPatrons) / sizeof(kAlignPatrons[0])];
	std::size_t n = 0;
	for(const AlignPatron& p : kAlignPatrons) {
		const bool is_evil = p.alignment <= -350;
		const bool is_good = p.alignment >= 350;
		const bool is_neutral = !is_evil && !is_good;
		/* Neutral entrano in entrambi i pool (messaggi via oscura / luce). */
		if(want_evil ? (is_evil || is_neutral) : (is_good || is_neutral)) {
			picks[n++] = &p;
		}
	}
	if(n == 0) {
		return nullptr;
	}
	return picks[static_cast<std::size_t>(number(0, static_cast<int>(n) - 1))];
}

[[nodiscard]] char gender_ending(int sex) {
	return sex == SEX_FEMALE ? 'a' : 'o';
}

/** Runtime-only: ultimo avviso clamp per PC (no save). */
std::unordered_map<const char_data*, std::time_t> g_align_clamp_warn_at;
constexpr int kAlignClampWarnCooldownSec = 5 * 60;

[[nodiscard]] bool align_clamp_warn_allowed(const char_data* ch, bool force) {
	if(ch == nullptr) {
		return false;
	}
	const std::time_t now = std::time(nullptr);
	if(!force) {
		const auto it = g_align_clamp_warn_at.find(ch);
		if(it != g_align_clamp_warn_at.end() &&
		   now - it->second < kAlignClampWarnCooldownSec) {
			return false;
		}
	}
	g_align_clamp_warn_at[ch] = now;
	return true;
}

void send_align_clamp_notice(struct char_data* ch, bool pulled_toward_evil) {
	if(ch == nullptr) {
		return;
	}
	const AlignPatron* patron = pick_align_patron(pulled_toward_evil);
	if(patron == nullptr) {
		return;
	}
	/* Con avere il participio non si accorda; con essere si accorda sul soggetto (dio). */
	const char god_end = gender_ending(patron->sex);
	const bool is_neutral = patron->alignment > -350 && patron->alignment < 350;
	char buf[256];

	if(is_neutral) {
		switch(number(1, 4)) {
		case 1:
			std::snprintf(buf, sizeof(buf),
				"%s ti ricorda che la via di mezzo e' la piu' salda.\n\r",
				patron->name);
			break;
		case 2:
			std::snprintf(buf, sizeof(buf),
				"%s osserva in silenzio: non scegliere estremi, resta nel tuo equilibrio.\n\r",
				patron->name);
			break;
		case 3:
			std::snprintf(buf, sizeof(buf),
				"%s non ti spinge ne' verso la luce ne' verso l'ombra.\n\r",
				patron->name);
			break;
		default:
			std::snprintf(buf, sizeof(buf),
				"La presenza di %s ti riporta al centro del cammino.\n\r",
				patron->name);
			break;
		}
	}
	else if(pulled_toward_evil) {
		switch(number(1, 5)) {
		case 1:
			std::snprintf(buf, sizeof(buf),
				"%s ha tentato di portarti sulla via oscura, ma tu hai resistito.\n\r",
				patron->name);
			break;
		case 2:
			std::snprintf(buf, sizeof(buf),
				"%s ha sussurrato lusinghe di potere: hai chiuso il tuo cuore.\n\r",
				patron->name);
			break;
		case 3:
			std::snprintf(buf, sizeof(buf),
				"Per un soffio hai sentito la presa di %s... poi il tuo cammino ti ha richiamato.\n\r",
				patron->name);
			break;
		case 4:
			std::snprintf(buf, sizeof(buf),
				"%s ha cercato di spezzare la tua fede, ma non ci e' riuscit%c.\n\r",
				patron->name, god_end);
			break;
		default:
			std::snprintf(buf, sizeof(buf),
				"L'ombra di %s ti ha sfiorato, e tu l'hai respinto.\n\r",
				patron->name);
			break;
		}
	}
	else {
		switch(number(1, 4)) {
		case 1:
			std::snprintf(buf, sizeof(buf),
				"%s ha cercato di trascinarti nella luce assoluta, ma l'equilibrio ti ha trattenuto.\n\r",
				patron->name);
			break;
		case 2:
			std::snprintf(buf, sizeof(buf),
				"%s ti ha offerto una via di pura virtu': hai scelto la natura.\n\r",
				patron->name);
			break;
		case 3:
			std::snprintf(buf, sizeof(buf),
				"La luce di %s ti ha chiamato, ma il tuo legame con la terra e' piu' forte.\n\r",
				patron->name);
			break;
		default:
			std::snprintf(buf, sizeof(buf),
				"%s ha tentato di strapparti all'equilibrio: hai resistito.\n\r",
				patron->name);
			break;
		}
	}
	send_to_char(buf, ch);
}
} // namespace

void clear_align_clamp_warn(const struct char_data* ch) {
	if(ch != nullptr) {
		g_align_clamp_warn_at.erase(ch);
	}
}

[[nodiscard]] bool alignment_allowed_for_class(struct char_data* ch, int value) {
	int lo = kAlignAbsMin;
	int hi = kAlignAbsMax;
	if(!alignment_class_band(ch, lo, hi)) {
		return value >= kAlignAbsMin && value <= kAlignAbsMax;
	}
	return value >= lo && value <= hi;
}

int set_alignment_raw(struct char_data* ch, int value) {
	if(ch == nullptr) {
		return 0;
	}
	const int before = GET_ALIGNMENT(ch);
	const int v = MIN(kAlignAbsMax, MAX(kAlignAbsMin, value));
	GET_ALIGNMENT(ch) = v;
	if(IS_PC(ch) && before != v) {
		SyncInnateAffects(ch);
	}
	return v;
}

int set_alignment(struct char_data* ch, int value, bool notify) {
	if(ch == nullptr) {
		return 0;
	}
	if(!IS_PC(ch) || IS_IMMORTAL(ch)) {
		return set_alignment_raw(ch, value);
	}
	const int before = GET_ALIGNMENT(ch);
	const int uncapped = MIN(kAlignAbsMax, MAX(kAlignAbsMin, value));
	int lo = kAlignAbsMin;
	int hi = kAlignAbsMax;
	const bool restricted = alignment_class_band(ch, lo, hi);
	int clamped = uncapped;
	if(restricted) {
		clamped = MIN(hi, MAX(lo, uncapped));
	}
	GET_ALIGNMENT(ch) = clamped;
	if(notify && restricted && uncapped != clamped) {
		/* Arrivo al muro (align cambia): sempre. Gia' al muro e spingi: cooldown 5 min. */
		const bool arrived = before != clamped;
		if(align_clamp_warn_allowed(ch, arrived)) {
			send_align_clamp_notice(ch, uncapped < lo);
		}
	}
	if(before != clamped) {
		SyncInnateAffects(ch);
	}
	return clamped;
}

int apply_alignment_delta(struct char_data* ch, int delta, bool notify) {
	if(ch == nullptr) {
		return 0;
	}
	if(delta == 0) {
		return GET_ALIGNMENT(ch);
	}
	return set_alignment(ch, GET_ALIGNMENT(ch) + delta, notify);
}

void SyncInnateAffects(struct char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	sync_race_innate_affects(ch);
	sync_class_innate_affects(ch);
}

void ApplyRaceChange(char_data* ch) {
	SetRacialStuff(ch);
}

namespace {

/** Somma per-slot (clamp intermedio largo; il tetto vero e' in SyncImmunities). */
void resist_add_profile(ResistanceProfile& dst, const ResistanceProfile& src) {
	for(std::size_t i = 0; i < dst.v.size(); ++i) {
		const int sum = static_cast<int>(dst.v[i]) + static_cast<int>(src.v[i]);
		dst.v[i] = static_cast<short>(std::clamp(sum, -200, 200));
	}
}

/**
 * Cap superiore per PG/poly su un bit:
 * 1) classe con +100 sul bit → +100 (batte tutto)
 * 2) Poison/Drain/Charm → +100
 * 3) contributo razziale == +100 → +80
 * 4) default → +50
 * Mob: sempre +100 (chiamante).
 */
[[nodiscard]] short resist_pc_cap_hi(short race_v, short class_v,
									 unsigned bit) noexcept {
	if(class_v >= kResistImmValue) {
		return kResistCapPcSpecial;
	}
	if((bit & kResistPcSpecialBits) != 0u) {
		return kResistCapPcSpecial;
	}
	if(race_v == kResistImmValue) {
		return kResistCapPcRacialImm;
	}
	return kResistCapPcDefault;
}

/**
 * Affect di incantesimi di protezione salvati col vecchio formato
 * (APPLY_IMMUNE + bit in modifier). Non entrano nella somma eq/affect:
 * vengono trattati come buff APPLY_RESISTANCE base (45, cap multiclasse 60)
 * finche' non scadono.
 */
[[nodiscard]] bool resist_is_legacy_protection_affect(const affected_type& af) {
	if(af.location != APPLY_IMMUNE) {
		return false;
	}
	switch(af.type) {
	case SPELL_STONE_SKIN:
	case SPELL_BARKSKIN:
	case SPELL_PROT_FIRE:
	case SPELL_PROT_COLD:
	case SPELL_PROT_ENERGY:
	case SPELL_PROT_ELEC:
	case SPELL_PROT_ENERGY_DRAIN:
		return true;
	default:
		return false;
	}
}

/** Punti per ogni bit di un APPLY_IMMUNE (+50) / M_IMMUNE (+100) / SUSC (-100).
 *  Ogni fonte conta: due pezzi di eq resistenti al fuoco fanno +100. */
void resist_add_loc_points(ResistanceProfile& p, int loc, int mod) {
	int pts = 0;
	switch(loc) {
	case APPLY_IMMUNE:
		pts = kResistResiValue;
		break;
	case APPLY_M_IMMUNE:
		pts = kResistImmValue;
		break;
	case APPLY_SUSC:
		pts = kResistSuscValue;
		break;
	default:
		return;
	}
	const auto bits = static_cast<unsigned>(mod);
	for(std::size_t i = 0; i < p.v.size(); ++i) {
		const unsigned bit = 1u << static_cast<unsigned>(i);
		if((bits & bit) == 0u) {
			continue;
		}
		const int sum = static_cast<int>(p.v[i]) + pts;
		p.v[i] = static_cast<short>(std::clamp(sum, -1000, 1000));
	}
}

/** APPLY_RES_<TIPO> su slot oggetto: modifier = punti (-100..+100) per quel tipo. */
void resist_add_apply_res_points(ResistanceProfile& p, int loc, int mod) {
	const int idx = ApplyResIndexFromLocation(loc);
	if(idx < 0 || static_cast<std::size_t>(idx) >= p.v.size()) {
		return;
	}
	const auto i = static_cast<std::size_t>(idx);
	const int sum = static_cast<int>(p.v[i]) + std::clamp(mod, -100, 100);
	p.v[i] = static_cast<short>(std::clamp(sum, -1000, 1000));
}

/** Eq indossato + affect su char (esclusi buff/debuff APPLY_RESISTANCE e
 *  protezioni legacy, gestiti dopo il cap in resist_apply_affect_layers). */
[[nodiscard]] ResistanceProfile collect_eq_and_affect_points(const char_data* ch) {
	ResistanceProfile p {};
	for(obj_data* obj : ch->equipment) {
		if(obj == nullptr) {
			continue;
		}
		for(const auto& oa : obj->affected) {
			resist_add_loc_points(p, oa.location, oa.modifier);
			resist_add_apply_res_points(p, oa.location, oa.modifier);
		}
	}
	for(const affected_type* af = ch->affected; af != nullptr; af = af->next) {
		if(resist_is_legacy_protection_affect(*af)) {
			continue;
		}
		resist_add_loc_points(p, af->location, af->modifier);
		resist_add_apply_res_points(p, af->location, af->modifier);
	}
	return p;
}

/**
 * Dopo il cap: buff degli incantesimi di protezione e debuff.
 * base = totale gia' clampato; hi = cap normale del bit (usato per i buff senza cap).
 * Buff: con base >= 0 fa da soglia minima, max(base, min(punti, cap));
 *       con base < 0 (suscettibilita') si somma, min(base + punti, cap).
 *       Piu' buff sullo stesso
 *       elemento non si sommano, vale quello col risultato piu' alto.
 * Debuff: sommati per ultimi, floor -100.
 */
[[nodiscard]] int resist_apply_affect_layers(const char_data* ch, unsigned bit, int base,
											 int hi) {
	int best = base;
	int debuff = 0;
	for(const affected_type* af = ch->affected; af != nullptr; af = af->next) {
		int pts = 0;
		int cap = 0;
		if(af->location == APPLY_RESISTANCE) {
			if((static_cast<unsigned>(af->bitvector) & bit) == 0u) {
				continue;
			}
			if(af->modifier < 0) {
				debuff += af->modifier;
				continue;
			}
			pts = ResistAffectPoints(af->modifier);
			cap = ResistAffectCap(af->modifier);
			if(cap <= 0) {
				cap = hi;
			}
		}
		else if(resist_is_legacy_protection_affect(*af)) {
			if((static_cast<unsigned>(af->modifier) & bit) == 0u) {
				continue;
			}
			pts = kProtectionResistBase;
			cap = kProtectionResistCapMulti;
		}
		else {
			continue;
		}
		cap = std::min(cap, static_cast<int>(kResistImmValue));
		const int r = base < 0 ? std::min(base + pts, cap)
							 : std::max(base, std::min(pts, cap));
		best = std::max(best, r);
	}
	return std::clamp(best + debuff, static_cast<int>(kResistSuscValue),
					  static_cast<int>(kResistImmValue));
}

void apply_class_to_profile(ResistanceProfile& out, char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	/* HasClass/OnlyClass non sono const-correct nel codice legacy. */
	const unsigned prefer = HasClass(ch, CLASS_MONK) ? CLASS_MONK
		: (HasClass(ch, CLASS_DRUID) ? CLASS_DRUID : 0u);
	if(prefer == 0u) {
		return;
	}
	for(const auto& row : kClassImmunities) {
		if(row.class_bits != prefer) {
			continue;
		}
		if(GET_LEVEL(ch, row.level_ind) < row.min_level) {
			continue;
		}
		if(row.only_class && !OnlyClass(ch, row.class_bits)) {
			continue;
		}
		resist_add_profile(out, row.resist);
	}
}

/** Bit soglia armi: +1..+4 (nonmag e' a parte). Resist +50 non ha senso qui. */
constexpr unsigned kWeaponPlusBits =
	IMM_PLUS1 | IMM_PLUS2 | IMM_PLUS3 | IMM_PLUS4;

/** Ponte resistance[] -> bit legacy per combat / IsImmune / IsResist / IsSusc. */
void resistance_bridge_to_bits(char_data* ch) {
	ch->immune = 0;
	ch->M_immune = 0;
	ch->susc = 0;
	for(std::size_t i = 0; i < ch->resistance.size(); ++i) {
		const short x = ch->resistance[i];
		const unsigned bit = 1u << static_cast<unsigned>(i);
		if(x >= kResistImmValue) {
			ch->M_immune |= bit;
		}
		else if(x >= kResistResiValue && (bit & kWeaponPlusBits) == 0u) {
			/* +50 resist: non per le plus (WeaponCheck vuole solo +100). */
			ch->immune |= bit;
		}
		else if(x <= kResistSuscValue / 2) {
			/* <= -50: susc (bit susc = -100; soglia a meta' per i valori misti). */
			ch->susc |= bit;
		}
	}
}

/** Plus: niente valori 1..99; un solo livello immune (il piu' alto). Susc resta. */
void normalize_weapon_plus_resistance(char_data* ch) {
	int best_level = -1;
	std::size_t best_idx = 0;
	for(std::size_t i = 0; i < ch->resistance.size(); ++i) {
		const unsigned bit = 1u << static_cast<unsigned>(i);
		if((bit & kWeaponPlusBits) == 0u) {
			continue;
		}
		short& v = ch->resistance[i];
		if(v > 0 && v < kResistImmValue) {
			v = 0;
		}
		if(v >= kResistImmValue) {
			int level = 0;
			if(bit == IMM_PLUS1) {
				level = 1;
			}
			else if(bit == IMM_PLUS2) {
				level = 2;
			}
			else if(bit == IMM_PLUS3) {
				level = 3;
			}
			else if(bit == IMM_PLUS4) {
				level = 4;
			}
			if(level >= best_level) {
				best_level = level;
				best_idx = i;
			}
		}
	}
	if(best_level < 0) {
		return;
	}
	for(std::size_t i = 0; i < ch->resistance.size(); ++i) {
		const unsigned bit = 1u << static_cast<unsigned>(i);
		if((bit & kWeaponPlusBits) == 0u || i == best_idx) {
			continue;
		}
		if(ch->resistance[i] > 0) {
			ch->resistance[i] = 0;
		}
	}
}

} // namespace

/** Quantizza base_resistance -> base_* bit (persistenza file mob legacy). */
static void base_bits_from_resistance(char_data* ch) {
	ch->base_immune = 0;
	ch->base_M_immune = 0;
	ch->base_susc = 0;
	for(std::size_t i = 0; i < ch->base_resistance.size(); ++i) {
		const short x = ch->base_resistance[i];
		const unsigned bit = 1u << static_cast<unsigned>(i);
		if(x >= kResistImmValue) {
			ch->base_M_immune |= bit;
		}
		else if(x >= kResistResiValue && (bit & kWeaponPlusBits) == 0u) {
			ch->base_immune |= bit;
		}
		else if(x <= kResistSuscValue / 2) {
			ch->base_susc |= bit;
		}
	}
}

void ApplyRaceImmunities(char_data* ch) {
	/* Rebuild completo: niente ponte parziale che azzera eq/proto. */
	SyncImmunities(ch);
}

void ApplyClassImmunities(char_data* ch) {
	SyncImmunities(ch);
}

void ApplyInnateImmunities(char_data* ch) {
	SyncImmunities(ch);
}

void CaptureImmunityBase(char_data* ch) {
	if(ch == nullptr) {
		return;
	}
	ch->base_immune = ch->immune;
	ch->base_M_immune = ch->M_immune;
	ch->base_susc = ch->susc;
	for(std::size_t i = 0; i < ch->base_resistance.size(); ++i) {
		const unsigned bit = 1u << static_cast<unsigned>(i);
		if(ch->base_M_immune & bit) {
			ch->base_resistance[i] = kResistImmValue;
		}
		else if(ch->base_immune & bit) {
			/* Plus: il vecchio bit "resist" non bloccava le armi → ignora. */
			ch->base_resistance[i] =
				((bit & kWeaponPlusBits) != 0u) ? 0 : kResistResiValue;
		}
		else if(ch->base_susc & bit) {
			ch->base_resistance[i] = kResistSuscValue;
		}
		else {
			ch->base_resistance[i] = 0;
		}
	}
}

void StripRaceImmunityBase(char_data* ch, int /*race*/) {
	if(ch == nullptr || !IS_NPC(ch) || IS_SET(ch->specials.act, ACT_POLYSELF)) {
		return;
	}
	/* Toglie dalla base ogni bit presente in kRaceResists (qualsiasi razza),
	 * cosi' @race non lascia residui se base_* era stata catturata male. */
	for(int r = 0; r < E_RACES_COUNT; ++r) {
		const unsigned bits = resist_profile_bits(kRaceResists[r]);
		ch->base_immune &= ~bits;
		ch->base_M_immune &= ~bits;
		ch->base_susc &= ~bits;
		for(std::size_t i = 0; i < ch->base_resistance.size(); ++i) {
			if((bits & (1u << static_cast<unsigned>(i))) != 0u) {
				ch->base_resistance[i] = 0;
			}
		}
	}
}

void SetMobBaseResistance(char_data* ch, int resist_index, short value) {
	if(ch == nullptr || resist_index < 0 ||
	   static_cast<std::size_t>(resist_index) >= ch->base_resistance.size()) {
		return;
	}
	value = static_cast<short>(
		std::clamp(static_cast<int>(value), static_cast<int>(kResistSuscValue),
				   static_cast<int>(kResistImmValue)));
	const unsigned bit = immunity_bit_at(resist_index);
	/* +1..+4: solo 0 / +100 / susc; 1..99 diventa immune (+100). Un livello. */
	if((bit & kWeaponPlusBits) != 0u) {
		if(value > 0 && value < kResistImmValue) {
			value = kResistImmValue;
		}
		if(value != 0) {
			for(int pi = 0; pi < immunity_flag_count(); ++pi) {
				const unsigned pb = immunity_bit_at(pi);
				if((pb & kWeaponPlusBits) != 0u) {
					ch->base_resistance[static_cast<std::size_t>(pi)] = 0;
				}
			}
		}
	}
	ch->base_resistance[static_cast<std::size_t>(resist_index)] = value;
	base_bits_from_resistance(ch);
	SyncImmunities(ch);
}

void OrObjectImmunities(char_data* ch, const obj_data* obj) {
	if(ch == nullptr || obj == nullptr) {
		return;
	}
	/* Golem/hireling: OR bit su immune* correnti, poi Sync ricostruisce i numeri. */
	for(const auto& oa : obj->affected) {
		const auto bits = static_cast<unsigned>(oa.modifier);
		switch(oa.location) {
		case APPLY_IMMUNE:
			ch->immune |= bits;
			break;
		case APPLY_M_IMMUNE:
			ch->M_immune |= bits;
			break;
		case APPLY_SUSC:
			ch->susc |= bits;
			break;
		default:
			break;
		}
	}
}

void AddObjectApplyResToBase(char_data* ch, const obj_data* obj) {
	if(ch == nullptr || obj == nullptr) {
		return;
	}
	for(const auto& oa : obj->affected) {
		const int idx = ApplyResIndexFromLocation(oa.location);
		if(idx < 0 || static_cast<std::size_t>(idx) >= ch->base_resistance.size()) {
			continue;
		}
		const auto i = static_cast<std::size_t>(idx);
		const int sum = static_cast<int>(ch->base_resistance[i]) +
			std::clamp(static_cast<int>(oa.modifier), -100, 100);
		ch->base_resistance[i] = static_cast<short>(std::clamp(sum, -100, 100));
	}
}

void SyncImmunities(char_data* ch) {
	if(ch == nullptr) {
		return;
	}

	/*
	 * Strati (somma + clamp):
	 * 1) razza numerica
	 * 2) classe numerica
	 * 3) NPC: base_resistance (proto/medit); PC: 0
	 * 4) eq/affect a punti sommati: ogni fonte APPLY_IMMUNE +50,
	 *    APPLY_M_IMMUNE +100, APPLY_SUSC -100 per bit
	 * 5) PG: resistenze comprate con editpool (edit + overedit)
	 * Cap: mob ±100; PG/poly +50 / +80 se razza +100 / +100 poison-drain-charm;
	 *      classe +100 sul bit batte il cap. Floor sempre -100.
	 * 6) dopo il cap: buff APPLY_RESISTANCE (protezioni, col loro cap 60/65,
	 *    non abbassano mai e non si sommano tra loro), poi debuff, floor -100.
	 */
	const ResistanceProfile& race = race_resistance_profile(GET_RACE(ch));
	ResistanceProfile klass {};
	apply_class_to_profile(klass, ch);

	const ResistanceProfile from_eq = collect_eq_and_affect_points(ch);

	const bool npc_proto = IS_NPC(ch) && !IS_SET(ch->specials.act, ACT_POLYSELF);
	const bool pc_caps = IS_PC(ch);
	/* Poly: il corpo e' un mob, gli edit restano sul PG originale. */
	const bool pc_edits = !IS_NPC(ch);
	if(pc_edits) {
		for(std::size_t i = 0; i < ch->edit_resistance.size(); ++i) {
			const unsigned bit = 1u << static_cast<unsigned>(i);
			int e = static_cast<int>(ch->edit_resistance[i]);
			int o = static_cast<int>(ch->overedit_resistance[i]);
			edit_pool_normalize_resist_edit_over(e, o, bit);
			ch->edit_resistance[i] = static_cast<sh_int>(e);
			ch->overedit_resistance[i] = static_cast<sh_int>(o);
		}
	}
	for(std::size_t i = 0; i < ch->resistance.size(); ++i) {
		const unsigned bit = 1u << static_cast<unsigned>(i);
		const int proto = npc_proto ? static_cast<int>(ch->base_resistance[i]) : 0;
		const int edits = pc_edits
			? static_cast<int>(ch->edit_resistance[i]) +
				static_cast<int>(ch->overedit_resistance[i])
			: 0;
		const int sum = static_cast<int>(race.v[i]) + static_cast<int>(klass.v[i]) +
			proto + static_cast<int>(from_eq.v[i]) + edits;
		const short hi = pc_caps
			? resist_pc_cap_hi(race.v[i], klass.v[i], bit)
			: kResistImmValue;
		const int capped =
			std::clamp(sum, static_cast<int>(kResistSuscValue), static_cast<int>(hi));
		ch->resistance[i] = static_cast<short>(
			resist_apply_affect_layers(ch, bit, capped, static_cast<int>(hi)));
	}
	normalize_weapon_plus_resistance(ch);
	resistance_bridge_to_bits(ch);
}

int ResistAffectEncodeBuff(int points, int cap) {
	const int p = std::clamp(points, 0, kResistAffectCapScale - 1);
	const int c = std::clamp(cap, 0, static_cast<int>(kResistImmValue));
	return c * kResistAffectCapScale + p;
}

int ResistAffectPoints(int modifier) {
	return modifier < 0 ? modifier : modifier % kResistAffectCapScale;
}

int ResistAffectCap(int modifier) {
	return modifier < 0 ? 0 : modifier / kResistAffectCapScale;
}

int ProtectionResistModifier(char_data* caster, int base) {
	if(caster == nullptr) {
		return ResistAffectEncodeBuff(base, kProtectionResistCapMulti);
	}
	const bool mono = HowManyClasses(caster) == 1;
	const int sp = SpellpowerTotal(caster);
	const int bonus = sp > 0 ? sp / (mono ? 2 : 3) : 0;
	return ResistAffectEncodeBuff(base + bonus,
		mono ? kProtectionResistCapMono : kProtectionResistCapMulti);
}

int NecroticPcDamageCap(const char_data* ch) {
	if(ch == nullptr) {
		return kResistCapPcDefault;
	}
	std::size_t index = 0;
	for(unsigned b = IMM_DRAIN; b > 1u; b >>= 1) {
		++index;
	}
	const ResistanceProfile& race = race_resistance_profile(GET_RACE(ch));
	int cap = (race.v[index] >= kResistImmValue) ? kResistCapPcRacialImm
		: kResistCapPcDefault;
	for(const affected_type* af = ch->affected; af != nullptr; af = af->next) {
		if(af->type != SPELL_PROT_ENERGY_DRAIN) {
			continue;
		}
		int prot_cap = kProtectionResistCapMulti;
		if(af->location == APPLY_RESISTANCE && af->modifier >= 0) {
			const int c = ResistAffectCap(static_cast<int>(af->modifier));
			if(c > 0) {
				prot_cap = c;
			}
		}
		cap = std::max(cap, prot_cap);
	}
	return std::min(cap, static_cast<int>(kResistImmValue) - 1);
}

int GetEffectiveResistance(const char_data* ch, unsigned imm_bit) noexcept {
	if(ch == nullptr || imm_bit == 0u || (imm_bit & (imm_bit - 1u)) != 0u) {
		return 0;
	}
	std::size_t index = 0;
	unsigned b = imm_bit;
	while(b > 1u) {
		b >>= 1;
		++index;
	}
	if(index >= ch->resistance.size()) {
		return 0;
	}
	return ch->resistance[index];
}

int GetWeaponImmunityLevel(const char_data* ch) noexcept {
	if(ch == nullptr) {
		return -1;
	}
	int level = -1;
	if(GetEffectiveResistance(ch, IMM_NONMAG) >= kResistImmValue) {
		level = 0;
	}
	if(GetEffectiveResistance(ch, IMM_PLUS1) >= kResistImmValue) {
		level = 1;
	}
	if(GetEffectiveResistance(ch, IMM_PLUS2) >= kResistImmValue) {
		level = 2;
	}
	if(GetEffectiveResistance(ch, IMM_PLUS3) >= kResistImmValue) {
		level = 3;
	}
	if(GetEffectiveResistance(ch, IMM_PLUS4) >= kResistImmValue) {
		level = 4;
	}
	return level;
}

void SetRacialStuff(struct char_data* mob) {

	switch(GET_RACE(mob)) {
	case RACE_SEA_ELF:
		/* e poi prosegue per le altre caratteristiche degli elfi */
		/* FALLTHRU */
	/* no break */
	case RACE_ELVEN:
	case RACE_DARK_ELF:
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
		break;
	case RACE_DWARF:
	case RACE_DARK_DWARF:
	case RACE_DEEP_GNOME:
	case RACE_GNOME:
	case RACE_MFLAYER:
	case RACE_TROLL:
	case RACE_ORC:
	case RACE_GOBLIN:
	case RACE_HALFLING:
	case RACE_GNOLL:
		break;
	case RACE_INSECT:
	case RACE_ARACHNID:
		if(IS_PC(mob)) {
			GET_STR(mob) = 18;
			GET_ADD(mob) = 100;
		}
		break;
	case RACE_DEMON:
	case RACE_LYCANTH:
		break;
	case RACE_PREDATOR:
		if(mob->skills) {
			mob->skills[SKILL_HUNT].learned = 100;
		}
		break;

	case RACE_GIANT_FROST:
	case RACE_GIANT_FIRE:
	case RACE_GIANT_CLOUD:
	case RACE_GIANT_STORM:
	case RACE_GIANT_STONE:
	case RACE_UNDEAD:
	case RACE_UNDEAD_VAMPIRE:
	case RACE_UNDEAD_LICH:
	case RACE_UNDEAD_WIGHT:
	case RACE_UNDEAD_GHAST:
	case RACE_UNDEAD_GHOUL:
	case RACE_UNDEAD_SPECTRE:
	case RACE_UNDEAD_ZOMBIE:
	case RACE_UNDEAD_SKELETON:
	case RACE_DRAGON_RED:
	case RACE_DRAGON_BLACK:
	case RACE_DRAGON_GREEN:
	case RACE_DRAGON_WHITE:
	case RACE_DRAGON_BLUE:
	case RACE_DRAGON_SILVER:
	case RACE_DRAGON_GOLD:
	case RACE_DRAGON_BRONZE:
	case RACE_DRAGON_COPPER:
	case RACE_DRAGON_BRASS:
		break;

	case RACE_HALF_ELVEN:
	case RACE_HALF_OGRE:
	case RACE_HALF_ORC:
	case RACE_HALF_GIANT:
		break;

	default:
		break;
	}

	/* Affect AFF innate + resistenze numeriche (ponte bit per combat).
	 * NPC base_* = solo file/proto (Capture a create in db, o hireling/golem);
	 * non catturare qui: a @race ricopierebbe i bit della razza vecchia. */
	SyncInnateAffects(mob);
	SyncImmunities(mob);

	/* height and weight      / Hatred Foes! / */
	if(IS_NPC(mob)) {
		switch(GET_RACE(mob)) {
		case RACE_HUMAN:
			break;

		case RACE_ELVEN:
		case RACE_GOLD_ELF:
		case RACE_WILD_ELF:
		case RACE_SEA_ELF:
			AddHatred(mob,OP_RACE,RACE_ORC);
			break;
		case RACE_GNOME:
			break;

		case RACE_DWARF:
			AddHatred(mob,OP_RACE,RACE_GOBLIN);
			AddHatred(mob,OP_RACE,RACE_ORC);
			break;
		case RACE_HALFLING:
			break;

		case RACE_LYCANTH:
			AddHatred(mob,OP_RACE,RACE_HUMAN);
			break;

		case RACE_UNDEAD:
			break;
		case RACE_DARK_DWARF:                  /* these guys hate good people */
		case RACE_UNDEAD_VAMPIRE :
		case RACE_UNDEAD_LICH    :
		case RACE_UNDEAD_WIGHT   :
		case RACE_UNDEAD_GHAST   :
		case RACE_UNDEAD_GHOUL   :
		case RACE_UNDEAD_SPECTRE :
			AddHatred(mob,OP_GOOD,1000);
			break;
		case RACE_UNDEAD_ZOMBIE  :
			break;
		case RACE_UNDEAD_SKELETON :
			break;
		case RACE_VEGMAN:
			break;
		case RACE_MFLAYER:
			break;
		case RACE_DARK_ELF:
			AddHatred(mob,OP_RACE,RACE_ELVEN);
			break;
		case RACE_SKEXIE:
			break;
		case RACE_TROGMAN:
			break;
		case RACE_LIZARDMAN:
			break;
		case RACE_SARTAN:
			break;
		case RACE_PATRYN:
			break;
		case RACE_DRAAGDIM:
			break;
		case RACE_ASTRAL:
			break;

		case RACE_HORSE:
			mob->player.weight = 400;
			mob->player.height = 175;
			break;

		case RACE_ORC:
			AddHatred(mob,OP_GOOD,1000);
			AddHatred(mob,OP_RACE,RACE_ELVEN);
			mob->player.weight = 150;
			mob->player.height = 140;
			break;

		case RACE_SMURF:
			mob->player.weight = 5;
			mob->player.height = 10;
			break;

		case RACE_GOBLIN:
		case RACE_GNOLL:
			AddHatred(mob,OP_GOOD,1000);
			AddHatred(mob,OP_RACE,RACE_DWARF);
			break;

		case RACE_ENFAN:
			mob->player.weight = 120;
			mob->player.height = 100;
			break;

		case RACE_LABRAT:
			break;
		case RACE_INSECT:
			break;
		case RACE_ARACHNID:
			break;
		case RACE_REPTILE:
			break;
		case RACE_DINOSAUR:
			break;
		case RACE_FISH:
			break;
		case RACE_PREDATOR:
			break;
		case RACE_SNAKE:
			break;
		case RACE_HERBIV:
			break;
		case RACE_VEGGIE:
			break;
		case RACE_ELEMENT:
			break;
		case RACE_PRIMATE:
			break;

		case RACE_GOLEM:
			mob->player.weight = 10+GetMaxLevel(mob)*GetMaxLevel(mob)*2;
			mob->player.height = 20+MIN(mob->player.weight,600);
			break;

		case RACE_DRAGON:
		case RACE_DRAGON_RED    :
		case RACE_DRAGON_BLACK  :
		case RACE_DRAGON_GREEN  :
		case RACE_DRAGON_WHITE  :
		case RACE_DRAGON_BLUE   :
		case RACE_DRAGON_SILVER :
		case RACE_DRAGON_GOLD   :
		case RACE_DRAGON_BRONZE :
		case RACE_DRAGON_COPPER :
		case RACE_DRAGON_BRASS  :
			mob->player.weight = MAX(60, GetMaxLevel(mob)*GetMaxLevel(mob)*2);
			mob->player.height = 100+ MIN(mob->player.weight, 500);
			break;

		case RACE_BIRD:
		case RACE_PARASITE:
		case RACE_SLIME:
			mob->player.weight = GetMaxLevel(mob)*(GetMaxLevel(mob)/5);
			mob->player.height = 10*GetMaxLevel(mob);
			break;


		case RACE_GHOST:
			mob->player.weight = GetMaxLevel(mob)*(GetMaxLevel(mob)/5);
			mob->player.height = 10*GetMaxLevel(mob);
			break;
		case RACE_TROLL:
			AddHatred(mob,OP_GOOD,1000);
			mob->player.height = 200+GetMaxLevel(mob)*15;
			mob->player.weight = (int)(mob->player.height * 1.5);
			break;

		case RACE_GIANT:
		case RACE_GIANT_HILL   :
		case RACE_GIANT_FROST  :
		case RACE_GIANT_FIRE   :
		case RACE_GIANT_CLOUD  :
		case RACE_GIANT_STORM  :
			mob->player.height = 200+GetMaxLevel(mob)*15;
			mob->player.weight = (int)(mob->player.height * 1.5);
			AddHatred(mob,OP_RACE,RACE_DWARF);
			break;

		case RACE_DEVIL:
		case RACE_DEMON:
			AddHatred(mob,OP_GOOD,1000);
			mob->player.height = 200+GetMaxLevel(mob)*15;
			mob->player.weight = (int)(mob->player.height * 1.5);
			break;


		case RACE_PLANAR:
			mob->player.height = 200+GetMaxLevel(mob)*15;
			mob->player.weight = (int)(mob->player.height * 1.5);
			break;

		case RACE_GOD:
			break;
		case RACE_TREE:
			break;
		case RACE_TYTAN:
			mob->player.weight = MAX(500, GetMaxLevel(mob)*GetMaxLevel(mob)*10);
			mob->player.height = GetMaxLevel(mob)/2*100;
			break;

		case RACE_HALF_ELVEN:
		case RACE_HALF_OGRE:
		case RACE_HALF_ORC:
		case RACE_HALF_GIANT:
			break;
		} /* end switch */
	}
	else { /* !IS_NPC( mob ) */
		switch(GET_RACE(mob)) {
		case RACE_ORC:
		case RACE_GOBLIN:
		case RACE_TROLL:
		case RACE_DARK_DWARF:
		case RACE_DEEP_GNOME:
		case RACE_DEMON:
			/* Soft clamp di classe puo' trattenere paladino/ranger/druido. */
			set_alignment(mob, -1000, false);
			break;
		default:
			break;
		}
	}
}

int check_nomagic(struct char_data* ch, const char* msg_ch, const char* msg_rm) {
	struct room_data* rp;

	rp = real_roomp(ch->in_room);
	if(rp && rp->room_flags&NO_MAGIC) {
		if(msg_ch) {
			send_to_char(msg_ch, ch);
		}
		if(msg_rm) {
			act(msg_rm, TRUE, ch, 0, 0, TO_ROOM);
		}
		return 1;
	}
	return 0;
}

int check_nomind(struct char_data* ch, const char* msg_ch, const char* msg_rm) {
	struct room_data* rp;

	rp = real_roomp(ch->in_room);
	if(rp && rp->room_flags&NO_MIND) {
		if(msg_ch) {
			send_to_char(msg_ch, ch);
		}
		if(msg_rm) {
			act(msg_rm, TRUE, ch, 0, 0, TO_ROOM);
		}
		return 1;
	}
	return 0;
}

int NumCharmedFollowersInRoom(struct char_data* ch) {
	struct char_data* t;
	long count = 0;
	struct room_data* rp;

	rp = real_roomp(ch->in_room);
	if(rp) {
		count=0;
		for(t = rp->people; t; t= t->next_in_room) {
			if(IS_AFFECTED(t, AFF_CHARM) && (t->master == ch)) {
				count++;
			}
		}
		return(count);
	}
	else {
		return(0);
	}

	return(0);
}


struct char_data* FindMobDiffZoneSameRace(struct char_data* ch) {
	int num;
	struct char_data* t;
	struct room_data* rp1,*rp2;

	num = number(1,100);

	for(t=character_list; t; t=t->next, num--) {
		if(GET_RACE(t) == GET_RACE(ch) && IS_NPC(t) && !IS_PC(t) && num==0) {
			rp1 = real_roomp(ch->in_room);
			rp2 = real_roomp(t->in_room);
			if(rp1->zone != rp2->zone) {
				return(t);
			}
		}
	}
	return(0);
}

int NoSummon(struct char_data* ch) {
	struct room_data* rp;

	rp = real_roomp(ch->in_room);
	if(!rp) {
		return(TRUE);
	}

	if(procarea_is_generated_room(ch->in_room) && !IS_DIO_MINORE(ch)) {
		if(IS_PC(ch)) {
			send_to_char(
				"Sei dentro una $c0015Dimensione Effimera$c0007: nessuna evocazione puo' varcarne i confini.\n\r",
				ch);
		}
		return(TRUE);
	}

	if(ROOM_NO_SUMMON(rp)&& !IS_DIO_MINORE(ch)) {
		if(IS_PC(ch)) {
			send_to_char("Cryptic powers block your summons.\n\r", ch);
		}
		return(TRUE);
	}

	if(IS_SET(rp->room_flags, TUNNEL)) {
		if(IS_PC(ch)) {
			send_to_char("Strange forces collide in your brain,\n\r", ch);
			send_to_char("Laws of nature twist, and dissipate before\n\r", ch);
			send_to_char("your eyes, strange ideas wrestle with green furry\n\r", ch);
			send_to_char("things, which are crawling up your super-ego...\n\r", ch);
			send_to_char("  You lose a sanity point.\n\r\n\r", ch);
			send_to_char("  OOPS!  Sorry, wronge Genre.  :-) \n\r", ch);
		}
		return(TRUE);
	}

	return(FALSE);
}

bool MobCanSummonHere(struct char_data* ch) {
	if(ch == nullptr) {
		return false;
	}
	if(IS_DIO_MINORE(ch)) {
		return true;
	}
	struct room_data* rp = real_roomp(ch->in_room);
	if(rp == nullptr) {
		return false;
	}
	if(procarea_is_generated_room(ch->in_room) || ROOM_NO_SUMMON(rp) ||
	   IS_SET(rp->room_flags, TUNNEL)) {
		return false;
	}
	return true;
}

bool BlockInstanceTravelSelf(struct char_data* ch, long room_nr) {
	if(ch == nullptr || !procarea_is_generated_room(room_nr)) {
		return false;
	}
	send_to_char(
		"Sei dentro una $c0015Dimensione Effimera$c0007: questa magia non puo' varcarne i confini.\n\r",
		ch);
	return true;
}

bool BlockInstanceTravelSelf(struct char_data* ch, struct room_data* rp) {
	if(ch == nullptr) {
		return false;
	}
	const long room_nr = (rp != nullptr) ? rp->number : ch->in_room;
	return BlockInstanceTravelSelf(ch, room_nr);
}

bool BlockInstanceTravelOther(struct char_data* ch, long room_nr) {
	if(ch == nullptr || !procarea_is_generated_room(room_nr)) {
		return false;
	}
	send_to_char(
		"La $c0015Dimensione Effimera$c0007 avvolge chi cerchi: non riesci a raggiungerlo.\n\r",
		ch);
	return true;
}

bool BlockInstanceTravelOther(struct char_data* ch, struct room_data* rp) {
	if(rp == nullptr) {
		return false;
	}
	return BlockInstanceTravelOther(ch, rp->number);
}

bool BlockInstanceAstral(struct char_data* ch, long room_nr) {
	if(ch == nullptr || !procarea_is_generated_room(room_nr)) {
		return false;
	}
	send_to_char(
		"La bruma della $c0015Dimensione Effimera$c0007 ti separa dai $c0012piani astrali$c0007.\n\r",
		ch);
	return true;
}

bool BlockInstanceAstral(struct char_data* ch, struct room_data* rp) {
	if(rp == nullptr) {
		return false;
	}
	return BlockInstanceAstral(ch, rp->number);
}

bool BlockOffPmpTravel(struct char_data* ch, int room_nr, bool other, bool english) {
	/* Dimensione Effimera: fuori = viaggio normale; dentro = blocco; verso dentro = blocco. */
	if(other) {
		if(BlockInstanceTravelOther(ch, static_cast<long>(room_nr))) {
			return true;
		}
	}
	else if(BlockInstanceTravelSelf(ch, static_cast<long>(room_nr))) {
		return true;
	}

	if(IsOnPmp(room_nr)) {
		return false;
	}

	if(other) {
		send_to_char(english ?
						 "They're on an extra-dimensional plane!\n\r" :
						 "E' in un altro piano dimensionale!\n\r",
					 ch);
	}
	else {
		send_to_char(english ?
						 "You're on an extra-dimensional plane!\n\r" :
						 "Sei in un piano extra-dimensionale!\n\r",
					 ch);
	}
	return true;
}

int GetNewRace(struct char_file_u* s) {
	int ok, newrace, i;
	ok = FALSE ;
	while(1) {
		newrace = number(1, MAX_RACE);
		switch(newrace) {
		/* we allow these races to be used in reincarnations */
		case RACE_HUMAN:
		case RACE_ELVEN:
		case RACE_DWARF:
		case RACE_HALFLING:
		case RACE_GNOME:
		case RACE_ORC:
		case RACE_DARK_ELF:
		case RACE_MFLAYER:
		case RACE_DARK_DWARF:
		case RACE_DEEP_GNOME:
		case RACE_GNOLL:
		case RACE_GOLD_ELF:
		case RACE_WILD_ELF:
		case RACE_SEA_ELF:
		case RACE_LIZARDMAN:
		case RACE_HALF_ELVEN:
		case RACE_HALF_OGRE:
		case RACE_HALF_ORC:
		case RACE_HALF_GIANT:
		case RACE_GIANT_HILL:
		case RACE_GIANT_FROST:
		case RACE_GIANT_FIRE:
		case RACE_GIANT_CLOUD:
		case RACE_GIANT_STORM:
		case RACE_ROO:
		case RACE_PRIMATE:
		case RACE_GOBLIN:
		case RACE_TROLL:
		case RACE_DEMON:
			ok = TRUE;
			break;
		/* not a valid race, try again */
		default:
			ok = FALSE;
			break;
		}

		if(ok) {
			for(i = 0; i < MAX_CLASS; i++) {
				if(RacialMax[ newrace ][ i ] < (s->level[ i ] - 10) && s->level[i] > 0) {
					ok = FALSE;
					break;
				}
			}
		}
		if(ok) {
			/* Se la classe e' okay, provvedo a riportare gli xp al max razziale della
			 * classe messa peggio
			 * */
			// mudlog( LOG_CHECK, "XP totali: %d ", s->points.exp ) ;
			int xplimit;
			int curlevel;
			for(i = 0; i < MAX_CLASS; i++) {
				if(s->level[i] > 0) {
					curlevel=RacialMax[newrace][i] ;
					if(curlevel > 1)
//  mudlog( LOG_CHECK, "Livello attuale: %d ", curlevel ) ;
					{
						xplimit=titles[i][curlevel].exp;
//  mudlog( LOG_CHECK, "Limite Xp per questa classe: %d ", xplimit ) ;
						s->points.exp=MIN(s->points.exp,(xplimit+(s->points.exp/2)));
//  mudlog( LOG_CHECK, "Xp Modificati in: %d ", s->points.exp ) ;
					}
				}
			}
			break ;
		}
	} /* while */
	return(newrace);
}

int GetApprox(int num, int perc) {
	/* perc = 0 - 100 */
	int adj, r;
	float fnum, fadj;

	adj = 100 - perc;
	if(adj < 0) {
		adj = 0;
	}
	adj *=2;  /* percentage of play (+- x%) */

	r = number(1,adj);

	perc += r;

	fnum = (float)num;
	fadj = (float)perc*2;
	fnum *= (float)(fadj/(200.0));

	num = (int)fnum;

	return(num);
}

int MountEgoCheck(struct char_data* ch, struct char_data* horse) {
	int ride_ego, drag_ego, align, check;

	if(IsDragon(horse)) {
		if(ch->skills) {
			drag_ego = GetMaxLevel(horse)*2;
			if(IS_SET(horse->specials.act, ACT_AGGRESSIVE) ||
					IS_SET(horse->specials.act, ACT_META_AGG)) {
				drag_ego += GetMaxLevel(horse);
			}
			ride_ego = ch->skills[SKILL_RIDE].learned/10 + GetMaxLevel(ch)/2;
			if(IS_AFFECTED(ch, AFF_DRAGON_RIDE)) {
				ride_ego += ((GET_INT(ch) + GET_WIS(ch))/2);
			}
			align = GET_ALIGNMENT(ch) - GET_ALIGNMENT(horse);
			if(align < 0) {
				align = -align;
			}
			align/=100;
			align -= 5;
			drag_ego += align;
			if(GET_HIT(horse) > 0) {
				drag_ego -= GET_MAX_HIT(horse)/GET_HIT(horse);
			}
			else {
				drag_ego = 0;
			}
			if(GET_HIT(ch) > 0) {
				ride_ego -= GET_MAX_HIT(ch)/GET_HIT(ch);
			}
			else {
				ride_ego = 0;
			}

			check = drag_ego+number(1,10)-(ride_ego+number(1,10));
			return(check);

		}
		else {
			return(-GetMaxLevel(horse));
		}
	}
	else {
		if(!ch->skills) {
			return(-GetMaxLevel(horse));
		}

		drag_ego = GetMaxLevel(horse);

		if(drag_ego > 15) {
			drag_ego *= 2;
		}

		ride_ego = ch->skills[SKILL_RIDE].learned/10 + GetMaxLevel(ch);

		if(IS_AFFECTED(ch, AFF_DRAGON_RIDE)) {
			ride_ego += (GET_INT(ch) + GET_WIS(ch));
		}
		check = drag_ego+number(1,5)-(ride_ego+number(1,10));
		return(check);
	}
}

int RideCheck(struct char_data* ch, int mod) {
	if(ch->skills) {
		if(!IS_AFFECTED(ch, AFF_DRAGON_RIDE)) {
			if(number(1,70) > MIN(100, ch->skills[SKILL_RIDE].learned) + mod) {
				if(number(1, 91 - mod) >
						MIN(100, ch->skills[SKILL_RIDE].learned) / 2) {
					if(ch->skills[SKILL_RIDE].learned < 90) {
						send_to_char("You learn from your mistake\n\r", ch);
						ch->skills[SKILL_RIDE].learned += 2;
					}
				}
				return(FALSE);
			}
			return(TRUE);
		}
		else {
			if(number(1, 70) > (MIN(100, ch->skills[SKILL_RIDE].learned) +
								GET_LEVEL(ch, BestMagicClass(ch)) + mod)) {
				return(FALSE);
			}
		}
	}
	else {
		return(FALSE);
	}
	return TRUE;
}

void FallOffMount(struct char_data* ch, struct char_data* h) {
	act("$n loses control and falls off of $N", FALSE, ch, 0, h, TO_NOTVICT);
	act("$n loses control and falls off of you", FALSE, ch, 0, h, TO_VICT);
	act("You lose control and fall off of $N", FALSE, ch, 0, h, TO_CHAR);

}

#define ITEM_CLASS ( ITEM_ANTI_CLERIC | ITEM_ANTI_MAGE |                      ITEM_ANTI_THIEF | ITEM_ANTI_FIGHTER |                      ITEM_ANTI_BARBARIAN | ITEM_ANTI_RANGER |                      ITEM_ANTI_PALADIN | ITEM_ANTI_PSI |                      ITEM_ANTI_MONK | ITEM_ANTI_DRUID )

int EqWBits(struct char_data* ch, const unsigned int bits) {
	int i;

	for(i = 0; i < MAX_WEAR; i++) {
		if(ch->equipment[ i ]) {
			if((IS_SET(ch->equipment[ i ]->obj_flags.extra_flags,
					   ITEM_ONLY_CLASS) &&
					IS_SET(ch->equipment[ i ]->obj_flags.extra_flags ^ ITEM_CLASS,
						   bits)) ||
					(!IS_SET(ch->equipment[ i ]->obj_flags.extra_flags,
							 ITEM_ONLY_CLASS) &&
					 IS_SET(ch->equipment[ i ]->obj_flags.extra_flags, bits)))

			{
				return TRUE;
			}
		}
	}
	return FALSE;
}

int InvWBits(struct char_data* ch, int bits) {
	struct obj_data* o;

	for(o = ch->carrying; o; o = o->next_content) {
		if((IS_SET(o->obj_flags.extra_flags, ITEM_ONLY_CLASS) &&
				IS_SET(o->obj_flags.extra_flags ^ ITEM_CLASS, bits)) ||
				(!IS_SET(o->obj_flags.extra_flags, ITEM_ONLY_CLASS) &&
				 IS_SET(o->obj_flags.extra_flags, bits))) {
			return TRUE;
		}
	}
	return FALSE;
}

int HasWBits(struct char_data* ch, int bits) {
	if(EqWBits(ch, bits)) {
		return(TRUE);
	}
	if(InvWBits(ch, bits)) {
		return(TRUE);
	}
	return(FALSE);
}

void LearnFromMistake(struct char_data* ch, int sknum, int silent, int max) {
	if(!ch->skills) {
		return;
	}

	if(!IS_SET(ch->skills[ sknum ].flags, SKILL_KNOWN)) {
		return;
	}

	if(IS_IMMORTAL(ch)) {
		max = 100;
	}
	else if(HowManyClasses(ch) >= 3) {
		max = MIN(max, 81);
	}
	else if(HowManyClasses(ch) == 2) {
		max = MIN(max, 86);
	}
	else {
		max = MIN(max, 95);
	}

	if(ch->skills[ sknum ].learned < max && ch->skills[ sknum ].learned > 0) {
		if(number(1, 101) > ch->skills[ sknum ].learned / 2) {
			if(!silent) {
				send_to_char("Impari dai tuoi errori.\n\r", ch);
			}
			ch->skills[ sknum ].learned += 1;
			if(ch->skills[ sknum ].learned >= max)
				if(!silent) {
					send_to_char("Hai imparato tutto su questa abilita'!\n\r", ch);
				}
		}
	}
}

/* if (!IsOnPmp(roomnumber)) then they are on another plane! */
int IsOnPmp(int room_nr) {
	/* Tempio DarkStar / piazza: sempre mondo normale (anche se zona errata). */
	if(room_nr == PROCAREA_FOUNTAIN_ROOM || room_nr == PROCAREA_DARKSTAR_TEMPLE) {
		return TRUE;
	}
	/* Stanze della Dimensione Effimera: fuori piano. */
	if(procarea_is_generated_room(room_nr)) {
		return FALSE;
	}
	if(real_roomp(room_nr)) {
		if(!IS_SET(zone_table[real_roomp(room_nr)->zone].reset_mode, ZONE_ASTRAL)) {
			return(TRUE);
		}
		return(FALSE);
	}
	else {
		return(FALSE);
	}

}


int GetSumRaceMaxLevInRoom(struct char_data* ch) {
	struct room_data* rp;
	struct char_data* i;
	int sum=0;

	rp = real_roomp(ch->in_room);

	if(!rp) {
		return(0);
	}

	for(i = rp->people; i; i=i->next_in_room) {
		if(GET_RACE(i) == GET_RACE(ch)) {
			sum += GetMaxLevel(i);
		}
	}
	return(sum);
}

int too_many_followers(struct char_data* ch) {
	struct follow_type* k;
	int max_followers,actual_fol;

	max_followers = (int) chr_apply[(int)GET_CHR(ch) ].num_fol;

	for(k=ch->followers,actual_fol=0; k; k=k->next)
		if(IS_AFFECTED(k->follower, AFF_CHARM)) {
			actual_fol++;
		}

	if(actual_fol < max_followers) {
		return FALSE;
	}
	else {
		return TRUE;
	}
}

int follow_time(struct char_data* ch) {
	int fol_time=0;
	fol_time= (int)(24*GET_CHR(ch)/11);
	return fol_time;
}

int ItemAlignClash(struct char_data* ch, struct obj_data* obj) {
	if((IS_OBJ_STAT(obj, ITEM_ANTI_EVIL) && IS_EVIL(ch)) ||
			(IS_OBJ_STAT(obj, ITEM_ANTI_GOOD) && IS_GOOD(ch)) ||
			(IS_OBJ_STAT(obj, ITEM_ANTI_NEUTRAL) && IS_NEUTRAL(ch))) {
		return(TRUE);
	}
	return(FALSE);
}

int ItemEgoClash(struct char_data* ch, struct obj_data* obj, int bon) {

#if EGO
	int obj_ego, p_ego, tmp;

	obj_ego = obj->obj_flags.cost;

	if(obj->obj_flags.type_flag == ITEM_KEY ||
			obj->obj_flags.type_flag == ITEM_SCROLL ||
			obj->obj_flags.type_flag == ITEM_POTION ||
			obj->obj_flags.type_flag == ITEM_TREASURE ||
			obj->obj_flags.type_flag == ITEM_MONEY) {
		return 0;
	}

	if(obj_ego >= MIN_COST_ITEM_EGO || obj_ego < 0) {

		if(obj_ego < 0) {
			obj_ego = 50000;
		}

		obj_ego /= 500;

		/*  alignment stuff */

		if(IS_OBJ_STAT(obj, ITEM_ANTI_GOOD) ||
				IS_OBJ_STAT(obj, ITEM_ANTI_EVIL)) {
			if(IS_NEUTRAL(ch)) {
				obj_ego += obj_ego / 4;
			}
		}

		if(IS_PC(ch)) {
			p_ego = GetMaxLevel(ch) + HowManyClasses(ch);

			if(p_ego > 40) {
				p_ego = 588 + (p_ego - 40) * 2;
			}
			else if(p_ego > 30) {
				p_ego *= p_ego - 29;
			}
			else if(p_ego > 20) {
				p_ego += p_ego - 20;
			}

		}
		else {
			p_ego = 10000;
		}

		tmp = (p_ego * ((GET_INT(ch) + GET_WIS(ch)) / 2 - 12)) / 10;
		tmp = MAX(0, tmp);

		if(p_ego > 20 && tmp > 0) {
			tmp *= GET_HIT(ch);
			tmp /= GET_MAX_HIT(ch);
		}


		return(p_ego + tmp + bon - obj_ego - number(0, 2));
	}

	return(1);
#else
	return(0);

#endif
}

void IncrementZoneNr(int nr) {
	struct char_data* c;

	if(nr > top_of_zone_table) {
		return;
	}

	if(nr >= 0) {
		for(c = character_list; c; c=c->next) {
			if(c->specials.zone >= nr) {
				c->specials.zone++;
			}
		}
	}
	else {
		for(c = character_list; c; c=c->next) {
			if(c->specials.zone >= nr) {
				c->specials.zone--;
			}
		}
	}
}

int IsDarkOutside(struct room_data* rp) {

	if(gLightLevel >= 4) {
		return FALSE;
	}

	if(IS_SET(rp->room_flags, INDOORS) || IS_SET(rp->room_flags, DEATH)) {
		return FALSE;
	}

	if(rp->sector_type == SECT_FOREST || rp->sector_type == SECT_DARKCITY) {
		if(gLightLevel > 1) {
			return FALSE;
		}
	}
	else {
		if(gLightLevel > 0) {
			return FALSE;
		}
	}
	return TRUE;
}

int anti_barbarian_stuff(struct obj_data* obj_object) {
	if(IS_OBJ_STAT(obj_object, ITEM_GLOW)  ||
			IS_OBJ_STAT(obj_object, ITEM_HUM) ||
			IS_OBJ_STAT(obj_object, ITEM_MAGIC) ||
			IS_OBJ_STAT(obj_object, ITEM_BLESS) ||
			IS_OBJ_STAT(obj_object, ITEM_NODROP)) {
		return TRUE;
	}
	else {
		return FALSE;
	}
}

int CheckGetBarbarianOK(struct char_data* ch, struct obj_data* obj_object) {
	if(GET_LEVEL(ch,BARBARIAN_LEVEL_IND) != 0 &&
			anti_barbarian_stuff(obj_object) && GetMaxLevel(ch) < IMMORTALE) {
		act("Percepisci la magia su $p e rabbrividisci disgustat$b.", FALSE, ch,
			obj_object, 0, TO_CHAR);
		act("$n scuote la testa e si rifiuta di prendere $p.", TRUE, ch,
			obj_object, 0, TO_ROOM);
		return FALSE;
	}

	return TRUE;
}

int CheckGiveBarbarianOK(struct char_data* ch,struct char_data* vict,
						 struct obj_data* obj) {
	if(GET_LEVEL(vict,BARBARIAN_LEVEL_IND) != 0 &&
			anti_barbarian_stuff(obj) && GetMaxLevel(vict)<IMMORTALE) {
		if(AWAKE(vict)) {

			act("Percepisci la magia su $p e rifiuti l'offerta di $N.", FALSE,
				vict, obj, ch, TO_CHAR);
			act("$n scuote la testa e si rifiuta di prendere $p da $N.", TRUE,
				vict, obj, ch, TO_NOTVICT);
			act("$n scuote la testa e si rifiuta di prendere $p.", TRUE,
				vict, obj, ch, TO_VICT);
		}
		else {
			act("Forse e' meglio non dare $p a $N neanche se dorme.", FALSE, ch,
				obj, vict, TO_CHAR);
		}

		return FALSE;
	}

	return(TRUE);
}

int CheckEgoEquip(struct char_data* ch, struct obj_data* obj) {
	int j=0;

	if(!obj || !ch) {
		mudlog(LOG_SYSERR, "!obj || !ch in CheckEgoEquip, utility.c");
		return(FALSE);
	}

	/*
	 * if the item is limited, check its ego.
	 * use some funky function to determine if pc's ego is higher than objs'
	 * ego.. if it is, proceed.. otherwise, deny.
	 */
	j = ItemEgoClash(ch, obj, 0);
	if(j < 0 && GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) {
		act("Non capisci come usare $p.", 0, ch, obj, 0, TO_CHAR);

		if(j < -10) {
			if(obj->in_obj == nullptr) {
				act("$p ti cade in terra.", 0, ch, obj, 0, TO_CHAR);
				act("$p cade dalle mani di $n.", 0, ch, obj, 0, TO_ROOM);
				if(ch->in_room != NOWHERE) {
					obj_to_room(obj, ch->in_room);
					do_save(ch, "", 0);
				}
				else {
					mudlog(LOG_SYSERR,
						   "Ch->in_room = NOWHERE on anti-ego item! (equip_char)");
				}
			}
		}
		else {
			obj_to_char(obj, ch);
		}

		return(FALSE);
	}
	else {
		return(TRUE);
	}
}

int CheckEgoGet(struct char_data* ch, struct obj_data* obj) {
	int j=0;
	/*
	 * if the item is limited, check its ego.
	 * use some funky function to determine if pc's ego is higher than objs'
	 * ego.. if it is, proceed.. otherwise, deny.
	 */
	j = ItemEgoClash(ch, obj, 0);
	if(j < -10 && GetMaxLevel(ch) < MAESTRO_DEI_CREATORI) {
		act("Non capisci neanche come prendere un oggetto potente come $p.",
			FALSE, ch, obj, 0, TO_CHAR);
		return FALSE;
	}

	return(TRUE);
}

int CheckEgoGive(struct char_data* ch,struct char_data* vict,
				 struct obj_data* obj) {
	int j=0;
	/*
	 * if the item is limited, check its ego.
	 * use some funky function to determine if pc's ego is higher than objs'
	 * ego.. if it is, proceed.. otherwise, deny.
	 */
	j = ItemEgoClash(vict, obj, 0);
	if(j < -10 && GetMaxLevel(vict) < MAESTRO_DEI_CREATORI) {
		if(AWAKE(vict)) {
			act("Hai quasi paura a prendere un oggetto potente come $p.",0,
				vict, obj, 0, TO_CHAR);
			act("$n rabbrividisce e rifiuta $p.", 0, vict, obj, ch, TO_VICT);
		}
		else {
			act("Non riesci a dare $p a $n.", 0, vict, obj, ch, TO_VICT);
		}

		act("$N non riesce a dare $p a $n.",0,vict, obj, ch, TO_NOTVICT);
		return(FALSE);
	}
	else {
		return(TRUE);
	}

}





int IsSpecialized(int sk_num) {
	return(IS_SET(sk_num,SKILL_SPECIALIZED));
}

/* this persons max specialized skills */
int HowManySpecials(struct char_data* ch) {
	int i,ii=0;

	for(i=0; i<MAX_SPL_LIST; i++)
		if(IsSpecialized(ch->skills[i].special)) {
			ii++;
		}
	return(ii);
}

int MAX_SPECIALS(struct char_data* ch) {
	return(GET_INT(ch));
}

int CanSeeTrap(int num,struct char_data* ch) {
	if(HasClass(ch,CLASS_THIEF)) {
		return(affected_by_spell(ch,SPELL_FIND_TRAPS) ||
			   (ch->skills &&
				num < MIN(100, ch->skills[SKILL_FIND_TRAP].learned) &&
				!MOUNTED(ch)));
	}
	if(HasClass(ch,CLASS_RANGER) && OUTSIDE(ch)) {
		return(affected_by_spell(ch,SPELL_FIND_TRAPS) ||
			   (ch->skills &&
				num < MIN(100, ch->skills[SKILL_FIND_TRAP].learned) &&
				!MOUNTED(ch)));
	}

	if(affected_by_spell(ch,SPELL_FIND_TRAPS) && !MOUNTED(ch)) {
		return(TRUE);
	}

	return(FALSE);
}

/* this is where we figure the max limited items the char may rent with
* for his/her current level, pc's wanted it this way. MAX_LIM_ITEMS is in
* structs.h .
* Ho diminuito i limit ancora un po'
* */

int MaxLimited(int lev) {
	if(lev <= 10) {
		return(2);
	}
	else if(lev <= 15) {
		return(4);
	}
	else if(lev <= 20) {
		return(6);
	}
	else if(lev <= 25) {
		return(8);
	}
	else if(lev <= 30) {
		return(10);
	}
	else if(lev <= 35) {
		return(12);
	}
	else if(lev <= 40) {
		return(14);
	}
	else if(lev <= 45) {
		return(16);
	}
	else {
		return(MAX_LIM_ITEMS);
	}
}

int MaxDexForRace(struct char_data* ch) {
	if(GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
		return(25);
	}
	switch(GET_RACE(ch)) {
	case RACE_ELVEN:
	case RACE_WILD_ELF:
	case RACE_GOLD_ELF:
	case RACE_HALFLING:
	case RACE_DEMON:
		return(19);
		break;
	case RACE_DARK_ELF:
	case RACE_GOD:
		return(20);
		break;
	case RACE_DWARF:
	case RACE_HALF_OGRE:
		return(17);
		break;
	case RACE_HALF_GIANT:
		return(16);
		break;
	default:
		return(18);
		break;
	}/* end switch */
}

int MaxIntForRace(struct char_data* ch) {
	if(GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
		return(25);
	}
	switch(GET_RACE(ch)) {
	case RACE_GOLD_ELF:
	case RACE_DEMON:
	case RACE_GOD:
	case RACE_GNOME :
		return(19);
		break;
	case RACE_HALF_GIANT:
	case RACE_HALF_OGRE:
		return(17);
		break;

	default:
		return(18);
		break;
	}/* end switch */
}

int MaxWisForRace(struct char_data* ch) {
	if(GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
		return(25);
	}
	switch(GET_RACE(ch)) {
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
	case RACE_GNOME:
	case RACE_DEMON:
		return(17);
		break;
	case RACE_HALF_GIANT:
		return(17);
		break;
	default:
		return(18);
		break;
	}/* end switch */
}

int MaxConForRace(struct char_data* ch) {
	if(GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
		return(25);
	}
	switch(GET_RACE(ch)) {
	case RACE_HALF_ORC:
	case RACE_DWARF:
	case RACE_GOD:
	case RACE_HALF_OGRE:
		return(19);
		break;
	case RACE_ELVEN:
	case RACE_GOLD_ELF:
	case RACE_SEA_ELF:
	case RACE_DARK_ELF:
		return(17);
		break;
	default:
		return(18);
		break;
	}/* end switch */
}

int MaxChrForRace(struct char_data* ch) {
	if(GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
		return(25);
	}
	switch(GET_RACE(ch)) {
	case RACE_HALF_ORC:
	case RACE_ORC:
	case RACE_DARK_ELF:
	case RACE_DWARF:
	case RACE_DARK_DWARF:
		return(17);
		break;
	case RACE_DEMON:
		return(15);
		break;
	default:
		return(18);
		break;
	}/* end switch */
}

int MaxStrForRace(struct char_data* ch) {

	if(GetMaxLevel(ch) >= MAESTRO_DEL_CREATO) {
		return(25);
	}

	switch(GET_RACE(ch)) {
	case RACE_TROLL:
	case RACE_GOD:
	case RACE_HALF_GIANT:
		return(19);
		break;

	case RACE_HALFLING:
	case RACE_DEMON:
	case RACE_GOBLIN:
		return(17);
		break;
	default:
		return(18);
		break;
	}/* end switch */
}


int IS_MURDER(struct char_data* ch) {
	if(IS_PC(ch) && IS_SET(ch->player.user_flags,MURDER_1) && !IS_IMMORTAL(ch)) {
		mudlog(LOG_PLAYERS, "%s has the MURDER set.",GET_NAME(ch));
		return (TRUE);
	}
	return(FALSE);
}

int IS_STEALER(struct char_data* ch) {
	if(IS_PC(ch) && IS_SET(ch->player.user_flags,STOLE_1) && !IS_IMMORTAL(ch)) {
		mudlog(LOG_PLAYERS, "%s has STOLE set.",GET_NAME(ch));
		return(TRUE);
	}
	return(FALSE);
}

int MEMORIZED(struct char_data* ch, int spl) {
	if(ch->skills[ spl ].nummem > 0) {
		return TRUE;
	}
	else if(ch->skills[ spl ].nummem < 0) {
		ch->skills[ spl ].nummem = 0;
	}
	return FALSE;
}

void FORGET(struct char_data* ch, int spl) {
	if(ch->skills[ spl ].nummem) {
		ch->skills[ spl ].nummem -= 1;
	}
}

/* return the amount max a person can memorize a single spell */
int SpellpowerFromInt(const struct char_data* ch) {
	if(ch == nullptr) {
		return 0;
	}
	const int intel = static_cast<int>(GET_INT(ch));
	return (intel > SPELLPOWER_INT_BASELINE) ? (intel - SPELLPOWER_INT_BASELINE) : 0;
}

int SpellpowerTotal(const struct char_data* ch) {
	if(ch == nullptr) {
		return 0;
	}
	return static_cast<int>(GET_BASE_SPELLPOWER(ch)) +
		   static_cast<int>(GET_EQ_SPELLPOWER(ch)) + SpellpowerFromInt(ch);
}

int SpellpowerMajorHealBonus(struct char_data* ch) {
	const int sp = SpellpowerTotal(ch);
	if(sp <= 0) {
		return 0;
	}
	switch(HowManyClasses(ch)) {
	case 1:
		return sp * 3;
	case 2:
		return sp * 2;
	default:
		return sp;
	}
}

int SpellpowerMinorCureBonus(struct char_data* ch) {
	const int sp = SpellpowerTotal(ch);
	if(sp <= 0) {
		return 0;
	}
	switch(HowManyClasses(ch)) {
	case 1:
		return sp;
	case 2:
		return sp / 2;
	default:
		return sp / 3;
	}
}

int SpellpowerOffensiveBonus(struct char_data* ch) {
	const int sp = SpellpowerTotal(ch);
	if(sp <= 0) {
		return 0;
	}
	switch(HowManyClasses(ch)) {
	case 1:
		return dice(sp, 8);
	case 2:
		return dice(sp, 5);
	default:
		return dice(sp, 3);
	}
}

int SpellpowerAoeBonus(struct char_data* ch) {
	const int sp = SpellpowerTotal(ch);
	if(sp <= 0) {
		return 0;
	}
	switch(HowManyClasses(ch)) {
	case 1:
		return dice(sp, 5);
	case 2:
		return dice(sp, 3);
	default:
		return dice(sp, 2);
	}
}

static bool SpellpowerDispelEligible(struct char_data* ch) {
	if(ch == nullptr) {
		return false;
	}
	/* Caster puro: mono mage/cleric/druid/psi/sorc oppure multi solo tra classi magiche (es. cleric/mage). */
	return IS_CASTER_N(ch);
}

int SpellpowerDispelLevelBonus(struct char_data* ch) {
	if(!SpellpowerDispelEligible(ch)) {
		return 0;
	}
	/* Solo mono, e solo se mono_band e' off (soglia auto legacy).
	 * Con mono_band le fasce gestiscono l'auto; la seconda chance non usa questo bonus. */
	if(HowManyClasses(ch) > 1) {
		return 0;
	}
	const DispelBalanceConfig& cfg = dispel_balance_config();
	if(cfg.mono_band) {
		return 0;
	}
	const int over = SpellpowerTotal(ch) - cfg.sp_baseline;
	if(over <= 0) {
		return 0;
	}
	const int bonus = over / 10;
	return bonus > cfg.level_bonus_cap ? cfg.level_bonus_cap : bonus;
}

int SpellpowerDispelPctBonus(struct char_data* ch, struct char_data* victim) {
	if(!SpellpowerDispelEligible(ch) || victim == nullptr) {
		return 0;
	}
	/* Stessa formula per mono e cl/mu: niente bonus fasce nel diff. */
	const DispelBalanceConfig& cfg = dispel_balance_config();
	const int over = SpellpowerTotal(ch) - cfg.sp_baseline;
	if(over <= 0) {
		return 0;
	}
	const int diff = GetMaxLevel(victim) - GetMaxLevel(ch);
	int div = 1;
	if(cfg.soft) {
		div = diff / 2 + 1;
	} else {
		div = diff;
	}
	if(div < 1) {
		div = 1;
	}
	int pct = over / div;
	if(pct > cfg.pct_cap) {
		pct = cfg.pct_cap;
	}
	if(pct < 0) {
		pct = 0;
	}
	if(GetMaxLevel(victim) >= cfg.high_level) {
		pct = (pct * cfg.high_level_pct) / 100;
	}
	return pct;
}

namespace {
/* 1o tiro (1d100, valido per tutti inclusi i monoclasse):
 * chance = clamp(max(1, save) * 5 + dispel_bonus + crystal_bonus
 *                - diff * level_diff_penalty, 0, 100)
 * Ritorna 0 se la vittima ha auto_save. */
int DispelFirstRollChance(struct char_data* ch, struct char_data* victim) {
	bool auto_save = false;
	const int save = effective_save_spell(victim, SAVING_SPELL, &auto_save);
	if(auto_save) {
		return 0;
	}
	const DispelBalanceConfig& cfg = dispel_balance_config();
	const int diff = std::max(0, GetMaxLevel(victim) - GetMaxLevel(ch));
	const int dispel_bonus =
		IS_PC(ch) ? std::max(0, static_cast<int>(ch->overedit_dispel_bonus)) : 0;
	const int crystal_bonus = procarea_dispel_chance_bonus(victim);
	const int base = std::max(1, save) * 5;
	return std::clamp(base + dispel_bonus + crystal_bonus - diff * cfg.level_diff_penalty, 0,
					  100);
}
} // namespace

bool DispelAffectSucceeded(struct char_data* ch, struct char_data* victim, bool auto_dispel) {
	if(ch == nullptr || victim == nullptr) {
		return false;
	}
	if(auto_dispel) {
		return true;
	}
	const int chance_1 = DispelFirstRollChance(ch, victim);
	if(chance_1 > 0 && number(1, 100) <= chance_1) {
		return true;
	}
	/* 2o tiro (1d100): seconda chance da Spellpower (solo caster puri). */
	const int pct = SpellpowerDispelPctBonus(ch, victim);
	return pct > 0 && number(1, 100) <= pct;
}

bool DispelHasAnyChance(struct char_data* ch, struct char_data* victim, bool auto_dispel) {
	if(ch == nullptr || victim == nullptr) {
		return false;
	}
	if(auto_dispel) {
		return true;
	}
	return DispelFirstRollChance(ch, victim) > 0 || SpellpowerDispelPctBonus(ch, victim) > 0;
}

bool AttackUsesSpellpower(int attacktype) {
	if(attacktype < 0 || attacktype >= TYPE_HIT) {
		return false;
	}
	switch(attacktype) {
	case SKILL_SNEAK:
	case SKILL_HIDE:
	case SKILL_STEAL:
	case SKILL_BACKSTAB:
	case SKILL_PICK_LOCK:
	case SKILL_KICK:
	case SKILL_BASH:
	case SKILL_RESCUE:
	case SKILL_QUIV_PALM:
		return false;
	default:
		break;
	}
	if(attacktype > 0 && attacktype < MAX_SPL_LIST &&
			spell_info[attacktype].spell_pointer != nullptr) {
		return true;
	}
	switch(attacktype) {
	case SKILL_PSIONIC_BLAST:
	case SKILL_MIND_BURN:
	case SKILL_ULTRA_BLAST:
	case SKILL_PSYCHIC_CRUSH:
		return true;
	default:
		return false;
	}
}

bool AttackIsAreaSpell(int attacktype) {
	switch(attacktype) {
	case SPELL_BURNING_HANDS:
	case SPELL_FIREBALL:
	case SPELL_EARTHQUAKE:
	case SPELL_CONE_OF_COLD:
	case SPELL_ICE_STORM:
	case SPELL_FIRESTORM:
	case SPELL_INCENDIARY_CLOUD:
	case SPELL_PRISMATIC_SPRAY:
	case SPELL_SUNRAY:
		return true;
	default:
		return false;
	}
}

namespace {
int g_spellpower_suppress_depth = 0;
} // namespace

SpellpowerSuppressGuard::SpellpowerSuppressGuard() {
	++g_spellpower_suppress_depth;
}

SpellpowerSuppressGuard::~SpellpowerSuppressGuard() {
	if(g_spellpower_suppress_depth > 0) {
		--g_spellpower_suppress_depth;
	}
}

int ApplySpellpowerOffensive(struct char_data* ch, int dam, int attacktype, bool missile) {
	if(ch == nullptr || dam <= 0) {
		return dam;
	}
	if(g_spellpower_suppress_depth > 0) {
		return dam;
	}
	if(missile || AttackUsesSpellpower(attacktype)) {
		if(AttackIsAreaSpell(attacktype)) {
			dam += SpellpowerAoeBonus(ch);
		}
		else {
			dam += SpellpowerOffensiveBonus(ch);
		}
	}
	return dam;
}

int SpellDamageBeforeApply(struct char_data* ch, int base_dam, int attacktype,
						   bool victim_saved, bool zero_on_save) {
	if(ch == nullptr) {
		return base_dam;
	}
	if(zero_on_save && victim_saved) {
		return 0;
	}
	if(base_dam <= 0) {
		return base_dam;
	}
	int dam = ApplySpellpowerOffensive(ch, base_dam, attacktype, true);
	if(victim_saved) {
		dam >>= 1;
	}
	return dam;
}

int MaxCanMemorize(struct char_data* ch, int spell) {
	int BONUS;  /* use this later to figure item bonuses or something */

	if(OnlyClass(ch, CLASS_SORCERER)) {
		BONUS = 2;
	}
	else {
		BONUS = 0;    /* multies get less... */
	}

	if(GET_INT(ch) > 17) {
		BONUS += (GET_INT(ch) - 17);    /* +1 spell per intel over 17 */
	}

	if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 4) {
		return(3 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 11) {
		return(4 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 16) {
		return(5 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 21) {
		return(6 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 26) {
		return(7 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 31) {
		return(8 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 36) {
		return(9 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 41) {
		return(10 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 46) {
		return(11 + BONUS);
	}
	else if(GET_LEVEL(ch, SORCERER_LEVEL_IND) < 52) {
		return(12 + BONUS);
	}
	else { /* should never get here, cept for immos */
		return((int)(GetMaxLevel(ch) / 3));
	}
}




int IS_LINKDEAD(struct char_data* ch) {
	if(IS_PC(ch) && !ch->desc) {
		return(TRUE);
	}

	if(IS_SET(ch->specials.act, ACT_POLYSELF) && !ch->desc) {
		return(TRUE);
	}

	return(FALSE);
}

int IS_UNDERGROUND(struct char_data* ch) {
	struct room_data* rp;

	if((rp = real_roomp(ch->in_room))!=nullptr) {
		if(IS_SET(zone_table[rp->zone].reset_mode, ZONE_UNDER_GROUND)) {
			return(TRUE);
		}
	}

	return(FALSE);
}

void SetDefaultLang(struct char_data* ch) {
	int i;

	switch(GET_RACE(ch)) {
	case RACE_ELVEN:
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
	case RACE_SEA_ELF:
	case RACE_DARK_ELF:
		i = LANG_ELVISH;
		break;
	case RACE_TROLL:
	case RACE_HALF_GIANT:
		i= LANG_GIANTISH;
		break;
	case RACE_HALF_OGRE:
		i=LANG_OGRE;
		break;
	case RACE_HALFLING:
		i=LANG_HALFLING;
		break;
	case RACE_DWARF:
		i=LANG_DWARVISH;
		break;
	case RACE_DEEP_GNOME:
	case RACE_GNOME:
		i=LANG_GNOMISH;
		break;
	default:
		i= LANG_COMMON;
		break;
	} /* end switch */
	ch->skills[i].learned = 95;
	SET_BIT(ch->skills[i].flags,SKILL_KNOWN);

	/* end default langauges sets */
}

int IsMagicSpell(int spell_num) {
	int tmp=FALSE;

	/* using non magic items, since everything else is almost magic */
	/* lot smaller switch this way */
	switch(spell_num) {
	case SKILL_BACKSTAB:
	case SKILL_SNEAK:
	case SKILL_HIDE:
	case SKILL_PICK_LOCK:
	case SKILL_KICK:
	case SKILL_BASH:
	case SKILL_RESCUE:
	case SKILL_FIRST_AID:
	case SKILL_SIGN:
	case SKILL_RIDE:
	case SKILL_SWITCH_OPP:
	case SKILL_DODGE:
	case SKILL_REMOVE_TRAP:
	case SKILL_RETREAT:
	case SKILL_QUIV_PALM:
	case SKILL_SAFE_FALL:
	case SKILL_FEIGN_DEATH:
	case SKILL_HUNT:
	case SKILL_FIND_TRAP:
	case SKILL_SPRING_LEAP:
	case SKILL_DISARM:
	case SKILL_EVALUATE:
	case SKILL_SPY:
	case SKILL_DOORBASH:
	case SKILL_SWIM:
	case SKILL_CONS_UNDEAD:
	case SKILL_CONS_VEGGIE:
	case SKILL_CONS_DEMON:
	case SKILL_CONS_ANIMAL:
	case SKILL_CONS_REPTILE:
	case SKILL_CONS_PEOPLE:
	case SKILL_CONS_GIANT:
	case SKILL_CONS_OTHER:
	case SKILL_DISGUISE:
	case SKILL_CLIMB:
	case SKILL_BERSERK:
	case SKILL_TAN:
	case SKILL_AVOID_BACK_ATTACK:
	case SKILL_FIND_FOOD:
	case SKILL_FIND_WATER:
	case SPELL_PRAYER:
	case SKILL_MEMORIZE:
	case SKILL_BELLOW:
	case SKILL_DOORWAY:
	case SKILL_PORTAL:
	case SKILL_SUMMON:
	case SKILL_INVIS:
	case SKILL_CANIBALIZE:
	case SKILL_FLAME_SHROUD:
	case SKILL_AURA_SIGHT:
	case SKILL_GREAT_SIGHT:
	case SKILL_PSIONIC_BLAST:
	case SKILL_HYPNOSIS:
	case SKILL_MEDITATE:
	case SKILL_SCRY:
	case SKILL_ADRENALIZE:
	case SKILL_RATION:
	case SKILL_HOLY_WARCRY:
	case SKILL_HEROIC_RESCUE:
	case SKILL_DUAL_WIELD:
	case SKILL_PSI_SHIELD:
	case SKILL_EAVESDROP:
	case LANG_COMMON:
	case LANG_ELVISH:
	case LANG_HALFLING:
	case LANG_DWARVISH:
	case LANG_ORCISH:
	case LANG_GIANTISH:
	case LANG_OGRE:
	case LANG_GNOMISH:
	case SKILL_ESP:                                /* end skills */

	case TYPE_HIT:                                /* weapon types here */
	case TYPE_BLUDGEON:
	case TYPE_PIERCE:
	case TYPE_SLASH:
	case TYPE_WHIP:
	case TYPE_CLAW:
	case TYPE_BITE:
	case TYPE_STING:
	case TYPE_CRUSH:
	case TYPE_CLEAVE:
	case TYPE_STAB:
	case TYPE_SMASH:
	case TYPE_SMITE:
	case TYPE_BLAST:
	case TYPE_SUFFERING:
	case TYPE_RANGE_WEAPON:
		tmp = FALSE;        /* these are NOT magical! */
		break;

	default:
		tmp = TRUE; /* default to IS MAGIC */
		break;
	} /* end switch */

	return(tmp);
}


int exist(char* s) {
	int f;

	f = open(s, O_RDONLY);

	if(f > 0) {
		close(f);
		return TRUE;
	}
	else {
		return FALSE;
	}
}


/* Good side just means they are of the first races and on the */
/* general good side of life, it does NOT refer to alignment */
/* only good side people can kill bad side people PC's */
int IsGoodSide(struct char_data* ch) {

	switch(GET_RACE(ch)) {

	case RACE_HUMAN     :
	case RACE_ELVEN     :
	case RACE_GOLD_ELF:
	case RACE_WILD_ELF:
	case RACE_SEA_ELF:
	case RACE_DWARF     :
	case RACE_HALFLING  :
	case RACE_GNOME     :
	case RACE_HALF_ELVEN  :
	case RACE_HALF_OGRE   :
	case RACE_HALF_ORC    :
	case RACE_HALF_GIANT  :
	case RACE_DARK_ELF:
		return(TRUE);
	} /* */

	return(FALSE);
}

/* this just means the PC is a troll/orc or the like not releated to */
/* to alignment what-so-ever */
/* only bad side people can hit and kill good side people PC's */
int IsBadSide(struct char_data* ch) {

	switch(GET_RACE(ch))  {
	case RACE_GOBLIN:
	case RACE_DARK_DWARF:
	case RACE_ORC:
	case RACE_TROLL:
	case RACE_MFLAYER:
		return(TRUE);
	} /* */

	return(FALSE);
}

/* Se PG polimorfato con originale raggiungibile, il PC reale; altrimenti ch. */
char_data* real_pc(char_data* ch) {
	if(ch != nullptr && IS_POLY(ch) && ch->desc != nullptr &&
	   ch->desc->original != nullptr) {
		return ch->desc->original;
	}
	return ch;
}

/* good side can fight bad side people pc to pc fighting only, not used */
/* for NPC fighting to pc fighting */
int CanFightEachOther(struct char_data* ch,struct char_data* ch2) {
	char_data* const a = real_pc(ch);
	char_data* const b = real_pc(ch2);

	if(!IS_PC(a) || !IS_PC(b)) {
		return TRUE;
	}

	if(IS_SET(SystemFlags, SYS_NOKILL)) {
		return FALSE;
	}

	if(in_clan(a, b))
	{
		return FALSE;
	}

	if(IS_SET(a->player.user_flags,RACE_WAR) &&
			IS_SET(b->player.user_flags,RACE_WAR) /* &&
      real_roomp(ch->in_room)->sector_type!=SECT_INSIDE &&
      real_roomp(ch->in_room)->sector_type!=SECT_CITY &&
      real_roomp(ch->in_room)->sector_type!=SECT_WATER_SWIM */
	  ) {
		return TRUE;
	}
	return FALSE;
}


int fighting_in_room(int room_n) {
	struct char_data* ch;
	struct room_data* r;

	r=real_roomp(room_n);

	if(!r) {
		return FALSE;
	}

	for(ch=r->people; ch; ch=ch->next_in_room)
		if(ch->specials.fighting) {
			return TRUE;
		}

	return FALSE;
}


/** Perform breadth first search on rooms from start (in_room) **/
/** until end (tgt_room) is reached. Then return the correct   **/
/** direction to take from start to reach end.                 **/

void DoNothing(void* pDummy) {
	return;
}

bool inRange(int low, int high, int x)
{
    return ((x-high)*(x-low) <= 0);
}

// caricare troppo lo stack (WORLD_SIZE e'
// uguale a 50000)

int IsRoomDistanceInRange(int nFirstRoom, int nSecondRoom, int nRange) {
	struct room_q* tmp_q, *q_head, *q_tail;

	int i, tmp_room, count = 0, bThruDoors;
	struct room_data* herep, *therep;
	struct room_direction_data* exitp;

	/* If start = destination we are done */
	if(nFirstRoom == nSecondRoom) {
		return TRUE;
	}

	if(nRange < 0) {
		bThruDoors = FALSE;
		nRange = - nRange;
	}
	else {
		bThruDoors = TRUE;
	}


	memset(aRoom, 0, sizeof(aRoom));
	aRoom[ nFirstRoom ] = -1;

	/* initialize queue */
	q_head = static_cast<struct room_q*>(malloc(sizeof(struct room_q)));
	q_tail = q_head;
	q_tail->room_nr = nFirstRoom;
	q_tail->next_q = 0;

	while(q_head) {
		herep = real_roomp(q_head->room_nr);
		/* for each room test all directions */
		for(i = 0; i <= 5; i++) {
			exitp = herep->dir_option[ i ];
			if(exit_ok(exitp, &therep) &&
					exitp->to_room != NOWHERE &&
					(bThruDoors || !IS_SET(exitp->exit_info, EX_CLOSED))) {
				/* next room */
				tmp_room = herep->dir_option[ i ]->to_room;
				if(tmp_room != nSecondRoom) {
					/* shall we add room to queue ? */
					/* count determines total breadth and depth */
					if(!aRoom[ tmp_room ] && count < nRange) {
						count++;
						/* mark room as visted and put on queue */

						tmp_q = static_cast<struct room_q*>(malloc(sizeof(struct room_q)));
						tmp_q->room_nr = tmp_room;
						tmp_q->next_q = 0;
						q_tail->next_q = tmp_q;
						q_tail = tmp_q;

						/* ancestor for first layer is the direction */
						aRoom[ tmp_room ] = aRoom[ q_head->room_nr ] == -1 ?
											i + 1 : aRoom[ q_head->room_nr ];
					}
				}
				else {
					/* have reached our goal so free queue */
					tmp_room = q_head->room_nr;
					for(; q_head; q_head = tmp_q) {
						tmp_q = q_head->next_q;
						free(q_head);
					}

					return TRUE;
				}
			}
		}

		/* free queue head and point to next entry */
		tmp_q = q_head->next_q;
		free(q_head);
		q_head = tmp_q;
	}
	/* couldn't find path */
	return FALSE;
}


void RecurseRoom(long lInRoom, int iLevel, int iMaxLevel,
				 unsigned char* achVisitedRooms) {
	if(iLevel == 0) {
		achVisitedRooms[ lInRoom ] = 1;
	}
	if(iLevel < iMaxLevel) {
		for(int iEx = 0; iEx < 6; iEx++) {
			struct room_direction_data* pExit;
			pExit = real_roomp(lInRoom)->dir_option[ iEx ];
			if(pExit && real_roomp(pExit->to_room) &&
					(!achVisitedRooms[ pExit->to_room ] ||
					 achVisitedRooms[ pExit->to_room ] > iLevel + 1)) {
				achVisitedRooms[ pExit->to_room ] = iLevel + 1;
				RecurseRoom(pExit->to_room, iLevel + 1, iMaxLevel, achVisitedRooms);
			}
		}
	}
}

bool RecurseRoomChar(long lInRoom, int iLevel, int iMaxLevel,
					 unsigned char* achVisitedRooms, char_data* pChar) {
	if(pChar->in_room == lInRoom) {
		return TRUE;
	}

	if(iLevel == 0) {
		achVisitedRooms[ lInRoom ] = 1;
	}
	if(iLevel < iMaxLevel) {
		for(int iEx = 0; iEx < 6; iEx++) {
			struct room_direction_data* pExit;
			pExit = real_roomp(lInRoom)->dir_option[ iEx ];
			if(pExit && real_roomp(pExit->to_room) &&
					(!achVisitedRooms[ pExit->to_room ] ||
					 achVisitedRooms[ pExit->to_room ] > iLevel + 1)) {
				achVisitedRooms[ pExit->to_room ] = iLevel + 1;
				if(RecurseRoomChar(pExit->to_room, iLevel + 1, iMaxLevel,
								   achVisitedRooms, pChar)) {
					return TRUE;
				}
			}
		}
	}
	return FALSE;
}

bool IsCharInRange(char_data* pChar, char_data* pTarget, int iRange) {
	unsigned char achVisitedRooms[WORLD_SIZE];
	memset(achVisitedRooms, 0, WORLD_SIZE * sizeof(unsigned char));
	bool bRetValue = RecurseRoomChar(pChar->in_room, 0, iRange,
									 achVisitedRooms, pTarget);
	return bRetValue;
}

bool ThereIsPCInRoom(long lRoom) {
	if(real_roomp(lRoom)) {
		for(char_data* pChar = real_roomp(lRoom)->people; pChar;
				pChar = pChar->next_in_room)
			if(IS_PC(pChar)) {
				return TRUE;
			}
	}
	return FALSE;
}
int HowManyPCInRoom(long lRoom) {
	int r=0;
	if(real_roomp(lRoom)) {
		for(char_data* pChar = real_roomp(lRoom)->people; pChar;
				pChar = pChar->next_in_room)
			if(IS_PC(pChar)) {
				r++;
			}
	}
	return r;
}

bool CanSeePCInRoom(char_data* pMob) {
	long lRoom = pMob->in_room;
	if(real_roomp(lRoom)) {
		for(char_data* pChar = real_roomp(lRoom)->people; pChar;
				pChar = pChar->next_in_room)
			if(IS_PC(pChar) && CAN_SEE(pMob, pChar)) {
				return TRUE;
			}
	}
	return FALSE;
}
int HowManyCanSeePCInRoom(char_data* pMob) {
	int r=0;
	long lRoom = pMob->in_room;
	if(real_roomp(lRoom)) {
		for(char_data* pChar = real_roomp(lRoom)->people; pChar;
				pChar = pChar->next_in_room)
			if(IS_PC(pChar) && CAN_SEE(pMob, pChar)) {
				r++;
			}
	}
	return r;
}

bool CheckPrac(int classe, int id, int liv) {  // SALVO implemento un controllo su quello che puo' praccare una classe
	int kwar[]= {
		SKILL_KICK,
		SKILL_BASH,
		SKILL_RESCUE,
		SKILL_TAN,
		SKILL_BELLOW,
		SKILL_HILT_SMASH,
		0
	};

	int kthi[]= {
		SKILL_SNEAK,
		SKILL_HIDE,
		SKILL_STEAL,
		SKILL_BACKSTAB,
		SKILL_PICK_LOCK,
		SKILL_SPY,
		SKILL_RETREAT,
		SKILL_FIND_TRAP,
		SKILL_REMOVE_TRAP,
		SKILL_TSPY,
		SKILL_EAVESDROP,
		SKILL_CHEAP_SHOT,
		0
	};

	int kmon[]= {
		SKILL_QUIV_PALM,
		SKILL_FINGER,
		SKILL_FEIGN_DEATH,
		SKILL_RETREAT,
		SKILL_KICK,
		SKILL_HIDE,
		SKILL_SNEAK,
		SKILL_PICK_LOCK,
		SKILL_SAFE_FALL,
		SKILL_DISARM,
		SKILL_DODGE,
		SKILL_SWITCH_OPP,
		SKILL_SPRING_LEAP,
		SKILL_PRESSURE_POINT,
		0
	};

	int kbar[]= {
		SKILL_DISARM,
		SKILL_DOORBASH,
		SKILL_SPY,
		SKILL_RETREAT,
		SKILL_SWITCH_OPP,
		SKILL_DISGUISE,
		SKILL_CLIMB,
		SKILL_HUNT,
		SKILL_DODGE,
		SKILL_BASH,
		SKILL_FIRST_AID,
		SKILL_BERSERK,
		SKILL_AVOID_BACK_ATTACK,
		SKILL_FIND_FOOD,
		SKILL_FIND_WATER,
		SKILL_TAN,
		SKILL_HIDE,
		SKILL_BELLOW,
		SKILL_FURY_HOWL,
		0
	};

	int kpri[]= {
		SKILL_RESCUE,
		SKILL_HIDE,
		SKILL_FEIGN_DEATH,
		SKILL_HUNT,
		SKILL_SPY,
		SKILL_DOORWAY,
		SKILL_HOLY_WARCRY,
		SPELL_REINCARNATE,
		SPELL_CHAIN_LIGHTNING,
		SPELL_CURE_CRITIC,
		0
	};

	int f;

	switch(classe) {
	case CLASS_MAGIC_USER:
		if(spell_info[id].min_level_magic && spell_info[id].min_level_magic <= liv) {
			return TRUE;
		}
		break;
	case CLASS_CLERIC:
		if(spell_info[id].min_level_cleric && spell_info[id].min_level_cleric <= liv) {
			return TRUE;
		}
		break;
	case CLASS_WARRIOR:
		for(f=0; kwar[f]; f++) {
			if(id == kwar[f]) {
				if(id == SKILL_HILT_SMASH && liv < 15) {
					return FALSE;
				}
				return TRUE;
			}
		}
		break;
	case CLASS_THIEF:
		for(f=0; kthi[f]; f++) {
			if(id == kthi[f]) {
				if(id == SKILL_CHEAP_SHOT && liv < 15) {
					return FALSE;
				}
				return TRUE;
			}
		}
		break;
	case CLASS_DRUID:
		if(spell_info[id].min_level_druid && spell_info[id].min_level_druid <= liv) {
			return TRUE;
		}
		break;
	case CLASS_MONK:
		for(f=0; kmon[f]; f++) {
			if(id == kmon[f]) {
				if(id == SKILL_PRESSURE_POINT && liv < 15) {
					return FALSE;
				}
				return TRUE;
			}
		}
		break;
	case CLASS_BARBARIAN:
		for(f=0; kbar[f]; f++) {
			if(id == kbar[f]) {
				if(id == SKILL_FURY_HOWL && liv < 15) {
					return FALSE;
				}
				return TRUE;
			}
		}
		break;
	case CLASS_SORCERER:
		if(spell_info[id].min_level_sorcerer && spell_info[id].min_level_sorcerer <= liv) {
			return TRUE;
		}
		break;
	case CLASS_PALADIN:
		if(spell_info[id].min_level_paladin && spell_info[id].min_level_paladin <= liv) {
			return TRUE;
		}
		break;
	case CLASS_RANGER:
		if(spell_info[id].min_level_ranger && spell_info[id].min_level_ranger <= liv) {
			return TRUE;
		}
		break;
	case CLASS_PSI:
		if(spell_info[id].min_level_psi && spell_info[id].min_level_psi <= liv) {
			return TRUE;
		}
		break;
	case 0: // SALVO lo considero principe
		if(liv != PRINCIPE) {
			return FALSE;
		}
		for(f=0; kpri[f]; f++) {
			if(id == kpri[f]) {
				return TRUE;
			}
		}
		break;
	}
	return FALSE;
}
const char* RandomWord() {
	const static char* stringa[50] = {
		"argle",
		"bargle",
		"glop",
		"glyph",
		"hussamah",  /* 5 */
		"rodina",
		"mustafah",
		"angina",
		"il",
		"fribble",  /* 10 */
		"fnort",
		"frobozz",
		"zarp",
		"ripple",
		"yrk",    /* 15 */
		"yid",
		"yerf",
		"oork",
		"grapple",
		"rosso",   /* 20 */
		"blu",
		"tu",
		"me",
		"ftagn",
		"hastur",   /* 25 */
		"brob",
		"gnort",
		"lram",
		"truck",
		"uccidi",    /* 30 */
		"cthulhu",
		"huzzah",
		"acetacitacilicio",
		"idroxipropilene",
		"summah",     /* 35 */
		"hummah",
		"biscotti",
		"ema",
		"voglia",
		"wadapatang",   /* 40 */
		"pterodactilo",
		"frob",
		"yuma",
		"gomma",
		"lo-pan",   /* 45 */
		"sushi",
		"yaya",
		"yoyodine",
		"yaazr",
		"bipsnop"   /* 50 */
	};

	return(stringa[ number(0, 49) ]);

}
char RandomChar() {
	static char stringa[] = "abcdefghijklmnopqrstuwxyz23456789\0";
	return(stringa[ number(0, strlen(stringa)-1) ]);

}

char RemColorString(char * buffer)
{
	if(buffer == nullptr) {
		return '\0';
	}
	const std::string stripped = strip_mud_colors(buffer);
	std::memcpy(buffer, stripped.c_str(), stripped.size() + 1);
	return *buffer;
}
std::string format_thousands(long long value) {
	const bool neg = value < 0;
	/* 0 - x in unsigned: niente overflow anche con LLONG_MIN. */
	const unsigned long long mag = neg ? 0ULL - static_cast<unsigned long long>(value)
	                                   : static_cast<unsigned long long>(value);
	const std::string digits = std::to_string(mag);
	std::string out;
	out.reserve(digits.size() + digits.size() / 3 + 1);
	if(neg) {
		out.push_back('-');
	}
	const std::size_t lead = digits.size() % 3;
	for(std::size_t i = 0; i < digits.size(); ++i) {
		if(i != 0 && (i % 3) == lead) {
			out.push_back('.');
		}
		out.push_back(digits[i]);
	}
	return out;
}

std::optional<long long> parse_amount(std::string_view s) {
	while(!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
		s.remove_prefix(1);
	}
	std::size_t end = 0;
	while(end < s.size() && !std::isspace(static_cast<unsigned char>(s[end]))) {
		++end;
	}
	s = s.substr(0, end);
	if(s.empty()) {
		return std::nullopt;
	}
	bool neg = false;
	if(s.front() == '-') {
		neg = true;
		s.remove_prefix(1);
	}
	else if(s.front() == '+') {
		s.remove_prefix(1);
	}
	long long mul = 1;
	if(!s.empty()) {
		const char last = s.back();
		if(last == 'k' || last == 'K') {
			mul = 1000;
			s.remove_suffix(1);
		}
		else if(last == 'm' || last == 'M') {
			mul = 1000000;
			s.remove_suffix(1);
		}
	}
	if(s.empty()) {
		return std::nullopt;
	}
	std::string digits;
	digits.reserve(s.size());
	std::size_t group = 0;  /* cifre nel gruppo corrente */
	bool dotted = false;
	for(const char c : s) {
		if(c == '.') {
			/* primo gruppo 1-3 cifre, poi esattamente 3 */
			if(group == 0 || group > 3 || (dotted && group != 3)) {
				return std::nullopt;
			}
			dotted = true;
			group = 0;
			continue;
		}
		if(!std::isdigit(static_cast<unsigned char>(c))) {
			return std::nullopt;
		}
		digits.push_back(c);
		++group;
	}
	if(dotted && group != 3) {
		return std::nullopt;
	}
	long long value = 0;
	const char* const first = digits.data();
	const char* const last = first + digits.size();
	const auto [ptr, ec] = std::from_chars(first, last, value);
	if(ec != std::errc() || ptr != last) {
		return std::nullopt;
	}
	if(mul != 1) {
		if(value > (std::numeric_limits<long long>::max() / mul)) {
			return std::nullopt;
		}
		value *= mul;
	}
	if(neg) {
		if(value == 0) {
			return 0;
		}
		if(value > 0 &&
		   static_cast<unsigned long long>(value) >
			   0ULL - static_cast<unsigned long long>(std::numeric_limits<long long>::min())) {
			return std::nullopt;
		}
		value = -value;
	}
	return value;
}

std::optional<int> parse_amount_int(std::string_view s) {
	const std::optional<long long> v = parse_amount(s);
	if(!v || *v > static_cast<long long>(std::numeric_limits<int>::max())) {
		return std::nullopt;
	}
	return static_cast<int>(*v);
}

std::string format_thousands_padded(long long value, std::size_t width) {
	std::string out = format_thousands(value);
	if(out.size() < width) {
		out.insert(0, width - out.size(), ' ');
	}
	return out;
}

} // namespace Alarmud
