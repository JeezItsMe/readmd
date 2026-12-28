// Page setup and Print.
// Copyright (C) 2026 ReadMD contributors. GPL-3.0 with App Store exception.
#pragma once

#include <gtk/gtk.h>

#include <string>

#include "view.h"

namespace readmd_linux {

void page_setup(GtkWindow* parent);
void print_document(GtkWindow* parent, const DocumentView& view, const std::string& title);
// Straight to a PDF file, for tests.
bool export_pdf(const DocumentView& view, const std::string& path);

}  // namespace readmd_linux
