CREATE TABLE IF NOT EXISTS `feature_access_operations` (
  `operation_id` CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  `realm_id` INT UNSIGNED NOT NULL,
  `actor` VARCHAR(96) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  `request_id` VARCHAR(64) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  `permission_id` INT UNSIGNED NOT NULL,
  `target_account` INT UNSIGNED NOT NULL,
  `payload` TEXT NOT NULL,
  `state` VARCHAR(20) NOT NULL,
  `result` MEDIUMTEXT NOT NULL,
  `created_at` DATETIME NOT NULL,
  `updated_at` DATETIME NOT NULL,
  PRIMARY KEY (`operation_id`),
  UNIQUE KEY `request_identity` (`realm_id`,`actor`,`request_id`),
  KEY `target_state` (`realm_id`,`target_account`,`state`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

CREATE TABLE IF NOT EXISTS `feature_access_operation_events` (
  `event_id` BIGINT UNSIGNED NOT NULL AUTO_INCREMENT,
  `operation_id` CHAR(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
  `previous_state` VARCHAR(20) NOT NULL,
  `state` VARCHAR(20) NOT NULL,
  `result` MEDIUMTEXT NOT NULL,
  `created_at` DATETIME NOT NULL,
  PRIMARY KEY (`event_id`),
  KEY `operation_events` (`operation_id`,`event_id`)
) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4;

DROP TRIGGER IF EXISTS `feature_access_operation_insert`;
CREATE TRIGGER `feature_access_operation_insert` AFTER INSERT ON `feature_access_operations`
FOR EACH ROW INSERT INTO `feature_access_operation_events` (`operation_id`,`previous_state`,`state`,`result`,`created_at`)
VALUES (NEW.operation_id,'',NEW.state,NEW.result,UTC_TIMESTAMP());

DROP TRIGGER IF EXISTS `feature_access_operation_update`;
CREATE TRIGGER `feature_access_operation_update` AFTER UPDATE ON `feature_access_operations`
FOR EACH ROW INSERT INTO `feature_access_operation_events` (`operation_id`,`previous_state`,`state`,`result`,`created_at`)
SELECT NEW.operation_id,OLD.state,NEW.state,NEW.result,UTC_TIMESTAMP()
WHERE OLD.state <> NEW.state OR OLD.result <> NEW.result;

-- Keep existing grants and never replace a conflicting permission definition.
INSERT INTO `rbac_permissions` (`id`,`name`)
SELECT 100001,'DM.Use' FROM DUAL
WHERE NOT EXISTS (SELECT 1 FROM `rbac_permissions` WHERE `id`=100001 OR `name`='DM.Use');
INSERT INTO `rbac_permissions` (`id`,`name`)
SELECT 100002,'Playerbots.Use' FROM DUAL
WHERE NOT EXISTS (SELECT 1 FROM `rbac_permissions` WHERE `id`=100002 OR `name`='Playerbots.Use');
