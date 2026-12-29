/*ALARMUD* (Do not remove *ALARMUD*, used to automagically manage these lines
 *ALARMUD* AlarMUD 2.0
 *ALARMUD* See COPYING for licence information
 *ALARMUD*/
#include "config.hpp"
#include "odb_schema_heal.hpp"
#include "edit_listino.hpp"
#include "Sql.hpp"
#include "logging.hpp"
#include "spec_bank.hpp"
#include <cstdio>
#include <cstring>
#include <iterator>
#include <sstream>
#include <string>

namespace Alarmud {

#if USE_MYSQL

namespace {

[[nodiscard]] bool is_already_applied_error(const char* msg) {
	if(msg == nullptr || *msg == '\0') {
		return false;
	}
	/* 1050 table/view, 1060 column, 1061 key, 1068 PK, 1091 DROP missing,
	 * 1054 unknown column (CHANGE/DROP gia' fatto), 1826 FK, 3780/3822 CHECK */
	if(std::strstr(msg, "1050") != nullptr || std::strstr(msg, "1060") != nullptr ||
	   std::strstr(msg, "1061") != nullptr || std::strstr(msg, "1068") != nullptr ||
	   std::strstr(msg, "1091") != nullptr || std::strstr(msg, "1054") != nullptr ||
	   std::strstr(msg, "1826") != nullptr || std::strstr(msg, "1022") != nullptr ||
	   std::strstr(msg, "3780") != nullptr ||
	   std::strstr(msg, "3822") != nullptr || std::strstr(msg, "3823") != nullptr) {
		return true;
	}
	if(std::strstr(msg, "already exists") != nullptr ||
	   std::strstr(msg, "Duplicate column") != nullptr ||
	   std::strstr(msg, "Duplicate key") != nullptr ||
	   std::strstr(msg, "Duplicate foreign key") != nullptr ||
	   std::strstr(msg, "Can't DROP") != nullptr ||
	   std::strstr(msg, "Unknown column") != nullptr ||
	   std::strstr(msg, "Duplicate check") != nullptr ||
	   std::strstr(msg, "check constraint") != nullptr) {
		return true;
	}
	return false;
}

void exec_ignore_exists(DB* db, const char* sql) {
	try {
		db->execute(sql);
	}
	catch(const std::exception& e) {
		if(is_already_applied_error(e.what())) {
			mudlog(LOG_CHECK, "schema heal: already present (%s)", e.what());
			return;
		}
		throw;
	}
}

void ensure_column(DB* db, const char* table, const char* column, const char* type_sql) {
	std::string sql = "ALTER TABLE `";
	sql += table;
	sql += "` ADD COLUMN `";
	sql += column;
	sql += "` ";
	sql += type_sql;
	exec_ignore_exists(db, sql.c_str());
}

void ensure_index(DB* db, const char* table, const char* index_name, const char* columns_sql) {
	std::string sql = "CREATE INDEX `";
	sql += index_name;
	sql += "` ON `";
	sql += table;
	sql += "` (";
	sql += columns_sql;
	sql += ")";
	exec_ignore_exists(db, sql.c_str());
}

/* S1 (toon_id): stesso schema di docs/schema-s1-ddl-draft.sql + incrementali. */
/* Storico HP per livello: stesso DDL per il DB nuovo (S1) e per la 1.15. */
constexpr const char* kCreateCharacterLevelHp =
	"CREATE TABLE IF NOT EXISTS `character_level_hp` ("
	"  `toon_id` BIGINT UNSIGNED NOT NULL,"
	"  `class_index` TINYINT UNSIGNED NOT NULL,"
	"  `level` TINYINT UNSIGNED NOT NULL,"
	"  `hp` SMALLINT NOT NULL DEFAULT 0,"
	"  `base_hp` SMALLINT NOT NULL DEFAULT 0,"
	"  PRIMARY KEY (`toon_id`, `class_index`, `level`),"
	"  CONSTRAINT `fk_character_level_hp_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
	"  ON DELETE CASCADE ON UPDATE CASCADE,"
	"  CONSTRAINT `chk_character_level_hp_index` CHECK (`class_index` < 11)"
	") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";

void heal_v2_create_s1_tables(DB* db) {
	exec_ignore_exists(db, "SET FOREIGN_KEY_CHECKS=0");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_core` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `description` VARCHAR(240) NULL,"
		"  `class_primary` INT NOT NULL DEFAULT 0,"
		"  `sex` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `race` INT NOT NULL DEFAULT 0,"
		"  `birth` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `played` INT NOT NULL DEFAULT 0,"
		"  `last_logon` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `weight` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `height` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `hometown` SMALLINT NOT NULL DEFAULT 0,"
		"  `talks_0` TINYINT(1) NOT NULL DEFAULT 0,"
		"  `talks_1` TINYINT(1) NOT NULL DEFAULT 0,"
		"  `talks_2` TINYINT(1) NOT NULL DEFAULT 0,"
		"  `speaks` INT NOT NULL DEFAULT 0,"
		"  `user_flags` INT NOT NULL DEFAULT 0,"
		"  `extra_flags` INT NOT NULL DEFAULT 0,"
		"  `age_modifier` INT NOT NULL DEFAULT 0,"
		"  `authcode` VARCHAR(7) NOT NULL DEFAULT '',"
		"  `wimpy_level` SMALLINT NOT NULL DEFAULT 0,"
		"  `load_room` INT NOT NULL DEFAULT 0,"
		"  `start_room` INT NOT NULL DEFAULT 0,"
		"  `spells_to_learn` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `alignment` INT NOT NULL DEFAULT 0,"
		"  `act` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `affected_by` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `affected_by2` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `condition_drunk` TINYINT NOT NULL DEFAULT 0,"
		"  `condition_full` TINYINT NOT NULL DEFAULT 0,"
		"  `condition_thirst` TINYINT NOT NULL DEFAULT 0,"
		"  `save_throw_0` SMALLINT NOT NULL DEFAULT 0,"
		"  `save_throw_1` SMALLINT NOT NULL DEFAULT 0,"
		"  `save_throw_2` SMALLINT NOT NULL DEFAULT 0,"
		"  `save_throw_3` SMALLINT NOT NULL DEFAULT 0,"
		"  `save_throw_4` SMALLINT NOT NULL DEFAULT 0,"
		"  `save_throw_5` SMALLINT NOT NULL DEFAULT 0,"
		"  `save_throw_6` SMALLINT NOT NULL DEFAULT 0,"
		"  `save_throw_7` SMALLINT NOT NULL DEFAULT 0,"
		"  `combat_view` INT NOT NULL DEFAULT 0,"
		"  `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,"
		"  PRIMARY KEY (`toon_id`),"
		"  CONSTRAINT `fk_character_core_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_classes` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `class_index` TINYINT UNSIGNED NOT NULL,"
		"  `level` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`toon_id`, `class_index`),"
		"  CONSTRAINT `fk_character_classes_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE,"
		"  CONSTRAINT `chk_character_classes_index` CHECK (`class_index` < 11)"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(db, kCreateCharacterLevelHp);
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_stats` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `str` TINYINT NOT NULL DEFAULT 0,"
		"  `str_add` TINYINT NOT NULL DEFAULT 0,"
		"  `intel` TINYINT NOT NULL DEFAULT 0,"
		"  `wis` TINYINT NOT NULL DEFAULT 0,"
		"  `dex` TINYINT NOT NULL DEFAULT 0,"
		"  `con` TINYINT NOT NULL DEFAULT 0,"
		"  `chr` TINYINT NOT NULL DEFAULT 0,"
		"  `extra` TINYINT NOT NULL DEFAULT 0,"
		"  `extra2` TINYINT NOT NULL DEFAULT 0,"
		"  `mana` SMALLINT NOT NULL DEFAULT 0,"
		"  `max_mana` SMALLINT NOT NULL DEFAULT 0,"
		"  `mana_gain` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `hit` SMALLINT NOT NULL DEFAULT 0,"
		"  `max_hit` SMALLINT NOT NULL DEFAULT 0,"
		"  `hit_gain` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `move` SMALLINT NOT NULL DEFAULT 0,"
		"  `max_move` SMALLINT NOT NULL DEFAULT 0,"
		"  `move_gain` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `p_rune_dei` SMALLINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `points_extra1` SMALLINT NOT NULL DEFAULT 0,"
		"  `points_extra2` SMALLINT NOT NULL DEFAULT 0,"
		"  `points_extra3` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `armor` SMALLINT NOT NULL DEFAULT 100,"
		"  `gold` INT NOT NULL DEFAULT 0,"
		"  `bank_gold` INT NOT NULL DEFAULT 0,"
		"  `exp` INT NOT NULL DEFAULT 0,"
		"  `true_exp` INT NOT NULL DEFAULT 0,"
		"  `extra_dual` INT NOT NULL DEFAULT 0,"
		"  `hitroll` TINYINT NOT NULL DEFAULT 0,"
		"  `damroll` TINYINT NOT NULL DEFAULT 0,"
		"  `libero` TINYINT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`toon_id`),"
		"  CONSTRAINT `fk_character_stats_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_skills` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `skill_id` SMALLINT UNSIGNED NOT NULL,"
		"  `learned` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `flags` TINYINT NOT NULL DEFAULT 0,"
		"  `special` TINYINT NOT NULL DEFAULT 0,"
		"  `nummem` TINYINT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`toon_id`, `skill_id`),"
		"  CONSTRAINT `fk_character_skills_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_affects` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `slot` TINYINT UNSIGNED NOT NULL,"
		"  `type` SMALLINT NOT NULL DEFAULT 0,"
		"  `duration` SMALLINT NOT NULL DEFAULT 0,"
		"  `modifier` INT NOT NULL DEFAULT 0,"
		"  `location` INT NOT NULL DEFAULT 0,"
		"  `bitvector` INT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`toon_id`, `slot`),"
		"  CONSTRAINT `fk_character_affects_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_resistance` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `damage_type` INT UNSIGNED NOT NULL,"
		"  `edit_value` SMALLINT NOT NULL DEFAULT 0,"
		"  `overedit_value` SMALLINT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`toon_id`, `damage_type`),"
		"  CONSTRAINT `fk_character_resistance_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_rent` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `gold_left` INT NOT NULL DEFAULT 0,"
		"  `total_cost` INT NOT NULL DEFAULT 0,"
		"  `last_update` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `minimum_stay` INT NOT NULL DEFAULT 0,"
		"  `object_count` INT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`toon_id`),"
		"  CONSTRAINT `fk_character_rent_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_inventory` ("
		"  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,"
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `list_index` SMALLINT UNSIGNED NOT NULL,"
		"  `item_number` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `value0` INT NOT NULL DEFAULT 0,"
		"  `value1` INT NOT NULL DEFAULT 0,"
		"  `value2` INT NOT NULL DEFAULT 0,"
		"  `value3` INT NOT NULL DEFAULT 0,"
		"  `extra_flags` INT NOT NULL DEFAULT 0,"
		"  `extra_flags2` INT NOT NULL DEFAULT 0,"
		"  `weight` INT NOT NULL DEFAULT 0,"
		"  `timer` INT NOT NULL DEFAULT 0,"
		"  `bitvector` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `obj_name` VARCHAR(128) NOT NULL DEFAULT '',"
		"  `short_desc` VARCHAR(128) NOT NULL DEFAULT '',"
		"  `description` VARCHAR(256) NOT NULL DEFAULT '',"
		"  `wear_pos` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `depth` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `wear_flags` INT NOT NULL DEFAULT -1,"
		"  `parent_inventory_id` BIGINT UNSIGNED NULL,"
		"  `deleted` TINYINT(1) NOT NULL DEFAULT 0,"
		"  `deleted_on` DATETIME NULL,"
		"  `deleted_for` ENUM('DEATH','RENT_EXPIRED','NUKE','TRAP','MANUAL','SCRAP') NULL,"
		"  PRIMARY KEY (`id`),"
		"  KEY `idx_inventory_toon` (`toon_id`),"
		"  KEY `idx_inventory_toon_active` (`toon_id`, `deleted`, `list_index`),"
		"  CONSTRAINT `fk_character_inventory_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_inventory_affect` ("
		"  `inventory_id` BIGINT UNSIGNED NOT NULL,"
		"  `affect_slot` TINYINT UNSIGNED NOT NULL,"
		"  `location` SMALLINT NOT NULL DEFAULT 0,"
		"  `modifier` INT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`inventory_id`, `affect_slot`),"
		"  CONSTRAINT `fk_inventory_affect_item` FOREIGN KEY (`inventory_id`)"
		"  REFERENCES `character_inventory` (`id`) ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_prefs` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `pref_key` VARCHAR(32) NOT NULL,"
		"  `pref_value` VARCHAR(1024) NOT NULL,"
		"  PRIMARY KEY (`toon_id`, `pref_key`),"
		"  CONSTRAINT `fk_character_prefs_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_aliases` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `slot` TINYINT UNSIGNED NOT NULL,"
		"  `alias_text` VARCHAR(512) NOT NULL,"
		"  PRIMARY KEY (`toon_id`, `slot`),"
		"  CONSTRAINT `fk_character_aliases_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_achievements` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `category` TINYINT UNSIGNED NOT NULL,"
		"  `slot_index` SMALLINT UNSIGNED NOT NULL,"
		"  `value` INT NOT NULL DEFAULT 0,"
		"  `paid_level` TINYINT NOT NULL DEFAULT -1,"
		"  PRIMARY KEY (`toon_id`, `category`, `slot_index`),"
		"  CONSTRAINT `fk_character_achievements_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_mercy` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `quest_index` SMALLINT UNSIGNED NOT NULL,"
		"  `value` INT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`toon_id`, `quest_index`),"
		"  CONSTRAINT `fk_character_mercy_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_quest_progress` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `quest_index` SMALLINT UNSIGNED NOT NULL,"
		"  `mob_slot` TINYINT UNSIGNED NOT NULL,"
		"  `mob_vnum` INT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`toon_id`, `quest_index`, `mob_slot`),"
		"  CONSTRAINT `fk_character_quest_progress_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_death_snapshot` ("
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `saved_exp` INT NOT NULL,"
		"  `saved_at` INT UNSIGNED NOT NULL,"
		"  `updated_at` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,"
		"  PRIMARY KEY (`toon_id`),"
		"  CONSTRAINT `fk_death_snapshot_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `toon_nuke_blacklist` ("
		"  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,"
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `toon_name` VARCHAR(32) NOT NULL,"
		"  `nuked_at` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
		"  `nuked_by` VARCHAR(32) NOT NULL,"
		"  PRIMARY KEY (`id`),"
		"  UNIQUE KEY `uq_toon_id` (`toon_id`),"
		"  KEY `idx_toon_name` (`toon_name`)"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(db, "SET FOREIGN_KEY_CHECKS=1");
}

void heal_v2_s1_incrementals(DB* db) {
	ensure_column(db, "toon", "migrated_at", "DATETIME NULL DEFAULT NULL");
	ensure_column(db, "toon", "schema_version", "SMALLINT UNSIGNED NOT NULL DEFAULT 0");
	ensure_column(db, "character_inventory", "parent_inventory_id", "BIGINT UNSIGNED NULL");
	ensure_column(db, "character_inventory", "deleted", "TINYINT(1) NOT NULL DEFAULT 0");
	ensure_column(db, "character_inventory", "deleted_on", "DATETIME NULL");
	/* Wear flags diversi dal prototipo (-1 = prototipo); idempotente a ogni boot. */
	ensure_column(db, "character_inventory", "wear_flags", "INT NOT NULL DEFAULT -1");
	ensure_column(db, "character_inventory", "deleted_for",
				  "ENUM('DEATH','RENT_EXPIRED','NUKE','TRAP','MANUAL','SCRAP') NULL");
	exec_ignore_exists(db, "ALTER TABLE `character_inventory` DROP INDEX `uq_inventory_toon_index`");
	ensure_index(db, "character_inventory", "idx_inventory_toon_active",
				 "`toon_id`, `deleted`, `list_index`");
	ensure_index(db, "character_inventory", "idx_inventory_toon_deleted_on",
				 "`toon_id`, `deleted_on`");
	ensure_index(db, "character_inventory", "idx_inventory_toon_deleted_for",
				 "`toon_id`, `deleted_for`");
	exec_ignore_exists(
		db,
		"ALTER TABLE `character_inventory` MODIFY COLUMN `deleted_for` "
		"ENUM('DEATH','RENT_EXPIRED','NUKE','TRAP','MANUAL','SCRAP') NULL");
	exec_ignore_exists(db, "ALTER TABLE `character_core` DROP COLUMN `extra_str`");
	exec_ignore_exists(db, "ALTER TABLE `character_core` DROP COLUMN `condition_3`");
	exec_ignore_exists(db, "ALTER TABLE `character_core` DROP COLUMN `condition_4`");
	exec_ignore_exists(
		db,
		"ALTER TABLE `character_core` CHANGE COLUMN `condition_0` `condition_drunk` "
		"TINYINT NOT NULL DEFAULT 0");
	exec_ignore_exists(
		db,
		"ALTER TABLE `character_core` CHANGE COLUMN `condition_1` `condition_full` "
		"TINYINT NOT NULL DEFAULT 0");
	exec_ignore_exists(
		db,
		"ALTER TABLE `character_core` CHANGE COLUMN `condition_2` `condition_thirst` "
		"TINYINT NOT NULL DEFAULT 0");
	exec_ignore_exists(db, "DELETE FROM `character_classes` WHERE `class_index` >= 11");
}

/* ---- un passo = una model version ODB. Aggiungere heal_vN a ogni bump. ---- */

void heal_v2(DB* db) {
	mudlog(LOG_ALWAYS, "schema heal: applying S1 character_* tables");
	heal_v2_create_s1_tables(db);
	heal_v2_s1_incrementals(db);
}

void heal_v3(DB* db) {
	ensure_column(db, "character_stats", "odb_migration_probe",
				  "INT UNSIGNED NOT NULL DEFAULT 0");
	ensure_index(db, "character_inventory", "parent_inventory_id_i", "`parent_inventory_id`");
}

void heal_v4(DB* db) {
	ensure_column(db, "character_inventory", "instance_id", "BIGINT UNSIGNED NULL");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `object_instance` ("
		"  `id` BIGINT UNSIGNED NOT NULL PRIMARY KEY AUTO_INCREMENT,"
		"  `base_vnum` INT UNSIGNED NOT NULL,"
		"  `char_vnum` INT UNSIGNED NULL,"
		"  `type_flag` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `wear_flags` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `extra_flags` INT NOT NULL DEFAULT 0,"
		"  `extra_flags2` INT NOT NULL DEFAULT 0,"
		"  `weight` INT NOT NULL DEFAULT 0,"
		"  `cost` INT NOT NULL DEFAULT 0,"
		"  `cost_per_day` INT NOT NULL DEFAULT 0,"
		"  `timer` INT NOT NULL DEFAULT 0,"
		"  `bitvector` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `value0` INT NOT NULL DEFAULT 0,"
		"  `value1` INT NOT NULL DEFAULT 0,"
		"  `value2` INT NOT NULL DEFAULT 0,"
		"  `value3` INT NOT NULL DEFAULT 0,"
		"  `obj_name` varchar(128) NOT NULL DEFAULT '',"
		"  `short_desc` varchar(128) NOT NULL DEFAULT '',"
		"  `description` varchar(256) NOT NULL DEFAULT '',"
		"  `action_desc` varchar(256) NULL,"
		"  `owner_toon_id` BIGINT UNSIGNED NULL,"
		"  `legacy_edit_vnum` INT UNSIGNED NULL,"
		"  `created_at` TIMESTAMP NOT NULL,"
		"  `updated_at` TIMESTAMP NOT NULL"
		") ENGINE=InnoDB");
	ensure_index(db, "object_instance", "idx_object_instance_base", "`base_vnum`");
	ensure_index(db, "object_instance", "idx_object_instance_legacy", "`legacy_edit_vnum`");
	ensure_index(db, "object_instance", "idx_object_instance_owner", "`owner_toon_id`");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `object_instance_affect` ("
		"  `key_instance_id` BIGINT UNSIGNED NOT NULL,"
		"  `key_affect_slot` TINYINT UNSIGNED NOT NULL,"
		"  `location` SMALLINT NOT NULL DEFAULT 0,"
		"  `modifier` INT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`key_instance_id`, `key_affect_slot`)"
		") ENGINE=InnoDB");
	ensure_index(db, "character_inventory", "idx_inventory_instance", "`instance_id`");
}

void heal_v5(DB* db) {
	ensure_column(db, "object_instance", "owner_name", "varchar(32) NULL");
	ensure_column(db, "object_instance", "created_by_toon_id", "BIGINT UNSIGNED NULL");
	ensure_column(db, "object_instance", "created_by_name", "varchar(32) NULL");
	ensure_column(db, "object_instance", "updated_by_toon_id", "BIGINT UNSIGNED NULL");
	ensure_column(db, "object_instance", "updated_by_name", "varchar(32) NULL");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `object_instance_event` ("
		"  `id` BIGINT UNSIGNED NOT NULL PRIMARY KEY AUTO_INCREMENT,"
		"  `instance_id` BIGINT UNSIGNED NOT NULL,"
		"  `at` TIMESTAMP NOT NULL,"
		"  `actor_toon_id` BIGINT UNSIGNED NULL,"
		"  `actor_name` varchar(32) NULL,"
		"  `kind` varchar(32) NOT NULL,"
		"  `note` varchar(256) NULL"
		") ENGINE=InnoDB");
	ensure_index(db, "object_instance_event", "instance_id_i", "`instance_id`");
	ensure_index(db, "object_instance_event", "idx_object_instance_event_at",
				 "`instance_id`, `at`");
	ensure_index(db, "object_instance", "idx_object_instance_owner_name", "`owner_name`");
}

void heal_v6(DB* db) {
	ensure_column(db, "object_instance_event", "detail", "TEXT NULL");
}

void heal_v7(DB* db) {
	ensure_column(db, "object_instance", "deleted", "TINYINT(1) NOT NULL DEFAULT 0");
	ensure_column(db, "object_instance", "deleted_on", "TIMESTAMP NULL");
	ensure_index(db, "object_instance", "idx_object_instance_deleted", "`deleted`, `id`");
}

void heal_v8(DB* db) {
	ensure_column(db, "character_stats", "edit_hp", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "edit_mana", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "edit_move", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "edit_hp_regen", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "edit_mana_regen", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "edit_move_regen", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "overedit_hp", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "overedit_mana", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "overedit_move", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "overedit_hp_regen", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "overedit_mana_regen", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "overedit_move_regen", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "edit_pool_migrated",
				  "TINYINT UNSIGNED NOT NULL DEFAULT 0");
}

void heal_v9(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `procarea_balance` ("
		"  `conf_key` varchar(64) NOT NULL PRIMARY KEY,"
		"  `conf_value` varchar(64) NOT NULL,"
		"  `updated_at` TIMESTAMP NOT NULL"
		") ENGINE=InnoDB");
}

void heal_v10(DB* db) {
	ensure_column(db, "object_instance", "source", "varchar(32) NULL");
	ensure_index(db, "object_instance", "idx_object_instance_source", "`source`");
	exec_ignore_exists(
		db,
		"UPDATE `object_instance` SET `source`='procarea_loot' "
		"WHERE (`source` IS NULL OR `source`='') "
		"AND `base_vnum`>=65100 AND `base_vnum`<=65559");
	exec_ignore_exists(
		db,
		"UPDATE `object_instance` SET `source`='clan_symbol' "
		"WHERE (`source` IS NULL OR `source`='') "
		"AND `type_flag`=31");
}

void heal_v11(DB* db) {
	ensure_column(db, "object_instance", "dust_hp", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "object_instance", "dust_mana", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "object_instance", "dust_move", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "object_instance", "dust_hp_regen", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "object_instance", "dust_mana_regen", "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "object_instance", "dust_move_regen",
				  "SMALLINT NOT NULL DEFAULT 0");
}

void heal_v12(DB* db) {
	ensure_column(db, "object_instance", "dust_spellfail",
				  "SMALLINT NOT NULL DEFAULT 0");
}

void heal_v13(DB* db) {
	/* Rete di sicurezza se migrate ODB 1.13 non crea la tabella. */
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `object_instance_extradesc` ("
		"  `key_instance_id` BIGINT UNSIGNED NOT NULL,"
		"  `key_slot` TINYINT UNSIGNED NOT NULL,"
		"  `keyword` VARCHAR(255) NOT NULL,"
		"  `description` TEXT NOT NULL,"
		"  PRIMARY KEY (`key_instance_id`, `key_slot`)"
		") ENGINE=InnoDB");
}

void heal_v14(DB* db) {
	/* Audit perdita oggetti dal PG (drop/steal/junk/…); kind varchar aperta. */
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_item_loss` ("
		"  `id` BIGINT UNSIGNED NOT NULL PRIMARY KEY AUTO_INCREMENT,"
		"  `at` TIMESTAMP NOT NULL,"
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `toon_name` VARCHAR(32) NULL,"
		"  `kind` VARCHAR(32) NOT NULL,"
		"  `item_number` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `instance_id` BIGINT UNSIGNED NULL,"
		"  `short_desc` VARCHAR(128) NOT NULL DEFAULT '',"
		"  `room_vnum` BIGINT NULL,"
		"  `detail` VARCHAR(256) NULL,"
		"  KEY `toon_id_i` (`toon_id`),"
		"  KEY `idx_item_loss_toon_at` (`toon_id`, `at`),"
		"  KEY `idx_item_loss_instance` (`instance_id`)"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	ensure_index(db, "character_item_loss", "idx_item_loss_toon_at",
				 "`toon_id`, `at`");
	ensure_index(db, "character_item_loss", "idx_item_loss_instance",
				 "`instance_id`");
}

/* Cassette con piani (personale/account/clan). Classi ODB in account.hpp
 * (model v15 open); heal resta rete di sicurezza idempotente a ogni boot.
 * Ordine: prima tutto il DDL (commit implicito), poi solo DML (seed del
 * listino), cosi' il seed finisce nello stesso commit della transazione heal. */
void heal_v15_vault_plans(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `vault_plan` ("
		"  `scope` TINYINT UNSIGNED NOT NULL,"
		"  `tier` TINYINT UNSIGNED NOT NULL,"
		"  `capacity` INT NOT NULL,"
		"  `price_once` BIGINT NOT NULL DEFAULT 0,"
		"  `rent_month` BIGINT NOT NULL DEFAULT 0,"
		"  `price_buy` BIGINT NOT NULL DEFAULT 0,"
		"  `fee_month` BIGINT NOT NULL DEFAULT 0,"
		"  `runes_once` INT NOT NULL DEFAULT 0,"
		"  `runes_buy` INT NOT NULL DEFAULT 0,"
		"  `deposit_fee` BIGINT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`scope`, `tier`)"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `vault` ("
		"  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,"
		"  `scope` TINYINT UNSIGNED NOT NULL,"
		"  `owner_id` BIGINT UNSIGNED NOT NULL,"
		"  `toon_id` BIGINT UNSIGNED NULL,"
		"  `user_id` BIGINT UNSIGNED NULL,"
		"  `tier` TINYINT UNSIGNED NOT NULL,"
		"  `pay_mode` TINYINT UNSIGNED NOT NULL,"
		"  `paid_until` DATETIME NULL,"
		"  `created_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,"
		"  `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,"
		"  PRIMARY KEY (`id`),"
		"  UNIQUE KEY `uq_vault_owner` (`scope`, `owner_id`),"
		"  KEY `idx_vault_toon` (`toon_id`),"
		"  KEY `idx_vault_user` (`user_id`),"
		"  CONSTRAINT `fk_vault_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE,"
		"  CONSTRAINT `fk_vault_user` FOREIGN KEY (`user_id`) REFERENCES `user` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `vault_item` ("
		"  `vault_id` BIGINT UNSIGNED NOT NULL,"
		"  `item_number` INT UNSIGNED NOT NULL,"
		"  `quantity` INT NOT NULL DEFAULT 0,"
		"  `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP,"
		"  PRIMARY KEY (`vault_id`, `item_number`),"
		"  CONSTRAINT `fk_vault_item_vault` FOREIGN KEY (`vault_id`) REFERENCES `vault` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `vault_log` ("
		"  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,"
		"  `vault_id` BIGINT UNSIGNED NOT NULL,"
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `item_number` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `quantity` INT NOT NULL DEFAULT 0,"
		"  `action` VARCHAR(16) NOT NULL,"
		"  `amount` BIGINT NOT NULL DEFAULT 0,"
		"  `at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,"
		"  PRIMARY KEY (`id`),"
		"  KEY `idx_vault_log_vault_at` (`vault_id`, `at`),"
		"  CONSTRAINT `fk_vault_log_vault` FOREIGN KEY (`vault_id`) REFERENCES `vault` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");

	/* Tabelle create da ODB senza default: riallinea (idempotente). */
	exec_ignore_exists(
		db,
		"ALTER TABLE `vault`"
		"  MODIFY COLUMN `created_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP,"
		"  MODIFY COLUMN `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP"
		"  ON UPDATE CURRENT_TIMESTAMP");
	exec_ignore_exists(
		db,
		"ALTER TABLE `vault_item`"
		"  MODIFY COLUMN `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP"
		"  ON UPDATE CURRENT_TIMESTAMP");

	/* --- solo DML da qui --- */
	/* Listino base: solo righe mancanti (poi il DB e' la fonte valida). */
	vault_plans_seed(db);
}

/*
 * Rinomina una colonna solo se `from` esiste e `to` no (information_schema), via
 * PREPARE/EXECUTE: niente result set lato C++. RENAME COLUMN (MySQL 8) mantiene la PK.
 */
void rename_column_if_needed(DB* db, const char* table, const char* from, const char* to) {
	const std::string t = table;
	const std::string f = from;
	const std::string n = to;
	const std::string has = "SELECT COUNT(*) FROM information_schema.COLUMNS WHERE TABLE_SCHEMA = DATABASE() "
							"AND TABLE_NAME = '" + t + "' AND COLUMN_NAME = '";
	db->execute("SET @heal_rename_sql = IF((" + has + f + "') = 1 AND (" + has + n +
				"') = 0, 'ALTER TABLE `" + t + "` RENAME COLUMN `" + f + "` TO `" + n +
				"`', 'DO 0')");
	db->execute("PREPARE heal_rename_stmt FROM @heal_rename_sql");
	db->execute("EXECUTE heal_rename_stmt");
	db->execute("DEALLOCATE PREPARE heal_rename_stmt");
}

/*
 * DB creati da ODB create_schema prima di column("") hanno key_* sulle tabelle
 * character_* lette/scritte solo via raw SQL (toon_id, ...). object_instance_affect
 * ed object_instance_extradesc usano query ODB (key.instance_id): restano key_.
 */
void heal_v15_unprefix_composite_keys(DB* db) {
	struct Rename {
		const char* table;
		const char* column;
	};
	static constexpr Rename kRenames[] = {
		{"character_achievements", "toon_id"},     {"character_achievements", "category"},
		{"character_achievements", "slot_index"},  {"character_affects", "toon_id"},
		{"character_affects", "slot"},             {"character_aliases", "toon_id"},
		{"character_aliases", "slot"},             {"character_classes", "toon_id"},
		{"character_classes", "class_index"},      {"character_inventory_affect", "inventory_id"},
		{"character_inventory_affect", "affect_slot"}, {"character_mercy", "toon_id"},
		{"character_mercy", "quest_index"},        {"character_prefs", "toon_id"},
		{"character_prefs", "pref_key"},           {"character_quest_progress", "toon_id"},
		{"character_quest_progress", "quest_index"}, {"character_quest_progress", "mob_slot"},
		{"character_resistance", "toon_id"},       {"character_resistance", "damage_type"},
		{"character_skills", "toon_id"},           {"character_skills", "skill_id"},
	};
	for(const auto& r : kRenames) {
		const std::string prefixed = std::string("key_") + r.column;
		rename_column_if_needed(db, r.table, prefixed.c_str(), r.column);
	}
}

/* Ultimo livello achievement pagato; -1 = da calcolare al load (niente arretrati). */
void heal_v15_achie_paid_level(DB* db) {
	ensure_column(db, "character_achievements", "paid_level", "TINYINT NOT NULL DEFAULT -1");
}

/*
 * load_room diventa INT col vnum vero. MODIFY e' idempotente; l'UPDATE tocca solo
 * i valori codificati sh_int (< AUTO_RENT): dopo la correzione sono tutti >= -2 e il
 * codice nuovo scrive solo vnum veri, quindi rieseguirlo a ogni avvio non cambia nulla.
 * Se il MODIFY fallisce l'eccezione esce prima dell'UPDATE (che in SMALLINT sforerebbe).
 */
void heal_v15_load_room_int(DB* db) {
	exec_ignore_exists(db, "ALTER TABLE `character_core` MODIFY COLUMN `load_room` INT NOT NULL DEFAULT 0");
	db->execute("UPDATE `character_core` SET `load_room` = `load_room` + 65536 WHERE `load_room` < -2");
}

/* Storico HP per livello; le righe le scrive il passaggio di boot (db.cpp). */
void heal_v15_level_hp(DB* db) {
	exec_ignore_exists(db, kCreateCharacterLevelHp);
}

/*
 * Deposito inventorio oltre MAX_OBJ_SAVE (overflow). Classi ODB in account.hpp
 * (model v15); heal idempotente a ogni boot. Soft-delete CLAIMED /
 * OVERFLOW_EXPIRE; parent_overflow_id per alberi (borse).
 */
void heal_v15_inventory_overflow(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_inventory_overflow` ("
		"  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,"
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `list_index` SMALLINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `item_number` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `value0` INT NOT NULL DEFAULT 0,"
		"  `value1` INT NOT NULL DEFAULT 0,"
		"  `value2` INT NOT NULL DEFAULT 0,"
		"  `value3` INT NOT NULL DEFAULT 0,"
		"  `extra_flags` INT NOT NULL DEFAULT 0,"
		"  `extra_flags2` INT NOT NULL DEFAULT 0,"
		"  `weight` INT NOT NULL DEFAULT 0,"
		"  `timer` INT NOT NULL DEFAULT 0,"
		"  `bitvector` INT UNSIGNED NOT NULL DEFAULT 0,"
		"  `type_flag` SMALLINT NOT NULL DEFAULT -1,"
		"  `cost` INT NOT NULL DEFAULT 0,"
		"  `obj_name` VARCHAR(128) NOT NULL DEFAULT '',"
		"  `short_desc` VARCHAR(128) NOT NULL DEFAULT '',"
		"  `description` VARCHAR(256) NOT NULL DEFAULT '',"
		"  `wear_pos` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `depth` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `parent_overflow_id` BIGINT UNSIGNED NULL,"
		"  `instance_id` BIGINT UNSIGNED NULL,"
		"  `created_on` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
		"  `deleted` TINYINT(1) NOT NULL DEFAULT 0,"
		"  `deleted_on` DATETIME NULL,"
		"  `deleted_for` ENUM('CLAIMED','OVERFLOW_EXPIRE','NUKE','MANUAL','SCRAP') NULL,"
		"  PRIMARY KEY (`id`),"
		"  KEY `idx_overflow_toon` (`toon_id`),"
		"  KEY `idx_overflow_toon_active` (`toon_id`, `deleted`, `list_index`),"
		"  KEY `idx_overflow_toon_created` (`toon_id`, `created_on`),"
		"  KEY `idx_overflow_instance` (`instance_id`),"
		"  KEY `idx_overflow_parent` (`parent_overflow_id`),"
		"  CONSTRAINT `fk_character_inventory_overflow_toon` FOREIGN KEY (`toon_id`)"
		"    REFERENCES `toon` (`id`) ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_inventory_overflow_affect` ("
		"  `overflow_id` BIGINT UNSIGNED NOT NULL,"
		"  `affect_slot` TINYINT UNSIGNED NOT NULL,"
		"  `location` SMALLINT NOT NULL DEFAULT 0,"
		"  `modifier` INT NOT NULL DEFAULT 0,"
		"  PRIMARY KEY (`overflow_id`, `affect_slot`),"
		"  CONSTRAINT `fk_overflow_affect_item` FOREIGN KEY (`overflow_id`)"
		"    REFERENCES `character_inventory_overflow` (`id`)"
		"    ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	ensure_column(db, "character_inventory_overflow", "parent_overflow_id",
				  "BIGINT UNSIGNED NULL");
	ensure_column(db, "character_inventory_overflow", "instance_id",
				  "BIGINT UNSIGNED NULL");
	ensure_column(db, "character_inventory_overflow", "created_on",
				  "DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP");
	ensure_column(db, "character_inventory_overflow", "deleted",
				  "TINYINT(1) NOT NULL DEFAULT 0");
	ensure_column(db, "character_inventory_overflow", "deleted_on", "DATETIME NULL");
	ensure_column(db, "character_inventory_overflow", "deleted_for",
				  "ENUM('CLAIMED','OVERFLOW_EXPIRE','NUKE','MANUAL','SCRAP') NULL");
	/* Fee claim: type/cost persistiti (righe legacy: type_flag -1). */
	ensure_column(db, "character_inventory_overflow", "type_flag",
				  "SMALLINT NOT NULL DEFAULT -1");
	ensure_column(db, "character_inventory_overflow", "cost",
				  "INT NOT NULL DEFAULT 0");
	ensure_index(db, "character_inventory_overflow", "idx_overflow_toon_active",
				 "`toon_id`, `deleted`, `list_index`");
	ensure_index(db, "character_inventory_overflow", "idx_overflow_toon_created",
				 "`toon_id`, `created_on`");
	ensure_index(db, "character_inventory_overflow", "idx_overflow_instance",
				 "`instance_id`");
	ensure_index(db, "character_inventory_overflow", "idx_overflow_parent",
				 "`parent_overflow_id`");
	exec_ignore_exists(
		db,
		"ALTER TABLE `character_inventory_overflow` MODIFY COLUMN `deleted_for` "
		"ENUM('CLAIMED','OVERFLOW_EXPIRE','NUKE','MANUAL','SCRAP') NULL");
}

/* Audit edit pool sul PG (model 1.15 ancora aperto). DDL allineato a
 * object_instance_event / character_item_loss: ODB aggiunge anche toon_id_i
 * per member(index), piu' i due indici compositi nominati. */
void heal_v15_edit_pool_event(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `edit_pool_event` ("
		"  `id` BIGINT UNSIGNED NOT NULL PRIMARY KEY AUTO_INCREMENT,"
		"  `at` TIMESTAMP NOT NULL,"
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `toon_name` varchar(32) NULL,"
		"  `actor_toon_id` BIGINT UNSIGNED NULL,"
		"  `actor_name` varchar(32) NULL,"
		"  `kind` varchar(32) NOT NULL,"
		"  `note` varchar(256) NULL,"
		"  `detail` TEXT NULL"
		") ENGINE=InnoDB");
	ensure_index(db, "edit_pool_event", "toon_id_i", "`toon_id`");
	ensure_index(db, "edit_pool_event", "idx_edit_pool_event_toon_at",
				 "`toon_id`, `at`");
	ensure_index(db, "edit_pool_event", "idx_edit_pool_event_kind_at",
				 "`kind`, `at`");
}

void heal_v15_toon_name_history(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `toon_name_history` ("
		"  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,"
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `old_name` VARCHAR(32) NOT NULL,"
		"  `new_name` VARCHAR(32) NOT NULL,"
		"  `renamed_at` DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP,"
		"  `renamed_by` VARCHAR(32) NULL,"
		"  PRIMARY KEY (`id`),"
		"  KEY `idx_toon_name_history_toon_id` (`toon_id`),"
		"  KEY `idx_toon_name_history_old_name` (`old_name`)"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
}

/* Opzioni COMBAT per categoria (combat_view.hpp); 0 = tutto completo. */
void heal_v15_combat_view(DB* db) {
	ensure_column(db, "character_core", "combat_view", "INT NOT NULL DEFAULT 0");
}

/* KV balance dispel / spellpower seconda chance (WIZ dispelconf). */
void heal_v15_spell_balance(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `spell_balance` ("
		"  `conf_key` varchar(64) NOT NULL PRIMARY KEY,"
		"  `conf_value` varchar(64) NOT NULL,"
		"  `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP "
		"ON UPDATE CURRENT_TIMESTAMP"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
}

/* Listino unico edit_listino + regole. Sostituisce edit_pool_balance.
 * CREATE allineato al mapping ODB (account.hpp). Idempotente. */
void heal_v15_edit_listino(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `edit_listino` ("
		"  `code` varchar(64) NOT NULL PRIMARY KEY,"
		"  `label` varchar(128) NOT NULL,"
		"  `category` varchar(32) NOT NULL,"
		"  `xp` BIGINT NOT NULL DEFAULT 0,"
		"  `rune_num` INT NOT NULL DEFAULT 0,"
		"  `rune_den` INT NOT NULL DEFAULT 1,"
		"  `sign` SMALLINT NOT NULL DEFAULT 1,"
		"  `cap_obj` INT NOT NULL DEFAULT 0,"
		"  `step` INT NOT NULL DEFAULT 1,"
		"  `on_obj` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `on_pc` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `cap_pc` INT NOT NULL DEFAULT 0,"
		"  `cap_group` varchar(32) NOT NULL DEFAULT '',"
		"  `over_cap` INT NOT NULL DEFAULT 0,"
		"  `over_step` INT NOT NULL DEFAULT 0,"
		"  `over_rune` INT NOT NULL DEFAULT 0,"
		"  `over_xp` BIGINT NOT NULL DEFAULT 0,"
		"  `over_gold` BIGINT NOT NULL DEFAULT 0,"
		"  `over_inc_pct` INT NOT NULL DEFAULT 0,"
		"  `apply_loc` INT NOT NULL DEFAULT 0,"
		"  `apply_bit` BIGINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `resist_equiv` SMALLINT NOT NULL DEFAULT 0,"
		"  `resist_code` varchar(64) NOT NULL DEFAULT '',"
		"  `buy_step` SMALLINT NOT NULL DEFAULT 1,"
		"  `enabled` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `mud_supported` TINYINT UNSIGNED NOT NULL DEFAULT 0,"
		"  `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP "
		"ON UPDATE CURRENT_TIMESTAMP"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");

	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `edit_listino_rules` ("
		"  `conf_key` varchar(64) NOT NULL PRIMARY KEY,"
		"  `num` INT NOT NULL DEFAULT 0,"
		"  `den` INT NOT NULL DEFAULT 1,"
		"  `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP "
		"ON UPDATE CURRENT_TIMESTAMP"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");

	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `edit_listino_cap_group` ("
		"  `code` varchar(32) NOT NULL PRIMARY KEY,"
		"  `label` varchar(128) NOT NULL,"
		"  `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP "
		"ON UPDATE CURRENT_TIMESTAMP"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");

	ensure_column(db, "edit_listino", "step", "INT NOT NULL DEFAULT 1");
	ensure_column(db, "edit_listino", "resist_equiv",
				  "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "edit_listino", "resist_code",
				  "varchar(64) NOT NULL DEFAULT ''");
	ensure_column(db, "edit_listino", "buy_step",
				  "SMALLINT NOT NULL DEFAULT 1");
	ensure_column(db, "edit_listino", "enabled",
				  "TINYINT UNSIGNED NOT NULL DEFAULT 0");
	ensure_column(db, "edit_listino", "mud_supported",
				  "TINYINT UNSIGNED NOT NULL DEFAULT 0");
	ensure_column(db, "edit_listino_rules", "updated_at",
				  "TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP "
				  "ON UPDATE CURRENT_TIMESTAMP");

	auto ensure_ts_on_update = [&](const char* table) {
		std::string sql = std::string("ALTER TABLE `") + table +
			"` MODIFY COLUMN `updated_at` TIMESTAMP NOT NULL "
			"DEFAULT CURRENT_TIMESTAMP ON UPDATE CURRENT_TIMESTAMP";
		try {
			db->execute(sql.c_str());
		}
		catch(const std::exception& ex) {
			mudlog(LOG_CHECK, "schema heal: MODIFY %s.updated_at: %s", table,
				   ex.what());
		}
	};
	ensure_ts_on_update("edit_listino");
	ensure_ts_on_update("edit_listino_rules");
	ensure_ts_on_update("edit_listino_cap_group");

	auto sql_quote = [](const char* s) -> std::string {
		std::string out = "'";
		if(s == nullptr) {
			out += "'";
			return out;
		}
		for(const char* p = s; *p; ++p) {
			if(*p == '\\' || *p == '\'') {
				out += '\\';
			}
			out += *p;
		}
		out += "'";
		return out;
	};

	/* Bootstrap ODB una tantum (edit_listino solo se vuota; rules/cap_group
	 * solo se chiave assente). Nessuna transaction propria: siamo gia' in
	 * quella di account_schema_heal. Nuovi seed -> discovery portale. */
	(void)edit_listino_odb_bootstrap_if_empty(db);

	/* Tabella gia' seminata con il vecchio prezzo AC a punto (1M, rune 3/2):
	 * allinea allo slot ufficiale solo se i valori sono ancora quelli di seed. */
	try {
		db->execute(
			"UPDATE `edit_listino` SET `step`=10, `xp`=10000000, `rune_num`=15, "
			"`rune_den`=1, `cap_obj`=40, `updated_at`=CURRENT_TIMESTAMP "
			"WHERE `code`='ac' AND `xp`=1000000 AND "
			"`rune_num`=3 AND `rune_den`=2");
	}
	catch(const std::exception& ex) {
		mudlog(LOG_SYSERR, "schema heal: UPDATE edit_listino ac step: %s",
			   ex.what());
		throw;
	}

	/* Mappa bit→scala numerica solo se le colonne sono ancora al default. */
	for(std::size_t i = 0; i < kEditListinoDefaultsCount; ++i) {
		const EditListinoDefault& e = kEditListinoDefaults[i];
		if(e.resist_equiv == 0 &&
		   (e.resist_code == nullptr || e.resist_code[0] == '\0')) {
			continue;
		}
		std::ostringstream sql;
		sql << "UPDATE `edit_listino` SET `resist_equiv`=" << e.resist_equiv
			<< ", `resist_code`=" << sql_quote(e.resist_code ? e.resist_code : "")
			<< ", `updated_at`=CURRENT_TIMESTAMP"
			<< " WHERE `code`=" << sql_quote(e.code)
			<< " AND `resist_equiv`=0 AND `resist_code`=''";
		try {
			db->execute(sql.str().c_str());
		}
		catch(const std::exception& ex) {
			mudlog(LOG_SYSERR, "schema heal: UPDATE edit_listino resist map %s: %s",
				   e.code ? e.code : "?", ex.what());
			throw;
		}
	}

	/* Pool PG: il seed torna al prezzo BASE (= tabella / 1.5; l'editpool
	 * applica x1.5 in codice). Riporta indietro le sole righe ancora ai valori
	 * di seed x1.5 introdotti il 4/12; righe modificate dal portale non si toccano. */
	try {
		struct PoolSeedMove {
			const char* code;
			long old_xp;
			int old_num;
			int old_den;
			long new_xp;
			int new_num;
			int new_den;
		};
		static const PoolSeedMove kMoves[] = {
			{"hit", 4500000L, 9, 2, 3000000L, 3, 1},
			{"mana", 2250000L, 11, 5, 1500000L, 22, 15},
			{"move", 1500000L, 3, 2, 1000000L, 1, 1},
			{"mana_regen", 4500000L, 22, 5, 3000000L, 44, 15},
			{"hit_regen", 4500000L, 22, 5, 3000000L, 44, 15},
			{"move_regen", 3000000L, 6, 1, 2000000L, 4, 1},
		};
		for(const PoolSeedMove& m : kMoves) {
			std::ostringstream sql;
			sql << "UPDATE `edit_listino` SET `xp`=" << m.new_xp
				<< ", `rune_num`=" << m.new_num << ", `rune_den`=" << m.new_den
				<< ", `updated_at`=CURRENT_TIMESTAMP WHERE `code`="
				<< sql_quote(m.code) << " AND `xp`=" << m.old_xp
				<< " AND `rune_num`=" << m.old_num
				<< " AND `rune_den`=" << m.old_den;
			db->execute(sql.str().c_str());
		}
	}
	catch(const std::exception& ex) {
		mudlog(LOG_SYSERR, "schema heal: UPDATE edit_listino pool base: %s",
			   ex.what());
		throw;
	}

	/* buy_step ufficiale del pool solo se ancora al default 1. */
	try {
		db->execute(
			"UPDATE `edit_listino` SET `buy_step`=10, "
			"`updated_at`=CURRENT_TIMESTAMP WHERE `buy_step`=1 AND `code` IN "
			"('hit','mana','move')");
		db->execute(
			"UPDATE `edit_listino` SET `buy_step`=5, "
			"`updated_at`=CURRENT_TIMESTAMP WHERE `buy_step`=1 AND `code` IN "
			"('hit_regen','mana_regen','move_regen')");
	}
	catch(const std::exception& ex) {
		mudlog(LOG_SYSERR, "schema heal: UPDATE edit_listino buy_step: %s",
			   ex.what());
		throw;
	}

	/* enabled=1 sulle righe attive solo se la colonna e' ancora tutta a 0
	 * (add column su DB gia' seminato). */
	try {
		db->execute("SET @heal_en_sum = (SELECT IFNULL(SUM(`enabled`),0) "
					"FROM `edit_listino`)");
		db->execute(
			"UPDATE `edit_listino` SET `enabled`=1, "
			"`updated_at`=CURRENT_TIMESTAMP "
			"WHERE (`on_obj`=1 OR `on_pc`=1) AND `enabled`=0 "
			"AND @heal_en_sum=0");
	}
	catch(const std::exception& ex) {
		mudlog(LOG_SYSERR, "schema heal: UPDATE edit_listino enabled: %s",
			   ex.what());
		throw;
	}

	/* Copia gli override KV da edit_pool_balance (se la tabella esiste) sulle
	 * righe listino gia' seedate, POI la droppa. Ordine fisso e idempotente:
	 *   1) CREATE IF NOT EXISTS (sopra)
	 *   2) bootstrap ODB (sopra): listino solo se vuota; rules/cap_group
	 *      solo se chiave assente
	 *   3) copia qui sotto, SOLO se `edit_pool_balance` esiste
	 *      (information_schema; se manca: no-op, niente errore)
	 *   4) DROP TABLE IF EXISTS
	 * Al reboot successivo la tabella vecchia non c'e' piu': la copia e' no-op
	 * e il bootstrap ODB conserva i valori gia' copiati/custom. */
	db->execute("SET @heal_has_epb = ("
				"SELECT COUNT(*) FROM information_schema.TABLES "
				"WHERE TABLE_SCHEMA = DATABASE() "
				"AND TABLE_NAME = 'edit_pool_balance')");

	auto copy_epb_if_present = [&](const std::string& update_sql) {
		/* PREPARE/EXECUTE: niente result set. Se la tabella manca, 'DO 0'. */
		db->execute(("SET @heal_epb_sql = IF(@heal_has_epb = 1, " +
					 sql_quote(update_sql.c_str()) + ", 'DO 0')").c_str());
		db->execute("PREPARE heal_epb_stmt FROM @heal_epb_sql");
		db->execute("EXECUTE heal_epb_stmt");
		db->execute("DEALLOCATE PREPARE heal_epb_stmt");
	};

	const char* kMap[][2] = {
		{"hp", "hit"},
		{"mana", "mana"},
		{"move", "move"},
		{"hp_regen", "hit_regen"},
		{"mana_regen", "mana_regen"},
		{"move_regen", "move_regen"},
	};
	for(const auto& m : kMap) {
		const std::string oldk = m[0];
		const std::string code = m[1];
		const std::string pre =
			"UPDATE `edit_listino` e INNER JOIN `edit_pool_balance` b ";
		copy_epb_if_present(pre + "ON b.`conf_key`='" + oldk + "_xp' "
							"SET e.`xp`=CAST(b.`conf_value` AS SIGNED) "
							"WHERE e.`code`='" + code + "'");
		copy_epb_if_present(pre + "ON b.`conf_key`='" + oldk + "_rune_num' "
							"SET e.`rune_num`=CAST(b.`conf_value` AS SIGNED) "
							"WHERE e.`code`='" + code + "'");
		copy_epb_if_present(pre + "ON b.`conf_key`='" + oldk + "_rune_den' "
							"SET e.`rune_den`=CAST(b.`conf_value` AS SIGNED) "
							"WHERE e.`code`='" + code + "'");
		copy_epb_if_present(pre + "ON b.`conf_key`='max_" + oldk + "' "
							"SET e.`cap_pc`=CAST(b.`conf_value` AS SIGNED) "
							"WHERE e.`code`='" + code + "'");
		copy_epb_if_present(pre + "ON b.`conf_key`='max_over_" + oldk + "' "
							"SET e.`over_cap`=CAST(b.`conf_value` AS SIGNED) "
							"WHERE e.`code`='" + code + "'");
		copy_epb_if_present(pre + "ON b.`conf_key`='over_" + oldk + "_xp' "
							"SET e.`over_xp`=CAST(b.`conf_value` AS SIGNED) "
							"WHERE e.`code`='" + code + "'");
		copy_epb_if_present(pre + "ON b.`conf_key`='over_" + oldk + "_rune_num' "
							"SET e.`over_rune`=CAST(b.`conf_value` AS SIGNED) "
							"WHERE e.`code`='" + code + "'");
	}
	mudlog(LOG_CHECK,
		   "schema heal: edit_pool_balance copy step done (no-op if table missing)");

	try {
		db->execute("DROP TABLE IF EXISTS `edit_pool_balance`");
	}
	catch(const std::exception& e) {
		mudlog(LOG_CHECK, "schema heal: DROP edit_pool_balance: %s", e.what());
	}

	ensure_column(db, "character_stats", "edit_spellfail",
				  "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_stats", "overedit_spellfail",
				  "SMALLINT NOT NULL DEFAULT 0");
}

/* Prezzi derent / disincanta (configure derent|disincanta). */
void heal_v15_service_balance(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `service_balance` ("
		"  `conf_key` varchar(64) NOT NULL PRIMARY KEY,"
		"  `conf_value` varchar(64) NOT NULL,"
		"  `updated_at` TIMESTAMP NOT NULL DEFAULT CURRENT_TIMESTAMP "
		"ON UPDATE CURRENT_TIMESTAMP"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
}

/* Fotografia del pg a ogni morte (refund nome death N pg): una riga per morte,
 * died_at = deleted_on degli oggetti DEATH della stessa morte. Colonne *_before/_after
 * in testo "colonna=valore;..." (character_stats + spells_to_learn, livelli per classe). */
void heal_v15_death_history(DB* db) {
	exec_ignore_exists(
		db,
		"CREATE TABLE IF NOT EXISTS `character_death_history` ("
		"  `id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,"
		"  `toon_id` BIGINT UNSIGNED NOT NULL,"
		"  `died_at` DATETIME NOT NULL,"
		"  `killer` VARCHAR(128) NOT NULL DEFAULT '',"
		"  `killed_by_type` INT NOT NULL DEFAULT 0,"
		"  `room` INT NOT NULL DEFAULT 0,"
		"  `exp_before` BIGINT NOT NULL DEFAULT 0,"
		"  `exp_after` BIGINT NULL,"
		"  `runes_before` INT NOT NULL DEFAULT 0,"
		"  `runes_after` INT NULL,"
		"  `levels_before` VARCHAR(128) NOT NULL DEFAULT '',"
		"  `levels_after` VARCHAR(128) NULL,"
		"  `stats_before` TEXT NOT NULL,"
		"  `stats_after` TEXT NULL,"
		"  `level_hp` TEXT NULL,"
		"  `resist_before` TEXT NULL,"
		"  `pg_restored_at` DATETIME NULL,"
		"  `pg_restored_by` VARCHAR(32) NULL,"
		"  PRIMARY KEY (`id`),"
		"  KEY `idx_death_history_toon_died` (`toon_id`, `died_at`),"
		"  CONSTRAINT `fk_death_history_toon` FOREIGN KEY (`toon_id`) REFERENCES `toon` (`id`)"
		"  ON DELETE CASCADE ON UPDATE CASCADE"
		") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4");
	/* Resistenze editpool prima della morte (refund death pg). */
	ensure_column(db, "character_death_history", "resist_before", "TEXT NULL");
}

/* Simboli di clan: il boot migrate lasciava ITEM2_PERSONAL (8) sul template e
 * wear() bloccava i vassalli. Idempotente; se clan_symbol non esiste salta. */
void heal_v15_clan_symbol_strip_personal(DB* db) {
	try {
		const unsigned long long rows = db->execute(
			"UPDATE `object_instance` AS oi "
			"INNER JOIN `clan_symbol` AS cs ON cs.`instance_id` = oi.`id` "
			"SET oi.`extra_flags2` = oi.`extra_flags2` & ~8 "
			"WHERE (oi.`extra_flags2` & 8) <> 0");
		mudlog(LOG_CHECK, "schema heal: cleared ITEM2_PERSONAL on %llu clan symbol instance(s)",
			   rows);
	}
	catch(const std::exception& e) {
		mudlog(LOG_CHECK, "schema heal: clan symbol ITEM2_PERSONAL step skipped (%s)",
			   e.what());
	}
}

/* Resistenze comprate con editpool sul PG: edit_value/overedit_value.
 * Piu' riallineo della scala susc nel listino. */
void heal_v15_character_resistance_edit(DB* db) {
	ensure_column(db, "character_resistance", "edit_value",
				  "SMALLINT NOT NULL DEFAULT 0");
	ensure_column(db, "character_resistance", "overedit_value",
				  "SMALLINT NOT NULL DEFAULT 0");
	/* Scala decisa: susc = -100 (era -50 nel primo seed). Solo righe ancora
	 * al vecchio valore: idempotente, non tocca modifiche fatte a mano. */
	try {
		const unsigned long long rows = db->execute(
			"UPDATE `edit_listino` SET `resist_equiv`=-100, "
			"`updated_at`=CURRENT_TIMESTAMP "
			"WHERE `category`='susc_bit' AND `resist_equiv`=-50");
		if(rows > 0) {
			mudlog(LOG_CHECK, "schema heal: edit_listino susc resist_equiv -50 -> -100 on %llu row(s)",
				   rows);
		}
	}
	catch(const std::exception& e) {
		mudlog(LOG_CHECK, "schema heal: edit_listino susc -100 step skipped (%s)", e.what());
	}
}

void heal_v15(DB* db) {
	/* v15: vault (raw SQL), colonne key_* -> senza prefisso, achievements.paid_level,
	 * character_core.load_room INT, character_level_hp, inventory overflow,
	 * edit_pool_event, toon_name_history, character_core.combat_view,
	 * spell_balance, edit_listino, service_balance, character_death_history. */
	heal_v15_vault_plans(db);
	heal_v15_unprefix_composite_keys(db);
	heal_v15_achie_paid_level(db);
	heal_v15_load_room_int(db);
	heal_v15_level_hp(db);
	heal_v15_inventory_overflow(db);
	heal_v15_edit_pool_event(db);
	heal_v15_toon_name_history(db);
	heal_v15_combat_view(db);
	heal_v15_spell_balance(db);
	heal_v15_edit_listino(db);
	heal_v15_service_balance(db);
	heal_v15_death_history(db);
	heal_v15_clan_symbol_strip_personal(db);
	heal_v15_character_resistance_edit(db);
}

void heal_v16(DB* db) {
	/* v16: via character_resistance.value. Il MUD non la leggeva: l'import
	 * legacy la ricavava dagli affect APPLY_IMMUNE/M_IMMUNE/SUSC, gia' copiati
	 * in character_affects e contati da SyncImmunities a runtime.
	 * DROP solo se la colonna esiste: idempotente a ogni boot. */
	exec_ignore_exists(db, "ALTER TABLE `character_resistance` DROP COLUMN `value`");
	ensure_column(db, "character_stats", "overedit_dispel_bonus",
				  "SMALLINT NOT NULL DEFAULT 0");
}

/* v17: vnum oggetto a 32 bit (i premi procarea superano 65535 e venivano
 * troncati). MODIFY idempotente a ogni boot. Le righe gia' troncate non si
 * toccano qui: un vnum basso puo' essere un oggetto vero, vanno controllate. */
void heal_v17(DB* db) {
	exec_ignore_exists(db, "ALTER TABLE `character_inventory` MODIFY COLUMN `item_number` INT UNSIGNED NOT NULL DEFAULT 0");
	exec_ignore_exists(db, "ALTER TABLE `character_inventory_overflow` MODIFY COLUMN `item_number` INT UNSIGNED NOT NULL DEFAULT 0");
	exec_ignore_exists(db, "ALTER TABLE `vault_item` MODIFY COLUMN `item_number` INT UNSIGNED NOT NULL");
	exec_ignore_exists(db, "ALTER TABLE `vault_log` MODIFY COLUMN `item_number` INT UNSIGNED NOT NULL DEFAULT 0");
}

using HealStepFn = void (*)(DB*);

/**
 * Indice = model version. nullptr = nessuno step (v0/v1 = create_schema).
 * Quando si apre model 1.N in account.hpp, aggiungere heal_vN qui.
 */
constexpr HealStepFn kHealByVersion[] = {
	nullptr,  /* 0 */
	nullptr,  /* 1 - schema base via create_schema */
	heal_v2,  /* 2 */
	heal_v3,  /* 3 */
	heal_v4,  /* 4 */
	heal_v5,  /* 5 */
	heal_v6,  /* 6 */
	heal_v7,  /* 7 */
	heal_v8,  /* 8 */
	heal_v9,  /* 9 */
	heal_v10, /* 10 */
	heal_v11, /* 11 */
	heal_v12, /* 12 */
	heal_v13, /* 13 - object_instance_extradesc */
	heal_v14, /* 14 - character_item_loss */
	heal_v15, /* 15 - vault*, paid_level, load_room INT, inventory overflow, edit_pool_event, toon_name_history, combat_view, spell_balance */
	heal_v16, /* 16 - DROP character_resistance.value */
	heal_v17, /* 17 - item_number INT UNSIGNED (inventario, overflow, vault) */
};

constexpr odb::schema_version kHealStepsMax =
	static_cast<odb::schema_version>(std::size(kHealByVersion) - 1);

void account_schema_apply_through(DB* db, odb::schema_version target_version) {
	const odb::schema_version last =
		target_version < kHealStepsMax ? target_version : kHealStepsMax;
	for(odb::schema_version ver = 2; ver <= last; ++ver) {
		if(kHealByVersion[ver] != nullptr) {
			kHealByVersion[ver](db);
		}
	}
	if(target_version > kHealStepsMax) {
		mudlog(LOG_SYSERR,
			   "schema heal: target version %llu > last heal step %llu - "
			   "aggiungere heal_vN in odb_schema_heal.cpp",
			   static_cast<unsigned long long>(target_version),
			   static_cast<unsigned long long>(kHealStepsMax));
	}
}

void account_schema_set_version(DB* db, odb::schema_version version) {
	char sql[192];
	std::snprintf(sql, sizeof(sql),
				  "UPDATE `schema_version` SET `version` = %llu, `migration` = 0 "
				  "WHERE `name` = 'account'",
				  static_cast<unsigned long long>(version));
	db->execute(sql);
}

} // namespace

odb::schema_version account_schema_heal(DB* db, odb::schema_version target_version) {
	if(db == nullptr || target_version == 0) {
		return 0;
	}

	const odb::schema_version before = db->schema_version("account");
	mudlog(LOG_CHECK,
		   "schema heal: applying all steps 2..%llu (schema_version now %llu)",
		   static_cast<unsigned long long>(target_version < kHealStepsMax ? target_version
																		 : kHealStepsMax),
		   static_cast<unsigned long long>(before));

	{
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		account_schema_apply_through(db, target_version);
		t.commit();
	}

	odb::schema_version after = db->schema_version("account");
	if(after < target_version && target_version <= kHealStepsMax) {
		odb::transaction t(db->begin());
		t.tracer(logTracer);
		account_schema_set_version(db, target_version);
		t.commit();
		after = db->schema_version("account");
		mudlog(LOG_ALWAYS,
			   "schema heal: advanced schema_version account %llu -> %llu (idempotent catch-up)",
			   static_cast<unsigned long long>(before),
			   static_cast<unsigned long long>(after));
	} else if(after < target_version) {
		mudlog(LOG_SYSERR,
			   "schema heal: cannot advance to %llu - heal steps only to %llu",
			   static_cast<unsigned long long>(target_version),
			   static_cast<unsigned long long>(kHealStepsMax));
	} else {
		mudlog(LOG_CHECK, "schema heal: schema_version already %llu",
			   static_cast<unsigned long long>(after));
	}
	return after;
}

#else /* !USE_MYSQL */

odb::schema_version account_schema_heal(DB* /*db*/, odb::schema_version target_version) {
	return target_version;
}

#endif

} // namespace Alarmud
