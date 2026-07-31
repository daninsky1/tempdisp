#include "aqua/sensors.hpp"
#include "aqua/settings.hpp"

#include <gtk/gtk.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view application_id = "io.github.daninsky1.tempdisp";

struct AppState {
    GtkWidget* window{};
    GtkWidget* current_temperature{};
    GtkWidget* effective_temperature{};
    GtkWidget* offset_label{};
    GtkWidget* offset_spin{};
    GtkWidget* unit_dropdown{};
    GtkWidget* save_status{};
    aqua::TemperatureSettings settings{};
    bool updating_widgets{};
    guint refresh_source{};
};

std::string format_temperature(double celsius, aqua::TemperatureUnit unit) {
    std::ostringstream output;
    if (unit == aqua::TemperatureUnit::celsius) {
        output << std::fixed << std::setprecision(0) << celsius << " °C";
    } else {
        output << std::fixed << std::setprecision(1)
               << aqua::celsiusToFahrenheit(celsius) << " °F";
    }
    return output.str();
}

void set_status(AppState& state, const std::string& message, bool error = false) {
    gtk_label_set_text(GTK_LABEL(state.save_status), message.c_str());
    if (error) {
        gtk_widget_add_css_class(state.save_status, "error");
    } else {
        gtk_widget_remove_css_class(state.save_status, "error");
    }
}

void save_settings(AppState& state) {
    try {
        aqua::saveTemperatureSettings(state.settings);
        set_status(state, "Configurações salvas automaticamente");
    } catch (const std::exception& error) {
        set_status(state, "Não foi possível salvar: " + std::string(error.what()), true);
    }
}

void configure_offset_widget(AppState& state) {
    state.updating_widgets = true;
    const bool celsius = state.settings.display_unit == aqua::TemperatureUnit::celsius;
    const double lower = celsius
                             ? aqua::minimum_temperature_offset_celsius
                             : aqua::celsiusDeltaToFahrenheit(
                                   aqua::minimum_temperature_offset_celsius);
    const double upper = celsius
                             ? aqua::maximum_temperature_offset_celsius
                             : aqua::celsiusDeltaToFahrenheit(
                                   aqua::maximum_temperature_offset_celsius);
    const double step = celsius ? 1.0 : aqua::celsiusDeltaToFahrenheit(1.0);
    const double value = celsius
                             ? state.settings.offset_celsius
                             : aqua::celsiusDeltaToFahrenheit(state.settings.offset_celsius);
    gtk_spin_button_set_range(GTK_SPIN_BUTTON(state.offset_spin), lower, upper);
    gtk_spin_button_set_increments(GTK_SPIN_BUTTON(state.offset_spin), step, step * 5.0);
    gtk_spin_button_set_digits(GTK_SPIN_BUTTON(state.offset_spin), celsius ? 0U : 1U);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(state.offset_spin), value);
    gtk_label_set_text(GTK_LABEL(state.offset_label),
                       celsius ? "Correção (°C)" : "Correção (°F)");
    state.updating_widgets = false;
}

gboolean refresh_temperature(gpointer data) {
    auto& state = *static_cast<AppState*>(data);
    const auto temperature = aqua::collectCpuTemperature();
    if (!temperature) {
        gtk_label_set_text(GTK_LABEL(state.current_temperature), "Indisponível");
        gtk_label_set_text(GTK_LABEL(state.effective_temperature), "Indisponível");
        return G_SOURCE_CONTINUE;
    }

    const auto corrected_temperature =
        aqua::applyTemperatureOffset(*temperature, state.settings.offset_celsius);
    const auto current_text = format_temperature(*temperature, state.settings.display_unit);
    const auto effective_text =
        format_temperature(corrected_temperature, state.settings.display_unit);
    gtk_label_set_text(GTK_LABEL(state.current_temperature), current_text.c_str());
    gtk_label_set_text(GTK_LABEL(state.effective_temperature), effective_text.c_str());
    return G_SOURCE_CONTINUE;
}

void on_offset_changed(GtkSpinButton* spin, gpointer data) {
    auto& state = *static_cast<AppState*>(data);
    if (state.updating_widgets) return;
    const double displayed = gtk_spin_button_get_value(spin);
    const double celsius = state.settings.display_unit == aqua::TemperatureUnit::celsius
                               ? displayed
                               : displayed * 5.0 / 9.0;
    state.settings.offset_celsius = std::clamp(
        static_cast<int>(std::lround(celsius)),
        aqua::minimum_temperature_offset_celsius,
        aqua::maximum_temperature_offset_celsius);
    configure_offset_widget(state);
    save_settings(state);
    refresh_temperature(&state);
}

void on_unit_changed(GObject* dropdown, GParamSpec*, gpointer data) {
    auto& state = *static_cast<AppState*>(data);
    if (state.updating_widgets) return;
    state.settings.display_unit =
        gtk_drop_down_get_selected(GTK_DROP_DOWN(dropdown)) == 0U
            ? aqua::TemperatureUnit::celsius
            : aqua::TemperatureUnit::fahrenheit;
    configure_offset_widget(state);
    save_settings(state);
    refresh_temperature(&state);
}

GtkWidget* make_value_row(const char* title, GtkWidget** value_target) {
    GtkWidget* row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
    GtkWidget* label = gtk_label_new(title);
    GtkWidget* value = gtk_label_new("—");
    gtk_widget_set_hexpand(label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(label), 0.0F);
    gtk_label_set_xalign(GTK_LABEL(value), 1.0F);
    gtk_widget_add_css_class(value, "heading");
    gtk_box_append(GTK_BOX(row), label);
    gtk_box_append(GTK_BOX(row), value);
    *value_target = value;
    return row;
}

void destroy_state(gpointer data) {
    auto* state = static_cast<AppState*>(data);
    if (state->refresh_source != 0U) g_source_remove(state->refresh_source);
    delete state;
}

void activate(GtkApplication* application, gpointer) {
    auto* existing = static_cast<AppState*>(
        g_object_get_data(G_OBJECT(application), "tempdisp-state"));
    if (existing != nullptr) {
        gtk_window_present(GTK_WINDOW(existing->window));
        return;
    }

    auto* state = new AppState;
    try {
        state->settings = aqua::loadTemperatureSettings();
    } catch (const std::exception& error) {
        std::cerr << "tempdisp: configuração inválida; usando padrões: " << error.what() << '\n';
    }

    state->window = gtk_application_window_new(application);
    gtk_window_set_title(GTK_WINDOW(state->window), "TempDisp");
    gtk_window_set_default_size(GTK_WINDOW(state->window), 460, 380);

    GtkWidget* content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 18);
    gtk_widget_set_margin_top(content, 24);
    gtk_widget_set_margin_bottom(content, 24);
    gtk_widget_set_margin_start(content, 24);
    gtk_widget_set_margin_end(content, 24);

    GtkWidget* title = gtk_label_new("Temperatura do display");
    gtk_label_set_xalign(GTK_LABEL(title), 0.0F);
    gtk_widget_add_css_class(title, "title-1");
    gtk_box_append(GTK_BOX(content), title);
    gtk_box_append(GTK_BOX(content),
                   make_value_row("Temperatura atual", &state->current_temperature));
    gtk_box_append(GTK_BOX(content),
                   make_value_row("Temperatura enviada", &state->effective_temperature));

    GtkWidget* offset_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
    state->offset_label = gtk_label_new("Correção (°C)");
    gtk_widget_set_hexpand(state->offset_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(state->offset_label), 0.0F);
    state->offset_spin = gtk_spin_button_new_with_range(-20.0, 20.0, 1.0);
    gtk_box_append(GTK_BOX(offset_row), state->offset_label);
    gtk_box_append(GTK_BOX(offset_row), state->offset_spin);
    gtk_box_append(GTK_BOX(content), offset_row);

    GtkWidget* unit_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 18);
    GtkWidget* unit_label = gtk_label_new("Unidade do display");
    gtk_widget_set_hexpand(unit_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(unit_label), 0.0F);
    const char* units[] = {"Celsius (°C)", "Fahrenheit (°F)", nullptr};
    state->unit_dropdown = gtk_drop_down_new_from_strings(units);
    gtk_drop_down_set_selected(
        GTK_DROP_DOWN(state->unit_dropdown),
        state->settings.display_unit == aqua::TemperatureUnit::celsius ? 0U : 1U);
    gtk_box_append(GTK_BOX(unit_row), unit_label);
    gtk_box_append(GTK_BOX(unit_row), state->unit_dropdown);
    gtk_box_append(GTK_BOX(content), unit_row);

    GtkWidget* note = gtk_label_new(
        "O firmware deste Aqua 120X não alterou o sufixo com o seletor oficial. Em F, "
        "TempDisp envia o número convertido, mas o display pode continuar mostrando C e "
        "acionar a indicação vermelha por interpretar o número como uma temperatura alta.");
    gtk_label_set_wrap(GTK_LABEL(note), TRUE);
    gtk_label_set_xalign(GTK_LABEL(note), 0.0F);
    gtk_widget_add_css_class(note, "dim-label");
    gtk_box_append(GTK_BOX(content), note);

    state->save_status = gtk_label_new("Configurações carregadas");
    gtk_label_set_xalign(GTK_LABEL(state->save_status), 0.0F);
    gtk_widget_add_css_class(state->save_status, "dim-label");
    gtk_box_append(GTK_BOX(content), state->save_status);

    gtk_window_set_child(GTK_WINDOW(state->window), content);
    configure_offset_widget(*state);
    g_signal_connect(state->offset_spin, "value-changed", G_CALLBACK(on_offset_changed), state);
    g_signal_connect(state->unit_dropdown, "notify::selected", G_CALLBACK(on_unit_changed), state);
    refresh_temperature(state);
    state->refresh_source = g_timeout_add_seconds(1U, refresh_temperature, state);

    g_object_set_data_full(
        G_OBJECT(application), "tempdisp-state", state, destroy_state);
    gtk_window_present(GTK_WINDOW(state->window));
}

void print_usage() {
    std::cout << "Usage: tempdisp [--help] [--version]\n"
                 "Abre a janela de configuração de temperatura do TempDisp.\n";
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--help") {
        print_usage();
        return 0;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--version") {
        std::cout << "tempdisp 0.1.0 (GTK " << gtk_get_major_version() << '.'
                  << gtk_get_minor_version() << '.' << gtk_get_micro_version() << ")\n";
        return 0;
    }

    GtkApplication* application = gtk_application_new(application_id.data(), G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(application, "activate", G_CALLBACK(activate), nullptr);
    const int status = g_application_run(G_APPLICATION(application), argc, argv);
    g_object_unref(application);
    return status;
}
