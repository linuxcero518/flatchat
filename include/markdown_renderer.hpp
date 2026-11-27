#pragma once

#include <gtk/gtk.h>
#include <string>

namespace flatchat {

// Builds a GTK 3 container rendering Markdown text using native labels, Pango markup, and code blocks.
GtkWidget* create_markdown_widget(const std::string& markdown_text);

} // namespace flatchat
