
#include "../main.h"



void apps_page_btn_setting_pressed_cb(ltd_event_t* e);

void regedit_apps_page_event(ui_tree* tree)
{
    ui_tree_node* setting_node = ltd_find_node_by_name(tree, "btn_setting");
    ltd_event_add_pressed(setting_node->object, apps_page_btn_setting_pressed_cb);
}


void apps_page_btn_setting_pressed_cb(ltd_event_t* e)
{
    printf("pressed\n");
    ui_tree* tree = ltd_page_load("ui/setting_page.xml", "fade in", 200);
}

#endif