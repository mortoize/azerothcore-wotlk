-- BC03: Omor's missing Orbital Strike / Shadow Whip spell chain.
-- Adapted from TrinityCore 73d1ea35b5b2653ab088ab9611b61687ca0540f7 (offl).
-- Server-side spell_dbc entries 35642 and 32185 already exist; do not replace native spell data.
DELETE FROM `spell_script_names` WHERE `ScriptName` IN ('spell_omor_the_unscarred_orbital_strike_target', 'spell_omor_the_unscarred_orbital_strike_whip');
INSERT INTO `spell_script_names` (`spell_id`, `ScriptName`) VALUES
(35642, 'spell_omor_the_unscarred_orbital_strike_target'),
(32185, 'spell_omor_the_unscarred_orbital_strike_whip');

-- Use a new group so existing aggro/summon/curse/kill/death/wipe text assignments stay intact.
DELETE FROM `creature_text` WHERE `CreatureID` = 17308 AND `GroupID` = 6;
INSERT INTO `creature_text` (`CreatureID`, `GroupID`, `ID`, `Text`, `Type`, `Language`, `Probability`, `Emote`, `Duration`, `Sound`, `BroadcastTextId`, `TextRange`, `comment`) VALUES
(17308, 6, 0, 'A-kreesh!', 14, 0, 100, 0, 0, 10278, 17636, 0, 'Omor the Unscarred - SAY_KNOCK');
