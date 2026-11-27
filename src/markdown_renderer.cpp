#include "markdown_renderer.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace flatchat {

namespace {

enum class SegmentKind {
    MarkdownText,
    CodeBlock
};

struct MarkdownSegment {
    SegmentKind kind = SegmentKind::MarkdownText;
    std::string language;
    std::string content;
};

std::string escape_pango(std::string_view input) {
    std::string out;
    out.reserve(input.size() + 16);
    for (char ch : input) {
        switch (ch) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            default: out.push_back(ch); break;
        }
    }
    return out;
}

std::string trim_newlines(std::string_view input) {
    std::size_t start = 0;
    while (start < input.size() && (input[start] == '\n' || input[start] == '\r')) {
        ++start;
    }
    std::size_t end = input.size();
    while (end > start && (input[end - 1] == '\n' || input[end - 1] == '\r')) {
        --end;
    }
    return std::string(input.substr(start, end - start));
}

// Splits fenced code blocks (```) from standard Markdown prose.
std::vector<MarkdownSegment> split_fenced_blocks(std::string_view text) {
    std::vector<MarkdownSegment> segments;
    std::size_t pos = 0;
    std::size_t text_start = 0;

    while (pos < text.size()) {
        const std::size_t fence_open = text.find("```", pos);
        if (fence_open == std::string_view::npos) {
            break;
        }

        // Only treat ``` as a fence if at start of string or start of line.
        if (fence_open > 0 && text[fence_open - 1] != '\n') {
            pos = fence_open + 3;
            continue;
        }

        if (fence_open > text_start) {
            std::string prose = trim_newlines(text.substr(text_start, fence_open - text_start));
            if (!prose.empty()) {
                segments.push_back(MarkdownSegment{SegmentKind::MarkdownText, {}, std::move(prose)});
            }
        }

        const std::size_t line_end = text.find('\n', fence_open + 3);
        if (line_end == std::string_view::npos) {
            // Unclosed fence at end of message: treat remainder as prose.
            text_start = fence_open;
            break;
        }

        std::string lang(text.substr(fence_open + 3, line_end - (fence_open + 3)));
        while (!lang.empty() && (lang.back() == '\r' || lang.back() == ' ' || lang.back() == '\t')) {
            lang.pop_back();
        }

        const std::size_t code_start = line_end + 1;
        std::size_t search_close = code_start;
        std::size_t fence_close = std::string_view::npos;

        while (search_close < text.size()) {
            const std::size_t candidate = text.find("```", search_close);
            if (candidate == std::string_view::npos) {
                break;
            }
            if (candidate == code_start || text[candidate - 1] == '\n') {
                fence_close = candidate;
                break;
            }
            search_close = candidate + 3;
        }

        if (fence_close == std::string_view::npos) {
            // Unclosed fence (e.g. truncated output): render remaining lines as code block.
            std::string code = trim_newlines(text.substr(code_start));
            segments.push_back(MarkdownSegment{SegmentKind::CodeBlock, std::move(lang), std::move(code)});
            return segments;
        }

        std::string code = trim_newlines(text.substr(code_start, fence_close - code_start));
        segments.push_back(MarkdownSegment{SegmentKind::CodeBlock, std::move(lang), std::move(code)});

        const std::size_t after_close = text.find('\n', fence_close + 3);
        if (after_close == std::string_view::npos) {
            return segments;
        }
        pos = after_close + 1;
        text_start = pos;
    }

    if (text_start < text.size()) {
        std::string tail = trim_newlines(text.substr(text_start));
        if (!tail.empty()) {
            segments.push_back(MarkdownSegment{SegmentKind::MarkdownText, {}, std::move(tail)});
        }
    }

    return segments;
}

// Formats inline Markdown (`code`, **bold**, *italic*) into valid Pango markup.
std::string format_inline_pango(std::string_view line) {
    std::string out;
    out.reserve(line.size() + 32);

    std::size_t i = 0;
    while (i < line.size()) {
        // Inline code: `...`
        if (line[i] == '`') {
            const std::size_t close = line.find('`', i + 1);
            if (close != std::string_view::npos && close > i + 1) {
                out += "<tt><span background=\"#2b2d30\" foreground=\"#f8c555\"> ";
                out += escape_pango(line.substr(i + 1, close - (i + 1)));
                out += " </span></tt>";
                i = close + 1;
                continue;
            }
        }

        // Bold: **...**
        if (i + 1 < line.size() && line[i] == '*' && line[i + 1] == '*') {
            const std::size_t close = line.find("**", i + 2);
            if (close != std::string_view::npos && close > i + 2) {
                out += "<b>";
                out += format_inline_pango(line.substr(i + 2, close - (i + 2)));
                out += "</b>";
                i = close + 2;
                continue;
            }
        }

        // Italic: *...*
        if (line[i] == '*' && (i + 1 >= line.size() || line[i + 1] != '*')) {
            const std::size_t close = line.find('*', i + 1);
            if (close != std::string_view::npos && close > i + 1) {
                out += "<i>";
                out += format_inline_pango(line.substr(i + 1, close - (i + 1)));
                out += "</i>";
                i = close + 1;
                continue;
            }
        }

        switch (line[i]) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            default: out.push_back(line[i]); break;
        }
        ++i;
    }

    return out;
}

std::string markdown_prose_to_pango(std::string_view prose) {
    std::string result;
    result.reserve(prose.size() + 64);

    std::size_t pos = 0;
    bool first_line = true;

    while (pos <= prose.size()) {
        const std::size_t nl = prose.find('\n', pos);
        std::string_view raw_line =
            (nl == std::string_view::npos) ? prose.substr(pos) : prose.substr(pos, nl - pos);

        if (!raw_line.empty() && raw_line.back() == '\r') {
            raw_line.remove_suffix(1);
        }

        if (!first_line) {
            result.push_back('\n');
        }
        first_line = false;

        // Horizontal rule: --- or ***
        if (raw_line == "---" || raw_line == "***" || raw_line == "___") {
            result += "<span foreground=\"#5f6368\">────────────────────</span>";
        }
        // Headings: #, ##, ###
        else if (raw_line.starts_with("### ")) {
            result += "<span size=\"large\" weight=\"bold\" foreground=\"#a8c7fa\">";
            result += format_inline_pango(raw_line.substr(4));
            result += "</span>";
        } else if (raw_line.starts_with("## ")) {
            result += "<span size=\"x-large\" weight=\"bold\" foreground=\"#a8c7fa\">";
            result += format_inline_pango(raw_line.substr(3));
            result += "</span>";
        } else if (raw_line.starts_with("# ")) {
            result += "<span size=\"xx-large\" weight=\"bold\" foreground=\"#ffffff\">";
            result += format_inline_pango(raw_line.substr(2));
            result += "</span>";
        }
        // Blockquote: > ...
        else if (raw_line.starts_with("> ")) {
            result += "<span foreground=\"#9aa0a6\">┃ <i>";
            result += format_inline_pango(raw_line.substr(2));
            result += "</i></span>";
        }
        // Unordered list: - item or * item
        else if (raw_line.starts_with("- ") || raw_line.starts_with("* ")) {
            result += "  • ";
            result += format_inline_pango(raw_line.substr(2));
        } else {
            result += format_inline_pango(raw_line);
        }

        if (nl == std::string_view::npos) {
            break;
        }
        pos = nl + 1;
    }

    return result;
}

GtkWidget* create_code_block_widget(const std::string& language, const std::string& code) {
    GtkWidget* container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_style_context_add_class(gtk_widget_get_style_context(container), "md-code-block");

    if (!language.empty()) {
        GtkWidget* lang_label = gtk_label_new(language.c_str());
        gtk_widget_set_halign(lang_label, GTK_ALIGN_START);
        gtk_style_context_add_class(gtk_widget_get_style_context(lang_label), "md-code-lang");
        gtk_box_pack_start(GTK_BOX(container), lang_label, FALSE, FALSE, 0);
    }

    GtkWidget* code_label = gtk_label_new(code.c_str());
    gtk_label_set_selectable(GTK_LABEL(code_label), TRUE);
    gtk_label_set_line_wrap(GTK_LABEL(code_label), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(code_label), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_xalign(GTK_LABEL(code_label), 0.0f);
    gtk_style_context_add_class(gtk_widget_get_style_context(code_label), "md-code-text");
    gtk_box_pack_start(GTK_BOX(container), code_label, FALSE, FALSE, 0);

    return container;
}

} // namespace

GtkWidget* create_markdown_widget(const std::string& markdown_text) {
    GtkWidget* vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    const auto segments = split_fenced_blocks(markdown_text);

    if (segments.empty()) {
        GtkWidget* empty_label = gtk_label_new("");
        gtk_label_set_xalign(GTK_LABEL(empty_label), 0.0f);
        gtk_box_pack_start(GTK_BOX(vbox), empty_label, FALSE, FALSE, 0);
        return vbox;
    }

    for (const auto& segment : segments) {
        if (segment.kind == SegmentKind::CodeBlock) {
            gtk_box_pack_start(
                GTK_BOX(vbox),
                create_code_block_widget(segment.language, segment.content),
                FALSE,
                FALSE,
                2);
        } else {
            const std::string markup = markdown_prose_to_pango(segment.content);
            GtkWidget* label = gtk_label_new(nullptr);
            gtk_label_set_markup(GTK_LABEL(label), markup.c_str());
            gtk_label_set_line_wrap(GTK_LABEL(label), TRUE);
            gtk_label_set_line_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
            gtk_label_set_selectable(GTK_LABEL(label), TRUE);
            gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
            gtk_box_pack_start(GTK_BOX(vbox), label, FALSE, FALSE, 0);
        }
    }

    return vbox;
}

} // namespace flatchat
