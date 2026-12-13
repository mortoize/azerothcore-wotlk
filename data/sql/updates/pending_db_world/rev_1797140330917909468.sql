-- Bind only the generated-Deadmines spell adapter; native uses of Fire Cannon retain their default effect.
DELETE FROM `spell_script_names` WHERE `spell_id` = 6250 AND `ScriptName` = 'spell_dm_fire_cannon';
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(6250, 'spell_dm_fire_cannon');
