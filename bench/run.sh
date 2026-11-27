#!/usr/bin/env bash
# Benchmark of JavaScript functions against the same work in SQL.
#
# Usage: bench/run.sh [options] [-- mariadb client options...]
#
#   -b BUILD_DIR  start a server from this MariaDB build tree (through MTR,
#                 with the plugin loaded), run against it, shut it down.
#                 lang_python is loaded too when the tree has it
#   -n RUNS       repetitions per case (default 5); the median is reported
#   -r ROWS       rows per case (default 100000)
#   -j LIST       connection counts for the concurrent part
#                 (default "1 2 4 8"; "" skips it)
#   -l LABEL      label of this run (default: git short hash, "+" if the
#                 working tree has changes)
#   -o DIR        directory for the CSV files (default: bench/results)
#
# Without -b the client options after "--" select a running server that has
# the plugin loaded.
#
# Part 1, one connection: every case is one statement that calls a function
# once per row. The time is taken inside the server (NOW(6) before and
# after); no result travels to the client. Output: DIR/LABEL.csv
# (name,median_s,min_s,max_s,us_per_row,rows,runs).
#
# Part 2, several connections: each connection runs the per-row statement
# of one function kind over ROWS rows; the wall time from the start of the
# first client to the end of the last is measured. Output:
# DIR/LABEL-concurrent.csv (kind,connections,median_s,rows_per_s).
set -euo pipefail

dir=$(cd "$(dirname "$0")" && pwd)
build= runs=5 rows=100000 jobs="1 2 4 8" label= outdir=$dir/results

while getopts "b:n:r:j:l:o:" opt; do
    case $opt in
        b) build=$OPTARG ;;
        n) runs=$OPTARG ;;
        r) rows=$OPTARG ;;
        j) jobs=$OPTARG ;;
        l) label=$OPTARG ;;
        o) outdir=$OPTARG ;;
        *) sed -n '2,29p' "$0"; exit 2 ;;
    esac
done
shift $((OPTIND - 1))

if [ -z "$label" ]; then
    label=$(git -C "$dir" rev-parse --short HEAD 2>/dev/null || echo run)
    git -C "$dir" diff --quiet HEAD 2>/dev/null || label="$label+"
fi

client=mariadb
client_args=("$@")
if [ -n "$build" ]; then
    client=$build/client/mariadb
    sock=$build/mysql-test/var/tmp/mysqld.1.sock
    extra=()
    if [ -e "$build/plugin/lang_python/lang_python.so" ]; then
        extra=(--mysqld=--plugin-load-add=lang_python.so)
    fi
    (cd "$build/mysql-test" &&
     perl mariadb-test-run.pl --suite=lang_js --start-and-exit \
          "${extra[@]}" lang_js) > /dev/null
    client_args=(--no-defaults -S "$sock" -u root)
    trap '"$build/client/mariadb-admin" --no-defaults -S "$sock" -u root shutdown' EXIT
fi
sql() { "$client" "${client_args[@]}" --batch "$@"; }

have_python=$(sql --skip-column-names -e "
    SELECT COUNT(*) FROM INFORMATION_SCHEMA.PLUGINS
    WHERE PLUGIN_NAME = 'py_call' AND PLUGIN_STATUS = 'ACTIVE'")

# name | rows expression | statement
cases=(
"native_number|SELECT SUM(x * 2.0) INTO @r FROM bench.t"
"sql_number|SELECT SUM(bench.sql_double(x)) INTO @r FROM bench.t"
"js_number|SELECT SUM(bench.js_double(x)) INTO @r FROM bench.t"
"native_text|SELECT SUM(LENGTH(UPPER(s))) INTO @r FROM bench.t"
"sql_text|SELECT SUM(LENGTH(bench.sql_upper(s))) INTO @r FROM bench.t"
"js_text|SELECT SUM(LENGTH(bench.js_upper(s))) INTO @r FROM bench.t"
"sql_3args|SELECT SUM(bench.sql_mix(id, x, k)) INTO @r FROM bench.t"
"js_3args|SELECT SUM(bench.js_mix(id, x, k)) INTO @r FROM bench.t"
"sql_loop|SELECT SUM(bench.sql_loop(id % 50)) INTO @r FROM bench.t"
"js_loop|SELECT SUM(bench.js_loop(id % 50)) INTO @r FROM bench.t"
)
if [ "$have_python" = 1 ]; then
    cases+=("py_call_number|SELECT SUM(py_call('bench_js_double', x)) INTO @r FROM bench.t")
fi

{
    cat <<SQL
DROP SCHEMA IF EXISTS bench;
CREATE SCHEMA bench;
CREATE TABLE bench.t (id INT NOT NULL PRIMARY KEY, x DOUBLE NOT NULL,
                      k BIGINT NOT NULL, s VARCHAR(32) NOT NULL);
SET SESSION max_recursive_iterations= $rows + 10;
INSERT INTO bench.t
  WITH RECURSIVE gen (seq) AS
    (SELECT 1 UNION ALL SELECT seq + 1 FROM gen WHERE seq < $rows)
  SELECT seq, seq * 0.25, seq * 1000, CONCAT('row', seq) FROM gen;
CREATE TABLE bench.results (
  seq INT NOT NULL AUTO_INCREMENT PRIMARY KEY,
  name VARCHAR(64) NOT NULL, run INT NOT NULL, seconds DOUBLE NOT NULL);

CREATE FUNCTION bench.sql_double(x DOUBLE) RETURNS DOUBLE DETERMINISTIC NO SQL
  RETURN x * 2.0;
CREATE FUNCTION bench.js_double(x DOUBLE) RETURNS DOUBLE
  LANGUAGE JAVASCRIPT DETERMINISTIC NO SQL AS 'return x * 2.0;';
CREATE FUNCTION bench.sql_upper(s VARCHAR(32)) RETURNS VARCHAR(32) DETERMINISTIC NO SQL
  RETURN UPPER(s);
CREATE FUNCTION bench.js_upper(s VARCHAR(32)) RETURNS VARCHAR(32)
  LANGUAGE JAVASCRIPT DETERMINISTIC NO SQL AS 'return s.toUpperCase();';
CREATE FUNCTION bench.sql_mix(a INT, b DOUBLE, c BIGINT) RETURNS DOUBLE DETERMINISTIC NO SQL
  RETURN a + b * 2.0 + c;
CREATE FUNCTION bench.js_mix(a INT, b DOUBLE, c BIGINT) RETURNS DOUBLE
  LANGUAGE JAVASCRIPT DETERMINISTIC NO SQL AS 'return a + b * 2.0 + c;';
DELIMITER |
CREATE FUNCTION bench.sql_loop(n INT) RETURNS INT DETERMINISTIC NO SQL
BEGIN
  DECLARE total INT DEFAULT 0;
  DECLARE i INT DEFAULT 0;
  WHILE i < n DO
    SET total = total + i;
    SET i = i + 1;
  END WHILE;
  RETURN total;
END|
DELIMITER ;
CREATE FUNCTION bench.js_loop(n INT) RETURNS INT
  LANGUAGE JAVASCRIPT DETERMINISTIC NO SQL AS
  'let total = 0; for (let i = 0; i < n; i++) total += i; return total;';
SQL
    if [ "$have_python" = 1 ]; then
        echo "SELECT py_replace_function('bench_js_double', 'DOUBLE', 'x', 'result = x * 2.0');"
    fi
    for c in "${cases[@]}"; do
        name=${c%%|*} stmt=${c#*|}
        echo "$stmt;"                                   # warm up: compile
        for i in $(seq "$runs"); do
            echo "SET @t= NOW(6);"
            echo "$stmt;"
            echo "INSERT INTO bench.results (name, run, seconds) VALUES" \
                 "('$name', $i, TIMESTAMPDIFF(MICROSECOND, @t, NOW(6)) / 1e6);"
        done
    done
} | sql > /dev/null

mkdir -p "$outdir"
csv=$outdir/$label.csv
echo "name,median_s,min_s,max_s,us_per_row,rows,runs" > "$csv"
sql --skip-column-names -e "
    SELECT CONCAT_WS(',', name, ROUND(med, 4), ROUND(MIN(seconds), 4),
                     ROUND(MAX(seconds), 4), ROUND(med * 1e6 / $rows, 3),
                     $rows, COUNT(*))
    FROM (SELECT name, seconds,
                 MEDIAN(seconds) OVER (PARTITION BY name) AS med,
                 MIN(seq) OVER (PARTITION BY name) AS first_seq
          FROM bench.results) r
    GROUP BY name, med ORDER BY MIN(first_seq)" >> "$csv"

echo "lang_js benchmark: $label, $(sql --skip-column-names -e 'SELECT VERSION()'), rows=$rows, runs=$runs"
column -s, -t "$csv"
echo "written: $csv"

if [ -n "$jobs" ]; then
    ccsv=$outdir/$label-concurrent.csv
    echo "kind,connections,median_s,rows_per_s" > "$ccsv"
    kinds=("sql|SELECT SUM(bench.sql_loop(id % 50)) INTO @r FROM bench.t"
           "js|SELECT SUM(bench.js_loop(id % 50)) INTO @r FROM bench.t")
    if [ "$have_python" = 1 ]; then
        kinds+=("py_call|SELECT SUM(py_call('bench_js_double', x)) INTO @r FROM bench.t")
    fi
    for kind in "${kinds[@]}"; do
        name=${kind%%|*} stmt=${kind#*|}
        for j in $jobs; do
            times=()
            for i in $(seq "$runs"); do
                start=$(date +%s.%N)
                for c in $(seq "$j"); do
                    sql -e "$stmt" &
                done
                wait
                times+=("$(echo "$(date +%s.%N) - $start" | bc)")
            done
            median=$(printf '%s\n' "${times[@]}" | sort -n |
                     sed -n "$(( (runs + 1) / 2 ))p")
            echo "$name,$j,$(printf '%.4f' "$median"),$(echo "$rows * $j / $median" | bc)" >> "$ccsv"
        done
    done
    echo
    echo "concurrent connections, each over $rows rows (js and sql: a loop of 0 to 49 steps per row):"
    column -s, -t "$ccsv"
    echo "written: $ccsv"
fi

{
    echo "DROP SCHEMA bench;"
    [ "$have_python" = 1 ] && echo "SELECT py_drop_function('bench_js_double', 1);"
} | sql > /dev/null
