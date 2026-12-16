/*
 * atomspace/query/query_benchmark.cc
 *
 * Copyright (C) 2016-2018 OpenCog Foundation
 *
 * Authors: Linas Vepstas 2016
 *          Vitaly Bogdanov 2018
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License v3 as
 * published by the Free Software Foundation and including the exceptions
 * at http://opencog.org/wiki/Licenses
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program; if not, write to:
 * Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include <string>
#include <vector>
#include <iostream>
#include <map>
#include <fstream>
#include <stdexcept>

#include <opencog/util/oc_omp.h>
#include <opencog/guile/SchemeEval.h>
#include <opencog/atomspace/AtomSpace.h>

#define DEFAULT_CONFIG_FILE_NAME "query_benchmark.conf"
#define BENCHMARKS_TO_RUN_PROPERTY "benchmarks_to_run"

using namespace opencog;

typedef std::chrono::high_resolution_clock::time_point TimePoint;

// A minimal key=value configuration reader.  Replaces the cogutil
// Config class, which has been removed from cogutil.  Reads
// "key=value" lines; '#' starts a comment; whitespace around keys and
// values, and surrounding double quotes, are stripped.
static std::string conf_strip(const std::string& str, const char* chars)
{
    size_t first = str.find_first_not_of(chars);
    if (std::string::npos == first) return std::string();
    size_t last = str.find_last_not_of(chars);
    return str.substr(first, last - first + 1);
}

class BenchConfig
{
    std::map<std::string, std::string> _table;

public:
    /// Parse the indicated file.  A missing or unopenable file is
    /// silently ignored unless warn is true.
    void load(const std::string& file_name, bool warn = false)
    {
        std::ifstream fin(file_name);
        if (!fin.is_open())
        {
            if (warn) std::cerr << "can't open config file: " << file_name << std::endl;
            return;
        }

        std::string line;
        while (std::getline(fin, line))
        {
            // Discard comments.
            size_t idx = line.find('#');
            if (std::string::npos != idx) line.erase(idx);

            // Split into name and value at the first '='.
            idx = line.find('=');
            if (std::string::npos == idx) continue;

            std::string name = conf_strip(line.substr(0, idx), " \t\f\v\n\r");
            std::string value = conf_strip(line.substr(idx + 1), " \t\f\v\n\r\"");
            if (name.empty()) continue;
            _table[name] = value;
        }
    }

    /// Return true if the parameter exists.
    bool has(const std::string& name) const
    {
        return _table.end() != _table.find(name);
    }

    /// Set the value of a given parameter.
    void set(const std::string& name, const std::string& value)
    {
        _table[name] = value;
    }

    /// Return the value of a given parameter, or dfl if it is absent.
    std::string get(const std::string& name, const std::string& dfl = "") const
    {
        auto pr = _table.find(name);
        return _table.end() == pr ? dfl : pr->second;
    }

    /// Return the value of a given parameter as an integer.
    int get_int(const std::string& name, int dfl = 0) const
    {
        if (!has(name)) return dfl;
        return std::stoi(get(name));
    }

    /// Return the value of a given parameter as a boolean.
    bool get_bool(const std::string& name, bool dfl = false) const
    {
        if (!has(name)) return dfl;
        std::string value = get(name);
        if ("true" == value) return true;
        if ("false" == value) return false;
        throw std::invalid_argument("invalid bool parameter: " + name + ": " + value);
    }
};

std::string working_dir = ".";
std::string config_file_name = DEFAULT_CONFIG_FILE_NAME;
std::string benchmarks_to_run = "";
int omp_number_of_threads = 1;

BenchConfig configuration;

void load_scheme(SchemeEval& scheme)
{
    scheme.eval("(use-modules (opencog))");
    scheme.eval("(add-to-load-path \".\")");
}

void load_scheme_atomspace(SchemeEval& scheme,
        const std::string& atomspace_filename)
{
    scheme.eval("(load-from-path \"" + atomspace_filename + "\")");
}

Handle load_scheme_query(SchemeEval& scheme, const std::string& query_filename)
{
    return scheme.eval_h("(load-from-path \"" + query_filename + "\")");
}

double duration_in_millis(TimePoint start, TimePoint end)
{
    return std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(
            end - start).count();
}

void run_benchmark(const std::string& id)
{
    std::string atomspace_file = configuration.get(id + "_atomspace_file",
            id + ".atomspace.scm");
    std::string query_file = configuration.get(id + "_query_file",
            id + ".query.scm");
    int iterations_count = configuration.get_int(id + "_iterations_count", 1);

    std::cout << "running benchmark id: " << id << std::endl;
    std::cout << "atomspace file: " << atomspace_file << std::endl;
    std::cout << "query file: " << query_file << std::endl;
    std::cout << "number of iterations: " << iterations_count << std::endl;

    AtomSpacePtr atomspace = createAtomSpace();
    // The SchemeEval constructor is protected now; the public route is
    // the per-thread, per-atomspace singleton. It is not owned by us,
    // so it must not be deleted.
    SchemeEval* scheme = SchemeEval::get_scheme_evaluator(atomspace);
    Handle query;

    load_scheme(*scheme);

    {
        TimePoint start = std::chrono::high_resolution_clock::now();
        load_scheme_atomspace(*scheme, atomspace_file);
        query = load_scheme_query(*scheme, query_file);
        TimePoint end = std::chrono::high_resolution_clock::now();
        if (!query) {
            std::cerr << "could not load query, stopping test" << std::endl;
            return;
        }
        std::cout << "atomspace and query are loadded in: "
                << duration_in_millis(start, end) << " ms" << std::endl;
    }

    {
        ValuePtr result;
        TimePoint start = std::chrono::high_resolution_clock::now();
        for (int iteration = 0; iteration < iterations_count; iteration++) {
            result = query->execute(atomspace.get());
        }
        TimePoint end = std::chrono::high_resolution_clock::now();
        double duration_ms = duration_in_millis(start, end);
        std::cout << "query executed " << iterations_count << " time(s) in: "
                <<  duration_ms << " ms" << std::endl;
        std::cout << "1 iteration duration is: "
                << duration_ms / iterations_count << " ms" << std::endl;

        if (configuration.get_bool("print_results", true)) {
            std::cout << "results are: " << result->to_string() << std::endl;
        }
    }
}

int parse_command_line(int argc, char** argv)
{
    const std::string description =
        "Query benchmark tool\n"
        "Usage: query_benchmark [-d <working_dir>] [-c <config>] [-t <benchmark_id>] [p <number>]\n"
        "Options:\n"
        "  -d <working_dir> - working dir, default: current dir\n"
        "\n"
        "  -c <config> - configuration file to load, default: query_benchmark.conf\n"
        "\n"
        "    Configuration file properties:\n"
        "      - guile_auto_compile=(true|false) # whether guile autocompilation should be enabled\n"
        "      - print_results=(true|false) # print query results after last execution\n"
        "      - log_level=(ERROR|WARN|INFO|DEBUG|FINE) # set log level\n"
        "      - benchmarks_to_run=benchmark1,benchmark2 # comma separated list of benchmarks to run\n"
        "      - <benchmark>_atomspace_file=<filename.scm> # scheme file describing atomspace to load\n"
        "      - <benchmark>_query_file=<filename.scm> # scheme file describing query to execute\n"
        "      - <benchmark>_iterations_count=<number> # number of times to execute query\n"
        "\n"
        "  -t <benchmark_id>,... - comma separated list of benchmarks to run,\n"
        "                          default: run all benchmarks from config\n"
        "  -p <number> - set number of OpenMP threads when running test, default: 1\n";
    int c;

    opterr = 0;
    while ((c = getopt(argc, argv, "d:t:c:p:")) != -1) {
        switch (c)
        {
        case 'd':
            working_dir = optarg;
            break;
        case 't':
            benchmarks_to_run = optarg;
            break;
        case 'c':
            config_file_name = optarg;
            break;
        case 'p':
            omp_number_of_threads = atoi(optarg);
            break;
        case '?':
            std::cerr << description;
            return -1;
        default:
            std::cerr << "Unknown option: " << optopt << std::endl;
            return -1;
        }
    }

    return 0;
}

void load_benchmarks_from_configuration(
        std::vector<std::string>& benchmarks_to_run)
{
    if (configuration.has(BENCHMARKS_TO_RUN_PROPERTY)) {
        std::istringstream istream(
                configuration.get(BENCHMARKS_TO_RUN_PROPERTY));

        while (istream.good()) {
            std::string benchmark_id;
            std::getline(istream, benchmark_id, ',');
            benchmarks_to_run.push_back(benchmark_id);
        }
    }
}

int main(int argc, char** argv)
{
    if (parse_command_line(argc, argv)) {
        return 0;
    }

    if (chdir(working_dir.c_str())) {
        std::cerr << "could not change dir to: " << working_dir << std::endl;
        return 0;
    }
    configuration.load(config_file_name, false);
    if (!benchmarks_to_run.empty()) {
        configuration.set(BENCHMARKS_TO_RUN_PROPERTY, benchmarks_to_run);
    }
    const std::string log_level = configuration.get("log_level", "INFO");
    std::cout << "set log level to: " << log_level << std::endl;
    logger().set_level(log_level);

    std::cout << "set OpenMP threads number to: " << omp_number_of_threads << std::endl;
    setting_omp(omp_number_of_threads);

    // Switch Guile autocompilation off to prevent compilation on big data sets
    if (!configuration.get_bool("guile_auto_compile", true)) {
        setenv("GUILE_AUTO_COMPILE", "0", 1);
    }

    std::vector<std::string> benchmarks_to_run;
    load_benchmarks_from_configuration(benchmarks_to_run);

    if (benchmarks_to_run.empty()) {
        std::cerr << "no benchmarks to run" << std::endl;
        return 0;
    }

    for (const std::string& benchmark_id : benchmarks_to_run) {
        run_benchmark(benchmark_id);
    }

    return 0;
}
