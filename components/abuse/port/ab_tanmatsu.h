// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT

#pragma once

#define AB_SD_MOUNT "/sd"
#define AB_FOLDER "/abuse"  // as the player sees it on the card
#define AB_GAME_DIR AB_SD_MOUNT AB_FOLDER  // the game's files, the log
#define AB_SAVE_DIR AB_GAME_DIR "/saves"   // saved games, settings, light.tbl
#define AB_RECORD   AB_GAME_DIR "/test-record.txt"

// Shows a text until a key goes down, then starts the launcher.
typedef void (*ab_fatal_fn)(const char* text);

// Starts the game on a task of its own and returns.
void ab_tanmatsu_start(ab_fatal_fn fatal);
