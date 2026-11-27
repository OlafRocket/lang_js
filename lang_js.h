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

#ifndef LANG_JS_H
#define LANG_JS_H

/*
  State of the plugin: defined in lang_js.cc.
*/

struct st_mysql_show_var;                 /* mysql/plugin.h */
struct st_mysql_sys_var;

int lang_js_init(void *);
int lang_js_deinit(void *);
st_mysql_show_var *lang_js_status_vars();
st_mysql_sys_var **lang_js_sys_vars();

/* @@lang_js_max_memory: bytes for one compiled routine, 0 for no limit */
unsigned long long lang_js_max_memory();

#endif /* LANG_JS_H */
