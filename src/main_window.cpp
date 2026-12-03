#include "main_window.hpp"
#include "markdown_renderer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <utility>

namespace flatchat {

namespace {

// Dark theme styling matching dark web interfaces with charcoal surfaces and gray inputs.
constexpr const char* kAppCss = R"(
window,
.chat-area,
.chat-area viewport,
.chat-area scrolledwindow {
    background-color: #131314;
    color: #e3e3e3;
}

.left-drawer,
.left-drawer viewport,
.left-drawer scrolledwindow {
    background-color: #1e1f20;
    color: #e3e3e3;
    border-right: 1px solid #333537;
}

.left-icon-rail {
    background-color: #18191b;
    color: #e3e3e3;
    border-right: 1px solid #2b2d30;
}

.left-icon-rail togglebutton {
    background-color: transparent;
    color: #c4c7c5;
    border: none;
    border-radius: 8px;
    padding: 8px;
}

.left-icon-rail togglebutton:hover {
    background-color: #282a2c;
    color: #ffffff;
}

.left-icon-rail togglebutton:checked {
    background-color: #2c2e30;
    color: #8ab4f8;
}

listbox,
listbox row {
    background-color: transparent;
    color: #e3e3e3;
}

listbox row:hover {
    background-color: #282a2c;
}

listbox row:selected {
    background-color: #2c2e30;
    color: #ffffff;
}

.history-title-item {
    padding: 8px 10px;
    border-radius: 8px;
}

label {
    color: #e3e3e3;
}

entry,
spinbutton,
textview,
textview text,
combobox button {
    background-color: #282a2c;
    color: #ffffff;
    caret-color: #ffffff;
    border-color: #3c4043;
}

entry:focus,
spinbutton:focus,
textview:focus,
combobox button:focus {
    border-color: #8ab4f8;
}

entry selection,
textview text selection {
    background-color: #3c4043;
    color: #ffffff;
}

button {
    background-color: #2c2e30;
    color: #ffffff;
    border-color: #444746;
}

button:hover {
    background-color: #37393b;
}

button:active {
    background-color: #444746;
}

frame > border,
separator,
paned > separator {
    background-color: #333537;
    border-color: #333537;
}

.msg-card-user {
    background-color: #282a2c;
    border: 1px solid #3c4043;
    border-radius: 10px;
    padding: 10px 12px;
    margin: 4px 12px 4px 48px;
}

.msg-card-assistant {
    background-color: #1e1f20;
    border: 1px solid #2e3032;
    border-radius: 10px;
    padding: 10px 12px;
    margin: 4px 48px 4px 12px;
}

.msg-role-label {
    font-weight: bold;
    font-size: 0.85em;
    color: #a8c7fa;
}

.status-bar-label {
    font-size: 0.85em;
    color: #c4c7c5;
}

.md-code-block {
    background-color: #131314;
    border: 1px solid #3c4043;
    border-radius: 6px;
    padding: 8px 10px;
    margin: 2px 0;
}

.md-code-lang {
    font-size: 0.78em;
    font-weight: bold;
    color: #9aa0a6;
}

.md-code-text {
    font-family: monospace;
    font-size: 0.92em;
    color: #e8eaed;
}
)";

std::string get_text_view_string(GtkWidget* text_view) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
    GtkTextIter start;
    GtkTextIter end;
    gtk_text_buffer_get_start_iter(buffer, &start);
    gtk_text_buffer_get_end_iter(buffer, &end);

    gchar* raw = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
    std::string result = (raw != nullptr) ? raw : "";
    g_free(raw);
    return result;
}

void set_text_view_string(GtkWidget* text_view, const std::string& text) {
    GtkTextBuffer* buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text_view));
    gtk_text_buffer_set_text(buffer, text.c_str(), static_cast<gint>(text.size()));
}

std::string trim_copy(const std::string& input) {
    const auto first = input.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = input.find_last_not_of(" \t\r\n");
    return input.substr(first, last - first + 1);
}

GtkWidget* make_field_label(const char* text) {
    GtkWidget* label = gtk_label_new(text);
    gtk_widget_set_halign(label, GTK_ALIGN_START);
    return label;
}

GtkWidget* make_icon_tab_button(const char* icon_name, const char* fallback_label, const char* tooltip) {
    GtkWidget* button = gtk_toggle_button_new();
    gtk_widget_set_tooltip_text(button, tooltip);

    GtkWidget* image = gtk_image_new_from_icon_name(icon_name, GTK_ICON_SIZE_MENU);
    if (image != nullptr) {
        gtk_container_add(GTK_CONTAINER(button), image);
    } else {
        GtkWidget* label = gtk_label_new(fallback_label);
        gtk_container_add(GTK_CONTAINER(button), label);
    }

    return button;
}

// Shows or hides a label+widget pair, keeping show_all() from forcing them visible.
void set_pair_visible(GtkWidget* label, GtkWidget* widget, bool visible) {
    gtk_widget_set_no_show_all(label, visible ? FALSE : TRUE);
    gtk_widget_set_no_show_all(widget, visible ? FALSE : TRUE);

    if (visible) {
        gtk_widget_show(label);
        gtk_widget_show(widget);
    } else {
        gtk_widget_hide(label);
        gtk_widget_hide(widget);
    }
}

} // namespace

MainWindow::MainWindow(GtkApplication* app,
                       std::filesystem::path config_path,
                       AppConfig config,
                       ChatHistory history)
    : app_(app),
      config_path_(std::move(config_path)),
      config_(std::move(config)),
      history_(std::move(history)),
      context_builder_(ContextBudget{
          config_.max_context_tokens,
          config_.reserved_output_tokens,
          config_.per_message_overhead_tokens
      }),
      rate_limiter_(config_.max_requests_per_minute) {
    apply_css();
    build_ui();
    populate_settings_fields();
    update_provider_sensitivity();
    rebuild_history_list();
    render_full_history();
    refresh_context_status();
    set_drawer_page(active_drawer_page_);
}

void MainWindow::show() {
    gtk_widget_show_all(window_);
    gtk_revealer_set_reveal_child(
        GTK_REVEALER(left_drawer_revealer_),
        active_drawer_page_ != DrawerPage::None ? TRUE : FALSE);
    // Re-apply visibility after show_all, which forces all widgets visible.
    update_provider_sensitivity();
    scroll_chat_to_bottom();
}

void MainWindow::apply_css() {
    GtkCssProvider* provider = gtk_css_provider_new();
    gtk_css_provider_load_from_data(provider, kAppCss, -1, nullptr);
    GdkScreen* screen = gdk_screen_get_default();
    if (screen != nullptr) {
        gtk_style_context_add_provider_for_screen(
            screen,
            GTK_STYLE_PROVIDER(provider),
            GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    }
    g_object_unref(provider);
}

void MainWindow::build_ui() {
    window_ = gtk_application_window_new(app_);
    gtk_window_set_title(GTK_WINDOW(window_), "flatchat");
    gtk_window_set_default_size(GTK_WINDOW(window_), 1020, 680);

    // Request dark preference hints when the system theme honors it.
    GtkSettings* settings = gtk_settings_get_default();
    if (settings != nullptr) {
        g_object_set(settings, "gtk-application-prefer-dark-theme", TRUE, nullptr);
    }

    GtkWidget* root_hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_container_add(GTK_CONTAINER(window_), root_hbox);

    // Far-left vertical icon rail: 1) History, 2) Settings
    GtkWidget* icon_rail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(icon_rail), 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(icon_rail), "left-icon-rail");
    gtk_box_pack_start(GTK_BOX(root_hbox), icon_rail, FALSE, FALSE, 0);

    history_tab_button_ = make_icon_tab_button(
        "document-open-recent-symbolic", "H", "History");
    g_signal_connect(
        history_tab_button_, "toggled", G_CALLBACK(&MainWindow::on_history_tab_toggled), this);
    gtk_box_pack_start(GTK_BOX(icon_rail), history_tab_button_, FALSE, FALSE, 0);

    settings_tab_button_ = make_icon_tab_button(
        "preferences-system-symbolic", "S", "Settings");
    g_signal_connect(
        settings_tab_button_, "toggled", G_CALLBACK(&MainWindow::on_settings_tab_toggled), this);
    gtk_box_pack_start(GTK_BOX(icon_rail), settings_tab_button_, FALSE, FALSE, 0);

    // Collapsible left drawer (History & Settings), closed by default
    left_drawer_revealer_ = gtk_revealer_new();
    gtk_revealer_set_transition_type(
        GTK_REVEALER(left_drawer_revealer_), GTK_REVEALER_TRANSITION_TYPE_SLIDE_RIGHT);
    gtk_box_pack_start(GTK_BOX(root_hbox), left_drawer_revealer_, FALSE, FALSE, 0);

    GtkWidget* drawer_container = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_size_request(drawer_container, 280, -1);
    gtk_style_context_add_class(gtk_widget_get_style_context(drawer_container), "left-drawer");
    gtk_container_add(GTK_CONTAINER(left_drawer_revealer_), drawer_container);

    left_drawer_stack_ = gtk_stack_new();
    gtk_stack_set_transition_type(
        GTK_STACK(left_drawer_stack_), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_box_pack_start(GTK_BOX(drawer_container), left_drawer_stack_, TRUE, TRUE, 0);

    // Page 1: History list showing only AI-named chat titles
    GtkWidget* history_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(history_box), 12);

    GtkWidget* history_header_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget* history_title = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(history_title), "<b>History</b>");
    gtk_widget_set_halign(history_title, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(history_header_box), history_title, TRUE, TRUE, 0);

    new_chat_button_ = gtk_button_new_with_label("+");
    gtk_widget_set_tooltip_text(new_chat_button_, "New Chat");
    g_signal_connect(
        new_chat_button_, "clicked", G_CALLBACK(&MainWindow::on_new_chat_button_clicked), this);
    gtk_box_pack_end(GTK_BOX(history_header_box), new_chat_button_, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(history_box), history_header_box, FALSE, FALSE, 2);

    GtkWidget* list_scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(list_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_box_pack_start(GTK_BOX(history_box), list_scroll, TRUE, TRUE, 0);

    history_list_box_ = gtk_list_box_new();
    gtk_list_box_set_selection_mode(GTK_LIST_BOX(history_list_box_), GTK_SELECTION_SINGLE);
    g_signal_connect(
        history_list_box_, "row-activated", G_CALLBACK(&MainWindow::on_history_row_activated), this);
    gtk_container_add(GTK_CONTAINER(list_scroll), history_list_box_);

    clear_history_button_ = gtk_button_new_with_label("Clear Local History");
    g_signal_connect(
        clear_history_button_, "clicked", G_CALLBACK(&MainWindow::on_clear_history_button_clicked), this);
    gtk_box_pack_start(GTK_BOX(history_box), clear_history_button_, FALSE, FALSE, 0);

    gtk_stack_add_named(GTK_STACK(left_drawer_stack_), history_box, "history");

    // Page 2: Client & context settings
    GtkWidget* settings_scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(settings_scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);

    GtkWidget* settings_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(settings_box), 12);
    gtk_container_add(GTK_CONTAINER(settings_scroll), settings_box);

    GtkWidget* settings_title = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(settings_title), "<b>Client Settings</b>");
    gtk_widget_set_halign(settings_title, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(settings_box), settings_title, FALSE, FALSE, 2);

    gtk_box_pack_start(GTK_BOX(settings_box), make_field_label("Provider"), FALSE, FALSE, 0);
    provider_combo_ = gtk_combo_box_text_new();
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(provider_combo_), "OpenAI");
    gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(provider_combo_), "Google");
    g_signal_connect(
        provider_combo_, "changed", G_CALLBACK(&MainWindow::on_provider_changed), this);
    gtk_box_pack_start(GTK_BOX(settings_box), provider_combo_, FALSE, FALSE, 0);

    endpoint_label_ = make_field_label("Endpoint URL");
    gtk_box_pack_start(GTK_BOX(settings_box), endpoint_label_, FALSE, FALSE, 0);

    endpoint_entry_ = gtk_entry_new();
    gtk_entry_set_placeholder_text(
        GTK_ENTRY(endpoint_entry_), "https://api.openai.com/v1/chat/completions");
    gtk_box_pack_start(GTK_BOX(settings_box), endpoint_entry_, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(settings_box), make_field_label("Model"), FALSE, FALSE, 0);
    model_entry_ = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(model_entry_), "gpt-4o-mini");
    gtk_box_pack_start(GTK_BOX(settings_box), model_entry_, FALSE, FALSE, 0);

    api_key_label_ = make_field_label("OpenAI API Key");
    gtk_box_pack_start(GTK_BOX(settings_box), api_key_label_, FALSE, FALSE, 0);

    api_key_entry_ = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(api_key_entry_), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(api_key_entry_), "sk-...");
    gtk_box_pack_start(GTK_BOX(settings_box), api_key_entry_, FALSE, FALSE, 0);

    google_api_key_label_ = make_field_label("Google API Key");
    gtk_box_pack_start(GTK_BOX(settings_box), google_api_key_label_, FALSE, FALSE, 0);

    google_api_key_entry_ = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(google_api_key_entry_), FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(google_api_key_entry_), "AIza...");
    gtk_box_pack_start(GTK_BOX(settings_box), google_api_key_entry_, FALSE, FALSE, 0);

    gtk_box_pack_start(
        GTK_BOX(settings_box), make_field_label("Max Context Tokens"), FALSE, FALSE, 0);
    max_context_spin_ = gtk_spin_button_new_with_range(512.0, 262144.0, 256.0);
    g_signal_connect(
        max_context_spin_, "scroll-event", G_CALLBACK(&MainWindow::on_spin_scroll_blocked), this);
    gtk_box_pack_start(GTK_BOX(settings_box), max_context_spin_, FALSE, FALSE, 0);

    gtk_box_pack_start(
        GTK_BOX(settings_box), make_field_label("Reserved Output Tokens"), FALSE, FALSE, 0);
    reserved_output_spin_ = gtk_spin_button_new_with_range(64.0, 32768.0, 64.0);
    g_signal_connect(
        reserved_output_spin_, "scroll-event", G_CALLBACK(&MainWindow::on_spin_scroll_blocked), this);
    gtk_box_pack_start(GTK_BOX(settings_box), reserved_output_spin_, FALSE, FALSE, 0);

    gtk_box_pack_start(
        GTK_BOX(settings_box), make_field_label("Max Requests / Min"), FALSE, FALSE, 0);
    max_rpm_spin_ = gtk_spin_button_new_with_range(1.0, 600.0, 1.0);
    g_signal_connect(
        max_rpm_spin_, "scroll-event", G_CALLBACK(&MainWindow::on_spin_scroll_blocked), this);
    gtk_box_pack_start(GTK_BOX(settings_box), max_rpm_spin_, FALSE, FALSE, 0);

    gtk_box_pack_start(GTK_BOX(settings_box), make_field_label("System Prompt"), FALSE, FALSE, 0);
    GtkWidget* sys_frame = gtk_frame_new(nullptr);
    GtkWidget* sys_scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_widget_set_size_request(sys_scroll, -1, 110);
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(sys_scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    system_prompt_view_ = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(system_prompt_view_), GTK_WRAP_WORD_CHAR);
    gtk_container_add(GTK_CONTAINER(sys_scroll), system_prompt_view_);
    gtk_container_add(GTK_CONTAINER(sys_frame), sys_scroll);
    gtk_box_pack_start(GTK_BOX(settings_box), sys_frame, FALSE, FALSE, 0);

    save_settings_button_ = gtk_button_new_with_label("Save Settings");
    g_signal_connect(
        save_settings_button_, "clicked", G_CALLBACK(&MainWindow::on_save_settings_button_clicked), this);
    gtk_box_pack_start(GTK_BOX(settings_box), save_settings_button_, FALSE, FALSE, 4);

    gtk_stack_add_named(GTK_STACK(left_drawer_stack_), settings_scroll, "settings");

    // Main chat area: message history + status bar + composer
    GtkWidget* main_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_style_context_add_class(gtk_widget_get_style_context(main_box), "chat-area");
    gtk_box_pack_start(GTK_BOX(root_hbox), main_box, TRUE, TRUE, 0);

    chat_scroll_ = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(chat_scroll_), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_box_pack_start(GTK_BOX(main_box), chat_scroll_, TRUE, TRUE, 0);

    messages_box_ = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(messages_box_), 10);
    gtk_container_add(GTK_CONTAINER(chat_scroll_), messages_box_);

    GtkWidget* separator = gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_box_pack_start(GTK_BOX(main_box), separator, FALSE, FALSE, 0);

    status_label_ = gtk_label_new("Ready");
    gtk_widget_set_halign(status_label_, GTK_ALIGN_START);
    gtk_widget_set_margin_start(status_label_, 12);
    gtk_widget_set_margin_end(status_label_, 12);
    gtk_style_context_add_class(gtk_widget_get_style_context(status_label_), "status-bar-label");
    gtk_box_pack_start(GTK_BOX(main_box), status_label_, FALSE, FALSE, 0);

    GtkWidget* composer_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_margin_start(composer_box, 12);
    gtk_widget_set_margin_end(composer_box, 12);
    gtk_widget_set_margin_bottom(composer_box, 12);
    gtk_box_pack_start(GTK_BOX(main_box), composer_box, FALSE, FALSE, 0);

    GtkWidget* input_frame = gtk_frame_new(nullptr);
    GtkWidget* input_scroll = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_widget_set_size_request(input_scroll, -1, 74);
    gtk_scrolled_window_set_policy(
        GTK_SCROLLED_WINDOW(input_scroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);

    input_text_view_ = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(input_text_view_), GTK_WRAP_WORD_CHAR);
    g_signal_connect(
        input_text_view_, "key-press-event", G_CALLBACK(&MainWindow::on_input_key_press), this);

    gtk_container_add(GTK_CONTAINER(input_scroll), input_text_view_);
    gtk_container_add(GTK_CONTAINER(input_frame), input_scroll);
    gtk_box_pack_start(GTK_BOX(composer_box), input_frame, TRUE, TRUE, 0);

    send_button_ = gtk_button_new_with_label("Send");
    gtk_widget_set_size_request(send_button_, 96, -1);
    g_signal_connect(
        send_button_, "clicked", G_CALLBACK(&MainWindow::on_send_button_clicked), this);
    gtk_box_pack_start(GTK_BOX(composer_box), send_button_, FALSE, FALSE, 0);
}

void MainWindow::rebuild_history_list() {
    GList* children = gtk_container_get_children(GTK_CONTAINER(history_list_box_));
    for (GList* iter = children; iter != nullptr; iter = iter->next) {
        gtk_widget_destroy(GTK_WIDGET(iter->data));
    }
    g_list_free(children);

    GtkListBoxRow* selected_row = nullptr;
    for (const auto& conv : history_.conversations()) {
        GtkWidget* row = gtk_list_box_row_new();
        g_object_set_data_full(
            G_OBJECT(row),
            "conversation_id",
            g_strdup(conv.id.c_str()),
            g_free);

        GtkWidget* label = gtk_label_new(conv.title.c_str());
        gtk_widget_set_halign(label, GTK_ALIGN_START);
        gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
        gtk_style_context_add_class(gtk_widget_get_style_context(label), "history-title-item");
        gtk_container_add(GTK_CONTAINER(row), label);
        gtk_container_add(GTK_CONTAINER(history_list_box_), row);

        if (conv.id == history_.active_conversation_id()) {
            selected_row = GTK_LIST_BOX_ROW(row);
        }
    }

    gtk_widget_show_all(history_list_box_);
    if (selected_row != nullptr) {
        gtk_list_box_select_row(GTK_LIST_BOX(history_list_box_), selected_row);
    }
}

void MainWindow::set_drawer_page(DrawerPage page) {
    active_drawer_page_ = page;

    updating_drawer_buttons_ = true;
    gtk_toggle_button_set_active(
        GTK_TOGGLE_BUTTON(history_tab_button_),
        page == DrawerPage::History ? TRUE : FALSE);
    gtk_toggle_button_set_active(
        GTK_TOGGLE_BUTTON(settings_tab_button_),
        page == DrawerPage::Settings ? TRUE : FALSE);
    updating_drawer_buttons_ = false;

    if (page == DrawerPage::History) {
        rebuild_history_list();
        gtk_stack_set_visible_child_name(GTK_STACK(left_drawer_stack_), "history");
        gtk_revealer_set_reveal_child(GTK_REVEALER(left_drawer_revealer_), TRUE);
    } else if (page == DrawerPage::Settings) {
        gtk_stack_set_visible_child_name(GTK_STACK(left_drawer_stack_), "settings");
        gtk_revealer_set_reveal_child(GTK_REVEALER(left_drawer_revealer_), TRUE);
    } else {
        gtk_revealer_set_reveal_child(GTK_REVEALER(left_drawer_revealer_), FALSE);
    }
}

void MainWindow::update_provider_sensitivity() {
    const bool is_google = (config_.provider == ApiProvider::Google);

    // Google builds the URL internally from the model name; the endpoint field is irrelevant.
    set_pair_visible(endpoint_label_, endpoint_entry_, !is_google);

    // Only the API key field for the active provider is shown.
    set_pair_visible(api_key_label_, api_key_entry_, !is_google);
    set_pair_visible(google_api_key_label_, google_api_key_entry_, is_google);

    gtk_entry_set_placeholder_text(
        GTK_ENTRY(model_entry_),
        is_google ? "gemini-2.5-flash" : "gpt-4o-mini");
}

void MainWindow::handle_history_tab_toggled() {
    if (updating_drawer_buttons_) {
        return;
    }

    const gboolean active = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(history_tab_button_));
    set_drawer_page(active ? DrawerPage::History : DrawerPage::None);
}

void MainWindow::handle_settings_tab_toggled() {
    if (updating_drawer_buttons_) {
        return;
    }

    const gboolean active = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(settings_tab_button_));
    set_drawer_page(active ? DrawerPage::Settings : DrawerPage::None);
}

void MainWindow::handle_conversation_selected(const std::string& conversation_id) {
    if (request_in_flight_ || conversation_id.empty()) {
        return;
    }

    if (history_.select_conversation(conversation_id)) {
        render_full_history();
        refresh_context_status();
    }
}

void MainWindow::handle_new_chat_clicked() {
    if (request_in_flight_) {
        return;
    }

    history_.create_conversation("New chat");
    rebuild_history_list();
    render_full_history();
    refresh_context_status();
}

void MainWindow::populate_settings_fields() {
    updating_settings_ = true;

    gtk_combo_box_set_active(
        GTK_COMBO_BOX(provider_combo_),
        config_.provider == ApiProvider::Google ? 1 : 0);

    gtk_entry_set_text(GTK_ENTRY(endpoint_entry_), config_.endpoint_url.c_str());
    gtk_entry_set_text(GTK_ENTRY(model_entry_), config_.model.c_str());
    gtk_entry_set_text(GTK_ENTRY(api_key_entry_), config_.api_key.c_str());
    gtk_entry_set_text(GTK_ENTRY(google_api_key_entry_), config_.google_api_key.c_str());
    gtk_spin_button_set_value(
        GTK_SPIN_BUTTON(max_context_spin_), static_cast<gdouble>(config_.max_context_tokens));
    gtk_spin_button_set_value(
        GTK_SPIN_BUTTON(reserved_output_spin_), static_cast<gdouble>(config_.reserved_output_tokens));
    gtk_spin_button_set_value(
        GTK_SPIN_BUTTON(max_rpm_spin_), static_cast<gdouble>(config_.max_requests_per_minute));
    set_text_view_string(system_prompt_view_, config_.system_prompt);

    updating_settings_ = false;
}

void MainWindow::pull_settings_from_fields() {
    const gint provider_index =
        gtk_combo_box_get_active(GTK_COMBO_BOX(provider_combo_));
    config_.provider =
        (provider_index == 1) ? ApiProvider::Google : ApiProvider::OpenAI;

    config_.endpoint_url = trim_copy(gtk_entry_get_text(GTK_ENTRY(endpoint_entry_)));
    config_.model = trim_copy(gtk_entry_get_text(GTK_ENTRY(model_entry_)));
    config_.api_key = trim_copy(gtk_entry_get_text(GTK_ENTRY(api_key_entry_)));
    config_.google_api_key =
        trim_copy(gtk_entry_get_text(GTK_ENTRY(google_api_key_entry_)));
    config_.max_context_tokens =
        static_cast<std::size_t>(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(max_context_spin_)));
    config_.reserved_output_tokens = static_cast<std::size_t>(
        gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(reserved_output_spin_)));
    config_.max_requests_per_minute =
        static_cast<std::size_t>(gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(max_rpm_spin_)));
    config_.system_prompt = trim_copy(get_text_view_string(system_prompt_view_));

    context_builder_.set_budget(ContextBudget{
        config_.max_context_tokens,
        config_.reserved_output_tokens,
        config_.per_message_overhead_tokens
    });
    rate_limiter_.set_max_requests_per_minute(config_.max_requests_per_minute);
}

void MainWindow::render_full_history() {
    GList* children = gtk_container_get_children(GTK_CONTAINER(messages_box_));
    for (GList* iter = children; iter != nullptr; iter = iter->next) {
        gtk_widget_destroy(GTK_WIDGET(iter->data));
    }
    g_list_free(children);

    for (const auto& msg : history_.messages()) {
        append_message_widget(msg);
    }

    gtk_widget_show_all(messages_box_);
    scroll_chat_to_bottom();
}

void MainWindow::append_message_widget(const ChatMessage& message) {
    GtkWidget* card = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    const bool is_user = (message.role == "user");
    gtk_style_context_add_class(
        gtk_widget_get_style_context(card),
        is_user ? "msg-card-user" : "msg-card-assistant");

    const std::string header_text =
        (is_user ? "You" : "Assistant") +
        std::string("  (~") + std::to_string(message.estimated_tokens) + " tok)";
    GtkWidget* role_label = gtk_label_new(header_text.c_str());
    gtk_widget_set_halign(role_label, GTK_ALIGN_START);
    gtk_style_context_add_class(gtk_widget_get_style_context(role_label), "msg-role-label");
    gtk_box_pack_start(GTK_BOX(card), role_label, FALSE, FALSE, 0);

    GtkWidget* body_widget = is_user
        ? gtk_label_new(message.content.c_str())
        : create_markdown_widget(message.content);

    if (is_user) {
        gtk_label_set_line_wrap(GTK_LABEL(body_widget), TRUE);
        gtk_label_set_line_wrap_mode(GTK_LABEL(body_widget), PANGO_WRAP_WORD_CHAR);
        gtk_label_set_selectable(GTK_LABEL(body_widget), TRUE);
        gtk_label_set_xalign(GTK_LABEL(body_widget), 0.0f);
    }

    gtk_box_pack_start(GTK_BOX(card), body_widget, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(messages_box_), card, FALSE, FALSE, 0);
}

void MainWindow::scroll_chat_to_bottom() {
    g_idle_add(&MainWindow::on_scroll_to_bottom_idle, chat_scroll_);
}

void MainWindow::refresh_context_status() {
    const ContextSelection selection =
        context_builder_.build(history_.messages(), config_.system_prompt);

    const std::string status =
        "Context window: " + std::to_string(selection.used_tokens) +
        "/" + std::to_string(selection.available_tokens) +
        " tokens (" + std::to_string(selection.dropped_messages) + " older msgs outside window)";

    gtk_label_set_text(GTK_LABEL(status_label_), status.c_str());
}

void MainWindow::set_busy(bool busy) {
    request_in_flight_ = busy;
    gtk_widget_set_sensitive(send_button_, !busy);
    gtk_widget_set_sensitive(new_chat_button_, !busy);
    gtk_widget_set_sensitive(clear_history_button_, !busy);
}

void MainWindow::handle_save_settings_clicked() {
    pull_settings_from_fields();
    update_provider_sensitivity();
    refresh_context_status();

    if (config_.save_to_file(config_path_)) {
        gtk_label_set_text(GTK_LABEL(status_label_), "Settings saved locally.");
    } else {
        gtk_label_set_text(GTK_LABEL(status_label_), "Error: could not write config file.");
    }
}

void MainWindow::handle_clear_history_clicked() {
    if (request_in_flight_) {
        return;
    }

    if (!history_.clear_all()) {
        gtk_label_set_text(GTK_LABEL(status_label_), "Error: failed to clear local history.");
        return;
    }

    rebuild_history_list();
    render_full_history();
    refresh_context_status();
}

void MainWindow::handle_send_clicked() {
    if (request_in_flight_) {
        return;
    }

    pull_settings_from_fields();

    const std::string prompt = trim_copy(get_text_view_string(input_text_view_));
    if (prompt.empty()) {
        return;
    }

    if (!rate_limiter_.try_acquire()) {
        const auto wait_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            rate_limiter_.time_until_available());
        const double wait_sec = static_cast<double>(wait_ms.count()) / 1000.0;
        const std::string msg =
            "Rate limit reached (" + std::to_string(config_.max_requests_per_minute) +
            " RPM). Wait ~" + std::to_string(static_cast<int>(wait_sec) + 1) + "s.";
        gtk_label_set_text(GTK_LABEL(status_label_), msg.c_str());
        return;
    }

    const bool is_first_exchange = history_.messages().empty();
    const std::string conv_id = history_.active_conversation_id();

    ChatMessage user_msg;
    user_msg.role = "user";
    user_msg.content = prompt;
    user_msg.estimated_tokens = ContextWindowBuilder::estimate_tokens(prompt);

    if (!history_.append(user_msg)) {
        gtk_label_set_text(GTK_LABEL(status_label_), "Error: could not append message to disk.");
        return;
    }

    set_text_view_string(input_text_view_, "");
    append_message_widget(history_.messages().back());
    gtk_widget_show_all(messages_box_);
    scroll_chat_to_bottom();

    const ContextSelection selection =
        context_builder_.build(history_.messages(), config_.system_prompt);

    const std::string sending_status =
        "Sending context (" + std::to_string(selection.used_tokens) +
        "/" + std::to_string(selection.available_tokens) + " tok)...";
    gtk_label_set_text(GTK_LABEL(status_label_), sending_status.c_str());

    set_busy(true);

    AppConfig config_snapshot = config_;
    std::vector<ChatMessage> context_snapshot = selection.messages;

    std::jthread([this,
                  config_snapshot = std::move(config_snapshot),
                  context_snapshot = std::move(context_snapshot),
                  conv_id,
                  prompt,
                  is_first_exchange]() {
        LlmResponse response =
            llm_client_.send_chat_completion(config_snapshot, context_snapshot);

        auto* pending = new PendingReply{
            this,
            conv_id,
            prompt,
            response.ok ? response.assistant_text : std::string{},
            is_first_exchange && response.ok,
            std::move(response)
        };

        g_idle_add_full(
            G_PRIORITY_DEFAULT_IDLE,
            &MainWindow::on_worker_reply_idle,
            pending,
            nullptr);
    }).detach();
}

void MainWindow::on_send_button_clicked(GtkButton*, gpointer user_data) {
    static_cast<MainWindow*>(user_data)->handle_send_clicked();
}

void MainWindow::on_new_chat_button_clicked(GtkButton*, gpointer user_data) {
    static_cast<MainWindow*>(user_data)->handle_new_chat_clicked();
}

void MainWindow::on_save_settings_button_clicked(GtkButton*, gpointer user_data) {
    static_cast<MainWindow*>(user_data)->handle_save_settings_clicked();
}

void MainWindow::on_clear_history_button_clicked(GtkButton*, gpointer user_data) {
    static_cast<MainWindow*>(user_data)->handle_clear_history_clicked();
}

void MainWindow::on_history_tab_toggled(GtkToggleButton*, gpointer user_data) {
    static_cast<MainWindow*>(user_data)->handle_history_tab_toggled();
}

void MainWindow::on_settings_tab_toggled(GtkToggleButton*, gpointer user_data) {
    static_cast<MainWindow*>(user_data)->handle_settings_tab_toggled();
}

void MainWindow::on_history_row_activated(GtkListBox*, GtkListBoxRow* row, gpointer user_data) {
    if (row == nullptr) {
        return;
    }
    const char* raw_id =
        static_cast<const char*>(g_object_get_data(G_OBJECT(row), "conversation_id"));
    if (raw_id != nullptr) {
        static_cast<MainWindow*>(user_data)->handle_conversation_selected(raw_id);
    }
}

void MainWindow::on_provider_changed(GtkComboBox*, gpointer user_data) {
    auto* self = static_cast<MainWindow*>(user_data);

    // Ignore the signal fired while populating fields at startup.
    if (self->updating_settings_) {
        return;
    }

    const gint provider_index =
        gtk_combo_box_get_active(GTK_COMBO_BOX(self->provider_combo_));
    self->config_.provider =
        (provider_index == 1) ? ApiProvider::Google : ApiProvider::OpenAI;

    // Only visibility changes here; do NOT read or reset other fields.
    self->update_provider_sensitivity();
}

gboolean MainWindow::on_spin_scroll_blocked(GtkWidget*, GdkEventScroll*, gpointer) {
    // Consume the scroll event so the spin value never changes by hovering + wheel.
    return TRUE;
}

gboolean MainWindow::on_input_key_press(GtkWidget*, GdkEventKey* event, gpointer user_data) {
    if ((event->keyval == GDK_KEY_Return || event->keyval == GDK_KEY_KP_Enter) &&
        (event->state & GDK_SHIFT_MASK) == 0) {
        static_cast<MainWindow*>(user_data)->handle_send_clicked();
        return TRUE;
    }
    return FALSE;
}

gboolean MainWindow::on_worker_reply_idle(gpointer user_data) {
    auto* pending = static_cast<PendingReply*>(user_data);
    MainWindow* self = pending->window;

    self->set_busy(false);

    if (!pending->response.ok) {
        const std::string err_status = "Request error: " + pending->response.error_message;
        gtk_label_set_text(GTK_LABEL(self->status_label_), err_status.c_str());
        delete pending;
        return G_SOURCE_REMOVE;
    }

    ChatMessage assistant_msg;
    assistant_msg.role = "assistant";
    assistant_msg.content = pending->response.assistant_text;
    assistant_msg.estimated_tokens =
        (pending->response.completion_tokens > 0)
            ? pending->response.completion_tokens
            : ContextWindowBuilder::estimate_tokens(assistant_msg.content);

    if (pending->conversation_id == self->history_.active_conversation_id() &&
        self->history_.append(assistant_msg)) {
        self->append_message_widget(self->history_.messages().back());
        gtk_widget_show_all(self->messages_box_);
        self->scroll_chat_to_bottom();
    }

    self->refresh_context_status();

    if (pending->should_generate_title && !pending->conversation_id.empty()) {
        AppConfig title_config = self->config_;
        title_config.reserved_output_tokens = 24;

        std::vector<ChatMessage> title_prompt_msgs;
        title_prompt_msgs.push_back(ChatMessage{
            "system",
            "Generate a concise chat title (2 to 5 words) summarizing the user's first message. "
            "Reply with the title only, no quotes or punctuation at the end.",
            0,
            24
        });
        title_prompt_msgs.push_back(ChatMessage{
            "user",
            "First message: " + pending->first_user_prompt +
            "\nReply summary: " + pending->first_assistant_reply.substr(0, 240),
            0,
            80
        });

        const std::string target_conv_id = pending->conversation_id;
        std::jthread([self,
                      title_config = std::move(title_config),
                      title_prompt_msgs = std::move(title_prompt_msgs),
                      target_conv_id]() {
            LlmResponse title_resp =
                self->llm_client_.send_chat_completion(title_config, title_prompt_msgs);

            auto* title_pending = new PendingTitle{
                self,
                target_conv_id,
                std::move(title_resp)
            };

            g_idle_add_full(
                G_PRIORITY_DEFAULT_IDLE,
                &MainWindow::on_worker_title_idle,
                title_pending,
                nullptr);
        }).detach();
    }

    delete pending;
    return G_SOURCE_REMOVE;
}

gboolean MainWindow::on_worker_title_idle(gpointer user_data) {
    auto* title_pending = static_cast<PendingTitle*>(user_data);
    MainWindow* self = title_pending->window;

    if (title_pending->title_response.ok && !title_pending->title_response.assistant_text.empty()) {
        self->history_.set_conversation_title(
            title_pending->conversation_id,
            title_pending->title_response.assistant_text,
            true);
        self->rebuild_history_list();
    }

    delete title_pending;
    return G_SOURCE_REMOVE;
}

gboolean MainWindow::on_scroll_to_bottom_idle(gpointer user_data) {
    GtkWidget* scroll = static_cast<GtkWidget*>(user_data);
    GtkAdjustment* vadj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
    if (vadj != nullptr) {
        const gdouble upper = gtk_adjustment_get_upper(vadj);
        const gdouble page_size = gtk_adjustment_get_page_size(vadj);
        gtk_adjustment_set_value(vadj, std::max(0.0, upper - page_size));
    }
    return G_SOURCE_REMOVE;
}

} // namespace flatchat
