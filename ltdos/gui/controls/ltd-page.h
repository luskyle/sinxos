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

#pragma once

#include "ltdos/gui/ltd-gui.h"
#include "ltdos/gui/core/ltd-obj.h"
#include "ltdos/gui/controls/ltd-window.h"
#include "ltdos/gui/ltd-gui-xml-binding.h"

ltd_obj_t* ltd_page_create(ltd_obj_t* parent, int width, int height);

ui_tree* ltd_page_load(char* uifile, char* animation_type, int period_ms);

void ltd_page_clean_active(void);