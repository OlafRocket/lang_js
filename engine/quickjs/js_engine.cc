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
  Implementation of engine/js_engine.h for QuickJS-ng.

  A routine owns one runtime and one context. Nothing is shared between
  two routines, so a runtime is used by one thread at a time, which is
  what the engine requires.
*/

#include "js_engine.h"
#include "quickjs.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <string>
#include <vector>


const char *js_engine_name()
{
  return "QuickJS-ng";
}


const char *js_engine_version()
{
  return JS_GetVersion();
}


/*
  The name of the parameter of a procedure that receives the array for
  the parameters that are copied out.
*/
static const char OUT_ARRAY[]= "$lang_js_out";

/* Numbers hold integers exactly up to 2^53 - 1 */
static const long long MAX_SAFE_INTEGER= 9007199254740991LL;


static void set_error(Js_error *error, int line, const char *format, ...)
{
  va_list args;
  va_start(args, format);
  vsnprintf(error->message, sizeof(error->message), format, args);
  va_end(args);
  error->line= line;
  error->interrupted= false;
}


/*
  The name of a parameter is placed in the source text of the function,
  so it must have the form of an identifier. Characters outside ASCII
  pass: none of them is syntax, and the test compilation in
  check_parameter() refuses those that an identifier cannot contain.
*/
static bool has_identifier_form(const char *name)
{
  if (!*name || (*name >= '0' && *name <= '9'))
    return false;
  for (const unsigned char *c= (const unsigned char*) name; *c; c++)
  {
    if (!(*c >= 0x80 || *c == '_' || *c == '$' ||
          (*c >= '0' && *c <= '9') ||
          (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z')))
      return false;
  }
  return true;
}


class Js_routine_quickjs: public Js_routine
{
  JSRuntime *m_rt;
  JSContext *m_ctx;
  JSValue m_function;
  std::string m_name;
  unsigned m_param_count;
  bool m_is_procedure;
  unsigned m_out_count;                /* Parameters that are copied out */
  const Js_limits *m_limits;           /* Of the entry that is running */
  std::vector<JSValue> m_args;
  /* What the result of the last call points into */
  std::vector<JSValue> m_held_values;
  std::vector<const char*> m_held_strings;

  static int interrupt_handler(JSContext *, void *opaque)
  {
    const Js_limits *limits= ((Js_routine_quickjs*) opaque)->m_limits;
    return limits && limits->interrupted &&
           limits->interrupted(limits->interrupt_arg);
  }

  void enter(const Js_limits &limits)
  {
    m_limits= &limits;
    /* The thread, and with it the stack, can differ from the last entry */
    JS_UpdateStackTop(m_rt);
    JS_SetMaxStackSize(m_rt, limits.stack_size);
  }

  void leave()
  {
    m_limits= NULL;
  }

  void release_result()
  {
    for (const char *text : m_held_strings)
      JS_FreeCString(m_ctx, text);
    m_held_strings.clear();
    for (JSValue &value : m_held_values)
      JS_FreeValue(m_ctx, value);
    m_held_values.clear();
  }

  /*
    The line of the body that a stack trace names first. A frame of the
    body has the form "at <function> (<name>:<line>:<column>)" or
    "at <name>:<line>:<column>".
  */
  int line_of_stack(const char *stack) const
  {
    for (const char *pos= stack; (pos= strstr(pos, m_name.c_str())); pos++)
    {
      const char *end= pos + m_name.length();
      if (*end == ':' && end[1] >= '0' && end[1] <= '9')
        return atoi(end + 1);
    }
    return 0;
  }

  /* Move the pending exception of the context to *error */
  void take_exception(Js_error *error)
  {
    JSValue exception= JS_GetException(m_ctx);
    const bool interrupted= m_limits && m_limits->interrupted &&
                            m_limits->interrupted(m_limits->interrupt_arg);
    int line= 0;

    if (JS_IsError(exception))
    {
      JSValue stack= JS_GetPropertyStr(m_ctx, exception, "stack");
      if (JS_IsString(stack))
      {
        const char *text= JS_ToCString(m_ctx, stack);
        if (text)
        {
          line= line_of_stack(text);
          JS_FreeCString(m_ctx, text);
        }
      }
      JS_FreeValue(m_ctx, stack);
    }

    /* The text of a thrown object can come from code of the body */
    const char *text= interrupted ? NULL : JS_ToCString(m_ctx, exception);
    if (JS_IsNull(exception) && !interrupted)
    {
      /* What the engine throws when it has no memory for an error object */
      if (text)
        JS_FreeCString(m_ctx, text);
      set_error(error, line, "out of memory");
    }
    else if (text)
    {
      set_error(error, line, "%s", *text ? text : "exception");
      JS_FreeCString(m_ctx, text);
    }
    else
    {
      JS_FreeValue(m_ctx, JS_GetException(m_ctx));
      set_error(error, line, interrupted ? "interrupted" :
                "exception without a readable message");
    }
    error->interrupted= interrupted;
    JS_FreeValue(m_ctx, exception);
  }

  /* A parameter name that the language refuses, for example "class" */
  bool check_parameter(const char *name, Js_error *error)
  {
    if (!has_identifier_form(name))
    {
      set_error(error, 0, "parameter name '%s' is not an identifier", name);
      return true;
    }
    std::string source= std::string("(function(") + name + "){})";
    JSValue function= JS_Eval(m_ctx, source.c_str(), source.length(),
                              "parameter",
                              JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_STRICT |
                              JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(function))
    {
      JS_FreeValue(m_ctx, JS_GetException(m_ctx));
      set_error(error, 0, "parameter name '%s' cannot be used as an "
                "identifier", name);
      return true;
    }
    JS_FreeValue(m_ctx, function);
    return false;
  }

  JSValue to_engine(const Js_value &value)
  {
    switch (value.kind) {
    case Js_value::K_NULL:
      return JS_NULL;
    case Js_value::K_BOOL:
      return JS_NewBool(m_ctx, value.i != 0);
    case Js_value::K_INT:
      if (value.i >= -MAX_SAFE_INTEGER && value.i <= MAX_SAFE_INTEGER)
        return JS_NewInt64(m_ctx, value.i);
      return JS_NewBigInt64(m_ctx, value.i);
    case Js_value::K_UINT:
      if (value.u <= (unsigned long long) MAX_SAFE_INTEGER)
        return JS_NewInt64(m_ctx, (long long) value.u);
      return JS_NewBigUint64(m_ctx, value.u);
    case Js_value::K_DOUBLE:
      return JS_NewFloat64(m_ctx, value.d);
    case Js_value::K_STRING:
      return JS_NewStringLen(m_ctx, value.str, value.length);
    case Js_value::K_BYTES:
      return JS_NewUint8ArrayCopy(m_ctx, (const uint8_t*) value.str,
                                  value.length);
    case Js_value::K_FLOAT32:
    {
      JSValue buffer= JS_NewArrayBufferCopy(m_ctx, (const uint8_t*) value.str,
                                            value.length);
      if (JS_IsException(buffer))
        return buffer;
      JSValue array= JS_NewTypedArray(m_ctx, 1, &buffer,
                                      JS_TYPED_ARRAY_FLOAT32);
      JS_FreeValue(m_ctx, buffer);
      return array;
    }
    case Js_value::K_JSON:
    {
      /* The parser needs a terminating zero after the text */
      std::string text(value.str, value.length);
      return JS_ParseJSON(m_ctx, text.c_str(), text.length(), "argument");
    }
    }
    return JS_UNDEFINED;
  }

  /* Keep `text` (a string value) as the result */
  bool string_result(JSValue text, Js_value *result, Js_error *error)
  {
    size_t length;
    const char *held= JS_ToCStringLen(m_ctx, &length, text);
    JS_FreeValue(m_ctx, text);
    if (!held)
    {
      take_exception(error);
      return true;
    }
    m_held_strings.push_back(held);
    result->kind= Js_value::K_STRING;
    result->str= held;
    result->length= length;
    return false;
  }

  /* Takes over `value` */
  bool to_server(JSValue value, Js_value *result, Js_error *error)
  {
    result->str= NULL;
    result->length= 0;
    result->i= 0;

    if (JS_IsNull(value) || JS_IsUndefined(value))
    {
      result->kind= Js_value::K_NULL;
      return false;
    }
    if (JS_IsSymbol(value) || JS_IsFunction(m_ctx, value))
    {
      set_error(error, 0, "the result is a %s: it has no SQL value",
                JS_IsSymbol(value) ? "symbol" : "function");
      JS_FreeValue(m_ctx, value);
      return true;
    }
    if (JS_IsPromise(value))
    {
      JS_FreeValue(m_ctx, value);
      set_error(error, 0, "the result is a promise: asynchronous code is "
                "not supported");
      return true;
    }
    if (JS_IsBool(value))
    {
      result->kind= Js_value::K_BOOL;
      result->i= JS_VALUE_GET_BOOL(value);
      return false;
    }
    if (JS_IsNumber(value))
    {
      if (JS_VALUE_GET_TAG(value) == JS_TAG_INT)
      {
        result->kind= Js_value::K_INT;
        result->i= JS_VALUE_GET_INT(value);
      }
      else
      {
        result->kind= Js_value::K_DOUBLE;
        JS_ToFloat64(m_ctx, &result->d, value);
      }
      return false;
    }
    if (JS_IsString(value) || JS_IsBigInt(value))
      return string_result(value, result, error);

    /* An object */
    size_t offset= 0, length= 0;
    uint8_t *bytes= NULL;
    if (JS_IsArrayBuffer(value))
    {
      bytes= JS_GetArrayBuffer(m_ctx, &length, value);
      m_held_values.push_back(value);
    }
    else if (JS_GetTypedArrayType(value) >= 0)
    {
      JSValue buffer= JS_GetTypedArrayBuffer(m_ctx, value, &offset, &length,
                                             NULL);
      JS_FreeValue(m_ctx, value);
      if (!JS_IsException(buffer))
      {
        size_t buffer_length;
        bytes= JS_GetArrayBuffer(m_ctx, &buffer_length, buffer);
        m_held_values.push_back(buffer);
      }
    }
    else
    {
      JSValue text= JS_JSONStringify(m_ctx, value, JS_UNDEFINED, JS_UNDEFINED);
      JS_FreeValue(m_ctx, value);
      if (JS_IsException(text))
      {
        take_exception(error);
        return true;
      }
      if (!JS_IsString(text))
      {
        JS_FreeValue(m_ctx, text);
        set_error(error, 0, "the result has no JSON form");
        return true;
      }
      return string_result(text, result, error);
    }
    if (!bytes && length)
    {
      /* A detached buffer */
      take_exception(error);
      return true;
    }
    if (!bytes)
      JS_FreeValue(m_ctx, JS_GetException(m_ctx));
    result->kind= Js_value::K_BYTES;
    result->str= bytes ? (const char*) bytes + offset : "";
    result->length= length;
    return false;
  }

public:
  Js_routine_quickjs():
    m_rt(NULL), m_ctx(NULL), m_function(JS_UNDEFINED), m_param_count(0),
    m_is_procedure(false), m_out_count(0), m_limits(NULL)
  { }

  ~Js_routine_quickjs() override
  {
    if (m_ctx)
    {
      release_result();
      JS_FreeValue(m_ctx, m_function);
      JS_FreeContext(m_ctx);
    }
    if (m_rt)
      JS_FreeRuntime(m_rt);
  }

  bool init(const Js_routine_def &def, const Js_limits &limits,
            Js_error *error)
  {
    m_name= def.name;
    m_param_count= def.param_count;
    m_is_procedure= def.is_procedure;

    if (!(m_rt= JS_NewRuntime()))
    {
      set_error(error, 0, "out of memory");
      return true;
    }
    if (def.memory_limit)
      JS_SetMemoryLimit(m_rt, def.memory_limit);
    JS_SetInterruptHandler(m_rt, interrupt_handler, this);
    enter(limits);
    if (!(m_ctx= JS_NewContext(m_rt)))
    {
      leave();
      set_error(error, 0, "the memory limit of %zu bytes is too small for "
                "a routine", def.memory_limit);
      return true;
    }

    /*
      The function starts on the first line of the body, so that a line
      number of the engine is a line number of the body.

      A procedure gets one more parameter, an array of the host. The
      body runs in a try block whose finally part stores the parameters
      that are copied out in the array: they are stored also after a
      return in the body. A return in the finally part would do the same
      but would discard a pending exception.
    */
    std::string copy_out;
    std::string source= "(function(";
    for (unsigned i= 0; i < def.param_count; i++)
    {
      if (check_parameter(def.param_names[i], error))
      {
        leave();
        return true;
      }
      if (!strcmp(def.param_names[i], OUT_ARRAY))
      {
        set_error(error, 0, "parameter name '%s' is reserved", OUT_ARRAY);
        leave();
        return true;
      }
      if (i)
        source+= ",";
      source+= def.param_names[i];
      if (m_is_procedure && def.param_out[i])
      {
        copy_out+= std::string(OUT_ARRAY) + "[" +
                   std::to_string(m_out_count++) + "]=" +
                   def.param_names[i] + ";";
      }
    }
    if (m_is_procedure)
    {
      source+= def.param_count ? "," : "";
      source+= OUT_ARRAY;
      source+= "){try{";
      source.append(def.body, def.body_length);
      source+= "\n}finally{" + copy_out + "}})";
    }
    else
    {
      source+= "){";
      source.append(def.body, def.body_length);
      source+= "\n})";
    }

    m_function= JS_Eval(m_ctx, source.c_str(), source.length(),
                        m_name.c_str(),
                        JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_STRICT);
    bool failed= JS_IsException(m_function);
    if (failed)
    {
      m_function= JS_UNDEFINED;
      take_exception(error);
    }
    else if (!JS_IsFunction(m_ctx, m_function))
    {
      /* The text closes the function and continues with something else */
      set_error(error, 0, "the body is not the body of one function");
      failed= true;
    }
    leave();
    return failed;
  }

  bool call(const Js_value *args, Js_value *results, const Js_limits &limits,
            Js_error *error) override
  {
    release_result();
    enter(limits);

    bool failed= false;
    JSValue out_array= JS_UNDEFINED;
    m_args.clear();
    for (unsigned i= 0; i < m_param_count && !failed; i++)
    {
      JSValue value= to_engine(args[i]);
      if (JS_IsException(value))
      {
        take_exception(error);
        failed= true;
      }
      else
        m_args.push_back(value);
    }
    if (!failed && m_is_procedure)
    {
      out_array= JS_NewArray(m_ctx);
      if (JS_IsException(out_array))
      {
        out_array= JS_UNDEFINED;
        take_exception(error);
        failed= true;
      }
      else
        m_args.push_back(JS_DupValue(m_ctx, out_array));
    }

    if (!failed)
    {
      JSValue value= JS_Call(m_ctx, m_function, JS_UNDEFINED,
                             (int) m_args.size(), m_args.data());
      if (JS_IsException(value))
      {
        take_exception(error);
        failed= true;
      }
      else if (!m_is_procedure)
        failed= to_server(value, results, error);
      else
      {
        /* What a procedure returns is not used */
        JS_FreeValue(m_ctx, value);
        for (unsigned i= 0; i < m_out_count && !failed; i++)
        {
          JSValue out= JS_GetPropertyUint32(m_ctx, out_array, i);
          if (JS_IsException(out))
          {
            take_exception(error);
            failed= true;
          }
          else
            failed= to_server(out, &results[i], error);
        }
      }
    }

    for (JSValue &value : m_args)
      JS_FreeValue(m_ctx, value);
    m_args.clear();
    JS_FreeValue(m_ctx, out_array);
    leave();
    return failed;
  }
};


Js_routine *js_engine_compile(const Js_routine_def &def,
                              const Js_limits &limits, Js_error *error)
{
  Js_routine_quickjs *routine= new (std::nothrow) Js_routine_quickjs();
  if (!routine)
  {
    set_error(error, 0, "out of memory");
    return NULL;
  }
  if (routine->init(def, limits, error))
  {
    delete routine;
    return NULL;
  }
  return routine;
}
