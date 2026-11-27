/*
   Copyright (c) 2026, Olaf Razzoli

   This program is free software; you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation; version 2 of the License.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA */

/*
  lang_js plugin: start, stop and status variables of the daemon plugin.
*/

#include <my_global.h>
#include <mysql/plugin.h>
#include "lang_js.h"
#include "engine/js_engine.h"


static struct st_mysql_show_var status_vars[]=
{
  {"Lang_js_engine", NULL, SHOW_CHAR},
  {"Lang_js_engine_version", NULL, SHOW_CHAR},
  {NULL, NULL, SHOW_UNDEF}
};


st_mysql_show_var *lang_js_status_vars()
{
  /*
    The server reads the array when it loads the plugin, before the init
    function runs. The strings are static.
  */
  status_vars[0].value= const_cast<char*>(js_engine_name());
  status_vars[1].value= const_cast<char*>(js_engine_version());
  return status_vars;
}


int lang_js_init(void *)
{
  return 0;
}


int lang_js_deinit(void *)
{
  return 0;
}
