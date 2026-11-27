# lang_js

JavaScript as a language for MariaDB stored routines:
`CREATE FUNCTION ... LANGUAGE JAVASCRIPT AS $$ ... $$`.

Status: prototype. The plugin registers the language; routine bodies are
not compiled yet, and every `CREATE` in the language is refused.

## Requirements

| Item | Value |
|---|---|
| Server | A MariaDB server tree with the language plugin interface (`include/mysql/plugin_language.h`, plugin type `LANGUAGE`) |
| Engine | QuickJS-ng, vendored in [third_party/quickjs](third_party/quickjs/README.md). No download at build time |
| Compiler | C11 and the C++ standard of the server |

## Plugins of the library

| Plugin | Type | Purpose |
|---|---|---|
| `lang_js` | DAEMON | Status variables |
| `JAVASCRIPT` | LANGUAGE | The language name in `LANGUAGE JAVASCRIPT` |
| `JS` | LANGUAGE | Second name of the same language |

| Status variable | Content |
|---|---|
| `Lang_js_engine` | Name of the engine |
| `Lang_js_engine_version` | Version of the engine |

## Source layout

| Path | Content |
|---|---|
| `plugin.cc` | `maria_declare_plugin` block and the `Language_handler` |
| `lang_js.cc`, `lang_js.h` | Start, stop, status variables |
| `engine/js_engine.h` | Interface between the server-facing code and the engine |
| `engine/quickjs/` | Implementation of the interface for QuickJS-ng |
| `third_party/quickjs/` | Vendored engine source |
| `mysql-test/lang_js/` | MTR suite |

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
| `lang_js` | The three plugins, the library name, the status variables |
| `routine_refused` | `CREATE FUNCTION` and `CREATE PROCEDURE` in both language names are refused and leave no routine |
