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

#include "ltdos/gui/events/ltd-base-event.h"
#include "ltdos/libs/signal.h"

bool ltd_base_event_send(pid_t pid, ltd_base_event* e)
{
    struct sigevent se;
    memset(&se, 0, sizeof(struct sigevent));
    se.sigev_notify          = SIGEV_SIGNAL;
    se.sigev_signo           = GUI_SIGRTNO;
    se.sigev_value.sival_ptr = e;
    nxsig_notification(pid, &se, 0, NULL);
    return true;
}