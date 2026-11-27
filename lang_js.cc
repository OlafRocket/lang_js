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
  lang_js plugin: start, stop, system and status variables of the daemon
  plugin.
*/

#include <my_global.h>
#include <mysql/plugin.h>
#include "lang_js.h"
#include "engine/js_engine.h"


static unsigned long long max_memory;

static MYSQL_SYSVAR_ULONGLONG(max_memory, max_memory,
  PLUGIN_VAR_RQCMDARG,
  "Memory in bytes that one JavaScript routine of one session can use. "
  "A routine reads the value when a session uses it for the first time. "
  "0 means no limit",
  NULL, NULL, 16ULL * 1024 * 1024, 0, ~0ULL, 1);

static struct st_mysql_sys_var *sys_vars[]=
{
  MYSQL_SYSVAR(max_memory),
  NULL
};


st_mysql_sys_var **lang_js_sys_vars()
{
  return sys_vars;
}


unsigned long long lang_js_max_memory()
{
  return max_memory;
}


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
