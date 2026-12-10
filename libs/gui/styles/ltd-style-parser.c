/*************************************************************************************
* 
* LGPL Licence
* 
* Copyright (C) 2024-2029 luzhanhui, BOE. All right reserved.
*
* sinxos-ext-gui is free software: you can redistribute it and/or modify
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
* with sinxos-ext-gui. If not, see <https://www.gnu.org/licenses/>.
*
*************************************************************************************/

/**
 * parse style from css string
 */


#include "sinxos/gui/styles/ltd-style-parser.h"
#include "sinxos/stdio.h"
#include "sinxos/stdlib.h"
#include "sinxos/string.h"
#include "sinxos/ctype.h"
#include "sinxos/string.h"

ltd_css_node_list* ltd_css_node_list_init(void)
{
    ltd_css_node_list* list = (ltd_css_node_list*)malloc(sizeof(ltd_css_node_list));
    list->heap_size = 1;
    list->size = 0;
    list->data = (ltd_css_node**)malloc(sizeof(ltd_css_node*) * list->heap_size);
    
    return list;
}

void ltd_css_node_list_add(ltd_css_node_list* list, ltd_css_node* node)
{
    while (list->size >= list->heap_size) {
        list->heap_size *= 2;
        list->data = (ltd_css_node**) realloc(list->data, sizeof(ltd_css_node*) * list->heap_size);
    }

    list->data[list->size++] = node;
}

// ----------------------
// 数据结构定义
// ----------------------
typedef struct {
    char* property;
    char* value;
} CSS_Property;

typedef struct {
    char* selector;  // 选择器，如果没有选择器则为空字符串
    CSS_Property* properties;
    int property_count;
    int _properties_allocated;
} CSS_Rule;

// ----------------------
// 词法分析器（Tokenization）
// ----------------------
typedef enum {
    TOKEN_SELECTOR,
    TOKEN_SELECTOR_NONE,
    TOKEN_PROPERTY,
    TOKEN_VALUE,
    TOKEN_OPEN_BRACE,
    TOKEN_CLOSE_BRACE,
    TOKEN_COLON,
    TOKEN_SEMICOLON,
    TOKEN_EOF
} TokenType;

typedef struct {
    TokenType type;
    char* value;
} Token;

void free_tokens(Token* tokens, int count) {
    for (int i = 0; i < count; i++) {
        free(tokens[i].value);
    }
    free(tokens);
}

Token* tokenize(const char* input, int* token_count) {
    Token* tokens = malloc(100 * sizeof(Token)); // 简单预分配
    int pos = 0;
    int len = strlen(input);
    *token_count = 0;

    while (pos < len) {
        char current = input[pos];

        // 跳过空白字符
        if (isspace(current)) {
            pos++;
            continue;
        }

        // 处理符号
        if (current == '{') {
            if(*token_count == 0)
            {
                tokens[*token_count].type = TOKEN_SELECTOR_NONE;
            }
            else
            {
                tokens[*token_count].type = TOKEN_OPEN_BRACE;
            }
            tokens[*token_count].value = NULL;
            (*token_count)++;
            pos++;
            continue;
        } else if (current == '}') {
            tokens[*token_count].type = TOKEN_CLOSE_BRACE;
            tokens[*token_count].value = NULL;
            (*token_count)++;
            pos++;
            continue;
        } else if (current == ':') {
            tokens[*token_count].type = TOKEN_COLON;
            tokens[*token_count].value = NULL;
            (*token_count)++;
            pos++;
            continue;
        } else if (current == ';') {
            tokens[*token_count].type = TOKEN_SEMICOLON;
            tokens[*token_count].value = NULL;
            (*token_count)++;
            pos++;
            continue;
        }

        // 处理标识符（选择器、属性、值）
        int start = pos;
        while (pos < len && !isspace(input[pos]) && 
               input[pos] != '{' && input[pos] != '}' && 
               input[pos] != ':' && input[pos] != ';') {
            pos++;
        }
        int length = pos - start;
        char* value = malloc(length + 1);
        strncpy(value, input + start, length);
        value[length] = '\0';

        // 推断 Token 类型
        TokenType type = TOKEN_PROPERTY;  // 默认是属性
        if (*token_count > 0 && tokens[*token_count-1].type == TOKEN_COLON) {
            type = TOKEN_VALUE;  // 如果上一个是冒号，则是值
        } else if (*token_count == 0 || tokens[*token_count-1].type == TOKEN_OPEN_BRACE || tokens[*token_count-1].type == TOKEN_SELECTOR) {
            type = TOKEN_SELECTOR;  // 如果是第一个或大括号后，默认是选择器
        }

        tokens[*token_count].type = type;
        tokens[*token_count].value = value;
        (*token_count)++;
    }

    // 添加 EOF 标记
    tokens[*token_count].type = TOKEN_EOF;
    tokens[*token_count].value = NULL;
    (*token_count)++;

    return tokens;
}

CSS_Rule* parse(Token* tokens, int token_count, int* rule_count) {
    CSS_Rule* rules = malloc(10 * sizeof(CSS_Rule));
    *rule_count = 0;
    int current_rule = -1;

    for (int i = 0; i < token_count; i++) {
        switch (tokens[i].type) {
            case TOKEN_SELECTOR: {
                current_rule++;
                if (current_rule >= 10) {
                    rules = realloc(rules, (current_rule + 1) * sizeof(CSS_Rule));
                }
                // 如果是选择器，保存选择器的值
                rules[current_rule].selector = strdup(tokens[i].value);  // 分配内存并复制选择器
                rules[current_rule].properties = malloc(2 * sizeof(CSS_Property));
                rules[current_rule].property_count = 0;
                rules[current_rule]._properties_allocated = 2;
                (*rule_count)++;
                break;
            }
            case TOKEN_SELECTOR_NONE: {
                current_rule++;
                if (current_rule >= 10) {
                    rules = realloc(rules, (current_rule + 1) * sizeof(CSS_Rule));
                }
                // 如果是选择器，保存选择器的值
                rules[current_rule].selector = strdup("");  // 分配内存并复制选择器
                rules[current_rule].properties = malloc(2 * sizeof(CSS_Property));
                rules[current_rule].property_count = 0;
                rules[current_rule]._properties_allocated = 2;
                (*rule_count)++;
                break;
            }
            case TOKEN_PROPERTY: {
                // 无需单独处理，由 TOKEN_VALUE 处理
                break;
            }
            case TOKEN_VALUE: {
                if (current_rule == -1) break;
                // 确保格式为 [PROPERTY] : [VALUE]
                if (i >= 2 && 
                    tokens[i-1].type == TOKEN_COLON && 
                    tokens[i-2].type == TOKEN_PROPERTY) {
                    // 动态扩展属性数组
                    if (rules[current_rule].property_count >= rules[current_rule]._properties_allocated) {
                        int new_size = rules[current_rule]._properties_allocated * 2;
                        rules[current_rule].properties = realloc(
                            rules[current_rule].properties,
                            new_size * sizeof(CSS_Property)
                        );
                        rules[current_rule]._properties_allocated = new_size;
                    }
                    // 添加属性
                    CSS_Property prop;
                    prop.property = strdup(tokens[i-2].value);
                    prop.value = strdup(tokens[i].value);
                    rules[current_rule].properties[rules[current_rule].property_count++] = prop;
                }
                break;
            }
            case TOKEN_SEMICOLON:
            case TOKEN_OPEN_BRACE:
            case TOKEN_CLOSE_BRACE:
            case TOKEN_COLON:
                // 无需处理符号
                break;
            case TOKEN_EOF:
                return rules;
            default:
                break;
        }
    }

    return rules;
}

void free_rules(CSS_Rule* rules, int rule_count) {
    for (int i = 0; i < rule_count; i++) {
        free(rules[i].selector);
        for (int j = 0; j < rules[i].property_count; j++) {
            free(rules[i].properties[j].property);
            free(rules[i].properties[j].value);
        }
        free(rules[i].properties);
    }
    free(rules);
}


void ltd_style_set_with_property(ltd_style_t style, CSS_Property prop)
{
    if(strequal(prop.property, "width"))
    {
        ltd_style_set_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "min-width"))
    {
        ltd_style_set_min_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "max-width"))
    {
        ltd_style_set_max_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "height"))
    {
        ltd_style_set_height(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "min-height"))
    {
        ltd_style_set_min_height(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "max-height"))
    {
        ltd_style_set_max_height(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "length"))
    {
        ltd_style_set_length(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "x"))
    {
        ltd_style_set_x(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "y"))
    {
        ltd_style_set_y(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "align"))
    {
        if(strequal(prop.value, "top-left"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_TOP_LEFT);
        }
        else if(strequal(prop.value, "top-middle"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_TOP_MID);
        }
        else if(strequal(prop.value, "top-right"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_TOP_RIGHT);
        }

        else if(strequal(prop.value, "center-left"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_LEFT_MID);
        }
        else if(strequal(prop.value, "center"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_CENTER);
        }
        else if(strequal(prop.value, "center-right"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_RIGHT_MID);
        }

        else if(strequal(prop.value, "bottom-left"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_BOTTOM_LEFT);
        }
        else if(strequal(prop.value, "bottom-middle"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_BOTTOM_MID);
        }
        else if(strequal(prop.value, "bottom-right"))
        {
            ltd_style_set_align(&style, LTD_ALIGN_BOTTOM_RIGHT);
        }
    }
    else if(strequal(prop.property, "transform-width"))
    {
        ltd_style_set_transform_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "transform-height"))
    {
        ltd_style_set_transform_height(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "translate-x"))
    {
        ltd_style_set_translate_x(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "translate-y"))
    {
        ltd_style_set_translate_y(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "transform-scale-x"))
    {
        ltd_style_set_transform_scale_x(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "transform-scale-y"))
    {
        ltd_style_set_transform_scale_y(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "transform-rotation"))
    {
        ltd_style_set_transform_rotation(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "transform-pivot-x"))
    {
        ltd_style_set_transform_pivot_x(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "transform-pivot-y"))
    {
        ltd_style_set_transform_pivot_y(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "transform-skew-x"))
    {
        ltd_style_set_transform_skew_x(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "transform-skew-y"))
    {
        ltd_style_set_transform_skew_y(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "padding-top"))
    {
        ltd_style_set_pad_top(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "padding-bottom"))
    {
        ltd_style_set_pad_bottom(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "padding-left"))
    {
        ltd_style_set_pad_left(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "padding-right"))
    {
        ltd_style_set_pad_right(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "padding-row"))
    {
        ltd_style_set_pad_row(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "padding-column"))
    {
        ltd_style_set_pad_column(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "margin-top"))
    {
        ltd_style_set_margin_top(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "margin-bottom"))
    {
        ltd_style_set_margin_bottom(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "margin-left"))
    {
        ltd_style_set_margin_left(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "margin-right"))
    {
        ltd_style_set_margin_right(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "background-color"))
    {
        ltd_color_t color = ltd_color_make_from_rgb_string(prop.value);
        ltd_style_set_bg_color(&style, color);
    }
    else if(strequal(prop.property, "background-opacity"))
    {
        ltd_style_set_bg_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "border-color"))
    {
        ltd_color_t color = ltd_color_make_from_rgb_string(prop.value);
        ltd_style_set_border_color(&style, color);
    }
    else if(strequal(prop.property, "border-opacity"))
    {
        ltd_style_set_border_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "border-width"))
    {
        ltd_style_set_border_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "border-side"))
    {
        if(strequal(prop.value, "none"))
        {
            ltd_style_set_border_side(&style, LTD_BORDER_SIDE_NONE);
        }
        else if(strequal(prop.value, "bottom"))
        {
            ltd_style_set_border_side(&style, LTD_BORDER_SIDE_BOTTOM);
        }
        else if(strequal(prop.value, "top"))
        {
            ltd_style_set_border_side(&style, LTD_BORDER_SIDE_TOP);
        }
        else if(strequal(prop.value, "left"))
        {
            ltd_style_set_border_side(&style, LTD_BORDER_SIDE_LEFT);
        }
        else if(strequal(prop.value, "right"))
        {
            ltd_style_set_border_side(&style, LTD_BORDER_SIDE_RIGHT);
        }
        else if(strequal(prop.value, "full"))
        {
            ltd_style_set_border_side(&style, LTD_BORDER_SIDE_FULL);
        }
        else if(strequal(prop.value, "internal"))
        {
            ltd_style_set_border_side(&style, LTD_BORDER_SIDE_INTERNAL);
        }
    }
    else if(strequal(prop.property, "outline-width"))
    {
        ltd_style_set_outline_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "outline-color"))
    {
        ltd_color_t color = ltd_color_make_from_rgb_string(prop.value);
        ltd_style_set_outline_color(&style, color);
    }
    else if(strequal(prop.property, "outline-opacity"))
    {
        ltd_style_set_outline_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "outline-padding"))
    {
        ltd_style_set_outline_pad(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "shadow-width"))
    {
        ltd_style_set_shadow_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "shadow-offset-x"))
    {
        ltd_style_set_shadow_offset_x(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "shadow-offset-y"))
    {
        ltd_style_set_shadow_offset_y(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "shadow-spread"))
    {
        ltd_style_set_shadow_spread(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "shadow-color"))
    {
        ltd_color_t color = ltd_color_make_from_rgb_string(prop.value);
        ltd_style_set_shadow_color(&style, color);
    }
    else if(strequal(prop.property, "shadow-opacity"))
    {
        ltd_style_set_shadow_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "image-opacity"))
    {
        ltd_style_set_image_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "image-recolor"))
    {
        ltd_color_t color = ltd_color_make_from_rgb_string(prop.value);
        ltd_style_set_image_recolor(&style, color);
    }
    else if(strequal(prop.property, "image-recolor-opacity"))
    {
        ltd_style_set_image_recolor_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "line-width"))
    {
        ltd_style_set_line_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "line-dash-width"))
    {
        ltd_style_set_line_dash_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "line-dash-gap"))
    {
        ltd_style_set_line_dash_gap(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "line-rounded"))
    {
        if(strequal(prop.value, "true"))
        {
            ltd_style_set_line_rounded(&style, true);
        }
        else if(strequal(prop.value, "false"))
        {
            ltd_style_set_line_rounded(&style, false);
        }
    }
    else if(strequal(prop.property, "line-color"))
    {
        ltd_color_t color = ltd_color_make_from_rgb_string(prop.value);
        ltd_style_set_line_color(&style, color);
    }
    else if(strequal(prop.property, "line-opacity"))
    {
        ltd_style_set_line_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "arc-width"))
    {
        ltd_style_set_arc_width(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "arc-rounded"))
    {
        if(strequal(prop.value, "true"))
        {
            ltd_style_set_arc_rounded(&style, true);
        }
        else if(strequal(prop.value, "false"))
        {
            ltd_style_set_arc_rounded(&style, false);
        }
    }
    else if(strequal(prop.property, "arc-color"))
    {
        ltd_color_t color = ltd_color_make_from_rgb_string(prop.value);
        ltd_style_set_arc_color(&style, color);
    }
    else if(strequal(prop.property, "arc-opacity"))
    {
        ltd_style_set_arc_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "arc-image-src"))
    {
        ltd_style_set_arc_image_src(&style, prop.value);
    }
    else if(strequal(prop.property, "text-color"))
    {
        ltd_color_t color = ltd_color_make_from_rgb_string(prop.value);
        ltd_style_set_text_color(&style, color);
    }
    else if(strequal(prop.property, "text-opacity"))
    {
        ltd_style_set_text_opa(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "text-letter-space"))
    {
        ltd_style_set_text_letter_space(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "text-line-space"))
    {
        ltd_style_set_text_line_space(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "text-decoration"))
    {
        if(strequal(prop.value, "none"))
        {
            ltd_style_set_text_decor(&style, LTD_TEXT_DECOR_NONE);
        }
        else if(strequal(prop.value, "underline"))
        {
            ltd_style_set_text_decor(&style, LTD_TEXT_DECOR_UNDERLINE);
        }
        else if(strequal(prop.value, "deleteline"))
        {
            ltd_style_set_text_decor(&style, LTD_TEXT_DECOR_STRIKETHROUGH);
        }
    }
    else if(strequal(prop.property, "text-align"))
    {
        if(strequal(prop.value, "auto"))
        {
            ltd_style_set_text_align(&style, LTD_TEXT_ALIGN_AUTO);
        }
        else if(strequal(prop.value, "left"))
        {
            ltd_style_set_text_align(&style, LTD_TEXT_ALIGN_LEFT);
        }
        else if(strequal(prop.value, "center"))
        {
            ltd_style_set_text_align(&style, LTD_TEXT_ALIGN_CENTER);
        }
        else if(strequal(prop.value, "right"))
        {
            ltd_style_set_text_align(&style, LTD_TEXT_ALIGN_RIGHT);
        }
    }
    else if(strequal(prop.property, "radius"))
    {
        ltd_style_set_radius(&style, str2int(prop.value));
    }
    else if(strequal(prop.property, "clip-corner"))
    {
        if(strequal(prop.value, "true"))
        {
            ltd_style_set_clip_corner(&style, true);
        }
        else if(strequal(prop.value, "false"))
        {
            ltd_style_set_clip_corner(&style, false);
        }
    }
    else if(strequal(prop.property, "opacity"))
    {
        ltd_style_set_opa(&style, str2int(prop.value));
    }
}


ltd_css_node_list* ltd_style_create_from_multcss(char* css)
{
    int token_count;
    Token* tokens = tokenize(css, &token_count);
    int rule_count;
    CSS_Rule* rules = parse(tokens, token_count, &rule_count);

    ltd_css_node_list* list = ltd_css_node_list_init();

    for (int i = 0; i < rule_count; i++) {
        ltd_css_node* node = (ltd_css_node*)malloc(sizeof(ltd_css_node));
        char* dest;
        node->selector = strcpy(dest, rules[i].selector);

        ltd_style_t style;
        ltd_style_init(&style);

        // printf("Selector: %s\n", rules[i].selector);
        for (int j = 0; j < rules[i].property_count; j++) 
        {
            CSS_Property prop = rules[i].properties[j];
            ltd_style_set_with_property(style, prop);

            // printf("  %s: %s\n", rules[i].properties[j].property, rules[i].properties[j].value);
        }

        node->style = &style;
        ltd_css_node_list_add(list, node);

        // printf("\n");
    }
    
    free_tokens(tokens, token_count);
    free_rules(rules, rule_count);

    return list;
}


ltd_css_node* ltd_style_create_from_css(char* css)
{
    int token_count;
    Token* tokens = tokenize(css, &token_count);
    int rule_count;
    CSS_Rule* rules = parse(tokens, token_count, &rule_count);

    ltd_css_node* node = (ltd_css_node*)malloc(sizeof(ltd_css_node));

    for (int i = 0; i < 1; i++) {
        char* dest;
        node->selector = strcpy(dest, rules[i].selector);

        ltd_style_t style;
        ltd_style_init(&style);

        for (int j = 0; j < rules[i].property_count; j++) 
        {
            CSS_Property prop = rules[i].properties[j];
            ltd_style_set_with_property(style, prop);
        }

        node->style = &style;
    }
    
    free_tokens(tokens, token_count);
    free_rules(rules, rule_count);

    return node;
}