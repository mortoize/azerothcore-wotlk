-- Receipt is committed atomically with the character and its pet.
CREATE TABLE IF NOT EXISTS `managed_session_save_receipts` (
 `save_token` char(32) CHARACTER SET ascii COLLATE ascii_bin NOT NULL,
 `guid` int unsigned NOT NULL, `saved_at` timestamp NOT NULL,
 PRIMARY KEY (`save_token`), KEY `character` (`guid`)
) ENGINE=InnoDB;
