// Crash reports, problem reports and feedback. ReadMD sends nothing itself:
// it shows the text, and only if the user asks does it open their email
// program with that text filled in.
#pragma once

#include <windows.h>

namespace readmd_win {

// Catches crashes and writes a short report to
// %LOCALAPPDATA%\ReadMD\Crashes. Call once, before anything can fail.
void install_crash_handler();

// The DPI and theme to mention in a crash report.
void set_crash_context(unsigned dpi, bool dark);

// Asks about a crash from an earlier run, once. Does nothing if there is none.
void offer_crash_report(HWND owner);

void send_feedback(HWND owner);   // Help > Send Feedback
void report_problem(HWND owner);  // Help > Report a Problem

}  // namespace readmd_win
