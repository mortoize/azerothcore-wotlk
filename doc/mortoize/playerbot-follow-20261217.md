# Playerbot chat control and addclass follow repair

The paired Playerbots revision is `61f6a5f99c4cdc56a8f77a6f7f2b007991d64ece`.
It retains captured command identities across queue copies and removes inherited
autonomous movement when managed addclass bots log in or receive `follow`.
The core gameplay code and database schemas do not change in this integration.

The six `PlayerbotFollowCommandTest` regressions are mandatory. They cover
whisper/party/raid queue copies, session replacement, saved autonomous profiles,
combat/taxi movement, explicit autonomous mode and a missing master. The paired
candidate passed all six and all 109 previous mandatory core regressions before
acceptance. The release gate now requires all 115.

The user's 2026-12-17 instruction to deploy the checked candidate on Monster
accepts this repair. Runtime packaging and production verification are recorded
in the owned `mortoize/wotlk-deployment` repository. Native human dungeon/raid
gameplay acceptance remains separate from the automated tests.
