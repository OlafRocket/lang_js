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

#ifndef LANG_JS_ENGINE_H
#define LANG_JS_ENGINE_H

/*
  The JavaScript engine, as the server-facing code of the plugin sees it.

  The files of the plugin root include server headers and this header.
  They do not include a header of an engine. One directory below engine/
  implements this interface for one engine; CMake selects the directory.
*/

/* Name of the engine, for example "QuickJS-ng". A static string. */
const char *js_engine_name();

/* Version of the engine, for example "0.18.0". A static string. */
const char *js_engine_version();

#endif /* LANG_JS_ENGINE_H */
