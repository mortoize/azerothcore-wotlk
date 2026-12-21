-- V01: restore Fairbanks' Fear/Sleep and hostile Dispel Magic.
-- Source: ACID 109d4115f61dc7a319c824d075b17d0c17fbdc3b (X-Savior).
-- Fear 40s and Sleep 30s are cMaNGOS ACID port values, not retail-measured timers.
-- ACID HOSTILE_RANDOM_NOT_TOP maps to SmartAI 6; Sleep 8399 is a caster-centered area spell.
-- Existing combat timers, initialization, gossip and Corrupted Ashbringer RP are preserved.
DELETE FROM `smart_scripts` WHERE `entryorguid` = 4542 AND `source_type` = 0;
INSERT INTO `smart_scripts` (`entryorguid`, `source_type`, `id`, `link`, `event_type`, `event_phase_mask`, `event_chance`, `event_flags`, `event_param1`, `event_param2`, `event_param3`, `event_param4`, `event_param5`, `event_param6`, `action_type`, `action_param1`, `action_param2`, `action_param3`, `action_param4`, `action_param5`, `action_param6`, `target_type`, `target_param1`, `target_param2`, `target_param3`, `target_param4`, `target_x`, `target_y`, `target_z`, `target_o`, `comment`) VALUES
(4542,0,0,0,0,0,100,0,7000,11000,30000,40000,0,0,11,8282,0,0,0,0,0,5,20,0,0,0,0,0,0,0,'High Inquisitor Fairbanks - In Combat - Cast Curse of Blood'),
(4542,0,1,0,0,0,100,0,6000,11000,15000,20000,0,0,11,15090,0,0,0,0,0,5,0,1,0,0,0,0,0,0,'High Inquisitor Fairbanks - In Combat - Cast Dispel Magic'),
(4542,0,2,0,0,0,100,0,0,3000,20000,20000,0,0,11,11647,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'High Inquisitor Fairbanks - In Combat - Cast Power Word: Shield'),
(4542,0,3,0,0,0,100,0,10000,15000,20000,20000,0,0,11,12039,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'High Inquisitor Fairbanks - In Combat - Cast Heal'),
(4542,0,4,5,37,0,100,1,0,0,0,0,0,0,83,1,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'fairbanks - initializes -Remove UNIT_NPC_FLAG_GOSSIP'),
(4542,0,5,0,61,0,100,0,0,0,0,0,0,0,40,1,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'fairbanks - initializes - set_sheath ‘SHEATH_STATE_MELEE’'),
(4542,0,6,0,62,0,100,0,7282,0,0,0,0,0,80,454200,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'fairbanks- Gossip_Select 7282 - emto (273 ,1,1)'),
(4542,0,7,0,62,0,100,0,7280,0,0,0,0,0,80,454201,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'fairbanks - Gossip_Select 7280 -emto (1,273,5)'),
(4542,0,8,0,62,0,100,0,7278,0,0,0,0,0,80,454202,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'fairbanks - Gossip_Select 7278 - emto (273,1,1)'),
(4542,0,9,0,62,0,100,0,7274,0,0,0,0,0,80,454203,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'fairbanks - Gossip_Select 7274 - emto (274,1,1)'),
(4542,0,10,0,62,0,100,0,7268,0,0,0,0,0,80,454204,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'fairbanks - Gossip_Select 7268 - emto (274,1,397)'),
(4542,0,11,0,8,0,100,1,28441,0,0,0,0,0,80,454205,2,0,0,0,0,1,0,0,0,0,0,0,0,0,'High Inquisitor Fairbanks - On Spellhit \'AB Effect 000\' - Run Script (No Repeat)'),
(4542,0,12,0,0,0,100,0,40000,40000,40000,40000,0,0,11,12096,0,0,0,0,0,6,0,0,0,0,0,0,0,0,'High Inquisitor Fairbanks - In Combat - Cast Fear'),
(4542,0,13,0,0,0,100,0,30000,30000,30000,30000,0,0,11,8399,0,0,0,0,0,1,0,0,0,0,0,0,0,0,'High Inquisitor Fairbanks - In Combat - Cast Sleep');
