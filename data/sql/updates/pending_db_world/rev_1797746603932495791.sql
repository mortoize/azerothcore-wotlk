-- Keep the scripted NPC as TALK speaker; the invoker (including pets/guardians) is the talk target.
-- Preserve complete entry blocks and existing SmartEvent condition id 2 for 30725.
DELETE FROM `smart_scripts` WHERE `entryorguid` IN (28575, 30725) AND `source_type` = 0;
INSERT INTO `smart_scripts` (`entryorguid`, `source_type`, `id`, `link`, `event_type`, `event_phase_mask`, `event_chance`, `event_flags`, `event_param1`, `event_param2`, `event_param3`, `event_param4`, `event_param5`, `event_param6`, `action_type`, `action_param1`, `action_param2`, `action_param3`, `action_param4`, `action_param5`, `action_param6`, `target_type`, `target_param1`, `target_param2`, `target_param3`, `target_param4`, `target_x`, `target_y`, `target_z`, `target_o`, `comment`) VALUES
(28575, 0, 0, 0, 4, 0, 100, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 0, 'Rhunok''s Tormentor - On Aggro - Say Line 0'),
(28575, 0, 1, 0, 0, 0, 100, 0, 3000, 8000, 10000, 20000, 0, 0, 11, 38556, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 'Rhunok''s Tormentor - In Combat - Cast ''Throw'''),
(28575, 0, 2, 0, 0, 0, 100, 0, 5000, 30000, 30000, 35000, 0, 0, 11, 54526, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 'Rhunok''s Tormentor - In Combat - Cast ''Torment'''),
(28575, 0, 3, 0, 1, 0, 100, 0, 5000, 30000, 30000, 40000, 0, 0, 11, 51603, 0, 0, 0, 0, 0, 10, 95460, 28416, 0, 0, 0, 0, 0, 0, 'Rhunok''s Tormentor - Out of Combat - Cast ''Throw Spear'''),
(30725, 0, 0, 0, 9, 0, 100, 0, 0, 0, 15000, 25000, 0, 5, 11, 60870, 0, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 'Jotunheim Sleep-Watcher - Within 0-5 Range - Cast ''Bludgeoning Strike'''),
(30725, 0, 1, 0, 106, 0, 100, 0, 30000, 45000, 30000, 45000, 0, 10, 11, 13730, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 'Jotunheim Sleep-Watcher - Within 0-5000 Range - Cast ''Demoralizing Shout'''),
(30725, 0, 2, 0, 6, 0, 100, 512, 0, 0, 0, 0, 0, 0, 33, 30644, 0, 0, 0, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 0, 'Jotunheim Sleep-Watcher - On Just Died - Quest Credit ''The Art of Being a Water Terror'''),
(30725, 0, 3, 0, 4, 0, 66, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 7, 0, 0, 0, 0, 0, 0, 0, 0, 'Jotunheim Sleep-Watcher - On Agro - Say');
