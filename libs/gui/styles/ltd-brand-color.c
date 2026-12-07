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

/**
 * @author zhanhui.lu (luzhanhui@boe.com.cn)
 * @brief 本标准来自 京东方科技集团股份有限公司_后台(业务支援体系)_CTIO组织_开发运营中心_前端开发部
 * @date 2023-11-27
 * 
 * @copyright Copyright (c) 2023. All Right Reserved.
 * 
 */

/**
 * @brief 主色。BOEUI 主要品牌颜色是鲜艳、友好的蓝色。
 * 1个主色，另外包含 9 个 LEVEL；值越高，颜色越深。
 * 
 */
/// @brief #005EBA, 0,94,186
const int COLOR_BOE_BRAND_MAIN = 0x005EBA;

/// @brief #1A6EC1, 26,110,193
const int COLOR_BOE_BRAND_MAIN_LEVEL9 = 0x1A6EC1;

/// @brief #337EC8, 51,126,200
const int COLOR_BOE_BRAND_MAIN_LEVEL8 = 0x337EC8;

/// @brief #4D8ECF, 77,142,207
const int COLOR_BOE_BRAND_MAIN_LEVEL7 = 0x4D8ECF;

/// @brief #669ED6, 102,158,214
const int COLOR_BOE_BRAND_MAIN_LEVEL6 = 0x669ED6;

/// @brief #80AFDD, 128,175,221
const int COLOR_BOE_BRAND_MAIN_LEVEL5 = 0x80AFDD;

/// @brief #99BFE3, 153,191,227
const int COLOR_BOE_BRAND_MAIN_LEVEL4 = 0x99BFE3;

/// @brief #B3CFEA, 179,207,234
const int COLOR_BOE_BRAND_MAIN_LEVEL3 = 0xB3CFEA;

/// @brief #CCDFF1, 204,223,241
const int COLOR_BOE_BRAND_MAIN_LEVEL2 = 0xCCDFF1;

/// @brief #E6EFF8, 230,239,248
const int COLOR_BOE_BRAND_MAIN_LEVEL1 = 0xE6EFF8;


/**
 * @brief BOE 辅助色。除了主色外的场景色，需要在不同的场景中使用（例如危险色表示危险的操作）。
 * 每个主色分 2 个等级，LEVEL 值越高，颜色越深。
 * 
 */
/// @brief #45BC7D, 69,188,125
const int COLOR_BOE_SUCCESS = 0x45BC7D;

/// @brief #ECF8F2, 236,248,242
const int COLOR_BOE_SUCCESS_LEVEL1 = 0xECF8F2;

/// @brief #DAF2E5, 218,242,229
const int COLOR_BOE_SUCCESS_LEVEL2 = 0xDAF2E5;

/// @brief #FFC757, 255,199,87
const int COLOR_BOE_WARNING = 0xFFC757;

/// @brief #FFF9EE, 255,249,238
const int COLOR_BOE_WARNING_LEVEL1 = 0xFFF9EE;

/// @brief #FFF4DD, 255,244,221
const int COLOR_BOE_WARNING_LEVEL2 = 0xFFF4DD;

/// @brief #FF5757, 255,87,87
const int COLOR_BOE_DANGER = 0xFF5757;

/// @brief #FFEEEE, 255,238,238
const int COLOR_BOE_DANGER_LEVEL1 = 0xFFEEEE;

/// @brief #FFDDDD, 255,221,221
const int COLOR_BOE_DANGER_LEVEL2 = 0xFFDDDD;

/// @brief #909399, 144,147,153
const int COLOR_BOE_INFO = 0x909399;

/// @brief #F4F4F5, 244,244,245
const int COLOR_BOE_INFO_LEVEL1 = 0xF4F4F5;

/// @brief #E9E9EB, 233,233,235
const int COLOR_BOE_INFO_LEVEL2 = 0xE9E9EB;


/**
 * @brief 中性色。 中性色用于文本、背景和边框颜色。通过运用不同的中性色，来表现层次结构。
 * 1个主色，另外包含 9 个 LEVEL；值越高，颜色越深。
 * 
 */
/// @brief 主要文字用色。#303133, 48,49,51
const int COLOR_BOE_TEXT_MAIN = 0x303133;

/// @brief 常规文字用色。#606266, 96,98,102
const int COLOR_BOE_TEXT_GENERAL = 0x606266;

/// @brief 次要文字用色。#909399, 144,147,153
const int COLOR_BOE_TEXT_SECONDARY = 0x909399;

/// @brief 占位文字用色。#C0C4CC, 192,196,204
const int COLOR_BOE_TEXT_PLACEHOLDER = 0xC0C4CC;


/**
 * @brief 边框色。呈灰蓝色。分为 4 个等级。
 * 等级越高，颜色越接近蓝色。越低越接近灰色。
 */
/// @brief 一级边框用色。#DCDFE6, 220,223,230
const int COLOR_BOE_BORDER_LEVEL1 = 0xDCDFE6;

/// @brief 二级边框用色。#E4E7ED, 228,231,237
const int COLOR_BOE_BORDER_LEVEL2 = 0xE4E7ED;

/// @brief 三级边框用色。#EBEEF5, 235,238,245
const int COLOR_BOE_BORDER_LEVEL3 = 0xEBEEF5;

/// @brief 四级边框用色。#F0F8FE, 240,248,254
const int COLOR_BOE_BORDER_LEVEL4 = 0xF0F8FE;


/**
 * @brief 基础色。
 */
/// @brief 基础黑色。#000000, 0,0,0
const int COLOR_BOE_BLACK = 0x000000;

/// @brief 基础白色。#FFFFFF, 255,255,255
const int COLOR_BOE_WHITE = 0xFFFFFF;
