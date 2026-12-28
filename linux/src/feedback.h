// Crash reports, problem reports and feedback.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#pragma once

#include <gtk/gtk.h>

namespace readmd_linux {

void install_crash_handler();
void set_crash_context(int scale, bool dark);
void offer_crash_report(GtkWindow* owner);
void send_feedback(GtkWindow* owner);
void report_problem(GtkWindow* owner);

}  // namespace readmd_linux
