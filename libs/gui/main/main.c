/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* leetide-ext-gui is free software: you can redistribute it and/or modify 
* it under the terms of the GNU Lesser General Public License as published by 
* the Free Software Foundation, either version 3 of the License, or 
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful, but
* WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY 
* or FITNESS FOR A PARTICULAR PURPOSE. See the GNU Lesser General Public License for 
* more details.
*
* You should have received a copy of the GNU Lesser General Public License along 
* with leetide-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

#include "ltdos/string.h"
#include "ltdos/stdio.h"
#include "main.h"

void test_button()
{
    ltd_gui_init();

    ui_tree* tree = ltd_load_ui_layout("ui/button.xml");
    // ui_tree_node* node = ltd_find_node_by_name(tree, "btn_blue");
    
    // char* style = ltd_ui_node_get_attribute(node, "style");
    // printf("node.style=%s\n", style);

    ltd_empty_window_show();
}

void test_image()
{
    ltd_gui_init();

    ui_tree* tree = ltd_load_ui_layout("ui/image.xml");
    ltd_empty_window_show();
}

void test_list()
{
    ltd_gui_init();

    ui_tree* tree = ltd_load_ui_layout("ui/list.xml");
    ltd_empty_window_show();
}


/*******************
 * WATCH DEMO TEST
 *******************/

void test_watch()
{
    ltd_gui_init();

    ltd_load_ui_layout("ui/watch.xml");

    ui_tree* main_page_tree = ltd_page_load("ui/main_page.xml", "fade in", 0);
    regedit_main_page_event(main_page_tree);

    // const char* json_input = "{ width:120px; color:red; }";
    // ltd_css_node* css = ltd_style_create_from_css(json_input);
    // printf("%s \n", css->selector);

    char str[] = "Hello {name}, this is {place}, and this is {activity}."; // 修改为字符数组
    printf("Original string: %s\n", str);

    // 使用宏进行替换，直接传入多个替换字符串（数量不需要指定）
    F(str, "Alice", "Wonderland", "coding");
    printf("Modified string: %s\n", str);

    ltd_empty_window_show();
}

#if _WIN32

#include <windows.h>

int APIENTRY WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // MessageBox(NULL, "Hello, world!", "My App", MB_OK);
    test_watch();
    return 0;
}

#endif


#if __linux__

void main(int argc, char **argv)
{
    test_watch();
}

#endif