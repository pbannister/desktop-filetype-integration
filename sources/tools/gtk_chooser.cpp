#include "tools/gtk_chooser.h"

#include "about/about_links.h"
#include "catalog/application_catalog.h"
#include "catalog/capability_actions.h"
#include "catalog/capability_evidence.h"
#include "desktop/desktop_application.h"
#include "discovery/local_capabilities.h"
#include "identify/file_identifier.h"
#include "launch/file_launcher.h"
#include "mime/mime_index.h"
#include "util/paths.h"
#include "util/process.h"
#include "util/text.h"
#include "version/version.h"

#include <cstdlib>
#include <cstring>
#include <future>
#include <iostream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

#ifdef HAVE_GTK4
#include <gtk/gtk.h>
#ifdef GDK_WINDOWING_WAYLAND
#include <gdk/wayland/gdkwayland.h>
#endif
#endif

namespace filetype::tools {

#ifdef HAVE_GTK4

namespace {

const char *PROJECT_REPOSITORY_URL = "https://github.com/pbannister/gnome-filetype-integration-cpp";
const char *PROJECT_PAGES_URL =
    "https://labs.bannister.us/projects/gnome-filetype-integration-cpp/";

struct chooser_state_o {
    mime::type_index_c o_index;
    std::unique_ptr<desktop::application_index_c> p_installed;
    identify::identification_o o_identification;
    catalog::recommendation_o o_recommendation;
    bool b_self_test = false;
    GtkWidget *p_window = nullptr;
    GtkWidget *p_notebook = nullptr;
    GtkWidget *p_about_holder = nullptr;
    GtkWidget *p_installed_page = nullptr;
    GtkWidget *p_relevant_page = nullptr;
    GtkWidget *p_actions_page = nullptr;
    GtkWidget *p_notice_box = nullptr;
    GtkWidget *p_installed_list = nullptr;
    GtkWidget *p_focus_row = nullptr;
    GtkWidget *p_task_search = nullptr;
    GtkWidget *p_task_clear = nullptr;
    GtkWidget *p_task_no_match = nullptr;
    GtkWidget *p_task_count = nullptr;
    GtkWidget *p_header_title = nullptr;
    std::string s_task_filter;
    std::set<std::string> o_expanded_tasks;
    bool b_install_from_actions = false;
    std::string s_focus_action;
    std::string s_focus_app;
};

GtkWidget *find_action_row(GtkWidget *p_widget, const std::string &s_app_id) {
    if (nullptr == p_widget) {
        return nullptr;
    }
    if (GTK_IS_LIST_BOX_ROW(p_widget)) {
        const char *s_id =
            static_cast<const char *>(g_object_get_data(G_OBJECT(p_widget), "filetype-app-id"));
        if (nullptr != s_id && s_app_id == s_id) {
            return p_widget;
        }
    }
    for (GtkWidget *p_child = gtk_widget_get_first_child(p_widget); p_child;
         p_child = gtk_widget_get_next_sibling(p_child)) {
        if (GtkWidget *p_found = find_action_row(p_child, s_app_id)) {
            return p_found;
        }
    }
    return nullptr;
}

GtkWidget *find_action_expander(GtkWidget *p_page, const std::string &s_action_id) {
    for (GtkWidget *p_child = gtk_widget_get_first_child(p_page); p_child;
         p_child = gtk_widget_get_next_sibling(p_child)) {
        if (!GTK_IS_EXPANDER(p_child)) {
            continue;
        }
        const char *s_id = static_cast<const char *>(
            g_object_get_data(G_OBJECT(p_child), "filetype-action-id"));
        if (nullptr != s_id && s_action_id == s_id) {
            return p_child;
        }
    }
    return nullptr;
}

void focus_actions_target(const std::shared_ptr<chooser_state_o> &p_state) {
    if (nullptr == p_state || nullptr == p_state->p_actions_page ||
        nullptr == p_state->p_notebook) {
        return;
    }
    if (nullptr != p_state->p_notebook) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(p_state->p_notebook), 4);
    }
    GtkWidget *p_target = nullptr;
    if (!p_state->s_focus_app.empty()) {
        for (GtkWidget *p_child = gtk_widget_get_first_child(p_state->p_actions_page); p_child;
             p_child = gtk_widget_get_next_sibling(p_child)) {
            if (GTK_IS_EXPANDER(p_child)) {
                p_target = find_action_row(gtk_expander_get_child(GTK_EXPANDER(p_child)),
                                           p_state->s_focus_app);
                if (nullptr != p_target) {
                    break;
                }
            }
        }
    }
    if (nullptr == p_target && !p_state->s_focus_action.empty()) {
        p_target = find_action_expander(p_state->p_actions_page, p_state->s_focus_action);
        if (nullptr != p_target) {
            gtk_expander_set_expanded(GTK_EXPANDER(p_target), TRUE);
        }
    }
    if (nullptr != p_target) {
        gtk_widget_grab_focus(p_target);
    }
}

void refresh_chooser_views(const std::shared_ptr<chooser_state_o> &p_state,
                           const catalog::ranked_application_o &o_target, bool b_focus);
void focus_installed_application(const std::shared_ptr<chooser_state_o> &p_state);

void set_accessible_name(GtkWidget *p_widget, const std::string &s_name) {
    if (nullptr == p_widget) {
        return;
    }
    gtk_accessible_update_property(GTK_ACCESSIBLE(p_widget),
                                   GTK_ACCESSIBLE_PROPERTY_LABEL, s_name.c_str(), -1);
}

void add_css_class(GtkWidget *p_widget, const char *s_class) {
    gtk_widget_add_css_class(p_widget, s_class);
}

void set_margins(GtkWidget *p_widget, int i_margin) {
    gtk_widget_set_margin_top(p_widget, i_margin);
    gtk_widget_set_margin_bottom(p_widget, i_margin);
    gtk_widget_set_margin_start(p_widget, i_margin);
    gtk_widget_set_margin_end(p_widget, i_margin);
}

GtkWidget *make_label(const std::string &s_text, bool b_wrap = false) {
    GtkWidget *p_label = gtk_label_new(s_text.c_str());
    gtk_label_set_xalign(GTK_LABEL(p_label), 0.0f);
    if (b_wrap) {
        gtk_label_set_wrap(GTK_LABEL(p_label), TRUE);
    }
    return p_label;
}

GtkWidget *make_badge(const std::string &s_text, const char *s_class = "") {
    GtkWidget *p_label = gtk_label_new(s_text.c_str());
    gtk_widget_set_valign(p_label, GTK_ALIGN_CENTER);
    add_css_class(p_label, "filetype-badge");
    if (nullptr != s_class && '\0' != s_class[0]) {
        add_css_class(p_label, s_class);
    }
    return p_label;
}

void clear_box(GtkWidget *p_container) {
    GtkWidget *p_current = gtk_widget_get_first_child(p_container);
    while (nullptr != p_current) {
        GtkWidget *p_next = gtk_widget_get_next_sibling(p_current);
        gtk_box_remove(GTK_BOX(p_container), p_current);
        p_current = p_next;
    }
}

void replace_child(GtkWidget *p_container, GtkWidget *p_child) {
    clear_box(p_container);
    gtk_box_append(GTK_BOX(p_container), p_child);
}

void copy_to_clipboard(GtkWidget *p_widget, const std::string &s_text) {
    GdkDisplay *p_display = gtk_widget_get_display(p_widget);
    if (nullptr != p_display) {
        gdk_clipboard_set_text(gdk_display_get_clipboard(p_display), s_text.c_str());
    }
}

struct message_callback_o {
    GtkWidget *p_window;
    std::string s_text;
};

void on_copy_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_callback = static_cast<message_callback_o *>(p_data);
    copy_to_clipboard(p_callback->p_window, p_callback->s_text);
}

void free_message_callback(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<message_callback_o *>(p_data);
}

void connect_copy(GtkWidget *p_button, GtkWidget *p_context_widget,
                  const std::string &s_text) {
    auto *p_callback = new message_callback_o{p_context_widget, s_text};
    g_signal_connect_data(G_OBJECT(p_button), "clicked", G_CALLBACK(on_copy_clicked),
                          p_callback, free_message_callback, static_cast<GConnectFlags>(0));
}

void show_message(GtkWindow *p_parent, const std::string &s_heading,
                  const std::string &s_body) {
    GtkWidget *p_window = gtk_window_new();
    gtk_window_set_title(GTK_WINDOW(p_window), s_heading.c_str());
    gtk_window_set_modal(GTK_WINDOW(p_window), TRUE);
    if (nullptr != p_parent) {
        gtk_window_set_transient_for(GTK_WINDOW(p_window), p_parent);
    }
    gtk_window_set_default_size(GTK_WINDOW(p_window), 560, 220);
    GtkWidget *p_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    set_margins(p_box, 18);
    GtkWidget *p_title = make_label(s_heading, true);
    add_css_class(p_title, "filetype-title");
    gtk_box_append(GTK_BOX(p_box), p_title);
    GtkWidget *p_detail = make_label(s_body, true);
    gtk_label_set_selectable(GTK_LABEL(p_detail), TRUE);
    gtk_box_append(GTK_BOX(p_box), p_detail);
    GtkWidget *p_close = gtk_button_new_with_label("Close");
    gtk_widget_set_halign(p_close, GTK_ALIGN_END);
    set_accessible_name(p_close, "Close message");
    g_signal_connect_swapped(p_close, "clicked", G_CALLBACK(gtk_window_close), p_window);
    gtk_box_append(GTK_BOX(p_box), p_close);
    gtk_window_set_child(GTK_WINDOW(p_window), p_box);
    gtk_window_present(GTK_WINDOW(p_window));
}

struct output_writer_o {
    enum class escape_e { none, esc, esc_intermediate, csi, osc, osc_esc };

    GtkTextBuffer *p_buffer = nullptr;
    GtkTextMark *p_cursor = nullptr;
    std::string s_pending_utf8;
    std::string s_csi_params;
    escape_e e_escape = escape_e::none;
    bool b_pending_cr = false;
};

struct install_dialog_o {
    GtkWidget *p_window = nullptr;
    GtkTextBuffer *p_buffer = nullptr;
    output_writer_o o_output_writer;
    GtkWidget *p_status = nullptr;
    GtkWidget *p_summary_box = nullptr;
    GtkWidget *p_parent = nullptr;
    std::shared_ptr<chooser_state_o> p_state;
    catalog::ranked_application_o o_application;
    identify::identification_o o_identification;
    bool b_has_identification = false;
    mime::type_index_c o_index;
    std::unique_ptr<desktop::application_index_c> p_installed_before;
    std::vector<GtkWidget *> o_run_buttons;
};

void output_writer_init(output_writer_o &o_writer, GtkTextBuffer *p_buffer) {
    o_writer.p_buffer = p_buffer;
    GtkTextIter o_end;
    gtk_text_buffer_get_end_iter(p_buffer, &o_end);
    o_writer.p_cursor = gtk_text_buffer_create_mark(p_buffer, nullptr, &o_end, FALSE);
}

void output_writer_reset(output_writer_o &o_writer) {
    o_writer.s_pending_utf8.clear();
    o_writer.s_csi_params.clear();
    o_writer.e_escape = output_writer_o::escape_e::none;
    o_writer.b_pending_cr = false;
    if (nullptr != o_writer.p_buffer && nullptr != o_writer.p_cursor) {
        GtkTextIter o_end;
        gtk_text_buffer_get_end_iter(o_writer.p_buffer, &o_end);
        gtk_text_buffer_move_mark(o_writer.p_buffer, o_writer.p_cursor, &o_end);
    }
}

void output_writer_put_char(output_writer_o &o_writer, const std::string &s_char) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    GtkTextIter o_iter;
    gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter, o_writer.p_cursor);
    if (!gtk_text_iter_ends_line(&o_iter)) {
        GtkTextIter o_next = o_iter;
        gtk_text_iter_forward_char(&o_next);
        gtk_text_buffer_delete(o_writer.p_buffer, &o_iter, &o_next);
        gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter, o_writer.p_cursor);
    }
    gtk_text_buffer_insert(o_writer.p_buffer, &o_iter, s_char.c_str(),
                           static_cast<int>(s_char.size()));
}

void output_writer_newline(output_writer_o &o_writer) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    GtkTextIter o_iter;
    gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter, o_writer.p_cursor);
    if (!gtk_text_iter_ends_line(&o_iter)) {
        gtk_text_iter_forward_to_line_end(&o_iter);
        gtk_text_buffer_move_mark(o_writer.p_buffer, o_writer.p_cursor, &o_iter);
    }
    gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter, o_writer.p_cursor);
    gtk_text_buffer_insert(o_writer.p_buffer, &o_iter, "\n", 1);
}

void output_writer_carriage_return(output_writer_o &o_writer) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    GtkTextIter o_iter;
    gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter, o_writer.p_cursor);
    gtk_text_iter_set_line_offset(&o_iter, 0);
    gtk_text_buffer_move_mark(o_writer.p_buffer, o_writer.p_cursor, &o_iter);
}

void output_writer_backspace(output_writer_o &o_writer) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    GtkTextIter o_iter;
    gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter, o_writer.p_cursor);
    if (!gtk_text_iter_starts_line(&o_iter)) {
        gtk_text_iter_backward_char(&o_iter);
        gtk_text_buffer_move_mark(o_writer.p_buffer, o_writer.p_cursor, &o_iter);
    }
}

void output_writer_erase_line(output_writer_o &o_writer, const std::string &s_params) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    int i_mode = 0;
    if (!s_params.empty()) {
        try {
            i_mode = std::stoi(s_params);
        } catch (...) {
            i_mode = 0;
        }
    }
    GtkTextIter o_cursor;
    gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_cursor, o_writer.p_cursor);
    GtkTextIter o_line_start = o_cursor;
    gtk_text_iter_set_line_offset(&o_line_start, 0);
    const int i_line_start_offset = gtk_text_iter_get_offset(&o_line_start);
    if (0 == i_mode) {
        GtkTextIter o_end = o_cursor;
        gtk_text_iter_forward_to_line_end(&o_end);
        gtk_text_buffer_delete(o_writer.p_buffer, &o_cursor, &o_end);
    } else if (1 == i_mode) {
        gtk_text_buffer_delete(o_writer.p_buffer, &o_line_start, &o_cursor);
        GtkTextIter o_at_start;
        gtk_text_buffer_get_iter_at_offset(o_writer.p_buffer, &o_at_start,
                                           i_line_start_offset);
        gtk_text_buffer_move_mark(o_writer.p_buffer, o_writer.p_cursor, &o_at_start);
    } else if (2 == i_mode) {
        GtkTextIter o_end = o_line_start;
        gtk_text_iter_forward_to_line_end(&o_end);
        gtk_text_buffer_delete(o_writer.p_buffer, &o_line_start, &o_end);
        GtkTextIter o_at_start;
        gtk_text_buffer_get_iter_at_offset(o_writer.p_buffer, &o_at_start,
                                           i_line_start_offset);
        gtk_text_buffer_move_mark(o_writer.p_buffer, o_writer.p_cursor, &o_at_start);
    }
}

// A digit run past any real terminal dimension stops accumulating: the
// cursor moves clamp at the buffer edges anyway, and the capped value keeps
// the move arithmetic away from the integer limits.
constexpr int i_maximum_csi_parameter = 1000000;

void parse_csi_parameters(const std::string &s_params, int &i_first, int &i_second) {
    i_first = 0;
    i_second = 0;
    std::size_t u_at = 0;
    while (u_at < s_params.size() &&
           (s_params[u_at] < '0' || s_params[u_at] > '9')) {
        ++u_at;
    }
    while (u_at < s_params.size() && '0' <= s_params[u_at] && '9' >= s_params[u_at]) {
        if (i_first < i_maximum_csi_parameter) {
            i_first = i_first * 10 + (s_params[u_at] - '0');
        }
        ++u_at;
    }
    if (u_at < s_params.size() && ';' == s_params[u_at]) {
        ++u_at;
        while (u_at < s_params.size() && '0' <= s_params[u_at] && '9' >= s_params[u_at]) {
            if (i_second < i_maximum_csi_parameter) {
                i_second = i_second * 10 + (s_params[u_at] - '0');
            }
            ++u_at;
        }
    }
}

void output_writer_place_cursor(output_writer_o &o_writer, int i_line, int i_column) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    const int i_line_count = gtk_text_buffer_get_line_count(o_writer.p_buffer);
    if (0 > i_line) {
        i_line = 0;
    }
    if (i_line >= i_line_count) {
        i_line = i_line_count - 1;
    }
    GtkTextIter o_iter;
    gtk_text_buffer_get_iter_at_line(o_writer.p_buffer, &o_iter, i_line);
    GtkTextIter o_line_end = o_iter;
    gtk_text_iter_forward_to_line_end(&o_line_end);
    for (int i_char = 0;
         i_char < i_column && !gtk_text_iter_equal(&o_iter, &o_line_end); ++i_char) {
        gtk_text_iter_forward_char(&o_iter);
    }
    gtk_text_buffer_move_mark(o_writer.p_buffer, o_writer.p_cursor, &o_iter);
}

void output_writer_move_lines(output_writer_o &o_writer, int i_delta) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    GtkTextIter o_iter;
    gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter, o_writer.p_cursor);
    const int i_line = gtk_text_iter_get_line(&o_iter);
    const int i_column = gtk_text_iter_get_line_offset(&o_iter);
    output_writer_place_cursor(o_writer, i_line + i_delta, i_column);
}

void output_writer_move_columns(output_writer_o &o_writer, int i_delta) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    GtkTextIter o_iter;
    gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter, o_writer.p_cursor);
    if (0 < i_delta) {
        for (int i_char = 0; i_char < i_delta && !gtk_text_iter_ends_line(&o_iter);
             ++i_char) {
            gtk_text_iter_forward_char(&o_iter);
        }
    } else {
        for (int i_char = 0; i_char < -i_delta && !gtk_text_iter_starts_line(&o_iter);
             ++i_char) {
            gtk_text_iter_backward_char(&o_iter);
        }
    }
    gtk_text_buffer_move_mark(o_writer.p_buffer, o_writer.p_cursor, &o_iter);
}

void output_writer_apply_csi(output_writer_o &o_writer, unsigned char u_final,
                             const std::string &s_params) {
    int i_first = 0;
    int i_second = 0;
    parse_csi_parameters(s_params, i_first, i_second);
    const int i_count = i_first > 0 ? i_first : 1;
    switch (u_final) {
        case 'A':
            output_writer_move_lines(o_writer, -i_count);
            break;
        case 'B':
            output_writer_move_lines(o_writer, i_count);
            break;
        case 'C':
            output_writer_move_columns(o_writer, i_count);
            break;
        case 'D':
            output_writer_move_columns(o_writer, -i_count);
            break;
        case 'G':
            if (nullptr != o_writer.p_buffer && nullptr != o_writer.p_cursor) {
                GtkTextIter o_iter;
                gtk_text_buffer_get_iter_at_mark(o_writer.p_buffer, &o_iter,
                                                 o_writer.p_cursor);
                output_writer_place_cursor(o_writer, gtk_text_iter_get_line(&o_iter),
                                           i_count - 1);
            }
            break;
        case 'H':
        case 'f': {
            const int i_column = i_second > 0 ? i_second : 1;
            output_writer_place_cursor(o_writer, i_count - 1, i_column - 1);
            break;
        }
        case 'K':
            output_writer_erase_line(o_writer, s_params);
            break;
        default:
            break;
    }
}

void output_writer_process_byte(output_writer_o &o_writer, unsigned char u_byte) {
    if (!o_writer.s_pending_utf8.empty() &&
        !(0x80 <= u_byte && 0xbf >= u_byte)) {
        o_writer.s_pending_utf8.clear();
        output_writer_put_char(o_writer, "\xef\xbf\xbd");
    }
    if (o_writer.b_pending_cr) {
        if ('\n' == u_byte) {
            o_writer.b_pending_cr = false;
            output_writer_newline(o_writer);
            return;
        }
        o_writer.b_pending_cr = false;
        output_writer_carriage_return(o_writer);
    }
    if (output_writer_o::escape_e::none != o_writer.e_escape) {
        switch (o_writer.e_escape) {
            case output_writer_o::escape_e::esc:
                if ('[' == u_byte) {
                    o_writer.e_escape = output_writer_o::escape_e::csi;
                    o_writer.s_csi_params.clear();
                } else if (']' == u_byte) {
                    o_writer.e_escape = output_writer_o::escape_e::osc;
                } else if (0x20 <= u_byte && 0x2f >= u_byte) {
                    o_writer.e_escape = output_writer_o::escape_e::esc_intermediate;
                } else {
                    o_writer.e_escape = output_writer_o::escape_e::none;
                }
                return;
            case output_writer_o::escape_e::esc_intermediate:
                if (!(0x20 <= u_byte && 0x2f >= u_byte)) {
                    o_writer.e_escape = output_writer_o::escape_e::none;
                }
                return;
            case output_writer_o::escape_e::csi:
                if (0x20 <= u_byte && 0x3f >= u_byte) {
                    o_writer.s_csi_params.push_back(static_cast<char>(u_byte));
                    return;
                }
                if (0x40 <= u_byte && 0x7e >= u_byte) {
                    output_writer_apply_csi(o_writer, u_byte, o_writer.s_csi_params);
                    o_writer.s_csi_params.clear();
                }
                o_writer.e_escape = output_writer_o::escape_e::none;
                return;
            case output_writer_o::escape_e::osc:
                if (0x07 == u_byte) {
                    o_writer.e_escape = output_writer_o::escape_e::none;
                } else if (0x1b == u_byte) {
                    o_writer.e_escape = output_writer_o::escape_e::osc_esc;
                }
                return;
            case output_writer_o::escape_e::osc_esc:
                if ('\\' == u_byte) {
                    o_writer.e_escape = output_writer_o::escape_e::none;
                } else if (0x1b != u_byte) {
                    o_writer.e_escape = output_writer_o::escape_e::osc;
                }
                return;
            case output_writer_o::escape_e::none:
                break;
        }
    }
    if (0x1b == u_byte) {
        o_writer.e_escape = output_writer_o::escape_e::esc;
        return;
    }
    if ('\r' == u_byte) {
        o_writer.b_pending_cr = true;
        return;
    }
    if ('\n' == u_byte) {
        output_writer_newline(o_writer);
        return;
    }
    if ('\b' == u_byte) {
        output_writer_backspace(o_writer);
        return;
    }
    if ('\t' == u_byte) {
        output_writer_put_char(o_writer, "\t");
        return;
    }
    if (0x20 > u_byte || 0x7f == u_byte) {
        return;
    }
    if (!o_writer.s_pending_utf8.empty()) {
        o_writer.s_pending_utf8.push_back(static_cast<char>(u_byte));
        const unsigned char u_lead =
            static_cast<unsigned char>(o_writer.s_pending_utf8[0]);
        const std::size_t u_need =
            (0xf0 <= u_lead) ? 4 : ((0xe0 <= u_lead) ? 3 : 2);
        if (o_writer.s_pending_utf8.size() < u_need) {
            return;
        }
        if (g_utf8_validate(o_writer.s_pending_utf8.data(),
                            static_cast<gssize>(o_writer.s_pending_utf8.size()),
                            nullptr)) {
            output_writer_put_char(o_writer, o_writer.s_pending_utf8);
        } else {
            output_writer_put_char(o_writer, "\xef\xbf\xbd");
        }
        o_writer.s_pending_utf8.clear();
        return;
    }
    if (0x80 > u_byte) {
        output_writer_put_char(o_writer, std::string(1, static_cast<char>(u_byte)));
        return;
    }
    if (0xc2 <= u_byte && 0xdf >= u_byte) {
        o_writer.s_pending_utf8 = std::string(1, static_cast<char>(u_byte));
    } else if (0xe0 <= u_byte && 0xef >= u_byte) {
        o_writer.s_pending_utf8 = std::string(1, static_cast<char>(u_byte));
    } else if (0xf0 <= u_byte && 0xf4 >= u_byte) {
        o_writer.s_pending_utf8 = std::string(1, static_cast<char>(u_byte));
    } else {
        output_writer_put_char(o_writer, "\xef\xbf\xbd");
    }
}

void append_output(output_writer_o &o_writer, const std::string &s_text) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor || s_text.empty()) {
        return;
    }
    for (const unsigned char u_byte : s_text) {
        output_writer_process_byte(o_writer, u_byte);
    }
}

void output_writer_flush(output_writer_o &o_writer) {
    if (nullptr == o_writer.p_buffer || nullptr == o_writer.p_cursor) {
        return;
    }
    if (!o_writer.s_pending_utf8.empty()) {
        o_writer.s_pending_utf8.clear();
        output_writer_put_char(o_writer, "\xef\xbf\xbd");
    }
    if (o_writer.b_pending_cr) {
        o_writer.b_pending_cr = false;
        output_writer_carriage_return(o_writer);
    }
    o_writer.s_csi_params.clear();
    o_writer.e_escape = output_writer_o::escape_e::none;
}

struct output_autoscroll_o {
    double d_last_upper = -1.0;
    bool b_follow = true;
};

void scroll_output_to_bottom(GtkAdjustment *p_adjustment) {
    if (nullptr == p_adjustment) {
        return;
    }
    const double d_target =
        gtk_adjustment_get_upper(p_adjustment) - gtk_adjustment_get_page_size(p_adjustment);
    gtk_adjustment_set_value(p_adjustment, d_target > 0.0 ? d_target : 0.0);
}

// Follow the latest line only while the view is at the bottom, so a scroll-up
// is kept; a cleared buffer, as a new run starts with, follows again. The
// "changed" signal carries property changes such as a grown upper; a value
// move, including a user scroll, arrives as "value-changed".
void on_output_adjustment_changed(GtkAdjustment *p_adjustment, gpointer p_data) {
    auto *p_autoscroll = static_cast<output_autoscroll_o *>(p_data);
    const double d_upper = gtk_adjustment_get_upper(p_adjustment);
    if (d_upper == p_autoscroll->d_last_upper) {
        return;
    }
    const bool b_shrank = d_upper < p_autoscroll->d_last_upper;
    p_autoscroll->d_last_upper = d_upper;
    if (b_shrank) {
        p_autoscroll->b_follow = true;
    } else if (p_autoscroll->b_follow) {
        scroll_output_to_bottom(p_adjustment);
    }
}

void on_output_value_changed(GtkAdjustment *p_adjustment, gpointer p_data) {
    auto *p_autoscroll = static_cast<output_autoscroll_o *>(p_data);
    const double d_bottom =
        gtk_adjustment_get_upper(p_adjustment) - gtk_adjustment_get_page_size(p_adjustment);
    p_autoscroll->b_follow = gtk_adjustment_get_value(p_adjustment) >= d_bottom - 1.0;
}

void free_output_autoscroll(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<output_autoscroll_o *>(p_data);
}

void enable_output_autoscroll(GtkWidget *p_scroll) {
    if (nullptr == p_scroll || !GTK_IS_SCROLLED_WINDOW(p_scroll)) {
        return;
    }
    GtkAdjustment *p_adjustment =
        gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(p_scroll));
    if (nullptr != p_adjustment) {
        auto *p_autoscroll = new output_autoscroll_o();
        g_signal_connect_data(p_adjustment, "changed", G_CALLBACK(on_output_adjustment_changed),
                              p_autoscroll, free_output_autoscroll,
                              static_cast<GConnectFlags>(0));
        g_signal_connect_data(p_adjustment, "value-changed",
                              G_CALLBACK(on_output_value_changed), p_autoscroll, nullptr,
                              static_cast<GConnectFlags>(0));
    }
}

void pump_main_context(int i_iterations) {
    for (int i_index = 0; i_index < i_iterations; ++i_index) {
        while (g_main_context_pending(nullptr)) {
            g_main_context_iteration(nullptr, FALSE);
        }
        g_usleep(1000);
    }
}

std::string extension_row_value(const identify::extension_hint_o &o_extension) {
    if (!o_extension.s_mime.empty() && !o_extension.s_suffix.empty()) {
        return "." + o_extension.s_suffix + " → " + o_extension.s_mime;
    }
    if (!o_extension.s_mime.empty()) {
        return o_extension.s_mime;
    }
    if (!o_extension.s_suffix.empty()) {
        return "." + o_extension.s_suffix + " is not a known extension";
    }
    return "No extension";
}

bool self_test_output_scroll() {
    GtkWidget *p_window = gtk_window_new();
    gtk_window_set_default_size(GTK_WINDOW(p_window), 320, 120);
    GtkWidget *p_scroll = gtk_scrolled_window_new();
    GtkWidget *p_view = gtk_text_view_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(p_scroll), p_view);
    gtk_window_set_child(GTK_WINDOW(p_window), p_scroll);
    enable_output_autoscroll(p_scroll);
    gtk_window_present(GTK_WINDOW(p_window));
    GtkTextBuffer *p_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(p_view));
    auto append_chunk = [&p_buffer]() {
        std::string s_text;
        for (int i_line = 0; i_line < 10; ++i_line) {
            s_text += "output line\n";
        }
        GtkTextIter o_end;
        gtk_text_buffer_get_end_iter(p_buffer, &o_end);
        gtk_text_buffer_insert(p_buffer, &o_end, s_text.c_str(), -1);
    };
    for (int i_chunk = 0; i_chunk < 20; ++i_chunk) {
        append_chunk();
        pump_main_context(2);
    }
    pump_main_context(10);
    GtkAdjustment *p_adjustment =
        gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(p_scroll));
    double d_target =
        gtk_adjustment_get_upper(p_adjustment) - gtk_adjustment_get_page_size(p_adjustment);
    bool b_ok = d_target > 0.0 && gtk_adjustment_get_value(p_adjustment) >= d_target - 1.0;
    if (b_ok) {
        // A scroll-up is kept; new output does not yank the view back down.
        const double d_scrolled = (d_target > 20.0) ? (d_target - 20.0) : (d_target / 2.0);
        gtk_adjustment_set_value(p_adjustment, d_scrolled);
        pump_main_context(2);
        b_ok = gtk_adjustment_get_value(p_adjustment) < d_target - 1.0;
        if (b_ok) {
            append_chunk();
            pump_main_context(2);
            d_target = gtk_adjustment_get_upper(p_adjustment) -
                       gtk_adjustment_get_page_size(p_adjustment);
            b_ok = gtk_adjustment_get_value(p_adjustment) < d_target - 1.0;
        }
        if (b_ok) {
            // Scrolling back to the bottom resumes following.
            gtk_adjustment_set_value(p_adjustment, d_target);
            pump_main_context(2);
            append_chunk();
            pump_main_context(2);
            d_target = gtk_adjustment_get_upper(p_adjustment) -
                       gtk_adjustment_get_page_size(p_adjustment);
            b_ok = gtk_adjustment_get_value(p_adjustment) >= d_target - 1.0;
        }
        if (b_ok) {
            // A cleared buffer follows again on the next run.
            gtk_text_buffer_set_text(p_buffer, "", -1);
            pump_main_context(2);
            append_chunk();
            pump_main_context(2);
            d_target = gtk_adjustment_get_upper(p_adjustment) -
                       gtk_adjustment_get_page_size(p_adjustment);
            b_ok = d_target > 0.0 && gtk_adjustment_get_value(p_adjustment) >= d_target - 1.0;
        }
    }
    gtk_window_destroy(GTK_WINDOW(p_window));
    return b_ok;
}

bool self_test_output_overwrite() {
    auto test_writer = [](const std::string &s_first, const std::string &s_second,
                          const std::string &s_expected) {
        GtkTextBuffer *p_buffer = gtk_text_buffer_new(nullptr);
        output_writer_o o_writer;
        output_writer_init(o_writer, p_buffer);
        append_output(o_writer, s_first);
        if (!s_second.empty()) {
            append_output(o_writer, s_second);
        }
        GtkTextIter o_start;
        GtkTextIter o_end;
        gtk_text_buffer_get_bounds(p_buffer, &o_start, &o_end);
        gchar *p_text = gtk_text_buffer_get_text(p_buffer, &o_start, &o_end, FALSE);
        const std::string s_text = (nullptr == p_text) ? "" : p_text;
        g_free(p_text);
        g_object_unref(p_buffer);
        return s_expected == s_text;
    };
    return test_writer("Installing 1/9...\rInstalling 9/9...\nInstallation complete.\n", "",
                       "Installing 9/9...\nInstallation complete.\n") &&
           test_writer("abcdef\rXY\n", "", "XYcdef\n") &&
           test_writer("abc\bX\n", "", "abX\n") &&
           test_writer("\x1b[31mred\x1b[0m\n", "", "red\n") &&
           test_writer("\x1b[3", "1mred\x1b[0m\n", "red\n") &&
           test_writer("hello\r\x1b[K", "", "") &&
           test_writer("hello\r\x1b[Khi\n", "", "hi\n") &&
           test_writer("hello\r\x1b[Kworld\n", "", "world\n") &&
           test_writer("hello\b\b\x1b[1K\n", "", "lo\n") &&
           test_writer("hello\b\b\x1b[2KX\n", "", "X\n") &&
           test_writer("abcdef\x1b[3GX", "", "abXdef") &&
           test_writer("abcdef\x1b[2DX\n", "", "abcdXf\n") &&
           test_writer("abcdef\x1b[4294967298DX", "", "Xbcdef") &&
           test_writer("abcdef\r\x1b[2CX\n", "", "abXdef\n") &&
           test_writer("line1\r\nline2\x1b[1A\x1b[2Knew", "", "new\nline2") &&
           test_writer("one\ntwo\x1b[1A\x1b[1BX\n", "", "one\ntwoX\n") &&
           test_writer("one\ntwo\x1b[1;2HX", "", "oXe\ntwo") &&
           test_writer("one\r\ntwo\r\n", "", "one\ntwo\n") &&
           test_writer("caf\xc3", "\xa9\n", "caf\xc3\xa9\n") &&
           test_writer("bad\xc3", "\nnext\n", "bad\xef\xbf\xbd\nnext\n") &&
           test_writer("one\r", "\ntwo\r\n", "one\ntwo\n") &&
           ([&]() {
               GtkTextBuffer *p_buffer = gtk_text_buffer_new(nullptr);
               output_writer_o o_writer;
               output_writer_init(o_writer, p_buffer);
               append_output(o_writer, "bad\xc3");
               output_writer_flush(o_writer);
               GtkTextIter o_start;
               GtkTextIter o_end;
               gtk_text_buffer_get_bounds(p_buffer, &o_start, &o_end);
               gchar *p_text = gtk_text_buffer_get_text(p_buffer, &o_start, &o_end, FALSE);
               const std::string s_text = (nullptr == p_text) ? "" : p_text;
               g_free(p_text);
               g_object_unref(p_buffer);
               return "bad\xef\xbf\xbd" == s_text;
           })();
}

bool self_test_extension_row() {
    identify::extension_hint_o o_known;
    o_known.s_suffix = "txt";
    o_known.s_mime = "text/plain";
    identify::extension_hint_o o_extensionless;
    o_extensionless.s_mime = "text/x-makefile";
    identify::extension_hint_o o_unknown;
    o_unknown.s_suffix = "qq";
    return extension_row_value(o_known) == ".txt → text/plain" &&
           extension_row_value(o_extensionless) == "text/x-makefile" &&
           extension_row_value(o_unknown) == ".qq is not a known extension" &&
           extension_row_value(identify::extension_hint_o()) == "No extension";
}

struct output_update_o {
    std::string s_text;
    bool b_finish = false;
    int i_status = 0;
    bool b_error = false;
    std::string s_error;
    std::shared_ptr<install_dialog_o> p_dialog;
};

struct summary_update_o {
    std::shared_ptr<install_dialog_o> p_dialog;
    std::vector<std::string> o_lines;
};

gboolean on_summary_update(gpointer p_data) {
    auto *p_update = static_cast<summary_update_o *>(p_data);
    GtkWidget *p_content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *p_heading = make_label("What changed");
    add_css_class(p_heading, "filetype-section");
    gtk_box_append(GTK_BOX(p_content), p_heading);
    for (const std::string &s_line : p_update->o_lines) {
        GtkWidget *p_label = make_label(s_line, true);
        gtk_label_set_selectable(GTK_LABEL(p_label), TRUE);
        set_accessible_name(p_label, s_line);
        gtk_box_append(GTK_BOX(p_content), p_label);
    }
    set_accessible_name(p_content, "What changed");
    g_object_ref_sink(p_content);
    if (nullptr != p_update->p_dialog->p_summary_box) {
        replace_child(p_update->p_dialog->p_summary_box, p_content);
    }
    g_object_unref(p_content);
    delete p_update;
    return G_SOURCE_REMOVE;
}

void set_dialog_status(const install_dialog_o &o_dialog, const std::string &s_text) {
    if (nullptr != o_dialog.p_status) {
        gtk_label_set_text(GTK_LABEL(o_dialog.p_status), s_text.c_str());
    }
}

gboolean on_output_update(gpointer p_data) {
    auto *p_update = static_cast<output_update_o *>(p_data);
    if (nullptr != p_update->p_dialog) {
        append_output(p_update->p_dialog->o_output_writer, p_update->s_text);
    }
    if (p_update->b_finish && p_update->p_dialog) {
        auto &o_dialog = *p_update->p_dialog;
        output_writer_flush(o_dialog.o_output_writer);
        for (GtkWidget *p_button : o_dialog.o_run_buttons) {
            gtk_widget_set_sensitive(p_button, TRUE);
        }
        if (p_update->b_error) {
            set_dialog_status(o_dialog, "Could not start the installer: " + p_update->s_error);
            append_output(o_dialog.o_output_writer, "\n" + p_update->s_error + "\n");
        } else {
            const std::string s_status =
                "Finished with exit code " + std::to_string(p_update->i_status) +
                ". The Installed and Relevant views are updated; install output is above.";
            set_dialog_status(o_dialog, s_status);
        }
        std::vector<std::string> o_lines;
        if (p_update->b_error) {
            o_lines.push_back("Installer could not start: " + p_update->s_error);
        } else if (o_dialog.p_installed_before) {
            desktop::application_index_c o_after(o_dialog.o_index);
            const identify::identification_o *p_id =
                o_dialog.b_has_identification ? &o_dialog.o_identification : nullptr;
            o_lines = catalog::install_change_summary(
                o_dialog.o_application, p_id, *o_dialog.p_installed_before, o_after,
                p_update->i_status);
        } else {
            o_lines.push_back("Installer finished with exit code " +
                              std::to_string(p_update->i_status) + ".");
        }
        auto *p_summary = new summary_update_o{p_update->p_dialog, o_lines};
        g_idle_add(on_summary_update, p_summary);
        if (o_dialog.p_state) {
            const bool b_install_ok = !p_update->b_error && 0 == p_update->i_status;
            refresh_chooser_views(o_dialog.p_state, o_dialog.o_application, b_install_ok);
        }
    }
    delete p_update;
    return G_SOURCE_REMOVE;
}

void run_install_worker(
    std::shared_ptr<install_dialog_o> p_dialog,
    std::vector<std::vector<std::vector<std::string>>> o_step_attempts) {
    std::string s_error;
    bool b_spawn_error = false;
    int i_status = 0;
    bool b_failed = false;
    bool b_pkexec_failed = false;
    for (std::size_t u_step = 0; u_step < o_step_attempts.size() && !b_failed; ++u_step) {
        std::vector<std::vector<std::string>> o_attempts;
        for (const std::vector<std::string> &o_alternative : o_step_attempts[u_step]) {
            o_attempts.push_back(o_alternative);
            if (!o_alternative.empty() && "pkexec" == o_alternative[0] &&
                !util::find_in_path("sudo").empty()) {
                std::vector<std::string> o_sudo = {"sudo", "-n"};
                o_sudo.insert(o_sudo.end(), o_alternative.begin() + 1,
                              o_alternative.end());
                o_attempts.push_back(o_sudo);
            }
        }
        bool b_step_ok = false;
        for (std::size_t u_attempt = 0; u_attempt < o_attempts.size(); ++u_attempt) {
            const std::vector<std::string> &o_arguments = o_attempts[u_attempt];
            if (b_pkexec_failed && !o_arguments.empty() && "pkexec" == o_arguments[0]) {
                continue;
            }
            {
                auto *p_update = new output_update_o();
                p_update->p_dialog = p_dialog;
                if (0 != u_step || 0 != u_attempt) {
                    p_update->s_text = "\n";
                }
                p_update->s_text += "$ " + launch::command_text(o_arguments) + "\n\n";
                g_idle_add(on_output_update, p_update);
            }
            s_error.clear();
            b_spawn_error = false;
            GSubprocessLauncher *p_launcher = g_subprocess_launcher_new(
                static_cast<GSubprocessFlags>(G_SUBPROCESS_FLAGS_STDIN_PIPE |
                                              G_SUBPROCESS_FLAGS_STDOUT_PIPE |
                                              G_SUBPROCESS_FLAGS_STDERR_MERGE));
            std::vector<char *> o_raw;
            for (const std::string &s_argument : o_arguments) {
                o_raw.push_back(const_cast<char *>(s_argument.c_str()));
            }
            o_raw.push_back(nullptr);
            GError *p_error = nullptr;
            GSubprocess *p_process =
                g_subprocess_launcher_spawnv(p_launcher, o_raw.data(), &p_error);
            g_object_unref(p_launcher);
            if (nullptr == p_process) {
                s_error = (nullptr != p_error) ? p_error->message : "cannot start process";
                if (nullptr != p_error) {
                    g_error_free(p_error);
                }
                b_spawn_error = true;
                i_status = -1;
                if (!o_arguments.empty() && "pkexec" == o_arguments[0]) {
                    b_pkexec_failed = true;
                }
                continue;
            }
            GOutputStream *p_stdin = g_subprocess_get_stdin_pipe(p_process);
            if (nullptr != p_stdin) {
                g_output_stream_close(p_stdin, nullptr, nullptr);
            }
            GInputStream *p_stdout = g_subprocess_get_stdout_pipe(p_process);
            char s_buffer[4096];
            while (true) {
                gssize i_count =
                    g_input_stream_read(p_stdout, s_buffer, sizeof(s_buffer), nullptr,
                                        nullptr);
                if (0 >= i_count) {
                    break;
                }
                auto *p_update = new output_update_o();
                p_update->p_dialog = p_dialog;
                p_update->s_text.assign(s_buffer, static_cast<std::size_t>(i_count));
                g_idle_add(on_output_update, p_update);
            }
            if (!g_subprocess_wait(p_process, nullptr, nullptr)) {
                s_error = "the installer did not finish";
            }
            i_status = g_subprocess_get_if_exited(p_process)
                           ? g_subprocess_get_exit_status(p_process)
                           : -1;
            g_object_unref(p_process);
            if (s_error.empty() && 0 == i_status) {
                b_step_ok = true;
                break;
            }
            if (!o_arguments.empty() && "pkexec" == o_arguments[0]) {
                b_pkexec_failed = true;
            }
        }
        if (!b_step_ok) {
            b_failed = true;
        }
    }
    auto *p_finish = new output_update_o();
    p_finish->b_finish = true;
    p_finish->b_error = b_spawn_error;
    p_finish->i_status = i_status;
    p_finish->s_error = s_error;
    p_finish->p_dialog = p_dialog;
    g_idle_add(on_output_update, p_finish);
}

struct run_button_o {
    std::shared_ptr<install_dialog_o> p_dialog;
    std::vector<std::vector<std::vector<std::string>>> o_attempts;
};

void on_run_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_run = static_cast<run_button_o *>(p_data);
    for (GtkWidget *p_widget : p_run->p_dialog->o_run_buttons) {
        gtk_widget_set_sensitive(p_widget, FALSE);
    }
    gtk_text_buffer_set_text(GTK_TEXT_BUFFER(p_run->p_dialog->p_buffer), "", -1);
    output_writer_reset(p_run->p_dialog->o_output_writer);
    gtk_label_set_text(GTK_LABEL(p_run->p_dialog->p_status), "Running…");
    std::shared_ptr<install_dialog_o> p_dialog = p_run->p_dialog;
    std::vector<std::vector<std::vector<std::string>>> o_attempts = p_run->o_attempts;
    std::thread([p_dialog, o_attempts]() { run_install_worker(p_dialog, o_attempts); })
        .detach();
}

void free_run_button(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<run_button_o *>(p_data);
}

void focus_actions_target(const std::shared_ptr<chooser_state_o> &p_state);

gboolean on_focus_installed_idle(gpointer p_data) {
    auto *p_holder = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    if (nullptr != p_holder && nullptr != *p_holder && (*p_holder)->b_install_from_actions) {
        focus_actions_target(*p_holder);
    } else if (nullptr != p_holder && nullptr != *p_holder) {
        focus_installed_application(*p_holder);
    }
    delete p_holder;
    return G_SOURCE_REMOVE;
}

gboolean on_install_dialog_close(GtkWindow *p_window, gpointer p_data) {
    (void)p_window;
    auto *p_holder = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    if (nullptr != p_holder && nullptr != *p_holder) {
        g_idle_add(on_focus_installed_idle,
                   new std::shared_ptr<chooser_state_o>(*p_holder));
    }
    return FALSE;
}

// An install outlives its dialog, so its later updates must find no widgets.
void on_install_dialog_destroy(GtkWidget *p_window, gpointer p_data) {
    (void)p_window;
    install_dialog_o &o_dialog = **static_cast<std::shared_ptr<install_dialog_o> *>(p_data);
    o_dialog.p_window = nullptr;
    o_dialog.p_buffer = nullptr;
    o_dialog.o_output_writer.p_buffer = nullptr;
    o_dialog.o_output_writer.p_cursor = nullptr;
    o_dialog.p_status = nullptr;
    o_dialog.p_summary_box = nullptr;
    o_dialog.o_run_buttons.clear();
}

void free_install_dialog(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<std::shared_ptr<install_dialog_o> *>(p_data);
}

void free_install_dialog_state(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
}

std::shared_ptr<install_dialog_o> show_install_dialog(
    GtkWindow *p_parent, const std::shared_ptr<chooser_state_o> &p_state,
    const catalog::ranked_application_o &o_application,
    const identify::identification_o *p_identification,
    const desktop::application_index_c *p_installed) {
    auto p_dialog = std::make_shared<install_dialog_o>();
    p_dialog->p_parent = GTK_WIDGET(p_parent);
    p_dialog->p_state = p_state;
    p_dialog->o_application = o_application;
    if (nullptr != p_identification) {
        p_dialog->o_identification = *p_identification;
        p_dialog->b_has_identification = true;
        p_dialog->o_index = mime::type_index_c::load();
    } else {
        p_dialog->o_index = mime::type_index_c::load();
    }
    if (nullptr != p_installed) {
        p_dialog->p_installed_before =
            std::make_unique<desktop::application_index_c>(p_installed->types(),
                                                           p_installed->entries(),
                                                           p_installed->defaults(),
                                                           p_installed->use_gio());
    }
    GtkWidget *p_window = gtk_window_new();
    p_dialog->p_window = p_window;
    gtk_window_set_title(GTK_WINDOW(p_window), ("Install " + o_application.s_name).c_str());
    gtk_window_set_modal(GTK_WINDOW(p_window), TRUE);
    if (nullptr != p_parent) {
        gtk_window_set_transient_for(GTK_WINDOW(p_window), p_parent);
    }
    g_signal_connect_data(G_OBJECT(p_window), "close-request",
                          G_CALLBACK(on_install_dialog_close),
                          new std::shared_ptr<chooser_state_o>(p_state),
                          free_install_dialog_state, static_cast<GConnectFlags>(0));
    g_signal_connect_data(G_OBJECT(p_window), "destroy", G_CALLBACK(on_install_dialog_destroy),
                          new std::shared_ptr<install_dialog_o>(p_dialog), free_install_dialog,
                          static_cast<GConnectFlags>(0));
    gtk_window_set_default_size(GTK_WINDOW(p_window), 720, 540);
    GtkWidget *p_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    set_margins(p_box, 18);
    GtkWidget *p_heading = make_label("Install " + o_application.s_name, true);
    add_css_class(p_heading, "filetype-title");
    gtk_box_append(GTK_BOX(p_box), p_heading);
    GtkWidget *p_purpose = make_label(o_application.s_purpose, true);
    add_css_class(p_purpose, "filetype-dim");
    gtk_box_append(GTK_BOX(p_box), p_purpose);
    std::vector<std::map<std::string, std::string>> o_commands;
    if (o_application.p_catalog) {
        o_commands = catalog::install_commands(*o_application.p_catalog);
    }
    if (o_commands.empty()) {
        gtk_box_append(GTK_BOX(p_box),
                       make_label("No install command is recorded for this application."));
    }
    GtkWidget *p_output = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(p_output), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(p_output), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(p_output), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(p_output), GTK_WRAP_WORD_CHAR);
    set_accessible_name(p_output, "Install output for " + o_application.s_name);
    GtkTextBuffer *p_buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(p_output));
    p_dialog->p_buffer = p_buffer;
    gtk_text_buffer_set_text(p_buffer, "Install output will appear here.\n", -1);
    output_writer_init(p_dialog->o_output_writer, p_buffer);
    GtkWidget *p_output_scroll = gtk_scrolled_window_new();
    add_css_class(p_output_scroll, "filetype-output");
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(p_output_scroll), p_output);
    enable_output_autoscroll(p_output_scroll);
    gtk_widget_set_size_request(p_output_scroll, -1, 180);
    gtk_widget_set_vexpand(p_output_scroll, TRUE);
    gtk_box_append(GTK_BOX(p_box), p_output_scroll);
    GtkWidget *p_status = make_label("Choose an install command, then select Run. "
                                     "Output and the exit status appear above.");
    gtk_label_set_wrap(GTK_LABEL(p_status), TRUE);
    add_css_class(p_status, "filetype-dim");
    set_accessible_name(p_status, "Install status");
    p_dialog->p_status = p_status;
    gtk_box_append(GTK_BOX(p_box), p_status);
    GtkWidget *p_summary_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    p_dialog->p_summary_box = p_summary_box;
    gtk_box_append(GTK_BOX(p_box), p_summary_box);
    for (const auto &o_command : o_commands) {
        auto o_command_it = o_command.find("command");
        auto o_method_it = o_command.find("method");
        const std::string s_command =
            (o_command_it == o_command.end()) ? "" : o_command_it->second;
        const std::string s_method =
            (o_method_it == o_command.end()) ? "" : o_method_it->second;
        GtkWidget *p_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *p_label = make_label(s_command, true);
        gtk_label_set_selectable(GTK_LABEL(p_label), TRUE);
        gtk_widget_set_hexpand(p_label, TRUE);
        add_css_class(p_label, "filetype-mono");
        gtk_box_append(GTK_BOX(p_row), p_label);
        GtkWidget *p_copy = gtk_button_new_with_label("Copy");
        set_accessible_name(p_copy, "Copy install command for " + o_application.s_name);
        connect_copy(p_copy, p_window, s_command);
        gtk_box_append(GTK_BOX(p_row), p_copy);
        const std::string s_run_label = ("download" == s_method) ? "Open Page" : "Run";
        GtkWidget *p_run = gtk_button_new_with_label(s_run_label.c_str());
        set_accessible_name(p_run,
                            s_run_label + " install command for " + o_application.s_name);
        add_css_class(p_run, "suggested-action");
        const std::vector<std::vector<std::vector<std::string>>> o_attempts =
            catalog::install_argv_attempts(o_command);
        if (!o_attempts.empty()) {
            auto *p_run_data = new run_button_o{p_dialog, o_attempts};
            g_signal_connect_data(G_OBJECT(p_run), "clicked", G_CALLBACK(on_run_clicked),
                                  p_run_data, free_run_button,
                                  static_cast<GConnectFlags>(0));
        } else {
            gtk_widget_set_sensitive(p_run, FALSE);
            const bool b_flatpak_missing =
                "flatpak" == s_method && util::find_in_path("flatpak").empty();
            gtk_widget_set_tooltip_text(
                p_run,
                b_flatpak_missing
                    ? "Flatpak is not installed, and no supported package manager or privilege "
                      "helper is available to install it."
                    : "No supported installer is available on this machine.");
        }
        p_dialog->o_run_buttons.push_back(p_run);
        gtk_box_append(GTK_BOX(p_row), p_run);
        gtk_box_append(GTK_BOX(p_box), p_row);
    }
    if (o_application.b_installed) {
        gtk_box_append(GTK_BOX(p_box),
                       make_label("This program is already installed; the command is shown "
                                  "for reference.",
                                  true));
    }
    GtkWidget *p_close = gtk_button_new_with_label("Close");
    set_accessible_name(p_close, "Close install dialog for " + o_application.s_name);
    gtk_widget_set_halign(p_close, GTK_ALIGN_END);
    g_signal_connect_swapped(p_close, "clicked", G_CALLBACK(gtk_window_close), p_window);
    gtk_box_append(GTK_BOX(p_box), p_close);
    gtk_window_set_child(GTK_WINDOW(p_window), p_box);
    gtk_window_present(GTK_WINDOW(p_window));
    return p_dialog;
}

struct row_action_o {
    std::shared_ptr<chooser_state_o> p_state;
    catalog::ranked_application_o o_application;
    std::string s_action_id;
};

void on_open_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_action = static_cast<row_action_o *>(p_data);
    if (!p_action->o_application.o_desktop) {
        show_message(GTK_WINDOW(p_action->p_state->p_window), "Not installed",
                     p_action->o_application.s_name +
                         " is not installed. Use the Install button for the command.");
        return;
    }
    const launch::launch_result_o o_result = launch::launch_application(
        *p_action->o_application.o_desktop, p_action->p_state->o_identification.s_path);
    if (o_result.b_ok) {
        gtk_window_close(GTK_WINDOW(p_action->p_state->p_window));
    } else {
        show_message(GTK_WINDOW(p_action->p_state->p_window), "The application did not start",
                     o_result.s_message);
    }
}

void on_install_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_action = static_cast<row_action_o *>(p_data);
    if (nullptr != p_action->p_state->p_notebook && nullptr != p_action->p_state->p_actions_page &&
        4 == gtk_notebook_get_current_page(GTK_NOTEBOOK(p_action->p_state->p_notebook))) {
        p_action->p_state->b_install_from_actions = true;
        p_action->p_state->s_focus_action = p_action->s_action_id;
        p_action->p_state->s_focus_app =
            p_action->o_application.p_catalog ? p_action->o_application.p_catalog->s_id
                                              : p_action->o_application.s_identifier;
    } else {
        p_action->p_state->b_install_from_actions = false;
        p_action->p_state->s_focus_action.clear();
        p_action->p_state->s_focus_app.clear();
    }
    show_install_dialog(GTK_WINDOW(p_action->p_state->p_window), p_action->p_state,
                        p_action->o_application, &p_action->p_state->o_identification,
                        p_action->p_state->p_installed.get());
}

void free_row_action(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<row_action_o *>(p_data);
}

using about_rows_t = std::vector<std::pair<GtkWidget *, GtkWidget *>>;

struct about_probe_update_o {
    GtkWidget *p_link;
    GtkWidget *p_status;
    about::probe_result_o o_result;
};

gboolean on_about_probe_update(gpointer p_data) {
    auto *p_update = static_cast<about_probe_update_o *>(p_data);
    gtk_widget_set_sensitive(p_update->p_link, p_update->o_result.b_ok ? TRUE : FALSE);
    std::string s_text = p_update->o_result.b_ok ? "Available" : "No response";
    if (p_update->o_result.b_from_cache) {
        s_text += " (checked today)";
    }
    gtk_label_set_text(GTK_LABEL(p_update->p_status), s_text.c_str());
    set_accessible_name(p_update->p_status, "Link check: " + s_text);
    delete p_update;
    return G_SOURCE_REMOVE;
}

gboolean on_about_checks_done(gpointer p_data) {
    auto *p_rows = static_cast<about_rows_t *>(p_data);
    for (const auto &o_row : *p_rows) {
        g_object_unref(o_row.first);
        g_object_unref(o_row.second);
    }
    delete p_rows;
    return G_SOURCE_REMOVE;
}

void on_about_link_clicked(GtkButton *p_button, gpointer p_data);

struct link_click_o {
    std::string s_url;
    GtkWidget *p_link;
    GtkWidget *p_status;
};

void free_link_click(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<link_click_o *>(p_data);
}

void on_about_link_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_click = static_cast<link_click_o *>(p_data);
    about::open_uri(p_click->s_url);
}

struct about_holder_o {
    GtkWidget *p_holder;
    std::function<void()> fn_project;
};

void on_back_to_project(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_holder = static_cast<about_holder_o *>(p_data);
    if (p_holder->fn_project) {
        p_holder->fn_project();
    }
}

void free_about_holder(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<about_holder_o *>(p_data);
}

GtkWidget *build_project_about() {
    GtkWidget *p_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    GtkWidget *p_heading = make_label("Discover Applications…");
    add_css_class(p_heading, "filetype-title");
    gtk_box_append(GTK_BOX(p_box), p_heading);
    GtkWidget *p_version = make_label("Version " + std::string(version::version_string()) +
                                      " (build " +
                                      std::to_string(version::version_build_counter()) + ")");
    add_css_class(p_version, "filetype-dim");
    gtk_box_append(GTK_BOX(p_box), p_version);
    gtk_box_append(GTK_BOX(p_box),
                   make_label("A Desktop filetype discoverer. It identifies a file, explains "
                              "the evidence, and offers installed and installable applications.",
                              true));
    GtkWidget *p_section = make_label("Project");
    add_css_class(p_section, "filetype-section");
    gtk_box_append(GTK_BOX(p_box), p_section);
    for (const auto &o_pair : std::vector<std::pair<std::string, std::string>>{
             {"GitHub repository", PROJECT_REPOSITORY_URL},
             {"Project page on labs.bannister.us", PROJECT_PAGES_URL}}) {
        GtkWidget *p_link = gtk_link_button_new_with_label(o_pair.second.c_str(),
                                                           o_pair.first.c_str());
        gtk_widget_set_halign(p_link, GTK_ALIGN_START);
        gtk_box_append(GTK_BOX(p_box), p_link);
    }
    GtkWidget *p_hint = make_label(
        "Choose an application's About button to see its project, repository, documentation, "
        "package, and community pages here.",
        true);
    add_css_class(p_hint, "filetype-dim");
    gtk_box_append(GTK_BOX(p_box), p_hint);
    return p_box;
}

std::function<void()> g_fn_show_project;

GtkWidget *build_application_about(const catalog::ranked_application_o &o_application,
                                   std::shared_ptr<chooser_state_o> p_state) {
    GtkWidget *p_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *p_top = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *p_heading = make_label("About " + o_application.s_name, true);
    add_css_class(p_heading, "filetype-title");
    gtk_widget_set_hexpand(p_heading, TRUE);
    gtk_box_append(GTK_BOX(p_top), p_heading);
    GtkWidget *p_back = gtk_button_new_with_label("Project information");
    set_accessible_name(p_back, "Project information");
    auto *p_holder = new about_holder_o{p_state->p_about_holder, g_fn_show_project};
    g_signal_connect_data(G_OBJECT(p_back), "clicked", G_CALLBACK(on_back_to_project),
                          p_holder, free_about_holder, static_cast<GConnectFlags>(0));
    gtk_box_append(GTK_BOX(p_top), p_back);
    gtk_box_append(GTK_BOX(p_box), p_top);
    std::string s_purpose = o_application.s_purpose;
    if (!o_application.role_label().empty()) {
        s_purpose = o_application.role_label() + " · " + s_purpose;
    }
    GtkWidget *p_purpose = make_label(s_purpose, true);
    add_css_class(p_purpose, "filetype-dim");
    gtk_box_append(GTK_BOX(p_box), p_purpose);
    const std::vector<about::about_link_o> o_links = o_application.about_links();
    if (o_links.empty()) {
        gtk_box_append(GTK_BOX(p_box),
                       make_label("No candidate pages are recorded for this application."));
        return p_box;
    }
    about_rows_t o_rows;
    std::vector<std::string> o_urls;
    for (const auto &o_group : about::group_links(o_links)) {
        GtkWidget *p_category = make_label(o_group.first);
        add_css_class(p_category, "filetype-section");
        gtk_box_append(GTK_BOX(p_box), p_category);
        for (const about::about_link_o &o_link : o_group.second) {
            GtkWidget *p_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
            GtkWidget *p_link = gtk_button_new_with_label(
                (o_link.s_label.empty() ? about::link_label(o_link.s_url) : o_link.s_label)
                    .c_str());
            gtk_widget_set_halign(p_link, GTK_ALIGN_START);
            gtk_widget_set_hexpand(p_link, TRUE);
            gtk_widget_set_sensitive(p_link, FALSE);
            set_accessible_name(p_link, o_link.s_url);
            auto *p_click = new link_click_o{o_link.s_url, p_link, nullptr};
            g_signal_connect_data(G_OBJECT(p_link), "clicked", G_CALLBACK(on_about_link_clicked),
                                  p_click, free_link_click, static_cast<GConnectFlags>(0));
            GtkWidget *p_status = make_label("Checking…");
            gtk_widget_set_halign(p_status, GTK_ALIGN_END);
            add_css_class(p_status, "filetype-dim");
            gtk_widget_set_size_request(p_status, 170, -1);
            gtk_box_append(GTK_BOX(p_row), p_link);
            gtk_box_append(GTK_BOX(p_row), p_status);
            gtk_box_append(GTK_BOX(p_box), p_row);
            o_rows.emplace_back(p_link, p_status);
            o_urls.push_back(o_link.s_url);
        }
    }
    // The checks can outlive the page, so the widgets are held and released on
    // the main thread.
    for (const auto &o_row : o_rows) {
        g_object_ref(o_row.first);
        g_object_ref(o_row.second);
    }
    std::thread([o_urls, o_rows]() {
        about::check_about_urls(
            o_urls, 4.0, [&o_rows, &o_urls](const about::probe_result_o &o_result) {
                for (std::size_t u_index = 0; u_index < o_urls.size(); ++u_index) {
                    if (o_urls[u_index] == o_result.s_url) {
                        g_idle_add(on_about_probe_update,
                                   new about_probe_update_o{o_rows[u_index].first,
                                                            o_rows[u_index].second, o_result});
                        return;
                    }
                }
            });
        g_idle_add(on_about_checks_done, new about_rows_t(o_rows));
    }).detach();
    return p_box;
}

void select_page(chooser_state_o &o_state, int i_index) {
    if (nullptr != o_state.p_notebook) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(o_state.p_notebook), i_index);
    }
}

struct about_click_o {
    std::shared_ptr<chooser_state_o> p_state;
    catalog::ranked_application_o o_application;
};

void on_about_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_click = static_cast<about_click_o *>(p_data);
    GtkWidget *p_content = build_application_about(p_click->o_application, p_click->p_state);
    replace_child(p_click->p_state->p_about_holder, p_content);
    select_page(*p_click->p_state, 3);
}

void free_about_click(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<about_click_o *>(p_data);
}

std::string capability_evidence_text(const std::string &s_app_id,
                                     const std::string &s_mime,
                                     const std::string &s_action) {
    try {
        const catalog::capability_evidence_c o_evidence =
            catalog::capability_evidence_c::load();
        std::vector<const catalog::capability_evidence_record_o *> o_records;
        for (const auto &o_record : o_evidence.records) {
            if (o_record.o_claim.s_application == s_app_id &&
                o_record.o_claim.s_mime == s_mime && o_record.o_claim.s_action == s_action) {
                o_records.push_back(&o_record);
            }
        }
        if (o_records.empty()) {
            return "No evidence record is recorded for this operation. "
                   "This does not establish that the application lacks support.";
        }
        bool b_failed_check = false;
        std::string s_text;
        for (const auto *p_record : o_records) {
            if (p_record->o_verification && "failed" == p_record->o_verification->s_outcome) {
                b_failed_check = true;
            }
            if (!s_text.empty()) {
                s_text += "\n";
            }
            s_text += p_record->s_classification + ": " + p_record->s_summary;
            if (p_record->o_documentation) {
                s_text += "\n  Source: " + p_record->o_documentation->s_title + " — " +
                          p_record->o_documentation->s_publisher + " [" +
                          p_record->o_documentation->s_section + "] " +
                          (p_record->o_documentation->s_url.empty()
                               ? p_record->o_documentation->s_reference
                               : p_record->o_documentation->s_url);
            }
            if (p_record->o_verification) {
                s_text += "\n  Tested: " + p_record->o_verification->s_procedure + " on " +
                          p_record->o_verification->s_fixture + " — " +
                          p_record->o_verification->s_outcome + " (" +
                          p_record->o_verification->s_date + ", version " +
                          p_record->o_verification->s_software_version + ")";
            }
            s_text += "\n  Review: " + p_record->o_review.s_status + " " +
                      p_record->o_review.s_date;
            if (!p_record->o_limitations.empty()) {
                s_text += "\n  Limitation: " + p_record->o_limitations.front();
            }
            for (const std::string &s_item : p_record->o_review.o_unresolved_discrepancies) {
                s_text += "\n  Unresolved: " + s_item;
            }
        }
        if (b_failed_check && s_text.find("passed") == std::string::npos) {
            s_text = "A recorded check did not confirm support for this operation.\n" + s_text;
        }
        return s_text;
    } catch (...) {
        return "Evidence records are unavailable for this operation.";
    }
}

struct evidence_toggle_o {
    GtkWidget *p_button;
    GtkWidget *p_revealer;
    bool b_open = false;
};

void on_evidence_toggled(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_toggle = static_cast<evidence_toggle_o *>(p_data);
    if (nullptr == p_toggle) {
        return;
    }
    p_toggle->b_open = !p_toggle->b_open;
    gtk_button_set_label(GTK_BUTTON(p_toggle->p_button),
                         p_toggle->b_open ? "Hide evidence" : "Show evidence");
    gtk_revealer_set_reveal_child(GTK_REVEALER(p_toggle->p_revealer),
                                  p_toggle->b_open ? TRUE : FALSE);
    if (p_toggle->b_open) {
        gtk_widget_grab_focus(p_toggle->p_revealer);
    } else {
        gtk_widget_grab_focus(p_toggle->p_button);
    }
}

void free_evidence_toggle(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<evidence_toggle_o *>(p_data);
}

GtkWidget *build_application_row(GtkWidget *p_window, GtkWidget *p_parent,
                                 std::shared_ptr<chooser_state_o> p_state,
                                 const catalog::ranked_application_o &o_application,
                                 const catalog::capability_o *p_capability = nullptr) {
    GtkWidget *p_row = gtk_list_box_row_new();
    gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(p_row), TRUE);
    std::string s_row_summary = o_application.s_name;
    s_row_summary += o_application.b_installed
                         ? (o_application.b_usable ? ", installed" : ", installed but unavailable")
                         : ", available to install";
    if (p_capability) {
        s_row_summary += ", " + p_capability->label() +
                         ("import" == p_capability->s_support ? ", imports a copy" : ", native");
    }
    set_accessible_name(p_row, s_row_summary);
    GtkWidget *p_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
    set_margins(p_box, 8);
    if (o_application.b_installed && o_application.b_usable) {
        GtkWidget *p_button = gtk_button_new_with_label("Open");
        set_accessible_name(p_button, "Open " + o_application.s_name);
        add_css_class(p_button, "suggested-action");
        gtk_widget_set_size_request(p_button, 88, -1);
        auto *p_action = new row_action_o{p_state, o_application, ""};
        g_signal_connect_data(G_OBJECT(p_button), "clicked", G_CALLBACK(on_open_clicked),
                              p_action, free_row_action, static_cast<GConnectFlags>(0));
        gtk_box_append(GTK_BOX(p_box), p_button);
    } else if (o_application.b_installed) {
        GtkWidget *p_button = gtk_button_new_with_label("Installed");
        set_accessible_name(p_button,
                            o_application.s_name + " is installed but unavailable");
        gtk_widget_set_sensitive(p_button, FALSE);
        gtk_widget_set_size_request(p_button, 88, -1);
        gtk_box_append(GTK_BOX(p_box), p_button);
    } else if (o_application.p_catalog) {
        GtkWidget *p_button = gtk_button_new_with_label("Install…");
        set_accessible_name(p_button, "Install " + o_application.s_name);
        gtk_widget_set_size_request(p_button, 88, -1);
        auto *p_action = new row_action_o{p_state, o_application,
                                          p_capability ? p_capability->s_action : ""};
        g_signal_connect_data(G_OBJECT(p_button), "clicked", G_CALLBACK(on_install_clicked),
                              p_action, free_row_action, static_cast<GConnectFlags>(0));
        gtk_box_append(GTK_BOX(p_box), p_button);
    }
    std::string s_icon_name =
        o_application.o_desktop ? o_application.o_desktop->s_icon : "";
    if (s_icon_name.empty() && o_application.p_catalog) {
        s_icon_name = o_application.s_identifier;
    }
    GtkWidget *p_image = gtk_image_new_from_icon_name(
        s_icon_name.empty() ? "application-x-executable" : s_icon_name.c_str());
    gtk_image_set_pixel_size(GTK_IMAGE(p_image), 36);
    gtk_box_append(GTK_BOX(p_box), p_image);
    GtkWidget *p_text_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    gtk_widget_set_hexpand(p_text_box, TRUE);
    GtkWidget *p_name_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *p_name = make_label(o_application.s_name);
    add_css_class(p_name, "heading");
    gtk_box_append(GTK_BOX(p_name_row), p_name);
    if (!o_application.about_urls().empty()) {
        GtkWidget *p_about = gtk_button_new_with_label("About");
        set_accessible_name(p_about, "About " + o_application.s_name);
        add_css_class(p_about, "filetype-about");
        gtk_widget_set_valign(p_about, GTK_ALIGN_CENTER);
        auto *p_click = new about_click_o{p_state, o_application};
        g_signal_connect_data(G_OBJECT(p_about), "clicked", G_CALLBACK(on_about_clicked),
                              p_click, free_about_click, static_cast<GConnectFlags>(0));
        gtk_box_append(GTK_BOX(p_name_row), p_about);
    }
    if ("default" == o_application.s_match_kind) {
        gtk_box_append(GTK_BOX(p_name_row), make_badge("Default", "filetype-default"));
    }
    if (o_application.b_installed) {
        gtk_box_append(GTK_BOX(p_name_row), make_badge("Installed"));
    } else if (o_application.p_catalog) {
        std::string s_maturity = o_application.s_maturity;
        if (!s_maturity.empty()) {
            s_maturity[0] = static_cast<char>(
                std::toupper(static_cast<unsigned char>(s_maturity[0])));
        }
        gtk_box_append(GTK_BOX(p_name_row), make_badge(s_maturity));
    }
    if (p_capability) {
        const char *s_support = "import" == p_capability->s_support ? "Import" : "Native";
        gtk_box_append(GTK_BOX(p_name_row), make_badge(s_support, "filetype-role"));
    } else if (!o_application.role_label().empty()) {
        gtk_box_append(GTK_BOX(p_name_row),
                       make_badge(o_application.role_label(), "filetype-role"));
    }
    if ("cli" == o_application.s_kind || o_application.terminal()) {
        gtk_box_append(GTK_BOX(p_name_row), make_badge("Terminal", "filetype-cli"));
    }
    gtk_box_append(GTK_BOX(p_text_box), p_name_row);
    GtkWidget *p_purpose =
        make_label(p_capability ? p_capability->s_detail : o_application.s_purpose, true);
    add_css_class(p_purpose, "filetype-dim");
    gtk_box_append(GTK_BOX(p_text_box), p_purpose);
    std::vector<std::string> o_reasons;
    for (std::size_t u_index = 0; u_index < o_application.o_reasons.size() && 2 > u_index;
         ++u_index) {
        if (!o_application.o_reasons[u_index].empty()) {
            o_reasons.push_back(o_application.o_reasons[u_index]);
        }
    }
    if (!p_capability && !o_reasons.empty()) {
        GtkWidget *p_reason = make_label("Why: " + util::join(o_reasons, " · "), true);
        add_css_class(p_reason, "filetype-dim");
        gtk_box_append(GTK_BOX(p_text_box), p_reason);
    }
    if (p_capability) {
        const catalog::capability_actions_c o_actions =
            catalog::capability_actions_c::load();
        const catalog::capability_action_o *p_action =
            o_actions.get(p_capability->s_action);
        if (nullptr != p_action && !p_action->o_conversion_losses.empty()) {
            GtkWidget *p_loss =
                make_label("Potential loss: " + p_action->o_conversion_losses.front(), true);
            add_css_class(p_loss, "filetype-dim");
            gtk_box_append(GTK_BOX(p_text_box), p_loss);
        }
        if (o_application.p_catalog) {
            std::vector<std::string> o_missing;
            for (const std::string &s_command : discovery::required_commands(
                     *o_application.p_catalog, *p_capability, o_actions)) {
                if (util::find_in_path(s_command).empty()) {
                    o_missing.push_back(s_command);
                }
            }
            if (!o_missing.empty()) {
                GtkWidget *p_missing = make_label(
                    "Requires missing component: " + util::join(o_missing, ", "), true);
                add_css_class(p_missing, "filetype-warning");
                gtk_box_append(GTK_BOX(p_text_box), p_missing);
            }
            std::string s_readiness;
            if (o_application.b_installed) {
                s_readiness = o_missing.empty()
                                  ? "Installed and ready for this task"
                                  : "Installed, but this task needs another component";
            } else {
                s_readiness = "Available to install";
            }
            if ("import" == p_capability->s_support) {
                s_readiness += " · imports a copy";
            }
            GtkWidget *p_readiness = make_label(s_readiness, true);
            add_css_class(p_readiness, "filetype-dim");
            add_css_class(p_readiness, "filetype-row-status");
            gtk_box_append(GTK_BOX(p_text_box), p_readiness);
            const std::string s_evidence = capability_evidence_text(
                o_application.p_catalog->s_id, p_capability->s_mime, p_capability->s_action);
            const std::string s_button_label = "Show evidence";
            GtkWidget *p_evidence_button = gtk_button_new_with_label(s_button_label.c_str());
            set_accessible_name(p_evidence_button,
                                "Show evidence for " + o_application.s_name + " " +
                                    p_capability->label());
            gtk_widget_set_halign(p_evidence_button, GTK_ALIGN_START);
            GtkWidget *p_evidence_label = make_label(s_evidence, true);
            add_css_class(p_evidence_label, "filetype-dim");
            GtkWidget *p_revealer = gtk_revealer_new();
            gtk_revealer_set_transition_type(GTK_REVEALER(p_revealer),
                                             GTK_REVEALER_TRANSITION_TYPE_NONE);
            gtk_revealer_set_child(GTK_REVEALER(p_revealer), p_evidence_label);
            gtk_revealer_set_reveal_child(GTK_REVEALER(p_revealer), FALSE);
            auto *p_toggle = new evidence_toggle_o{p_evidence_button, p_revealer, false};
            g_signal_connect_data(G_OBJECT(p_evidence_button), "clicked",
                                  G_CALLBACK(on_evidence_toggled), p_toggle,
                                  free_evidence_toggle, static_cast<GConnectFlags>(0));
            gtk_box_append(GTK_BOX(p_text_box), p_evidence_button);
            gtk_box_append(GTK_BOX(p_text_box), p_revealer);
        }
    }
    gtk_box_append(GTK_BOX(p_box), p_text_box);
    gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(p_row), p_box);
    const std::string s_row_id =
        o_application.p_catalog ? o_application.p_catalog->s_id : o_application.s_identifier;
    g_object_set_data_full(G_OBJECT(p_row), "filetype-app-id", g_strdup(s_row_id.c_str()), g_free);
    (void)p_window;
    (void)p_parent;
    return p_row;
}

struct show_all_o {
    std::shared_ptr<chooser_state_o> p_state;
    GtkWidget *p_button;
    GtkWidget *p_page;
    std::vector<std::pair<GtkWidget *, std::vector<catalog::ranked_application_o>>> o_groups;
};

void on_show_all_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_show = static_cast<show_all_o *>(p_data);
    for (auto &o_group : p_show->o_groups) {
        GtkWidget *p_list = o_group.first;
        for (const catalog::ranked_application_o &o_application : o_group.second) {
            GtkWidget *p_row = build_application_row(
                p_show->p_state->p_window, p_show->p_state->p_window, p_show->p_state,
                o_application);
            gtk_list_box_append(GTK_LIST_BOX(p_list), p_row);
        }
        gtk_widget_set_visible(p_list, TRUE);
        if (GTK_IS_WIDGET(gtk_widget_get_parent(p_list))) {
            gtk_widget_set_visible(gtk_widget_get_parent(p_list), TRUE);
        }
    }
    gtk_box_remove(GTK_BOX(p_show->p_page), p_show->p_button);
}

void free_show_all(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<show_all_o *>(p_data);
}

void add_notice_widget(GtkWidget *p_container, const std::string &s_title,
                       const std::string &s_body) {
    GtkWidget *p_notice = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    add_css_class(p_notice, "filetype-warning");
    GtkWidget *p_title = make_label(s_title);
    add_css_class(p_title, "heading");
    gtk_box_append(GTK_BOX(p_notice), p_title);
    gtk_box_append(GTK_BOX(p_notice), make_label(s_body, true));
    set_accessible_name(p_notice, s_title + ". " + s_body);
    gtk_box_append(GTK_BOX(p_container), p_notice);
}

void populate_notices(const std::shared_ptr<chooser_state_o> &p_state,
                      const catalog::recommendation_o &o_rec) {
    GtkWidget *p_box = p_state->p_notice_box;
    if (nullptr == p_box) {
        return;
    }
    clear_box(p_box);
    const identify::identification_o &o_id = p_state->o_identification;
    bool b_any = false;
    if (o_rec.b_unhandled) {
        if (!o_rec.o_installed.empty()) {
            add_notice_widget(
                p_box, "Registered handlers are unavailable",
                "Applications are registered for this type, but none of their programs could be "
                "found. Install one of the suggestions below or choose another tool. The file is "
                "safe: nothing has been run or changed.");
        } else {
            add_notice_widget(
                p_box, "No installed application can open this file",
                "Choose an application below, or install one of the suggestions. The file is "
                "safe: nothing has been run or changed.");
        }
        b_any = true;
    }
    if (o_id.b_has_conflict) {
        add_notice_widget(p_box, "The name and the contents disagree",
                          o_id.o_conflict.s_explanation);
        b_any = true;
    }
    gtk_widget_set_visible(p_box, b_any ? TRUE : FALSE);
}

bool application_matches_target(const catalog::ranked_application_o &o_application,
                                const catalog::ranked_application_o &o_target) {
    if (!o_target.desktop_id().empty() &&
        o_application.desktop_id() == o_target.desktop_id()) {
        return true;
    }
    if (!o_target.s_identifier.empty() &&
        o_application.s_identifier == o_target.s_identifier) {
        return true;
    }
    if (o_target.p_catalog && o_application.p_catalog &&
        o_target.p_catalog->s_id == o_application.p_catalog->s_id) {
        return true;
    }
    if (!o_target.s_name.empty() &&
        util::to_lower(o_application.s_name) == util::to_lower(o_target.s_name)) {
        return true;
    }
    if (o_target.p_catalog && o_application.o_desktop) {
        auto o_flatpak = o_target.p_catalog->o_install.find("flatpak");
        if (o_flatpak != o_target.p_catalog->o_install.end() &&
            o_application.o_desktop->s_flatpak_id == o_flatpak->second) {
            return true;
        }
        if (!o_target.p_catalog->s_binary.empty() &&
            util::basename(o_application.o_desktop->s_executable) ==
                o_target.p_catalog->s_binary) {
            return true;
        }
    }
    return false;
}

void populate_installed_page(const std::shared_ptr<chooser_state_o> &p_state,
                             const catalog::recommendation_o &o_rec,
                             const catalog::ranked_application_o *p_focus) {
    GtkWidget *p_page = p_state->p_installed_page;
    if (nullptr == p_page) {
        return;
    }
    clear_box(p_page);
    p_state->p_installed_list = nullptr;
    p_state->p_focus_row = nullptr;
    if (!o_rec.o_installed.empty()) {
        gtk_box_append(GTK_BOX(p_page),
                       make_label("Applications already on this machine, ready to open the "
                                  "file. The desktop default is marked.",
                                  true));
        GtkWidget *p_list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(p_list), GTK_SELECTION_SINGLE);
        add_css_class(p_list, "boxed-list");
        for (const catalog::ranked_application_o &o_application : o_rec.o_installed) {
            GtkWidget *p_row = build_application_row(
                p_state->p_window, p_state->p_window, p_state, o_application);
            if (nullptr == p_state->p_focus_row && nullptr != p_focus &&
                application_matches_target(o_application, *p_focus)) {
                p_state->p_focus_row = p_row;
            }
            gtk_list_box_append(GTK_LIST_BOX(p_list), p_row);
        }
        p_state->p_installed_list = p_list;
        gtk_box_append(GTK_BOX(p_page), p_list);
    } else {
        GtkWidget *p_empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        add_css_class(p_empty, "filetype-empty");
        GtkWidget *p_title = make_label("No installed application handles this type");
        add_css_class(p_title, "filetype-section");
        gtk_box_append(GTK_BOX(p_empty), p_title);
        gtk_box_append(GTK_BOX(p_empty),
                       make_label("The Relevant tab lists applications that could be installed, "
                                  "or use Open as Text below.",
                                  true));
        set_accessible_name(p_empty, "No installed application handles this type");
        gtk_box_append(GTK_BOX(p_page), p_empty);
    }
}

void populate_relevant_page(const std::shared_ptr<chooser_state_o> &p_state,
                            const catalog::recommendation_o &o_rec) {
    GtkWidget *p_page = p_state->p_relevant_page;
    if (nullptr == p_page) {
        return;
    }
    clear_box(p_page);
    const identify::identification_o &o_id = p_state->o_identification;
    if (!o_rec.o_available.empty()) {
        gtk_box_append(GTK_BOX(p_page),
                       make_label("Ranked by how specifically each application handles this "
                                  "file, then by its role and usefulness, and grouped into "
                                  "open/edit tools and auxiliary tools.",
                                  true));
        const auto o_groups =
            catalog::group_available_applications(o_rec.o_available, o_id.s_category);
        std::size_t u_initial = 0;
        std::vector<std::pair<GtkWidget *, std::vector<catalog::ranked_application_o>>> o_more;
        for (const auto &o_group : o_groups) {
            GtkWidget *p_section = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
            GtkWidget *p_title = make_label(o_group.first);
            add_css_class(p_title, "filetype-section");
            gtk_box_append(GTK_BOX(p_section), p_title);
            GtkWidget *p_list = gtk_list_box_new();
            gtk_list_box_set_selection_mode(GTK_LIST_BOX(p_list), GTK_SELECTION_NONE);
            add_css_class(p_list, "boxed-list");
            bool b_visible = false;
            std::vector<catalog::ranked_application_o> o_extra;
            for (const catalog::ranked_application_o &o_application : o_group.second) {
                if (12 > u_initial) {
                    gtk_list_box_append(GTK_LIST_BOX(p_list),
                                        build_application_row(p_state->p_window,
                                                              p_state->p_window, p_state,
                                                              o_application));
                    ++u_initial;
                    b_visible = true;
                } else {
                    o_extra.push_back(o_application);
                }
            }
            gtk_widget_set_visible(p_section, b_visible ? TRUE : FALSE);
            gtk_box_append(GTK_BOX(p_section), p_list);
            gtk_box_append(GTK_BOX(p_page), p_section);
            if (!o_extra.empty()) {
                o_more.emplace_back(p_list, o_extra);
            }
        }
        if (12 < o_rec.o_available.size()) {
            const std::string s_label =
                "Show all " + std::to_string(o_rec.o_available.size()) + " suggestions";
            GtkWidget *p_more = gtk_button_new_with_label(s_label.c_str());
            set_accessible_name(p_more, s_label + " for " + o_id.name());
            gtk_widget_set_halign(p_more, GTK_ALIGN_START);
            auto *p_show = new show_all_o{p_state, p_more, p_page, o_more};
            g_signal_connect_data(G_OBJECT(p_more), "clicked", G_CALLBACK(on_show_all_clicked),
                                  p_show, free_show_all, static_cast<GConnectFlags>(0));
            gtk_box_append(GTK_BOX(p_page), p_more);
        }
    } else {
        GtkWidget *p_empty = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
        add_css_class(p_empty, "filetype-empty");
        GtkWidget *p_title = make_label("No catalog suggestion for this type");
        add_css_class(p_title, "filetype-section");
        gtk_box_append(GTK_BOX(p_empty), p_title);
        gtk_box_append(GTK_BOX(p_empty),
                       make_label("Inspect it, open it as text, or search the catalog from the "
                                  "command line.",
                                  true));
        set_accessible_name(p_empty, "No catalog suggestion for this type");
        gtk_box_append(GTK_BOX(p_page), p_empty);
    }
}

void apply_task_filter(const std::shared_ptr<chooser_state_o> &p_state) {
    if (nullptr == p_state || nullptr == p_state->p_actions_page) {
        return;
    }
    const std::string s_query =
        (p_state->p_task_search && GTK_IS_EDITABLE(p_state->p_task_search))
            ? util::to_lower(util::trim(gtk_editable_get_text(
                  GTK_EDITABLE(p_state->p_task_search))))
            : "";
    p_state->s_task_filter = s_query;
    bool b_any_visible = false;
    for (GtkWidget *p_child = gtk_widget_get_first_child(p_state->p_actions_page); p_child;
         p_child = gtk_widget_get_next_sibling(p_child)) {
        if (!GTK_IS_EXPANDER(p_child)) {
            continue;
        }
        const char *s_label = gtk_expander_get_label(GTK_EXPANDER(p_child));
        const std::string s_lower = util::to_lower(s_label ? s_label : "");
        const bool b_visible = s_query.empty() || s_lower.find(s_query) != std::string::npos;
        gtk_widget_set_visible(p_child, b_visible ? TRUE : FALSE);
        if (b_visible) {
            b_any_visible = true;
        }
    }
    if (nullptr != p_state->p_task_clear) {
        gtk_widget_set_visible(p_state->p_task_clear, s_query.empty() ? FALSE : TRUE);
    }
    if (nullptr != p_state->p_task_no_match) {
        gtk_widget_set_visible(p_state->p_task_no_match,
                               (!s_query.empty() && !b_any_visible) ? TRUE : FALSE);
    }
    if (nullptr != p_state->p_task_count) {
        int i_total = 0;
        int i_visible = 0;
        for (GtkWidget *p_child = gtk_widget_get_first_child(p_state->p_actions_page); p_child;
             p_child = gtk_widget_get_next_sibling(p_child)) {
            if (!GTK_IS_EXPANDER(p_child)) {
                continue;
            }
            ++i_total;
            if (gtk_widget_get_visible(p_child)) {
                ++i_visible;
            }
        }
        const std::string s_count =
            s_query.empty() ? (std::to_string(i_total) + " tasks")
                            : ("Showing " + std::to_string(i_visible) + " of " +
                               std::to_string(i_total) + " tasks");
        gtk_label_set_text(GTK_LABEL(p_state->p_task_count), s_count.c_str());
    }
}

void on_task_search_changed(GtkSearchEntry *p_entry, gpointer p_data) {
    (void)p_entry;
    auto *p_holder = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    if (nullptr != p_holder) {
        apply_task_filter(*p_holder);
    }
}

void on_task_clear_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_holder = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    if (nullptr == p_holder || nullptr == *p_holder ||
        nullptr == (*p_holder)->p_task_search) {
        return;
    }
    gtk_editable_set_text(GTK_EDITABLE((*p_holder)->p_task_search), "");
    apply_task_filter(*p_holder);
    gtk_widget_grab_focus((*p_holder)->p_task_search);
}

void free_state_holder_copy(gpointer p_data, GClosure *p_closure) {
    (void)p_closure;
    delete static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
}

void populate_actions_page(const std::shared_ptr<chooser_state_o> &p_state,
                           const catalog::action_groups_t &o_groups) {
    GtkWidget *p_page = p_state->p_actions_page;
    for (GtkWidget *p_child = gtk_widget_get_first_child(p_page); p_child;
         p_child = gtk_widget_get_next_sibling(p_child)) {
        if (GTK_IS_EXPANDER(p_child)) {
            const char *s_action_id = static_cast<const char *>(
                g_object_get_data(G_OBJECT(p_child), "filetype-action-id"));
            if (nullptr != s_action_id) {
                if (gtk_expander_get_expanded(GTK_EXPANDER(p_child))) {
                    p_state->o_expanded_tasks.insert(s_action_id);
                } else {
                    p_state->o_expanded_tasks.erase(s_action_id);
                }
            }
        }
    }
    clear_box(p_page);
    p_state->p_task_search = nullptr;
    p_state->p_task_clear = nullptr;
    p_state->p_task_no_match = nullptr;
    p_state->p_task_count = nullptr;
    if (o_groups.empty()) {
        gtk_box_append(GTK_BOX(p_page),
                       make_label("No catalog actions are available for this file."));
        return;
    }
    gtk_box_append(GTK_BOX(p_page), make_label("Choose a task to compare tools", false));
    gtk_box_append(GTK_BOX(p_page),
                   make_label("These suggestions come from the catalog. Features may vary by file "
                              "and application version. Open starts the application so you can "
                              "perform the task yourself.",
                              true));
    GtkWidget *p_search_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *p_search = gtk_search_entry_new();
    gtk_widget_set_hexpand(p_search, TRUE);
    gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(p_search),
                                          "Find a task");
    set_accessible_name(p_search, "Find a task");
    gtk_widget_set_tooltip_text(p_search, "Filter tasks by name (Ctrl+F)");
    gtk_editable_set_text(GTK_EDITABLE(p_search), p_state->s_task_filter.c_str());
    p_state->p_task_search = p_search;
    g_signal_connect_data(
        G_OBJECT(p_search), "search-changed", G_CALLBACK(on_task_search_changed),
        new std::shared_ptr<chooser_state_o>(p_state), free_state_holder_copy,
        static_cast<GConnectFlags>(0));
    gtk_box_append(GTK_BOX(p_search_row), p_search);
    GtkWidget *p_clear = gtk_button_new_with_label("Clear search");
    set_accessible_name(p_clear, "Clear task search");
    p_state->p_task_clear = p_clear;
    g_signal_connect_data(
        G_OBJECT(p_clear), "clicked", G_CALLBACK(on_task_clear_clicked),
        new std::shared_ptr<chooser_state_o>(p_state), free_state_holder_copy,
        static_cast<GConnectFlags>(0));
    gtk_box_append(GTK_BOX(p_search_row), p_clear);
    gtk_box_append(GTK_BOX(p_page), p_search_row);
    GtkWidget *p_count = make_label("");
    add_css_class(p_count, "filetype-dim");
    p_state->p_task_count = p_count;
    gtk_box_append(GTK_BOX(p_page), p_count);
    GtkWidget *p_no_match = make_label("No task matches the search. Clear the search to see every "
                                       "task again.",
                                       true);
    add_css_class(p_no_match, "filetype-empty");
    p_state->p_task_no_match = p_no_match;
    gtk_box_append(GTK_BOX(p_page), p_no_match);
    std::map<std::string, std::string> o_labels_by_id;
    for (const auto &o_group : o_groups) {
        o_labels_by_id[o_group.first] = o_group.second.front().o_capability.label();
    }
    std::map<std::string, const catalog::action_matches_t *> o_by_label;
    for (const auto &o_group : o_groups) {
        std::string s_label_key = o_group.second.front().o_capability.label() + "\n" + o_group.first;
        o_by_label.emplace(s_label_key, &o_group.second);
    }
    for (const auto &[s_label_key, p_tools] : o_by_label) {
        const std::string s_id = s_label_key.substr(s_label_key.find('\n') + 1);
        const std::string &s_label = o_labels_by_id[s_id];
        GtkWidget *p_expander = gtk_expander_new(s_label.c_str());
        set_accessible_name(p_expander, s_label + ", " + std::to_string(p_tools->size()) + " tools");
        gtk_widget_set_tooltip_text(p_expander, (std::to_string(p_tools->size()) +
                                                 " tool(s) for this task").c_str());
        g_object_set_data_full(G_OBJECT(p_expander), "filetype-action-id",
                               g_strdup(s_id.c_str()), g_free);
        GtkWidget *p_list = gtk_list_box_new();
        gtk_list_box_set_selection_mode(GTK_LIST_BOX(p_list), GTK_SELECTION_NONE);
        add_css_class(p_list, "boxed-list");
        for (const auto &o_tool : *p_tools) {
            gtk_list_box_append(GTK_LIST_BOX(p_list),
                                build_application_row(p_state->p_window, p_state->p_window, p_state,
                                                      o_tool.o_application, &o_tool.o_capability));
        }
        gtk_expander_set_child(GTK_EXPANDER(p_expander), p_list);
        gtk_expander_set_expanded(GTK_EXPANDER(p_expander),
                                  0 < p_state->o_expanded_tasks.count(s_id));
        gtk_box_append(GTK_BOX(p_page), p_expander);
    }
    apply_task_filter(p_state);
}

void focus_installed_application(const std::shared_ptr<chooser_state_o> &p_state) {
    if (nullptr == p_state || nullptr == p_state->p_window ||
        !GTK_IS_WINDOW(p_state->p_window) || nullptr == p_state->p_installed_list ||
        !GTK_IS_LIST_BOX(p_state->p_installed_list) || nullptr == p_state->p_focus_row ||
        !GTK_IS_LIST_BOX_ROW(p_state->p_focus_row)) {
        return;
    }
    select_page(*p_state, 0);
    gtk_list_box_select_row(GTK_LIST_BOX(p_state->p_installed_list),
                            GTK_LIST_BOX_ROW(p_state->p_focus_row));
    gtk_widget_grab_focus(p_state->p_focus_row);
}

void refresh_chooser_views(const std::shared_ptr<chooser_state_o> &p_state,
                           const catalog::ranked_application_o &o_target, bool b_focus) {
    if (nullptr == p_state || nullptr == p_state->p_window ||
        !GTK_IS_WINDOW(p_state->p_window) || nullptr == p_state->p_installed_page ||
        nullptr == p_state->p_relevant_page) {
        return;
    }
    try {
        p_state->p_installed = std::make_unique<desktop::application_index_c>(p_state->o_index);
        const catalog::application_catalog_c o_catalog = catalog::application_catalog_c::load();
        p_state->o_recommendation = catalog::recommend(
            p_state->o_identification, *p_state->p_installed, o_catalog, p_state->o_index);
    } catch (...) {
        return;
    }
    const bool b_from_actions = p_state->b_install_from_actions;
    if (b_focus && !b_from_actions) {
        select_page(*p_state, 0);
    }
    populate_notices(p_state, p_state->o_recommendation);
    populate_installed_page(p_state, p_state->o_recommendation, b_focus ? &o_target : nullptr);
    populate_relevant_page(p_state, p_state->o_recommendation);
    if (p_state->p_actions_page) {
        populate_actions_page(p_state, p_state->o_recommendation.actions());
    }
    if (b_from_actions) {
        focus_actions_target(p_state);
    } else if (b_focus) {
        focus_installed_application(p_state);
    }
}

bool self_test_view_refresh(const std::shared_ptr<chooser_state_o> &p_state) {
    if (nullptr == p_state) {
        return false;
    }
    if (p_state->o_recommendation.o_installed.empty()) {
        return true;
    }
    const catalog::ranked_application_o o_target = p_state->o_recommendation.o_installed[0];
    select_page(*p_state, 1);
    refresh_chooser_views(p_state, o_target, true);
    if (nullptr == p_state->p_focus_row || nullptr == p_state->p_installed_list ||
        nullptr == p_state->p_notebook || !GTK_IS_LIST_BOX_ROW(p_state->p_focus_row)) {
        return false;
    }
    const GtkListBoxRow *p_selected = gtk_list_box_get_selected_row(
        GTK_LIST_BOX(p_state->p_installed_list));
    return p_selected == GTK_LIST_BOX_ROW(p_state->p_focus_row) &&
           0 == gtk_notebook_get_current_page(GTK_NOTEBOOK(p_state->p_notebook)) &&
           gtk_window_get_focus(GTK_WINDOW(p_state->p_window)) == p_state->p_focus_row;
}

gboolean on_self_test_refresh(gpointer p_data) {
    auto *p_holder = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    if (self_test_view_refresh(*p_holder)) {
        std::cerr << "filetype: chooser view refresh ok\n";
    } else {
        std::cerr << "filetype: chooser view refresh failed\n";
    }
    if (GtkWidget *p_page = (*p_holder)->p_actions_page) {
        for (auto *p_child = gtk_widget_get_first_child(p_page); p_child;
             p_child = gtk_widget_get_next_sibling(p_child)) {
            if (!GTK_IS_EXPANDER(p_child)) {
                continue;
            }
            auto *p_expander = GTK_EXPANDER(p_child);
            gtk_expander_set_expanded(p_expander, TRUE);
            auto *p_list = GTK_LIST_BOX(gtk_expander_get_child(p_expander));
            int i_rows = 0;
            while (gtk_list_box_get_row_at_index(p_list, i_rows)) {
                ++i_rows;
            }
            std::cerr << "filetype: chooser action: " << gtk_expander_get_label(p_expander) << " ("
                      << i_rows << ")\n";
            gtk_expander_set_expanded(p_expander, FALSE);
        }
        bool b_search_ok = nullptr != (*p_holder)->p_task_search &&
                           nullptr != (*p_holder)->p_task_clear;
        if (b_search_ok) {
            for (auto *p_child = gtk_widget_get_first_child(p_page); p_child;
                 p_child = gtk_widget_get_next_sibling(p_child)) {
                if (GTK_IS_EXPANDER(p_child)) {
                    gtk_expander_set_expanded(GTK_EXPANDER(p_child), TRUE);
                    break;
                }
            }
            gtk_editable_set_text(GTK_EDITABLE((*p_holder)->p_task_search), "notes");
            apply_task_filter(*p_holder);
            int i_visible = 0;
            bool b_notes_only = true;
            for (auto *p_child = gtk_widget_get_first_child(p_page); p_child;
                 p_child = gtk_widget_get_next_sibling(p_child)) {
                if (GTK_IS_EXPANDER(p_child) && gtk_widget_get_visible(p_child)) {
                    ++i_visible;
                    const std::string s_label = gtk_expander_get_label(GTK_EXPANDER(p_child));
                    if (s_label.find("notes") == std::string::npos) {
                        b_notes_only = false;
                    }
                }
            }
            b_search_ok = b_notes_only && 1 == i_visible;
            gtk_editable_set_text(GTK_EDITABLE((*p_holder)->p_task_search), "zzz-no-match");
            apply_task_filter(*p_holder);
            b_search_ok = b_search_ok && gtk_widget_get_visible((*p_holder)->p_task_clear) &&
                          gtk_widget_get_visible((*p_holder)->p_task_no_match);
            gtk_editable_set_text(GTK_EDITABLE((*p_holder)->p_task_search), "");
            apply_task_filter(*p_holder);
            int i_visible_after = 0;
            for (auto *p_child = gtk_widget_get_first_child(p_page); p_child;
                 p_child = gtk_widget_get_next_sibling(p_child)) {
                if (GTK_IS_EXPANDER(p_child) && gtk_widget_get_visible(p_child)) {
                    ++i_visible_after;
                }
            }
            b_search_ok = b_search_ok && 2 <= i_visible_after &&
                          std::string(gtk_editable_get_text(
                              GTK_EDITABLE((*p_holder)->p_task_search))).empty();
        }
        if (b_search_ok) {
            std::cerr << "filetype: chooser task search ok\n";
        } else {
            std::cerr << "filetype: chooser task search failed\n";
        }
    }
    const std::string s_evidence =
        capability_evidence_text("poppler-utils", "application/pdf", "extract-text");
    const std::string s_missing =
        capability_evidence_text("missing.tool", "application/pdf", "extract-text");
    if (s_evidence.find("Source:") != std::string::npos &&
        s_missing.find("No evidence record") != std::string::npos) {
        std::cerr << "filetype: chooser evidence ok\n";
    } else {
        std::cerr << "filetype: chooser evidence failed\n";
    }
    return G_SOURCE_REMOVE;
}

bool self_test_install_worker(const std::shared_ptr<chooser_state_o> &p_state) {
    if (nullptr == p_state || nullptr == p_state->p_installed ||
        nullptr == p_state->p_window) {
        return false;
    }
    const std::map<std::string, std::string> o_command = {
        {"method", "flatpak"}, {"package", "md.example.SelfTest"}};
    const std::vector<std::vector<std::vector<std::string>>> o_attempts =
        catalog::install_argv_attempts(o_command);
    if (o_attempts.empty()) {
        return false;
    }
    auto p_dialog = std::make_shared<install_dialog_o>();
    p_dialog->p_state = p_state;
    p_dialog->o_index = p_state->o_index;
    p_dialog->o_identification = p_state->o_identification;
    p_dialog->b_has_identification = true;
    p_dialog->o_application.s_identifier = "md.example.SelfTest";
    p_dialog->o_application.s_name = "Self Test Flatpak";
    p_dialog->p_installed_before = std::make_unique<desktop::application_index_c>(
        p_state->p_installed->types(), p_state->p_installed->entries(),
        p_state->p_installed->defaults(), p_state->p_installed->use_gio());
    GtkTextBuffer *p_buffer = gtk_text_buffer_new(nullptr);
    p_dialog->p_buffer = p_buffer;
    output_writer_init(p_dialog->o_output_writer, p_buffer);
    p_dialog->p_status = GTK_WIDGET(g_object_ref_sink(gtk_label_new("")));
    p_dialog->p_summary_box =
        GTK_WIDGET(g_object_ref_sink(gtk_box_new(GTK_ORIENTATION_VERTICAL, 4)));
    run_install_worker(p_dialog, o_attempts);
    pump_main_context(30);
    GtkTextIter o_start;
    GtkTextIter o_end;
    gtk_text_buffer_get_bounds(p_buffer, &o_start, &o_end);
    gchar *p_text = gtk_text_buffer_get_text(p_buffer, &o_start, &o_end, FALSE);
    const std::string s_text = (nullptr == p_text) ? "" : p_text;
    g_free(p_text);
    const char *p_status = gtk_label_get_text(GTK_LABEL(p_dialog->p_status));
    const std::string s_status = (nullptr == p_status) ? "" : p_status;
    const bool b_ok =
        nullptr != p_state->p_focus_row && nullptr != p_state->p_installed_list &&
        GTK_IS_LIST_BOX_ROW(p_state->p_focus_row) &&
        gtk_list_box_get_selected_row(GTK_LIST_BOX(p_state->p_installed_list)) ==
            GTK_LIST_BOX_ROW(p_state->p_focus_row) &&
        0 == gtk_notebook_get_current_page(GTK_NOTEBOOK(p_state->p_notebook)) &&
        gtk_window_get_focus(GTK_WINDOW(p_state->p_window)) == p_state->p_focus_row &&
        std::string::npos != s_text.find("$ flatpak remote-add") &&
        std::string::npos != s_text.find("Installation complete.") &&
        std::string::npos != s_status.find("Finished with exit code 0");
    g_object_unref(p_dialog->p_status);
    g_object_unref(p_dialog->p_summary_box);
    g_object_unref(p_buffer);
    return b_ok;
}

bool self_test_install_failure(const std::shared_ptr<chooser_state_o> &p_state) {
    if (nullptr == p_state || nullptr == p_state->p_installed ||
        nullptr == p_state->p_window) {
        return false;
    }
    const std::vector<std::vector<std::vector<std::string>>> o_attempts = {
        {{"/bin/sh", "-c", "printf 'install failed\\n'; exit 3"}}};
    auto p_dialog = std::make_shared<install_dialog_o>();
    p_dialog->p_state = p_state;
    p_dialog->o_index = p_state->o_index;
    p_dialog->o_identification = p_state->o_identification;
    p_dialog->b_has_identification = true;
    p_dialog->o_application.s_identifier = "md.example.SelfTestFailure";
    p_dialog->o_application.s_name = "Self Test Failure";
    p_dialog->p_installed_before = std::make_unique<desktop::application_index_c>(
        p_state->p_installed->types(), p_state->p_installed->entries(),
        p_state->p_installed->defaults(), p_state->p_installed->use_gio());
    GtkTextBuffer *p_buffer = gtk_text_buffer_new(nullptr);
    p_dialog->p_buffer = p_buffer;
    output_writer_init(p_dialog->o_output_writer, p_buffer);
    p_dialog->p_status = GTK_WIDGET(g_object_ref_sink(gtk_label_new("")));
    p_dialog->p_summary_box =
        GTK_WIDGET(g_object_ref_sink(gtk_box_new(GTK_ORIENTATION_VERTICAL, 4)));
    run_install_worker(p_dialog, o_attempts);
    pump_main_context(30);
    GtkTextIter o_start;
    GtkTextIter o_end;
    gtk_text_buffer_get_bounds(p_buffer, &o_start, &o_end);
    gchar *p_text = gtk_text_buffer_get_text(p_buffer, &o_start, &o_end, FALSE);
    const std::string s_text = (nullptr == p_text) ? "" : p_text;
    g_free(p_text);
    const char *p_status = gtk_label_get_text(GTK_LABEL(p_dialog->p_status));
    const std::string s_status = (nullptr == p_status) ? "" : p_status;
    const bool b_ok =
        nullptr == p_state->p_focus_row &&
        std::string::npos != s_text.find("install failed") &&
        std::string::npos != s_status.find("Finished with exit code 3") &&
        nullptr != gtk_widget_get_first_child(p_dialog->p_summary_box);
    g_object_unref(p_dialog->p_status);
    g_object_unref(p_dialog->p_summary_box);
    g_object_unref(p_buffer);
    return b_ok;
}

bool self_test_install_spawn_failure(const std::shared_ptr<chooser_state_o> &p_state) {
    if (nullptr == p_state || nullptr == p_state->p_installed ||
        nullptr == p_state->p_window) {
        return false;
    }
    const std::vector<std::vector<std::vector<std::string>>> o_attempts = {
        {{"/nonexistent/filetype-install-test"}}};
    auto p_dialog = std::make_shared<install_dialog_o>();
    p_dialog->p_state = p_state;
    p_dialog->o_index = p_state->o_index;
    p_dialog->o_identification = p_state->o_identification;
    p_dialog->b_has_identification = true;
    p_dialog->o_application.s_identifier = "md.example.SelfTestSpawnFailure";
    p_dialog->o_application.s_name = "Self Test Spawn Failure";
    p_dialog->p_installed_before = std::make_unique<desktop::application_index_c>(
        p_state->p_installed->types(), p_state->p_installed->entries(),
        p_state->p_installed->defaults(), p_state->p_installed->use_gio());
    GtkTextBuffer *p_buffer = gtk_text_buffer_new(nullptr);
    p_dialog->p_buffer = p_buffer;
    output_writer_init(p_dialog->o_output_writer, p_buffer);
    p_dialog->p_status = GTK_WIDGET(g_object_ref_sink(gtk_label_new("")));
    p_dialog->p_summary_box =
        GTK_WIDGET(g_object_ref_sink(gtk_box_new(GTK_ORIENTATION_VERTICAL, 4)));
    run_install_worker(p_dialog, o_attempts);
    pump_main_context(30);
    GtkTextIter o_start;
    GtkTextIter o_end;
    gtk_text_buffer_get_bounds(p_buffer, &o_start, &o_end);
    gchar *p_text = gtk_text_buffer_get_text(p_buffer, &o_start, &o_end, FALSE);
    const std::string s_text = (nullptr == p_text) ? "" : p_text;
    g_free(p_text);
    const char *p_status = gtk_label_get_text(GTK_LABEL(p_dialog->p_status));
    const std::string s_status = (nullptr == p_status) ? "" : p_status;
    const bool b_ok =
        nullptr == p_state->p_focus_row &&
        std::string::npos != s_text.find("/nonexistent/filetype-install-test") &&
        std::string::npos != s_status.find("Could not start the installer") &&
        nullptr != gtk_widget_get_first_child(p_dialog->p_summary_box);
    g_object_unref(p_dialog->p_status);
    g_object_unref(p_dialog->p_summary_box);
    g_object_unref(p_buffer);
    return b_ok;
}

bool self_test_install_closed(const std::shared_ptr<chooser_state_o> &p_state) {
    if (nullptr == p_state || nullptr == p_state->p_installed ||
        nullptr == p_state->p_window) {
        return false;
    }
    catalog::ranked_application_o o_application;
    o_application.s_identifier = "md.example.SelfTestClosed";
    o_application.s_name = "Self Test Closed";
    const std::vector<std::vector<std::vector<std::string>>> o_attempts = {
        {{"/bin/sh", "-c", "printf 'installed\\n'"}}};
    for (const bool b_close_first : {true, false}) {
        const desktop::application_index_c *p_before = p_state->p_installed.get();
        const auto p_dialog =
            show_install_dialog(GTK_WINDOW(p_state->p_window), p_state, o_application,
                                &p_state->o_identification, p_state->p_installed.get());
        pump_main_context(5);
        GtkWindow *p_window = GTK_WINDOW(p_dialog->p_window);
        if (b_close_first) {
            gtk_window_destroy(p_window);
            pump_main_context(5);
        }
        run_install_worker(p_dialog, o_attempts);
        if (!b_close_first) {
            gtk_window_destroy(p_window);
        }
        pump_main_context(30);
        if (nullptr != p_dialog->p_window || nullptr != p_dialog->p_buffer ||
            p_before == p_state->p_installed.get()) {
            return false;
        }
    }
    return true;
}

bool self_test_about_closed(const std::shared_ptr<chooser_state_o> &p_state) {
    catalog::ranked_application_o o_application;
    o_application.s_name = "Self Test About";
    o_application.p_catalog = std::make_shared<catalog::catalog_application_o>();
    o_application.p_catalog->s_homepage = "http://127.0.0.1:1/";
    GtkWidget *p_page = GTK_WIDGET(
        g_object_ref_sink(build_application_about(o_application, p_state)));
    GtkWidget *p_row = gtk_widget_get_last_child(p_page);
    GtkWidget *p_link = gtk_widget_get_first_child(p_row);
    GtkWidget *p_status = gtk_widget_get_last_child(p_row);
    g_object_add_weak_pointer(G_OBJECT(p_link), reinterpret_cast<gpointer *>(&p_link));
    g_object_add_weak_pointer(G_OBJECT(p_status), reinterpret_cast<gpointer *>(&p_status));
    g_object_unref(p_page);
    const bool b_held = nullptr != p_link && nullptr != p_status;
    for (int i_wait = 0; i_wait < 5000 && (nullptr != p_link || nullptr != p_status);
         ++i_wait) {
        pump_main_context(1);
    }
    return b_held && nullptr == p_link && nullptr == p_status;
}

gboolean on_self_test_install(gpointer p_data) {
    auto *p_holder = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    if (self_test_install_worker(*p_holder)) {
        std::cerr << "filetype: chooser install worker ok\n";
    } else {
        std::cerr << "filetype: chooser install worker failed\n";
    }
    if (self_test_install_failure(*p_holder)) {
        std::cerr << "filetype: chooser install failure ok\n";
    } else {
        std::cerr << "filetype: chooser install failure failed\n";
    }
    if (self_test_install_spawn_failure(*p_holder)) {
        std::cerr << "filetype: chooser install spawn failure ok\n";
    } else {
        std::cerr << "filetype: chooser install spawn failure failed\n";
    }
    if (self_test_install_closed(*p_holder)) {
        std::cerr << "filetype: chooser install closed ok\n";
    } else {
        std::cerr << "filetype: chooser install closed failed\n";
    }
    if (self_test_about_closed(*p_holder)) {
        std::cerr << "filetype: chooser about closed ok\n";
    } else {
        std::cerr << "filetype: chooser about closed failed\n";
    }
    return G_SOURCE_REMOVE;
}

void on_as_text_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_state = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    const launch::launch_result_o o_result = launch::open_as_text(
        (*p_state)->o_identification.s_path, (*p_state)->p_installed.get());
    if (o_result.b_ok) {
        gtk_window_close(GTK_WINDOW((*p_state)->p_window));
    } else {
        show_message(GTK_WINDOW((*p_state)->p_window), "The file could not be opened as text",
                     o_result.s_message);
    }
}

void on_reveal_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_state = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    const launch::launch_result_o o_result =
        launch::reveal_in_file_manager((*p_state)->o_identification.s_path);
    if (!o_result.b_ok) {
        show_message(GTK_WINDOW((*p_state)->p_window), "The file manager did not start",
                     o_result.s_message);
    }
}

void on_close_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_state = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    gtk_window_close(GTK_WINDOW((*p_state)->p_window));
}

void on_default_clicked(GtkButton *p_button, gpointer p_data) {
    (void)p_button;
    auto *p_state = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    const launch::launch_result_o o_result =
        launch::open_default((*p_state)->o_identification.s_path);
    if (!o_result.b_ok) {
        show_message(GTK_WINDOW((*p_state)->p_window), "The default application did not start",
                     o_result.s_message);
    }
}

gboolean on_key_pressed(GtkEventControllerKey *p_controller, guint u_keyval, guint u_keycode,
                        GdkModifierType o_state, gpointer p_data) {
    (void)p_controller;
    (void)u_keycode;
    auto *p_chooser = static_cast<chooser_state_o *>(p_data);
    if (GDK_KEY_Escape == u_keyval) {
        gtk_window_close(GTK_WINDOW(p_chooser->p_window));
        return TRUE;
    }
    if ((o_state & GDK_CONTROL_MASK) && (GDK_KEY_f == u_keyval || GDK_KEY_F == u_keyval) &&
        nullptr != p_chooser->p_task_search && nullptr != p_chooser->p_notebook) {
        gtk_notebook_set_current_page(GTK_NOTEBOOK(p_chooser->p_notebook), 4);
        gtk_widget_grab_focus(p_chooser->p_task_search);
        return TRUE;
    }
    return FALSE;
}

void free_state_holder(gpointer p_data) {
    auto *p_holder = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
    if (nullptr != p_holder && nullptr != *p_holder) {
        chooser_state_o &o_state = **p_holder;
        o_state.p_window = nullptr;
        o_state.p_notebook = nullptr;
        o_state.p_about_holder = nullptr;
        o_state.p_installed_page = nullptr;
        o_state.p_relevant_page = nullptr;
        o_state.p_actions_page = nullptr;
        o_state.p_notice_box = nullptr;
        o_state.p_installed_list = nullptr;
        o_state.p_focus_row = nullptr;
        o_state.p_task_search = nullptr;
        o_state.p_task_clear = nullptr;
        o_state.p_task_no_match = nullptr;
        o_state.p_task_count = nullptr;
        o_state.p_header_title = nullptr;
    }
    delete p_holder;
}

void delete_state_copy(gpointer p_data) {
    delete static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
}

void configure_css() {
    GdkDisplay *p_display = gdk_display_get_default();
    if (nullptr == p_display) {
        return;
    }
    GtkCssProvider *p_provider = gtk_css_provider_new();
    const char *s_css =
        ".filetype-card { padding: 18px; border-radius: 14px; background: alpha(currentColor, 0.055); border: 1px solid alpha(currentColor, 0.10); }\n"
        ".filetype-dim { opacity: 0.74; font-size: 0.94em; }\n"
        ".filetype-badge { padding: 2px 9px; border-radius: 999px; background: alpha(currentColor, 0.10); font-size: 0.84em; }\n"
        ".filetype-default { background: alpha(#2ec27e, 0.22); }\n"
        ".filetype-role { background: alpha(#3584e4, 0.18); }\n"
        ".filetype-clue { background: alpha(#3584e4, 0.14); padding: 3px 10px; border-radius: 999px; font-size: 0.85em; }\n"
        ".filetype-cli { background: alpha(#9141ac, 0.18); }\n"
        ".filetype-warning { padding: 12px 14px; border-radius: 10px; background: alpha(#e5a50a, 0.18); border: 1px solid alpha(#e5a50a, 0.35); }\n"
        ".filetype-empty { padding: 18px; border-radius: 12px; background: alpha(currentColor, 0.04); border: 1px dashed alpha(currentColor, 0.20); }\n"
        ".filetype-mono { font-family: monospace; font-size: 0.9em; }\n"
        ".filetype-about { font-size: 0.9em; color: #3584e4; text-decoration: underline; padding: 0; min-height: 0; }\n"
        ".filetype-title { font-size: 1.35em; font-weight: bold; }\n"
        ".filetype-section { font-weight: bold; margin-top: 8px; }\n"
        ".filetype-header-title { font-weight: bold; }\n"
        ".filetype-header-subtitle { opacity: 0.70; font-size: 0.86em; }\n"
        ".filetype-row-status { font-size: 0.88em; }\n"
        ".filetype-output { border: 1px solid alpha(currentColor, 0.14); border-radius: 8px; }\n"
        ".filetype-list { border-radius: 10px; }\n"
        "notebook tab { padding: 7px 12px; }\n"
        "notebook > stack { margin-top: 6px; }\n"
        "button { min-height: 28px; }\n";
    gtk_css_provider_load_from_string(p_provider, s_css);
    gtk_style_context_add_provider_for_display(p_display, GTK_STYLE_PROVIDER(p_provider),
                                                GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(p_provider);
}

void add_detail_row(GtkWidget *p_grid, int i_row, const std::string &s_label,
                    const std::string &s_value, bool b_mono = false) {
    GtkWidget *p_label = make_label(s_label);
    add_css_class(p_label, "filetype-dim");
    gtk_grid_attach(GTK_GRID(p_grid), p_label, 0, i_row, 1, 1);
    GtkWidget *p_value = make_label(s_value, true);
    gtk_label_set_selectable(GTK_LABEL(p_value), TRUE);
    if (b_mono) {
        add_css_class(p_value, "filetype-mono");
    }
    gtk_grid_attach(GTK_GRID(p_grid), p_value, 1, i_row, 1, 1);
}

void configure_quit_action(GtkApplication *p_application) {
    GSimpleAction *p_action = g_simple_action_new("quit", nullptr);
    g_signal_connect_swapped(p_action, "activate", G_CALLBACK(g_application_quit),
                             p_application);
    g_action_map_add_action(G_ACTION_MAP(p_application), G_ACTION(p_action));
    g_object_unref(p_action);
    const char *s_accels[] = {"<Primary>q", nullptr};
    gtk_application_set_accels_for_action(p_application, "app.quit", s_accels);
}

GtkWidget *build_window(GtkApplication *p_application, std::shared_ptr<chooser_state_o> p_state,
                        bool b_self_test) {
    configure_css();
    GtkWidget *p_window = gtk_application_window_new(p_application);
    p_state->p_window = p_window;
    gtk_window_set_default_size(GTK_WINDOW(p_window), 900, 720);
    gtk_widget_set_size_request(p_window, 640, 480);
    gtk_window_set_title(GTK_WINDOW(p_window),
                         ("Discover Applications — " + p_state->o_identification.name()).c_str());
    gtk_window_set_icon_name(GTK_WINDOW(p_window), paths::HANDLER_ICON_NAME);
#ifdef GDK_WINDOWING_WAYLAND
    if (GDK_IS_WAYLAND_DISPLAY(gdk_display_get_default())) {
        gtk_widget_realize(p_window);
        GdkSurface *p_surface = gtk_native_get_surface(GTK_NATIVE(p_window));
        if (nullptr != p_surface && GDK_IS_WAYLAND_TOPLEVEL(p_surface)) {
            gdk_wayland_toplevel_set_application_id(GDK_TOPLEVEL(p_surface),
                                                    "filetype-handler");
        }
    }
#endif
    auto *p_holder = new std::shared_ptr<chooser_state_o>(p_state);
    g_object_set_data_full(G_OBJECT(p_window), "filetype-state", p_holder, free_state_holder);
    GtkWidget *p_header = gtk_header_bar_new();
    GtkWidget *p_header_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *p_header_title = make_label("Discover Applications");
    add_css_class(p_header_title, "filetype-header-title");
    gtk_label_set_xalign(GTK_LABEL(p_header_title), 0.5f);
    GtkWidget *p_header_subtitle = make_label(
        p_state->o_identification.name() + " · " + p_state->o_identification.s_mime);
    add_css_class(p_header_subtitle, "filetype-header-subtitle");
    gtk_label_set_xalign(GTK_LABEL(p_header_subtitle), 0.5f);
    gtk_box_append(GTK_BOX(p_header_box), p_header_title);
    gtk_box_append(GTK_BOX(p_header_box), p_header_subtitle);
    gtk_header_bar_set_title_widget(GTK_HEADER_BAR(p_header), p_header_box);
    p_state->p_header_title = p_header_box;
    gtk_window_set_titlebar(GTK_WINDOW(p_window), p_header);
    GtkWidget *p_outer = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    set_margins(p_outer, 18);
    gtk_window_set_child(GTK_WINDOW(p_window), p_outer);
    const identify::identification_o &o_id = p_state->o_identification;
    const catalog::recommendation_o &o_rec = p_state->o_recommendation;
    GtkWidget *p_card = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 16);
    add_css_class(p_card, "filetype-card");
    set_accessible_name(p_card, o_id.name() + ", " + o_id.s_description);
    GtkWidget *p_icon = gtk_image_new_from_icon_name(
        o_id.s_generic_icon.empty() ? "text-x-generic" : o_id.s_generic_icon.c_str());
    gtk_image_set_pixel_size(GTK_IMAGE(p_icon), 72);
    gtk_box_append(GTK_BOX(p_card), p_icon);
    GtkWidget *p_text = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_hexpand(p_text, TRUE);
    GtkWidget *p_name = make_label(o_id.name(), true);
    add_css_class(p_name, "filetype-title");
    gtk_box_append(GTK_BOX(p_text), p_name);
    gtk_box_append(GTK_BOX(p_text), make_label(o_id.s_description, true));
    GtkWidget *p_facts = make_label(o_id.s_mime + " · " + o_id.s_category_label + " · " +
                                        util::format_size(o_id.i_size) + " · " +
                                        o_id.confidence_label() + " confidence",
                                    true);
    add_css_class(p_facts, "filetype-dim");
    gtk_box_append(GTK_BOX(p_text), p_facts);
    if (!o_id.o_clues.empty()) {
        GtkWidget *p_clues = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        for (const clues::clue_o &o_clue : o_id.o_clues) {
            GtkWidget *p_badge = make_badge(o_clue.s_label, "filetype-clue");
            gtk_widget_set_tooltip_text(p_badge, o_clue.s_description.c_str());
            gtk_box_append(GTK_BOX(p_clues), p_badge);
        }
        gtk_box_append(GTK_BOX(p_text), p_clues);
    }
    if (o_id.b_is_symlink) {
        gtk_box_append(GTK_BOX(p_text), make_label("This is a symbolic link."));
    }
    gtk_box_append(GTK_BOX(p_card), p_text);
    gtk_box_append(GTK_BOX(p_outer), p_card);
    GtkWidget *p_notice_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    p_state->p_notice_box = p_notice_box;
    gtk_box_append(GTK_BOX(p_outer), p_notice_box);
    populate_notices(p_state, o_rec);
    GtkWidget *p_notebook = gtk_notebook_new();
    gtk_widget_set_vexpand(p_notebook, TRUE);
    p_state->p_notebook = p_notebook;
    gtk_box_append(GTK_BOX(p_outer), p_notebook);
    GtkWidget *p_installed_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *p_relevant_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *p_why_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    GtkWidget *p_about_holder = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    set_margins(p_about_holder, 12);
    p_state->p_about_holder = p_about_holder;
    auto add_page = [&p_notebook](GtkWidget *p_page, const char *s_title) {
        set_margins(p_page, 12);
        GtkWidget *p_scroll = gtk_scrolled_window_new();
        gtk_widget_set_vexpand(p_scroll, TRUE);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(p_scroll), p_page);
        gtk_notebook_append_page(GTK_NOTEBOOK(p_notebook), p_scroll,
                                 gtk_label_new(s_title));
    };
    add_page(p_installed_page, "Installed");
    add_page(p_relevant_page, "Relevant");
    add_page(p_why_page, "Why");
    add_page(p_about_holder, "About");
    const auto o_actions = o_rec.actions();
    if (!o_actions.empty()) {
        p_state->p_actions_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
        add_page(p_state->p_actions_page, "What can I do?");
        populate_actions_page(p_state, o_actions);
    }
    p_state->p_installed_page = p_installed_page;
    p_state->p_relevant_page = p_relevant_page;
    g_fn_show_project = [p_state]() {
        replace_child(p_state->p_about_holder, build_project_about());
    };
    g_fn_show_project();
    populate_installed_page(p_state, o_rec, nullptr);
    populate_relevant_page(p_state, o_rec);
    GtkWidget *p_id_heading = make_label("How this file was identified");
    add_css_class(p_id_heading, "filetype-section");
    gtk_box_append(GTK_BOX(p_why_page), p_id_heading);
    GtkWidget *p_grid = gtk_grid_new();
    gtk_grid_set_column_spacing(GTK_GRID(p_grid), 14);
    gtk_grid_set_row_spacing(GTK_GRID(p_grid), 8);
    int i_row = 0;
    add_detail_row(p_grid, i_row++, "Detected by",
                   o_id.s_source + " (" + o_id.confidence_label() + " confidence)");
    add_detail_row(p_grid, i_row++, "libmagic",
                   (o_id.o_magic.s_mime.empty() ? "unavailable" : o_id.o_magic.s_mime) +
                       " — " +
                       (o_id.o_magic.s_description.empty() ? "no description"
                                                           : o_id.o_magic.s_description));
    add_detail_row(p_grid, i_row++, "Name", extension_row_value(o_id.o_extension));
    add_detail_row(p_grid, i_row++, "Category", o_id.s_category_label);
    add_detail_row(p_grid, i_row++, "Path", o_id.s_path, true);
    for (const clues::clue_o &o_clue : o_id.o_clues) {
        std::string s_detail = o_clue.s_description;
        if (!o_clue.s_mime.empty()) {
            s_detail += " Suggests " + o_clue.s_mime + ".";
        }
        add_detail_row(p_grid, i_row++, "Clue", s_detail);
    }
    for (const std::string &s_reason : o_id.o_reasons) {
        add_detail_row(p_grid, i_row++, "Why", s_reason);
    }
    gtk_box_append(GTK_BOX(p_why_page), p_grid);
    GtkWidget *p_command_heading = make_label("Command line");
    add_css_class(p_command_heading, "filetype-section");
    gtk_box_append(GTK_BOX(p_why_page), p_command_heading);
    GtkWidget *p_command_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    const std::vector<std::vector<std::string>> o_commands = {
        {"filetype", "identify", "--apps", o_id.s_path},
        {"filetype", "apps", o_id.s_path},
        {"filetype", "open", o_id.s_path},
        {"filetype", "identify", "--json", o_id.s_path}};
    for (const std::vector<std::string> &o_command : o_commands) {
        GtkWidget *p_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
        const std::string s_command = launch::command_text(o_command);
        GtkWidget *p_label = make_label(s_command);
        gtk_label_set_selectable(GTK_LABEL(p_label), TRUE);
        gtk_widget_set_hexpand(p_label, TRUE);
        add_css_class(p_label, "filetype-mono");
        gtk_box_append(GTK_BOX(p_row), p_label);
        GtkWidget *p_copy = gtk_button_new_with_label("Copy");
        set_accessible_name(p_copy, "Copy command " + s_command);
        connect_copy(p_copy, p_window, s_command);
        gtk_box_append(GTK_BOX(p_row), p_copy);
        gtk_box_append(GTK_BOX(p_command_box), p_row);
    }
    gtk_box_append(GTK_BOX(p_why_page), p_command_box);
    if (!o_rec.o_notes.empty()) {
        GtkWidget *p_note_heading = make_label("Notes");
        add_css_class(p_note_heading, "filetype-section");
        gtk_box_append(GTK_BOX(p_why_page), p_note_heading);
        GtkWidget *p_note_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
        for (const std::string &s_note : o_rec.o_notes) {
            if (!s_note.empty()) {
                gtk_box_append(GTK_BOX(p_note_box), make_label(s_note, true));
            }
        }
        gtk_box_append(GTK_BOX(p_why_page), p_note_box);
    }
    GtkWidget *p_action = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_widget_set_halign(p_action, GTK_ALIGN_END);
    GtkWidget *p_as_text = gtk_button_new_with_label("Open as Text");
    set_accessible_name(p_as_text, "Open " + o_id.name() + " as text");
    g_signal_connect_data(G_OBJECT(p_as_text), "clicked", G_CALLBACK(on_as_text_clicked),
                          p_holder, nullptr, static_cast<GConnectFlags>(0));
    gtk_box_append(GTK_BOX(p_action), p_as_text);
    GtkWidget *p_reveal = gtk_button_new_with_label("Show in Files");
    set_accessible_name(p_reveal, "Show " + o_id.name() + " in Files");
    g_signal_connect_data(G_OBJECT(p_reveal), "clicked", G_CALLBACK(on_reveal_clicked),
                          p_holder, nullptr, static_cast<GConnectFlags>(0));
    gtk_box_append(GTK_BOX(p_action), p_reveal);
    if (o_rec.o_default && o_rec.o_default->b_usable) {
        GtkWidget *p_default = gtk_button_new_with_label(
            ("Open with " + o_rec.o_default->s_name).c_str());
        set_accessible_name(p_default, "Open " + o_id.name() + " with " +
                                           o_rec.o_default->s_name);
        auto *p_action_data = new row_action_o{p_state, *o_rec.o_default, ""};
        g_signal_connect_data(G_OBJECT(p_default), "clicked", G_CALLBACK(on_open_clicked),
                              p_action_data, free_row_action,
                              static_cast<GConnectFlags>(0));
        gtk_box_append(GTK_BOX(p_action), p_default);
    } else {
        GtkWidget *p_default = gtk_button_new_with_label("Open with Default");
        set_accessible_name(p_default, "Open " + o_id.name() + " with the default application");
        g_signal_connect_data(G_OBJECT(p_default), "clicked", G_CALLBACK(on_default_clicked),
                              p_holder, nullptr, static_cast<GConnectFlags>(0));
        gtk_box_append(GTK_BOX(p_action), p_default);
    }
    GtkWidget *p_close = gtk_button_new_with_label("Close");
    set_accessible_name(p_close, "Close chooser for " + o_id.name());
    g_signal_connect_data(G_OBJECT(p_close), "clicked", G_CALLBACK(on_close_clicked),
                          p_holder, nullptr, static_cast<GConnectFlags>(0));
    gtk_box_append(GTK_BOX(p_action), p_close);
    gtk_box_append(GTK_BOX(p_outer), p_action);
    GtkEventController *p_key_controller = gtk_event_controller_key_new();
    g_signal_connect(p_key_controller, "key-pressed", G_CALLBACK(on_key_pressed), p_state.get());
    gtk_widget_add_controller(p_window, p_key_controller);
    if (b_self_test) {
        const gchar *s_icon_name = gtk_window_get_icon_name(GTK_WINDOW(p_window));
        const gchar *s_default_icon_name = gtk_window_get_default_icon_name();
        if (nullptr == s_icon_name ||
            0 != g_strcmp0(s_icon_name, paths::HANDLER_ICON_NAME) ||
            nullptr == s_default_icon_name ||
            0 != g_strcmp0(s_default_icon_name, paths::HANDLER_ICON_NAME)) {
            std::cerr << "filetype: chooser window has no icon\n";
        } else {
            std::cerr << "filetype: chooser window built\n";
        }
        if (self_test_output_scroll()) {
            std::cerr << "filetype: chooser output scroll ok\n";
        } else {
            std::cerr << "filetype: chooser output scroll failed\n";
        }
        if (self_test_output_overwrite()) {
            std::cerr << "filetype: chooser output overwrite ok\n";
        } else {
            std::cerr << "filetype: chooser output overwrite failed\n";
        }
        if (self_test_extension_row()) {
            std::cerr << "filetype: chooser name row ok\n";
        } else {
            std::cerr << "filetype: chooser name row failed\n";
        }
        const bool b_header_ok =
            nullptr != p_state->p_header_title &&
            nullptr != gtk_header_bar_get_title_widget(GTK_HEADER_BAR(p_header)) &&
            (!p_state->p_actions_page || nullptr != p_state->p_task_count);
        if (b_header_ok) {
            std::cerr << "filetype: chooser ui ok\n";
        } else {
            std::cerr << "filetype: chooser ui failed\n";
        }
        g_timeout_add_full(
            G_PRIORITY_DEFAULT, 100, on_self_test_refresh,
            new std::shared_ptr<chooser_state_o>(p_state), delete_state_copy);
        if (nullptr != std::getenv("FILETYPE_SELF_TEST_INSTALL")) {
            g_timeout_add_full(
                G_PRIORITY_DEFAULT, 150, on_self_test_install,
                new std::shared_ptr<chooser_state_o>(p_state), delete_state_copy);
        }
        g_timeout_add(500, [](gpointer p_data) -> gboolean {
            auto *p_chooser = static_cast<chooser_state_o *>(p_data);
            GtkApplication *p_application =
                gtk_window_get_application(GTK_WINDOW(p_chooser->p_window));
            if (nullptr != p_application) {
                g_application_quit(G_APPLICATION(p_application));
            }
            return G_SOURCE_REMOVE;
        }, p_state.get());
    }
    return p_window;
}

}  // namespace

int gtk_chooser_run(const std::string &s_path, bool b_self_test) {
    if (s_path.empty()) {
        std::cerr << "A file is needed. Usage: filetype choose FILE\n";
        return 2;
    }
    if (!gtk_init_check()) {
        std::cerr << "the graphical chooser is unavailable: cannot open a display\n";
        return 1;
    }
    gtk_window_set_default_icon_name(paths::HANDLER_ICON_NAME);
    auto p_state = std::make_shared<chooser_state_o>();
    p_state->o_index = mime::type_index_c::load();
    p_state->p_installed = std::make_unique<desktop::application_index_c>(p_state->o_index);
    const std::string s_target = util::expand_user(s_path);
    p_state->o_identification = identify::identify(s_target, p_state->o_index);
    p_state->b_self_test = b_self_test;
    p_state->o_recommendation = catalog::recommend(
        p_state->o_identification, *p_state->p_installed,
        catalog::application_catalog_c::load(), p_state->o_index);
    const std::string s_application_id =
        "io.github.filetype.Chooser.p" + std::to_string(::getpid());
    GtkApplication *p_application =
        gtk_application_new(s_application_id.c_str(), G_APPLICATION_DEFAULT_FLAGS);
    configure_quit_action(p_application);
    g_signal_connect(p_application, "activate", G_CALLBACK(+[](GtkApplication *p_app,
                                                              gpointer p_data) {
        auto *p_holder = static_cast<std::shared_ptr<chooser_state_o> *>(p_data);
        GtkWidget *p_window =
            build_window(p_app, *p_holder, (*p_holder)->b_self_test);
        gtk_window_present(GTK_WINDOW(p_window));
    }), &p_state);
    const int i_status = g_application_run(G_APPLICATION(p_application), 0, nullptr);
    g_object_unref(p_application);
    return i_status;
}

#else

int gtk_chooser_run(const std::string &s_path, bool b_self_test) {
    (void)s_path;
    (void)b_self_test;
    std::cerr << "the graphical chooser is unavailable: this build was made without GTK4\n";
    return 1;
}

#endif

bool gtk_chooser_available() {
#ifdef HAVE_GTK4
    return true;
#else
    return false;
#endif
}

}  // namespace filetype::tools
