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
  A routine in JavaScript: the Language_routine of the server on one
  side, the Js_routine of the engine on the other. This file converts the
  definition, the arguments and the result between the two.
*/

#define MYSQL_SERVER

#include <my_global.h>
#include <sql_class.h>
#include <sp_pcontext.h>
#include <sp_rcontext.h>
#include <sql_type_json.h>
#include <sql_type_vector.h>
#include <mysql/plugin_language.h>
#include <cmath>
#include <new>
#include <vector>
#include "js_routine.h"
#include "lang_js.h"
#include "engine/js_engine.h"


/*
  Stack that the engine does not use: for the functions of the engine
  that run at its limit, and for the server code that stores the result.
*/
static const long STACK_RESERVE= 48 * 1024;

/* Below this size the engine is not entered */
static const long STACK_MIN_FOR_ENGINE= 32 * 1024;


static bool is_interrupted(void *thd)
{
  /* KILL QUERY and a statement timeout are not "hard" kill levels */
  return thd_kill_level((THD*) thd) != THD_IS_NOT_KILLED;
}


/*
  The stack that the thread has left is the limit of the engine: the
  engine counts from the frame that enters it.

  @retval false  OK, *limits is filled
  @retval true   Not enough stack, error reported
*/
static bool engine_limits(THD *thd, Js_limits *limits)
{
  char here;
  long used= available_stack_size(thd->thread_stack, &here);
  long left= (long) my_thread_stack_size - used - STACK_RESERVE;
  if (left < STACK_MIN_FOR_ENGINE)
  {
    my_error(ER_STACK_OVERRUN_NEED_MORE, MYF(0), used,
             (long) my_thread_stack_size,
             STACK_RESERVE + STACK_MIN_FOR_ENGINE);
    return true;
  }
  limits->stack_size= (size_t) left;
  limits->interrupted= is_interrupted;
  limits->interrupt_arg= thd;
  return false;
}


static bool is_utf8(CHARSET_INFO *cs)
{
  return my_charset_same(cs, &my_charset_utf8mb4_bin) ||
         my_charset_same(cs, &my_charset_utf8mb3_bin);
}


class Language_routine_js: public Language_routine
{
  Js_routine *m_routine;
  uint m_param_count;
  Js_value *m_args;
  /*
    One per parameter: the value as read, and converted to UTF-8. In a
    vector, because an array of String made with new[] is memory of the
    statement.
  */
  std::vector<String> m_value_buffers;
  std::vector<String> m_utf8_buffers;
  /*
    Per parameter: declared as JSON. The field of a parameter has the
    type of the string that stores the JSON text.
  */
  std::vector<bool> m_param_json;
  bool m_is_procedure;
  /* Procedure, per parameter: the mode */
  std::vector<sp_variable::enum_mode> m_param_mode;
  uint m_out_count;
  Js_value *m_results;           /* Procedure: one per OUT, INOUT parameter */
  LEX_CSTRING m_name;            /* schema.name, for messages */

  /* The value of a parameter, in the form of the engine interface */
  bool argument(Field *field, uint i, Js_value *value)
  {
    value->str= NULL;
    value->length= 0;
    value->i= 0;

    if (field->is_null())
    {
      value->kind= Js_value::K_NULL;
      return false;
    }

    const Type_handler *handler= field->type_handler();
    String *buffer= &m_value_buffers[i];

    if (handler == &type_handler_vector)
    {
      String *bytes= field->val_str(buffer);
      value->kind= Js_value::K_FLOAT32;
      value->str= bytes->ptr();
      value->length= bytes->length();
      return false;
    }

    switch (field->cmp_type()) {
    case INT_RESULT:
      if (field->is_unsigned())
      {
        value->kind= Js_value::K_UINT;
        value->u= (ulonglong) field->val_int();
      }
      else
      {
        value->kind= Js_value::K_INT;
        value->i= field->val_int();
      }
      return false;
    case REAL_RESULT:
      value->kind= Js_value::K_DOUBLE;
      value->d= field->val_real();
      return false;
    case DECIMAL_RESULT:
    case TIME_RESULT:
    case STRING_RESULT:
    {
      String *text= field->val_str(buffer);
      if (field->cmp_type() == STRING_RESULT &&
          text->charset() == &my_charset_bin)
      {
        value->kind= Js_value::K_BYTES;
      }
      else
      {
        value->kind= m_param_json[i] ? Js_value::K_JSON : Js_value::K_STRING;
        if (!is_utf8(text->charset()))
        {
          uint errors;
          String *utf8= &m_utf8_buffers[i];
          if (utf8->copy(text->ptr(), text->length(), text->charset(),
                         &my_charset_utf8mb4_bin, &errors))
            return true;                        /* Out of memory, reported */
          text= utf8;
        }
      }
      value->str= text->ptr();
      value->length= text->length();
      return false;
    }
    case ROW_RESULT:
      break;
    }
    my_error(ER_NOT_SUPPORTED_YET, MYF(0),
             "A parameter of this type in JavaScript");
    return true;
  }

  /* Store a result of the engine in a field of the server */
  bool store(THD *thd, const Js_value &value, Field *field)
  {
    if (value.kind == Js_value::K_NULL)
    {
      field->set_null();
      return false;
    }
    field->set_notnull();
    switch (value.kind) {
    case Js_value::K_BOOL:
    case Js_value::K_INT:
      field->store(value.i, false);
      break;
    case Js_value::K_DOUBLE:
      if (!std::isfinite(value.d))
      {
        my_printf_error(ER_UNKNOWN_ERROR, "JavaScript: %s: the result is "
                        "%s, which has no SQL value", MYF(0), m_name.str,
                        std::isnan(value.d) ? "NaN" : "an infinity");
        return true;
      }
      field->store(value.d);
      break;
    case Js_value::K_STRING:
      field->store(value.str, value.length, &my_charset_utf8mb4_bin);
      break;
    case Js_value::K_BYTES:
      field->store(value.str, value.length, &my_charset_bin);
      break;
    default:
      DBUG_ASSERT(0);
      field->set_null();
    }
    return thd->is_error();
  }

  void report(THD *thd, uint sql_error, const Js_error &error)
  {
    if (error.interrupted || thd->killed)
    {
      /* The error is the one of KILL or of the timeout */
      thd->send_kill_message();
      return;
    }
    if (error.line)
      my_printf_error(sql_error, "JavaScript: %s: %s at line %d", MYF(0),
                      m_name.str, error.message, error.line);
    else
      my_printf_error(sql_error, "JavaScript: %s: %s", MYF(0),
                      m_name.str, error.message);
  }

public:
  Language_routine_js():
    m_routine(NULL), m_param_count(0), m_args(NULL), m_is_procedure(false),
    m_out_count(0), m_results(NULL), m_name(null_clex_str)
  { }

  ~Language_routine_js() override
  {
    delete m_routine;
    delete [] m_args;
    delete [] m_results;
    my_free(const_cast<char*>(m_name.str));
  }

  bool init(THD *thd, const Language_routine_def &def)
  {
    if (def.aggregate)
    {
      my_error(ER_NOT_SUPPORTED_YET, MYF(0),
               "An aggregate function in JavaScript");
      return true;
    }
    m_is_procedure= !def.returns;

    /* schema.name */
    size_t name_length= def.db.length + 1 + def.name.length;
    char *name= (char*) my_malloc(PSI_NOT_INSTRUMENTED, name_length + 1,
                                  MYF(MY_WME));
    if (!name)
      return true;
    my_snprintf(name, name_length + 1, "%s.%s", def.db.str, def.name.str);
    m_name.str= name;
    m_name.length= name_length;

    m_param_count= def.params->context_var_count();
    m_args= new (std::nothrow) Js_value[m_param_count + 1];
    m_value_buffers= std::vector<String>(m_param_count);
    m_utf8_buffers= std::vector<String>(m_param_count);
    m_param_json= std::vector<bool>(m_param_count);
    m_param_mode= std::vector<sp_variable::enum_mode>(m_param_count);
    bool *param_out= (bool*) thd->alloc(sizeof(bool) * (m_param_count + 1));
    const char **param_names=
      (const char**) thd->alloc(sizeof(char*) * (m_param_count + 1));
    if (!m_args || !param_names || !param_out)
    {
      my_error(ER_OUTOFMEMORY, MYF(0),
               (int) (m_param_count * sizeof(Js_value)));
      return true;
    }
    for (uint i= 0; i < m_param_count; i++)
    {
      const sp_variable *param= def.params->get_context_variable(i);
      if (param->type_handler()->cmp_type() == ROW_RESULT)
      {
        my_error(ER_NOT_SUPPORTED_YET, MYF(0),
                 "A parameter of this type in JavaScript");
        return true;
      }
      m_param_mode[i]= param->mode;
      param_out[i]= param->mode != sp_variable::MODE_IN;
      if (param_out[i])
        m_out_count++;
      m_param_json[i]= Type_handler_json_common::
                       is_json_type_handler(param->type_handler());
      /* The name of a parameter is in the character set of identifiers */
      param_names[i]= thd->strmake(param->name.str, param->name.length);
      if (!param_names[i])
        return true;
    }

    /* The engine reads UTF-8 */
    String body;
    const char *body_text= def.body.str;
    size_t body_length= def.body.length;
    if (!is_utf8(def.body_charset) && def.body_charset != &my_charset_bin)
    {
      uint errors;
      if (body.copy(def.body.str, def.body.length, def.body_charset,
                    &my_charset_utf8mb4_bin, &errors))
        return true;
      body_text= body.ptr();
      body_length= body.length();
    }

    Js_routine_def js_def;
    js_def.name= m_name.str;
    js_def.param_names= param_names;
    js_def.param_count= m_param_count;
    js_def.is_procedure= m_is_procedure;
    js_def.param_out= param_out;
    js_def.body= body_text;
    js_def.body_length= body_length;
    js_def.memory_limit= (size_t) lang_js_max_memory();

    if (m_is_procedure &&
        !(m_results= new (std::nothrow) Js_value[m_out_count + 1]))
    {
      my_error(ER_OUTOFMEMORY, MYF(0), (int) (m_out_count * sizeof(Js_value)));
      return true;
    }

    Js_limits limits;
    if (engine_limits(thd, &limits))
      return true;

    Js_error error;
    if (!(m_routine= js_engine_compile(js_def, limits, &error)))
    {
      report(thd, ER_PARSE_ERROR, error);
      return true;
    }
    return false;
  }

  bool call_function(THD *thd, const Language_call &call) override
  {
    DBUG_ASSERT(call.params->argument_count() == m_param_count);

    for (uint i= 0; i < m_param_count; i++)
    {
      if (argument(call.params->get_parameter(i)->field, i, &m_args[i]))
        return true;
    }

    Js_limits limits;
    if (engine_limits(thd, &limits))
      return true;

    Js_value result;
    Js_error error;
    if (m_routine->call(m_args, &result, limits, &error))
    {
      report(thd, ER_UNKNOWN_ERROR, error);
      return true;
    }
    return store(thd, result, call.return_value);
  }

  bool call_procedure(THD *thd, const Language_call &call) override
  {
    DBUG_ASSERT(call.params->argument_count() == m_param_count);

    for (uint i= 0; i < m_param_count; i++)
    {
      if (m_param_mode[i] == sp_variable::MODE_OUT)
      {
        /* An OUT parameter starts as NULL, whatever the caller passed */
        m_args[i].kind= Js_value::K_NULL;
        m_args[i].str= NULL;
        m_args[i].length= 0;
        m_args[i].i= 0;
      }
      else if (argument(call.params->get_parameter(i)->field, i, &m_args[i]))
        return true;
    }

    Js_limits limits;
    if (engine_limits(thd, &limits))
      return true;

    Js_error error;
    if (m_routine->call(m_args, m_results, limits, &error))
    {
      report(thd, ER_UNKNOWN_ERROR, error);
      return true;
    }

    /*
      The values go to the fields of the parameters; the server passes
      them on to the caller. They are stored with the rules of an
      assignment in a routine, as the result of a function is.
    */
    Sp_eval_expr_state state(thd);
    for (uint i= 0, out= 0; i < m_param_count; i++)
    {
      if (m_param_mode[i] == sp_variable::MODE_IN)
        continue;
      if (store(thd, m_results[out++], call.params->get_parameter(i)->field))
        return true;
    }
    return false;
  }
};


Language_routine *lang_js_compile(THD *thd, const Language_routine_def &def)
{
  Language_routine_js *routine= new (std::nothrow) Language_routine_js();
  if (!routine)
  {
    my_error(ER_OUTOFMEMORY, MYF(0), (int) sizeof(Language_routine_js));
    return NULL;
  }
  if (routine->init(thd, def))
  {
    delete routine;
    return NULL;
  }
  return routine;
}
