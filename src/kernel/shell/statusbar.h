#pragma once

// Draws the name of the system and the time at the top of the screen. It is
// cheap to call this often: nothing happens until the time changes.
void STATUSBAR_Update(void);
