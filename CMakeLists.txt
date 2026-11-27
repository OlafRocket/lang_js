# Copyright (c) 2026, Olaf Razzoli. All rights reserved.
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; version 2 of the License.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1335  USA

FIND_PACKAGE(Threads REQUIRED)

# The engine. One directory below engine/ implements engine/js_engine.h.
SET(LANG_JS_ENGINE "quickjs")
SET(LANG_JS_ENGINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/engine/${LANG_JS_ENGINE}")

MYSQL_ADD_PLUGIN(lang_js plugin.cc lang_js.cc js_routine.cc
  ${LANG_JS_ENGINE_DIR}/js_engine.cc
  RECOMPILE_FOR_EMBEDDED MODULE_ONLY COMPONENT Server
  LINK_LIBRARIES lang_js_quickjs m Threads::Threads)

IF(TARGET lang_js)
  # QuickJS-ng, vendored as the amalgamated source of one release
  # (third_party/quickjs/README.md). Built as C11 without warnings: the
  # file is not maintained here. Its symbols are not exported from the
  # plugin library.
  SET(QUICKJS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/quickjs")
  ADD_LIBRARY(lang_js_quickjs STATIC "${QUICKJS_DIR}/quickjs-amalgam.c")
  SET_TARGET_PROPERTIES(lang_js_quickjs PROPERTIES
    C_STANDARD 11
    C_EXTENSIONS ON
    C_VISIBILITY_PRESET hidden
    POSITION_INDEPENDENT_CODE ON)
  TARGET_COMPILE_DEFINITIONS(lang_js_quickjs PRIVATE QUICKJS_NG_BUILD _GNU_SOURCE)
  TARGET_COMPILE_OPTIONS(lang_js_quickjs PRIVATE -w -funsigned-char)
  TARGET_INCLUDE_DIRECTORIES(lang_js_quickjs PUBLIC "${QUICKJS_DIR}")

  TARGET_INCLUDE_DIRECTORIES(lang_js PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/engine")
ENDIF()
