# lang_js

JavaScript as a language for MariaDB stored routines.

```sql
CREATE FUNCTION discount(price DECIMAL(10,2), percent INT) RETURNS DECIMAL(10,2)
  LANGUAGE JAVASCRIPT DETERMINISTIC NO SQL AS $$
    const p = Number(price);
    return (p - p * percent / 100).toFixed(2);
$$;

SELECT discount(price, 15) FROM products;

CREATE PROCEDURE split_name(IN full VARCHAR(100), OUT first VARCHAR(50), OUT last VARCHAR(50))
  LANGUAGE JAVASCRIPT AS $$
    [first, ...last] = full.trim().split(/\s+/);
    last = last.join(' ');
$$;

CALL split_name('Ada King Lovelace', @first, @last);
```

Status: prototype.

| Routine kind | State |
|---|---|
| Scalar function | Implemented |
| Procedure with IN, OUT and INOUT parameters | Implemented. No SQL from the body, no result sets |
| Aggregate function, trigger, event | Not available in the server interface |

## Requirements

| Item | Value |
|---|---|
| Server | A MariaDB server tree with the language plugin interface (`include/mysql/plugin_language.h`, plugin type `LANGUAGE`) |
| Engine | QuickJS-ng, vendored in [third_party/quickjs](third_party/quickjs/README.md). No download at build time |
| Compiler | C11 and the C++ standard of the server |

## Plugins of the library

| Plugin | Type | Purpose |
|---|---|---|
| `lang_js` | DAEMON | System and status variables |
| `JAVASCRIPT` | LANGUAGE | The language name in `LANGUAGE JAVASCRIPT` |
| `JS` | LANGUAGE | Second name of the same language |

| System variable | Scope | Default | Content |
|---|---|---|---|
| `lang_js_max_memory` | Global | 16777216 | Bytes that one routine of one session can use. 0: no limit. A routine reads the value when a session uses it for the first time |

| Status variable | Content |
|---|---|
| `Lang_js_engine` | Name of the engine |
| `Lang_js_engine_version` | Version of the engine |

## The body

| Topic | Rule |
|---|---|
| Form | The body of a function. The parameters are the SQL parameters, in the spelling of the declaration. `return` gives the result |
| No `return`, `return` without a value | The result of a function is NULL |
| Procedure | An OUT or INOUT parameter is assigned by its name. The caller gets what the parameter holds when the body ends, also after a `return`. An OUT parameter starts as `null`. What the body returns is not used. After an exception the variables of the caller keep their values |
| Mode | Strict mode |
| Parameter names | Identifiers of the language that are not reserved words. Other names are refused at `CREATE`. `$lang_js_out` is reserved |
| Character set | The body is read in the character set of the client that created the routine and converted to UTF-8 |
| Line numbers | Lines of the body as written; the line that holds the opening quote is line 1 |
| State | A routine has its own global object per session. It is kept between calls. It is not shared with other routines or other sessions |
| Not available | Modules (`import`), file, network and process access, `console`, asynchronous results (a returned promise is an error) |

## Values

| SQL type | Argument in JavaScript | Accepted as result |
|---|---|---|
| NULL | `null` | `null`, `undefined` |
| TINYINT to INT, BOOLEAN, YEAR, BIT | Number | Number, boolean, BigInt, numeric string |
| BIGINT | Number inside the safe integer range (2^53 - 1), BigInt outside | Number, BigInt |
| FLOAT, DOUBLE | Number | Number. NaN and the infinities are an error |
| DECIMAL | String | String, Number |
| DATE, TIME, DATETIME, TIMESTAMP | String | String |
| CHAR, VARCHAR, TEXT | String | String; a Number or BigInt as its digits; an object or array as JSON text |
| BINARY, VARBINARY, BLOB | `Uint8Array` | Typed array, `ArrayBuffer`, String |
| VECTOR | `Float32Array` | `Float32Array` of the declared dimension |
| JSON | The parsed value | Object or array, serialised with `JSON.stringify` |
| UUID, INET4, INET6 | String | String |

The server converts the result to the declared return type under the
rules of an assignment in a routine: with a strict `sql_mode` in the
definition, a value that does not fit is an error. The same holds for
the values of OUT and INOUT parameters.

The server stores a return type `JSON` as `LONGTEXT`. A scalar result of
such a function is stored as it is, not as JSON text: `return 'a'` gives
`a`. `return JSON.stringify(value)` gives JSON text for every value.

## Limits

| Limit | Behaviour |
|---|---|
| Time | `KILL QUERY`, `KILL CONNECTION` and `max_statement_time` stop running code. The code cannot catch the interruption |
| Memory | `lang_js_max_memory` per routine and session. An allocation beyond it fails with `out of memory`; the routine stays usable |
| Stack | The engine uses the stack that the server thread has left at the call, less a reserve of 48 KiB. Deeper recursion raises `RangeError`. The depth depends on `thread_stack` and on the statement that calls the function |

## Errors

| Case | SQL error |
|---|---|
| The body does not compile, at `CREATE` | `ER_PARSE_ERROR` with the message of the engine and the line |
| The body does not compile when a session loads the routine (for example under a smaller memory limit) | `ER_SP_PROC_TABLE_CORRUPT` from the server; the message of the plugin is in `SHOW WARNINGS` |
| Exception at the call | `ER_UNKNOWN_ERROR` with the text of the exception and the line |
| Result without an SQL value (NaN, symbol, function, promise) | `ER_UNKNOWN_ERROR` |
| Result that does not fit the return type | The conversion error of the server |

## Known limitations

| Topic | State |
|---|---|
| Body that closes the function | A body such as `return 1; }); (function () {` compiles when the text as a whole evaluates to a function. The body is not checked to be the body of one function |
| Line of a `null` literal access | For a property read on a literal directly after a `case` label, the engine reports the line of the `switch` |
| Declarations in a procedure body | The body of a procedure runs inside a `try` block. A `let` or `const` with the name of a parameter is accepted there and hides the parameter; in a function it is a syntax error |
| `Date` results | A `Date` is serialised as a JSON string, not converted to a temporal value |
| Memory accounting | Memory of the engine is not counted in the memory of the session |
| Memory per session | Each routine that a session uses has a runtime of its own |

## Source layout

| Path | Content |
|---|---|
| `plugin.cc` | `maria_declare_plugin` block and the `Language_handler` |
| `lang_js.cc`, `lang_js.h` | Start, stop, system and status variables |
| `js_routine.cc`, `js_routine.h` | `Language_routine` of the server: definition, arguments and result between server types and the engine interface; stack limit; kill state |
| `engine/js_engine.h` | Interface between the server-facing code and the engine, with value types of its own |
| `engine/quickjs/` | Implementation of the interface for QuickJS-ng: one runtime and one context per compiled routine |
| `third_party/quickjs/` | Vendored engine source |
| `mysql-test/lang_js/` | MTR suite |
| `bench/` | Benchmark runner |

Server headers are included in the plugin root only. Engine headers are
included below `engine/` only.

## Build

The plugin builds inside a server tree. MariaDB's CMake discovers any
`plugin/*` subdirectory.

```bash
ln -s /path/to/lang_js <server>/plugin/lang_js
echo plugin/lang_js >> <server>/.git/info/exclude
cmake <build-dir>                       # configure again: finds the plugin
cmake --build <build-dir> -j <jobs> --target lang_js
```

## Tests

```bash
cd <build-dir>/mysql-test
perl mariadb-test-run.pl --suite=lang_js --force
```

| Test | Covers |
|---|---|
| `lang_js` | The three plugins, the library name, system and status variables |
| `js_function` | Body forms, both language names, catalog, use in statements, prepared statements and SQL routines, strict mode, state per session and routine, replace and drop |
| `js_types` | Every argument type; results converted to the return type; binary, VECTOR and JSON values; body character set |
| `js_errors` | Compile errors with line, parameter names, exceptions with line, results without an SQL value, absence of modules and host objects |
| `js_limits` | Statement timeout, `KILL QUERY`, recursion limit, memory limit |
| `js_procedure` | OUT and INOUT parameters, types, early return, calls from SQL routines and prepared statements, errors |
| `js_binlog` | Logged form of the definitions; statement and row logging of calls |
| `js_rpl` | Definitions and calls on a replica, in each binlog format |
| `js_dump` | Dump and restore of functions and procedures |

## Benchmark

```bash
bench/run.sh -b <release-build-dir>
```

Compares a function in JavaScript with the same function in SQL and with
the native expression, one call per row, and the throughput of several
connections. Options are in the head of [bench/run.sh](bench/run.sh).
Results are written to `bench/results/` (not tracked).
