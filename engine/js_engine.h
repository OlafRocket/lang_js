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

  The interface carries values in a form of its own (Js_value), so that
  neither side sees the types of the other.
*/

#include <cstddef>

/* Name of the engine, for example "QuickJS-ng". A static string. */
const char *js_engine_name();

/* Version of the engine, for example "0.18.0". A static string. */
const char *js_engine_version();


/*
  One value that crosses the interface.

  Argument (server to engine):

    K_NULL     null
    K_INT      i. A Number inside the safe integer range, else a BigInt
    K_UINT     u. As K_INT
    K_DOUBLE   d. A Number
    K_STRING   str, length: UTF-8. A String
    K_BYTES    str, length. A Uint8Array
    K_FLOAT32  str, length: floats in the byte order of the host.
               A Float32Array
    K_JSON     str, length: JSON text in UTF-8. The parsed value

  Result (engine to server):

    K_NULL     null or undefined
    K_BOOL     i is 0 or 1
    K_INT      i: a Number that is a 32-bit integer in the engine
    K_DOUBLE   d: any other Number, including NaN and the infinities
    K_STRING   str, length: UTF-8. A String, the digits of a BigInt, or
               the JSON text of an object
    K_BYTES    str, length: the content of an ArrayBuffer or typed array

  The memory of a result belongs to the routine. It is valid until the
  next call of the routine or its destruction.
*/
struct Js_value
{
  enum Kind
  {
    K_NULL, K_BOOL, K_INT, K_UINT, K_DOUBLE, K_STRING, K_BYTES, K_FLOAT32,
    K_JSON
  };
  Kind kind;
  union
  {
    long long i;
    unsigned long long u;
    double d;
  };
  const char *str;
  size_t length;
};


/* An error of the engine or of the code that it ran. */
struct Js_error
{
  char message[512];           /* UTF-8, never empty after a failure */
  int line;                    /* Line in the body, from 1. 0: not known */
  bool interrupted;            /* The interrupt function stopped the code */
};


/*
  What the engine may use while it compiles or runs. Given with every
  entry, because the thread and its stack can differ between two calls.
*/
struct Js_limits
{
  size_t stack_size;           /* Bytes of stack below the current frame */
  bool (*interrupted)(void *); /* Polled while code runs. true: stop */
  void *interrupt_arg;
};


/* The definition of a routine. Valid during js_engine_compile() only. */
struct Js_routine_def
{
  const char *name;            /* Shown in messages of the engine */
  const char *const *param_names;      /* UTF-8, in declaration order */
  unsigned param_count;
  bool is_procedure;           /* A procedure, else a function */
  const bool *param_out;       /* Procedure, per parameter: OUT or INOUT */
  const char *body;            /* UTF-8. A function body */
  size_t body_length;
  size_t memory_limit;         /* Bytes for this routine. 0: no limit */
};


/* A compiled routine. Used by one thread at a time. */
class Js_routine
{
public:
  virtual ~Js_routine() { }

  /*
    Run the body.

    @param args     One value per parameter. The value for an OUT
                    parameter is K_NULL
    @param results  Function: one value, what the body returned.
                    Procedure: one value per OUT and INOUT parameter, in
                    the order of the declaration: what the parameter
                    holds when the body ends
    @retval false   OK
    @retval true    Failure, *error is filled
  */
  virtual bool call(const Js_value *args, Js_value *results,
                    const Js_limits &limits, Js_error *error)= 0;
};


/*
  Compile a routine: the body becomes a function whose parameters are
  param_names. The code is strict mode code. What the body of a procedure
  returns is not used.

  @return The routine, or NULL after a failure, with *error filled
*/
Js_routine *js_engine_compile(const Js_routine_def &def,
                              const Js_limits &limits, Js_error *error);

#endif /* LANG_JS_ENGINE_H */
