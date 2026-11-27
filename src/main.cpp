#include "app_config.hpp"
#include "chat_history.hpp"
#include "main_window.hpp"

#include <curl/curl.h>
#include <gtk/gtk.h>
#include <memory>

namespace {

struct AppRuntime {
    std::unique_ptr<flatchat::MainWindow> window;
};

void on_activate(GtkApplication* app, gpointer user_data) {
    auto* runtime = static_cast<AppRuntime*>(user_data);
    if (!runtime->window) {
        const auto config_path = flatchat::AppConfig::default_config_path();

        flatchat::AppConfig config;
        config.load_from_file(config_path);

        flatchat::ChatHistory history(config.history_path);
        history.load();

        runtime->window = std::make_unique<flatchat::MainWindow>(
            app,
            config_path,
            std::move(config),
            std::move(history));
    }
    runtime->window->show();
}

} // namespace

int main(int argc, char** argv) {
    curl_global_init(CURL_GLOBAL_DEFAULT);

    AppRuntime runtime;
    GtkApplication* app =
        gtk_application_new("org.flatchat.client", G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(&on_activate), &runtime);

    const int status = g_application_run(G_APPLICATION(app), argc, argv);

    runtime.window.reset();
    g_object_unref(app);
    curl_global_cleanup();

    return status;
}
