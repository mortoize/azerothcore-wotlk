-- Each acceptance is an event, including multiple acceptances in one second.
ALTER TABLE `quest_tracker`
    DROP INDEX `idx_latest_quest_for_character`,
    ADD COLUMN `accept_id` bigint unsigned NOT NULL AUTO_INCREMENT FIRST,
    ADD PRIMARY KEY (`accept_id`),
    MODIFY COLUMN `quest_accept_time` datetime(6) NOT NULL,
    MODIFY COLUMN `quest_complete_time` datetime(6) DEFAULT NULL,
    MODIFY COLUMN `quest_abandon_time` datetime(6) DEFAULT NULL,
    ADD INDEX `idx_latest_quest_for_character` (`id`, `character_guid`, `quest_accept_time` DESC, `accept_id` DESC);

-- Non-unique: preserve legitimate duplicate loot rows while avoiding table-wide DELETE scans.
ALTER TABLE `item_loot_storage`
    ADD INDEX `idx_container_item` (`containerGUID`, `itemid`, `count`, `item_index`);
