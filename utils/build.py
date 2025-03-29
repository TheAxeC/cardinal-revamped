#!/usr/bin/env python3

import os
import subprocess
from argparse import ArgumentParser, ArgumentError, _AppendAction, RawDescriptionHelpFormatter

from scripts import metrics
from scripts import crd_to_c_string
from scripts import benchmark
from scripts import test
from scripts import generate_amalgamation

MAIN_DIR = os.path.dirname(os.path.dirname(os.path.realpath(__file__)))

CMAKE_DIR = os.path.join(MAIN_DIR, "utils", "build", "cmake")
BUILD_DIR = os.path.join(MAIN_DIR, "build")
BIN_DIR = os.path.join(MAIN_DIR, "bin")

CMAKE_CONFIGS = ["debug", "release", "dist"]
CONFIG_MAP = {
    "debug": "Debug",
    "release": "Release",
    "dist": "Dist"
}

TOOLS_PROJECTS = ["cardinal_test", "wren_test"]
ALL_TARGETS = [
    # Core libraries
    ("cardinal",       "Static Lib",  "Core library project"),
    ("wren",           "Static Lib",  "Wren VM core library"),

    # Test applications
    ("cardinal_test",  "Console App", "Test application linking 'cardinal'"),
    ("wren_test",      "Console App", "Test application for Wren"),

    # Utility build steps
    ("generate_core_header",    "Utility", "Generates core_source.inc from core_source.crd"),
    ("generate_amalgamation",   "Utility", "Generates a single-header amalgamation"),

    # Executable tools
    ("benchmark",              "Utility",     "Runs the benchmark suite"),
    ("test",                   "Utility",     "Runs the test suite"),

    # Development / analysis utilities
    ("metrics",                 "Utility",     "Prints code metrics (e.g. line count, TODOs)"),
    ("todos",                   "Utility",     "Lists all TODO comments in the codebase"),

    # Optional
    ("clean",                   "Utility",     "Cleans all build artifacts")
]

USAGE = """
This script automates building and running the project using CMake + Ninja.
It also supports additional tools like tests, benchmarks, code metrics, and amalgamation generation.

Available Targets:

| Target Name            | Type        | Description                                    |
|------------------------|-------------|------------------------------------------------|
""" + "\n".join([f"| {name:<22} | {kind:<11} | {desc:<46} |" for name, kind, desc in ALL_TARGETS]) + """


Available Configurations:
  - debug   → Debug symbols, no optimizations
  - release → Optimized with debug symbols
  - dist    → Fully optimized for distribution

Use --config <name> to select the configuration (default: dist)
"""

def run(cmd, help=""):
    print(f"==> Running: " + help)
    result = subprocess.run(cmd)
    if result.returncode != 0:
        print(f"=> Command failed with return code {result.returncode}")
    return True if result.returncode == 0 else False

def configure(config):
    os.makedirs(BUILD_DIR, exist_ok=True)
    return run(["cmake", "-S", CMAKE_DIR, "-B", BUILD_DIR, f"-DCMAKE_BUILD_TYPE={config}"], "cmake [" + config + "]")

def build(target=None):
    cmd = ["cmake", "--build", BUILD_DIR]
    if target: 
        if target not in [t[0] for t in ALL_TARGETS]:
            print(f"=> Invalid target: '{target}'. Valid options are: {[t[0] for t in ALL_TARGETS]}")
        else:
            cmd += ["--target", target]
    return run(cmd, "cmake build [" + (target if target else "all") + "]")

def clean():
    return run(["cmake", "--build", BUILD_DIR, "--target", "clean"], "cmake clean")

def run_project(name, config, args):
    if name not in TOOLS_PROJECTS:
        print(f"=> Invalid project: '{name}'. Valid options are: {TOOLS_PROJECTS}")
        return
    suffix = {"Debug": "-d", "Release": "-r", "Dist": ""}.get(config, "")
    exe = name + suffix + (".exe" if os.name == 'nt' else "")
    exe_path = os.path.join(BIN_DIR, exe)
    if not os.path.isfile(exe_path):
        print(f"=> Executable not found: {exe_path}")
        return
    run([exe_path] + args, f"run {exe} with args: {' '.join(args)}")

def test_and_benchmark(config):
    if config.test or config.baseline or config.benchmark:
        running = configure("Dist")
        if running: build("wren_test")
        if running: running = build("cardinal_test")
        if not running:
            print("=> Build failed. Exiting...")
            return
    if config.test: test.main()
    if config.baseline: benchmark.main_benchmark(baseline=True)
    if config.benchmark: benchmark.main_benchmark(benchmarks=config.type, languages=config.language, graph=config.graph, output_html=config.html)

def main(config):
    """
    Main function to build the project based on the given configuration.
    """
    try:
        cmake_config = CONFIG_MAP.get(config.config, "debug")
        running = True
        if config.cloc: metrics.printMetrics()
        if config.todo: metrics.printTodos()
        if config.build or config.target:
            running = configure(cmake_config)
            if running: running = build(config.target)
        if not running:
            print("=> Build failed. Exiting...")
            return
        if config.run:
            run_project(config.run[0][0], cmake_config, config.run[0][1:] if len(config.run[0]) > 1 else [])
        if config.clean: clean()
        if config.convert: crd_to_c_string.convert(config.convert[1], config.convert[0])
        if config.amalgamation: generate_amalgamation.generate(config.amalgamation)
        test_and_benchmark(config)
    except KeyboardInterrupt:
        print()
        print("=> Interrupted by user")
        print("=> Exiting...")
        return
    
class LimitedAppend(_AppendAction):
    def __call__(self, parser, namespace, values, option_string=None):
        if not (1 <= len(values) <= 2):
            raise ArgumentError(self, "%s takes 1 to 2 values, %d given" % (option_string, len(values)))
        super().__call__(parser, namespace, values, option_string)

def interface():
    parser = ArgumentParser(prog='Builder', description=USAGE, formatter_class=RawDescriptionHelpFormatter)
    parser.add_argument('--clean', action='store_true', help='Clean the build.')
    parser.add_argument('-b', '--build', action='store_true', help='Run CMake configure and build.')
    parser.add_argument('--target', metavar='target', default=None, help='Build a specific target.')
    parser.add_argument('--run', nargs='+', metavar=('project', 'args'), action=LimitedAppend, help='Run a project binary. Possible values are: ' + str(TOOLS_PROJECTS) + '.')
    parser.add_argument('--config', default="debug", choices=CMAKE_CONFIGS, help='Build configuration (debug, release, dist).')
    group = parser.add_argument_group('Utility options', 'Options to run utilities')
    group.add_argument('--cloc', action='store_true', help='Count lines of code.')
    group.add_argument('--todo', action='store_true', help='List TODOs.')
    group.add_argument('--convert', nargs=2, metavar=('input', 'output'), help='Convert a Cardinal library to a C string literal.')
    group.add_argument('--amalgamation', nargs='?', default=False, const=True, metavar='output', help='Generate an amalgamation/single-header version of the Cardinal source code.')
    group.add_argument('--test', action='store_true', help='Run tests.')
    group = parser.add_argument_group('Benchmark options', 'Options to run the benchmark')
    group.add_argument('--benchmark', action='store_true', help='Run the benchmark.')
    group.add_argument('--html', action='store_true', help='Output the benchmark results to an HTML file.')
    group.add_argument('--baseline', action='store_true', help='Generate a baseline file.')
    group.add_argument('--graph', action='store_true', help='Display the benchmark results as a graph.')
    group.add_argument('--language', action="append", help='Which language(s) to run benchmarks for')
    group.add_argument('--type', nargs='?', default="all", help='Which specific benchmark(s) to run. Default is \'all\'.')
    main(parser.parse_args())

if __name__ == '__main__':
    interface()