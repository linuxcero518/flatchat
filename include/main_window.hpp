#pragma once

#include "app_config.hpp"
#include "chat_history.hpp"
#include "context_window.hpp"
#include "llm_client.hpp"
#include "rate_limiter.hpp"

#include <filesystem>
#include <gtk/gtk.h>
#include <string>

namespace flatchat {

// Main GTK 3 application window coordinating local history, context budgeting, and LLM requests.
class MainWindow {
public:
    MainWindow(GtkApplication* app,
               std::filesystem::path config_path,
               AppConfig config,
               ChatHistory history);

    void show();

private:
    enum class DrawerPage {
        None,
        History,
        Settings
    };

    struct PendingReply {
        MainWindow* window = nullptr;
        std::string conversation_id;
        std::string first_user_prompt;
        std::string first_assistant_reply;
        bool should_generate_title = false;
        LlmResponse response;
    };

    struct PendingTitle {
        MainWindow* window = nullptr;
        std::string conversation_id;
        LlmResponse title_response;
    };

    void build_ui();
    void apply_css();
    void populate_settings_fields();
    void pull_settings_from_fields();
    void update_provider_sensitivity();
    void render_full_history();
    void rebuild_history_list();
    void append_message_widget(const ChatMessage& message);
    void scroll_chat_to_bottom();
    void refresh_context_status();
    void set_drawer_page(DrawerPage page);
    void set_busy(bool busy);

    void handle_send_clicked();
    void handle_new_chat_clicked();
    void handle_save_settings_clicked();
    void handle_clear_history_clicked();
    void handle_history_tab_toggled();
    void handle_settings_tab_toggled();
    void handle_conversation_selected(const std::string& conversation_id);

    static void on_send_button_clicked(GtkButton* button, gpointer user_data);
    static void on_new_chat_button_clicked(GtkButton* button, gpointer user_data);
    static void on_save_settings_button_clicked(GtkButton* button, gpointer user_data);
    static void on_clear_history_button_clicked(GtkButton* button, gpointer user_data);
    static void on_history_tab_toggled(GtkToggleButton* button, gpointer user_data);
    static void on_settings_tab_toggled(GtkToggleButton* button, gpointer user_data);
    static void on_history_row_activated(GtkListBox* box, GtkListBoxRow* row, gpointer user_data);
    static gboolean on_input_key_press(GtkWidget* widget, GdkEventKey* event, gpointer user_data);
    static gboolean on_worker_reply_idle(gpointer user_data);
    static gboolean on_worker_title_idle(gpointer user_data);
    static gboolean on_scroll_to_bottom_idle(gpointer user_data);
    static void on_provider_changed(GtkComboBox* combo, gpointer user_data);
    static gboolean on_spin_scroll_blocked(GtkWidget* widget, GdkEventScroll* event, gpointer user_data);

    GtkApplication* app_ = nullptr;
    std::filesystem::path config_path_;
    AppConfig config_;
    ChatHistory history_;
    ContextWindowBuilder context_builder_;
    RateLimiter rate_limiter_;
    LlmClient llm_client_;
    bool request_in_flight_ = false;
    bool updating_drawer_buttons_ = false;
    bool updating_settings_ = false;
    DrawerPage active_drawer_page_ = DrawerPage::None;

    // Top-level widgets
    GtkWidget* window_ = nullptr;
    GtkWidget* messages_box_ = nullptr;
    GtkWidget* chat_scroll_ = nullptr;
    GtkWidget* input_text_view_ = nullptr;
    GtkWidget* send_button_ = nullptr;
    GtkWidget* status_label_ = nullptr;

    // Left icon rail buttons and collapsible drawer
    GtkWidget* history_tab_button_ = nullptr;
    GtkWidget* settings_tab_button_ = nullptr;
    GtkWidget* left_drawer_revealer_ = nullptr;
    GtkWidget* left_drawer_stack_ = nullptr;

    // History drawer widgets (only conversation titles shown)
    GtkWidget* new_chat_button_ = nullptr;
    GtkWidget* history_list_box_ = nullptr;
    GtkWidget* clear_history_button_ = nullptr;

    // Settings drawer widgets
    GtkWidget* provider_combo_ = nullptr;

    GtkWidget* endpoint_label_ = nullptr;
    GtkWidget* endpoint_entry_ = nullptr;

    GtkWidget* model_entry_ = nullptr;

    GtkWidget* api_key_label_ = nullptr;
    GtkWidget* api_key_entry_ = nullptr;

    GtkWidget* google_api_key_label_ = nullptr;
    GtkWidget* google_api_key_entry_ = nullptr;

    GtkWidget* max_context_spin_ = nullptr;
    GtkWidget* reserved_output_spin_ = nullptr;
    GtkWidget* max_rpm_spin_ = nullptr;
    GtkWidget* system_prompt_view_ = nullptr;
    GtkWidget* save_settings_button_ = nullptr;
};

} // namespace flatchat
