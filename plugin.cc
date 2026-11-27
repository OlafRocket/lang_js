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
  lang_js plugin: entry point.

  The library declares three plugins:

    lang_js      Daemon plugin. Owns the status variables.
    JAVASCRIPT   Language plugin: CREATE ... LANGUAGE JAVASCRIPT.
    JS           Language plugin: the same language under a second name.

  Both language plugins point to one handler.
*/

#define MYSQL_SERVER

#include <my_global.h>
#include <sql_class.h>
#include <mysql/plugin_language.h>
#include "lang_js.h"


class Language_handler_js: public Language_handler
{
public:
  /* Not implemented: every definition is refused */
  Language_routine *compile(THD *, const Language_routine_def &def) override
  {
    my_error(ER_NOT_SUPPORTED_YET, MYF(0),
             def.returns ? "A function in JavaScript"
                         : "A procedure in JavaScript");
    return NULL;
  }
};


static Language_handler_js language_handler_js;

static struct st_mysql_daemon lang_js_daemon_plugin=
{ MYSQL_DAEMON_INTERFACE_VERSION };

static struct st_mariadb_language lang_js_language_plugin=
{
  MariaDB_LANGUAGE_INTERFACE_VERSION,
  &language_handler_js
};


maria_declare_plugin(lang_js)
{
  MYSQL_DAEMON_PLUGIN,
  &lang_js_daemon_plugin,
  "lang_js",
  "Olaf Razzoli",
  "JavaScript engine for stored routines (status and lifecycle)",
  PLUGIN_LICENSE_GPL,
  lang_js_init,
  lang_js_deinit,
  0x0001,
  lang_js_status_vars(),     /* status variables */
  NULL,                      /* system variables */
  "0.1",
  MariaDB_PLUGIN_MATURITY_EXPERIMENTAL
},
{
  MariaDB_LANGUAGE_PLUGIN,
  &lang_js_language_plugin,
  "JAVASCRIPT",              /* the name of the language */
  "Olaf Razzoli",
  "Routine language JavaScript",
  PLUGIN_LICENSE_GPL,
  NULL,
  NULL,
  0x0001,
  NULL, NULL, "0.1",
  MariaDB_PLUGIN_MATURITY_EXPERIMENTAL
},
{
  MariaDB_LANGUAGE_PLUGIN,
  &lang_js_language_plugin,
  "JS",                      /* a second name of the same language */
  "Olaf Razzoli",
  "Routine language JavaScript (short name)",
  PLUGIN_LICENSE_GPL,
  NULL,
  NULL,
  0x0001,
  NULL, NULL, "0.1",
  MariaDB_PLUGIN_MATURITY_EXPERIMENTAL
}
maria_declare_plugin_end;
