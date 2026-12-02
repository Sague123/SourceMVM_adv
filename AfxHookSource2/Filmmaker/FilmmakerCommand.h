#pragma once

// The mirv_filmmaker dispatcher, callable without going through the console
// (the tool bridge runs command lines with it). args->ArgV(0) is the command name.

#include "../../Shared/AfxConsole.h"

void FilmmakerCommand_Run(advancedfx::ICommandArgs* args);
