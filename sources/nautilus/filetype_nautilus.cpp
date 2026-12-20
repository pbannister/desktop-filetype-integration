// The optional Nautilus right-click extension.  It is a C ABI shared library
// built only when the libnautilus-extension development files are present.
#include <nautilus-extension.h>

namespace {

struct filetype_nautilus_o {
    NautilusMenuProvider parent_instance;
};

struct filetype_nautilus_class_o {
    NautilusMenuProviderClass parent_class;
};

void launch_filetype(const char *s_argument, const char *s_path) {
    const gchar *s_argv[] = {"filetype", s_argument, s_path, nullptr};
    g_spawn_async(nullptr, const_cast<gchar **>(s_argv), nullptr, G_SPAWN_DEFAULT,
                  nullptr, nullptr, nullptr, nullptr);
}

void on_choose_activate(NautilusMenuItem *p_item, gpointer p_data) {
    (void)p_data;
    const gchar *s_path =
        static_cast<const gchar *>(g_object_get_data(G_OBJECT(p_item), "filetype-path"));
    if (nullptr != s_path) {
        launch_filetype("choose", s_path);
    }
}

void on_inspect_activate(NautilusMenuItem *p_item, gpointer p_data) {
    (void)p_data;
    const gchar *s_path =
        static_cast<const gchar *>(g_object_get_data(G_OBJECT(p_item), "filetype-path"));
    if (nullptr != s_path) {
        launch_filetype("identify", s_path);
    }
}

GList *filetype_get_file_items(NautilusMenuProvider *p_provider, GList *p_files,
                               gpointer p_user_data) {
    (void)p_provider;
    (void)p_user_data;
    if (nullptr == p_files || nullptr != p_files->next) {
        return nullptr;
    }
    NautilusFileInfo *p_file = NAUTILUS_FILE_INFO(p_files->data);
    GFile *p_location = nautilus_file_info_get_location(p_file);
    if (nullptr == p_location) {
        return nullptr;
    }
    gchar *s_path = g_file_get_path(p_location);
    g_object_unref(p_location);
    if (nullptr == s_path) {
        return nullptr;
    }
    GList *o_items = nullptr;
    NautilusMenuItem *p_choose =
        nautilus_menu_item_new("FiletypeNautilus::choose", "Choose Application…",
                               "Inspect the file and choose an application to open it",
                               "filetype-chooser");
    g_object_set_data_full(G_OBJECT(p_choose), "filetype-path", g_strdup(s_path), g_free);
    g_signal_connect(p_choose, "activate", G_CALLBACK(on_choose_activate), nullptr);
    o_items = g_list_append(o_items, p_choose);
    NautilusMenuItem *p_inspect =
        nautilus_menu_item_new("FiletypeNautilus::inspect", "Inspect File Type",
                               "Show the file type and the applications that can open it",
                               "text-x-generic");
    g_object_set_data_full(G_OBJECT(p_inspect), "filetype-path", g_strdup(s_path), g_free);
    g_signal_connect(p_inspect, "activate", G_CALLBACK(on_inspect_activate), nullptr);
    o_items = g_list_append(o_items, p_inspect);
    g_free(s_path);
    return o_items;
}

GList *filetype_get_background_items(NautilusMenuProvider *p_provider,
                                     NautilusFileInfo *p_folder, gpointer p_user_data) {
    (void)p_provider;
    (void)p_folder;
    (void)p_user_data;
    return nullptr;
}

GList *filetype_get_toolbar_items(NautilusMenuProvider *p_provider,
                                  NautilusFileInfo *p_folder, gpointer p_user_data) {
    (void)p_provider;
    (void)p_folder;
    (void)p_user_data;
    return nullptr;
}

void filetype_menu_provider_iface_init(NautilusMenuProviderInterface *p_interface) {
    p_interface->get_file_items = filetype_get_file_items;
    p_interface->get_background_items = filetype_get_background_items;
    p_interface->get_toolbar_items = filetype_get_toolbar_items;
}

void filetype_class_init(filetype_nautilus_class_o *p_class) {
    (void)p_class;
}

void filetype_init(filetype_nautilus_o *p_instance) {
    (void)p_instance;
}

GType filetype_type = 0;

const GTypeInfo filetype_info = {
    sizeof(filetype_nautilus_class_o),
    nullptr,
    nullptr,
    reinterpret_cast<GClassInitFunc>(filetype_class_init),
    nullptr,
    nullptr,
    sizeof(filetype_nautilus_o),
    0,
    reinterpret_cast<GInstanceInitFunc>(filetype_init),
    nullptr};

const GInterfaceInfo filetype_menu_provider_info = {
    reinterpret_cast<GInterfaceInitFunc>(filetype_menu_provider_iface_init), nullptr, nullptr};

}  // namespace

extern "C" {

GType filetype_nautilus_get_type(void) {
    return filetype_type;
}

void nautilus_module_initialize(GTypeModule *p_module) {
    g_type_module_use(p_module);
    filetype_type = g_type_module_register_type(
        p_module, NAUTILUS_TYPE_MENU_PROVIDER, "FiletypeNautilus", &filetype_info,
        static_cast<GTypeFlags>(0));
    g_type_module_add_interface(p_module, filetype_type, NAUTILUS_TYPE_MENU_PROVIDER,
                                &filetype_menu_provider_info);
}

void nautilus_module_shutdown(void) {
}

void nautilus_module_list_types(const GType **p_types, int *p_count) {
    static GType o_types[1] = {0};
    o_types[0] = filetype_type;
    *p_types = o_types;
    *p_count = 1;
}

}  // extern "C"
