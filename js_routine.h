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

#ifndef LANG_JS_ROUTINE_H
#define LANG_JS_ROUTINE_H

/*
  A routine in JavaScript, as the server sees it: defined in js_routine.cc.
*/

class THD;
class Language_routine;
struct Language_routine_def;

/*
  Compile the body of a routine.
  @return The routine, or NULL after an error was reported
*/
Language_routine *lang_js_compile(THD *thd, const Language_routine_def &def);

#endif /* LANG_JS_ROUTINE_H */
